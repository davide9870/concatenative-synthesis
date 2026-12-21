#include "cs/spatial/Spatializer.h"

#include "cs/DspUtils.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace cs::spatial
{

namespace
{
constexpr float kDegToRad = std::numbers::pi_v<float> / 180.0f;
constexpr float kRadToDeg = 180.0f / std::numbers::pi_v<float>;
} // namespace

void Spatializer::prepare(double sampleRate, int maxBlockSize)
{
    sampleRate_ = sampleRate;
    maxBlock_ = std::max(1, maxBlockSize);
    layout_ = params_.layout;
    panner_.setLayout(layout_);
    modulator_.prepare(sampleRate);
    slots_ = {};
    lastSeed_ = -1;
    lastSeedFixed_ = false;
    lastPlaying_ = false;
    directGain_ = directTarget_ = directStep_ = 0.0;
    directRemaining_ = 0;
    for (auto& pk : peaks_)
        pk.store(0.0f);
}

void Spatializer::beginBlock(const OutputParams& p, bool transportPlaying, float* const* out, int numOutChannels,
                             int numSamples) noexcept
{
    params_ = p;
    if (p.layout != layout_ || panner_.numSpeakers() == 0)
    {
        layout_ = p.layout;
        panner_.setLayout(layout_);
    }

    // Scatter: con Seed fisso il generatore riparte da Seed all'attivazione, al cambio di Seed e a ogni avvio del trasporto.
    if (p.seedFixed && (!lastSeedFixed_ || p.seed != lastSeed_ || (transportPlaying && !lastPlaying_)))
        scatterRng_.setSeed(static_cast<std::uint64_t>(p.seed));
    lastSeedFixed_ = p.seedFixed;
    lastSeed_ = p.seed;
    lastPlaying_ = transportPlaying;

    modulator_.advance(p, numSamples);

    out_ = out;
    grainGain_ = nullptr;
    numOut_ = std::min(panner_.numSpeakers(), std::max(0, numOutChannels));
    numSamples_ = numSamples;

    const double target = p.directOn ? dbToGain(p.directDb) : 0.0;
    if (target != directTarget_)
    {
        directTarget_ = target;
        directRemaining_ = std::max<std::int64_t>(1, std::llround(kDirectRampMs * 0.001 * sampleRate_));
        directStep_ = (directTarget_ - directGain_) / static_cast<double>(directRemaining_);
    }
}

void Spatializer::mixDirect(const float* inLeft, const float* inRight) noexcept
{
    if (directGain_ == 0.0 && directTarget_ == 0.0)
        return;
    if (numOut_ <= 0 || numSamples_ <= 0)
        return;

    Gains g0, g1;
    computeGains(kDirectVoice, -1, 0.0f, g0);
    computeGains(kDirectVoice, -1, 1.0f, g1);

    // Guadagno di Direct con rampa lineare di 50 ms, poi panner come nona voce, a pezzi di 64 campioni.
    constexpr int kChunk = 64;
    std::array<float, kChunk> l {}, r {};
    for (int start = 0; start < numSamples_; start += kChunk)
    {
        const int n = std::min(kChunk, numSamples_ - start);
        for (int i = 0; i < n; ++i)
        {
            if (directRemaining_ > 0)
            {
                directGain_ += directStep_;
                if (--directRemaining_ == 0)
                    directGain_ = directTarget_;
            }
            const auto g = static_cast<float>(directGain_);
            l[static_cast<std::size_t>(i)] = inLeft[start + i] * g;
            r[static_cast<std::size_t>(i)] = inRight[start + i] * g;
        }
        // Guadagni interpolati sul pezzo.
        Gains a, b;
        const float fa = float(start) / float(numSamples_), fb = float(start + n) / float(numSamples_);
        for (int c = 0; c < numOut_; ++c)
        {
            const auto k = static_cast<std::size_t>(c);
            a.l[k] = g0.l[k] + (g1.l[k] - g0.l[k]) * fa;
            a.r[k] = g0.r[k] + (g1.r[k] - g0.r[k]) * fa;
            b.l[k] = g0.l[k] + (g1.l[k] - g0.l[k]) * fb;
            b.r[k] = g0.r[k] + (g1.r[k] - g0.r[k]) * fb;
        }
        // mixSources lavora su indici del blocco: sposta i puntatori.
        mixSources(a, b, l.data() - start, r.data() - start, start, start + n);
    }
}

void Spatializer::grainStarted(int slot, int voice) noexcept
{
    (void) voice;
    if (slot < 0 || slot >= kSlots)
        return;
    drawScatter(slots_[static_cast<std::size_t>(slot)]);
}

void Spatializer::mixGrain(int slot, int voice, const float* left, const float* right, int from, int to) noexcept
{
    if (to <= from || numOut_ <= 0 || numSamples_ <= 0)
        return;
    Gains g0, g1;
    computeGains(voice, slot, float(from) / float(numSamples_), g0);
    computeGains(voice, slot, float(to) / float(numSamples_), g1);
    mixSources(g0, g1, left, right, from, to, grainGain_);
    if (voice >= 0 && voice < 8)
    {
        float pl = 0.0f, pr = 0.0f;
        for (int i = from; i < to; ++i)
        {
            const float k = grainGain_ != nullptr ? grainGain_[i] : 1.0f;
            pl = std::max(pl, std::abs(left[i] * k));
            pr = std::max(pr, std::abs(right[i] * k));
        }
        notePeak(voicePeaks_[static_cast<std::size_t>(voice * 2)], pl);
        notePeak(voicePeaks_[static_cast<std::size_t>(voice * 2 + 1)], pr);
    }
}

void Spatializer::notePeak(std::atomic<float>& m, float pk) noexcept
{
    float prev = m.load(std::memory_order_relaxed);
    while (pk > prev && !m.compare_exchange_weak(prev, pk, std::memory_order_relaxed))
    {
    }
}

float Spatializer::takeVoicePeak(int voice, int side) noexcept
{
    if (voice < 0 || voice >= 8)
        return 0.0f;
    return voicePeaks_[static_cast<std::size_t>(voice * 2 + (side & 1))].exchange(0.0f, std::memory_order_relaxed);
}

void Spatializer::drawScatter(ScatterOffset& o) noexcept
{
    const double radius = std::clamp(params_.scatterPercent, 0.0f, 100.0f) * 0.01;
    if (radius <= 0.0)
    {
        o = {};
        return;
    }
    const double twoPi = 2.0 * std::numbers::pi;
    if (params_.distribution == ScatterDistribution::Uniform)
    {
        // Uniforme nel cerchio di raggio Scatter.
        const double r = radius * std::sqrt(scatterRng_.nextDouble());
        const double th = twoPi * scatterRng_.nextDouble();
        o.dx = static_cast<float>(r * std::sin(th));
        o.dy = static_cast<float>(r * std::cos(th));
    }
    else
    {
        // Gaussiana 2D, deviazione standard = Scatter / 2 su ogni asse (Box-Muller).
        const double sigma = radius * 0.5;
        const double u1 = 1.0 - scatterRng_.nextDouble(); // (0, 1]
        const double u2 = scatterRng_.nextDouble();
        const double m = std::sqrt(-2.0 * std::log(u1));
        o.dx = static_cast<float>(sigma * m * std::sin(twoPi * u2));
        o.dy = static_cast<float>(sigma * m * std::cos(twoPi * u2));
    }
}

void Spatializer::grainPosition(int voice, int slot, float fraction, float& x, float& y) const noexcept
{
    const auto st = modulator_.stateAt(voice, fraction);
    const float d0 = voice == kDirectVoice ? 1.0f : std::clamp(params_.distancePercent, 0.0f, 100.0f) * 0.01f;
    x = d0 * std::sin(st.azimuthDeg * kDegToRad);
    y = d0 * std::cos(st.azimuthDeg * kDegToRad);
    if (slot >= 0 && slot < kSlots && voice != kDirectVoice)
    {
        x += slots_[static_cast<std::size_t>(slot)].dx;
        y += slots_[static_cast<std::size_t>(slot)].dy;
    }
}

void Spatializer::computeGains(int voice, int slot, float fraction, Gains& g) const noexcept
{
    const auto st = modulator_.stateAt(voice, fraction);
    float az = st.azimuthDeg;
    float spread = st.spread;

    // Scatter e Distance (solo per i grani delle voci del corpus).
    if (voice != kDirectVoice && slot >= 0 && slot < kSlots)
    {
        const auto& o = slots_[static_cast<std::size_t>(slot)];
        const bool offCentre = params_.distancePercent < 100.0f || o.dx != 0.0f || o.dy != 0.0f;
        if (offCentre)
        {
            float x = 0.0f, y = 0.0f;
            grainPosition(voice, slot, fraction, x, y);
            const float d = std::sqrt(x * x + y * y);
            if (d > 1e-6f)
                az = std::atan2(x, y) * kRadToDeg;
            spread = std::max(spread, 1.0f - std::min(d, 1.0f)); // spread_grano = max(Spread, 1 − d)
        }
    }

    float azL = az - st.widthDeg;
    float azR = az + st.widthDeg;
    if (layout_ == SpeakerLayout::Stereo) // p Clip: con 2 canali gli azimut restano in ±90°
    {
        azL = std::clamp(azL, -90.0f, 90.0f);
        azR = std::clamp(azR, -90.0f, 90.0f);
    }

    float bl = 1.0f, br = 1.0f;
    if (voice >= 0 && voice < kNumVoices)
    {
        // M4L.cross1~: clip −50…50, fase 0…0.25 → L × cos, R × sin.
        const float vp = std::clamp(params_.voicePan[static_cast<std::size_t>(voice)], -1.0f, 1.0f);
        const float phi = (vp + 1.0f) * 0.25f * std::numbers::pi_v<float>;
        bl = std::cos(phi);
        br = std::sin(phi);
    }

    panner_.gains(azL, spread, g.l.data());
    panner_.gains(azR, spread, g.r.data());
    const int n = panner_.numSpeakers();
    for (int c = 0; c < n; ++c)
    {
        g.l[static_cast<std::size_t>(c)] *= bl;
        g.r[static_cast<std::size_t>(c)] *= br;
    }
}

void Spatializer::sourceGains(int voice, int slot, float fraction, float* gl, float* gr) const noexcept
{
    Gains g;
    computeGains(voice, slot, fraction, g);
    for (int c = 0; c < panner_.numSpeakers(); ++c)
    {
        gl[c] = g.l[static_cast<std::size_t>(c)];
        gr[c] = g.r[static_cast<std::size_t>(c)];
    }
}

void Spatializer::mixSources(const Gains& g0, const Gains& g1, const float* left, const float* right, int from,
                             int to, const float* extraGain) noexcept
{
    const float inv = 1.0f / static_cast<float>(to - from);
    for (int c = 0; c < numOut_; ++c)
    {
        const auto k = static_cast<std::size_t>(c);
        const float l0 = g0.l[k], r0 = g0.r[k];
        const float dl = (g1.l[k] - l0) * inv, dr = (g1.r[k] - r0) * inv;
        if (l0 == 0.0f && r0 == 0.0f && dl == 0.0f && dr == 0.0f)
            continue;
        float* o = out_[c];
        if (extraGain != nullptr)
            for (int i = from; i < to; ++i)
            {
                const float t = static_cast<float>(i - from);
                o[i] += ((l0 + dl * t) * left[i] + (r0 + dr * t) * right[i]) * extraGain[i];
            }
        else
            for (int i = from; i < to; ++i)
            {
                const float t = static_cast<float>(i - from);
                o[i] += (l0 + dl * t) * left[i] + (r0 + dr * t) * right[i];
            }
    }
}

void Spatializer::endBlock() noexcept
{
    for (int c = 0; c < numOut_; ++c)
    {
        float pk = 0.0f;
        const float* o = out_[c];
        for (int i = 0; i < numSamples_; ++i)
            pk = std::max(pk, std::abs(o[i]));
        notePeak(peaks_[static_cast<std::size_t>(c)], pk);
    }
}

float Spatializer::takePeak(int channel) noexcept
{
    if (channel < 0 || channel >= kMaxSpeakers)
        return 0.0f;
    return peaks_[static_cast<std::size_t>(channel)].exchange(0.0f, std::memory_order_relaxed);
}

} // namespace cs::spatial
