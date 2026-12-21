#include "cs/analysis/Descriptors.h"

#include "cs/analysis/Fft.h"
#include "cs/Parameters.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numbers>

namespace cs::analysis
{

const std::array<std::string, kNumFrameCols>& frameColumnNames()
{
    static const std::array<std::string, kNumFrameCols> names = {
        "Frequency", "Energy", "Periodicity", "AC1", "Loudness", "Centroid", "Spread",
        "NoteNumber", "SpectralFlatness", "HighFrequencyEnergy", "MidFrequencyEnergy", "HighFrequencyContent",
    };
    return names;
}

AnalysisSettings AnalysisSettings::fromParams(const std::function<float(std::string_view)>& get)
{
    auto choiceValue = [&get](std::string_view id) {
        const auto* spec = cs::findParam(id);
        const int idx = std::clamp(int(std::lround(get(id))), 0, int(spec->choices.size()) - 1);
        return std::atoi(spec->choices[size_t(idx)].c_str()); // "Auto" -> 0
    };
    AnalysisSettings a;
    a.winSize = choiceValue("AnalyzeWinSize");
    a.hopSize = choiceValue("AnalyzeHopSize");
    a.hopSizeNone = choiceValue("AnalyzeHopSizeNone");
    a.fftSize = choiceValue("AnalyzeFftSize");
    a.robustStats = get("UnitDescriptorStat") >= 0.5f;
    return a;
}

struct FrameAnalyzer::Impl
{
    AnalysisSettings s;
    double sr;
    Fft fft;
    std::vector<float> hann, hamming, windowed, mags;
    std::vector<double> down, diff, cmnd;
    int midLo, midHi, highLo, highHi, flatLo, flatHi;

    Impl(const AnalysisSettings& settings, double sampleRate)
        : s(settings), sr(sampleRate), fft(nextPow2(std::max(settings.winSize, settings.fftSize)))
    {
        const int n = s.winSize;
        hann.resize(size_t(n));
        hamming.resize(size_t(n));
        for (int i = 0; i < n; ++i)
        {
            const double ph = 2.0 * std::numbers::pi * i / double(n - 1);
            hann[size_t(i)] = float(0.5 - 0.5 * std::cos(ph));
            hamming[size_t(i)] = float(0.54 - 0.46 * std::cos(ph));
        }
        windowed.assign(size_t(fft.size()), 0.0f);
        mags.resize(size_t(fft.size() / 2 + 1));

        const int d = std::max(1, s.yinDownsampling);
        const int nd = n / d;
        down.resize(size_t(nd));
        diff.resize(size_t(nd / 2 + 1));
        cmnd.resize(size_t(nd / 2 + 1));

        // catart.freq2bin: bin = ceil(nfft * f / sr)
        const int nfft = fft.size();
        auto bin = [&](double f) { return std::clamp(int(std::ceil(nfft * f / sr)), 0, nfft / 2); };
        midLo = bin(s.midBandLowHz);
        midHi = bin(s.midBandHighHz);
        highLo = bin(s.highBandLowHz);
        highHi = bin(s.highBandHighHz);
        flatLo = std::clamp(s.flatnessLowBin, 0, nfft / 2);
        flatHi = std::clamp(s.flatnessHighBin, flatLo, nfft / 2);
    }

    static int nextPow2(int n)
    {
        int p = 1;
        while (p < n)
            p <<= 1;
        return p;
    }

    void spectrum(const float* frame, const std::vector<float>& window)
    {
        for (int i = 0; i < s.winSize; ++i)
            windowed[size_t(i)] = frame[i] * window[size_t(i)];
        fft.magnitudes(windowed.data(), mags);
    }

    Yin yin(const float* frame)
    {
        const int d = std::max(1, s.yinDownsampling);
        const int nd = int(down.size());
        const double srd = sr / d;
        for (int i = 0; i < nd; ++i)
        {
            double acc = 0.0;
            for (int k = 0; k < d; ++k)
                acc += frame[i * d + k];
            down[size_t(i)] = acc / d;
        }

        const int half = nd / 2;
        int tauMax = half;
        if (s.minFreq > 0.0)
            tauMax = std::min(tauMax, int(std::ceil(srd / s.minFreq)));
        const int tauMin = 2;
        if (tauMax <= tauMin + 1)
            return {};

        diff[0] = 0.0;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            double acc = 0.0;
            for (int j = 0; j < half; ++j)
            {
                const double v = down[size_t(j)] - down[size_t(j + tau < nd ? j + tau : nd - 1)];
                acc += v * v;
            }
            diff[size_t(tau)] = acc;
        }

