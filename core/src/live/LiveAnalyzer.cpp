#include "cs/live/LiveAnalyzer.h"

#include "cs/analysis/Descriptors.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace cs::live
{

static_assert(int(analysis::kFrameFrequency) == kLiveFrequency && int(analysis::kFrameEnergy) == kLiveEnergy
                  && int(analysis::kFramePeriodicity) == kLivePeriodicity && int(analysis::kFrameAC1) == kLiveAC1
                  && int(analysis::kFrameLoudness) == kLiveLoudness && int(analysis::kFrameCentroid) == kLiveCentroid
                  && int(analysis::kFrameSpread) == kLiveSpread,
              "le prime 7 colonne del FrameAnalyzer sono quelle di pipo descr");

namespace
{
constexpr int kMinWinSamples = 64;

// $1 $3 $5 $6 della patch: dalle 7 colonne alle 4 usate.
constexpr std::array<int, kNumLiveDescr> kDescrCols { kLiveFrequency, kLivePeriodicity, kLiveLoudness, kLiveCentroid };
// Posizione delle 4 colonne nel target a 8 colonne del corpus ("0 $1 0 $2 0 $3 $4 0").
constexpr std::array<int, kNumLiveDescr> kTargetCols { kSkatFrequency, kSkatPeriodicity, kSkatLoudness, kSkatCentroid };
constexpr float kScaleEpsilon = 0.000001f; // vexpr $f2 - $f1 + 0.000001
} // namespace

int LiveAnalysisConfig::winSizeSamples() const noexcept
{
    return std::max(kMinWinSamples, int(std::lround(winSizeMs * sampleRate / 1000.0)));
}

int LiveAnalysisConfig::hopSizeSamples() const noexcept
{
    return std::max(1, int(std::lround(hopSizeMs * sampleRate / 1000.0)));
}

std::array<float, kNumLiveDescr> audioTypeWeights(int audioType) noexcept
{
    switch (audioType)
    {
        case 0: return { 1.0f, 1.0f, 0.0f, 0.0f };     // Melodic
        case 2: return { 0.0f, 0.0f, 1.0f, 1.0f };     // Rhythmic
        default: return { 0.5f, 0.5f, 0.5f, 0.5f };    // Harmonic
    }
}

struct LiveAnalyzer::Engine
{
    explicit Engine(const LiveAnalysisConfig& c)
        : win(c.winSizeSamples()), hop(c.hopSizeSamples()), fa(makeSettings(c, win), c.sampleRate),
          hist(size_t(win), 0.0f), frame(size_t(win), 0.0f), out(size_t(analysis::kNumFrameCols), 0.0f)
    {
    }

    static analysis::AnalysisSettings makeSettings(const LiveAnalysisConfig& c, int win)
    {
        analysis::AnalysisSettings s;
        s.winSize = win;
        s.hopSize = std::max(1, c.hopSizeSamples());
        s.minFreq = 0.0;
        s.yinDownsampling = 1 << std::clamp(c.downsampling, 0, 3);
        s.yinThreshold = std::clamp(double(c.periodicityThresh), 0.0, 1.0);
        return s;
    }

    void reset() noexcept
    {
        std::fill(hist.begin(), hist.end(), 0.0f);
        pos = 0;
        sinceHop = 0;
    }

    // Accoda i campioni; per ogni frame completo chiama fn(colonne).
    template <typename Fn>
    void push(const float* x, int n, Fn&& fn) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            hist[size_t(pos)] = x[i];
            if (++pos == win)
                pos = 0;
            if (++sinceHop >= hop)
            {
                sinceHop = 0;
                // Ultimi win campioni in ordine cronologico.
                const size_t p = size_t(pos);
                std::copy(hist.begin() + long(p), hist.end(), frame.begin());
                std::copy(hist.begin(), hist.begin() + long(p), frame.begin() + long(hist.size() - p));
                fa.analyze(frame.data(), out.data());
                fn(out.data());
            }
        }
    }

    int win, hop;
    analysis::FrameAnalyzer fa;
    std::vector<float> hist, frame, out;
    int pos = 0, sinceHop = 0;
};

