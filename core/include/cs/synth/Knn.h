#pragma once

// Selezione dei grani per somiglianza (§2.4), equivalente di mubu.knn + camu.random di SKataRT.
//
// Dalle patch di SKataRT 1.8.1 (camu.select, radius_visualisation, camu.random):
// - la distanza è euclidea nello spazio dei descrittori normalizzati per deviazione standard
//   (il cerchio del raggio in vista Play è disegnato come radius × stddev di ciascun asse);
// - NavigationRadius 0–100 % diventa radius 0–4 (scale 0. 100. 0. 4.), cioè fino a 4 deviazioni standard;
// - NavigationNeighbors è il k di mubu.knn;
// - in XY Control i pesi sono 1 sulle due colonne degli assi e 0 altrove; il target X/Y (−1…+1) è
//   riportato fra minimo e massimo della colonna (scale -1. 1. min max);
// - camu.random sceglie fra i candidati con la strategia urn (loadmess 2 sul menu first/random/urn).
// Da tarare (§7.2): pesi lineari o al quadrato, comportamento con Radius = Neighbors = 0 (ipotesi k = 1, §8.6).

#include "cs/synth/GrainCorpus.h"
#include "cs/synth/Random.h"

#include <vector>

namespace cs::synth
{

class KnnIndex
{
public:
    // Thread di lavoro: statistiche delle colonne e memoria di lavoro (alloca).
    void build(const GrainCorpus& corpus);

    int numUnits() const noexcept { return numUnits_; }
    int numDescr() const noexcept { return numDescr_; }
    float columnMin(int c) const noexcept { return min_[static_cast<std::size_t>(c)]; }
    float columnMax(int c) const noexcept { return max_[static_cast<std::size_t>(c)]; }
    float columnStdDev(int c) const noexcept { return std_[static_cast<std::size_t>(c)]; }

    // Valore della colonna corrispondente a una posizione −1…+1 sull'asse (vista Play).
    float axisToValue(int column, float pos) const noexcept;

    // Thread audio. target e weights hanno numDescr() valori (peso 0 = colonna ignorata).
    // radius in deviazioni standard (<= 0: nessun limite), k numero di vicini (<= 0: nessun limite).
    // Con radius <= 0 e k <= 0 restituisce solo il più vicino (ipotesi §8.6, k = 1).
    // Scrive i grani in ordine di distanza crescente in out (capacità numUnits()); ritorna quanti.
    // lower/upper (opzionali, numDescr() valori): i grani con una colonna fuori da [lower, upper] sono esclusi
    // (range degli assi, §3.6); ±infinito = nessun limite.
    int query(const GrainCorpus& corpus, const float* target, const float* weights, float radius, int k,
              int* out, float* outDist, const float* lower = nullptr, const float* upper = nullptr) noexcept;
    // Valore della colonna a una frazione 0…1 fra minimo e massimo.
    float fractionToValue(int column, float fraction) const noexcept;

private:
    int numUnits_ = 0;
    int numDescr_ = 0;
    std::vector<float> min_, max_, std_, invStd_;
    std::vector<int> scratchIdx_;
    std::vector<float> scratchDist_;
};

// Conversione dei parametri dell'host nei valori di mubu.knn.
inline float radiusPercentToSigma(float percent) noexcept { return percent * 0.04f; }

// camu.random: scelta di un grano fra i candidati.
enum class ChoiceMode
{
    First = 0,  // il più vicino
    Random = 1, // casuale con ripetizioni
    Urn = 2     // casuale senza ripetizioni finché l'urna non si svuota (default di SKataRT)
};

class CandidateChooser
{
public:
    void prepare(int maxCandidates); // thread di lavoro
    void setMode(ChoiceMode m) noexcept { mode_ = m; }
    ChoiceMode mode() const noexcept { return mode_; }

    // Nuova lista da mubu.knn (svuota l'urna).
    void setCandidates(const int* units, int n) noexcept;
    void clear() noexcept { count_ = 0; remaining_ = 0; }
    int numCandidates() const noexcept { return count_; }
    int nearest() const noexcept { return count_ > 0 ? list_[0] : -1; }

    // Sceglie un grano (−1 se la lista è vuota).
    int choose(Random& rng) noexcept;

private:
    ChoiceMode mode_ = ChoiceMode::Urn;
    std::vector<int> list_, urn_;
    int count_ = 0, remaining_ = 0;
};

} // namespace cs::synth
