#include "ui/CorpusViews.h"

#include "PluginProcessor.h"
#include "cs/analysis/Descriptors.h"
#include "cs/analysis/Segmentation.h"
#include "ui/Sections.h"
#include "ui/UiFormat.h"

#include <cmath>

namespace cs::ui
{

namespace
{
// Colori delle viste Analyze ed Edit (design-spec: sfondo #120c0a, attivi #ffa82e, etichette #5fd4e0).
const juce::Colour kInnerBorder { 0xff4a3b2a }; // riquadro dei parametri e separatore
const juce::Colour kTrack { 0xff3a2a14 };       // binario della barra di avanzamento
const juce::Colour kRowLine { 0xff2a2a2a };
const juce::Colour kRowSelected { 0xff21545c };
const juce::Colour kWaveBg { 0xffd9d6d0 };
const juce::Colour kWave { 0xff3f8a90 };

void stylePill(juce::TextButton& b, bool outline = false)
{
    b.getProperties().set(outline ? "outline" : "pill", true);
    b.setColour(juce::TextButton::textColourOffId, colours::accent);
    b.setColour(juce::TextButton::textColourOnId, colours::activeText);
}

void styleMenu(juce::ComboBox& m)
{
    m.setColour(juce::ComboBox::backgroundColourId, juce::Colours::transparentBlack);
    m.setColour(juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    m.setColour(juce::ComboBox::textColourId, colours::accent);
    m.setColour(juce::ComboBox::arrowColourId, colours::accent);
}

void styleField(NumberField& f)
{
    f.getProperties().set("plain", true);
    f.getProperties().set("right", true);
    f.setFill(juce::Colours::transparentBlack, colours::accent);
}

juce::String trimNumber(double v, int decimals)
{
    auto s = juce::String(v, decimals);
    if (s.containsChar('.'))
        s = s.trimCharactersAtEnd("0").trimCharactersAtEnd(".");
    return s == "-0" ? juce::String("0") : s;
}

constexpr const char* kAudioWildcard = "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a;*.caf";

bool isAudioOrFolder(const juce::String& path)
{
    const juce::File f(path);
    return f.isDirectory() || f.hasFileExtension("wav;aif;aiff;flac;mp3;ogg;m4a;caf");
}

void placeRows(std::vector<ViewRow>& rows, int x, int y, int w, int labelW)
{
    for (auto& r : rows)
    {
        r.label->setBounds(x, y, labelW, 18);
        r.control->setBounds(x + labelW, y, w - labelW, 18);
        y += 22;
    }
}
} // namespace

// ============================================================================================ Analyze

AnalyzeView::AnalyzeView(EditorHost& h) : host(h), ctx(h.context())
{
    // Coordinate locali misurate sulla bozza (pagina 3 del PDF), riquadro 526 × 526.
    for (auto* b : { &clear, &sample, &folder, &read, &write, &analyze, &abort })
    {
        stylePill(*b);
        addAndMakeVisible(*b);
    }
    clear.setBounds(22, 44, 120, 18);
    clear.setTooltip("Remove all sound files of the selected voice from the corpus.");
    clear.onClick = [this] { host.processor().getCorpusManager().clearVoice(voice()); };
    sample.setBounds(184, 53, 60, 18);
    sample.setTooltip("Load one or more sound files into the selected voice, segment and analyze them.");
    sample.onClick = [this] { chooseFiles(false); };
    folder.setBounds(249, 53, 54, 18);
    folder.setTooltip("Load all sound files of a folder into the selected voice, segment and analyze them.");
    folder.onClick = [this] { chooseFiles(true); };
    read.setBounds(357, 53, 47, 18);
    read.setTooltip("Read a corpus file (JSON) into the selected voice.");
    read.onClick = [this] { readCorpusFile(); };
    write.setBounds(409, 53, 49, 18);
    write.setTooltip("Write the selected voice as a corpus file (JSON).");
    write.onClick = [this] { writeCorpusFile(); };
    analyze.setBounds(39, 192, 63, 18);
    analyze.setTooltip(ctx.help("AnalyzeSelection").isNotEmpty()
                           ? juce::String("Press to segment and analyze all sounds in the corpus.")
                           : juce::String());
    analyze.onClick = [this] { analyzeAll(); };
    abort.setBounds(108, 192, 51, 18);
    abort.setTooltip("Press to abort analysis.");
    abort.onClick = [this] { host.processor().getCorpusManager().abort(); };

    importMode = std::make_unique<ParamMenu>(ctx, "AnalyzeImportSampleMode");
    styleMenu(*importMode);
    addAndMakeVisible(*importMode);
    importMode->setBounds(268, 23, 58, 18);

    modeTabs = std::make_unique<TabGroup>(ctx, "AnalyzeSelection", 4);
    modeTabs->setGap(6);
    for (int i = 0; i < modeTabs->numButtons(); ++i)
        stylePill(modeTabs->button(i), true);
    addAndMakeVisible(*modeTabs);
    modeTabs->setBounds(285, 136, 216, 21);

    reset = std::make_unique<RoundButton>("R", "Reset parameters to defaults.", [this] {
        if (mode == 1)
            resetGroup(ctx, ResetGroup::Chop);
        else if (mode == 2)
            resetGroup(ctx, ResetGroup::Gate);
        else if (mode == 3)
            resetGroup(ctx, ResetGroup::Onset);
    });
    addAndMakeVisible(*reset);
    reset->setBounds(468, 193, 16, 16);

    // Parametri per modalità. Sinistra: SKataRT; destra: estensioni (§3.2), non automatizzabili.
    auto analysisRows = [this](std::vector<ViewRow>& v, bool none) {
        if (none)
            v.push_back(menuRow("AnalyzeHopSizeNone", "Hop Size"));
        v.push_back(menuRow("AnalyzeWinSize", "Window Size"));
        if (!none)
            v.push_back(menuRow("AnalyzeHopSize", "Hop Size"));
        v.push_back(menuRow("AnalyzeFftSize", "FFT Size"));
        v.push_back(menuRow("UnitDescriptorStat", "Grain Statistic"));
    };
    analysisRows(right[0], true);

    left[1].push_back(numberRow("ChopSegmentDuration", "Segment duration"));
    left[1].push_back(numberRow("ChopOffsetThreshold", "First Segment Offset"));
    analysisRows(right[1], false);

    left[2].push_back(numberRow("GateOnsetThreshold", "Onset Threshold"));
    left[2].push_back(numberRow("GateOffsetThreshold", "Offset Threshold"));
    left[2].push_back(numberRow("GateDurationThreshold", "Min Duration"));
    left[2].push_back(numberRow("GateMinimumOnsetInterval", "Min Onset Interval"));
    left[2].push_back(numberRow("GateMaximumSegmentDuration", "Max Segment Duration"));
    right[2].push_back(menuRow("GateDetectionWindow", "Detection Window"));
    right[2].push_back(toggleRow("GateRefinement", "Refinement"));
    right[2].push_back(numberRow("SegmentPreRoll", "Pre-roll"));
    analysisRows(right[2], false);

    left[3].push_back(numberRow("OnsetOnsetThreshold", "Onset Threshold"));
    left[3].push_back(numberRow("OnsetMedianFilterSize", "Filter Size"));
    left[3].push_back(numberRow("OnsetOffsetThreshold", "Offset Threshold"));
    left[3].push_back(numberRow("OnsetDurationThreshold", "Min Duration"));
    left[3].push_back(numberRow("OnsetMinimumOnsetInterval", "Min Onset Interval"));
    left[3].push_back(numberRow("OnsetMaximumSegmentDuration", "Max Segment Duration"));
    left[3].push_back(toggleRow("OnsetMarkStartOfBuffer", "Mark Start"));
    left[3].push_back(menuRow("OnsetDetectionCalculationMode", "ODF Mode"));
    right[3].push_back(menuRow("OnsetDetectionWindow", "Detection Window"));
    right[3].push_back(toggleRow("OnsetRefinement", "Refinement"));
    right[3].push_back(numberRow("SegmentPreRoll", "Pre-roll"));
    analysisRows(right[3], false);

    header[1] = menuRow("ChopQuantize", "Quantize");
    header[3] = menuRow("OnsetPreset", "Preset");

    for (int m = 0; m < 4; ++m)
    {
        placeRows(left[size_t(m)], 38, 222, 214, 120);
        placeRows(right[size_t(m)], 272, 244, 214, 110);
        for (auto& r : left[size_t(m)])
            addChildComponent(*r.label), addChildComponent(*r.control);
        for (auto& r : right[size_t(m)])
            addChildComponent(*r.label), addChildComponent(*r.control);
        if (header[size_t(m)].label)
        {
            header[size_t(m)].label->setBounds(330, 192, 60, 18);
            header[size_t(m)].label->setJustificationType(juce::Justification::centredRight);
            header[size_t(m)].control->setBounds(394, 192, 66, 18);
            addChildComponent(*header[size_t(m)].label);
            addChildComponent(*header[size_t(m)].control);
        }
    }

    // ChopQuantize non agisce durante l'analisi: imposta ChopSegmentDuration alla nota al tempo corrente (§3.2).
    quantizeAttachment = std::make_unique<juce::ParameterAttachment>(ctx.param("ChopQuantize"),
                                                                     [this](float v) { onChopQuantize(v); });
    quantizeAttachment->sendInitialUpdate();
    quantizeReady = true;
    tick();
}

AnalyzeView::~AnalyzeView() = default;

ViewRow AnalyzeView::numberRow(const juce::String& id, const juce::String& label)
{
    ViewRow r;
    r.label = std::make_unique<TextLabel>(label, 11.0f, false, juce::Justification::centredLeft, colours::viewLabel);
    auto f = std::make_unique<NumberField>(ctx, id);
    styleField(*f);
    r.control = std::move(f);
    return r;
}

ViewRow AnalyzeView::menuRow(const juce::String& id, const juce::String& label)
{
    ViewRow r;
    r.label = std::make_unique<TextLabel>(label, 11.0f, false, juce::Justification::centredLeft, colours::viewLabel);
    auto m = std::make_unique<ParamMenu>(ctx, id);
    styleMenu(*m);
    m->setJustificationType(juce::Justification::centredRight);
    r.control = std::move(m);
    return r;
}

ViewRow AnalyzeView::toggleRow(const juce::String& id, const juce::String& label)
{
    struct RightToggle final : public juce::Component
    {
        RightToggle(UiContext& c, const juce::String& pid) : t(c, pid, {}, true) { addAndMakeVisible(t); }
        void resized() override { t.setBounds(getWidth() - 14, (getHeight() - 14) / 2, 14, 14); }
        ToggleParam t;
    };
    ViewRow r;
    r.label = std::make_unique<TextLabel>(label, 11.0f, false, juce::Justification::centredLeft, colours::viewLabel);
    r.control = std::make_unique<RightToggle>(ctx, id);
    return r;
}

int AnalyzeView::voice() const
{
    return juce::jlimit(0, kNumVoices - 1, int(ctx.value("CorpusVoiceSelection")));
}

void AnalyzeView::onChopQuantize(float index)
{
    if (!quantizeReady)
        return;
    const double bpm = juce::jmax(1.0, host.processor().getHostBpm());
    const double whole = 4.0 * 60000.0 / bpm; // 1/1 = quattro movimenti
    const double ms = whole * std::pow(2.0, double(juce::roundToInt(index)) - 7.0);
    const auto& spec = ctx.spec("ChopSegmentDuration");
    ctx.set("ChopSegmentDuration", juce::jlimit(spec.min, spec.max, float(ms)));
}

void AnalyzeView::setMode(int m)
{
    mode = m;
    for (int i = 0; i < 4; ++i)
    {
        const bool on = i == m;
        for (auto& r : left[size_t(i)])
            r.label->setVisible(on), r.control->setVisible(on);
        for (auto& r : right[size_t(i)])
            r.label->setVisible(on), r.control->setVisible(on);
        if (header[size_t(i)].label)
            header[size_t(i)].label->setVisible(on), header[size_t(i)].control->setVisible(on);
    }
    reset->setVisible(m != 0);
    const int rows = juce::jmax(int(left[size_t(m)].size()), int(right[size_t(m)].size()) + 1);
    boxBottom = 222 + rows * 22 + 40;
    repaint();
}

void AnalyzeView::tick()
{
    const int m = juce::jlimit(0, 3, int(ctx.value("AnalyzeSelection")));
    if (m != mode)
        setMode(m);

    auto& mgr = host.processor().getCorpusManager();
    const bool nowBusy = mgr.isBusy();
    const double p = nowBusy ? mgr.getProgress() : (busy ? 1.0 : progress);
    const auto snap = mgr.snapshot();
    const int v = voice();
    if (snap.get() != lastSnapshot || v != lastVoice || nowBusy != busy || std::abs(p - progress) > 0.002)
    {
        lastSnapshot = snap.get();
        lastVoice = v;
        busy = nowBusy;
        progress = p;
        const auto& cv = snap->voice(v);
        const int nf = int(cv.files.size()), nu = int(cv.units.size());
        if (nf == 0)
            status = "No sound files";
        else if (!cv.analyzed)
            status = juce::String(nf) + (nf == 1 ? " file" : " files") + ", not analyzed";
        else
            status = juce::String(nu) + (nu == 1 ? " segment in " : " segments in ") + juce::String(nf)
                     + (nf == 1 ? " file" : " files");
        errors = busy ? juce::String() : mgr.getLastErrors().joinIntoString("; ");
        abort.setEnabled(busy);
        write.setEnabled(nf > 0);
        clear.setEnabled(nf > 0);
        repaint();
    }
}

void AnalyzeView::paint(juce::Graphics& g)
{
    g.fillAll(colours::viewBg);
    g.setColour(colours::accent);
    g.drawRect(getLocalBounds(), 1);

    g.setColour(colours::viewLabel);
    g.setFont(font(13.0f, true));
    g.drawText("Voice " + juce::String(voice() + 1), 22, 22, 200, 18, juce::Justification::centredLeft);
    g.setFont(font(11.0f));
    g.drawText(status, 22, 68, 132, 16, juce::Justification::centredLeft);

    // Riquadri Sample File/Folder e Corpus File.
    g.setColour(colours::viewLabel.withAlpha(dragOver ? 1.0f : 0.85f));
    if (dragOver)
    {
        g.setColour(colours::viewLabel.withAlpha(0.15f));
        g.fillRect(156, 12, 175, 75);
        g.setColour(colours::viewLabel);
    }
    g.drawRect(156, 12, 175, 75, dragOver ? 2 : 1);
    g.drawRect(346, 12, 123, 70, 1);
    g.setFont(font(11.0f));
    g.drawText(juce::String::fromUTF8("Sample File/Folder \xc2\xb7"), 160, 23, 108, 18,
               juce::Justification::centredRight);
    g.drawText("Corpus File", 346, 23, 123, 18, juce::Justification::centred);
    g.setFont(font(10.0f));
    g.drawText("or drop files here", 156, 74, 175, 12, juce::Justification::centred);

    g.setColour(kInnerBorder);
    g.fillRect(22, 117, 479, 1);
    g.setColour(colours::viewLabel);
    g.setFont(font(11.0f));
    g.drawText("Segmentation Mode", 22, 137, 160, 18, juce::Justification::centredLeft);

    // Riquadro dei parametri, avanzamento in fondo.
    g.setColour(kInnerBorder);
    g.drawRoundedRectangle(juce::Rectangle<float>(22.5f, 175.5f, 478.0f, float(boxBottom - 175)), 4.0f, 1.0f);
    if (!right[size_t(mode)].empty())
    {
        g.setColour(colours::textDim);
        g.setFont(font(9.0f));
        g.drawText("EXTENSIONS (NOT IN SKATART)", 272, 222, 214, 18, juce::Justification::centredLeft);
    }
    if (mode == 0)
    {
        g.setColour(colours::viewLabel.withAlpha(0.7f));
        g.setFont(font(11.0f));
        g.drawText("Each sound file is one grain.", 38, 222, 214, 18, juce::Justification::centredLeft);
    }
    const int py = boxBottom - 30;
    g.setColour(colours::viewLabel);
    g.setFont(font(11.0f));
    g.drawText("Progress", 38, py, 70, 18, juce::Justification::centredLeft);
    const auto track = juce::Rectangle<float>(98.0f, float(py) + 7.5f, 386.0f, 3.0f);
    g.setColour(kTrack);
    g.fillRect(track);
    g.setColour(colours::accent);
    g.fillRect(track.withWidth(track.getWidth() * float(juce::jlimit(0.0, 1.0, progress))));
    if (errors.isNotEmpty())
    {
        g.setColour(juce::Colour(0xffff6b5a));
        g.setFont(font(10.0f));
        g.drawFittedText(errors, 30, boxBottom + 8, 466, 30, juce::Justification::topLeft, 2);
    }
}

bool AnalyzeView::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& f : files)
        if (isAudioOrFolder(f))
            return true;
    return false;
}

