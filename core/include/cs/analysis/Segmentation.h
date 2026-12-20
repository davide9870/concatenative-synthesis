#pragma once

// Segmentazione dei file del corpus (§2.2): None, Chop, Gate, Onset.
// Gate e Onset lavorano sulla colonna Loudness dei frame (@gate.colindex 4, @onseg.colindex 4).

#include "cs/analysis/Descriptors.h"

#include <functional>
#include <string_view>
#include <vector>

namespace cs::analysis
{

enum class SegmentationMode
{
    None = 0,
    Chop,
    Gate,
    Onset
};

struct ChopParams
{
    double sizeMs = 250.0;   // ChopSegmentDuration (0 = file intero)
    double offsetMs = 0.0;   // ChopOffsetThreshold -> chop.offset
};

struct GateParams
{
    double onThresholdDb = -20.0;  // GateOnsetThreshold
    double offThresholdDb = -40.0; // GateOffsetThreshold
    double minDurationMs = 0.0;    // GateDurationThreshold
    double minIntervalMs = 50.0;   // GateMinimumOnsetInterval
    double maxDurationMs = 0.0;    // GateMaximumSegmentDuration (0 = nessun limite)
};

enum class OdfMode
{
    Mean = 0,
    Square,
    Rms
};

struct OnsetParams
{
    double thresholdDb = 5.0;      // OnsetOnsetThreshold, relativa alla mediana
    int filterSize = 5;            // OnsetMedianFilterSize
    double offThresholdDb = -70.0; // OnsetOffsetThreshold (assoluta)
    double minDurationMs = 0.0;    // OnsetDurationThreshold
    double minIntervalMs = 50.0;   // OnsetMinimumOnsetInterval
    double maxDurationMs = 10000.0;// OnsetMaximumSegmentDuration (0 = nessun limite)
    bool startIsOnset = true;      // OnsetMarkStartOfBuffer
    OdfMode odfMode = OdfMode::Mean; // OnsetDetectionCalculationMode
};

struct SegmentationSettings
{
    SegmentationMode mode = SegmentationMode::Chop;
    ChopParams chop;
    GateParams gate;
    OnsetParams onset;

    // Impostazioni dell'analisi associate alla modalità: None usa hop 1024 (file intero).
    AnalysisSettings analysisSettings(AnalysisSettings base = {}) const;

    // Legge i parametri del plugin (ID dell'Appendice A). get(id) restituisce il valore reale
    // (per i menu l'indice). Usato da plugin, CLI e test.
    static SegmentationSettings fromParams(const std::function<float(std::string_view)>& get);
};

struct Segment
{
    double startMs = 0.0;
    double endMs = 0.0;
    double durationMs() const noexcept { return endMs - startMs; }
};

// Segmenta un file di durata fileDurationMs a partire dai suoi frame.
std::vector<Segment> segmentFile(const SegmentationSettings& settings, const FrameMatrix& frames,
                                 double fileDurationMs);

// Mediana di valori (copia locale).
double median(std::vector<double> values);

} // namespace cs::analysis
