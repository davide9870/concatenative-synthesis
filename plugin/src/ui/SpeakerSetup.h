#pragma once

// Speaker Setup (artboard "A · Speaker Setup"): finestra modale di 1100 × 640 px sopra l'editor, con
// layout, varianti 8.0, tabella delle posizioni e vista dall'alto. OK scrive SpeakerLayout, Cancel annulla.

#include "cs/SpeakerLayouts.h"
#include "ui/Widgets.h"

#include <functional>

namespace cs::ui
{

class SpeakerSetup final : public juce::Component
{
public:
    SpeakerSetup(UiContext&, std::function<void()> onClose);

    void paint(juce::Graphics&) override;
    void mouseUp(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;

    int pendingLayout() const noexcept { return pending; }
    void choose(int layoutIndex);
    void confirm();
    void cancel();

    static constexpr int kWidth = 1100, kHeight = 640;

private:
    juce::Rectangle<int> dialog() const;
    juce::Rectangle<int> familyButton(int family) const; // 0 Stereo, 1 4.0, 2 8.0
    juce::Rectangle<int> variantButton(int variant) const; // 0..3 = layout 2..5
    void drawRing(juce::Graphics&, juce::Rectangle<float> area, SpeakerLayout, juce::Colour dot) const;

    UiContext& ctx;
    std::function<void()> onClose;
    int pending = 0;
    int last8 = int(SpeakerLayout::OctFrontPairPairwise);
    juce::TextButton cancelButton { "Cancel" }, okButton { "OK" };
};

} // namespace cs::ui
