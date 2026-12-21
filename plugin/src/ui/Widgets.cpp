#include "ui/Widgets.h"

#include "ui/UiFormat.h"

#include <cmath>

namespace cs::ui
{

// ---------------------------------------------------------------------------------------- UiContext

juce::RangedAudioParameter& UiContext::param(const juce::String& id)
{
    auto* p = apvts.getParameter(id);
    jassert(p != nullptr); // ID non presente in Parameters.cpp
    return *p;
}

const ParamSpec& UiContext::spec(const juce::String& id) const
{
    const auto* s = findParam(id.toStdString());
    jassert(s != nullptr);
    return *s;
}

juce::String UiContext::help(const juce::String& id) const
{
    const auto* s = findParam(id.toStdString());
    return s != nullptr ? juce::String(s->help) : juce::String();
}

float UiContext::value(const juce::String& id) const
{
    if (auto* v = apvts.getRawParameterValue(id))
        return v->load();
    return 0.0f;
}

void UiContext::set(const juce::String& id, float realValue)
{
    auto& p = param(id);
    p.beginChangeGesture();
    p.setValueNotifyingHost(p.convertTo0to1(realValue));
    p.endChangeGesture();
}

void UiContext::resetToDefault(const juce::String& id)
{
    auto& p = param(id);
    p.beginChangeGesture();
    p.setValueNotifyingHost(p.getDefaultValue());
    p.endChangeGesture();
}

// ---------------------------------------------------------------------------------------- helpers

namespace
{
void installFormatter(juce::Slider& s, const ParamSpec& spec, bool showUnit)
{
    s.textFromValueFunction = [&spec, showUnit](double v) { return juce::String(formatValue(spec, float(v), showUnit)); };
    s.valueFromTextFunction = [&spec, &s](const juce::String& t) {
        if (auto v = parseValue(spec, t.toStdString()))
            return double(*v);
        return s.getValue();
    };
    s.updateText();
}

bool isBipolar(const ParamSpec& spec)
{
    return spec.min < 0.0f && spec.max > 0.0f && std::abs(spec.min + spec.max) < 1.0e-3f;
}
} // namespace

TextLabel::TextLabel(const juce::String& text, float px, bool bold, juce::Justification j, juce::Colour c)
{
    setText(text, juce::dontSendNotification);
    setFont(ui::font(px, bold));
    setJustificationType(j);
    setColour(juce::Label::textColourId, c);
    setBorderSize({ 0, 0, 0, 0 });
    setInterceptsMouseClicks(false, false);
}

// ---------------------------------------------------------------------------------------- Knob

Knob::Knob(UiContext& ctx, const juce::String& paramId, const juce::String& t, juce::Colour accent,
           const juce::String& varParamId, bool showUnit)
    : title(t)
{
    const auto& spec = ctx.spec(paramId);
    addAndMakeVisible(title);
    knob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    knob.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 66, 14);
    knob.setRotaryParameters(juce::degreesToRadians(225.0f), juce::degreesToRadians(495.0f), true);
    knob.setColour(juce::Slider::rotarySliderFillColourId, accent);
    knob.setMouseDragSensitivity(200);
    knob.setVelocityBasedMode(false);
    knob.getProperties().set("bipolar", isBipolar(spec));
    knob.setTooltip(ctx.help(paramId));
    knob.setName(paramId);
    attachment = std::make_unique<juce::SliderParameterAttachment>(ctx.param(paramId), knob);
    knob.setDoubleClickReturnValue(true, spec.def);
    installFormatter(knob, spec, showUnit);
    addAndMakeVisible(knob);
    ctx.bind(paramId);

    if (varParamId.isNotEmpty())
    {
        var = std::make_unique<NumberField>(ctx, varParamId);
        addAndMakeVisible(*var);
    }
}

void Knob::resized()
{
    auto r = getLocalBounds();
    title.setBounds(r.removeFromTop(12));
    knob.setBounds(r.removeFromTop(46).withSizeKeepingCentre(juce::jmin(r.getWidth(), 66), 46));
    if (var)
        var->setBounds(r.withTrimmedTop(2).removeFromTop(16).withSizeKeepingCentre(juce::jmin(r.getWidth(), 54), 16));
}

// ---------------------------------------------------------------------------------------- NumberField

NumberField::NumberField(UiContext& ctx, const juce::String& paramId, bool showUnit)
{
    const auto& spec = ctx.spec(paramId);
    setSliderStyle(juce::Slider::LinearBarVertical);
    setTextBoxStyle(juce::Slider::TextBoxLeft, false, 80, 16);
    setTextBoxIsEditable(true);
    setMouseDragSensitivity(200);
    setVelocityBasedMode(false);
    setTooltip(ctx.help(paramId));
    setName(paramId);
    attachment = std::make_unique<juce::SliderParameterAttachment>(ctx.param(paramId), *this);
    setDoubleClickReturnValue(false, spec.def);
    installFormatter(*this, spec, showUnit);
    ctx.bind(paramId);
}

