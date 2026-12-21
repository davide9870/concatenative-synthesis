// Test della Milestone 5: ingresso live, analisi live, calibrazione, envelope follower.
// Segnali sintetici con risultato noto; i confronti con SKataRT sono annotati per la taratura.

#include "AllocationCounter.h"
#include "cs/live/EnvelopeFollower.h"
#include "cs/live/LiveAnalyzer.h"
#include "cs/live/LiveInput.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <vector>

using Catch::Approx;
using namespace cs::live;

namespace
{
constexpr double kSr = 48000.0;

std::vector<float> sine(double freq, int n, double amp = 0.5, double sr = kSr, double phase0 = 0.0)
{
    std::vector<float> x(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i)
        x[size_t(i)] = float(amp * std::sin(phase0 + 2.0 * std::numbers::pi * freq * double(i) / sr));
    return x;
}

// Fa girare l'analizzatore a blocchi di 256 campioni.
void run(LiveAnalyzer& a, const std::vector<float>& x, const LiveControls& c, int block = 256)
{
    for (size_t i = 0; i < x.size(); i += size_t(block))
        a.process(x.data() + i, int(std::min(x.size() - i, size_t(block))), c);
}

LiveControls liveOn()
{
    LiveControls c;
    c.enabled = true;
    return c;
}
} // namespace

TEST_CASE("LiveInput: InputMode L, R, LR e rampa di InputGain", "[live]")
{
    LiveInput in;
    in.prepare(kSr, 0.0f);
    std::vector<float> l(64, 0.5f), r(64, -0.25f), out(64);

    in.process(l.data(), r.data(), out.data(), 64, 0.0f, InputMode::L);
    CHECK(out[10] == Approx(0.5f));
    in.process(l.data(), r.data(), out.data(), 64, 0.0f, InputMode::R);
    CHECK(out[10] == Approx(-0.25f));
    in.process(l.data(), r.data(), out.data(), 64, 0.0f, InputMode::LR);
    CHECK(out[10] == Approx(0.25f * 0.707107f));
    CHECK(in.takePeak() == Approx(0.5f));
    CHECK(in.takePeak() == 0.0f);

    // −6 dB con rampa lineare di 50 ms (line~): a metà rampa il guadagno è a metà strada.
    const int ramp = int(std::lround(0.05 * kSr));
    std::vector<float> ones(size_t(ramp * 2), 1.0f), y(size_t(ramp * 2));
    in.process(ones.data(), nullptr, y.data(), ramp * 2, -6.0f, InputMode::L);
    const float g = std::pow(10.0f, -6.0f / 20.0f);
    CHECK(y[size_t(ramp / 2 - 1)] == Approx(1.0f + (g - 1.0f) * 0.5f).margin(1e-3));
    CHECK(y[size_t(ramp - 1)] == Approx(g));
    CHECK(y[size_t(ramp * 2 - 1)] == Approx(g));
}

TEST_CASE("LiveAnalyzer: frame ogni hop, target nelle colonne del corpus", "[live]")
{
    LiveAnalyzer a;
    LiveAnalysisConfig cfg; // 40 ms / 20 ms / 4x / 0.68
    cfg.sampleRate = kSr;
    a.configure(cfg);
    CHECK(cfg.winSizeSamples() == 1920);
    CHECK(cfg.hopSizeSamples() == 960);

    auto x = sine(440.0, int(kSr)); // 1 s
    auto c = liveOn();
    c.weights = { 0.1f, 0.2f, 0.3f, 0.4f };
    run(a, x, c);

    CHECK(a.framesAnalyzed() == 50); // 48000 / 960
    const auto& t = a.target();
    CHECK(t.active);
    CHECK_FALSE(t.minmaxScaling);
    CHECK(t.sequence == 50);
    CHECK(t.values[kSkatFrequency] == Approx(440.0f).margin(2.0f));
    CHECK(t.values[kSkatPeriodicity] > 0.9f);
    CHECK(t.values[kSkatLoudness] == Approx(10.0f * std::log10(0.125f)).margin(0.3f)); // 0.5² / 2
    CHECK(t.values[kSkatCentroid] == Approx(440.0f).margin(60.0f));
    CHECK(t.values[kSkatDuration] == 0.0f);
    CHECK(t.values[kSkatEnergy] == 0.0f);
    CHECK(t.values[kSkatAC1] == 0.0f);
    CHECK(t.values[kSkatSpread] == 0.0f);
    // "weights 0 $1 0 $2 0 $3 $4 0"
    const std::array<float, kNumSkatCols> w { 0.0f, 0.1f, 0.0f, 0.2f, 0.0f, 0.3f, 0.4f, 0.0f };
    for (int i = 0; i < kNumSkatCols; ++i)
        CHECK(t.weights[size_t(i)] == Approx(w[size_t(i)]));

    const auto d = a.display();
    CHECK(d[kDescrPitch] == Approx(440.0f).margin(2.0f));
    CHECK(d[kDescrLoudness] == Approx(-9.03f).margin(0.3f));
}

