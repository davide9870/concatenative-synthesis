#pragma once

// Viste grafiche dell'interfaccia: vista Play (XY del corpus), visualizzatore dell'inviluppo e
// griglia delle sei icone del filtro.

#include "CorpusDisplay.h"
#include "ui/Widgets.h"

#include <memory>

namespace cs::ui
{

// Colore di un grano dal descrittore Color normalizzato 0…1: dal blu (basso) al rosso (alto) passando
// per viola e verde, come nella bozza. Scelta provvisoria: la mappa di mubu.view si confronta in M3/M8.
juce::Colour grainColour(float norm01);
// Raggio in px dal descrittore Size normalizzato 0…1 (Size = off: raggio fisso).
float grainRadius(float norm01, bool sizeOff);

// Barra del range di un asse (§3.6) lungo un bordo della vista Play: tutto il range del corpus, con la parte
// scelta evidenziata. Si trascinano le due maniglie o il tratto in mezzo; doppio clic = range intero.
class RangeBar final : public juce::Component, public juce::SettableTooltipClient
{
public:
    RangeBar(UiContext&, const juce::String& minId, const juce::String& maxId, bool vertical);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    float fractionAt(juce::Point<float>) const; // 0…1 lungo la barra (verticale: 0 in basso)

private:
    enum class Drag { None, Low, High, Both };
    UiContext& ctx;
    juce::String minId, maxId;
    bool vertical;
    float lo = 0.0f, hi = 1.0f;
    Drag drag = Drag::None;
    float grabFraction = 0.0f, grabLo = 0.0f, grabHi = 1.0f;
    std::unique_ptr<juce::ParameterAttachment> minAttachment, maxAttachment;
};

// Vista Play: un punto per grano (posizione da X/Y, dimensione da Size, colore da Color), target e
// raggio di selezione. Trascinare con il mouse muove NavigationX/Y (solo in XY Control).
class CorpusPlayView final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit CorpusPlayView(UiContext&);

    void setCorpus(std::shared_ptr<const CorpusDisplay>);
    void setLastPlayed(int unit);
    void refresh(); // 30 Hz: ridisegna se target, menu o raggio sono cambiati

    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;

    // Conversioni fra posizione −1…+1 e pixel (y verso l'alto).
    juce::Point<float> toPixels(float x, float y) const;
    juce::Point<float> fromPixels(juce::Point<float>) const;
    void resized() override;
    // Range degli assi (frazioni 0…1, lo <= hi).
    juce::Rectangle<float> axisRange() const;
    static constexpr float kMargin = 14.0f; // spazio per le barre del range

private:
    void moveTarget(juce::Point<float> pixel);
    UiContext& ctx;
    RangeBar xRange, yRange;
    std::shared_ptr<const CorpusDisplay> corpus;
    int lastPlayed = -1;
    bool dragging = false;
    juce::String stateKey;
};

// Visualizzatore dell'inviluppo (forma, durata, attack, release, curve) disegnato con cs::synth::Envelope.
class EnvelopeView final : public juce::Component
{
public:
    explicit EnvelopeView(UiContext&);
    void refresh();
    void paint(juce::Graphics&) override;

private:
    UiContext& ctx;
    juce::String stateKey;
};

// Sei icone del filtro (Lowcut, Lowshelf, Bell / Notch, Highshelf, Highcut) collegate a FiltType.
class FilterTypeGrid final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit FilterTypeGrid(UiContext&);
    void paint(juce::Graphics&) override;
    void mouseUp(const juce::MouseEvent&) override;
    juce::Rectangle<float> cell(int i) const;

private:
    std::unique_ptr<juce::ParameterAttachment> attachment;
    int selected = 2;
};

} // namespace cs::ui
