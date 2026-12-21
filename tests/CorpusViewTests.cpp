// Milestone 7 (parte 2): viste Analyze ed Edit collegate al CorpusManager, modifica di un grano
// (EditStore, Snap to zero) e ascolto della selezione (MonitorPlayer) nel thread audio.

#include "AllocationCounter.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "cs/synth/MonitorPlayer.h"
#include "ui/Sections.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdlib>
#include <numbers>

using namespace cs;

namespace
{
constexpr double kSr = 44100.0;

std::shared_ptr<const CorpusFile> sineFile(const std::string& name, double freq, double seconds)
{
    auto f = std::make_shared<CorpusFile>();
    f->name = name;
    f->path = "/tmp/" + name;
    f->originalSampleRate = kSr;
    std::vector<float> x(size_t(seconds * kSr));
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = float(0.5 * std::sin(2.0 * std::numbers::pi * freq * double(i) / kSr));
    f->channels.push_back(std::move(x));
    return f;
}

juce::File writeWav(const juce::File& dir, const juce::String& name, double freq, double seconds)
{
    auto file = dir.getChildFile(name + ".wav");
    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(file);
    auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions()
                                                  .withSampleRate(kSr)
                                                  .withNumChannels(1)
                                                  .withBitsPerSample(24));
    REQUIRE(writer != nullptr);
    juce::AudioBuffer<float> b(1, int(seconds * kSr));
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        // Sinusoide con un inviluppo a impulsi ogni 250 ms, così Chop e Onset hanno qualcosa da tagliare.
        const double t = double(i) / kSr;
        const double env = std::exp(-12.0 * std::fmod(t, 0.25));
        b.setSample(0, i, float(0.6 * env * std::sin(2.0 * std::numbers::pi * freq * t)));
    }
    writer->writeFromAudioSampleBuffer(b, 0, b.getNumSamples());
    return file;
}

void setReal(ConcatSynthProcessor& p, const char* id, float value)
{
    auto* param = p.getAPVTS().getParameter(id);
    REQUIRE(param != nullptr);
    param->setValueNotifyingHost(param->convertTo0to1(value));
}

float real(ConcatSynthProcessor& p, const char* id)
{
    return p.getAPVTS().getRawParameterValue(id)->load();
}

struct Fixture
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::TemporaryFile tmp;
    juce::File dir;
    Fixture()
    {
        dir = tmp.getFile();
        dir.createDirectory();
    }
    ~Fixture() { dir.deleteRecursively(); }
};

void snapshot(juce::Component& c, const juce::String& name)
{
    const char* d = std::getenv("CS_UI_SNAPSHOT_DIR");
    if (d == nullptr)
        return;
    const auto img = c.createComponentSnapshot(c.getLocalBounds(), true, 2.0f);
    juce::File f = juce::File(juce::String(d)).getChildFile(name + ".png");
    f.deleteFile();
    juce::FileOutputStream out(f);
    juce::PNGImageFormat png;
    REQUIRE(png.writeImageToStream(img, out));
}

ui::CorpusEditorSection& corpusEditor(ui::PluginEditor& editor)
{
    for (auto* s : editor.getContent().sections())
        if (auto* ce = dynamic_cast<ui::CorpusEditorSection*>(s))
            return *ce;
    FAIL("CorpusEditorSection mancante");
    throw;
}
} // namespace

TEST_CASE("Corpus: EditStore cambia guadagno, trasposizione, attivazione e confini", "[corpus][edit]")
{
    Corpus c(kSr);
    c.importFiles(0, { sineFile("a.wav", 440.0, 2.0) }, ImportMode::Add);
    analysis::SegmentationSettings seg;
    seg.mode = analysis::SegmentationMode::Chop;
    seg.chop.sizeMs = 250.0;
    REQUIRE(c.analyzeVoice(0, seg));
    REQUIRE(c.voice(0).units.size() == 8);
    const auto before = c.voice(0).units[2];

    UnitEdit e;
    e.active = false;
    e.startMs = before.startMs;
    e.endMs = before.endMs;
    e.gainDb = -6.0f;
    e.transpSt = 3.5f;
    REQUIRE(c.editUnit(0, 2, e));
    const auto& u = c.voice(0).units[2];
    CHECK_FALSE(u.active);
    CHECK(u.gainDb == -6.0f);
    CHECK(u.transpSt == 3.5f);
    CHECK(u.beginSample == before.beginSample);
    CHECK(u.descr == before.descr); // confini invariati: descrittori invariati

    // Nuovi confini: campioni, ms e Duration ricalcolati.
    e.startMs = 600.0;
    e.endMs = 700.0;
    REQUIRE(c.editUnit(0, 2, e));
    CHECK(u.beginSample == std::llround(0.6 * kSr));
    CHECK(u.endSample == std::llround(0.7 * kSr));
    CHECK(u.startMs == Catch::Approx(600.0).margin(0.05));
    CHECK(u.descr[analysis::kUnitDuration] == Catch::Approx(100.0).margin(1.0));

    // Fine prima dell'inizio: almeno un campione; indice inesistente: false.
    e.endMs = 100.0;
    REQUIRE(c.editUnit(0, 2, e));
    CHECK(u.endSample == u.beginSample + 1);
    CHECK_FALSE(c.editUnit(0, 99, e));
}

