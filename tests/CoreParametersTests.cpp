#include "cs/DspUtils.h"
#include "cs/Parameters.h"
#include "cs/SpeakerLayouts.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <set>

using Catch::Approx;

namespace
{
const cs::ParamSpec& P(const char* id)
{
    const auto* p = cs::findParam(id);
    INFO("parametro " << id);
    REQUIRE(p != nullptr);
    return *p;
}
} // namespace

TEST_CASE("Tabella dei parametri: coerenza interna", "[core][params]")
{
    std::set<std::string> ids;
    for (const auto& p : cs::allParams())
    {
        INFO(p.id);
        CHECK(ids.insert(p.id).second); // ID unici
        CHECK(!p.name.empty());
        CHECK(p.min < p.max);
        CHECK(p.def >= p.min);
        CHECK(p.def <= p.max);
        CHECK(p.exponent > 0.0f);
        if (p.type == cs::ParamType::Choice)
        {
            CHECK(p.choices.size() >= 2);
            CHECK(p.max == Approx(float(p.choices.size() - 1)));
        }
        // Round-trip valore -> normalizzato -> valore sul default
        CHECK(p.toValue(p.toNormalised(p.def)) == Approx(p.def).margin(1e-3));
    }
}

TEST_CASE("Parametri esclusi non compaiono nell'APVTS", "[core][params]")
{
    for (const auto& e : cs::excludedParams())
    {
        INFO(e.id);
        CHECK(cs::findParam(e.id) == nullptr);
    }
    CHECK(cs::findParam("OutputMode") == nullptr);
    CHECK(cs::findParam("OutputChannels") == nullptr);
}

TEST_CASE("Intervalli e default dell'Appendice A", "[core][params]")
{
    struct Row { const char* id; float min, max, def; };
    const Row rows[] = {
        { "ChopSegmentDuration", 0, 5000, 250 },
        { "ChopOffsetThreshold", 0, 1000, 0 },
        { "GateOnsetThreshold", -70, 30, -20 },
        { "GateOffsetThreshold", -70, 30, -40 },
        { "GateDurationThreshold", 0, 5000, 0 },
        { "GateMinimumOnsetInterval", 0, 5000, 50 },
        { "GateMaximumSegmentDuration", 0, 10000, 0 },
        { "OnsetOnsetThreshold", -70, 30, 5 },
        { "OnsetOffsetThreshold", -70, 30, -70 },
        { "OnsetMinimumOnsetInterval", 0, 5000, 50 },
        { "OnsetMaximumSegmentDuration", 0, 10000, 10000 },
        { "EditBeg", 0, 1e6f, 0 },
        { "EditTransp", -24, 24, 0 },
        { "NavigationNeighbors", 0, 100, 0 },
        { "NavigationRadius", 0, 100, 0 },
        { "NavigationX", -1, 1, 0 },
        { "NavigationY", -1, 1, 0 },
        { "InputGain", -70, 30, 0 },
        { "LiveWinSize", 5, 1000, 40 },
        { "LiveHopSize", 5, 1000, 20 },
        { "LivePeriodicityThresh", 0, 1, 0.68f },
        { "LivePitchWeight", 0, 1, 0.5f },
        { "EnvFollowAttack", 0.5f, 5000, 1 },
        { "EnvFollowRelease", 5, 5000, 50 },
        { "EnvFollowGate", -99, 0, -99 },
        { "EnvFollowSharpness", -1, 1, 0 },
        { "TrigBeatPeriod", 5, 5000, 125 },
        { "TriggerProbability", 0, 100, 100 },
        { "ReverseProbability", 0, 100, 0 },
        { "EnvDuration", 5, 5000, 250 },
        { "EnvDurationRelative", 1, 200, 100 },
        { "EnvAttack", 1, 5000, 50 },
        { "EnvRelease", 1, 5000, 500 },
        { "EnvAttackCurve", -1, 1, 1 },
        { "EnvReleaseCurve", -1, 1, 1 },
        { "FiltFreq", 20, 20000, 1000 },
        { "FiltQ", 0.1f, 10, 1 },
        { "FiltGain", -12, 12, 0 },
        { "Transp", -24, 24, 0 },
        { "Gain", -70, 30, 0 },
        { "OutputDirect", -70, 30, 0 },
        { "OutputPan", -1, 1, 0 },
        { "OutputWidth", 0, 100, 90 },
        { "OutputSpread", 0, 100, 0 },
        { "OutputVarRate", 30, 5000, 125 },
        { "OutputDistance", 0, 100, 100 },
        { "OutputScatter", 0, 100, 0 },
    };
    for (const auto& r : rows)
    {
        const auto& p = P(r.id);
        INFO(r.id);
        CHECK(p.min == Approx(r.min));
        CHECK(p.max == Approx(r.max));
        CHECK(p.def == Approx(r.def));
    }
}

