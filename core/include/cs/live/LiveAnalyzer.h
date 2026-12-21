#pragma once

// Analisi live (§2.5, Live Audio), replica della LiveAudioWindow di SKataRT 1.8.1:
//
//   ingresso (L, R o (L+R)·0.7071, con InputGain in rampa di 50 ms)        p LiveAudioInput~
//   -> pipo~ descr: un frame ogni LiveHopSize ms sugli ultimi LiveWinSize ms,
//      7 colonne Frequency Energy Periodicity AC1 Loudness Centroid Spread,
//      YIN con LiveDownsampling e soglia LivePeriodicityThresh             (attivo solo in Live Audio
//                                                                          con Descriptor Analysis on)
//   -> zl change: i frame identici al precedente si scartano
//   -> $1 $3 $5 $6 (Frequency, Periodicity, Loudness, Centroid)
//        -> target del kNN: grezzo ("scaling off") o, se calibrato, (x − min) / (max − min + 1e-6)
//           ("scaling minmax")
//        -> pipo median @median.size 3 -> solo display (Pitch, Periodicity, Loudness, Brightness)
//   Calibrate: i frame grezzi (prima di zl change) vanno in un buffer circolare di 500 frame
//   (mubu.track @samplerate 50 @maxsize 10s @ringtail 1); allo spegnimento si salvano min e max
//   delle 4 colonne e la mappatura passa a "scaling minmax".
//
// Thread: configure() e collectGarbage() fuori dal thread audio (allocano); process() nel
// thread audio, senza allocazioni né lock. La configurazione nuova si scambia con un puntatore
// atomico; quella vecchia si libera al successivo collectGarbage().

#include "cs/live/LiveTarget.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

namespace cs::live
{

// Colonne di un frame di pipo~ descr (stesso ordine del corpus senza Duration).
enum LiveCol : int
{
    kLiveFrequency = 0,
    kLiveEnergy,
    kLivePeriodicity,
    kLiveAC1,
    kLiveLoudness,
    kLiveCentroid,
    kLiveSpread,
    kNumLiveCols
};

// Le 4 colonne usate per target, calibrazione e display ($1 $3 $5 $6).
enum LiveDescr : int
{
    kDescrPitch = 0,  // Frequency, Hz
    kDescrPeriodicity,
    kDescrLoudness,   // dB
    kDescrBrightness, // Centroid, Hz
    kNumLiveDescr
};

struct LiveAnalysisConfig
{
    double sampleRate = 48000.0;
    int winSizeMs = 40;              // LiveWinSize
    int hopSizeMs = 20;              // LiveHopSize
    int downsampling = 2;            // LiveDownsampling: indice 0..3 = None, 2x, 4x, 8x (descr.downsampling)
    float periodicityThresh = 0.68f; // LivePeriodicityThresh (descr.threshold)

    int winSizeSamples() const noexcept;
    int hopSizeSamples() const noexcept;
    bool operator==(const LiveAnalysisConfig&) const = default;
};

struct LiveControls
{
    bool enabled = false;   // ControlMode = Live Audio && LiveAnalysisActive (pipo~ @active)
    bool calibrate = false; // LiveCalibrate
    std::array<float, kNumLiveDescr> weights { 0.5f, 0.5f, 0.5f, 0.5f };
};

struct LiveCalibration
{
    bool calibrated = false; // LiveAnalysisIsCalibrated
    std::array<float, kNumLiveDescr> min {};
    std::array<float, kNumLiveDescr> max {};
};

// Pesi del menu Audio Type (umenu "1 1 0 0, 0.5 0.5 0.5 0.5, 0 0 1 1").
std::array<float, kNumLiveDescr> audioTypeWeights(int audioType) noexcept;

class LiveAnalyzer
{
public:
    static constexpr int kCalibrationFrames = 500; // 10 s a 50 Hz
    static constexpr int kMedianSize = 3;

    LiveAnalyzer();
    ~LiveAnalyzer();
    LiveAnalyzer(const LiveAnalyzer&) = delete;
    LiveAnalyzer& operator=(const LiveAnalyzer&) = delete;

    // Fuori dal thread audio. Prepara il motore per la configurazione e lo passa al thread audio.
    void configure(const LiveAnalysisConfig& config);
    const LiveAnalysisConfig& requestedConfig() const noexcept { return requested; }
    void collectGarbage();

    // Thread audio. mono: ingresso live già scalato da InputGain e selezionato da InputMode.
    void process(const float* mono, int numSamples, const LiveControls& controls) noexcept;

    // Thread audio (o dopo process nello stesso thread): target corrente per il kNN.
    const LiveTarget& target() const noexcept { return currentTarget; }
    // Frame grezzi analizzati dall'ultimo reset (per i test).
    std::uint64_t framesAnalyzed() const noexcept { return frameCount; }

    // Display (qualsiasi thread): mediana a 3 frame di Pitch (Hz), Periodicity, Loudness (dB), Brightness (Hz).
    std::array<float, kNumLiveDescr> display() const noexcept;

    // Calibrazione: lettura e scrittura da qualsiasi thread (stato del plugin, comando R).
    LiveCalibration calibration() const noexcept;
    void setCalibration(const LiveCalibration& c) noexcept;
    void requestCalibrationReset() noexcept { resetRequest.store(true, std::memory_order_release); }
    bool isCalibrating() const noexcept { return recording.load(std::memory_order_relaxed); }

private:
    struct Engine;
    void onFrame(const float* cols) noexcept;
    void finishCalibration() noexcept;

    LiveAnalysisConfig requested;
    Engine* current = nullptr;               // solo thread audio
    std::atomic<Engine*> pending { nullptr };
    std::atomic<Engine*> retired { nullptr };

    bool wasEnabled = false, wasCalibrating = false;
    bool haveLast = false;
    std::array<float, kNumLiveCols> lastFrame {};
    LiveTarget currentTarget;
    std::uint64_t frameCount = 0;

    std::array<std::array<float, kNumLiveDescr>, kMedianSize> medianHist {};
    int medianCount = 0, medianPos = 0;
    std::array<std::atomic<float>, kNumLiveDescr> displayValues;

    // Buffer circolare della calibrazione (preallocato).
    std::unique_ptr<std::array<std::array<float, kNumLiveCols>, kCalibrationFrames>> calibBuf;
    int calibCount = 0, calibPos = 0;
    std::atomic<bool> recording { false };
    std::atomic<bool> resetRequest { false };
    std::atomic<bool> calibrated { false };
    std::array<std::atomic<float>, kNumLiveDescr> calibMin, calibMax;
};

} // namespace cs::live
