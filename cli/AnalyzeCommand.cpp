// cs-cli analyze: importa file o cartelle in una voce, segmenta, analizza ed esporta
// i descrittori per frame e per segmento (CSV) e il JSON della voce. Serve alla taratura
// contro SKataRT/CataRT (§7.1) e ai test.

#include "CorpusManager.h"
#include "cs/Parameters.h"
#include "cs/analysis/Descriptors.h"
#include "cs/analysis/UnitDescriptors.h"
#include "cs/corpus/Corpus.h"

#include <juce_core/juce_core.h>

#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>

namespace
{

void analyzeUsage()
{
    std::cerr
        << "Uso: cs-cli analyze --in FILE|CARTELLA [--in ...] [opzioni]\n"
           "  --sr HZ              frequenza di lavoro (default: quella del primo file)\n"
           "  --voice N            voce 1..8 (default 1)\n"
           "  --mode M             None | Chop | Gate | Onset (default: AnalyzeSelection = Chop)\n"
           "  --set Id=valore      parametri di segmentazione dell'Appendice A (es. ChopSegmentDuration=100)\n"
           "  --read VOICE.json    legge segmenti e valori di Edit da un JSON di voce invece di segmentare\n"
           "  --frames OUT.csv     descrittori per frame\n"
           "  --segments OUT.csv   descrittori per segmento (colonne SKataRT, poi tutte)\n"
           "  --json OUT.json      JSON della voce (formato AnalyzeVoiceReadWrite)\n"
           "Impostazioni di analisi (default: quelle di SKataRT, §2.3):\n"
           "  --set AnalyzeWinSize=1024  (anche AnalyzeHopSize, AnalyzeHopSizeNone, AnalyzeFftSize)\n"
           "  --win N              finestra in campioni (default 2048)\n"
           "  --hop N              hop in campioni (default 128)\n"
           "  --hop-none N         hop con la modalità None (default 1024)\n"
           "  --fft N              dimensione della FFT, potenza di 2 >= finestra (default: finestra)\n"
           "  --frame-time start|centre   istante del frame (default start, provvisorio fino alla taratura)\n"
           "  --minfreq HZ         frequenza minima di YIN (0 = limite dato dalla finestra)\n"
           "  --downsampling N     downsampling di YIN (1, 2, 4, 8; default 4)\n"
           "  --yin-threshold X    soglia di periodicità di YIN (default 0.68)\n"
           "  --mfe LOW HIGH       banda di MidFrequencyEnergy in Hz (default 50 1000)\n"
           "  --hfe LOW HIGH       banda di HighFrequencyEnergy in Hz (default 5000 10000)\n"
           "  --flatness LOW HIGH  bin della SpectralFlatness (default 35 200)\n";
}

std::string fmt(double v)
{
    std::ostringstream os;
    os << std::setprecision(9) << v;
    return os.str();
}

} // namespace

int analyzeCommand(const juce::StringArray& args); // dichiarata anche in main.cpp

