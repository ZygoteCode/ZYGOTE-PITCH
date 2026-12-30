#include "Parameters/ParameterLayout.h"

namespace zygote::params
{
namespace
{
    using juce::AudioParameterFloatAttributes;
    using juce::NormalisableRange;
    using juce::ParameterID;
    namespace zp = zygote::pitch;

    juce::String signedValue (float v, int decimals)
    {
        if (std::abs (v) < 0.5f * std::pow (10.0f, (float) -decimals))
            v = 0.0f;
        return (v > 0.0f ? "+" : "") + juce::String (v, decimals);
    }
    juce::String formatSemis (float v, int) { return signedValue (v, 2) + " st"; }
    juce::String formatCents (float v, int) { return signedValue (v, 1) + " ct"; }
    juce::String formatDb (float v, int) { return signedValue (v, 1) + " dB"; }
    juce::String formatTilt (float v, int) { return signedValue (v, 1) + " dB/oct"; }
    juce::String formatPercent (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }
    juce::String formatHz (float v, int) { return juce::String (v, v < 1.0f ? 2 : 1) + " Hz"; }
    juce::String formatDepth (float v, int) { return juce::String (v, 2) + " st"; }
    juce::String formatTime (float v, int) { return v < 1000.0f ? juce::String (juce::roundToInt (v)) + " ms" : juce::String (v * 0.001f, 2) + " s"; }

    /** "A3", "C#4", "Eb2" or a MIDI number; what cannot be read is middle C. */
    int noteFromText (const juce::String& text)
    {
        const auto t = text.trim();
        if (t.isNotEmpty() && t.containsOnly ("0123456789"))
            return t.getIntValue();
        const int letter = juce::String ("C D EF G A B").indexOfChar (juce::CharacterFunctions::toUpperCase (t[0]));
        if (letter < 0 || t[0] == ' ')
            return 60;
        const int accidental = t[1] == '#' ? 1 : (t[1] == 'b' ? -1 : 0);
        const auto octave = t.substring (accidental != 0 ? 2 : 1).trim();
        return (octave.isEmpty() ? 4 : octave.getIntValue()) * 12 + 12 + letter + accidental;
    }

    NormalisableRange<float> skewed (float lo, float hi, float centre, float step = 0.0f)
    {
        NormalisableRange<float> r (lo, hi, step);
        r.setSkewForCentre (centre);
        return r;
    }

    void addFloat (juce::AudioProcessorValueTreeState::ParameterLayout& layout, const char* pid, const char* name,
                   NormalisableRange<float> range, float defaultValue, juce::String (*fmt) (float, int), const char* label)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            ParameterID { pid, 1 }, name, range, defaultValue,
            AudioParameterFloatAttributes().withLabel (label).withStringFromValueFunction (fmt)));
    }

    template <typename Enum, typename NameFn>
    void addChoice (juce::AudioProcessorValueTreeState::ParameterLayout& layout, const char* pid, const char* name,
                    int count, NameFn nameOf, int defaultIndex)
    {
        juce::StringArray items;
        for (int i = 0; i < count; ++i)
            items.add (nameOf ((Enum) i));
        layout.add (std::make_unique<juce::AudioParameterChoice> (ParameterID { pid, 1 }, name, items, defaultIndex));
    }
} // namespace

