#include "PluginEditor.h"

#include "PluginProcessor.h"

namespace cs::ui
{

namespace
{
const juce::Identifier kUiScaleId { "uiScale" };
const juce::Identifier kUiTooltipsId { "uiTooltips" };
} // namespace

// ---------------------------------------------------------------------------------------- EditorContent

EditorContent::EditorContent(ConcatSynthProcessor& p, UiContext& c, std::function<void(float)> set,
                             std::function<float()> get, std::function<void(bool)> tips)
    : proc(p), ctx(c), setScale(std::move(set)), getScale(std::move(get)), setTooltips(std::move(tips))
{
    setSize(kEditorWidth, kEditorHeight);

    addSection<SoundCorpusSection>();
    addSection<VoicesSection>();
    addSection<NavigationSection>();
    addSection<CorpusEditorSection>();
    addSection<ControlModeSection>();
    addSection<EnvFollowSection>();
    addSection<TriggerSection>();
    addSection<LiveAudioSection>();
    addSection<EnvParamsSection>();
    addSection<EnvelopeViewSection>();
    addSection<FilterSection>();
    addSection<TranspGainSection>();
    addSection<OutputSection>();

    // Tre icone della barra: scala dell'interfaccia, aiuto (tooltip), menu.
    tooltipsOn = bool(proc.getAPVTS().state.getProperty(kUiTooltipsId, true));
    scaleButton = std::make_unique<RoundButton>("%", "Interface size", [this] {
        juce::PopupMenu m;
        for (float s : { 1.0f, 1.25f, 1.5f })
            m.addItem(juce::String(int(s * 100.0f)) + " %", true, std::abs(getScale() - s) < 0.01f,
                      [this, s] { setScale(s); });
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(scaleButton.get()));
    });
    helpButton = std::make_unique<RoundButton>("?", "Show help texts as tooltips", [this] {
        tooltipsOn = !tooltipsOn;
        helpButton->setToggleState(tooltipsOn, juce::dontSendNotification);
        proc.getAPVTS().state.setProperty(kUiTooltipsId, tooltipsOn, nullptr);
        setTooltips(tooltipsOn);
    });
    helpButton->setToggleState(tooltipsOn, juce::dontSendNotification);
    menuButton = std::make_unique<RoundButton>(juce::String::fromUTF8("\xe2\x80\xa2"), "More", [this] {
        juce::PopupMenu m;
        m.addSectionHeader("Concatenative Synthesis");
        m.addItem("Reset all parameters to default", [this] {
            for (const auto& spec : allParams())
                if (spec.id != "SpeakerLayout")
                    ctx.resetToDefault(spec.id);
        });
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(menuButton.get()));
    });
    int x = 1438;
    for (auto* b : { scaleButton.get(), helpButton.get(), menuButton.get() })
    {
        addAndMakeVisible(*b);
        b->setBounds(x, 14, 16, 16);
        x += 24;
    }
    setTooltips(tooltipsOn);
    startTimerHz(30);
}

EditorContent::~EditorContent()
{
    stopTimer();
}

void EditorContent::openSpeakerSetup()
{
    setup = std::make_unique<SpeakerSetup>(ctx, [this] {
        // Chiusura asincrona: il pulsante che la chiede appartiene alla finestra stessa.
        juce::Component::SafePointer<EditorContent> self(this);
        juce::MessageManager::callAsync([self] {
            if (self != nullptr)
                self->closeSpeakerSetup();
        });
    });
    addAndMakeVisible(*setup);
    setup->setBounds(getLocalBounds());
    setup->grabKeyboardFocus();
}

void EditorContent::closeSpeakerSetup()
{
    setup.reset();
}

void EditorContent::paint(juce::Graphics& g)
{
    g.fillAll(colours::window);
    // Corpo del device e barra (26 px, #3a4a52).
    drawPanel(g, juce::Rectangle<float>(9.0f, 9.0f, 1502.0f, 642.0f), colours::body);
    g.setColour(colours::deviceBar);
    g.fillRect(10, 10, 1500, 26);
    g.setColour(colours::border);
    g.fillRect(10, 36, 1500, 1);
    g.setColour(colours::accent);
    g.fillEllipse(18.0f, 17.0f, 12.0f, 12.0f);
    g.setColour(colours::border);
    g.drawEllipse(18.0f, 17.0f, 12.0f, 12.0f, 1.0f);
    g.setFont(font(11.0f, true));
    g.setColour(colours::text);
    g.drawText("Concatenative Synthesis", 39, 10, 300, 26, juce::Justification::centredLeft);
}

void EditorContent::tickAll(float dt)
{
    for (auto* s : sectionList)
        s->tick(dt);
}

void EditorContent::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const float dt = lastTick > 0.0 ? float(juce::jlimit(0.0, 0.2, now - lastTick)) : 1.0f / 30.0f;
    lastTick = now;
    tickAll(dt);
}

// ---------------------------------------------------------------------------------------- PluginEditor

PluginEditor::PluginEditor(ConcatSynthProcessor& p)
    : juce::AudioProcessorEditor(p), proc(p), ctx(p.getAPVTS())
{
    setLookAndFeel(&lnf);
    content = std::make_unique<EditorContent>(
        p, ctx, [this](float s) { setScale(s); }, [this] { return scale; },
        [this](bool on) {
            if (on && tooltips == nullptr)
                tooltips = std::make_unique<juce::TooltipWindow>(this, 700);
            else if (!on)
                tooltips.reset();
        });
    addAndMakeVisible(*content);
    content->sendLookAndFeelChange(); // i controlli sono nati prima di avere un genitore con questo LookAndFeel

    setResizable(true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio(double(kEditorWidth) / double(kEditorHeight));
        c->setSizeLimits(kEditorWidth, kEditorHeight, int(kEditorWidth * kMaxScale), int(kEditorHeight * kMaxScale));
    }
    const float saved = float(double(proc.getAPVTS().state.getProperty(kUiScaleId, 1.0)));
    scale = juce::jlimit(kMinScale, kMaxScale, saved);
    setSize(juce::roundToInt(kEditorWidth * scale), juce::roundToInt(kEditorHeight * scale));
}

PluginEditor::~PluginEditor()
{
    tooltips.reset();
    content.reset();
    setLookAndFeel(nullptr);
}

void PluginEditor::paint(juce::Graphics& g)
{
    g.fillAll(colours::window);
}

void PluginEditor::resized()
{
    scale = juce::jlimit(kMinScale, kMaxScale, float(getWidth()) / float(kEditorWidth));
    proc.getAPVTS().state.setProperty(kUiScaleId, scale, nullptr);
    if (content != nullptr)
    {
        content->setBounds(0, 0, kEditorWidth, kEditorHeight);
        content->setTransform(juce::AffineTransform::scale(scale));
    }
}

void PluginEditor::setScale(float s)
{
    s = juce::jlimit(kMinScale, kMaxScale, s);
    setSize(juce::roundToInt(kEditorWidth * s), juce::roundToInt(kEditorHeight * s));
}

} // namespace cs::ui
