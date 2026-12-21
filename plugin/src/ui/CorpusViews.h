#pragma once

// Viste Analyze ed Edit del Corpus Editor (Milestone 7, parte 2), collegate al CorpusManager.
// Analyze: import (Sample, Folder, drag & drop, Add/Replace), Clear della voce, file corpus JSON
// (Read/Write), modalità di segmentazione con i suoi parametri, Analyze/Abort e avanzamento.
// Edit: tabella dei grani della voce, valori della selezione (EditBeg/End/Gain/Transp/Active),
// Store, ascolto (Play, Auto, Loop, Monitor) e forma d'onda.

#include "cs/corpus/Corpus.h"
#include "ui/UiCommands.h"
#include "ui/Widgets.h"

#include <array>
#include <memory>
#include <vector>

namespace cs::ui
{

struct EditorHost;

// Riga "etichetta … valore" delle viste Analyze ed Edit.
struct ViewRow
{
    std::unique_ptr<TextLabel> label;
    std::unique_ptr<juce::Component> control;
};

class AnalyzeView final : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    explicit AnalyzeView(EditorHost&);
    ~AnalyzeView() override;

    void tick();
    void paint(juce::Graphics&) override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray&, int, int) override;
    void fileDragExit(const juce::StringArray&) override;
    void filesDropped(const juce::StringArray& files, int, int) override;

    // Comandi (pubblici per i test): import nella voce selezionata seguito dall'analisi della voce,
    // Analyze di tutto il corpus con i parametri correnti.
    void importFiles(const juce::Array<juce::File>& files);
    void analyzeAll();
    juce::String statusText() const { return status; }
    int currentMode() const noexcept { return mode; }

private:
    int voice() const;
    void setMode(int m);
    void chooseFiles(bool folder);
    void readCorpusFile();
    void writeCorpusFile();
    ViewRow numberRow(const juce::String& id, const juce::String& label);
    ViewRow menuRow(const juce::String& id, const juce::String& label);
    ViewRow toggleRow(const juce::String& id, const juce::String& label);
    void onChopQuantize(float index);

    EditorHost& host;
    UiContext& ctx;
    juce::TextButton clear { "Clear" }, sample { "Sample" }, folder { "Folder" }, read { "Read" }, write { "Write" },
        analyze { "Analyze" }, abort { "Abort" };
    std::unique_ptr<ParamMenu> importMode;
    std::unique_ptr<TabGroup> modeTabs;
    std::unique_ptr<RoundButton> reset;
    std::array<std::vector<ViewRow>, 4> left, right; // per modalità: parametri di SKataRT | estensioni
    std::array<ViewRow, 4> header;                    // Quantize (Chop), Preset (Onset)
    std::unique_ptr<juce::ParameterAttachment> quantizeAttachment;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String status, errors;
    double progress = 0.0;
    bool busy = false, dragOver = false, quantizeReady = false;
    int mode = -1, lastVoice = -1;
    int boxBottom = 0;
    const void* lastSnapshot = nullptr;
};

class EditView final : public juce::Component, private juce::TableListBoxModel
{
public:
    explicit EditView(EditorHost&);
    ~EditView() override;

    void tick();
    void paint(juce::Graphics&) override;
    void resized() override {}

    // Select › Last grain: seleziona l'ultimo grano suonato (indice globale del motore).
    void selectLast();
    // Seleziona un grano della voce corrente e carica i suoi valori nei parametri Edit.
    void selectUnit(int index, bool autoPlay = true);
    int selectedUnit() const noexcept { return selected; }
    // Store: applica i parametri Edit al grano selezionato.
    void store();
    juce::TableListBox& table() noexcept { return list; }

private:
    int voice() const;
    void refreshFromSnapshot(bool force);
    void startMonitor();
    void updateWaveform();

    // TableListBoxModel
    int getNumRows() override;
    void paintRowBackground(juce::Graphics&, int row, int w, int h, bool selected) override;
    void paintCell(juce::Graphics&, int row, int column, int w, int h, bool selected) override;
    void selectedRowsChanged(int lastRowSelected) override;

    EditorHost& host;
    UiContext& ctx;
    juce::TableListBox list;
    juce::TextButton storeButton { "Store" };
    std::unique_ptr<ToggleParam> play, loop;
    std::unique_ptr<TitleToggle> autoPlay, snap;
    std::unique_ptr<NumberField> monitorGain;
    std::vector<ViewRow> fields;
    std::unique_ptr<juce::ParameterAttachment> playAttachment, loopAttachment, monitorAttachment, begAttachment,
        endAttachment;

    std::shared_ptr<const Corpus> corpus;
    int shownVoice = -1, selected = -1;
    bool reloadAfterStore = false, ignoreSelection = false;
    juce::Rectangle<int> waveArea;
    std::vector<std::pair<float, float>> wave; // min/max per colonna di pixel
    float cursor = -1.0f;
};

} // namespace cs::ui
