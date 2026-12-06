#include "Models.h"

namespace vq
{
namespace
{
ParamSpec floatP (const char* id, const char* name, const char* section, const char* label,
                  float mn, float mx, float def, float step, const char* unit = "")
{
    ParamSpec p; p.kind = ParamSpec::Float;
    p.id = id; p.name = name; p.section = section; p.label = label; p.unit = unit;
    p.min = mn; p.max = mx; p.def = def; p.step = step;
    return p;
}

ParamSpec choiceP (const char* id, const char* name, const char* section, const char* label,
                   juce::StringArray choices, int def)
{
    ParamSpec p; p.kind = ParamSpec::Choice;
    p.id = id; p.name = name; p.section = section; p.label = label;
    p.choices = choices; p.def = (float) def;
    return p;
}

ParamSpec toggleP (const char* id, const char* name, const char* section, const char* label, bool def = false)
{
    ParamSpec p; p.kind = ParamSpec::Toggle;
    p.id = id; p.name = name; p.section = section; p.label = label; p.def = def ? 1.0f : 0.0f;
    return p;
}

int idx (float v, int count) { return juce::jlimit (0, count - 1, (int) std::lround (v)); }

//==============================================================================
// PUNCH (API-style): proportional Q — gentle boosts are broad, big boosts get tighter.
class PunchModel : public EqModel
{
public:
    PunchModel() : EqModel (5) {}

    static constexpr double lowF[]  = { 30, 40, 50, 100, 200, 300, 400 };
    static constexpr double midF[]  = { 200, 400, 600, 800, 1500, 3000, 5000 };
    static constexpr double highF[] = { 2500, 5000, 7500, 10000, 12500, 15000, 20000 };

    static double propQ (double g) { return 0.45 + 0.11 * std::abs (g); }

    void compute (const float* v) override
    {
        for (int c = 0; c < 2; ++c)
        {
            const double t = kTolerance[c];

            const double lg = v[1];
            if (std::abs (lg) < 0.01) stages[0].identity (c);
            else if (v[2] > 0.5f)     stages[0].peak (c, fs, lowF[idx (v[0], 7)] * t, propQ (lg), lg);
            else                      stages[0].lowShelf (c, fs, lowF[idx (v[0], 7)] * t, 0.7 + 0.02 * std::abs (lg), lg);

            const double mg = v[4];
            if (std::abs (mg) < 0.01) stages[1].identity (c);
            else                      stages[1].peak (c, fs, midF[idx (v[3], 7)] * t, propQ (mg), mg);

            const double hg = v[6];
            if (std::abs (hg) < 0.01) stages[2].identity (c);
            else if (v[7] > 0.5f)     stages[2].peak (c, fs, highF[idx (v[5], 7)] * t, propQ (hg), hg);
            else                      stages[2].highShelf (c, fs, highF[idx (v[5], 7)] * t, 0.7 + 0.02 * std::abs (hg), hg);

            if (v[8] > 0.5f) { stages[3].highPass (c, fs, 50.0 * t, 0.707); stages[4].lowPass (c, fs, 15000.0 * t, 0.707); }
            else             { stages[3].identity (c); stages[4].identity (c); }
        }
    }
};

//==============================================================================
// BRIT (Neve-style): fixed console frequencies, resonant low shelf, 18 dB/oct high-pass.
class BritModel : public EqModel
{
public:
    BritModel() : EqModel (5) {}

    static constexpr double hpF[]  = { 0, 50, 80, 160, 300 };
    static constexpr double lowF[] = { 35, 60, 110, 220 };
    static constexpr double midF[] = { 360, 700, 1600, 3200, 4800, 7200 };

