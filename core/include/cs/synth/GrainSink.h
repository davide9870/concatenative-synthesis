#pragma once

// Destinazione dei grani del motore (Milestone 6): riceve l'audio stereo di ogni grano separatamente,
// così che lo spazializzatore possa dare a ciascun grano la sua posizione (Scatter, §2.9).
// Chiamata dal thread audio: le implementazioni non devono allocare né bloccare.

namespace cs::synth
{

class GrainSink
{
public:
    virtual ~GrainSink() = default;

    // Un grano parte nel posto di polifonia slot (0…kPolyphony−1), per la voce del corpus voice.
    virtual void grainStarted(int slot, int voice) noexcept = 0;

    // Audio del grano nel tratto [from, to) del blocco corrente: left[from…to), right[from…to).
    virtual void mixGrain(int slot, int voice, const float* left, const float* right, int from, int to) noexcept = 0;
};

} // namespace cs::synth
