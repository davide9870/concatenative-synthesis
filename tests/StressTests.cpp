// Test di stress DSP: il plugin al carico massimo, in tutte le combinazioni di frequenza e blocco.
//
// Cosa fa ogni scenario (processore completo: motore dei grani + Spatializer):
//   - corpus grande (8 voci con grani in tutte), Beat a 5 ms con grani lunghi 5 s: i 16 posti di
//     polifonia sono sempre occupati; filtro, transp, reverse e variazioni accesi; Direct acceso con
//     rumore in ingresso; Pan/Width/Spread con variazioni a VarRate 30 ms, Scatter 100%;
//   - a ogni blocco cambia 8 parametri a caso, come un'automazione dell'host molto densa;
//   - un secondo thread (il "thread dei messaggi") pubblica un corpus nuovo ogni 0.5 s di audio, anche vuoto o di un grano;
//   - nell'ultimo quinto Chance va a 0: i grani si spengono e i filtri decadono (coda, rischio denormali).
// Lo scenario Live Audio usa il motore e lo Spatializer direttamente, con un target live nuovo a ogni
// blocco in modalità Bow (un kNN e un trigger per blocco): l'analisi live vera (PR 4) non è ancora
// collegata al processore di questo ramo.
//
// Verifiche (falliscono il test): nessuna allocazione e nessun lock dentro processBlock, nessun NaN/Inf,
// nessun denormale in uscita, picco sotto +60 dBFS, carico medio sotto la soglia (solo build Release).
// Misure (stampate): tempo per blocco rispetto alla scadenza blocco/sr (media, p50, p99, p99.9, massimo),
// blocchi oltre la scadenza, grani attivi, picco e campioni oltre 0 dBFS.
//
// Durata: CS_STRESS_SECONDS secondi di audio per scenario (default 1, CI). Sul Mac: 10.
// Report CSV: CS_STRESS_CSV=/percorso/file.csv. Soglia del carico medio: CS_STRESS_MAX_MEAN_LOAD (default 0.8).
//
//   ./build/tests/cs_tests "[stress]"

#include "AllocationCounter.h"
#include "LockCounter.h"
#include "PluginProcessor.h"