void AnalyzeView::fileDragEnter(const juce::StringArray&, int, int)
{
    dragOver = true;
    repaint();
}

void AnalyzeView::fileDragExit(const juce::StringArray&)
{
    dragOver = false;
    repaint();
}

void AnalyzeView::filesDropped(const juce::StringArray& paths, int, int)
{
    dragOver = false;
    juce::Array<juce::File> files;
    for (const auto& p : paths)
    {
        const juce::File f(p);
        if (f.isDirectory())
            files.addArray(audioFilesInFolder(f));
        else if (isAudioOrFolder(p))
            files.add(f);
    }
    importFiles(files);
    repaint();
}

void AnalyzeView::importFiles(const juce::Array<juce::File>& files)
{
    if (files.isEmpty())
        return;
    auto& mgr = host.processor().getCorpusManager();
    const auto get = [this](std::string_view id) { return ctx.value(juce::String(std::string(id))); };
    const int v = voice();
    mgr.importFiles(v, files, ImportMode(juce::jlimit(0, 1, int(ctx.value("AnalyzeImportSampleMode")))));
    // Load & segment: i file caricati si segmentano e si analizzano subito con le impostazioni correnti.
    mgr.analyzeVoice(v, analysis::SegmentationSettings::fromParams(get), analysis::AnalysisSettings::fromParams(get));
}

