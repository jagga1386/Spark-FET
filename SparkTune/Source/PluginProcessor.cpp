#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
enum P { pKey, pScale, pRetune, pHumanize, pVibrato, pFormant, pTranspose, pHarm1, pHarm2,
         pHarmLevel, pHarmWidth, pMix, pMidi, pLearn, pNumParams };
const char* ids[] = { "key", "scale", "retune", "humanize", "vibrato", "formant", "transpose", "harm1", "harm2",
                      "harmlevel", "harmwidth", "mix", "midi", "learn" };
constexpr int kMaxChunk = 1024;
}

SparkTuneProcessor::SparkTuneProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (int i = 0; i < pNumParams; ++i)
        p[i] = apvts.getRawParameterValue (ids[i]);
}

juce::AudioProcessorValueTreeState::ParameterLayout SparkTuneProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    StringArray keys { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    StringArray scales;
    for (int i = 0; i < tune::NumScales; ++i) scales.add (tune::scaleName (i));
    StringArray harms;
    for (int i = 0; i < tune::kNumHarmonyIntervals; ++i) harms.add (tune::harmonyInterval (i).name);

    auto pct = [] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; };

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "key", 1 }, "Key", keys, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "scale", 1 }, "Scale", scales, tune::Major));

    NormalisableRange<float> retuneRange (0.0f, 400.0f, 1.0f);
    retuneRange.setSkewForCentre (40.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "retune", 1 }, "Retune Speed", retuneRange, 20.0f,
        AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction ([] (float v, int)
        { return v < 0.5f ? String ("HARD") : String (roundToInt (v)) + " ms"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "humanize", 1 }, "Humanize",
        NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.0f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "vibrato", 1 }, "Natural Vibrato",
        NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.0f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "formant", 1 }, "Formant",
        NormalisableRange<float> (-4.0f, 4.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        { return (v > 0.04f ? "+" : "") + String (v, 1) + " st"; })));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "transpose", 1 }, "Transpose", -12, 12, 0,
        AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int)
        { return (v > 0 ? "+" : "") + String (v) + " st"; })));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "harm1", 1 }, "Harmony 1", harms, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "harm2", 1 }, "Harmony 2", harms, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "harmlevel", 1 }, "Harmony Level",
        NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.6f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "harmwidth", 1 }, "Harmony Width",
        NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.7f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix",
        NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "midi", 1 }, "MIDI Notes", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "learn", 1 }, "Detect Key", false));
    return layout;
}

void SparkTuneProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused (samplesPerBlock);
    tuner.prepare (sampleRate, kMaxChunk);
    const int latency = tuner.getLatency();
    setLatencySamples (latency);

    mono.assign (kMaxChunk, 0.0f);
    dry.assign ((size_t) (latency + kMaxChunk + 8) * 2, 0.0f);
    dryWrite = 0;
    noteOn.fill (0);
    heldMask = 0;

    mixSmooth.reset (sampleRate, 0.05);
    mixSmooth.setCurrentAndTargetValue (p[pMix]->load());
    h1Pan.reset (sampleRate, 0.05);
    h2Pan.reset (sampleRate, 0.05);
    h1Pan.setCurrentAndTargetValue (-p[pHarmWidth]->load());
    h2Pan.setCurrentAndTargetValue (p[pHarmWidth]->load());

    fps = (float) (sampleRate / (tune::PitchDetector::kHop * std::max (1, (int) std::lround (sampleRate / 11025.0))));
}

bool SparkTuneProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo()) return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void SparkTuneProcessor::handleMidi (const juce::MidiBuffer& midi)
{
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn()) noteOn[(size_t) m.getNoteNumber()] = 1;
        else if (m.isNoteOff()) noteOn[(size_t) m.getNoteNumber()] = 0;
        else if (m.isAllNotesOff() || m.isAllSoundOff()) noteOn.fill (0);
    }
    int mask = 0;
    for (int n = 0; n < 128; ++n)
        if (noteOn[(size_t) n]) mask |= 1 << (n % 12);
    heldMask = mask;
}