#include "cs/Parameters.h"
#include "cs/live/LiveTarget.h"
#include "cs/spatial/Spatializer.h"
#include "cs/synth/GrainEngine.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace
{
using Clock = std::chrono::steady_clock;

struct JuceFixture
{
    juce::ScopedJuceInitialiser_GUI init;
};

double envOr(const char* name, double fallback)
{
    if (const char* v = std::getenv(name))
        if (const double d = std::atof(v); d > 0.0)
            return d;
    return fallback;
}

double stressSeconds() { return envOr("CS_STRESS_SECONDS", 1.0); }
double maxMeanLoad() { return envOr("CS_STRESS_MAX_MEAN_LOAD", 0.8); }

#if defined(NDEBUG)
constexpr bool kTimingAsserted = true;
#else
constexpr bool kTimingAsserted = false; // in Debug i tempi non dicono nulla
#endif

// ------------------------------------------------------------------ corpus

// Corpus con rumore filtrato diverso per voce, descrittori a caso nelle unità grezze dei menu.
std::unique_ptr<cs::synth::PreparedCorpus> makeCorpus(int unitsPerVoice, double seconds, double sampleRate,
                                                      std::uint32_t seed)
{
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> uni(-1.0f, 1.0f);
    cs::synth::GrainCorpus c;
    c.numDescr = int(cs::descriptorNames().size());
    const auto frames = std::int64_t(seconds * sampleRate);
    if (unitsPerVoice <= 0 || frames <= 0)
        return cs::synth::PreparedCorpus::make(std::move(c));

    for (int v = 0; v < cs::kNumVoices; ++v)
    {
        cs::synth::GrainAudio a;
        a.sampleRate = sampleRate;
        a.channels.assign(2, std::vector<float>(size_t(frames)));
        float lp = 0.0f;
        const float k = 0.05f + 0.1f * float(v);
        for (std::int64_t i = 0; i < frames; ++i)
        {
            lp += k * (uni(rng) - lp);
            a.channels[0][size_t(i)] = 0.5f * lp;
            a.channels[1][size_t(i)] = 0.5f * (lp + 0.1f * uni(rng));
        }
        c.audio.push_back(std::move(a));

        const std::int64_t len = std::max<std::int64_t>(1, frames / unitsPerVoice);
        for (int u = 0; u < unitsPerVoice; ++u)
        {
            cs::synth::GrainUnit unit;
            unit.voice = v;
            unit.audioIndex = v;
            unit.beginSample = std::min<std::int64_t>(frames - 1, u * len);
            unit.endSample = std::min<std::int64_t>(frames, unit.beginSample + len);
            unit.gainDb = 3.0f * uni(rng);
            unit.transpSt = 2.0f * uni(rng);
            c.units.push_back(unit);
            for (int d = 0; d < c.numDescr; ++d)
            {
                float value = 0.5f + 0.5f * uni(rng);
                if (d == 0) value = 100.0f + 900.0f * value;     // Pitch, Hz
                if (d == 2) value = -60.0f + 60.0f * value;      // Loudness, dB
                if (d == 3) value = 200.0f + 8000.0f * value;    // Brightness, Hz
                if (d == 4) value = 1000.0f * float(len) / float(sampleRate); // Duration, ms
                c.descr.push_back(value);
            }
        }
    }
    return cs::synth::PreparedCorpus::make(std::move(c));
}

// ------------------------------------------------------------------ misure

struct Result
{
    std::string label;
    double sampleRate = 0.0;
    int block = 0;
    int channels = 0;
    std::size_t blocks = 0;
    double deadlineUs = 0.0;
    double meanLoad = 0.0, p50 = 0.0, p99 = 0.0, p999 = 0.0, maxLoad = 0.0; // tempo / scadenza
    std::size_t misses = 0;    // blocchi oltre la scadenza
    std::size_t allocations = 0;
    std::size_t locks = 0;
    std::size_t churnAllocations = 0; // allocazioni nel cambio dei parametri (JUCE, fuori da processBlock)
    std::size_t nonFinite = 0, denormals = 0, overs = 0;
    float peak = 0.0f;
    int maxGrains = 0;
    double meanGrains = 0.0;
    std::size_t corpusSwaps = 0;
};

struct Meter
{
    std::vector<double> times; // secondi per blocco
    std::size_t nonFinite = 0, denormals = 0, overs = 0;
    float peak = 0.0f;
    long long grainSum = 0;
    int maxGrains = 0;

    void scan(const float* x, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const float v = x[i];
            if (!std::isfinite(v))
            {
                ++nonFinite;
                continue;
            }
            const float a = std::fabs(v);
            if (a != 0.0f && a < FLT_MIN)
                ++denormals;
            if (a > 1.0f)
                ++overs;
            peak = std::max(peak, a);
        }
    }

    void finish(Result& r) const
    {
        std::vector<double> s = times;
        std::sort(s.begin(), s.end());
        const double deadline = double(r.block) / r.sampleRate;
        auto pct = [&](double q) { return s.empty() ? 0.0 : s[std::min(s.size() - 1, size_t(q * double(s.size())))]; };
        double sum = 0.0;
        for (double t : s)
        {
            sum += t;
            if (t > deadline)
                ++r.misses;
        }
        r.blocks = s.size();
        r.deadlineUs = deadline * 1e6;
        r.meanLoad = s.empty() ? 0.0 : sum / double(s.size()) / deadline;
        r.p50 = pct(0.50) / deadline;
        r.p99 = pct(0.99) / deadline;
        r.p999 = pct(0.999) / deadline;
        r.maxLoad = s.empty() ? 0.0 : s.back() / deadline;
        r.nonFinite = nonFinite;
        r.denormals = denormals;
        r.overs = overs;
        r.peak = peak;
        r.maxGrains = maxGrains;
        r.meanGrains = s.empty() ? 0.0 : double(grainSum) / double(s.size());
    }
};

