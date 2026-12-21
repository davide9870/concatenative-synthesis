#include "cs/synth/GrainEngine.h"

#include "cs/DspUtils.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace cs::synth
{

// ------------------------------------------------------------------------------------------ corpus

std::unique_ptr<PreparedCorpus> PreparedCorpus::make(GrainCorpus corpus)
{
    auto p = std::make_unique<PreparedCorpus>();
    p->corpus = std::move(corpus);
    p->knn.build(p->corpus);
    const int n = std::max(1, p->corpus.numUnits());
    p->chooser.prepare(n);
    p->candidates.assign(static_cast<std::size_t>(n), -1);
    p->distances.assign(static_cast<std::size_t>(n), 0.0f);
    return p;
}

CorpusExchange::~CorpusExchange()
{
    delete pending_.exchange(nullptr);
    delete retired_.exchange(nullptr);
    delete current_.exchange(nullptr);
}

void CorpusExchange::publish(std::unique_ptr<PreparedCorpus> corpus)
{
    collectGarbage();
    if (corpus == nullptr)
        corpus = PreparedCorpus::make({}); // corpus vuoto esplicito
    delete pending_.exchange(corpus.release()); // un corpus non ancora preso dal thread audio si scarta
}

void CorpusExchange::collectGarbage()
{
    delete retired_.exchange(nullptr);
}

PreparedCorpus* CorpusExchange::acquire() noexcept
{
    // Si prende il nuovo corpus solo quando il precedente dismesso è già stato liberato.
    if (retired_.load(std::memory_order_acquire) == nullptr)
    {
        if (auto* next = pending_.exchange(nullptr, std::memory_order_acq_rel))
        {
            retired_.store(current_.load(std::memory_order_relaxed), std::memory_order_release);
            current_.store(next, std::memory_order_release);
        }
    }
    return current_.load(std::memory_order_relaxed);
}

// ------------------------------------------------------------------------------------------ player

void GrainPlayer::start(const Start& s) noexcept
{
    s_ = s;
    t_ = 0.0;
    fl_.reset();
    fr_.reset();
    active_ = s.audio != nullptr && s.audio->numFrames() > 0;
}

float GrainPlayer::read(const std::vector<float>& ch, double pos) const noexcept
{
    // Interpolazione di Hermite a 4 punti; fuori dal file vale 0.
    const auto n = static_cast<std::int64_t>(ch.size());
    const double fl = std::floor(pos);
    const auto i = static_cast<std::int64_t>(fl);
    const float f = static_cast<float>(pos - fl);
    auto at = [&](std::int64_t k) noexcept { return (k >= 0 && k < n) ? ch[static_cast<std::size_t>(k)] : 0.0f; };
    const float xm1 = at(i - 1), x0 = at(i), x1 = at(i + 1), x2 = at(i + 2);
    const float c1 = 0.5f * (x1 - xm1);
    const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * f + c2) * f + c1) * f + x0;
}

void GrainPlayer::render(float* left, float* right, int from, int to) noexcept
{
    if (!active_)
        return;
    const auto& chans = s_.audio->channels;
    const auto& cl = chans[0];
    const auto& cr = chans.size() > 1 ? chans[1] : chans[0]; // @duplicatechannels 1
    for (int i = from; i < to; ++i)
    {
        if (t_ >= s_.env.length)
        {
            active_ = false;
            return;
        }
        const double pos = s_.position + s_.step * t_;
        const float g = static_cast<float>(s_.env.at(t_)) * s_.gain;
        float l = read(cl, pos), r = read(cr, pos);
        if (s_.filterOn)
        {
            l = fl_.process(s_.filter, l);
            r = fr_.process(s_.filter, r);
        }
        left[i] += l * g;
        right[i] += r * g;
        t_ += 1.0;
    }
}

// ------------------------------------------------------------------------------------------ engine

void GrainEngine::prepare(double sampleRate, int maxBlockSize)
{
    sampleRate_ = sampleRate;
    maxBlock_ = std::max(1, maxBlockSize);
    buses_.assign(static_cast<std::size_t>(kNumVoices * 2), std::vector<float>(static_cast<std::size_t>(maxBlock_), 0.0f));
    grainL_.assign(static_cast<std::size_t>(maxBlock_), 0.0f);
    grainR_.assign(static_cast<std::size_t>(maxBlock_), 0.0f);
    target_.assign(64, 0.0f);
    weights_.assign(64, 0.0f);
    lower_.assign(64, -std::numeric_limits<float>::infinity());
    upper_.assign(64, std::numeric_limits<float>::infinity());
    corpus_ = nullptr;
    clock_ = 0;
    reset();
}

