#include "cs/analysis/Fft.h"

#include <cassert>
#include <cmath>
#include <numbers>

namespace cs::analysis
{

Fft::Fft(int size) : n(size), bitrev(size_t(size)), twiddles(size_t(size / 2)), work(size_t(size))
{
    assert(size >= 2 && (size & (size - 1)) == 0);
    int bits = 0;
    while ((1 << bits) < n)
        ++bits;
    for (int i = 0; i < n; ++i)
    {
        int r = 0;
        for (int b = 0; b < bits; ++b)
            if (i & (1 << b))
                r |= 1 << (bits - 1 - b);
        bitrev[size_t(i)] = r;
    }
    for (int k = 0; k < n / 2; ++k)
        twiddles[size_t(k)] = std::polar(1.0, -2.0 * std::numbers::pi * k / n);
}

void Fft::transform(std::vector<std::complex<double>>& data) const
{
    for (int i = 0; i < n; ++i)
        if (i < bitrev[size_t(i)])
            std::swap(data[size_t(i)], data[size_t(bitrev[size_t(i)])]);

    for (int len = 2; len <= n; len <<= 1)
    {
        const int half = len / 2;
        const int step = n / len;
        for (int i = 0; i < n; i += len)
            for (int j = 0; j < half; ++j)
            {
                const auto t = twiddles[size_t(j * step)] * data[size_t(i + j + half)];
                const auto u = data[size_t(i + j)];
                data[size_t(i + j)] = u + t;
                data[size_t(i + j + half)] = u - t;
            }
    }
}

void Fft::magnitudes(const float* input, std::vector<float>& mags)
{
    for (int i = 0; i < n; ++i)
        work[size_t(i)] = { double(input[i]), 0.0 };
    transform(work);
    mags.resize(size_t(n / 2 + 1));
    for (int k = 0; k <= n / 2; ++k)
        mags[size_t(k)] = float(std::abs(work[size_t(k)]));
}

} // namespace cs::analysis
