// Test dell'analisi (M2): FFT, ricampionamento, descrittori per frame, segmentazione.
// Segnali sintetici con risultato noto; la taratura contro SKataRT/CataRT è in M3.

#include "AllocationCounter.h"
#include "cs/Parameters.h"
#include "cs/analysis/Descriptors.h"
#include "cs/analysis/Fft.h"
#include "cs/analysis/Resampler.h"
#include "cs/analysis/Segmentation.h"
#include "cs/analysis/UnitDescriptors.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <random>

using Catch::Approx;
using namespace cs::analysis;

namespace
{
constexpr double kSr = 44100.0;

std::vector<float> sine(double freq, double seconds, double amp = 0.5, double sr = kSr)
{
    std::vector<float> x(size_t(seconds * sr));
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = float(amp * std::sin(2.0 * std::numbers::pi * freq * double(i) / sr));
    return x;
}

std::vector<float> noise(double seconds, double amp = 0.5, unsigned seed = 1)
{
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> d(-1.0f, 1.0f);
    std::vector<float> x(size_t(seconds * kSr));
    for (auto& v : x)
        v = float(amp) * d(rng);
    return x;
}

void append(std::vector<float>& a, const std::vector<float>& b)
{
    a.insert(a.end(), b.begin(), b.end());
}

std::vector<float> silence(double seconds)
{
    return std::vector<float>(size_t(seconds * kSr), 0.0f);
}

// Descrittori di un frame preso a metà del segnale.
std::array<float, kNumFrameCols> frameOf(const std::vector<float>& x, AnalysisSettings s = {})
{
    FrameAnalyzer fa(s, kSr);
    std::array<float, kNumFrameCols> out {};
    fa.analyze(x.data() + x.size() / 2 - size_t(s.winSize) / 2, out.data());
    return out;
}

double durationMs(const std::vector<float>& x)
{
    return 1000.0 * double(x.size()) / kSr;
}
} // namespace

TEST_CASE("FFT: un seno cade nel suo bin", "[analysis][fft]")
{
    Fft fft(1024);
    std::vector<float> x(1024);
    for (int i = 0; i < 1024; ++i)
        x[size_t(i)] = float(std::cos(2.0 * std::numbers::pi * 32.0 * i / 1024.0));
    std::vector<float> m;
    fft.magnitudes(x.data(), m);
    REQUIRE(m.size() == 513);
    CHECK(m[32] == Approx(512.0).epsilon(1e-6));
    CHECK(m[31] < 1e-3f);
    CHECK(m[0] < 1e-3f);
}

TEST_CASE("Ricampionamento: lunghezza e forma d'onda", "[analysis][resample]")
{
    for (double outRate : { 48000.0, 22050.0, 96000.0 })
    {
        INFO(outRate);
        const auto in = sine(1000.0, 0.5);
        const auto out = resample(in, kSr, outRate);
        CHECK((long long)out.size() == resampledLength((long long)in.size(), kSr, outRate));
        const auto ref = sine(1000.0, 0.5, 0.5, outRate);
        double maxErr = 0.0;
        for (size_t i = out.size() / 10; i < out.size() * 9 / 10; ++i)
            maxErr = std::max(maxErr, std::abs(double(out[i]) - ref[i]));
        CHECK(maxErr < 2e-3);
    }
    const auto same = sine(440.0, 0.1);
    CHECK(resample(same, kSr, kSr) == same);
}

TEST_CASE("Ricampionamento: le frequenze sopra la nuova Nyquist si attenuano", "[analysis][resample]")
{
    const auto in = sine(15000.0, 0.5); // sopra la Nyquist di 22050 Hz
    const auto out = resample(in, kSr, 22050.0);
    double rms = 0.0;
    for (size_t i = out.size() / 10; i < out.size() * 9 / 10; ++i)
        rms += double(out[i]) * out[i];
    rms = std::sqrt(rms / double(out.size() * 8 / 10));
    CHECK(rms < 1e-3);
}

