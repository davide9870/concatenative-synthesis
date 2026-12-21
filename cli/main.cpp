// cs-cli: strumento a riga di comando per il motore di Concatenative Synthesis.
//   cs-cli params [--csv]            elenco dei parametri (ID, intervallo, default, unità)
//   cs-cli layouts                   layout degli altoparlanti
//   cs-cli render --in IN.wav --out OUT.wav [--layout N] [--block N] [--set Id=valore ...]
//                                    render offline attraverso il processore del plugin
//   cs-cli analyze --in FILE|DIR [...]  importazione, segmentazione ed esportazione dei descrittori (M2)

#include "PluginProcessor.h"
#include "cs/Parameters.h"
#include "cs/SpeakerLayouts.h"
#include "cs/Version.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <iostream>

int analyzeCommand(const juce::StringArray& args); // AnalyzeCommand.cpp

namespace
{

const char* typeName(cs::ParamType t)
{
    switch (t)
    {
        case cs::ParamType::Float: return "float";
        case cs::ParamType::Int: return "int";
        case cs::ParamType::Bool: return "bool";
        case cs::ParamType::Choice: return "choice";
    }
    return "?";
}

std::string defaultText(const cs::ParamSpec& p)
{
    if (p.type == cs::ParamType::Choice || p.type == cs::ParamType::Bool)
        return p.choices[size_t(p.def)];
    return juce::String(p.def).toStdString();
}

std::string csvQuote(const std::string& s)
{
    std::string out = "\"";
    for (char c : s)
    {
        if (c == '"')
            out += '"';
        out += c;
    }
    return out + "\"";
}

int listParams(bool csv)
{
    if (csv)
        std::cout << "id,name,group,type,min,max,default,exponent,unit,choices,automatable,provisional\n";

    for (const auto& p : cs::allParams())
    {
        std::string choices;
        for (size_t i = 0; i < p.choices.size(); ++i)
            choices += (i ? "|" : "") + p.choices[i];

        if (csv)
        {
            std::cout << p.id << ',' << csvQuote(p.name) << ',' << csvQuote(p.group) << ',' << typeName(p.type) << ','
                      << p.min << ',' << p.max << ',' << csvQuote(defaultText(p)) << ',' << p.exponent << ','
                      << p.unit << ',' << csvQuote(choices) << ',' << p.automatable << ',' << p.provisional << '\n';
        }
        else
        {
            std::cout << p.id << "  [" << typeName(p.type) << "] ";
            if (p.type == cs::ParamType::Choice || p.type == cs::ParamType::Bool)
                std::cout << choices;
            else
                std::cout << p.min << " .. " << p.max << ' ' << p.unit;
            std::cout << "  default " << defaultText(p);
            if (!juce::exactlyEqual(p.exponent, 1.0f))
                std::cout << "  exp " << p.exponent;
            if (p.provisional)
                std::cout << "  (provvisorio)";
            std::cout << '\n';
        }
    }
    if (!csv)
        std::cout << cs::allParams().size() << " parametri\n";
    return 0;
}

int listLayouts()
{
    for (int i = 0; i < int(cs::SpeakerLayout::NumLayouts); ++i)
    {
        const auto layout = cs::layoutFromIndex(i);
        std::cout << i << ": " << cs::findParam("SpeakerLayout")->choices[size_t(i)] << " (" << cs::numChannelsFor(layout) << " ch)";
        for (const auto& s : cs::speakersFor(layout))
            std::cout << "  " << s.label << "@" << s.azimuthDeg;
        std::cout << '\n';
    }
    return 0;
}

bool setParam(cs::ConcatSynthProcessor& proc, const juce::String& assignment)
{
    const auto id = assignment.upToFirstOccurrenceOf("=", false, false).trim();
    const auto valueText = assignment.fromFirstOccurrenceOf("=", false, false).trim();
    auto* param = proc.getAPVTS().getParameter(id);
    const auto* spec = cs::findParam(id.toStdString());
    if (param == nullptr || spec == nullptr || valueText.isEmpty())
    {
        std::cerr << "Parametro non valido: " << assignment << '\n';
        return false;
    }

    float value = valueText.getFloatValue();
    if (spec->type == cs::ParamType::Choice || spec->type == cs::ParamType::Bool)
    {
        // Accetta sia il nome della voce del menu sia l'indice.
        for (size_t i = 0; i < spec->choices.size(); ++i)
            if (valueText.equalsIgnoreCase(juce::String(spec->choices[i])))
                value = float(i);
    }
    param->setValueNotifyingHost(param->convertTo0to1(value));
    return true;
}

int render(const juce::StringArray& args)
{
    juce::String inPath, outPath;
    int layoutIndex = 0, blockSize = 512;
    juce::StringArray sets;

    for (int i = 0; i < args.size(); ++i)
    {
        const auto& a = args[i];
        auto next = [&]() { return i + 1 < args.size() ? args[++i] : juce::String(); };
        if (a == "--in") inPath = next();
        else if (a == "--out") outPath = next();
        else if (a == "--layout") layoutIndex = next().getIntValue();
        else if (a == "--block") blockSize = juce::jmax(1, next().getIntValue());
        else if (a == "--set") sets.add(next());
    }
    if (inPath.isEmpty() || outPath.isEmpty())
    {
        std::cerr << "Uso: cs-cli render --in IN.wav --out OUT.wav [--layout N] [--block N] [--set Id=valore ...]\n";
        return 2;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(juce::File::getCurrentWorkingDirectory().getChildFile(inPath)));
    if (reader == nullptr)
    {
        std::cerr << "Impossibile leggere " << inPath << '\n';
        return 1;
    }

    cs::ConcatSynthProcessor proc;
    const auto layout = cs::layoutFromIndex(layoutIndex);
    const int numOut = cs::numChannelsFor(layout);
    if (!setParam(proc, "SpeakerLayout=" + juce::String(layoutIndex)))
        return 2;
    for (const auto& s : sets)
        if (!setParam(proc, s))
            return 2;

    juce::AudioProcessor::BusesLayout buses;
    buses.inputBuses.add(juce::AudioChannelSet::stereo());
    buses.outputBuses.add(juce::AudioChannelSet::discreteChannels(numOut));
    if (numOut == 2)
        buses.outputBuses.getReference(0) = juce::AudioChannelSet::stereo();
    if (!proc.setBusesLayout(buses))
    {
        std::cerr << "Layout di bus non supportato\n";
        return 1;
    }

    const double sr = reader->sampleRate;
    const auto totalSamples = reader->lengthInSamples;
    proc.setRateAndBufferSizeDetails(sr, blockSize);
    proc.prepareToPlay(sr, blockSize);

    auto outFile = juce::File::getCurrentWorkingDirectory().getChildFile(outPath);
    outFile.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(outFile);
    const auto options = juce::AudioFormatWriterOptions()
                             .withSampleRate(sr)
                             .withNumChannels(numOut)
                             .withBitsPerSample(32)
                             .withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    auto writer = wav.createWriterFor(stream, options);
    if (writer == nullptr)
    {
        std::cerr << "Impossibile scrivere " << outPath << '\n';
        return 1;
    }

    juce::AudioBuffer<float> buffer(juce::jmax(2, numOut), blockSize);
    juce::MidiBuffer midi;
    for (juce::int64 pos = 0; pos < totalSamples; pos += blockSize)
    {
        const int n = (int) juce::jmin<juce::int64>(blockSize, totalSamples - pos);
        buffer.setSize(buffer.getNumChannels(), n, false, false, true);
        buffer.clear();
        reader->read(&buffer, 0, n, pos, true, reader->numChannels > 1);
        if (reader->numChannels == 1)
            buffer.copyFrom(1, 0, buffer, 0, 0, n);
        proc.processBlock(buffer, midi);
        writer->writeFromAudioSampleBuffer(buffer, 0, n);
    }
    proc.releaseResources();
    std::cout << "Scritto " << outFile.getFullPathName() << " (" << numOut << " canali, " << totalSamples << " campioni)\n";
    return 0;
}

void usage()
{
    std::cout << cs::kPluginName << " CLI\n"
              << "  cs-cli params [--csv]\n"
              << "  cs-cli layouts\n"
              << "  cs-cli render --in IN.wav --out OUT.wav [--layout N] [--block N] [--set Id=valore ...]\n"
              << "  cs-cli analyze --in FILE|CARTELLA [...] [--mode M] [--set Id=valore] [--frames F.csv] [--segments S.csv] [--json V.json]\n";
}

} // namespace

int main(int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInit; // serve al processore (APVTS usa il message manager)

    juce::StringArray args;
    for (int i = 1; i < argc; ++i)
        args.add(juce::String::fromUTF8(argv[i]));

    if (args.isEmpty() || args[0] == "--help" || args[0] == "-h")
    {
        usage();
        return args.isEmpty() ? 2 : 0;
    }

    const auto cmd = args[0];
    args.remove(0);
    if (cmd == "params")
        return listParams(args.contains("--csv"));
    if (cmd == "layouts")
        return listLayouts();
    if (cmd == "render")
        return render(args);
    if (cmd == "analyze")
        return analyzeCommand(args);

    usage();
    return 2;
}
