#include "PluginProcessor.h"

#include "ParameterLayout.h"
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

ConcatSynthProcessor::ConcatSynthProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, kStateId, createParameterLayout())
{
    directEnable = apvts.getRawParameterValue("OutputDirectEnable");
    directGainDb = apvts.getRawParameterValue("OutputDirect");
    jassert(directEnable != nullptr && directGainDb != nullptr);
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
    synthMix.setSize(2, synthMaxBlock);

    corpusManager.setWorkingSampleRate(sampleRate); // i file del corpus seguono la frequenza dell'host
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
