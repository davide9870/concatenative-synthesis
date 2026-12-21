// Milestone 6: uscita multicanale (VBAP 2D con spread omni), variazioni a VarRate, Scatter, Direct, meter.

#include "AllocationCounter.h"
#include "PluginProcessor.h"
#include "cs/spatial/PanModulator.h"
#include "cs/spatial/Spatializer.h"
#include "cs/spatial/Vbap2D.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

using Catch::Approx;
using namespace cs::spatial;

namespace
{
float power(const float* g, int n)
{
    float p = 0.0f;
    for (int i = 0; i < n; ++i)
        p += g[i] * g[i];
    return p;
}

constexpr int kBlock = 256;
constexpr double kSr = 48000.0;

// Spatializer con un blocco già avanzato e un'uscita di 8 canali.
struct SpatFixture
{
    Spatializer sp;
    OutputParams p;
    std::vector<std::vector<float>> buf = std::vector<std::vector<float>>(8, std::vector<float>(kBlock, 0.0f));
    std::array<float*, 8> ptr {};

    SpatFixture()
    {
        for (int c = 0; c < 8; ++c)
            ptr[size_t(c)] = buf[size_t(c)].data();
        sp.prepare(kSr, kBlock);
    }
    void block(bool playing = false)
    {
        for (auto& b : buf)
            std::fill(b.begin(), b.end(), 0.0f);
        sp.beginBlock(p, playing, ptr.data(), 8, kBlock);
    }
};
} // namespace

TEST_CASE("VBAP 2D: casse, coppie adiacenti e potenza costante", "[spatial][vbap]")
{
    for (int li = 0; li < int(cs::SpeakerLayout::NumLayouts); ++li)
    {
        Vbap2D v;
        v.setLayout(cs::layoutFromIndex(li));
        const int n = v.numSpeakers();
        INFO("layout " << li);
        std::array<float, kMaxSpeakers> g {};

        // Una sorgente sulla cassa va solo a quella cassa.
        for (int c = 0; c < n; ++c)
        {
            v.gains(v.speakerAzimuth(c), 0.0f, g.data());
            CHECK(g[size_t(c)] == Approx(1.0f).margin(1e-5));
            CHECK(power(g.data(), n) == Approx(1.0f).margin(1e-5));
        }
        // Potenza totale 1 a ogni azimut e con ogni spread; al massimo due casse senza spread.
        for (float az = -360.0f; az <= 360.0f; az += 7.5f)
            for (float s : { 0.0f, 0.3f, 1.0f })
            {
                v.gains(az, s, g.data());
                CHECK(power(g.data(), n) == Approx(1.0f).margin(1e-4));
                if (s == 0.0f)
                {
                    int nonZero = 0;
                    for (int c = 0; c < n; ++c)
                        nonZero += g[size_t(c)] > 1e-6f ? 1 : 0;
                    CHECK(nonZero <= 2);
                }
            }
        // Spread 100 % = omni: tutte le casse a 1/sqrt(N).
        v.gains(12.0f, 1.0f, g.data());
        for (int c = 0; c < n; ++c)
            CHECK(g[size_t(c)] == Approx(1.0f / std::sqrt(float(n))).margin(1e-5));
    }

    // 4.0: a 0° metà potenza su L e R.
    Vbap2D q;
    q.setLayout(cs::SpeakerLayout::Quad);
    std::array<float, kMaxSpeakers> g {};
    q.gains(0.0f, 0.0f, g.data());
    CHECK(g[0] == Approx(std::sqrt(0.5f)).margin(1e-5));
    CHECK(g[1] == Approx(std::sqrt(0.5f)).margin(1e-5));
    CHECK(g[2] == 0.0f);
    CHECK(g[3] == 0.0f);
    // A 90° fra R (45°) e Rs (135°).
    q.gains(90.0f, 0.0f, g.data());
    CHECK(g[1] == Approx(g[3]).margin(1e-5));
    CHECK(g[0] == 0.0f);

    // Stereo: dietro le casse (arco di 234°) la sorgente va alla cassa più vicina.
    Vbap2D st;
    st.setLayout(cs::SpeakerLayout::Stereo);
    st.gains(81.0f, 0.0f, g.data());
    CHECK(g[1] == 1.0f);
    CHECK(g[0] == 0.0f);
    st.gains(-81.0f, 0.0f, g.data());
    CHECK(g[0] == 1.0f);
    st.gains(0.0f, 0.0f, g.data());
    CHECK(g[0] == Approx(g[1]));
}

