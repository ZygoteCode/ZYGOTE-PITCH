#pragma once

#include "DSP/Core/Fft.h"

#include <array>
#include <complex>
#include <vector>

namespace zygote::pitch
{
/** Spectral-envelope estimator of the Formant Preservation Engine (docs/MATHEMATICS.md 4.1).

    Cepstral smoothing of the natural-log magnitude spectrum L(k):
        c = IDFT{L},  c_q[n] = c[n] h_q[n] (half-Hamming low-quefrency lifter),  V = DFT{c_q}
    and the "true envelope" iteration (Imai & Abe 1979; Robel & Rodet 2005):
        A_0 = L;  V_i = smooth_q(A_{i-1});  A_i = max(A_{i-1}, V_i)
    stopped after a fixed number of iterations (deterministic cost) or when
    max_k (A_i - V_i) < 2 dB. The envelope rests on the harmonic peaks instead of the mean of
    peaks and valleys. The half-Hamming lifter ends at L = 0.85 fs / f0 for voiced frames, just
    below the first rahmonic at T0 = fs / f0 (a lifter "almost one period" long; research notes,
    formant_envelope_methods.md section 2): its weight is 0.55 at the harmonic-sampling limit
    fs / (2 f0) and zero before T0, so the envelope cannot follow the valleys between harmonics.
    Lifter comparison on synthetic /a/ and /i/ at f0 110-230 Hz (docs/DEVELOPMENT_LOG.md):
    RMS error at the harmonics 0.8-2.2 dB with at most 0.6 dB of inter-harmonic ripple, against
    1.8-4.0 dB for a lifter ending at fs / (2 f0) and 2-5 dB of ripple for a rectangular one.
    With the iteration start below, the test vowel /a/ measures 1.3 dB (f0 110 Hz) and 2.4 dB
    (220 Hz) RMS with 0.4-0.7 dB of ripple. Unvoiced, polyphonic or low-confidence frames use the
    coarse L = 0.85 fs / 1000 Hz, where a fine envelope would follow noise fluctuations.
    All buffers are allocated in prepare(); estimate() is allocation-free. */
class SpectralEnvelope
{
public:
    void prepare (int fftOrder, double sampleRate);

    /** logMag, envelope: N/2 + 1 values (natural log of magnitude). */
    void estimate (const double* logMag, double f0Hz, double* envelope, int maxIterations = 6) noexcept;
    /** Initialisation and floor of the iteration (exposed for the measurements in the tests):
        maxFilter: start from the running maximum of L over one harmonic spacing instead of L;
        floorDb: the log spectrum is floored this far below its maximum before smoothing. */
    void setIterationStart (bool maxFilter, double floorDb) noexcept { useMaxFilter = maxFilter; floorDecibels = floorDb; }
    /** Envelope through the harmonic peaks, for sparse harmonics (high voices, falsetto): the log
        magnitude of each harmonic h f0 (maximum within +-0.3 f0, parabolically refined) joined by
        straight lines; constant below the first and beyond the last harmonic. Exact at the
        harmonics, where the true envelope's lifter (0.85 fs / f0) cannot follow level changes from
        one harmonic to the next once the harmonics are few. */
    void estimateHarmonic (const double* logMag, double f0Hz, double* envelope) noexcept;
    /** One cepstral smoothing pass with lifter order q (at most N / 4). */
    void smooth (const double* logSpectrum, int q, double* out) noexcept;

    [[nodiscard]] int lifterFor (double f0Hz) const noexcept;
    [[nodiscard]] int numBins() const noexcept { return length / 2 + 1; }
    [[nodiscard]] int lastIterations() const noexcept { return iterationsUsed; }

    static constexpr double kConvergenceNepers = 0.2302585 ; // 2 dB in natural-log magnitude units

private:
    void cosineTransform (const double* x, int last, int top, double* out) noexcept;

