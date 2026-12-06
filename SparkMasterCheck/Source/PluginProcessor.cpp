#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
constexpr double kMaxRefSeconds = 8.0 * 60.0;
constexpr double kMinLearnSeconds = 8.0;
}

MasterCheckProcessor::MasterCheckProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    pInput     = apvts.getRawParameterValue ("input");
    pCeiling   = apvts.getRawParameterValue ("ceiling");
    pRelease   = apvts.getRawParameterValue ("release");
    pLimit     = apvts.getRawParameterValue ("limit");
    pAutoReset = apvts.getRawParameterValue ("autoreset");
    pEqOn      = apvts.getRawParameterValue ("eqon");
    pEqAmount  = apvts.getRawParameterValue ("eqamount");
    pListen    = apvts.getRawParameterValue ("listenref");

    for (auto& g : eqLearned) g.store (0.0f);
    specBuffer.assign ((size_t) kSpecFifo, 0.0f);
    specPull.assign ((size_t) kSpecFifo, 0.0f);
    fft13 = std::make_unique<juce::dsp::FFT> (13);
    fft14 = std::make_unique<juce::dsp::FFT> (14);
    startTimerHz (30);
}

MasterCheckProcessor::~MasterCheckProcessor()
{
    stopTimer();
    ++loadGeneration;
    loaderPool.removeAllJobs (true, 10000);
}

juce::AudioProcessorValueTreeState::ParameterLayout MasterCheckProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    StringArray names;
    for (int i = 0; i < mc::kNumTargets; ++i) names.add (mc::targetButtonName (i));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "target", 1 }, "Target", names, 0));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "input", 1 }, "Input Gain",
        NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int)
        {
            return (v > 0.04f ? "+" : "") + String (v, 1) + " dB";
        })));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "ceiling", 1 }, "Ceiling",
        NormalisableRange<float> (-6.0f, 0.0f, 0.1f), -1.0f,
        AudioParameterFloatAttributes().withLabel ("dBTP").withStringFromValueFunction ([] (float v, int)
        {
            return String (v, 1) + " dBTP";
        })));

    NormalisableRange<float> rel (10.0f, 1000.0f, 1.0f);
    rel.setSkewForCentre (150.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release", rel, 150.0f,
        AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction ([] (float v, int)
        {
            return String (roundToInt (v)) + " ms";
        })));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "limit", 1 }, "Limiter On", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "autoreset", 1 }, "Auto Reset On Play", true));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "eqon", 1 }, "Match EQ On", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "eqamount", 1 }, "Match EQ Amount",
        NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f,
        AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction ([] (float v, int)
        {
            return String (roundToInt (v)) + "%";
        })));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "listenref", 1 }, "Listen To Reference", false));
    return layout;
}

void MasterCheckProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    hostRate.store (sr);
    limiter.prepare (sr);
    outDetector.reset();
    meter.prepare (sr);
    setLatencySamples (limiter.latency());

    eqCurrent.fill (0.0f);
    matchEq.setGains (sr, eqCurrent.data());
    matchEq.reset();

    inputGain.reset (sr, 0.05);
    inputGain.setCurrentAndTargetValue ((float) mc::dbToGain (pInput->load()));
    listenMix.reset (sr, 0.02);
    listenMix.setCurrentAndTargetValue (0.0f);

    corrCoeff = std::exp (-1.0 / (0.3 * sr));
    cLR = cLL = cRR = 0.0;
    frameTp = 0.0f; frameMinGain = 1.0f;
    truePeakMax.store (-200.0f);
    specChunkFill = 0;
    refPos = 0;

    if (auto* ref = currentRef.load())
        if (std::abs (ref->rate - sr) > 0.5)
        {
            std::lock_guard<std::mutex> lock (refMutex);
            pendingPath = ref->path;
            reloadPending.store (true);   // resample the reference for the new host rate
        }
}

bool MasterCheckProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo()) return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

//==============================================================================
void MasterCheckProcessor::pushHistory (const HistoryFrame& f) noexcept
{
    int s1, n1, s2, n2;
    fifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0)      frames[(size_t) s1] = f;
    else if (n2 > 0) frames[(size_t) s2] = f;
    fifo.finishedWrite (n1 + n2);
}

