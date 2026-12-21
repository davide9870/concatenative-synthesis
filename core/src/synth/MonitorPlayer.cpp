#include "cs/synth/MonitorPlayer.h"

#include <algorithm>
#include <cmath>

namespace cs::synth
{

void MonitorPlayer::play(const Request& r) noexcept
{
    const auto s = seq_.load(std::memory_order_relaxed);
    seq_.store(s + 1, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    reqAudio_.store(r.audioIndex, std::memory_order_relaxed);
    reqBegin_.store(r.begin, std::memory_order_relaxed);
    reqEnd_.store(r.end, std::memory_order_relaxed);
    reqGain_.store(r.gainDb, std::memory_order_relaxed);
    reqTransp_.store(r.transpSt, std::memory_order_relaxed);
    reqStop_.store(false, std::memory_order_relaxed);
    seq_.store(s + 2, std::memory_order_release);
    playing_.store(true, std::memory_order_relaxed);
}

void MonitorPlayer::stop() noexcept
{
    const auto s = seq_.load(std::memory_order_relaxed);
    seq_.store(s + 1, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    reqStop_.store(true, std::memory_order_relaxed);
    seq_.store(s + 2, std::memory_order_release);
}

void MonitorPlayer::process(const GrainCorpus* corpus, double outputSampleRate, float* left, float* right,
                            int n) noexcept
{
    // Nuova richiesta? (lettura valida solo se il contatore è pari e non cambia durante la lettura)
    const auto s1 = seq_.load(std::memory_order_acquire);
    if (s1 != seen_ && (s1 & 1u) == 0)
    {
        Request r;
        r.audioIndex = reqAudio_.load(std::memory_order_relaxed);
        r.begin = reqBegin_.load(std::memory_order_relaxed);
        r.end = reqEnd_.load(std::memory_order_relaxed);
        r.gainDb = reqGain_.load(std::memory_order_relaxed);
        r.transpSt = reqTransp_.load(std::memory_order_relaxed);
        const bool stopReq = reqStop_.load(std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (seq_.load(std::memory_order_relaxed) == s1)
        {
            seen_ = s1;
            if (stopReq)
            {
                if (active_)
                    stopping_ = true;
            }
            else
            {
                cur_ = r;
                active_ = true;
                stopping_ = false;
                fade_ = 1.0f;
                pos_ = double(r.begin);
            }
        }
    }

    if (!active_)
        return;
    const GrainAudio* a = corpus != nullptr && cur_.audioIndex >= 0 && cur_.audioIndex < int(corpus->audio.size())
                              ? &corpus->audio[size_t(cur_.audioIndex)]
                              : nullptr;
    const std::int64_t len = a != nullptr ? a->numFrames() : 0;
    const std::int64_t b = std::clamp<std::int64_t>(cur_.begin, 0, len);
    const std::int64_t e = std::clamp<std::int64_t>(cur_.end, b, len);
    if (a == nullptr || e - b < 2)
    {
        active_ = false;
        if (seq_.load(std::memory_order_relaxed) == seen_)
            playing_.store(false, std::memory_order_relaxed);
        return;
    }

    const float* src0 = a->channels[0].data();
    const float* src1 = a->channels.size() > 1 ? a->channels[1].data() : src0;
    const double step = std::pow(2.0, double(cur_.transpSt) / 12.0) * a->sampleRate / std::max(1.0, outputSampleRate);
    const float gain = std::pow(10.0f, (cur_.gainDb + monitorDb_.load(std::memory_order_relaxed)) / 20.0f);
    const bool loop = loop_.load(std::memory_order_relaxed);
    const double rampLen = std::max(1.0, 0.002 * a->sampleRate); // 2 ms agli estremi della regione
    const float fadeStep = float(1.0 / std::max(1.0, 0.005 * outputSampleRate));
    const double regionLen = double(e - b);

    for (int i = 0; i < n; ++i)
    {
        if (pos_ >= double(e - 1))
        {
            if (!loop || stopping_)
            {
                active_ = false;
                break;
            }
            pos_ = double(b) + std::fmod(pos_ - double(b), regionLen - 1.0);
        }
        const auto i0 = std::int64_t(pos_);
        const float frac = float(pos_ - double(i0));
        const float l = src0[i0] + frac * (src0[i0 + 1] - src0[i0]);
        const float r = src1[i0] + frac * (src1[i0 + 1] - src1[i0]);
        const double fromStart = pos_ - double(b), toEnd = double(e - 1) - pos_;
        float env = float(std::min({ 1.0, fromStart / rampLen, toEnd / rampLen }));
        env = std::max(env, 0.0f);
        if (stopping_)
        {
            fade_ -= fadeStep;
            if (fade_ <= 0.0f)
            {
                active_ = false;
                break;
            }
            env *= fade_;
        }
        const float g = gain * env;
        left[i] += l * g;
        if (right != nullptr)
            right[i] += r * g;
        pos_ += step;
    }
    position_.store(float(std::clamp((pos_ - double(b)) / regionLen, 0.0, 1.0)), std::memory_order_relaxed);
    // Una richiesta arrivata durante il blocco resta "in corso" finché non viene letta.
    if (!active_ && seq_.load(std::memory_order_relaxed) == seen_)
        playing_.store(false, std::memory_order_relaxed);
}

} // namespace cs::synth
