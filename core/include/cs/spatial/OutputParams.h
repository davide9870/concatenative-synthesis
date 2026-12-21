#pragma once

// Parametri della sezione Output (§2.9) letti dallo Spatializer a ogni blocco (Milestone 6).
// Gli ID vengono dalla tabella unica (core/src/Parameters.cpp).

#include "cs/Parameters.h"
#include "cs/SpeakerLayouts.h"

#include <array>
#include <string>
#include <vector>

namespace cs::spatial
{

enum class ScatterDistribution
{
    Uniform = 0,
    Gauss = 1
};

struct OutputParams
{
    SpeakerLayout layout = SpeakerLayout::Stereo;

    bool directOn = false;
    float directDb = 0.0f;

    bool smooth = false;
    float pan = 0.0f, panVarPercent = 0.0f;       // Pan −1…+1
    float width = 90.0f, widthVarPercent = 0.0f;  // Width 0…100
    float spread = 0.0f, spreadVarPercent = 0.0f; // Spread 0…100
    float varRateMs = 125.0f, varRateVarPercent = 0.0f;

    // Scatter (§2.9, funzione nuova)
    float distancePercent = 100.0f;
    float scatterPercent = 0.0f;
    ScatterDistribution distribution = ScatterDistribution::Uniform;
    int seed = 0;
    bool seedFixed = false;

    // VoicePan0..7 (Corpus Editor): bilanciamento −1…+1 della voce (M4L.cross1~ in Skat.ConcatPan~).
    std::array<float, kNumVoices> voicePan {};
};

class OutputParamReader
{
public:
    OutputParamReader(); // alloca: fuori dal thread audio

    const std::vector<std::string>& ids() const noexcept { return ids_; }

    // Thread audio: values ha ids().size() valori reali (Choice = indice, Bool = 0/1).
    void read(const float* values, OutputParams& out) const noexcept;

private:
    std::vector<std::string> ids_;
};

} // namespace cs::spatial