int MasterCheckProcessor::popHistory (HistoryFrame* dest, int maxFrames)
{
    int s1, n1, s2, n2;
    fifo.prepareToRead (maxFrames, s1, n1, s2, n2);
    for (int i = 0; i < n1; ++i) dest[i] = frames[(size_t) (s1 + i)];
    for (int i = 0; i < n2; ++i) dest[n1 + i] = frames[(size_t) (s2 + i)];
    fifo.finishedRead (n1 + n2);
    return n1 + n2;
}

void MasterCheckProcessor::flushSpectrumChunk() noexcept
{
    int s1, n1, s2, n2;
    specFifo.prepareToWrite (specChunkFill, s1, n1, s2, n2);
    if (n1 + n2 == specChunkFill)   // drop the chunk if the analyser has fallen behind
    {
        std::copy (specChunk.begin(), specChunk.begin() + n1, specBuffer.begin() + s1);
        std::copy (specChunk.begin() + n1, specChunk.begin() + n1 + n2, specBuffer.begin() + s2);
        specFifo.finishedWrite (n1 + n2);
    }
    specChunkFill = 0;
}

//==============================================================================
void MasterCheckProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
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

    // Transport: measure while playing, optionally start a fresh measurement on play.
    bool accumulate = true;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            const bool playing = pos->getIsPlaying();
            if (playing && ! wasPlaying && pAutoReset->load() > 0.5f)
                resetRequested.store (true);
            wasPlaying = playing;
            accumulate = playing;
        }

    if (resetRequested.exchange (false))
    {
        meter.resetIntegrated();
        truePeakMax.store (-200.0f);
        integratedValid.store (false);
        integrated.store (-200.0f);
        lra.store (0.0f);
        spectrumResetPending.store (true);
        refPos = 0;
    }

    // Reference track (published by the loader thread)
    const ReferenceTrack* ref = currentRef.load (std::memory_order_acquire);
    if (ref != audioRef) { audioRef = ref; refPos = 0; }
    const bool refUsable = ref != nullptr && std::abs (ref->rate - sr) < 0.5 && ref->audio.getNumSamples() > 0;

    // Match EQ: glide towards learned x amount
    {
        const bool on = pEqOn->load() > 0.5f;
        const float amount = pEqAmount->load() * 0.01f;
        bool changed = false;
        for (int b = 0; b < mc::MatchEq::kBands; ++b)
        {
            const float target = on ? eqLearned[(size_t) b].load() * amount : 0.0f;
            float v = eqCurrent[(size_t) b] + (target - eqCurrent[(size_t) b]) * 0.25f;
            if (std::abs (target - v) < 0.01f) v = target;
            if (std::abs (v - eqCurrent[(size_t) b]) > 1.0e-6f) { eqCurrent[(size_t) b] = v; changed = true; }
        }
        if (changed) matchEq.setGains (sr, eqCurrent.data());
    }

    // A/B: play the reference at the same loudness as your master
    float refGain = 1.0f;
    if (ref != nullptr)
    {
        float mixLevel = integratedValid.load() ? integrated.load() : shortTerm.load();
        if (mixLevel < -70.0f) mixLevel = -14.0f;
        const float gDb = juce::jlimit (-24.0f, 24.0f, mixLevel - ref->integrated);
        refListenGainDb.store (gDb);
        refGain = (float) mc::dbToGain (gDb);
    }
    listenMix.setTargetValue (pListen->load() > 0.5f && refUsable ? 1.0f : 0.0f);

    limiter.setParams (pCeiling->load(), pRelease->load(), pLimit->load() > 0.5f);
    inputGain.setTargetValue ((float) mc::dbToGain (pInput->load()));

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);
    float blockTp = 0.0f, blockMinGain = 1.0f;
    float tpMax = (float) mc::dbToGain (truePeakMax.load());

    for (int i = 0; i < numSamples; ++i)
    {
        const float g = inputGain.getNextValue();
        float l = L[i] * g, r = R[i] * g;

        if (accumulate)   // tonal-balance tap: before the match EQ, so learning is stable
        {
            specChunk[(size_t) specChunkFill++] = 0.5f * (l + r);
            if (specChunkFill == (int) specChunk.size()) flushSpectrumChunk();
        }

        matchEq.process (l, r);
        limiter.process (l, r);

        float tl, tr;
        outDetector.push (l, r, tl, tr);
        const float tp = std::max (tl, tr);
        const float lg = limiter.currentGain();
        blockTp = std::max (blockTp, tp);
        blockMinGain = std::min (blockMinGain, lg);
        frameTp = std::max (frameTp, tp);
        frameMinGain = std::min (frameMinGain, lg);
        if (accumulate) tpMax = std::max (tpMax, tp);

        cLR = cLR * corrCoeff + (double) l * r;
        cLL = cLL * corrCoeff + (double) l * l;
        cRR = cRR * corrCoeff + (double) r * r;

        if (meter.push (l, r, accumulate))
        {
            HistoryFrame f;
            f.momentary = meter.momentary;
            f.shortTerm = meter.shortTerm;
            f.grDb = -mc::gainToDb (frameMinGain);
            f.truePeakDb = mc::gainToDb (frameTp);
            pushHistory (f);
            frameTp = 0.0f; frameMinGain = 1.0f;
        }

        const float x = listenMix.getNextValue();
        if (x > 0.0f && refUsable)
        {
            const float rl = ref->audio.getSample (0, (int) refPos) * refGain;
            const float rr = ref->audio.getSample (1, (int) refPos) * refGain;
            if (++refPos >= (size_t) ref->audio.getNumSamples()) refPos = 0;
            l = l + (rl - l) * x;
            r = r + (rr - r) * x;
        }
        L[i] = l; R[i] = r;
    }
    if (specChunkFill > 0) flushSpectrumChunk();

    momentary.store (meter.momentary);
    shortTerm.store (meter.shortTerm);
    integrated.store (meter.integrated);
    integratedValid.store (meter.integratedValid);
    lra.store (meter.lra);
    truePeakNow.store (mc::gainToDb (blockTp));
    truePeakMax.store (mc::gainToDb (tpMax));
    grNow.store (-mc::gainToDb (blockMinGain));
    const double den = std::sqrt (cLL * cRR);
    correlation.store (den > 1.0e-9 ? (float) (cLR / den) : 1.0f);

    blockCounter.fetch_add (1, std::memory_order_release);
}

