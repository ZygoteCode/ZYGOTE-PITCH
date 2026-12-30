#include "PluginProcessor/PluginProcessor.h"

#include "PluginEditor/PluginEditor.h"

namespace zygote
{
ZygotePitchProcessor::ZygotePitchProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "ZYGOTE_PITCH_STATE", params::createParameterLayout()),
      reader (state),
      assistant ({ [this] { return presentParameters(); },
                   [this] { return getVoice().print; },
                   [this] (const pitch::VoicePrint& print) {
                       setVoice ({ {}, print });
                       params::setNatural (state, params::id::voicePrint, 1.0f);
                   },
                   [this] (const pitch::TasteKnobs& k) {
                       params::setNatural (state, params::id::preserve, (float) k.preserve);
                       params::setNatural (state, params::id::formant, (float) k.formant);
                       params::setNatural (state, params::id::tilt, (float) k.tilt);
                       params::setNatural (state, params::id::intensity, (float) k.intensity);
                   } })
{
    bypassParameter = dynamic_cast<juce::AudioParameterBool*> (state.getParameter (params::id::bypass));
    jassert (bypassParameter != nullptr);
    zipta.setParameters (reader.read().zipta);
    startTimerHz (10);
}

ZygotePitchProcessor::~ZygotePitchProcessor()
{
    stopTimer();
}

bool ZygotePitchProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    if (in != out)
        return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

int ZygotePitchProcessor::computeLatency() const noexcept
{
    // The same resolution the engine runs (quality, mode, engine, integrity): deterministic, so
    // the host is told before the change reaches the audio thread.
    return pitch::ZiptaProcessor::latencyFor (reader.read().zipta, sampleRateHz);
}

void ZygotePitchProcessor::timerCallback()
{
    const int latency = computeLatency();
    if (latency != getLatencySamples())
        setLatencySamples (latency);
}

void ZygotePitchProcessor::prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock)
{
    sampleRateHz = sampleRate > 0.0 ? sampleRate : 48000.0;
    assistant.prepare (sampleRateHz, juce::jmax (1, getTotalNumInputChannels()));
    zipta.setParameters (reader.read().zipta);
    zipta.prepare (sampleRateHz, maximumExpectedSamplesPerBlock, juce::jmax (1, getTotalNumInputChannels()));
    heldCount = 0;
    legato = false;
    bendValue = 8192;
    bendSemis = 0.0;
    setLatencySamples (zipta.getLatencySamples());
}

void ZygotePitchProcessor::releaseResources() {}

void ZygotePitchProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    runBlock (buffer, midi, false);
}

void ZygotePitchProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    // Hosts use the bypass parameter (getBypassParameter()); if one calls this anyway, the DSP
    // still runs in bypass so that the reported latency stays valid: its bypass path is the
    // input delayed by exactly that latency.
    runBlock (buffer, midi, true);
}

void ZygotePitchProcessor::handleMidi (const juce::MidiMessage& m, double bendRange) noexcept
{
    if (m.isPitchWheel())
    {
        bendValue = m.getPitchWheelValue();
    }
    else if (m.isNoteOn())
    {
        const int note = m.getNoteNumber();
        int w = 0;
        for (int i = 0; i < heldCount; ++i)
            if (heldNotes[(std::size_t) i] != note)
                heldNotes[(std::size_t) w++] = heldNotes[(std::size_t) i];
        heldCount = w;
        legato = heldCount > 0;
        if (heldCount == (int) heldNotes.size())
        {
            std::move (heldNotes.begin() + 1, heldNotes.end(), heldNotes.begin());
            --heldCount;
        }
        heldNotes[(std::size_t) heldCount++] = note;
    }
    else if (m.isNoteOff())
    {
        const int note = m.getNoteNumber();
        int w = 0;
        for (int i = 0; i < heldCount; ++i)
            if (heldNotes[(std::size_t) i] != note)
                heldNotes[(std::size_t) w++] = heldNotes[(std::size_t) i];
        heldCount = w;
        legato = heldCount > 0;
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        heldCount = 0;
        legato = false;
    }
    // Pitch wheel: 14 bits, centre 8192; full deflection = +-bendRange semitones.
    bendSemis = (bendValue - 8192) / 8192.0 * bendRange;
}

