// Range degli assi della vista Play (§3.6): i grani fuori range non si scelgono e il target −1…+1
// copre solo la parte scelta del corpus.

#include "AllocationCounter.h"
#include "PluginProcessor.h"
#include "cs/synth/Knn.h"

#include <catch2/catch_test_macros.hpp>

#include <set>

namespace
{
struct JuceFixture
{
    juce::ScopedJuceInitialiser_GUI init;
};

// 11 grani: Pitch (colonna 0) = 0, 10, …, 90 e un outlier a 1000; Loudness (colonna 2) uguale per tutti.
cs::synth::GrainCorpus outlierCorpus()
{
    cs::synth::GrainCorpus c;
    cs::synth::GrainAudio a;
    a.sampleRate = 44100.0;
    a.channels.assign(1, std::vector<float>(11 * 4410, 0.5f));
    c.audio.push_back(std::move(a));
    c.numDescr = int(cs::descriptorNames().size());
    for (int i = 0; i < 11; ++i)
    {
        cs::synth::GrainUnit u;
        u.beginSample = i * 4410;
        u.endSample = u.beginSample + 4410;
        c.units.push_back(u);
        for (int d = 0; d < c.numDescr; ++d)
            c.descr.push_back(d == 0 ? (i < 10 ? float(i * 10) : 1000.0f) : 0.0f);
    }
    return c;
}

void setReal(cs::ConcatSynthProcessor& p, const char* id, float value)
{
    auto* param = p.getAPVTS().getParameter(id);
    REQUIRE(param != nullptr);
    param->setValueNotifyingHost(param->convertTo0to1(value));
}

std::set<int> playedUnits(cs::ConcatSynthProcessor& p, int blocks)
{
    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer midi;
    std::size_t allocations = 0;
    for (int k = 0; k < blocks; ++k)
    {
        buf.clear();
        cs::test::ScopedAllocationCheck check;
        p.processBlock(buf, midi);
        allocations += check.count();
    }
    CHECK(allocations == 0);
    std::set<int> units;
    const auto& e = p.getGrainEngine();
    for (std::int64_t i = 0; i < e.numEvents(); ++i)
        units.insert(e.event(i).unit);
    return units;
}
} // namespace

TEST_CASE("Knn: i limiti per colonna escludono i grani fuori range", "[synth][knn]")
{
    auto c = outlierCorpus();
    cs::synth::KnnIndex knn;
    knn.build(c);
    std::vector<float> target(size_t(c.numDescr), 0.0f), weights(size_t(c.numDescr), 0.0f);
    std::vector<float> lo(size_t(c.numDescr), -1.0e30f), hi(size_t(c.numDescr), 1.0e30f);
    std::vector<int> out(11);
    weights[0] = 1.0f;
    target[0] = 2000.0f;
    REQUIRE(knn.query(c, target.data(), weights.data(), 0.0f, 1, out.data(), nullptr) == 1);
    CHECK(out[0] == 10); // senza limiti vince l'outlier
    hi[0] = 95.0f;
    REQUIRE(knn.query(c, target.data(), weights.data(), 0.0f, 1, out.data(), nullptr, lo.data(), hi.data()) == 1);
    CHECK(out[0] == 9);
    CHECK(knn.fractionToValue(0, 0.5f) == 500.0f);
}

TEST_CASE_METHOD(JuceFixture, "Processor: con il range di X ristretto l'outlier non suona e X copre il range scelto",
                 "[plugin][synth][realtime]")
{
    cs::ConcatSynthProcessor p;
    p.setRateAndBufferSizeDetails(44100.0, 512);
    p.prepareToPlay(44100.0, 512);
    p.setSynthCorpus(cs::synth::PreparedCorpus::make(outlierCorpus()));
    setReal(p, "TrigMode", 2.0f); // Beat
    setReal(p, "TrigBeatPeriod", 20.0f);
    setReal(p, "NavigationX", 1.0f);

    SECTION("range intero: X = +1 sceglie l'outlier")
    {
        const auto units = playedUnits(p, 20);
        CHECK(units == std::set<int> { 10 });
    }
    SECTION("X Range Max 9 %: l'outlier è escluso, X = +1 arriva a 90")
    {
        setReal(p, "NavigationXRangeMax", 9.0f);
        const auto units = playedUnits(p, 20);
        CHECK(units == std::set<int> { 9 });
    }
    SECTION("X Range 0…9 % e X = 0: il centro del range (45) sceglie 40 o 50")
    {
        setReal(p, "NavigationXRangeMax", 9.0f);
        setReal(p, "NavigationX", 0.0f);
        setReal(p, "NavigationNeighbors", 1.0f);
        const auto units = playedUnits(p, 20);
        REQUIRE(units.size() == 1);
        CHECK((*units.begin() == 4 || *units.begin() == 5));
    }
}
