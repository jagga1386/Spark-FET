#pragma once

// Spark Tune DSP: real-time monophonic pitch correction.
//   PitchDetector  - YIN on a decimated copy of the signal (cheap, robust for voice)
//   Scale helpers  - key/scale masks, nearest allowed note, diatonic harmony steps
//   KeyDetector    - pitch-class histogram vs Krumhansl key profiles
//   PsolaShifter   - TD-PSOLA with one analysis stream and several synthesis voices
//                    (lead + harmonies), formant shift by grain resampling
// No JUCE dependency so it can be tested on its own.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace tune
{
constexpr float kPi = 3.14159265358979f;

inline float midiFromHz (float hz) { return 69.0f + 12.0f * std::log2 (hz / 440.0f); }
inline float hzFromMidi (float m)  { return 440.0f * std::pow (2.0f, (m - 69.0f) / 12.0f); }

//==============================================================================
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void lowpass (double sr, double fc, double q)
    {
        const double w = 2.0 * 3.14159265358979 * fc / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        const double a0 = 1.0 + al;
        b0 = (float) ((1.0 - c) * 0.5 / a0); b1 = (float) ((1.0 - c) / a0); b2 = b0;
        a1 = (float) (-2.0 * c / a0); a2 = (float) ((1.0 - al) / a0);
    }
    void highpass (double sr, double fc, double q)
    {
        const double w = 2.0 * 3.14159265358979 * fc / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        const double a0 = 1.0 + al;
        b0 = (float) ((1.0 + c) * 0.5 / a0); b1 = (float) (-(1.0 + c) / a0); b2 = b0;
        a1 = (float) (-2.0 * c / a0); a2 = (float) ((1.0 - al) / a0);
    }
    float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0.0f; }
};

//==============================================================================
struct PitchResult
{
    bool voiced = false;
    float hz = 0.0f;
    float confidence = 0.0f;   // 1 - YIN aperiodicity
    float levelDb = -120.0f;
};

class PitchDetector
{
public:
    static constexpr int kWindow = 512;   // decimated samples analysed per estimate
    static constexpr int kHop = 32;       // decimated samples between estimates

    void prepare (double sampleRate, float minHz = 70.0f, float maxHz = 1100.0f)
    {
        sr = sampleRate;
        decim = std::max (1, (int) std::lround (sampleRate / 11025.0));
        dsr = sampleRate / decim;
        aa1.lowpass (sr, 0.4 * dsr * 0.5, 0.5412);   // 4th-order Butterworth below the new Nyquist
        aa2.lowpass (sr, 0.4 * dsr * 0.5, 1.3066);
        hp.highpass (sr, 50.0, 0.707);
        tauMin = std::max (2, (int) std::floor (dsr / maxHz));
        tauMax = std::min (kWindow / 2 - 2, (int) std::ceil (dsr / minHz));
        buf.assign (kWindow * 2, 0.0f);
        diff.assign ((size_t) tauMax + 2, 0.0f);
        reset();
    }

    void reset()
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        aa1.reset(); aa2.reset(); hp.reset();
        writePos = 0; phase = 0; hopCount = 0; last = {}; peakDb = -120.0f; prevHz = 0.0f; run = 0;
    }

    int getDecimation() const { return decim; }
    // Native samples between the newest input and the centre of the analysed window
    int getCentreDelay() const { return kWindow * decim / 2; }
    int hopInNativeSamples() const { return kHop * decim; }

    // Feed one native sample. Returns true when a new estimate is ready.
    bool push (float x)
    {
        const float y = aa2.process (aa1.process (hp.process (x)));
        if (++phase < decim) return false;
        phase = 0;
        buf[(size_t) writePos] = y;
        buf[(size_t) writePos + kWindow] = y;   // mirrored so the window is always contiguous
        writePos = (writePos + 1) % kWindow;
        if (++hopCount < kHop) return false;
        hopCount = 0;
        analyse();
        return true;
    }

    const PitchResult& result() const { return last; }

