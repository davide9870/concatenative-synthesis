#include "cs/Parameters.h"

#include <algorithm>
#include <cmath>

namespace cs
{

float ParamSpec::toValue(float normalised) const
{
    const float x = std::clamp(normalised, 0.0f, 1.0f);
    if (type == ParamType::Bool || type == ParamType::Choice)
    {
        const float n = type == ParamType::Bool ? 1.0f : float(choices.size() - 1);
        return std::round(x * n);
    }
    float v = min + (max - min) * std::pow(x, exponent);
    if (type == ParamType::Int)
        v = std::round(v);
    else if (step > 0.0f)
        v = min + std::round((v - min) / step) * step;
    return std::clamp(v, min, max);
}

float ParamSpec::toNormalised(float value) const
{
    if (type == ParamType::Bool)
        return value >= 0.5f ? 1.0f : 0.0f;
    if (type == ParamType::Choice)
    {
        const float n = float(choices.size() - 1);
        return n > 0.0f ? std::clamp(std::round(value), 0.0f, n) / n : 0.0f;
    }
    if (max <= min)
        return 0.0f;
    const float lin = std::clamp((value - min) / (max - min), 0.0f, 1.0f);
    return std::pow(lin, 1.0f / exponent);
}

namespace
{

// Esponenti di Live (§3).
constexpr float kExpTime = 3.33333f;   // tempi 5–5000 ms
constexpr float kExpAttRel = 3.0f;     // EnvAttack, EnvRelease
constexpr float kExpFreq = 4.33333f;   // FiltFreq
constexpr float kExpQ = 3.45f;         // FiltQ

ParamSpec flt(std::string id, std::string name, std::string group, float mn, float mx, float df,
              std::string unit, std::string help, float exponent = 1.0f, float step = 0.0f)
{
    ParamSpec p;
    p.id = std::move(id);
    p.name = std::move(name);
    p.group = std::move(group);
    p.type = ParamType::Float;
    p.min = mn;
    p.max = mx;
    p.def = df;
    p.unit = std::move(unit);
    p.help = std::move(help);
    p.exponent = exponent;
    p.step = step;
    return p;
}

ParamSpec intp(std::string id, std::string name, std::string group, int mn, int mx, int df,
               std::string unit, std::string help)
{
    auto p = flt(std::move(id), std::move(name), std::move(group), float(mn), float(mx), float(df),
                 std::move(unit), std::move(help));
    p.type = ParamType::Int;
    p.step = 1.0f;
    return p;
}

ParamSpec boolp(std::string id, std::string name, std::string group, bool df, std::string help)
{
    ParamSpec p;
    p.id = std::move(id);
    p.name = std::move(name);
    p.group = std::move(group);
    p.type = ParamType::Bool;
    p.min = 0.0f;
    p.max = 1.0f;
    p.def = df ? 1.0f : 0.0f;
    p.step = 1.0f;
    p.choices = { "Off", "On" };
    p.help = std::move(help);
    return p;
}

ParamSpec choice(std::string id, std::string name, std::string group, std::vector<std::string> items,
                 int df, std::string help)
{
    ParamSpec p;
    p.id = std::move(id);
    p.name = std::move(name);
    p.group = std::move(group);
    p.type = ParamType::Choice;
    p.min = 0.0f;
    p.max = float(items.size() - 1);
    p.def = float(df);
    p.step = 1.0f;
    p.choices = std::move(items);
    p.help = std::move(help);
    return p;
}

std::vector<std::string> rhythmic(bool withOff)
{
    std::vector<std::string> v;
    if (withOff)
        v.push_back("Off");
    for (const char* s : { "1/128", "1/64", "1/32", "1/16", "1/8", "1/4", "1/2", "1/1" })
        v.push_back(s);
    return v;
}

std::vector<std::string> descriptorMenu(bool withOff)
{
    auto v = descriptorNames();
    if (withOff)
        v.push_back("off");
    return v;
}

int descriptorIndex(std::string_view name)
{
    const auto& d = descriptorNames();
    return int(std::find(d.begin(), d.end(), name) - d.begin());
}

std::vector<ParamSpec> build()
{
    std::vector<ParamSpec> P;
    auto add = [&P](ParamSpec p) { P.push_back(std::move(p)); };

    // ---------------------------------------------------------------- Corpus e voci
    const std::string gC = "Corpus";
    add(choice("CorpusView", "Corpus View", gC, { "Play", "Analyze", "Edit" }, 0,
               "Choose corpus views: Play for XY view, Analyze for adding, segmenting and analyzing sounds, Edit for segment editing."));
    add(choice("CorpusVoiceSelection", "Voice Selection", gC, { "1", "2", "3", "4", "5", "6", "7", "8" }, 0,
               "Choose which voice is selected for Analyze and Edit modes."));

    for (int v = 0; v < kNumVoices; ++v)
    {
        const std::string n = "Voice " + std::to_string(v + 1) + " ";
        const std::string gV = "Voices";
        add(boolp(voiceParamId("VoiceActive", v), n + "Active", gV, true, "Activate or deactivate this corpus voice."));
        add(boolp(voiceParamId("VoiceSolo", v), n + "Solo", gV, false, "Solo this corpus voice."));
        auto g = flt(voiceParamId("VoiceGain", v), n + "Gain", gV, -70.0f, 30.0f, 0.0f, "dB", "Gain of this corpus voice.");
        g.provisional = true;
        add(g);
        auto t = flt(voiceParamId("VoiceTransp", v), n + "Transp", gV, -24.0f, 24.0f, 0.0f, "st", "Transposition of this corpus voice.");
        t.provisional = true;
        add(t);
        auto p = flt(voiceParamId("VoicePan", v), n + "Pan", gV, -1.0f, 1.0f, 0.0f, "", "Pan of this corpus voice (C = centre).");
        p.provisional = true;
        add(p);
    }

    // ---------------------------------------------------------------- Analyze
    const std::string gA = "Analyze";
    add(choice("AnalyzeImportSampleMode", "Import Mode", gA, { "Add", "Replace" }, 0,
               "Add: next files or folders are added to the corpus. Replace: next files or folders replace existing files."));
    add(choice("AnalyzeSelection", "Segmentation Mode", gA, { "None", "Chop", "Gate", "Onset" }, 1,
               "None: import the sound file as a whole. Chop: cut into equal-sized segments every given ms. Gate: cut into segments separated by silence. Onset: cut by onsets."));

    add(flt("ChopSegmentDuration", "Chop Segment Duration", gA, 0.0f, 5000.0f, 250.0f, "ms",
            "Drag up/down to change duration of segments for analysis."));
    add(flt("ChopOffsetThreshold", "Chop Offset", gA, 0.0f, 1000.0f, 0.0f, "ms",
            "Drag up/down to change start time of first segment."));
    add(choice("ChopQuantize", "Chop Quantize", gA, rhythmic(false), 4,
               "Click to choose subdivision to quantize segment duration to the current host tempo."));

    add(flt("GateOnsetThreshold", "Gate Onset Threshold", gA, -70.0f, 30.0f, -20.0f, "dB",
            "Drag up/down to change the level threshold to detect the start of a segment."));
    add(flt("GateOffsetThreshold", "Gate Offset Threshold", gA, -70.0f, 30.0f, -40.0f, "dB",
            "Drag up/down to change the level threshold to detect the end of a segment."));
    add(flt("GateDurationThreshold", "Gate Min Duration", gA, 0.0f, 5000.0f, 0.0f, "ms",
            "Drag up/down to change the minimum segment duration. Only segments longer than this threshold are kept."));
    add(flt("GateMinimumOnsetInterval", "Gate Min Onset Interval", gA, 0.0f, 5000.0f, 50.0f, "ms",
            "Drag up/down to change the minimum time necessary between two segment onsets."));
    add(flt("GateMaximumSegmentDuration", "Gate Max Segment Duration", gA, 0.0f, 10000.0f, 0.0f, "ms",
            "Drag up/down to change the maximum size of a segment. The current segment will be ended at this time, and a new segment started."));

    add(flt("OnsetOnsetThreshold", "Onset Threshold", gA, -70.0f, 30.0f, 5.0f, "dB",
            "Drag up/down to change the level threshold for detecting an onset in dB relative to the median level of the last Filter Size frames."));
    auto mf = intp("OnsetMedianFilterSize", "Onset Median Filter Size", gA, 0, 100, 5, "",
                   "Drag up/down to change the number of frames to calculate the running median level for the Onset Threshold.");
    mf.provisional = true; // massimo non indicato nel device
    add(mf);
    add(flt("OnsetOffsetThreshold", "Onset Offset Threshold", gA, -70.0f, 30.0f, -70.0f, "dB",
            "Drag up/down to change the level threshold for detecting the end of a segment in dB (absolute)."));
    add(flt("OnsetDurationThreshold", "Onset Min Duration", gA, 0.0f, 5000.0f, 0.0f, "ms",
            "Drag up/down to change the minimum segment duration. Only segments longer than this threshold are kept."));
    add(flt("OnsetMinimumOnsetInterval", "Onset Min Onset Interval", gA, 0.0f, 5000.0f, 50.0f, "ms",
            "Drag up/down to change the minimum time necessary between two segment onsets."));
    add(flt("OnsetMaximumSegmentDuration", "Onset Max Segment Duration", gA, 0.0f, 10000.0f, 10000.0f, "ms",
            "Drag up/down to change the maximum size of a segment. The current segment will be ended at this time, and a new segment started."));
    add(boolp("OnsetMarkStartOfBuffer", "Onset Mark Start", gA, true,
              "Activate to force a segment start at the beginning of the sound file."));
    add(choice("OnsetDetectionCalculationMode", "Onset ODF Mode", gA, { "Mean", "Square", "RMS" }, 0,
               "How the onset detection function combines its input columns (hidden in SKataRT)."));
    add(choice("OnsetPreset", "Onset Preset", gA, { "Melodic", "Harmonic", "Rhythmic" }, 0,
               "Preset for the Onset segmentation parameters."));

    // Estensione rispetto a SKataRT (§3.2): impostazioni FFT dell'analisi del corpus.
    // I default sono quelli di SKataRT (@descr.winsize 2048 @descr.hopsize 128): per suonare
    // come l'originale vanno lasciati così. Valgono per le analisi eseguite dopo la modifica.
    auto addAnalysisFft = [&](ParamSpec p) {
        p.automatable = false;
        add(std::move(p));
    };
    // Estensioni di segmentazione (§3.2), attive di default per decisione di Davide (2026-12-21):
    // Standard + Off + pre-roll 0 ripristinano il comportamento di SKataRT.
    addAnalysisFft(choice("OnsetDetectionWindow", "Onset Detection Window", gA, { "Standard", "256", "512", "1024" }, 2,
                          "Extension (not in SKataRT). Standard: onsets are detected on the analysis frames, as in SKataRT. Otherwise a separate short-window loudness is used, so onsets land closer to the real attack."));
    addAnalysisFft(boolp("OnsetRefinement", "Onset Refinement", gA, true,
                         "Extension (not in SKataRT). Refine each onset time inside the analysis window using the time-domain energy envelope."));
    addAnalysisFft(choice("GateDetectionWindow", "Gate Detection Window", gA, { "Standard", "256", "512", "1024" }, 2,
                          "Extension (not in SKataRT). Standard: the gate works on the analysis frames, as in SKataRT. Otherwise a separate short-window loudness is used."));
    addAnalysisFft(boolp("GateRefinement", "Gate Refinement", gA, true,
                         "Extension (not in SKataRT). Refine the gate opening time inside the analysis window using the time-domain energy envelope."));
    addAnalysisFft(choice("UnitDescriptorStat", "Grain Descriptor Statistic", gA, { "Mean", "Robust" }, 1,
                          "Extension (not in SKataRT), default Robust. Mean: plain mean of all analysis frames in the grain, as in SKataRT. Robust: ignores near-silent frames, takes the pitch from periodic frames only (median) and weights spectral means by energy."));
    {
        auto pr = flt("SegmentPreRoll", "Segment Pre-roll", gA, 0.0f, 20.0f, 3.0f, "ms",
                      "Extension (not in SKataRT). Segments start this much before the refined onset/gate time, so the attack is not cut. Only used with refinement on.");
        pr.automatable = false;
        add(std::move(pr));
    }
    addAnalysisFft(choice("AnalyzeWinSize", "Analysis Window Size", gA, { "512", "1024", "2048", "4096", "8192" }, 2,
                          "Analysis window size in samples (SKataRT: 2048). Applies to the next analysis."));
    addAnalysisFft(choice("AnalyzeHopSize", "Analysis Hop Size", gA, { "32", "64", "128", "256", "512", "1024" }, 2,
                          "Analysis hop size in samples (SKataRT: 128). Applies to the next analysis."));
    addAnalysisFft(choice("AnalyzeHopSizeNone", "Analysis Hop Size (None)", gA, { "128", "256", "512", "1024", "2048" }, 3,
                          "Analysis hop size when segmentation is None, i.e. one grain per file (SKataRT: 1024)."));
    addAnalysisFft(choice("AnalyzeFftSize", "Analysis FFT Size", gA, { "Auto", "512", "1024", "2048", "4096", "8192", "16384" }, 0,
                          "FFT size for the spectral descriptors. Auto = the window size; larger values zero-pad the window."));

    // ---------------------------------------------------------------- Edit
    const std::string gE = "Edit";
    add(boolp("EditActive", "Edit Active", gE, true,
              "Selects whether the selected sample is active in the corpus or not. When deactivated, the sample won't be searched by the audio browsing system."));
    add(boolp("EditAutoPlay", "Edit Auto Play", gE, true, "Enables/disables the auto-playing of the sample being selected."));
    add(flt("EditBeg", "Edit Begin", gE, 0.0f, 1.0e6f, 0.0f, "ms", "Sets the start-position of the sample selection."));
    add(flt("EditEnd", "Edit End", gE, 0.0f, 1.0e6f, 0.0f, "ms", "Sets the end-position of the sample selection."));
    add(flt("EditGain", "Edit Gain", gE, -70.0f, 30.0f, 0.0f, "dB", "Sets the gain (in decibels) of the selected sample."));
    add(boolp("EditLoop", "Edit Loop", gE, false, "Enables/disables the playing of the selected sample as a loop."));
    add(flt("EditMonitorGain", "Edit Monitor Gain", gE, -70.0f, 30.0f, 0.0f, "dB",
            "Sets the level (in decibels) of the monitoring of the selected sample."));
    add(boolp("EditPlay", "Edit Play", gE, false, "Plays/stops the selected sample."));
    add(boolp("EditSnapToZero", "Edit Snap To Zero", gE, false, "Forces selection to nearest 0-amplitude positions."));
    add(flt("EditTransp", "Edit Transp", gE, -24.0f, 24.0f, 0.0f, "st", "Sets the transposition (in semi-tones) of the selected sample."));

    // ---------------------------------------------------------------- Navigation / Play
    const std::string gN = "Navigation";
    add(choice("NavigationDescrX", "Descriptor X", gN, descriptorMenu(false), descriptorIndex("Pitch"),
               "Choose which timbral characteristic (audio descriptor) determines the X position of the sound grains."));
    add(choice("NavigationDescrY", "Descriptor Y", gN, descriptorMenu(false), descriptorIndex("Loudness"),
               "Choose which timbral characteristic (audio descriptor) determines the Y position of the sound grains."));
    add(choice("NavigationDescrSize", "Descriptor Size", gN, descriptorMenu(true), descriptorIndex("Periodicity"),
               "Choose which timbral characteristic (audio descriptor) determines the displayed size of the sound grains."));
    add(choice("NavigationDescrColor", "Descriptor Color", gN, descriptorMenu(true), descriptorIndex("Brightness"),
               "Choose which timbral characteristic (audio descriptor) determines the displayed color of the sound grains."));
    add(intp("NavigationNeighbors", "Neighbors", gN, 0, 100, 0, "",
             "Drag up/down to set the number of nearest grains from which one will be randomly chosen. If zero, output all in radius."));
    add(choice("NavigationQuantize", "Navigation Quantize", gN, rhythmic(true), 0,
               "Choose rhythmic value to quantize the trigger rate of grains to."));
    add(flt("NavigationRadius", "Radius", gN, 0.0f, 100.0f, 0.0f, "%",
            "Drag up/down to set the radius for selection of nearest grains from which one will be randomly chosen. If zero, output the number of grains given by the Neighbours parameter."));
    add(flt("NavigationX", "X", gN, -1.0f, 1.0f, 0.0f, "",
            "Drag up/down to change target X position in the corpus play window for selecting closest grains."));
    add(flt("NavigationY", "Y", gN, -1.0f, 1.0f, 0.0f, "",
            "Drag up/down to change target Y position in the corpus play window for selecting closest grains."));

    // ---------------------------------------------------------------- Control Mode e ingresso
    const std::string gCM = "Control";
    add(choice("ControlMode", "Control Mode", gCM, { "XY Control", "Live Audio" }, 0,
               "XY Control: grains are selected and triggered via MIDI or the mouse in the Play view. Live Audio: grains are selected by similarity to incoming audio."));
    add(flt("InputGain", "Input Gain", gCM, -70.0f, 30.0f, 0.0f, "dB", "Input level for Live Audio control mode."));
    add(choice("InputMode", "Input Mode", gCM, { "L", "R", "LR" }, 0, "Select input channel for Live Audio control mode."));

    // ---------------------------------------------------------------- Live Audio
    const std::string gL = "Live Audio";
    add(boolp("LiveAnalysisActive", "Descriptor Analysis", gL, true, "Switch mapping from live input audio to corpus on."));
    add(choice("LiveAudioType", "Audio Type", gL, { "Melodic", "Harmonic", "Rhythmic" }, 1, "Choose preset for descriptor weights."));
    add(flt("LivePitchWeight", "Pitch Weight", gL, 0.0f, 1.0f, 0.5f, "", "Importance of pitch in mapping from live input audio to corpus."));
    add(flt("LivePeriodicityWeight", "Periodicity Weight", gL, 0.0f, 1.0f, 0.5f, "", "Importance of periodicity in mapping from live input audio to corpus."));
    add(flt("LiveLoudnessWeight", "Loudness Weight", gL, 0.0f, 1.0f, 0.5f, "", "Importance of loudness in mapping from live input audio to corpus."));
    add(flt("LiveBrightnessWeight", "Brightness Weight", gL, 0.0f, 1.0f, 0.5f, "", "Importance of brightness in mapping from live input audio to corpus."));
    add(boolp("LiveCalibrate", "Calibrate", gL, false,
              "Record a short duration of representative input audio to adapt the live audio control mapping to its range of sounds."));
    add(choice("LiveDownsampling", "Live Downsampling", gL, { "None", "2x", "4x", "8x" }, 2,
               "Downsampling of the input before YIN pitch and periodicity analysis (hidden in SKataRT)."));
    add(intp("LiveWinSize", "Window", gL, 5, 1000, 40, "ms", "Analysis window size in milliseconds."));
    add(intp("LiveHopSize", "Hop", gL, 5, 1000, 20, "ms", "Analysis window rate in milliseconds."));
    add(flt("LivePeriodicityThresh", "Periodicity Thresh.", gL, 0.0f, 1.0f, 0.68f, "", "Threshold for periodicity between 0 and 1."));

    // ---------------------------------------------------------------- Env Follow
    const std::string gF = "Env Follow";
    add(boolp("EnvelopeFollow", "Env Follow", gF, false,
              "Switch on/off the envelope follower that applies the level from live input audio to the output audio, independent of the control mode."));
    add(flt("EnvFollowSharpness", "Env Follow Sharpness", gF, -1.0f, 1.0f, 0.0f, "",
            "Envelope follower curve sharpness. Lower values compress the gain curve and create less amplitude modulation, higher values make attack/release faster."));
    add(flt("EnvFollowGate", "Env Follow Gate", gF, -99.0f, 0.0f, -99.0f, "dB", "Envelope follower gate level."));
    add(flt("EnvFollowAttack", "Env Follow Attack", gF, 0.5f, 5000.0f, 1.0f, "ms", "Envelope follower attack time.", kExpTime));
    add(flt("EnvFollowRelease", "Env Follow Release", gF, 5.0f, 5000.0f, 50.0f, "ms", "Envelope follower release time.", kExpTime));

    // ---------------------------------------------------------------- Trigger
    const std::string gT = "Trigger";
    add(choice("TrigMode", "Trigger Mode", gT, { "Bow", "Fence", "Beat", "BeatMove", "Loop", "LoopMove" }, 1,
               "Fence plays a grain whenever a different one is selected. Bow triggers the current grain each time XY or audio input is received. Beat triggers grains regularly with a rate given by Period or Sync. BeatMove triggers regularly when the grain changes. Loop loops the current grain. LoopMove loops when the grain changes."));
    add(choice("PeriodMode", "Period Mode", gT, { "Period", "Sync" }, 0,
               "In Beat or BeatMove modes, switch between absolute trigger period in ms or a time value synchronous to the host transport."));
    add(flt("TrigBeatPeriod", "Period", gT, 5.0f, 5000.0f, 125.0f, "ms", "Trigger period for Beat or BeatMove modes.", kExpTime));
    add(flt("TrigBeatPeriodVar", "Period Var", gT, 0.0f, 100.0f, 0.0f, "%",
            "Random variation of trigger period for Beat or BeatMove modes in percentage of period."));
    add(choice("SyncPeriod", "Sync", gT,
               { "128n", "64n", "32nt", "64nd", "32n", "16nt", "32nd", "16n", "8nt", "16nd", "8n",
                 "4nt", "8nd", "4n", "2nt", "4nd", "2n", "1nt", "2nd", "1n", "1nd" },
               7, "Choose rhythmic value for the trigger rate of grains."));
    add(flt("TriggerProbability", "Chance", gT, 0.0f, 100.0f, 100.0f, "%", "Probability that grain is actually triggered 0 - 100%."));
    add(flt("ReverseProbability", "Reverse", gT, 0.0f, 100.0f, 0.0f, "%", "Probability to play grain in reverse 0 - 100%."));

    // ---------------------------------------------------------------- Inviluppo
    const std::string gEn = "Envelope";
    add(choice("EnvDurationMode", "Duration Mode", gEn, { "Abs", "Rel" }, 0,
               "Switch between absolute or relative (in percent of the segmentation) duration of played grain."));
    add(flt("EnvDuration", "Duration", gEn, 5.0f, 5000.0f, 250.0f, "ms",
            "Duration of played grain, either absolute in ms or relative in percent to the segmentation.", kExpTime));
    add(flt("EnvDurationRelative", "Duration Rel", gEn, 1.0f, 200.0f, 100.0f, "%",
            "Duration of played grain, either absolute in ms or relative in percent to the segmentation."));
    add(flt("EnvDurationVar", "Duration Var", gEn, 0.0f, 100.0f, 0.0f, "%", "Random variation of duration of played grain, in percent of duration."));
    add(flt("EnvAttack", "Attack", gEn, 1.0f, 5000.0f, 50.0f, "ms", "Envelope attack time.", kExpAttRel));
    add(flt("EnvRelease", "Release", gEn, 1.0f, 5000.0f, 500.0f, "ms", "Envelope release time.", kExpAttRel));
    add(boolp("EnvLink", "Link", gEn, false, "Link envelope attack and release time."));
    add(flt("EnvAttackCurve", "Attack Curve", gEn, -1.0f, 1.0f, 1.0f, "", "Exponential envelope attack curve (-1 is slow, 0 is linear, 1 is fast)."));
    add(flt("EnvReleaseCurve", "Release Curve", gEn, -1.0f, 1.0f, 1.0f, "", "Exponential envelope release curve (-1 is slow, 0 is linear, 1 is fast)."));
    add(choice("EnvShape", "Shape", gEn, { "sine", "cosine", "trapezoid", "exponential" }, 2,
               "Envelope shape, from smooth to snappy: positive sine (Hann window), cosine (equal loudness for non-correlated signals), trapezoid (linear amplitude), exponential (adjustable curve)."));

    // ---------------------------------------------------------------- Filtro
    const std::string gFi = "Filter";
    add(boolp("FiltActive", "Filter", gFi, false, "Per-grain filter on/off."));
    add(choice("FiltType", "Filter Type", gFi, { "Lowcut", "Lowshelf", "Bell", "Notch", "Highshelf", "Highcut" }, 2,
               "Per-grain filter type: lowcut (highpass), lowshelf, bell (peaking), notch (bandstop), highshelf, highcut (lowpass)."));
    add(flt("FiltFreq", "Filter Freq", gFi, 20.0f, 20000.0f, 1000.0f, "Hz", "Per-grain filter frequency.", kExpFreq));
    add(flt("FiltFreqVar", "Filter Freq Var", gFi, 0.0f, 100.0f, 0.0f, "%", "Per-grain filter frequency random variation in percent of frequency."));
    add(flt("FiltQ", "Filter Q", gFi, 0.1f, 10.0f, 1.0f, "", "Per-grain filter resonance.", kExpQ));
    add(flt("FiltQVar", "Filter Q Var", gFi, 0.0f, 100.0f, 0.0f, "%", "Per-grain filter resonance random variation in percent of resonance."));
    add(flt("FiltGain", "Filter Gain", gFi, -12.0f, 12.0f, 0.0f, "dB", "Per-grain filter gain."));

    // ---------------------------------------------------------------- Transp e Gain
    const std::string gTG = "Transp Gain";
    add(flt("Transp", "Transp", gTG, -24.0f, 24.0f, 0.0f, "st",
            "Grain transposition in semi-tones, quantized in eighth-halftone-steps (use Shift or cursor up/down for fine tuning)."));
    add(flt("TranspVar", "Transp Var", gTG, 0.0f, 100.0f, 0.0f, "%", "Grain transposition random variation in percent of transposition."));
    add(flt("Gain", "Gain", gTG, -70.0f, 30.0f, 0.0f, "dB", "Change the playback gain of grains."));
    add(flt("GainVar", "Gain Var", gTG, 0.0f, 100.0f, 0.0f, "%", "Grain gain random variation in percent of gain."));

    // ---------------------------------------------------------------- Output
    const std::string gO = "Output";
    auto layout = choice("SpeakerLayout", "Speaker Layout", gO,
                         { "Stereo", "4.0", "8.0 Front Centre", "8.0 Front Pair (Pairwise)", "8.0 Front Pair (Circular)", "7.0 + Back Centre" },
                         0, "Speaker layout chosen in Speaker Setup. Determines speaker positions and channel order.");
    layout.automatable = false;
    add(layout);
    add(boolp("OutputDirectEnable", "Direct", gO, false, "When engaged, lets the input sound pass to the output of the device."));
    add(flt("OutputDirect", "Direct Gain", gO, -70.0f, 30.0f, 0.0f, "dB", "Sets the gain of the direct (input) sound when Direct switch is enabled."));
    add(boolp("OutputSmooth", "Smooth", gO, false, "Enables/disables smoothing of variations of Pan, Width & Spread parameters."));
    auto pan = flt("OutputPan", "Pan", gO, -1.0f, 1.0f, 0.0f, "", "Sets the azimuth of each of the 8 corpus voices.");
    pan.provisional = true; // mappatura in gradi da misurare (§7.4)
    add(pan);
    add(flt("OutputPanVar", "Pan Var", gO, 0.0f, 100.0f, 0.0f, "%", "Sets the amount of variation of the Pan parameter."));
    auto width = flt("OutputWidth", "Width", gO, 0.0f, 100.0f, 90.0f, "", "Sets the width of the stereo image of each of the 8 stereo corpus voices.");
    width.provisional = true; // unità da misurare (§7.4)
    add(width);
    add(flt("OutputWidthVar", "Width Var", gO, 0.0f, 100.0f, 0.0f, "%", "Sets the amount of variation of the Width parameter."));
    add(flt("OutputSpread", "Spread", gO, 0.0f, 100.0f, 0.0f, "%", "Sets the amount of pan-spreading of each of the 8 corpus voices."));
    add(flt("OutputSpreadVar", "Spread Var", gO, 0.0f, 100.0f, 0.0f, "%", "Sets the amount of variation of the Spread parameter."));
    add(flt("OutputVarRate", "VarRate", gO, 30.0f, 5000.0f, 125.0f, "ms",
            "Sets the rate (in milliseconds) of the variations of the Pan, Width & Spread parameters.", kExpTime));
    add(flt("OutputVarRateVar", "VarRate Var", gO, 0.0f, 100.0f, 0.0f, "%", "Sets the variation of the VarRate parameter."));

    // Scatter (§2.9, funzione nuova)
    add(flt("OutputDistance", "Distance", gO, 0.0f, 100.0f, 100.0f, "%",
            "Distance of the centre point from the centre of the room (0 = centre, 100% = on the speaker circle)."));
    add(flt("OutputScatter", "Scatter", gO, 0.0f, 100.0f, 0.0f, "%",
            "Radius of the area around the centre point where grains are placed, in percent of the speaker circle radius."));
    add(choice("OutputScatterDistribution", "Scatter Distribution", gO, { "Uniform", "Gauss" }, 0,
               "Distribution of grain positions: uniform fills the circle, Gauss concentrates them towards the centre point."));
    auto seed = intp("ScatterSeed", "Scatter Seed", gO, 0, 65535, 0, "", "Seed of the Scatter random generator.");
    seed.automatable = false;
    add(seed);
    add(boolp("ScatterSeedFixed", "Scatter Seed Fixed", gO, false,
              "When on, the Scatter random generator restarts from Seed, giving repeatable sequences in renders."));

    // Range degli assi della vista Play (§3.6, funzione in più richiesta da Davide): in fondo alla tabella
    // per non spostare l'ordine dei parametri già salvati.
    for (const char* axis : { "X", "Y" })
    {
        const std::string a = axis;
        add(flt("Navigation" + a + "RangeMin", a + " Range Min", gN, 0.0f, 100.0f, 0.0f, "%",
                "Lower end of the " + a + " axis, in percent of the corpus range of the chosen descriptor. "
                "Grains below it are hidden and never selected (manual removal of outliers)."));
        add(flt("Navigation" + a + "RangeMax", a + " Range Max", gN, 0.0f, 100.0f, 100.0f, "%",
                "Upper end of the " + a + " axis, in percent of the corpus range of the chosen descriptor. "
                "Grains above it are hidden and never selected (manual removal of outliers)."));
    }

    return P;
}

} // namespace

const std::vector<std::string>& descriptorNames()
{
    static const std::vector<std::string> names = {
        // SKataRT (ordine dei menu originali)
        "Pitch", "Periodicity", "Loudness", "Brightness", "Duration",
        // SKataRT, calcolati ma nascosti
        "Energy", "AC1", "Spread",
        // CataRT
        "NoteNumber", "SpectralFlatness", "HighFrequencyEnergy", "MidFrequencyEnergy", "HighFrequencyContent",
        // Posizione
        "StartTime", "Voice", "UnitID",
    };
    return names;
}

std::string voiceParamId(std::string_view base, int voiceIndex)
{
    return std::string(base) + std::to_string(voiceIndex);
}

const std::vector<ParamSpec>& allParams()
{
    static const std::vector<ParamSpec> params = build();
    return params;
}

const ParamSpec* findParam(std::string_view id)
{
    for (const auto& p : allParams())
        if (p.id == id)
            return &p;
    return nullptr;
}

const std::vector<ExcludedParam>& excludedParams()
{
    static const std::vector<ExcludedParam> excluded = {
        { "CorpusClear", "UI command" },
        { "CorpusVoicesReset", "UI command" },
        { "CorpusWindow", "removed (section 6): editor is integrated" },
        { "OpenEditor", "removed (section 6): editor is integrated" },
        { "Voice1Dict", "stored in plugin state" }, { "Voice2Dict", "stored in plugin state" },
        { "Voice3Dict", "stored in plugin state" }, { "Voice4Dict", "stored in plugin state" },
        { "Voice5Dict", "stored in plugin state" }, { "Voice6Dict", "stored in plugin state" },
        { "Voice7Dict", "stored in plugin state" }, { "Voice8Dict", "stored in plugin state" },
        { "AnalyzeLoadFolder", "UI command" },
        { "AnalyzeLoadSample", "UI command" },
        { "AnalyzeVoiceClear", "UI command" },
        { "AnalyzeVoiceReadWrite", "UI command" },
        { "ChopAbort", "UI command" }, { "ChopAnalyze", "UI command" }, { "ChopReset", "UI command" },
        { "GateAbort", "UI command" }, { "GateAnalyze", "UI command" }, { "GateReset", "UI command" },
        { "NoneAbort", "UI command" }, { "NoneAnalyze", "UI command" },
        { "OnsetAbort", "UI command" }, { "OnsetAnalyze", "UI command" }, { "OnsetReset", "UI command" },
        { "EditSelectLast", "UI command" }, { "EditStore", "UI command" }, { "EditZoom", "UI command" },
        { "NavigationDescrReset", "UI command" }, { "NavigationReset", "UI command" },
        { "LiveAnalysisCalibration", "stored in plugin state" },
        { "LiveAnalysisIsCalibrated", "stored in plugin state" },
        { "LiveAnalysisCalibrationReset", "UI command" },
        { "LiveAnalysisReset", "UI command" }, { "LiveWeightsReset", "UI command" },
        { "EnvFollowerOutenv", "meter (display only)" },
        { "TrigBeatQuantize", "UI command" },
        { "EnvQuantize", "UI command" }, { "EnvReset", "UI command" },
        { "FiltReset", "UI command" }, { "TranspGainReset", "UI command" },
        { "OutputChannels", "replaced by SpeakerLayout (section 6)" },
        { "OutputMode", "removed (section 6): channel order comes from SpeakerLayout" },
        { "OutputRouting", "removed (section 6): use the Reaper routing matrix" },
        { "OutputReset", "UI command" }, { "OutputVarRateQuantize", "UI command" },
    };
    return excluded;
}

} // namespace cs