//==============================================================================
void MasterCheckProcessor::timerCallback()
{
    // Mix spectrum analysis (message thread)
    const double hr = hostRate.load();
    if (hr > 0.0 && std::abs (hr - analyserRate) > 0.5)
    {
        analyserRate = hr;
        auto* f13 = fft13.get(); auto* f14 = fft14.get();
        mixAnalyser.prepare (hr, [f13, f14] (float* d, int n) { (n == 8192 ? f13 : f14)->performFrequencyOnlyForwardTransform (d); });
    }

    if (spectrumResetPending.exchange (false))
    {
        specFifo.finishedRead (specFifo.getNumReady());
        mixAnalyser.reset();
        mixBands.fill (0.0f);
    }

    const int ready = specFifo.getNumReady();
    if (ready > 0)
    {
        int s1, n1, s2, n2;
        specFifo.prepareToRead (ready, s1, n1, s2, n2);
        std::copy (specBuffer.begin() + s1, specBuffer.begin() + s1 + n1, specPull.begin());
        std::copy (specBuffer.begin() + s2, specBuffer.begin() + s2 + n2, specPull.begin() + n1);
        specFifo.finishedRead (n1 + n2);
        if (analyserRate > 0.0)
        {
            mixAnalyser.push (specPull.data(), n1 + n2);
            if (mixAnalyser.hasData()) mixBands = mixAnalyser.bandsDb();
        }
    }

    // Free old reference tracks once the audio thread has moved past them
    {
        std::lock_guard<std::mutex> lock (refMutex);
        if (refStore.size() > 1 && blockCounter.load (std::memory_order_acquire) > retireAfter)
        {
            auto* keep = currentRef.load();
            refStore.erase (std::remove_if (refStore.begin(), refStore.end(),
                                            [keep] (const std::unique_ptr<ReferenceTrack>& t) { return t.get() != keep; }),
                            refStore.end());
        }
    }

    if (reloadPending.exchange (false))
    {
        juce::String path;
        { std::lock_guard<std::mutex> lock (refMutex); path = pendingPath; }
        if (path.isNotEmpty() && juce::File (path).existsAsFile())
            loadReference (juce::File (path));
    }
}

