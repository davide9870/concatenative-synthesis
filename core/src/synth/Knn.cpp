#include "cs/synth/Knn.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace cs::synth
{

void KnnIndex::build(const GrainCorpus& corpus)
{
    numUnits_ = corpus.numUnits();
    numDescr_ = corpus.numDescr;
    const auto nd = static_cast<std::size_t>(numDescr_);
    min_.assign(nd, 0.0f);
    max_.assign(nd, 0.0f);
    std_.assign(nd, 1.0f);
    invStd_.assign(nd, 1.0f);
    scratchIdx_.assign(static_cast<std::size_t>(numUnits_), 0);
    scratchDist_.assign(static_cast<std::size_t>(numUnits_), 0.0f);

    for (int c = 0; c < numDescr_; ++c)
    {
        double sum = 0.0, sum2 = 0.0;
        float lo = std::numeric_limits<float>::max(), hi = std::numeric_limits<float>::lowest();
        int n = 0;
        for (int u = 0; u < numUnits_; ++u)
        {
            const float v = corpus.value(u, c);
            if (!std::isfinite(v))
                continue;
            lo = std::min(lo, v);
            hi = std::max(hi, v);
            sum += v;
            sum2 += double(v) * double(v);
            ++n;
        }
        const auto ci = static_cast<std::size_t>(c);
        if (n == 0)
            continue;
        min_[ci] = lo;
        max_[ci] = hi;
        const double mean = sum / n;
        const double var = std::max(0.0, sum2 / n - mean * mean);
        const double sd = std::sqrt(var);
        std_[ci] = sd > 1e-12 ? float(sd) : 1.0f; // colonna costante: nessuna normalizzazione
        invStd_[ci] = 1.0f / std_[ci];
    }
}

float KnnIndex::axisToValue(int column, float pos) const noexcept
{
    if (column < 0 || column >= numDescr_)
        return 0.0f;
    const auto c = static_cast<std::size_t>(column);
    return min_[c] + (pos + 1.0f) * 0.5f * (max_[c] - min_[c]);
}

float KnnIndex::fractionToValue(int column, float fraction) const noexcept
{
    return axisToValue(column, fraction * 2.0f - 1.0f);
}

int KnnIndex::query(const GrainCorpus& corpus, const float* target, const float* weights, float radius, int k,
                    int* out, float* outDist, const float* lower, const float* upper) noexcept
{
    if (numUnits_ == 0 || corpus.numUnits() != numUnits_)
        return 0;

    if (radius <= 0.0f && k <= 0)
        k = 1; // §8.6: ipotesi da confermare in SKataRT

    const float r2 = radius > 0.0f ? radius * radius : std::numeric_limits<float>::max();
    int n = 0;
    for (int u = 0; u < numUnits_; ++u)
    {
        if (!corpus.units[static_cast<std::size_t>(u)].active)
            continue;
        if (lower != nullptr && upper != nullptr)
        {
            bool outside = false;
            for (int c = 0; c < numDescr_ && !outside; ++c)
            {
                const float v = corpus.value(u, c);
                outside = v < lower[c] || v > upper[c];
            }
            if (outside)
                continue;
        }
        float d2 = 0.0f;
        for (int c = 0; c < numDescr_; ++c)
        {
            const float w = weights[c];
            if (w <= 0.0f)
                continue;
            const float v = corpus.value(u, c);
            const float diff = (std::isfinite(v) ? v - target[c] : 0.0f) * invStd_[static_cast<std::size_t>(c)];
            d2 += w * diff * diff;
        }
        if (d2 <= r2)
        {
            scratchIdx_[static_cast<std::size_t>(n)] = u;
            scratchDist_[static_cast<std::size_t>(u)] = d2;
            ++n;
        }
    }

    auto* first = scratchIdx_.data();
    auto byDist = [this](int a, int b) {
        const float da = scratchDist_[static_cast<std::size_t>(a)], db = scratchDist_[static_cast<std::size_t>(b)];
        return da < db || (da == db && a < b);
    };
    if (k > 0 && k < n)
    {
        std::nth_element(first, first + k, first + n, byDist);
        n = k;
    }
    std::sort(first, first + n, byDist); // introsort: nessuna allocazione

    for (int i = 0; i < n; ++i)
    {
        const int u = first[i];
        out[i] = u;
        if (outDist != nullptr)
            outDist[i] = std::sqrt(scratchDist_[static_cast<std::size_t>(u)]);
    }
    return n;
}

void CandidateChooser::prepare(int maxCandidates)
{
    list_.assign(static_cast<std::size_t>(std::max(1, maxCandidates)), -1);
    urn_.assign(list_.size(), -1);
    count_ = remaining_ = 0;
}

void CandidateChooser::setCandidates(const int* units, int n) noexcept
{
    n = std::min<int>(n, static_cast<int>(list_.size()));
    std::copy(units, units + n, list_.begin());
    count_ = n;
    remaining_ = 0; // l'urna si riempie alla prossima scelta
}

int CandidateChooser::choose(Random& rng) noexcept
{
    if (count_ <= 0)
        return -1;
    switch (mode_)
    {
        case ChoiceMode::First:
            return list_[0];
        case ChoiceMode::Random:
            return list_[static_cast<std::size_t>(rng.nextInt(count_))];
        case ChoiceMode::Urn:
        default:
            if (remaining_ <= 0)
            {
                std::copy(list_.begin(), list_.begin() + count_, urn_.begin());
                remaining_ = count_;
            }
            const int r = rng.nextInt(remaining_);
            const int unit = urn_[static_cast<std::size_t>(r)];
            std::swap(urn_[static_cast<std::size_t>(r)], urn_[static_cast<std::size_t>(remaining_ - 1)]);
            --remaining_;
            return unit;
    }
}

} // namespace cs::synth
