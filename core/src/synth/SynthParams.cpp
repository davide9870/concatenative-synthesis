#include "cs/synth/SynthParams.h"

#include "cs/DspUtils.h"

#include <cmath>
#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace cs::synth
{

namespace
{
enum Idx
{
    kX, kY, kDescrX, kDescrY, kRadius, kNeighbors, kNavQuant,
    kTrigMode, kPeriodMode, kPeriod, kPeriodVar, kSync, kChance, kReverse,
    kDurMode, kDur, kDurRel, kDurVar, kAtt, kRel, kAttCurve, kRelCurve, kShape,
    kFiltOn, kFiltType, kFiltFreq, kFiltFreqVar, kFiltQ, kFiltQVar, kFiltGain,
    kTransp, kTranspVar, kGain, kGainVar,
    kXMin, kXMax, kYMin, kYMax,
    kVoiceBase // poi 4 × kNumVoices: Active, Solo, Gain, Transp
};

const char* const kFixedIds[] = {
    "NavigationX", "NavigationY", "NavigationDescrX", "NavigationDescrY", "NavigationRadius", "NavigationNeighbors",
    "NavigationQuantize", "TrigMode", "PeriodMode", "TrigBeatPeriod", "TrigBeatPeriodVar", "SyncPeriod",
    "TriggerProbability", "ReverseProbability", "EnvDurationMode", "EnvDuration", "EnvDurationRelative",
    "EnvDurationVar", "EnvAttack", "EnvRelease", "EnvAttackCurve", "EnvReleaseCurve", "EnvShape", "FiltActive",
    "FiltType", "FiltFreq", "FiltFreqVar", "FiltQ", "FiltQVar", "FiltGain", "Transp", "TranspVar", "Gain", "GainVar",
    "NavigationXRangeMin", "NavigationXRangeMax", "NavigationYRangeMin", "NavigationYRangeMax",
};
static_assert(sizeof(kFixedIds) / sizeof(kFixedIds[0]) == kVoiceBase);

int toIndex(float v) noexcept { return static_cast<int>(std::lround(v)); }

std::vector<double> beatsOfChoices(const char* id)
{
    std::vector<double> out;
    if (const auto* p = findParam(id))
        for (const auto& c : p->choices)
            out.push_back(SynthParamReader::noteValueBeats(c));
    return out;
}
} // namespace

SynthParamReader::SynthParamReader()
{
    for (const char* id : kFixedIds)
        ids_.emplace_back(id);
    for (const char* base : { "VoiceActive", "VoiceSolo", "VoiceGain", "VoiceTransp" })
        for (int v = 0; v < kNumVoices; ++v)
            ids_.push_back(voiceParamId(base, v));
    syncBeats_ = beatsOfChoices("SyncPeriod");
    navQuantBeats_ = beatsOfChoices("NavigationQuantize");
}

double SynthParamReader::noteValueBeats(const std::string& name)
{
    if (name.empty() || name == "Off")
        return 0.0;
    double den = 0.0;
    std::size_t pos = 0;
    if (name.rfind("1/", 0) == 0)
    {
        den = std::atof(name.c_str() + 2);
        return den > 0.0 ? 4.0 / den : 0.0;
    }
    while (pos < name.size() && std::isdigit(static_cast<unsigned char>(name[pos])))
        ++pos;
    den = std::atof(name.substr(0, pos).c_str());
    if (den <= 0.0 || pos >= name.size() || name[pos] != 'n')
        return 0.0;
    double beats = 4.0 / den;
    if (pos + 1 < name.size())
    {
        if (name[pos + 1] == 't')
            beats *= 2.0 / 3.0;
        else if (name[pos + 1] == 'd')
            beats *= 1.5;
    }
    return beats;
}

void SynthParamReader::read(const float* v, SynthParams& p) const noexcept
{
    auto pick = [](const std::vector<double>& t, float idx) noexcept {
        const int i = toIndex(idx);
        return (i >= 0 && i < static_cast<int>(t.size())) ? t[static_cast<std::size_t>(i)] : 0.0;
    };
    p.x = v[kX];
    p.y = v[kY];
    p.descrX = toIndex(v[kDescrX]);
    p.descrY = toIndex(v[kDescrY]);
    p.radiusPercent = v[kRadius];
    p.neighbors = toIndex(v[kNeighbors]);
    p.navQuantizeBeats = pick(navQuantBeats_, v[kNavQuant]);

    p.trigMode = static_cast<TrigMode>(std::clamp(toIndex(v[kTrigMode]), 0, 5));
    p.periodSync = toIndex(v[kPeriodMode]) == 1;
    p.periodMs = v[kPeriod];
    p.periodVarPercent = v[kPeriodVar];
    p.syncPeriodBeats = pick(syncBeats_, v[kSync]);
    p.chancePercent = v[kChance];
    p.reversePercent = v[kReverse];

    p.durationRelative = toIndex(v[kDurMode]) == 1;
    p.durationMs = v[kDur];
    p.durationRelPercent = v[kDurRel];
    p.durationVarPercent = v[kDurVar];
    p.attackMs = v[kAtt];
    p.releaseMs = v[kRel];
    p.attackCurve = v[kAttCurve];
    p.releaseCurve = v[kRelCurve];
    p.shape = static_cast<EnvShape>(std::clamp(toIndex(v[kShape]), 0, 3));

    p.filterOn = v[kFiltOn] >= 0.5f;
    p.filterType = static_cast<FilterType>(std::clamp(toIndex(v[kFiltType]), 0, 5));
    p.filterFreq = v[kFiltFreq];
    p.filterFreqVarPercent = v[kFiltFreqVar];
    p.filterQ = v[kFiltQ];
    p.filterQVarPercent = v[kFiltQVar];
    p.filterGainDb = v[kFiltGain];
    p.transpSt = quantizeTransp(v[kTransp]);
    p.transpVarPercent = v[kTranspVar];
    p.gainDb = v[kGain];
    p.gainVarPercent = v[kGainVar];
    {
        const float x0 = std::clamp(v[kXMin] * 0.01f, 0.0f, 1.0f), x1 = std::clamp(v[kXMax] * 0.01f, 0.0f, 1.0f);
        const float y0 = std::clamp(v[kYMin] * 0.01f, 0.0f, 1.0f), y1 = std::clamp(v[kYMax] * 0.01f, 0.0f, 1.0f);
        p.xLo = std::min(x0, x1);
        p.xHi = std::max(x0, x1);
        p.yLo = std::min(y0, y1);
        p.yHi = std::max(y0, y1);
    }

    for (int i = 0; i < kNumVoices; ++i)
    {
        const auto u = static_cast<std::size_t>(i);
        p.voiceActive[u] = v[kVoiceBase + i] >= 0.5f;
        p.voiceSolo[u] = v[kVoiceBase + kNumVoices + i] >= 0.5f;
        p.voiceGainDb[u] = v[kVoiceBase + 2 * kNumVoices + i];
        p.voiceTranspSt[u] = v[kVoiceBase + 3 * kNumVoices + i];
    }
}

} // namespace cs::synth