std::vector<Result>& allResults()
{
    static std::vector<Result> results;
    return results;
}

void printHeader()
{
    std::printf("\n%-10s %6s %5s %3s %7s %8s | %6s %6s %6s %6s %6s %5s | %5s %5s %4s %4s %4s | %6s %6s\n", "scenario",
                "sr", "block", "ch", "blocks", "dl(us)", "mean%", "p50%", "p99%", "p99.9%", "max%", "miss", "alloc",
                "lock", "nan", "den", "grn", "peak", "overs");
}

void printResult(const Result& r)
{
    std::printf("%-10s %6.0f %5d %3d %7zu %8.1f | %6.1f %6.1f %6.1f %6.1f %6.1f %5zu | %5zu %5s %4zu %4zu %4d | %6.2f %6zu\n",
                r.label.c_str(), r.sampleRate, r.block, r.channels, r.blocks, r.deadlineUs, 100.0 * r.meanLoad,
                100.0 * r.p50, 100.0 * r.p99, 100.0 * r.p999, 100.0 * r.maxLoad, r.misses, r.allocations,
                cs::test::ScopedLockCheck::supported() ? std::to_string(r.locks).c_str() : "n/a", r.nonFinite,
                r.denormals, r.maxGrains, double(r.peak), r.overs);
    std::fflush(stdout);
}

void writeCsv()
{
    const char* path = std::getenv("CS_STRESS_CSV");
    if (path == nullptr)
        return;
    std::ofstream f(path);
    f << "scenario,sample_rate,block,channels,blocks,deadline_us,mean_load,p50_load,p99_load,p999_load,max_load,"
         "misses,allocations,locks,locks_checked,churn_allocations,non_finite,denormals,overs,peak,max_grains,"
         "mean_grains,corpus_swaps\n";
    for (const auto& r : allResults())
        f << r.label << ',' << r.sampleRate << ',' << r.block << ',' << r.channels << ',' << r.blocks << ','
          << r.deadlineUs << ',' << r.meanLoad << ',' << r.p50 << ',' << r.p99 << ',' << r.p999 << ',' << r.maxLoad
          << ',' << r.misses << ',' << r.allocations << ',' << r.locks << ','
          << (cs::test::ScopedLockCheck::supported() ? 1 : 0) << ',' << r.churnAllocations << ',' << r.nonFinite
          << ',' << r.denormals << ',' << r.overs << ',' << r.peak << ',' << r.maxGrains << ',' << r.meanGrains
          << ',' << r.corpusSwaps << '\n';
}

void checkResult(const Result& r)
{
    INFO(r.label << " sr " << r.sampleRate << " block " << r.block << " ch " << r.channels);
    CHECK(r.allocations == 0);
    CHECK(r.locks == 0);
    CHECK(r.nonFinite == 0);
    CHECK(r.denormals == 0);
    CHECK(r.peak < 1000.0f); // +60 dBFS: oltre c'è un guasto, non solo un mix forte
    CHECK(r.maxGrains == cs::synth::GrainEngine::kPolyphony);
    if (kTimingAsserted)
        CHECK(r.meanLoad < maxMeanLoad());
}

// ------------------------------------------------------------------ processore

void setReal(cs::ConcatSynthProcessor& p, const char* id, float value)
{
    auto* param = p.getAPVTS().getParameter(id);
    REQUIRE(param != nullptr);
    param->setValueNotifyingHost(param->convertTo0to1(value));
}