    void compute (const float* v) override
    {
        for (int c = 0; c < 2; ++c)
        {
            const double t = kTolerance[c];

            const int hp = idx (v[0], 5);
            if (hp == 0) { stages[0].identity (c); stages[1].identity (c); }
            else         { stages[0].onePoleHighPass (c, fs, hpF[hp] * t); stages[1].highPass (c, fs, hpF[hp] * t, 1.0); }

            const double lg = v[2];
            if (std::abs (lg) < 0.01) stages[2].identity (c);
            else                      stages[2].lowShelf (c, fs, lowF[idx (v[1], 4)] * t, 1.1, lg);   // Q>0.7 = the classic bump

            const double mg = v[4];
            if (std::abs (mg) < 0.01) stages[3].identity (c);
            else                      stages[3].peak (c, fs, midF[idx (v[3], 6)] * t, 0.6 + 0.035 * std::abs (mg), mg);

            const double hg = v[5];
            if (std::abs (hg) < 0.01) stages[4].identity (c);
            else                      stages[4].highShelf (c, fs, 12000.0 * t, 0.6, hg);
        }
    }
};

//==============================================================================
// TUBE (Pultec-style): separate boost and atten on the same low frequency.
// Boost is a resonant shelf; atten is a broader shelf that reaches higher, so using both
// gives the famous trick: big sub boost with a dip just above it (tight, not muddy).
class TubeModel : public EqModel
{
public:
    TubeModel() : EqModel (4) {}

    static constexpr double lowF[]   = { 20, 30, 60, 100 };
    static constexpr double highF[]  = { 3000, 4000, 5000, 8000, 10000, 12000, 16000 };
    static constexpr double attenF[] = { 5000, 10000, 20000 };

