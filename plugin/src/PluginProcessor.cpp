#include "PluginProcessor.h"

#include "ParameterLayout.h"
#include "cs/DspUtils.h"
#include "cs/Parameters.h"
#include "cs/Version.h"

namespace cs
{

const juce::Identifier ConcatSynthProcessor::kStateId { "ConcatenativeSynthesis" };
const juce::Identifier ConcatSynthProcessor::kCorpusId { "Corpus" };
const juce::Identifier ConcatSynthProcessor::kVoiceId { "Voice" };
const juce::Identifier ConcatSynthProcessor::kVersionId { "stateVersion" };
const juce::Identifier ConcatSynthProcessor::kLiveCalibrationId { "LiveCalibration" };

ConcatSynthProcessor::ConcatSynthProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, kStateId, createParameterLayout())
{
    directEnable = apvts.getRawParameterValue("OutputDirectEnable");
    directGainDb = apvts.getRawParameterValue("OutputDirect");
    jassert(directEnable != nullptr && directGainDb != nullptr);

    auto raw = [this](const char* id) {
        auto* p = apvts.getRawParameterValue(id);
        jassert(p != nullptr);
        return p;
    };
    lp.controlMode = raw("ControlMode");
    lp.inputGain = raw("InputGain");
    lp.inputMode = raw("InputMode");
    lp.analysisActive = raw("LiveAnalysisActive");
    lp.calibrate = raw("LiveCalibrate");
    lp.weights = { raw("LivePitchWeight"), raw("LivePeriodicityWeight"), raw("LiveLoudnessWeight"),
                   raw("LiveBrightnessWeight") };
    lp.envOn = raw("EnvelopeFollow");
    lp.envSharpness = raw("EnvFollowSharpness");
    lp.envGate = raw("EnvFollowGate");
    lp.envAttack = raw("EnvFollowAttack");
    lp.envRelease = raw("EnvFollowRelease");
    lastAudioType = int(apvts.getRawParameterValue("LiveAudioType")->load());

    for (const auto& id : synthReader.ids())
    {
        auto* ptr = apvts.getRawParameterValue(id);
        jassert(ptr != nullptr);
        synthParamPtrs.push_back(ptr);
    }
    synthValues.assign(synthParamPtrs.size(), 0.0f);
    ensureCorpusNode();
    liveTimer.startTimerHz(20);
}

ConcatSynthProcessor::~ConcatSynthProcessor()
{
    liveTimer.stopTimer();
}

const juce::String ConcatSynthProcessor::getName() const
{
    return kPluginName;
}

void ConcatSynthProcessor::ensureCorpusNode()
{
    apvts.state.setProperty(kVersionId, kStateVersion, nullptr);
    auto corpus = apvts.state.getChildWithName(kCorpusId);
    if (!corpus.isValid())
    {
        corpus = juce::ValueTree(kCorpusId);
        apvts.state.appendChild(corpus, nullptr);
    }
    for (int v = corpus.getNumChildren(); v < kNumVoices; ++v)
    {
        juce::ValueTree voice(kVoiceId);
        voice.setProperty("index", v, nullptr);
        corpus.appendChild(voice, nullptr);
    }
}

void ConcatSynthProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    synthMaxBlock = juce::jmax(64, samplesPerBlock);
    engine.prepare(sampleRate, synthMaxBlock);
    engine.setSeed(synthSeed);
    synthMix.setSize(2, synthMaxBlock);

    corpusManager.setWorkingSampleRate(sampleRate); // i file del corpus seguono la frequenza dell'host

    // Live Audio: buffer per il blocco più lungo annunciato dall'host, analizzatore per questa frequenza.
    const size_t cap = size_t(juce::jmax(64, samplesPerBlock));
    liveMono.assign(cap, 0.0f);
    envGain.assign(cap, 1.0f);
    liveSampleRate = sampleRate;
    liveInput.prepare(sampleRate, lp.inputGain->load());
    envFollower.prepare(sampleRate);
    liveAnalyzer.configure(currentLiveConfig());

    directGain.reset(sampleRate, 0.02); // rampa di 20 ms contro i click
    const bool on = directEnable->load() >= 0.5f;
    directGain.setCurrentAndTargetValue(on ? dbToGain(directGainDb->load()) : 0.0f);
}

