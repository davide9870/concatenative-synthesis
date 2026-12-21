#include "cs/analysis/UnitDescriptors.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace cs::analysis
{

UnitDescriptors segmentDescriptors(const FrameMatrix& fm, const Segment& seg, int voice, int unitId,
                                   const AnalysisSettings& settings)
{
    UnitDescriptors u {};
    u[kUnitDuration] = float(seg.durationMs());
    u[kUnitStartTime] = float(seg.startMs);
    u[kUnitVoice] = float(voice);
    u[kUnitUnitID] = float(unitId);

    const int n = fm.numFrames();
    if (n == 0 || fm.hopSize <= 0 || fm.sampleRate <= 0.0)
        return u;

    const double hopMs = 1000.0 * fm.hopSize / fm.sampleRate;
    const double off = fm.offsetMs();
    int first = std::clamp(int(std::ceil((seg.startMs - off) / hopMs - 1e-9)), 0, n);
    int last = std::clamp(int(std::ceil((seg.endMs - off) / hopMs - 1e-9)), 0, n); // escluso
    if (last <= first)
    {
        first = std::clamp(int(std::floor((seg.startMs - off) / hopMs + 1e-9)), 0, n - 1);
        last = first + 1;
    }

    if (settings.robustStats)
    {
        // Frame tenuti: Loudness entro robustDropDb dal massimo del segmento.
        double maxL = -1e9;
        for (int f = first; f < last; ++f)
            maxL = std::max(maxL, double(fm.at(f, kFrameLoudness)));
        std::vector<int> kept;
        for (int f = first; f < last; ++f)
            if (fm.at(f, kFrameLoudness) >= maxL - settings.robustDropDb)
                kept.push_back(f);
        if (kept.empty())
            kept.push_back(first);

        auto median = [](std::vector<double> v) {
            std::sort(v.begin(), v.end());
            const size_t m = v.size() / 2;
            return v.size() % 2 ? v[m] : 0.5 * (v[m - 1] + v[m]);
        };
        double energyAll = 0.0;
        for (int f = first; f < last; ++f)
            energyAll += fm.at(f, kFrameEnergy);
        energyAll /= double(last - first);

        // Pitch: mediana dei frame periodici fra quelli tenuti (altrimenti di tutti i tenuti).
        std::vector<double> voiced, any;
        for (int f : kept)
        {
            any.push_back(fm.at(f, kFrameFrequency));
            if (fm.at(f, kFramePeriodicity) >= settings.yinThreshold)
                voiced.push_back(fm.at(f, kFrameFrequency));
        }
        const double freq = median(voiced.empty() ? any : voiced);

        // Medie pesate con l'energia dei frame tenuti.
        double wSum = 0.0;
        std::array<double, kNumFrameCols> wAcc {};
        double perAcc = 0.0;
        for (int f : kept)
        {
            const double w = std::max(1e-30, double(fm.at(f, kFrameEnergy)));
            wSum += w;
            for (int c = 0; c < kNumFrameCols; ++c)
                wAcc[size_t(c)] += w * fm.at(f, c);
            perAcc += fm.at(f, kFramePeriodicity);
        }
        auto wmean = [&](int c) { return float(wAcc[size_t(c)] / wSum); };

        u[kUnitPitch] = float(freq);
        u[kUnitNoteNumber] = freq > 0.0 ? float(69.0 + 12.0 * std::log2(freq / 440.0)) : 0.0f;
        u[kUnitPeriodicity] = float(perAcc / double(kept.size()));
        u[kUnitEnergy] = float(energyAll);
        u[kUnitLoudness] = float(energyAll > 0.0 ? std::max(settings.loudnessFloorDb, 10.0 * std::log10(energyAll))
                                                 : settings.loudnessFloorDb);
        u[kUnitBrightness] = wmean(kFrameCentroid);
        u[kUnitSpread] = wmean(kFrameSpread);
        u[kUnitAC1] = wmean(kFrameAC1);
        u[kUnitSpectralFlatness] = wmean(kFrameSpectralFlatness);
        u[kUnitHighFrequencyEnergy] = wmean(kFrameHighFreqEnergy);
        u[kUnitMidFrequencyEnergy] = wmean(kFrameMidFreqEnergy);
        u[kUnitHighFrequencyContent] = wmean(kFrameHighFreqContent);
        return u;
    }

    std::array<double, kNumFrameCols> acc {};
    for (int f = first; f < last; ++f)
        for (int c = 0; c < kNumFrameCols; ++c)
            acc[size_t(c)] += fm.at(f, c);
    const double count = last - first;
    auto mean = [&](int c) { return float(acc[size_t(c)] / count); };

    u[kUnitPitch] = mean(kFrameFrequency);
    u[kUnitPeriodicity] = mean(kFramePeriodicity);
    u[kUnitLoudness] = mean(kFrameLoudness);
    u[kUnitBrightness] = mean(kFrameCentroid);
    u[kUnitEnergy] = mean(kFrameEnergy);
    u[kUnitAC1] = mean(kFrameAC1);
    u[kUnitSpread] = mean(kFrameSpread);
    u[kUnitNoteNumber] = mean(kFrameNoteNumber);
    u[kUnitSpectralFlatness] = mean(kFrameSpectralFlatness);
    u[kUnitHighFrequencyEnergy] = mean(kFrameHighFreqEnergy);
    u[kUnitMidFrequencyEnergy] = mean(kFrameMidFreqEnergy);
    u[kUnitHighFrequencyContent] = mean(kFrameHighFreqContent);
    return u;
}

const std::array<std::string, 8>& skatartColumnNames()
{
    static const std::array<std::string, 8> n = { "Duration", "FrequencyMean", "EnergyMean", "PeriodicityMean",
                                                  "AC1Mean", "LoudnessMean", "CentroidMean", "SpreadMean" };
    return n;
}

const std::array<int, 8>& skatartColumns()
{
    static const std::array<int, 8> c = { kUnitDuration, kUnitPitch, kUnitEnergy, kUnitPeriodicity,
                                          kUnitAC1, kUnitLoudness, kUnitBrightness, kUnitSpread };
    return c;
}

} // namespace cs::analysis
