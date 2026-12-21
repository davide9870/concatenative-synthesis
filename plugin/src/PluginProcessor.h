#pragma once

#include "CorpusManager.h"
#include "cs/live/EnvelopeFollower.h"
#include "cs/live/LiveAnalyzer.h"
#include "cs/live/LiveInput.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include "CorpusDisplay.h"
#include "cs/spatial/OutputParams.h"
#include "cs/spatial/Spatializer.h"
#include "cs/synth/GrainEngine.h"
#include "cs/synth/MonitorPlayer.h"
#include "cs/synth/SynthParams.h"

#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace cs
{

// Milestone 1: parametri e stato. Milestone 4: motore dei grani.
// Milestone 6: uscita multicanale (Spatializer: VBAP 2D, variazioni a VarRate, Scatter, Direct, meter).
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
    // Thread dei messaggi: nuovo corpus per il motore dei grani (nullptr = vuoto).
    // La conversione dal corpus della Milestone 2 avviene prima, su un thread di lavoro.
    void setSynthCorpus(std::unique_ptr<synth::PreparedCorpus> corpus);
    // Thread dei messaggi: copia del corpus per la vista Play (nullptr = vuoto) e comando Clear.
    std::shared_ptr<const CorpusDisplay> getDisplayCorpus() const
    {
        const juce::SpinLock::ScopedLockType sl(displayLock);
        return displayCorpus;
    }
    void clearCorpus();
    // Seme del generatore casuale del motore (render ripetibili). Chiamare prima di prepareToPlay o a motore fermo.
    void setSynthSeed(std::uint64_t seed) noexcept { synthSeed = seed; }
    const synth::GrainEngine& getGrainEngine() const noexcept { return engine; }
    // Meter per canale e stato del panner (GUI della Milestone 7).
    spatial::Spatializer& getSpatializer() noexcept { return spatializer; }
    // Per l'interfaccia (lettura dal thread dei messaggi): picco d'ingresso dall'ultima lettura,
    // tempo dell'host (comandi Q) e ultimo grano suonato (vista Play, Select Last).
    float takeInputPeak(int channel) noexcept { return inputPeak[size_t(channel & 1)].exchange(0.0f, std::memory_order_relaxed); }
    double getHostBpm() const noexcept { return hostBpm.load(std::memory_order_relaxed); }
    int getLastPlayedUnit() const noexcept { return lastPlayedUnit.load(std::memory_order_relaxed); }
    // Ascolto del grano selezionato nella vista Edit, sulle uscite 1-2 (dopo il panner).
    synth::MonitorPlayer& getMonitor() noexcept { return monitor; }

    static const juce::Identifier kStateId;
    static const juce::Identifier kCorpusId;
    static const juce::Identifier kVoiceId;
    static const juce::Identifier kVersionId;

private:
    void ensureCorpusNode();
    void readHostTime(synth::HostTime& host) noexcept;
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
    // Dichiarato prima di corpusManager: il thread di lavoro del corpus pubblica qui finché non si ferma.
    synth::CorpusExchange corpusExchange;
    CorpusManager corpusManager;

    // Live Audio ed envelope follower
    live::LiveInput liveInput;
    live::LiveAnalyzer liveAnalyzer;
    live::EnvelopeFollower envFollower;
    bool envFollowActive = false; // EnvelopeFollow on: guadagno applicato ai grani nel blocco corrente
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
    // Motore dei grani (Milestone 4)
    synth::GrainEngine engine;
    synth::SynthParamReader synthReader;
    std::vector<std::atomic<float>*> synthParamPtrs;
    std::vector<float> synthValues;
    synth::SynthParams synthParams;
    std::uint64_t synthSeed = 0x5EED;
    int synthMaxBlock = 0;
    juce::AudioBuffer<float> inputCopy; // ingresso del pezzo corrente (il buffer è anche l'uscita)

    // Uscita (Milestone 6)
    spatial::Spatializer spatializer;
    spatial::OutputParamReader outputReader;
    std::vector<std::atomic<float>*> outputParamPtrs;
    std::vector<float> outputValues;
    spatial::OutputParams outputParams;

    // Interfaccia (Milestone 7)
    std::shared_ptr<const CorpusDisplay> displayCorpus;
    mutable juce::SpinLock displayLock;
    std::array<std::atomic<float>, 2> inputPeak {};
    std::atomic<double> hostBpm { 120.0 };
    std::atomic<int> lastPlayedUnit { -1 };
    synth::MonitorPlayer monitor;
    std::int64_t lastEventSeen = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ConcatSynthProcessor)
};

} // namespace cs
