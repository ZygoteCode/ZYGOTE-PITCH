// Plugin integration: parameters, state, latency, bypass, MIDI, link, A/B and mode defaults.
#include "PluginProcessor/PluginProcessor.h"
#include "Support/TestSignals.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <set>

using namespace zygote;
namespace zz = zygote::pitch;

namespace
{
struct Fixture
{
    juce::ScopedJuceInitialiser_GUI juce;
    ZygotePitchProcessor proc;
    double fs;
    int block;

    explicit Fixture (double sampleRate = 48000.0, int blockSize = 512) : fs (sampleRate), block (blockSize)
    {
        proc.setPlayConfigDetails (2, 2, fs, block);
        proc.prepareToPlay (fs, block);
    }
    void set (const char* pid, float natural)
    {
        auto* p = proc.getValueTreeState().getParameter (pid);
        REQUIRE (p != nullptr);
        p->setValueNotifyingHost (p->convertTo0to1 (natural));
    }
    float get (const char* pid)
    {
        auto* p = proc.getValueTreeState().getParameter (pid);
        return p->convertFrom0to1 (p->getValue());
    }
    /** Processes a mono signal duplicated to both channels; returns channel 0. */
    zp::test::Signal run (const zp::test::Signal& x, juce::MidiBuffer* midiAtStart = nullptr)
    {
        zp::test::Signal y (x.size());
        juce::AudioBuffer<float> b (2, block);
        juce::MidiBuffer empty;
        for (std::size_t off = 0; off < x.size(); off += (std::size_t) block)
        {
            const int n = (int) std::min<std::size_t> ((std::size_t) block, x.size() - off);
            b.setSize (2, n, false, false, true);
            for (int i = 0; i < n; ++i)
                b.setSample (0, i, (float) x[off + (std::size_t) i]), b.setSample (1, i, (float) x[off + (std::size_t) i]);
            proc.processBlock (b, (off == 0 && midiAtStart != nullptr) ? *midiAtStart : empty);
            for (int i = 0; i < n; ++i)
                y[off + (std::size_t) i] = b.getSample (0, i);
        }
        return y;
    }
};
} // namespace

TEST_CASE ("Parameter IDs are unique and the expected set is present", "[plugin][parameters]")
{
    Fixture f;
    std::set<juce::String> ids;
    for (auto* p : f.proc.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
            CHECK (ids.insert (r->getParameterID()).second);
    for (const char* pid : { params::id::pitch, params::id::fine, params::id::formant, params::id::preserve, params::id::link,
                             params::id::mode, params::id::quality, params::id::algorithm, params::id::stereo,
                             params::id::integrity, params::id::transient, params::id::consonants, params::id::breath,
                             params::id::brightness, params::id::tilt, params::id::intensity, params::id::smoothness,
                             params::id::lfoRate, params::id::lfoSync, params::id::lfoDivision, params::id::lfoPitch,
                             params::id::lfoFormant, params::id::midiMode, params::id::bendRange, params::id::mix,
                             params::id::output, params::id::autoLevel, params::id::bypass, params::id::fixedNote,
                             params::id::note, params::id::fixedAmount, params::id::glide, params::id::glideTime,
                             params::id::glideLegato, params::id::voicePrint, params::id::breathPulse })
        CHECK (ids.count (pid) == 1);
    for (std::size_t i = 0; i < 4; ++i)
    {
        CHECK (ids.count (params::id::formantShift[i]) == 1);
        CHECK (ids.count (params::id::formantGain[i]) == 1);
    }
    CHECK (ids.size() == 44);
    // The parameters of 0.5.0 come after the older ones: hosts that count positions keep their automation.
    int position = 0, bypass = -1, first = 1000;
    for (auto* p : f.proc.getParameters())
    {
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            if (r->getParameterID() == params::id::bypass)
                bypass = position;
            for (const char* pid : { params::id::fixedNote, params::id::note, params::id::fixedAmount, params::id::glide,
                                     params::id::glideTime, params::id::glideLegato })
                if (r->getParameterID() == pid)
                    first = std::min (first, position);
        }
        ++position;
    }
    CHECK (bypass == 35);
    CHECK (first == 36);
}

