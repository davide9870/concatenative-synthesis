#include "cs/spatial/OutputParams.h"

#include <cmath>

namespace cs::spatial
{

namespace
{
enum Idx
{
    kLayout, kDirectOn, kDirect, kSmooth, kPan, kPanVar, kWidth, kWidthVar, kSpread, kSpreadVar,
    kVarRate, kVarRateVar, kDistance, kScatter, kDistribution, kSeed, kSeedFixed,
    kVoicePanBase
};

const char* const kFixedIds[] = {
    "SpeakerLayout", "OutputDirectEnable", "OutputDirect", "OutputSmooth", "OutputPan", "OutputPanVar",
    "OutputWidth", "OutputWidthVar", "OutputSpread", "OutputSpreadVar", "OutputVarRate", "OutputVarRateVar",
    "OutputDistance", "OutputScatter", "OutputScatterDistribution", "ScatterSeed", "ScatterSeedFixed",
};
static_assert(sizeof(kFixedIds) / sizeof(kFixedIds[0]) == kVoicePanBase);
} // namespace

OutputParamReader::OutputParamReader()
{
    for (const char* id : kFixedIds)
        ids_.emplace_back(id);
    for (int v = 0; v < kNumVoices; ++v)
        ids_.push_back(voiceParamId("VoicePan", v));
}

void OutputParamReader::read(const float* v, OutputParams& p) const noexcept
{
    p.layout = layoutFromIndex(static_cast<int>(std::lround(v[kLayout])));
    p.directOn = v[kDirectOn] >= 0.5f;
    p.directDb = v[kDirect];
    p.smooth = v[kSmooth] >= 0.5f;
    p.pan = v[kPan];
    p.panVarPercent = v[kPanVar];
    p.width = v[kWidth];
    p.widthVarPercent = v[kWidthVar];
    p.spread = v[kSpread];
    p.spreadVarPercent = v[kSpreadVar];
    p.varRateMs = v[kVarRate];
    p.varRateVarPercent = v[kVarRateVar];
    p.distancePercent = v[kDistance];
    p.scatterPercent = v[kScatter];
    p.distribution = std::lround(v[kDistribution]) == 1 ? ScatterDistribution::Gauss : ScatterDistribution::Uniform;
    p.seed = static_cast<int>(std::lround(v[kSeed]));
    p.seedFixed = v[kSeedFixed] >= 0.5f;
    for (int i = 0; i < kNumVoices; ++i)
        p.voicePan[static_cast<std::size_t>(i)] = v[kVoicePanBase + i];
}

} // namespace cs::spatial