TEST_CASE("fold di [pong] e Q di VarRate", "[spatial]")
{
    CHECK(PanModulator::fold(100.0, 0.0, 90.0) == Approx(80.0));
    CHECK(PanModulator::fold(-10.0, 0.0, 90.0) == Approx(10.0));
    CHECK(PanModulator::fold(45.0, 0.0, 90.0) == Approx(45.0));
    CHECK(PanModulator::fold(370.0, -360.0, 360.0) == Approx(350.0));
    CHECK(PanModulator::fold(200.0, -180.0, 180.0) == Approx(160.0));

    // 120 BPM: 16n = 125 ms, 8n = 250 ms, 32n = 62.5 ms.
    CHECK(PanModulator::quantizeVarRateMs(130.0, 120.0) == Approx(125.0));
    CHECK(PanModulator::quantizeVarRateMs(200.0, 120.0) == Approx(250.0));
    CHECK(PanModulator::quantizeVarRateMs(30.0, 120.0) == Approx(31.25));
    CHECK(PanModulator::quantizeVarRateMs(5000.0, 120.0) == Approx(2000.0));
}

TEST_CASE("PanningVoice: Pan × 180°, Width × 0.9°, Spread in %", "[spatial][modulation]")
{
    PanModulator m;
    m.prepare(kSr);
    OutputParams p;
    p.pan = 0.5f;
    p.width = 50.0f;
    p.spread = 30.0f;
    m.advance(p, kBlock);
    for (int v = 0; v < PanModulator::kVoices; ++v)
    {
        const auto s = m.stateAt(v, 0.5f);
        CHECK(s.azimuthDeg == Approx(90.0f));
        CHECK(s.widthDeg == Approx(45.0f));
        CHECK(s.spread == Approx(0.3f));
    }
    p.pan = -1.0f;
    p.width = 100.0f;
    m.advance(p, kBlock);
    CHECK(m.stateAt(0, 1.0f).azimuthDeg == Approx(-180.0f));
    CHECK(m.stateAt(0, 1.0f).widthDeg == Approx(90.0f));
}

TEST_CASE("p Metro: periodo VarRate, con VarRateVar fra metà e il doppio", "[spatial][modulation]")
{
    PanModulator m;
    m.prepare(kSr);
    OutputParams p;
    p.varRateMs = 100.0f;
    // VarRateVar 0: un tick ogni 100 ms (4800 campioni), il primo subito.
    for (int k = 0; k < 100; ++k)
        m.advance(p, 480); // 1 s
    CHECK(m.numTicks() == 10);
    CHECK(m.currentPeriodMs() == Approx(100.0));

    p.varRateVarPercent = 100.0f;
    double lo = 1e9, hi = 0.0;
    std::int64_t last = m.numTicks();
    for (int k = 0; k < 20000; ++k)
    {
        m.advance(p, 64);
        if (m.numTicks() != last)
        {
            last = m.numTicks();
            lo = std::min(lo, m.currentPeriodMs());
            hi = std::max(hi, m.currentPeriodMs());
        }
    }
    CHECK(lo >= 50.0);
    CHECK(lo < 60.0);
    CHECK(hi <= 200.0);
    CHECK(hi > 180.0);
}