TEST_CASE ("FIXED NOTE and GLIDE are off unless asked for, and notes read as names", "[plugin][parameters][note]")
{
    Fixture f;
    CHECK (f.get (params::id::fixedNote) < 0.5f);
    CHECK (f.get (params::id::glide) < 0.5f);
    auto* note = f.proc.getValueTreeState().getParameter (params::id::note);
    CHECK (note->getText (note->convertTo0to1 (60.0f), 16) == "C4");
    CHECK (note->getText (note->convertTo0to1 (69.0f), 16) == "A4");
    for (const auto& [text, value] : { std::pair<const char*, float> { "A3", 57.0f }, { "c#4", 61.0f }, { "Eb2", 39.0f }, { "48", 48.0f }, { "F", 65.0f } })
    {
        INFO (text);
        CHECK (std::abs (note->convertFrom0to1 (note->getValueForText (text)) - value) < 0.01f);
    }
}

TEST_CASE ("State save and restore reproduce every parameter", "[plugin][state]")
{
    Fixture a;
    juce::Random rng (11);
    // Random legal values (snapped to each parameter's step, so booleans and choices are valid).
    for (auto* p : a.proc.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p); r != nullptr && r->getParameterID() != params::id::bypass)
        {
            const auto& range = r->getNormalisableRange();
            r->setValueNotifyingHost (r->convertTo0to1 (range.snapToLegalValue (range.convertFrom0to1 (rng.nextFloat()))));
        }
    juce::MemoryBlock blob;
    a.proc.getStateInformation (blob);

    ZygotePitchProcessor b;
    b.setStateInformation (blob.getData(), (int) blob.getSize());
    for (auto* p : a.proc.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            auto* other = b.getValueTreeState().getParameter (r->getParameterID());
            REQUIRE (other != nullptr);
            INFO (r->getParameterID());
            const auto& range = r->getNormalisableRange();
            CHECK (std::abs (other->convertFrom0to1 (other->getValue()) - r->convertFrom0to1 (r->getValue()))
                   <= 1.0e-4f * (range.end - range.start));
        }
}

TEST_CASE ("Parameters missing from a session start from their defaults", "[plugin][state]")
{
    Fixture f;
    f.set (params::id::pitch, 7.0f);
    f.set (params::id::tilt, 3.0f);
    juce::MemoryBlock blob;
    f.proc.getStateInformation (blob);
    auto xml = juce::AudioProcessor::getXmlFromBinary (blob.getData(), (int) blob.getSize());
    REQUIRE (xml != nullptr);
    // Simulate a session saved before "tilt" existed.
    for (auto* child = xml->getFirstChildElement(); child != nullptr; child = child->getNextElement())
        if (child->getStringAttribute ("id") == params::id::tilt)
        {
            xml->removeChildElement (child, true);
            break;
        }
    juce::MemoryBlock edited;
    juce::AudioProcessor::copyXmlToBinary (*xml, edited);

    ZygotePitchProcessor other;
    if (auto* p = other.getValueTreeState().getParameter (params::id::tilt))
        p->setValueNotifyingHost (p->convertTo0to1 (-5.0f));
    other.setStateInformation (edited.getData(), (int) edited.getSize());
    auto natural = [&] (const char* pid) {
        auto* p = other.getValueTreeState().getParameter (pid);
        return p->convertFrom0to1 (p->getValue());
    };
    CHECK (std::abs (natural (params::id::pitch) - 7.0f) < 1.0e-3f);
    CHECK (std::abs (natural (params::id::tilt)) < 1.0e-3f);
}