void NumberField::setFill(juce::Colour fill, juce::Colour text)
{
    setColour(juce::Slider::backgroundColourId, fill);
    setColour(juce::Slider::textBoxTextColourId, text);
    lookAndFeelChanged(); // ricrea il text box con il nuovo colore
}

// ---------------------------------------------------------------------------------------- Fader

Fader::Fader(UiContext& ctx, const juce::String& paramId)
{
    const auto& spec = ctx.spec(paramId);
    setSliderStyle(juce::Slider::LinearVertical);
    setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    setMouseDragSensitivity(200);
    setTooltip(ctx.help(paramId));
    setName(paramId);
    attachment = std::make_unique<juce::SliderParameterAttachment>(ctx.param(paramId), *this);
    setDoubleClickReturnValue(true, spec.def);
    installFormatter(*this, spec, true);
    ctx.bind(paramId);
}

// ---------------------------------------------------------------------------------------- ParamMenu

ParamMenu::ParamMenu(UiContext& ctx, const juce::String& paramId, const juce::StringArray& displayNames,
                     const std::vector<std::pair<int, juce::String>>& sections)
{
    const auto& spec = ctx.spec(paramId);
    size_t s = 0;
    for (size_t i = 0; i < spec.choices.size(); ++i)
    {
        while (s < sections.size() && sections[s].first == int(i))
            addSectionHeading(sections[s++].second);
        const juce::String name = int(i) < displayNames.size() ? displayNames[int(i)] : juce::String(spec.choices[i]);
        addItem(name, int(i) + 1);
    }
    setTooltip(ctx.help(paramId));
    setName(paramId);
    attachment = std::make_unique<juce::ComboBoxParameterAttachment>(ctx.param(paramId), *this);
    ctx.bind(paramId);
}

// ---------------------------------------------------------------------------------------- TabGroup

TabGroup::TabGroup(UiContext& ctx, const juce::String& paramId, int cols, const juce::StringArray& labels)
    : columns(juce::jmax(1, cols))
{
    const auto& spec = ctx.spec(paramId);
    auto& p = ctx.param(paramId);
    for (size_t i = 0; i < spec.choices.size(); ++i)
    {
        auto b = std::make_unique<juce::TextButton>(int(i) < labels.size() ? labels[int(i)] : juce::String(spec.choices[i]));
        b->getProperties().set("tab", true);
        b->setTooltip(ctx.help(paramId));
        b->onClick = [this, i] {
            if (attachment)
                attachment->setValueAsCompleteGesture(float(i));
        };
        addAndMakeVisible(*b);
        buttons.push_back(std::move(b));
    }
    setName(paramId);
    attachment = std::make_unique<juce::ParameterAttachment>(p, [this](float v) { update(v); });
    attachment->sendInitialUpdate();
    ctx.bind(paramId);
}

void TabGroup::update(float index)
{
    const int sel = int(std::lround(index));
    for (int i = 0; i < int(buttons.size()); ++i)
        buttons[size_t(i)]->setToggleState(i == sel, juce::dontSendNotification);
}

void TabGroup::setGap(int g)
{
    gap = g;
    for (auto& b : buttons)
        b->getProperties().set("tab", gap == 0);
    resized();
    repaint();
}

void TabGroup::resized()
{
    const int n = int(buttons.size());
    const int rows = (n + columns - 1) / columns;
    if (gap > 0)
    {
        // Pulsanti separati (tab Play / Analyze / Edit): larghezza secondo il testo.
        auto r = getLocalBounds();
        const auto f = font(10.0f);
        for (auto& b : buttons)
        {
            const int w = int(std::ceil(juce::GlyphArrangement::getStringWidth(f, b->getButtonText()))) + 12;
            b->setBounds(r.removeFromLeft(w));
            r.removeFromLeft(gap);
        }
        return;
    }
    const auto r = getLocalBounds().reduced(1);
    // Separatori neri da 1 px fra le celle.
    for (int i = 0; i < n; ++i)
    {
        const int c = i % columns, row = i / columns;
        const int x0 = r.getX() + (r.getWidth() + 1) * c / columns;
        const int x1 = r.getX() + (r.getWidth() + 1) * (c + 1) / columns - 1;
        const int y0 = r.getY() + (r.getHeight() + 1) * row / rows;
        const int y1 = r.getY() + (r.getHeight() + 1) * (row + 1) / rows - 1;
        buttons[size_t(i)]->setBounds(x0, y0, x1 - x0, y1 - y0);
    }
}

void TabGroup::paint(juce::Graphics& g)
{
    if (gap == 0)
        g.fillAll(colours::border);
}

// ---------------------------------------------------------------------------------------- CycleButton

