#include "ui/Views.h"

#include "cs/synth/Envelope.h"

#include <cmath>

namespace cs::ui
{

juce::Colour grainColour(float t)
{
    t = juce::jlimit(0.0f, 1.0f, t);
    // Punti di controllo della bozza: blu, viola, verde, rosso.
    static const juce::Colour stops[] = { juce::Colour(0xff3b4cff), juce::Colour(0xff9a4cf0), juce::Colour(0xff4fe07f),
                                          juce::Colour(0xffff4a3d) };
    const float x = t * 3.0f;
    const int i = juce::jmin(2, int(x));
    return stops[i].interpolatedWith(stops[i + 1], x - float(i));
}

float grainRadius(float t, bool sizeOff)
{
    if (sizeOff)
        return 5.0f;
    return 2.5f + 11.5f * juce::jlimit(0.0f, 1.0f, t);
}

// ---------------------------------------------------------------------------------------- CorpusPlayView

// ---------------------------------------------------------------------------------------- RangeBar

RangeBar::RangeBar(UiContext& c, const juce::String& mn, const juce::String& mx, bool vert)
    : ctx(c), minId(mn), maxId(mx), vertical(vert)
{
    setName(mn);
    setTooltip(ctx.help(mn) + "\nDrag the handles or the middle; double-click for the whole range.");
    minAttachment = std::make_unique<juce::ParameterAttachment>(ctx.param(mn), [this](float v) {
        lo = v * 0.01f;
        repaint();
    });
    maxAttachment = std::make_unique<juce::ParameterAttachment>(ctx.param(mx), [this](float v) {
        hi = v * 0.01f;
        repaint();
    });
    minAttachment->sendInitialUpdate();
    maxAttachment->sendInitialUpdate();
    ctx.bind(mn);
    ctx.bind(mx);
}

float RangeBar::fractionAt(juce::Point<float> p) const
{
    const auto r = getLocalBounds().toFloat();
    const float f = vertical ? (r.getBottom() - p.y) / r.getHeight() : (p.x - r.getX()) / r.getWidth();
    return juce::jlimit(0.0f, 1.0f, f);
}

void RangeBar::paint(juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const float a = juce::jmin(lo, hi), b = juce::jmax(lo, hi);
    g.setColour(colours::field.brighter(0.12f));
    if (vertical)
    {
        const auto track = r.withSizeKeepingCentre(4.0f, r.getHeight());
        g.fillRect(track);
        const float y0 = r.getBottom() - b * r.getHeight(), y1 = r.getBottom() - a * r.getHeight();
        g.setColour(colours::accent.withAlpha(0.8f));
        g.fillRect(track.withY(y0).withBottom(y1));
        juce::Path h;
        h.addTriangle(r.getX(), y0 - 5.0f, r.getX(), y0 + 5.0f, r.getRight(), y0);
        h.addTriangle(r.getX(), y1 - 5.0f, r.getX(), y1 + 5.0f, r.getRight(), y1);
        g.setColour(colours::accent);
        g.fillPath(h);
    }
    else
    {
        const auto track = r.withSizeKeepingCentre(r.getWidth(), 4.0f);
        g.fillRect(track);
        const float x0 = r.getX() + a * r.getWidth(), x1 = r.getX() + b * r.getWidth();
        g.setColour(colours::accent.withAlpha(0.8f));
        g.fillRect(track.withX(x0).withRight(x1));
        juce::Path h;
        h.addTriangle(x0 - 5.0f, r.getBottom(), x0 + 5.0f, r.getBottom(), x0, r.getY());
        h.addTriangle(x1 - 5.0f, r.getBottom(), x1 + 5.0f, r.getBottom(), x1, r.getY());
        g.setColour(colours::accent);
        g.fillPath(h);
    }
}

void RangeBar::mouseDown(const juce::MouseEvent& e)
{
    const float f = fractionAt(e.position);
    const float len = vertical ? float(getHeight()) : float(getWidth());
    const float grab = 8.0f / juce::jmax(1.0f, len);
    if (std::abs(f - lo) <= grab && std::abs(f - lo) <= std::abs(f - hi))
        drag = Drag::Low;
    else if (std::abs(f - hi) <= grab)
        drag = Drag::High;
    else if (f > lo && f < hi)
        drag = Drag::Both;
    else
        drag = f < lo ? Drag::Low : Drag::High;
    grabFraction = f;
    grabLo = lo;
    grabHi = hi;
    minAttachment->beginGesture();
    maxAttachment->beginGesture();
    mouseDrag(e);
}

void RangeBar::mouseDrag(const juce::MouseEvent& e)
{
    const float f = fractionAt(e.position);
    float a = lo, b = hi;
    constexpr float minSpan = 0.01f;
    switch (drag)
    {
        case Drag::Low: a = juce::jlimit(0.0f, b - minSpan, f); break;
        case Drag::High: b = juce::jlimit(a + minSpan, 1.0f, f); break;
        case Drag::Both: {
            const float d = juce::jlimit(-grabLo, 1.0f - grabHi, f - grabFraction);
            a = grabLo + d;
            b = grabHi + d;
            break;
        }
        case Drag::None: return;
    }
    minAttachment->setValueAsPartOfGesture(a * 100.0f);
    maxAttachment->setValueAsPartOfGesture(b * 100.0f);
}

void RangeBar::mouseUp(const juce::MouseEvent&)
{
    if (drag == Drag::None)
        return;
    drag = Drag::None;
    minAttachment->endGesture();
    maxAttachment->endGesture();
}

void RangeBar::mouseDoubleClick(const juce::MouseEvent&)
{
    minAttachment->setValueAsCompleteGesture(0.0f);
    maxAttachment->setValueAsCompleteGesture(100.0f);
}

// ---------------------------------------------------------------------------------------- CorpusPlayView

CorpusPlayView::CorpusPlayView(UiContext& c)
    : ctx(c), xRange(c, "NavigationXRangeMin", "NavigationXRangeMax", false),
      yRange(c, "NavigationYRangeMin", "NavigationYRangeMax", true)
{
    setTooltip("Drag to move the target (NavigationX / NavigationY) in XY Control.");
    addAndMakeVisible(xRange);
    addAndMakeVisible(yRange);
}

void CorpusPlayView::resized()
{
    const auto r = getLocalBounds().toFloat().reduced(kMargin);
    xRange.setBounds(juce::Rectangle<float>(r.getX(), r.getBottom() + 2.0f, r.getWidth(), kMargin - 4.0f).toNearestInt());
    yRange.setBounds(juce::Rectangle<float>(2.0f, r.getY(), kMargin - 4.0f, r.getHeight()).toNearestInt());
}

juce::Rectangle<float> CorpusPlayView::axisRange() const
{
    auto pair = [this](const char* a, const char* b) {
        const float x = juce::jlimit(0.0f, 1.0f, ctx.value(a) * 0.01f), y = juce::jlimit(0.0f, 1.0f, ctx.value(b) * 0.01f);
        return std::pair<float, float>(juce::jmin(x, y), juce::jmax(x, y));
    };
    const auto [x0, x1] = pair("NavigationXRangeMin", "NavigationXRangeMax");
    const auto [y0, y1] = pair("NavigationYRangeMin", "NavigationYRangeMax");
    return { x0, y0, x1 - x0, y1 - y0 };
}

void CorpusPlayView::setCorpus(std::shared_ptr<const CorpusDisplay> c)
{
    if (c != corpus)
    {
        corpus = std::move(c);
        repaint();
    }
}

void CorpusPlayView::setLastPlayed(int unit)
{
    if (unit != lastPlayed)
    {
        lastPlayed = unit;
        repaint();
    }
}

void CorpusPlayView::refresh()
{
    juce::String key;
    for (const char* id : { "NavigationX", "NavigationY", "NavigationRadius", "NavigationDescrX", "NavigationDescrY",
                            "NavigationDescrSize", "NavigationDescrColor", "ControlMode", "NavigationXRangeMin",
                            "NavigationXRangeMax", "NavigationYRangeMin", "NavigationYRangeMax" })
        key << ctx.value(id) << ";";
    if (key != stateKey)
    {
        stateKey = key;
        repaint();
    }
}

juce::Point<float> CorpusPlayView::toPixels(float x, float y) const
{
    const auto r = getLocalBounds().toFloat().reduced(kMargin);
    return { r.getX() + (x + 1.0f) * 0.5f * r.getWidth(), r.getBottom() - (y + 1.0f) * 0.5f * r.getHeight() };
}

juce::Point<float> CorpusPlayView::fromPixels(juce::Point<float> p) const
{
    const auto r = getLocalBounds().toFloat().reduced(kMargin);
    return { juce::jlimit(-1.0f, 1.0f, (p.x - r.getX()) / r.getWidth() * 2.0f - 1.0f),
             juce::jlimit(-1.0f, 1.0f, (r.getBottom() - p.y) / r.getHeight() * 2.0f - 1.0f) };
}

void CorpusPlayView::paint(juce::Graphics& g)
{
    g.fillAll(colours::viewBg);
    g.setColour(colours::border);
    g.drawRect(getLocalBounds(), 1);

    const int cx = int(ctx.value("NavigationDescrX"));
    const int cy = int(ctx.value("NavigationDescrY"));
    const int cs = int(ctx.value("NavigationDescrSize"));
    const int cc = int(ctx.value("NavigationDescrColor"));

    if (corpus == nullptr || corpus->numUnits == 0)
    {
        g.setFont(font(11.0f));
        g.setColour(colours::textDim.withAlpha(0.6f));
        g.drawText("Empty corpus: add sounds in the Analyze view", getLocalBounds(), juce::Justification::centred);
    }
    else
    {
        const int nd = corpus->numDescr;
        const bool sizeOff = cs < 0 || cs >= nd;
        const bool colourOff = cc < 0 || cc >= nd;
        // Range degli assi (§3.6): [lo, hi] del corpus riempie la vista; i grani fuori non si disegnano.
        const auto range = axisRange();
        auto ranged = [](float norm, float lo, float span) { return span > 0.0f ? -1.0f + 2.0f * (norm - lo) / span : 0.0f; };
        auto inside = [](float norm, float lo, float hi) { return norm >= lo - 1.0e-6f && norm <= hi + 1.0e-6f; };
        g.saveState();
        g.reduceClipRegion(getLocalBounds().reduced(int(kMargin) - 6));
        for (int u = 0; u < corpus->numUnits; ++u)
        {
            const float nx = cx < nd ? corpus->norm(u, cx) : 0.5f;
            const float ny = cy < nd ? corpus->norm(u, cy) : 0.5f;
            if (!inside(nx, range.getX(), range.getRight()) || !inside(ny, range.getY(), range.getBottom()))
                continue;
            const float x = ranged(nx, range.getX(), range.getWidth());
            const float y = ranged(ny, range.getY(), range.getHeight());
            const float rad = grainRadius(sizeOff ? 0.0f : corpus->norm(u, cs), sizeOff);
            auto col = colourOff ? colours::accentBlue : grainColour(corpus->norm(u, cc));
            if (!corpus->active[size_t(u)])
                col = col.withAlpha(0.25f);
            const auto p = toPixels(x, y);
            g.setColour(col);
            g.fillEllipse(p.x - rad, p.y - rad, rad * 2.0f, rad * 2.0f);
        }
        if (lastPlayed >= 0 && lastPlayed < corpus->numUnits)
        {
            const auto p = toPixels(ranged(cx < nd ? corpus->norm(lastPlayed, cx) : 0.5f, range.getX(), range.getWidth()),
                                    ranged(cy < nd ? corpus->norm(lastPlayed, cy) : 0.5f, range.getY(), range.getHeight()));
            g.setColour(juce::Colours::white);
            g.drawEllipse(p.x - 5.0f, p.y - 5.0f, 10.0f, 10.0f, 1.5f);
        }
        g.restoreState();
    }

    // Target e raggio di selezione: radius × deviazione standard di ciascun asse (radius_visualisation).
    const bool live = ctx.value("ControlMode") >= 0.5f;
    const auto t = toPixels(ctx.value("NavigationX"), ctx.value("NavigationY"));
    g.setColour(colours::accent.withAlpha(live ? 0.5f : 1.0f));
    const float sigma = ctx.value("NavigationRadius") * 0.04f;
    if (sigma > 0.0f && corpus != nullptr && corpus->numUnits > 0)
    {
        const auto area = getLocalBounds().toFloat().reduced(kMargin);
        const auto zoom = axisRange();
        auto axisPx = [&](int col, float span, float fraction) {
            if (col >= corpus->numDescr || fraction <= 0.0f)
                return 0.0f;
            const float range = corpus->colMax[size_t(col)] - corpus->colMin[size_t(col)];
            return range > 0.0f ? sigma * corpus->colStd[size_t(col)] / (range * fraction) * span : 0.0f;
        };
        const float rx = axisPx(cx, area.getWidth(), zoom.getWidth()), ry = axisPx(cy, area.getHeight(), zoom.getHeight());
        g.drawEllipse(t.x - rx, t.y - ry, rx * 2.0f, ry * 2.0f, 1.5f);
    }
    g.drawLine(t.x - 6.0f, t.y, t.x + 6.0f, t.y, 1.5f);
    g.drawLine(t.x, t.y - 6.0f, t.x, t.y + 6.0f, 1.5f);
}

void CorpusPlayView::moveTarget(juce::Point<float> pixel)
{
    const auto v = fromPixels(pixel);
    auto& px = ctx.param("NavigationX");
    auto& py = ctx.param("NavigationY");
    px.setValueNotifyingHost(px.convertTo0to1(v.x));
    py.setValueNotifyingHost(py.convertTo0to1(v.y));
    refresh();
}

void CorpusPlayView::mouseDown(const juce::MouseEvent& e)
{
    if (ctx.value("ControlMode") >= 0.5f)
        return; // in Live Audio il target viene dall'ingresso
    dragging = true;
    ctx.param("NavigationX").beginChangeGesture();
    ctx.param("NavigationY").beginChangeGesture();
    moveTarget(e.position);
}

void CorpusPlayView::mouseDrag(const juce::MouseEvent& e)
{
    if (dragging)
        moveTarget(e.position);
}

void CorpusPlayView::mouseUp(const juce::MouseEvent&)
{
    if (!dragging)
        return;
    dragging = false;
    ctx.param("NavigationX").endChangeGesture();
    ctx.param("NavigationY").endChangeGesture();
}

// ---------------------------------------------------------------------------------------- EnvelopeView

EnvelopeView::EnvelopeView(UiContext& c) : ctx(c)
{
    setInterceptsMouseClicks(false, false);
}

void EnvelopeView::refresh()
{
    juce::String key;
    for (const char* id : { "EnvShape", "EnvDurationMode", "EnvDuration", "EnvDurationRelative", "EnvAttack",
                            "EnvRelease", "EnvAttackCurve", "EnvReleaseCurve" })
        key << ctx.value(id) << ";";
    if (key != stateKey)
    {
        stateKey = key;
        repaint();
    }
}

void EnvelopeView::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(juce::Colour(0xff3b3b3b));
    g.fillRect(bounds);
    g.setColour(colours::border);
    g.drawRect(bounds, 1.0f);