void setNatural (juce::AudioProcessorValueTreeState& state, const char* pid, float value)
{
    if (auto* p = state.getParameter (pid))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

juce::String noteName (int midiNote) { return juce::MidiMessage::getMidiNoteName (midiNote, true, true, 4); }

const char* midiModeName (MidiMode m) noexcept
{
    switch (m)
    {
        case MidiMode::Off:          return "Off";
        case MidiMode::PitchBend:    return "Pitch Bend";
        case MidiMode::Notes:        return "Notes";
        case MidiMode::BendAndNotes: return "Bend + Notes";
        case MidiMode::Count:        break;
    }
    return "Off";
}

bool isExcludedFromPresets (const juce::String& parameterId)
{
    return parameterId == id::bypass || parameterId == id::quality || parameterId == id::autoLevel || belongsToVoice (parameterId);
}

bool belongsToVoice (const juce::String& parameterId) { return parameterId == id::voicePrint || parameterId == id::breathPulse; }

float valueForOlderSessions (const juce::RangedAudioParameter& parameter)
{
    // Sessions from before 0.3.0 were balanced by ear without the level compensation.
    return parameter.getParameterID() == id::autoLevel ? 0.0f : parameter.getDefaultValue();
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    const auto d = zp::modeDefaults (zp::ProcessingMode::Vocal);

    addFloat (layout, id::pitch, "Pitch", NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f, formatSemis, "st");
    addFloat (layout, id::fine, "Fine", NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f, formatCents, "ct");
    addFloat (layout, id::formant, "Formant", NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f, formatSemis, "st");
    addFloat (layout, id::preserve, "Formant Preserve", NormalisableRange<float> (0.0f, 1.0f, 0.001f), (float) d.preserve, formatPercent, "");
    layout.add (std::make_unique<juce::AudioParameterBool> (ParameterID { id::link, 1 }, "Link Formant To Pitch", false));

    addChoice<zp::ProcessingMode> (layout, id::mode, "Mode", zp::kNumModes, zp::modeName, (int) zp::ProcessingMode::Vocal);
    addChoice<zp::QualityMode> (layout, id::quality, "Quality", zp::kNumQualities, zp::qualityName, (int) d.quality);
    addChoice<zp::Algorithm> (layout, id::algorithm, "Engine", zp::kNumAlgorithms, zp::algorithmName, (int) zp::Algorithm::Auto);
    addChoice<zp::StereoMode> (layout, id::stereo, "Stereo", zp::kNumStereoModes, zp::stereoModeName, (int) zp::StereoMode::Linked);
    addChoice<zp::IntegrityMode> (layout, id::integrity, "Integrity Control", zp::kNumIntegrityModes, zp::integrityModeName,
                                  (int) zp::IntegrityMode::Adaptive);

    addFloat (layout, id::transient, "Transient Preserve", NormalisableRange<float> (0.0f, 1.0f, 0.001f), (float) d.transientPreserve, formatPercent, "");
    addFloat (layout, id::consonants, "Consonant Protect", NormalisableRange<float> (0.0f, 1.0f, 0.001f), (float) d.preserveConsonants, formatPercent, "");
    addFloat (layout, id::breath, "Breath Protect", NormalisableRange<float> (0.0f, 1.0f, 0.001f), (float) d.preserveBreath, formatPercent, "");
    addFloat (layout, id::brightness, "Brightness Comp", NormalisableRange<float> (0.0f, 1.0f, 0.001f), (float) d.preserveBrightness, formatPercent, "");
    addFloat (layout, id::tilt, "Formant Tilt", NormalisableRange<float> (-6.0f, 6.0f, 0.01f), (float) d.formantTilt, formatTilt, "dB/oct");
    addFloat (layout, id::intensity, "Formant Intensity", NormalisableRange<float> (0.0f, 2.0f, 0.001f), (float) d.formantIntensity, formatPercent, "");
    addFloat (layout, id::smoothness, "Formant Smoothing", NormalisableRange<float> (0.0f, 1.0f, 0.001f), (float) d.formantSmoothness, formatPercent, "");

    static constexpr std::array<const char*, 4> shiftNames { "F1 Shift", "F2 Shift", "F3 Shift", "F4 Shift" };
    static constexpr std::array<const char*, 4> gainNames { "F1 Gain", "F2 Gain", "F3 Gain", "F4 Gain" };
    for (std::size_t i = 0; i < 4; ++i)
    {
        addFloat (layout, id::formantShift[i], shiftNames[i], NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f, formatSemis, "st");
        addFloat (layout, id::formantGain[i], gainNames[i], NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f, formatDb, "dB");
    }

    addFloat (layout, id::lfoRate, "LFO Rate", skewed (0.05f, 20.0f, 2.0f, 0.001f), (float) d.lfoRateHz, formatHz, "Hz");
    layout.add (std::make_unique<juce::AudioParameterBool> (ParameterID { id::lfoSync, 1 }, "LFO Sync", false));
    {
        juce::StringArray divisions;
        for (const auto& div : kLfoDivisions)
            divisions.add (div.name);
        layout.add (std::make_unique<juce::AudioParameterChoice> (ParameterID { id::lfoDivision, 1 }, "LFO Division", divisions, 6));
    }
    addFloat (layout, id::lfoPitch, "LFO Pitch Depth", skewed (0.0f, 12.0f, 1.0f, 0.001f), 0.0f, formatDepth, "st");
    addFloat (layout, id::lfoFormant, "LFO Formant Depth", skewed (0.0f, 12.0f, 1.0f, 0.001f), 0.0f, formatDepth, "st");

    addChoice<MidiMode> (layout, id::midiMode, "MIDI Control", (int) MidiMode::Count, midiModeName, (int) MidiMode::Off);
    layout.add (std::make_unique<juce::AudioParameterInt> (
        ParameterID { id::bendRange, 1 }, "Bend Range", 1, 24, 2,
        juce::AudioParameterIntAttributes().withStringFromValueFunction (
            [] (int v, int) { return juce::String (juce::CharPointer_UTF8 ("\xc2\xb1")) + juce::String (v) + " st"; })));

    addFloat (layout, id::mix, "Mix", NormalisableRange<float> (0.0f, 1.0f, 0.001f), 1.0f, formatPercent, "");
    addFloat (layout, id::output, "Output", NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f, formatDb, "dB");
    layout.add (std::make_unique<juce::AudioParameterBool> (ParameterID { id::autoLevel, 1 }, "Auto Level", true));
    layout.add (std::make_unique<juce::AudioParameterBool> (ParameterID { id::bypass, 1 }, "Bypass", false));

    layout.add (std::make_unique<juce::AudioParameterBool> (ParameterID { id::fixedNote, 1 }, "Fixed Note", false));
    layout.add (std::make_unique<juce::AudioParameterInt> (
        ParameterID { id::note, 1 }, "Note", 24, 84, (int) d.fixedPitch,
        juce::AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return noteName (v); })
            .withValueFromStringFunction ([] (const juce::String& t) { return noteFromText (t); })));
    addFloat (layout, id::fixedAmount, "Fixed Note Amount", NormalisableRange<float> (0.0f, 1.0f, 0.001f), (float) d.fixedAmount, formatPercent, "");
    layout.add (std::make_unique<juce::AudioParameterBool> (ParameterID { id::glide, 1 }, "Glide", false));
    addFloat (layout, id::glideTime, "Glide Time", skewed (5.0f, 2000.0f, 150.0f, 0.1f), (float) (1000.0 * d.glideSeconds), formatTime, "ms");
    layout.add (std::make_unique<juce::AudioParameterBool> (ParameterID { id::glideLegato, 1 }, "Glide Legato Only", false));
    addFloat (layout, id::voicePrint, "Voice Print", NormalisableRange<float> (0.0f, 1.0f, 0.001f), (float) d.voicePrint, formatPercent, "");
    addFloat (layout, id::breathPulse, "Breath Pulse", NormalisableRange<float> (0.0f, 1.0f, 0.001f), (float) d.breathPulse, formatPercent, "");
    return layout;
}