// Il carico più alto che i parametri permettono.
void setMaxLoad(cs::ConcatSynthProcessor& p, int layoutIndex)
{
    setReal(p, "SpeakerLayout", float(layoutIndex));
    setReal(p, "ControlMode", 0.0f);
    setReal(p, "TrigMode", 2.0f); // Beat
    setReal(p, "PeriodMode", 0.0f);
    setReal(p, "TrigBeatPeriod", 5.0f);
    setReal(p, "TrigBeatPeriodVar", 100.0f);
    setReal(p, "TriggerProbability", 100.0f);
    setReal(p, "ReverseProbability", 50.0f);
    setReal(p, "NavigationNeighbors", 100.0f);
    setReal(p, "NavigationRadius", 100.0f);
    setReal(p, "EnvDurationMode", 0.0f);
    setReal(p, "EnvDuration", 5000.0f);
    setReal(p, "EnvDurationVar", 100.0f);
    setReal(p, "EnvAttack", 1.0f);
    setReal(p, "EnvRelease", 1.0f);
    setReal(p, "EnvShape", 3.0f); // exponential
    setReal(p, "FiltActive", 1.0f);
    setReal(p, "FiltType", 2.0f); // Bell
    setReal(p, "FiltFreqVar", 100.0f);
    setReal(p, "FiltQ", 10.0f);
    setReal(p, "FiltQVar", 100.0f);
    setReal(p, "FiltGain", 12.0f);
    setReal(p, "Transp", 12.0f);
    setReal(p, "TranspVar", 100.0f);
    setReal(p, "GainVar", 100.0f);
    setReal(p, "OutputDirectEnable", 1.0f);
    setReal(p, "OutputSmooth", 1.0f);
    setReal(p, "OutputPanVar", 100.0f);
    setReal(p, "OutputWidthVar", 100.0f);
    setReal(p, "OutputSpread", 100.0f);
    setReal(p, "OutputSpreadVar", 100.0f);
    setReal(p, "OutputVarRate", 30.0f);
    setReal(p, "OutputVarRateVar", 100.0f);
    setReal(p, "OutputScatter", 100.0f);
    setReal(p, "OutputScatterDistribution", 1.0f);
}

// Parametri che l'automazione può muovere senza abbassare il carico (restano fissi: trigger, durata,
// Chance, guadagni e attivazione delle voci, layout, Direct, modo di controllo).
std::vector<juce::RangedAudioParameter*> churnParams(cs::ConcatSynthProcessor& p)
{
    static const std::vector<std::string> keep = { "SpeakerLayout", "ControlMode", "TrigMode", "PeriodMode",
                                                   "TrigBeatPeriod", "TriggerProbability", "EnvDurationMode",
                                                   "EnvDuration", "EnvDurationRelative", "Gain", "OutputDirectEnable",
                                                   "OutputDirect", "NavigationQuantize" };
    std::vector<juce::RangedAudioParameter*> out;
    for (const auto& spec : cs::allParams())
    {
        if (!spec.automatable || std::find(keep.begin(), keep.end(), spec.id) != keep.end())
            continue;
        if (spec.id.rfind("VoiceActive", 0) == 0 || spec.id.rfind("VoiceSolo", 0) == 0
            || spec.id.rfind("VoiceGain", 0) == 0)
            continue;
        if (auto* param = p.getAPVTS().getParameter(spec.id))
            out.push_back(param);
    }
    return out;
}

// "Thread dei messaggi": pubblica un corpus nuovo quando il ciclo audio lo chiede (ogni 0.5 s di audio, così
// lo scambio cade nello stesso punto qualunque sia la velocità della macchina). Dimensioni diverse, anche vuoto
// (nullptr) e di un grano; il corpus successivo si prepara mentre il thread audio lavora.
class CorpusSwapper
{
public:
    CorpusSwapper(cs::ConcatSynthProcessor& p, double sampleRate)
        : thread_([this, &p, sampleRate] {
              const int sizes[] = { 250, 1, 50, 0, 250, 3 };
              std::uint32_t seed = 1;
              auto next = [&]() -> std::unique_ptr<cs::synth::PreparedCorpus> {
                  const int units = sizes[seed % 6];
                  ++seed;
                  return units == 0 ? nullptr : makeCorpus(units, 4.0, sampleRate, seed);
              };
              auto prepared = next();
              while (!stop_.load())
              {
                  if (requested_.load() > served_.load())
                  {
                      p.setSynthCorpus(std::move(prepared));
                      served_.fetch_add(1);
                      prepared = next();
                  }
                  else
                      std::this_thread::sleep_for(std::chrono::microseconds(200));
              }
          })
    {
    }
    ~CorpusSwapper() { stopAndJoin(); }
    void request() noexcept { requested_.fetch_add(1); } // thread audio: solo un atomico
    std::size_t stopAndJoin()
    {
        stop_.store(true);
        if (thread_.joinable())
            thread_.join();
        return served_.load();
    }

private:
    std::atomic<bool> stop_ { false };
    std::atomic<std::size_t> requested_ { 0 }, served_ { 0 };
    std::thread thread_;
};

