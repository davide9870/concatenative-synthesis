#pragma once

#include "CorpusManager.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>

namespace cs
{

// Milestone 1: scheletro. Parametri e stato completi; l'audio fa solo il passaggio Direct.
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

    static const juce::Identifier kStateId;
    static const juce::Identifier kCorpusId;
    static const juce::Identifier kVoiceId;
    static const juce::Identifier kVersionId;

private:
    void ensureCorpusNode();

    juce::AudioProcessorValueTreeState apvts;
    CorpusManager corpusManager;

    std::atomic<float>* directEnable = nullptr;
    std::atomic<float>* directGainDb = nullptr;
    juce::SmoothedValue<float> directGain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ConcatSynthProcessor)
};

} // namespace cs
