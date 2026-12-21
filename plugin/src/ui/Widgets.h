#pragma once

// Controlli dell'interfaccia collegati ai parametri dell'APVTS (Milestone 7).
// Ogni controllo registra l'ID del suo parametro nell'UiContext: i test verificano così che
// tutti i parametri previsti abbiano un controllo nell'interfaccia.

#include "cs/Parameters.h"
#include "ui/UiTheme.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <memory>
#include <set>
#include <vector>

namespace cs::ui
{

class UiContext
{
public:
    explicit UiContext(juce::AudioProcessorValueTreeState& s) : apvts(s) {}

    juce::RangedAudioParameter& param(const juce::String& id);
    const ParamSpec& spec(const juce::String& id) const;
    void bind(const juce::String& id) { boundIds.insert(id.toStdString()); }
    // Tooltip: testo d'aiuto del parametro (corretto dove §8.1 lo richiede).
    juce::String help(const juce::String& id) const;

    // Valore reale corrente e scrittura come gesto completo (comandi R, Q, Link…).
    float value(const juce::String& id) const;
    void set(const juce::String& id, float realValue);
    void resetToDefault(const juce::String& id);

    juce::AudioProcessorValueTreeState& apvts;
    std::set<std::string> boundIds;
};

// Etichetta semplice dell'artboard.
class TextLabel final : public juce::Label
{
public:
    TextLabel(const juce::String& text, float px = 10.0f, bool bold = false,
              juce::Justification j = juce::Justification::centred, juce::Colour c = colours::text);
};

// Knob con titolo sopra, valore sotto (doppio clic per scriverlo) e riquadro di variazione opzionale.
class Knob final : public juce::Component
{
public:
    Knob(UiContext&, const juce::String& paramId, const juce::String& title, juce::Colour accent = colours::accent,
         const juce::String& varParamId = {}, bool showUnit = true);

    void resized() override;
    juce::Slider& slider() noexcept { return knob; }
    // Altezza naturale: titolo 12 + knob 32 + valore 14 (+ variazione 18).
    int preferredHeight() const noexcept { return var ? 78 : 60; }

private:
    TextLabel title;
    juce::Slider knob;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
    std::unique_ptr<class NumberField> var;
};

// Campo numerico (riquadro scuro, trascinamento verticale, doppio clic per scrivere).
class NumberField final : public juce::Slider
{
public:
    NumberField(UiContext&, const juce::String& paramId, bool showUnit = true);
    void setFill(juce::Colour fill, juce::Colour text);

private:
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
};

// Fader verticale con cursore a triangolo (pesi Live Audio, Direct).
class Fader final : public juce::Slider
{
public:
    Fader(UiContext&, const juce::String& paramId);

private:
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
};

// Menu a tendina per un parametro a scelta. sections: (indice del primo elemento, titolo) per i menu dei descrittori.
class ParamMenu final : public juce::ComboBox
{
public:
    ParamMenu(UiContext&, const juce::String& paramId, const juce::StringArray& displayNames = {},
              const std::vector<std::pair<int, juce::String>>& sections = {});

private:
    std::unique_ptr<juce::ComboBoxParameterAttachment> attachment;
};

// Griglia di tab per un parametro a scelta (Trigger Mode, Control Mode, L/R/LR, Play/Analyze/Edit…).
class TabGroup final : public juce::Component
{
public:
    TabGroup(UiContext&, const juce::String& paramId, int columns, const juce::StringArray& labels = {});
    void resized() override;
    void paint(juce::Graphics&) override;
    juce::TextButton& button(int i) { return *buttons[size_t(i)]; }
    void setGap(int gapPx); // 0 = griglia con separatori neri; > 0 = pulsanti staccati in fila
    int numButtons() const noexcept { return int(buttons.size()); }

private:
    void update(float index);
    std::vector<std::unique_ptr<juce::TextButton>> buttons;
    std::unique_ptr<juce::ParameterAttachment> attachment;
    int columns = 1;
    int gap = 0;
};

// Pulsante con il testo del valore che alterna le scelte (Abs/Rel, Period/Sync, Uniform/Gauss).
class CycleButton final : public juce::TextButton
{
public:
    CycleButton(UiContext&, const juce::String& paramId);

private:
    std::unique_ptr<juce::ParameterAttachment> attachment;
    int numChoices = 2;
    int current = 0;
};

// Pulsante on/off rettangolare (Smooth) o circolare (L, S, attivazione delle voci).
class ToggleParam final : public juce::TextButton
{
public:
    ToggleParam(UiContext&, const juce::String& paramId, const juce::String& text, bool round);

private:
    std::unique_ptr<juce::ButtonParameterAttachment> attachment;
};

// Pulsante piccolo circolare di comando (R, Q): 16 px.
class RoundButton final : public juce::TextButton
{
public:
    RoundButton(const juce::String& letter, const juce::String& tooltip, std::function<void()> action);
};

// Toggle con titolo (Env Follow, Filter, Descriptor Analysis, Calibrate): cerchio 12 px + titolo bold.
class TitleToggle final : public juce::Component, public juce::SettableTooltipClient
{
public:
    TitleToggle(UiContext&, const juce::String& paramId, const juce::String& title, float titlePx = 11.0f);
    void resized() override;
    void paint(juce::Graphics&) override;
    void mouseUp(const juce::MouseEvent&) override;
    bool isOn() const { return circle.getToggleState(); }

private:
    juce::TextButton circle;
    juce::String title;
    float titlePx;
    std::unique_ptr<juce::ButtonParameterAttachment> attachment;
};

// Meter verticali (uscita per canale, voci, ingresso). Valori di picco lineari, caduta di 20 dB/s.
class LevelMeter final : public juce::Component
{
public:
    explicit LevelMeter(int channels = 2, bool numbers = false, int barWidth = 0);
    void setNumChannels(int n);
    int numChannels() const noexcept { return int(levels.size()); }
    // Nuovi picchi (lineari) dall'ultimo aggiornamento; dt in secondi.
    void push(const float* peaks, int n, float dt);
    void paint(juce::Graphics&) override;
    float levelDb(int ch) const { return levels[size_t(ch)]; }

private:
    std::vector<float> levels; // dB
    bool numbers;
    int barWidth;
};

} // namespace cs::ui