void GrainEngine::reset() noexcept
{
    for (auto& pl : players_)
        pl.stop();
    first_ = true;
    lastNearest_ = lastPlayed_ = -1;
    inputSinceGrain_ = false;
    playing_ = false;
    inputPending_ = false;
    lastInputPass_ = INT64_MIN / 2;
}

int GrainEngine::activeGrains() const noexcept
{
    int n = 0;
    for (const auto& pl : players_)
        n += pl.active() ? 1 : 0;
    return n;
}

void GrainEngine::mixToStereo(float* left, float* right, int numSamples) const noexcept
{
    for (int v = 0; v < kNumVoices; ++v)
    {
        const float* l = bus(v, 0);
        const float* r = bus(v, 1);
        for (int i = 0; i < numSamples; ++i)
        {
            left[i] += l[i];
            right[i] += r[i];
        }
    }
}

int GrainEngine::descriptorForSkatColumn(int c) noexcept
{
    // Duration, FrequencyMean, EnergyMean, PeriodicityMean, AC1Mean, LoudnessMean, CentroidMean, SpreadMean
    static constexpr int map[live::kNumSkatCols] = { 4, 0, 5, 1, 6, 2, 3, 7 };
    return (c >= 0 && c < live::kNumSkatCols) ? map[c] : -1;
}

void GrainEngine::select(const SynthParams& p, bool userInput) noexcept
{
    auto& pc = *corpus_;
    const int nd = std::min<int>(pc.corpus.numDescr, static_cast<int>(target_.size()));
    std::fill(weights_.begin(), weights_.end(), 0.0f);
    if (live_.active)
    {
        // Live Audio: pesi e target dall'analisi; "scaling minmax" = target 0..1 riportato fra min e max della colonna.
        for (int c = 0; c < live::kNumSkatCols; ++c)
        {
            const int d = descriptorForSkatColumn(c);
            if (d < 0 || d >= nd)
                continue;
            const auto di = static_cast<std::size_t>(d);
            const auto ci = static_cast<std::size_t>(c);
            weights_[di] = live_.weights[ci];
            target_[di] = live_.minmaxScaling ? pc.knn.axisToValue(d, live_.values[ci] * 2.0f - 1.0f) : live_.values[ci];
        }
    }
    else
    {
        // XY Control: pesi 1 sulle due colonne degli assi, target = posizione riportata fra min e max (p Weights, p Position).
        if (p.descrX >= 0 && p.descrX < nd)
        {
            weights_[static_cast<std::size_t>(p.descrX)] = 1.0f;
            // Con il range degli assi (§3.6) −1…+1 copre solo [xLo, xHi] del range del corpus.
            target_[static_cast<std::size_t>(p.descrX)] =
                pc.knn.fractionToValue(p.descrX, p.xLo + (p.x + 1.0f) * 0.5f * (p.xHi - p.xLo));
        }
        if (p.descrY >= 0 && p.descrY < nd)
        {
            weights_[static_cast<std::size_t>(p.descrY)] = 1.0f;
            target_[static_cast<std::size_t>(p.descrY)] =
                pc.knn.fractionToValue(p.descrY, p.yLo + (p.y + 1.0f) * 0.5f * (p.yHi - p.yLo));
        }
    }

    // Range degli assi: esclude i grani fuori da [lo, hi] sulle colonne di X e Y, in XY Control e in Live Audio.
    std::fill(lower_.begin(), lower_.end(), -std::numeric_limits<float>::infinity());
    std::fill(upper_.begin(), upper_.end(), std::numeric_limits<float>::infinity());
    auto limit = [&](int col, float lo, float hi) {
        if (col < 0 || col >= nd || (lo <= 0.0f && hi >= 1.0f))
            return;
        const auto c = static_cast<std::size_t>(col);
        // Piccola tolleranza: i grani esattamente sul bordo restano dentro.
        const float eps = 1.0e-6f * std::max(1.0f, std::abs(pc.knn.columnMax(col) - pc.knn.columnMin(col)));
        lower_[c] = std::max(lower_[c], pc.knn.fractionToValue(col, lo) - eps);
        upper_[c] = std::min(upper_[c], pc.knn.fractionToValue(col, hi) + eps);
    };
    limit(p.descrX, p.xLo, p.xHi);
    limit(p.descrY, p.yLo, p.yHi);

    const int n = pc.knn.query(pc.corpus, target_.data(), weights_.data(), radiusPercentToSigma(p.radiusPercent),
                               p.neighbors, pc.candidates.data(), pc.distances.data(), lower_.data(), upper_.data());
    if (n > 0)
        pc.chooser.setCandidates(pc.candidates.data(), n);
    else
        pc.chooser.clear();

    const int nearest = pc.chooser.nearest();
    const bool nearestChanged = nearest != lastNearest_;
    lastNearest_ = nearest;
    if (!userInput)
        return;

    inputSinceGrain_ = true;
    if (isPlayMode(p.trigMode) || n == 0)
        return; // nei modi periodici la scelta avviene al prossimo tick

    // Bow / Fence: ogni nuovo target sceglie e suona subito.
    const int unit = pc.chooser.choose(rng_);
    if (!allowRepeat(p.trigMode) && unit == lastPlayed_)
        return; // allowrepeatmarkers 0
    const bool moveMute = p.trigMode == TrigMode::Fence && !nearestChanged; // filtro di movimento "on output"
    pendingTrigger_ = { unit, moveMute };
}

