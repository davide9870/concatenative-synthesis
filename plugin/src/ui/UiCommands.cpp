#include "ui/UiCommands.h"

#include "cs/spatial/PanModulator.h"

namespace cs::ui
{

const std::vector<std::string>& resetGroupIds(ResetGroup g)
{
    static const std::vector<std::string> voices = [] {
        std::vector<std::string> v;
        for (const char* base : { "VoiceActive", "VoiceSolo", "VoiceGain", "VoiceTransp", "VoicePan" })
            for (int i = 0; i < kNumVoices; ++i)
                v.push_back(voiceParamId(base, i));
        return v;
    }();
    static const std::vector<std::string> navigation = { "NavigationX", "NavigationY", "NavigationRadius",
                                                          "NavigationNeighbors", "NavigationQuantize" };
    static const std::vector<std::string> descr = { "NavigationDescrX", "NavigationDescrY", "NavigationDescrSize",
                                                     "NavigationDescrColor", "NavigationXRangeMin",
                                                     "NavigationXRangeMax", "NavigationYRangeMin",
                                                     "NavigationYRangeMax" };
    static const std::vector<std::string> weights = { "LiveAudioType", "LivePitchWeight", "LivePeriodicityWeight",
                                                       "LiveLoudnessWeight", "LiveBrightnessWeight" };
    static const std::vector<std::string> analysis = { "LiveWinSize", "LiveHopSize", "LivePeriodicityThresh",
                                                        "LiveDownsampling" };
    static const std::vector<std::string> envelope = { "ReverseProbability", "EnvDurationMode", "EnvDuration",
                                                        "EnvDurationRelative", "EnvDurationVar", "EnvAttack",
                                                        "EnvRelease", "EnvLink", "EnvAttackCurve",
                                                        "EnvReleaseCurve", "EnvShape" };
    static const std::vector<std::string> filter = { "FiltType", "FiltFreq", "FiltFreqVar", "FiltQ", "FiltQVar",
                                                      "FiltGain" };
    static const std::vector<std::string> transpGain = { "Transp", "TranspVar", "Gain", "GainVar" };
    static const std::vector<std::string> output = { "OutputDirect", "OutputSmooth", "OutputPan", "OutputPanVar",
                                                      "OutputWidth", "OutputWidthVar", "OutputSpread",
                                                      "OutputSpreadVar", "OutputVarRate", "OutputVarRateVar",
                                                      "OutputDistance", "OutputScatter", "OutputScatterDistribution" };
    static const std::vector<std::string> chop = { "ChopSegmentDuration", "ChopOffsetThreshold", "ChopQuantize" };
    static const std::vector<std::string> gate = { "GateOnsetThreshold", "GateOffsetThreshold", "GateDurationThreshold",
                                                    "GateMinimumOnsetInterval", "GateMaximumSegmentDuration" };
    static const std::vector<std::string> onset = { "OnsetOnsetThreshold", "OnsetMedianFilterSize",
                                                     "OnsetOffsetThreshold", "OnsetDurationThreshold",
                                                     "OnsetMinimumOnsetInterval", "OnsetMaximumSegmentDuration",
                                                     "OnsetMarkStartOfBuffer", "OnsetDetectionCalculationMode",
                                                     "OnsetPreset" };
    switch (g)
    {
        case ResetGroup::Chop: return chop;
        case ResetGroup::Gate: return gate;
        case ResetGroup::Onset: return onset;
        case ResetGroup::Voices: return voices;
        case ResetGroup::Navigation: return navigation;
        case ResetGroup::NavigationDescr: return descr;
        case ResetGroup::LiveWeights: return weights;
        case ResetGroup::LiveAnalysis: return analysis;
        case ResetGroup::Envelope: return envelope;
        case ResetGroup::Filter: return filter;
        case ResetGroup::TranspGain: return transpGain;
        case ResetGroup::Output: return output;
    }
    return voices;
}

void resetGroup(UiContext& ctx, ResetGroup g)
{
    for (const auto& id : resetGroupIds(g))
        ctx.resetToDefault(id);
}

void quantizeToTempo(UiContext& ctx, const juce::String& paramId, double bpm)
{
    const auto& spec = ctx.spec(paramId);
    const double q = spatial::PanModulator::quantizeVarRateMs(double(ctx.value(paramId)), bpm);
    ctx.set(paramId, juce::jlimit(spec.min, spec.max, float(q)));
}

EnvLinker::EnvLinker(UiContext& c) : ctx(c)
{
    attack = std::make_unique<juce::ParameterAttachment>(ctx.param("EnvAttack"),
                                                         [this](float v) { follow("EnvAttack", "EnvRelease", v); });
    release = std::make_unique<juce::ParameterAttachment>(ctx.param("EnvRelease"),
                                                          [this](float v) { follow("EnvRelease", "EnvAttack", v); });
}

void EnvLinker::follow(const juce::String&, const juce::String& to, float value)
{
    if (busy || ctx.value("EnvLink") < 0.5f || std::abs(ctx.value(to) - value) < 1.0e-4f)
        return;
    const juce::ScopedValueSetter<bool> guard(busy, true);
    ctx.set(to, value);
}

} // namespace cs::ui