double ZygotePitchProcessor::midiOffsetFor (params::MidiMode mode) const noexcept
{
    const double notes = heldCount > 0 ? (double) (heldNotes[(std::size_t) heldCount - 1] - 60) : 0.0;
    switch (mode)
    {
        case params::MidiMode::PitchBend:    return bendSemis;
        case params::MidiMode::Notes:        return notes;
        case params::MidiMode::BendAndNotes: return bendSemis + notes;
        case params::MidiMode::Off:
        case params::MidiMode::Count:        break;
    }
    return 0.0;
}

void ZygotePitchProcessor::runBlock (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi, bool forceBypass) noexcept
{
    juce::ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels();
    const int n = buffer.getNumSamples();
    for (int c = numIn; c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, n);
    const int ch = juce::jmin (numIn, pitch::ZiptaProcessor::kMaxChannels);
    if (ch <= 0 || n <= 0)
        return;

    auto pp = reader.read();
    // Recording a voice and TASTE belong to the person at the screen: a bounce never hears of them.
    const bool live = ! isNonRealtime();
    if (live)
        assistant.listen (buffer, ch, n);
    if (forceBypass || (live && assistant.wantsDry()))
        pp.zipta.bypass = true;

    // Tempo-synchronised LFO: rate from the host tempo, phase from the transport while playing.
    double bpm = 120.0, ppq = 0.0, barBeats = 4.0;
    bool playing = false;
    if (pp.lfoSync)
    {
        if (auto* head = getPlayHead())
            if (const auto pos = head->getPosition())
            {
                if (const auto b = pos->getBpm())
                    bpm = juce::jlimit (20.0, 999.0, *b);
                if (const auto ts = pos->getTimeSignature(); ts && ts->denominator > 0)
                    barBeats = ts->numerator * 4.0 / ts->denominator;
                if (const auto q = pos->getPpqPosition())
                {
                    ppq = *q;
                    playing = pos->getIsPlaying();
                }
            }
    }
    const auto& division = params::kLfoDivisions[(std::size_t) pp.lfoDivision];
    const double beats = juce::jmax (1.0e-3, division.beats < 0.0 ? -division.beats * barBeats : division.beats);
    if (pp.lfoSync)
        pp.zipta.lfoRateHz = juce::jlimit (0.01, 40.0, bpm / 60.0 / beats);

    float* ptrs[pitch::ZiptaProcessor::kMaxChannels] {};
    auto run = [&] (int start, int len) {
        auto z = pp.zipta;
        const double offset = midiOffsetFor (pp.midiMode);
        z.midiPitchOffset = offset;
        const bool notes = heldCount > 0 && (pp.midiMode == params::MidiMode::Notes || pp.midiMode == params::MidiMode::BendAndNotes);
        z.midiNote = notes ? heldNotes[(std::size_t) heldCount - 1] : -1;
        z.midiNoteOffset = notes ? (double) (z.midiNote - 60) : 0.0;
        z.midiLegato = notes && legato;
        // With FIXED NOTE the keys choose the note instead of transposing: the formants have no transposition to follow.
        if (pp.link)
            z.formantSemitones += z.pitchSemitones + z.pitchCents / 100.0 + (z.fixedNote ? offset - z.midiNoteOffset : offset);
        if (pp.lfoSync && playing)
        {
            const double t = (ppq + start / sampleRateHz * bpm / 60.0) / beats;
            z.lfoPhase = t - std::floor (t);
        }
        else
        {
            z.lfoPhase = -1.0;
        }
        zipta.setParameters (z);
        for (int c = 0; c < ch; ++c)
            ptrs[c] = buffer.getWritePointer (c, start);
        zipta.process (ptrs, ch, len);

        if (const auto& e = zipta.latestPitch(); live)
            assistant.heard (e.voiced ? e.f0Hz : 0.0, e.confidence, e.levelDb, len);
        const auto& t = zipta.getBlockTelemetry();
        for (int c = 0; c < 2; ++c)
        {
            MeterState::raise (meters.inputPeak[c], t.inputPeak[c]);
            MeterState::raise (meters.outputPeak[c], t.outputPeak[c]);
        }
        meters.inputRmsDb.store (t.inputRmsDb, std::memory_order_relaxed);
        meters.outputRmsDb.store (t.outputRmsDb, std::memory_order_relaxed);
        meters.midiOffset.store ((float) offset, std::memory_order_relaxed);
        meters.midiNote.store (z.midiNote, std::memory_order_relaxed);
    };

    // Sample-accurate MIDI: the block is split at each event (the engine's output does not depend
    // on how a block is divided; a change takes effect at its next 256-sample control tick).
    int pos = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (0, n, meta.samplePosition);
        if (at > pos)
        {
            run (pos, at - pos);
            pos = at;
        }
        handleMidi (meta.getMessage(), pp.bendRange);
    }
    if (pos < n)
        run (pos, n - pos);
    if (live)
    {
        assistant.play (buffer, ch, n);
        if (assistant.sounding())
            for (int c = 0; c < 2; ++c)
                MeterState::raise (meters.outputPeak[c], buffer.getMagnitude (juce::jmin (c, ch - 1), 0, n));
    }
    meters.numChannels.store (ch, std::memory_order_relaxed);
}