void AnalyzeView::analyzeAll()
{
    const auto get = [this](std::string_view id) { return ctx.value(juce::String(std::string(id))); };
    host.processor().getCorpusManager().analyzeAll(analysis::SegmentationSettings::fromParams(get),
                                                   analysis::AnalysisSettings::fromParams(get));
}

void AnalyzeView::chooseFiles(bool isFolder)
{
    chooser = std::make_unique<juce::FileChooser>(isFolder ? "Choose a folder of sound files" : "Choose sound files",
                                                  juce::File(), isFolder ? juce::String() : juce::String(kAudioWildcard));
    const int browserFlags = juce::FileBrowserComponent::openMode
                      | (isFolder ? juce::FileBrowserComponent::canSelectDirectories
                                  : juce::FileBrowserComponent::canSelectFiles
                                        | juce::FileBrowserComponent::canSelectMultipleItems);
    juce::Component::SafePointer<AnalyzeView> safe(this);
    chooser->launchAsync(browserFlags, [safe, isFolder](const juce::FileChooser& fc) {
        if (safe == nullptr || fc.getResults().isEmpty())
            return;
        if (isFolder)
            safe->importFiles(audioFilesInFolder(fc.getResult()));
        else
            safe->importFiles(fc.getResults());
    });
}

void AnalyzeView::readCorpusFile()
{
    chooser = std::make_unique<juce::FileChooser>("Read corpus file", juce::File(), "*.json");
    juce::Component::SafePointer<AnalyzeView> safe(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [safe](const juce::FileChooser& fc) {
                             if (safe != nullptr && fc.getResult() != juce::File())
                                 safe->host.processor().getCorpusManager().readVoiceJson(safe->voice(), fc.getResult());
                         });
}

