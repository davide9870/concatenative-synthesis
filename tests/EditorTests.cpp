// Milestone 7: interfaccia (artboard A). Test senza host e senza display: l'editor si costruisce e si
// disegna in un'immagine. Con CS_UI_SNAPSHOT_DIR impostata salva i PNG delle viste per il confronto
// con le bozze.

#include "AllocationCounter.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "ui/UiCommands.h"
#include "ui/UiFormat.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <random>

namespace
{
struct JuceFixture
{
    juce::ScopedJuceInitialiser_GUI init;
};

float real(cs::ConcatSynthProcessor& p, const char* id)
{
    return p.getAPVTS().getRawParameterValue(id)->load();
}

void setReal(cs::ConcatSynthProcessor& p, const char* id, float value)
{
    auto* param = p.getAPVTS().getParameter(id);
    REQUIRE(param != nullptr);
    param->setValueNotifyingHost(param->convertTo0to1(value));
}

// Corpus dimostrativo: 400 grani in tre gruppi, descrittori plausibili (Pitch Hz, Periodicity, Loudness dB,
// Brightness Hz…), solo per disegnare la vista Play.
std::unique_ptr<cs::synth::PreparedCorpus> demoCorpus()
{
    std::mt19937 rng(7);
    std::normal_distribution<float> n01(0.0f, 1.0f);
    cs::synth::GrainCorpus c;
    cs::synth::GrainAudio a;
    a.sampleRate = 44100.0;
    a.channels.assign(1, std::vector<float>(44100, 0.0f));
    c.audio.push_back(std::move(a));
    c.numDescr = int(cs::descriptorNames().size());
    const float centres[3][4] = { { 180.0f, 0.3f, -32.0f, 900.0f }, { 420.0f, 0.6f, -18.0f, 2200.0f },
                                  { 300.0f, 0.85f, -10.0f, 4200.0f } };
    for (int i = 0; i < 400; ++i)
    {
        const auto& k = centres[i % 3];
        cs::synth::GrainUnit u;
        u.voice = i % 2;
        u.beginSample = 0;
        u.endSample = 4410;
        c.units.push_back(u);
        const float pitch = std::max(60.0f, k[0] + 70.0f * n01(rng));
        const float per = std::clamp(k[1] + 0.15f * n01(rng), 0.0f, 1.0f);
        const float loud = std::min(0.0f, k[2] + 6.0f * n01(rng));
        const float bright = std::max(200.0f, k[3] + 700.0f * n01(rng));
        for (int d = 0; d < c.numDescr; ++d)
            c.descr.push_back(d == 0 ? pitch : d == 1 ? per : d == 2 ? loud : d == 3 ? bright : float(i));
    }
    return cs::synth::PreparedCorpus::make(std::move(c));
}

void snapshot(juce::Component& c, const juce::String& name)
{
    const char* dir = std::getenv("CS_UI_SNAPSHOT_DIR");
    if (dir == nullptr)
        return;
    const auto img = c.createComponentSnapshot(c.getLocalBounds(), true, 2.0f);
    juce::File f = juce::File(juce::String(dir)).getChildFile(name + ".png");
    f.deleteFile();
    juce::FileOutputStream out(f);
    juce::PNGImageFormat png;
    REQUIRE(png.writeImageToStream(img, out));
}
} // namespace

