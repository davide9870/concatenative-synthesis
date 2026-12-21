#include "ui/UiTheme.h"

#include "BinaryData.h"

namespace cs::ui
{

namespace
{
struct Typefaces
{
    juce::Typeface::Ptr regular = juce::Typeface::createSystemTypefaceFor(BinaryData::InterTabRegular_ttf,
                                                                           BinaryData::InterTabRegular_ttfSize);
    juce::Typeface::Ptr bold = juce::Typeface::createSystemTypefaceFor(BinaryData::InterTabBold_ttf,
                                                                        BinaryData::InterTabBold_ttfSize);
};

const Typefaces& typefaces()
{
    static const Typefaces t;
    return t;
}
} // namespace

juce::Font font(float px, bool bold)
{
    const auto& t = typefaces();
    return juce::Font(juce::FontOptions(bold ? t.bold : t.regular).withPointHeight(px));
}

void drawPanel(juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill)
{
    g.setColour(fill);
    g.fillRoundedRectangle(r.reduced(0.5f), 3.0f);
    g.setColour(colours::border);
    g.drawRoundedRectangle(r.reduced(0.5f), 3.0f, 1.0f);
}

LookAndFeel::LookAndFeel()
    : regular(typefaces().regular), bold(typefaces().bold)
{
    using namespace colours;
    setColour(juce::ResizableWindow::backgroundColourId, window);
    setColour(juce::Label::textColourId, text);
    setColour(juce::TextButton::buttonColourId, button);
    setColour(juce::TextButton::buttonOnColourId, accent);
    setColour(juce::TextButton::textColourOffId, text);
    setColour(juce::TextButton::textColourOnId, activeText);
    setColour(juce::ComboBox::backgroundColourId, field);
    setColour(juce::ComboBox::textColourId, text);
    setColour(juce::ComboBox::outlineColourId, border);
    setColour(juce::ComboBox::arrowColourId, text);
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff1e1e1e));
    setColour(juce::PopupMenu::textColourId, text);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xff3a3a3a));
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour(juce::PopupMenu::headerTextColourId, textDim);
    setColour(juce::Slider::rotarySliderFillColourId, accent);
    setColour(juce::Slider::rotarySliderOutlineColourId, knobTrack);
    setColour(juce::Slider::backgroundColourId, field);
    setColour(juce::Slider::trackColourId, field);
    setColour(juce::Slider::thumbColourId, juce::Colours::white);
    setColour(juce::Slider::textBoxTextColourId, text);
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxHighlightColourId, accent.withAlpha(0.4f));
    setColour(juce::TextEditor::backgroundColourId, field);
    setColour(juce::TextEditor::textColourId, text);
    setColour(juce::TextEditor::highlightColourId, accent.withAlpha(0.4f));
    setColour(juce::TextEditor::outlineColourId, border);
    setColour(juce::TextEditor::focusedOutlineColourId, accent);
    setColour(juce::CaretComponent::caretColourId, accent);
    setColour(juce::TooltipWindow::backgroundColourId, juce::Colour(0xff111111));
    setColour(juce::TooltipWindow::textColourId, text);
    setColour(juce::TooltipWindow::outlineColourId, accent.withAlpha(0.6f));
    setDefaultSansSerifTypeface(regular);
}

juce::Typeface::Ptr LookAndFeel::getTypefaceForFont(const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return f.isBold() ? bold : regular;
    return LookAndFeel_V4::getTypefaceForFont(f);
}

void LookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                   juce::Slider& s)
{
    // Knob di Live: arco di fondo grigio e arco del valore colorato, nessun cursore.
    const auto bounds = juce::Rectangle<float>(float(x), float(y), float(w), float(h));
    const float d = juce::jmin(30.0f, bounds.getWidth(), bounds.getHeight());
    const auto r = juce::Rectangle<float>(d, d).withCentre(bounds.getCentre()).reduced(1.5f);
    const float angle = start + pos * (end - start);
    const float alpha = s.isEnabled() ? 1.0f : 0.5f;

    juce::Path track;
    track.addCentredArc(r.getCentreX(), r.getCentreY(), r.getWidth() * 0.5f, r.getHeight() * 0.5f, 0.0f, start, end, true);
    g.setColour(s.findColour(juce::Slider::rotarySliderOutlineColourId).withMultipliedAlpha(alpha));
    g.strokePath(track, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));

    // Arco del valore: dal minimo, oppure dal centro per i parametri bipolari (Pan, Transp, X, Y…).
    const bool bipolar = s.getProperties().getWithDefault("bipolar", false);
    const float from = bipolar ? (start + end) * 0.5f : start;
    if (std::abs(angle - from) > 0.001f)
    {
        juce::Path value;
        value.addCentredArc(r.getCentreX(), r.getCentreY(), r.getWidth() * 0.5f, r.getHeight() * 0.5f, 0.0f,
                            juce::jmin(from, angle), juce::jmax(from, angle), true);
        g.setColour(s.findColour(juce::Slider::rotarySliderFillColourId).withMultipliedAlpha(alpha));
        g.strokePath(value, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
    }
}

void LookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float minPos,
                                   float maxPos, juce::Slider::SliderStyle style, juce::Slider& s)
{
    const auto area = juce::Rectangle<float>(float(x), float(y), float(w), float(h));
    if (style == juce::Slider::LinearBar || style == juce::Slider::LinearBarVertical)
    {
        // Campo numerico: riquadro scuro con bordo nero; il testo è il text box sovrapposto.
        // "plain": solo testo (viste Analyze ed Edit).
        if (s.getProperties().getWithDefault("plain", false))
            return;
        auto box = s.getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(s.findColour(juce::Slider::backgroundColourId));
        g.fillRect(box);
        g.setColour(colours::border);
        g.drawRect(box, 1.0f);
        return;
    }

    if (style == juce::Slider::LinearVertical)
    {
        // Fader: binario di 4 px e triangolo bianco che punta verso il binario.
        const float railX = area.getCentreX() - 2.0f;
        const auto rail = juce::Rectangle<float>(railX, area.getY(), 4.0f, area.getHeight());
        g.setColour(colours::border);
        g.fillRect(rail.expanded(1.0f, 0.0f));
        g.setColour(colours::field.brighter(0.15f));
        g.fillRect(rail);
        juce::Path tri;
        const float ty = juce::jlimit(area.getY(), area.getBottom(), pos);
        tri.addTriangle(railX + 4.0f, ty, railX + 13.0f, ty - 6.0f, railX + 13.0f, ty + 6.0f);
        g.setColour(s.findColour(juce::Slider::thumbColourId).withMultipliedAlpha(s.isEnabled() ? 1.0f : 0.5f));
        g.fillPath(tri);
        return;
    }
    LookAndFeel_V4::drawLinearSlider(g, x, y, w, h, pos, minPos, maxPos, style, s);
}

juce::Label* LookAndFeel::createSliderTextBox(juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox(s);
    l->setFont(font(10.0f));
    l->setJustificationType(s.getProperties().getWithDefault("right", false) ? juce::Justification::centredRight
                                                                               : juce::Justification::centred);
    l->setColour(juce::Label::textColourId, s.findColour(juce::Slider::textBoxTextColourId));
    l->setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour(juce::Label::outlineColourId, juce::Colours::transparentBlack);
    l->setColour(juce::Label::backgroundWhenEditingColourId, colours::field);
    l->setColour(juce::Label::textWhenEditingColourId, colours::text);
    l->setColour(juce::Label::outlineWhenEditingColourId, colours::accent);
    return l;
}

juce::Font LookAndFeel::getLabelFont(juce::Label& l)
{
    return l.getFont();
}

void LookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour& bg, bool over,
                                       bool down)
{
    const auto r = b.getLocalBounds().toFloat();
    const bool round = b.getProperties().getWithDefault("round", false);
    const bool on = b.getToggleState();
    auto fill = on ? b.findColour(juce::TextButton::buttonOnColourId) : bg;
    if (over && !on)
        fill = fill.brighter(0.08f);
    if (down)
        fill = fill.darker(0.1f);
    if (!b.isEnabled())
        fill = fill.withMultipliedAlpha(0.5f);

    if (round)
    {
        // Pulsanti piccoli circolari R / Q / L (16 px) e pallini di attivazione.
        const auto c = r.reduced(0.5f);
        g.setColour(fill);
        g.fillEllipse(c);
        g.setColour(colours::border);
        g.drawEllipse(c, 1.0f);
        return;
    }
    // Viste Analyze ed Edit: "pill" = contorno arancione arrotondato, "outline" = contorno rettangolare;
    // pieni di arancione quando attivi.
    const bool pill = b.getProperties().getWithDefault("pill", false);
    if (pill || b.getProperties().getWithDefault("outline", false))
    {
        const auto c = r.reduced(0.75f);
        const float radius = pill ? c.getHeight() * 0.5f : 1.0f;
        const float a = b.isEnabled() ? 1.0f : 0.4f;
        if (on || down)
        {
            g.setColour(colours::accent.withMultipliedAlpha(a * (down && !on ? 0.35f : 1.0f)));
            g.fillRoundedRectangle(c, radius);
        }
        else if (over)
        {
            g.setColour(colours::accent.withAlpha(0.12f));
            g.fillRoundedRectangle(c, radius);
        }
        g.setColour(colours::accent.withMultipliedAlpha(a));
        g.drawRoundedRectangle(c, radius, 1.5f);
        return;
    }
    const bool grid = b.getProperties().getWithDefault("tab", false);
    g.setColour(fill);
    if (grid)
        g.fillRect(r); // i tab hanno separatori neri da 1 px, disegnati dal contenitore
    else
    {
        g.fillRoundedRectangle(r.reduced(0.5f), 2.0f);
        g.setColour(colours::border);
        g.drawRoundedRectangle(r.reduced(0.5f), 2.0f, 1.0f);
    }
}

juce::Font LookAndFeel::getTextButtonFont(juce::TextButton& b, int)
{
    const bool round = b.getProperties().getWithDefault("round", false);
    if (b.getProperties().getWithDefault("pill", false) || b.getProperties().getWithDefault("outline", false))
        return font(11.0f);
    return font(round ? 9.0f : 10.0f);
}

void LookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont(getTextButtonFont(b, b.getHeight()));
    auto c = b.findColour(b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
    if (!b.isEnabled())
        c = c.withMultipliedAlpha(0.5f);
    g.setColour(c);
    g.drawFittedText(b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, 1, 0.8f);
}

void LookAndFeel::drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto r = juce::Rectangle<float>(float(w), float(h)).reduced(0.5f);
    g.setColour(box.findColour(juce::ComboBox::backgroundColourId));
    g.fillRect(r);
    g.setColour(box.findColour(juce::ComboBox::outlineColourId));
    g.drawRect(r, 1.0f);
    // Freccia ▼ a destra.
    const float ax = float(w) - 13.0f, ay = float(h) * 0.5f - 2.5f;
    juce::Path arrow;
    arrow.addTriangle(ax, ay, ax + 8.0f, ay, ax + 4.0f, ay + 6.0f);
    g.setColour(box.findColour(juce::ComboBox::arrowColourId).withMultipliedAlpha(box.isEnabled() ? 1.0f : 0.5f));
    g.fillPath(arrow);
}

juce::Font LookAndFeel::getComboBoxFont(juce::ComboBox&)
{
    return font(10.0f);
}

void LookAndFeel::positionComboBoxText(juce::ComboBox& box, juce::Label& label)
{
    label.setBounds(4, 0, box.getWidth() - 20, box.getHeight());
    label.setFont(getComboBoxFont(box));
    label.setJustificationType(box.getJustificationType());
}

void LookAndFeel::drawTableHeaderBackground(juce::Graphics& g, juce::TableHeaderComponent& header)
{
    g.fillAll(colours::field);
    g.setColour(colours::knobTrack);
    g.fillRect(0, header.getHeight() - 1, header.getWidth(), 1);
}

