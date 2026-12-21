// Test del corpus (M2): importazione Add/Replace, analisi per voce, Abort, JSON per voce,
// conversione per il motore dei grani, CorpusManager e stato del plugin.

#include "CorpusManager.h"
#include "PluginProcessor.h"
#include "cs/corpus/Corpus.h"
#include "cs/corpus/Json.h"
#include "cs/corpus/ToGrainCorpus.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

using Catch::Approx;
using namespace cs;

namespace
{
constexpr double kSr = 44100.0;

std::shared_ptr<const CorpusFile> makeFile(const std::string& name, double freq, double seconds, int channels = 1)
{
    auto f = std::make_shared<CorpusFile>();
    f->name = name;
    f->path = "/tmp/" + name + ".wav";
    f->originalSampleRate = kSr;
    std::vector<float> x(size_t(seconds * kSr));
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = float(0.5 * std::sin(2.0 * std::numbers::pi * freq * double(i) / kSr));
    for (int c = 0; c < channels; ++c)
        f->channels.push_back(x);
    return f;
}

analysis::SegmentationSettings chop(double ms)
{
    analysis::SegmentationSettings s;
    s.mode = analysis::SegmentationMode::Chop;
    s.chop.sizeMs = ms;
    return s;
}

juce::File writeWav(const juce::File& dir, const juce::String& name, double freq, double seconds, double sr)
{
    auto file = dir.getChildFile(name + ".wav");
    file.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(file);
    auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions()
                                                  .withSampleRate(sr)
                                                  .withNumChannels(1)
                                                  .withBitsPerSample(24));
    REQUIRE(writer != nullptr);
    juce::AudioBuffer<float> b(1, int(seconds * sr));
    for (int i = 0; i < b.getNumSamples(); ++i)
        b.setSample(0, i, float(0.5 * std::sin(2.0 * std::numbers::pi * freq * i / sr)));
    writer->writeFromAudioSampleBuffer(b, 0, b.getNumSamples());
    return file;
}

struct JuceFixture
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::TemporaryFile tmpDir;
    juce::File dir;
    JuceFixture()
    {
        dir = tmpDir.getFile();
        dir.createDirectory();
    }
    ~JuceFixture() { dir.deleteRecursively(); }
};
} // namespace

TEST_CASE("JSON: dump e parse", "[corpus][json]")
{
    auto o = json::Value::object();
    o.set("a", 1);
    o.set("b", "x\"y\n\u00e8");
    auto arr = json::Value::array();
    arr.push(1.5);
    arr.push(true);
    arr.push(nullptr);
    o.set("c", arr);
    o.set("a", 2); // sostituisce mantenendo l'ordine

    for (int indent : { 0, 1 })
    {
        const auto text = o.dump(indent);
        std::string err;
        const auto p = json::parse(text, &err);
        REQUIRE(p.has_value());
        CHECK(p->asObject().front().first == "a");
        CHECK(p->find("a")->asNumber() == 2.0);
        CHECK(p->find("b")->asString() == "x\"y\n\u00e8");
        CHECK(p->find("c")->asArray()[0].asNumber() == 1.5);
        CHECK(p->find("c")->asArray()[2].isNull());
    }
    CHECK(json::parse("{\"a\": 1,}").has_value() == false);
    CHECK(json::parse("[1, 2] x").has_value() == false);
    CHECK(json::parse("\"\\u00e8\"")->asString() == "\u00e8");
}

TEST_CASE("Corpus: importazione Add/Replace e Clear", "[corpus]")
{
    Corpus c(kSr);
    c.importFiles(0, { makeFile("a", 220, 1.0) }, ImportMode::Add);
    c.importFiles(0, { makeFile("b", 440, 1.0) }, ImportMode::Add);
    CHECK(c.voice(0).files.size() == 2);
    CHECK(c.voice(0).name() == "a");
    c.importFiles(0, { makeFile("c", 880, 1.0) }, ImportMode::Replace);
    REQUIRE(c.voice(0).files.size() == 1);
    CHECK(c.voice(0).name() == "c");

    c.importFiles(5, { makeFile("d", 880, 1.0) }, ImportMode::Add);
    CHECK(c.numFiles() == 2);
    c.clearVoice(0);
    CHECK(c.numFiles() == 1);
    c.clear();
    CHECK(c.numFiles() == 0);
}

