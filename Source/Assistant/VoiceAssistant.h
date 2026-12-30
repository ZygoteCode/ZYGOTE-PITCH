#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include "DSP/Assist/TasteTest.h"
#include "DSP/Voice/VoiceModel.h"
#include "Parameters/ParameterLayout.h"

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace zygote::assist
{
/** The two things of the VOICE page that listen before they act: recording a voice print (ten seconds of A E I O U) and
    TASTE (eight comparisons of two settings on the user's own phrase, docs/MATHEMATICS.md 9).

    Threads. The interface calls everything but the last block of functions, on the message thread, and update() some twenty
    times a second to move on. The audio thread only copies samples into memory made beforehand and reads clips that nobody
    writes; it never waits. Learning and rendering run on one background thread with an engine of their own. While a host
    renders offline the audio thread takes no part at all, so nothing of this can end up in a bounce. */
class VoiceAssistant
{
public:
    enum class Stage
    {
        Idle = 0,
        RecordVoice,   // A E I O U, one after the other
        LearnVoice,
        VoiceLearned,
        CapturePhrase, // TASTE: six seconds of what is being worked on
        Prepare,       // the next two versions are being made
        Ask,
        Decide,        // before and after
        Failed         // message() says why
    };

    /** What the assistant needs of the plug-in. */
    struct Host
    {
        std::function<params::PluginParameters()> parameters;         // the present settings, MIDI included
        std::function<pitch::VoicePrint()> print;                     // the voice in use
        std::function<void (const pitch::VoicePrint&)> learned;       // a print was made
        std::function<void (const pitch::TasteKnobs&)> turnKnobs;     // TASTE was kept, or undone
    };

    static constexpr int kVowels = 5;
    static constexpr double kVowelSeconds = 2.0;     // of sung sound per vowel
    static constexpr double kLongestTake = 60.0;     // seconds, pauses included
    static constexpr double kPhraseSeconds = 6.0, kRunUp = 0.5; // the engine settles in the first half second

    explicit VoiceAssistant (Host host);
    ~VoiceAssistant();

    /** Audio is stopped (any thread). Some hosts prepare again whenever playback starts: only another sample rate or number
        of channels ends what is going on, at the next update(). */
    void prepare (double sampleRate, int numChannels) noexcept;

    void recordVoice();
    void startTaste();
    void cancel();
    void update();

    [[nodiscard]] Stage stage() const noexcept { return now; }
    [[nodiscard]] const juce::String& message() const noexcept { return text; }
    /** No block has come from the host for a while: nothing can be recorded or heard. */
    [[nodiscard]] bool hostSilent() const noexcept { return idleUpdates > 25; }

    // Voice print.
    [[nodiscard]] int vowel() const noexcept { return step; }
    [[nodiscard]] float vowelProgress() const noexcept;
    [[nodiscard]] float pitchNow() const noexcept { return pitch.load (std::memory_order_relaxed); }
    /** Which nodes of the voice model the harmonics have swept so far. */
    [[nodiscard]] const std::array<bool, pitch::VoicePrint::kNodes>& covered() const noexcept { return swept; }

    // TASTE.
    [[nodiscard]] float phraseProgress() const noexcept;
    [[nodiscard]] int question() const noexcept { return test.answered() + 1; }
    [[nodiscard]] bool mayFinish() const noexcept { return now == Stage::Ask && test.answered() >= pitch::TasteTest::kEnough; }
    [[nodiscard]] bool mayGoBack() const noexcept { return now == Stage::Ask && test.answered() > 0; }
    void listenTo (int which) noexcept { side.store (which, std::memory_order_relaxed); }
    [[nodiscard]] int listeningTo() const noexcept { return side.load (std::memory_order_relaxed); }
    [[nodiscard]] float playPosition() const noexcept;
    void answer (pitch::TasteTest::Answer a);
    void back();
    void finish();
    void keep();
    [[nodiscard]] const pitch::TasteKnobs& before() const noexcept { return start; }
    [[nodiscard]] pitch::TasteKnobs after() const noexcept { return knobs (test.best()); }
    [[nodiscard]] bool mayUndo() const noexcept { return undoable; }
    /** What A and B really are: the interface does not tell, a test needs it to play the listener. */
    [[nodiscard]] const std::pair<pitch::TasteOffset, pitch::TasteOffset>& pairForTests() const noexcept { return test.pair(); }
    void undo();

    // Audio thread.
    void listen (const juce::AudioBuffer<float>& input, int numChannels, int numSamples) noexcept;
    void heard (double f0Hz, double confidence, double levelDb, int numSamples) noexcept;
    /** While a voice is recorded the singer hears it as it is. */
    [[nodiscard]] bool wantsDry() const noexcept { return capture.load (std::memory_order_relaxed) == 1; }
    void play (juce::AudioBuffer<float>& output, int numChannels, int numSamples) noexcept;
    [[nodiscard]] bool sounding() const noexcept { return playing >= 0; }

private:
    using Clip = std::array<std::vector<float>, 2>;
    struct Slot
    {
        std::array<Clip, 2> clip;
    };

    void run (std::function<void()> work);
    void awaitJobs();
    void releaseMemory();
    void stopCapture() noexcept;
    void stopPlaying() noexcept { wanted.store (-1); }
    void fail (const juce::String& why);
    void renderPair (const pitch::TasteKnobs& a, const pitch::TasteKnobs& b, Stage next);
    [[nodiscard]] pitch::TasteKnobs knobs (const pitch::TasteOffset& taste) const noexcept;

    Host host;
    std::atomic<double> rate { 48000.0 };
    std::atomic<int> width { 2 };
    std::atomic<bool> outdated { false };
    double fs = 48000.0;                      // of what is going on (message thread and its jobs)
    int channels = 2;
    Stage now = Stage::Idle;
    juce::String text;
    std::unique_ptr<juce::ThreadPool> pool;
    std::atomic<int> generation { 0 };        // a job whose generation is over leaves no trace
    std::atomic<bool> finished { false };
    int idleUpdates = 0;
    unsigned blocksSeen = 0;

    // Recording: made on the message thread while `capture` is 0, then written by the audio thread alone.
    std::vector<float> take;
    Clip phrase;
    std::atomic<int> capture { 0 };           // 1 voice, 2 phrase
    std::atomic<bool> writing { false };
    std::atomic<int> written { 0 }, sung { 0 };
    std::atomic<float> pitch { 0.0f };
    std::atomic<unsigned> blocks { 0 };
    int step = 0;
    std::array<bool, pitch::VoicePrint::kNodes> swept {};
    pitch::VoicePrint made;

    // TASTE.
    pitch::TasteTest test;
    params::PluginParameters base;
    pitch::TasteKnobs start, undoTo;
    bool onlyFormant = false, undoable = false;
    unsigned tests = 0;
    Stage afterPrepare = Stage::Ask;
    int preparing = -1;
    std::array<Slot, 3> slots;                // one is heard, one may still be fading out, one is free
    std::atomic<int> wanted { -1 }, inUse { -1 }, side { 0 }, position { 0 };
    int playing = -1;                         // audio thread
    float level = 0.0f, share = 0.0f;         // audio thread: 0 = the plug-in, 1 = the clips; 0 = A, 1 = B

    JUCE_DECLARE_NON_COPYABLE (VoiceAssistant)
};
} // namespace zygote::assist
