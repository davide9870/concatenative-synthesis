#pragma once

// Motore dei grani della Milestone 4: navigazione XY + kNN, trigger, inviluppi, filtro, transp e gain.
// Equivalente di camu.select → camu.random.filter → mubu.concat~ 16 di SKataRT.
//
// Thread audio: process() non alloca, non blocca e non fa I/O. Il corpus arriva già preparato
// (PreparedCorpus, costruito su un thread di lavoro) attraverso CorpusExchange.
//
// Uscita: senza GrainSink, un bus stereo per ciascuna delle 8 voci del corpus (come gli 8 Skat.ConcatPan~
// di SKataRT). Con un GrainSink (Milestone 6, spatial::Spatializer) ogni grano va al sink separatamente,
// con il suo posto di polifonia, e i bus delle voci restano vuoti.

#include "cs/live/LiveTarget.h"
#include "cs/synth/Biquad.h"
#include "cs/synth/Envelope.h"
#include "cs/synth/GrainCorpus.h"
#include "cs/synth/GrainSink.h"
#include "cs/synth/Knn.h"
#include "cs/synth/Random.h"
#include "cs/synth/SynthParams.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace cs::synth
{

// Corpus pronto per il thread audio: dati + indice kNN + memoria di lavoro per i candidati.
struct PreparedCorpus
{
    GrainCorpus corpus;
    KnnIndex knn;
    CandidateChooser chooser;
    std::vector<int> candidates;
    std::vector<float> distances;

    static std::unique_ptr<PreparedCorpus> make(GrainCorpus corpus); // thread di lavoro (alloca)
};

// Scambio del corpus fra thread dei messaggi e thread audio senza lock.
class CorpusExchange
{
public:
    ~CorpusExchange();

    // Thread dei messaggi: pubblica un nuovo corpus (nullptr = corpus vuoto) e libera quelli dismessi.
    // Un corpus resta in attesa finché il thread audio non ha restituito il precedente.
    void publish(std::unique_ptr<PreparedCorpus> corpus);
    void collectGarbage();

    // Thread audio: corpus da usare in questo blocco.
    PreparedCorpus* acquire() noexcept;

private:
    std::atomic<PreparedCorpus*> pending_ { nullptr };
    std::atomic<PreparedCorpus*> retired_ { nullptr };
    std::atomic<PreparedCorpus*> current_ { nullptr }; // scritto solo dal thread audio
};

// Tempo dell'host per Sync e Quantize (§6: AudioPlayHead al posto del trasporto di Live).
struct HostTime
{
    double bpm = 120.0;
    bool playing = false;
    bool hasPpq = false;
    double ppqAtBlockStart = 0.0;
};

// Un grano avviato (o silenziato da Chance / movimento / mute della voce): serve ai test e alla vista Edit.
struct TriggerEvent
{
    std::int64_t time = 0; // campione assoluto
    int unit = -1;
    bool muted = false;
    bool reverse = false;
    double durationSamples = 0.0;
    double rate = 1.0; // campioni sorgente per campione di uscita
};

class GrainPlayer
{
public:
    struct Start
    {
        const GrainAudio* audio = nullptr;
        double position = 0.0; // campione sorgente iniziale
        double step = 1.0;     // campioni sorgente per campione di uscita (negativo = reverse)
        Envelope env;
        float gain = 1.0f;
        int voice = 0;
        bool filterOn = false;
        BiquadCoeffs filter;
    };

    void start(const Start& s) noexcept;
    void stop() noexcept { active_ = false; }
    bool active() const noexcept { return active_; }
    int voice() const noexcept { return s_.voice; }
    double elapsed() const noexcept { return t_; }

    // Somma il grano in [from, to) dei due canali.
    void render(float* left, float* right, int from, int to) noexcept;

private:
    float read(const std::vector<float>& ch, double pos) const noexcept;
    Start s_;
    double t_ = 0.0;
    bool active_ = false;
    BiquadState fl_, fr_;
};

class GrainEngine
{
public:
    static constexpr int kPolyphony = 16;      // mubu.concat~ 16
    static constexpr double kPositionVarMs = 3.0; // @positionvar 3 (da verificare, §2.7)
    static constexpr int kEventLog = 4096;

    void prepare(double sampleRate, int maxBlockSize); // alloca
    void setSeed(std::uint64_t seed) noexcept { rng_.setSeed(seed); }
    // Destinazione dei grani (nullptr = bus stereo per voce). Da impostare prima di prepare() o a motore fermo.
    void setSink(GrainSink* sink) noexcept { sink_ = sink; }

    // Thread audio: target dell'analisi live (Milestone 5), da chiamare prima di process().
    // Con target.active il kNN usa questo target al posto di NavigationX/Y; ogni nuova sequence
    // conta come "nuovo dato" per Bow, Fence, BeatMove e LoopMove.
    void setLiveTarget(const live::LiveTarget& target) noexcept { live_ = target; }

    // Colonna di GrainCorpus (ordine di cs::descriptorNames()) per una colonna del corpus SKataRT.
    static int descriptorForSkatColumn(int skatColumn) noexcept;

    // Thread audio. corpus può essere nullptr (nessun suono).
    void process(PreparedCorpus* corpus, const SynthParams& p, const HostTime& host, int numSamples) noexcept;

    const float* bus(int voice, int channel) const noexcept
    {
        return buses_[static_cast<std::size_t>(voice * 2 + channel)].data();
    }
    // Somma degli 8 bus in stereo (uscita provvisoria finché non c'è il panner della Milestone 6).
    void mixToStereo(float* left, float* right, int numSamples) const noexcept;

    int activeGrains() const noexcept;
    std::int64_t now() const noexcept { return clock_; }

    // Registro circolare dei trigger (thread audio scrive, i test leggono a motore fermo).
    std::int64_t numEvents() const noexcept { return numEvents_; }
    const TriggerEvent& event(std::int64_t i) const noexcept
    {
        return events_[static_cast<std::size_t>(i % kEventLog)];
    }
    // Candidati correnti dopo l'ultima ricerca kNN (per i test e la vista Play).
    int numCandidates() const noexcept { return corpus_ ? corpus_->chooser.numCandidates() : 0; }

private:
    bool isPlayMode(TrigMode m) const noexcept { return m != TrigMode::Bow && m != TrigMode::Fence; }
    bool isMoveMode(TrigMode m) const noexcept { return m == TrigMode::BeatMove || m == TrigMode::LoopMove; }
    bool allowRepeat(TrigMode m) const noexcept
    {
        return m == TrigMode::Bow || m == TrigMode::Beat || m == TrigMode::Loop;
    }

    void reset() noexcept;
    void select(const SynthParams& p, bool userInput) noexcept;
    void onInput(const SynthParams& p, std::int64_t t) noexcept;
    void onTick(const SynthParams& p, const HostTime& host, std::int64_t blockStart, std::int64_t t) noexcept;
    void scheduleNextTick(const SynthParams& p, const HostTime& host, std::int64_t blockStart, std::int64_t t,
                          double grainSamples) noexcept;
    double grainDuration(const SynthParams& p, int unit) noexcept; // campioni di uscita, con la variazione
    double triggerGrain(const SynthParams& p, std::int64_t t, int unit, bool extraMute) noexcept;
    void renderVoices(int from, int to) noexcept;
    double msToSamples(double ms) const noexcept { return ms * 0.001 * sampleRate_; }

    double sampleRate_ = 48000.0;
    int maxBlock_ = 0;
    std::vector<std::vector<float>> buses_;
    std::vector<float> grainL_, grainR_; // audio di un grano per il sink
    GrainSink* sink_ = nullptr;
    std::array<GrainPlayer, kPolyphony> players_ {};
    Random rng_;
    PreparedCorpus* corpus_ = nullptr;
    std::vector<float> target_, weights_, lower_, upper_;

    live::LiveTarget live_ {};
    bool lastLiveActive_ = false;
    std::uint32_t lastLiveSequence_ = 0;

    std::int64_t clock_ = 0;
    bool first_ = true;
    SynthParams last_;

    // stato di camu.select / camu.random.filter
    int lastNearest_ = -1;
    int lastPlayed_ = -1;
    bool inputSinceGrain_ = false;
    bool playing_ = false;
    std::int64_t nextTick_ = 0;

    // NavigationQuantize = speedlim sul flusso del target (patch Navigation › p Quantize)
    std::int64_t lastInputPass_ = INT64_MIN / 2;
    bool inputPending_ = false;

    struct PendingTrigger
    {
        int unit = -1;
        bool mute = false;
    } pendingTrigger_;

    std::array<TriggerEvent, kEventLog> events_ {};
    std::int64_t numEvents_ = 0;
};

} // namespace cs::synth
