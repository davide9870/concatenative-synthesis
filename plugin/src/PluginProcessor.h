#pragma once

#include "CorpusManager.h"
#include "cs/live/EnvelopeFollower.h"
#include "cs/live/LiveAnalyzer.h"
#include "cs/live/LiveInput.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <vector>

namespace cs
{

// Milestone 1: scheletro. Parametri e stato completi; l'audio fa solo il passaggio Direct.
class ConcatSynthProcessor final : public juce::AudioProcessor
{
public:
    ConcatSynthProcessor();
    ~ConcatSynthProcessor() override;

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

    // Live Audio (Milestone 5). Target per il kNN, aggiornato in processBlock (thread audio).
    const live::LiveTarget& getLiveTarget() const noexcept { return liveAnalyzer.target(); }
    // Guadagno dell'envelope follower per campione del blocco corrente (thread audio). Va applicato
    // all'uscita del corpus (mc.*~ prima di OutputWindow), non al segnale Direct.
    void applyEnvelopeFollower(juce::AudioBuffer<float>& corpusOut, int startSample, int numSamples) const noexcept;
    const float* getEnvelopeGain() const noexcept { return envGain.data(); }

    // Display e meter (qualsiasi thread).
    std::array<float, live::kNumLiveDescr> getLiveDisplay() const noexcept { return liveAnalyzer.display(); }
    float takeInputPeak() noexcept { return liveInput.takePeak(); }
    float getEnvFollowerMeterDb() const noexcept { return envFollowerMeterDb.load(std::memory_order_relaxed); }
    bool isLiveCalibrated() const noexcept { return liveAnalyzer.calibration().calibrated; }

    // Comandi R della vista Live Audio (thread dei messaggi).
    void resetLiveCalibration();  // LiveAnalysisCalibrationReset
    void resetLiveAnalysis();     // LiveAnalysisReset: finestra, hop, downsampling, soglia
    void resetLiveWeights();      // LiveWeightsReset
    // Controlli periodici fuori dal thread audio: preset Audio Type, nuova configurazione
    // dell'analisi live, memoria da liberare. Chiamato dal timer; pubblico per i test.
    void updateLiveFromMessageThread();

    static const juce::Identifier kLiveCalibrationId;
    static const juce::Identifier kStateId;
    static const juce::Identifier kCorpusId;
    static const juce::Identifier kVoiceId;
    static const juce::Identifier kVersionId;

private:
    void ensureCorpusNode();
    void processLive(const juce::AudioBuffer<float>& input, int numSamples) noexcept;
    live::LiveAnalysisConfig currentLiveConfig() const;
    void setParamValue(const char* id, float value);

    struct LiveTimer final : juce::Timer
    {
        explicit LiveTimer(ConcatSynthProcessor& p) : owner(p) {}
        void timerCallback() override { owner.updateLiveFromMessageThread(); }
        ConcatSynthProcessor& owner;
    };

    juce::AudioProcessorValueTreeState apvts;
    CorpusManager corpusManager;

    std::atomic<float>* directEnable = nullptr;
    std::atomic<float>* directGainDb = nullptr;
    juce::SmoothedValue<float> directGain;

    // Live Audio ed envelope follower
    live::LiveInput liveInput;
    live::LiveAnalyzer liveAnalyzer;
    live::EnvelopeFollower envFollower;
    std::vector<float> liveMono, envGain; // preallocati in prepareToPlay
    std::atomic<float> envFollowerMeterDb { -99.0f };
    double liveSampleRate = 0.0;
    int lastAudioType = -1;
    LiveTimer liveTimer { *this };

    struct LiveParamPtrs
    {
        std::atomic<float>*controlMode {}, *inputGain {}, *inputMode {}, *analysisActive {}, *calibrate {};
        std::array<std::atomic<float>*, live::kNumLiveDescr> weights {};
        std::atomic<float>*envOn {}, *envSharpness {}, *envGate {}, *envAttack {}, *envRelease {};
    } lp;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ConcatSynthProcessor)
};

} // namespace cs