TEST_CASE("Corpus: Snap to zero porta i confini sul passaggio per lo zero", "[corpus][edit]")
{
    Corpus c(kSr);
    c.importFiles(0, { sineFile("a.wav", 100.0, 1.0) }, ImportMode::Add);
    analysis::SegmentationSettings seg;
    seg.mode = analysis::SegmentationMode::Chop;
    seg.chop.sizeMs = 500.0;
    REQUIRE(c.analyzeVoice(0, seg));

    // 100 Hz: zeri ogni 5 ms. 2.5 ms dopo uno zero la sinusoide è al massimo.
    UnitEdit e;
    e.startMs = 102.4;
    e.endMs = 302.6;
    REQUIRE(c.editUnit(0, 0, e, true));
    const auto& u = c.voice(0).units[0];
    const auto& x = c.voice(0).files[0]->channels[0];
    CHECK(std::abs(x[size_t(u.beginSample)]) < 0.01f);
    CHECK(std::abs(x[size_t(u.endSample)]) < 0.01f);
    CHECK(u.startMs == Catch::Approx(100.0).margin(0.05));
    CHECK(u.endMs == Catch::Approx(305.0).margin(0.05));
}

TEST_CASE("MonitorPlayer: suona la regione, si ferma o va in anello, non alloca", "[synth][monitor]")
{
    synth::GrainCorpus g;
    synth::GrainAudio a;
    a.sampleRate = kSr;
    a.channels.assign(1, std::vector<float>(44100));
    for (size_t i = 0; i < a.channels[0].size(); ++i)
        a.channels[0][i] = 0.25f;
    g.audio.push_back(a);

    synth::MonitorPlayer m;
    synth::MonitorPlayer::Request r;
    r.audioIndex = 0;
    r.begin = 1000;
    r.end = 1000 + 4410; // 100 ms
    m.play(r);
    CHECK(m.isPlaying());

    std::vector<float> l(512), rr(512);
    double sum = 0.0;
    int blocks = 0;
    {
        test::ScopedAllocationCheck check;
        while (m.isPlaying() && blocks < 100)
        {
            std::fill(l.begin(), l.end(), 0.0f);
            std::fill(rr.begin(), rr.end(), 0.0f);
            m.process(&g, kSr, l.data(), rr.data(), 512);
            for (float v : l)
                sum += v;
            ++blocks;
        }
        CHECK(check.count() == 0);
    }
    // 4410 campioni a 0.25 meno le due rampe di 2 ms.
    CHECK(blocks == 9);
    CHECK(sum == Catch::Approx(0.25 * (4410 - 88)).margin(10.0));
    CHECK(l[100] > 0.2f);
    CHECK(l[400] == 0.0f); // la regione finisce al campione 314 del nono blocco

    // Anello: continua oltre la durata; stop con rampa d'uscita.
    m.setLoop(true);
    m.setMonitorGainDb(-6.0f);
    m.play(r);
    for (int i = 0; i < 40; ++i)
        m.process(&g, kSr, l.data(), rr.data(), 512);
    CHECK(m.isPlaying());
    m.stop();
    m.process(&g, kSr, l.data(), rr.data(), 512);
    CHECK_FALSE(m.isPlaying());

    // Indice di file non valido (corpus cambiato nel frattempo): nessun suono.
    r.audioIndex = 3;
    m.play(r);
    std::fill(l.begin(), l.end(), 0.0f);
    m.process(&g, kSr, l.data(), nullptr, 512);
    CHECK_FALSE(m.isPlaying());
    CHECK(l[0] == 0.0f);
}

