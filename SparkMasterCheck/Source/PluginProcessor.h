#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <mutex>
#include "MasterDSP.h"
#include "MatchDSP.h"
#include "Targets.h"

struct HistoryFrame
{
    float momentary = -200.0f, shortTerm = -200.0f, grDb = 0.0f, truePeakDb = -200.0f;
};

// A loaded and analysed reference track. Immutable once published to the audio thread.
struct ReferenceTrack
{
    juce::AudioBuffer<float> audio;     // stereo, resampled to the host rate (for A/B listening)
    double rate = 0.0;
    float integrated = -200.0f, truePeak = -200.0f, lra = 0.0f;
    std::array<float, mc::spec::kBands> spectrum {};
    juce::String name, path;
    double seconds = 0.0;
    bool truncated = false;
};

class MasterCheckProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    MasterCheckProcessor();
    ~MasterCheckProcessor() override;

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

    // --- meters, read by the editor ---
    std::atomic<float> momentary { -200.0f }, shortTerm { -200.0f }, integrated { -200.0f }, lra { 0.0f };
    std::atomic<float> truePeakMax { -200.0f }, truePeakNow { -200.0f }, grNow { 0.0f }, correlation { 1.0f };
    std::atomic<bool> integratedValid { false };
    std::atomic<bool> resetRequested { false };

    int popHistory (HistoryFrame* dest, int maxFrames);
    void requestReset() { resetRequested.store (true); }

    // --- reference track (message thread) ---
    enum class RefStatus { None, Loading, Ready, Error };
    void loadReference (const juce::File& file);
    void clearReference();
    const ReferenceTrack* getReference() const { return currentRef.load(); }   // message thread only
    RefStatus getRefStatus() const { return refStatus.load(); }
    juce::String getRefError() const;
    float referenceLufs() const;
    juce::String referenceName() const;

    // --- tonal match (message thread) ---
    const std::array<float, mc::spec::kBands>& getMixSpectrum() const { return mixBands; }
    double mixSecondsAnalysed() const { return mixAnalyser.secondsAnalysed(); }
    bool canLearnEq() const;
    bool learnMatchEq();
    void clearMatchEq();
    float learnedGain (int band) const { return eqLearned[(size_t) band].load(); }
    float listenGainDb() const { return refListenGainDb.load(); }

   #ifdef SPARK_DEMO
    void runDemo (int numSamples);
   #endif

private:
    void timerCallback() override;
    void pushHistory (const HistoryFrame& f) noexcept;
    void storeEqInState();
    void flushSpectrumChunk() noexcept;

    // processing
    mc::TruePeakLimiter limiter;
    mc::TruePeakDetector outDetector;
    mc::LoudnessMeter meter;
    mc::MatchEq matchEq;
    juce::SmoothedValue<float> inputGain, listenMix;
    std::array<float, mc::MatchEq::kBands> eqCurrent {};

    std::atomic<double> hostRate { 0.0 };
    double sr = 48000.0;
    bool wasPlaying = false;
    float frameTp = 0.0f, frameMinGain = 1.0f;
    double cLR = 0.0, cLL = 0.0, cRR = 0.0, corrCoeff = 0.999;

    static constexpr int kFifoSize = 2048;
    juce::AbstractFifo fifo { kFifoSize };
    std::array<HistoryFrame, kFifoSize> frames {};

    // mix spectrum: audio thread -> FIFO -> message-thread analyser
    static constexpr int kSpecFifo = 1 << 17;
    juce::AbstractFifo specFifo { kSpecFifo };
    std::vector<float> specBuffer;
    std::array<float, 512> specChunk {};
    int specChunkFill = 0;
    std::atomic<bool> spectrumResetPending { false };
    mc::SpectrumAnalyser mixAnalyser;
    double analyserRate = 0.0;
    std::unique_ptr<juce::dsp::FFT> fft13, fft14;
    std::vector<float> specPull;
    std::array<float, mc::spec::kBands> mixBands {};

    // reference
    std::atomic<ReferenceTrack*> currentRef { nullptr };
    std::vector<std::unique_ptr<ReferenceTrack>> refStore;   // owns every loaded track until safe to free
    std::atomic<unsigned long long> blockCounter { 0 };
    unsigned long long retireAfter = 0;
    std::atomic<RefStatus> refStatus { RefStatus::None };
    std::atomic<int> loadGeneration { 0 };
    std::atomic<bool> reloadPending { false };
    juce::String refError, pendingPath;
    mutable std::mutex refMutex;
    juce::ThreadPool loaderPool { 1 };
    const ReferenceTrack* audioRef = nullptr;   // audio thread's view
    size_t refPos = 0;
    std::atomic<float> refListenGainDb { 0.0f };

    std::array<std::atomic<float>, mc::MatchEq::kBands> eqLearned {};

    std::atomic<float>* pInput = nullptr;
    std::atomic<float>* pCeiling = nullptr;
    std::atomic<float>* pRelease = nullptr;
    std::atomic<float>* pLimit = nullptr;
    std::atomic<float>* pAutoReset = nullptr;
    std::atomic<float>* pEqOn = nullptr;
    std::atomic<float>* pEqAmount = nullptr;
    std::atomic<float>* pListen = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterCheckProcessor)
};
