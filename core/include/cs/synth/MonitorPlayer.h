#pragma once

// Ascolto di un grano dalla vista Edit (EditPlay, EditAutoPlay, EditLoop, EditMonitorGain).
// Il thread dei messaggi chiede una regione di un file del corpus; il thread audio la legge dal
// corpus che sta già usando il motore (GrainCorpus::audio), con interpolazione lineare, rampe di
// 2 ms agli estremi e anello opzionale. Scambio senza lock (seqlock su atomici).

#include "cs/synth/GrainCorpus.h"

#include <atomic>
#include <cstdint>

namespace cs::synth
{

class MonitorPlayer
{
public:
    struct Request
    {
        int audioIndex = -1;          // indice in GrainCorpus::audio
        std::int64_t begin = 0;       // campioni del file
        std::int64_t end = 0;
        float gainDb = 0.0f;          // guadagno del grano (EditGain)
        float transpSt = 0.0f;
    };

    // Thread dei messaggi.
    void play(const Request& r) noexcept;
    void stop() noexcept;
    // Valgono subito, anche durante l'ascolto (EditLoop, EditMonitorGain).
    void setLoop(bool loop) noexcept { loop_.store(loop, std::memory_order_relaxed); }
    void setMonitorGainDb(float db) noexcept { monitorDb_.store(db, std::memory_order_relaxed); }
    // Vero mentre suona (anche durante la rampa d'uscita); falso dopo la fine di un ascolto senza anello.
    bool isPlaying() const noexcept { return playing_.load(std::memory_order_relaxed); }
    // Posizione corrente (0..1 della regione) per il cursore della forma d'onda.
    float position() const noexcept { return position_.load(std::memory_order_relaxed); }

    // Thread audio: somma il grano in left/right (right può essere nullptr). corpus può essere nullptr.
    void process(const GrainCorpus* corpus, double outputSampleRate, float* left, float* right, int n) noexcept;

private:
    // Richiesta pubblicata: campi atomici, contatore dispari durante la scrittura.
    std::atomic<std::uint32_t> seq_ { 0 };
    std::atomic<int> reqAudio_ { -1 };
    std::atomic<std::int64_t> reqBegin_ { 0 }, reqEnd_ { 0 };
    std::atomic<float> reqGain_ { 0.0f }, reqTransp_ { 0.0f };
    std::atomic<bool> reqStop_ { true };
    std::atomic<bool> loop_ { false };
    std::atomic<float> monitorDb_ { 0.0f };

    std::atomic<bool> playing_ { false };
    std::atomic<float> position_ { 0.0f };

    // Stato del thread audio.
    std::uint32_t seen_ = 0;
    Request cur_ {};
    bool active_ = false, stopping_ = false;
    double pos_ = 0.0;
    float fade_ = 0.0f; // rampa d'uscita (1 → 0) quando si ferma
};

} // namespace cs::synth
