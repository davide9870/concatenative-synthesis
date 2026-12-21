#pragma once

// Pannelli dell'artboard A. Ogni pannello conosce il proprio rettangolo nella finestra 1520 × 652 e
// posiziona i controlli con le coordinate assolute misurate sulle bozze (vedi docs/design-spec.md).

#include "ui/CorpusViews.h"
#include "ui/UiCommands.h"
#include "ui/Views.h"
#include "ui/Widgets.h"

#include <array>
#include <memory>
#include <vector>

namespace cs
{
class ConcatSynthProcessor;
}

namespace cs::ui
{

// Servizi dell'editor a disposizione dei pannelli.
struct EditorHost
{
    virtual ~EditorHost() = default;
    virtual ConcatSynthProcessor& processor() = 0;
    virtual UiContext& context() = 0;
    virtual void openSpeakerSetup() = 0;
};

class Section : public juce::Component
{
public:
    Section(EditorHost&, juce::Rectangle<int> absBounds);
    void paint(juce::Graphics&) override;
    // 30 Hz, dal timer dell'editor: meter, visibilità che dipende dai parametri, testi.
    virtual void tick(float /*dt*/) {}

protected:
    virtual void paintContent(juce::Graphics&) {}
    // Posiziona un figlio con coordinate assolute dell'artboard.
    template <class C>
    C& place(C& c, int x, int y, int w, int h)
    {
        addAndMakeVisible(c);
        c.setBounds(x - origin.x, y - origin.y, w, h);
        return c;
    }
    // Knob con il titolo centrato in (cx, titleY).
    Knob& knob(std::unique_ptr<Knob>& slot, const juce::String& id, const juce::String& title, int cx, int titleY,
               juce::Colour accent = colours::accent, const juce::String& varId = {}, int width = 60,
               bool showUnit = true);
    void text(juce::Graphics&, const juce::String&, int x, int y, int w, int h, float px = 10.0f, bool bold = false,
              juce::Colour c = colours::text, juce::Justification j = juce::Justification::centredLeft) const;
    RoundButton& roundButton(std::unique_ptr<RoundButton>& slot, const juce::String& letter, const juce::String& tip,
                             int x, int y, std::function<void()> action);

