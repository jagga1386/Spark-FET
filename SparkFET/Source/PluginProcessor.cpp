#include "PluginProcessor.h"
#include "PluginEditor.h"

SparkFetProcessor::SparkFetProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    pInput   = apvts.getRawParameterValue ("input");
    pOutput  = apvts.getRawParameterValue ("output");
    pAttack  = apvts.getRawParameterValue ("attack");
    pRelease = apvts.getRawParameterValue ("release");
    pMix     = apvts.getRawParameterValue ("mix");
    pRatio   = apvts.getRawParameterValue ("ratio");
}

juce::AudioProcessorValueTreeState::ParameterLayout SparkFetProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto dbText = AudioParameterFloatAttributes().withLabel ("dB")
                      .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; });

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "input", 1 }, "Input",
        NormalisableRange<float> (-24.0f, 36.0f, 0.1f), 0.0f, dbText));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output",
        NormalisableRange<float> (-36.0f, 24.0f, 0.1f), 0.0f, dbText));

    NormalisableRange<float> atk (20.0f, 800.0f, 1.0f);
    atk.setSkewForCentre (150.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "attack", 1 }, "Attack", atk, 200.0f,
        AudioParameterFloatAttributes().withLabel ("us").withStringFromValueFunction ([] (float v, int)
        {
            return String (roundToInt (v)) + String (CharPointer_UTF8 (" \xc2\xb5s"));
        })));

    NormalisableRange<float> rel (50.0f, 1100.0f, 1.0f);
    rel.setSkewForCentre (300.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release", rel, 300.0f,
        AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction ([] (float v, int)
        {
            return String (roundToInt (v)) + " ms";
        })));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix",
        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 1.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        {
            return String (roundToInt (v * 100.0f)) + "%";
        })));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "ratio", 1 }, "Ratio",
        StringArray { "4:1", "8:1", "12:1", "20:1", "ALL" }, 0));

    return layout;
}

void SparkFetProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
}

bool SparkFetProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo()) return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void SparkFetProcessor::pushMeterFrame (const fet::MeterFrame& f) noexcept
{
    int s1, n1, s2, n2;
    fifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0)      frames[(size_t) s1] = f;
    else if (n2 > 0) frames[(size_t) s2] = f;
    fifo.finishedWrite (n1 + n2);   // drops the frame silently if the UI isn't reading
}

int SparkFetProcessor::popMeterFrames (fet::MeterFrame* dest, int maxFrames)
{
    int s1, n1, s2, n2;
    fifo.prepareToRead (maxFrames, s1, n1, s2, n2);
    for (int i = 0; i < n1; ++i) dest[i] = frames[(size_t) (s1 + i)];
    for (int i = 0; i < n2; ++i) dest[n1 + i] = frames[(size_t) (s2 + i)];
    fifo.finishedRead (n1 + n2);
    return n1 + n2;
}

void SparkFetProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int totalIn  = getTotalNumInputChannels();
    const int totalOut = getTotalNumOutputChannels();

    for (int ch = totalIn; ch < totalOut; ++ch)
        buffer.clear (ch, 0, numSamples);

    if (totalOut < 2 || buffer.getNumChannels() < 2)
        return;

    if (totalIn == 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

    fet::Params p;
    p.inputDb   = pInput->load();
    p.outputDb  = pOutput->load();
    p.attackUs  = pAttack->load();
    p.releaseMs = pRelease->load();
    p.mix       = pMix->load();
    p.ratioIdx  = (int) pRatio->load();
    engine.setParams (p);

    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), numSamples,
                    [this] (const fet::MeterFrame& f) { pushMeterFrame (f); });
}

juce::AudioProcessorEditor* SparkFetProcessor::createEditor()
{
    return new SparkFetEditor (*this);
}

void SparkFetProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void SparkFetProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SparkFetProcessor();
}
