// The VOICE page behind its buttons: recording a voice, TASTE, voices in sessions and files.
#include "Assistant/VoiceProfile.h"
#include "PluginProcessor/PluginProcessor.h"
#include "Support/TestSignals.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <memory>

using namespace zygote;
using assist::VoiceAssistant;
using Stage = VoiceAssistant::Stage;

namespace
{
struct Plugin
{
    juce::ScopedJuceInitialiser_GUI juce;
    ZygotePitchProcessor proc;
    juce::AudioBuffer<float> buffer { 2, 480 };
    juce::MidiBuffer midi;

    Plugin()
    {
        proc.setPlayConfigDetails (2, 2, 48000.0, 480);
        proc.prepareToPlay (48000.0, 480);
    }
    void set (const char* pid, float natural)
    {
        auto* p = proc.getValueTreeState().getParameter (pid);
        p->setValueNotifyingHost (p->convertTo0to1 (natural));
    }
    float get (const char* pid)
    {
        auto* p = proc.getValueTreeState().getParameter (pid);
        return p->convertFrom0to1 (p->getValue());
    }
    /** One block of a signal (silence beyond its end) through the plug-in; the output's peak. */
    float feed (const zp::test::Signal& x, std::size_t& at)
    {
        for (int i = 0; i < 480; ++i, ++at)
            for (int c = 0; c < 2; ++c)
                buffer.setSample (c, i, at < x.size() ? (float) x[at] : 0.0f);
        proc.processBlock (buffer, midi);
        return buffer.getMagnitude (0, 480);
    }
    /** Silence, and the interface's timer, until the assistant gets there. */
    bool waitFor (Stage s)
    {
        auto& a = proc.getAssistant();
        std::size_t at = 0;
        for (int i = 0; i < 4000 && a.stage() != s && a.stage() != Stage::Failed; ++i)
        {
            feed ({}, at);
            a.update();
            juce::Thread::sleep (2);
        }
        return a.stage() == s;
    }
};

zp::test::Signal vowels (double secondsEach)
{
    using namespace zp::test;
    const std::array<std::array<Formant, 4>, 5> sung { { kVowelA, { Formant { 480, 70 }, { 1850, 110 }, { 2550, 160 }, { 3500, 250 } }, kVowelI,
                                                         { Formant { 480, 70 }, { 820, 90 }, { 2550, 160 }, { 3300, 250 } }, { Formant { 310, 60 }, { 870, 90 }, { 2250, 150 }, { 3300, 250 } } } };
    Signal all;
    for (const auto& v : sung)
    {
        const auto x = pulseVoice (48000.0, secondsEach, [secondsEach] (double t) { return 180.0 * std::exp2 (0.5 - 0.5 * std::cos (kTwoPi * t / secondsEach)); }, [] (double) { return 1.0; }, v, 0.004, 0.3);
        all.insert (all.end(), x.begin(), x.end());
        all.insert (all.end(), 9600, 0.0); // a breath
    }
    return all;
}
} // namespace

TEST_CASE ("VOICE PRINT and BREATH PULSE come last, are off, and belong to no preset", "[plugin][voice]")
{
    Plugin p;
    const auto& all = p.proc.getParameters();
    REQUIRE (all.size() == 44);
    CHECK (dynamic_cast<juce::RangedAudioParameter*> (all[42])->getParameterID() == params::id::voicePrint);
    CHECK (dynamic_cast<juce::RangedAudioParameter*> (all[43])->getParameterID() == params::id::breathPulse);
    CHECK (p.get (params::id::voicePrint) == 0.0f);
    CHECK (p.get (params::id::breathPulse) == 0.0f);
    CHECK (params::isExcludedFromPresets (params::id::voicePrint));
    CHECK (params::isExcludedFromPresets (params::id::breathPulse));
    p.set (params::id::voicePrint, 0.7f);
    p.set (params::id::breathPulse, 0.4f);
    REQUIRE (p.proc.getPresetManager().load (3));
    CHECK (std::abs (p.get (params::id::voicePrint) - 0.7f) < 1.0e-3f);
    CHECK (std::abs (p.get (params::id::breathPulse) - 0.4f) < 1.0e-3f);
}