void AnalyzeView::writeCorpusFile()
{
    const auto snap = host.processor().getCorpusManager().snapshot();
    const auto name = juce::File::createLegalFileName(juce::String(snap->voice(voice()).name()));
    const auto start = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                           .getChildFile((name.isEmpty() ? "corpus" : juce::File(name).getFileNameWithoutExtension())
                                         + ".json");
    chooser = std::make_unique<juce::FileChooser>("Write corpus file", start, "*.json");
    juce::Component::SafePointer<AnalyzeView> safe(this);
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                         [safe](const juce::FileChooser& fc) {
                             if (safe == nullptr || fc.getResult() == juce::File())
                                 return;
                             if (!safe->host.processor().getCorpusManager().writeVoiceJson(
                                     safe->voice(), fc.getResult().withFileExtension("json")))
                             {
                                 safe->errors = "Could not write " + fc.getResult().getFullPathName();
                                 safe->repaint();
                             }
                         });
}

// ============================================================================================ Edit

namespace
{
enum Column
{
    kColId = 1,
    kColSample,
    kColActive,
    kColBeg,
    kColEnd,
    kColGain,
    kColTransp
};
} // namespace

EditView::EditView(EditorHost& h) : host(h), ctx(h.context())
{
    // Coordinate locali misurate sulla bozza (pagina 5 del PDF), riquadro 526 × 526.
    list.setModel(this);
    list.setColour(juce::ListBox::backgroundColourId, colours::viewBg);
    list.setColour(juce::ListBox::outlineColourId, colours::border);
    list.setOutlineThickness(1);
    list.setRowHeight(20);
    list.getHeader().setStretchToFitActive(false);
    auto& hdr = list.getHeader();
    const int colFlags = juce::TableHeaderComponent::visible;
    hdr.addColumn("ID", kColId, 54, 30, -1, colFlags);
    hdr.addColumn("Sample", kColSample, 167, 60, -1, colFlags);
    hdr.addColumn("Active", kColActive, 61, 30, -1, colFlags);
    hdr.addColumn("Beg", kColBeg, 54, 30, -1, colFlags);
    hdr.addColumn("End", kColEnd, 53, 30, -1, colFlags);
    hdr.addColumn("Gain", kColGain, 48, 30, -1, colFlags);
    hdr.addColumn("Transp", kColTransp, 64, 30, -1, colFlags);
    hdr.setPopupMenuActive(false);
    list.setHeaderHeight(22);
    list.getViewport()->setScrollBarThickness(8);
    addAndMakeVisible(list);
    list.setBounds(10, 10, 503, 302);

    stylePill(storeButton);
    storeButton.setTooltip("Store the values of the selection (Begin, End, Gain, Transp, Active) in the grain.");
    storeButton.onClick = [this] { store(); };
    addAndMakeVisible(storeButton);
    storeButton.setBounds(65, 323, 49, 18);

    play = std::make_unique<ToggleParam>(ctx, "EditPlay", "Play", false);
    stylePill(*play, true);
    addAndMakeVisible(*play);
    play->setBounds(123, 323, 40, 18);
    autoPlay = std::make_unique<TitleToggle>(ctx, "EditAutoPlay", "Auto", 11.0f);
    addAndMakeVisible(*autoPlay);
    autoPlay->setBounds(170, 323, 50, 18);
    loop = std::make_unique<ToggleParam>(ctx, "EditLoop", "Loop", false);
    stylePill(*loop, true);
    addAndMakeVisible(*loop);
    loop->setBounds(221, 323, 44, 18);
    snap = std::make_unique<TitleToggle>(ctx, "EditSnapToZero", "Snap", 11.0f);
    addAndMakeVisible(*snap);
    snap->setBounds(273, 323, 52, 18);
    monitorGain = std::make_unique<NumberField>(ctx, "EditMonitorGain");
    styleField(*monitorGain);
    addAndMakeVisible(*monitorGain);
    monitorGain->setBounds(458, 323, 55, 18);

    auto field = [this](const juce::String& id, const juce::String& label, int y) {
        ViewRow r;
        r.label = std::make_unique<TextLabel>(label, 11.0f, false, juce::Justification::centredLeft, colours::accent);
        auto f = std::make_unique<NumberField>(ctx, id);
        f->setFill(juce::Colours::transparentBlack, colours::accent);
        f->getProperties().set("plain", true);
        f->lookAndFeelChanged();
        r.control = std::move(f);
        r.label->setBounds(9, y, 50, 18);
        r.control->setBounds(52, y, 56, 18);
        addAndMakeVisible(*r.label);
        addAndMakeVisible(*r.control);
        fields.push_back(std::move(r));
    };
    field("EditBeg", "Begin", 393);
    field("EditEnd", "End", 414);
    field("EditGain", "Gain", 435);
    field("EditTransp", "Transp", 456);
    {
        struct ActiveToggle final : public juce::Component
        {
            ActiveToggle(UiContext& c) : t(c, "EditActive", {}, true) { addAndMakeVisible(t); }
            void resized() override { t.setBounds(8, (getHeight() - 14) / 2, 14, 14); }
            ToggleParam t;
        };
        ViewRow r;
        r.label = std::make_unique<TextLabel>("Active", 11.0f, false, juce::Justification::centredLeft, colours::accent);
        r.control = std::make_unique<ActiveToggle>(ctx);
        r.label->setBounds(9, 477, 50, 18);
        r.control->setBounds(52, 477, 56, 18);
        addAndMakeVisible(*r.label);
        addAndMakeVisible(*r.control);
        fields.push_back(std::move(r));
    }
    waveArea = { 114, 352, 399, 162 };

    auto& mon = host.processor().getMonitor();
    playAttachment = std::make_unique<juce::ParameterAttachment>(ctx.param("EditPlay"), [this](float v) {
        if (v >= 0.5f)
            startMonitor();
        else
            host.processor().getMonitor().stop();
    });
    loopAttachment = std::make_unique<juce::ParameterAttachment>(
        ctx.param("EditLoop"), [&mon](float v) { mon.setLoop(v >= 0.5f); });
    monitorAttachment = std::make_unique<juce::ParameterAttachment>(
        ctx.param("EditMonitorGain"), [&mon](float v) { mon.setMonitorGainDb(v); });
    begAttachment = std::make_unique<juce::ParameterAttachment>(ctx.param("EditBeg"), [this](float) { updateWaveform(); });
    endAttachment = std::make_unique<juce::ParameterAttachment>(ctx.param("EditEnd"), [this](float) { updateWaveform(); });
    loopAttachment->sendInitialUpdate();
    monitorAttachment->sendInitialUpdate();
    // Un ascolto rimasto acceso da una sessione precedente non riparte da solo.
    if (ctx.value("EditPlay") >= 0.5f)
        ctx.set("EditPlay", 0.0f);
    refreshFromSnapshot(true);
}

