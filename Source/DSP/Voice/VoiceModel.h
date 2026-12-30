#pragma once

#include <array>
#include <vector>

namespace zygote::pitch
{
/** What a voice has between its harmonics (docs/MATHEMATICS.md 4.9).

    A transposed voice is rebuilt from the envelope of the sung note, which only its harmonics show: an octave down every
    second new harmonic falls half-way between two of them. The voice model knows what envelopes of voices look like: a
    mixture of factor analysers on a mel grid,
        y_h = gain + mu_k (h f0) + L_k (h f0) z + e,   z ~ N (0, I),  e ~ N (0, psi_k (h f0)),   k = 1 .. 25 shapes,
    learned from VocalSet with closed-form EM steps (Analysis/Python/voice_model.py). Given the levels of the harmonics, the
    expected curve follows from Bayes' rule, exactly. A print moves the means mu_k to one singer, in closed form too. */
struct VoicePrint
{
    static constexpr int kShapes = 25, kFactors = 6, kNodes = 96;

    bool learned = false;                         // false: the general voice, every shift 0
    std::array<float, kShapes * kNodes> shift {}; // mu_k of this singer minus the general one (dB)
    float seconds = 0.0f;                         // sung sound it was learned from
    float lowHz = 0.0f, highHz = 0.0f;            // and its pitch range

    bool operator== (const VoicePrint&) const = default;
};

/** Reads one voice as it goes by. No allocation after construction; the tables are shared by every reader. */
class VoiceReader
{
public:
    static constexpr int kMaxHarmonics = 192;

    VoiceReader();
    /** A new voice begins: what the last one sang is forgotten, the print stays. */
    void reset() noexcept;
    void setPrint (const VoicePrint& print) noexcept;

    /** Levels (natural log) of harmonics 1 .. count of a frame, `seconds` after the last one. */
    void read (const double* level, int count, double f0Hz, double seconds) noexcept;
    /** The expected envelope at a frequency, natural log, up to a constant (the gain of the frame). */
    [[nodiscard]] double at (double hz) const noexcept;
    /** 0 .. 1: whether the harmonics fit any voice; other instruments and misread pitches do not. */
    [[nodiscard]] double trust() const noexcept { return trusted; }
    /** Mean squared misfit of the last frame in units of its expected value (about 1 for a voice). */
    [[nodiscard]] double misfit() const noexcept { return lastMisfit; }

private:
    std::array<float, VoicePrint::kShapes * VoicePrint::kNodes> mean {}; // dB, print included
    std::array<double, VoicePrint::kShapes> share {};                    // of the shapes, after the last frame
    std::array<double, VoicePrint::kNodes> curve {};                     // dB
    double trusted = 0.0, lastMisfit = 0.0;
    bool fresh = true;
};

/** Learns a print from the harmonics of a few sung vowels (ten seconds are enough). Not for the audio thread. */
class VoiceLearner
{
public:
    /** One frame; `seconds` since the previous one of the same recording. */
    void add (const double* level, int count, double f0Hz, double seconds);
    [[nodiscard]] double secondsHeard() const noexcept { return heard; }
    [[nodiscard]] int frames() const noexcept { return (int) pitches.size(); }
    /** The print, or one that is not `learned` when there is too little to learn from (kLeastSeconds). */
    [[nodiscard]] VoicePrint learn() const;

    static constexpr double kLeastSeconds = 3.0;

private:
    std::vector<double> weight, level_; // frames x nodes: harmonics that fell on a node, their mean level (dB)
    std::vector<double> pitches, spacing;
    double heard = 0.0;
};

/** The node grid (tests and display). */
[[nodiscard]] double voiceNodeHz (int node) noexcept;
} // namespace zygote::pitch
