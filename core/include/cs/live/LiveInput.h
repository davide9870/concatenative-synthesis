#pragma once

// Ingresso del Live Audio (sottopatch "p LiveAudioInput~" di SKataRT 1.8.1):
//   guadagno = dbtoa(InputGain) con rampa lineare di 50 ms (line~), applicato a L e R;
//   InputMode L -> L, R -> R, LR -> (L + R) · 0.707107 (selector~ 3).
// L'uscita mono alimenta analisi live, envelope follower e meter d'ingresso (live.meter~).
// Nessuna allocazione: l'uscita va in un buffer del chiamante.

#include <atomic>

namespace cs::live
{

enum class InputMode : int
{
    L = 0,
    R = 1,
    LR = 2
};

class LiveInput
{
public:
    static constexpr double kGainRampMs = 50.0; // "$1 50" -> line~
    static constexpr float kSumGain = 0.707107f;

    void prepare(double sampleRate, float initialGainDb) noexcept;

    // left/right possono essere nullptr (canale assente = silenzio).
    void process(const float* left, const float* right, float* monoOut, int numSamples, float gainDb,
                 InputMode mode) noexcept;

    // Picco |x| dall'ultima lettura (per il meter; la lettura lo azzera).
    float takePeak() noexcept { return peak.exchange(0.0f, std::memory_order_relaxed); }

private:
    double sr = 48000.0;
    float gain = 1.0f, targetGain = 1.0f, step = 0.0f;
    int remaining = 0;
    float lastDb = 0.0f;
    std::atomic<float> peak { 0.0f };
};

} // namespace cs::live