void SparkTuneProcessor::updateSettings()
{
    auto& s = tuner.settings;
    s.key = (int) p[pKey]->load();
    s.scale = (int) p[pScale]->load();
    s.retuneMs = p[pRetune]->load();
    s.humanize = p[pHumanize]->load();
    s.vibrato = p[pVibrato]->load();
    s.formantSemis = p[pFormant]->load();
    s.transpose = p[pTranspose]->load();
    s.harm1 = (int) p[pHarm1]->load();
    s.harm2 = (int) p[pHarm2]->load();
    s.harmLevel = p[pHarmLevel]->load();
    s.midiMask = p[pMidi]->load() > 0.5f ? (uint16_t) heldMask.load() : (uint16_t) 0;

    const bool learning = p[pLearn]->load() > 0.5f;
    if (learning && ! wasLearning)
    {
        tuner.keys.reset();
        detectedKey = -1;
        detectedConfidence = 0.0f;
        detectedSeconds = 0.0f;
    }
    wasLearning = learning;
    s.learnKey = learning;
}

void SparkTuneProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int totalIn = getTotalNumInputChannels();
    for (int ch = totalIn; ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);
    if (buffer.getNumChannels() < 2) return;
    if (totalIn == 1) buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

    handleMidi (midi);
    updateSettings();
    mixSmooth.setTargetValue (p[pMix]->load());
    const float width = p[pHarmWidth]->load();
    h1Pan.setTargetValue (-width);
    h2Pan.setTargetValue (width);

    const int latency = tuner.getLatency();
    const int dryLen = (int) dry.size() / 2;
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);

    for (int start = 0; start < numSamples; start += kMaxChunk)
    {
        const int n = juce::jmin (kMaxChunk, numSamples - start);
        for (int i = 0; i < n; ++i)
            mono[(size_t) i] = 0.5f * (L[start + i] + R[start + i]);

        tuner.process (mono.data(), n);

        tune::VocalTuner::Frame f;
        while (tuner.popFrame (f))
        {
            int s1, n1, s2, n2;
            fifo.prepareToWrite (1, s1, n1, s2, n2);
            if (n1 > 0) frames[(size_t) s1] = f;
            fifo.finishedWrite (n1);
        }

        const float* lead = tuner.voice (0);
        const float* h1 = tuner.voice (1);
        const float* h2 = tuner.voice (2);

        for (int i = 0; i < n; ++i)
        {
            // dry signal delayed to line up with the processed voice
            float* d = dry.data() + (size_t) dryWrite * 2;
            d[0] = L[start + i];
            d[1] = R[start + i];
            int rd = dryWrite - latency;
            if (rd < 0) rd += dryLen;
            const float dl = dry[(size_t) rd * 2], dr = dry[(size_t) rd * 2 + 1];
            if (++dryWrite >= dryLen) dryWrite = 0;

            const float mix = mixSmooth.getNextValue();
            const float p1 = h1Pan.getNextValue(), p2 = h2Pan.getNextValue();
            // equal-power pans
            const float a1 = (p1 + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            const float a2 = (p2 + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            const float harmL = h1[i] * std::cos (a1) + h2[i] * std::cos (a2);
            const float harmR = h1[i] * std::sin (a1) + h2[i] * std::sin (a2);

            L[start + i] = dl * (1.0f - mix) + (lead[i] + harmL) * mix;
            R[start + i] = dr * (1.0f - mix) + (lead[i] + harmR) * mix;
        }
    }

    // Key detection: refresh the estimate a few times per second
    if (tuner.settings.learnKey && ++keyUpdateCounter * numSamples > getSampleRate() * 0.25)
    {
        keyUpdateCounter = 0;
        int key, scale;
        float conf;
        tuner.keys.estimate (key, scale, conf);
        const double secs = tuner.keys.total();
        detectedSeconds = (float) secs;
        if (secs > 0.5)
        {
            detectedKey = key;
            detectedScale = scale;
            detectedConfidence = conf * (float) std::min (1.0, secs / 8.0);   // trust grows with material
        }
    }
}

int SparkTuneProcessor::popFrames (tune::VocalTuner::Frame* dest, int maxFrames)
{
    int s1, n1, s2, n2;
    fifo.prepareToRead (maxFrames, s1, n1, s2, n2);
    for (int i = 0; i < n1; ++i) dest[i] = frames[(size_t) (s1 + i)];
    for (int i = 0; i < n2; ++i) dest[n1 + i] = frames[(size_t) (s2 + i)];
    fifo.finishedRead (n1 + n2);
    return n1 + n2;
}

juce::AudioProcessorEditor* SparkTuneProcessor::createEditor()
{
    return new SparkTuneEditor (*this);
}

void SparkTuneProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void SparkTuneProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SparkTuneProcessor();
}