TEST_CASE("Variazioni: PanVar ±180°, WidthVar solo verso l'alto, Smooth fa una rampa", "[spatial][modulation]")
{
    PanModulator m;
    m.prepare(kSr);
    m.setSeed(7);
    OutputParams p;
    p.varRateMs = 50.0f;
    p.panVarPercent = 100.0f;
    p.width = 0.0f;
    p.widthVarPercent = 50.0f;

    bool negPan = false, posPan = false;
    float maxAbs = 0.0f, minW = 1e9f, maxW = 0.0f;
    for (int k = 0; k < 2000; ++k)
    {
        m.advance(p, 128);
        const auto s = m.stateAt(3, 1.0f);
        negPan |= s.azimuthDeg < -20.0f;
        posPan |= s.azimuthDeg > 20.0f;
        maxAbs = std::max(maxAbs, std::abs(s.azimuthDeg));
        minW = std::min(minW, s.widthDeg);
        maxW = std::max(maxW, s.widthDeg);
    }
    CHECK(negPan);
    CHECK(posPan);
    CHECK(maxAbs <= 180.0f);
    CHECK(maxAbs > 150.0f);
    CHECK(minW >= 0.0f);
    CHECK(maxW <= 45.0f);
    CHECK(maxW > 40.0f);

    // Var = 0 azzera subito l'offset (routepass 0).
    p.panVarPercent = 0.0f;
    m.advance(p, 1);
    CHECK(m.stateAt(3, 1.0f).azimuthDeg == Approx(0.0f));

    // Smooth: con periodo 1 s, a metà periodo l'offset è a metà strada (rampa lineare).
    PanModulator a;
    a.prepare(kSr);
    a.setSeed(3);
    OutputParams q;
    q.varRateMs = 1000.0f;
    q.panVarPercent = 100.0f;
    q.smooth = true;
    a.advance(q, 1);                        // primo tick: rampa da 0 verso il primo bersaglio
    a.advance(q, 23999);                    // metà periodo
    const float half = a.stateAt(0, 1.0f).azimuthDeg;
    a.advance(q, 24000 - 1);                // fine periodo (prima del tick successivo)
    const float full = a.stateAt(0, 1.0f).azimuthDeg;
    REQUIRE(std::abs(full) > 1.0f);
    CHECK(half == Approx(full * 0.5f).margin(0.05f * std::abs(full)));
}

TEST_CASE("Spatializer: VoicePan (M4L.cross1~), Width e clip a ±90° in Stereo", "[spatial]")
{
    SpatFixture f;
    f.p.layout = cs::SpeakerLayout::Quad;
    f.p.width = 0.0f;
    f.block();
    std::array<float, 8> gl {}, gr {};

    // Pan 0, Width 0: entrambe le sorgenti al centro, VoicePan centrale = −3 dB per canale.
    f.sp.sourceGains(0, -1, 0.0f, gl.data(), gr.data());
    CHECK(gl[0] == Approx(0.5f).margin(1e-5)); // cos 45° × sqrt(0.5)
    CHECK(gr[1] == Approx(0.5f).margin(1e-5));
    // Direct non ha il bilanciamento.
    f.sp.sourceGains(Spatializer::kDirectVoice, -1, 0.0f, gl.data(), gr.data());
    CHECK(gl[0] == Approx(std::sqrt(0.5f)).margin(1e-5));

    // VoicePan −1: tutto il canale sinistro, niente destro.
    f.p.voicePan[0] = -1.0f;
    f.block();
    f.sp.sourceGains(0, -1, 0.0f, gl.data(), gr.data());
    CHECK(power(gl.data(), 4) == Approx(1.0f).margin(1e-5));
    CHECK(power(gr.data(), 4) == Approx(0.0f).margin(1e-6));

    // Width 100 → sorgenti a ±90°, in 4.0 fra L/Ls e R/Rs.
    f.p.voicePan[0] = 0.0f;
    f.p.width = 100.0f;
    f.block();
    f.sp.sourceGains(Spatializer::kDirectVoice, -1, 0.0f, gl.data(), gr.data());
    CHECK(gl[0] == Approx(gl[2]).margin(1e-5));
    CHECK(gr[1] == Approx(gr[3]).margin(1e-5));

    // Stereo, Pan 1 (180°): azimut 99° e 261° limitati a +90° → tutto a destra.
    f.p.layout = cs::SpeakerLayout::Stereo;
    f.p.width = 20.0f;
    f.p.pan = 1.0f;
    f.block();
    f.sp.sourceGains(Spatializer::kDirectVoice, -1, 0.0f, gl.data(), gr.data());
    CHECK(gl[1] == Approx(1.0f));
    CHECK(gr[1] == Approx(1.0f));
}

