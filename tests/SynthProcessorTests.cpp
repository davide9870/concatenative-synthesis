// Milestone 4: il motore dei grani dentro il processor (parametri APVTS → suono, real-time).

#include "AllocationCounter.h"
#include "PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>

namespace
{
struct JuceFixture
{
    juce::ScopedJuceInitialiser_GUI init;
};

std::unique_ptr<cs::synth::PreparedCorpus> dcCorpus(int n)
{
    cs::synth::GrainCorpus c;
    cs::synth::GrainAudio a;
    a.sampleRate = 44100.0;
    a.channels.assign(2, std::vector<float>(size_t(n * 11025), 0.5f));
    c.audio.push_back(std::move(a));
    c.numDescr = int(cs::descriptorNames().size());
    for (int i = 0; i < n; ++i)
    {
        cs::synth::GrainUnit u;
        u.voice = i % cs::kNumVoices;
        u.beginSample = i * 11025;
        u.endSample = u.beginSample + 11025;
        c.units.push_back(u);
        for (int d = 0; d < c.numDescr; ++d)
            c.descr.push_back(float(i * (d + 1)));
    }
    return cs::synth::PreparedCorpus::make(std::move(c));
}

void setReal(cs::ConcatSynthProcessor& p, const char* id, float value)
{
    auto* param = p.getAPVTS().getParameter(id);
    REQUIRE(param != nullptr);
    param->setValueNotifyingHost(param->convertTo0to1(value));
}
} // namespace

TEST_CASE_METHOD(JuceFixture, "Processor: Beat suona i grani del corpus, senza allocazioni", "[plugin][synth][realtime]")
{
    cs::ConcatSynthProcessor p;
    constexpr int block = 512;
    p.setRateAndBufferSizeDetails(44100.0, block);
    p.prepareToPlay(44100.0, block);
    p.setSynthCorpus(dcCorpus(16));

    setReal(p, "TrigMode", 2.0f); // Beat
    setReal(p, "TrigBeatPeriod", 50.0f);
    setReal(p, "NavigationNeighbors", 4.0f);

    juce::AudioBuffer<float> buf(2, block);
    juce::MidiBuffer midi;
    float peak = 0.0f;
    std::size_t allocations = 0;
    {
        cs::test::ScopedAllocationCheck check;
        for (int k = 0; k < 100; ++k)
        {
            buf.clear();
            p.processBlock(buf, midi);
            peak = juce::jmax(peak, buf.getMagnitude(0, 0, block));
        }
        allocations = check.count();
    }
    CHECK(allocations == 0);
    CHECK(peak > 0.1f);
    CHECK(p.getGrainEngine().numEvents() >= 23); // 1.16 s con periodo 50 ms
}

TEST_CASE_METHOD(JuceFixture, "Processor: blocchi più lunghi di quelli preparati", "[plugin][synth]")
{
    cs::ConcatSynthProcessor p;
    p.prepareToPlay(44100.0, 256);
    p.setSynthCorpus(dcCorpus(4));
    setReal(p, "TrigMode", 2.0f);
    juce::AudioBuffer<float> buf(2, 1000);
    juce::MidiBuffer midi;
    buf.clear();
    p.processBlock(buf, midi);
    CHECK(p.getGrainEngine().now() == 1000);
}