EditView::~EditView()
{
    list.setModel(nullptr);
}

int EditView::voice() const
{
    return juce::jlimit(0, kNumVoices - 1, int(ctx.value("CorpusVoiceSelection")));
}

void EditView::refreshFromSnapshot(bool force)
{
    auto latest = host.processor().getCorpusManager().snapshot();
    const int v = voice();
    if (!force && latest == corpus && v == shownVoice)
        return;
    const bool sameVoice = v == shownVoice && corpus != nullptr;
    corpus = std::move(latest);
    shownVoice = v;
    const int n = getNumRows();
    ignoreSelection = true;
    list.updateContent();
    if (sameVoice && selected >= 0 && selected < n)
        list.selectRow(selected, true, true);
    else
    {
        selected = -1;
        list.deselectAllRows();
    }
    ignoreSelection = false;
    if (reloadAfterStore && selected >= 0)
        selectUnit(selected, false);
    reloadAfterStore = false;
    updateWaveform();
    repaint();
}

void EditView::tick()
{
    refreshFromSnapshot(false);
    auto& mon = host.processor().getMonitor();
    if (ctx.value("EditPlay") >= 0.5f && !mon.isPlaying())
        ctx.set("EditPlay", 0.0f);
    const float c = mon.isPlaying() ? mon.position() : -1.0f;
    if (std::abs(c - cursor) > 0.001f)
    {
        cursor = c;
        repaint(waveArea);
    }
}

