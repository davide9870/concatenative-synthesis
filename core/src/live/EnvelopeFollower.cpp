#include "cs/live/EnvelopeFollower.h"

#include <algorithm>
#include <cmath>

namespace cs::live
{

void RampSmooth::setRamps(int upSamples, int downSamples) noexcept
{
    up = std::max(1, upSamples);
    down = std::max(1, downSamples);
}

void RampSmooth::reset(float value) noexcept
{
    target = out = value;
    incr = 0.0f;
    remaining = 0;
}

float RampSmooth::process(float x) noexcept
{
    if (x != target) // rampsmooth~ riparte a ogni valore nuovo
    {
        target = x;
        remaining = x > out ? up : down;
        incr = (target - out) / float(remaining);
    }
    if (remaining > 0)
    {
        out += incr;
        if (--remaining == 0)
            out = target;
    }
    return out;
}

float EnvelopeFollower::exponentForSharpness(float s) noexcept
{
    // p Convert: split -999 0 -> scale -1. 0. 4. 1. -> !/ 1. ; altrimenti scale 0. 1. 1. 4.
    return s <= 0.0f ? 1.0f / (1.0f - 3.0f * s) : 1.0f + 3.0f * s;
}

float EnvelopeFollower::meterDb(float gain) noexcept
{
    if (gain <= 0.0f)
        return -99.0f;
    const float db = 20.0f * std::log10(gain);
    return std::clamp(std::round(db * 10.0f) / 10.0f, -99.0f, 12.0f);
}

int EnvelopeFollower::msToSamples(float ms) const noexcept
{
    return std::max(1, int(std::lround(double(ms) * sr / 1000.0)));
}

void EnvelopeFollower::prepare(double sampleRate) noexcept
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    paramsValid = false;
    reset();
}

void EnvelopeFollower::reset() noexcept
{
    // Stato di regime del follower spento (ingresso costante 1, guadagno 1): niente rampa all'avvio.
    outSmooth.reset(1.0f);
    avgPos = 0;
    avgBuf.fill(1.0f);
    avgSum = kAverageSize;
    gateOpen = true;
    gateSmooth.reset(1.0f);
}

void EnvelopeFollower::updateParams(const EnvelopeFollowerParams& p) noexcept
{
    if (paramsValid && p.sharpness == last.sharpness && p.gateDb == last.gateDb && p.attackMs == last.attackMs
        && p.releaseMs == last.releaseMs)
        return;
    last = p;
    paramsValid = true;
    exponent = exponentForSharpness(std::clamp(p.sharpness, -1.0f, 1.0f));
    gateHi = std::pow(10.0f, p.gateDb / 20.0f);
    gateLo = std::pow(10.0f, (p.gateDb - kGateHysteresisDb) / 20.0f);
    gateSmooth.setRamps(1, msToSamples(std::max(p.releaseMs, kMinGateReleaseMs)));
    outSmooth.setRamps(msToSamples(p.attackMs), msToSamples(p.releaseMs));
}

void EnvelopeFollower::process(const float* in, float* gainOut, int numSamples,
                               const EnvelopeFollowerParams& params) noexcept
{
    updateParams(params);
    for (int i = 0; i < numSamples; ++i)
    {
        const float x = params.on ? std::abs(in[i]) : 1.0f;

        // average~ 64 absolute
        avgSum += double(x) - double(avgBuf[size_t(avgPos)]);
        avgBuf[size_t(avgPos)] = x;
        if (++avgPos == kAverageSize)
        {
            avgPos = 0;
            double s = 0.0; // ricalcolo periodico: niente deriva numerica
            for (float v : avgBuf)
                s += v;
            avgSum = s;
        }
        const float avg = float(std::max(0.0, avgSum / kAverageSize));

        // thresh~ con isteresi
        if (avg >= gateHi)
            gateOpen = true;
        else if (avg < gateLo)
            gateOpen = false;
        const float g = gateSmooth.process(gateOpen ? 1.0f : 0.0f);

        const float base = avg * (g > 0.0f ? std::pow(g, kGateCurve) : 0.0f);
        const float env = base > 0.0f ? std::pow(base, exponent) : 0.0f;
        gainOut[i] = outSmooth.process(env);
    }
}

} // namespace cs::live