bool ConcatSynthProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    // Ingresso stereo; uscita 2, 4 o 8 canali secondo lo Speaker Setup (§5).
    if (layouts.getMainInputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    const auto out = layouts.getMainOutputChannelSet();
    const int n = out.size();
    return n == 2 || n == 4 || n == 8;
}

void ConcatSynthProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused(midi);

    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    // Live Audio ed envelope follower leggono l'ingresso prima che Direct lo riscriva.
    processLive(buffer, numSamples);

    // Direct: l'ingresso stereo passa ai primi due canali di uscita (§2.9).
    const bool on = directEnable->load(std::memory_order_relaxed) >= 0.5f;
    directGain.setTargetValue(on ? dbToGain(directGainDb->load(std::memory_order_relaxed)) : 0.0f);

    const float g0 = directGain.getCurrentValue();
    directGain.skip(numSamples);
    const float g1 = directGain.getCurrentValue();

    const int directCh = juce::jmin(numIn, numOut, 2);
    for (int ch = 0; ch < directCh; ++ch)
    {
        if (juce::exactlyEqual(g0, g1))
            buffer.applyGain(ch, 0, numSamples, g1);
        else
            buffer.applyGainRamp(ch, 0, numSamples, g0, g1);
    }

    for (int ch = directCh; ch < numOut; ++ch)
        buffer.clear(ch, 0, numSamples);

    renderGrains(buffer, numSamples);
}

void ConcatSynthProcessor::renderGrains(juce::AudioBuffer<float>& buffer, int numSamples) noexcept
{
    if (synthMaxBlock <= 0 || buffer.getNumChannels() < 2)
        return;

    for (size_t i = 0; i < synthParamPtrs.size(); ++i)
        synthValues[i] = synthParamPtrs[i]->load(std::memory_order_relaxed);
    synthReader.read(synthValues.data(), synthParams);

    synth::HostTime host;
    if (auto* ph = getPlayHead())
        if (const auto pos = ph->getPosition())
        {
            if (const auto bpm = pos->getBpm())
                host.bpm = *bpm;
            host.playing = pos->getIsPlaying();
            if (const auto ppq = pos->getPpqPosition())
            {
                host.hasPpq = true;
                host.ppqAtBlockStart = *ppq;
            }
        }

    auto* corpus = corpusExchange.acquire();
    const double samplesPerBeat = getSampleRate() * 60.0 / juce::jmax(1.0, host.bpm);

    // Uscita provvisoria: somma stereo degli 8 bus delle voci sui canali 1-2 (VBAP nella Milestone 6).
    for (int start = 0; start < numSamples; start += synthMaxBlock)
    {
        const int n = juce::jmin(synthMaxBlock, numSamples - start);
        host.ppqAtBlockStart += start > 0 ? double(synthMaxBlock) / samplesPerBeat : 0.0;
        engine.process(corpus, synthParams, host, n);
        synthMix.clear(0, n);
        synthMix.clear(1, n);
        engine.mixToStereo(synthMix.getWritePointer(0), synthMix.getWritePointer(1), n);
        buffer.addFrom(0, start, synthMix, 0, 0, n);
        buffer.addFrom(1, start, synthMix, 1, 0, n);
    }
}

