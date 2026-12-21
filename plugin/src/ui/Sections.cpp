#include "ui/Sections.h"

#include "PluginProcessor.h"
#include "ui/UiFormat.h"

namespace cs::ui
{

// ---------------------------------------------------------------------------------------- Section

Section::Section(EditorHost& h, juce::Rectangle<int> absBounds)
    : host(h), ctx(h.context()), origin(absBounds.getPosition())
{
    setBounds(absBounds);
}

void Section::paint(juce::Graphics& g)
{
    drawPanel(g, getLocalBounds().toFloat());
    paintContent(g);
}

Knob& Section::knob(std::unique_ptr<Knob>& slot, const juce::String& id, const juce::String& title, int cx, int titleY,
                    juce::Colour accent, const juce::String& varId, int width, bool showUnit)
{
    slot = std::make_unique<Knob>(ctx, id, title, accent, varId, showUnit);
    const int h = slot->preferredHeight();
    return place(*slot, cx - width / 2, titleY - 6, width, h);
}

void Section::text(juce::Graphics& g, const juce::String& s, int x, int y, int w, int h, float px, bool bold,
                   juce::Colour c, juce::Justification j) const
{
    g.setFont(font(px, bold));
    g.setColour(c);
    g.drawText(s, x - origin.x, y - origin.y, w, h, j, false);
}

RoundButton& Section::roundButton(std::unique_ptr<RoundButton>& slot, const juce::String& letter,
                                  const juce::String& tip, int x, int y, std::function<void()> action)
{
    slot = std::make_unique<RoundButton>(letter, tip, std::move(action));
    return place(*slot, x, y, 16, 16);
}

namespace
{
constexpr const char* kResetTip = "Reset parameters to default values.";
} // namespace

// ---------------------------------------------------------------------------------------- Sound Corpus

SoundCorpusSection::SoundCorpusSection(EditorHost& h) : Section(h, { 14, 41, 249, 31 })
{
    clear.setTooltip("Clear the whole corpus (all voices).");
    clear.onClick = [this] { host.processor().clearCorpus(); };
    place(clear, 215, 47, 38, 18);
}

void SoundCorpusSection::paintContent(juce::Graphics& g)
{
    text(g, "Sound Corpus", 22, 47, 150, 18, 11.0f, true);
}

// ---------------------------------------------------------------------------------------- Voices

VoicesSection::VoicesSection(EditorHost& h) : Section(h, { 14, 76, 249, 459 })
{
    roundButton(reset, "R", kResetTip, 22, 83, [this] { resetGroup(ctx, ResetGroup::Voices); });

    for (int v = 0; v < kNumVoices; ++v)
    {
        auto& row = rows[size_t(v)];
        const int y = 112 + (v * 107) / 2;
        row.meter = std::make_unique<LevelMeter>(2, false, 5);
        place(*row.meter, 22, y, 14, 36);

        row.name = std::make_unique<juce::Label>();
        row.name->setFont(font(10.0f));
        row.name->setJustificationType(juce::Justification::centred);
        row.name->setColour(juce::Label::textColourId, colours::accent);
        row.name->setColour(juce::Label::backgroundColourId, colours::field);
        row.name->setColour(juce::Label::outlineColourId, colours::border);
        place(*row.name, 42, y, 131, 17);

        row.active = std::make_unique<ToggleParam>(ctx, voiceParamId("VoiceActive", v), "", true);
        place(*row.active, 179, y + 1, 15, 15);
        row.solo = std::make_unique<ToggleParam>(ctx, voiceParamId("VoiceSolo", v), "S", true);
        place(*row.solo, 199, y + 1, 16, 16);

        row.gain = std::make_unique<NumberField>(ctx, voiceParamId("VoiceGain", v));
        row.gain->setFill(colours::accentBlue, colours::activeText);
        place(*row.gain, 42, y + 21, 49, 15);
        row.transp = std::make_unique<NumberField>(ctx, voiceParamId("VoiceTransp", v));
        place(*row.transp, 95, y + 21, 49, 15);
        row.pan = std::make_unique<NumberField>(ctx, voiceParamId("VoicePan", v));
        place(*row.pan, 146, y + 21, 27, 15);

        row.select = std::make_unique<juce::TextButton>(juce::String(v + 1));
        row.select->setTooltip(ctx.help("CorpusVoiceSelection"));
        row.select->onClick = [this, v] { selection->setValueAsCompleteGesture(float(v)); };
        place(*row.select, 221, y, 33, 36);
    }
    selection = std::make_unique<juce::ParameterAttachment>(ctx.param("CorpusVoiceSelection"), [this](float value) {
        const int sel = int(std::lround(value));
        for (int v = 0; v < kNumVoices; ++v)
            rows[size_t(v)].select->setToggleState(v == sel, juce::dontSendNotification);
    });
    selection->sendInitialUpdate();
    ctx.bind("CorpusVoiceSelection");
    tick(0.0f);
}

void VoicesSection::tick(float dt)
{
    auto& proc = host.processor();
    const auto corpus = proc.getCorpusManager().snapshot();
    for (int v = 0; v < kNumVoices; ++v)
    {
        auto& row = rows[size_t(v)];
        // Nome della voce dal primo file (come SKataRT), altrimenti "Voice N".
        juce::String name = corpus != nullptr ? juce::String(corpus->voice(v).name()) : juce::String();
        if (name.isNotEmpty())
            name = juce::File(name).getFileNameWithoutExtension();
        if (name.isEmpty())
            name = "Voice " + juce::String(v + 1);
        if (row.name->getText() != name)
            row.name->setText(name, juce::dontSendNotification);
        if (dt > 0.0f)
        {
            const float pk[2] = { proc.getSpatializer().takeVoicePeak(v, 0), proc.getSpatializer().takeVoicePeak(v, 1) };
            row.meter->push(pk, 2, dt);
        }
    }
}

void VoicesSection::paintContent(juce::Graphics& g)
{
    text(g, "Voices", 22, 83, 219, 16, 11.0f, true, colours::text, juce::Justification::centred);
    text(g, "Select", 200, 83, 54, 16, 10.0f, false, colours::textDim, juce::Justification::centredRight);
    g.setColour(colours::border);
    for (int v = 0; v <= kNumVoices - 1; ++v)
    {
        const int y = (v == 0 ? 108 : 112 + (v * 107) / 2 - 4) - origin.y;
        g.fillRect(22 - origin.x, y, 232, 1);
    }
}

// ---------------------------------------------------------------------------------------- Navigation

NavigationSection::NavigationSection(EditorHost& h) : Section(h, { 14, 540, 249, 100 })
{
    roundButton(reset, "R", kResetTip, 22, 546, [this] { resetGroup(ctx, ResetGroup::Navigation); });
    knob(x, "NavigationX", "X", 49, 573, colours::accent, {}, 56);
    knob(y, "NavigationY", "Y", 109, 573, colours::accent, {}, 56);
    radius = std::make_unique<NumberField>(ctx, "NavigationRadius");
    place(*radius, 186, 576, 52, 15);
    neighbors = std::make_unique<NumberField>(ctx, "NavigationNeighbors");
    place(*neighbors, 186, 596, 52, 15);
    quantize = std::make_unique<ParamMenu>(ctx, "NavigationQuantize");
    place(*quantize, 186, 616, 52, 16);
}

void NavigationSection::paintContent(juce::Graphics& g)
{
    text(g, "Navigation", 44, 546, 120, 16, 11.0f, true);
    text(g, "Radius", 142, 576, 44, 15);
    text(g, "Neighb.", 142, 596, 44, 15);
    text(g, "Quantize", 142, 616, 44, 16);
}

// ---------------------------------------------------------------------------------------- Corpus Editor

namespace
{
std::vector<std::pair<int, juce::String>> descriptorSections()
{
    return { { 0, "SKataRT" }, { 5, juce::String::fromUTF8("SKataRT \xc2\xb7 calcolati, prima nascosti") },
             { 8, "CataRT" }, { 13, "Posizione" } };
}
} // namespace

CorpusEditorSection::CorpusEditorSection(EditorHost& h) : Section(h, { 268, 41, 545, 598 })
{
    viewTabs = std::make_unique<TabGroup>(ctx, "CorpusView", 3);
    viewTabs->setGap(4);
    place(*viewTabs, 309, 48, 130, 17);

    const auto sections = descriptorSections();
    menuX = std::make_unique<ParamMenu>(ctx, "NavigationDescrX", juce::StringArray(), sections);
    place(*menuX, 288, 72, 88, 17);
    menuY = std::make_unique<ParamMenu>(ctx, "NavigationDescrY", juce::StringArray(), sections);
    place(*menuY, 394, 72, 88, 17);
    menuSize = std::make_unique<ParamMenu>(ctx, "NavigationDescrSize", juce::StringArray(), sections);
    place(*menuSize, 511, 72, 88, 17);
    menuColor = std::make_unique<ParamMenu>(ctx, "NavigationDescrColor", juce::StringArray(), sections);
    place(*menuColor, 634, 72, 88, 17);
    roundButton(descrReset, "R", kResetTip, 728, 72, [this] { resetGroup(ctx, ResetGroup::NavigationDescr); });

    play = std::make_unique<CorpusPlayView>(ctx);
    place(*play, 278, 96, 526, 526);
    analyzeV = std::make_unique<AnalyzeView>(host);
    place(*analyzeV, 278, 96, 526, 526);
    editV = std::make_unique<EditView>(host);
    place(*editV, 278, 96, 526, 526);
    selectLast.setTooltip("Select the last grain played.");
    selectLast.onClick = [this] { editV->selectLast(); };
    place(selectLast, 704, 70, 43, 17);
    tick(0.0f);
}

void CorpusEditorSection::tick(float)
{
    const int v = int(ctx.value("CorpusView"));
    if (v != view)
    {
        view = v;
        const bool playMode = view == 0;
        play->setVisible(playMode);
        for (auto* c : { static_cast<juce::Component*>(menuX.get()), static_cast<juce::Component*>(menuY.get()),
                         static_cast<juce::Component*>(menuSize.get()), static_cast<juce::Component*>(menuColor.get()),
                         static_cast<juce::Component*>(descrReset.get()) })
            c->setVisible(playMode);
        analyzeV->setVisible(view == 1);
        editV->setVisible(view == 2);
        selectLast.setVisible(view == 2);
        repaint();
    }
    // Le viste Analyze ed Edit restano aggiornate anche nascoste (lo stato dell'analisi e la selezione).
    analyzeV->tick();
    editV->tick();
    const int voiceSel = int(ctx.value("CorpusVoiceSelection"));
    if (voiceSel != shownVoice)
    {
        shownVoice = voiceSel;
        repaint(0, 70 - origin.y, getWidth(), 18);
    }
    if (view == 0)
    {
        play->setCorpus(host.processor().getDisplayCorpus());
        play->setLastPlayed(host.processor().getLastPlayedUnit());
        play->refresh();
    }
}

void CorpusEditorSection::paintContent(juce::Graphics& g)
{
    text(g, "View", 276, 48, 30, 17, 11.0f, true);
    text(g, "Corpus Editor", 640, 48, 165, 17, 11.0f, true, colours::text, juce::Justification::centredRight);
    if (view == 0)
    {
        const auto dim = colours::textDim;
        text(g, "X", 276, 72, 12, 17, 10.0f, false, dim);
        text(g, "Y", 382, 72, 12, 17, 10.0f, false, dim);
        text(g, "Size", 486, 72, 25, 17, 10.0f, false, dim);
        text(g, "Color", 604, 72, 30, 17, 10.0f, false, dim);
    }
    else if (view == 1)
        text(g, "Load & segment samples, import sample corpus files, export current set as corpus file", 276, 70, 530,
             14, 10.0f);
    else
    {
        text(g, "Voice " + juce::String(int(ctx.value("CorpusVoiceSelection")) + 1), 276, 70, 50, 17, 11.0f, true,
             colours::viewLabel);
        text(g, "Activate/deactivate & fine-tune grains", 326, 70, 300, 17, 10.0f);
        text(g, "Last grain", 750, 70, 56, 17, 10.0f, false, colours::text, juce::Justification::centredRight);
    }
}

// ---------------------------------------------------------------------------------------- Control Mode

ControlModeSection::ControlModeSection(EditorHost& h) : Section(h, { 817, 41, 159, 108 })
{
    mode = std::make_unique<TabGroup>(ctx, "ControlMode", 1);
    place(*mode, 826, 64, 71, 40);
    input = std::make_unique<TabGroup>(ctx, "InputMode", 3);
    place(*input, 826, 108, 71, 21);
    knob(gain, "InputGain", "Input", 924, 55, colours::accent, {}, 54);
    place(meter, 954, 51, 9, 68);
}

void ControlModeSection::tick(float dt)
{
    auto& proc = host.processor();
    const int sel = int(ctx.value("InputMode")); // L, R, LR
    const float l = proc.takeInputPeak(0), r = proc.takeInputPeak(1);
    const float pk = sel == 0 ? l : sel == 1 ? r : juce::jmax(l, r);
    meter.push(&pk, 1, dt);
    const float db = meter.levelDb(0);
    const juce::String t = db <= -99.0f ? juce::String("-inf") : juce::String(db, 1);
    if (t != peakText)
    {
        peakText = t;
        repaint();
    }
}

void ControlModeSection::paintContent(juce::Graphics& g)
{
    text(g, "Control Mode", 826, 46, 90, 14, 11.0f, true);
    text(g, peakText, 938, 123, 40, 14, 10.0f, false, colours::text, juce::Justification::centred);
}

// ---------------------------------------------------------------------------------------- Env Follow

void EnvFollowSection::tick(float)
{
    const float db = host.processor().getEnvFollowerMeterDb();
    if (std::abs(db - outDb) > 0.05f)
    {
        outDb = db;
        repaint(1182 - origin.x, 64 - origin.y, 46, 84);
    }
}

EnvFollowSection::EnvFollowSection(EditorHost& h) : Section(h, { 981, 41, 248, 108 })
{
    enable = std::make_unique<TitleToggle>(ctx, "EnvelopeFollow", "Env Follow");
    place(*enable, 989, 46, 120, 16);
    knob(sharpness, "EnvFollowSharpness", "Sharpness", 1016, 74, colours::accent, {}, 52);
    knob(gate, "EnvFollowGate", "Gate dB", 1069, 74, colours::accent, {}, 52, false);
    knob(attack, "EnvFollowAttack", "Attack", 1117, 74, colours::accent, {}, 50);
    knob(release, "EnvFollowRelease", "Release", 1164, 74, colours::accent, {}, 50);
}

void EnvFollowSection::paintContent(juce::Graphics& g)
{
    // Out (EnvFollowerOutenv): solo visualizzazione del guadagno dell'envelope follower, scala −60…0 dB.
    text(g, "Out", 1190, 67, 30, 14, 10.0f, false, colours::text, juce::Justification::centred);
    const int rx = 1198 - origin.x, top = 84 - origin.y, bottom = 126 - origin.y;
    g.setColour(colours::border);
    g.fillRect(rx - 1, top, 6, bottom - top);
    g.setColour(colours::field.brighter(0.15f));
    g.fillRect(rx, top, 4, bottom - top);
    juce::Path tri;
    const float frac = juce::jlimit(0.0f, 1.0f, (outDb + 60.0f) / 60.0f);
    const float ty = float(bottom) - 6.0f - frac * float(bottom - top - 12);
    tri.addTriangle(float(rx) + 4.0f, ty, float(rx) + 13.0f, ty - 6.0f, float(rx) + 13.0f, ty + 6.0f);
    g.setColour(juce::Colours::white);
    g.fillPath(tri);
    text(g, outDb <= -99.0f ? juce::String("-inf") : juce::String(outDb, 1) + " dB", 1182, 130, 46, 14, 10.0f, false,
         colours::text, juce::Justification::centred);
}

// ---------------------------------------------------------------------------------------- Trigger

TriggerSection::TriggerSection(EditorHost& h) : Section(h, { 1234, 41, 273, 108 })
{
    mode = std::make_unique<TabGroup>(ctx, "TrigMode", 2);
    place(*mode, 1242, 65, 123, 59);
    periodMode = std::make_unique<CycleButton>(ctx, "PeriodMode");
    periodMode->setColour(juce::TextButton::textColourOffId, colours::textDim);
    place(*periodMode, 1373, 47, 57, 18);
    knob(period, "TrigBeatPeriod", "", 1396, 62, colours::accent, "TrigBeatPeriodVar", 60);
    sync = std::make_unique<ParamMenu>(ctx, "SyncPeriod");
    place(*sync, 1371, 76, 52, 17);
    syncVar = std::make_unique<NumberField>(ctx, "TrigBeatPeriodVar");
    place(*syncVar, 1369, 116, 54, 16);
    roundButton(quantize, "Q", "Quantize period to the host tempo.", 1415, 76,
                [this] { quantizeToTempo(ctx, "TrigBeatPeriod", host.processor().getHostBpm()); });
    knob(chance, "TriggerProbability", "Chance", 1471, 54, colours::accentBlue, {}, 60);
    tick(0.0f);
}

void TriggerSection::tick(float)
{
    const bool syncMode = ctx.value("PeriodMode") >= 0.5f;
    period->setVisible(!syncMode);
    quantize->setVisible(!syncMode);
    sync->setVisible(syncMode);
    syncVar->setVisible(syncMode);
}

void TriggerSection::paintContent(juce::Graphics& g)
{
    text(g, "Trigger Mode", 1242, 46, 110, 14, 11.0f, true);
}

// ---------------------------------------------------------------------------------------- Live Audio

LiveAudioSection::LiveAudioSection(EditorHost& h) : Section(h, { 817, 154, 690, 133 })
{
    audioType = std::make_unique<ParamMenu>(ctx, "LiveAudioType");
    place(*audioType, 892, 162, 80, 17);
    roundButton(weightsReset, "R", kResetTip, 978, 162, [this] { resetGroup(ctx, ResetGroup::LiveWeights); });

    const char* ids[] = { "LivePitchWeight", "LivePeriodicityWeight", "LiveLoudnessWeight", "LiveBrightnessWeight" };
    const int cx[] = { 852, 904, 956, 1008 };
    for (int i = 0; i < 4; ++i)
    {
        weights[size_t(i)] = std::make_unique<Fader>(ctx, ids[i]);
        weights[size_t(i)]->setColour(juce::Slider::thumbColourId, juce::Colours::white);
        place(*weights[size_t(i)], cx[i] - 10, 199, 20, 48);
    }

    analysis = std::make_unique<TitleToggle>(ctx, "LiveAnalysisActive", "Descriptor Analysis");
    place(*analysis, 1051, 162, 200, 16);
    roundButton(analysisReset, "R", kResetTip, 1482, 162, [this] { resetGroup(ctx, ResetGroup::LiveAnalysis); });
    win = std::make_unique<NumberField>(ctx, "LiveWinSize", false);
    place(*win, 1453, 183, 45, 15);
    hop = std::make_unique<NumberField>(ctx, "LiveHopSize", false);
    place(*hop, 1453, 202, 45, 15);
    thresh = std::make_unique<NumberField>(ctx, "LivePeriodicityThresh", false);
    place(*thresh, 1453, 221, 45, 15);
    calibrate = std::make_unique<TitleToggle>(ctx, "LiveCalibrate", "Calibrate");
    place(*calibrate, 1355, 247, 110, 16);
    roundButton(calibrationReset, "R", "Reset (remove) calibration.", 1482, 247,
                [this] { host.processor().resetLiveCalibration(); });
    tick(0.0f);
}

void LiveAudioSection::tick(float)
{
    // Attenuato (45 %) in XY Control, ma sempre utilizzabile.
    const float a = ctx.value("ControlMode") >= 0.5f ? 1.0f : kDisabledAlpha;
    if (std::abs(getAlpha() - a) > 0.01f)
        setAlpha(a);
    const auto d = host.processor().getLiveDisplay();
    if (d != display)
    {
        display = d;
        repaint(1052 - origin.x, 183 - origin.y, 291, 68);
    }
    repaint(0, 95, 240, 14); // valori dei pesi
}

namespace
{
juce::String noteName(float hz)
{
    if (!(hz > 0.0f))
        return juce::String::fromUTF8("\xe2\x80\x93");
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int midi = int(std::lround(69.0 + 12.0 * std::log2(double(hz) / 440.0)));
    return juce::String(names[((midi % 12) + 12) % 12]) + juce::String(midi / 12 - 1);
}
} // namespace

void LiveAudioSection::paintContent(juce::Graphics& g)
{
    text(g, "Audio Type", 826, 162, 66, 17, 11.0f, true);
    const char* names[] = { "Pitch", "Periodicity", "Loudness", "Brightness" };
    const char* ids[] = { "LivePitchWeight", "LivePeriodicityWeight", "LiveLoudnessWeight", "LiveBrightnessWeight" };
    const int cx[] = { 852, 904, 956, 1008 };
    for (int i = 0; i < 4; ++i)
    {
        text(g, names[i], cx[i] - 30, 184, 60, 14, 10.0f, false, colours::text, juce::Justification::centred);
        text(g, juce::String(ctx.value(ids[i]), 2), cx[i] - 30, 250, 60, 14, 10.0f, false, colours::text,
             juce::Justification::centred);
    }
    text(g, "Descriptor Weights", 870, 267, 120, 14, 10.0f, true, colours::text, juce::Justification::centred);
    g.setColour(colours::border);
    g.fillRect(1043 - origin.x, 162 - origin.y, 1, 114);

    // Display dei descrittori live: mediana a 3 frame di Pitch (Hz), Periodicity, Loudness (dB), Brightness (Hz).
    const auto box = juce::Rectangle<int>(1052 - origin.x, 183 - origin.y, 291, 68);
    g.setColour(juce::Colours::black);
    g.fillRoundedRectangle(box.toFloat(), 3.0f);
    const bool active = ctx.value("ControlMode") >= 0.5f && ctx.value("LiveAnalysisActive") >= 0.5f;
    for (int i = 0; i < 4; ++i)
    {
        const float v = display[size_t(i)];
        const bool valid = active && std::isfinite(v) && (i != 2 || v > -119.0f);
        // Barre: Pitch 50 Hz–2 kHz (log), Periodicity 0–1, Loudness −60…0 dB, Brightness 0–8 kHz.
        float frac = 0.0f;
        juce::String t = juce::String::fromUTF8("\xe2\x80\x93");
        if (valid)
        {
            switch (i)
            {
                case 0: frac = v > 0.0f ? float(std::log(v / 50.0) / std::log(40.0)) : 0.0f; t = noteName(v); break;
                case 1: frac = v; t = juce::String(v, 2); break;
                case 2: frac = (v + 60.0f) / 60.0f; t = juce::String(juce::roundToInt(v)) + " dB"; break;
                default: frac = v / 8000.0f; t = juce::String(juce::roundToInt(v)) + "Hz"; break;
            }
        }
        frac = juce::jlimit(0.0f, 1.0f, frac);
        text(g, names[i], 1060, 188 + i * 15, 100, 15, 10.0f, false, colours::accent);
        if (frac > 0.0f)
        {
            g.setColour(colours::accentBlue);
            g.fillRect(juce::Rectangle<float>(float(1128 - origin.x), float(192 + i * 15 - origin.y), 100.0f * frac, 6.0f));
        }
        text(g, t, 1270, 188 + i * 15, 65, 15, 10.0f, false, colours::accent, juce::Justification::centredRight);
    }
    const auto dim = colours::textDim;
    text(g, "Window Size [ms]", 1356, 183, 95, 15, 10.0f, false, dim);
    text(g, "Hop Size [ms]", 1356, 202, 95, 15, 10.0f, false, dim);
    text(g, "Periodicity Thresh.", 1356, 221, 95, 15, 10.0f, false, dim);
}

// ---------------------------------------------------------------------------------------- Envelope params

EnvParamsSection::EnvParamsSection(EditorHost& h) : Section(h, { 818, 291, 308, 145 })
{
    knob(reverse, "ReverseProbability", "Reverse", 852, 304, colours::accent, {}, 60);
    knob(durationAbs, "EnvDuration", "Duration", 908, 304, colours::accentBlue, {}, 54);
    knob(durationRel, "EnvDurationRelative", "Duration", 908, 304, colours::accentBlue, {}, 54);
    durationMode = std::make_unique<CycleButton>(ctx, "EnvDurationMode");
    place(*durationMode, 935, 318, 28, 17);
    durationVar = std::make_unique<NumberField>(ctx, "EnvDurationVar");
    place(*durationVar, 888, 358, 77, 16);
    knob(attack, "EnvAttack", "Attack", 997, 304, colours::accent, {}, 54);
    link = std::make_unique<ToggleParam>(ctx, "EnvLink", "L", true);
    place(*link, 1016, 319, 16, 16);
    knob(release, "EnvRelease", "Release", 1069, 304, colours::accent, {}, 56);
    roundButton(reset, "R", kResetTip, 1101, 297, [this] { resetGroup(ctx, ResetGroup::Envelope); });
    attackCurve = std::make_unique<NumberField>(ctx, "EnvAttackCurve");
    place(*attackCurve, 978, 376, 42, 15);
    releaseCurve = std::make_unique<NumberField>(ctx, "EnvReleaseCurve");
    place(*releaseCurve, 1053, 376, 42, 15);
    roundButton(quantize, "Q", "Quantize envelope attack and release time to the host tempo.", 1101, 376, [this] {
        const double bpm = host.processor().getHostBpm();
        quantizeToTempo(ctx, "EnvAttack", bpm);
        quantizeToTempo(ctx, "EnvRelease", bpm);
    });
    linker = std::make_unique<EnvLinker>(ctx);
    tick(0.0f);
}

void EnvParamsSection::tick(float)
{
    const bool rel = ctx.value("EnvDurationMode") >= 0.5f;
    durationAbs->setVisible(!rel);
    durationRel->setVisible(rel);
    // Le curve valgono solo per la forma exponential: altrimenti attenuate.
    const float a = int(ctx.value("EnvShape")) == 3 ? 1.0f : kDisabledAlpha;
    attackCurve->setAlpha(a);
    releaseCurve->setAlpha(a);
}

void EnvParamsSection::paintContent(juce::Graphics& g)
{
    text(g, "exp.", 1022, 376, 30, 15, 10.0f, false, colours::text, juce::Justification::centred);
}

// ---------------------------------------------------------------------------------------- Envelope view

EnvelopeViewSection::EnvelopeViewSection(EditorHost& h) : Section(h, { 1130, 291, 377, 145 })
{
    shape = std::make_unique<ParamMenu>(ctx, "EnvShape");
    place(*shape, 1192, 298, 117, 17);
    view = std::make_unique<EnvelopeView>(ctx);
    place(*view, 1138, 320, 362, 108);
}

void EnvelopeViewSection::tick(float)
{
    view->refresh();
}

void EnvelopeViewSection::paintContent(juce::Graphics& g)
{
    text(g, "Envelope", 1138, 298, 54, 17, 11.0f, true);
}

// ---------------------------------------------------------------------------------------- Filter

FilterSection::FilterSection(EditorHost& h) : Section(h, { 818, 441, 309, 89 })
{
    enable = std::make_unique<TitleToggle>(ctx, "FiltActive", "Filter");
    place(*enable, 826, 446, 90, 16);
    types = std::make_unique<FilterTypeGrid>(ctx);
    place(*types, 826, 469, 83, 38);
    knob(freq, "FiltFreq", "Freq", 943, 454, colours::accent, "FiltFreqVar", 60);
    knob(q, "FiltQ", "Q", 1005, 454, colours::accent, "FiltQVar", 60);
    knob(gain, "FiltGain", "FGain", 1067, 454, colours::accent, {}, 60);
    roundButton(reset, "R", kResetTip, 1102, 447, [this] { resetGroup(ctx, ResetGroup::Filter); });
}

void FilterSection::paintContent(juce::Graphics&) {}

// ---------------------------------------------------------------------------------------- Transp e Gain

TranspGainSection::TranspGainSection(EditorHost& h) : Section(h, { 1132, 441, 375, 89 })
{
    knob(transp, "Transp", "Transp", 1275, 454, colours::accent, "TranspVar", 60);
    knob(gain, "Gain", "Gain", 1363, 454, colours::accent, "GainVar", 60);
    roundButton(reset, "R", kResetTip, 1482, 452, [this] { resetGroup(ctx, ResetGroup::TranspGain); });
}

// ---------------------------------------------------------------------------------------- Output

OutputSection::OutputSection(EditorHost& h) : Section(h, { 818, 535, 689, 116 })
{
    speakers = std::make_unique<ParamMenu>(
        ctx, "SpeakerLayout",
        juce::StringArray { "Stereo", "4.0", "8.0 C", "8.0 L/R", "8.0 circ.", "7.0+Cb" });
    place(*speakers, 917, 542, 64, 17);
    setup.setTooltip("Open Speaker Setup: layout, variants and speaker positions.");
    setup.onClick = [this] { host.openSpeakerSetup(); };
    place(setup, 986, 542, 50, 17);
    roundButton(reset, "R", kResetTip, 1043, 542, [this] { resetGroup(ctx, ResetGroup::Output); });

    directOn = std::make_unique<ToggleParam>(ctx, "OutputDirectEnable", "", true);
    place(*directOn, 859, 566, 15, 15);
    direct = std::make_unique<Fader>(ctx, "OutputDirect");
    place(*direct, 836, 585, 20, 44);
    smooth = std::make_unique<ToggleParam>(ctx, "OutputSmooth", "Smooth", false);
    place(*smooth, 922, 588, 54, 32);

    knob(pan, "OutputPan", "Pan", 1012, 572, colours::accent, "OutputPanVar", 60);
    knob(width, "OutputWidth", "Width", 1072, 572, colours::accentBlue, "OutputWidthVar", 60);
    knob(spread, "OutputSpread", "Spread", 1132, 572, colours::accentBlue, "OutputSpreadVar", 60);
    knob(varRate, "OutputVarRate", "VarRate", 1192, 572, colours::accent, "OutputVarRateVar", 60);
    roundButton(varRateQ, "Q", "Looks for the closest tempo-relative time value for VarRate (4th, 8th, 16th...).",
                1210, 587, [this] { quantizeToTempo(ctx, "OutputVarRate", host.processor().getHostBpm()); });
    knob(distance, "OutputDistance", "Distance", 1262, 572, colours::accent, {}, 60);
    knob(scatter, "OutputScatter", "Scatter", 1322, 572, colours::accent, {}, 60);
    distribution = std::make_unique<TabGroup>(ctx, "OutputScatterDistribution", 1);
    place(*distribution, 1354, 586, 46, 36);
    place(meters, 1404, 564, 98, 56);
    tick(0.0f);
}

void OutputSection::tick(float dt)
{
    auto& proc = host.processor();
    const int n = numChannelsFor(layoutFromIndex(int(ctx.value("SpeakerLayout"))));
    meters.setNumChannels(n);
    float pk[spatial::kMaxSpeakers] {};
    for (int c = 0; c < n; ++c)
        pk[c] = proc.getSpatializer().takePeak(c);
    if (dt > 0.0f)
        meters.push(pk, n, dt);
    const auto t = juce::String(formatValue(*findParam("OutputDirect"), ctx.value("OutputDirect")));
    if (t != directText)
    {
        directText = t;
        repaint(0, 95, 70, 20);
    }
}

void OutputSection::paintContent(juce::Graphics& g)
{
    text(g, "Output", 826, 542, 44, 17, 11.0f, true);
    text(g, "Speakers", 870, 542, 46, 17);
    text(g, "Direct", 826, 566, 34, 15);
    text(g, directText, 820, 631, 52, 14, 10.0f, false, colours::text, juce::Justification::centred);
}

} // namespace cs::ui
