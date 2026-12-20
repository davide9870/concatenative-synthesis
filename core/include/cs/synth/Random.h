#pragma once

// Generatore pseudo-casuale per il thread audio: nessuna allocazione, seminabile, ripetibile.

#include <cstdint>

namespace cs::synth
{

class Random
{
public:
    explicit Random(std::uint64_t seed = 0x9E3779B97F4A7C15ull) noexcept { setSeed(seed); }

    void setSeed(std::uint64_t seed) noexcept
    {
        // splitmix64 per riempire lo stato di xoshiro256**
        for (auto& s : state)
        {
            seed += 0x9E3779B97F4A7C15ull;
            std::uint64_t z = seed;
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
            s = z ^ (z >> 31);
        }
    }

    std::uint64_t next() noexcept
    {
        const std::uint64_t result = rotl(state[1] * 5, 7) * 9;
        const std::uint64_t t = state[1] << 17;
        state[2] ^= state[0];
        state[3] ^= state[1];
        state[1] ^= state[2];
        state[0] ^= state[3];
        state[2] ^= t;
        state[3] = rotl(state[3], 45);
        return result;
    }

    // Intero uniforme in [0, n) (come l'oggetto [random n] di Max). n <= 0 -> 0.
    int nextInt(int n) noexcept
    {
        if (n <= 1)
            return 0;
        return static_cast<int>((next() >> 33) % static_cast<std::uint64_t>(n));
    }

    // Reale uniforme in [0, 1).
    double nextDouble() noexcept { return static_cast<double>(next() >> 11) * 0x1.0p-53; }

    // Reale uniforme in [-1, 1): base delle variazioni casuali (…Var).
    double nextBipolar() noexcept { return nextDouble() * 2.0 - 1.0; }

private:
    static std::uint64_t rotl(std::uint64_t x, int k) noexcept { return (x << k) | (x >> (64 - k)); }
    std::uint64_t state[4] {};
};

} // namespace cs::synth