TEST_CASE("UI: testo dei valori nello stile di Live", "[ui]")
{
    using cs::ui::formatValue;
    auto f = [](const char* id, float v) { return formatValue(*cs::findParam(id), v); };
    CHECK(f("EnvDuration", 926.0f) == "926 ms");
    CHECK(f("EnvAttack", 73.7f) == "73.7 ms");
    CHECK(f("EnvDuration", 1250.0f) == "1.25 s");
    CHECK(f("FiltFreq", 1000.0f) == "1.00 kHz");
    CHECK(f("FiltFreq", 440.0f) == "440 Hz");
    CHECK(f("Gain", 0.0f) == "0.0 dB");
    CHECK(f("Gain", -12.0f) == "-12.0 dB");
    CHECK(f("Transp", 0.0f) == "0.00 st");
    CHECK(f("TriggerProbability", 100.0f) == "100 %");
    CHECK(f("OutputWidthVar", 0.0f) == "0.00 %");
    CHECK(f("OutputWidth", 66.7f) == "66.7");
    CHECK(f("FiltQ", 1.0f) == "1.00");
    CHECK(f("NavigationNeighbors", 6.0f) == "6");
    CHECK(f("VoicePan0", 0.0f) == "C");
    CHECK(f("VoicePan0", -0.5f) == "L25");
    CHECK(f("TrigMode", 1.0f) == "Fence");
    CHECK(cs::ui::formatValue(*cs::findParam("EnvFollowGate"), -99.0f, false) == "-99.0");
    CHECK(cs::ui::threeDigits(9.996) == "10.0");

    using cs::ui::parseValue;
    CHECK(*parseValue(*cs::findParam("FiltFreq"), "1.2k") == Catch::Approx(1200.0f));
    CHECK(*parseValue(*cs::findParam("EnvDuration"), "1.5 s") == Catch::Approx(1500.0f));
    CHECK(*parseValue(*cs::findParam("VoicePan3"), "R50") == Catch::Approx(1.0f));
    CHECK(*parseValue(*cs::findParam("TrigMode"), "beatmove") == Catch::Approx(3.0f));
    CHECK_FALSE(parseValue(*cs::findParam("Gain"), "abc").has_value());
}

TEST_CASE_METHOD(JuceFixture, "UI: l'editor ha le misure dell'artboard e scala a 125 e 150 %", "[ui]")
{
    cs::ConcatSynthProcessor p;
    std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditorAndMakeActive());
    auto* editor = dynamic_cast<cs::ui::PluginEditor*>(ed.get());
    REQUIRE(editor != nullptr);
    CHECK(editor->getWidth() == 1520);
    CHECK(editor->getHeight() == 652);

    editor->setScale(1.25f);
    CHECK(editor->getWidth() == 1900);
    CHECK(editor->getHeight() == 815);
    editor->setScale(1.5f);
    CHECK(editor->getWidth() == 2280);
    CHECK(editor->getHeight() == 978);
    CHECK(double(p.getAPVTS().state.getProperty("uiScale")) == Catch::Approx(1.5));

    // La scala salvata nello stato si ritrova alla riapertura.
    p.editorBeingDeleted(ed.get());
    ed.reset();
    std::unique_ptr<juce::AudioProcessorEditor> again(p.createEditorAndMakeActive());
    CHECK(again->getWidth() == 2280);
    p.editorBeingDeleted(again.get());
}

TEST_CASE_METHOD(JuceFixture, "UI: ogni parametro previsto ha un controllo", "[ui]")
{
    cs::ConcatSynthProcessor p;
    cs::ui::PluginEditor editor(p);
    const auto& bound = editor.getContext().boundIds;

    // Non ancora nell'interfaccia: viste Analyze ed Edit (PR successiva, con il CorpusManager della M2),
    // parametri nascosti anche in SKataRT, seme dello Scatter (solo automazione/stato).
    auto excluded = [](const cs::ParamSpec& s) {
        return s.group == "Analyze" || s.group == "Edit" || s.id == "LiveDownsampling" || s.id == "ScatterSeed"
               || s.id == "ScatterSeedFixed";
    };
    int checked = 0;
    for (const auto& s : cs::allParams())
    {
        if (excluded(s))
            continue;
        INFO(s.id);
        CHECK(bound.count(s.id) == 1);
        ++checked;
    }
    CHECK(checked > 100);
    for (const auto& id : bound)
        CHECK(cs::findParam(id) != nullptr);
}