void GrainEngine::onInput(const SynthParams& p, std::int64_t t) noexcept
{
    pendingTrigger_ = { -1, false };
    select(p, true);
    lastInputPass_ = t;
    inputPending_ = false;
    if (pendingTrigger_.unit >= 0)
        triggerGrain(p, t, pendingTrigger_.unit, pendingTrigger_.mute);
}

double GrainEngine::grainDuration(const SynthParams& p, int unit) noexcept
{
    double ms = p.durationMs;
    if (p.durationRelative && unit >= 0)
    {
        const auto& u = corpus_->corpus.units[static_cast<std::size_t>(unit)];
        const auto& a = corpus_->corpus.audio[static_cast<std::size_t>(u.audioIndex)];
        const double segMs = double(u.endSample - u.beginSample) * 1000.0 / a.sampleRate;
        ms = segMs * p.durationRelPercent * 0.01;
    }
    // durationvar 0. v: variazione relativa casuale ±v (forma della distribuzione da verificare)
    ms *= 1.0 + p.durationVarPercent * 0.01 * rng_.nextBipolar();
    return std::max(1.0, msToSamples(std::max(ms, 0.0)));
}

double GrainEngine::triggerGrain(const SynthParams& p, std::int64_t t, int unit, bool extraMute) noexcept
{
    auto& pc = *corpus_;
    const auto& u = pc.corpus.units[static_cast<std::size_t>(unit)];
    const auto& audio = pc.corpus.audio[static_cast<std::size_t>(u.audioIndex)];
    const int v = std::clamp(u.voice, 0, kNumVoices - 1);
    const auto vi = static_cast<std::size_t>(v);

    // Estrazioni casuali in ordine fisso (sequenze ripetibili con lo stesso seme).
    // Chance (p trigger-chance): random 10001 >= Chance × 100 → mute per questo grano.
    const bool chanceMute = rng_.nextInt(10001) >= static_cast<int>(std::lround(p.chancePercent * 100.0f));
    const bool reverse = rng_.nextInt(10001) < static_cast<int>(std::lround(p.reversePercent * 100.0f));
    const double length = grainDuration(p, unit);
    // TranspVar e GainVar: resamplingvar = Var% × 0.24 (st), levelvar = Var% × 0.3 (dB), dalle patch p Transp e p Gain.
    const double transp = std::clamp(double(p.transpSt) + p.transpVarPercent * 0.24 * rng_.nextBipolar()
                                         + p.voiceTranspSt[vi] + u.transpSt,
                                     -24.0, 24.0); // maxresampling 2400 cent
    const double gainDb = double(p.gainDb) + p.gainVarPercent * 0.3 * rng_.nextBipolar() + p.voiceGainDb[vi] + u.gainDb;
    const double freq = p.filterFreq * (1.0 + p.filterFreqVarPercent * 0.01 * rng_.nextBipolar());
    const double q = p.filterQ * (1.0 + p.filterQVarPercent * 0.01 * rng_.nextBipolar());
    const double posVar = kPositionVarMs * 0.001 * audio.sampleRate * rng_.nextBipolar();

    bool anySolo = false;
    for (bool s : p.voiceSolo)
        anySolo = anySolo || s;
    const bool voiceMute = !p.voiceActive[vi] || (anySolo && !p.voiceSolo[vi]);
    const bool muted = chanceMute || extraMute || voiceMute;

    const double rate = std::pow(2.0, transp / 12.0) * audio.sampleRate / sampleRate_;

    lastPlayed_ = unit;
    inputSinceGrain_ = false; // movimento: il prossimo grano suona solo dopo un nuovo input

    auto& ev = events_[static_cast<std::size_t>(numEvents_ % kEventLog)];
    ev = { t, unit, muted, reverse, length, rate };
    ++numEvents_;

    if (muted)
        return length;

    GrainPlayer::Start s;
    s.audio = &audio;
    const double begin = std::max(0.0, double(u.beginSample) + posVar);
    s.step = reverse ? -rate : rate;
    s.position = reverse ? begin + (length - 1.0) * rate : begin;
    s.env.set(p.shape, length, msToSamples(p.attackMs), msToSamples(p.releaseMs), p.attackCurve, p.releaseCurve);
    s.gain = dbToGain(static_cast<float>(gainDb));
    s.voice = v;
    s.filterOn = p.filterOn;
    if (p.filterOn)
        s.filter = BiquadCoeffs::make(p.filterType, std::clamp(freq, 20.0, 20000.0), std::clamp(q, 0.1, 10.0),
                                      p.filterGainDb, sampleRate_);

    // Polifonia 16: voce libera, altrimenti si ruba la più vecchia.
    GrainPlayer* slot = nullptr;
    for (auto& pl : players_)
        if (!pl.active())
        {
            slot = &pl;
            break;
        }
    if (slot == nullptr)
    {
        slot = &players_[0];
        for (auto& pl : players_)
            if (pl.elapsed() > slot->elapsed())
                slot = &pl;
    }
    slot->start(s);
    if (sink_ != nullptr)
        sink_->grainStarted(static_cast<int>(slot - players_.data()), v);
    return length;
}

