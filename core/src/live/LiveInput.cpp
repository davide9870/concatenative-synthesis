#include "cs/live/LiveInput.h"

#include <algorithm>
#include <cmath>

namespace cs::live
{

namespace
{
// dbtoa di Max: nessuna soglia (−70 dB vale 0.000316).
float dbtoa(float db) noexcept
{
    return std::pow(10.0f, db / 20.0f);
}
} // namespace

void LiveInput::prepare(double sampleRate, float initialGainDb) noexcept
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    lastDb = initialGainDb;
    gain = targetGain = dbtoa(initialGainDb);
    step = 0.0f;
    remaining = 0;
    peak.store(0.0f);
}

void LiveInput::process(const float* left, const float* right, float* monoOut, int numSamples, float gainDb,
                        InputMode mode) noexcept
{
    if (gainDb != lastDb)
    {
        lastDb = gainDb;
        targetGain = dbtoa(gainDb);
        remaining = std::max(1, int(std::lround(kGainRampMs * sr / 1000.0)));
        step = (targetGain - gain) / float(remaining);
    }

    float pk = 0.0f;
    for (int i = 0; i < numSamples; ++i)
    {
        if (remaining > 0)
        {
            gain += step;
            if (--remaining == 0)
                gain = targetGain;
        }
        const float l = left != nullptr ? left[i] : 0.0f;
        const float r = right != nullptr ? right[i] : 0.0f;
        float y;
        switch (mode)
        {
            case InputMode::R: y = r * gain; break;
            case InputMode::LR: y = (l * gain + r * gain) * kSumGain; break;
            case InputMode::L:
            default: y = l * gain; break;
        }
        monoOut[i] = y;
        pk = std::max(pk, std::abs(y));
    }

    float prev = peak.load(std::memory_order_relaxed);
    while (pk > prev && !peak.compare_exchange_weak(prev, pk, std::memory_order_relaxed))
    {
    }
}

} // namespace cs::live
