#pragma once
// Depth Panner DSP engine — no JUCE dependency, allocation-free in process().
//
// Front-to-back placement is built from psychoacoustic cues:
//   * Level drop with depth
//   * Presence region (~3.2 kHz): boosted in front (pinna gain), dipped behind (head shadow)
//   * High-shelf cut + low-pass "air absorption" as the source moves back
//   * Slight low-shelf loss (no proximity warmth when far)
//   * Stereo image narrows with distance
//   * Early reflections grow with depth (direct-to-reflected ratio is a strong distance cue)

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace dp
{
constexpr double kPi = 3.14159265358979323846;

//==============================================================================
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1[2] {}, z2[2] {};

    inline float process (float x, int ch) noexcept
    {
        const float y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch];
        z2[ch] = b2 * x - a2 * y;
        return y;
    }

    void reset() noexcept { z1[0] = z1[1] = z2[0] = z2[1] = 0.0f; }

    void setNormalised (double nb0, double nb1, double nb2, double na0, double na1, double na2) noexcept
    {
        b0 = (float) (nb0 / na0); b1 = (float) (nb1 / na0); b2 = (float) (nb2 / na0);
        a1 = (float) (na1 / na0); a2 = (float) (na2 / na0);
    }

    void setPeak (double fs, double f, double q, double dB) noexcept
    {
        const double A = std::pow (10.0, dB / 40.0), w = 2.0 * kPi * f / fs;
        const double cw = std::cos (w), alpha = std::sin (w) / (2.0 * q);
        setNormalised (1 + alpha * A, -2 * cw, 1 - alpha * A, 1 + alpha / A, -2 * cw, 1 - alpha / A);
    }

    void setLowPass (double fs, double f, double q) noexcept
    {
        const double w = 2.0 * kPi * f / fs, cw = std::cos (w), alpha = std::sin (w) / (2.0 * q);
        setNormalised ((1 - cw) / 2, 1 - cw, (1 - cw) / 2, 1 + alpha, -2 * cw, 1 - alpha);
    }

    void setHighShelf (double fs, double f, double dB) noexcept
    {
        const double A = std::pow (10.0, dB / 40.0), w = 2.0 * kPi * f / fs;
        const double cw = std::cos (w), alpha = std::sin (w) / 2.0 * std::sqrt (2.0), sA = 2 * std::sqrt (A) * alpha;
        setNormalised (A * ((A + 1) + (A - 1) * cw + sA),
                       -2 * A * ((A - 1) + (A + 1) * cw),
                       A * ((A + 1) + (A - 1) * cw - sA),
                       (A + 1) - (A - 1) * cw + sA,
                       2 * ((A - 1) - (A + 1) * cw),
                       (A + 1) - (A - 1) * cw - sA);
    }

    void setLowShelf (double fs, double f, double dB) noexcept
    {
        const double A = std::pow (10.0, dB / 40.0), w = 2.0 * kPi * f / fs;
        const double cw = std::cos (w), alpha = std::sin (w) / 2.0 * std::sqrt (2.0), sA = 2 * std::sqrt (A) * alpha;
        setNormalised (A * ((A + 1) - (A - 1) * cw + sA),
                       2 * A * ((A - 1) - (A + 1) * cw),
                       A * ((A + 1) - (A - 1) * cw - sA),
                       (A + 1) + (A - 1) * cw + sA,
                       -2 * ((A - 1) + (A + 1) * cw),
                       (A + 1) + (A - 1) * cw - sA);
    }
};

//==============================================================================
struct Smoother
{
    float cur = 0, target = 0, coeff = 0;
    void prepare (double sr, double seconds) { coeff = (float) std::exp (-1.0 / (seconds * sr)); }
    void setTarget (float t) noexcept { target = t; }
    void snap (float v) noexcept { cur = target = v; }
    inline float next() noexcept { cur = target + (cur - target) * coeff; return cur; }
};

//==============================================================================
struct Params
{
    float pan = 0.0f;        // -1 (L) .. +1 (R)
    float depth = 0.0f;      // 0 = front .. 1 = back
    float intensity = 0.7f;  // scales the tonal + level cues
    float room = 0.35f;      // early-reflection amount at full depth
    float narrow = 0.5f;     // how much the image narrows at full depth
    float mix = 1.0f;        // dry/wet
    float outputDb = 0.0f;
};