int analyzeCommand(const juce::StringArray& args)
{
    juce::Array<juce::File> inputs;
    juce::String framesPath, segmentsPath, jsonPath, readPath, mode;
    double sr = 0.0;
    int voice = 0;
    cs::analysis::AnalysisSettings base;
    bool winSet = false, hopSet = false, hopNoneSet = false, fftSet = false;
    std::map<std::string, std::string> sets;

    const auto cwd = juce::File::getCurrentWorkingDirectory();
    for (int i = 0; i < args.size(); ++i)
    {
        const auto& a = args[i];
        auto next = [&]() { return i + 1 < args.size() ? args[++i] : juce::String(); };
        if (a == "--in") inputs.add(cwd.getChildFile(next()));
        else if (a == "--sr") sr = next().getDoubleValue();
        else if (a == "--voice") voice = juce::jlimit(0, cs::kNumVoices - 1, next().getIntValue() - 1);
        else if (a == "--mode") mode = next();
        else if (a == "--set")
        {
            const auto s = next();
            sets[s.upToFirstOccurrenceOf("=", false, false).trim().toStdString()] =
                s.fromFirstOccurrenceOf("=", false, false).trim().toStdString();
        }
        else if (a == "--frames") framesPath = next();
        else if (a == "--segments") segmentsPath = next();
        else if (a == "--json") jsonPath = next();
        else if (a == "--read") readPath = next();
        else if (a == "--downsampling") base.yinDownsampling = juce::jmax(1, next().getIntValue());
        else if (a == "--win") { base.winSize = juce::jmax(16, next().getIntValue()); winSet = true; }
        else if (a == "--hop") { base.hopSize = juce::jmax(1, next().getIntValue()); hopSet = true; }
        else if (a == "--hop-none") { base.hopSizeNone = juce::jmax(1, next().getIntValue()); hopNoneSet = true; }
        else if (a == "--fft") { base.fftSize = juce::jmax(0, next().getIntValue()); fftSet = true; }
        else if (a == "--frame-time") base.frameTimeAtCentre = next().startsWithIgnoreCase("c");
        else if (a == "--minfreq") base.minFreq = next().getDoubleValue();
        else if (a == "--yin-threshold") base.yinThreshold = next().getDoubleValue();
        else if (a == "--mfe") { base.midBandLowHz = next().getDoubleValue(); base.midBandHighHz = next().getDoubleValue(); }
        else if (a == "--hfe") { base.highBandLowHz = next().getDoubleValue(); base.highBandHighHz = next().getDoubleValue(); }
        else if (a == "--flatness") { base.flatnessLowBin = next().getIntValue(); base.flatnessHighBin = next().getIntValue(); }
        else
        {
            std::cerr << "Opzione sconosciuta: " << a << '\n';
            analyzeUsage();
            return 2;
        }
    }
    if (mode.isNotEmpty())
        sets["AnalyzeSelection"] = mode.toStdString();

    // Parametri: default dell'Appendice A, poi --set (nome della voce del menu o valore).
    for (const auto& [id, val] : sets)
    {
        const auto* spec = cs::findParam(id);
        if (spec == nullptr)
        {
            std::cerr << "Parametro sconosciuto: " << id << '\n';
            return 2;
        }
    }
    auto get = [&](std::string_view id) -> float {
        const auto* spec = cs::findParam(id);
        if (spec == nullptr)
            return 0.0f;
        const auto it = sets.find(std::string(id));
        if (it == sets.end())
            return spec->def;
        for (size_t c = 0; c < spec->choices.size(); ++c)
            if (juce::String(spec->choices[c]).equalsIgnoreCase(juce::String(it->second)))
                return float(c);
        return juce::String(it->second).getFloatValue();
    };
    const auto seg = cs::analysis::SegmentationSettings::fromParams(get);
    {
        // Finestra, hop e FFT: dai parametri (--set), poi le opzioni dirette hanno la precedenza.
        auto fromSet = cs::analysis::AnalysisSettings::fromParams(get);
        if (!winSet) base.winSize = fromSet.winSize;
        if (!hopSet) base.hopSize = fromSet.hopSize;
        if (!hopNoneSet) base.hopSizeNone = fromSet.hopSizeNone;
        if (!fftSet) base.fftSize = fromSet.fftSize;
        base.robustStats = fromSet.robustStats;
    }

    // File d'ingresso (le cartelle si espandono come AnalyzeLoadFolder).
    juce::Array<juce::File> files;
    for (const auto& f : inputs)
    {
        if (f.isDirectory())
            files.addArray(cs::audioFilesInFolder(f));
        else
            files.add(f);
    }
    if (readPath.isNotEmpty() && files.isEmpty())
    {
        std::string err;
        const auto j = cs::json::parse(cwd.getChildFile(readPath).loadFileAsString().toStdString(), &err);
        if (!j)
        {
            std::cerr << "JSON non valido: " << err << '\n';
            return 1;
        }
        for (const auto& p : cs::Corpus::filePathsInJson(*j))
            files.add(juce::File(juce::String(p)));
    }
    if (files.isEmpty())
    {
        analyzeUsage();
        return 2;
    }

    if (sr <= 0.0)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r(fm.createReaderFor(files[0]));
        sr = r != nullptr ? r->sampleRate : 44100.0;
    }

    cs::Corpus corpus(sr);
    std::vector<std::shared_ptr<const cs::CorpusFile>> loaded;
    for (const auto& f : files)
    {
        juce::String err;
        auto cf = cs::loadCorpusFile(f, sr, &err);
        if (cf == nullptr)
        {
            std::cerr << err << '\n';
            return 1;
        }
        loaded.push_back(std::move(cf));
    }
    corpus.importFiles(voice, std::move(loaded), cs::ImportMode::Replace);

    corpus.voice(voice).analysis = base;

    if (readPath.isNotEmpty())
    {
        std::string err;
        const auto j = cs::json::parse(cwd.getChildFile(readPath).loadFileAsString().toStdString(), &err);
        if (!j || !corpus.voiceFromJson(voice, *j, &err))
        {
            std::cerr << "Lettura del JSON non riuscita: " << err << '\n';
            return 1;
        }
    }
    else
        corpus.analyzeVoice(voice, seg, base);

    const auto& v = corpus.voice(voice);
    std::cout << "Voce " << voice + 1 << ": " << v.files.size() << " file, " << v.units.size()
              << " grani, " << sr << " Hz\n";

    if (framesPath.isNotEmpty())
    {
        const auto as = v.segmentation.analysisSettings(v.analysis);
        std::ostringstream os;
        os << "file,frame,timeMs";
        for (const auto& n : cs::analysis::frameColumnNames())
            os << ',' << n;
        os << '\n';
        for (int fi = 0; fi < int(v.files.size()); ++fi)
        {
            const auto fm = cs::analysis::analyzeFrames(cs::analysis::mixToMono(v.files[size_t(fi)]->channels), sr, as);
            for (int f = 0; f < fm.numFrames(); ++f)
            {
                os << fi << ',' << f << ',' << fmt(fm.frameTimeMs(f));
                for (int c = 0; c < cs::analysis::kNumFrameCols; ++c)
                    os << ',' << fmt(fm.at(f, c));
                os << '\n';
            }
        }
        cwd.getChildFile(framesPath).replaceWithText(os.str());
    }

    if (segmentsPath.isNotEmpty())
    {
        std::ostringstream os;
        os << "voice,file,filename,unit,startMs,endMs,active,gainDb,transpSt";
        for (const auto& n : cs::analysis::skatartColumnNames())
            os << ',' << n;
        for (const auto& n : cs::descriptorNames())
            os << ",d_" << n;
        os << '\n';
        for (const auto& u : v.units)
        {
            os << voice + 1 << ',' << u.fileIndex << ",\"" << v.files[size_t(u.fileIndex)]->name << "\"," << u.unitIndex
               << ',' << fmt(u.startMs) << ',' << fmt(u.endMs) << ',' << (u.active ? 1 : 0) << ',' << fmt(u.gainDb)
               << ',' << fmt(u.transpSt);
            for (int c : cs::analysis::skatartColumns())
                os << ',' << fmt(u.descr[size_t(c)]);
            for (float d : u.descr)
                os << ',' << fmt(d);
            os << '\n';
        }
        cwd.getChildFile(segmentsPath).replaceWithText(os.str());
    }

    if (jsonPath.isNotEmpty())
        cwd.getChildFile(jsonPath).replaceWithText(juce::String(corpus.voiceToJson(voice).dump()));

    return 0;
}