//==============================================================================
void MasterCheckProcessor::loadReference (const juce::File& file)
{
    const int gen = ++loadGeneration;
    refStatus.store (RefStatus::Loading);
    {
        std::lock_guard<std::mutex> lock (refMutex);
        refError.clear();
        pendingPath = file.getFullPathName();
    }
    apvts.state.setProperty ("refPath", file.getFullPathName(), nullptr);

    double targetRate = hostRate.load();
    if (targetRate <= 0.0) targetRate = 48000.0;   // re-done in prepareToPlay if the host differs

    loaderPool.addJob ([this, file, gen, targetRate]
    {
        auto cancelled = [this, gen] { return gen != loadGeneration.load(); };
        auto fail = [this, gen] (const juce::String& msg)
        {
            if (gen != loadGeneration.load()) return;
            std::lock_guard<std::mutex> lock (refMutex);
            refError = msg;
            refStatus.store (RefStatus::Error);
        };

        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
        if (reader == nullptr) { fail ("Can't read this file. Use WAV, AIFF, FLAC, MP3 or OGG."); return; }

        const double fileRate = reader->sampleRate;
        if (fileRate < 8000.0) { fail ("Unsupported sample rate."); return; }
        const auto maxLen = (juce::int64) (fileRate * kMaxRefSeconds);
        const int len = (int) std::min (reader->lengthInSamples, maxLen);
        if (len < (int) (fileRate * 3.0)) { fail ("This file is too short (needs at least 3 seconds)."); return; }

        juce::AudioBuffer<float> src (2, len);
        src.clear();
        reader->read (&src, 0, len, 0, true, true);
        if (reader->numChannels == 1) src.copyFrom (1, 0, src, 0, 0, len);
        if (cancelled()) return;

        auto track = std::make_unique<ReferenceTrack>();

        // Loudness, true peak and long-term spectrum at the file's own rate
        {
            mc::LoudnessMeter m; m.prepare (fileRate);
            mc::TruePeakDetector det;
            juce::dsp::FFT f13 (13), f14 (14);
            mc::SpectrumAnalyser an;
            an.prepare (fileRate, [&f13, &f14] (float* d, int n) { (n == 8192 ? f13 : f14).performFrequencyOnlyForwardTransform (d); });

            const float* l = src.getReadPointer (0);
            const float* r = src.getReadPointer (1);
            std::vector<float> mono (4096);
            float tp = 0.0f;
            for (int i = 0; i < len; i += 4096)
            {
                const int n = std::min (4096, len - i);
                for (int k = 0; k < n; ++k)
                {
                    m.push (l[i + k], r[i + k], true);
                    float a, b; det.push (l[i + k], r[i + k], a, b);
                    tp = std::max ({ tp, a, b });
                    mono[(size_t) k] = 0.5f * (l[i + k] + r[i + k]);
                }
                an.push (mono.data(), n);
                if ((i & 0xfffff) == 0 && cancelled()) return;
            }
            if (! m.integratedValid) { fail ("This file is silent."); return; }
            track->integrated = m.integrated;
            track->truePeak = mc::gainToDb (tp);
            track->lra = m.lra;
            track->spectrum = an.bandsDb();
        }

        // Resample to the host rate for A/B listening
        if (std::abs (fileRate - targetRate) < 0.5)
        {
            track->audio = std::move (src);
        }
        else
        {
            const double ratio = fileRate / targetRate;
            const int outLen = std::max (1, (int) std::floor ((len - 8) / ratio));
            track->audio.setSize (2, outLen);
            for (int ch = 0; ch < 2; ++ch)
            {
                juce::LagrangeInterpolator interp;
                interp.process (ratio, src.getReadPointer (ch), track->audio.getWritePointer (ch), outLen);
            }
        }
        if (cancelled()) return;

        track->rate = targetRate;
        track->name = file.getFileNameWithoutExtension();
        track->path = file.getFullPathName();
        track->seconds = len / fileRate;
        track->truncated = reader->lengthInSamples > maxLen;

        std::lock_guard<std::mutex> lock (refMutex);
        if (gen != loadGeneration.load()) return;
        auto* raw = track.get();
        refStore.push_back (std::move (track));
        currentRef.store (raw, std::memory_order_release);
        retireAfter = blockCounter.load() + 2;
        refStatus.store (RefStatus::Ready);
    });
}

