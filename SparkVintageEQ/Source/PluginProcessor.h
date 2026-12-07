#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Models.h"
#include <array>
#include <atomic>

// Lock-free ring of recent samples (mono sum) for the editor's live analyzer.
// The audio thread writes, the UI thread reads the latest window; an occasional
// torn read only affects one drawn frame.
struct ScopeBuffer
{
    static constexpr int kSize = 8192;
    std::array<float, kSize> buf {};
    std::atomic<int> pos { 0 };

    void push (const float* L, const float* R, int n) noexcept
    {
        int p = pos.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
        {
            buf[(size_t) p] = 0.5f * (L[i] + R[i]);
            p = (p + 1) & (kSize - 1);
        }
        pos.store (p, std::memory_order_release);
    }
};

#ifndef SPARK_EQ_MODEL
 #define SPARK_EQ_MODEL 0
#endif

class VintageEqProcessor : public juce::AudioProcessor
{
public:
    VintageEqProcessor();
    ~VintageEqProcessor() override = default;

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

    const vq::ModelInfo info;
    juce::AudioProcessorValueTreeState apvts;
    ScopeBuffer preScope, postScope;   // input / output for the analyzer

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout (const vq::ModelInfo&);
    void processOversampled (juce::dsp::AudioBlock<float>& up);
    void updateCoefficients (bool force);

    std::unique_ptr<vq::EqModel> model;
    vq::Saturator saturator;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    int preparedBlock = 0;
    double osRate = 96000.0;

    std::vector<std::atomic<float>*> paramPtrs;
    std::vector<float> smoothed, lastComputed;
    std::vector<bool> isContinuous;
    float smoothCoeff = 0.1f;

    std::atomic<float>* pDrive = nullptr;
    std::atomic<float>* pOutput = nullptr;
    juce::SmoothedValue<float> driveGain, outGain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VintageEqProcessor)
};
