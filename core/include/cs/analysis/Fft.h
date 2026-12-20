#pragma once

// FFT radix-2 per l'analisi offline dei descrittori (nessuna dipendenza esterna).

#include <complex>
#include <vector>

namespace cs::analysis
{

class Fft
{
public:
    explicit Fft(int size); // size: potenza di 2

    int size() const noexcept { return n; }

    // Spettro di un segnale reale di lunghezza size(): restituisce le ampiezze |X_k|
    // per k = 0 .. size()/2 (size()/2 + 1 valori), senza normalizzazione.
    void magnitudes(const float* input, std::vector<float>& mags);

    // FFT complessa in place (lunghezza size()).
    void transform(std::vector<std::complex<double>>& data) const;

private:
    int n;
    std::vector<int> bitrev;
    std::vector<std::complex<double>> twiddles;
    std::vector<std::complex<double>> work;
};

} // namespace cs::analysis
