#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "DSP/ZIPTA/ZiptaParameters.h"

#include <array>

namespace zygote::params
{
/** Stable parameter identifiers. NEVER rename or reuse an ID: hosts store automation and
    sessions by ID. The integer passed to juce::ParameterID is the parameter's version hint. */
namespace id
{
    inline constexpr const char* pitch      = "pitch";
    inline constexpr const char* fine       = "fine";
    inline constexpr const char* formant    = "formant";
    inline constexpr const char* preserve   = "preserve";
    inline constexpr const char* link       = "link";
    inline constexpr const char* mode       = "mode";
    inline constexpr const char* quality    = "quality";
    inline constexpr const char* algorithm  = "algorithm";
    inline constexpr const char* stereo     = "stereo";
    inline constexpr const char* integrity  = "integrity";
    inline constexpr const char* transient  = "transient";
    inline constexpr const char* consonants = "consonants";
    inline constexpr const char* breath     = "breath";
    inline constexpr const char* brightness = "brightness";
    inline constexpr const char* tilt       = "tilt";
    inline constexpr const char* intensity  = "intensity";
    inline constexpr const char* smoothness = "smoothness";
    inline constexpr std::array<const char*, 4> formantShift { "f1Shift", "f2Shift", "f3Shift", "f4Shift" };
    inline constexpr std::array<const char*, 4> formantGain  { "f1Gain", "f2Gain", "f3Gain", "f4Gain" };
    inline constexpr const char* lfoRate     = "lfoRate";
    inline constexpr const char* lfoSync     = "lfoSync";
    inline constexpr const char* lfoDivision = "lfoDivision";
    inline constexpr const char* lfoPitch    = "lfoPitch";
    inline constexpr const char* lfoFormant  = "lfoFormant";
    inline constexpr const char* midiMode    = "midiMode";
    inline constexpr const char* bendRange   = "bendRange";
    inline constexpr const char* mix         = "mix";
    inline constexpr const char* output      = "output";
    inline constexpr const char* autoLevel   = "autoLevel";
    inline constexpr const char* bypass      = "bypass";
    // 0.5.0: appended after the older ones, so that hosts that address parameters by position keep their automation.
    inline constexpr const char* fixedNote   = "fixedNote";
    inline constexpr const char* note        = "note";
    inline constexpr const char* fixedAmount = "fixedAmount";
    inline constexpr const char* glide       = "glide";
    inline constexpr const char* glideTime   = "glideTime";
    inline constexpr const char* glideLegato = "glideLegato";
    // 0.6.0
    inline constexpr const char* voicePrint  = "voicePrint";
    inline constexpr const char* breathPulse = "breathPulse";
} // namespace id

/** Name of a MIDI note with its octave; middle C (60) is C4, A4 = 440 Hz, as in the pitch monitor. */
juce::String noteName (int midiNote);

/** Version of the saved state layout (stored as an attribute). 2: autoLevel (0.3.0). 3: the voice print (0.6.0). */
inline constexpr int kStateVersion = 3;

/** Value of a parameter that a saved session does not contain because it is older than the parameter:
    the default, except where the default would change how the session sounds. */
float valueForOlderSessions (const juce::RangedAudioParameter& parameter);

/** How incoming MIDI moves the pitch: pitch bend (+-bendRange), notes (transposition relative
    to middle C = MIDI note 60, last note priority, back to 0 when every note is released) or both. With FIXED NOTE on
    the held note is the one the voice is kept on. */
enum class MidiMode : int
{
    Off = 0,
    PitchBend,
    Notes,
    BendAndNotes,
    Count
};
const char* midiModeName (MidiMode m) noexcept;

/** Tempo-synchronised LFO divisions, in quarter-note beats ("bar" = one bar of the host's time
    signature, resolved by the processor). */
struct LfoDivision
{
    const char* name;
    double beats; // < 0: that many bars
};
inline constexpr std::array<LfoDivision, 13> kLfoDivisions { {
    { "1/32", 0.125 }, { "1/16T", 1.0 / 6.0 }, { "1/16", 0.25 }, { "1/8T", 1.0 / 3.0 }, { "1/8", 0.5 },
    { "1/4T", 2.0 / 3.0 }, { "1/4", 1.0 }, { "1/4.", 1.5 }, { "1/2", 2.0 }, { "1/2.", 3.0 },
    { "1 bar", -1.0 }, { "2 bars", -2.0 }, { "4 bars", -4.0 } } };

/** True for parameters that presets neither store nor apply: bypass, the quality profile, which sets
    the plugin latency and CPU cost, and AUTO LEVEL (choices for the session, not part of a sound), VOICE PRINT and
    BREATH PULSE (they belong to the voice on the track). */
bool isExcludedFromPresets (const juce::String& parameterId);
/** The ones among them that belong to the voice. */
bool belongsToVoice (const juce::String& parameterId);

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

/** Everything the processor needs per block: the DSP parameters plus the plugin-side controls
    it resolves itself (link, MIDI, tempo sync). */
struct PluginParameters
{
    pitch::ZiptaParameters zipta;
    bool link = false;
    MidiMode midiMode = MidiMode::Off;
    double bendRange = 2.0;
    bool lfoSync = false;
    int lfoDivision = 6;
};

/** Cached raw-value pointers, read once per audio block (RT-safe: loads only). */
class ParameterReader
{
public:
    explicit ParameterReader (juce::AudioProcessorValueTreeState& state);
    [[nodiscard]] PluginParameters read() const noexcept;

private:
    std::atomic<float>* get (const char* pid) const;