//==================================================================================================
std::atomic<float>* ParameterReader::get (const char* pid) const
{
    auto* p = state.getRawParameterValue (pid);
    jassert (p != nullptr);
    return p;
}

ParameterReader::ParameterReader (juce::AudioProcessorValueTreeState& s) : state (s)
{
    pitch = get (id::pitch);
    fine = get (id::fine);
    formant = get (id::formant);
    preserve = get (id::preserve);
    link = get (id::link);
    mode = get (id::mode);
    quality = get (id::quality);
    algorithm = get (id::algorithm);
    stereo = get (id::stereo);
    integrity = get (id::integrity);
    transient = get (id::transient);
    consonants = get (id::consonants);
    breath = get (id::breath);
    brightness = get (id::brightness);
    tilt = get (id::tilt);
    intensity = get (id::intensity);
    smoothness = get (id::smoothness);
    for (std::size_t i = 0; i < 4; ++i)
    {
        formantShift[i] = get (id::formantShift[i]);
        formantGain[i] = get (id::formantGain[i]);
    }
    lfoRate = get (id::lfoRate);
    lfoSync = get (id::lfoSync);
    lfoDivision = get (id::lfoDivision);
    lfoPitch = get (id::lfoPitch);
    lfoFormant = get (id::lfoFormant);
    midiMode = get (id::midiMode);
    bendRange = get (id::bendRange);
    mix = get (id::mix);
    output = get (id::output);
    autoLevel = get (id::autoLevel);
    bypass = get (id::bypass);
    fixedNote = get (id::fixedNote);
    note = get (id::note);
    fixedAmount = get (id::fixedAmount);
    glide = get (id::glide);
    glideTime = get (id::glideTime);
    glideLegato = get (id::glideLegato);
    voicePrint = get (id::voicePrint);
    breathPulse = get (id::breathPulse);
}

