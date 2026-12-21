#pragma once

// Inviluppo del grano (§2.7): attacco, sostegno, rilascio dentro la durata del grano.

#include <algorithm>
#include <cmath>

namespace cs::synth
{

enum class EnvShape
{
    Sine = 0,      // Hann positivo: rampe sin²
    Cosine = 1,    // equal-loudness per segnali non correlati: rampe sin
    Trapezoid = 2, // ampiezza lineare
    Exponential = 3 // curva regolabile (EnvAttackCurve / EnvReleaseCurve)
};

// Pendenza massima della forma esponenziale per curva = ±1. Provvisoria: da tarare su SKataRT (§7.3).
inline constexpr double kExpCurveSteepness = 5.0;

// Rampa 0→1 per x in [0,1] con la forma data. curve −1…+1 (solo Exponential): −1 lenta, 0 lineare, 1 veloce.
inline double envelopeRamp(EnvShape shape, double x, double curve) noexcept
{
    x = std::clamp(x, 0.0, 1.0);
    switch (shape)
    {
        case EnvShape::Sine: {
            const double s = std::sin(x * 1.5707963267948966);
            return s * s;
        }
        case EnvShape::Cosine:
            return std::sin(x * 1.5707963267948966);
        case EnvShape::Exponential: {
            const double k = curve * kExpCurveSteepness;
            if (std::abs(k) < 1e-6)
                return x;
            return (1.0 - std::exp(-k * x)) / (1.0 - std::exp(-k));
        }
        case EnvShape::Trapezoid:
        default:
            return x;
    }
}

struct Envelope
{
    EnvShape shape = EnvShape::Trapezoid;
    double length = 0.0;  // durata totale del grano, in campioni di uscita
    double attack = 0.0;  // campioni
    double release = 0.0; // campioni
    double attackCurve = 1.0;
    double releaseCurve = 1.0;

    // Regola §2.7 / §8.8: se attack + release superano la durata, si riducono in proporzione
    // fino a riempirla esattamente (niente sostegno); la durata non cambia.
    void set(EnvShape s, double lengthSamples, double attackSamples, double releaseSamples, double attCurve,
             double relCurve) noexcept
    {
        shape = s;
        length = std::max(1.0, lengthSamples);
        attack = std::max(0.0, attackSamples);
        release = std::max(0.0, releaseSamples);
        const double sum = attack + release;
        if (sum > length)
        {
            const double k = length / sum;
            attack *= k;
            release *= k;
        }
        attackCurve = attCurve;
        releaseCurve = relCurve;
    }

    // Guadagno al campione t (0 = inizio del grano).
    double at(double t) const noexcept
    {
        if (t < 0.0 || t >= length)
            return 0.0;
        if (t < attack)
            return envelopeRamp(shape, t / attack, attackCurve);
        const double relStart = length - release;
        if (t >= relStart && release > 0.0)
        {
            // Rilascio: rampa specchiata; per l'esponenziale "veloce" = scende subito (curva opposta).
            const double x = (t - relStart) / release;
            return envelopeRamp(shape, 1.0 - x, -releaseCurve);
        }
        return 1.0;
    }
};

} // namespace cs::synth