int EditView::getNumRows()
{
    return corpus != nullptr ? int(corpus->voice(shownVoice).units.size()) : 0;
}

void EditView::paintRowBackground(juce::Graphics& g, int, int w, int h, bool isSelected)
{
    g.fillAll(isSelected ? kRowSelected : colours::viewBg);
    g.setColour(kRowLine);
    g.fillRect(0, h - 1, w, 1);
}

void EditView::paintCell(juce::Graphics& g, int row, int column, int w, int h, bool)
{
    if (corpus == nullptr)
        return;
    const auto& cv = corpus->voice(shownVoice);
    if (row < 0 || row >= int(cv.units.size()))
        return;
    const auto& u = cv.units[size_t(row)];
    juce::String t;
    switch (column)
    {
        case kColId: t = juce::String(shownVoice + 1) + "-" + juce::String(row); break;
        case kColSample:
            t = u.fileIndex >= 0 && u.fileIndex < int(cv.files.size()) ? juce::String(cv.files[size_t(u.fileIndex)]->name)
                                                                        : juce::String();
            break;
        case kColActive: t = u.active ? "1" : "0"; break;
        case kColBeg: t = trimNumber(u.startMs, 0); break;
        case kColEnd: t = trimNumber(u.endMs, 0); break;
        case kColGain: t = trimNumber(u.gainDb, 1); break;
        case kColTransp: t = trimNumber(u.transpSt, 2); break;
        default: break;
    }
    g.setColour(u.active ? colours::viewLabel : colours::viewLabel.withAlpha(0.45f));
    g.setFont(font(11.0f));
    g.drawText(t, 6, 0, w - 8, h, juce::Justification::centredLeft, true);
    g.setColour(kRowLine);
    g.fillRect(w - 1, 0, 1, h);
}