void GrainEngine::scheduleNextTick(const SynthParams& p, const HostTime& host, std::int64_t blockStart,
                                   std::int64_t t, double grainSamples) noexcept
{
    double period = 0.0;
    if (p.trigMode == TrigMode::Loop || p.trigMode == TrigMode::LoopMove)
    {
        period = grainSamples; // period 0 1: un grano dopo l'altro
    }
    else
    {
        const double beats = p.syncPeriodBeats > 0.0 ? p.syncPeriodBeats : 0.25;
        const double spb = sampleRate_ * 60.0 / std::max(1.0, host.bpm);
        if (p.periodSync && host.playing && host.hasPpq)
        {
            // Sync col trasporto in corsa: tick sulla griglia ritmica dell'host.
            const double ppq = host.ppqAtBlockStart + double(t - blockStart) / spb;
            const double next = (std::floor(ppq / beats + 1e-9) + 1.0) * beats;
            period = (next - ppq) * spb;
        }
        else
        {
            period = p.periodSync ? beats * spb : msToSamples(p.periodMs);
        }
        period *= 1.0 + p.periodVarPercent * 0.01 * rng_.nextBipolar(); // periodvar 0. v
    }
    nextTick_ = t + std::max<std::int64_t>(1, static_cast<std::int64_t>(std::llround(period)));
}

void GrainEngine::onTick(const SynthParams& p, const HostTime& host, std::int64_t blockStart, std::int64_t t) noexcept
{
    const int unit = corpus_->chooser.choose(rng_); // "retrigger random choice when in periodic play mode"
    double length = 0.0;
    if (unit >= 0 && (allowRepeat(p.trigMode) || unit != lastPlayed_))
    {
        const bool moveMute = isMoveMode(p.trigMode) && !inputSinceGrain_; // filtro di movimento "on input"
        length = triggerGrain(p, t, unit, moveMute);
    }
    else
    {
        length = grainDuration(p, unit >= 0 ? unit : lastPlayed_);
    }
    scheduleNextTick(p, host, blockStart, t, length);
}

