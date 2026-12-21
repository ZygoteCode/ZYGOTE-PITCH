// Loads the BUILT "ZYGOTE PITCH.vst3" through JUCE's VST3 hosting code (Steinberg interfaces), as a
// host would: identity, MIDI input, latency, parameters, bypass, processing at several rates, state.
#include <juce_audio_processors/juce_audio_processors.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>

#ifndef ZYGOTE_VST3_PATH
 #error "ZYGOTE_VST3_PATH must point to the built .vst3 bundle"
#endif

namespace
{
std::unique_ptr<juce::AudioPluginInstance> loadPlugin (double fs, int block)
{
    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> types;
    format.findAllTypesForFile (types, ZYGOTE_VST3_PATH);
    REQUIRE (types.size() == 1);
    juce::String error;
    auto instance = format.createInstanceFromDescription (*types[0], fs, block, error);
    INFO ("error: " << error);
    REQUIRE (instance != nullptr);
    return instance;
}

juce::AudioProcessorParameter* findParameter (juce::AudioPluginInstance& p, const juce::String& name)
{
    for (auto* prm : p.getParameters())
        if (prm->getName (64) == name)
            return prm;
    return nullptr;
}
} // namespace

TEST_CASE ("The built VST3 is discovered with the right identity", "[vst3]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> types;
    format.findAllTypesForFile (types, ZYGOTE_VST3_PATH);
    REQUIRE (types.size() == 1);
    CHECK (types[0]->name == "ZYGOTE PITCH");
    CHECK (types[0]->manufacturerName == "ZygoteCode");
    CHECK (types[0]->category.containsIgnoreCase ("Pitch Shift"));
    CHECK (types[0]->version == ZYGOTE_EXPECTED_VERSION);
    CHECK_FALSE (types[0]->isInstrument);
}

TEST_CASE ("The built VST3 processes audio, reports its latency and transposes", "[vst3]")
{
    const double fs = GENERATE (44100.0, 48000.0, 96000.0, 192000.0);
    juce::ScopedJuceInitialiser_GUI juce;
    auto plugin = loadPlugin (fs, 512);
    plugin->enableAllBuses();
    plugin->setPlayConfigDetails (2, 2, fs, 512);
    plugin->prepareToPlay (fs, 512);

    // Defaults: Vocal mode, Balanced quality, engine Auto -> phase vocoder (since 0.4.0; the hybrid before, at the
    // latency of PSOLA): reach 1024 + span 2048 / 2 - 1 at 44.1 and 48 kHz, doubled with each doubling of the rate.
    const int scale = (int) std::lround (std::log2 (fs / 48000.0));
    const int expected = (1024 << std::max (0, scale)) + (1024 << std::max (0, scale)) - 1;
    CHECK (plugin->getLatencySamples() == expected);
    CHECK (plugin->getParameters().size() >= 35);
    CHECK (plugin->getBypassParameter() != nullptr);
    CHECK (plugin->acceptsMidi());

    auto* pitch = findParameter (*plugin, "Pitch");
    REQUIRE (pitch != nullptr);
    pitch->setValueNotifyingHost ((5.0f + 24.0f) / 48.0f); // natural range -24..24 st, linear

    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    const int blocks = (int) (1.5 * fs / 512.0);
    std::vector<float> out;
    double phase = 0.0;
    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < 512; ++i)
        {
            phase += 2.0 * juce::MathConstants<double>::pi * 200.0 / fs;
            float v = 0.0f;
            for (int k = 1; k <= 10; ++k)
                v += (float) (0.3 * std::sin (k * phase) / k);
            buffer.setSample (0, i, v);
            buffer.setSample (1, i, v);
        }
        plugin->processBlock (buffer, midi);
        for (int i = 0; i < 512; ++i)
        {
            REQUIRE (std::isfinite (buffer.getSample (0, i)));
            out.push_back (buffer.getSample (0, i));
        }
    }
    // Zero-crossing rate of the last 0.5 s against the +5 st target (200 Hz * 2^(5/12) = 267 Hz).
    const std::size_t start = out.size() - (std::size_t) (0.5 * fs);
    int crossings = 0;
    for (std::size_t i = start + 1; i < out.size(); ++i)
        crossings += (out[i - 1] < 0.0f && out[i] >= 0.0f) ? 1 : 0;
    const double f = crossings / 0.5;
    INFO ("fs " << fs << ": upward zero crossings give " << f << " Hz");
    CHECK (std::abs (f - 200.0 * std::exp2 (5.0 / 12.0)) < 8.0);
    plugin->releaseResources();
}

TEST_CASE ("Plugin state survives a host save / load cycle", "[vst3]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    auto a = loadPlugin (48000.0, 256);
    auto b = loadPlugin (48000.0, 256);
    auto* formant = findParameter (*a, "Formant");
    REQUIRE (formant != nullptr);
    formant->setValueNotifyingHost (0.25f);
    juce::MemoryBlock state;
    a->getStateInformation (state);
    b->setStateInformation (state.getData(), (int) state.getSize());
    auto* other = findParameter (*b, "Formant");
    REQUIRE (other != nullptr);
    CHECK (std::abs (other->getValue() - 0.25f) < 1.0e-3f);
}
