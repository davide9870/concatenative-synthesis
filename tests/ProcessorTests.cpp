#include "AllocationCounter.h"
#include "PluginProcessor.h"
#include "cs/Parameters.h"
#include "cs/Version.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using Catch::Approx;

namespace
{
struct JuceFixture
{
    juce::ScopedJuceInitialiser_GUI init;
};

void setReal(cs::ConcatSynthProcessor& p, const char* id, float value)
{
    auto* param = p.getAPVTS().getParameter(id);
    REQUIRE(param != nullptr);
    param->setValueNotifyingHost(param->convertTo0to1(value));
}

float getReal(cs::ConcatSynthProcessor& p, const char* id)
{
    return p.getAPVTS().getRawParameterValue(id)->load();
}

juce::AudioProcessor::BusesLayout makeLayout(const juce::AudioChannelSet& out)
{
    juce::AudioProcessor::BusesLayout l;
    l.inputBuses.add(juce::AudioChannelSet::stereo());
    l.outputBuses.add(out);
    return l;
}
} // namespace

TEST_CASE_METHOD(JuceFixture, "APVTS: tutti i parametri della tabella, con range, curva e default", "[plugin][params]")
{
    cs::ConcatSynthProcessor proc;
    auto& apvts = proc.getAPVTS();

    CHECK(proc.getParameters().size() == int(cs::allParams().size()));

    for (const auto& spec : cs::allParams())
    {
        INFO(spec.id);
        auto* param = apvts.getParameter(spec.id);
        REQUIRE(param != nullptr);

        auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(param);
        REQUIRE(ranged != nullptr);
        const auto& range = ranged->getNormalisableRange();
        CHECK(range.start == Approx(spec.min));
        CHECK(range.end == Approx(spec.max));

        // Default nel valore reale
        CHECK(apvts.getRawParameterValue(spec.id)->load() == Approx(spec.def).margin(1e-4));
        CHECK(param->isAutomatable() == spec.automatable);

        // Stessa curva di Live per i float continui
        if (spec.type == cs::ParamType::Float)
            for (float x : { 0.1f, 0.25f, 0.5f, 0.9f })
                CHECK(ranged->convertFrom0to1(x) == Approx(spec.toValue(x)).epsilon(1e-4).margin(1e-4));
    }
}

TEST_CASE_METHOD(JuceFixture, "Stato: salvataggio e ripristino", "[plugin][state]")
{
    juce::MemoryBlock blob;
    {
        cs::ConcatSynthProcessor a;
        setReal(a, "EnvAttack", 123.0f);
        setReal(a, "TrigMode", 3.0f);       // BeatMove
        setReal(a, "FiltActive", 1.0f);
        setReal(a, "VoiceGain5", -12.0f);
        setReal(a, "NavigationX", 0.25f);
        setReal(a, "SpeakerLayout", 4.0f);
        a.getCorpusState().getChild(2).setProperty("name", "test.wav", nullptr);
        a.getStateInformation(blob);
    }

    cs::ConcatSynthProcessor b;
    b.setStateInformation(blob.getData(), int(blob.getSize()));

    CHECK(getReal(b, "EnvAttack") == Approx(123.0f).epsilon(1e-3));
    CHECK(getReal(b, "TrigMode") == Approx(3.0f));
    CHECK(getReal(b, "FiltActive") == Approx(1.0f));
    CHECK(getReal(b, "VoiceGain5") == Approx(-12.0f).epsilon(1e-3));
    CHECK(getReal(b, "NavigationX") == Approx(0.25f).epsilon(1e-3));
    CHECK(getReal(b, "SpeakerLayout") == Approx(4.0f));
    CHECK(getReal(b, "EnvRelease") == Approx(500.0f)); // non toccato: resta al default

    auto corpus = b.getCorpusState();
    REQUIRE(corpus.isValid());
    CHECK(corpus.getNumChildren() == cs::kNumVoices);
    CHECK(corpus.getChild(2)["name"].toString() == "test.wav");
    CHECK(int(b.getAPVTS().state[cs::ConcatSynthProcessor::kVersionId]) == cs::kStateVersion);
}

TEST_CASE_METHOD(JuceFixture, "Stato: dati non validi vengono ignorati", "[plugin][state]")
{
    cs::ConcatSynthProcessor p;
    setReal(p, "EnvAttack", 77.0f);
    const char junk[] = "not a plugin state";
    p.setStateInformation(junk, int(sizeof(junk)));
    CHECK(getReal(p, "EnvAttack") == Approx(77.0f).epsilon(1e-3));
    CHECK(p.getCorpusState().isValid());
}