    void compute (const float* v) override
    {
        for (int c = 0; c < 2; ++c)
        {
            const double t = kTolerance[c];
            const double lf = lowF[idx (v[0], 4)] * t;

            if (v[1] < 0.01f) stages[0].identity (c);
            else              stages[0].lowShelf (c, fs, lf * 1.1, 1.25, 1.35 * v[1]);    // resonant boost, up to +13.5 dB

            if (v[2] < 0.01f) stages[1].identity (c);
            else              stages[1].lowShelf (c, fs, lf * 3.0, 0.45, -0.9 * v[2]);    // broad cut reaching higher -> the dip

            if (v[4] < 0.01f) stages[2].identity (c);
            else
            {
                const double q = 2.2 * std::pow (0.45 / 2.2, v[5] / 10.0);                // sharp -> broad
                stages[2].peak (c, fs, highF[idx (v[3], 7)] * t, q, 1.8 * v[4]);          // up to +18 dB
            }

            if (v[7] < 0.01f) stages[3].identity (c);
            else              stages[3].highShelf (c, fs, attenF[idx (v[6], 3)] * t, 0.5, -1.6 * v[7]);
        }
    }
};

} // namespace

//==============================================================================
ModelInfo makeModelInfo (int which)
{
    using juce::Colour;
    ModelInfo m;

    if (which == 0)
    {
        m.name = "PUNCH EQ";
        m.tagline = "discrete 3-band  /  proportional Q";
        m.saturation = SatType::Discrete;
        m.theme = { Colour (0xff23272e), Colour (0xff2e343d), Colour (0xff4aa3ff), Colour (0xff111214),
                    Colour (0xff3a6ea5), Colour (0xffffffff), Colour (0xffe8ecf1), Colour (0xff8a94a3),
                    Colour (0xff4aa3ff), 0 };
        m.params = {
            choiceP ("lf_freq", "Low Freq", "LOW", "FREQ", { "30", "40", "50", "100", "200", "300", "400" }, 3),
            floatP  ("lf_gain", "Low Gain", "LOW", "GAIN", -12.0f, 12.0f, 0.0f, 0.5f, "dB"),
            toggleP ("lf_peak", "Low Peak", "LOW", "PEAK"),
            choiceP ("mf_freq", "Mid Freq", "MID", "FREQ", { "200", "400", "600", "800", "1.5k", "3k", "5k" }, 3),
            floatP  ("mf_gain", "Mid Gain", "MID", "GAIN", -12.0f, 12.0f, 0.0f, 0.5f, "dB"),
            choiceP ("hf_freq", "High Freq", "HIGH", "FREQ", { "2.5k", "5k", "7.5k", "10k", "12.5k", "15k", "20k" }, 3),
            floatP  ("hf_gain", "High Gain", "HIGH", "GAIN", -12.0f, 12.0f, 0.0f, 0.5f, "dB"),
            toggleP ("hf_peak", "High Peak", "HIGH", "PEAK"),
            toggleP ("filter", "Band Filter", "MID", "FILTER"),
        };
        m.create = [] { return std::make_unique<PunchModel>(); };
    }
    else if (which == 1)
    {
        m.name = "BRIT EQ";
        m.tagline = "class-A console  /  transformer weight";
        m.saturation = SatType::ClassA;
        m.theme = { Colour (0xff3a4652), Colour (0xff45525f), Colour (0xffd64541), Colour (0xff6f7a85),
                    Colour (0xffa8b0b8), Colour (0xffd64541), Colour (0xffeef1f4), Colour (0xffaab4bf),
                    Colour (0xffff7a59), 1 };
        m.params = {
            choiceP ("hpf", "High Pass", "HPF", "FREQ", { "OFF", "50", "80", "160", "300" }, 0),
            choiceP ("lf_freq", "Low Freq", "LOW", "FREQ", { "35", "60", "110", "220" }, 2),
            floatP  ("lf_gain", "Low Gain", "LOW", "GAIN", -16.0f, 16.0f, 0.0f, 0.5f, "dB"),
            choiceP ("mf_freq", "Mid Freq", "MID", "FREQ", { "360", "700", "1.6k", "3.2k", "4.8k", "7.2k" }, 3),
            floatP  ("mf_gain", "Mid Gain", "MID", "GAIN", -18.0f, 18.0f, 0.0f, 0.5f, "dB"),
            floatP  ("hf_gain", "High Gain (12k)", "HIGH 12k", "GAIN", -16.0f, 16.0f, 0.0f, 0.5f, "dB"),
        };
        m.create = [] { return std::make_unique<BritModel>(); };
    }
    else
    {
        m.name = "TUBE EQ";
        m.tagline = "passive program EQ  /  valve make-up";
        m.saturation = SatType::Tube;
        m.theme = { Colour (0xff1f3347), Colour (0xff284057), Colour (0xffe8c170), Colour (0xff35373b),
                    Colour (0xff1c1d1f), Colour (0xfff2e6c9), Colour (0xfff2e6c9), Colour (0xff9fb1c2),
                    Colour (0xffe8c170), 2 };
        m.params = {
            choiceP ("lf_freq", "Low Freq", "LOW", "CPS", { "20", "30", "60", "100" }, 2),
            floatP  ("lf_boost", "Low Boost", "LOW", "BOOST", 0.0f, 10.0f, 0.0f, 0.1f),
            floatP  ("lf_atten", "Low Atten", "LOW", "ATTEN", 0.0f, 10.0f, 0.0f, 0.1f),
            choiceP ("hf_freq", "High Freq", "HIGH", "KCS", { "3k", "4k", "5k", "8k", "10k", "12k", "16k" }, 4),
            floatP  ("hf_boost", "High Boost", "HIGH", "BOOST", 0.0f, 10.0f, 0.0f, 0.1f),
            floatP  ("hf_bw", "Bandwidth", "HIGH", "WIDTH", 0.0f, 10.0f, 5.0f, 0.1f),
            choiceP ("hfa_freq", "Atten Freq", "AIR CUT", "KCS", { "5k", "10k", "20k" }, 1),
            floatP  ("hf_atten", "High Atten", "AIR CUT", "ATTEN", 0.0f, 10.0f, 0.0f, 0.1f),
        };
        m.create = [] { return std::make_unique<TubeModel>(); };
    }

    return m;
}

} // namespace vq