void GrainEngine::renderVoices(int from, int to) noexcept
{
    if (to <= from)
        return;
    if (sink_ != nullptr)
    {
        for (std::size_t k = 0; k < players_.size(); ++k)
        {
            auto& pl = players_[k];
            if (!pl.active())
                continue;
            std::fill(grainL_.begin() + from, grainL_.begin() + to, 0.0f);
            std::fill(grainR_.begin() + from, grainR_.begin() + to, 0.0f);
            const int v = pl.voice();
            pl.render(grainL_.data(), grainR_.data(), from, to);
            sink_->mixGrain(static_cast<int>(k), v, grainL_.data(), grainR_.data(), from, to);
        }
        return;
    }
    for (auto& pl : players_)
        if (pl.active())
        {
            const int v = pl.voice();
            pl.render(buses_[static_cast<std::size_t>(v * 2)].data(), buses_[static_cast<std::size_t>(v * 2 + 1)].data(),
                      from, to);
        }
}

void GrainEngine::process(PreparedCorpus* corpus, const SynthParams& p, const HostTime& host, int numSamples) noexcept
{
    numSamples = std::min(numSamples, maxBlock_);
    for (auto& b : buses_)
        std::fill(b.begin(), b.begin() + numSamples, 0.0f);

    const std::int64_t blockStart = clock_;
    if (corpus != corpus_)
    {
        reset(); // le voci leggono l'audio del corpus precedente: si fermano prima dello scambio
        corpus_ = corpus;
    }
    if (corpus_ == nullptr || corpus_->corpus.numUnits() == 0)
    {
        clock_ += numSamples;
        return;
    }

    // Cambi dei parametri di selezione: nuova ricerca senza trigger (reselect).
    const bool liveSwitched = live_.active != lastLiveActive_;
    const bool axesChanged = first_ || liveSwitched || (!live_.active && (p.descrX != last_.descrX || p.descrY != last_.descrY));
    const bool knnChanged = p.radiusPercent != last_.radiusPercent || p.neighbors != last_.neighbors
                            || p.xLo != last_.xLo || p.xHi != last_.xHi || p.yLo != last_.yLo || p.yHi != last_.yHi;
    const bool moved = !first_ && !liveSwitched
                       && (live_.active ? live_.sequence != lastLiveSequence_ : (p.x != last_.x || p.y != last_.y));
    lastLiveActive_ = live_.active;
    lastLiveSequence_ = live_.sequence;
    if (axesChanged || knnChanged)
        select(p, false);

    // Modi periodici (Beat, BeatMove, Loop, LoopMove): play 1 su mubu.concat~.
    const bool play = isPlayMode(p.trigMode);
    if (play && (!playing_ || p.trigMode != last_.trigMode))
        nextTick_ = blockStart;
    playing_ = play;

    // Nuovo target dall'utente, limitato da NavigationQuantize (speedlim).
    if (moved)
    {
        const double minInterval = p.navQuantizeBeats > 0.0
                                       ? p.navQuantizeBeats * sampleRate_ * 60.0 / std::max(1.0, host.bpm)
                                       : 0.0;
        if (minInterval <= 0.0 || double(blockStart - lastInputPass_) >= minInterval)
            onInput(p, blockStart);
        else
            inputPending_ = true;
    }

    const std::int64_t blockEnd = blockStart + numSamples;
    std::int64_t t = blockStart;
    while (t < blockEnd)
    {
        std::int64_t next = blockEnd;
        std::int64_t inputAt = blockEnd;
        if (inputPending_)
        {
            const double minInterval = p.navQuantizeBeats > 0.0
                                           ? p.navQuantizeBeats * sampleRate_ * 60.0 / std::max(1.0, host.bpm)
                                           : 0.0;
            inputAt = std::max(t, lastInputPass_ + static_cast<std::int64_t>(std::llround(minInterval)));
            next = std::min(next, inputAt);
        }
        if (playing_)
            next = std::min(next, std::max(t, nextTick_));

        renderVoices(static_cast<int>(t - blockStart), static_cast<int>(next - blockStart));
        t = next;
        if (t >= blockEnd)
            break;
        if (inputPending_ && inputAt == t)
            onInput(p, t);
        if (playing_ && nextTick_ <= t)
            onTick(p, host, blockStart, t);
    }

    last_ = p;
    first_ = false;
    clock_ = blockEnd;
}

} // namespace cs::synth