CycleButton::CycleButton(UiContext& ctx, const juce::String& paramId)
{
    const auto& spec = ctx.spec(paramId);
    numChoices = juce::jmax(1, int(spec.choices.size()));
    setTooltip(ctx.help(paramId));
    setName(paramId);
    attachment = std::make_unique<juce::ParameterAttachment>(ctx.param(paramId), [this, &spec](float v) {
        current = juce::jlimit(0, numChoices - 1, int(std::lround(v)));
        setButtonText(spec.choices[size_t(current)]);
    });
    onClick = [this] { attachment->setValueAsCompleteGesture(float((current + 1) % numChoices)); };
    attachment->sendInitialUpdate();
    ctx.bind(paramId);
}

// ---------------------------------------------------------------------------------------- ToggleParam

ToggleParam::ToggleParam(UiContext& ctx, const juce::String& paramId, const juce::String& label, bool round)
    : juce::TextButton(label)
{
    setClickingTogglesState(true);
    getProperties().set("round", round);
    setTooltip(ctx.help(paramId));
    setName(paramId);
    attachment = std::make_unique<juce::ButtonParameterAttachment>(ctx.param(paramId), *this);
    ctx.bind(paramId);
}

// ---------------------------------------------------------------------------------------- RoundButton

RoundButton::RoundButton(const juce::String& letter, const juce::String& tooltip, std::function<void()> action)
    : juce::TextButton(letter)
{
    getProperties().set("round", true);
    setTooltip(tooltip);
    onClick = std::move(action);
}

// ---------------------------------------------------------------------------------------- TitleToggle

TitleToggle::TitleToggle(UiContext& ctx, const juce::String& paramId, const juce::String& t, float px)
    : title(t), titlePx(px)
{
    circle.setClickingTogglesState(true);
    circle.getProperties().set("round", true);
    circle.setTooltip(ctx.help(paramId));
    circle.setName(paramId);
    setTooltip(ctx.help(paramId));
    attachment = std::make_unique<juce::ButtonParameterAttachment>(ctx.param(paramId), circle);
    circle.onStateChange = [this] { repaint(); };
    addAndMakeVisible(circle);
    ctx.bind(paramId);
}

void TitleToggle::resized()
{
    circle.setBounds(0, (getHeight() - 14) / 2, 14, 14);
}

void TitleToggle::paint(juce::Graphics& g)
{
    g.setFont(font(titlePx, true));
    g.setColour(colours::text);
    g.drawText(title, getLocalBounds().withTrimmedLeft(20), juce::Justification::centredLeft);
}

void TitleToggle::mouseUp(const juce::MouseEvent& e)
{
    if (e.mouseWasClicked() && isEnabled())
        circle.triggerClick();
}

// ---------------------------------------------------------------------------------------- LevelMeter

LevelMeter::LevelMeter(int channels, bool showNumbers, int bar)
    : numbers(showNumbers), barWidth(bar)
{
    setNumChannels(channels);
    setInterceptsMouseClicks(false, false);
}

void LevelMeter::setNumChannels(int n)
{
    if (n != int(levels.size()))
    {
        levels.assign(size_t(juce::jmax(0, n)), -100.0f);
        repaint();
    }
}

void LevelMeter::push(const float* peaks, int n, float dt)
{
    bool changed = false;
    for (int c = 0; c < juce::jmin(n, numChannels()); ++c)
    {
        const float db = juce::Decibels::gainToDecibels(peaks[c], -100.0f);
        auto& l = levels[size_t(c)];
        const float decayed = juce::jmax(-100.0f, l - 20.0f * dt);
        const float next = juce::jmax(db, decayed);
        changed |= std::abs(next - l) > 0.05f;
        l = next;
    }
    if (changed)
        repaint();
}

void LevelMeter::paint(juce::Graphics& g)
{
    const int n = numChannels();
    if (n == 0)
        return;
    auto r = getLocalBounds();
    auto labels = numbers ? r.removeFromBottom(12) : juce::Rectangle<int>();
    const int gap = 2;
    const int w = barWidth > 0 ? barWidth : (r.getWidth() - gap * (n - 1)) / n;
    const int total = w * n + gap * (n - 1);
    int x = r.getX() + (r.getWidth() - total) / 2;
    for (int c = 0; c < n; ++c, x += w + gap)
    {
        const auto bar = juce::Rectangle<int>(x, r.getY(), w, r.getHeight());
        g.setColour(colours::border);
        g.fillRect(bar);
        g.setColour(colours::field);
        g.fillRect(bar.reduced(1));
        // Scala da −60 a 0 dB.
        const float frac = juce::jlimit(0.0f, 1.0f, (levels[size_t(c)] + 60.0f) / 60.0f);
        const auto inner = bar.reduced(2).toFloat();
        g.setColour(levels[size_t(c)] > 0.0f ? juce::Colour(0xffff4a3d) : colours::meter);
        g.fillRect(inner.withTop(inner.getBottom() - inner.getHeight() * frac));
        if (numbers)
        {
            g.setFont(font(9.0f));
            g.setColour(colours::textDim);
            g.drawText(juce::String(c + 1), juce::Rectangle<int>(x - 2, labels.getY(), w + 4, 12),
                       juce::Justification::centred);
        }
    }
}

} // namespace cs::ui