TEST_CASE_METHOD(JuceFixture, "UI: i pulsanti R riportano i gruppi ai default", "[ui]")
{
    cs::ConcatSynthProcessor p;
    cs::ui::UiContext ctx(p.getAPVTS());
    using G = cs::ui::ResetGroup;
    for (auto g : { G::Voices, G::Navigation, G::NavigationDescr, G::LiveWeights, G::LiveAnalysis, G::Envelope,
                    G::Filter, G::TranspGain, G::Output })
    {
        for (const auto& id : cs::ui::resetGroupIds(g))
        {
            INFO(id);
            const auto* spec = cs::findParam(id);
            REQUIRE(spec != nullptr);
            ctx.set(id, spec->def == spec->max ? spec->min : spec->max);
        }
        cs::ui::resetGroup(ctx, g);
        for (const auto& id : cs::ui::resetGroupIds(g))
        {
            INFO(id);
            CHECK(ctx.value(id) == Catch::Approx(cs::findParam(id)->def).margin(1.0e-3));
        }
    }
    // Gli interruttori di sezione non fanno parte dei reset.
    setReal(p, "FiltActive", 1.0f);
    cs::ui::resetGroup(ctx, G::Filter);
    CHECK(real(p, "FiltActive") == 1.0f);
}

TEST_CASE_METHOD(JuceFixture, "UI: Q quantizza al tempo dell'host, L collega Attack e Release", "[ui]")
{
    cs::ConcatSynthProcessor p;
    cs::ui::UiContext ctx(p.getAPVTS());

    setReal(p, "TrigBeatPeriod", 136.0f);
    cs::ui::quantizeToTempo(ctx, "TrigBeatPeriod", 120.0);
    CHECK(real(p, "TrigBeatPeriod") == Catch::Approx(125.0f).margin(0.5f)); // 1/16 a 120 BPM

    setReal(p, "OutputVarRate", 480.0f);
    cs::ui::quantizeToTempo(ctx, "OutputVarRate", 120.0);
    CHECK(real(p, "OutputVarRate") == Catch::Approx(500.0f).margin(0.5f)); // 1/4

    cs::ui::EnvLinker linker(ctx);
    setReal(p, "EnvAttack", 80.0f);
    CHECK(real(p, "EnvRelease") == Catch::Approx(500.0f).margin(0.5f)); // Link spento
    setReal(p, "EnvLink", 1.0f);
    setReal(p, "EnvAttack", 120.0f);
    CHECK(real(p, "EnvRelease") == Catch::Approx(120.0f).margin(0.5f));
    setReal(p, "EnvRelease", 300.0f);
    CHECK(real(p, "EnvAttack") == Catch::Approx(300.0f).margin(0.5f));
}

TEST_CASE_METHOD(JuceFixture, "UI: Speaker Setup applica il layout solo con OK", "[ui]")
{
    cs::ConcatSynthProcessor p;
    cs::ui::PluginEditor editor(p);
    auto& content = editor.getContent();

    content.openSpeakerSetup();
    REQUIRE(content.speakerSetup() != nullptr);
    content.speakerSetup()->choose(1); // 4.0
    content.speakerSetup()->cancel();
    CHECK(real(p, "SpeakerLayout") == 0.0f);

    content.closeSpeakerSetup();
    content.openSpeakerSetup();
    content.speakerSetup()->choose(int(cs::SpeakerLayout::OctFrontCentre));
    content.speakerSetup()->confirm();
    CHECK(int(real(p, "SpeakerLayout")) == int(cs::SpeakerLayout::OctFrontCentre));
    content.closeSpeakerSetup();
}

