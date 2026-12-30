#include "Assistant/VoiceAssistant.h"

#include "DSP/ZIPTA/VoiceTake.h"
#include "DSP/ZIPTA/ZiptaProcessor.h"

namespace zygote::assist
{
using pitch::TasteKnobs;
using pitch::TasteTest;

VoiceAssistant::VoiceAssistant (Host h) : host (std::move (h)) {}

VoiceAssistant::~VoiceAssistant()
{
    ++generation;
    capture.store (0);
    pool.reset(); // waits for the job that is running
}

void VoiceAssistant::run (std::function<void()> work)
{
    if (pool == nullptr)
        pool = std::make_unique<juce::ThreadPool> (1);
    finished.store (false);
    const int mine = generation.load();
    pool->addJob ([this, mine, work = std::move (work)] {
        if (mine != generation.load())
            return;
        work();
        if (mine == generation.load())
            finished.store (true);
    });
}

void VoiceAssistant::awaitJobs()
{
    // A job that was given up may still be reading the take or the phrase (a fraction of a second at most).
    if (pool != nullptr)
        pool->removeAllJobs (true, 10000);
}

void VoiceAssistant::prepare (double sampleRate, int numChannels) noexcept
{
    const int c = juce::jlimit (1, 2, numChannels);
    if (sampleRate != rate.load() || c != width.load())
    {
        capture.store (0);
        wanted.store (-1);
        rate.store (sampleRate);
        width.store (c);
        outdated.store (true);
    }
    playing = -1;
    level = share = 0.0f;
    inUse.store (-1);
}

void VoiceAssistant::releaseMemory()
{
    // Ten to thirty megabytes that nobody needs any more: the audio thread has let go of the clips, no job is left.
    if (now != Stage::Idle || (take.empty() && phrase[0].empty()) || wanted.load() >= 0 || inUse.load() >= 0 || (pool != nullptr && pool->getNumJobs() > 0))
        return;
    take = {};
    phrase = {};
    slots = {};
}

void VoiceAssistant::cancel()
{
    ++generation;
    stopCapture();
    stopPlaying();
    now = Stage::Idle;
    text.clear();
}

void VoiceAssistant::fail (const juce::String& why)
{
    cancel();
    now = Stage::Failed;
    text = why;
}

void VoiceAssistant::stopCapture() noexcept
{
    capture.store (0);
    while (writing.load()) // the audio thread may be inside listen() for some microseconds more
        juce::Thread::yield();
}

//==================================================================================================
void VoiceAssistant::recordVoice()
{
    cancel();
    awaitJobs();
    outdated.store (false);
    fs = rate.load();
    channels = width.load();
    take.resize ((std::size_t) (kLongestTake * fs));
    written.store (0);
    sung.store (0);
    pitch.store (0.0f);
    swept.fill (false);
    step = 0;
    idleUpdates = 0;
    now = Stage::RecordVoice;
    capture.store (1);
}

float VoiceAssistant::vowelProgress() const noexcept
{
    return juce::jlimit (0.0f, 1.0f, (float) (sung.load (std::memory_order_relaxed) / (kVowelSeconds * fs)));
}

float VoiceAssistant::phraseProgress() const noexcept
{
    return juce::jlimit (0.0f, 1.0f, (float) (written.load (std::memory_order_relaxed) / ((kPhraseSeconds + kRunUp) * fs)));
}

float VoiceAssistant::playPosition() const noexcept
{
    return juce::jlimit (0.0f, 1.0f, (float) (position.load (std::memory_order_relaxed) / (kPhraseSeconds * fs)));
}

void VoiceAssistant::startTaste()
{
    cancel();
    awaitJobs();
    outdated.store (false);
    fs = rate.load();
    channels = width.load();
    base = host.parameters();
    const auto engine = pitch::ZiptaProcessor::engineFor (base.zipta);
    if (engine == pitch::Algorithm::Granular)
        return fail ("The Granular engine moves the formants with the pitch, so there is nothing to choose. Set ENGINE to Phase Vocoder, or use another mode.");
    // PSOLA places the formants but has no tilt and no contrast.
    const bool shapes = engine != pitch::Algorithm::Psola;
    const auto& z = base.zipta;
    start = { z.preserve, z.formantSemitones, z.formantTilt, z.formantIntensity };
    onlyFormant = base.link || z.fixedNote;
    test.start (true, shapes, shapes, ++tests);
    for (auto& c : phrase)
        c.resize ((std::size_t) ((kPhraseSeconds + kRunUp) * fs));
    for (auto& s : slots)
        for (auto& clip : s.clip)
            for (auto& c : clip)
                c.resize ((std::size_t) (kPhraseSeconds * fs));
    written.store (0);
    idleUpdates = 0;
    now = Stage::CapturePhrase;
    capture.store (2);
}

TasteKnobs VoiceAssistant::knobs (const pitch::TasteOffset& taste) const noexcept
{
    const auto& z = base.zipta;
    auto k = pitch::knobsFor (start, z.pitchSemitones + z.pitchCents / 100.0 + z.midiPitchOffset, onlyFormant, taste);
    // As the knobs show them, so that what was heard is what is set.
    k.preserve = 0.01 * std::round (100.0 * k.preserve);
    k.formant = 0.05 * std::round (20.0 * k.formant);
    k.tilt = 0.05 * std::round (20.0 * k.tilt);
    k.intensity = 0.01 * std::round (100.0 * k.intensity);
    return k;
}

void VoiceAssistant::renderPair (const TasteKnobs& a, const TasteKnobs& b, Stage next)
{
    now = Stage::Prepare;
    afterPrepare = next;
    // A slot that is neither heard nor on its way out: the audio thread announces what it reads before it reads.
    for (preparing = 0; preparing == wanted.load() || preparing == inUse.load(); ++preparing) {}
    run ([this, a, b, print = host.print(), base = base, slot = &slots[(std::size_t) preparing]] {
        const int length = (int) slot->clip[0][0].size(), lead = (int) phrase[0].size() - length;
        const float* in[2] = { phrase[0].data() + lead, phrase[(std::size_t) (channels - 1)].data() + lead };
        const double target = pitch::clipLoudness (in, channels, length, fs);
        float peak = 0.0f;
        for (int v = 0; v < 2; ++v)
        {
            const auto& k = v == 0 ? a : b;
            const auto engine = std::make_unique<pitch::ZiptaProcessor>();
            auto z = base.zipta;
            z.preserve = k.preserve;
            z.formantTilt = k.tilt;
            z.formantIntensity = k.intensity;
            z.formantSemitones = k.formant;
            if (base.link)
                z.formantSemitones += z.pitchSemitones + z.pitchCents / 100.0 + (z.fixedNote ? z.midiPitchOffset - z.midiNoteOffset : z.midiPitchOffset);
            z.bypass = false;
            engine->setVoicePrint (print);
            engine->setParameters (z);
            engine->prepare (fs, 512, channels);
            const int skip = lead + engine->getLatencySamples();
            auto& clip = slot->clip[(std::size_t) v];
            std::array<std::vector<float>, 2> block { std::vector<float> (512), std::vector<float> (512) };
            for (int at = 0; at < skip + length; at += 512)
            {
                for (std::size_t c = 0; c < (std::size_t) channels; ++c)
                    for (int i = 0; i < 512; ++i)
                        block[c][(std::size_t) i] = at + i < (int) phrase[c].size() ? phrase[c][(std::size_t) (at + i)] : 0.0f;
                float* ptr[2] = { block[0].data(), block[1].data() };
                engine->process (ptr, channels, 512);
                for (std::size_t c = 0; c < (std::size_t) channels; ++c)
                    for (int i = std::max (0, skip - at); i < 512 && at + i - skip < length; ++i)
                        clip[c][(std::size_t) (at + i - skip)] = block[c][(std::size_t) i];
            }
            // Both versions as loud as the phrase itself: louder always sounds better.
            const float* out[2] = { clip[0].data(), clip[(std::size_t) (channels - 1)].data() };
            const double loud = pitch::clipLoudness (out, channels, length, fs);
            const float gain = loud > -100.0 && target > -100.0 ? (float) std::pow (10.0, juce::jlimit (-12.0, 12.0, target - loud) / 20.0) : 1.0f;
            const int edge = (int) (0.01 * fs);
            for (std::size_t c = 0; c < (std::size_t) channels; ++c)
                for (int i = 0; i < length; ++i)
                {
                    clip[c][(std::size_t) i] *= gain * juce::jmin (1.0f, (float) (i + 1) / (float) edge, (float) (length - i) / (float) edge);
                    peak = juce::jmax (peak, std::abs (clip[c][(std::size_t) i]));
                }
        }
        if (peak > 0.98f)
            for (auto& clip : slot->clip)
                for (auto& c : clip)
                    juce::FloatVectorOperations::multiply (c.data(), 0.98f / peak, (int) c.size());
    });
}

void VoiceAssistant::answer (TasteTest::Answer a)
{
    if (now != Stage::Ask)
        return;
    test.answer (a);
    if (test.answered() >= TasteTest::kQuestions)
        finish();
    else
        renderPair (knobs (test.pair().first), knobs (test.pair().second), Stage::Ask);
}

void VoiceAssistant::back()
{
    if (now == Stage::Ask && test.back())
        renderPair (knobs (test.pair().first), knobs (test.pair().second), Stage::Ask);
}

void VoiceAssistant::finish()
{
    if (now == Stage::Ask && test.answered() >= TasteTest::kEnough)
        renderPair (start, after(), Stage::Decide);
}

void VoiceAssistant::keep()
{
    if (now != Stage::Decide)
        return;
    undoTo = start;
    undoable = true;
    const auto k = after();
    cancel();
    host.turnKnobs (k);
}

void VoiceAssistant::undo()
{
    if (undoable)
        host.turnKnobs (undoTo);
    undoable = false;
}

//==================================================================================================
void VoiceAssistant::update()
{
    if (outdated.exchange (false) && now != Stage::Idle)
        cancel();
    releaseMemory();
    const unsigned b = blocks.load (std::memory_order_relaxed);
    idleUpdates = b == blocksSeen ? idleUpdates + 1 : 0;
    blocksSeen = b;

    if (now == Stage::RecordVoice)
    {
        if (const double f0 = pitch.load (std::memory_order_relaxed); f0 > 0.0)
        {
            int node = 0;
            for (int h = 1; h * f0 < 8500.0; ++h)
            {
                while (node + 1 < (int) swept.size() && std::abs (pitch::voiceNodeHz (node + 1) - h * f0) <= std::abs (pitch::voiceNodeHz (node) - h * f0))
                    ++node;
                swept[(std::size_t) node] = true;
            }
        }
        if (sung.load() >= (int) (kVowelSeconds * fs))
        {
            sung.store (0);
            ++step;
        }
        const bool full = written.load() >= (int) take.size();
        if (step >= kVowels || (full && step >= 3))
        {
            stopCapture();
            now = Stage::LearnVoice;
            run ([this, length = written.load()] {
                std::vector<float> sound (take.begin(), take.begin() + length);
                made = pitch::learnVoice (&sound, 1, length, fs);
            });
        }
        else if (full)
            fail ("A minute went by with too little singing. Hold each vowel, close to the microphone, and try again.");
    }
    else if (now == Stage::LearnVoice && finished.load())
    {
        if (made.learned)
        {
            now = Stage::VoiceLearned;
            host.learned (made);
        }
        else
            fail ("There was too little steady voice in the take. A dry recording of one voice alone works best.");
    }
    else if (now == Stage::CapturePhrase && written.load() >= (int) phrase[0].size())
    {
        stopCapture();
        const float* in[2] = { phrase[0].data(), phrase[(std::size_t) (channels - 1)].data() };
        if (pitch::clipLoudness (in, channels, (int) phrase[0].size(), fs) < -50.0)
            fail ("The phrase was too quiet to compare anything. Choose a louder or fuller one.");
        else
            renderPair (knobs (test.pair().first), knobs (test.pair().second), Stage::Ask);
    }
    else if (now == Stage::Prepare && finished.load())
    {
        now = afterPrepare;
        side.store (now == Stage::Decide ? 1 : 0);
        wanted.store (preparing);
        idleUpdates = 0;
    }
}

//==================================================================================================
void VoiceAssistant::listen (const juce::AudioBuffer<float>& input, int numChannels, int numSamples) noexcept
{
    blocks.fetch_add (1, std::memory_order_relaxed);
    writing.store (true);
    const int what = capture.load();
    if (what != 0)
    {
        const int at = written.load (std::memory_order_relaxed), size = what == 1 ? (int) take.size() : (int) phrase[0].size();
        const int n = juce::jmin (numSamples, size - at);
        // A phrase begins with its first sound.
        if (n > 0 && ! (what == 2 && at == 0 && input.getMagnitude (0, numSamples) < 0.003f))
        {
            const float* l = input.getReadPointer (0);
            const float* r = input.getReadPointer (numChannels > 1 ? 1 : 0);
            for (int i = 0; i < n; ++i)
            {
                const auto k = (std::size_t) (at + i);
                if (what == 1)
                    take[k] = 0.5f * (l[i] + r[i]);
                else
                {
                    phrase[0][k] = l[i];
                    phrase[1][k] = r[i];
                }
            }
            written.store (at + n, std::memory_order_release);
        }
    }
    writing.store (false);
}

void VoiceAssistant::heard (double f0Hz, double confidence, double levelDb, int numSamples) noexcept
{
    if (capture.load (std::memory_order_relaxed) != 1)
        return;
    const bool voice = f0Hz > 0.0 && confidence > 0.7 && levelDb > -50.0;
    pitch.store (voice ? (float) f0Hz : 0.0f, std::memory_order_relaxed);
    if (voice)
        sung.fetch_add (numSamples, std::memory_order_relaxed);
}

void VoiceAssistant::play (juce::AudioBuffer<float>& output, int numChannels, int numSamples) noexcept
{
    const float fade = (float) (1.0 / (0.012 * rate.load (std::memory_order_relaxed)));
    int want = wanted.load();
    if (want != playing && level <= 0.0f)
    {
        // Announced first, then checked again: what the message thread sees here it does not write into.
        do
        {
            want = wanted.load();
            inUse.store (want);
        } while (wanted.load() != want);
        playing = want;
        position.store (0, std::memory_order_relaxed);
        share = (float) side.load (std::memory_order_relaxed);
    }
    if (playing < 0)
        return;
    const auto& s = slots[(std::size_t) playing];
    const int length = (int) s.clip[0][0].size();
    if (length <= 0)
        return;
    int at = position.load (std::memory_order_relaxed);
    const float target = want == playing ? 1.0f : 0.0f, b = (float) side.load (std::memory_order_relaxed);
    float* out[2] = { output.getWritePointer (0), output.getWritePointer (numChannels > 1 ? 1 : 0) };
    for (int i = 0; i < numSamples; ++i)
    {
        level = target > level ? juce::jmin (target, level + fade) : juce::jmax (target, level - fade);
        share = b > share ? juce::jmin (b, share + fade) : juce::jmax (b, share - fade);
        for (std::size_t c = 0; c < (std::size_t) numChannels; ++c)
        {
            const float x = s.clip[0][c][(std::size_t) at], y = s.clip[1][c][(std::size_t) at], v = x + share * (y - x);
            out[c][i] += level * (v - out[c][i]);
        }
        at = at + 1 < length ? at + 1 : 0;
    }
    position.store (at, std::memory_order_relaxed);
}
} // namespace zygote::assist