private:
    void analyse()
    {
        const float* x = buf.data() + writePos;   // oldest..newest, kWindow samples
        float energy = 0.0f;
        for (int i = 0; i < kWindow; ++i) energy += x[i] * x[i];
        const float rms = std::sqrt (energy / kWindow);
        last.levelDb = rms > 1.0e-6f ? 20.0f * std::log10 (rms) : -120.0f;

        const int n = kWindow - tauMax;
        diff[0] = 1.0f;
        float running = 0.0f;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            float d = 0.0f;
            for (int j = 0; j < n; ++j)
            {
                const float e = x[j] - x[j + tau];
                d += e * e;
            }
            running += d;
            diff[(size_t) tau] = running > 0.0f ? d * (float) tau / running : 1.0f;   // CMNDF
        }

        int best = -1;
        for (int tau = tauMin; tau <= tauMax; ++tau)
        {
            if (diff[(size_t) tau] < kThreshold)
            {
                while (tau + 1 <= tauMax && diff[(size_t) tau + 1] < diff[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        }
        if (best < 0)
        {
            best = tauMin;
            for (int tau = tauMin + 1; tau <= tauMax; ++tau)
                if (diff[(size_t) tau] < diff[(size_t) best]) best = tau;
        }

        float t = (float) best;
        if (best > 1 && best < tauMax)
        {
            const float a = diff[(size_t) best - 1], b = diff[(size_t) best], c = diff[(size_t) best + 1];
            const float den = a - 2.0f * b + c;
            if (std::abs (den) > 1.0e-9f) t += 0.5f * (a - c) / den;
        }

        const float aperiodic = diff[(size_t) best];
        last.confidence = std::clamp (1.0f - aperiodic, 0.0f, 1.0f);
        last.hz = (float) dsr / t;
        // relative gate: ignore tails / bleed well below the recent singing level
        peakDb = std::max (last.levelDb, peakDb - 20.0f * (float) (kHop / dsr));
        const bool raw = aperiodic < kVoicedLimit && last.levelDb > -55.0f && last.levelDb > peakDb - 24.0f
                         && best > tauMin && best < tauMax;

        // Debounce: a note must hold a steady pitch for a few frames before it counts,
        // so short blips (filter/reverb ringing, plosives) are ignored.
        const float semis = std::abs (12.0f * std::log2 (last.hz / std::max (1.0f, prevHz)));
        if (! raw) run = 0;
        else if (run > 0 && semis > 3.0f && run < 3) run = 1;
        else ++run;
        prevHz = last.hz;
        last.voiced = raw && run >= 3;
    }

    static constexpr float kThreshold = 0.12f, kVoicedLimit = 0.3f;
    double sr = 44100.0, dsr = 11025.0;
    int decim = 4, tauMin = 10, tauMax = 160;
    Biquad aa1, aa2, hp;
    std::vector<float> buf, diff;
    int writePos = 0, phase = 0, hopCount = 0;
    PitchResult last;
    float peakDb = -120.0f, prevHz = 0.0f;
    int run = 0;
};

//==============================================================================
// Scales as 12-bit masks (bit 0 = root)
enum ScaleType { Chromatic = 0, Major, Minor, HarmonicMinor, MajorPentatonic, MinorPentatonic, Blues, Dorian, NumScales };

inline const char* scaleName (int s)
{
    static const char* names[] = { "Chromatic", "Major", "Minor", "Harmonic Minor", "Major Pentatonic",
                                   "Minor Pentatonic", "Blues", "Dorian" };
    return names[std::clamp (s, 0, NumScales - 1)];
}

inline uint16_t scaleIntervals (int s)
{
    auto m = [] (std::initializer_list<int> notes) { uint16_t r = 0; for (int n : notes) r |= (uint16_t) (1u << n); return r; };
    switch (s)
    {
        case Major:           return m ({ 0, 2, 4, 5, 7, 9, 11 });
        case Minor:           return m ({ 0, 2, 3, 5, 7, 8, 10 });
        case HarmonicMinor:   return m ({ 0, 2, 3, 5, 7, 8, 11 });
        case MajorPentatonic: return m ({ 0, 2, 4, 7, 9 });
        case MinorPentatonic: return m ({ 0, 3, 5, 7, 10 });
        case Blues:           return m ({ 0, 3, 5, 6, 7, 10 });
        case Dorian:          return m ({ 0, 2, 3, 5, 7, 9, 10 });
        default:              return 0x0FFF;
    }
}

// Pitch-class mask (bit n = pitch class n allowed) for a key and scale
inline uint16_t scaleMask (int key, int scale)
{
    const uint16_t iv = scaleIntervals (scale);
    uint16_t mask = 0;
    for (int i = 0; i < 12; ++i)
        if (iv & (1u << i)) mask |= (uint16_t) (1u << ((key + i) % 12));
    return mask;
}

inline bool allowed (uint16_t mask, int note) { return (mask >> (((note % 12) + 12) % 12)) & 1u; }

// Nearest allowed note to a (fractional) MIDI pitch. Keeps 'current' unless the pitch
// moves clearly past the midpoint, so held notes don't flicker between targets.
inline int nearestNote (uint16_t mask, float midi, int current, float hysteresis = 0.15f)
{
    if (mask == 0) mask = 0x0FFF;
    const int centre = (int) std::lround (midi);
    int best = centre;
    float bestDist = 1.0e9f;
    for (int d = -6; d <= 6; ++d)
    {
        const int n = centre + d;
        const float dist = std::abs ((float) n - midi);
        if (allowed (mask, n) && dist < bestDist) { best = n; bestDist = dist; }
    }
    // stay on the current note until the pitch is clearly past the midpoint
    if (current >= 0 && current != best && allowed (mask, current))
    {
        const float dc = std::abs ((float) current - midi);
        if (dc < bestDist + hysteresis * 2.0f && dc < 1.0f) return current;
    }
    return best;
}

// Move 'steps' scale degrees from an allowed note (steps can be negative)
inline int scaleStep (uint16_t mask, int note, int steps)
{
    if (mask == 0) mask = 0x0FFF;
    int n = note;
    const int dir = steps > 0 ? 1 : -1;
    for (int s = 0; s != steps; s += dir)
    {
        int guard = 0;
        do { n += dir; } while (! allowed (mask, n) && ++guard < 12);
    }
    return n;
}

//==============================================================================
// Harmony intervals offered for the two harmony voices
struct HarmonyInterval { const char* name; int degrees; int chromatic; };

inline const HarmonyInterval& harmonyInterval (int index)
{
    static const HarmonyInterval list[] = {
        { "Off", 0, 0 },
        { "3rd Up", 2, 4 },  { "4th Up", 3, 5 },  { "5th Up", 4, 7 },  { "6th Up", 5, 9 },  { "Oct Up", 7, 12 },
        { "3rd Down", -2, -3 }, { "4th Down", -3, -5 }, { "5th Down", -4, -7 }, { "6th Down", -5, -8 }, { "Oct Down", -7, -12 },
    };
    return list[std::clamp (index, 0, (int) (sizeof (list) / sizeof (list[0])) - 1)];
}
constexpr int kNumHarmonyIntervals = 11;

inline int harmonyNote (uint16_t mask, int note, int intervalIndex, bool chromaticScale)
{
    const auto& h = harmonyInterval (intervalIndex);
    if (h.degrees == 0) return note;
    if (std::abs (h.chromatic) == 12) return note + h.chromatic;
    if (chromaticScale || mask == 0x0FFF) return note + h.chromatic;
    return scaleStep (mask, note, h.degrees);
}

//==============================================================================
class KeyDetector
{
public:
    void reset() { hist.fill (0.0); }

    void add (float midi, float weight)
    {
        const int pc = (((int) std::lround (midi)) % 12 + 12) % 12;
        hist[(size_t) pc] += weight;
    }

    double total() const { double t = 0; for (double h : hist) t += h; return t; }

    // Returns key (0..11), scale (Major or Minor) and a 0..1 confidence
    void estimate (int& key, int& scale, float& confidence) const
    {
        static const double maj[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
        static const double min[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
        double best = -2.0, second = -2.0;
        key = 0; scale = Major;
        for (int k = 0; k < 12; ++k)
            for (int s = 0; s < 2; ++s)
            {
                const double* prof = s == 0 ? maj : min;
                double mx = 0, my = 0;
                for (int i = 0; i < 12; ++i) { mx += hist[(size_t) i]; my += prof[(i - k + 12) % 12]; }
                mx /= 12; my /= 12;
                double sxy = 0, sxx = 0, syy = 0;
                for (int i = 0; i < 12; ++i)
                {
                    const double dx = hist[(size_t) i] - mx, dy = prof[(i - k + 12) % 12] - my;
                    sxy += dx * dy; sxx += dx * dx; syy += dy * dy;
                }
                const double r = sxx > 0 && syy > 0 ? sxy / std::sqrt (sxx * syy) : 0.0;
                if (r > best) { second = best; best = r; key = k; scale = s == 0 ? Major : Minor; }
                else if (r > second) second = r;
            }
        confidence = (float) std::clamp ((best - second) * 4.0 + std::max (0.0, best) * 0.5, 0.0, 1.0);
    }

private:
    std::array<double, 12> hist {};
};

//==============================================================================
// TD-PSOLA. Analysis marks are placed one period apart on the delayed input; each
// synthesis voice places grains (Hann, two periods long) at its own spacing
// period/ratio. Grains are resampled by the formant factor to move formants.
class PsolaShifter
{
public:
    static constexpr int kVoices = 3;   // 0 = lead, 1/2 = harmonies

    struct MarkInfo
    {
        int64_t pos = 0;     // input sample index of the grain centre
        int period = 256;    // samples (grain half-length)
        float periodF = 256.0f;   // exact period, used for synthesis spacing
        bool voiced = false;
        float ratio[kVoices] {};   // pitch ratio per voice at this mark
        float gain[kVoices] {};
        float formant = 1.0f;
    };

    // analysisDelay: how far behind the newest input the control data refers to
    void prepare (double sampleRate, int analysisDelay, float minHz = 70.0f)
    {
        sr = sampleRate;
        maxPeriod = (int) std::ceil (sampleRate / minHz);
        unvoicedPeriod = (int) std::lround (sampleRate * 0.005);
        latency = analysisDelay + 2 * maxPeriod + 64;
        size = 1;
        while (size < 8 * maxPeriod + 8192) size <<= 1;
        input.assign ((size_t) size, 0.0f);
        for (auto& o : output) o.assign ((size_t) size, 0.0f);
        marks.assign (kMarks, {});
        controls.assign (kControls, {});
        reset();
    }

    void reset()
    {
        std::fill (input.begin(), input.end(), 0.0f);
        for (auto& o : output) std::fill (o.begin(), o.end(), 0.0f);
        now = 0;
        markCount = 0;
        controlCount = 0;
        ctlIdx = 0;
        nextMarkPos = 0;
        markFrac = 0.0f;
        for (int v = 0; v < kVoices; ++v) { synthPos[v] = latency; searchIdx[v] = 0; }
    }

    int getLatency() const { return latency; }

    // Current analysis state, set by the caller before pushing samples
    struct Control
    {
        bool voiced = false;
        float periodSamples = 256.0f;
        float ratio[kVoices] { 1.0f, 1.0f, 1.0f };
        float gain[kVoices] { 1.0f, 0.0f, 0.0f };
        float formant = 1.0f;   // >1 moves formants up
    } control;

    // Store the current 'control' as describing input position 'time' (absolute samples).
    // Marks are only placed where control data exists, so pitch and grains line up.
    void pushControl (int64_t time)
    {
        auto& c = controls[(size_t) (controlCount % kControls)];
        c.time = time;
        c.c = control;
        ++controlCount;
    }

    // Process one block. 'in' is mono; outputs per voice (already delayed by latency).
    void process (const float* in, float* const* out, int n)
    {
        for (int i = 0; i < n; ++i)
            input[(size_t) ((now + i) & (size - 1))] = in[i];
        now += n;

        createMarks();
        for (int v = 0; v < kVoices; ++v)
            synthesise (v);

        // Output for samples [now - n, now) delayed by latency
        for (int v = 0; v < kVoices; ++v)
        {
            auto& o = output[(size_t) v];
            for (int i = 0; i < n; ++i)
            {
                const size_t idx = (size_t) ((now - n + i) & (size - 1));
                out[v][i] = o[idx];
                o[idx] = 0.0f;
            }
        }
    }

private:
    void createMarks()
    {
        if (controlCount == 0) return;
        const int64_t latestControl = controls[(size_t) ((controlCount - 1) % kControls)].time;
        while (true)
        {
            // control point nearest to the next mark position
            const int64_t first = std::max<int64_t> (0, controlCount - kControls + 1);
            ctlIdx = std::max (ctlIdx, first);
            while (ctlIdx + 1 < controlCount && controls[(size_t) ((ctlIdx + 1) % kControls)].time <= nextMarkPos) ++ctlIdx;
            const Control& c = controls[(size_t) (ctlIdx % kControls)].c;

            const float periodF = c.voiced ? std::clamp (c.periodSamples, 16.0f, (float) maxPeriod)
                                           : (float) unvoicedPeriod;
            const int period = (int) std::lround (periodF);
            // need control data up to the grain centre and input up to its end
            if (nextMarkPos > latestControl || nextMarkPos + period > now) break;
            auto& m = marks[(size_t) (markCount % kMarks)];
            m.pos = nextMarkPos;
            m.period = period;
            m.periodF = periodF;
            m.voiced = c.voiced;
            m.formant = c.formant;
            for (int v = 0; v < kVoices; ++v) { m.ratio[v] = c.ratio[v]; m.gain[v] = c.gain[v]; }
            ++markCount;
            markFrac += periodF;
            const int step = (int) markFrac;
            markFrac -= (float) step;
            nextMarkPos += step;
        }
    }

    // Index of the analysis mark nearest to input position p (marks are increasing)
    int64_t nearestMark (int v, int64_t p)
    {
        const int64_t first = std::max<int64_t> (0, markCount - kMarks + 1);
        int64_t k = std::clamp (searchIdx[v], first, std::max<int64_t> (first, markCount - 1));
        while (k + 1 < markCount && marks[(size_t) ((k + 1) % kMarks)].pos <= p) ++k;
        if (k + 1 < markCount)
        {
            const auto& a = marks[(size_t) (k % kMarks)];
            const auto& b = marks[(size_t) ((k + 1) % kMarks)];
            if (std::abs (b.pos - p) < std::abs (a.pos - p)) ++k;
        }
        searchIdx[v] = k;
        return k;
    }

    void synthesise (int v)
    {
        if (markCount == 0) return;
        auto& o = output[(size_t) v];
        // Grains centred at synthPos cover [s - T, s + T]; place them while they still
        // land in the future part of the output buffer.
        while (true)
        {
            const int64_t s = synthPos[v];
            const int64_t p = s - latency;   // corresponding input position
            const int64_t k = nearestMark (v, p);
            const auto& m = marks[(size_t) (k % kMarks)];
            if (s - m.period >= now) break;          // not needed for this block yet
            if (m.pos + m.period > now) break;       // grain input not available yet (never with this latency)

            const float ratio = std::clamp (m.voiced ? m.ratio[v] : 1.0f, 0.25f, 4.0f);
            const float g = m.gain[v];
            const float fmt = m.voiced ? m.formant : 1.0f;
            const int T = m.period;

            // Unvoiced sound (consonants, breaths) is copied straight through, grain for
            // grain, so it stays time-aligned with the original.
            const int64_t centre = m.voiced ? m.pos : p;

            if (g > 1.0e-4f)
            {
                // grain length in output: 2T / fmt, reading 2T input samples
                const int half = std::max (4, (int) std::lround ((float) T / fmt));
                const float norm = g * std::min (1.0f, 1.0f / std::sqrt (std::max (ratio / fmt, 1.0e-3f)));
                for (int j = -half; j <= half; ++j)
                {
                    const float w = 0.5f + 0.5f * std::cos (kPi * (float) j / (float) half);
                    const float srcOff = (float) j * fmt;
                    const float fp = (float) centre + srcOff;
                    const int64_t i0 = (int64_t) std::floor (fp);
                    const float fr = fp - (float) i0;
                    const float a = input[(size_t) (i0 & (size - 1))], b = input[(size_t) ((i0 + 1) & (size - 1))];
                    o[(size_t) ((s + j) & (size - 1))] += w * norm * (a + (b - a) * fr);
                }
            }
            const float hop = m.periodF / ratio;
            synthFrac[v] += hop;
            const int step = std::max (1, (int) synthFrac[v]);
            synthFrac[v] -= (float) step;
            synthPos[v] += step;
        }
    }

    struct ControlPoint { int64_t time = 0; Control c; };
    static constexpr int kMarks = 4096, kControls = 1024;
    std::vector<ControlPoint> controls;
    int64_t controlCount = 0, ctlIdx = 0;
    double sr = 44100.0;
    int maxPeriod = 630, unvoicedPeriod = 220, latency = 1324, size = 16384;
    std::vector<float> input;
    std::array<std::vector<float>, kVoices> output;
    std::vector<MarkInfo> marks;
    int64_t now = 0, markCount = 0, nextMarkPos = 0;
    int64_t synthPos[kVoices] {}, searchIdx[kVoices] {};
    float synthFrac[kVoices] {};
    float markFrac = 0.0f;
};

//==============================================================================
// Ties detection, note targeting and the shifter together.
class VocalTuner
{
public:
    struct Settings
    {
        int key = 0, scale = Major;
        float retuneMs = 20.0f;    // 0 = hard tune
        float humanize = 0.0f;     // 0..1: slower retune on sustained notes
        float vibrato = 0.0f;      // 0..1: keep natural vibrato / drift
        float formantSemis = 0.0f; // -4..+4
        float transpose = 0.0f;    // semitones
        int harm1 = 0, harm2 = 0;  // harmony interval indices
        float harmLevel = 0.7f;
        uint16_t midiMask = 0;     // non-zero: held MIDI pitch classes override the scale
        bool learnKey = false;
    };

    struct Frame   // for the display
    {
        float inMidi = -1.0f;     // detected (−1 = unvoiced)
        float outMidi = -1.0f;    // after correction
        int target = -1;
        float h1 = -1.0f, h2 = -1.0f;
        float cents = 0.0f;       // input relative to its target note
    };

    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        detector.prepare (sampleRate);
        shifter.prepare (sampleRate, detector.getCentreDelay());
        mono.assign ((size_t) std::max (1, maxBlock), 0.0f);
        for (auto& vo : voiceOut) vo.assign ((size_t) std::max (1, maxBlock), 0.0f);
        hopSeconds = (float) detector.hopInNativeSamples() / (float) sampleRate;
        reset();
    }

    void reset()
    {
        detector.reset();
        shifter.reset();
        correction = 0.0f; smoothMidi = -1.0f; target = -1; heldTime = 0.0f;
        voicedGain = 0.0f; pendingCount = pendingRead = 0; total = 0;
    }

    int getLatency() const { return shifter.getLatency(); }
    KeyDetector keys;
    Settings settings;

    // Process 'n' mono samples into lead + harmony outputs.
    void process (const float* in, int n)
    {
        int done = 0;
        while (done < n)
        {
            // run detection sample by sample, flushing the shifter at each estimate
            int i = done;
            bool fresh = false;
            for (; i < n; ++i)
                if (detector.push (in[i])) { ++i; fresh = true; break; }

            float* outs[PsolaShifter::kVoices];
            for (int v = 0; v < PsolaShifter::kVoices; ++v) outs[v] = voiceOut[(size_t) v].data() + done;
            shifter.process (in + done, outs, i - done);
            total += i - done;
            done = i;
            if (fresh)
            {
                update();
                shifter.pushControl (total - detector.getCentreDelay());
            }
        }
    }

    const float* voice (int v) const { return voiceOut[(size_t) v].data(); }

    // Display frames produced since the last call, oldest first
    bool popFrame (Frame& f)
    {
        if (pendingRead >= pendingCount) { pendingRead = pendingCount = 0; return false; }
        f = pending[(size_t) pendingRead++];
        return true;
    }
    const Frame& lastFrame() const { return frame; }

private:
    void update()
    {
        const auto& r = detector.result();
        const auto& s = settings;
        const float a = hopSeconds;

        const bool voiced = r.voiced;
        uint16_t mask = s.midiMask != 0 ? s.midiMask : scaleMask (s.key, s.scale);
        const bool chromatic = s.midiMask == 0 && s.scale == Chromatic;

        Frame f;
        if (voiced)
        {
            const float midi = midiFromHz (r.hz);
            if (s.learnKey) keys.add (midi, a * r.confidence);

            // slow-moving pitch (vibrato removed) for the "natural vibrato" control
            if (smoothMidi < 0.0f || std::abs (midi - smoothMidi) > 1.5f) smoothMidi = midi;
            smoothMidi += (midi - smoothMidi) * (1.0f - std::exp (-a / 0.18f));
            const float basis = midi + (smoothMidi - midi) * s.vibrato;

            const int newTarget = nearestNote (mask, basis, target);
            if (newTarget != target) { target = newTarget; heldTime = 0.0f; }
            else heldTime += a;

            float desired = (float) target - basis;
            // humanize: sustained notes get a gentler retune
            const float hold = std::min (1.0f, heldTime / 0.3f);
            const float tauMs = s.retuneMs + s.humanize * hold * (60.0f + 2.0f * s.retuneMs);
            const float coeff = tauMs < 0.5f ? 1.0f : 1.0f - std::exp (-a * 1000.0f / tauMs);
            if (! wasVoiced) correction = tauMs < 0.5f ? desired : correction;
            correction += (desired - correction) * coeff;

            const float leadShift = correction + s.transpose;
            const float outMidi = midi + leadShift;
            const float h1n = s.harm1 > 0 ? (float) harmonyNote (mask, target, s.harm1, chromatic) - (float) target : 0.0f;
            const float h2n = s.harm2 > 0 ? (float) harmonyNote (mask, target, s.harm2, chromatic) - (float) target : 0.0f;

            auto& c = shifter.control;
            c.voiced = true;
            c.periodSamples = (float) (sr / r.hz);
            c.ratio[0] = std::pow (2.0f, leadShift / 12.0f);
            c.ratio[1] = std::pow (2.0f, (leadShift + h1n) / 12.0f);
            c.ratio[2] = std::pow (2.0f, (leadShift + h2n) / 12.0f);

            f.cents = (midi - (float) target) * 100.0f;
            f.inMidi = midi; f.outMidi = outMidi; f.target = target + (int) std::lround (s.transpose);
            f.h1 = s.harm1 > 0 ? outMidi + h1n : -1.0f;
            f.h2 = s.harm2 > 0 ? outMidi + h2n : -1.0f;
        }
        else
        {
            shifter.control.voiced = false;
            heldTime = 0.0f;
        }
        wasVoiced = voiced;

        // Harmonies only sing on voiced sound (no doubled consonants / breaths)
        voicedGain += ((voiced ? 1.0f : 0.0f) - voicedGain) * (1.0f - std::exp (-a / 0.02f));
        auto& c = shifter.control;
        c.gain[0] = 1.0f;
        c.gain[1] = s.harm1 > 0 ? s.harmLevel * voicedGain : 0.0f;
        c.gain[2] = s.harm2 > 0 ? s.harmLevel * voicedGain : 0.0f;
        c.formant = std::pow (2.0f, s.formantSemis / 12.0f);

        frame = f;
        if (pendingCount < (int) pending.size()) pending[(size_t) pendingCount++] = f;
    }

    double sr = 44100.0;
    PitchDetector detector;
    PsolaShifter shifter;
    std::vector<float> mono;
    std::array<std::vector<float>, PsolaShifter::kVoices> voiceOut;
    float hopSeconds = 0.003f;
    float correction = 0.0f, smoothMidi = -1.0f, heldTime = 0.0f, voicedGain = 0.0f;
    int target = -1;
    int64_t total = 0;
    bool wasVoiced = false;
    Frame frame;
    std::array<Frame, 64> pending {};
    int pendingCount = 0, pendingRead = 0;
};
} // namespace tune