TEST_CASE_METHOD(Fixture, "UI: vista Analyze importa, segmenta e analizza; vista Edit modifica i grani", "[ui][corpusview]")
{
    ConcatSynthProcessor p;
    p.setRateAndBufferSizeDetails(kSr, 256);
    p.prepareToPlay(kSr, 256);
    ui::PluginEditor editor(p);
    auto& content = editor.getContent();
    auto& ce = corpusEditor(editor);
    auto& mgr = p.getCorpusManager();

    setReal(p, "CorpusVoiceSelection", 1.0f); // voce 2
    setReal(p, "CorpusView", 1.0f);
    setReal(p, "AnalyzeSelection", 1.0f);     // Chop
    setReal(p, "ChopSegmentDuration", 250.0f);
    content.tickAll(0.0f);
    CHECK(ce.analyzeView().isVisible());
    CHECK(ce.analyzeView().statusText() == "No sound files");

    ce.analyzeView().importFiles({ writeWav(dir, "pulses", 330.0, 2.0) });
    REQUIRE(mgr.waitUntilIdle(20000));
    content.tickAll(0.0f);
    CHECK(ce.analyzeView().statusText() == "8 segments in 1 file");
    CHECK(mgr.snapshot()->voice(1).units.size() == 8);
    CHECK(mgr.snapshot()->voice(0).units.empty());

    // ChopQuantize imposta la durata del segmento alla nota al tempo dell'host (120 BPM: 1/8 = 250 ms, 1/4 = 500 ms).
    setReal(p, "ChopQuantize", 5.0f);
    CHECK(real(p, "ChopSegmentDuration") == Catch::Approx(500.0f).margin(0.5f));
    ce.analyzeView().analyzeAll();
    REQUIRE(mgr.waitUntilIdle(20000));
    content.tickAll(0.0f);
    CHECK(ce.analyzeView().statusText() == "4 segments in 1 file");
    CHECK(ce.analyzeView().isInterestedInFileDrag({ dir.getChildFile("x.wav").getFullPathName() }));
    CHECK_FALSE(ce.analyzeView().isInterestedInFileDrag({ dir.getChildFile("x.txt").getFullPathName() }));

    // Edit: tabella dei grani della voce, selezione → parametri Edit, Store → corpus.
    setReal(p, "CorpusView", 2.0f);
    setReal(p, "EditAutoPlay", 0.0f);
    content.tickAll(0.0f);
    auto& ev = ce.editView();
    CHECK(ev.isVisible());
    CHECK(ev.table().getListBoxModel()->getNumRows() == 4);
    ev.selectUnit(1);
    CHECK(real(p, "EditBeg") == Catch::Approx(500.0f).margin(0.1f));
    CHECK(real(p, "EditEnd") == Catch::Approx(1000.0f).margin(0.1f));
    CHECK(real(p, "EditActive") == 1.0f);

    setReal(p, "EditGain", -12.0f);
    setReal(p, "EditTransp", 2.0f);
    setReal(p, "EditActive", 0.0f);
    setReal(p, "EditEnd", 900.0f);
    ev.store();
    REQUIRE(mgr.waitUntilIdle(20000));
    content.tickAll(0.0f);
    const auto& u = mgr.snapshot()->voice(1).units[1];
    CHECK(u.gainDb == Catch::Approx(-12.0f));
    CHECK(u.transpSt == Catch::Approx(2.0f));
    CHECK_FALSE(u.active);
    CHECK(u.endMs == Catch::Approx(900.0).margin(0.1));
    CHECK(ev.selectedUnit() == 1); // la selezione resta dopo il nuovo corpus
    // Il motore riceve il corpus modificato (indice globale: voce 1 vuota, quindi 1).
    REQUIRE(p.getDisplayCorpus() != nullptr);
    CHECK(p.getDisplayCorpus()->numUnits == 4);
    CHECK_FALSE(p.getDisplayCorpus()->active[1]);

    // Play: l'ascolto va sulle uscite 1-2 e il pulsante si spegne a fine grano.
    setReal(p, "EditPlay", 1.0f);
    CHECK(p.getMonitor().isPlaying());
    juce::AudioBuffer<float> buf(2, 256);
    juce::MidiBuffer midi;
    float peak = 0.0f;
    for (int i = 0; i < 100 && p.getMonitor().isPlaying(); ++i)
    {
        buf.clear();
        p.processBlock(buf, midi);
        peak = std::max(peak, buf.getMagnitude(0, 0, 256));
    }
    CHECK(peak > 0.01f);
    CHECK_FALSE(p.getMonitor().isPlaying());
    content.tickAll(0.0f);
    CHECK(real(p, "EditPlay") == 0.0f);

    snapshot(content, "edit");
    setReal(p, "CorpusView", 1.0f);
    setReal(p, "AnalyzeSelection", 3.0f);
    content.tickAll(0.0f);
    CHECK(ce.analyzeView().currentMode() == 3);
    snapshot(content, "analyze-onset");
    setReal(p, "AnalyzeSelection", 1.0f);
    content.tickAll(0.0f);
    snapshot(content, "analyze-chop");

    // Clear della voce.
    mgr.clearVoice(1);
    REQUIRE(mgr.waitUntilIdle(20000));
    content.tickAll(0.0f);
    CHECK(ce.analyzeView().statusText() == "No sound files");
}
