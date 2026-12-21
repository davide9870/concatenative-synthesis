// Milestone 4: motore dei grani (trigger §2.6, inviluppo §2.7, effetti §2.8, real-time).

#include "AllocationCounter.h"
#include "cs/synth/GrainEngine.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <set>

using namespace cs::synth;
using Catch::Approx;

namespace
{
constexpr double kSr = 48000.0;
constexpr int kBlock = 480; // 10 ms

// Un file di DC = 1 (l'uscita è l'inviluppo) diviso in n grani da 250 ms;
// descrittori: Pitch = 100·i, le altre colonne costanti (colonne di cs::descriptorNames()).
std::unique_ptr<PreparedCorpus> makeCorpus(int n, int voice = 0, float value = 1.0f)
{
    GrainCorpus c;
    GrainAudio a;
    a.sampleRate = kSr;
    a.channels.assign(1, std::vector<float>(size_t(n * 12000 + 48000), value));
    c.audio.push_back(std::move(a));
    c.numDescr = int(cs::descriptorNames().size());
    for (int i = 0; i < n; ++i)
    {
        GrainUnit u;
        u.voice = voice;
        u.beginSample = i * 12000;
        u.endSample = u.beginSample + 12000;
        c.units.push_back(u);
        for (int d = 0; d < c.numDescr; ++d)
            c.descr.push_back(d == 0 ? 100.0f * float(i) : 0.0f);
    }
    return PreparedCorpus::make(std::move(c));
}

// Posizione X che punta al grano i in un corpus di n grani (Pitch = 100·i, min 0, max 100·(n−1)).
float xFor(int i, int n) { return -1.0f + 2.0f * float(i) / float(n - 1); }

struct Rig
{
    GrainEngine engine;
    std::unique_ptr<PreparedCorpus> corpus;
    SynthParams p;
    HostTime host;
    std::vector<float> left, right;

    explicit Rig(int n = 9)
    {
        engine.prepare(kSr, kBlock);
        engine.setSeed(1234);
        corpus = makeCorpus(n);
        p.descrX = 0; // Pitch
        p.descrY = 2; // Loudness
        p.y = 0.0f;
        p.x = xFor(0, n);
        left.assign(kBlock, 0.0f);
        right.assign(kBlock, 0.0f);
    }
    void run(int blocks)
    {
        for (int b = 0; b < blocks; ++b)
        {
            engine.process(corpus.get(), p, host, kBlock);
            std::fill(left.begin(), left.end(), 0.0f);
            std::fill(right.begin(), right.end(), 0.0f);
            engine.mixToStereo(left.data(), right.data(), kBlock);
        }
    }
    std::vector<TriggerEvent> events() const
    {
        std::vector<TriggerEvent> e;
        for (std::int64_t i = 0; i < engine.numEvents(); ++i)
            e.push_back(engine.event(i));
        return e;
    }
};
} // namespace

TEST_CASE("Envelope: rampe e regola attack + release > durata (§2.7, §8.8)", "[synth][env]")
{
    Envelope e;
    // Default di SKataRT: 250 ms, attack 50, release 500 → 22.7 ms e 227.3 ms, nessun sostegno.
    e.set(EnvShape::Trapezoid, 250.0, 50.0, 500.0, 1.0, 1.0);
    CHECK(e.attack == Approx(250.0 * 50.0 / 550.0));
    CHECK(e.release == Approx(250.0 * 500.0 / 550.0));
    CHECK(e.attack + e.release == Approx(250.0));
    CHECK(e.at(0.0) == Approx(0.0));
    CHECK(e.at(e.attack) == Approx(1.0).margin(1e-9));
    CHECK(e.at(e.attack / 2) == Approx(0.5));
    CHECK(e.at(250.0) == 0.0);

    // Con sostegno
    e.set(EnvShape::Sine, 100.0, 10.0, 20.0, 0.0, 0.0);
    CHECK(e.at(5.0) == Approx(0.5));  // sin²(π/4)
    CHECK(e.at(50.0) == Approx(1.0));
    CHECK(e.at(90.0) == Approx(0.5)); // metà rilascio

    e.set(EnvShape::Cosine, 100.0, 10.0, 20.0, 0.0, 0.0);
    CHECK(e.at(5.0) == Approx(std::sin(3.14159265 / 4)));

    // Esponenziale: curva 0 = lineare, 1 = veloce (sopra la retta), −1 = lenta (sotto)
    CHECK(envelopeRamp(EnvShape::Exponential, 0.3, 0.0) == Approx(0.3));
    CHECK(envelopeRamp(EnvShape::Exponential, 0.3, 1.0) > 0.3);
    CHECK(envelopeRamp(EnvShape::Exponential, 0.3, -1.0) < 0.3);
    CHECK(envelopeRamp(EnvShape::Exponential, 1.0, 1.0) == Approx(1.0));
    // Rilascio veloce: a metà rilascio il guadagno è già sotto 0.5
    e.set(EnvShape::Exponential, 100.0, 10.0, 20.0, 1.0, 1.0);
    CHECK(e.at(90.0) < 0.5);
}

