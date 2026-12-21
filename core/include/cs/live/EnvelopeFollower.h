#pragma once

// Envelope follower (§2.10), replica della sottopatch "p EnvFollower" di SKataRT 1.8.1:
//
//   in  = EnvelopeFollow ? ingresso live (dopo InputGain e InputMode) : 1          (selector~ 2)
//   avg = media mobile di |in| su 64 campioni                                       (average~ 64 absolute)
//   gate: 1 sopra Gate dB, 0 sotto Gate − 12 dB (isteresi)                          (thresh~)
//         levigato: salita in 1 campione, discesa in max(Release, 15) ms            (rampsmooth~)
//   env = (avg · gate^0.211) ^ esponente(Sharpness)                                  (pow~, pow~)
//   out = env levigato: salita in Attack ms, discesa in Release ms                  (rampsmooth~)
//
// esponente(s) = 1 + 3s per s > 0, 1 / (1 − 3s) per s ≤ 0 (sottopatch "p Convert").
// out moltiplica l'uscita del corpus (mc.*~), non il segnale Direct. Con EnvelopeFollow off
// la stessa catena riceve 1 e converge a guadagno 1, quindi accensione e spegnimento sono
// levigati come nell'originale. Nessuna allocazione dopo prepare().

#include <array>

namespace cs::live
{

// rampsmooth~ di Max: a ogni nuovo valore d'ingresso calcola una rampa lineare dal valore
// attuale al nuovo, lunga rampUp campioni se sale e rampDown se scende. Con un ingresso che
// cambia a ogni campione si comporta come un filtro a un polo con coefficiente 1/N.
class RampSmooth
{
public:
    void setRamps(int upSamples, int downSamples) noexcept;
    void reset(float value) noexcept;
    float process(float x) noexcept;
    float value() const noexcept { return out; }

private:
    int up = 1, down = 1;
    float target = 0.0f, out = 0.0f, incr = 0.0f;
    int remaining = 0;
};

struct EnvelopeFollowerParams
{
    bool on = false;          // EnvelopeFollow
    float sharpness = 0.0f;   // EnvFollowSharpness −1..+1
    float gateDb = -99.0f;    // EnvFollowGate −99..0 dB
    float attackMs = 1.0f;    // EnvFollowAttack 0.5..5000 ms
    float releaseMs = 50.0f;  // EnvFollowRelease 5..5000 ms
};

class EnvelopeFollower
{
public:
    static constexpr int kAverageSize = 64;   // average~ 64
    static constexpr float kGateCurve = 0.211f; // loadmess 0.211 -> pow~
    static constexpr float kGateHysteresisDb = 12.0f;
    static constexpr float kMinGateReleaseMs = 15.0f; // maximum 15.

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    // in: ingresso live mono (ignorato se params.on è false). gainOut: guadagno per campione.
    void process(const float* in, float* gainOut, int numSamples, const EnvelopeFollowerParams& params) noexcept;

    // Ultimo valore d'uscita (per il meter Out, EnvFollowerOutenv: atodb, −99..12 dB).
    float lastGain() const noexcept { return outSmooth.value(); }
    static float meterDb(float gain) noexcept;

    static float exponentForSharpness(float sharpness) noexcept;

private:
    void updateParams(const EnvelopeFollowerParams& p) noexcept;
    int msToSamples(float ms) const noexcept;

    double sr = 48000.0;
    std::array<float, kAverageSize> avgBuf {};
    double avgSum = 0.0;
    int avgPos = 0;
    bool gateOpen = false;
    RampSmooth gateSmooth, outSmooth;
    float exponent = 1.0f, gateHi = 0.0f, gateLo = 0.0f;
    EnvelopeFollowerParams last;
    bool paramsValid = false;
};

} // namespace cs::live
