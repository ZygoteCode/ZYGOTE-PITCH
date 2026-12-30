#pragma once

#include <array>
#include <cstdint>

namespace zygote::pitch
{
/** Processing modes: each selects a strategy (algorithm preference, internal constants and suggested
    settings), docs/MATHEMATICS.md section 6. */
enum class ProcessingMode : std::uint8_t
{
    Transparent = 0,
    Vocal,
    Polyphonic,
    Monophonic,
    TransientPreserve,
    Creative,
    Extreme,
    Count
};

/** Quality profiles: they set the analysis resolution and, with it, the latency (section 7). */
enum class QualityMode : std::uint8_t
{
    Eco = 0,
    LowLatency,
    Balanced,
    High,
    Ultra,
    OfflineMaster,
    Count
};

enum class Algorithm : std::uint8_t
{
    Auto = 0,
    PhaseVocoder,
    Psola,
    Granular,
    Hybrid,
    Count
};

enum class StereoMode : std::uint8_t
{
    Linked = 0,      // shared analysis and identical transformation for both channels
    Independent,     // dual mono
    MidSide,         // mid and side transformed independently
    Count
};

/** ZAIC (ZYGOTE Adaptive Integrity Control) authority. */
enum class IntegrityMode : std::uint8_t
{
    Manual = 0,      // no automatic decision changes the result
    Assisted,        // recommendations only (shown, not applied)
    Adaptive,        // internal strategies adapt to the measured artefact risk
    Count
};

inline constexpr int kNumModes = (int) ProcessingMode::Count;
inline constexpr int kNumQualities = (int) QualityMode::Count;
inline constexpr int kNumAlgorithms = (int) Algorithm::Count;
inline constexpr int kNumStereoModes = (int) StereoMode::Count;
inline constexpr int kNumIntegrityModes = (int) IntegrityMode::Count;

const char* modeName (ProcessingMode m) noexcept;
const char* qualityName (QualityMode q) noexcept;
const char* algorithmName (Algorithm a) noexcept;
const char* stereoModeName (StereoMode s) noexcept;
const char* integrityModeName (IntegrityMode i) noexcept;

/** All user-facing parameters, natural units. */
struct ZiptaParameters
{
    double pitchSemitones = 0.0;     // -24..24
    double pitchCents = 0.0;         // -100..100
    double formantSemitones = 0.0;   // -24..24
    double preserve = 1.0;           // 0..1 formant preservation (0 = formants follow the pitch)

    ProcessingMode mode = ProcessingMode::Vocal;
    QualityMode quality = QualityMode::Balanced;
    Algorithm algorithm = Algorithm::Auto;
    StereoMode stereo = StereoMode::Linked;
    IntegrityMode integrity = IntegrityMode::Adaptive;

    double transientPreserve = 0.5;  // 0..1
    double preserveConsonants = 1.0; // 0..1
    double preserveBreath = 1.0;     // 0..1
    double preserveBrightness = 0.0; // 0..1
    double formantTilt = 0.0;        // dB / octave, -6..6
    double formantIntensity = 1.0;   // 0..2
    double formantSmoothness = 0.3;  // 0..1
    std::array<double, 4> formantShift {}; // F1..F4, semitones, -12..12
    std::array<double, 4> formantGain {};  // F1..F4, dB, -12..12

    double lfoRateHz = 2.0;          // 0.05..20 (the plugin converts tempo-synced divisions to Hz)
    double pitchLfoDepth = 0.0;      // semitones, 0..12
    double formantLfoDepth = 0.0;    // semitones, 0..12
    double lfoPhase = -1.0;          // >= 0: phase (0..1) imposed by the host transport, else free-running

    double midiPitchOffset = 0.0;    // semitones from MIDI pitch bend / notes (set by the plugin)
    double midiNoteOffset = 0.0;     // the part of it that comes from notes (relative to middle C): what GLIDE smooths
    int midiNote = -1;               // the key that is down (the last one), -1 = none: the note FIXED NOTE holds
    bool midiLegato = false;         // that key came, or came back, while another one was down

    // FIXED NOTE: one voice is held on a note whatever it sings. PITCH, FINE, bend and LFO move the note.
    bool fixedNote = false;
    double fixedPitch = 48.0;        // MIDI note number held while no key is down (69 = A4 = 440 Hz)
    double fixedAmount = 1.0;        // 0..1: how much of the sung melody is taken out
    // GLIDE: the way from one note to the next, for MIDI notes and for the fixed note.
    bool glide = false;
    double glideSeconds = 0.12;      // time from note to note, whatever the interval
    bool glideLegato = false;        // only between keys that overlap

    // Of the voice, not of the sound (0.6.0): 0 = exactly as without them.
    double voicePrint = 0.0;         // 0..1: how much the voice model shapes the envelope between the harmonics
    double breathPulse = 0.0;        // 0..1: how much of the breath swells with the new periods

    double mix = 1.0;                // 0..1
    bool autoLevel = true;           // keep the loudness of the output at that of the input
    double outputGainDb = 0.0;       // -24..24
    bool bypass = false;
};

/** Internal strategy constants per mode (documented in docs/MATHEMATICS.md section 6). */
struct ModeStrategy
{
    Algorithm preferred;          // what Auto resolves to
    bool allowPsola;              // Auto/Hybrid may use PSOLA for confident monophonic voice
    double transientSensitivity;  // phase-vocoder transient detection
    double transientBlend;        // share of the unshifted transient kept in transient frames
    double maxCorrectionDb;       // formant correction limit
    int overlapBoost;             // extra overlap factor multiplier (1 or 2)
};

ModeStrategy strategyFor (ProcessingMode m) noexcept;
/** Suggested user-parameter values when a mode is selected in the interface. */
ZiptaParameters modeDefaults (ProcessingMode m) noexcept;

} // namespace zygote::pitch
