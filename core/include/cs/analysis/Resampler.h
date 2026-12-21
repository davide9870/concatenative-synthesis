#pragma once

// Ricampionamento offline dei file del corpus alla frequenza di lavoro (§2.1, @resamplefiles 1).
// Sinc a finestra di Kaiser, fase calcolata per ogni campione d'uscita (nessuna tabella):
// è lento ma esatto, e gira solo sul thread di caricamento.

#include <functional>
#include <vector>

namespace cs::analysis
{

struct ResamplerQuality
{
    int zeroCrossings = 32;    // semilunghezza del kernel, in attraversamenti dello zero
    double kaiserBeta = 9.0;   // ~ -90 dB di attenuazione
    double passband = 0.95;    // frequenza di taglio relativa alla Nyquist più bassa
};

// Ricampiona un canale da inRate a outRate. Se le frequenze coincidono restituisce una copia.
// shouldAbort (opzionale) viene interrogata periodicamente: se restituisce true il risultato è vuoto.
std::vector<float> resample(const std::vector<float>& in, double inRate, double outRate,
                            const ResamplerQuality& q = {},
                            const std::function<bool()>& shouldAbort = {});

// Numero di campioni d'uscita per una durata di inLength campioni a inRate.
long long resampledLength(long long inLength, double inRate, double outRate);

} // namespace cs::analysis