TEST_CASE("YIN: frequenza e periodicità di seni puri", "[analysis][yin]")
{
    for (int ds : { 1, 2, 4 })
        for (double f : { 110.0, 220.0, 440.0, 1000.0 })
        {
            INFO("downsampling " << ds << ", f " << f);
            AnalysisSettings s;
            s.yinDownsampling = ds;
            const auto d = frameOf(sine(f, 0.5), s);
            CHECK(d[kFrameFrequency] == Approx(f).epsilon(0.01));
            CHECK(d[kFramePeriodicity] > 0.95f);
            CHECK(d[kFrameNoteNumber] == Approx(69.0 + 12.0 * std::log2(f / 440.0)).margin(0.2));
        }
}

TEST_CASE("YIN: il rumore ha periodicità bassa, il silenzio zero", "[analysis][yin]")
{
    const auto n = frameOf(noise(0.5));
    CHECK(n[kFramePeriodicity] < 0.6f);
    const auto z = frameOf(silence(0.5));
    CHECK(z[kFramePeriodicity] == 0.0f);
    CHECK(z[kFrameFrequency] == 0.0f);
}

TEST_CASE("Energia, Loudness, AC1, centroide e spread di un seno", "[analysis][descr]")
{
    const double f = 1000.0, amp = 0.5;
    const auto d = frameOf(sine(f, 0.5, amp));
    CHECK(d[kFrameEnergy] == Approx(amp * amp / 2).epsilon(0.01));
    CHECK(d[kFrameLoudness] == Approx(10.0 * std::log10(amp * amp / 2)).margin(0.05));
    CHECK(d[kFrameAC1] == Approx(std::cos(2.0 * std::numbers::pi * f / kSr)).margin(1e-3));
    CHECK(d[kFrameCentroid] == Approx(f).margin(60.0));
    CHECK(d[kFrameSpread] < 300.0f);

    const auto z = frameOf(silence(0.5));
    CHECK(z[kFrameLoudness] == Approx(AnalysisSettings {}.loudnessFloorDb));
    CHECK(z[kFrameCentroid] == 0.0f);
    CHECK(z[kFrameAC1] == 0.0f);
}

TEST_CASE("Descrittori di CataRT: bande, HFC e flatness", "[analysis][catart]")
{
    const auto low = frameOf(sine(500.0, 0.5));
    const auto high = frameOf(sine(7000.0, 0.5));
    CHECK(low[kFrameMidFreqEnergy] > 1000.0f * std::max(low[kFrameHighFreqEnergy], 1e-9f));
    CHECK(high[kFrameHighFreqEnergy] > 1000.0f * std::max(high[kFrameMidFreqEnergy], 1e-9f));
    CHECK(high[kFrameHighFreqContent] > 5.0f * low[kFrameHighFreqContent]);

    // L'energia in banda (sum |X|^2 / nfft * winsize, finestra di Hamming) di un seno
    // d'ampiezza A vale circa A^2 * N^2 * sum(w^2)/N / 2... basta che sia proporzionale ad A^2.
    const auto low2 = frameOf(sine(500.0, 0.5, 0.25));
    CHECK(low[kFrameMidFreqEnergy] / low2[kFrameMidFreqEnergy] == Approx(4.0).epsilon(0.01));

    // Flatness (bin 35..200, circa 750..4300 Hz a 44.1 kHz): un seno dentro la banda la abbassa.
    const auto n = frameOf(noise(0.5));
    const auto inBand = frameOf(sine(2000.0, 0.5));
    CHECK(n[kFrameSpectralFlatness] > 2.0f * inBand[kFrameSpectralFlatness]);
    CHECK(n[kFrameSpectralFlatness] <= 1.0f / 166.0f); // geomean / somma <= 1 / numero di bin
}

TEST_CASE("FrameAnalyzer::analyze non alloca", "[analysis][realtime]")
{
    AnalysisSettings s;
    FrameAnalyzer fa(s, kSr);
    const auto x = sine(440.0, 0.2);
    std::array<float, kNumFrameCols> out {};
    fa.analyze(x.data(), out.data()); // primo giro
    cs::test::ScopedAllocationCheck check;
    fa.analyze(x.data() + 1000, out.data());
    CHECK(check.count() == 0);
}

