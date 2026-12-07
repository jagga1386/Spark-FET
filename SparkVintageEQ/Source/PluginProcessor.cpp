#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
constexpr int kSubBlock = 64;   // coefficient update interval (oversampled samples)

float driveToGain (float drive0to10)
{
    // 0 = nearly clean, 3 (default) = subtle vibe, 10 = pushed hard (+16 dB into the shaper)
    return juce::Decibels::decibelsToGain (-20.0f + 3.6f * drive0to10);
}
}

VintageEqProcessor::VintageEqProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      info (vq::makeModelInfo (SPARK_EQ_MODEL)),
      apvts (*this, nullptr, "STATE", createLayout (info))
{
    model = info.create();
    for (auto& p : info.params)
    {
        paramPtrs.push_back (apvts.getRawParameterValue (p.id));
        isContinuous.push_back (p.kind == vq::ParamSpec::Float);
    }
    smoothed.resize (paramPtrs.size());
    lastComputed.assign (paramPtrs.size(), -1.0e9f);
    pDrive  = apvts.getRawParameterValue ("drive");
    pOutput = apvts.getRawParameterValue ("output");
}

juce::AudioProcessorValueTreeState::ParameterLayout VintageEqProcessor::createLayout (const vq::ModelInfo& info)
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    for (auto& p : info.params)
    {
        switch (p.kind)
        {
            case vq::ParamSpec::Float:
            {
                auto unit = p.unit;
                layout.add (std::make_unique<AudioParameterFloat> (ParameterID { p.id, 1 }, p.name,
                    NormalisableRange<float> (p.min, p.max, p.step), p.def,
                    AudioParameterFloatAttributes().withLabel (unit).withStringFromValueFunction ([unit] (float v, int)
                    {
                        if (unit == "dB") return (v > 0.04f ? "+" : "") + String (v, 1) + " dB";
                        return String (v, 1);
                    })));
                break;
            }
            case vq::ParamSpec::Choice:
                layout.add (std::make_unique<AudioParameterChoice> (ParameterID { p.id, 1 }, p.name, p.choices, (int) p.def));
                break;
            case vq::ParamSpec::Toggle:
                layout.add (std::make_unique<AudioParameterBool> (ParameterID { p.id, 1 }, p.name, p.def > 0.5f));
                break;
        }
    }

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "drive", 1 }, "Drive",
        NormalisableRange<float> (0.0f, 10.0f, 0.1f), 3.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1); })));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output",
        NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int)
        {
            return (v > 0.04f ? "+" : "") + String (v, 1) + " dB";
        })));

    return layout;
}

void VintageEqProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    preparedBlock = juce::jmax (1, samplesPerBlock);
    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (
        2, 1, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
    oversampler->initProcessing ((size_t) preparedBlock);
    setLatencySamples (juce::roundToInt (oversampler->getLatencyInSamples()));

    osRate = sampleRate * 2.0;
    model->setSampleRate (osRate);
    model->reset();
    saturator.prepare (osRate, info.saturation);

    smoothCoeff = (float) (1.0 - std::exp (-(double) kSubBlock / (0.03 * osRate)));
    for (size_t i = 0; i < paramPtrs.size(); ++i)
        smoothed[i] = paramPtrs[i]->load();
    updateCoefficients (true);

    driveGain.reset (osRate, 0.03);
    outGain.reset (osRate, 0.03);
    driveGain.setCurrentAndTargetValue (driveToGain (pDrive->load()));
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOutput->load()));
}

bool VintageEqProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo()) return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void VintageEqProcessor::updateCoefficients (bool force)
{
    bool changed = force;
    for (size_t i = 0; i < paramPtrs.size(); ++i)
    {
        const float target = paramPtrs[i]->load();
        if (isContinuous[i]) smoothed[i] += (target - smoothed[i]) * smoothCoeff;
        else                 smoothed[i] = target;   // stepped switches jump, like the hardware

        if (std::abs (smoothed[i] - lastComputed[i]) > 1.0e-4f)
            changed = true;
    }

    if (changed)
    {
        model->compute (smoothed.data());
        lastComputed = smoothed;
    }
}

void VintageEqProcessor::processOversampled (juce::dsp::AudioBlock<float>& up)
{
    float* L = up.getChannelPointer (0);
    float* R = up.getChannelPointer (1);
    const int n = (int) up.getNumSamples();

    for (int start = 0; start < n; start += kSubBlock)
    {
        const int len = juce::jmin (kSubBlock, n - start);
        updateCoefficients (false);
        model->process (L + start, R + start, len);

        for (int i = start; i < start + len; ++i)
        {
            const float g = driveGain.getNextValue(), o = outGain.getNextValue();
            L[i] = saturator.process (L[i], 0, g) * o;
            R[i] = saturator.process (R[i], 1, g) * o;
        }
    }
}

void VintageEqProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int totalIn  = getTotalNumInputChannels();
    const int totalOut = getTotalNumOutputChannels();

    for (int ch = totalIn; ch < totalOut; ++ch)
        buffer.clear (ch, 0, numSamples);

    if (totalOut < 2 || buffer.getNumChannels() < 2 || oversampler == nullptr)
        return;

    if (totalIn == 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

    driveGain.setTargetValue (driveToGain (pDrive->load()));
    outGain.setTargetValue (juce::Decibels::decibelsToGain (pOutput->load()));

    preScope.push (buffer.getReadPointer (0), buffer.getReadPointer (1), numSamples);

    juce::dsp::AudioBlock<float> block (buffer);
    auto stereo = block.getSubsetChannelBlock (0, 2);

    // Hosts can occasionally send bigger blocks than announced: process in safe chunks
    for (int start = 0; start < numSamples; start += preparedBlock)
    {
        const int len = juce::jmin (preparedBlock, numSamples - start);
        auto chunk = stereo.getSubBlock ((size_t) start, (size_t) len);
        auto up = oversampler->processSamplesUp (chunk);
        processOversampled (up);
        oversampler->processSamplesDown (chunk);
    }

    postScope.push (buffer.getReadPointer (0), buffer.getReadPointer (1), numSamples);
}

juce::AudioProcessorEditor* VintageEqProcessor::createEditor()
{
    return new VintageEqEditor (*this);
}

void VintageEqProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void VintageEqProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VintageEqProcessor();
}
