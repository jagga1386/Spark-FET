#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>
#include "PluginProcessor.h"

namespace ui
{
const juce::Colour bg     { 0xff0f1115 };
const juce::Colour panel  { 0xff171a20 };
const juce::Colour plot   { 0xff0b0d10 };
const juce::Colour track  { 0xff2a2f38 };
const juce::Colour accent { 0xff3dd6c6 };
const juce::Colour refCol { 0xffc9b6ff };
const juce::Colour good   { 0xff3ddc84 };
const juce::Colour warn   { 0xffffb84d };
const juce::Colour bad    { 0xffff5566 };
const juce::Colour text   { 0xffe7eaee };
const juce::Colour dim    { 0xff7d8591 };
}

struct Verdict
{
    juce::Colour loudColour, peakColour;
    juce::String loudText, peakText, hint;
    bool canMatch = false;
    float matchDelta = 0.0f;
};

//==============================================================================
class MasterLookAndFeel : public juce::LookAndFeel_V4
{
public:
    MasterLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h,
                           float pos, float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;
};

//==============================================================================
class ReadoutPanel : public juce::Component
{
public:
    explicit ReadoutPanel (MasterCheckProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    Verdict verdict;

private:
    MasterCheckProcessor& proc;
};

class HistoryGraph : public juce::Component
{
public:
    explicit HistoryGraph (MasterCheckProcessor& p);
    void addFrames (const HistoryFrame* f, int n);
    void paint (juce::Graphics&) override;

private:
    MasterCheckProcessor& proc;
    static constexpr int kFrames = 600;   // 60 seconds
    std::vector<HistoryFrame> ring;
    int writeIdx = 0;
};

class PeakBars : public juce::Component
{
public:
    explicit PeakBars (MasterCheckProcessor& p) : proc (p) {}
    void update();
    void paint (juce::Graphics&) override;

private:
    MasterCheckProcessor& proc;
    float tpDisplay = -60.0f, grDisplay = 0.0f;
};

// Reference name, stats and status (buttons are laid over it by the editor)
class ReferenceInfo : public juce::Component
{
public:
    explicit ReferenceInfo (MasterCheckProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    bool dragHover = false;

private:
    MasterCheckProcessor& proc;
};

// Tonal balance: reference vs your mix, plus the match-EQ curve
class SpectrumCompare : public juce::Component
{
public:
    explicit SpectrumCompare (MasterCheckProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;

private:
    MasterCheckProcessor& proc;
};

//==============================================================================
class MasterCheckEditor : public juce::AudioProcessorEditor,
                          public juce::FileDragAndDropTarget,
                          private juce::Timer
{
public:
    explicit MasterCheckEditor (MasterCheckProcessor&);
    ~MasterCheckEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void timerCallback() override;
    void selectTarget (int index);
    void match();
    void chooseReference();
    Verdict computeVerdict() const;
    void setParam (const char* id, float plainValue);

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };
    void setupKnob (Knob&, const char* id, const char* name);

    MasterCheckProcessor& proc;
    MasterLookAndFeel lnf;
    ReadoutPanel readout;
    HistoryGraph graph;
    PeakBars bars;
    ReferenceInfo refInfo;
    SpectrumCompare spectrum;

    juce::TextButton targetButtons[mc::kNumTargets];
    Knob knobs[3], eqAmount;
    juce::TextButton limitButton { "LIMITER" }, autoResetButton { "AUTO RESET" };
    juce::TextButton matchButton { "MATCH TARGET" }, resetButton { "RESET" };
    juce::TextButton loadRefButton { "LOAD REFERENCE" }, listenButton { "A/B: HEAR REF" }, clearRefButton { "CLEAR" };
    juce::TextButton eqOnButton { "MATCH EQ" }, learnButton { "LEARN EQ" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> limitAttachment, autoResetAttachment,
                                                                          listenAttachment, eqOnAttachment;
    std::unique_ptr<juce::FileChooser> chooser;
    bool selectReferenceWhenReady = false;
    std::vector<HistoryFrame> scratch;

    static constexpr int kMainTop = 126, kMainH = 320, kRefTop = 456, kRefH = 160, kCtlTop = 626, kCtlH = 152;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterCheckEditor)
};
