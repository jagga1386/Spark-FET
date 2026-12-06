#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include "FetDSP.h"

class SparkFetProcessor : public juce::AudioProcessor
{
public:
    SparkFetProcessor();
    ~SparkFetProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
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

    // Called from the UI thread: copies up to maxFrames pending meter frames.
    int popMeterFrames (fet::MeterFrame* dest, int maxFrames);

private:
    void pushMeterFrame (const fet::MeterFrame& f) noexcept;

    fet::FetCompressor engine;

    static constexpr int kFifoSize = 4096;
    juce::AbstractFifo fifo { kFifoSize };
    std::array<fet::MeterFrame, kFifoSize> frames {};

    std::atomic<float>* pInput = nullptr;
    std::atomic<float>* pOutput = nullptr;
    std::atomic<float>* pAttack = nullptr;
    std::atomic<float>* pRelease = nullptr;
    std::atomic<float>* pMix = nullptr;
    std::atomic<float>* pRatio = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SparkFetProcessor)
};
