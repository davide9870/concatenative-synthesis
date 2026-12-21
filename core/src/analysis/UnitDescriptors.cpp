#include "cs/analysis/UnitDescriptors.h"

#include <algorithm>
#include <cmath>

namespace cs::analysis
{

UnitDescriptors segmentDescriptors(const FrameMatrix& fm, const Segment& seg, int voice, int unitId)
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