TEST_CASE("Biquad: sei tipi di filtro", "[synth][filter]")
{
    const double fs = 48000.0;
    auto mag = [&](FilterType t, double f, double q, double g, double at) {
        return 20.0 * std::log10(BiquadCoeffs::make(t, f, q, g, fs).magnitudeAt(at, fs));
    };
    CHECK(mag(FilterType::Highcut, 1000, 0.7071, 0, 1000) == Approx(-3.01).margin(0.05));
    CHECK(mag(FilterType::Highcut, 1000, 0.7071, 0, 100) == Approx(0.0).margin(0.05));
    CHECK(mag(FilterType::Lowcut, 1000, 0.7071, 0, 1000) == Approx(-3.01).margin(0.05));
    CHECK(mag(FilterType::Lowcut, 1000, 0.7071, 0, 10000) == Approx(0.0).margin(0.1));
    CHECK(mag(FilterType::Bell, 1000, 1, 12, 1000) == Approx(12.0).margin(0.01));
    CHECK(mag(FilterType::Bell, 1000, 1, -12, 1000) == Approx(-12.0).margin(0.01));
    CHECK(mag(FilterType::Notch, 1000, 1, 0, 1000) < -60.0);
    CHECK(mag(FilterType::Lowshelf, 1000, 0.7071, 12, 20) == Approx(12.0).margin(0.1));
    CHECK(mag(FilterType::Highshelf, 1000, 0.7071, 12, 20000) == Approx(12.0).margin(0.2));
}

TEST_CASE("SynthParamReader: valori ritmici", "[synth][params]")
{
    CHECK(SynthParamReader::noteValueBeats("16n") == Approx(0.25));
    CHECK(SynthParamReader::noteValueBeats("8nt") == Approx(1.0 / 3.0));
    CHECK(SynthParamReader::noteValueBeats("4nd") == Approx(1.5));
    CHECK(SynthParamReader::noteValueBeats("1/8") == Approx(0.5));
    CHECK(SynthParamReader::noteValueBeats("Off") == 0.0);

    SynthParamReader r;
    std::vector<float> v(r.ids().size(), 0.0f);
    for (size_t i = 0; i < v.size(); ++i)
        if (const auto* spec = cs::findParam(r.ids()[i]))
            v[i] = spec->def;
        else
            FAIL("ID sconosciuto: " << r.ids()[i]);
    SynthParams p;
    r.read(v.data(), p);
    CHECK(p.trigMode == TrigMode::Fence);
    CHECK(p.syncPeriodBeats == Approx(0.25));
    CHECK(p.durationMs == Approx(250.0f));
    CHECK(p.shape == EnvShape::Trapezoid);
    CHECK(p.filterType == FilterType::Bell);
    CHECK(p.navQuantizeBeats == 0.0);
    CHECK(p.voiceActive[0]);
}

TEST_CASE("Trigger Fence: suona solo quando cambia il grano più vicino", "[synth][trigger]")
{
    Rig r;
    r.p.trigMode = TrigMode::Fence;
    r.run(5);
    CHECK(r.engine.numEvents() == 0); // nessun movimento

    r.p.x = xFor(3, 9);
    r.run(1);
    REQUIRE(r.engine.numEvents() == 1);
    CHECK(r.engine.event(0).unit == 3);
    CHECK_FALSE(r.engine.event(0).muted);

    r.p.x += 0.01f; // stesso grano più vicino
    r.run(1);
    CHECK(r.engine.numEvents() == 1);

    r.p.x = xFor(5, 9);
    r.run(1);
    REQUIRE(r.engine.numEvents() == 2);
    CHECK(r.engine.event(1).unit == 5);
}