void LookAndFeel::drawTableHeaderColumn(juce::Graphics& g, juce::TableHeaderComponent&, const juce::String& name, int,
                                        int w, int h, bool, bool, int)
{
    g.setColour(colours::text);
    g.setFont(font(11.0f, true));
    g.drawText(name, 6, 0, w - 8, h, juce::Justification::centredLeft, true);
    g.setColour(colours::border);
    g.fillRect(w - 1, 0, 1, h);
}

juce::Font LookAndFeel::getPopupMenuFont()
{
    return font(11.0f);
}

void LookAndFeel::drawPopupMenuBackground(juce::Graphics& g, int w, int h)
{
    g.fillAll(findColour(juce::PopupMenu::backgroundColourId));
    g.setColour(colours::border);
    g.drawRect(0, 0, w, h, 1);
}

void LookAndFeel::drawPopupMenuSectionHeader(juce::Graphics& g, const juce::Rectangle<int>& area,
                                             const juce::String& name)
{
    g.setFont(font(8.5f));
    g.setColour(findColour(juce::PopupMenu::headerTextColourId));
    g.drawFittedText(name.toUpperCase(), area.reduced(10, 0), juce::Justification::bottomLeft, 2);
}

void LookAndFeel::drawPopupMenuItem(juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator,
                                    bool isActive, bool isHighlighted, bool isTicked, bool hasSubMenu,
                                    const juce::String& text, const juce::String& shortcutKeyText,
                                    const juce::Drawable* icon, const juce::Colour* textColour)
{
    if (isSeparator || hasSubMenu || icon != nullptr)
    {
        LookAndFeel_V4::drawPopupMenuItem(g, area, isSeparator, isActive, isHighlighted, isTicked, hasSubMenu, text,
                                          shortcutKeyText, icon, textColour);
        return;
    }
    if (isHighlighted && isActive)
    {
        g.setColour(findColour(juce::PopupMenu::highlightedBackgroundColourId));
        g.fillRect(area);
    }
    g.setFont(getPopupMenuFont());
    g.setColour(isActive ? findColour(isHighlighted ? juce::PopupMenu::highlightedTextColourId
                                                    : juce::PopupMenu::textColourId)
                         : colours::textDim.withAlpha(0.5f));
    auto r = area.withTrimmedLeft(12);
    if (isTicked)
        g.drawText(juce::String::fromUTF8("\xe2\x9c\x93"), r.removeFromLeft(10), juce::Justification::centredLeft);
    else
        r.removeFromLeft(10);
    g.drawFittedText(text, r.withTrimmedLeft(2), juce::Justification::centredLeft, 1);
}

void LookAndFeel::getIdealPopupMenuItemSize(const juce::String& text, bool isSeparator, int standardMenuItemHeight,
                                            int& idealWidth, int& idealHeight)
{
    LookAndFeel_V4::getIdealPopupMenuItemSize(text, isSeparator, standardMenuItemHeight, idealWidth, idealHeight);
    if (!isSeparator)
        idealHeight = 19;
}

juce::Rectangle<int> LookAndFeel::getTooltipBounds(const juce::String& tip, juce::Point<int> pos,
                                                   juce::Rectangle<int> parent)
{
    juce::AttributedString s;
    s.append(tip, font(10.0f), colours::text);
    juce::TextLayout tl;
    tl.createLayoutWithBalancedLineLengths(s, 260.0f);
    const int w = int(tl.getWidth()) + 14, h = int(tl.getHeight()) + 10;
    return juce::Rectangle<int>(pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 12,
                                pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h)
        .constrainedWithin(parent);
}

void LookAndFeel::drawTooltip(juce::Graphics& g, const juce::String& tip, int w, int h)
{
    g.fillAll(findColour(juce::TooltipWindow::backgroundColourId));
    g.setColour(findColour(juce::TooltipWindow::outlineColourId));
    g.drawRect(0, 0, w, h, 1);
    juce::AttributedString s;
    s.append(tip, font(10.0f), colours::text);
    juce::TextLayout tl;
    tl.createLayoutWithBalancedLineLengths(s, 260.0f);
    tl.draw(g, juce::Rectangle<float>(float(w), float(h)).reduced(7.0f, 5.0f));
}

} // namespace cs::ui
