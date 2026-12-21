#pragma once

// Variazioni lente di Pan, Width e Spread a VarRate (§2.9), lette nella patch di SKataRT
// (OutputWindow › p Metro e poly~ Skat.PanningVoice 9):
//
// - p Metro: a ogni tick v = r · VarRateVar% · segno (r = [random 1000] × 0.001, segno = [decide]);
//   il periodo successivo è VarRate · (1 + v/2) se v ≤ 0, VarRate · (1 + v) se v > 0
//   (scale −1…0 → VarRate/2…VarRate, 0…1 → VarRate…2·VarRate).
// - Skat.PanningVoice, per ciascuna delle 9 voci (8 del corpus + Direct), a ogni tick:
//     Pan:    offset = r · PanVar% · 180° · segno, azimut = fold(Pan · 180° + offset, −360°, 360°)
//     Width:  offset = r · WidthVar% · 90° (solo positivo), larghezza = fold(Width · 0.9° + offset, 0°, 90°)
//     Spread: offset = r · SpreadVar · segno, spread = fold(Spread + offset, −180, 180)
//   Smooth: l'offset va al nuovo valore con una rampa lunga quanto il periodo ([line 0. 30.] con
//   tempo = periodo × Smooth); senza Smooth salta. Var = 0 azzera subito l'offset ([routepass 0]).
// - Le due sorgenti della voce stanno a azimut − larghezza e azimut + larghezza; con 2 canali
//   (p Clip) i due azimut sono limitati a ±90°.
//
// Thread audio: nessuna allocazione.

#include "cs/spatial/OutputParams.h"
#include "cs/synth/Random.h"

#include <array>

namespace cs::spatial
{

// Stato di una voce in un istante.
struct VoiceSpatialState
{
    float azimuthDeg = 0.0f; // dopo il fold di Pan
    float widthDeg = 81.0f;  // semi-apertura: le sorgenti stanno a azimut ± widthDeg
    float spread = 0.0f;     // 0…1 (spread/omni)
};

class PanModulator
{
public:
    static constexpr int kVoices = kNumVoices + 1; // poly~ Skat.PanningVoice 9: 8 voci + Direct

    void prepare(double sampleRate) noexcept;
    void reset() noexcept; // offset a zero, primo tick subito (loadmess 1 sul metro)
    void setSeed(std::uint64_t seed) noexcept { rng_.setSeed(seed); }

    // Avanza di numSamples campioni (con i tick che cadono nel blocco). Dopo la chiamata
    // stateAt(v, 0) è lo stato a inizio blocco e stateAt(v, 1) quello a fine blocco.
    void advance(const OutputParams& p, int numSamples) noexcept;

    // Stato interpolato in una frazione 0…1 del blocco appena avanzato.
    VoiceSpatialState stateAt(int voice, float fraction) const noexcept;

    // Periodo corrente del metro in ms (per i test).
    double currentPeriodMs() const noexcept { return periodMs_; }
    std::int64_t numTicks() const noexcept { return ticks_; }

    // Q di VarRate (p Quantize): valore ritmico più vicino fra 128n…1n al tempo dato, in ms.
    static double quantizeVarRateMs(double ms, double bpm) noexcept;

    // fold di [pong lo hi @mode fold].
    static double fold(double x, double lo, double hi) noexcept;

private:
    struct Offset
    {
        double value = 0.0, target = 0.0, step = 0.0; // step per campione
        std::int64_t remaining = 0;
        void set(double newTarget, double rampSamples) noexcept;
        void run(std::int64_t n) noexcept;
    };
    struct Voice
    {
        Offset pan, width, spread;
    };
    struct Raw
    {
        double pan = 0.0, width = 0.0, spread = 0.0; // prima del fold
    };

    void tick(const OutputParams& p) noexcept;
    void snapshot(const OutputParams& p, std::array<Raw, kVoices>& out) const noexcept;

    double sampleRate_ = 48000.0;
    synth::Random rng_ { 0xC0FFEEull };
    std::array<Voice, kVoices> voices_ {};
    std::array<Raw, kVoices> start_ {}, end_ {};
    double periodMs_ = 125.0;
    double toNextTick_ = 0.0; // campioni
    std::int64_t ticks_ = 0;
    float lastPanVar_ = 0.0f, lastWidthVar_ = 0.0f, lastSpreadVar_ = 0.0f;
};

} // namespace cs::spatial