    EditorHost& host;
    UiContext& ctx;
    juce::Point<int> origin;
    std::vector<std::unique_ptr<juce::Component>> owned;
};

// ------------------------------------------------------------------------- colonna sinistra

class SoundCorpusSection final : public Section
{
public:
    explicit SoundCorpusSection(EditorHost&);

private:
    void paintContent(juce::Graphics&) override;
    juce::TextButton clear { "Clear" };
};

class VoicesSection final : public Section
{
public:
    explicit VoicesSection(EditorHost&);
    void tick(float dt) override;

private:
    void paintContent(juce::Graphics&) override;
    struct Row
    {
        std::unique_ptr<LevelMeter> meter;
        std::unique_ptr<juce::Label> name;
        std::unique_ptr<ToggleParam> active, solo;
        std::unique_ptr<NumberField> gain, transp, pan;
        std::unique_ptr<juce::TextButton> select;
    };
    std::array<Row, 8> rows;
    std::unique_ptr<RoundButton> reset;
    std::unique_ptr<juce::ParameterAttachment> selection;
};

class NavigationSection final : public Section
{
public:
    explicit NavigationSection(EditorHost&);

private:
    void paintContent(juce::Graphics&) override;
    std::unique_ptr<Knob> x, y;
    std::unique_ptr<NumberField> radius, neighbors;
    std::unique_ptr<ParamMenu> quantize;
    std::unique_ptr<RoundButton> reset;
};

// ------------------------------------------------------------------------- centro (Corpus Editor)

class CorpusEditorSection final : public Section
{
public:
    explicit CorpusEditorSection(EditorHost&);
    void tick(float dt) override;
    CorpusPlayView& playView() noexcept { return *play; }
    AnalyzeView& analyzeView() noexcept { return *analyzeV; }
    EditView& editView() noexcept { return *editV; }

private:
    void paintContent(juce::Graphics&) override;
    std::unique_ptr<TabGroup> viewTabs;
    std::unique_ptr<ParamMenu> menuX, menuY, menuSize, menuColor;
    std::unique_ptr<RoundButton> descrReset;
    std::unique_ptr<CorpusPlayView> play;
    std::unique_ptr<AnalyzeView> analyzeV;
    std::unique_ptr<EditView> editV;
    juce::TextButton selectLast { "Select" };
    int view = -1, shownVoice = -1;
};

// ------------------------------------------------------------------------- colonna destra

class ControlModeSection final : public Section
{
public:
    explicit ControlModeSection(EditorHost&);
    void tick(float dt) override;

private:
    void paintContent(juce::Graphics&) override;
    std::unique_ptr<TabGroup> mode, input;
    std::unique_ptr<Knob> gain;
    LevelMeter meter { 1 };
    juce::String peakText { "-inf" };
    float peakHoldDb = -100.0f;
};

class EnvFollowSection final : public Section
{
public:
    explicit EnvFollowSection(EditorHost&);
    void tick(float dt) override;

private:
    void paintContent(juce::Graphics&) override;
    std::unique_ptr<TitleToggle> enable;
    std::unique_ptr<Knob> sharpness, gate, attack, release;
    float outDb = 0.0f;
};

class TriggerSection final : public Section
{
public:
    explicit TriggerSection(EditorHost&);
    void tick(float dt) override;

private:
    void paintContent(juce::Graphics&) override;
    std::unique_ptr<TabGroup> mode;
    std::unique_ptr<CycleButton> periodMode;
    std::unique_ptr<Knob> period, chance;
    std::unique_ptr<ParamMenu> sync;
    std::unique_ptr<NumberField> syncVar;
    std::unique_ptr<RoundButton> quantize;
};

class LiveAudioSection final : public Section
{
public:
    explicit LiveAudioSection(EditorHost&);
    void tick(float dt) override;

private:
    void paintContent(juce::Graphics&) override;
    std::unique_ptr<ParamMenu> audioType;
    std::array<std::unique_ptr<Fader>, 4> weights;
    std::unique_ptr<RoundButton> weightsReset, analysisReset, calibrationReset;
    std::unique_ptr<TitleToggle> analysis, calibrate;
    std::unique_ptr<NumberField> win, hop, thresh;
    std::array<float, 4> display {};
};

class EnvParamsSection final : public Section
{
public:
    explicit EnvParamsSection(EditorHost&);
    void tick(float dt) override;

private:
    void paintContent(juce::Graphics&) override;
    std::unique_ptr<Knob> reverse, durationAbs, durationRel, attack, release;
    std::unique_ptr<CycleButton> durationMode;
    std::unique_ptr<NumberField> durationVar, attackCurve, releaseCurve;
    std::unique_ptr<ToggleParam> link;
    std::unique_ptr<RoundButton> reset, quantize;
    std::unique_ptr<EnvLinker> linker;
};

class EnvelopeViewSection final : public Section
{
public:
    explicit EnvelopeViewSection(EditorHost&);
    void tick(float dt) override;

private:
    void paintContent(juce::Graphics&) override;
    std::unique_ptr<ParamMenu> shape;
    std::unique_ptr<EnvelopeView> view;
};

class FilterSection final : public Section
{
public:
    explicit FilterSection(EditorHost&);

private:
    void paintContent(juce::Graphics&) override;
    std::unique_ptr<TitleToggle> enable;
    std::unique_ptr<FilterTypeGrid> types;
    std::unique_ptr<Knob> freq, q, gain;
    std::unique_ptr<RoundButton> reset;
};

class TranspGainSection final : public Section
{
public:
    explicit TranspGainSection(EditorHost&);

private:
    std::unique_ptr<Knob> transp, gain;
    std::unique_ptr<RoundButton> reset;
};

class OutputSection final : public Section
{
public:
    explicit OutputSection(EditorHost&);
    void tick(float dt) override;

private:
    void paintContent(juce::Graphics&) override;
    std::unique_ptr<ParamMenu> speakers;
    juce::TextButton setup { "Setup..." };
    std::unique_ptr<RoundButton> reset, varRateQ;
    std::unique_ptr<ToggleParam> directOn, smooth;
    std::unique_ptr<Fader> direct;
    std::unique_ptr<Knob> pan, width, spread, varRate, distance, scatter;
    std::unique_ptr<TabGroup> distribution;
    LevelMeter meters { 8, true, 9 };
    juce::String directText;
};

} // namespace cs::ui