TEST_CASE("analyzeFrames: un frame per hop, istanti in ms", "[analysis][frames]")
{
    const auto x = sine(440.0, 1.0);
    AnalysisSettings s;
    const auto fm = analyzeFrames(x, kSr, s);
    CHECK(fm.numFrames() == int((x.size() + 127) / 128));
    CHECK(fm.frameTimeMs(10) == Approx(1000.0 * 1280.0 / kSr));

    std::atomic<bool> abort { true };
    CHECK(analyzeFrames(x, kSr, s, {}, &abort).numFrames() == 0);
}

TEST_CASE("Segmentazione None e Chop", "[analysis][segmentation]")
{
    const auto x = sine(440.0, 1.0);
    const double dur = durationMs(x);
    SegmentationSettings s;
    s.mode = SegmentationMode::None;
    CHECK(s.analysisSettings().hopSize == 1024);
    auto seg = segmentFile(s, {}, dur);
    REQUIRE(seg.size() == 1);
    CHECK(seg[0].endMs == Approx(dur));

    s.mode = SegmentationMode::Chop;
    CHECK(s.analysisSettings().hopSize == 128);
    seg = segmentFile(s, {}, dur);
    REQUIRE(seg.size() == 4);
    CHECK(seg[3].startMs == Approx(750.0));

    s.chop.offsetMs = 100.0;
    seg = segmentFile(s, {}, dur);
    REQUIRE(seg.size() == 4);
    CHECK(seg[0].startMs == Approx(100.0));
    CHECK(seg[3].endMs == Approx(dur)); // l'ultimo segmento è più corto

    s.chop.sizeMs = 0.0;
    seg = segmentFile(s, {}, dur);
    REQUIRE(seg.size() == 1);
    CHECK(seg[0].startMs == Approx(100.0));
}

TEST_CASE("Segmentazione Gate: segmenti separati dal silenzio", "[analysis][segmentation]")
{
    std::vector<float> x = silence(0.2);
    append(x, sine(440.0, 0.3));   // 200..500 ms, circa -9 dB
    append(x, silence(0.3));
    append(x, sine(440.0, 0.2));   // 800..1000 ms
    append(x, silence(0.2));

    SegmentationSettings s;
    s.mode = SegmentationMode::Gate;
    const auto fm = analyzeFrames(x, kSr, s.analysisSettings());
    auto seg = segmentFile(s, fm, durationMs(x));
    REQUIRE(seg.size() == 2);
    // Il frame parte all'inizio della finestra (46 ms): il gate si apre in anticipo di al più una finestra.
    CHECK(seg[0].startMs == Approx(200.0).margin(50.0));
    CHECK(seg[0].endMs == Approx(500.0).margin(10.0));
    CHECK(seg[1].startMs == Approx(800.0).margin(50.0));

    // Durata minima: il secondo tono (200 ms) sparisce con una soglia di 260 ms.
    s.gate.minDurationMs = 260.0;
    seg = segmentFile(s, fm, durationMs(x));
    CHECK(seg.size() == 1);

    // Durata massima: il primo tono si spezza ogni 100 ms.
    s.gate.minDurationMs = 0.0;
    s.gate.maxDurationMs = 100.0;
    seg = segmentFile(s, fm, durationMs(x));
    CHECK(seg.size() >= 5);
    for (const auto& g : seg)
        CHECK(g.durationMs() <= 100.0 + 3.0);

    // Soglia d'apertura sopra il livello del tono: nessun segmento.
    s.gate.maxDurationMs = 0.0;
    s.gate.onThresholdDb = 0.0;
    CHECK(segmentFile(s, fm, durationMs(x)).empty());
}