PluginParameters ParameterReader::read() const noexcept
{
    constexpr auto relaxed = std::memory_order_relaxed;
    auto index = [] (std::atomic<float>* a, int count) { return juce::jlimit (0, count - 1, juce::roundToInt (a->load (relaxed))); };
    PluginParameters out;
    auto& z = out.zipta;
    z.pitchSemitones = pitch->load (relaxed);
    z.pitchCents = fine->load (relaxed);
    z.formantSemitones = formant->load (relaxed);
    z.preserve = preserve->load (relaxed);
    z.mode = (zp::ProcessingMode) index (mode, zp::kNumModes);
    z.quality = (zp::QualityMode) index (quality, zp::kNumQualities);
    z.algorithm = (zp::Algorithm) index (algorithm, zp::kNumAlgorithms);
    z.stereo = (zp::StereoMode) index (stereo, zp::kNumStereoModes);
    z.integrity = (zp::IntegrityMode) index (integrity, zp::kNumIntegrityModes);
    z.transientPreserve = transient->load (relaxed);
    z.preserveConsonants = consonants->load (relaxed);
    z.preserveBreath = breath->load (relaxed);
    z.preserveBrightness = brightness->load (relaxed);
    z.formantTilt = tilt->load (relaxed);
    z.formantIntensity = intensity->load (relaxed);
    z.formantSmoothness = smoothness->load (relaxed);
    for (std::size_t i = 0; i < 4; ++i)
    {
        z.formantShift[i] = formantShift[i]->load (relaxed);
        z.formantGain[i] = formantGain[i]->load (relaxed);
    }
    z.lfoRateHz = lfoRate->load (relaxed);
    z.pitchLfoDepth = lfoPitch->load (relaxed);
    z.formantLfoDepth = lfoFormant->load (relaxed);
    z.mix = mix->load (relaxed);
    z.outputGainDb = output->load (relaxed);
    z.autoLevel = autoLevel->load (relaxed) >= 0.5f;
    z.bypass = bypass->load (relaxed) >= 0.5f;
    z.fixedNote = fixedNote->load (relaxed) >= 0.5f;
    z.fixedPitch = note->load (relaxed);
    z.fixedAmount = fixedAmount->load (relaxed);
    z.glide = glide->load (relaxed) >= 0.5f;
    z.glideSeconds = 0.001 * glideTime->load (relaxed);
    z.glideLegato = glideLegato->load (relaxed) >= 0.5f;
    z.voicePrint = voicePrint->load (relaxed);
    z.breathPulse = breathPulse->load (relaxed);
    out.link = link->load (relaxed) >= 0.5f;
    out.midiMode = (MidiMode) index (midiMode, (int) MidiMode::Count);
    out.bendRange = bendRange->load (relaxed);
    out.lfoSync = lfoSync->load (relaxed) >= 0.5f;
    out.lfoDivision = index (lfoDivision, (int) kLfoDivisions.size());
    return out;
}

//==================================================================================================
void applyModeDefaults (juce::AudioProcessorValueTreeState& state, zp::ProcessingMode mode)
{
    const auto d = zp::modeDefaults (mode);
    setNatural (state, id::preserve, (float) d.preserve);
    setNatural (state, id::transient, (float) d.transientPreserve);
    setNatural (state, id::consonants, (float) d.preserveConsonants);
    setNatural (state, id::breath, (float) d.preserveBreath);
    setNatural (state, id::smoothness, (float) d.formantSmoothness);
    setNatural (state, id::quality, (float) (int) d.quality);
    setNatural (state, id::algorithm, (float) (int) zp::Algorithm::Auto);
}

} // namespace zygote::params
