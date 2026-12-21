#include "cs/analysis/Segmentation.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace cs::analysis
{

AnalysisSettings SegmentationSettings::analysisSettings(AnalysisSettings base) const
{
    // SKataRT, finestra None: "chop size 0, can use large hopsize of 1024".
    if (mode == SegmentationMode::None)
        base.hopSize = base.hopSizeNone;
    return base;
}

SegmentationSettings SegmentationSettings::fromParams(const std::function<float(std::string_view)>& get)
{
    SegmentationSettings s;
    s.mode = SegmentationMode(std::clamp(int(std::lround(get("AnalyzeSelection"))), 0, 3));

    s.chop.sizeMs = get("ChopSegmentDuration");
    s.chop.offsetMs = get("ChopOffsetThreshold");

    s.gate.onThresholdDb = get("GateOnsetThreshold");
    s.gate.offThresholdDb = get("GateOffsetThreshold");
    s.gate.minDurationMs = get("GateDurationThreshold");
    s.gate.minIntervalMs = get("GateMinimumOnsetInterval");
    s.gate.maxDurationMs = get("GateMaximumSegmentDuration");

    s.onset.thresholdDb = get("OnsetOnsetThreshold");
    s.onset.filterSize = int(std::lround(get("OnsetMedianFilterSize")));
    s.onset.offThresholdDb = get("OnsetOffsetThreshold");
    s.onset.minDurationMs = get("OnsetDurationThreshold");
    s.onset.minIntervalMs = get("OnsetMinimumOnsetInterval");
    s.onset.maxDurationMs = get("OnsetMaximumSegmentDuration");
    s.onset.startIsOnset = get("OnsetMarkStartOfBuffer") >= 0.5f;
    s.onset.odfMode = OdfMode(std::clamp(int(std::lround(get("OnsetDetectionCalculationMode"))), 0, 2));
    {
        static const int windows[] = { 0, 256, 512, 1024 };
        s.onset.detectionWindow = windows[std::clamp(int(std::lround(get("OnsetDetectionWindow"))), 0, 3)];
        s.onset.refine = get("OnsetRefinement") >= 0.5f;
        s.gate.detectionWindow = windows[std::clamp(int(std::lround(get("GateDetectionWindow"))), 0, 3)];
        s.gate.refine = get("GateRefinement") >= 0.5f;
        s.preRollMs = get("SegmentPreRoll");
    }
    return s;
}

double median(std::vector<double> v)
{
    if (v.empty())
        return 0.0;
    const size_t mid = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + std::ptrdiff_t(mid), v.end());
    double m = v[mid];
    if (v.size() % 2 == 0)
    {
        const double lo = *std::max_element(v.begin(), v.begin() + std::ptrdiff_t(mid));
        m = 0.5 * (m + lo);
    }
    return m;
}

