#pragma once
// Mastering DSP: ITU-R BS.1770-4 loudness meter, 4x true-peak detector and a
// look-ahead true-peak limiter. No JUCE dependency, allocation-free after prepare().

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace mc
{
constexpr double kPi = 3.14159265358979323846;

inline float gainToDb (double g) { return g > 1.0e-10 ? (float) (20.0 * std::log10 (g)) : -200.0f; }
inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }

//==============================================================================
// 4x oversampling interpolator (windowed-sinc polyphase), as suggested by BS.1770-4 Annex 2.
// Returns the highest absolute value in the interval [n-D, n-D+1) for each channel.
class TruePeakDetector
{
public:
    static constexpr int kTaps = 12;           // per phase
    static constexpr int kDelay = kTaps / 2;   // D, in samples

    TruePeakDetector()
    {
        for (int ph = 0; ph < 3; ++ph)
        {
            const double frac = (ph + 1) / 4.0;
            double sum = 0.0;
            for (int j = 0; j < kTaps; ++j)
            {
                const double x = j - kDelay + frac;   // distance from the interpolation point
                const double sinc = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (kPi * x) / (kPi * x);
                const double win = 0.5 * (1.0 + std::cos (kPi * x / (kDelay + 0.5)));
                coeff[ph][j] = sinc * win;
                sum += coeff[ph][j];
            }
            for (int j = 0; j < kTaps; ++j) coeff[ph][j] /= sum;
        }
        reset();
    }

    void reset()
    {
        for (auto& h : hist) h.fill (0.0f);
        pos = 0;
    }

    // Pushes one stereo sample; writes per-channel true peaks of the delayed interval.
    inline void push (float l, float r, float& tpL, float& tpR) noexcept
    {
        hist[0][(size_t) pos] = hist[0][(size_t) (pos + kTaps)] = l;
        hist[1][(size_t) pos] = hist[1][(size_t) (pos + kTaps)] = r;

        // newest sample is at pos + kTaps; x[n-j] = buf[pos + kTaps - j]
        for (int c = 0; c < 2; ++c)
        {
            const float* buf = hist[(size_t) c].data() + pos + kTaps;
            float peak = std::abs (buf[-kDelay]);
            for (int ph = 0; ph < 3; ++ph)
            {
                double acc = 0.0;
                for (int j = 0; j < kTaps; ++j) acc += coeff[ph][j] * buf[-j];
                peak = std::max (peak, (float) std::abs (acc));
            }
            (c == 0 ? tpL : tpR) = peak;
        }
        if (++pos >= kTaps) pos = 0;
    }

private:
    double coeff[3][kTaps] {};
    std::array<std::array<float, kTaps * 2 + 1>, 2> hist {};
    int pos = 0;
};

//==============================================================================
// Look-ahead brickwall limiter driven by the true-peak detector.
//   required gain -> sliding minimum (L) -> release -> moving average (L), audio delayed by D + L - 1.
// The moving average makes the gain reach its target exactly when the peak arrives, with a smooth ramp.
class TruePeakLimiter
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        L = std::max (4, (int) std::lround (0.0015 * fs));       // 1.5 ms look-ahead
        cap = L + 2;
        minVal.assign ((size_t) cap, 1.0f);
        minIdx.assign ((size_t) cap, 0);
        box.assign ((size_t) L, 1.0f);
        delaySize = latency() + 1;
        for (auto& d : delay) d.assign ((size_t) delaySize, 0.0f);
        reset();
    }

    void reset()
    {
        det.reset();
        head = 0; count = 0; t = 0;
        std::fill (box.begin(), box.end(), 1.0f);
        boxSum = (double) L; boxPos = 0;
        s = 1.0f; prevTp = 0.0f; gain = 1.0f;
        for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
        dPos = 0;
    }

    int latency() const noexcept { return TruePeakDetector::kDelay + L - 1; }

    void setParams (float ceilingDb, float releaseMs, bool on) noexcept
    {
        ceiling = (float) dbToGain (ceilingDb - 0.1);   // small safety margin for the interpolator
        relCoeff = (float) std::exp (-1.0 / (std::max (1.0f, releaseMs) * 0.001 * fs));
        enabled = on;
    }

    float currentGain() const noexcept { return gain; }

    inline void process (float& l, float& r) noexcept
    {
        float tpL, tpR;
        det.push (l, r, tpL, tpR);
        const float tp = std::max (tpL, tpR);
        const float pair = std::max (tp, prevTp);
        prevTp = tp;

        const float req = (enabled && pair > ceiling) ? ceiling / pair : 1.0f;
        const float h = slidingMin (req);

        s = h < s ? h : h + (s - h) * relCoeff;

        boxSum += (double) s - (double) box[(size_t) boxPos];
        box[(size_t) boxPos] = s;
        if (++boxPos >= L) boxPos = 0;
        if (boxPos == 0)   // re-sum occasionally to stop floating-point drift
        {
            boxSum = 0.0;
            for (float v : box) boxSum += v;
        }
        gain = (float) std::min (1.0, boxSum / L);

        // delay audio by D + L - 1
        delay[0][(size_t) dPos] = l;
        delay[1][(size_t) dPos] = r;
        int rd = dPos - latency();
        if (rd < 0) rd += delaySize;
        l = delay[0][(size_t) rd] * gain;
        r = delay[1][(size_t) rd] * gain;
        if (++dPos >= delaySize) dPos = 0;
    }