TEST_CASE("Segmentazione Onset: attacchi di note ripetute", "[analysis][segmentation]")
{
    // Quattro note di 250 ms con decadimento esponenziale, su un fondo di rumore a -60 dB.
    std::vector<float> x;
    for (int k = 0; k < 4; ++k)
    {
        auto n = sine(330.0 * (k + 1), 0.25, 0.5);
        for (size_t i = 0; i < n.size(); ++i)
            n[i] *= float(std::exp(-double(i) / (0.05 * kSr)));
        append(x, n);
    }
    const auto floorNoise = noise(1.0, 0.001, 7);
    for (size_t i = 0; i < x.size(); ++i)
        x[i] += floorNoise[i];

    SegmentationSettings s;
    s.mode = SegmentationMode::Onset;
    const auto fm = analyzeFrames(x, kSr, s.analysisSettings());
    auto seg = segmentFile(s, fm, durationMs(x));
    REQUIRE(seg.size() == 4);
    CHECK(seg[0].startMs == 0.0);
    for (int k = 1; k < 4; ++k)
        CHECK(seg[size_t(k)].startMs == Approx(250.0 * k).margin(50.0));

    // Intervallo minimo di 400 ms: un attacco sì e uno no.
    s.onset.minIntervalMs = 400.0;
    seg = segmentFile(s, fm, durationMs(x));
    CHECK(seg.size() == 2);

    // Senza inizio forzato il primo segmento parte comunque dal primo attacco rilevato o non esiste.
    s.onset.minIntervalMs = 50.0;
    s.onset.startIsOnset = false;
    seg = segmentFile(s, fm, durationMs(x));
    REQUIRE(!seg.empty());
    CHECK(seg.size() <= 4);
    CHECK(seg[0].startMs > 100.0);

    // Soglia di fine: sotto -30 dB il segmento si chiude prima dell'attacco successivo.
    s.onset.startIsOnset = true;
    s.onset.offThresholdDb = -30.0;
    seg = segmentFile(s, fm, durationMs(x));
    REQUIRE(seg.size() == 4);
    CHECK(seg[0].endMs < 200.0);
}

TEST_CASE("Segmentazione Onset: durata massima su un suono tenuto", "[analysis][segmentation]")
{
    const auto x = sine(440.0, 3.0);
    SegmentationSettings s;
    s.mode = SegmentationMode::Onset;
    s.onset.maxDurationMs = 1000.0;
    const auto fm = analyzeFrames(x, kSr, s.analysisSettings());
    const auto seg = segmentFile(s, fm, durationMs(x));
    REQUIRE(seg.size() == 3);
    CHECK(seg[1].startMs == Approx(1000.0).margin(3.0));
}

TEST_CASE("Mediana", "[analysis][segmentation]")
{
    CHECK(median({ 3.0, 1.0, 2.0 }) == 2.0);
    CHECK(median({ 4.0, 1.0, 2.0, 3.0 }) == 2.5);
    CHECK(median({}) == 0.0);
}

TEST_CASE("Parametri del plugin -> impostazioni di segmentazione", "[analysis][params]")
{
    auto defaults = [](std::string_view id) { return cs::findParam(id)->def; };
    const auto s = SegmentationSettings::fromParams(defaults);
    CHECK(s.mode == SegmentationMode::Chop);
    CHECK(s.chop.sizeMs == 250.0);
    CHECK(s.gate.onThresholdDb == -20.0);
    CHECK(s.gate.offThresholdDb == -40.0);
    CHECK(s.gate.minIntervalMs == 50.0);
    CHECK(s.onset.thresholdDb == 5.0);
    CHECK(s.onset.filterSize == 5);
    CHECK(s.onset.offThresholdDb == -70.0);
    CHECK(s.onset.maxDurationMs == 10000.0);
    CHECK(s.onset.startIsOnset);
    CHECK(s.onset.odfMode == OdfMode::Mean);
}