TEST_CASE("Default dei menu", "[core][params]")
{
    auto def = [](const char* id) { const auto& p = P(id); return p.choices[size_t(p.def)]; };
    CHECK(def("AnalyzeSelection") == "Chop");
    CHECK(def("ChopQuantize") == "1/8");
    CHECK(def("NavigationQuantize") == "Off");
    CHECK(def("NavigationDescrX") == "Pitch");
    CHECK(def("NavigationDescrY") == "Loudness");
    CHECK(def("NavigationDescrSize") == "Periodicity");
    CHECK(def("NavigationDescrColor") == "Brightness");
    CHECK(def("ControlMode") == "XY Control");
    CHECK(def("InputMode") == "L");
    CHECK(def("LiveAudioType") == "Harmonic");
    CHECK(def("LiveDownsampling") == "4x");
    CHECK(def("TrigMode") == "Fence");
    CHECK(def("PeriodMode") == "Period");
    CHECK(def("SyncPeriod") == "16n");
    CHECK(def("EnvDurationMode") == "Abs");
    CHECK(def("EnvShape") == "trapezoid");
    CHECK(def("FiltType") == "Bell");
    CHECK(def("OnsetDetectionCalculationMode") == "Mean");
    CHECK(def("OnsetPreset") == "Melodic");
    CHECK(def("OnsetMarkStartOfBuffer") == "On");
    CHECK(def("LiveAnalysisActive") == "On");
    CHECK(def("FiltActive") == "Off");
    CHECK(def("SpeakerLayout") == "Stereo");
    CHECK(def("OutputScatterDistribution") == "Uniform");

    // Size e Color hanno "off", X e Y no.
    CHECK(P("NavigationDescrSize").choices.back() == "off");
    CHECK(P("NavigationDescrColor").choices.back() == "off");
    CHECK(P("NavigationDescrX").choices.size() == cs::descriptorNames().size());
    CHECK(P("FiltType").choices.size() == 6);
}

TEST_CASE("Curve di Live: v = min + (max-min) * x^exponent", "[core][params]")
{
    const auto& att = P("EnvAttack");
    CHECK(att.exponent == Approx(3.0f));
    CHECK(att.toValue(0.5f) == Approx(1.0f + 4999.0f * 0.125f));
    CHECK(att.toNormalised(att.toValue(0.3f)) == Approx(0.3f));

    CHECK(P("TrigBeatPeriod").exponent == Approx(3.33333f));
    CHECK(P("EnvDuration").exponent == Approx(3.33333f));
    CHECK(P("OutputVarRate").exponent == Approx(3.33333f));
    CHECK(P("EnvFollowAttack").exponent == Approx(3.33333f));
    CHECK(P("FiltFreq").exponent == Approx(4.33333f));
    CHECK(P("FiltQ").exponent == Approx(3.45f));

    const auto& f = P("FiltFreq");
    CHECK(f.toValue(0.0f) == Approx(20.0f));
    CHECK(f.toValue(1.0f) == Approx(20000.0f));
}

TEST_CASE("Parametri per voce", "[core][params]")
{
    for (int v = 0; v < cs::kNumVoices; ++v)
        for (const char* base : { "VoiceGain", "VoiceTransp", "VoicePan", "VoiceActive", "VoiceSolo" })
            CHECK(cs::findParam(cs::voiceParamId(base, v)) != nullptr);
    CHECK(cs::findParam("VoiceGain8") == nullptr);
    CHECK(P("VoiceGain0").provisional);
}

TEST_CASE("Layout degli altoparlanti", "[core][layout]")
{
    CHECK(cs::numChannelsFor(cs::SpeakerLayout::Stereo) == 2);
    CHECK(cs::numChannelsFor(cs::SpeakerLayout::Quad) == 4);
    for (int i = 2; i < int(cs::SpeakerLayout::NumLayouts); ++i)
        CHECK(cs::numChannelsFor(cs::layoutFromIndex(i)) == 8);
    CHECK(int(cs::SpeakerLayout::NumLayouts) == int(P("SpeakerLayout").choices.size()));

    const auto& st = cs::speakersFor(cs::SpeakerLayout::Stereo);
    CHECK(st[0].azimuthDeg == Approx(-30.0f));
    CHECK(st[1].azimuthDeg == Approx(30.0f));
    const auto& quad = cs::speakersFor(cs::SpeakerLayout::Quad);
    CHECK(quad[2].label == "Ls");
    CHECK(quad[3].azimuthDeg == Approx(135.0f));

    for (int i = 0; i < int(cs::SpeakerLayout::NumLayouts); ++i)
    {
        std::set<float> az;
        for (const auto& s : cs::speakersFor(cs::layoutFromIndex(i)))
        {
            CHECK(s.azimuthDeg > -180.0f - 1e-3f);
            CHECK(s.azimuthDeg <= 180.0f);
            CHECK(az.insert(s.azimuthDeg).second); // nessuna cassa duplicata
        }
    }
}

TEST_CASE("Utilità DSP", "[core][dsp]")
{
    CHECK(cs::dbToGain(0.0f) == Approx(1.0f));
    CHECK(cs::dbToGain(-6.0206f) == Approx(0.5f).epsilon(1e-4));
    CHECK(cs::dbToGain(-70.0f) == 0.0f);
    CHECK(cs::quantizeTransp(1.06f) == Approx(1.0f));
    CHECK(cs::quantizeTransp(1.07f) == Approx(1.125f));
}