Result runProcessor(double sampleRate, int block, int channels, int layoutIndex, bool swapCorpus)
{
    cs::ConcatSynthProcessor p;
    p.setPlayConfigDetails(2, channels, sampleRate, block);
    p.prepareToPlay(sampleRate, block);
    p.setSynthCorpus(makeCorpus(250, 8.0, sampleRate, 42));
    setMaxLoad(p, layoutIndex);
    auto churn = churnParams(p);
    REQUIRE(churn.size() > 20);

    const auto totalBlocks = std::max<std::size_t>(64, std::size_t(stressSeconds() * sampleRate / block));
    const auto decayFrom = totalBlocks - totalBlocks / 5;

    // Ingresso: rumore pregenerato, copiato a ogni blocco (Direct acceso).
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> uni(0.0f, 1.0f);
    juce::AudioBuffer<float> noise(2, 1 << 16);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < noise.getNumSamples(); ++i)
            noise.setSample(ch, i, 0.5f * (2.0f * uni(rng) - 1.0f));
    std::vector<float> churnValues(totalBlocks * 8);
    std::vector<std::size_t> churnIndex(totalBlocks * 8);
    for (std::size_t i = 0; i < churnValues.size(); ++i)
    {
        churnValues[i] = uni(rng);
        churnIndex[i] = std::size_t(uni(rng) * float(churn.size() - 1));
    }

    juce::AudioBuffer<float> buf(std::max(2, channels), block);
    juce::MidiBuffer midi;
    Meter meter;
    meter.times.reserve(totalBlocks);
    Result r;
    r.label = swapCorpus ? "processor" : "proc-fix";
    r.sampleRate = sampleRate;
    r.block = block;
    r.channels = channels;

    // Riscaldamento: riempie la polifonia prima di misurare.
    for (int k = 0; k < 8; ++k)
    {
        buf.clear();
        p.processBlock(buf, midi);
    }

    std::unique_ptr<CorpusSwapper> swapper;
    if (swapCorpus)
        swapper = std::make_unique<CorpusSwapper>(p, sampleRate);

    const auto swapEvery = std::max<std::size_t>(1, std::size_t(0.5 * sampleRate / block));
    int noisePos = 0;
    auto* chance = p.getAPVTS().getParameter("TriggerProbability");
    for (std::size_t k = 0; k < totalBlocks; ++k)
    {
        // Automazione dell'host (nel thread audio, prima del blocco).
        {
            cs::test::ScopedAllocationCheck check;
            for (std::size_t j = 0; j < 8; ++j)
                churn[churnIndex[k * 8 + j]]->setValueNotifyingHost(churnValues[k * 8 + j]);
            if (k == decayFrom)
                chance->setValueNotifyingHost(0.0f);
            if (swapper != nullptr && k > 0 && k % swapEvery == 0)
                swapper->request();
            r.churnAllocations += check.count();
        }

        buf.clear();
        if (noisePos + block > noise.getNumSamples())
            noisePos = 0;
        for (int ch = 0; ch < 2; ++ch)
            buf.copyFrom(ch, 0, noise, ch, noisePos, block);
        noisePos += block;

        std::size_t allocs = 0, locks = 0;
        Clock::time_point t0, t1;
        {
            cs::test::ScopedLockCheck lockCheck;
            cs::test::ScopedAllocationCheck allocCheck;
            t0 = Clock::now();
            p.processBlock(buf, midi);
            t1 = Clock::now();
            allocs = allocCheck.count();
            locks = lockCheck.count();
        }
        r.allocations += allocs;
        r.locks += locks;
        meter.times.push_back(std::chrono::duration<double>(t1 - t0).count());
        for (int ch = 0; ch < channels; ++ch)
            meter.scan(buf.getReadPointer(ch), block);
        const int grains = p.getGrainEngine().activeGrains();
        meter.grainSum += grains;
        meter.maxGrains = std::max(meter.maxGrains, grains);
    }
    if (swapper)
        r.corpusSwaps = swapper->stopAndJoin();
    meter.finish(r);
    return r;
}