TEST_CASE("LiveAnalyzer: spento non analizza, silenzio filtrato da zl change", "[live]")
{
    LiveAnalyzer a;
    LiveAnalysisConfig cfg;
    cfg.sampleRate = kSr;
    a.configure(cfg);

    auto x = sine(300.0, int(kSr / 2));
    LiveControls off; // XY Control o Descriptor Analysis off
    run(a, x, off);
    CHECK(a.framesAnalyzed() == 0);
    CHECK_FALSE(a.target().active);

    std::vector<float> silence(size_t(kSr), 0.0f);
    run(a, silence, liveOn());
    CHECK(a.framesAnalyzed() == 50);
    CHECK(a.target().sequence == 1); // frame tutti uguali: un solo nuovo target
}

TEST_CASE("LiveAnalyzer: LiveDownsampling da None a 8x trova lo stesso pitch", "[live]")
{
    for (int ds = 0; ds <= 3; ++ds)
    {
        LiveAnalyzer a;
        LiveAnalysisConfig cfg;
        cfg.sampleRate = kSr;
        cfg.downsampling = ds;
        a.configure(cfg);
        run(a, sine(220.0, int(kSr / 2)), liveOn());
        INFO("downsampling " << ds);
        CHECK(a.target().values[kSkatFrequency] == Approx(220.0f).margin(2.0f));
    }
}

TEST_CASE("LiveAnalyzer: Calibrate registra min e max e scala il target", "[live]")
{
    LiveAnalyzer a;
    LiveAnalysisConfig cfg;
    cfg.sampleRate = kSr;
    a.configure(cfg);

    auto c = liveOn();
    c.calibrate = true;
    run(a, sine(200.0, int(kSr), 0.1), c);
    run(a, sine(800.0, int(kSr), 0.8), c);
    CHECK(a.isCalibrating());
    c.calibrate = false;
    a.process(nullptr, 0, c);
    CHECK_FALSE(a.isCalibrating());

    const auto cal = a.calibration();
    REQUIRE(cal.calibrated);
    CHECK(cal.min[kDescrPitch] < 205.0f);
    CHECK(cal.max[kDescrPitch] > 795.0f);
    CHECK(cal.min[kDescrLoudness] < cal.max[kDescrLoudness]);
    CHECK(a.target().minmaxScaling);

    // Un 500 Hz cade fra 0 e 1 nella mappatura calibrata.
    run(a, sine(500.0, int(kSr / 2), 0.3), c);
    const float v = a.target().values[kSkatFrequency];
    const float expected = (500.0f - cal.min[kDescrPitch]) / (cal.max[kDescrPitch] - cal.min[kDescrPitch] + 1e-6f);
    CHECK(v == Approx(expected).margin(0.01f));

    // R: torna alla mappatura diretta.
    a.requestCalibrationReset();
    a.process(nullptr, 0, c);
    CHECK_FALSE(a.calibration().calibrated);
    CHECK_FALSE(a.target().minmaxScaling);

    // Lo stato salvato si ricarica.
    a.setCalibration(cal);
    a.process(nullptr, 0, c);
    CHECK(a.target().minmaxScaling);
}

TEST_CASE("LiveAnalyzer: la calibrazione tiene gli ultimi 500 frame", "[live]")
{
    LiveAnalyzer a;
    LiveAnalysisConfig cfg;
    cfg.sampleRate = kSr;
    a.configure(cfg);
    auto c = liveOn();
    c.calibrate = true;
    run(a, sine(1000.0, int(kSr * 2)), c);  // 100 frame a 1000 Hz
    run(a, sine(300.0, int(kSr * 10.5)), c); // 525 frame a 300 Hz: i 1000 Hz escono dal buffer
    c.calibrate = false;
    a.process(nullptr, 0, c);
    CHECK(a.calibration().max[kDescrPitch] < 320.0f);
}

TEST_CASE("LiveAnalyzer: Audio Type", "[live]")
{
    CHECK(audioTypeWeights(0) == std::array<float, 4> { 1.0f, 1.0f, 0.0f, 0.0f });
    CHECK(audioTypeWeights(1) == std::array<float, 4> { 0.5f, 0.5f, 0.5f, 0.5f });
    CHECK(audioTypeWeights(2) == std::array<float, 4> { 0.0f, 0.0f, 1.0f, 1.0f });
}

TEST_CASE("LiveAnalyzer: cambio di finestra e hop senza allocazioni nel thread audio", "[live][rt]")
{
    LiveAnalyzer a;
    LiveAnalysisConfig cfg;
    cfg.sampleRate = kSr;
    a.configure(cfg);
    auto x = sine(330.0, int(kSr));
    auto c = liveOn();
    a.process(x.data(), 16, c); // scambio iniziale
    float freq = 0.0f;

    cfg.winSizeMs = 100;
    cfg.hopSizeMs = 10;
    a.configure(cfg); // fuori dal thread audio
    {
        cs::test::ScopedAllocationCheck check;
        for (size_t i = 0; i + 512 <= x.size(); i += 512)
            a.process(x.data() + i, 512, c);
        freq = a.target().values[kSkatFrequency];
        c.calibrate = true;
        a.process(x.data(), 512, c);
        c.calibrate = false;
        a.process(x.data(), 512, c); // fine calibrazione
        CHECK(check.count() == 0);
    }
    a.collectGarbage();
    CHECK(freq == Approx(330.0f).margin(2.0f));
    CHECK(a.calibration().calibrated);
}