//==============================================================================
class DepthEngine
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto* s : { &sPan, &sDepth, &sInt, &sGain, &sWidth, &sWet, &sMix, &sOut })
            s->prepare (sr, 0.03);

        lineSize = (int) std::ceil (0.06 * sr) + 2;
        for (auto& l : line) l.assign ((size_t) lineSize, 0.0f);

        for (size_t i = 0; i < kTaps; ++i)
        {
            tapL[i] = std::max (1, (int) std::lround (kTapMsL[i] * 0.001 * sr));
            tapR[i] = std::max (1, (int) std::lround (kTapMsR[i] * 0.001 * sr));
        }

        dampCoeff = (float) std::exp (-2.0 * kPi * 4500.0 / sr);
        reset();
        firstParams = true;
        lastD = lastK = -1.0f;
    }

    void reset()
    {
        for (auto* f : { &lowShelf, &presence, &highShelf, &lowPass }) f->reset();
        for (auto& l : line) std::fill (l.begin(), l.end(), 0.0f);
        writePos = 0;
        dampL = dampR = 0.0f;
    }

    void setParams (const Params& p)
    {
        const float d = std::clamp (p.depth, 0.0f, 1.0f);
        const float k = std::clamp (p.intensity, 0.0f, 1.0f);

        const float gainDb = -10.0f * k * d;
        const float gain   = std::pow (10.0f, gainDb / 20.0f);
        const float width  = 1.0f - std::clamp (p.narrow, 0.0f, 1.0f) * d;
        const float wet    = std::clamp (p.room, 0.0f, 1.0f) * (0.15f + 0.85f * d) * 0.7f;
        const float out    = std::pow (10.0f, p.outputDb / 20.0f);

        if (firstParams)
        {
            sPan.snap (p.pan); sDepth.snap (d); sInt.snap (k); sGain.snap (gain);
            sWidth.snap (width); sWet.snap (wet); sMix.snap (p.mix); sOut.snap (out);
            firstParams = false;
        }
        else
        {
            sPan.setTarget (p.pan); sDepth.setTarget (d); sInt.setTarget (k); sGain.setTarget (gain);
            sWidth.setTarget (width); sWet.setTarget (wet); sMix.setTarget (p.mix); sOut.setTarget (out);
        }
    }

    void process (float* L, float* R, int numSamples) noexcept
    {
        constexpr int kSub = 32;   // filter coefficients refresh every 32 samples

        for (int start = 0; start < numSamples; start += kSub)
        {
            const int len = std::min (kSub, numSamples - start);
            updateFilters (sDepth.cur, sInt.cur);

            for (int n = start; n < start + len; ++n)
            {
                const float dryL = L[n], dryR = R[n];
                const float pan = sPan.next();
                sDepth.next(); sInt.next();
                const float gain = sGain.next(), width = sWidth.next(), wet = sWet.next();
                const float mix = sMix.next(), out = sOut.next();

                // Stereo panner: L and R inputs are treated as two sources that slide together.
                const float posL = pan >= 0.0f ? -1.0f + 2.0f * pan : -1.0f;
                const float posR = pan >= 0.0f ? 1.0f : 1.0f + 2.0f * pan;
                const float thL = (posL + 1.0f) * (float) (kPi * 0.25), thR = (posR + 1.0f) * (float) (kPi * 0.25);
                float l = dryL * std::cos (thL) + dryR * std::cos (thR);
                float r = dryL * std::sin (thL) + dryR * std::sin (thR);

                // Tonal depth cues
                l = lowPass.process (highShelf.process (presence.process (lowShelf.process (l, 0), 0), 0), 0);
                r = lowPass.process (highShelf.process (presence.process (lowShelf.process (r, 1), 1), 1), 1);

                // Width narrows with distance
                const float m = 0.5f * (l + r), s = 0.5f * (l - r) * width;
                l = (m + s) * gain;
                r = (m - s) * gain;

                // Early reflections
                line[0][(size_t) writePos] = l;
                line[1][(size_t) writePos] = r;

                float refL = 0.0f, refR = 0.0f;
                for (size_t i = 0; i < kTaps; ++i)
                {
                    const int same = (i % 2 == 0) ? 0 : 1;  // alternate taps cross over
                    refL += kTapGain[i] * read (same,     tapL[i]);
                    refR += kTapGain[i] * read (1 - same, tapR[i]);
                }
                dampL = refL + (dampL - refL) * dampCoeff;
                dampR = refR + (dampR - refR) * dampCoeff;

                l += dampL * wet;
                r += dampR * wet;

                if (++writePos >= lineSize) writePos = 0;

                L[n] = (dryL * (1.0f - mix) + l * mix) * out;
                R[n] = (dryR * (1.0f - mix) + r * mix) * out;
            }
        }
    }

private:
    static constexpr size_t kTaps = 6;
    static constexpr std::array<float, kTaps> kTapMsL  { 7.3f, 12.9f, 19.1f, 26.7f, 34.3f, 45.1f };
    static constexpr std::array<float, kTaps> kTapMsR  { 8.9f, 14.7f, 21.3f, 28.9f, 37.7f, 49.3f };
    static constexpr std::array<float, kTaps> kTapGain { 0.62f, -0.50f, 0.42f, -0.34f, 0.27f, -0.21f };

    inline float read (int ch, int delay) const noexcept
    {
        int idx = writePos - delay;
        if (idx < 0) idx += lineSize;
        return line[(size_t) ch][(size_t) idx];
    }

    void updateFilters (float d, float k) noexcept
    {
        if (std::abs (d - lastD) < 1.0e-5f && std::abs (k - lastK) < 1.0e-5f)
            return;
        lastD = d; lastK = k;

        const double kd = (double) k * d;
        lowShelf.setLowShelf  (sr, 180.0,  -3.0 * kd);
        presence.setPeak      (sr, 3200.0, 0.9, k * (2.5 - 8.5 * d));   // +2.5 dB front → -6 dB back
        highShelf.setHighShelf(sr, 6500.0, -9.0 * kd);
        const double lp = std::min (20000.0 * std::pow (0.35, kd), sr * 0.45);
        lowPass.setLowPass    (sr, lp, 0.7071);
    }

    double sr = 44100.0;
    Smoother sPan, sDepth, sInt, sGain, sWidth, sWet, sMix, sOut;
    Biquad lowShelf, presence, highShelf, lowPass;

    std::array<std::vector<float>, 2> line;
    std::array<int, kTaps> tapL {}, tapR {};
    int lineSize = 1, writePos = 0;
    float dampCoeff = 0.0f, dampL = 0.0f, dampR = 0.0f;
    float lastD = -1.0f, lastK = -1.0f;
    bool firstParams = true;
};

} // namespace dp
