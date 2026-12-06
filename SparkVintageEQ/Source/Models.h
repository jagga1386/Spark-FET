#pragma once

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>
#include <functional>
#include <memory>
#include <vector>
#include "Biquad.h"
#include "Saturator.h"

namespace vq
{
//==============================================================================
struct ParamSpec
{
    enum Kind { Float, Choice, Toggle };

    Kind kind = Float;
    juce::String id, name, section, label, unit;
    float min = 0.0f, max = 1.0f, def = 0.0f, step = 0.01f;
    juce::StringArray choices;   // Choice: display text
};

struct Theme
{
    juce::Colour bg, panel, accent, knobBody, knobCap, pointer, text, dim, curve;
    int knobStyle = 0;   // 0 = skirted (Punch), 1 = grey console (Brit), 2 = chicken-head (Tube)
};

//==============================================================================
// An EQ model: a chain of biquads whose coefficients are computed from parameter values.
class EqModel
{
public:
    virtual ~EqModel() = default;

    void setSampleRate (double s) { fs = s; }
    void reset() { for (auto& b : stages) b.reset(); }

    // v[i] = current value of the model's i-th parameter (Choice = index, Toggle = 0/1)
    virtual void compute (const float* v) = 0;

    void process (float* L, float* R, int n) noexcept
    {
        for (auto& st : stages)
            for (int i = 0; i < n; ++i)
            {
                L[i] = st.process (L[i], 0);
                R[i] = st.process (R[i], 1);
            }
    }

    double magnitudeDb (double f) const
    {
        double sum = 0.0;
        for (auto& st : stages) sum += st.magnitudeDb (f, fs);
        return sum;
    }

protected:
    explicit EqModel (int numStages) : stages ((size_t) numStages) {}

    static constexpr double kTolerance[2] = { 1.0, 1.012 };   // R channel is ~1% "off", like real hardware
    double fs = 96000.0;
    std::vector<Biquad> stages;
};

//==============================================================================
struct ModelInfo
{
    juce::String name, tagline;
    SatType saturation = SatType::Discrete;
    Theme theme;
    std::vector<ParamSpec> params;
    std::function<std::unique_ptr<EqModel>()> create;
};

ModelInfo makeModelInfo (int which);   // 0 = Punch, 1 = Brit, 2 = Tube

} // namespace vq
