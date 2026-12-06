#pragma once
// Tonal-balance matching: long-term 1/3-octave spectrum and a 10-band match EQ.
// SpectrumAnalyser needs an FFT; it is written against a tiny interface so the
// processor can use juce::dsp::FFT and the offline tests can use a naive one.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <functional>
#include <vector>

namespace mc
{
namespace spec
{
constexpr int kBands = 29;   // 1/3-octave, 25 Hz .. 16 kHz
inline double centre (int b) { return 25.0 * std::pow (2.0, b / 3.0); }
}

//==============================================================================
// Accumulates a long-term average spectrum (Welch, Hann, 50% overlap) into 1/3-octave bands.
// Not real-time safe (allocates in prepare); used offline and on the message thread.
class SpectrumAnalyser
{
public:
    // fft(data, size): in-place, data has 2*size floats, real input in [0,size);
    // must leave |X[k]| in data[k] for k <= size/2 (juce::dsp::FFT::performFrequencyOnlyForwardTransform).
    using FftFn = std::function<void (float*, int)>;

    void prepare (double sampleRate, FftFn fftFn)
    {
        fs = sampleRate;
        fft = std::move (fftFn);
        order = fs > 60000.0 ? 14 : 13;
        size = 1 << order;
        hop = size / 2;
        window.resize ((size_t) size);
        for (int i = 0; i < size; ++i)
            window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * 3.14159265358979 * i / size));
        buffer.assign ((size_t) size, 0.0f);
        work.assign ((size_t) size * 2, 0.0f);

        binBand.assign ((size_t) size / 2 + 1, -1);
        for (int k = 1; k <= size / 2; ++k)
        {
            const double f = k * fs / size;
            const int b = (int) std::floor (3.0 * std::log2 (f / 25.0) + 0.5);
            if (b >= 0 && b < spec::kBands) binBand[(size_t) k] = b;
        }
        reset();
    }

    void reset()
    {
        fill = 0;
        frames = 0;
        power.fill (0.0);
    }

    void push (const float* x, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            buffer[(size_t) fill++] = x[i];
            if (fill == size)
            {
                processFrame();
                std::copy (buffer.begin() + hop, buffer.end(), buffer.begin());
                fill = size - hop;
            }
        }
    }

    double secondsAnalysed() const { return fs > 0 ? frames * (double) hop / fs : 0.0; }
    bool hasData() const { return frames > 0; }

    // Band levels in dB, normalised so the 200 Hz - 5 kHz region averages 0 dB
    // (compares tonal balance independent of overall level).
    std::array<float, spec::kBands> bandsDb() const
    {
        std::array<float, spec::kBands> out {};
        for (int b = 0; b < spec::kBands; ++b)
            out[(size_t) b] = (float) (10.0 * std::log10 (power[(size_t) b] / std::max<long long> (1, frames) + 1.0e-20));

        // bands without any FFT bin (very low bands at high sample rates): copy the neighbour
        for (int b = 0; b < spec::kBands; ++b)
            if (power[(size_t) b] <= 0.0)
                for (int d = 1; d < spec::kBands; ++d)
                {
                    if (b + d < spec::kBands && power[(size_t) (b + d)] > 0.0) { out[(size_t) b] = out[(size_t) (b + d)]; break; }
                    if (b - d >= 0 && power[(size_t) (b - d)] > 0.0)           { out[(size_t) b] = out[(size_t) (b - d)]; break; }
                }

        double sum = 0.0; int n = 0;
        for (int b = 0; b < spec::kBands; ++b)
            if (spec::centre (b) >= 200.0 && spec::centre (b) <= 5000.0) { sum += out[(size_t) b]; ++n; }
        const float offset = (float) (sum / std::max (1, n));
        for (auto& v : out) v -= offset;
        return out;
    }

private:
    void processFrame()
    {
        double ms = 0.0;
        for (int i = 0; i < size; ++i) ms += (double) buffer[(size_t) i] * buffer[(size_t) i];
        if (ms / size < 1.0e-6) return;   // skip silence / near-silence (below -60 dBFS)

        std::fill (work.begin(), work.end(), 0.0f);
        for (int i = 0; i < size; ++i) work[(size_t) i] = buffer[(size_t) i] * window[(size_t) i];
        fft (work.data(), size);
        for (int k = 1; k <= size / 2; ++k)
        {
            const int b = binBand[(size_t) k];
            if (b >= 0) power[(size_t) b] += (double) work[(size_t) k] * work[(size_t) k];
        }
        ++frames;
    }

    double fs = 48000.0;
    FftFn fft;
    int order = 13, size = 8192, hop = 4096, fill = 0;
    long long frames = 0;
    std::vector<float> window, buffer, work;
    std::vector<int> binBand;
    std::array<double, spec::kBands> power {};
};

//==============================================================================
class MatchEq
{
public:
    static constexpr int kBands = 10;
    static constexpr double kFreq[kBands] = { 40, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 12000 };
    static constexpr float kMaxGain = 8.0f;

    struct Coeffs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