// ------------------------------------------------------------------ Live Audio (motore + Spatializer)

Result runLiveEngine(double sampleRate, int block)
{
    auto corpus = makeCorpus(250, 8.0, sampleRate, 99);
    cs::spatial::Spatializer spat;
    cs::synth::GrainEngine engine;
    engine.setSink(&spat);
    engine.prepare(sampleRate, block);
    engine.setSeed(3);
    spat.prepare(sampleRate, block);

    cs::synth::SynthParams sp;
    sp.trigMode = cs::synth::TrigMode::Bow; // un trigger per ogni frame live nuovo
    sp.neighbors = 100;
    sp.radiusPercent = 100.0f;
    sp.durationMs = 5000.0f;
    sp.durationVarPercent = 100.0f;
    sp.attackMs = sp.releaseMs = 1.0f;
    sp.filterOn = true;
    sp.filterQ = 10.0f;
    sp.filterFreqVarPercent = sp.filterQVarPercent = 100.0f;
    sp.filterGainDb = 12.0f;
    sp.transpSt = 12.0f;
    sp.transpVarPercent = sp.gainVarPercent = 100.0f;
    sp.reversePercent = 50.0f;

    cs::spatial::OutputParams op;
    op.layout = cs::SpeakerLayout::OctFrontPairCircular;
    op.smooth = true;
    op.panVarPercent = op.widthVarPercent = op.spread = op.spreadVarPercent = 100.0f;
    op.varRateMs = 30.0f;
    op.scatterPercent = 100.0f;
    op.distribution = cs::spatial::ScatterDistribution::Gauss;

    const int channels = 8;
    std::vector<std::vector<float>> outData(channels, std::vector<float>(size_t(block)));
    std::array<float*, cs::spatial::kMaxSpeakers> out {};
    for (int ch = 0; ch < channels; ++ch)
        out[size_t(ch)] = outData[size_t(ch)].data();
    std::vector<float> gain(size_t(block), 0.8f); // envelope follower simulato

    std::mt19937 rng(5);
    std::uniform_real_distribution<float> uni(0.0f, 1.0f);
    cs::live::LiveTarget lt;
    lt.active = true;
    lt.weights = { 0.0f, 1.0f, 0.0f, 0.7f, 0.0f, 0.5f, 0.3f, 0.0f };

    const auto totalBlocks = std::max<std::size_t>(64, std::size_t(stressSeconds() * sampleRate / block));
    std::vector<float> targets(totalBlocks * 4);
    for (auto& v : targets)
        v = uni(rng);

    Meter meter;
    meter.times.reserve(totalBlocks);
    Result r;
    r.label = "live-eng";
    r.sampleRate = sampleRate;
    r.block = block;
    r.channels = channels;
    cs::synth::HostTime host;
    host.playing = true;

    for (std::size_t k = 0; k < totalBlocks + 8; ++k)
    {
        lt.minmaxScaling = (k / 64) % 2 == 1; // calibrato e non, alternati
        const float* t = &targets[(k % totalBlocks) * 4];
        lt.values[cs::live::kSkatFrequency] = lt.minmaxScaling ? t[0] : 100.0f + 900.0f * t[0];
        lt.values[cs::live::kSkatPeriodicity] = t[1];
        lt.values[cs::live::kSkatLoudness] = lt.minmaxScaling ? t[2] : -60.0f + 60.0f * t[2];
        lt.values[cs::live::kSkatCentroid] = lt.minmaxScaling ? t[3] : 200.0f + 8000.0f * t[3];
        lt.sequence = std::uint32_t(k + 1);

        std::size_t allocs = 0, locks = 0;
        Clock::time_point t0, t1;
        {
            cs::test::ScopedLockCheck lockCheck;
            cs::test::ScopedAllocationCheck allocCheck;
            t0 = Clock::now();
            for (int ch = 0; ch < channels; ++ch)
                std::fill(out[size_t(ch)], out[size_t(ch)] + block, 0.0f);
            engine.setLiveTarget(lt);
            spat.beginBlock(op, true, out.data(), channels, block);
            spat.setGrainGain(gain.data());
            engine.process(corpus.get(), sp, host, block);
            spat.endBlock();
            t1 = Clock::now();
            allocs = allocCheck.count();
            locks = lockCheck.count();
        }
        if (k < 8)
            continue; // riscaldamento
        r.allocations += allocs;
        r.locks += locks;
        meter.times.push_back(std::chrono::duration<double>(t1 - t0).count());
        for (int ch = 0; ch < channels; ++ch)
            meter.scan(out[size_t(ch)], block);
        const int grains = engine.activeGrains();
        meter.grainSum += grains;
        meter.maxGrains = std::max(meter.maxGrains, grains);
    }
    meter.finish(r);
    return r;
}