LiveAnalyzer::LiveAnalyzer()
    : calibBuf(std::make_unique<std::array<std::array<float, kNumLiveCols>, kCalibrationFrames>>())
{
    for (auto& v : displayValues)
        v.store(0.0f);
    for (auto& v : calibMin)
        v.store(0.0f);
    for (auto& v : calibMax)
        v.store(0.0f);
}

LiveAnalyzer::~LiveAnalyzer()
{
    delete current;
    delete pending.exchange(nullptr);
    delete retired.exchange(nullptr);
}

void LiveAnalyzer::configure(const LiveAnalysisConfig& config)
{
    requested = config;
    collectGarbage();
    delete pending.exchange(new Engine(config), std::memory_order_acq_rel);
}

void LiveAnalyzer::collectGarbage()
{
    delete retired.exchange(nullptr, std::memory_order_acq_rel);
}

std::array<float, kNumLiveDescr> LiveAnalyzer::display() const noexcept
{
    std::array<float, kNumLiveDescr> d {};
    for (int i = 0; i < kNumLiveDescr; ++i)
        d[size_t(i)] = displayValues[size_t(i)].load(std::memory_order_relaxed);
    return d;
}

LiveCalibration LiveAnalyzer::calibration() const noexcept
{
    LiveCalibration c;
    c.calibrated = calibrated.load(std::memory_order_acquire);
    for (int i = 0; i < kNumLiveDescr; ++i)
    {
        c.min[size_t(i)] = calibMin[size_t(i)].load(std::memory_order_relaxed);
        c.max[size_t(i)] = calibMax[size_t(i)].load(std::memory_order_relaxed);
    }
    return c;
}

void LiveAnalyzer::setCalibration(const LiveCalibration& c) noexcept
{
    for (int i = 0; i < kNumLiveDescr; ++i)
    {
        calibMin[size_t(i)].store(c.min[size_t(i)], std::memory_order_relaxed);
        calibMax[size_t(i)].store(c.max[size_t(i)], std::memory_order_relaxed);
    }
    calibrated.store(c.calibrated, std::memory_order_release);
}

void LiveAnalyzer::finishCalibration() noexcept
{
    // getmax, getmin sul track: min e max per colonna dei frame registrati.
    if (calibCount > 0)
    {
        std::array<float, kNumLiveDescr> lo {}, hi {};
        lo.fill(1e30f);
        hi.fill(-1e30f);
        for (int f = 0; f < calibCount; ++f)
        {
            const auto& row = (*calibBuf)[size_t(f)];
            for (int d = 0; d < kNumLiveDescr; ++d)
            {
                lo[size_t(d)] = std::min(lo[size_t(d)], row[size_t(kDescrCols[size_t(d)])]);
                hi[size_t(d)] = std::max(hi[size_t(d)], row[size_t(kDescrCols[size_t(d)])]);
            }
        }
        for (int d = 0; d < kNumLiveDescr; ++d)
        {
            calibMin[size_t(d)].store(lo[size_t(d)], std::memory_order_relaxed);
            calibMax[size_t(d)].store(hi[size_t(d)], std::memory_order_relaxed);
        }
        calibrated.store(true, std::memory_order_release);
    }
    // Nessun frame registrato (es. Calibrate in XY Control, dove pipo~ è spento): la patch
    // segnerebbe comunque "calibrato" con i min/max precedenti; qui si lascia la calibrazione
    // com'era. Da verificare in Max.
}