TEST_CASE("Trigger Bow: suona a ogni nuovo dato, anche lo stesso grano", "[synth][trigger]")
{
    Rig r;
    r.p.trigMode = TrigMode::Bow;
    r.run(1);
    for (int i = 0; i < 4; ++i)
    {
        r.p.x = xFor(2, 9) + 0.001f * float(i);
        r.run(1);
    }
    REQUIRE(r.engine.numEvents() == 4);
    for (const auto& e : r.events())
        CHECK(e.unit == 2);
}

TEST_CASE("Trigger Beat: periodo regolare senza movimento", "[synth][trigger]")
{
    Rig r;
    r.p.trigMode = TrigMode::Beat;
    r.p.periodMs = 125.0f;
    r.run(100); // 1 s
    const auto ev = r.events();
    REQUIRE(ev.size() == 8);
    for (size_t i = 0; i < ev.size(); ++i)
    {
        CHECK(ev[i].time == std::int64_t(i) * 6000);
        CHECK(ev[i].unit == 0);
    }
}

TEST_CASE("Trigger Beat Sync: tick sulla griglia dell'host", "[synth][trigger]")
{
    Rig r;
    r.p.trigMode = TrigMode::Beat;
    r.p.periodSync = true;
    r.p.syncPeriodBeats = 0.5; // 8n
    r.host.bpm = 120.0;        // 250 ms
    r.run(100);
    const auto ev = r.events();
    REQUIRE(ev.size() == 4);
    CHECK(ev[1].time - ev[0].time == 12000);
}

TEST_CASE("Trigger BeatMove e LoopMove: niente ripetizioni, suonano solo dopo un movimento", "[synth][trigger]")
{
    for (auto mode : { TrigMode::BeatMove, TrigMode::LoopMove })
    {
        Rig r;
        r.p.trigMode = mode;
        r.run(50);
        // primo tick: un grano, ma muto (nessun input ancora); poi niente ripetizioni dello stesso grano
        auto ev = r.events();
        REQUIRE(ev.size() == 1);
        CHECK(ev[0].muted);

        r.p.x = xFor(4, 9);
        r.run(50);
        ev = r.events();
        REQUIRE(ev.size() == 2);
        CHECK(ev[1].unit == 4);
        CHECK_FALSE(ev[1].muted);
    }
}

TEST_CASE("Trigger Loop: ripete il grano a ogni durata", "[synth][trigger]")
{
    Rig r;
    r.p.trigMode = TrigMode::Loop;
    r.p.durationMs = 100.0f;
    r.run(100);
    const auto ev = r.events();
    REQUIRE(ev.size() == 10);
    CHECK(ev[3].time - ev[2].time == 4800);
}

TEST_CASE("Chance: estrazione per trigger, il ritmo non cambia", "[synth][trigger]")
{
    auto countMuted = [](float chance) {
        Rig r;
        r.p.trigMode = TrigMode::Beat;
        r.p.periodMs = 10.0f;
        r.p.chancePercent = chance;
        r.run(1000); // 10 s, 1000 trigger
        int muted = 0;
        for (const auto& e : r.events())
            muted += e.muted ? 1 : 0;
        return std::pair<int, int>(int(r.engine.numEvents()), muted);
    };
    auto [n0, m0] = countMuted(0.0f);
    CHECK(n0 == 1000);
    CHECK(m0 == 1000);
    auto [n100, m100] = countMuted(100.0f);
    CHECK(n100 == 1000);
    CHECK(m100 <= 2); // random 10001 >= 10000: 1 su 10001, come in SKataRT
    auto [n50, m50] = countMuted(50.0f);
    CHECK(n50 == 1000);
    CHECK(m50 > 430);
    CHECK(m50 < 570);
}

TEST_CASE("NavigationQuantize: limita il ritmo dei nuovi target (speedlim)", "[synth][trigger]")
{
    Rig r(41);
    r.p.trigMode = TrigMode::Bow;
    r.p.navQuantizeBeats = 0.25; // 1/16 a 120 bpm = 125 ms
    r.host.bpm = 120.0;
    r.run(1);
    for (int b = 0; b < 100; ++b) // movimento continuo, un nuovo valore ogni 10 ms
    {
        r.p.x = xFor(b % 40, 41);
        r.run(1);
    }
    const auto ev = r.events();
    REQUIRE(ev.size() >= 7);
    REQUIRE(ev.size() <= 9);
    for (size_t i = 1; i < ev.size(); ++i)
        CHECK(ev[i].time - ev[i - 1].time >= 6000);
}

