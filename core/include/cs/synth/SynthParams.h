#pragma once

// Valori dei parametri dell'host letti dal motore dei grani a ogni blocco (Milestone 4).
// Gli ID vengono dalla tabella unica (core/src/Parameters.cpp): qui c'è solo l'elenco di quelli usati.

#include "cs/Parameters.h"
#include "cs/synth/Biquad.h"
#include "cs/synth/Envelope.h"

#include <array>
#include <string>
#include <vector>

namespace cs::synth
{

enum class TrigMode
{
    Bow = 0,
    Fence = 1,
    Beat = 2,
    BeatMove = 3,
    Loop = 4,
    LoopMove = 5
};

struct SynthParams
{
    // Navigation (§2.4, §2.5)
    float x = 0.0f, y = 0.0f;
    int descrX = 0, descrY = 2;
    float radiusPercent = 0.0f;
    int neighbors = 0;
    double navQuantizeBeats = 0.0; // 0 = Off; altrimenti durata in semiminime (1/8 = 0.5)
    // Range degli assi (§3.6): frazioni 0…1 del range del corpus; lo <= hi garantito dal lettore.
    float xLo = 0.0f, xHi = 1.0f, yLo = 0.0f, yHi = 1.0f;

    // Trigger (§2.6)
    TrigMode trigMode = TrigMode::Fence;
    bool periodSync = false;
    float periodMs = 125.0f;
    float periodVarPercent = 0.0f;
    double syncPeriodBeats = 0.25; // 16n
    float chancePercent = 100.0f;
    float reversePercent = 0.0f;

    // Inviluppo (§2.7)
    bool durationRelative = false;
    float durationMs = 250.0f;
    float durationRelPercent = 100.0f;
    float durationVarPercent = 0.0f;
    float attackMs = 50.0f, releaseMs = 500.0f;
    float attackCurve = 1.0f, releaseCurve = 1.0f;
    EnvShape shape = EnvShape::Trapezoid;

    // Filtro, Transp, Gain (§2.8)
    bool filterOn = false;
    FilterType filterType = FilterType::Bell;
    float filterFreq = 1000.0f, filterFreqVarPercent = 0.0f;
    float filterQ = 1.0f, filterQVarPercent = 0.0f;
    float filterGainDb = 0.0f;
    float transpSt = 0.0f, transpVarPercent = 0.0f;
    float gainDb = 0.0f, gainVarPercent = 0.0f;

    // Voci del corpus (§2.1)
    std::array<bool, kNumVoices> voiceActive {};
    std::array<bool, kNumVoices> voiceSolo {};
    std::array<float, kNumVoices> voiceGainDb {};
    std::array<float, kNumVoices> voiceTranspSt {};

    SynthParams()
    {
        voiceActive.fill(true);
    }
};

// Lettore dei parametri: l'host fornisce un array di valori nell'ordine di ids().
class SynthParamReader
{
public:
    SynthParamReader(); // costruisce le tabelle (alloca: chiamarlo fuori dal thread audio)

    // ID dei parametri, nell'ordine in cui values[] va riempito.
    const std::vector<std::string>& ids() const noexcept { return ids_; }

    // Thread audio: values ha ids().size() valori reali (Choice = indice, Bool = 0/1).
    void read(const float* values, SynthParams& out) const noexcept;

    // Durata in semiminime di un valore ritmico ("16n", "8nt", "4nd", "1/8"); 0 se non riconosciuto.
    static double noteValueBeats(const std::string& name);

private:
    std::vector<std::string> ids_;
    std::vector<double> syncBeats_;
    std::vector<double> navQuantBeats_;
};

} // namespace cs::synth