TEST_CASE ("Ten seconds of A E I O U make a voice print, which the session keeps", "[plugin][voice][assistant]")
{
    Plugin p;
    p.set (params::id::pitch, -7.0f);
    auto& a = p.proc.getAssistant();
    const auto x = vowels (2.4);
    a.recordVoice();
    CHECK (a.stage() == Stage::RecordVoice);
    std::size_t at = 0;
    std::vector<float> heard;
    int most = 0;
    while (a.stage() == Stage::RecordVoice && at < x.size())
    {
        p.feed (x, at);
        for (int i = 0; i < 480; ++i)
            heard.push_back (p.buffer.getSample (0, i));
        a.update();
        CHECK (a.vowel() >= most);
        most = a.vowel();
    }
    INFO ("vowels taken: " << most << ", " << (double) at / 48000.0 << " s");
    // The singer hears the voice untouched meanwhile (after the 20 ms of the bypass fade), delayed by the latency.
    const std::size_t latency = (std::size_t) p.proc.getLatencySamples();
    for (std::size_t i = 20000; i < 60000; ++i)
        REQUIRE (std::abs (heard[i] - (float) x[i - latency]) < 1.0e-6f);
    int covered = 0;
    for (bool c : a.covered())
        covered += c ? 1 : 0;
    CHECK (covered > 70); // an octave of slide leaves few of the 96 nodes unheard
    REQUIRE (p.waitFor (Stage::VoiceLearned));
    const auto voice = p.proc.getVoice();
    REQUIRE (voice.print.learned);
    CHECK (voice.print.seconds > 8.0f);
    CHECK (voice.print.lowHz < 200.0f);
    CHECK (voice.print.highHz > 330.0f);
    CHECK (p.get (params::id::voicePrint) == 1.0f);
    a.cancel();
    CHECK (a.stage() == Stage::Idle);

    juce::MemoryBlock blob;
    p.proc.getStateInformation (blob);
    const auto other = std::make_unique<ZygotePitchProcessor>(); // as hosts make them: three do not fit on the stack
    other->setStateInformation (blob.getData(), (int) blob.getSize());
    const auto same = other->getVoice();
    REQUIRE (same.print.learned);
    for (std::size_t i = 0; i < same.print.shift.size(); ++i)
        REQUIRE (std::abs (same.print.shift[i] - voice.print.shift[i]) < 0.0051f);
    // A session without a voice does not keep the one that was there.
    const auto plain = std::make_unique<ZygotePitchProcessor>();
    juce::MemoryBlock none;
    plain->getStateInformation (none);
    other->setStateInformation (none.getData(), (int) none.getSize());
    CHECK_FALSE (other->getVoice().print.learned);
    CHECK (other->getValueTreeState().getRawParameterValue (params::id::voicePrint)->load() == 0.0f);
}

TEST_CASE ("Voices are saved as files; foreign and damaged ones are refused", "[plugin][voice]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    const auto root = juce::File::createTempFile ("voices");
    root.createDirectory();
    presets::PresetManager::setRootDirectoryOverride (root);
    assist::VoiceProfile v;
    v.name = "Anna / alto";
    v.print.learned = true;
    v.print.seconds = 10.5f;
    v.print.lowHz = 196.0f;
    v.print.highHz = 392.0f;
    for (std::size_t i = 0; i < v.print.shift.size(); ++i)
        v.print.shift[i] = 0.01f * (float) ((int) i % 900 - 450);
    REQUIRE (assist::saveVoice (v).wasOk());
    const auto files = assist::savedVoices();
    REQUIRE (files.size() == 1);
    assist::VoiceProfile w;
    const auto text = files[0].loadFileAsString();
    REQUIRE (assist::VoiceProfile::fromJson (text, w).wasOk());
    CHECK (w.name == v.name);
    CHECK (std::abs (w.print.seconds - 10.5f) < 1.0e-3f);
    for (std::size_t i = 0; i < v.print.shift.size(); ++i)
        REQUIRE (std::abs (w.print.shift[i] - v.print.shift[i]) < 0.0051f);
    CHECK (assist::VoiceProfile::fromJson ("{}", w).failed());
    CHECK (assist::VoiceProfile::fromJson (text.replace ("\"model\": 1", "\"model\": 2"), w).failed());
    CHECK (assist::VoiceProfile::fromJson (text.replace ("\"shift\": \"", "\"shift\": \"AAAA"), w).failed());
    CHECK (w.name == v.name); // a refused file changes nothing
    v.name = "   ";
    CHECK (assist::saveVoice (v).failed());
    presets::PresetManager::setRootDirectoryOverride ({});
    root.deleteRecursively();
}

