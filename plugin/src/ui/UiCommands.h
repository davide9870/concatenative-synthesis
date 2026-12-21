#pragma once

// Comandi dell'interfaccia che non sono parametri (§3.1): pulsanti R (reset del gruppo), Q (quantizza
// al tempo dell'host) e il collegamento di Attack e Release (L, EnvLink, solo interfaccia: §3.3).

#include "ui/Widgets.h"

#include <string>
#include <vector>

namespace cs::ui
{

enum class ResetGroup
{
    Voices,          // CorpusVoicesReset (R di Voices)
    Navigation,      // NavigationReset
    NavigationDescr, // NavigationDescrReset (R accanto al menu Color)
    LiveWeights,     // LiveWeightsReset (R di Audio Type)
    LiveAnalysis,    // LiveAnalysisReset (R di Descriptor Analysis)
    Envelope,        // EnvReset
    Filter,          // FiltReset
    TranspGain,      // TranspGainReset
    Output,          // OutputReset
    Chop,            // ChopReset (R della vista Analyze in modalità Chop)
    Gate,            // GateReset
    Onset            // OnsetReset (le estensioni §3.2 restano: R riporta i parametri di SKataRT)
};

// Parametri riportati al default da ciascun R. Gli interruttori on/off di sezione (Filter, Direct,
// Descriptor Analysis) e lo Speaker Setup restano come sono: R riguarda i valori, non l'attivazione.
const std::vector<std::string>& resetGroupIds(ResetGroup);
void resetGroup(UiContext&, ResetGroup);

// Q di Period, Attack/Release e VarRate: valore ritmico più vicino al tempo dell'host
// (stessa regola di PanModulator::quantizeVarRateMs, p Quantize di SKataRT).
void quantizeToTempo(UiContext&, const juce::String& paramId, double bpm);

// L (EnvLink): con il collegamento attivo, muovere Attack porta Release allo stesso valore e viceversa.
class EnvLinker
{
public:
    explicit EnvLinker(UiContext&);

private:
    void follow(const juce::String& from, const juce::String& to, float value);
    UiContext& ctx;
    std::unique_ptr<juce::ParameterAttachment> attack, release;
    bool busy = false;
};

} // namespace cs::ui
