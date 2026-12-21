#pragma once

// Interfaccia del plugin (Milestone 7, artboard A): finestra 1520 × 652 ridimensionabile in proporzione
// (100 %, 125 %, 150 % dal menu della barra, oppure trascinando l'angolo).

#include "ui/Sections.h"
#include "ui/SpeakerSetup.h"
#include "ui/UiTheme.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <vector>

namespace cs
{
class ConcatSynthProcessor;
}

namespace cs::ui
{

// Contenuto a scala 1×: barra del device, pannelli e Speaker Setup.
class EditorContent final : public juce::Component, public EditorHost, private juce::Timer
{
public:
    EditorContent(ConcatSynthProcessor&, UiContext&, std::function<void(float)> setScale,
                  std::function<float()> getScale, std::function<void(bool)> setTooltips);
    ~EditorContent() override;

    // EditorHost
    ConcatSynthProcessor& processor() override { return proc; }
    UiContext& context() override { return ctx; }
    void openSpeakerSetup() override;
    void closeSpeakerSetup();
    SpeakerSetup* speakerSetup() noexcept { return setup.get(); }

    void paint(juce::Graphics&) override;
    void tickAll(float dt); // usato anche dai test
    const std::vector<Section*>& sections() const noexcept { return sectionList; }

private:
    void timerCallback() override;
    template <class S>
    S& addSection()
    {
        auto s = std::make_unique<S>(*this);
        auto& ref = *s;
        addAndMakeVisible(ref);
        sectionList.push_back(&ref);
        owned.push_back(std::move(s));
        return ref;
    }

    ConcatSynthProcessor& proc;
    UiContext& ctx;
    std::vector<std::unique_ptr<Section>> owned;
    std::vector<Section*> sectionList;
    std::unique_ptr<RoundButton> scaleButton, helpButton, menuButton;
    std::unique_ptr<SpeakerSetup> setup;
    std::function<void(float)> setScale;
    std::function<float()> getScale;
    std::function<void(bool)> setTooltips;
    bool tooltipsOn = true;
    double lastTick = 0.0;
};

class PluginEditor final : public juce::AudioProcessorEditor
{
public:
    explicit PluginEditor(ConcatSynthProcessor&);
    ~PluginEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    void setScale(float scale); // 1.0, 1.25, 1.5 (salvata nello stato)
    float getScale() const noexcept { return scale; }
    EditorContent& getContent() noexcept { return *content; }
    UiContext& getContext() noexcept { return ctx; }

    static constexpr float kMinScale = 1.0f, kMaxScale = 1.5f;

private:
    ConcatSynthProcessor& proc;
    LookAndFeel lnf;
    UiContext ctx;
    std::unique_ptr<EditorContent> content;
    std::unique_ptr<juce::TooltipWindow> tooltips;
    float scale = 1.0f;
};

} // namespace cs::ui
