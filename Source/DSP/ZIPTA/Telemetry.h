#pragma once

#include <array>

namespace zygote::pitch
{
/** Per-block values for meters (plain data, read on the audio thread by the plugin). */
struct BlockTelemetry
{
    float inputPeak[2] {};
    float outputPeak[2] {};
    float inputRmsDb = -120.0f;
    float outputRmsDb = -120.0f;
};

/** Artefact Monitor indicators (Reconstruction & Verification Engine, docs/MATHEMATICS.md 8).
    Each is a separate, explainable technical measurement mapped to 0..1 (0 = no sign of the
    problem); none is a "quality percentage". */
enum Indicator : int
{
    kIndPitchInstability = 0, // spread of output pitch around the target (cents)
    kIndFormantInstability,   // frame-to-frame output formant motion not present in the input
    kIndSpectralDiscontinuity,// output spectral flux in excess of the input's
    kIndTransientDegradation, // loss of onset sharpness
    kIndPhaseInstability,     // wobble of strong output partials around their expected frequency
    kIndGrainArtifacts,       // waveform mismatch at time-domain splices
    kIndStereoIncoherence,    // change of inter-channel correlation
    kNumIndicators
};

inline constexpr std::array<const char*, kNumIndicators> kIndicatorNames {
    "Pitch", "Formants", "Spectral", "Transients", "Phase", "Grains", "Stereo"
};

/** Snapshot published to the interface by the monitor (about 23 times per second at 48 kHz). */
struct MonitorSnapshot
{
    static constexpr int kPoints = 160; // log-frequency display grid, 40 Hz .. gridMaxHz
    float gridMaxHz = 16000.0f;         // min (16 kHz, 0.45 fs)
    std::array<float, kPoints> inputSpectrumDb {}, outputSpectrumDb {};
    std::array<float, kPoints> inputEnvelopeDb {}, outputEnvelopeDb {}, targetEnvelopeDb {};
    std::array<float, 4> inputFormantHz {}, inputFormantConf {}, outputFormantHz {}, outputFormantConf {};
    float inputF0 = 0.0f, inputConfidence = 0.0f, outputF0 = 0.0f, targetF0 = 0.0f, pitchErrorCents = 0.0f;
    float envelopeErrorDb = 0.0f;   // RMS (dB) between target and output envelopes, 150 Hz - 6 kHz, without AUTO LEVEL's gain
    float centroidShiftOct = 0.0f;  // output vs input spectral centroid (octaves)
    float risk = 0.0f;              // Artifact Risk Estimate of the active configuration
    std::array<float, 6> riskParts {}; // shift, confidence, polyphony, transients, formants, noise
    std::array<float, kNumIndicators> indicators {};
    float weightPv = 0.0f, weightPsola = 0.0f, weightGranular = 0.0f;
    float polyphony = 0.0f, unvoiced = 0.0f, transientRate = 0.0f, stereoCorrelationIn = 0.0f, stereoCorrelationOut = 0.0f;
    float autoLevelDb = 0.0f;       // gain applied by AUTO LEVEL
    float breathSwell = 0.0f;       // BREATH PULSE: how far the breath of the input swells once per period (0 .. 0.7), above 3 kHz
    float voiceTrust = 0.0f;        // VOICE PRINT: 0 .. 1, whether the harmonics look like a voice
    int latencySamples = 0;
    int strategies = 0;             // bit field of active ZAIC strategies (see ZiptaProcessor::Strategy)
    int recommendedAlgorithm = 0;   // Assisted mode recommendation (Algorithm enum)
    int recommendedQuality = -1;    // QualityMode suggested for the material, -1 = keep the current one
    float chordShare = 0.0f;        // share of the last ~2 s of sound that holds several notes
    long long serial = 0;
};

} // namespace zygote::pitch
