#include "cs/spatial/Vbap2D.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace cs::spatial
{

namespace
{
constexpr float kDegToRad = std::numbers::pi_v<float> / 180.0f;

float wrap360(float deg) noexcept
{
    float d = std::fmod(deg, 360.0f);
    if (d < 0.0f)
        d += 360.0f;
    return d >= 360.0f ? 0.0f : d;
}
} // namespace

float wrapAzimuth(float deg) noexcept
{
    const float d = wrap360(deg);
    return d > 180.0f ? d - 360.0f : d;
}

void Vbap2D::setLayout(SpeakerLayout layout) noexcept
{
    const auto& sp = speakersFor(layout); // tabella statica: nessuna allocazione
    std::array<float, kMaxSpeakers> az {};
    const int n = std::min(kMaxSpeakers, static_cast<int>(sp.size()));
    for (int i = 0; i < n; ++i)
        az[static_cast<std::size_t>(i)] = sp[static_cast<std::size_t>(i)].azimuthDeg;
    setSpeakers(az.data(), n);
}

void Vbap2D::setSpeakers(const float* azimuthDeg, int numSpeakers) noexcept
{
    n_ = std::clamp(numSpeakers, 0, kMaxSpeakers);
    for (int i = 0; i < n_; ++i)
        az_[static_cast<std::size_t>(i)] = azimuthDeg[i];
    if (n_ < 2)
        return;

    // Casse ordinate in senso orario (azimut crescente in [0, 360)).
    std::array<int, kMaxSpeakers> order {};
    for (int i = 0; i < n_; ++i)
        order[static_cast<std::size_t>(i)] = i;
    std::sort(order.begin(), order.begin() + n_,
              [this](int x, int y) { return wrap360(az_[static_cast<std::size_t>(x)]) < wrap360(az_[static_cast<std::size_t>(y)]); });

    for (int k = 0; k < n_; ++k)
    {
        auto& arc = arcs_[static_cast<std::size_t>(k)];
        arc.a = order[static_cast<std::size_t>(k)];
        arc.b = order[static_cast<std::size_t>((k + 1) % n_)];
        arc.start = wrap360(az_[static_cast<std::size_t>(arc.a)]);
        float span = wrap360(az_[static_cast<std::size_t>(arc.b)]) - arc.start;
        if (span <= 0.0f)
            span += 360.0f;
        arc.span = span;
        arc.vbap = span < 179.999f;
        if (arc.vbap)
        {
            // Vettori unitari (x = destra, y = fronte): l = (sin az, cos az).
            const float ta = az_[static_cast<std::size_t>(arc.a)] * kDegToRad;
            const float tb = az_[static_cast<std::size_t>(arc.b)] * kDegToRad;
            const float l11 = std::sin(ta), l12 = std::cos(ta);
            const float l21 = std::sin(tb), l22 = std::cos(tb);
            // g = p^T L^-1 con L = [[l11 l12] [l21 l22]] (righe = casse)
            const float det = l11 * l22 - l12 * l21;
            arc.inv[0] = l22 / det;
            arc.inv[1] = -l12 / det;
            arc.inv[2] = -l21 / det;
            arc.inv[3] = l11 / det;
        }
    }
}

void Vbap2D::gains(float azDeg, float spread, float* out) const noexcept
{
    for (int i = 0; i < n_; ++i)
        out[i] = 0.0f;
    if (n_ <= 0)
        return;
    if (n_ == 1)
    {
        out[0] = 1.0f;
        return;
    }

    const float p = wrap360(azDeg);
    const Arc* arc = &arcs_[static_cast<std::size_t>(n_ - 1)];
    for (int k = 0; k < n_; ++k)
    {
        const auto& c = arcs_[static_cast<std::size_t>(k)];
        float off = p - c.start;
        if (off < 0.0f)
            off += 360.0f;
        if (off < c.span)
        {
            arc = &c;
            break;
        }
    }

    float ga = 0.0f, gb = 0.0f;
    if (arc->vbap)
    {
        const float t = azDeg * kDegToRad;
        const float px = std::sin(t), py = std::cos(t);
        ga = std::max(0.0f, px * arc->inv[0] + py * arc->inv[2]);
        gb = std::max(0.0f, px * arc->inv[1] + py * arc->inv[3]);
        const float norm = std::sqrt(ga * ga + gb * gb);
        if (norm > 1e-9f)
        {
            ga /= norm;
            gb /= norm;
        }
        else
        {
            ga = gb = std::numbers::sqrt2_v<float> * 0.5f;
        }
    }
    else
    {
        // Arco di 180° o più (retro dello Stereo): nessuna base VBAP; la sorgente va alla cassa più vicina.
        float off = p - arc->start;
        if (off < 0.0f)
            off += 360.0f;
        const bool nearA = off < 0.5f * arc->span;
        ga = nearA ? 1.0f : 0.0f;
        gb = nearA ? 0.0f : 1.0f;
    }
    out[arc->a] = ga;
    out[arc->b] = gb;

    const float s = std::clamp(spread, 0.0f, 1.0f);
    if (s > 0.0f)
    {
        const float omni = s / static_cast<float>(n_);
        for (int i = 0; i < n_; ++i)
            out[i] = std::sqrt((1.0f - s) * out[i] * out[i] + omni);
    }
}

} // namespace cs::spatial
