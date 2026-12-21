#pragma once

#include <cmath>

namespace cs
{

// dB -> guadagno lineare. Sotto -70 dB (minimo dei fader di SKataRT) il guadagno è 0.
inline float dbToGain(float db, float minusInfDb = -70.0f) noexcept
{
    return db <= minusInfDb ? 0.0f : std::pow(10.0f, db / 20.0f);
}

// Transp di SKataRT: quantizzata a 1/8 di semitono (§2.8).
inline float quantizeTransp(float semitones) noexcept
{
    return std::round(semitones * 8.0f) / 8.0f;
}

} // namespace cs