        cmnd[0] = 1.0;
        double running = 0.0;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            running += diff[size_t(tau)];
            cmnd[size_t(tau)] = running > 0.0 ? diff[size_t(tau)] * tau / running : 1.0;
        }
        if (running <= 0.0)
            return {}; // silenzio

        // Primo minimo sotto la soglia (CMNDF < 1 - periodicità di soglia), altrimenti minimo globale.
        const double thr = 1.0 - s.yinThreshold;
        int best = -1;
        for (int tau = tauMin; tau < tauMax; ++tau)
        {
            if (cmnd[size_t(tau)] < thr)
            {
                while (tau + 1 < tauMax && cmnd[size_t(tau + 1)] < cmnd[size_t(tau)])
                    ++tau;
                best = tau;
                break;
            }
        }
        if (best < 0)
        {
            best = tauMin;
            for (int tau = tauMin + 1; tau < tauMax; ++tau)
                if (cmnd[size_t(tau)] < cmnd[size_t(best)])
                    best = tau;
        }

        // Interpolazione parabolica del minimo.
        double tauF = best;
        double minVal = cmnd[size_t(best)];
        if (best > 1 && best < tauMax)
        {
            const double a = cmnd[size_t(best - 1)], b = cmnd[size_t(best)], c = cmnd[size_t(best + 1)];
            const double den = a - 2.0 * b + c;
            if (den > 0.0)
            {
                const double delta = 0.5 * (a - c) / den;
                if (std::abs(delta) < 1.0)
                {
                    tauF = best + delta;
                    minVal = b - 0.25 * (a - c) * delta;
                }
            }
        }

        Yin r;
        r.frequency = srd / tauF;
        r.periodicity = std::clamp(1.0 - minVal, 0.0, 1.0);
        return r;
    }

    void analyze(const float* x, float* out)
    {
        const int n = s.winSize;

        double energy = 0.0, r1 = 0.0;
        for (int i = 0; i < n; ++i)
        {
            energy += double(x[i]) * x[i];
            if (i + 1 < n)
                r1 += double(x[i]) * x[i + 1];
        }
        const double r0 = energy;
        energy /= n;
        out[kFrameEnergy] = float(energy);
        out[kFrameAC1] = r0 > 0.0 ? float(r1 / r0) : 0.0f;
        out[kFrameLoudness] = float(energy > 0.0 ? std::max(s.loudnessFloorDb, 10.0 * std::log10(energy))
                                                 : s.loudnessFloorDb);

        const auto y = yin(x);
        out[kFrameFrequency] = float(y.frequency);
        out[kFramePeriodicity] = float(y.periodicity);
        out[kFrameNoteNumber] = y.frequency > 0.0 ? float(69.0 + 12.0 * std::log2(y.frequency / 440.0)) : 0.0f;

        // Centroide e spread: spettro d'ampiezza con finestra di Hann.
        const int nfft = fft.size();
        const double binHz = sr / nfft;
        spectrum(x, hann);
        double sumA = 0.0, sumFA = 0.0;
        for (int k = 0; k <= nfft / 2; ++k)
        {
            sumA += mags[size_t(k)];
            sumFA += k * binHz * mags[size_t(k)];
        }
        double centroid = 0.0, spread = 0.0;
        if (sumA > 0.0)
        {
            centroid = sumFA / sumA;
            double var = 0.0;
            for (int k = 0; k <= nfft / 2; ++k)
            {
                const double df = k * binHz - centroid;
                var += df * df * mags[size_t(k)];
            }
            spread = std::sqrt(var / sumA);
        }
        out[kFrameCentroid] = float(centroid);
        out[kFrameSpread] = float(spread);

        // Descrittori di CataRT: finestra di Hamming (compute_desc.maxpat).
        spectrum(x, hamming);
        auto bandEnergy = [&](int lo, int hi) {
            double acc = 0.0;
            for (int k = lo; k <= hi; ++k)
                acc += double(mags[size_t(k)]) * mags[size_t(k)];
            return acc / nfft * n;
        };
        out[kFrameMidFreqEnergy] = float(bandEnergy(midLo, midHi));
        out[kFrameHighFreqEnergy] = float(bandEnergy(highLo, highHi));

        double hfc = 0.0;
        for (int k = 0; k < nfft / 2; ++k)
            hfc += k * double(mags[size_t(k)]);
        out[kFrameHighFreqContent] = float(hfc);

        double logSum = 0.0, sum = 0.0;
        bool zero = false;
        for (int k = flatLo; k <= flatHi; ++k)
        {
            const double m = mags[size_t(k)];
            sum += m;
            if (m <= 0.0)
                zero = true;
            else
                logSum += std::log(m);
        }
        const int count = flatHi - flatLo + 1;
        const double geo = zero ? 0.0 : std::exp(logSum / count);
        out[kFrameSpectralFlatness] = float(geo / (sum + 1e-6));
    }
};

