#pragma once

#include <array>
#include <utility>
#include <vector>

namespace zygote::pitch
{
/** A setting of the three things a transposed voice is a matter of taste in, as offsets from the setting the test began
    with: where the formants are (semitones), spectral tilt (dB per octave), formant contrast (1 = 100 %). */
struct TasteOffset
{
    double formant = 0.0, tilt = 0.0, intensity = 0.0;
    [[nodiscard]] double operator[] (int i) const noexcept { return i == 0 ? formant : (i == 1 ? tilt : intensity); }
};

/** TASTE: finds the setting a listener likes best from a few comparisons (docs/MATHEMATICS.md 9).

    Bayesian ideal point. The listener has one favourite setting t; of two settings the nearer one is liked better, by the
    difference of the distances in just noticeable steps, blurred by the noise of a judgement:
        z = k (|b - t| - |a - t|) / sqrt 2 + n,   n ~ N (0, 1),
    and z falls into one of five classes (much better, better, no difference, ...). The posterior over t and over the
    listener's sensitivity k is kept on a grid, so every step is exact; one answer in 25 may be a slip. The next pair is the
    one whose answer tells most about t: the mutual information between the answer and (t, k) over pairs that lie astride the
    present estimate along nine directions. The result is the posterior mean: contradictory answers leave it where it began. */
class TasteTest
{
public:
    enum class Answer
    {
        MuchA = 0,
        A,
        Same,
        B,
        MuchB
    };
    static constexpr int kQuestions = 8;     // after so many the answer moves little
    static constexpr int kEnough = 5;        // it may be ended from here on

    /** What takes part: an engine that cannot tilt is not asked about it. seed: which of a pair is called A. */
    void start (bool formant = true, bool tilt = true, bool intensity = true, unsigned seed = 1);
    /** The two settings to compare now: (A, B). */
    [[nodiscard]] const std::pair<TasteOffset, TasteOffset>& pair() const noexcept { return now; }
    void answer (Answer a);
    /** Takes the last answer back and asks that question again; false when there is none. */
    bool back();
    [[nodiscard]] int answered() const noexcept { return (int) history.size(); }
    [[nodiscard]] TasteOffset best() const noexcept;
    /** Standard deviation of the posterior, in the units of TasteOffset. */
    [[nodiscard]] TasteOffset uncertainty() const noexcept;

    /** One just noticeable step in each direction, and how far the test may go. */
    static constexpr std::array<double, 3> kStep { 1.6, 1.0, 0.25 }, kRange { 5.0, 2.5, 0.5 };

    /** Probabilities of the five answers for a listener with favourite t and sensitivity k. */
    static std::array<double, 5> likely (const TasteOffset& a, const TasteOffset& b, const TasteOffset& t, double k) noexcept;

private:
    static constexpr std::array<double, 3> kSensitivity { 0.6, 1.2, 2.4 };
    struct Given
    {
        std::pair<TasteOffset, TasteOffset> pair;
        Answer answer;
    };
    void weigh (const Given& g);
    void choose();

    std::vector<TasteOffset> points;   // the grid of t
    std::vector<double> weight, prior; // points x sensitivities, sum 1
    std::vector<Given> history;
    std::pair<TasteOffset, TasteOffset> now;
    std::array<bool, 3> free { true, true, true };
    unsigned order = 1;
};

/** The knobs TASTE turns. */
struct TasteKnobs
{
    double preserve = 1.0, formant = 0.0, tilt = 0.0, intensity = 1.0;
    bool operator== (const TasteKnobs&) const = default;
};

/** The knobs that put a taste into effect. The place of the formants is one thing with two knobs: at a transposition of
    `shift` semitones they lie formant + (1 - preserve) shift semitones from where the voice has them. A place between the
    voice's own and the transposed one is a matter of PRESERVE, which goes on being right when the transposition changes;
    what lies beyond is a matter of FORMANT. onlyFormant: the shift is not one number (LINK, a held note): FORMANT alone. */
[[nodiscard]] TasteKnobs knobsFor (const TasteKnobs& now, double shift, bool onlyFormant, const TasteOffset& taste) noexcept;

/** Loudness of a clip (LUFS, BS.1770: K weighting, 400 ms blocks, gates at -70 LUFS and 10 LU below), -120 for silence. */
[[nodiscard]] double clipLoudness (const float* const* channels, int numChannels, int numSamples, double sampleRate);
} // namespace zygote::pitch