TEST_CASE("Grano: inviluppo, gain, reverse e transp sull'uscita", "[synth][grain]")
{
    Rig r;
    r.p.trigMode = TrigMode::Bow;
    r.p.durationMs = 100.0f; // 4800 campioni
    r.p.attackMs = 10.0f;
    r.p.releaseMs = 10.0f;
    r.p.gainDb = -6.0f;
    r.run(1);
    r.p.x = xFor(1, 9);
    std::vector<float> out;
    for (int b = 0; b < 12; ++b)
    {
        r.run(1);
        out.insert(out.end(), r.left.begin(), r.left.end());
    }
    REQUIRE(r.engine.numEvents() == 1);
    // Bordo del file a DC 1: l'uscita è l'inviluppo trapezoidale × −6 dB (±3 ms di positionvar non cambiano nulla)
    const float g = std::pow(10.0f, -6.0f / 20.0f);
    CHECK(out[0] == Approx(0.0f).margin(1e-6));
    CHECK(out[240] == Approx(0.5f * g).margin(1e-3));
    CHECK(out[2400] == Approx(g).margin(1e-4));
    CHECK(out[4800 - 240] == Approx(0.5f * g).margin(2e-3));
    CHECK(out[4800 + 10] == 0.0f);
    CHECK(r.engine.event(0).durationSamples == Approx(4800.0));

    // Transp +12 st → velocità di lettura 2
    Rig t;
    t.p.trigMode = TrigMode::Bow;
    t.p.transpSt = 12.0f;
    t.run(1);
    t.p.x = xFor(1, 9);
    t.run(1);
    REQUIRE(t.engine.numEvents() == 1);
    CHECK(t.engine.event(0).rate == Approx(2.0));

    // Reverse al 100 %
    Rig v;
    v.p.trigMode = TrigMode::Bow;
    v.p.reversePercent = 100.0f;
    v.run(1);
    v.p.x = xFor(1, 9);
    v.run(1);
    CHECK(v.engine.event(0).reverse);
}

TEST_CASE("Grano: il reverse legge il segmento all'indietro", "[synth][grain]")
{
    // Rampa: il campione k vale k / N. In avanti l'uscita sale, al contrario scende.
    for (bool reverse : { false, true })
    {
        GrainCorpus c;
        GrainAudio a;
        a.sampleRate = kSr;
        a.channels.assign(1, std::vector<float>(48000));
        for (size_t k = 0; k < a.channels[0].size(); ++k)
            a.channels[0][k] = float(k) / 48000.0f;
        c.audio.push_back(a);
        c.numDescr = int(cs::descriptorNames().size());
        for (int i = 0; i < 2; ++i)
        {
            GrainUnit u;
            u.beginSample = 12000 + i * 12000;
            u.endSample = u.beginSample + 12000;
            c.units.push_back(u);
            for (int d = 0; d < c.numDescr; ++d)
                c.descr.push_back(d == 0 ? float(i) : 0.0f);
        }
        GrainEngine e;
        e.prepare(kSr, kBlock);
        auto pc = PreparedCorpus::make(std::move(c));
        SynthParams p;
        p.trigMode = TrigMode::Bow;
        p.descrX = 0;
        p.x = -1.0f;
        p.durationRelative = true;
        p.durationRelPercent = 100.0f;
        p.attackMs = p.releaseMs = 1.0f;
        p.reversePercent = reverse ? 100.0f : 0.0f;
        HostTime h;
        e.process(pc.get(), p, h, kBlock);
        p.x = 1.0f; // grano 1: campioni 24000…36000
        std::vector<float> out;
        for (int b = 0; b < 25; ++b)
        {
            std::vector<float> l(kBlock, 0.0f), rr(kBlock, 0.0f);
            e.process(pc.get(), p, h, kBlock);
            e.mixToStereo(l.data(), rr.data(), kBlock);
            out.insert(out.end(), l.begin(), l.end());
        }
        const float early = out[1000], late = out[11000];
        if (reverse)
        {
            CHECK(early == Approx(35000.0f / 48000.0f).margin(0.003));
            CHECK(late == Approx(25000.0f / 48000.0f).margin(0.003));
        }
        else
        {
            CHECK(early == Approx(25000.0f / 48000.0f).margin(0.003));
            CHECK(late == Approx(35000.0f / 48000.0f).margin(0.003));
        }
    }
}