TEST_CASE("Corpus: analisi di una voce e posizioni in campioni", "[corpus]")
{
    Corpus c(kSr);
    c.importFiles(2, { makeFile("a", 220, 1.0), makeFile("b", 440, 0.6, 2) }, ImportMode::Add);
    REQUIRE(c.analyzeVoice(2, chop(250.0)));
    const auto& v = c.voice(2);
    REQUIRE(v.units.size() == 4 + 3);
    CHECK(v.units[4].fileIndex == 1);
    CHECK(v.units[4].unitIndex == 0);
    CHECK(v.units[1].beginSample == (long long)std::llround(0.25 * kSr));
    CHECK(v.units[6].endSample == c.voice(2).files[1]->numSamples());
    CHECK(v.units[0].descr[analysis::kUnitPitch] == Approx(220.0).epsilon(0.01));
    CHECK(v.units[5].descr[analysis::kUnitPitch] == Approx(440.0).epsilon(0.01));
    CHECK(v.units[5].descr[analysis::kUnitVoice] == 2.0f);
    CHECK(c.numUnits() == 7);
}

TEST_CASE("Corpus: Abort lascia la voce com'era", "[corpus]")
{
    Corpus c(kSr);
    c.importFiles(0, { makeFile("a", 220, 1.0) }, ImportMode::Add);
    REQUIRE(c.analyzeVoice(0, chop(250.0)));
    AnalysisProgress p;
    p.abort = true;
    CHECK_FALSE(c.analyzeVoice(0, chop(100.0), {}, &p));
    CHECK(c.voice(0).units.size() == 4);
}

TEST_CASE("Corpus: JSON della voce, andata e ritorno con i valori di Edit", "[corpus][json]")
{
    Corpus c(kSr);
    auto a = makeFile("a", 220, 1.0);
    auto b = makeFile("b", 440, 0.5);
    c.importFiles(1, { a, b }, ImportMode::Add);
    analysis::SegmentationSettings seg;
    seg.mode = analysis::SegmentationMode::Onset;
    seg.onset.maxDurationMs = 300.0;
    analysis::AnalysisSettings as;
    as.winSize = 1024;
    as.hopSize = 64;
    as.yinDownsampling = 2;
    as.highBandLowHz = 6000.0;
    REQUIRE(c.analyzeVoice(1, seg, as));
    // Modifiche della vista Edit
    auto& u = const_cast<CorpusUnit&>(c.voice(1).units[1]);
    u.active = false;
    u.gainDb = -6.0f;
    u.transpSt = 3.5f;

    const auto text = c.voiceToJson(1).dump();
    const auto j = json::parse(text);
    REQUIRE(j.has_value());
    // Struttura compatibile con il dict di SKataRT: buffer "1", "2"; segmenti "0", "1"...
    REQUIRE(j->find("1") != nullptr);
    CHECK(j->find("1")->find("filename")->asString() == "a");
    const auto& seg1 = j->find("1")->find("1")->asArray();
    REQUIRE(seg1.size() == 12);
    CHECK(seg1[0].asNumber() == 0.0);
    CHECK(seg1[1].asNumber() == -6.0);
    CHECK(seg1[2].asNumber() == 3.5);
    CHECK(Corpus::filePathsInJson(*j) == std::vector<std::string> { a->path, b->path });

    Corpus d(kSr);
    d.importFiles(4, { a, b }, ImportMode::Add);
    std::string err;
    REQUIRE(d.voiceFromJson(4, *j, &err));
    const auto& src = c.voice(1).units;
    const auto& dst = d.voice(4).units;
    REQUIRE(dst.size() == src.size());
    CHECK(d.voice(4).segmentation.mode == analysis::SegmentationMode::Onset);
    CHECK(d.voice(4).segmentation.onset.maxDurationMs == 300.0);
    CHECK(d.voice(4).analysis.winSize == 1024);
    CHECK(d.voice(4).analysis.hopSize == 64);
    CHECK(d.voice(4).analysis.yinDownsampling == 2);
    CHECK(d.voice(4).analysis.highBandLowHz == 6000.0);
    for (size_t i = 0; i < src.size(); ++i)
    {
        INFO(i);
        CHECK(dst[i].startMs == Approx(src[i].startMs));
        CHECK(dst[i].endSample == src[i].endSample);
        CHECK(dst[i].active == src[i].active);
        CHECK(dst[i].gainDb == src[i].gainDb);
        CHECK(dst[i].transpSt == src[i].transpSt);
        CHECK(dst[i].descr[analysis::kUnitPitch] == Approx(src[i].descr[analysis::kUnitPitch]));
        CHECK(dst[i].descr[analysis::kUnitVoice] == 4.0f);
    }

    // Numero di file diverso: errore
    Corpus e(kSr);
    e.importFiles(0, { a }, ImportMode::Add);
    CHECK_FALSE(e.voiceFromJson(0, *j, &err));
}