namespace
{

std::vector<Segment> chop(const ChopParams& p, double durMs)
{
    std::vector<Segment> out;
    const double start = std::max(0.0, p.offsetMs);
    if (start >= durMs)
        return out;
    if (p.sizeMs <= 0.0)
    {
        out.push_back({ start, durMs });
        return out;
    }
    for (int k = 0;; ++k)
    {
        const double s = start + k * p.sizeMs;
        if (s >= durMs - 1e-9)
            break;
        out.push_back({ s, std::min(durMs, s + p.sizeMs) });
    }
    return out;
}

// Chiude un segmento se rispetta la durata minima ("Only segments longer than this threshold are kept").
void emit(std::vector<Segment>& out, double s, double e, double minDurMs)
{
    if (e > s && e - s >= minDurMs)
        out.push_back({ s, e });
}

// Affina l'istante d'onset t (ms) con l'inviluppo d'energia nel tempo (finestra 64, passo 16
// campioni): livello di riferimento = 10° percentile dell'inviluppo in [t - win, t + win] (il
// fondo prima dell'attacco, anche se la finestra d'analisi contiene già parte della nota);
// l'onset affinato è il primo istante in [t, t + win] in cui l'inviluppo supera il riferimento
// di thresholdDb.
double refineOnset(double thresholdDb, const SignalContext& sig, double tMs, int win, double minTMs)
{
    const auto& x = *sig.mono;
    const double sr = sig.sampleRate;
    constexpr int kEnvWin = 64, kEnvHop = 16;
    const long long n = (long long)x.size();
    const long long t0 = std::clamp((long long)std::llround(tMs * sr / 1000.0), 0LL, n);
    const long long a = std::max(0LL, t0 - win);
    const long long b = std::min(n, t0 + win);

    auto envDb = [&](long long start) {
        double e = 0.0;
        const long long end = std::min(n, start + kEnvWin);
        for (long long i = std::max(0LL, start); i < end; ++i)
            e += double(x[size_t(i)]) * x[size_t(i)];
        e /= kEnvWin;
        return e > 0.0 ? std::max(sig.loudnessFloorDb, 10.0 * std::log10(e)) : sig.loudnessFloorDb;
    };

    std::vector<double> levels;
    for (long long i = a; i + kEnvWin <= b; i += kEnvHop)
        levels.push_back(envDb(i));
    if (levels.empty())
        return tMs;
    std::sort(levels.begin(), levels.end());
    const double ref = levels[levels.size() / 10];
    for (long long i = t0; i < b; i += kEnvHop)
        if (envDb(i) > ref + thresholdDb)
        {
            const double refined = 1000.0 * double(i) / sr;
            return std::max(minTMs, refined);
        }
    return tMs;
}

std::vector<Segment> gate(const GateParams& p, const FrameMatrix& fm, double durMs, const SignalContext* sig,
                          int refineWindow, double preRollMs)
{
    std::vector<Segment> out;
    bool open = false;
    double segStart = 0.0;
    double lastOnset = -std::numeric_limits<double>::infinity();

    for (int f = 0; f < fm.numFrames(); ++f)
    {
        const double t = fm.frameTimeMs(f);
        if (t >= durMs)
            break;
        const double l = fm.at(f, kFrameLoudness);
        if (!open)
        {
            if (l >= p.onThresholdDb && t - lastOnset >= p.minIntervalMs)
            {
                double tOn = t;
                if (p.refine && sig != nullptr && sig->mono != nullptr)
                {
                    // Soglia relativa fissa: la soglia del gate è assoluta e non adatta all'inviluppo a 64 campioni.
                    tOn = refineOnset(6.0, *sig, t, refineWindow, 0.0);
                    tOn = std::max(0.0, tOn - preRollMs);
                }
                open = true;
                segStart = tOn;
                lastOnset = t;
            }
        }
        else if (l < p.offThresholdDb) // isteresi: si richiude solo sotto la soglia bassa
        {
            emit(out, segStart, t, p.minDurationMs);
            open = false;
        }
        else if (p.maxDurationMs > 0.0 && t - segStart >= p.maxDurationMs)
        {
            emit(out, segStart, t, p.minDurationMs);
            segStart = lastOnset = t;
        }
    }
    if (open)
        emit(out, segStart, durMs, p.minDurationMs);
    return out;
}

double odf(OdfMode mode, double v)
{
    // Una sola colonna (Loudness): Mean = valore, Square = quadrato, RMS = radice del quadrato.
    switch (mode)
    {
        case OdfMode::Mean: return v;
        case OdfMode::Square: return v * v;
        case OdfMode::Rms: return std::abs(v);
    }
    return v;
}

std::vector<Segment> onset(const OnsetParams& p, const FrameMatrix& fm, double durMs, const SignalContext* sig,
                           int refineWindow, int filterFrames, double preRollMs)
{
    std::vector<Segment> out;
    const int filt = std::max(1, filterFrames);
    std::vector<double> history;
    history.reserve(size_t(filt));
    std::vector<double> window;

    bool open = false;
    double segStart = 0.0;
    double lastOnset = -std::numeric_limits<double>::infinity();

    if (p.startIsOnset)
    {
        open = true;
        segStart = lastOnset = 0.0;
    }

    for (int f = 0; f < fm.numFrames(); ++f)
    {
        const double t = fm.frameTimeMs(f);
        if (t >= durMs)
            break;
        const double l = fm.at(f, kFrameLoudness);
        const double o = odf(p.odfMode, l);

        // Onset: ODF sopra la mediana degli ultimi filterSize frame (precedenti) di almeno la soglia.
        bool isOnset = false;
        if (!history.empty())
        {
            window.assign(history.begin(), history.end());
            isOnset = o - median(window) > p.thresholdDb;
        }
        isOnset = isOnset && l >= p.offThresholdDb && t - lastOnset >= p.minIntervalMs;

        if (isOnset)
        {
            double tOn = t;
            if (p.refine && sig != nullptr && sig->mono != nullptr)
                {
                tOn = refineOnset(p.thresholdDb, *sig, t, refineWindow, open ? segStart + 1.0 : 0.0);
                tOn = std::max(open ? segStart + 1.0 : 0.0, tOn - preRollMs);
            }
            if (open)
                emit(out, segStart, tOn, p.minDurationMs);
            open = true;
            segStart = tOn;
            lastOnset = t;
        }
        else if (open && l < p.offThresholdDb)
        {
            emit(out, segStart, t, p.minDurationMs);
            open = false;
        }
        else if (open && p.maxDurationMs > 0.0 && t - segStart >= p.maxDurationMs)
        {
            emit(out, segStart, t, p.minDurationMs);
            segStart = t;
        }

        if (int(history.size()) == filt)
            history.erase(history.begin());
        history.push_back(o);
    }
    if (open)
        emit(out, segStart, durMs, p.minDurationMs);
    return out;
}

} // namespace