TEST_CASE("Polifonia 16 e mute/solo delle voci", "[synth][grain]")
{
    Rig r;
    r.p.trigMode = TrigMode::Beat;
    r.p.periodMs = 5.0f;
    r.p.durationMs = 1000.0f;
    r.run(30);
    CHECK(r.engine.activeGrains() == GrainEngine::kPolyphony);

    Rig m;
    m.p.trigMode = TrigMode::Beat;
    m.p.voiceActive[0] = false;
    m.run(30);
    REQUIRE(m.engine.numEvents() > 0);
    CHECK(m.engine.event(0).muted);
    CHECK(m.engine.activeGrains() == 0);

    Rig s;
    s.p.trigMode = TrigMode::Beat;
    s.p.voiceSolo[3] = true; // un'altra voce in solo: la voce 0 tace
    s.run(30);
    CHECK(s.engine.event(0).muted);
}

TEST_CASE("Motore: process non alloca (thread audio)", "[synth][realtime]")
{
    Rig r(200);
    r.p.trigMode = TrigMode::Beat;
    r.p.periodMs = 5.0f;
    r.p.radiusPercent = 50.0f;
    r.p.neighbors = 10;
    r.p.filterOn = true;
    r.p.filterFreqVarPercent = 50.0f;
    r.p.durationVarPercent = 30.0f;
    r.p.shape = EnvShape::Exponential;
    r.run(2);
    {
        cs::test::ScopedAllocationCheck check;
        for (int b = 0; b < 200; ++b)
        {
            r.p.x = std::sin(float(b) * 0.1f);
            r.p.trigMode = (b / 40) % 2 == 0 ? TrigMode::Beat : TrigMode::Fence;
            r.engine.process(r.corpus.get(), r.p, r.host, kBlock);
            r.engine.mixToStereo(r.left.data(), r.right.data(), kBlock);
        }
        CHECK(check.count() == 0);
    }
    CHECK(r.engine.numEvents() > 100);
}

TEST_CASE("CorpusExchange: scambio senza lock, il vecchio corpus si libera fuori dal thread audio", "[synth][realtime]")
{
    CorpusExchange x;
    CHECK(x.acquire() == nullptr);
    x.publish(makeCorpus(3));
    auto* a = x.acquire();
    REQUIRE(a != nullptr);
    CHECK(a->corpus.numUnits() == 3);
    CHECK(x.acquire() == a);

    x.publish(makeCorpus(5));
    PreparedCorpus* b = nullptr;
    {
        cs::test::ScopedAllocationCheck check;
        b = x.acquire();
        CHECK(check.count() == 0);
    }
    CHECK(b->corpus.numUnits() == 5);
    x.publish(makeCorpus(7)); // libera il corpus a (dismesso)
    CHECK(x.acquire()->corpus.numUnits() == 7);
}

TEST_CASE("Live Audio: il target dell'analisi sostituisce X/Y e ogni frame nuovo è un dato", "[synth][trigger][live]")
{
    Rig r;
    r.p.trigMode = TrigMode::Fence;
    r.run(1);
    cs::live::LiveTarget lt;
    lt.active = true;
    lt.weights[cs::live::kSkatFrequency] = 1.0f; // Pitch del corpus (colonna 0)
    lt.values[cs::live::kSkatFrequency] = 600.0f; // grano 6 (Pitch = 100·i), unità grezze
    lt.sequence = 1;
    r.engine.setLiveTarget(lt);
    r.run(1); // passaggio a Live: solo nuova ricerca, nessun trigger
    CHECK(r.engine.numEvents() == 0);
    lt.sequence = 2;
    r.engine.setLiveTarget(lt);
    r.run(1);
    REQUIRE(r.engine.numEvents() == 1);
    CHECK(r.engine.event(0).unit == 6);

    // Calibrato: target 0..1 riportato fra min e max (0…800)
    lt.minmaxScaling = true;
    lt.values[cs::live::kSkatFrequency] = 0.25f;
    lt.sequence = 3;
    r.engine.setLiveTarget(lt);
    r.run(1);
    REQUIRE(r.engine.numEvents() == 2);
    CHECK(r.engine.event(1).unit == 2);

    CHECK(GrainEngine::descriptorForSkatColumn(cs::live::kSkatCentroid) == 3);
    CHECK(GrainEngine::descriptorForSkatColumn(cs::live::kSkatDuration) == 4);
}