TEST_CASE("Descrittori per grano: media dei frame e colonne dei menu", "[analysis][units]")
{
    REQUIRE(cs::descriptorNames().size() == size_t(kNumUnitCols));
    CHECK(cs::descriptorNames()[kUnitPitch] == "Pitch");
    CHECK(cs::descriptorNames()[kUnitBrightness] == "Brightness");
    CHECK(cs::descriptorNames()[kUnitDuration] == "Duration");
    CHECK(cs::descriptorNames()[kUnitHighFrequencyContent] == "HighFrequencyContent");
    CHECK(cs::descriptorNames()[kUnitUnitID] == "UnitID");

    std::vector<float> x = sine(220.0, 0.5);
    append(x, sine(880.0, 0.5));
    const auto fm = analyzeFrames(x, kSr, {});
    const auto a = segmentDescriptors(fm, { 100.0, 400.0 }, 3, 7);
    const auto b = segmentDescriptors(fm, { 600.0, 900.0 }, 3, 8);
    CHECK(a[kUnitPitch] == Approx(220.0).epsilon(0.01));
    CHECK(b[kUnitPitch] == Approx(880.0).epsilon(0.01));
    CHECK(a[kUnitDuration] == Approx(300.0));
    CHECK(a[kUnitStartTime] == Approx(100.0));
    CHECK(a[kUnitVoice] == 3.0f);
    CHECK(b[kUnitUnitID] == 8.0f);

    // Segmento più corto di un hop: usa il frame dell'inizio.
    const auto c = segmentDescriptors(fm, { 200.0, 201.0 }, 0, 0);
    CHECK(c[kUnitPitch] == Approx(220.0).epsilon(0.01));

    const auto& names = skatartColumnNames();
    CHECK(names[1] == "FrequencyMean");
    CHECK(skatartColumns()[1] == kUnitPitch);
    CHECK(skatartColumns()[6] == kUnitBrightness);
}

TEST_CASE("Impostazioni di analisi modificabili: finestra, hop, FFT, istante dei frame", "[analysis][settings]")
{
    const auto x = sine(440.0, 1.0);

    AnalysisSettings s;
    s.winSize = 1024;
    s.hopSize = 256;
    s.fftSize = 4096; // FFT più grande della finestra: zero padding
    const auto fm = analyzeFrames(x, kSr, s);
    CHECK(fm.numFrames() == int((x.size() + 255) / 256));
    CHECK(fm.winSize == 1024);
    CHECK(fm.at(40, kFrameFrequency) == Approx(440.0).epsilon(0.02));

    // Il default resta quello di SKataRT, con istante all'inizio della finestra.
    const AnalysisSettings d;
    CHECK(d.winSize == 2048);
    CHECK(d.hopSize == 128);
    CHECK(d.hopSizeNone == 1024);
    CHECK_FALSE(d.frameTimeAtCentre);

    // Istante al centro: stessi frame, datati mezza finestra dopo.
    AnalysisSettings c;
    c.frameTimeAtCentre = true;
    const auto fc = analyzeFrames(x, kSr, c);
    const auto fs = analyzeFrames(x, kSr, {});
    CHECK(fc.frameTimeMs(10) - fs.frameTimeMs(10) == Approx(1000.0 * 1024.0 / kSr));
    CHECK(fc.at(10, kFrameLoudness) == fs.at(10, kFrameLoudness));

    // None usa hopSizeNone, Chop usa hopSize.
    SegmentationSettings none;
    none.mode = SegmentationMode::None;
    AnalysisSettings custom;
    custom.hopSize = 64;
    custom.hopSizeNone = 512;
    CHECK(none.analysisSettings(custom).hopSize == 512);
    none.mode = SegmentationMode::Chop;
    CHECK(none.analysisSettings(custom).hopSize == 64);
}

TEST_CASE("Con i frame datati al centro i segmenti Onset partono sull'attacco", "[analysis][settings]")
{
    std::vector<float> x = silence(0.2);
    for (int k = 0; k < 3; ++k)
    {
        auto n = sine(330.0 * (k + 1), 0.3, 0.5);
        for (size_t i = 0; i < n.size(); ++i)
            n[i] *= float(std::exp(-double(i) / (0.05 * kSr)));
        append(x, n);
    }
    SegmentationSettings s;
    s.mode = SegmentationMode::Onset;
    s.onset.startIsOnset = false;
    AnalysisSettings start, centre;
    centre.frameTimeAtCentre = true;
    const auto segStart = segmentFile(s, analyzeFrames(x, kSr, start), durationMs(x));
    const auto segCentre = segmentFile(s, analyzeFrames(x, kSr, centre), durationMs(x));
    REQUIRE(segStart.size() == 3);
    REQUIRE(segCentre.size() == 3);
    const double attack = 200.0;
    CHECK(attack - segStart[0].startMs > 20.0);              // anticipato di circa una finestra
    CHECK(std::abs(segCentre[0].startMs - attack) < 25.0);   // sull'attacco
}

