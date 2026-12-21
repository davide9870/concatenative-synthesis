#include "PluginProcessor.h"

#include "ParameterLayout.h"
#include "PluginEditor.h"
#include "cs/corpus/ToGrainCorpus.h"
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
                         // 8 canali discreti: il layout dello Speaker Setup usa i primi 2, 4 o 8 (§5).
                         .withOutput("Output", juce::AudioChannelSet::discreteChannels(8), true)),
      apvts(*this, nullptr, kStateId, createParameterLayout())
{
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
    // Ogni nuova versione del corpus (thread di lavoro) diventa un corpus pronto per il motore dei grani.
    corpusManager.onCorpusChanged = [this](std::shared_ptr<const Corpus> c) {
        setSynthCorpus(c != nullptr ? synth::PreparedCorpus::make(toGrainCorpus(*c)) : nullptr);
    };
    for (const auto& id : outputReader.ids())
    {
        auto* ptr = apvts.getRawParameterValue(id);
        jassert(ptr != nullptr);
        outputParamPtrs.push_back(ptr);
    }
    outputValues.assign(outputParamPtrs.size(), 0.0f);
    engine.setSink(&spatializer);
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
    spatializer.prepare(sampleRate, synthMaxBlock);
    spatializer.setModulationSeed(synthSeed ^ 0xA5A5A5A5ull);
    inputCopy.setSize(2, synthMaxBlock);
    corpusManager.setWorkingSampleRate(sampleRate); // i file del corpus seguono la frequenza dell'host

    // Live Audio: buffer per il blocco più lungo annunciato dall'host, analizzatore per questa frequenza.
    const size_t cap = size_t(juce::jmax(64, samplesPerBlock));
    liveMono.assign(cap, 0.0f);
    envGain.assign(cap, 1.0f);
    liveSampleRate = sampleRate;
    liveInput.prepare(sampleRate, lp.inputGain->load());
    envFollower.prepare(sampleRate);
    liveAnalyzer.configure(currentLiveConfig());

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

void ConcatSynthProcessor::readHostTime(synth::HostTime& host) noexcept
{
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
}

void ConcatSynthProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused(midi);

    const int numIn = juce::jmin(getTotalNumInputChannels(), buffer.getNumChannels());
    const int numOut = juce::jmin(getTotalNumOutputChannels(), buffer.getNumChannels(), spatial::kMaxSpeakers);
    const int numSamples = buffer.getNumSamples();
    if (synthMaxBlock <= 0)
    {
        buffer.clear();
        return;
    }

    for (size_t i = 0; i < synthParamPtrs.size(); ++i)
        synthValues[i] = synthParamPtrs[i]->load(std::memory_order_relaxed);
    synthReader.read(synthValues.data(), synthParams);
    for (size_t i = 0; i < outputParamPtrs.size(); ++i)
        outputValues[i] = outputParamPtrs[i]->load(std::memory_order_relaxed);
    outputReader.read(outputValues.data(), outputParams);

    synth::HostTime host;
    readHostTime(host);
    hostBpm.store(host.bpm, std::memory_order_relaxed);
    for (int ch = 0; ch < juce::jmin(numIn, 2); ++ch)
    {
        const float pk = buffer.getMagnitude(ch, 0, numSamples);
        auto& m = inputPeak[size_t(ch)];
        float prev = m.load(std::memory_order_relaxed);
        while (pk > prev && !m.compare_exchange_weak(prev, pk, std::memory_order_relaxed))
        {
        }
    }
    auto* corpus = corpusExchange.acquire();
    const double samplesPerBeat = getSampleRate() * 60.0 / juce::jmax(1.0, host.bpm);

    // Live Audio ed envelope follower leggono l'ingresso prima che Direct lo riscriva.
    processLive(buffer, numSamples);
    // In Live Audio il target del kNN viene dall'analisi dell'ingresso (inattivo in XY Control).
    engine.setLiveTarget(getLiveTarget());

    // A pezzi di synthMaxBlock: ingresso copiato, uscita azzerata, poi Direct (nona voce) e grani nel panner.
    std::array<float*, spatial::kMaxSpeakers> out {};
    for (int start = 0; start < numSamples; start += synthMaxBlock)
    {
        const int n = juce::jmin(synthMaxBlock, numSamples - start);
        if (start > 0)
            host.ppqAtBlockStart += double(synthMaxBlock) / samplesPerBeat;

        for (int ch = 0; ch < 2; ++ch)
        {
            if (numIn > 0)
                inputCopy.copyFrom(ch, 0, buffer, juce::jmin(ch, numIn - 1), start, n);
            else
                inputCopy.clear(ch, 0, n);
        }
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            buffer.clear(ch, start, n);
        for (int ch = 0; ch < numOut; ++ch)
            out[size_t(ch)] = buffer.getWritePointer(ch, start);

        spatializer.beginBlock(outputParams, host.playing, out.data(), numOut, n);
        spatializer.mixDirect(inputCopy.getReadPointer(0), inputCopy.getReadPointer(1));
        // Envelope follower sui grani del corpus, prima del panner (non su Direct). Oltre il blocco annunciato
        // envGain è tutto all'ultimo valore, quindi basta l'inizio del buffer.
        if (envFollowActive)
        {
            const int cap = int(envGain.size());
            spatializer.setGrainGain(start + n <= cap ? envGain.data() + start : envGain.data());
        }
        engine.process(corpus, synthParams, host, n);
        spatializer.endBlock();
    }

    // Ascolto della vista Edit, fuori dal panner.
    if (numOut > 0)
        monitor.process(corpus != nullptr ? &corpus->corpus : nullptr, getSampleRate(), buffer.getWritePointer(0),
                        numOut > 1 ? buffer.getWritePointer(1) : nullptr, numSamples);

    // Ultimo grano suonato (non silenziato) per la vista Play.
    const auto numEvents = engine.numEvents();
    for (auto i = numEvents - 1; i >= juce::jmax(lastEventSeen, numEvents - synth::GrainEngine::kEventLog); --i)
        if (!engine.event(i).muted)
        {
            lastPlayedUnit.store(engine.event(i).unit, std::memory_order_relaxed);
            break;
        }
    lastEventSeen = numEvents;
}

void ConcatSynthProcessor::setSynthCorpus(std::unique_ptr<synth::PreparedCorpus> corpus)
{
    // Chiamata dal thread di lavoro del corpus (onCorpusChanged) o dai test: la copia per la vista è protetta
    // da un lock che il thread audio non usa mai.
    auto display = corpus != nullptr ? std::make_shared<const CorpusDisplay>(CorpusDisplay::from(corpus->corpus)) : nullptr;
    {
        const juce::SpinLock::ScopedLockType sl(displayLock);
        displayCorpus = std::move(display);
    }
    lastPlayedUnit.store(-1, std::memory_order_relaxed);
    corpusExchange.publish(std::move(corpus));
}

void ConcatSynthProcessor::clearCorpus()
{
    // Sound Corpus › Clear: svuota tutte le voci; il motore e la vista si aggiornano da onCorpusChanged.
    corpusManager.clearAll();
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
    envFollowActive = ef.on;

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
    return new ui::PluginEditor(*this);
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
