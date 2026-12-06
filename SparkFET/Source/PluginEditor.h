#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>
#include "PluginProcessor.h"

namespace ui
{
const juce::Colour bg     { 0xff111214 };
const juce::Colour panel  { 0xff1a1c20 };
const juce::Colour plotBg { 0xff0c0d0f };
const juce::Colour track  { 0xff2c2f35 };
const juce::Colour accent { 0xffff9f43 };   // output / knobs
const juce::Colour input  { 0xff9aa7b8 };
const juce::Colour gr     { 0xffff4d5e };
const juce::Colour text   { 0xffe6e8eb };
const juce::Colour dim    { 0xff7a8089 };
}

//==============================================================================
class FetLookAndFeel : public juce::LookAndFeel_V4
{
public:
    FetLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h,
                           float pos, float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;
};

//==============================================================================
// Scrolling peak history (input vs output) with a gain-reduction curve,
// plus IN / GR / OUT meters with peak hold. Click the meters to reset the holds.
class PeakVisualizer : public juce::Component, private juce::Timer
{
public:
    explicit PeakVisualizer (SparkFetProcessor&);
    ~PeakVisualizer() override;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void resetHolds();
    void drawGraph (juce::Graphics&, juce::Rectangle<float>);
    void drawMeters (juce::Graphics&, juce::Rectangle<float>);

    SparkFetProcessor& proc;

    static constexpr int kHistory = 500;   // 5 seconds at 100 frames/s
    std::vector<fet::MeterFrame> history, scratch;
    int writeIdx = 0;

    float inDb = -100.0f, outDb = -100.0f, grBar = 0.0f;
    float inHold = -100.0f, outHold = -100.0f, grHold = 0.0f;
    juce::Rectangle<float> meterArea;
};

//==============================================================================
class SparkFetEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SparkFetEditor (SparkFetProcessor&);
    ~SparkFetEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setRatio (int index);

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    SparkFetProcessor& proc;
    FetLookAndFeel lnf;
    PeakVisualizer visualizer;
    Knob knobs[5];
    juce::TextButton ratioButtons[5];
    juce::Label ratioLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SparkFetEditor)
};
