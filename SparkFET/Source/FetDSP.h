#pragma once
// FET-style compressor engine (1176-inspired behaviour). No JUCE dependency, allocation-free.
//
//  * Fixed internal threshold: the Input knob drives the signal into it, Output sets makeup.
//  * Very fast peak detection (attack 20 us .. 800 us), log-domain ballistics.
//  * Program-dependent release: gets slower the harder it compresses.
//  * Ratios 4 / 8 / 12 / 20 with knees that harden as the ratio goes up.
//  * "ALL" mode: over-compression (output drops as input rises past ~6 dB over),
//    faster release and more FET grit.
//  * Gentle FET/transformer saturation that grows with gain reduction.

#include <algorithm>
#include <cmath>

namespace fet
{
struct Params
{
    float inputDb   = 0.0f;    // drive into the fixed threshold
    float outputDb  = 0.0f;    // makeup
    float attackUs  = 200.0f;  // 20 .. 800 microseconds
    float releaseMs = 300.0f;  // 50 .. 1100 milliseconds
    float mix       = 1.0f;    // parallel compression
    int   ratioIdx  = 0;       // 0=4:1 1=8:1 2=12:1 3=20:1 4=ALL
};

struct MeterFrame
{
    float inPeak = 0.0f;   // linear, original input
    float outPeak = 0.0f;  // linear, final output
    float grDb = 0.0f;     // max gain reduction in the frame (positive dB)
};

struct Smoother
{
    float cur = 0, target = 0, coeff = 0;
    void prepare (double sr, double seconds) { coeff = (float) std::exp (-1.0 / (seconds * sr)); }
    void setTarget (float t) noexcept { target = t; }
    void snap (float v) noexcept { cur = target = v; }
    inline float next() noexcept { cur = target + (cur - target) * coeff; return cur; }
};

class FetCompressor
{
public:
    static constexpr float kThresholdDb = -20.0f;  // internal, fixed (like the hardware)

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        sIn.prepare (sr, 0.02); sOut.prepare (sr, 0.02); sMix.prepare (sr, 0.02);
        samplesPerFrame = std::max (1, (int) std::lround (sr * 0.01));   // 100 meter frames / second
        reset();
        first = true;
    }

    void reset() noexcept
    {
        env = 0.0f;
        frame = {}; frameCount = 0;
    }

    void setParams (const Params& p) noexcept
    {
        const float inG  = dbToGain (p.inputDb);
        const float outG = dbToGain (p.outputDb);
        if (first) { sIn.snap (inG); sOut.snap (outG); sMix.snap (p.mix); first = false; }
        else       { sIn.setTarget (inG); sOut.setTarget (outG); sMix.setTarget (p.mix); }

        ratioIdx = std::clamp (p.ratioIdx, 0, 4);
        static constexpr float ratios[] = { 4.0f, 8.0f, 12.0f, 20.0f, 20.0f };
        static constexpr float knees[]  = { 8.0f, 6.0f, 4.5f, 3.0f, 2.0f };
        slope = 1.0f - 1.0f / ratios[ratioIdx];
        knee  = knees[ratioIdx];
        allMode = ratioIdx == 4;

        const double atk = std::clamp ((double) p.attackUs, 20.0, 800.0) * 1.0e-6;
        double rel = std::clamp ((double) p.releaseMs, 50.0, 1100.0) * 1.0e-3;
        if (allMode) rel *= 0.7;

        attackCoeff  = (float) std::exp (-1.0 / (atk * sr));
        releaseFast  = (float) std::exp (-1.0 / (rel * sr));
        releaseSlow  = (float) std::exp (-1.0 / (rel * 3.0 * sr));
    }

    // Processes stereo in place. `sink(const MeterFrame&)` is called every ~10 ms for the display.
    template <typename Sink>
    void process (float* L, float* R, int n, Sink&& sink) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const float dryL = L[i], dryR = R[i];
            const float inG = sIn.next(), outG = sOut.next(), mix = sMix.next();

            float l = dryL * inG, r = dryR * inG;

            // Linked peak detector
            const float det = std::max (std::abs (l), std::abs (r));
            const float target = staticCurve (20.0f * std::log10 (det + 1.0e-9f));

            if (target > env)
                env = target + (env - target) * attackCoeff;
            else
            {
                const float k = std::min (1.0f, env / 15.0f);   // heavier GR -> slower release
                const float rc = releaseFast + (releaseSlow - releaseFast) * k;
                env = target + (env - target) * rc;
            }

            const float gain = std::exp (-env * 0.11512925f);   // dB -> linear
            l *= gain; r *= gain;

            // FET colour: grows with gain reduction, stronger in ALL mode
            const float drive = 1.0f + std::min (env, 20.0f) * (allMode ? 0.05f : 0.02f);
            l = std::tanh (l * drive) / drive;
            r = std::tanh (r * drive) / drive;

            l *= outG; r *= outG;

            L[i] = dryL * (1.0f - mix) + l * mix;
            R[i] = dryR * (1.0f - mix) + r * mix;

            // Metering
            frame.inPeak  = std::max (frame.inPeak,  std::max (std::abs (dryL), std::abs (dryR)));
            frame.outPeak = std::max (frame.outPeak, std::max (std::abs (L[i]), std::abs (R[i])));
            frame.grDb    = std::max (frame.grDb, env);
            if (++frameCount >= samplesPerFrame)
            {
                sink (frame);
                frame = {}; frameCount = 0;
            }
        }
    }

    // Gain reduction (positive dB) for a detector level, exposed for testing / drawing.
    float staticCurve (float levelDb) const noexcept
    {
        const float over = levelDb - kThresholdDb;
        float gr;
        if (2.0f * over < -knee)                gr = 0.0f;
        else if (2.0f * std::abs (over) <= knee) gr = slope * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee);
        else                                     gr = slope * over;

        if (allMode)   // over-compression: output level falls as input keeps rising
            gr += 0.15f * std::max (0.0f, over - 6.0f);
        return gr;
    }

    static float dbToGain (float db) noexcept { return std::pow (10.0f, db / 20.0f); }

private:
    double sr = 44100.0;
    Smoother sIn, sOut, sMix;
    float env = 0.0f;
    float attackCoeff = 0.0f, releaseFast = 0.0f, releaseSlow = 0.0f;
    float slope = 0.75f, knee = 8.0f;
    int ratioIdx = 0;
    bool allMode = false, first = true;

    MeterFrame frame;
    int frameCount = 0, samplesPerFrame = 441;
};

} // namespace fet