TEST_CASE ("AUTO LEVEL is on in new instances and off in sessions saved before it existed", "[plugin][state][level]")
{
    Fixture f;
    auto natural = [] (ZygotePitchProcessor& p) {
        auto* prm = p.getValueTreeState().getParameter (params::id::autoLevel);
        REQUIRE (prm != nullptr);
        return prm->getValue();
    };
    CHECK (natural (f.proc) == 1.0f);
    juce::MemoryBlock blob;
    f.proc.getStateInformation (blob);
    auto xml = juce::AudioProcessor::getXmlFromBinary (blob.getData(), (int) blob.getSize());
    REQUIRE (xml != nullptr);
    for (auto* child = xml->getFirstChildElement(); child != nullptr; child = child->getNextElement())
        if (child->getStringAttribute ("id") == params::id::autoLevel)
        {
            xml->removeChildElement (child, true);
            break;
        }
    juce::MemoryBlock old;
    juce::AudioProcessor::copyXmlToBinary (*xml, old);
    ZygotePitchProcessor other;
    other.setStateInformation (old.getData(), (int) old.getSize());
    CHECK (natural (other) == 0.0f);
    // Presets leave it alone.
    CHECK (params::isExcludedFromPresets (params::id::autoLevel));
}

TEST_CASE ("Reported latency follows quality, mode and engine", "[plugin][latency]")
{
    Fixture f;
    for (int q = 0; q < zz::kNumQualities; ++q)
        for (int a = 0; a < zz::kNumAlgorithms; ++a)
        {
            f.set (params::id::quality, (float) q);
            f.set (params::id::algorithm, (float) a);
            zz::ZiptaParameters p = zz::modeDefaults (zz::ProcessingMode::Vocal);
            p.quality = (zz::QualityMode) q;
            p.algorithm = (zz::Algorithm) a;
            CHECK (f.proc.computeLatency() == zz::ZiptaProcessor::latencyFor (p, f.fs));
        }
}

TEST_CASE ("Plugin bypass outputs the input delayed by the reported latency", "[plugin][bypass]")
{
    Fixture f;
    f.set (params::id::pitch, 5.0f);
    f.set (params::id::bypass, 1.0f);
    const auto x = zp::test::harmonic (f.fs, 1.5, 220.0, 0.4);
    const auto y = f.run (x);
    const int lat = f.proc.computeLatency();
    for (std::size_t i = (std::size_t) lat + 4800; i < x.size(); ++i)
        REQUIRE (std::abs (y[i] - (float) x[i - (std::size_t) lat]) < 1.0e-6);
}

TEST_CASE ("With FIXED NOTE the MIDI key is the note, and the NOTE parameter without a key", "[plugin][midi][note]")
{
    Fixture f;
    f.set (params::id::midiMode, (float) params::MidiMode::Notes);
    f.set (params::id::fixedNote, 1.0f);
    f.set (params::id::note, 50.0f); // D3
    const auto x = zp::test::vowel (f.fs, 1.6, 196.0, zp::test::kVowelA, 0.4);
    const auto cents = [&] (const zp::test::Signal& y, int note) { return zp::test::centsBetween (zp::test::measureF0 (y, f.fs, 0.6), 440.0 * std::exp2 ((note - 69) / 12.0)); };
    const double rest = cents (f.run (x), 50);
    juce::MidiBuffer down;
    down.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100), 0);
    const double held = cents (f.run (x, &down), 57);
    CHECK (f.proc.getMeters().midiNote.load() == 57);
    juce::MidiBuffer up;
    up.addEvent (juce::MidiMessage::noteOff (1, 57), 0);
    const double released = cents (f.run (x, &up), 50);
    CHECK (f.proc.getMeters().midiNote.load() == -1);
    INFO ("cents from the note: no key " << rest << ", key down " << held << ", released " << released);
    CHECK (std::abs (rest) < 5.0);
    CHECK (std::abs (held) < 5.0);
    CHECK (std::abs (released) < 5.0);
}