void EditView::selectedRowsChanged(int lastRowSelected)
{
    if (ignoreSelection || lastRowSelected < 0)
        return;
    selectUnit(lastRowSelected, true);
}

void EditView::selectUnit(int index, bool autoPlayIt)
{
    if (corpus == nullptr)
        return;
    const auto& cv = corpus->voice(shownVoice);
    if (index < 0 || index >= int(cv.units.size()))
        return;
    selected = index;
    if (list.getSelectedRow() != index)
    {
        ignoreSelection = true;
        list.selectRow(index, false, true);
        ignoreSelection = false;
    }
    const auto& u = cv.units[size_t(index)];
    ctx.set("EditBeg", float(u.startMs));
    ctx.set("EditEnd", float(u.endMs));
    ctx.set("EditGain", u.gainDb);
    ctx.set("EditTransp", u.transpSt);
    ctx.set("EditActive", u.active ? 1.0f : 0.0f);
    updateWaveform();
    if (autoPlayIt && ctx.value("EditAutoPlay") >= 0.5f)
    {
        if (ctx.value("EditPlay") >= 0.5f)
            startMonitor();
        else
            ctx.set("EditPlay", 1.0f);
    }
    repaint();
}

void EditView::selectLast()
{
    int g = host.processor().getLastPlayedUnit();
    const auto latest = host.processor().getCorpusManager().snapshot();
    if (g < 0 || latest == nullptr)
        return;
    for (int v = 0; v < kNumVoices; ++v)
    {
        const int n = int(latest->voice(v).units.size());
        if (g < n)
        {
            ctx.set("CorpusVoiceSelection", float(v));
            refreshFromSnapshot(true);
            selectUnit(g, true);
            list.scrollToEnsureRowIsOnscreen(g);
            return;
        }
        g -= n;
    }
}

void EditView::store()
{
    if (corpus == nullptr || selected < 0)
        return;
    UnitEdit e;
    e.active = ctx.value("EditActive") >= 0.5f;
    e.startMs = ctx.value("EditBeg");
    e.endMs = ctx.value("EditEnd");
    e.gainDb = ctx.value("EditGain");
    e.transpSt = ctx.value("EditTransp");
    reloadAfterStore = true;
    host.processor().getCorpusManager().editUnit(shownVoice, selected, e, ctx.value("EditSnapToZero") >= 0.5f);
}

