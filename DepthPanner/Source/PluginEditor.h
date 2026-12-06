#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace ui
{
const juce::Colour bg        { 0xff0f141a };
const juce::Colour panel     { 0xff161d26 };
const juce::Colour track     { 0xff2a3442 };
const juce::Colour accent    { 0xff4fd1c5 };
const juce::Colour accentBack{ 0xff7f8cff };
const juce::Colour text      { 0xffd8e0ea };
const juce::Colour dim       { 0xff6b7a8c };
}

//==============================================================================
class DepthLookAndFeel : public juce::LookAndFeel_V4
{
public:
    DepthLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h,
                           float pos, float startAngle, float endAngle, juce::Slider&) override;
};

//==============================================================================
// Top-down XY pad: X = pan (L/R), Y = depth (front at top, back at bottom).
class DepthPad : public juce::Component, private juce::Timer
{
public:
    explicit DepthPad (juce::AudioProcessorValueTreeState& state);
    ~DepthPad() override;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    juce::Rectangle<float> padArea() const;
    void setFromMouse (juce::Point<float>);

    juce::RangedAudioParameter* panParam = nullptr;
    juce::RangedAudioParameter* depthParam = nullptr;
    float lastPan = -1.0f, lastDepth = -1.0f;
    bool dragging = false;
};

//==============================================================================
class DepthPannerEditor : public juce::AudioProcessorEditor
{
public:
    explicit DepthPannerEditor (DepthPannerProcessor&);
    ~DepthPannerEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    DepthPannerProcessor& proc;
    DepthLookAndFeel lnf;
    DepthPad pad;
    Knob knobs[5];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DepthPannerEditor)
};