    // Durata in ms: Abs, oppure Rel in % di un segmento di riferimento di 250 ms (Chop di default).
    const bool relative = ctx.value("EnvDurationMode") >= 0.5f;
    const double durMs = relative ? 250.0 * ctx.value("EnvDurationRelative") * 0.01 : ctx.value("EnvDuration");
    synth::Envelope env;
    env.set(static_cast<synth::EnvShape>(int(ctx.value("EnvShape"))), durMs, ctx.value("EnvAttack"),
            ctx.value("EnvRelease"), ctx.value("EnvAttackCurve"), ctx.value("EnvReleaseCurve"));

    const auto r = bounds.reduced(4.0f, 6.0f);
    juce::Path p;
    p.startNewSubPath(r.getX(), r.getBottom());
    const int steps = juce::jmax(2, int(r.getWidth()));
    for (int i = 0; i <= steps; ++i)
    {
        const double t = env.length * double(i) / double(steps);
        const double a = i == steps ? env.at(env.length - 1.0e-6) : env.at(t);
        p.lineTo(r.getX() + r.getWidth() * float(i) / float(steps), r.getBottom() - float(a) * r.getHeight());
    }
    p.lineTo(r.getRight(), r.getBottom());
    p.closeSubPath();
    g.setColour(juce::Colour(0xff2f6d99));
    g.fillPath(p);
    g.setColour(colours::accentBlue);
    g.strokePath(p, juce::PathStrokeType(1.5f));
}

