#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
juce::String percentText (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }
}

DepthPannerProcessor::DepthPannerProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    pPan       = apvts.getRawParameterValue ("pan");
    pDepth     = apvts.getRawParameterValue ("depth");
    pIntensity = apvts.getRawParameterValue ("intensity");
    pRoom      = apvts.getRawParameterValue ("room");
    pNarrow    = apvts.getRawParameterValue ("narrow");
    pMix       = apvts.getRawParameterValue ("mix");
    pOutput    = apvts.getRawParameterValue ("output");
}

juce::AudioProcessorValueTreeState::ParameterLayout DepthPannerProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction (percentText);

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "pan", 1 }, "Pan", NormalisableRange<float> (-1.0f, 1.0f, 0.001f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        {
            if (std::abs (v) < 0.005f) return String ("C");
            return String (v < 0 ? "L " : "R ") + String (roundToInt (std::abs (v) * 100.0f));
        })));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "depth", 1 }, "Depth (Front-Back)", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        {
            if (v < 0.005f) return String ("Front");
            if (v > 0.995f) return String ("Back");
            return String (roundToInt (v * 100.0f)) + "% back";
        })));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "intensity", 1 }, "Intensity",
        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.7f, pct));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "room", 1 }, "Room",
        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.35f, pct));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "narrow", 1 }, "Narrow",
        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.5f, pct));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix",
        NormalisableRange<float> (0.0f, 1.0f, 0.001f), 1.0f, pct));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output",
        NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int)
        {
            return String (v, 1) + " dB";
        })));

    return layout;
}

void DepthPannerProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
}

bool DepthPannerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo()) return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void DepthPannerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int totalIn  = getTotalNumInputChannels();
    const int totalOut = getTotalNumOutputChannels();

    for (int ch = totalIn; ch < totalOut; ++ch)
        buffer.clear (ch, 0, numSamples);

    if (totalOut < 2 || buffer.getNumChannels() < 2)
        return;

    if (totalIn == 1)   // mono in -> feed both sides
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

    dp::Params p;
    p.pan       = pPan->load();
    p.depth     = pDepth->load();
    p.intensity = pIntensity->load();
    p.room      = pRoom->load();
    p.narrow    = pNarrow->load();
    p.mix       = pMix->load();
    p.outputDb  = pOutput->load();
    engine.setParams (p);

    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), numSamples);
}

juce::AudioProcessorEditor* DepthPannerProcessor::createEditor()
{
    return new DepthPannerEditor (*this);
}

void DepthPannerProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void DepthPannerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DepthPannerProcessor();
}
