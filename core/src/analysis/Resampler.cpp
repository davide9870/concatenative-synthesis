#include "cs/analysis/Resampler.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace cs::analysis
{
namespace
{

// Funzione di Bessel modificata di prima specie, ordine 0 (serie di potenze).
double besselI0(double x)
{
    double sum = 1.0, term = 1.0;
    const double y = x * x / 4.0;
    for (int k = 1; k < 64; ++k)
    {
        term *= y / (double(k) * double(k));
        sum += term;
        if (term < sum * 1e-16)
            break;
    }
    return sum;
}

} // namespace

long long resampledLength(long long inLength, double inRate, double outRate)
{
    return (long long)std::llround(double(inLength) * outRate / inRate);
}

std::vector<float> resample(const std::vector<float>& in, double inRate, double outRate,
                            const ResamplerQuality& q, const std::function<bool()>& shouldAbort)
{
    if (inRate <= 0.0 || outRate <= 0.0 || in.empty() || std::abs(inRate - outRate) < 1e-9)
        return in;

    const long long outLen = resampledLength((long long)in.size(), inRate, outRate);
    std::vector<float> out(size_t(std::max(0LL, outLen)));

    const double ratio = outRate / inRate;              // > 1: sovracampionamento
    const double cutoff = q.passband * std::min(1.0, ratio); // relativa alla Nyquist d'ingresso
    const double halfLen = double(q.zeroCrossings) / cutoff;  // in campioni d'ingresso
    const double i0beta = besselI0(q.kaiserBeta);
    // Finestra di Kaiser tabulata su r in [0, 1] (interpolazione lineare).
    constexpr int kTable = 8192;
    std::vector<double> kaiser(kTable + 2);
    for (int k = 0; k <= kTable + 1; ++k)
    {
        const double r = std::min(1.0, double(k) / kTable);
        kaiser[size_t(k)] = besselI0(q.kaiserBeta * std::sqrt(1.0 - r * r)) / i0beta;
    }
    const long long n = (long long)in.size();

    for (long long j = 0; j < outLen; ++j)
    {
        if (shouldAbort && (j & 0xFFFF) == 0 && shouldAbort())
            return {};

        const double t = double(j) / ratio; // posizione nel segnale d'ingresso
        const long long first = (long long)std::ceil(t - halfLen);
        const long long last = (long long)std::floor(t + halfLen);
        double acc = 0.0;
        for (long long i = std::max(0LL, first); i <= std::min(n - 1, last); ++i)
        {
            const double x = double(i) - t;
            const double pos = std::abs(x) / halfLen * kTable;
            const int k = std::min(kTable, int(pos));
            const double frac = pos - k;
            const double w = kaiser[size_t(k)] + frac * (kaiser[size_t(k + 1)] - kaiser[size_t(k)]);
            const double arg = std::numbers::pi * cutoff * x;
            const double sinc = std::abs(arg) < 1e-12 ? 1.0 : std::sin(arg) / arg;
            acc += double(in[size_t(i)]) * cutoff * sinc * w;
        }
        out[size_t(j)] = float(acc);
    }
    return out;
}

} // namespace cs::analysis
