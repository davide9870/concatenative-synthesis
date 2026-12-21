#include "ui/SpeakerSetup.h"

#include <cmath>

namespace cs::ui
{

namespace
{
const char* kVariantTitle[] = { "Ottagono \xc2\xb7 centro frontale", "Ottagono \xc2\xb7 coppia frontale",
                                "Ottagono \xc2\xb7 coppia frontale", "7.0 + centro posteriore" };
const char* kVariantOrder[] = { "ordine canali: circolare", "ordine canali: a coppie L/R",
                                "ordine canali: circolare", "ordine canali: L R C Lss Rss Lrs Rrs Cb" };

int familyOf(int layout)
{
    return layout <= 1 ? layout : 2;
}

juce::String signedDeg(float d)
{
    const auto v = juce::String(std::abs(d), 1) + juce::String::fromUTF8("\xc2\xb0");
    if (std::abs(d) < 0.05f)
        return juce::String("0") + juce::String::fromUTF8("\xc2\xb0");
    return (d < 0.0f ? juce::String::fromUTF8("\xe2\x88\x92") : juce::String("+")) + v;
}

juce::String metres(float v)
{
    const float r = std::abs(v) < 0.005f ? 0.0f : v;
    return (r < 0.0f ? juce::String::fromUTF8("\xe2\x88\x92") : juce::String()) + juce::String(std::abs(r), 2) + " m";
}
} // namespace

SpeakerSetup::SpeakerSetup(UiContext& c, std::function<void()> close) : ctx(c), onClose(std::move(close))
{
    pending = juce::jlimit(0, int(SpeakerLayout::NumLayouts) - 1, int(ctx.value("SpeakerLayout")));
    if (pending >= 2)
        last8 = pending;
    cancelButton.onClick = [this] { cancel(); };
    okButton.onClick = [this] { confirm(); };
    okButton.setToggleState(true, juce::dontSendNotification); // arancione come nella bozza
    addAndMakeVisible(cancelButton);
    addAndMakeVisible(okButton);
    setWantsKeyboardFocus(true);
    setSize(kEditorWidth, kEditorHeight);
    const auto d = dialog();
    cancelButton.setBounds(d.getX() + 942, d.getY() + 598, 59, 20);
    okButton.setBounds(d.getX() + 1019, d.getY() + 598, 60, 20);
}

juce::Rectangle<int> SpeakerSetup::dialog() const
{
    return { (kEditorWidth - kWidth) / 2, (kEditorHeight - kHeight) / 2, kWidth, kHeight };
}

juce::Rectangle<int> SpeakerSetup::familyButton(int f) const
{
    static const int x0[] = { 84, 202, 301 }, x1[] = { 191, 290, 389 };
    const auto d = dialog();
    return { d.getX() + x0[f], d.getY() + 51, x1[f] - x0[f], 49 };
}

juce::Rectangle<int> SpeakerSetup::variantButton(int v) const
{
    static const int x0[] = { 80, 286, 493, 699 }, x1[] = { 279, 485, 691, 942 };
    const auto d = dialog();
    return { d.getX() + x0[v], d.getY() + 111, x1[v] - x0[v], 45 };
}

void SpeakerSetup::choose(int layoutIndex)
{
    pending = juce::jlimit(0, int(SpeakerLayout::NumLayouts) - 1, layoutIndex);
    if (pending >= 2)
        last8 = pending;
    repaint();
}

void SpeakerSetup::confirm()
{
    ctx.set("SpeakerLayout", float(pending));
    if (onClose)
        onClose();
}

void SpeakerSetup::cancel()
{
    if (onClose)
        onClose();
}

bool SpeakerSetup::keyPressed(const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey)
    {
        cancel();
        return true;
    }
    if (k == juce::KeyPress::returnKey)
    {
        confirm();
        return true;
    }
    return false;
}

void SpeakerSetup::mouseUp(const juce::MouseEvent& e)
{
    if (!e.mouseWasClicked())
        return;
    const auto p = e.getPosition();
    for (int f = 0; f < 3; ++f)
        if (familyButton(f).contains(p))
            return choose(f < 2 ? f : last8);
    if (familyOf(pending) == 2)
        for (int v = 0; v < 4; ++v)
            if (variantButton(v).contains(p))
                return choose(2 + v);
}

