#pragma once

#include "DSP/Analysis/SpectralEnvelope.h"

#include <array>
#include <vector>

namespace zygote::pitch
{
/** User-facing formant and identity settings (natural units). */
struct FormantSettings
{
    double formantRatio = 1.0;      // alpha = 2^(formant semitones / 12)
    double preserve = 1.0;          // p: 1 keeps the source envelope through pitch shifts, 0 = it follows the pitch
    double tiltDbPerOctave = 0.0;   // spectral tilt added to the target envelope (around 1 kHz)
    double intensity = 1.0;         // gamma: formant contrast (0 flat, 1 unchanged, 2 exaggerated)
    double smoothness = 0.3;        // temporal smoothing of the envelope, 0..1 (0..40 ms)
    double maxCorrectionDb = 24.0;  // regularisation: largest envelope correction per bin
    double preserveConsonants = 1.0;
    double preserveBreath = 1.0;
    double preserveBrightness = 0.0;
    std::array<double, 4> shiftSemitones {}; // individual F1..F4 moves
    std::array<double, 4> gainDb {};          // individual F1..F4 level changes
};

/** Per-frame source description supplied by the Source Characterization Engine. */
struct FrameSource
{
    double f0Hz = 0.0;
    double voicedConfidence = 0.0;
    double candidateF0Hz = 0.0;        // tracker candidate, also for frames not called voiced
    bool voiceLike = false;            // not voiced but periodic at voice level (fry, lip trill)
    double pitchSpreadCents = 0.0;     // standard deviation of the pitch over ~300 ms (vibrato, glides)
    double levelDb = -120.0;           // frame level
    double voicedReferenceDb = -120.0; // recent level of voiced frames (for breath detection)
    bool transient = false;
    double tonality = 0.0;             // 0 .. 1: steady partials of several notes
};

/** Formant Preservation + Formant Transformation + the envelope part of Identity Preservation
    (docs/MATHEMATICS.md 4.4-4.6). For each frame, with the source envelope E (true envelope, natural
    log, temporally smoothed) and the frame's pitch ratio r:
        log2 alpha_f = (1 - k_orig) [log2 alpha + (1 - p) log2 r]      net envelope scaling
        E_t(f)  = E(M(f)),  M = piecewise-linear map through (alpha_f beta_i F_i -> F_i)  (F1..F4 moves)
        E_t    <- E_m + gamma (E_t - E_m) + tilt + sum_i g_i bump_i + brightness compensation
        G(f)    = clamp(E_t(f) - E(f / r), +-G_max)                    correction of the shifted spectrum
    E(f / r) is the envelope the shifted spectrum carries (its partials moved by r with their
    magnitudes). k_orig is the weight of the "keep the original envelope" request for unvoiced
    frames: consonants (preserve consonants) and low-level unvoiced frames (preserve breath).
    With alpha = 1, p = 1, r = 1 and neutral settings G = 0 exactly. No allocation after prepare(). */
class FormantProcessor
{
public:
    void prepare (int maxOrder, double sampleRate);
    /** Active FFT order and analysis frame rate (frames per second). */
    void configure (int order, double framesPerSecond);
    void reset() noexcept;

    /** magnitude: N/2 + 1 values; multiplies the per-bin gains into gain[]. The frame's formant map and tone
        (sourceMap(), tone()) let an engine that knows the harmonics rebuild them from the envelope instead. */
    void process (const double* magnitude, double ratio, const FrameSource& source, const FormantSettings& s,
                  double* gain) noexcept;

    [[nodiscard]] const std::vector<double>& sourceEnvelope() const noexcept { return env; }
    [[nodiscard]] const std::vector<double>& targetEnvelope() const noexcept { return target; }
    [[nodiscard]] const FormantEstimator::Set& formants() const noexcept { return tracker.current(); }
    /** M: for every output bin the source bin whose envelope belongs there. */
    [[nodiscard]] const std::vector<double>& sourceMap() const noexcept { return mapSrc; }
    /** What intensity, formant gains, tilt and brightness add to E (M (f)), natural log. */
    [[nodiscard]] const std::vector<double>& tone() const noexcept { return toneLog; }
    /** The formants move exactly with the pitch: every partial keeps its own level. */
    [[nodiscard]] bool followsPitch() const noexcept { return follows; }
    [[nodiscard]] double flatness() const noexcept { return lastFlatness; }
    [[nodiscard]] double unvoicedWeight() const noexcept { return lastUnvoiced; }
    [[nodiscard]] double keepOriginalWeight() const noexcept { return lastKeepOriginal; }
    [[nodiscard]] double effectiveFormantRatio() const noexcept { return lastAlpha; }
    [[nodiscard]] double lastCorrectionClipFraction() const noexcept { return clipFraction; }
    [[nodiscard]] int numBins() const noexcept { return bins; }

private:
    [[nodiscard]] double interp (const std::vector<double>& e, double bin) const noexcept;

    double fs = 48000.0, framesPerSec = 100.0;
    int order = 11, bins = 1025;
    std::array<SpectralEnvelope, 16> envelopes;
    std::array<FormantEstimator, 16> estimators;
    FormantTracker tracker;
    std::vector<double> logMag, power, env, rawEnv, harmEnv, target, smoothTmp, mapSrc, toneLog;
    bool hasPrevious = false, follows = false;
    int frameCounter = 0;
    double lastFlatness = 0.0, lastUnvoiced = 0.0, lastKeepOriginal = 0.0, lastAlpha = 1.0, clipFraction = 0.0;
};

} // namespace zygote::pitch
