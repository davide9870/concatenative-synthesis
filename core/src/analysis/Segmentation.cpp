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

std::vector<Segment> gate(const GateParams& p, const FrameMatrix& fm, double durMs)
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
                open = true;
                segStart = lastOnset = t;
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

std::vector<Segment> onset(const OnsetParams& p, const FrameMatrix& fm, double durMs)
{
    std::vector<Segment> out;
    const int filt = std::max(1, p.filterSize);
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
            if (open)
                emit(out, segStart, t, p.minDurationMs);
            open = true;
            segStart = lastOnset = t;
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

std::vector<Segment> segmentFile(const SegmentationSettings& s, const FrameMatrix& frames, double durMs)
{
    if (durMs <= 0.0)
        return {};
    switch (s.mode)
    {
        case SegmentationMode::None: return { Segment { 0.0, durMs } };
        case SegmentationMode::Chop: return chop(s.chop, durMs);
        case SegmentationMode::Gate: return gate(s.gate, frames, durMs);
        case SegmentationMode::Onset: return onset(s.onset, frames, durMs);
    }
    return {};
}

} // namespace cs::analysis
