#pragma once

// Conversione del corpus (M2) nella vista minima del motore dei grani (M4).
// Si chiama su un thread di lavoro: copia l'audio e i descrittori.

#include "cs/corpus/Corpus.h"
#include "cs/synth/GrainCorpus.h"

namespace cs
{

synth::GrainCorpus toGrainCorpus(const Corpus& corpus);

} // namespace cs