void SpeakerSetup::drawRing(juce::Graphics& g, juce::Rectangle<float> area, SpeakerLayout layout, juce::Colour dot) const
{
    g.setColour(dot.withAlpha(0.6f));
    g.drawEllipse(area.reduced(2.0f), 1.0f);
    const float rad = area.getWidth() * 0.5f - 2.0f;
    for (const auto& s : speakersFor(layout))
    {
        const float a = juce::degreesToRadians(s.azimuthDeg);
        const float x = area.getCentreX() + std::sin(a) * rad, y = area.getCentreY() - std::cos(a) * rad;
        g.setColour(dot);
        g.fillEllipse(x - 2.5f, y - 2.5f, 5.0f, 5.0f);
    }
}

void SpeakerSetup::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colours::black.withAlpha(0.55f));
    const auto d = dialog();
    const auto dx = d.getX(), dy = d.getY();
    auto T = [&](const juce::String& s, int x, int y, int w, int h, float px, bool bold, juce::Colour c,
                 juce::Justification j = juce::Justification::centredLeft) {
        g.setFont(font(px, bold));
        g.setColour(c);
        g.drawText(s, dx + x, dy + y, w, h, j, false);
    };

    drawPanel(g, d.toFloat(), colours::body);
    g.setColour(colours::deviceBar);
    g.fillRect(d.getX() + 1, d.getY() + 1, d.getWidth() - 2, 26);
    T(juce::String::fromUTF8("Speaker Setup \xe2\x80\x94 Concatenative Synthesis"), 12, 1, 600, 26, 11.0f, true,
      colours::text);

    const auto chosen = static_cast<SpeakerLayout>(pending);
    const int nCh = numChannelsFor(chosen);

    // Layout
    T("Layout", 21, 66, 60, 18, 11.0f, true, colours::text);
    static const char* families[] = { "Stereo", "4.0", "8.0" };
    static const SpeakerLayout familyIcon[] = { SpeakerLayout::Stereo, SpeakerLayout::Quad,
                                                SpeakerLayout::OctFrontPairCircular };
    for (int f = 0; f < 3; ++f)
    {
        const auto r = familyButton(f);
        const bool on = familyOf(pending) == f;
        g.setColour(on ? colours::accent : colours::button);
        g.fillRoundedRectangle(r.toFloat(), 3.0f);
        g.setColour(colours::border);
        g.drawRoundedRectangle(r.toFloat().reduced(0.5f), 3.0f, 1.0f);
        drawRing(g, juce::Rectangle<float>(float(r.getX() + 12), float(r.getCentreY() - 13), 26.0f, 26.0f),
                 familyIcon[f], on ? colours::activeText : colours::text);
        g.setFont(font(12.0f, true));
        g.setColour(on ? colours::activeText : colours::text);
        g.drawText(families[f], r.withTrimmedLeft(46), juce::Justification::centredLeft);
    }
    T(juce::String(nCh) + juce::String::fromUTF8(" canali \xc2\xb7 disposizione standard"), 700, 66, 380, 18, 10.0f,
      false, colours::textDim, juce::Justification::centredRight);

    // Varianti (solo 8.0)
    const bool show8 = familyOf(pending) == 2;
    T("Variante", 21, 119, 60, 18, 11.0f, true, show8 ? colours::text : colours::textDim.withAlpha(0.4f));
    for (int v = 0; v < 4; ++v)
    {
        const auto r = variantButton(v);
        const bool on = show8 && pending == 2 + v;
        const float alpha = show8 ? 1.0f : 0.35f;
        g.setColour((on ? colours::accent : colours::button).withMultipliedAlpha(alpha));
        g.fillRoundedRectangle(r.toFloat(), 3.0f);
        g.setColour(colours::border);
        g.drawRoundedRectangle(r.toFloat().reduced(0.5f), 3.0f, 1.0f);
        const auto ink = (on ? colours::activeText : colours::text).withMultipliedAlpha(alpha);
        drawRing(g, juce::Rectangle<float>(float(r.getX() + 10), float(r.getCentreY() - 13), 26.0f, 26.0f),
                 static_cast<SpeakerLayout>(2 + v), ink);
        g.setFont(font(11.0f, true));
        g.setColour(ink);
        g.drawText(juce::String::fromUTF8(kVariantTitle[v]), r.getX() + 46, r.getY() + 7, r.getWidth() - 50, 16,
                   juce::Justification::centredLeft);
        g.setFont(font(9.5f));
        g.setColour(on ? colours::activeText : colours::textDim.withMultipliedAlpha(alpha));
        g.drawText(kVariantOrder[v], r.getX() + 46, r.getY() + 23, r.getWidth() - 50, 14,
                   juce::Justification::centredLeft);
    }

    // Tabella
    drawPanel(g, juce::Rectangle<float>(float(dx + 22), float(dy + 166), 614.0f, 421.0f), colours::panel);
    static const char* heads[] = { "x", "y", "z", "azim", "elev", "dist", "ch" };
    static const int right[] = { 210, 294, 378, 456, 503, 578, 618 };
    for (int c = 0; c < 7; ++c)
        T(heads[c], right[c] - 60, 179, 60, 16, 10.0f, true, colours::textDim, juce::Justification::centredRight);
    const auto& spk = speakersFor(chosen);
    for (size_t i = 0; i < spk.size(); ++i)
    {
        const int y = 203 + int(i) * 24;
        g.setColour(juce::Colour(0xff333333));
        g.fillRect(dx + 30, dy + y + 22, 598, 1);
        const float a = juce::degreesToRadians(spk[i].azimuthDeg);
        const float x = std::sin(a) * spk[i].distance, yy = std::cos(a) * spk[i].distance;
        const juce::String label(spk[i].label);
        const bool named = label.isNotEmpty() && !label.containsOnly("0123456789");
        T("speaker #" + juce::String(int(i) + 1) + (named ? " (" + label + ")" : juce::String()),
          38, y, 140, 22, 10.0f, false, colours::text);
        const juce::String cells[] = { metres(x), metres(yy), metres(0.0f), signedDeg(spk[i].azimuthDeg),
                                       juce::String(int(std::lround(spk[i].elevationDeg))) + juce::String::fromUTF8("\xc2\xb0"),
                                       juce::String(spk[i].distance, 2) + " m", juce::String(int(i) + 1) };
        for (int c = 0; c < 7; ++c)
            T(cells[c], right[c] - 80, y, 80, 22, 10.0f, false, c == 3 ? colours::accent : colours::text,
              juce::Justification::centredRight);
    }
    T(juce::String::fromUTF8("Azimut 0\xc2\xb0 = fronte, valori positivi verso destra. Il numero di canale corrisponde "
                             "all'uscita del plugin e alla numerazione sotto i meter."),
      30, 544, 600, 34, 9.5f, false, colours::textDim, juce::Justification::topLeft);

    // Vista dall'alto 430 × 430, raggio 1 m
    const auto view = juce::Rectangle<float>(float(dx + 649), float(dy + 167), 430.0f, 430.0f);
    g.setColour(juce::Colour(0xff151515));
    g.fillRect(view);
    g.setColour(colours::border);
    g.drawRect(view, 1.0f);
    const auto c = view.getCentre();
    const float R = 147.0f;
    g.setColour(juce::Colour(0xff2a2a2a));
    g.fillEllipse(c.x - R, c.y - R, 2.0f * R, 2.0f * R);
    g.setColour(juce::Colour(0xff555555));
    g.drawLine(view.getX(), c.y, view.getRight(), c.y, 1.0f);
    g.drawLine(c.x, view.getY(), c.x, view.getBottom(), 1.0f);
    g.setColour(colours::text);
    g.drawEllipse(c.x - 5.0f, c.y - 5.0f, 10.0f, 10.0f, 1.0f);
    g.setFont(font(10.0f));
    g.setColour(colours::text);
    g.drawText("+y front", int(c.x) + 6, int(view.getY()) + 6, 80, 14, juce::Justification::centredLeft);
    g.drawText(juce::String::fromUTF8("\xe2\x88\x92y back"), int(c.x) + 6, int(view.getBottom()) - 20, 80, 14,
               juce::Justification::centredLeft);
    g.drawText(juce::String::fromUTF8("left \xe2\x88\x92x"), int(view.getX()) + 4, int(c.y) + 4, 80, 14,
               juce::Justification::centredLeft);
    g.drawText("right +x", int(view.getRight()) - 84, int(c.y) + 4, 80, 14, juce::Justification::centredRight);
    g.setColour(colours::textDim);
    g.drawText(juce::String::fromUTF8("vista dall'alto \xc2\xb7 raggio 1 m"), int(view.getRight()) - 184,
               int(view.getBottom()) - 20, 180, 14, juce::Justification::centredRight);
    for (size_t i = 0; i < spk.size(); ++i)
    {
        const float a = juce::degreesToRadians(spk[i].azimuthDeg);
        const auto p = juce::Point<float>(c.x + std::sin(a) * R * spk[i].distance, c.y - std::cos(a) * R * spk[i].distance);
        const auto box = juce::Rectangle<float>(28.0f, 28.0f).withCentre(p);
        g.setColour(juce::Colour(0xff1b1b1b));
        g.fillRoundedRectangle(box, 3.0f);
        g.setColour(colours::accent);
        g.drawRoundedRectangle(box, 3.0f, 1.5f);
        g.setFont(font(11.0f, true));
        g.drawText(juce::String(int(i) + 1), box, juce::Justification::centred);
    }
}

} // namespace cs::ui
