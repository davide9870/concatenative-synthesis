// Test della Milestone 5 nel processore: Live Audio, preset Audio Type, calibrazione nello stato,
// envelope follower e thread audio senza allocazioni.

#include "AllocationCounter.h"
#include "PluginProcessor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

using Catch::Approx;
using namespace cs::live;

namespace
{
struct JuceFixture
{
    juce::ScopedJuceInitialiser_GUI init;
};

constexpr double kSr = 48000.0;
constexpr int kBlock = 512;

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

// Sinusoide su L (R in silenzio) per numBlocks blocchi.
void feedSine(cs::ConcatSynthProcessor& p, double freq, int numBlocks, double amp = 0.5)
{
    juce::AudioBuffer<float> buf(2, kBlock);
    juce::MidiBuffer midi;
    static double phase = 0.0;
    for (int b = 0; b < numBlocks; ++b)
    {
        buf.clear();
        for (int i = 0; i < kBlock; ++i)
        {
            buf.setSample(0, i, float(amp * std::sin(phase)));
            phase += 2.0 * std::numbers::pi * freq / kSr;
        }
        p.processBlock(buf, midi);
    }
}
} // namespace

TEST_CASE_METHOD(JuceFixture, "Processore: Live Audio produce il target solo in Live Audio", "[plugin][live]")
{
    cs::ConcatSynthProcessor p;
    p.prepareToPlay(kSr, kBlock);

    feedSine(p, 440.0, 40);
    CHECK_FALSE(p.getLiveTarget().active); // XY Control

    setReal(p, "ControlMode", 1.0f); // Live Audio
    feedSine(p, 440.0, 40);
    const auto& t = p.getLiveTarget();
    CHECK(t.active);
    CHECK(t.sequence > 10);
    CHECK(t.values[kSkatFrequency] == Approx(440.0f).margin(2.0f));
    CHECK(p.getLiveDisplay()[kDescrPitch] == Approx(440.0f).margin(2.0f));
    CHECK(p.takeInputPeak() == Approx(0.5f).margin(0.01f));

    // InputMode R: R è in silenzio.
    setReal(p, "InputMode", 1.0f);
    feedSine(p, 440.0, 40);
    CHECK(p.getLiveTarget().values[kSkatLoudness] < -100.0f);

    // Descriptor Analysis off: niente target.
    setReal(p, "LiveAnalysisActive", 0.0f);
    feedSine(p, 440.0, 4);
    CHECK_FALSE(p.getLiveTarget().active);
}

TEST_CASE_METHOD(JuceFixture, "Processore: Audio Type imposta i pesi, i pesi salvati prevalgono", "[plugin][live]")
{
    cs::ConcatSynthProcessor p;
    p.prepareToPlay(kSr, kBlock);
    setReal(p, "LiveAudioType", 0.0f); // Melodic
    p.updateLiveFromMessageThread();
    CHECK(getReal(p, "LivePitchWeight") == Approx(1.0f));
    CHECK(getReal(p, "LivePeriodicityWeight") == Approx(1.0f));
    CHECK(getReal(p, "LiveLoudnessWeight") == Approx(0.0f));
    CHECK(getReal(p, "LiveBrightnessWeight") == Approx(0.0f));

    setReal(p, "LiveAudioType", 2.0f); // Rhythmic
    p.updateLiveFromMessageThread();
    CHECK(getReal(p, "LivePitchWeight") == Approx(0.0f));
    CHECK(getReal(p, "LiveBrightnessWeight") == Approx(1.0f));

    // Peso ritoccato a mano, poi salvataggio e ripristino: il preset non lo sovrascrive.
    setReal(p, "LiveLoudnessWeight", 0.3f);
    juce::MemoryBlock blob;
    p.getStateInformation(blob);
    cs::ConcatSynthProcessor q;
    q.setStateInformation(blob.getData(), int(blob.getSize()));
    q.updateLiveFromMessageThread();
    CHECK(getReal(q, "LiveLoudnessWeight") == Approx(0.3f));

    p.resetLiveWeights();
    CHECK(getReal(p, "LivePitchWeight") == Approx(0.5f));
}