void MasterCheckProcessor::clearReference()
{
    ++loadGeneration;
    {
        std::lock_guard<std::mutex> lock (refMutex);
        currentRef.store (nullptr, std::memory_order_release);
        retireAfter = blockCounter.load() + 2;
        pendingPath.clear();
        refError.clear();
    }
    refStatus.store (RefStatus::None);
    apvts.state.removeProperty ("refPath", nullptr);
}

juce::String MasterCheckProcessor::getRefError() const
{
    std::lock_guard<std::mutex> lock (refMutex);
    return refError;
}

float MasterCheckProcessor::referenceLufs() const
{
    if (auto* r = currentRef.load()) return r->integrated;
    return -14.0f;
}

juce::String MasterCheckProcessor::referenceName() const
{
    if (auto* r = currentRef.load()) return r->name;
    return {};
}

bool MasterCheckProcessor::canLearnEq() const
{
    return currentRef.load() != nullptr && mixAnalyser.secondsAnalysed() >= kMinLearnSeconds;
}

bool MasterCheckProcessor::learnMatchEq()
{
    auto* ref = currentRef.load();
    if (ref == nullptr || ! canLearnEq()) return false;

    std::array<float, mc::spec::kBands> diff {};
    for (int b = 0; b < mc::spec::kBands; ++b)
        diff[(size_t) b] = ref->spectrum[(size_t) b] - mixBands[(size_t) b];

    float gains[mc::MatchEq::kBands] {};
    mc::MatchEq::fit (diff, gains);
    for (int b = 0; b < mc::MatchEq::kBands; ++b) eqLearned[(size_t) b].store (gains[b]);
    storeEqInState();

    if (auto* p = apvts.getParameter ("eqon"))
    {
        p->beginChangeGesture(); p->setValueNotifyingHost (1.0f); p->endChangeGesture();
    }
    return true;
}

void MasterCheckProcessor::clearMatchEq()
{
    for (auto& g : eqLearned) g.store (0.0f);
    storeEqInState();
    if (auto* p = apvts.getParameter ("eqon"))
    {
        p->beginChangeGesture(); p->setValueNotifyingHost (0.0f); p->endChangeGesture();
    }
}

void MasterCheckProcessor::storeEqInState()
{
    juce::StringArray s;
    for (auto& g : eqLearned) s.add (juce::String (g.load(), 2));
    apvts.state.setProperty ("eqGains", s.joinIntoString (","), nullptr);
}

//==============================================================================
#ifdef SPARK_DEMO
namespace
{
// A synthetic "song" for screenshots: kick, snare, hats, bass, chords and a noise bed, with verse/chorus.
struct DemoSynth
{
    double b[7] {};
    juce::Random rng;
    explicit DemoSynth (int seed) : rng (seed) {}
    float pink()
    {
        const double w = (rng.nextFloat() * 2.0 - 1.0) * 0.08;
        b[0] = 0.99886 * b[0] + w * 0.0555179; b[1] = 0.99332 * b[1] + w * 0.0750759; b[2] = 0.96900 * b[2] + w * 0.1538520;
        b[3] = 0.86650 * b[3] + w * 0.3104856; b[4] = 0.55000 * b[4] + w * 0.5329522; b[5] = -0.7616 * b[5] - w * 0.0168980;
        const double p = b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362; b[6] = w * 0.115926;
        return (float) p;
    }
};

void demoSong (juce::AudioBuffer<float>& buf, long& t, DemoSynth& syn, double sr)
{
    const double twoPi = juce::MathConstants<double>::pi * 2.0;
    for (int i = 0; i < buf.getNumSamples(); ++i, ++t)
    {
        const double s = (double) t / sr, beat = std::fmod (s, 0.5), bar = std::fmod (s, 2.0);
        const double section = std::fmod (s, 32.0) < 8.0 ? 0.5 : 1.0;
        double x = 0.8 * std::sin (twoPi * (48.0 + 70.0 * std::exp (-beat * 30)) * beat) * std::exp (-beat * 7);
        if ((bar > 0.5 && bar < 1.0) || bar > 1.5)
            x += 0.45 * syn.pink() * 6.0 * std::exp (-std::fmod (s + 0.5, 1.0) * 14);
        x += section * 0.10 * (syn.rng.nextFloat() * 2 - 1) * std::exp (-std::fmod (s, 0.125) * 45);
        double bass = 0.0, chord = 0.0;
        for (int h = 1; h <= 6; ++h) bass += std::sin (twoPi * 55.0 * h * s) / (h * 1.6);
        for (double f : { 220.0, 261.6, 329.6, 392.0 })
            for (int h = 1; h <= 8; ++h) chord += std::sin (twoPi * f * h * s + h) / (h * h * 1.2);
        x += section * (0.22 * bass + 0.06 * chord) + section * 0.5 * syn.pink();
        const double w = section * 0.05 * std::sin (twoPi * 0.3 * s) * chord;
        buf.setSample (0, i, (float) (x * section + w));
        buf.setSample (1, i, (float) (x * section - w));
    }
}
}

