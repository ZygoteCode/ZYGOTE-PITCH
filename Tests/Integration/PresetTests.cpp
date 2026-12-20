// Factory preset library and preset manager (docs/MEASUREMENT_PROTOCOL.md).
#include "PluginProcessor/PluginProcessor.h"
#include "Presets/PresetManager.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <set>

using namespace zygote;

namespace
{
/** RAII temporary folder for user presets, so tests never touch the real Documents folder. */
struct TempPresetRoot
{
    juce::File dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                         .getChildFile ("zpitch_preset_tests_" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
    TempPresetRoot()
    {
        dir.createDirectory();
        presets::PresetManager::setRootDirectoryOverride (dir);
    }
    ~TempPresetRoot()
    {
        presets::PresetManager::setRootDirectoryOverride ({});
        dir.deleteRecursively();
    }
};
} // namespace

TEST_CASE ("The factory library has 250+ documented presets with unique names", "[presets]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    TempPresetRoot root;
    ZygotePitchProcessor proc;
    auto& pm = proc.getPresetManager();
    std::set<juce::String> names;
    int factory = 0;
    for (const auto& p : pm.getPresets())
    {
        if (! p.factory)
            continue;
        ++factory;
        INFO (p.name);
        CHECK (names.insert (p.name).second);
        CHECK (p.category.isNotEmpty());
        CHECK (p.description.length() > 30);
        CHECK (p.intendedSource.isNotEmpty());
        CHECK (p.intendedResult.isNotEmpty());
        CHECK (p.limitations.isNotEmpty());
    }
    CHECK (factory >= 250);
}

TEST_CASE ("Every factory preset loads within range, never changes quality or bypass, and renders finite audio", "[presets]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    TempPresetRoot root;
    ZygotePitchProcessor proc;
    const double fs = 48000.0;
    const int block = 512;
    proc.setPlayConfigDetails (2, 2, fs, block);
    proc.prepareToPlay (fs, block);
    auto& vts = proc.getValueTreeState();
    auto* quality = vts.getParameter (params::id::quality);
    quality->setValueNotifyingHost (quality->convertTo0to1 (3.0f));
    const float qualityBefore = quality->getValue();

    auto& pm = proc.getPresetManager();
    juce::AudioBuffer<float> b (2, block);
    juce::MidiBuffer midi;
    for (int i = 0; i < (int) pm.getPresets().size(); ++i)
    {
        if (! pm.getPresets()[(size_t) i].factory)
            continue;
        INFO (pm.getPresets()[(size_t) i].name);
        REQUIRE (pm.load (i));
        CHECK (quality->getValue() == qualityBefore);
        CHECK (vts.getParameter (params::id::bypass)->getValue() < 0.5f);
        double phase = 0.0;
        bool finite = true;
        for (int k = 0; k < 24; ++k) // 0.26 s of a harmonic signal
        {
            for (int n = 0; n < block; ++n)
            {
                phase += 2.0 * juce::MathConstants<double>::pi * 180.0 / fs;
                float v = 0.0f;
                for (int h = 1; h < 12; ++h)
                    v += (float) (0.3 * std::sin (h * phase) / h);
                b.setSample (0, n, v);
                b.setSample (1, n, v);
            }
            proc.processBlock (b, midi);
            for (int c = 0; c < 2; ++c)
                for (int n = 0; n < block; ++n)
                    finite = finite && std::isfinite (b.getSample (c, n)) && std::abs (b.getSample (c, n)) < 16.0f;
        }
        CHECK (finite);
    }
}

TEST_CASE ("User presets save, reload and delete", "[presets]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    TempPresetRoot root;
    ZygotePitchProcessor proc;
    auto& vts = proc.getValueTreeState();
    auto* pitch = vts.getParameter (params::id::pitch);
    pitch->setValueNotifyingHost (pitch->convertTo0to1 (-3.5f));
    auto& pm = proc.getPresetManager();
    REQUIRE (pm.saveUser ("Test Lower", "User", "Test preset").wasOk());
    pm.refresh();
    int index = -1;
    for (int i = 0; i < (int) pm.getPresets().size(); ++i)
        if (! pm.getPresets()[(size_t) i].factory && pm.getPresets()[(size_t) i].name == "Test Lower")
            index = i;
    REQUIRE (index >= 0);
    pitch->setValueNotifyingHost (pitch->convertTo0to1 (6.0f));
    REQUIRE (pm.load (index));
    CHECK (std::abs (pitch->convertFrom0to1 (pitch->getValue()) + 3.5f) < 1.0e-3f);
    REQUIRE (pm.deleteUser (index).wasOk());
}