live::LiveAnalysisConfig ConcatSynthProcessor::currentLiveConfig() const
{
    live::LiveAnalysisConfig c;
    c.sampleRate = liveSampleRate > 0.0 ? liveSampleRate : 48000.0;
    c.winSizeMs = int(apvts.getRawParameterValue("LiveWinSize")->load());
    c.hopSizeMs = int(apvts.getRawParameterValue("LiveHopSize")->load());
    c.downsampling = int(apvts.getRawParameterValue("LiveDownsampling")->load());
    c.periodicityThresh = apvts.getRawParameterValue("LivePeriodicityThresh")->load();
    return c;
}

void ConcatSynthProcessor::processLive(const juce::AudioBuffer<float>& input, int numSamples) noexcept
{
    if (liveMono.empty())
        return;

    const int numIn = getTotalNumInputChannels();
    const float* left = numIn > 0 ? input.getReadPointer(0) : nullptr;
    const float* right = numIn > 1 ? input.getReadPointer(1) : nullptr;

    live::LiveControls controls;
    // pipo~ @active = LiveAnalysisActive && ControlMode = Live Audio
    controls.enabled = lp.controlMode->load(std::memory_order_relaxed) >= 0.5f
                       && lp.analysisActive->load(std::memory_order_relaxed) >= 0.5f;
    controls.calibrate = lp.calibrate->load(std::memory_order_relaxed) >= 0.5f;
    for (size_t i = 0; i < controls.weights.size(); ++i)
        controls.weights[i] = lp.weights[i]->load(std::memory_order_relaxed);

    live::EnvelopeFollowerParams ef;
    ef.on = lp.envOn->load(std::memory_order_relaxed) >= 0.5f;
    ef.sharpness = lp.envSharpness->load(std::memory_order_relaxed);
    ef.gateDb = lp.envGate->load(std::memory_order_relaxed);
    ef.attackMs = lp.envAttack->load(std::memory_order_relaxed);
    ef.releaseMs = lp.envRelease->load(std::memory_order_relaxed);

    const float gainDb = lp.inputGain->load(std::memory_order_relaxed);
    const auto mode = live::InputMode(juce::jlimit(0, 2, int(lp.inputMode->load(std::memory_order_relaxed))));

    // L'host può superare il blocco annunciato: si procede a pezzi; il guadagno dell'envelope
    // copre i primi cap campioni e oltre resta all'ultimo valore.
    const int cap = int(liveMono.size());
    for (int start = 0; start < numSamples; start += cap)
    {
        const int n = juce::jmin(cap, numSamples - start);
        liveInput.process(left != nullptr ? left + start : nullptr, right != nullptr ? right + start : nullptr,
                          liveMono.data(), n, gainDb, mode);
        liveAnalyzer.process(liveMono.data(), n, controls);
        envFollower.process(liveMono.data(), envGain.data(), n, ef);
    }
    if (numSamples > cap)
        std::fill(envGain.begin(), envGain.end(), envFollower.lastGain());
    envFollowerMeterDb.store(live::EnvelopeFollower::meterDb(envFollower.lastGain()), std::memory_order_relaxed);
}

void ConcatSynthProcessor::applyEnvelopeFollower(juce::AudioBuffer<float>& corpusOut, int startSample,
                                                 int numSamples) const noexcept
{
    const int cap = int(envGain.size());
    for (int ch = 0; ch < corpusOut.getNumChannels(); ++ch)
    {
        float* d = corpusOut.getWritePointer(ch);
        for (int i = 0; i < numSamples; ++i)
        {
            const int k = juce::jmin(startSample + i, cap - 1);
            d[i] *= envGain[size_t(k)];
        }
    }
}

void ConcatSynthProcessor::setParamValue(const char* id, float value)
{
    if (auto* p = apvts.getParameter(id))
        p->setValueNotifyingHost(p->convertTo0to1(value));
}