TEST_CASE_METHOD(JuceFixture, "Processore: calibrazione, reset e stato", "[plugin][live]")
{
    juce::MemoryBlock blob;
    LiveCalibration cal;
    {
        cs::ConcatSynthProcessor p;
        p.prepareToPlay(kSr, kBlock);
        setReal(p, "ControlMode", 1.0f);
        setReal(p, "LiveCalibrate", 1.0f);
        feedSine(p, 300.0, 50, 0.2);
        feedSine(p, 900.0, 50, 0.6);
        setReal(p, "LiveCalibrate", 0.0f);
        feedSine(p, 500.0, 2);
        REQUIRE(p.isLiveCalibrated());
        CHECK(p.getLiveTarget().minmaxScaling);
        p.getStateInformation(blob);

        p.resetLiveCalibration();
        feedSine(p, 500.0, 2);
        CHECK_FALSE(p.isLiveCalibrated());
        CHECK_FALSE(p.getLiveTarget().minmaxScaling);
        CHECK(getReal(p, "LiveCalibrate") == 0.0f);
    }
    cs::ConcatSynthProcessor q;
    q.setStateInformation(blob.getData(), int(blob.getSize()));
    CHECK(q.isLiveCalibrated());
}

TEST_CASE_METHOD(JuceFixture, "Processore: reset dell'analisi live e nuova configurazione", "[plugin][live]")
{
    cs::ConcatSynthProcessor p;
    p.prepareToPlay(kSr, kBlock);
    setReal(p, "ControlMode", 1.0f);
    setReal(p, "LiveWinSize", 80.0f);
    setReal(p, "LiveHopSize", 10.0f);
    setReal(p, "LiveDownsampling", 0.0f);
    p.updateLiveFromMessageThread();
    feedSine(p, 250.0, 20);
    CHECK(p.getLiveTarget().values[kSkatFrequency] == Approx(250.0f).margin(2.0f));

    p.resetLiveAnalysis();
    CHECK(getReal(p, "LiveWinSize") == Approx(40.0f));
    CHECK(getReal(p, "LiveHopSize") == Approx(20.0f));
    CHECK(getReal(p, "LiveDownsampling") == Approx(2.0f));
    CHECK(getReal(p, "LivePeriodicityThresh") == Approx(0.68f));
}

TEST_CASE_METHOD(JuceFixture, "Processore: envelope follower sul corpus", "[plugin][live][envfollow]")
{
    cs::ConcatSynthProcessor p;
    p.prepareToPlay(kSr, kBlock);
    feedSine(p, 440.0, 4);
    CHECK(p.getEnvelopeGain()[kBlock - 1] == Approx(1.0f)); // spento
    CHECK(p.getEnvFollowerMeterDb() == Approx(0.0f));

    setReal(p, "EnvelopeFollow", 1.0f);
    feedSine(p, 3000.0, 40, 0.5); // periodo di 16 campioni: la media su 64 è esatta
    // Media di |sin| = 2/π · 0.5
    CHECK(p.getEnvelopeGain()[kBlock - 1] == Approx(0.5f * 2.0f / std::numbers::pi_v<float>).margin(0.01f));

    juce::AudioBuffer<float> corpus(2, kBlock);
    for (int ch = 0; ch < 2; ++ch)
        juce::FloatVectorOperations::fill(corpus.getWritePointer(ch), 1.0f, kBlock);
    p.applyEnvelopeFollower(corpus, 0, kBlock);
    CHECK(corpus.getSample(1, kBlock - 1) == Approx(p.getEnvelopeGain()[kBlock - 1]));
}

TEST_CASE_METHOD(JuceFixture, "Processore: Live Audio ed envelope follower senza allocazioni", "[plugin][live][rt]")
{
    cs::ConcatSynthProcessor p;
    p.prepareToPlay(kSr, kBlock);
    setReal(p, "ControlMode", 1.0f);
    setReal(p, "EnvelopeFollow", 1.0f);
    feedSine(p, 440.0, 2); // primo scambio della configurazione

    juce::AudioBuffer<float> buf(2, kBlock);
    juce::MidiBuffer midi;
    for (int i = 0; i < kBlock; ++i)
        buf.setSample(0, i, std::sin(float(i) * 0.05f));

    cs::test::ScopedAllocationCheck check;
    for (int b = 0; b < 100; ++b)
        p.processBlock(buf, midi);
    CHECK(check.count() == 0);
}