TEST_CASE("EnvelopeFollower: esponente di Sharpness e meter", "[live][envfollow]")
{
    CHECK(EnvelopeFollower::exponentForSharpness(0.0f) == Approx(1.0f));
    CHECK(EnvelopeFollower::exponentForSharpness(1.0f) == Approx(4.0f));
    CHECK(EnvelopeFollower::exponentForSharpness(-1.0f) == Approx(0.25f));
    CHECK(EnvelopeFollower::exponentForSharpness(0.5f) == Approx(2.5f));
    CHECK(EnvelopeFollower::exponentForSharpness(-0.5f) == Approx(0.4f));
    CHECK(EnvelopeFollower::meterDb(1.0f) == Approx(0.0f));
    CHECK(EnvelopeFollower::meterDb(0.0f) == -99.0f);
    CHECK(EnvelopeFollower::meterDb(10.0f) == 12.0f);
}

TEST_CASE("EnvelopeFollower: spento vale 1, acceso segue il livello", "[live][envfollow]")
{
    EnvelopeFollower ef;
    ef.prepare(kSr);
    const int n = int(kSr / 2);
    std::vector<float> in(static_cast<size_t>(n), 0.5f), g(static_cast<size_t>(n));

    EnvelopeFollowerParams p; // off
    ef.process(in.data(), g.data(), n, p);
    CHECK(g.front() == Approx(1.0f));
    CHECK(g.back() == Approx(1.0f));

    p.on = true;
    for (float s : { 0.0f, 1.0f, -1.0f })
    {
        p.sharpness = s;
        ef.process(in.data(), g.data(), n, p);
        INFO("sharpness " << s);
        CHECK(g.back() == Approx(std::pow(0.5f, EnvelopeFollower::exponentForSharpness(s))).margin(1e-4));
    }

    // Gate −20 dB, ingresso −40 dB: il gate si chiude e il guadagno va a 0.
    p.sharpness = 0.0f;
    p.gateDb = -20.0f;
    std::fill(in.begin(), in.end(), 0.01f);
    ef.process(in.data(), g.data(), n, p);
    CHECK(g.back() == Approx(0.0f).margin(1e-6));
}

TEST_CASE("EnvelopeFollower: Attack e Release come rampe lineari", "[live][envfollow]")
{
    EnvelopeFollower ef;
    ef.prepare(kSr);
    EnvelopeFollowerParams p;
    p.on = true;
    p.attackMs = 10.0f;
    p.releaseMs = 100.0f;
    const int n = int(kSr);
    std::vector<float> in(static_cast<size_t>(n), 0.0f), g(static_cast<size_t>(n));
    ef.process(in.data(), g.data(), n, p); // silenzio: guadagno 0
    CHECK(g.back() == Approx(0.0f).margin(1e-6));

    // Gradino a 0.5: la media a 64 campioni sale in 64 campioni, poi la rampa di attack (480 campioni).
    std::fill(in.begin(), in.end(), 0.5f);
    ef.process(in.data(), g.data(), n, p);
    const int attack = 480;
    CHECK(g[size_t(attack / 2)] < 0.5f * 0.75f);
    CHECK(g[size_t(attack + 64 + 8)] == Approx(0.5f).margin(1e-3));

    // Silenzio: discesa in circa 100 ms.
    std::fill(in.begin(), in.end(), 0.0f);
    ef.process(in.data(), g.data(), n, p);
    const int release = 4800;
    CHECK(g[size_t(release / 2)] > 0.1f);
    CHECK(g[size_t(release + 64 + 8)] == Approx(0.0f).margin(1e-3));
}

TEST_CASE("Live: thread audio senza allocazioni", "[live][rt]")
{
    LiveInput in;
    in.prepare(kSr, 0.0f);
    EnvelopeFollower ef;
    ef.prepare(kSr);
    LiveAnalyzer a;
    LiveAnalysisConfig cfg;
    cfg.sampleRate = kSr;
    a.configure(cfg);

    auto l = sine(440.0, 512), r = sine(660.0, 512);
    std::vector<float> mono(512), gain(512);
    EnvelopeFollowerParams p;
    p.on = true;
    cs::test::ScopedAllocationCheck check;
    for (int b = 0; b < 200; ++b)
    {
        in.process(l.data(), r.data(), mono.data(), 512, -3.0f, InputMode::LR);
        a.process(mono.data(), 512, liveOn());
        ef.process(mono.data(), gain.data(), 512, p);
    }
    CHECK(check.count() == 0);
}
