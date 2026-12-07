#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>
#include "PluginProcessor.h"

namespace ui
{
const juce::Colour bg     { 0xff0d0e12 };
const juce::Colour panel  { 0xff161820 };
const juce::Colour plot   { 0xff0a0b0e };
const juce::Colour track  { 0xff2a2d37 };
const juce::Colour accent { 0xff4fe0ff };   // corrected pitch
const juce::Colour input  { 0xff8c94a3 };   // detected pitch
const juce::Colour harm1  { 0xffc08bff };
const juce::Colour harm2  { 0xffff8db4 };
const juce::Colour good   { 0xff40dd8a };
const juce::Colour text   { 0xffe8eaef };
const juce::Colour dim    { 0xff787f8c };
}

class TuneLookAndFeel : public juce::LookAndFeel_V4
{
public:
    TuneLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h,
                           float pos, float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
};

//==============================================================================
// Scrolling pitch display on a piano-roll grid: detected pitch, corrected pitch, harmonies
class PitchGraph : public juce::Component, private juce::Timer
{
public:
    explicit PitchGraph (SparkTuneProcessor&);
    ~PitchGraph() override;
    void paint (juce::Graphics&) override;

    tune::VocalTuner::Frame latest;   // newest frame (for the header readout)
    float latestAge = 1.0e9f;         // seconds since a voiced frame

private:
    void timerCallback() override;

    SparkTuneProcessor& proc;
    static constexpr int kHistory = 4096;
    std::vector<tune::VocalTuner::Frame> history, scratch;
    int writeIdx = 0;
    float centre = 60.0f;   // midi note at the vertical centre (follows the singer)
};

//==============================================================================
class SparkTuneEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SparkTuneEditor (SparkTuneProcessor&);
    ~SparkTuneEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void applyDetectedKey();

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    struct Combo
    {
        juce::ComboBox box;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
    };
    void setupKnob (Knob&, const char* id, const char* name);
    void setupCombo (Combo&, const char* id, const char* name);

    SparkTuneProcessor& proc;
    TuneLookAndFeel lnf;
    PitchGraph graph;

    Combo key, scale, harm1, harm2;
    Knob retune, humanize, vibrato, formant, transpose, mix, harmLevel, harmWidth;
    juce::TextButton learnButton { "DETECT KEY" }, useButton { "USE KEY" }, midiButton { "MIDI NOTES" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> learnAttachment, midiAttachment;
    juce::Label detectLabel, midiLabel;

    juce::Rectangle<int> correctionPanel, harmonyPanel, readoutArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SparkTuneEditor)
};