TEST_CASE("Spatializer: Direct passa come nona voce, rampa di 50 ms, meter", "[spatial][direct]")
{
    SpatFixture f;
    f.p.directOn = true;
    f.p.directDb = -6.0206f;
    std::vector<float> inL(kBlock, 0.5f), inR(kBlock, -0.25f);
    for (int k = 0; k < 12; ++k)
    {
        f.block();
        f.sp.mixDirect(inL.data(), inR.data());
        f.sp.endBlock();
    }
    // Stereo di default: sorgenti a ±81°, dietro le casse a ±63° → passaggio pulito.
    CHECK(f.buf[0][kBlock - 1] == Approx(0.25f).epsilon(1e-3));
    CHECK(f.buf[1][kBlock - 1] == Approx(-0.125f).epsilon(1e-3));
    for (int c = 2; c < 8; ++c)
        CHECK(f.buf[size_t(c)][kBlock - 1] == 0.0f); // canali oltre il layout invariati
    CHECK(f.sp.takePeak(0) == Approx(0.25f).epsilon(1e-3));
    CHECK(f.sp.takePeak(0) == 0.0f); // la lettura azzera
}

TEST_CASE("Spatializer: guadagno dell'envelope follower solo sui grani", "[spatial][direct]")
{
    SpatFixture f;
    f.p.directOn = true;
    f.p.directDb = 0.0f;
    std::vector<float> one(kBlock, 1.0f), half(kBlock, 0.5f);
    for (int k = 0; k < 12; ++k)
    {
        f.block();
        f.sp.mixDirect(one.data(), one.data());
    }
    const float direct = f.buf[0][kBlock - 1];
    f.block();
    f.sp.setGrainGain(half.data());
    f.sp.mixDirect(one.data(), one.data()); // Direct non è scalato
    CHECK(f.buf[0][kBlock - 1] == Approx(direct));
    f.sp.grainStarted(0, 0);
    f.sp.mixGrain(0, 0, one.data(), one.data(), 0, kBlock);
    std::array<float, 8> gl {}, gr {};
    f.sp.sourceGains(0, 0, 1.0f, gl.data(), gr.data());
    CHECK(f.buf[0][kBlock - 1] == Approx(direct + 0.5f * (gl[0] + gr[0])).margin(1e-4));
}

TEST_CASE("Scatter: con Scatter 0 e Distance 100 i grani seguono la voce", "[spatial][scatter]")
{
    SpatFixture f;
    f.p.layout = cs::SpeakerLayout::OctFrontCentre;
    f.p.pan = 0.25f;
    f.block();
    f.sp.grainStarted(5, 2);
    std::array<float, 8> a {}, b {}, c {}, d {};
    f.sp.sourceGains(2, 5, 0.3f, a.data(), b.data());
    f.sp.sourceGains(2, -1, 0.3f, c.data(), d.data());
    for (int k = 0; k < 8; ++k)
    {
        CHECK(a[size_t(k)] == c[size_t(k)]);
        CHECK(b[size_t(k)] == d[size_t(k)]);
    }
}

TEST_CASE("Scatter: distribuzione uniforme e gaussiana, Distance, Seed fisso", "[spatial][scatter]")
{
    SpatFixture f;
    f.p.layout = cs::SpeakerLayout::OctFrontCentre;
    f.p.scatterPercent = 40.0f;
    f.p.seedFixed = true;
    f.p.seed = 1234;
    f.block();

    auto positions = [&](int n) {
        std::vector<std::pair<float, float>> out;
        for (int i = 0; i < n; ++i)
        {
            f.sp.grainStarted(i % Spatializer::kSlots, 0);
            float x = 0, y = 0;
            f.sp.grainPosition(0, i % Spatializer::kSlots, 0.0f, x, y);
            out.emplace_back(x, y - 1.0f); // centro: Pan 0, Distance 100 % → (0, 1)
        }
        return out;
    };

    const auto u = positions(4000);
    double maxR = 0, meanR2 = 0;
    for (auto [x, y] : u)
    {
        const double r = std::hypot(x, y);
        maxR = std::max(maxR, r);
        meanR2 += r * r;
    }
    meanR2 /= double(u.size());
    CHECK(maxR <= 0.4 + 1e-5);
    CHECK(meanR2 == Approx(0.4 * 0.4 / 2.0).epsilon(0.05)); // uniforme nel disco: E[r²] = R²/2

    // Seed fisso: ripartendo dal seme si ottiene la stessa sequenza.
    f.p.seed = 99;
    f.block();
    const auto s1 = positions(50);
    f.p.seed = 1234;
    f.block();
    f.p.seed = 99;
    f.block();
    const auto s2 = positions(50);
    CHECK(s1 == s2);

    // Gauss: deviazione standard Scatter / 2 su ogni asse.
    f.p.distribution = ScatterDistribution::Gauss;
    f.block();
    const auto g = positions(8000);
    double vx = 0;
    for (auto [x, y] : g)
        vx += double(x) * x;
    vx /= double(g.size());
    CHECK(std::sqrt(vx) == Approx(0.2).epsilon(0.05));

    // Distance 0, Scatter 0: il grano è al centro della sala → spread omni completo.
    f.p.scatterPercent = 0.0f;
    f.p.distancePercent = 0.0f;
    f.block();
    f.sp.grainStarted(0, 0);
    std::array<float, 8> gl {}, gr {};
    f.sp.sourceGains(0, 0, 0.0f, gl.data(), gr.data());
    for (int k = 1; k < 8; ++k)
        CHECK(gl[size_t(k)] == Approx(gl[0]).margin(1e-5));
}