    juce::AudioProcessorValueTreeState& state;
    std::atomic<float>* pitch {};
    std::atomic<float>* fine {};
    std::atomic<float>* formant {};
    std::atomic<float>* preserve {};
    std::atomic<float>* link {};
    std::atomic<float>* mode {};
    std::atomic<float>* quality {};
    std::atomic<float>* algorithm {};
    std::atomic<float>* stereo {};
    std::atomic<float>* integrity {};
    std::atomic<float>* transient {};
    std::atomic<float>* consonants {};
    std::atomic<float>* breath {};
    std::atomic<float>* brightness {};
    std::atomic<float>* tilt {};
    std::atomic<float>* intensity {};
    std::atomic<float>* smoothness {};
    std::array<std::atomic<float>*, 4> formantShift {}, formantGain {};
    std::atomic<float>* lfoRate {};
    std::atomic<float>* lfoSync {};
    std::atomic<float>* lfoDivision {};
    std::atomic<float>* lfoPitch {};
    std::atomic<float>* lfoFormant {};
    std::atomic<float>* fixedNote {};
    std::atomic<float>* note {};
    std::atomic<float>* fixedAmount {};
    std::atomic<float>* glide {};
    std::atomic<float>* glideTime {};
    std::atomic<float>* glideLegato {};
    std::atomic<float>* voicePrint {};
    std::atomic<float>* breathPulse {};
    std::atomic<float>* midiMode {};
    std::atomic<float>* bendRange {};
    std::atomic<float>* mix {};
    std::atomic<float>* output {};
    std::atomic<float>* autoLevel {};
    std::atomic<float>* bypass {};
};

/** Writes the settings a processing mode recommends (preservation, identity protection,
    smoothing, quality profile, engine Auto) into the state as host-visible changes. Pitch,
    formant, per-formant, modulation, MIDI, mix and output settings are left as they are.
    Message thread only. */
void applyModeDefaults (juce::AudioProcessorValueTreeState& state, pitch::ProcessingMode mode);
/** One parameter, in its natural unit, as a host-visible change. Message thread only. */
void setNatural (juce::AudioProcessorValueTreeState& state, const char* parameterId, float value);

} // namespace zygote::params
