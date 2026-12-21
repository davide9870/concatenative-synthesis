#pragma once

// Panner VBAP 2D con spread omni (§2.9, decisione §8.10): l'equivalente più vicino a spat5.pan~.
//
// - Una sorgente puntiforme è panoramizzata fra le due casse adiacenti del layout (Pulkki 1997),
//   con guadagni normalizzati a potenza costante.
// - Un arco fra casse adiacenti di 180° o più (in pratica il retro dello Stereo) non ha una base
//   VBAP valida: lì la sorgente va tutta alla cassa più vicina (scelta provvisoria, da tarare su
//   spat5.pan~, §7.4). Con i default di SKataRT (casse a ±63°, sorgenti a ±81°) lo Stereo resta pulito.
// - Spread (0…1) miscela in potenza una parte del segnale in modo uniforme su tutte le casse
//   (come /source/i/spread/omni): g_i = sqrt((1 − s)·g_i² + s / N). La potenza totale resta 1.
//
// Nessuna allocazione: il layout sta in array fissi, si può cambiare anche dal thread audio.

#include "cs/SpeakerLayouts.h"

#include <array>

namespace cs::spatial
{

inline constexpr int kMaxSpeakers = 8;

class Vbap2D
{
public:
    // Azimut in gradi: 0 = fronte, positivi verso destra. L'ordine è quello dei canali di uscita.
    void setSpeakers(const float* azimuthDeg, int numSpeakers) noexcept;
    void setLayout(SpeakerLayout layout) noexcept;

    int numSpeakers() const noexcept { return n_; }
    float speakerAzimuth(int channel) const noexcept { return az_[static_cast<std::size_t>(channel)]; }

    // Guadagni per una sorgente ad azimut azDeg (qualsiasi valore, si riporta nel cerchio) e spread 0…1.
    // out ha numSpeakers() elementi; si sovrascrive.
    void gains(float azDeg, float spread, float* out) const noexcept;

private:
    struct Arc
    {
        int a = 0, b = 0;      // canali agli estremi (a precede b in senso orario)
        float start = 0.0f;    // azimut di a in [0, 360)
        float span = 0.0f;     // ampiezza in gradi, (0, 360]
        bool vbap = true;      // false: cassa più vicina (arco >= 180°)
        float inv[4] {};       // inversa della base [l_a l_b] per VBAP
    };

    int n_ = 0;
    std::array<float, kMaxSpeakers> az_ {};
    std::array<Arc, kMaxSpeakers> arcs_ {};
};

// Azimut riportato in (-180, 180].
float wrapAzimuth(float deg) noexcept;

} // namespace cs::spatial