TEST_CASE ("MIDI notes transpose relative to middle C and pitch bend follows the bend range", "[plugin][midi]")
{
    Fixture f;
    f.set (params::id::midiMode, (float) params::MidiMode::BendAndNotes);
    f.set (params::id::bendRange, 2.0f);
    f.set (params::id::algorithm, (float) zz::Algorithm::PhaseVocoder);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100), 0);   // +4 st
    midi.addEvent (juce::MidiMessage::pitchWheel (1, 16383), 0);                 // +2 st (8191/8192)
    const auto x = zp::test::harmonic (f.fs, 2.0, 220.0, 0.4);
    const auto y = f.run (x, &midi);
    const double expected = 4.0 + 2.0 * 8191.0 / 8192.0;
    CHECK (std::abs (f.proc.getMeters().midiOffset.load() - expected) < 1.0e-4);
    const double measured = zp::test::measureF0 (y, f.fs, 0.6);
    INFO ("measured " << measured << " Hz, expected " << 220.0 * std::exp2 (expected / 12.0));
    CHECK (std::abs (zp::test::centsBetween (measured, 220.0 * std::exp2 (expected / 12.0))) < 5.0);
}

TEST_CASE ("A/B slots store and recall complete settings", "[plugin][ab]")
{
    Fixture f;
    f.set (params::id::pitch, 3.0f);
    f.set (params::id::formant, 1.0f);
    f.proc.selectAbSlot (1); // B starts as a copy of A
    CHECK (std::abs (f.get (params::id::pitch) - 3.0f) < 1.0e-3f);
    f.set (params::id::pitch, -5.0f);
    f.set (params::id::formant, -2.0f);
    f.proc.selectAbSlot (0);
    CHECK (std::abs (f.get (params::id::pitch) - 3.0f) < 1.0e-3f);
    CHECK (std::abs (f.get (params::id::formant) - 1.0f) < 1.0e-3f);
    f.proc.selectAbSlot (1);
    CHECK (std::abs (f.get (params::id::pitch) + 5.0f) < 1.0e-3f);
    f.proc.copyCurrentToOtherSlot(); // B -> A
    f.proc.selectAbSlot (0);
    CHECK (std::abs (f.get (params::id::pitch) + 5.0f) < 1.0e-3f);
}

TEST_CASE ("Mode recommendations change identity settings and leave the transposition alone", "[plugin][modes]")
{
    Fixture f;
    f.set (params::id::pitch, 4.0f);
    f.set (params::id::formant, -1.0f);
    params::applyModeDefaults (f.proc.getValueTreeState(), zz::ProcessingMode::Polyphonic);
    CHECK (std::abs (f.get (params::id::preserve)) < 1.0e-3f);
    CHECK (std::abs (f.get (params::id::consonants)) < 1.0e-3f);
    CHECK (std::abs (f.get (params::id::pitch) - 4.0f) < 1.0e-3f);
    CHECK (std::abs (f.get (params::id::formant) + 1.0f) < 1.0e-3f);
}

TEST_CASE ("Link moves the formants with the pitch", "[plugin][link]")
{
    // With LINK on and preservation at 100 %, a +5 st shift moves the envelope by +5 st: the same
    // result as preservation off. Compared on the output's harmonic levels.
    auto render = [] (bool linkOn, float preserve) {
        Fixture f;
        f.set (params::id::algorithm, (float) zz::Algorithm::PhaseVocoder);
        f.set (params::id::pitch, 5.0f);
        f.set (params::id::link, linkOn ? 1.0f : 0.0f);
        f.set (params::id::preserve, preserve);
        return f.run (zp::test::vowel (f.fs, 2.0, 150.0, zp::test::kVowelA, 0.4));
    };
    const auto linked = render (true, 1.0f);
    const auto follow = render (false, 0.0f);
    const auto held = render (false, 1.0f);
    double dLinkedFollow = 0.0, dLinkedHeld = 0.0;
    for (std::size_t i = 60000; i < 90000; ++i)
    {
        dLinkedFollow += (linked[i] - follow[i]) * (linked[i] - follow[i]);
        dLinkedHeld += (linked[i] - held[i]) * (linked[i] - held[i]);
    }
    INFO ("difference linked-follow " << dLinkedFollow << ", linked-held " << dLinkedHeld);
    CHECK (dLinkedFollow < 0.1 * dLinkedHeld);
}
