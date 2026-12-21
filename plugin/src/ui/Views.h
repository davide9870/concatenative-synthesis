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

private:
    void moveTarget(juce::Point<float> pixel);
    UiContext& ctx;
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