juce::AudioProcessorParameter* ZygotePitchProcessor::getBypassParameter() const
{
    return bypassParameter;
}

presets::PresetManager& ZygotePitchProcessor::getPresetManager()
{
    JUCE_ASSERT_MESSAGE_THREAD
    if (presetManager == nullptr)
        presetManager = std::make_unique<presets::PresetManager> (state);
    return *presetManager;
}

//==================================================================================================
void ZygotePitchProcessor::applyParameterTree (const juce::ValueTree& tree)
{
    for (auto* p : getParameters())
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (ranged == nullptr || ranged->getParameterID() == params::id::bypass)
            continue;
        const auto child = tree.getChildWithProperty ("id", ranged->getParameterID());
        if (! child.isValid())
            continue;
        const float natural = (float) child.getProperty ("value", ranged->convertFrom0to1 (ranged->getDefaultValue()));
        ranged->beginChangeGesture();
        ranged->setValueNotifyingHost (ranged->convertTo0to1 (natural));
        ranged->endChangeGesture();
    }
}

void ZygotePitchProcessor::selectAbSlot (int slot)
{
    JUCE_ASSERT_MESSAGE_THREAD
    slot = juce::jlimit (0, 1, slot);
    if (slot == abSlot)
        return;
    abSlots[(std::size_t) abSlot] = state.copyState();
    if (abSlots[(std::size_t) slot].isValid())
        applyParameterTree (abSlots[(std::size_t) slot]);
    abSlot = slot;
}

void ZygotePitchProcessor::copyCurrentToOtherSlot()
{
    JUCE_ASSERT_MESSAGE_THREAD
    abSlots[(std::size_t) (1 - abSlot)] = state.copyState();
}

//==================================================================================================
void ZygotePitchProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto tree = state.copyState();
    tree.setProperty ("stateVersion", params::kStateVersion, nullptr);
    if (const auto v = getVoice(); v.print.learned)
        tree.appendChild (v.toTree(), nullptr);
    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, destData);
}

void ZygotePitchProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType()))
        return;
    auto tree = juce::ValueTree::fromXml (*xml);
    const auto saved = tree.getChildWithName (assist::VoiceProfile::kTreeType);
    setVoice (assist::VoiceProfile::fromTree (saved));
    if (saved.isValid())
        tree.removeChild (saved, nullptr);
    juce::StringArray present;
    for (const auto& child : tree)
        present.add (child.getProperty ("id").toString());
    state.replaceState (tree);
    // Parameters missing from the session (saved by an older version) start from their defaults (or from
    // the value that keeps the session's sound) instead of keeping whatever this instance held.
    for (auto* p : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (! present.contains (ranged->getParameterID()))
                ranged->setValueNotifyingHost (params::valueForOlderSessions (*ranged));
}

assist::VoiceProfile ZygotePitchProcessor::getVoice() const
{
    const juce::ScopedLock lock (voiceLock);
    return voice;
}

void ZygotePitchProcessor::setVoice (const assist::VoiceProfile& v)
{
    const juce::ScopedLock lock (voiceLock);
    voice = v;
    zipta.setVoicePrint (v.print);
}

params::PluginParameters ZygotePitchProcessor::presentParameters() const noexcept
{
    auto pp = reader.read();
    auto& z = pp.zipta;
    z.midiPitchOffset = meters.midiOffset.load (std::memory_order_relaxed);
    z.midiNote = meters.midiNote.load (std::memory_order_relaxed);
    z.midiNoteOffset = z.midiNote >= 0 ? z.midiNote - 60.0 : 0.0;
    return pp;
}

juce::AudioProcessorEditor* ZygotePitchProcessor::createEditor()
{
    return new ZygotePitchEditor (*this);
}

} // namespace zygote

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new zygote::ZygotePitchProcessor();
}