    static Coeffs design (int band, double fs, double dB)
    {
        const double A = std::pow (10.0, dB / 40.0), w = 2.0 * 3.14159265358979 * std::min (kFreq[band], fs * 0.45) / fs;
        const double cw = std::cos (w), sw = std::sin (w);
        Coeffs c;
        auto norm = [&c] (double b0, double b1, double b2, double a0, double a1, double a2)
        {
            c.b0 = b0 / a0; c.b1 = b1 / a0; c.b2 = b2 / a0; c.a1 = a1 / a0; c.a2 = a2 / a0;
        };
        if (band == 0 || band == kBands - 1)
        {
            const double al = sw / 2.0 * std::sqrt (2.0), s = 2.0 * std::sqrt (A) * al;
            if (band == 0)
                norm (A * ((A + 1) - (A - 1) * cw + s), 2 * A * ((A - 1) - (A + 1) * cw), A * ((A + 1) - (A - 1) * cw - s),
                      (A + 1) + (A - 1) * cw + s, -2 * ((A - 1) + (A + 1) * cw), (A + 1) + (A - 1) * cw - s);
            else
                norm (A * ((A + 1) + (A - 1) * cw + s), -2 * A * ((A - 1) + (A + 1) * cw), A * ((A + 1) + (A - 1) * cw - s),
                      (A + 1) - (A - 1) * cw + s, 2 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - s);
        }
        else
        {
            const double al = sw / (2.0 * 1.0);   // Q = 1.0 (a little wider than an octave: smooth sums)
            norm (1 + al * A, -2 * cw, 1 - al * A, 1 + al / A, -2 * cw, 1 - al / A);
        }
        return c;
    }

    static double magnitudeDb (const Coeffs& c, double f, double fs)
    {
        using C = std::complex<double>;
        const C z = std::polar (1.0, -2.0 * 3.14159265358979 * f / fs), z2 = z * z;
        return 20.0 * std::log10 (std::abs ((c.b0 + c.b1 * z + c.b2 * z2) / (1.0 + c.a1 * z + c.a2 * z2)) + 1.0e-12);
    }

    static double responseDb (const float* gains, double f, double fs = 96000.0)
    {
        double sum = 0.0;
        for (int b = 0; b < kBands; ++b)
            if (std::abs (gains[b]) > 1.0e-4f) sum += magnitudeDb (design (b, fs, gains[b]), f, fs);
        return sum;
    }

    // diff: reference minus your mix, per 1/3-octave band (dB). Writes band gains that make
    // the mix's tonal balance follow the reference, smoothed and limited to +-kMaxGain.
    static void fit (const std::array<float, spec::kBands>& diff, float* gains)
    {
        float target[kBands];
        for (int b = 0; b < kBands; ++b)
        {
            double lo, hi;
            if (b == 0)               { lo = 20.0;  hi = 52.0; }
            else if (b == kBands - 1) { lo = 9500.0; hi = 17000.0; }
            else                      { lo = kFreq[b] / std::sqrt (2.0); hi = kFreq[b] * std::sqrt (2.0); }
            double sum = 0.0; int n = 0;
            for (int k = 0; k < spec::kBands; ++k)
                if (spec::centre (k) >= lo && spec::centre (k) <= hi) { sum += diff[(size_t) k]; ++n; }
            target[b] = std::clamp ((float) (sum / std::max (1, n)), -6.0f, 6.0f);
            gains[b] = target[b];
        }
        // Iterate so the *combined* response hits the targets at each band centre
        for (int it = 0; it < 40; ++it)
            for (int b = 0; b < kBands; ++b)
            {
                const double fEval = b == 0 ? 35.0 : (b == kBands - 1 ? 13000.0 : kFreq[b]);
                const double err = target[b] - responseDb (gains, fEval);
                gains[b] = std::clamp (gains[b] + (float) (0.6 * err), -kMaxGain, kMaxGain);
            }
    }

    void setGains (double fs, const float* dB) noexcept
    {
        for (int b = 0; b < kBands; ++b)
        {
            active[b] = std::abs (dB[b]) > 0.01f;
            c[b] = design (b, fs, dB[b]);
        }
    }

    void reset() noexcept
    {
        for (auto& s : z) s = {};
    }

    inline void process (float& l, float& r) noexcept
    {
        double x[2] = { l, r };
        for (int b = 0; b < kBands; ++b)
        {
            if (! active[b]) continue;
            for (int ch = 0; ch < 2; ++ch)
            {
                auto& s = z[(size_t) (b * 2 + ch)];
                const double y = c[b].b0 * x[ch] + s[0];
                s[0] = c[b].b1 * x[ch] - c[b].a1 * y + s[1];
                s[1] = c[b].b2 * x[ch] - c[b].a2 * y;
                x[ch] = y;
            }
        }
        l = (float) x[0]; r = (float) x[1];
    }

private:
    Coeffs c[kBands];
    bool active[kBands] {};
    std::array<std::array<double, 2>, kBands * 2> z {};
};

} // namespace mc
