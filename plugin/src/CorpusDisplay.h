#pragma once

// Copia leggera del corpus per l'interfaccia (vista Play): descrittori, voce e stato di ogni grano,
// senza l'audio. Si costruisce sul thread dei messaggi quando cambia il corpus del motore.

#include "cs/synth/GrainCorpus.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace cs
{

struct CorpusDisplay
{
    int numUnits = 0;
    int numDescr = 0;
    std::vector<float> descr;        // riga per grano, colonne come cs::descriptorNames()
    std::vector<int> voice;          // voce 0..7
    std::vector<char> active;        // Active della vista Edit
    std::vector<float> colMin, colMax, colStd;

    static CorpusDisplay from(const synth::GrainCorpus& c)
    {
        CorpusDisplay d;
        d.numUnits = c.numUnits();
        d.numDescr = c.numDescr;
        d.descr = c.descr;
        for (const auto& u : c.units)
        {
            d.voice.push_back(u.voice);
            d.active.push_back(u.active ? 1 : 0);
        }
        d.colMin.assign(size_t(d.numDescr), 0.0f);
        d.colMax.assign(size_t(d.numDescr), 0.0f);
        d.colStd.assign(size_t(d.numDescr), 0.0f);
        for (int col = 0; col < d.numDescr; ++col)
        {
            if (d.numUnits == 0)
                break;
            float mn = c.value(0, col), mx = mn;
            double sum = 0.0, sum2 = 0.0;
            for (int u = 0; u < d.numUnits; ++u)
            {
                const float v = c.value(u, col);
                mn = std::min(mn, v);
                mx = std::max(mx, v);
                sum += v;
                sum2 += double(v) * v;
            }
            const double mean = sum / d.numUnits;
            d.colMin[size_t(col)] = mn;
            d.colMax[size_t(col)] = mx;
            d.colStd[size_t(col)] = float(std::sqrt(std::max(0.0, sum2 / d.numUnits - mean * mean)));
        }
        return d;
    }

    float value(int unit, int col) const noexcept { return descr[size_t(unit) * size_t(numDescr) + size_t(col)]; }

    // Posizione sull'asse −1…+1 (inversa di KnnIndex::axisToValue: scale -1. 1. min max).
    float axis(int unit, int col) const noexcept
    {
        const float mn = colMin[size_t(col)], mx = colMax[size_t(col)];
        if (mx <= mn)
            return 0.0f;
        return -1.0f + 2.0f * (value(unit, col) - mn) / (mx - mn);
    }
    // 0…1 fra minimo e massimo della colonna (Size e Color).
    float norm(int unit, int col) const noexcept { return 0.5f * (axis(unit, col) + 1.0f); }
};

} // namespace cs
