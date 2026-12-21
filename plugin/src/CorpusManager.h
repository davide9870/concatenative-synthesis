#pragma once

// Gestione del corpus nel plugin: importazione dei file (lettura con JUCE e ricampionamento
// alla frequenza di lavoro), segmentazione e analisi su un thread di lavoro, Abort e
// avanzamento, lettura/scrittura del JSON per voce e salvataggio nello stato dell'host.
// Mai chiamato dal thread audio.

#include "cs/corpus/Corpus.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_data_structures/juce_data_structures.h>

#include <deque>
#include <functional>
#include <memory>

namespace cs
{

// Legge un file audio e lo ricampiona alla frequenza di lavoro. nullptr se non leggibile.
std::shared_ptr<CorpusFile> loadCorpusFile(const juce::File& file, double workingSampleRate,
                                           juce::String* error = nullptr,
                                           const std::atomic<bool>* abort = nullptr);

// File audio di una cartella (non ricorsivo, come AnalyzeLoadFolder), in ordine alfabetico.
juce::Array<juce::File> audioFilesInFolder(const juce::File& folder);

class CorpusManager final : private juce::Thread
{
public:
    CorpusManager();
    ~CorpusManager() override;

    // Frequenza di lavoro (quella dell'host). Se cambia, i file vengono ricaricati e ricampionati.
    void setWorkingSampleRate(double sampleRate);
    double getWorkingSampleRate() const;

    // Comandi (asincroni, in coda sul thread di lavoro).
    void importFiles(int voice, const juce::Array<juce::File>& files, ImportMode mode);
    void importFolder(int voice, const juce::File& folder, ImportMode mode);
    void analyzeVoice(int voice, const analysis::SegmentationSettings& settings,
                      const analysis::AnalysisSettings& analysis = {});
    void analyzeAll(const analysis::SegmentationSettings& settings,
                    const analysis::AnalysisSettings& analysis = {});
    // EditStore: valori di un grano (indice nella voce), vedi Corpus::editUnit.
    void editUnit(int voice, int index, const UnitEdit& edit, bool snapToZero);
    void clearVoice(int voice);
    void clearAll();
    void readVoiceJson(int voice, const juce::File& jsonFile);
    bool writeVoiceJson(int voice, const juce::File& jsonFile) const; // sincrono, sull'ultima istantanea

    // Abort: interrompe l'analisi in corso e svuota la coda.
    void abort();

    bool isBusy() const;
    double getProgress() const; // 0..1 del lavoro in corso
    bool waitUntilIdle(int timeoutMs = -1) const; // per CLI e test

    // Ultima versione completa del corpus (copia leggera: l'audio è condiviso).
    std::shared_ptr<const Corpus> snapshot() const;

    // Messaggi d'errore dell'ultimo lavoro (file illeggibili, JSON non validi...).
    juce::StringArray getLastErrors() const;

    // Chiamata sul thread di lavoro dopo ogni comando che cambia il corpus.
    std::function<void(std::shared_ptr<const Corpus>)> onCorpusChanged;

    // Stato dell'host: un nodo per voce con il JSON della voce.
    void writeState(juce::ValueTree& corpusNode) const;
    void readState(const juce::ValueTree& corpusNode); // ricarica i file in background

private:
    using Job = std::function<bool(Corpus&)>; // true se il corpus è cambiato

    void run() override;
    void enqueue(Job job);
    void publish(const Corpus& c);
    void addError(const juce::String& e);
    bool loadVoiceFromJson(Corpus& c, int voice, const json::Value& j);

    mutable juce::CriticalSection lock;
    std::deque<Job> queue;
    std::shared_ptr<const Corpus> current;
    juce::StringArray errors;
    double workingRate = 44100.0;
    std::atomic<bool> busy { false };
    AnalysisProgress progress;
    juce::WaitableEvent jobAvailable;
    mutable juce::WaitableEvent idleEvent { true };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CorpusManager)
};

} // namespace cs