constexpr double kRates[] = { 44100.0, 48000.0, 96000.0 };
constexpr int kBlocks[] = { 16, 32, 64, 128, 256, 512, 1024, 2048, 4096 };
constexpr int kOctoCircular = 4; // "8.0 Front Pair (Circular)"

} // namespace

TEST_CASE_METHOD(JuceFixture, "Stress DSP: processore al carico massimo, tutte le frequenze e i blocchi",
                 "[stress][realtime]")
{
    // Il nome del layout dell'indice usato qui deve restare quello a 8 canali.
    REQUIRE(cs::findParam("SpeakerLayout")->choices[kOctoCircular] == "8.0 Front Pair (Circular)");
    std::printf("\nStress DSP: %.1f s per scenario, lock %s, soglia carico medio %.0f%% (%s)\n", stressSeconds(),
                cs::test::ScopedLockCheck::supported() ? "controllati" : "non controllati su questa piattaforma",
                100.0 * maxMeanLoad(), kTimingAsserted ? "Release: verificata" : "Debug: solo misurata");
    printHeader();
    for (double sr : kRates)
        for (int block : kBlocks)
            for (int channels : { 2, 8 })
            {
                auto r = runProcessor(sr, block, channels, channels == 8 ? kOctoCircular : 0, true);
                printResult(r);
                checkResult(r);
                allResults().push_back(r);
            }
    // Senza il thread che cambia il corpus: tempi non disturbati da un secondo thread che lavora.
    for (int block : { 16, 128, 512 })
    {
        auto r = runProcessor(48000.0, block, 8, kOctoCircular, false);
        printResult(r);
        checkResult(r);
        allResults().push_back(r);
    }
    writeCsv();
}

TEST_CASE("Stress DSP: Live Audio, un kNN e un trigger per blocco", "[stress][realtime][live]")
{
    printHeader();
    for (double sr : kRates)
        for (int block : kBlocks)
        {
            auto r = runLiveEngine(sr, block);
            printResult(r);
            checkResult(r);
            allResults().push_back(r);
        }
    writeCsv();
}

TEST_CASE("Stress DSP: il contatore di lock vede std::mutex", "[stress][realtime]")
{
    if (!cs::test::ScopedLockCheck::supported())
        SKIP("lock non controllabili su questa piattaforma");
    std::mutex m;
    std::size_t n = 0;
    {
        cs::test::ScopedLockCheck check;
        m.lock();
        m.unlock();
        n = check.count();
    }
    CHECK(n == 1);
}