    double fs = 48000.0;
    int length = 0;                      // N
    RealFft fft;                         // N / 2 points: see cosineTransform()
    std::vector<RealFft::Complex> spec;
    std::vector<double> cep, folded, sines, current, padded, prefixMax, suffixMax, harmonicPos, harmonicLevel;
    std::vector<double> lifter; // half-Hamming lifter of the last q, quefrencies 0..q (the same values, computed once)
    int lifterQ = -1;
    int iterationsUsed = 0;
    bool useMaxFilter = true;
    double floorDecibels = 90.0;
};

/** LPC formant estimator (docs/MATHEMATICS.md 4.2). The frame's power spectrum P(k), restricted to
    0..f_c (f_c = 5.5 kHz) and pre-emphasised, gives the autocorrelation of the band-limited signal
    as the cosine transform R(tau) = sum_k P(k) cos(pi k tau / K_c); Levinson-Durbin gives the
    all-pole model 1/A(z) of order p = 10 (five formants at the band rate 11 kHz, as Praat's
    default; lag-windowed, white-noise corrected).
    Measured choice (docs/DEVELOPMENT_LOG.md): on synthetic male /a/ and /i/ and female /a/ at
    f0 110-400 Hz, LPC-10 on the power spectrum kept F1-F3 within 15 % everywhere. Fitting the true
    envelope instead ("TE-LPC", proposed for high voices) did worse with this envelope: F1 of /i/ off
    by up to 45 % at 230 Hz and F3 lost at 350-400 Hz; orders 12 and 14 added spurious poles.

    Formants are the complex roots z = r e^{j theta} of A(z) (Durand-Kerner iteration, warm-started
    from the previous frame, allocation-free): F = theta f_c / pi and B = -ln(r) 2 f_c / pi at the
    band-limited rate 2 f_c (the pole-to-formant mapping Praat uses). Roots find formants that are
    shoulders of a neighbour rather than local maxima of |1/A| (F2 of a back vowel close to F1),
    which peak picking misses. Kept: 90 Hz < F < f_c - 100 Hz and B < 800 Hz; confidence falls with
    the bandwidth (200 -> 800 Hz) and with the level 25 -> 45 dB below the envelope maximum. */
class FormantEstimator
{
public:
    struct Formant
    {
        double frequencyHz = 0.0;
        double bandwidthHz = 0.0;
        double levelDb = -120.0;
        double confidence = 0.0;
    };
    static constexpr int kMaxFormants = 4;
    static constexpr int kMaxOrder = 24;
    using Set = std::array<Formant, kMaxFormants>;

    void prepare (int fftOrder, double sampleRate, double cutoffHz = 5500.0, int order = 10);

    /** power: N/2 + 1 power values. Returns up to 4 formants, ordered by frequency. */
    Set estimate (const double* power) noexcept;
    /** The all-pole envelope (dB) on the band 0..f_c of the last estimate (for display). */
    [[nodiscard]] const std::vector<double>& envelopeDb() const noexcept { return envDb; }
    [[nodiscard]] int bandBins() const noexcept { return kc; }
    /** Whether the last root solve converged (false: the formants of that frame are empty). */
    [[nodiscard]] bool lastSolveConverged() const noexcept { return rootsValid; }

private:
    bool solveRoots() noexcept;

    double fs = 48000.0, fc = 5500.0;
    int n = 0, kc = 0, p = 14;
    std::array<std::complex<double>, kMaxOrder> roots {};
    bool rootsValid = false;
    std::vector<double> autocorr, lpc, tmp, lagWindow, preEmphasis, envDb;
    std::vector<std::vector<double>> cosTable, sinTable; // (p + 1) x (kc + 1)
};

/** Formant trajectories with continuity (docs/MATHEMATICS.md 4.3): each new estimate is matched to
    one previous trajectory, the nearest in log frequency; matched values are smoothed (tau 15 ms per frame rate),
    jumps of more than a third of an octave are accepted only after two consistent frames, and the
    confidence decays when a formant is not seen. */
class FormantTracker
{
public:
    void prepare (double framesPerSecond);
    void reset() noexcept;
    const FormantEstimator::Set& update (const FormantEstimator::Set& estimate, bool voiced) noexcept;
    [[nodiscard]] const FormantEstimator::Set& current() const noexcept { return tracks; }

private:
    double a = 0.0, decay = 0.0;
    FormantEstimator::Set tracks {};
    std::array<int, FormantEstimator::kMaxFormants> pendingJump {};
};

} // namespace zygote::pitch
