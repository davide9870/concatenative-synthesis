#pragma once

// Analisi dei descrittori per frame (§2.3): replica la catena `pipo descr` di SKataRT
// (finestra 2048, hop 128, minfreq 0, media per segmento) più i descrittori di CataRT.
// Le definizioni sono quelle del prompt; i dettagli marcati "M3" vanno tarati contro Max.

#include <array>
#include <atomic>
#include <functional>
#include <string_view>
#include <string>
#include <vector>

namespace cs::analysis
{

// Colonne per frame.
enum FrameCol : int
{
    kFrameFrequency = 0,     // YIN, Hz
    kFrameEnergy,            // energia media del frame: sum(x^2) / N
    kFramePeriodicity,       // 1 - minimo della CMNDF di YIN, in [0, 1]
    kFrameAC1,               // r(1) / r(0)
    kFrameLoudness,          // 10 log10(Energy), dB
    kFrameCentroid,          // Hz, spettro d'ampiezza con finestra di Hann
    kFrameSpread,            // Hz, radice della varianza spettrale
    kFrameNoteNumber,        // CataRT: 69 + 12 log2(f / 440); 0 se f = 0
    kFrameSpectralFlatness,  // CataRT: geomean(|X_k|) / sum(|X_k|), bin 35..200
    kFrameHighFreqEnergy,    // CataRT: energia in banda 5000..10000 Hz
    kFrameMidFreqEnergy,     // CataRT: energia in banda 50..1000 Hz
    kFrameHighFreqContent,   // CataRT: sum(k |X_k|)
    kNumFrameCols
};

const std::array<std::string, kNumFrameCols>& frameColumnNames();

struct AnalysisSettings
{
    int winSize = 2048;          // @descr.winsize
    int hopSize = 128;           // @descr.hopsize
    int hopSizeNone = 1024;      // hop con la segmentazione None (file intero)
    int fftSize = 0;             // 0 = prima potenza di 2 >= winSize; altrimenti potenza di 2 >= winSize
    // Istante assegnato al frame: false = inizio della finestra (convenzione provvisoria),
    // true = centro. Da decidere con la taratura (M3): non cambiare prima.
    bool frameTimeAtCentre = false;
    double minFreq = 0.0;        // @descr.minfreq: 0 = limite dato dalla finestra
    // YIN. Nel corpus SKataRT non imposta downsampling né soglia: valgono i default di
    // pipo descr, sconosciuti. Valori provvisori, da misurare in M3.
    int yinDownsampling = 4;     // come il default di LiveDownsampling (4x)
    double yinThreshold = 0.68;  // soglia di periodicità (come LivePeriodicityThresh)
    double loudnessFloorDb = -120.0;

    // CataRT (compute_desc.maxpat, preset 2 "good band values")
    double midBandLowHz = 50.0, midBandHighHz = 1000.0;
    double highBandLowHz = 5000.0, highBandHighHz = 10000.0;
    int flatnessLowBin = 35, flatnessHighBin = 200;

    // Media per segmento (§3.2). false = media semplice di tutti i frame, come `chop.mean` di SKataRT.
    // true (default, per decisione di Davide) = statistica robusta: esclude i frame sotto (massimo del segmento - robustDropDb), pitch dai
    // soli frame periodici (mediana), medie spettrali pesate con l'energia, Loudness dall'energia media.
    bool robustStats = true;
    double robustDropDb = 30.0;

    // Finestra, hop e FFT dai parametri del plugin (AnalyzeWinSize, AnalyzeHopSize,
    // AnalyzeHopSizeNone, AnalyzeFftSize). get(id) restituisce l'indice della voce del menu.
    static AnalysisSettings fromParams(const std::function<float(std::string_view)>& get);
};

// Matrice dei descrittori per frame, riga per riga.
struct FrameMatrix
{
    double sampleRate = 0.0;
    int hopSize = 0;
    int winSize = 0;
    bool timeAtCentre = false;
    std::vector<float> data; // numFrames * kNumFrameCols

    int numFrames() const noexcept { return int(data.size() / kNumFrameCols); }
    float at(int frame, int col) const noexcept { return data[size_t(frame) * kNumFrameCols + size_t(col)]; }
    // Istante del frame: inizio della finestra (convenzione da verificare in M3).
    double offsetMs() const noexcept { return timeAtCentre ? 1000.0 * 0.5 * winSize / sampleRate : 0.0; }
    double frameTimeMs(int frame) const noexcept { return offsetMs() + 1000.0 * double(frame) * hopSize / sampleRate; }
};

// Analizzatore di un singolo frame. Riutilizza i buffer: dopo la costruzione non alloca.
class FrameAnalyzer
{
public:
    FrameAnalyzer(const AnalysisSettings& settings, double sampleRate);
    ~FrameAnalyzer();
    FrameAnalyzer(const FrameAnalyzer&) = delete;
    FrameAnalyzer& operator=(const FrameAnalyzer&) = delete;

    // frame: winSize campioni. out: kNumFrameCols valori.
    void analyze(const float* frame, float* out);

    struct Yin
    {
        double frequency = 0.0;
        double periodicity = 0.0;
    };
    Yin yin(const float* frame);

private:
    struct Impl;
    Impl* impl;
};

using ProgressFn = std::function<void(double)>; // 0..1

// Analizza un segnale mono intero. Un frame parte a ogni hop (k * hop < lunghezza);
// i campioni oltre la fine valgono zero. Restituisce una matrice vuota se abort diventa true.
FrameMatrix analyzeFrames(const std::vector<float>& mono, double sampleRate, const AnalysisSettings& settings,
                          const ProgressFn& progress = {}, const std::atomic<bool>* abort = nullptr);

// Solo la colonna Loudness (le altre restano a zero), per finestre corte usate nel rilevamento
// degli onset: costa una frazione dell'analisi completa.
FrameMatrix analyzeLoudness(const std::vector<float>& mono, double sampleRate, int winSize, int hopSize,
                            bool timeAtCentre, double floorDb = -120.0);

// Mix mono (media dei canali), come ingresso dell'analisi.
std::vector<float> mixToMono(const std::vector<std::vector<float>>& channels);

} // namespace cs::analysis