void LiveAnalyzer::onFrame(const float* cols) noexcept
{
    ++frameCount;

    // Calibrazione: frame grezzi, prima di zl change.
    if (wasCalibrating)
    {
        auto& row = (*calibBuf)[size_t(calibPos)];
        std::copy_n(cols, kNumLiveCols, row.begin());
        calibPos = (calibPos + 1) % kCalibrationFrames;
        calibCount = std::min(calibCount + 1, kCalibrationFrames);
    }

    // zl change
    if (haveLast && std::equal(cols, cols + kNumLiveCols, lastFrame.begin()))
        return;
    std::copy_n(cols, kNumLiveCols, lastFrame.begin());
    haveLast = true;

    // Target: grezzo o scalato con la calibrazione (p scale).
    const bool cal = calibrated.load(std::memory_order_acquire);
    currentTarget.values.fill(0.0f);
    for (int d = 0; d < kNumLiveDescr; ++d)
    {
        float v = cols[kDescrCols[size_t(d)]];
        if (cal)
        {
            const float lo = calibMin[size_t(d)].load(std::memory_order_relaxed);
            const float hi = calibMax[size_t(d)].load(std::memory_order_relaxed);
            v = (v - lo) / (hi - lo + kScaleEpsilon);
        }
        currentTarget.values[size_t(kTargetCols[size_t(d)])] = v;
    }
    ++currentTarget.sequence;

    // Display: pipo median @median.size 3 (sui frame dopo zl change).
    auto& slot = medianHist[size_t(medianPos)];
    for (int d = 0; d < kNumLiveDescr; ++d)
        slot[size_t(d)] = cols[kDescrCols[size_t(d)]];
    medianPos = (medianPos + 1) % kMedianSize;
    medianCount = std::min(medianCount + 1, kMedianSize);
    for (int d = 0; d < kNumLiveDescr; ++d)
    {
        // Mediana di 1, 2 o 3 valori (con 2 valori il maggiore, come l'elemento centrale ordinato).
        const float a = medianHist[0][size_t(d)];
        const float b = medianHist[1][size_t(d)];
        const float c = medianHist[2][size_t(d)];
        float m;
        if (medianCount == 1)
            m = a;
        else if (medianCount == 2)
            m = std::max(a, b);
        else
            m = std::max(std::min(a, b), std::min(std::max(a, b), c));
        displayValues[size_t(d)].store(m, std::memory_order_relaxed);
    }
}

void LiveAnalyzer::process(const float* mono, int numSamples, const LiveControls& controls) noexcept
{
    // Configurazione nuova: si scambia solo se quella vecchia è già stata liberata.
    if (retired.load(std::memory_order_acquire) == nullptr)
    {
        if (Engine* next = pending.exchange(nullptr, std::memory_order_acq_rel))
        {
            retired.store(current, std::memory_order_release);
            current = next;
            current->reset();
        }
    }

    // R della calibrazione: ferma la registrazione e torna alla mappatura diretta.
    if (resetRequest.exchange(false, std::memory_order_acq_rel))
    {
        calibrated.store(false, std::memory_order_release);
        wasCalibrating = false;
        recording.store(false, std::memory_order_relaxed);
        calibCount = calibPos = 0;
    }

    // Calibrate: on -> registra da capo; off -> min/max e "scaling minmax".
    if (controls.calibrate != wasCalibrating)
    {
        wasCalibrating = controls.calibrate;
        recording.store(wasCalibrating, std::memory_order_relaxed);
        if (wasCalibrating)
            calibCount = calibPos = 0;
        else
            finishCalibration();
    }

    // pipo~ @active: riparte da una finestra vuota a ogni attivazione.
    if (controls.enabled && !wasEnabled && current != nullptr)
        current->reset();
    wasEnabled = controls.enabled;

    // Pesi: "weights 0 $1 0 $2 0 $3 $4 0", sempre aggiornati.
    currentTarget.weights.fill(0.0f);
    for (int d = 0; d < kNumLiveDescr; ++d)
        currentTarget.weights[size_t(kTargetCols[size_t(d)])] = std::clamp(controls.weights[size_t(d)], 0.0f, 1.0f);
    currentTarget.minmaxScaling = calibrated.load(std::memory_order_acquire);
    currentTarget.active = controls.enabled;

    if (!controls.enabled || current == nullptr || mono == nullptr)
        return;

    current->push(mono, numSamples, [this](const float* cols) { onFrame(cols); });
}

} // namespace cs::live
