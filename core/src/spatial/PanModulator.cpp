#include "cs/spatial/PanModulator.h"

#include <algorithm>
#include <cmath>

namespace cs::spatial
{

double PanModulator::fold(double x, double lo, double hi) noexcept
{
    const double range = hi - lo;
    if (range <= 0.0)
        return lo;
    double t = std::fmod(x - lo, 2.0 * range);
    if (t < 0.0)
        t += 2.0 * range;
    return t <= range ? lo + t : hi - (t - range);
}

double PanModulator::quantizeVarRateMs(double ms, double bpm) noexcept
{
    // translate notevalues ms: 1n = 4 semiminime.
    const double quarterMs = 60000.0 / std::max(1.0, bpm);
    double best = quarterMs * 4.0 / 128.0;
    for (int n : { 128, 64, 32, 16, 8, 4, 2, 1 })
    {
        const double v = quarterMs * 4.0 / n;
        if (std::abs(v - ms) < std::abs(best - ms))
            best = v;
    }
    return best;
}

void PanModulator::Offset::set(double newTarget, double rampSamples) noexcept
{
    target = newTarget;
    if (rampSamples < 1.0)
    {
        value = newTarget;
        remaining = 0;
        step = 0.0;
        return;
    }
    remaining = static_cast<std::int64_t>(std::llround(rampSamples));
    step = (target - value) / static_cast<double>(remaining);
}

void PanModulator::Offset::run(std::int64_t n) noexcept
{
    if (remaining <= 0)
        return;
    if (n >= remaining)
    {
        value = target;
        remaining = 0;
        return;
    }
    value += step * static_cast<double>(n);
    remaining -= n;
}

void PanModulator::prepare(double sampleRate) noexcept
{
    sampleRate_ = sampleRate;
    reset();
}

void PanModulator::reset() noexcept
{
    voices_ = {};
    periodMs_ = 125.0;
    toNextTick_ = 0.0;
    ticks_ = 0;
}

void PanModulator::tick(const OutputParams& p) noexcept
{
    // p Metro
    const double r = rng_.nextInt(1000) * 0.001;
    const double sign = rng_.nextInt(2) == 0 ? -1.0 : 1.0; // decide → zl lookup -1 1
    const double v = r * p.varRateVarPercent * 0.01 * sign;
    const double rate = p.varRateMs;
    periodMs_ = v <= 0.0 ? rate * (1.0 + 0.5 * v) : rate * (1.0 + v);
    ++ticks_;

    const double ramp = p.smooth ? periodMs_ * 0.001 * sampleRate_ : 0.0;
    for (auto& vo : voices_)
    {
        const double rp = rng_.nextInt(1000) * 0.001;
        const double sp = rng_.nextInt(2) == 0 ? -1.0 : 1.0;
        vo.pan.set(rp * p.panVarPercent * 0.01 * 180.0 * sp, ramp);
        const double rw = rng_.nextInt(1000) * 0.001;
        vo.width.set(rw * p.widthVarPercent * 0.01 * 90.0, ramp);
        const double rs = rng_.nextInt(1000) * 0.001;
        const double ss = rng_.nextInt(2) == 0 ? -1.0 : 1.0;
        vo.spread.set(rs * p.spreadVarPercent * ss, ramp);
    }
}

void PanModulator::snapshot(const OutputParams& p, std::array<Raw, kVoices>& out) const noexcept
{
    for (std::size_t i = 0; i < voices_.size(); ++i)
    {
        out[i].pan = p.pan * 180.0 + voices_[i].pan.value;
        out[i].width = p.width * 0.9 + voices_[i].width.value;
        out[i].spread = p.spread + voices_[i].spread.value;
    }
}

void PanModulator::advance(const OutputParams& p, int numSamples) noexcept
{
    // routepass 0: una variazione portata a 0 azzera subito l'offset.
    auto zeroIf = [this](float var, float& last, Offset Voice::*member) noexcept
    {
        if (var <= 0.0f && last > 0.0f)
            for (auto& vo : voices_)
                (vo.*member).set(0.0, 0.0);
        last = var;
    };
    zeroIf(p.panVarPercent, lastPanVar_, &Voice::pan);
    zeroIf(p.widthVarPercent, lastWidthVar_, &Voice::width);
    zeroIf(p.spreadVarPercent, lastSpreadVar_, &Voice::spread);

    snapshot(p, start_);

    std::int64_t done = 0;
    while (done < numSamples)
    {
        if (toNextTick_ <= 0.0)
        {
            tick(p);
            toNextTick_ += std::max(1.0, periodMs_ * 0.001 * sampleRate_);
        }
        const auto untilTick = static_cast<std::int64_t>(std::ceil(toNextTick_));
        const std::int64_t n = std::min<std::int64_t>(numSamples - done, std::max<std::int64_t>(1, untilTick));
        for (auto& vo : voices_)
        {
            vo.pan.run(n);
            vo.width.run(n);
            vo.spread.run(n);
        }
        toNextTick_ -= static_cast<double>(n);
        done += n;
    }

    snapshot(p, end_);
}

VoiceSpatialState PanModulator::stateAt(int voice, float fraction) const noexcept
{
    const auto i = static_cast<std::size_t>(std::clamp(voice, 0, kVoices - 1));
    const double f = std::clamp(static_cast<double>(fraction), 0.0, 1.0);
    const auto& a = start_[i];
    const auto& b = end_[i];
    VoiceSpatialState s;
    s.azimuthDeg = static_cast<float>(fold(a.pan + (b.pan - a.pan) * f, -360.0, 360.0));
    s.widthDeg = static_cast<float>(fold(a.width + (b.width - a.width) * f, 0.0, 90.0));
    // spread/omni di spat5 accetta 0…100 %: i valori fuori intervallo dopo il fold si limitano (da verificare).
    const double sp = fold(a.spread + (b.spread - a.spread) * f, -180.0, 180.0);
    s.spread = static_cast<float>(std::clamp(sp, 0.0, 100.0) * 0.01);
    return s;
}

} // namespace cs::spatial
