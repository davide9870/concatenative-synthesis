#pragma once

// Aspetto dell'interfaccia (Milestone 7): colori, font e LookAndFeel dalla design-spec (artboard A).
// Tutte le misure sono in pixel dell'artboard a scala 1× (finestra 1520 × 652).

#include <juce_gui_basics/juce_gui_basics.h>

namespace cs::ui
{

namespace colours
{
inline const juce::Colour window { 0xff1b1b1b };       // sfondo della finestra
inline const juce::Colour body { 0xff2c2c2c };         // corpo del device
inline const juce::Colour panel { 0xff262626 };        // pannello di sezione
inline const juce::Colour border { 0xff000000 };       // bordo 1 px
inline const juce::Colour text { 0xffdcdcdc };
inline const juce::Colour textDim { 0xffa8a8a8 };
inline const juce::Colour accent { 0xffffa82e };       // arancione
inline const juce::Colour accentBlue { 0xff62b6e8 };   // Duration, Width, Spread, Chance, pesi, gain delle voci
inline const juce::Colour button { 0xff383838 };
inline const juce::Colour field { 0xff1b1b1b };        // campo numerico e menu
inline const juce::Colour knobTrack { 0xff555555 };
inline const juce::Colour meter { 0xff3fd06b };
inline const juce::Colour viewBg { 0xff120c0a };       // viste Play, Analyze, Edit
inline const juce::Colour viewLabel { 0xff5fd4e0 };    // etichette delle viste Analyze ed Edit
inline const juce::Colour deviceBar { 0xff3a4a52 };
inline const juce::Colour activeText { 0xff111111 };   // testo dei tab attivi
} // namespace colours

inline constexpr int kEditorWidth = 1520;
inline constexpr int kEditorHeight = 652;
inline constexpr float kDisabledAlpha = 0.45f; // pannello attenuato (Live Audio in XY Control)

// Inter (OFL) con cifre tabulari già applicate (InterTab, generato con pyftfeatfreeze -f tnum).
// px = dimensione CSS dell'artboard (altezza dell'em).
juce::Font font(float px, bool bold = false);

class LookAndFeel final : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();

    juce::Typeface::Ptr getTypefaceForFont(const juce::Font&) override;

    // Knob: diametro 30 px, arco di 270° da 225°, spessore 3 px.
    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end,
                          juce::Slider&) override;
    // Fader verticali (binario 4 px, cursore a triangolo bianco) e campi numerici (LinearBarVertical).
    void drawLinearSlider(juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                          juce::Slider::SliderStyle, juce::Slider&) override;
    juce::Label* createSliderTextBox(juce::Slider&) override;
    juce::Font getLabelFont(juce::Label&) override;

    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    juce::Font getTextButtonFont(juce::TextButton&, int) override;

    void drawTableHeaderBackground(juce::Graphics&, juce::TableHeaderComponent&) override;
    void drawTableHeaderColumn(juce::Graphics&, juce::TableHeaderComponent&, const juce::String& name, int id, int w,
                               int h, bool over, bool down, int flags) override;
    void drawComboBox(juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    void positionComboBoxText(juce::ComboBox&, juce::Label&) override;

    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground(juce::Graphics&, int w, int h) override;
    void drawPopupMenuSectionHeader(juce::Graphics&, const juce::Rectangle<int>&, const juce::String&) override;
    void drawPopupMenuItem(juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                           bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                           const juce::String& shortcutKeyText, const juce::Drawable* icon,
                           const juce::Colour* textColour) override;
    void getIdealPopupMenuItemSize(const juce::String& text, bool isSeparator, int standardMenuItemHeight,
                                   int& idealWidth, int& idealHeight) override;

    juce::Rectangle<int> getTooltipBounds(const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void drawTooltip(juce::Graphics&, const juce::String&, int w, int h) override;

private:
    juce::Typeface::Ptr regular, bold;
};

// Pannello di sezione: #262626, bordo nero 1 px, raggio 3 px.
void drawPanel(juce::Graphics&, juce::Rectangle<float> r, juce::Colour fill = colours::panel);

} // namespace cs::ui
