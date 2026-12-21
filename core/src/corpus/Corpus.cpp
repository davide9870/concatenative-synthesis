#include "cs/corpus/Corpus.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>

namespace cs
{

using namespace analysis;

std::string CorpusVoice::name() const
{
    return files.empty() ? std::string() : files.front()->name;
}

void Corpus::importFiles(int v, std::vector<std::shared_ptr<const CorpusFile>> files, ImportMode mode)
{
    auto& voice = voices.at(size_t(v));
    if (mode == ImportMode::Replace)
        clearVoice(v);
    for (auto& f : files)
        voice.files.push_back(std::move(f));
    voice.analyzed = false;
}

void Corpus::clearVoice(int v)
{
    voices.at(size_t(v)) = CorpusVoice {};
}

void Corpus::clear()
{
    for (auto& voice : voices)
        voice = CorpusVoice {};
}

namespace
{

long long msToSample(double ms, double sr, long long maxLen)
{
    return std::clamp((long long)std::llround(ms * sr / 1000.0), 0LL, maxLen);
}

} // namespace

bool Corpus::analyzeVoice(int v, const SegmentationSettings& seg, const AnalysisSettings& base,
                          AnalysisProgress* progress)
{
    auto& voice = voices.at(size_t(v));
    const AnalysisSettings as = seg.analysisSettings(base);
    const std::atomic<bool>* abort = progress ? &progress->abort : nullptr;

    // Peso di ogni file nella barra di avanzamento: la sua durata.
    double total = 0.0, done = 0.0;
    for (const auto& f : voice.files)
        total += double(f->numSamples());
    total = std::max(total, 1.0);

    std::vector<CorpusUnit> units;
    for (int fi = 0; fi < int(voice.files.size()); ++fi)
    {
        const auto& file = *voice.files[size_t(fi)];
        const double weight = double(file.numSamples()) / total;
        ProgressFn pf;
        if (progress)
            pf = [progress, done, weight](double x) { progress->fraction.store(done + weight * x); };

        const auto mono = mixToMono(file.channels);
        const auto frames = analyzeFrames(mono, sampleRate, as, pf, abort);
        if (abort && abort->load())
            return false;

        const double durMs = 1000.0 * double(file.numSamples()) / sampleRate;
        SignalContext sig;
        sig.mono = &mono;
        sig.sampleRate = sampleRate;
        sig.frameTimeAtCentre = as.frameTimeAtCentre;
        sig.loudnessFloorDb = as.loudnessFloorDb;
        const auto segments = segmentFile(seg, frames, durMs, &sig);
        for (int si = 0; si < int(segments.size()); ++si)
        {
            CorpusUnit u;
            u.voice = v;
            u.fileIndex = fi;
            u.unitIndex = si;
            u.startMs = segments[size_t(si)].startMs;
            u.endMs = segments[size_t(si)].endMs;
            u.beginSample = msToSample(u.startMs, sampleRate, file.numSamples());
            u.endSample = msToSample(u.endMs, sampleRate, file.numSamples());
            u.descr = segmentDescriptors(frames, segments[size_t(si)], v, si, as);
            units.push_back(u);
        }
        done += weight;
    }

    voice.units = std::move(units);
    voice.segmentation = seg;
    voice.analysis = base;
    voice.analyzed = true;
    if (progress)
        progress->fraction.store(1.0);
    return true;
}

void Corpus::reanalyzeUnits(int v)
{
    auto& voice = voices.at(size_t(v));
    const AnalysisSettings as = voice.segmentation.analysisSettings(voice.analysis);
    for (int fi = 0; fi < int(voice.files.size()); ++fi)
    {
        const auto& file = *voice.files[size_t(fi)];
        const auto frames = analyzeFrames(mixToMono(file.channels), sampleRate, as);
        for (auto& u : voice.units)
            if (u.fileIndex == fi)
            {
                u.beginSample = msToSample(u.startMs, sampleRate, file.numSamples());
                u.endSample = msToSample(u.endMs, sampleRate, file.numSamples());
                u.descr = segmentDescriptors(frames, { u.startMs, u.endMs }, v, u.unitIndex, as);
            }
    }
}

long long Corpus::nearestZeroCrossing(const CorpusFile& f, long long sample, long long maxDistance)
{
    const long long n = f.numSamples();
    if (n < 2)
        return std::clamp(sample, 0LL, n);
    auto mono = [&](long long i) {
        float s = 0.0f;
        for (const auto& ch : f.channels)
            s += ch[size_t(i)];
        return s;
    };
    // Un passaggio fra i e i+1 (cambio di segno o campione nullo): si prende il campione più vicino a zero.
    for (long long d = 0; d <= maxDistance; ++d)
        for (const long long i : { sample - d, sample + d })
        {
            if (i < 0 || i + 1 >= n)
                continue;
            const float a = mono(i), b = mono(i + 1);
            if (a == 0.0f)
                return i;
            if ((a < 0.0f) != (b < 0.0f))
                return std::abs(a) <= std::abs(b) ? i : i + 1;
        }
    return std::clamp(sample, 0LL, n);
}

bool Corpus::editUnit(int v, int index, const UnitEdit& e, bool snapToZero)
{
    auto& voice = voices.at(size_t(v));
    if (index < 0 || index >= int(voice.units.size()))
        return false;
    auto& u = voice.units[size_t(index)];
    u.active = e.active;
    u.gainDb = e.gainDb;
    u.transpSt = e.transpSt;
    if (u.fileIndex < 0 || u.fileIndex >= int(voice.files.size()))
        return true;

    const auto& file = *voice.files[size_t(u.fileIndex)];
    const long long n = file.numSamples();
    long long b = msToSample(e.startMs, sampleRate, n);
    long long en = msToSample(e.endMs, sampleRate, n);
    if (snapToZero)
    {
        const auto maxD = (long long)std::llround(0.005 * sampleRate);
        b = nearestZeroCrossing(file, b, maxD);
        en = nearestZeroCrossing(file, en, maxD);
    }
    b = std::clamp(b, 0LL, std::max(0LL, n - 1));
    en = std::clamp(en, b + 1, std::max(b + 1, n));
    if (b == u.beginSample && en == u.endSample)
        return true;

    u.beginSample = b;
    u.endSample = en;
    u.startMs = 1000.0 * double(b) / sampleRate;
    u.endMs = 1000.0 * double(en) / sampleRate;
    const AnalysisSettings as = voice.segmentation.analysisSettings(voice.analysis);
    const auto frames = analyzeFrames(mixToMono(file.channels), sampleRate, as);
    u.descr = segmentDescriptors(frames, { u.startMs, u.endMs }, v, u.unitIndex, as);
    return true;
}

int Corpus::numUnits() const
{
    int n = 0;
    for (const auto& v : voices)
        n += int(v.units.size());
    return n;
}

int Corpus::numFiles() const
{
    int n = 0;
    for (const auto& v : voices)
        n += int(v.files.size());
    return n;
}

// ------------------------------------------------------------------------- JSON
//
// {
//   "1": { "filepath": "...", "filename": "...",
//          "0": [active, gainDb, transpSt, startMs, Duration, FrequencyMean, EnergyMean,
//                PeriodicityMean, AC1Mean, LoudnessMean, CentroidMean, SpreadMean], "1": [...], ... },
//   "2": { ... },
//   "cs": { "version": 1, "sampleRate": ..., "segmentation": {...}, "columns": [...],
//           "units": [[fileIndex, unitIndex, startMs, endMs, <16 descrittori>], ...] }
// }
// Le chiavi numeriche (buffer da 1, segmenti da 0) imitano il dict di Skat.MubuToDict.js.

namespace
{

json::Value segmentationToJson(const SegmentationSettings& s)
{
    auto j = json::Value::object();
    static const char* modes[] = { "None", "Chop", "Gate", "Onset" };
    j.set("mode", modes[int(s.mode)]);
    auto c = json::Value::object();
    c.set("ChopSegmentDuration", s.chop.sizeMs);
    c.set("ChopOffsetThreshold", s.chop.offsetMs);
    c.set("GateOnsetThreshold", s.gate.onThresholdDb);
    c.set("GateOffsetThreshold", s.gate.offThresholdDb);
    c.set("GateDurationThreshold", s.gate.minDurationMs);
    c.set("GateMinimumOnsetInterval", s.gate.minIntervalMs);
    c.set("GateMaximumSegmentDuration", s.gate.maxDurationMs);
    c.set("OnsetOnsetThreshold", s.onset.thresholdDb);
    c.set("OnsetMedianFilterSize", s.onset.filterSize);
    c.set("OnsetOffsetThreshold", s.onset.offThresholdDb);
    c.set("OnsetDurationThreshold", s.onset.minDurationMs);
    c.set("OnsetMinimumOnsetInterval", s.onset.minIntervalMs);
    c.set("OnsetMaximumSegmentDuration", s.onset.maxDurationMs);
    c.set("OnsetMarkStartOfBuffer", s.onset.startIsOnset);
    c.set("OnsetDetectionCalculationMode", int(s.onset.odfMode));
    c.set("OnsetDetectionWindow", s.onset.detectionWindow == 0 ? 0 : s.onset.detectionWindow == 256 ? 1 : s.onset.detectionWindow == 512 ? 2 : 3);
    c.set("OnsetRefinement", s.onset.refine);
    c.set("GateDetectionWindow", s.gate.detectionWindow == 0 ? 0 : s.gate.detectionWindow == 256 ? 1 : s.gate.detectionWindow == 512 ? 2 : 3);
    c.set("GateRefinement", s.gate.refine);
    c.set("SegmentPreRoll", s.preRollMs);
    j.set("params", std::move(c));
    return j;
}

SegmentationSettings segmentationFromJson(const json::Value& j)
{
    SegmentationSettings s;
    const std::string mode = j.find("mode") ? j.find("mode")->asString() : "Chop";
    const char* modes[] = { "None", "Chop", "Gate", "Onset" };
    for (int i = 0; i < 4; ++i)
        if (mode == modes[i])
            s.mode = SegmentationMode(i);

    if (const auto* p = j.find("params"))
    {
        auto get = [p](std::string_view id) -> float {
            if (const auto* v = p->find(id))
                return float(v->asNumber());
            const auto* spec = findParam(id);
            return spec ? spec->def : 0.0f;
        };
        const auto mode0 = s.mode;
        s = SegmentationSettings::fromParams([&](std::string_view id) {
            return id == "AnalyzeSelection" ? float(int(mode0)) : get(id);
        });
    }
    return s;
}

json::Value analysisToJson(const AnalysisSettings& a)
{
    auto j = json::Value::object();
    j.set("winSize", a.winSize);
    j.set("hopSize", a.hopSize);
    j.set("hopSizeNone", a.hopSizeNone);
    j.set("fftSize", a.fftSize);
    j.set("frameTimeAtCentre", a.frameTimeAtCentre);
    j.set("robustStats", a.robustStats);
    j.set("robustDropDb", a.robustDropDb);
    j.set("minFreq", a.minFreq);
    j.set("yinDownsampling", a.yinDownsampling);
    j.set("yinThreshold", a.yinThreshold);
    j.set("loudnessFloorDb", a.loudnessFloorDb);
    j.set("midBandLowHz", a.midBandLowHz);
    j.set("midBandHighHz", a.midBandHighHz);
    j.set("highBandLowHz", a.highBandLowHz);
    j.set("highBandHighHz", a.highBandHighHz);
    j.set("flatnessLowBin", a.flatnessLowBin);
    j.set("flatnessHighBin", a.flatnessHighBin);
    return j;
}

AnalysisSettings analysisFromJson(const json::Value& j)
{
    AnalysisSettings a;
    auto num = [&j](const char* k, double def) { return j.find(k) ? j.find(k)->asNumber(def) : def; };
    a.winSize = int(num("winSize", a.winSize));
    a.hopSize = int(num("hopSize", a.hopSize));
    a.hopSizeNone = int(num("hopSizeNone", a.hopSizeNone));
    a.fftSize = int(num("fftSize", a.fftSize));
    a.frameTimeAtCentre = num("frameTimeAtCentre", a.frameTimeAtCentre) != 0.0;
    a.robustStats = num("robustStats", a.robustStats) != 0.0;
    a.robustDropDb = num("robustDropDb", a.robustDropDb);
    a.minFreq = num("minFreq", a.minFreq);
    a.yinDownsampling = int(num("yinDownsampling", a.yinDownsampling));
    a.yinThreshold = num("yinThreshold", a.yinThreshold);
    a.loudnessFloorDb = num("loudnessFloorDb", a.loudnessFloorDb);
    a.midBandLowHz = num("midBandLowHz", a.midBandLowHz);
    a.midBandHighHz = num("midBandHighHz", a.midBandHighHz);
    a.highBandLowHz = num("highBandLowHz", a.highBandLowHz);
    a.highBandHighHz = num("highBandHighHz", a.highBandHighHz);
    a.flatnessLowBin = int(num("flatnessLowBin", a.flatnessLowBin));
    a.flatnessHighBin = int(num("flatnessHighBin", a.flatnessHighBin));
    return a;
}

bool isIndexKey(const std::string& k)
{
    return !k.empty() && std::all_of(k.begin(), k.end(), [](char c) { return c >= '0' && c <= '9'; });
}

} // namespace

json::Value Corpus::voiceToJson(int v) const
{
    const auto& voice = voices.at(size_t(v));
    auto root = json::Value::object();

    for (int fi = 0; fi < int(voice.files.size()); ++fi)
    {
        const auto& f = *voice.files[size_t(fi)];
        auto buf = json::Value::object();
        buf.set("filepath", f.path);
        buf.set("filename", f.name);
        for (const auto& u : voice.units)
        {
            if (u.fileIndex != fi)
                continue;
            auto seg = json::Value::array();
            seg.push(u.active ? 1 : 0);
            seg.push(double(u.gainDb));
            seg.push(double(u.transpSt));
            seg.push(u.startMs);
            for (int c : skatartColumns())
                seg.push(double(u.descr[size_t(c)]));
            buf.set(std::to_string(u.unitIndex), std::move(seg));
        }
        root.set(std::to_string(fi + 1), std::move(buf));
    }

    auto ext = json::Value::object();
    ext.set("version", 1);
    ext.set("sampleRate", sampleRate);
    ext.set("analyzed", voice.analyzed);
    ext.set("segmentation", segmentationToJson(voice.segmentation));
    ext.set("analysis", analysisToJson(voice.analysis));
    auto cols = json::Value::array();
    for (const auto& n : descriptorNames())
        cols.push(n);
    ext.set("columns", std::move(cols));
    auto units = json::Value::array();
    for (const auto& u : voice.units)
    {
        auto row = json::Value::array();
        row.push(u.fileIndex);
        row.push(u.unitIndex);
        row.push(u.startMs);
        row.push(u.endMs);
        for (float d : u.descr)
            row.push(double(d));
        units.push(std::move(row));
    }
    ext.set("units", std::move(units));
    root.set("cs", std::move(ext));
    return root;
}

std::vector<std::string> Corpus::filePathsInJson(const json::Value& j)
{
    std::map<long, std::string> byIndex;
    for (const auto& [k, val] : j.asObject())
        if (isIndexKey(k) && val.isObject())
            byIndex[std::strtol(k.c_str(), nullptr, 10)] = val.find("filepath") ? val.find("filepath")->asString() : "";
    std::vector<std::string> out;
    for (auto& [i, p] : byIndex)
        out.push_back(p);
    return out;
}

bool Corpus::voiceFromJson(int v, const json::Value& j, std::string* error)
{
    auto fail = [error](const char* what) {
        if (error)
            *error = what;
        return false;
    };
    if (!j.isObject())
        return fail("voice JSON is not an object");

    auto& voice = voices.at(size_t(v));

    // Buffer in ordine di indice; i file della voce devono corrispondere.
    std::map<long, const json::Value*> buffers;
    for (const auto& [k, val] : j.asObject())
        if (isIndexKey(k) && val.isObject())
            buffers[std::strtol(k.c_str(), nullptr, 10)] = &val;
    if (buffers.size() != voice.files.size())
        return fail("number of files in JSON does not match the loaded files");

    std::vector<CorpusUnit> units;
    const json::Value* ext = j.find("cs");
    bool haveDescr = false;
    if (ext != nullptr && ext->find("units") != nullptr)
    {
        haveDescr = ext->find("analyzed") == nullptr || ext->find("analyzed")->asBool();
        for (const auto& row : ext->find("units")->asArray())
        {
            const auto& r = row.asArray();
            if (r.size() < 4 + size_t(kNumUnitCols))
                return fail("bad unit row");
            CorpusUnit u;
            u.voice = v;
            u.fileIndex = int(r[0].asNumber());
            u.unitIndex = int(r[1].asNumber());
            u.startMs = r[2].asNumber();
            u.endMs = r[3].asNumber();
            for (int c = 0; c < kNumUnitCols; ++c)
                u.descr[size_t(c)] = float(r[4 + size_t(c)].asNumber());
            u.descr[kUnitVoice] = float(v);
            if (u.fileIndex < 0 || u.fileIndex >= int(voice.files.size()))
                return fail("unit refers to a missing file");
            units.push_back(u);
        }
        if (const auto* s = ext->find("segmentation"))
            voice.segmentation = segmentationFromJson(*s);
        if (const auto* a = ext->find("analysis"))
            voice.analysis = analysisFromJson(*a);
    }
    else
    {
        // Solo il dict di SKataRT: inizio e durata dei segmenti, descrittori da ricalcolare.
        int fi = 0;
        for (const auto& [idx, buf] : buffers)
        {
            for (const auto& [k, seg] : buf->asObject())
            {
                if (!isIndexKey(k) || !seg.isArray() || seg.asArray().size() < 5)
                    continue;
                const auto& a = seg.asArray();
                CorpusUnit u;
                u.voice = v;
                u.fileIndex = fi;
                u.unitIndex = int(std::strtol(k.c_str(), nullptr, 10));
                u.startMs = a[3].asNumber();
                u.endMs = u.startMs + a[4].asNumber();
                units.push_back(u);
            }
            ++fi;
        }
    }

    // Valori di Edit (attivo, gain, transp) dal dict.
    int fi = 0;
    for (const auto& [idx, buf] : buffers)
    {
        for (auto& u : units)
        {
            if (u.fileIndex != fi)
                continue;
            if (const auto* seg = buf->find(std::to_string(u.unitIndex)); seg && seg->asArray().size() >= 3)
            {
                const auto& a = seg->asArray();
                u.active = a[0].asBool(true);
                u.gainDb = float(a[1].asNumber());
                u.transpSt = float(a[2].asNumber());
            }
        }
        ++fi;
    }

    std::stable_sort(units.begin(), units.end(), [](const CorpusUnit& a, const CorpusUnit& b) {
        return a.fileIndex != b.fileIndex ? a.fileIndex < b.fileIndex : a.startMs < b.startMs;
    });
    for (auto& u : units)
    {
        const auto len = voice.files[size_t(u.fileIndex)]->numSamples();
        u.beginSample = msToSample(u.startMs, sampleRate, len);
        u.endSample = msToSample(u.endMs, sampleRate, len);
    }
    voice.units = std::move(units);
    voice.analyzed = true;
    if (!haveDescr)
        reanalyzeUnits(v);
    return true;
}

} // namespace cs