namespace
{
struct JuceFixture
{
    juce::ScopedJuceInitialiser_GUI init;
};

std::unique_ptr<cs::synth::PreparedCorpus> dcCorpus(int n)
{
    cs::synth::GrainCorpus c;
    cs::synth::GrainAudio a;
    a.sampleRate = 44100.0;
    a.channels.assign(2, std::vector<float>(size_t(n * 11025), 0.5f));
    c.audio.push_back(std::move(a));
    c.numDescr = int(cs::descriptorNames().size());
    for (int i = 0; i < n; ++i)
    {
        cs::synth::GrainUnit u;
        u.voice = i % cs::kNumVoices;
        u.beginSample = i * 11025;
        u.endSample = u.beginSample + 11025;
        c.units.push_back(u);
        for (int d = 0; d < c.numDescr; ++d)
            c.descr.push_back(float(i * (d + 1)));
    }
    return cs::synth::PreparedCorpus::make(std::move(c));
}

void setReal(cs::ConcatSynthProcessor& p, const char* id, float value)
{
    auto* param = p.getAPVTS().getParameter(id);
    REQUIRE(param != nullptr);
    param->setValueNotifyingHost(param->convertTo0to1(value));
}
} // namespace

TEST_CASE_METHOD(JuceFixture, "Processor: grani su 8 canali con variazioni e Scatter, senza allocazioni",
                 "[plugin][spatial][realtime]")
{
    cs::ConcatSynthProcessor p;
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add(juce::AudioChannelSet::stereo());
    l.outputBuses.add(juce::AudioChannelSet::discreteChannels(8));
    REQUIRE(p.setBusesLayout(l));
    constexpr int block = 512;
    p.setRateAndBufferSizeDetails(44100.0, block);
    p.prepareToPlay(44100.0, block);
    p.setSynthCorpus(dcCorpus(16));

    setReal(p, "SpeakerLayout", 2.0f); // 8.0 centro frontale
    setReal(p, "TrigMode", 2.0f);      // Beat
    setReal(p, "TrigBeatPeriod", 40.0f);
    setReal(p, "NavigationNeighbors", 4.0f);
    setReal(p, "OutputPanVar", 100.0f);
    setReal(p, "OutputWidthVar", 50.0f);
    setReal(p, "OutputSpreadVar", 30.0f);
    setReal(p, "OutputVarRateVar", 50.0f);
    setReal(p, "OutputSmooth", 1.0f);
    setReal(p, "OutputScatter", 60.0f);
    setReal(p, "OutputScatterDistribution", 1.0f);
    setReal(p, "OutputDirectEnable", 1.0f);

    juce::AudioBuffer<float> buf(8, block);
    juce::MidiBuffer midi;
    std::array<double, 8> energy {};
    std::size_t allocations = 0;
    {
        cs::test::ScopedAllocationCheck check;
        for (int k = 0; k < 200; ++k)
        {
            buf.clear();
            p.processBlock(buf, midi);
            for (int c = 0; c < 8; ++c)
                energy[size_t(c)] += buf.getRMSLevel(c, 0, block);
        }
        allocations = check.count();
    }
    CHECK(allocations == 0);
    for (int c = 0; c < 8; ++c)
    {
        INFO("canale " << c);
        CHECK(energy[size_t(c)] > 0.01); // con PanVar 100 % e Scatter i grani girano su tutte le casse
        CHECK(p.getSpatializer().takePeak(c) > 0.0f);
    }
}
