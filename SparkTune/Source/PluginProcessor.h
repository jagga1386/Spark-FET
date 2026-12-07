#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include "TuneDSP.h"

class SparkTuneProcessor : public juce::AudioProcessor
{
public:
    SparkTuneProcessor();
    ~SparkTuneProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

    // Display frames (UI thread pops them)
    int popFrames (tune::VocalTuner::Frame* dest, int maxFrames);
    float framesPerSecond() const { return fps.load(); }

    // Key detection results, updated while DETECT KEY is on
    std::atomic<int> detectedKey { -1 }, detectedScale { tune::Major };
    std::atomic<float> detectedConfidence { 0.0f }, detectedSeconds { 0.0f };

    // Pitch classes currently held on the MIDI input (bit n = pitch class n)
    std::atomic<int> heldMask { 0 };

private:
    void updateSettings();
    void handleMidi (const juce::MidiBuffer&);

    tune::VocalTuner tuner;
    std::vector<float> mono, dry;
    int dryWrite = 0;
    std::array<int, 128> noteOn {};

    static constexpr int kFifoSize = 4096;
    juce::AbstractFifo fifo { kFifoSize };
    std::array<tune::VocalTuner::Frame, kFifoSize> frames {};
    std::atomic<float> fps { 344.0f };

    bool wasLearning = false;
    int keyUpdateCounter = 0;
    juce::SmoothedValue<float> mixSmooth, h1Pan, h2Pan;

    std::atomic<float>* p[16] {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SparkTuneProcessor)
};