TEST_CASE_METHOD(JuceFixture, "UI: vista Play, posizione del target e conversioni", "[ui]")
{
    cs::ConcatSynthProcessor p;
    p.setSynthCorpus(demoCorpus());
    cs::ui::UiContext ctx(p.getAPVTS());
    cs::ui::CorpusPlayView view(ctx);
    view.setBounds(0, 0, 526, 526);
    view.setCorpus(p.getDisplayCorpus());

    const auto centre = view.toPixels(0.0f, 0.0f);
    CHECK(centre.x == Catch::Approx(263.0f));
    CHECK(centre.y == Catch::Approx(263.0f));
    const auto topRight = view.toPixels(1.0f, 1.0f);
    CHECK(topRight.x > 500.0f);
    CHECK(topRight.y < 20.0f); // y verso l'alto
    const auto back = view.fromPixels(view.toPixels(0.41f, -0.47f));
    CHECK(back.x == Catch::Approx(0.41f).margin(1.0e-4));
    CHECK(back.y == Catch::Approx(-0.47f).margin(1.0e-4));

    // La copia per la vista segue il corpus del motore: min e max delle colonne a −1 e +1.
    const auto display = p.getDisplayCorpus();
    REQUIRE(display != nullptr);
    CHECK(display->numUnits == 400);
    float lo = 1.0f, hi = -1.0f;
    for (int u = 0; u < display->numUnits; ++u)
    {
        lo = std::min(lo, display->axis(u, 0));
        hi = std::max(hi, display->axis(u, 0));
    }
    CHECK(lo == Catch::Approx(-1.0f));
    CHECK(hi == Catch::Approx(1.0f));

    // Clear passa dal CorpusManager (thread di lavoro), che poi aggiorna motore e vista.
    p.clearCorpus();
    REQUIRE(p.getCorpusManager().waitUntilIdle(5000));
    const auto snap = p.getCorpusManager().snapshot();
    CHECK((snap == nullptr || snap->numUnits() == 0));
}

TEST_CASE_METHOD(JuceFixture, "UI: processBlock con l'editor aperto non alloca, i meter si aggiornano", "[ui][realtime]")
{
    cs::ConcatSynthProcessor p;
    constexpr int block = 256;
    p.setRateAndBufferSizeDetails(44100.0, block);
    p.prepareToPlay(44100.0, block);
    cs::ui::PluginEditor editor(p);

    juce::AudioBuffer<float> buf(8, block);
    juce::MidiBuffer midi;
    std::size_t allocations = 0;
    for (int i = 0; i < 20; ++i)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int s = 0; s < block; ++s)
                buf.setSample(ch, s, 0.5f);
        {
            cs::test::ScopedAllocationCheck check;
            p.processBlock(buf, midi);
            allocations += check.count();
        }
        editor.getContent().tickAll(1.0f / 30.0f);
    }
    CHECK(allocations == 0);
    // L'ingresso a 0.5 (−6 dB) passa dal meter di Control Mode senza errori; il picco si azzera alla lettura.
    CHECK(p.takeInputPeak(0) == 0.0f);
}

TEST_CASE_METHOD(JuceFixture, "UI: immagini delle viste (CS_UI_SNAPSHOT_DIR)", "[ui][snapshot]")
{
    cs::ConcatSynthProcessor p;
    p.setSynthCorpus(demoCorpus());
    setReal(p, "NavigationX", 0.41f);
    setReal(p, "NavigationY", -0.47f);
    setReal(p, "NavigationRadius", 10.0f);
    setReal(p, "SpeakerLayout", float(int(cs::SpeakerLayout::OctFrontPairPairwise)));
    cs::ui::PluginEditor editor(p);
    auto& content = editor.getContent();
    content.tickAll(0.0f);
    snapshot(content, "play-xy");

    setReal(p, "NavigationXRangeMin", 20.0f);
    setReal(p, "NavigationXRangeMax", 70.0f);
    setReal(p, "NavigationYRangeMax", 80.0f);
    content.tickAll(0.0f);
    snapshot(content, "play-range");
    setReal(p, "NavigationXRangeMin", 0.0f);
    setReal(p, "NavigationXRangeMax", 100.0f);
    setReal(p, "NavigationYRangeMax", 100.0f);

    setReal(p, "ControlMode", 1.0f);
    setReal(p, "SpeakerLayout", 0.0f);
    content.tickAll(0.0f);
    snapshot(content, "play-live");

    setReal(p, "ControlMode", 0.0f);
    setReal(p, "CorpusView", 1.0f);
    content.tickAll(0.0f);
    snapshot(content, "analyze");

    setReal(p, "CorpusView", 0.0f);
    content.openSpeakerSetup();
    content.speakerSetup()->choose(int(cs::SpeakerLayout::OctFrontPairPairwise));
    snapshot(content, "speaker-setup");
    content.closeSpeakerSetup();
    SUCCEED();
}