std::vector<Segment> segmentFile(const SegmentationSettings& s, const FrameMatrix& frames, double durMs,
                                 const SignalContext* sig)
{
    if (durMs <= 0.0)
        return {};
    switch (s.mode)
    {
        case SegmentationMode::None: return { Segment { 0.0, durMs } };
        case SegmentationMode::Chop: return chop(s.chop, durMs);
        case SegmentationMode::Gate:
        {
            const auto& g = s.gate;
            const bool haveSignal = sig != nullptr && sig->mono != nullptr && sig->sampleRate > 0.0;
            if (haveSignal && g.detectionWindow > 0)
            {
                const int hop = std::max(1, g.detectionWindow / 8);
                const auto shortFrames = analyzeLoudness(*sig->mono, sig->sampleRate, g.detectionWindow, hop,
                                                         sig->frameTimeAtCentre, sig->loudnessFloorDb);
                return gate(g, shortFrames, durMs, sig, g.detectionWindow, s.preRollMs);
            }
            return gate(g, frames, durMs, sig, frames.winSize > 0 ? frames.winSize : 2048, s.preRollMs);
        }
        case SegmentationMode::Onset:
        {
            const auto& o = s.onset;
            const bool haveSignal = sig != nullptr && sig->mono != nullptr && sig->sampleRate > 0.0;
            if (haveSignal && o.detectionWindow > 0)
            {
                // Loudness su finestra corta; la memoria della mediana resta la stessa in ms.
                const int hop = std::max(1, o.detectionWindow / 8);
                const auto shortFrames = analyzeLoudness(*sig->mono, sig->sampleRate, o.detectionWindow, hop,
                                                         sig->frameTimeAtCentre, sig->loudnessFloorDb);
                const double ratio = frames.hopSize > 0 ? double(frames.hopSize) / hop : 1.0;
                const int filt = std::max(1, int(std::lround(o.filterSize * ratio)));
                return onset(o, shortFrames, durMs, sig, o.detectionWindow, filt, s.preRollMs);
            }
            return onset(o, frames, durMs, sig, frames.winSize > 0 ? frames.winSize : 2048, o.filterSize, s.preRollMs);
        }
    }
    return {};
}

} // namespace cs::analysis