TEST_CASE("Corpus: dict di SKataRT senza blocco esteso, descrittori ricalcolati", "[corpus][json]")
{
    const auto text = R"({
        "1": { "filepath": "/x/a.wav", "filename": "a",
               "0": [1, 0, 0, 0, 300, 0, 0, 0, 0, 0, 0, 0],
               "1": [0, -3, 2, 300, 200, 0, 0, 0, 0, 0, 0, 0] }
    })";
    const auto j = json::parse(text);
    REQUIRE(j.has_value());
    Corpus c(kSr);
    c.importFiles(0, { makeFile("a", 440, 1.0) }, ImportMode::Add);
    REQUIRE(c.voiceFromJson(0, *j));
    const auto& u = c.voice(0).units;
    REQUIRE(u.size() == 2);
    CHECK(u[1].startMs == 300.0);
    CHECK(u[1].endMs == 500.0);
    CHECK_FALSE(u[1].active);
    CHECK(u[1].gainDb == -3.0f);
    CHECK(u[1].descr[analysis::kUnitPitch] == Approx(440.0).epsilon(0.01));
    CHECK(u[1].descr[analysis::kUnitDuration] == Approx(200.0));
}

TEST_CASE("Corpus -> GrainCorpus per il motore dei grani", "[corpus][synth]")
{
    Corpus c(kSr);
    c.importFiles(0, { makeFile("a", 220, 1.0) }, ImportMode::Add);
    c.importFiles(3, { makeFile("b", 440, 0.5) }, ImportMode::Add);
    REQUIRE(c.analyzeVoice(0, chop(250.0)));
    REQUIRE(c.analyzeVoice(3, chop(250.0)));
    const auto g = toGrainCorpus(c);
    REQUIRE(g.numUnits() == 6);
    CHECK(g.audio.size() == 2);
    CHECK(g.numDescr == analysis::kNumUnitCols);
    CHECK(g.units[4].voice == 3);
    CHECK(g.units[4].audioIndex == 1);
    CHECK(g.value(4, analysis::kUnitPitch) == Approx(440.0).epsilon(0.01));
    CHECK(g.value(1, analysis::kUnitStartTime) == Approx(250.0));
}

