#include "cs/corpus/ToGrainCorpus.h"

#include <map>

namespace cs
{

synth::GrainCorpus toGrainCorpus(const Corpus& corpus)
{
    synth::GrainCorpus g;
    g.numDescr = analysis::kNumUnitCols;

    for (int v = 0; v < kNumVoices; ++v)
    {
        const auto& voice = corpus.voice(v);
        const int firstAudio = int(g.audio.size());
        for (const auto& f : voice.files)
        {
            synth::GrainAudio a;
            a.channels = f->channels;
            a.sampleRate = corpus.workingSampleRate();
            g.audio.push_back(std::move(a));
        }
        for (const auto& u : voice.units)
        {
            synth::GrainUnit gu;
            gu.voice = v;
            gu.audioIndex = firstAudio + u.fileIndex;
            gu.beginSample = u.beginSample;
            gu.endSample = u.endSample;
            gu.gainDb = u.gainDb;
            gu.transpSt = u.transpSt;
            gu.active = u.active;
            g.units.push_back(gu);
            g.descr.insert(g.descr.end(), u.descr.begin(), u.descr.end());
        }
    }
    return g;
}

} // namespace cs