private:
    inline float slidingMin (float v) noexcept
    {
        // monotonic deque in a ring buffer
        while (count > 0)
        {
            const int back = (head + count - 1) % cap;
            if (minVal[(size_t) back] >= v) --count; else break;
        }
        const int slot = (head + count) % cap;
        minVal[(size_t) slot] = v; minIdx[(size_t) slot] = t; ++count;
        while (minIdx[(size_t) head] <= t - L) { head = (head + 1) % cap; --count; }
        ++t;
        return minVal[(size_t) head];
    }

    double fs = 48000.0;
    int L = 72, cap = 74;
    TruePeakDetector det;
    std::vector<float> minVal;
    std::vector<long long> minIdx;
    int head = 0, count = 0;
    long long t = 0;

    std::vector<float> box;
    double boxSum = 0.0;
    int boxPos = 0;

    std::array<std::vector<float>, 2> delay;
    int delaySize = 1, dPos = 0;

    float ceiling = 0.89f, relCoeff = 0.999f, s = 1.0f, prevTp = 0.0f, gain = 1.0f;
    bool enabled = true;
};

//==============================================================================
// ITU-R BS.1770-4 / EBU R128 loudness: momentary (400 ms), short-term (3 s),
// gated integrated and loudness range (EBU Tech 3342). Integrated and LRA use
// 0.1 LU histograms, so they run for any length of programme without allocating.
class LoudnessMeter
{
public:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] {}, z2[2] {};
        inline double process (double x, int c) noexcept
        {
            const double y = b0 * x + z1[c];
            z1[c] = b1 * x - a1 * y + z2[c];
            z2[c] = b2 * x - a2 * y;
            return y;
        }
        void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0.0; }
    };

    void prepare (double fs)
    {
        // Stage 1: high-shelf "pre-filter" (head effects)
        {
            const double G = 3.999843853973347, f0 = 1681.974450955533, Q = 0.7071752369554196;
            const double K = std::tan (kPi * f0 / fs), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            pre.b0 = (Vh + Vb * K / Q + K * K) / a0;
            pre.b1 = 2.0 * (K * K - Vh) / a0;
            pre.b2 = (Vh - Vb * K / Q + K * K) / a0;
            pre.a1 = 2.0 * (K * K - 1.0) / a0;
            pre.a2 = (1.0 - K / Q + K * K) / a0;
        }
        // Stage 2: RLB high-pass
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (kPi * f0 / fs), a0 = 1.0 + K / Q + K * K;
            rlb.b0 = 1.0; rlb.b1 = -2.0; rlb.b2 = 1.0;
            rlb.a1 = 2.0 * (K * K - 1.0) / a0;
            rlb.a2 = (1.0 - K / Q + K * K) / a0;
        }
        step = std::max (1, (int) std::lround (fs * 0.1));
        resetAll();
    }

    void resetAll()
    {
        pre.reset(); rlb.reset();
        acc = 0.0; accN = 0;
        segs.fill (0.0); segPos = 0; segCount = 0;
        momentary = shortTerm = -200.0f;
        resetIntegrated();
    }

    void resetIntegrated()
    {
        iEnergy.fill (0.0); iCount.fill (0.0);
        sEnergy.fill (0.0); sCount.fill (0.0);
        integrated = -200.0f; lra = 0.0f;
        integratedValid = false;
        stBlocks = 0;
    }

    // Returns true each time a 100 ms step completes (values below are then updated).
    inline bool push (float l, float r, bool accumulate) noexcept
    {
        const double kl = rlb.process (pre.process (l, 0), 0);
        const double kr = rlb.process (pre.process (r, 1), 1);
        acc += kl * kl + kr * kr;
        if (++accN < step) return false;

        segs[(size_t) segPos] = acc / step;
        segPos = (segPos + 1) % kSegs;
        segCount = std::min (segCount + 1, kSegs);
        acc = 0.0; accN = 0;

        const double mE = meanOfLast (4);
        const double sE = meanOfLast (std::min (segCount, 30));
        momentary = segCount >= 4 ? toLufs (mE) : -200.0f;
        shortTerm = segCount >= 4 ? toLufs (sE) : -200.0f;

        if (accumulate && segCount >= 4)
        {
            addToHistogram (iEnergy, iCount, mE);
            if (segCount >= 30) { addToHistogram (sEnergy, sCount, sE); ++stBlocks; }
            computeIntegrated();
            computeLra();
        }
        return true;
    }

    float momentary = -200.0f, shortTerm = -200.0f, integrated = -200.0f, lra = 0.0f;
    bool integratedValid = false;

    static float toLufs (double e) { return e > 1.0e-20 ? (float) (-0.691 + 10.0 * std::log10 (e)) : -200.0f; }

