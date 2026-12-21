#include "PluginProcessor.h"

#include "ParameterLayout.h"
#include "PluginEditor.h"
#include "cs/DspUtils.h"
#include "cs/Parameters.h"
#include "cs/Version.h"

namespace cs
{

const juce::Identifier ConcatSynthProcessor::kStateId { "ConcatenativeSynthesis" };
const juce::Identifier ConcatSynthProcessor::kCorpusId { "Corpus" };
const juce::Identifier ConcatSynthProcessor::kVoiceId { "Voice" };
const juce::Identifier ConcatSynthProcessor::kVersionId { "stateVersion" };

ConcatSynthProcessor::ConcatSynthProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         // 8 canali discreti: il layout dello Speaker Setup usa i primi 2, 4 o 8 (§5).
                         .withOutput("Output", juce::AudioChannelSet::discreteChannels(8), true)),
      apvts(*this, nullptr, kStateId, createParameterLayout())
{
    for (const auto& id : synthReader.ids())
    {
        auto* ptr = apvts.getRawParameterValue(id);
        jassert(ptr != nullptr);
        synthParamPtrs.push_back(ptr);
    }
    synthValues.assign(synthParamPtrs.size(), 0.0f);
    for (const auto& id : outputReader.ids())
    {
        auto* ptr = apvts.getRawParameterValue(id);
        jassert(ptr != nullptr);
        outputParamPtrs.push_back(ptr);
    }
    outputValues.assign(outputParamPtrs.size(), 0.0f);
    engine.setSink(&spatializer);
    ensureCorpusNode();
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
        engine.process(corpus, synthParams, host, n);
        spatializer.endBlock();
    }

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
    displayCorpus = corpus != nullptr ? std::make_shared<const CorpusDisplay>(CorpusDisplay::from(corpus->corpus)) : nullptr;
    lastPlayedUnit.store(-1, std::memory_order_relaxed);
    corpusExchange.publish(std::move(corpus));
}

void ConcatSynthProcessor::clearCorpus()
{
    // Sound Corpus › Clear: svuota il motore e i dati delle voci nello stato (file, segmenti, descrittori).
    setSynthCorpus(nullptr);
    auto node = getCorpusState();
    for (int v = 0; v < node.getNumChildren(); ++v)
    {
        auto voice = node.getChild(v);
        voice.removeAllChildren(nullptr);
        for (int p = voice.getNumProperties(); --p >= 0;)
            if (voice.getPropertyName(p) != juce::Identifier("index"))
                voice.removeProperty(voice.getPropertyName(p), nullptr);
    }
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
}

} // namespace cs

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new cs::ConcatSynthProcessor();
}