TEST_CASE("Parametri FFT dell'analisi: default di SKataRT e lettura dal menu", "[analysis][params]")
{
    for (const char* id : { "AnalyzeWinSize", "AnalyzeHopSize", "AnalyzeHopSizeNone", "AnalyzeFftSize" })
    {
        INFO(id);
        const auto* spec = cs::findParam(id);
        REQUIRE(spec != nullptr);
        CHECK_FALSE(spec->automatable);
    }
    auto defaults = [](std::string_view id) { return cs::findParam(id)->def; };
    const auto d = AnalysisSettings::fromParams(defaults);
    CHECK(d.winSize == 2048);
    CHECK(d.hopSize == 128);
    CHECK(d.hopSizeNone == 1024);
    CHECK(d.fftSize == 0);

    auto custom = [](std::string_view id) -> float {
        if (id == "AnalyzeWinSize") return 1; // 1024
        if (id == "AnalyzeHopSize") return 3; // 256
        if (id == "AnalyzeFftSize") return 4; // 4096
        return cs::findParam(id)->def;
    };
    const auto c = AnalysisSettings::fromParams(custom);
    CHECK(c.winSize == 1024);
    CHECK(c.hopSize == 256);
    CHECK(c.fftSize == 4096);
}

namespace
{
// Quattro note con attacco secco (o morbido di riseMs), 150 ms di silenzio fra l'una e l'altra.
std::vector<float> attackSignal(double riseMs, std::vector<double>& attacks)
{
    std::vector<float> x = silence(0.3);
    for (int k = 0; k < 4; ++k)
    {
        attacks.push_back(durationMs(x));
        auto n = sine(220.0 * std::pow(1.25, k), 0.4, 0.5);
        for (size_t i = 0; i < n.size(); ++i)
        {
            const double t = double(i) / kSr;
            const double rise = riseMs > 0.0 ? std::min(1.0, t * 1000.0 / riseMs) : 1.0;
            n[i] *= float(rise * std::exp(-t / 0.15));
        }
        append(x, n);
        append(x, silence(0.15));
    }
    const auto floorNoise = noise(double(x.size()) / kSr, 0.0005, 5);
    for (size_t i = 0; i < x.size(); ++i)
        x[i] += floorNoise[i];
    return x;
}

SignalContext contextFor(const std::vector<float>& x)
{
    SignalContext c;
    c.mono = &x;
    c.sampleRate = kSr;
    return c;
}
} // namespace

TEST_CASE("Onset: finestra corta e affinamento portano l'istante sull'attacco", "[analysis][onset-refine]")
{
    for (double rise : { 0.0, 30.0 })
    {
        INFO("attacco morbido di " << rise << " ms");
        std::vector<double> attacks;
        const auto x = attackSignal(rise, attacks);
        const auto sig = contextFor(x);

        SegmentationSettings s;
        s.mode = SegmentationMode::Onset;
        s.onset.startIsOnset = false;
        const auto fm = analyzeFrames(x, kSr, s.analysisSettings());

        // SKataRT: nessuna estensione, anticipo di circa una finestra.
        s.onset.detectionWindow = 0;
        s.onset.refine = false;
        s.preRollMs = 0.0;
        auto seg = segmentFile(s, fm, durationMs(x), &sig);
        REQUIRE(seg.size() == 4);
        for (size_t k = 0; k < 4; ++k)
            CHECK(attacks[k] - seg[k].startMs > 35.0);

        // Solo finestra corta: anticipo di circa una finestra corta.
        s.onset.detectionWindow = 512;
        seg = segmentFile(s, fm, durationMs(x), &sig);
        REQUIRE(seg.size() == 4);
        for (size_t k = 0; k < 4; ++k)
            CHECK(std::abs(attacks[k] - seg[k].startMs) < 15.0);

        // Entrambe: l'errore è di pochi ms; il pre-roll sposta l'istante indietro di quanto richiesto.
        s.onset.refine = true;
        seg = segmentFile(s, fm, durationMs(x), &sig);
        REQUIRE(seg.size() == 4);
        std::vector<double> noRoll;
        for (size_t k = 0; k < 4; ++k)
        {
            CHECK(std::abs(attacks[k] - seg[k].startMs) < 3.0);
            noRoll.push_back(seg[k].startMs);
        }
        s.preRollMs = 5.0;
        seg = segmentFile(s, fm, durationMs(x), &sig);
        REQUIRE(seg.size() == 4);
        for (size_t k = 0; k < 4; ++k)
            CHECK(noRoll[k] - seg[k].startMs == Approx(5.0).margin(0.1));

        // Senza segnale le estensioni non si applicano: stessi risultati di SKataRT.
        s.preRollMs = 0.0;
        const auto noSig = segmentFile(s, fm, durationMs(x), nullptr);
        s.onset.detectionWindow = 0;
        s.onset.refine = false;
        const auto skatart = segmentFile(s, fm, durationMs(x), nullptr);
        REQUIRE(noSig.size() == skatart.size());
        for (size_t k = 0; k < skatart.size(); ++k)
            CHECK(noSig[k].startMs == skatart[k].startMs);
    }
}

