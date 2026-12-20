#pragma once

#include "DSP/Core/Fft.h"

#include <array>
#include <vector>

namespace zygote::pitch
{
/** Fundamental-frequency estimator of the Source Characterization Engine (docs/MATHEMATICS.md 2.1).

    YIN (de Cheveigne & Kawahara 2002) with the difference function computed through FFT
    cross-correlation:
        d(tau)  = e_0 + e_tau - 2 r(tau),  r(tau) = sum_{j<W} x_j x_{j+tau},  e_tau = sum_{j<W} x_{j+tau}^2
        d'(tau) = d(tau) tau / sum_{j=1..tau} d(j)                       (cumulative mean normalised)
    the first dip of d' below the absolute threshold (0.15), followed to its local minimum, refined by
    parabolic interpolation. W = tau_max = fs / f_min. The frame is the latest 2 W samples, so the
    estimate refers to the instant W samples before the newest one.
    Confidence = 1 - d'(tau*) (periodicity); voiced if d'(tau*) < 0.3 and the frame is not silent.
    A 3-frame median in log frequency removes isolated octave jumps. Deterministic, no allocation
    after prepare(). */
class PitchTracker
{
public:
    struct Estimate
    {
        double f0Hz = 0.0;          // 0 when unvoiced
        double confidence = 0.0;    // 0..1
        double aperiodicity = 1.0;  // d'(tau*)
        double rmsDb = -120.0;
        bool voiced = false;
    };

    void prepare (double sampleRate, double minF0Hz = 50.0, double maxF0Hz = 2000.0);
    void reset() noexcept;

    /** frame: frameLength() consecutive samples, the newest last. */
    Estimate analyse (const double* frame) noexcept;

    [[nodiscard]] int frameLength() const noexcept { return 2 * window; }
    /** Delay between the newest sample and the instant the estimate describes. */
    [[nodiscard]] int analysisDelay() const noexcept { return window; }
    [[nodiscard]] const Estimate& last() const noexcept { return smoothed; }

    static constexpr double kThreshold = 0.15;

private:
    double fs = 48000.0;
    int window = 0, minLag = 2, maxLag = 0;
    RealFft fft;
    std::vector<double> bufA, bufB, corr, energyPrefix, cmnd;
    std::vector<RealFft::Complex> specA, specB;
    std::array<double, 3> history {};
    int historyCount = 0;
    Estimate smoothed;
};

} // namespace zygote::pitch