void EditView::startMonitor()
{
    if (corpus == nullptr || selected < 0)
        return;
    const auto& cv = corpus->voice(shownVoice);
    if (selected >= int(cv.units.size()))
        return;
    const auto& u = cv.units[size_t(selected)];
    // Indice del file nel corpus del motore: i file delle voci precedenti vengono prima (toGrainCorpus).
    int audioIndex = u.fileIndex;
    for (int v = 0; v < shownVoice; ++v)
        audioIndex += int(corpus->voice(v).files.size());
    const double sr = corpus->workingSampleRate();
    synth::MonitorPlayer::Request r;
    r.audioIndex = audioIndex;
    r.begin = std::int64_t(std::llround(double(ctx.value("EditBeg")) * sr / 1000.0));
    r.end = std::int64_t(std::llround(double(ctx.value("EditEnd")) * sr / 1000.0));
    r.gainDb = ctx.value("EditGain");
    r.transpSt = ctx.value("EditTransp");
    host.processor().getMonitor().play(r);
}

void EditView::updateWaveform()
{
    wave.clear();
    if (corpus != nullptr && selected >= 0 && selected < int(corpus->voice(shownVoice).units.size()))
    {
        const auto& cv = corpus->voice(shownVoice);
        const auto& u = cv.units[size_t(selected)];
        if (u.fileIndex >= 0 && u.fileIndex < int(cv.files.size()))
        {
            const auto& f = *cv.files[size_t(u.fileIndex)];
            const double sr = corpus->workingSampleRate();
            const auto n = f.numSamples();
            const auto b = juce::jlimit<long long>(0, n, (long long)std::llround(ctx.value("EditBeg") * sr / 1000.0));
            const auto e = juce::jlimit<long long>(b, n, (long long)std::llround(ctx.value("EditEnd") * sr / 1000.0));
            const int cols = waveArea.getWidth() - 4;
            if (e > b && cols > 0)
            {
                wave.resize(size_t(cols));
                const float chScale = 1.0f / float(juce::jmax<size_t>(1, f.channels.size()));
                for (int c = 0; c < cols; ++c)
                {
                    const auto s0 = b + (e - b) * c / cols;
                    const auto s1 = juce::jmax(s0 + 1, b + (e - b) * (c + 1) / cols);
                    float lo = 0.0f, hi = 0.0f;
                    for (auto s = s0; s < s1 && s < n; ++s)
                    {
                        float m = 0.0f;
                        for (const auto& ch : f.channels)
                            m += ch[size_t(s)];
                        m *= chScale;
                        lo = juce::jmin(lo, m);
                        hi = juce::jmax(hi, m);
                    }
                    wave[size_t(c)] = { lo, hi };
                }
            }
        }
    }
    repaint(waveArea);
}

void EditView::paint(juce::Graphics& g)
{
    g.fillAll(colours::viewBg);
    g.setColour(colours::accent);
    g.drawRect(getLocalBounds(), 1);

    g.setColour(colours::viewLabel);
    g.setFont(font(11.0f));
    g.drawText("Selection", 9, 323, 56, 18, juce::Justification::centredLeft);
    g.setColour(colours::accent);
    g.drawText("Monitor", 400, 323, 56, 18, juce::Justification::centredRight);

    // Forma d'onda della selezione (EditBeg … EditEnd).
    g.setColour(kWaveBg);
    g.fillRect(waveArea);
    g.setColour(colours::viewLabel);
    g.drawRect(waveArea, 1);
    const auto inner = waveArea.reduced(2);
    const float mid = float(inner.getCentreY()), half = float(inner.getHeight()) * 0.45f;
    g.setColour(kWave);
    for (size_t c = 0; c < wave.size(); ++c)
    {
        const float x = float(inner.getX()) + float(c);
        const float y0 = mid - juce::jlimit(-1.0f, 1.0f, wave[c].second) * half;
        const float y1 = mid - juce::jlimit(-1.0f, 1.0f, wave[c].first) * half;
        g.fillRect(x, y0, 1.0f, juce::jmax(1.0f, y1 - y0));
    }
    if (cursor >= 0.0f)
    {
        g.setColour(colours::accent);
        g.fillRect(float(inner.getX()) + cursor * float(inner.getWidth()), float(inner.getY()), 1.5f,
                   float(inner.getHeight()));
    }
    if (selected >= 0)
    {
        const double dur = juce::jmax(0.0, double(ctx.value("EditEnd") - ctx.value("EditBeg"))) / 1000.0;
        g.setColour(juce::Colour(0xff1b1b1b));
        g.setFont(font(10.0f));
        g.drawText("Dur: " + trimNumber(dur, dur < 10.0 ? 3 : 1) + " s", inner.withTrimmedBottom(2).withTrimmedRight(4),
                   juce::Justification::bottomRight);
    }
    else
    {
        g.setColour(juce::Colour(0xff5a5a5a));
        g.setFont(font(11.0f));
        g.drawText(getNumRows() > 0 ? "Select a grain in the table" : "No grains in this voice (see Analyze)", inner,
                   juce::Justification::centred);
    }
}

} // namespace cs::ui