TEST_CASE_METHOD(JuceFixture, "Bus: ingresso stereo, uscita 2/4/8", "[plugin][bus]")
{
    cs::ConcatSynthProcessor p;
    CHECK(p.getTotalNumInputChannels() == 2);
    CHECK(p.getTotalNumOutputChannels() == 8); // 8 canali discreti, il layout ne usa 2, 4 o 8
    CHECK(p.acceptsMidi());

    CHECK(p.checkBusesLayoutSupported(makeLayout(juce::AudioChannelSet::stereo())));
    CHECK(p.checkBusesLayoutSupported(makeLayout(juce::AudioChannelSet::quadraphonic())));
    CHECK(p.checkBusesLayoutSupported(makeLayout(juce::AudioChannelSet::discreteChannels(4))));
    CHECK(p.checkBusesLayoutSupported(makeLayout(juce::AudioChannelSet::discreteChannels(8))));
    CHECK(p.checkBusesLayoutSupported(makeLayout(juce::AudioChannelSet::octagonal())));
    CHECK_FALSE(p.checkBusesLayoutSupported(makeLayout(juce::AudioChannelSet::mono())));
    CHECK_FALSE(p.checkBusesLayoutSupported(makeLayout(juce::AudioChannelSet::discreteChannels(6))));
}

TEST_CASE_METHOD(JuceFixture, "Audio: Direct spento = silenzio, acceso = passaggio con guadagno", "[plugin][audio]")
{
    cs::ConcatSynthProcessor p;
    REQUIRE(p.setBusesLayout(makeLayout(juce::AudioChannelSet::discreteChannels(8))));
    constexpr int block = 256;
    p.setRateAndBufferSizeDetails(48000.0, block);
    p.prepareToPlay(48000.0, block);

    juce::AudioBuffer<float> buf(8, block);
    juce::MidiBuffer midi;
    auto fill = [&] {
        buf.clear();
        for (int i = 0; i < block; ++i)
        {
            buf.setSample(0, i, 0.5f);
            buf.setSample(1, i, -0.25f);
        }
        for (int ch = 2; ch < 8; ++ch)
            buf.setSample(ch, 0, 1.0f); // spazzatura da cancellare
    };

    fill();
    p.processBlock(buf, midi);
    for (int ch = 0; ch < 8; ++ch)
        CHECK(buf.getMagnitude(ch, 0, block) == 0.0f);

    setReal(p, "OutputDirectEnable", 1.0f);
    setReal(p, "OutputDirect", -6.0206f);
    for (int k = 0; k < 12; ++k) // supera la rampa di 50 ms (line~ di Direct)
    {
        fill();
        p.processBlock(buf, midi);
    }
    CHECK(buf.getSample(0, block - 1) == Approx(0.25f).epsilon(1e-3));
    CHECK(buf.getSample(1, block - 1) == Approx(-0.125f).epsilon(1e-3));
    for (int ch = 2; ch < 8; ++ch)
        CHECK(buf.getMagnitude(ch, 0, block) == 0.0f);
}

TEST_CASE_METHOD(JuceFixture, "Real-time: processBlock non alloca", "[plugin][realtime]")
{
    cs::ConcatSynthProcessor p;
    REQUIRE(p.setBusesLayout(makeLayout(juce::AudioChannelSet::discreteChannels(8))));
    constexpr int block = 512;
    p.setRateAndBufferSizeDetails(44100.0, block);
    p.prepareToPlay(44100.0, block);

    juce::AudioBuffer<float> buf(8, block);
    juce::MidiBuffer midi;
    midi.ensureSize(256);
    setReal(p, "OutputDirectEnable", 1.0f);

    std::size_t allocations = 0;
    {
        cs::test::ScopedAllocationCheck check;
        for (int k = 0; k < 100; ++k)
            p.processBlock(buf, midi);
        allocations = check.count();
    }
    CHECK(allocations == 0);
}

TEST_CASE("Il contatore di allocazioni funziona", "[realtime]")
{
    // Chiamata diretta a operator new: a differenza di un'espressione new, il compilatore
    // non può eliminarla (clang elimina le coppie new/delete inutilizzate, es. make_unique).
    std::size_t counted = 0;
    {
        cs::test::ScopedAllocationCheck check;
        void* p = ::operator new(64);
        counted = check.count();
        ::operator delete(p);
    }
    CHECK(counted == 1);
}
