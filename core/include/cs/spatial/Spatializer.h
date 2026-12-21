#pragma once

// Uscita multicanale (Milestone 6, §2.9): equivalente di Skat.ConcatPan~ → poly~ Skat.PanningVoice 9
// → spat5.pan~ @inputs 18 di SKataRT, più la funzione Scatter.
//
// Per ogni blocco:
//   beginBlock()  legge i parametri, cambia layout se serve, avanza le variazioni a VarRate;
//   mixDirect()   panoramizza l'ingresso come nona voce (Direct passa per spat5.pan~ anche in SKataRT);
//   mixGrain()    (dal GrainEngine) panoramizza ogni grano con la posizione della sua voce,
//                 più l'eventuale spostamento di Scatter estratto all'avvio del grano;
//   endBlock()    aggiorna i meter per canale.
//
// Ogni voce stereo genera due sorgenti, a azimut − larghezza e azimut + larghezza (PanModulator).
// Prima del panner ogni voce del corpus passa per il bilanciamento VoicePan (M4L.cross1~:
// L × cos φ, R × sin φ, φ = (VoicePan + 1)/2 · 90°; al centro −3 dB per canale).
//
// Thread audio: nessuna allocazione (prepare() alloca).

#include "cs/spatial/OutputParams.h"
#include "cs/spatial/PanModulator.h"
#include "cs/spatial/Vbap2D.h"
#include "cs/synth/GrainEngine.h"
#include "cs/synth/GrainSink.h"
#include "cs/synth/Random.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace cs::spatial
{

class Spatializer final : public synth::GrainSink
{
public:
    static constexpr int kDirectVoice = kNumVoices; // nona voce del panner
    static constexpr int kSlots = synth::GrainEngine::kPolyphony;
    static constexpr double kDirectRampMs = 50.0;   // [$1 50] → line~ sul guadagno di Direct

    void prepare(double sampleRate, int maxBlockSize);
    // Seme delle variazioni a VarRate (render ripetibili). Scatter usa ScatterSeed se ScatterSeedFixed è attivo.
    void setModulationSeed(std::uint64_t seed) noexcept { modulator_.setSeed(seed); }

    // out: numOutChannels puntatori a numSamples campioni, già azzerati o con audio da sommare.
    // I canali oltre quelli del layout restano invariati; se il bus ne ha meno, i canali mancanti si perdono.
    void beginBlock(const OutputParams& p, bool transportPlaying, float* const* out, int numOutChannels,
                    int numSamples) noexcept;
    void mixDirect(const float* inLeft, const float* inRight) noexcept;
    // Guadagno per campione sui grani del blocco corrente (envelope follower della Milestone 5: nella patch il
    // mc.*~ agisce sull'uscita delle voci, prima di OutputWindow, e non su Direct). nullptr = nessuno.
    // Da chiamare dopo beginBlock(); il puntatore vale fino a endBlock().
    void setGrainGain(const float* gainPerSample) noexcept { grainGain_ = gainPerSample; }
    void endBlock() noexcept;

    // GrainSink
    void grainStarted(int slot, int voice) noexcept override;
    void mixGrain(int slot, int voice, const float* left, const float* right, int from, int to) noexcept override;

    // Canali del layout corrente e canali effettivamente scritti.
    int layoutChannels() const noexcept { return panner_.numSpeakers(); }
    SpeakerLayout layout() const noexcept { return layout_; }

    // Meter (GUI, Milestone 7): picco per canale dall'ultima lettura; la lettura azzera.
    float takePeak(int channel) noexcept;
    // Meter delle voci del corpus (colonna Voices): picco delle sorgenti L/R dei grani di una voce.
    float takeVoicePeak(int voice, int side) noexcept;

    // Per i test e la vista Speaker Setup: guadagni delle due sorgenti di una voce (o di un grano) a una
    // frazione del blocco corrente. gl e gr hanno layoutChannels() elementi.
    void sourceGains(int voice, int slot, float fraction, float* gl, float* gr) const noexcept;
    // Posizione del grano nel piano (x = destra, y = fronte; 1 = cerchio delle casse) nella frazione data.
    void grainPosition(int voice, int slot, float fraction, float& x, float& y) const noexcept;

    const PanModulator& modulator() const noexcept { return modulator_; }

private:
    struct Gains
    {
        std::array<float, kMaxSpeakers> l {}, r {};
    };
    struct ScatterOffset
    {
        float dx = 0.0f, dy = 0.0f;
    };

    void computeGains(int voice, int slot, float fraction, Gains& g) const noexcept;
    void mixSources(const Gains& g0, const Gains& g1, const float* left, const float* right, int from, int to,
                    const float* extraGain = nullptr) noexcept;
    void drawScatter(ScatterOffset& o) noexcept;

    double sampleRate_ = 48000.0;
    int maxBlock_ = 0;
    OutputParams params_;
    SpeakerLayout layout_ = SpeakerLayout::Stereo;
    Vbap2D panner_;
    PanModulator modulator_;
    synth::Random scatterRng_;
    int lastSeed_ = -1;
    bool lastSeedFixed_ = false;
    bool lastPlaying_ = false;

    std::array<ScatterOffset, kSlots> slots_ {};

    float* const* out_ = nullptr;
    const float* grainGain_ = nullptr;
    int numOut_ = 0; // canali scritti = min(layout, bus)
    int numSamples_ = 0;

    double directGain_ = 0.0, directTarget_ = 0.0, directStep_ = 0.0;
    std::int64_t directRemaining_ = 0;

    std::array<std::atomic<float>, kMaxSpeakers> peaks_ {};
    std::array<std::atomic<float>, 16> voicePeaks_ {}; // [voce * 2 + lato], 8 voci
    void notePeak(std::atomic<float>& m, float pk) noexcept;
};

} // namespace cs::spatial