TEST_CASE ("TASTE compares versions of the user's phrase, turns the knobs and turns them back", "[plugin][taste][assistant]")
{
    Plugin p;
    p.set (params::id::pitch, -7.0f);
    auto& a = p.proc.getAssistant();
    const auto x = zp::test::pulseVoice (48000.0, 7.2, [] (double t) { return 220.0 * (1.0 + 0.02 * std::sin (33.0 * t)); }, [] (double) { return 1.0; }, zp::test::kVowelA, 0.004, 0.3);
    a.startTaste();
    REQUIRE (a.stage() == Stage::CapturePhrase);
    std::size_t at = 0, silence = 0;
    for (int i = 0; i < 30; ++i)
        p.feed ({}, silence); // a pause before the phrase is not part of it
    CHECK (a.phraseProgress() == 0.0f);
    while (a.stage() == Stage::CapturePhrase && at < x.size())
    {
        p.feed (x, at);
        a.update();
    }
    // A listener who likes the formants two semitones lower, and nothing else changed.
    const pitch::TasteOffset likes { -2.0, 0.0, 0.0 };
    for (int q = 1; q <= pitch::TasteTest::kQuestions; ++q)
    {
        REQUIRE (p.waitFor (Stage::Ask));
        CHECK (a.question() == q);
        CHECK (a.mayFinish() == (q > pitch::TasteTest::kEnough));
        if (q == 1)
        {
            // What is heard now is the pair, not the (silent) input; A and B are different and equally loud.
            float peak = 0.0f;
            double energy[2] {};
            for (int side = 0; side < 2; ++side)
            {
                a.listenTo (side);
                for (int i = 0; i < 620; ++i)
                {
                    peak = std::max (peak, p.feed ({}, silence));
                    if (i >= 20)
                        energy[side] += p.buffer.getRMSLevel (0, 0, 480) * p.buffer.getRMSLevel (0, 0, 480);
                }
            }
            CHECK (peak > 0.05f);
            CHECK (peak <= 1.0f);
            CHECK (std::abs (10.0 * std::log10 (energy[0] / energy[1])) < 6.0);
            // A bounce gets the plug-in, not the test.
            p.proc.setNonRealtime (true);
            float bounced = 0.0f;
            for (int i = 0; i < 60; ++i)
                bounced = p.feed ({}, silence);
            CHECK (bounced < 1.0e-4f);
            p.proc.setNonRealtime (false);
            a.answer (pitch::TasteTest::Answer::Same);
            REQUIRE (p.waitFor (Stage::Ask));
            REQUIRE (a.mayGoBack());
            a.back();
            REQUIRE (p.waitFor (Stage::Ask));
            CHECK (a.question() == 1);
        }
        const auto odds = pitch::TasteTest::likely (a.pairForTests().first, a.pairForTests().second, likes, 2.0);
        a.answer ((pitch::TasteTest::Answer) (std::max_element (odds.begin(), odds.end()) - odds.begin()));
    }
    REQUIRE (p.waitFor (Stage::Decide));
    const auto k = a.after();
    INFO ("kept: preserve " << k.preserve << ", formant " << k.formant << ", tilt " << k.tilt << ", intensity " << k.intensity);
    CHECK (p.get (params::id::preserve) == 1.0f); // nothing has changed yet
    CHECK (std::abs (k.formant + (1.0 - k.preserve) * -7.0 + 2.0) < 1.3);
    a.keep();
    CHECK (a.stage() == Stage::Idle);
    CHECK (std::abs (p.get (params::id::preserve) - (float) k.preserve) < 2.0e-3f);
    CHECK (std::abs (p.get (params::id::tilt) - (float) k.tilt) < 2.0e-2f);
    // Back to the plug-in's own output, which is silent now.
    float last = 1.0f;
    for (int i = 0; i < 40; ++i)
        last = p.feed ({}, silence);
    CHECK (last < 1.0e-4f);
    REQUIRE (a.mayUndo());
    a.undo();
    CHECK (p.get (params::id::preserve) == 1.0f);
    CHECK (std::abs (p.get (params::id::tilt)) < 1.0e-3f);
    CHECK_FALSE (a.mayUndo());
}

TEST_CASE ("TASTE says why it cannot start, and a cancelled assistant leaves nothing behind", "[plugin][taste][assistant]")
{
    Plugin p;
    p.set (params::id::pitch, 5.0f);
    auto& a = p.proc.getAssistant();
    p.set (params::id::algorithm, (float) pitch::Algorithm::Granular);
    a.startTaste();
    CHECK (a.stage() == Stage::Failed);
    CHECK (a.message().contains ("Granular"));
    p.set (params::id::algorithm, (float) pitch::Algorithm::Auto);
    // A phrase that is all but silent.
    zp::test::Signal faint = zp::test::noise (48000.0, 7.0, 0.0012, 4);
    faint[100] = 0.01;
    a.startTaste();
    std::size_t at = 0;
    while (a.stage() == Stage::CapturePhrase && at < faint.size())
    {
        p.feed (faint, at);
        a.update();
    }
    CHECK (a.stage() == Stage::Failed);
    CHECK (a.message().contains ("quiet"));
    a.recordVoice();
    CHECK (a.wantsDry());
    a.cancel();
    CHECK (a.stage() == Stage::Idle);
    CHECK_FALSE (a.wantsDry());
    // Hosts that prepare again whenever playback starts do not disturb it; another sample rate ends it, and it can begin again.
    a.startTaste();
    p.proc.prepareToPlay (48000.0, 480);
    a.update();
    CHECK (a.stage() == Stage::CapturePhrase);
    p.proc.prepareToPlay (96000.0, 480);
    a.update();
    CHECK (a.stage() == Stage::Idle);
    a.startTaste();
    at = 0;
    const auto x = zp::test::vowel (96000.0, 7.0, 220.0, zp::test::kVowelA, 0.3);
    while (a.stage() == Stage::CapturePhrase && at < x.size())
    {
        p.feed (x, at);
        a.update();
    }
    CHECK (p.waitFor (Stage::Ask));
    a.cancel();
}