void ConcatSynthProcessor::updateLiveFromMessageThread()
{
    // Audio Type: preset dei pesi (umenu "1 1 0 0, 0.5 0.5 0.5 0.5, 0 0 1 1"), solo quando cambia.
    const int audioType = int(apvts.getRawParameterValue("LiveAudioType")->load());
    if (audioType != lastAudioType)
    {
        lastAudioType = audioType;
        const auto w = live::audioTypeWeights(audioType);
        setParamValue("LivePitchWeight", w[0]);
        setParamValue("LivePeriodicityWeight", w[1]);
        setParamValue("LiveLoudnessWeight", w[2]);
        setParamValue("LiveBrightnessWeight", w[3]);
    }

    if (liveSampleRate > 0.0)
    {
        const auto cfg = currentLiveConfig();
        if (!(cfg == liveAnalyzer.requestedConfig()))
            liveAnalyzer.configure(cfg);
    }
    liveAnalyzer.collectGarbage();
}

void ConcatSynthProcessor::resetLiveCalibration()
{
    // R: "set 0" su Calibrate, "scaling off", IsCalibrated 0.
    liveAnalyzer.requestCalibrationReset();
    liveAnalyzer.setCalibration({});
    setParamValue("LiveCalibrate", 0.0f);
}

void ConcatSynthProcessor::resetLiveAnalysis()
{
    for (const char* id : { "LiveWinSize", "LiveHopSize", "LiveDownsampling", "LivePeriodicityThresh" })
        if (auto* p = apvts.getParameter(id))
            p->setValueNotifyingHost(p->getDefaultValue());
}

void ConcatSynthProcessor::resetLiveWeights()
{
    for (const char* id : { "LivePitchWeight", "LivePeriodicityWeight", "LiveLoudnessWeight", "LiveBrightnessWeight" })
        if (auto* p = apvts.getParameter(id))
            p->setValueNotifyingHost(p->getDefaultValue());
}

juce::AudioProcessorEditor* ConcatSynthProcessor::createEditor()
{
    // Interfaccia provvisoria: quella completa (artboard A) arriva nella Milestone 7.
    auto* editor = new juce::GenericAudioProcessorEditor(*this);
    editor->setSize(720, 640);
    return editor;
}

void ConcatSynthProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    auto corpusNode = state.getChildWithName(kCorpusId);
    corpusManager.writeState(corpusNode);

    // Calibrazione del Live Audio (dict LiveAnalysisCalibration + LiveAnalysisIsCalibrated).
    state.removeChild(state.getChildWithName(kLiveCalibrationId), nullptr);
    const auto cal = liveAnalyzer.calibration();
    juce::ValueTree calNode(kLiveCalibrationId);
    calNode.setProperty("calibrated", cal.calibrated, nullptr);
    for (int i = 0; i < live::kNumLiveDescr; ++i)
    {
        calNode.setProperty("min" + juce::String(i), cal.min[size_t(i)], nullptr);
        calNode.setProperty("max" + juce::String(i), cal.max[size_t(i)], nullptr);
    }
    state.appendChild(calNode, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void ConcatSynthProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName(kStateId))
        return;

    auto tree = juce::ValueTree::fromXml(*xml);
    // Versioni future: qui si migrano gli stati più vecchi (tree[kVersionId] < kStateVersion).
    apvts.replaceState(tree);
    ensureCorpusNode();
    corpusManager.readState(getCorpusState());

    live::LiveCalibration cal;
    const auto calNode = apvts.state.getChildWithName(kLiveCalibrationId);
    if (calNode.isValid())
    {
        cal.calibrated = bool(calNode.getProperty("calibrated", false));
        for (int i = 0; i < live::kNumLiveDescr; ++i)
        {
            cal.min[size_t(i)] = float(calNode.getProperty("min" + juce::String(i), 0.0f));
            cal.max[size_t(i)] = float(calNode.getProperty("max" + juce::String(i), 0.0f));
        }
    }
    liveAnalyzer.setCalibration(cal);
    // I pesi salvati prevalgono sul preset Audio Type salvato.
    lastAudioType = int(apvts.getRawParameterValue("LiveAudioType")->load());
}

} // namespace cs

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new cs::ConcatSynthProcessor();
}