void MasterCheckProcessor::runDemo (int numSamples)
{
    static bool prepared = false;
    static long t = 0;
    static DemoSynth syn (11);
    if (! prepared)
    {
        prepareToPlay (48000.0, 1 << 16);
        prepared = true;

        // Write a punchier, brighter, louder "reference" and load it
        auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Club Reference.wav");
        juce::AudioBuffer<float> ref (2, 48000 * 40);
        long rt = 0; DemoSynth rs (3);
        demoSong (ref, rt, rs, 48000.0);
        mc::MatchEq shape; const float tone[mc::MatchEq::kBands] = { 4, 3, 1, -1, -1, 0, 1, 2, 3, 4 };   // more sub and air
        shape.setGains (48000.0, tone);
        for (int i = 0; i < ref.getNumSamples(); ++i)
        {
            float l = ref.getSample (0, i), r = ref.getSample (1, i);
            shape.process (l, r);
            ref.setSample (0, i, 0.95f * std::tanh (1.8f * l));
            ref.setSample (1, i, 0.95f * std::tanh (1.8f * r));
        }
        file.deleteFile();
        juce::WavAudioFormat wav;
        if (auto out = std::unique_ptr<juce::OutputStream> (file.createOutputStream()))
            if (auto* w = wav.createWriterFor (out.get(), 48000.0, 2, 24, {}, 0))
            {
                out.release();
                std::unique_ptr<juce::AudioFormatWriter> writer (w);
                writer->writeFromAudioSampleBuffer (ref, 0, ref.getNumSamples());
            }
        loadReference (file);
        for (int i = 0; i < 200 && refStatus.load() == RefStatus::Loading; ++i) juce::Thread::sleep (50);
    }
    if (numSamples <= 0) return;

    juce::AudioBuffer<float> buf (2, numSamples);
    demoSong (buf, t, syn, 48000.0);
    juce::MidiBuffer midi;
    processBlock (buf, midi);
    timerCallback();
}
#endif

juce::AudioProcessorEditor* MasterCheckProcessor::createEditor()
{
    return new MasterCheckEditor (*this);
}

void MasterCheckProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void MasterCheckProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    apvts.replaceState (juce::ValueTree::fromXml (*xml));

    juce::StringArray gains;
    gains.addTokens (apvts.state.getProperty ("eqGains").toString(), ",", {});
    for (int b = 0; b < mc::MatchEq::kBands; ++b)
        eqLearned[(size_t) b].store (b < gains.size() ? juce::jlimit (-mc::MatchEq::kMaxGain, mc::MatchEq::kMaxGain, gains[b].getFloatValue()) : 0.0f);

    const auto path = apvts.state.getProperty ("refPath").toString();
    if (path.isNotEmpty())
    {
        std::lock_guard<std::mutex> lock (refMutex);
        pendingPath = path;
        reloadPending.store (true);   // loaded by the timer on the message thread
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MasterCheckProcessor();
}