private:
    static constexpr int kSegs = 30, kBins = 800;   // bins: -70 .. +10 LUFS in 0.1 steps
    using Hist = std::array<double, kBins>;

    double meanOfLast (int n) const
    {
        double sum = 0.0;
        for (int i = 1; i <= n; ++i) sum += segs[(size_t) ((segPos - i + kSegs) % kSegs)];
        return sum / n;
    }

    static int binFor (float lufs) { return std::clamp ((int) std::floor ((lufs + 70.0f) * 10.0f), 0, kBins - 1); }
    static float binLufs (int b) { return -70.0f + (b + 0.5f) * 0.1f; }

    static void addToHistogram (Hist& energy, Hist& count, double e)
    {
        const float l = toLufs (e);
        if (l < -70.0f) return;               // absolute gate
        const int b = binFor (l);
        energy[(size_t) b] += e;
        count[(size_t) b] += 1.0;
    }

    void computeIntegrated()
    {
        double e = 0.0, n = 0.0;
        for (int b = 0; b < kBins; ++b) { e += iEnergy[(size_t) b]; n += iCount[(size_t) b]; }
        if (n < 1.0) { integratedValid = false; return; }
        const float gate = toLufs (e / n) - 10.0f;    // relative gate
        double e2 = 0.0, n2 = 0.0;
        for (int b = binFor (gate); b < kBins; ++b) { e2 += iEnergy[(size_t) b]; n2 += iCount[(size_t) b]; }
        if (n2 < 1.0) return;
        integrated = toLufs (e2 / n2);
        integratedValid = true;
    }

    void computeLra()
    {
        double e = 0.0, n = 0.0;
        for (int b = 0; b < kBins; ++b) { e += sEnergy[(size_t) b]; n += sCount[(size_t) b]; }
        if (n < 2.0) { lra = 0.0f; return; }
        const int first = binFor (toLufs (e / n) - 20.0f);   // relative gate -20 LU
        double total = 0.0;
        for (int b = first; b < kBins; ++b) total += sCount[(size_t) b];
        if (total < 2.0) { lra = 0.0f; return; }
        double cum = 0.0; float lo = 0.0f, hi = 0.0f; bool gotLo = false;
        for (int b = first; b < kBins; ++b)
        {
            cum += sCount[(size_t) b];
            if (! gotLo && cum >= 0.10 * total) { lo = binLufs (b); gotLo = true; }
            if (cum >= 0.95 * total) { hi = binLufs (b); break; }
        }
        lra = std::max (0.0f, hi - lo);
    }

    Biquad pre, rlb;
    double acc = 0.0;
    int accN = 0, step = 4800;
    std::array<double, kSegs> segs {};
    int segPos = 0, segCount = 0;
    Hist iEnergy {}, iCount {}, sEnergy {}, sCount {};
    long long stBlocks = 0;
};

} // namespace mc
