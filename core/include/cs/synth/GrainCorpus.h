#pragma once

// Vista minima del corpus usata dal motore di sintesi (Milestone 4).
// Il corpus vero (Milestone 2: importazione, segmentazione, descrittori) si converte in questa
// struttura su un thread di lavoro; il thread audio la legge soltanto (§5).

#include <cstdint>
#include <vector>

namespace cs::synth
{

// Un file audio del corpus, già ricampionato alla frequenza di lavoro (§2.1, @resamplefiles 1).
struct GrainAudio
{
    std::vector<std::vector<float>> channels; // [canale][campione]; 1 o 2 canali (mono = duplicato, @duplicatechannels 1)
    double sampleRate = 48000.0;

    std::int64_t numFrames() const noexcept
    {
        return channels.empty() ? 0 : static_cast<std::int64_t>(channels.front().size());
    }
};

// Un grano (unità) del corpus.
struct GrainUnit
{
    int voice = 0;                 // voce del corpus, 0..7
    int audioIndex = 0;            // indice in GrainCorpus::audio
    std::int64_t beginSample = 0;  // inizio del segmento nel file
    std::int64_t endSample = 0;    // fine del segmento (esclusa)
    float gainDb = 0.0f;           // Gain del grano (vista Edit)
    float transpSt = 0.0f;         // Transp del grano (vista Edit)
    bool active = true;            // Active (vista Edit): i grani inattivi non si selezionano
};

struct GrainCorpus
{
    std::vector<GrainAudio> audio;
    std::vector<GrainUnit> units;

    // Matrice dei descrittori, riga per grano: descr[unit * numDescr + d].
    // Le colonne seguono cs::descriptorNames() (Pitch = FrequencyMean in Hz, Periodicity,
    // Loudness in dB, Brightness = CentroidMean in Hz, Duration in ms, Energy, AC1, Spread,
    // poi CataRT e posizione), così l'indice dei menu NavigationDescrX/Y è la colonna.
    int numDescr = 0;
    std::vector<float> descr;

    int numUnits() const noexcept { return static_cast<int>(units.size()); }
    float value(int unit, int column) const noexcept
    {
        return descr[static_cast<std::size_t>(unit) * static_cast<std::size_t>(numDescr) + static_cast<std::size_t>(column)];
    }
};

} // namespace cs::synth