TEST_CASE("Gate: finestra corta e affinamento portano l'apertura sull'attacco", "[analysis][onset-refine]")
{
    std::vector<double> attacks;
    const auto x = attackSignal(0.0, attacks);
    const auto sig = contextFor(x);
    SegmentationSettings s;
    s.mode = SegmentationMode::Gate;
    const auto fm = analyzeFrames(x, kSr, s.analysisSettings());

    s.gate.detectionWindow = 0;
    s.gate.refine = false;
    s.preRollMs = 0.0;
    auto seg = segmentFile(s, fm, durationMs(x), &sig);
    REQUIRE(seg.size() == 4);
    CHECK(attacks[0] - seg[0].startMs > 30.0);

    s.gate.detectionWindow = 512;
    s.gate.refine = true;
    seg = segmentFile(s, fm, durationMs(x), &sig);
    REQUIRE(seg.size() == 4);
    for (size_t k = 0; k < 4; ++k)
        CHECK(std::abs(attacks[k] - seg[k].startMs) < 3.0);
}

TEST_CASE("Valori di default delle estensioni di segmentazione", "[analysis][params]")
{
    auto defaults = [](std::string_view id) { return cs::findParam(id)->def; };
    const auto s = SegmentationSettings::fromParams(defaults);
    CHECK(s.onset.detectionWindow == 512);
    CHECK(s.onset.refine);
    CHECK(s.gate.detectionWindow == 512);
    CHECK(s.gate.refine);
    CHECK(s.preRollMs == 3.0);
    CHECK(AnalysisSettings::fromParams(defaults).robustStats);
}

TEST_CASE("Statistica robusta: i frame di silenzio non sporcano le medie del grano", "[analysis][units]")
{
    // 100 ms di silenzio e 300 ms di un seno a 440 Hz.
    std::vector<float> x = silence(0.1);
    append(x, sine(440.0, 0.3));
    const auto fm = analyzeFrames(x, kSr, {});
    const Segment seg { 0.0, 400.0 };

    AnalysisSettings mean;
    mean.robustStats = false; // SKataRT: media semplice
    const auto plain = segmentDescriptors(fm, seg, 0, 0, mean);
    AnalysisSettings robust;
    const auto r = segmentDescriptors(fm, seg, 0, 0, robust);

    CHECK(std::abs(plain[kUnitPitch] - 440.0f) > 20.0f);          // media semplice sporcata dal silenzio
    CHECK(r[kUnitPitch] == Approx(440.0).epsilon(0.01));
    CHECK(r[kUnitNoteNumber] == Approx(69.0).margin(0.2));
    CHECK(r[kUnitPeriodicity] > 0.85f); // i frame a cavallo dell'attacco hanno periodicità più bassa
    CHECK(r[kUnitBrightness] == Approx(440.0).margin(80.0));
    // Loudness robusta = energia media del grano (silenzio incluso), più alta della media in dB.
    CHECK(r[kUnitLoudness] > plain[kUnitLoudness]);
}
