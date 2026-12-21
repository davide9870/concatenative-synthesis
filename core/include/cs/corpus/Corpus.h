#pragma once

// Corpus a 8 voci (§2.1). Ogni voce contiene file audio (già ricampionati alla frequenza di
// lavoro) segmentati in grani; ogni grano porta i descrittori (UnitDescriptors) e i valori
// della vista Edit (attivo, gain, transp).
// Il corpus vive sul thread dei messaggi / di lavoro: il motore audio ne riceve una copia
// in sola lettura (vedi M4).

#include "cs/Parameters.h"
#include "cs/analysis/Descriptors.h"
#include "cs/analysis/Segmentation.h"
#include "cs/analysis/UnitDescriptors.h"
#include "cs/corpus/Json.h"

#include <array>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace cs
{

struct CorpusUnit
{
    int voice = 0;
    int fileIndex = 0;          // indice del file nella voce
    int unitIndex = 0;          // indice del grano nel file
    double startMs = 0.0;
    double endMs = 0.0;
    long long beginSample = 0;  // alla frequenza di lavoro
    long long endSample = 0;
    bool active = true;         // EditActive
    float gainDb = 0.0f;        // EditGain
    float transpSt = 0.0f;      // EditTransp
    analysis::UnitDescriptors descr {};
};

struct CorpusFile
{
    std::string path;           // percorso del file d'origine
    std::string name;           // nome mostrato (file senza cartella)
    double originalSampleRate = 0.0;
    std::vector<std::vector<float>> channels; // alla frequenza di lavoro del corpus

    long long numSamples() const { return channels.empty() ? 0 : (long long)channels[0].size(); }
};

struct CorpusVoice
{
    std::vector<std::shared_ptr<const CorpusFile>> files;
    std::vector<CorpusUnit> units;       // ordinati per file e per tempo
    analysis::SegmentationSettings segmentation; // ultima analisi eseguita
    analysis::AnalysisSettings analysis;         // finestra, hop, FFT, YIN... dell'ultima analisi
    bool analyzed = false;

    std::string name() const;            // dal primo file (come SKataRT)
};

// Valori di un grano modificati nella vista Edit (EditActive, EditBeg, EditEnd, EditGain, EditTransp).
struct UnitEdit
{
    bool active = true;
    double startMs = 0.0;  // nel file
    double endMs = 0.0;
    float gainDb = 0.0f;
    float transpSt = 0.0f;
};

enum class ImportMode
{
    Add = 0,    // AnalyzeImportSampleMode = Add
    Replace     // AnalyzeImportSampleMode = Replace
};

struct AnalysisProgress
{
    std::atomic<double> fraction { 0.0 };
    std::atomic<bool> abort { false };
};

class Corpus
{
public:
    explicit Corpus(double workingSampleRate = 44100.0) : sampleRate(workingSampleRate) {}

    double workingSampleRate() const noexcept { return sampleRate; }

    CorpusVoice& voice(int v) { return voices.at(size_t(v)); }
    const CorpusVoice& voice(int v) const { return voices.at(size_t(v)); }

    // Aggiunge file a una voce (Replace: prima svuota la voce). I file devono essere già alla
    // frequenza di lavoro. I grani della voce vanno ricalcolati con analyzeVoice().
    void importFiles(int v, std::vector<std::shared_ptr<const CorpusFile>> files, ImportMode mode);

    void clearVoice(int v);  // AnalyzeVoiceClear
    void clear();            // CorpusClear

    // Segmenta e analizza tutti i file di una voce. Restituisce false se interrotta (Abort):
    // in quel caso la voce resta com'era.
    bool analyzeVoice(int v, const analysis::SegmentationSettings& seg,
                      const analysis::AnalysisSettings& base = {}, AnalysisProgress* progress = nullptr);

    // Ricalcola i descrittori di grani già segmentati (dopo Read di un JSON senza descrittori
    // o dopo una modifica in Edit). Non cambia i confini.
    // Usa le impostazioni di analisi della voce (CorpusVoice::analysis).
    void reanalyzeUnits(int v);

    // EditStore: applica i valori al grano `index` della voce (ordine di CorpusVoice::units).
    // Inizio e fine sono limitati al file (almeno 1 campione); con snapToZero vengono spostati sul
    // passaggio per lo zero più vicino (entro 5 ms). Se i confini cambiano, i descrittori del grano
    // vengono ricalcolati. Restituisce false se il grano non esiste.
    bool editUnit(int v, int index, const UnitEdit& e, bool snapToZero = false);
    // Passaggio per lo zero più vicino a `sample` (mono del file) entro maxDistance campioni.
    static long long nearestZeroCrossing(const CorpusFile& f, long long sample, long long maxDistance);

    int numUnits() const;
    int numFiles() const;

    // JSON di una voce (AnalyzeVoiceReadWrite). Formato descritto nel prompt, §3.2:
    // compatibile con il dict di SKataRT (Skat.MubuToDict.js) più un blocco "cs" con i dati estesi.
    json::Value voiceToJson(int v) const;
    // Legge i grani e i valori di Edit; i file devono essere stati importati prima, nello
    // stesso ordine (loadAudio li carica dai percorsi). Restituisce false se il JSON non è valido.
    bool voiceFromJson(int v, const json::Value& j, std::string* error = nullptr);

    // Percorsi dei file elencati in un JSON di voce, in ordine.
    static std::vector<std::string> filePathsInJson(const json::Value& j);

private:
    double sampleRate;
    std::array<CorpusVoice, kNumVoices> voices;
};

} // namespace cs
