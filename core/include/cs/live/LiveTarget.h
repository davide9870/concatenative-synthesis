#pragma once

// Target del kNN prodotto dall'analisi live (§2.5, Live Audio). Nessuna dipendenza da JUCE.
//
// Letto nella patch LiveAudioWindow di SKataRT 1.8.1: il target arriva a mubu.knn come
// "0 f 0 p 0 l c 0" e i pesi come "weights 0 wPitch 0 wPeriodicity 0 wLoudness wBrightness 0",
// nell'ordine delle 8 colonne del corpus SKataRT. Senza calibrazione la patch manda
// "scaling off" e il target in unità grezze (Hz, 0..1, dB, Hz); con la calibrazione manda
// "scaling minmax" e il target scalato fra 0 e 1 con min e max registrati da Calibrate.

#include <array>
#include <cstdint>

namespace cs::live
{

// Colonne del corpus SKataRT, nell'ordine di mubu.knn.
enum SkatCol : int
{
    kSkatDuration = 0,
    kSkatFrequency,
    kSkatEnergy,
    kSkatPeriodicity,
    kSkatAC1,
    kSkatLoudness,
    kSkatCentroid,
    kSkatSpread,
    kNumSkatCols
};

struct LiveTarget
{
    std::array<float, kNumSkatCols> values {};  // target (grezzo o 0..1, vedi minmaxScaling)
    std::array<float, kNumSkatCols> weights {}; // 0 sulle colonne non usate
    bool minmaxScaling = false;                 // true = calibrato ("scaling minmax")
    bool active = false;                        // ControlMode = Live Audio e Descriptor Analysis on
    std::uint32_t sequence = 0;                 // cresce a ogni nuovo frame diverso dal precedente (zl change)
};

} // namespace cs::live