// ---------------------------------------------------------------------------------------- FilterTypeGrid

FilterTypeGrid::FilterTypeGrid(UiContext& ctx)
{
    setName("FiltType");
    setTooltip(ctx.help("FiltType"));
    attachment = std::make_unique<juce::ParameterAttachment>(ctx.param("FiltType"), [this](float v) {
        selected = int(std::lround(v));
        repaint();
    });
    attachment->sendInitialUpdate();
    ctx.bind("FiltType");
}

juce::Rectangle<float> FilterTypeGrid::cell(int i) const
{
    const float w = (float(getWidth()) - 4.0f) / 3.0f, h = (float(getHeight()) - 2.0f) / 2.0f;
    return { float(i % 3) * (w + 2.0f), float(i / 3) * (h + 2.0f), w, h };
}

void FilterTypeGrid::paint(juce::Graphics& g)
{
    for (int i = 0; i < 6; ++i)
    {
        const auto c = cell(i);
        const bool on = i == selected;
        g.setColour(on ? colours::accent : colours::button);
        g.fillRect(c);
        g.setColour(colours::border);
        g.drawRect(c, 1.0f);

        // Icone: risposta in frequenza stilizzata.
        const auto r = c.reduced(5.0f, 4.0f);
        const float x0 = r.getX(), x1 = r.getRight(), xm = r.getCentreX();
        const float top = r.getY(), bot = r.getBottom(), mid = r.getCentreY();
        juce::Path p;
        switch (i)
        {
            case 0: // Lowcut
                p.startNewSubPath(x0, bot);
                p.quadraticTo(x0 + r.getWidth() * 0.3f, top, xm, top);
                p.lineTo(x1, top);
                break;
            case 1: // Lowshelf
                p.startNewSubPath(x0, bot - 1.0f);
                p.lineTo(xm - 3.0f, bot - 1.0f);
                p.quadraticTo(xm, bot - 1.0f, xm, mid);
                p.quadraticTo(xm, top + 1.0f, xm + 3.0f, top + 1.0f);
                p.lineTo(x1, top + 1.0f);
                break;
            case 2: // Bell
                p.startNewSubPath(x0, mid + 2.0f);
                p.lineTo(xm - 5.0f, mid + 2.0f);
                p.quadraticTo(xm, top - 3.0f, xm + 5.0f, mid + 2.0f);
                p.lineTo(x1, mid + 2.0f);
                break;
            case 3: // Notch
                p.startNewSubPath(x0, top + 1.0f);
                p.lineTo(xm - 4.0f, top + 1.0f);
                p.quadraticTo(xm, bot + 4.0f, xm + 4.0f, top + 1.0f);
                p.lineTo(x1, top + 1.0f);
                break;
            case 4: // Highshelf
                p.startNewSubPath(x0, top + 1.0f);
                p.lineTo(xm - 3.0f, top + 1.0f);
                p.quadraticTo(xm, top + 1.0f, xm, mid);
                p.quadraticTo(xm, bot - 1.0f, xm + 3.0f, bot - 1.0f);
                p.lineTo(x1, bot - 1.0f);
                break;
            default: // Highcut
                p.startNewSubPath(x0, top);
                p.lineTo(xm, top);
                p.quadraticTo(x1 - r.getWidth() * 0.3f, top, x1, bot);
                break;
        }
        g.setColour(on ? colours::activeText : colours::text);
        g.strokePath(p, juce::PathStrokeType(1.3f));
    }
}

void FilterTypeGrid::mouseUp(const juce::MouseEvent& e)
{
    if (!e.mouseWasClicked())
        return;
    for (int i = 0; i < 6; ++i)
        if (cell(i).contains(e.position))
            attachment->setValueAsCompleteGesture(float(i));
}

} // namespace cs::ui
