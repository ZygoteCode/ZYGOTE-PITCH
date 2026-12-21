#pragma once

#include "DSP/Core/Fft.h"

#include <array>
#include <vector>

namespace zygote::pitch
{
/** Fundamental-frequency estimator of the Source Characterization Engine (docs/MATHEMATICS.md 2.1).

    Difference function and cumulative-mean normalisation as in YIN (de Cheveigne & Kawahara 2002),
    computed through FFT cross-correlation:
        d(tau)  = e_0 + e_tau - 2 r(tau),  r(tau) = sum_{j<W} x_j x_{j+tau},  e_tau = sum_{j<W} x_{j+tau}^2
        d'(tau) = d(tau) tau / sum_{j=1..tau} d(j)
    W = tau_max = fs / f_min; the frame is the latest 2 W samples, so an estimate describes the instant W
    samples before the newest one.

    Probabilistic mode (default), after pYIN (Mauch & Dixon 2014), run causally:
      1. Candidates: the first 8 local minima of d' by lag plus the 8 deepest of the others, parabolically
         refined, each mapped through the multiple check (a dip at k tau, k = 2..4, at least twice as deep
         and 0.04 lower, replaces tau). Keeping only the deepest lost the true period of a clean high
         voice, whose 17 multiples all have d' near 0.
      2. Candidate probabilities: for 100 thresholds s = 0.01..1.00 weighted by a Beta(2, 34/3) prior
         (mean 0.15), the first candidate below s takes the threshold's weight; with none below s, the
         global minimum takes p_a = 0.01 of it. The remaining mass is "unvoiced".
      2b. Octave decision: the joint mass of a candidate and of the one at twice its lag is shared by the ratio of
         the two dips, by the odd against the even harmonics of the lower one (Hann spectrum of the frame, square
         root of the magnitudes, up to 2 kHz) and by the running register of the voice. On PTDB-TUG speech it
         removes almost half of the octave errors.
      3. Hidden Markov model over 20-cent pitch bins (f_min..f_max) x {voiced, unvoiced}, filtered
         forward (no look-ahead, so no added latency): pitch moves at most 2.5 semitones per call
         (triangular kernel) plus a 0.5 % uniform jump term for leaps; voicing stays with 0.99.
      4. Output: P(voiced); f0 of the candidate nearest the most probable voiced bin; voiced when
         P(voiced) > 0.5 and such a candidate exists; confidence = P(voiced) (1 - d'(candidate)).
    Classic mode: YIN's absolute threshold (0.15), the multiple check and a 3-frame median.
    Deterministic, no allocation after prepare(). */
class PitchTracker
{
public:
    struct Estimate
    {
        double f0Hz = 0.0;              // 0 when unvoiced
        double candidateF0Hz = 0.0;     // f0 of the selected candidate, also when unvoiced (0 = none)
        double confidence = 0.0;        // 0..1
        double aperiodicity = 1.0;      // d' of the selected candidate
        double voicedProbability = 0.0; // P(voiced) of the tracker (classic mode: 1 - d' when voiced, else 0)
        double rmsDb = -120.0;
        bool voiced = false;
        bool periodDoubled = false;     // the multiple check chose 2 tau (subharmonic / alternating periods)
    };

    enum class Mode
    {
        Probabilistic,
        Classic
    };

    void prepare (double sampleRate, double minF0Hz = 50.0, double maxF0Hz = 2000.0);
    void reset() noexcept;
    void setMode (Mode m) noexcept { mode = m; }

    /** frame: frameLength() consecutive samples, the newest last. Successive calls are treated as
        successive hops by the probabilistic tracker. */
    Estimate analyse (const double* frame) noexcept;

    [[nodiscard]] int frameLength() const noexcept { return 2 * window; }
    /** Delay between the newest sample and the instant the estimate describes. */
    [[nodiscard]] int analysisDelay() const noexcept { return window; }
    [[nodiscard]] const Estimate& last() const noexcept { return smoothed; }

    static constexpr double kThreshold = 0.15;
    static constexpr int kMaxCandidates = 16;

private:
    struct Candidate
    {
        double tau = 0.0;   // refined lag
        double value = 1.0; // d' at the minimum
        int lag = 0;        // integer lag of the minimum
        int target = 0;     // index after the multiple check
        double mass = 0.0;  // probability
    };

    int multipleOf (int index, int count) const noexcept;
    [[nodiscard]] double oddToEven (double hz) const noexcept;
    Estimate classic (Estimate e) noexcept;
    Estimate probabilistic (Estimate e, bool silent) noexcept;

    double fs = 48000.0, minF0 = 50.0;
    int window = 0, minLag = 2, maxLag = 0;
    Mode mode = Mode::Probabilistic;
    RealFft fft;
    std::vector<double> bufA, bufB, corr, energyPrefix, cmnd;
    std::vector<RealFft::Complex> specA, specB;
    std::array<double, 3> history {};
    int historyCount = 0;
    Estimate smoothed;

    // Probabilistic tracker.
    std::array<Candidate, kMaxCandidates> cand {};
    std::vector<int> minima; // every local minimum of the frame (lags), allocated in prepare()
    std::array<double, 100> thresholdWeight {};
    int bins = 0;
    std::vector<double> alphaV, alphaU, emitV, scratchV, scratchU; // forward probabilities, emissions
    bool started = false;

    // Octave decision.
    RealFft spectrumFft;
    std::vector<double> spectrumFrame, hann, compressed; // Hann window; square root of the magnitudes up to 2.1 kHz
    std::vector<RealFft::Complex> spectrum;
    double registerLog2 = 0.0; // running register of the voice
    int registerCount = 0;
};

} // namespace zygote::pitch