FrameAnalyzer::FrameAnalyzer(const AnalysisSettings& settings, double sampleRate)
    : impl(new Impl(settings, sampleRate))
{
}

FrameAnalyzer::~FrameAnalyzer()
{
    delete impl;
}

void FrameAnalyzer::analyze(const float* frame, float* out)
{
    impl->analyze(frame, out);
}

FrameAnalyzer::Yin FrameAnalyzer::yin(const float* frame)
{
    return impl->yin(frame);
}

FrameMatrix analyzeFrames(const std::vector<float>& mono, double sampleRate, const AnalysisSettings& settings,
                          const ProgressFn& progress, const std::atomic<bool>* abort)
{
    FrameMatrix m;
    m.sampleRate = sampleRate;
    m.hopSize = settings.hopSize;
    m.winSize = settings.winSize;
    m.timeAtCentre = settings.frameTimeAtCentre;

    const long long len = (long long)mono.size();
    const long long hop = std::max(1, settings.hopSize);
    const long long numFrames = std::max(1LL, (len + hop - 1) / hop);
    m.data.resize(size_t(numFrames) * kNumFrameCols);

    FrameAnalyzer fa(settings, sampleRate);
    std::vector<float> frame(size_t(settings.winSize));
    for (long long f = 0; f < numFrames; ++f)
    {
        if (abort != nullptr && abort->load(std::memory_order_relaxed))
            return {};

        const long long start = f * hop;
        const long long avail = std::clamp(len - start, 0LL, (long long)settings.winSize);
        std::fill(frame.begin(), frame.end(), 0.0f);
        if (avail > 0)
            std::copy_n(mono.begin() + start, avail, frame.begin());
        fa.analyze(frame.data(), m.data.data() + size_t(f) * kNumFrameCols);

        if (progress && (f & 255) == 0)
            progress(double(f) / double(numFrames));
    }
    if (progress)
        progress(1.0);
    return m;
}

FrameMatrix analyzeLoudness(const std::vector<float>& mono, double sampleRate, int winSize, int hopSize,
                            bool timeAtCentre, double floorDb)
{
    FrameMatrix m;
    m.sampleRate = sampleRate;
    m.hopSize = hopSize;
    m.winSize = winSize;
    m.timeAtCentre = timeAtCentre;
    const long long len = (long long)mono.size();
    const long long hop = std::max(1, hopSize);
    const long long numFrames = std::max(1LL, (len + hop - 1) / hop);
    m.data.assign(size_t(numFrames) * kNumFrameCols, 0.0f);
    for (long long f = 0; f < numFrames; ++f)
    {
        const long long start = f * hop;
        const long long end = std::min(len, start + winSize);
        double e = 0.0;
        for (long long i = start; i < end; ++i)
            e += double(mono[size_t(i)]) * mono[size_t(i)];
        e /= winSize;
        m.data[size_t(f) * kNumFrameCols + kFrameLoudness] = float(e > 0.0 ? std::max(floorDb, 10.0 * std::log10(e)) : floorDb);
    }
    return m;
}

std::vector<float> mixToMono(const std::vector<std::vector<float>>& channels)
{
    if (channels.empty())
        return {};
    if (channels.size() == 1)
        return channels[0];
    std::vector<float> out(channels[0].size(), 0.0f);
    const float g = 1.0f / float(channels.size());
    for (const auto& ch : channels)
        for (size_t i = 0; i < out.size() && i < ch.size(); ++i)
            out[i] += ch[i] * g;
    return out;
}

} // namespace cs::analysis
