#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"

//==============================================================================
class VintageLookAndFeel : public juce::LookAndFeel_V4
{
public:
    explicit VintageLookAndFeel (const vq::Theme&);
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h,
                           float pos, float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;

private:
    vq::Theme t;
};

//==============================================================================
// Draws the EQ's frequency response from the current parameter values.
class ResponseCurve : public juce::Component, private juce::Timer
{
public:
    explicit ResponseCurve (VintageEqProcessor&);
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;

    // Live analyzer: FFT of the latest input/output samples, drawn behind the curve
    struct Spectrum
    {
        std::vector<float> db;   // smoothed level per display point
        int lastPos = -1;
    };
    void analyse (const ScopeBuffer&, Spectrum&);

    static constexpr int kFftOrder = 12, kFftSize = 1 << kFftOrder, kPoints = 240;
    juce::dsp::FFT fft { kFftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) kFftSize, juce::dsp::WindowingFunction<float>::hann, false };
    std::vector<float> fftData;
    Spectrum pre, post;

    VintageEqProcessor& proc;
    std::unique_ptr<vq::EqModel> model;
    std::vector<float> values, last;
};

//==============================================================================
class VintageEqEditor : public juce::AudioProcessorEditor
{
public:
    explicit VintageEqEditor (VintageEqProcessor&);
    ~VintageEqEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Control
    {
        juce::String section, label;
        bool isToggle = false, isChoice = false;
        juce::Slider slider;
        juce::TextButton button;
        juce::Label caption;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sliderAttachment;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> buttonAttachment;
    };

    void addControl (const juce::String& id, const juce::String& section, const juce::String& label,
                     bool isToggle, bool isChoice);
    int columnHeight (const juce::String& section) const;

    static constexpr int kHeader = 62, kCurve = 170, kColW = 118, kGap = 10, kMargin = 22;
    static constexpr int kKnobH = 112, kToggleH = 42, kSectionLabelH = 30;

    VintageEqProcessor& proc;
    VintageLookAndFeel lnf;
    ResponseCurve curve;
    std::vector<std::unique_ptr<Control>> controls;
    juce::StringArray sections;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VintageEqEditor)
};
