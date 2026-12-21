#pragma once

#include "CorpusManager.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include "cs/synth/GrainEngine.h"
#include "cs/synth/SynthParams.h"

#include <atomic>
#include <memory>
#include <vector>

namespace cs
{

// Milestone 1: parametri, stato e passaggio Direct. Milestone 4: motore dei grani (uscita stereo provvisoria).
class ConcatSynthProcessor final : public juce::AudioProcessor
{
public:
    ConcatSynthProcessor();
    ~ConcatSynthProcessor() override = default;

    // AudioProcessor
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override;
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // Accesso per editor, CLI e test
    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    // Nodo dello stato con il corpus (file, segmentazione, descrittori): riempito dalla Milestone 2.
    juce::ValueTree getCorpusState() { return apvts.state.getChildWithName(kCorpusId); }
    // Corpus: importazione, segmentazione e analisi su thread di lavoro (Milestone 2).
    CorpusManager& getCorpusManager() noexcept { return corpusManager; }

    // Thread dei messaggi: nuovo corpus per il motore dei grani (nullptr = vuoto).
    // La conversione dal corpus della Milestone 2 avviene prima, su un thread di lavoro.
    void setSynthCorpus(std::unique_ptr<synth::PreparedCorpus> corpus) { corpusExchange.publish(std::move(corpus)); }
    // Seme del generatore casuale del motore (render ripetibili). Chiamare prima di prepareToPlay o a motore fermo.
    void setSynthSeed(std::uint64_t seed) noexcept { synthSeed = seed; }
    const synth::GrainEngine& getGrainEngine() const noexcept { return engine; }

    static const juce::Identifier kStateId;
    static const juce::Identifier kCorpusId;
    static const juce::Identifier kVoiceId;
    static const juce::Identifier kVersionId;

private:
    void ensureCorpusNode();
    void renderGrains(juce::AudioBuffer<float>& buffer, int numSamples) noexcept;

    juce::AudioProcessorValueTreeState apvts;
    // Dichiarato prima di corpusManager: il thread di lavoro del corpus pubblica qui finché non si ferma.
    synth::CorpusExchange corpusExchange;
    CorpusManager corpusManager;

    std::atomic<float>* directEnable = nullptr;
    std::atomic<float>* directGainDb = nullptr;
    juce::SmoothedValue<float> directGain;

    // Motore dei grani (Milestone 4)
    synth::GrainEngine engine;
    synth::SynthParamReader synthReader;
    std::vector<std::atomic<float>*> synthParamPtrs;
    std::vector<float> synthValues;
    synth::SynthParams synthParams;
    std::uint64_t synthSeed = 0x5EED;
    int synthMaxBlock = 0;
    juce::AudioBuffer<float> synthMix;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ConcatSynthProcessor)
};

} // namespace cs