TEST_CASE_METHOD(JuceFixture, "CorpusManager: importa, ricampiona e analizza in background", "[corpus][plugin]")
{
    const auto a = writeWav(dir, "a", 220.0, 1.0, 48000.0);
    const auto b = writeWav(dir, "b", 440.0, 0.5, 48000.0);

    CorpusManager m;
    m.setWorkingSampleRate(kSr);
    int changes = 0;
    m.onCorpusChanged = [&changes](std::shared_ptr<const Corpus>) { ++changes; };
    m.importFolder(0, dir, ImportMode::Add);
    m.analyzeVoice(0, chop(250.0));
    REQUIRE(m.waitUntilIdle(30000));

    const auto c = m.snapshot();
    REQUIRE(c->voice(0).files.size() == 2);
    CHECK(c->voice(0).files[0]->numSamples() == (long long)kSr); // 1 s ricampionato a 44.1 kHz
    CHECK(c->voice(0).files[0]->originalSampleRate == 48000.0);
    REQUIRE(c->voice(0).units.size() == 6);
    CHECK(c->voice(0).units[0].descr[analysis::kUnitPitch] == Approx(220.0).epsilon(0.01));
    CHECK(changes >= 2);

    // Scrittura e lettura del JSON in un'altra voce
    const auto jf = dir.getChildFile("voice.json");
    REQUIRE(m.writeVoiceJson(0, jf));
    m.readVoiceJson(6, jf);
    REQUIRE(m.waitUntilIdle(30000));
    CHECK(m.snapshot()->voice(6).units.size() == 6);

    // Cambio della frequenza di lavoro: i file si ricaricano, i grani restano.
    m.setWorkingSampleRate(48000.0);
    REQUIRE(m.waitUntilIdle(30000));
    const auto c2 = m.snapshot();
    CHECK(c2->workingSampleRate() == 48000.0);
    CHECK(c2->voice(0).files[0]->numSamples() == 48000);
    REQUIRE(c2->voice(0).units.size() == 6);
    CHECK(c2->voice(0).units[1].beginSample == 12000);

    // File illeggibile: errore, corpus intatto
    m.importFiles(1, { dir.getChildFile("missing.wav") }, ImportMode::Add);
    REQUIRE(m.waitUntilIdle(30000));
    CHECK(m.getLastErrors().size() == 1);
    CHECK(m.snapshot()->voice(1).files.empty());

    m.clearAll();
    REQUIRE(m.waitUntilIdle(30000));
    CHECK(m.snapshot()->numFiles() == 0);
}

TEST_CASE_METHOD(JuceFixture, "CorpusManager: Abort interrompe l'analisi", "[corpus][plugin]")
{
    writeWav(dir, "long", 220.0, 20.0, kSr);
    CorpusManager m;
    m.setWorkingSampleRate(kSr);
    m.importFolder(0, dir, ImportMode::Add);
    REQUIRE(m.waitUntilIdle(30000));
    m.analyzeVoice(0, chop(250.0));
    juce::Thread::sleep(20);
    m.abort();
    REQUIRE(m.waitUntilIdle(30000));
    CHECK(m.snapshot()->voice(0).units.empty());
}

TEST_CASE_METHOD(JuceFixture, "Stato del plugin: il corpus si salva e si ricarica", "[corpus][plugin][state]")
{
    writeWav(dir, "a", 330.0, 1.0, kSr);
    juce::MemoryBlock state;
    {
        ConcatSynthProcessor p;
        p.prepareToPlay(kSr, 512);
        auto& m = p.getCorpusManager();
        m.importFolder(2, dir, ImportMode::Add);
        m.analyzeVoice(2, chop(100.0));
        REQUIRE(m.waitUntilIdle(30000));
        REQUIRE(m.snapshot()->voice(2).units.size() == 10);
        p.getStateInformation(state);
    }
    ConcatSynthProcessor q;
    q.prepareToPlay(kSr, 512);
    q.setStateInformation(state.getData(), int(state.getSize()));
    auto& m = q.getCorpusManager();
    REQUIRE(m.waitUntilIdle(30000));
    const auto c = m.snapshot();
    REQUIRE(c->voice(2).units.size() == 10);
    CHECK(c->voice(2).segmentation.chop.sizeMs == 100.0);
    CHECK(c->voice(2).units[3].descr[analysis::kUnitPitch] == Approx(330.0).epsilon(0.01));
}

TEST_CASE_METHOD(JuceFixture, "Plugin: il corpus analizzato arriva al motore dei grani", "[corpus][plugin][synth]")
{
    writeWav(dir, "g", 440.0, 1.0, kSr);
    ConcatSynthProcessor p;
    p.prepareToPlay(kSr, 512);
    auto& m = p.getCorpusManager();
    m.importFolder(0, dir, ImportMode::Add);
    m.analyzeVoice(0, chop(100.0));
    REQUIRE(m.waitUntilIdle(30000));

    auto* mode = p.getAPVTS().getParameter("TrigMode");
    mode->setValueNotifyingHost(mode->convertTo0to1(2.0f)); // Beat
    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer midi;
    float peak = 0.0f;
    for (int k = 0; k < 50; ++k)
    {
        buf.clear();
        p.processBlock(buf, midi);
        peak = juce::jmax(peak, buf.getMagnitude(0, 0, 512));
    }
    CHECK(p.getGrainEngine().numEvents() > 0);
    CHECK(peak > 0.01f);
}
