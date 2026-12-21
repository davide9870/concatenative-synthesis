#pragma once

// Descrittori per grano (unità): media dei frame del segmento (@<seg>.mean 1, @<seg>.duration 1).
// Le colonne seguono l'ordine dei menu, cioè di cs::descriptorNames(): l'indice del menu
// NavigationDescrX/Y/Size/Color è direttamente la colonna.

#include "cs/analysis/Descriptors.h"
#include "cs/analysis/Segmentation.h"

#include <array>
#include <string>

namespace cs::analysis
{

enum UnitCol : int
{
    kUnitPitch = 0,          // FrequencyMean (Hz)
    kUnitPeriodicity,        // PeriodicityMean
    kUnitLoudness,           // LoudnessMean (dB)
    kUnitBrightness,         // CentroidMean (Hz)
    kUnitDuration,           // Duration (ms)
    kUnitEnergy,             // EnergyMean
    kUnitAC1,                // AC1Mean
    kUnitSpread,             // SpreadMean (Hz)
    kUnitNoteNumber,         // CataRT
    kUnitSpectralFlatness,   // CataRT
    kUnitHighFrequencyEnergy,// CataRT
    kUnitMidFrequencyEnergy, // CataRT
    kUnitHighFrequencyContent, // CataRT
    kUnitStartTime,          // posizione: inizio nel file (ms)
    kUnitVoice,              // posizione: voce 0..7
    kUnitUnitID,             // posizione: indice del grano nel file
    kNumUnitCols
};

using UnitDescriptors = std::array<float, kNumUnitCols>;

// Media dei frame il cui istante cade in [start, end). Se nessun frame cade nel segmento
// (segmento più corto di un hop) si usa il frame che contiene l'inizio.
// settings.robustStats sceglie fra media semplice (SKataRT) e statistica robusta contro gli outlier.
UnitDescriptors segmentDescriptors(const FrameMatrix& frames, const Segment& seg, int voice, int unitId,
                                   const AnalysisSettings& settings = {});

// Le 8 colonne del corpus di SKataRT, nell'ordine di mubu.track:
// Duration FrequencyMean EnergyMean PeriodicityMean AC1Mean LoudnessMean CentroidMean SpreadMean.
const std::array<std::string, 8>& skatartColumnNames();
const std::array<int, 8>& skatartColumns(); // indici UnitCol corrispondenti

} // namespace cs::analysis
