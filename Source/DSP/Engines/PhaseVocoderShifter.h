#pragma once

#include "DSP/Core/Fft.h"

#include <array>
#include <functional>
#include <vector>

namespace zygote::pitch
{
/** Frequency-domain pitch shifter of the Pitch Transformation Engine (docs/MATHEMATICS.md 3.1).

    STFT with a periodic Hann analysis and synthesis window, N = 2^order, hop H = N / O, no time
    scaling (H_a = H_s). For each frame the reference spectrum (the channel itself, or the mid
    signal when channels are linked) is searched for peaks; every bin belongs to the region of
    influence of one peak (boundaries at the spectral minima between peaks). Each peak p, with
    instantaneous frequency
        w_p = k_p + princarg(phi(k_p) - phi_prev(k_p) - 2 pi k_p H / N) N / (2 pi H)      [bins]
    is moved to r w_p: its region is translated by the integer d_p = round(r w_p) - k_p and rotated
    by the same phase theta_p = psi_p - phi(k_p), where the synthesis phase of the partial
    advances with its new frequency, psi_p = psi_prev + 2 pi r w_p H / N (Laroche & Dolson 1999,
    peak-based pitch shifting with identity phase locking: the phase relations inside a region are
    kept, so the partial stays coherent). Partials are followed between frames by their target
    bin. Shape-invariant harmonic locking (voiced frames with resolved harmonics, f0 given by the
    frame callback): the harmonic peaks move towards psi_h = phi_h + h D, D being the accumulated
    difference between the synthesis and the analysis phase of the least-squares fundamental of the
    frame, so the phase relations between harmonics, hence the waveform of each period, stay those
    of the input. Propagated on their own, the partials' phases kept no relation to each other
    (measured on a source-filter vowel: 60-130 degrees from the input's relations;
    docs/DEVELOPMENT_LOG.md). Transient frames (positive
    spectral flux above the threshold) keep the analysis phases and restart the phase tracks, which
    keeps the attack's vertical phase alignment. Linked channels
    share the peak analysis and receive the same per-region translation and rotation, so their
    phase and level differences, hence the stereo image, are unchanged. With r == 1 the spectrum
    passes untouched (only the per-bin gain is applied), so the path is transparent.
    Latency: N - 1 samples. No allocation after prepare(). */
class PhaseVocoderShifter
{
public:
    static constexpr int kMaxChannels = 2;
    using Complex = RealFft::Complex;

    /** Per-frame information handed to the frame callback (formant processing, analysis). */
    struct FrameView
    {
        const double* refMagnitude;   // N/2 + 1 magnitudes of the reference spectrum
        const double* refFrame;       // the windowed reference frame (time domain, N samples)
        const double* rawRefFrame;    // the unwindowed reference frame
        int numBins;
        double ratio;                 // pitch ratio used for this frame
        double formantRatio;          // formant ratio for this frame (passed through from the caller)
        long long frameEndTime;       // input time of the newest sample of the frame
        bool transient;
        double* gain;                 // N/2 + 1 output gains (pre-filled with 1), written by the callback
        double f0Hz = 0.0;            // written by the callback: fundamental of the frame (0 = unknown)
        double f0Confidence = 0.0;    // written by the callback: its confidence
        double nonHarmonicGainLimit = 0.0; // written by the callback: largest gain of regions whose peak is
                                           // not a harmonic of f0 (0 = no limit)
    };
    using FrameCallback = std::function<void (FrameView&)>;

    void prepare (double sampleRate, int maxOrder, int numChannels);
    /** Selects the active FFT size and overlap (<= the prepared maximum). Resets the state. */
    void configure (int order, int overlap) noexcept;
    void reset() noexcept;

    void setLinked (bool linkedChannels) noexcept { linked = linkedChannels; }
    void setTransientSensitivity (double s) noexcept { transientSensitivity = s; }
    /** Share of the unshifted spectrum kept in transient frames (attack preservation), 0..1. */
    void setTransientBlend (double b) noexcept { transientBlend = b; }
    /** Shape-invariant harmonic phase locking in voiced frames (default on). */
    void setHarmonicLocking (bool on) noexcept { harmonicLocking = on; }
    /** Per-frame gain/analysis hook (called on the audio thread; must not allocate). */
    void setFrameCallback (FrameCallback cb) { frameCallback = std::move (cb); }

    /** Processes numSamples per channel; ratio and formant ratio are sampled at frame boundaries. */
    void process (const double* const* in, double* const* out, int numChannels, int numSamples,
                  const double* ratioPerSample, const double* formantRatioPerSample = nullptr) noexcept;

    [[nodiscard]] int latency() const noexcept { return n - 1; }
    [[nodiscard]] int fftSize() const noexcept { return n; }
    [[nodiscard]] int hop() const noexcept { return hopSize; }
    [[nodiscard]] bool lastFrameWasTransient() const noexcept { return lastTransient; }
    [[nodiscard]] int lastPeakCount() const noexcept { return (int) peakCount; }

private:
    struct Peak
    {
        int bin = 0;          // analysis bin
        int lo = 0, hi = 0;   // region of influence [lo, hi]
        int target = 0;       // target bin after shifting
        double psi = 0.0;     // synthesis phase at the target
        double w = 0.0;       // instantaneous frequency (bins)
        bool harmonic = false; // within 0.2 f0 of a harmonic of the frame's f0
    };

    void processFrame (int numChannels, double ratio, double formantRatio) noexcept;
    bool detectTransient() noexcept;

    double fs = 48000.0;
    int maxN = 0, n = 0, hopSize = 0, overlapFactor = 4, preparedChannels = 1;
    bool linked = true, harmonicLocking = true;
    double frameF0 = 0.0, frameF0Confidence = 0.0;
    double lockPhase = 0.0; // D of the harmonic locking (wrapped)
    double prevLockW0 = 0.0; // least-squares fundamental of the previous frame (bins; 0 = none)
    bool wasLocked = false;
    double nonHarmonicLimit = 0.0;
    double transientSensitivity = 0.5, transientBlend = 0.0;
    double olaGain = 1.0;

    std::array<RealFft, 16> ffts; // index = order
    std::vector<double> window;
    std::array<std::vector<double>, kMaxChannels> inRing, outAcc, frame;
    std::array<std::vector<Complex>, kMaxChannels> spectrum, outSpectrum;
    std::vector<Complex> refSpectrum;
    std::vector<double> refMag, refPhase, prevRefPhase, prevRefLogMag, refLogMag, gain, refFrameRaw, refFrameWin;
    std::vector<Peak> peaks, prevPeaks;
    std::size_t peakCount = 0, prevPeakCount = 0;
    std::vector<double> timeBuffer;
    long long sampleIndex = 0;
    int writePos = 0;
    bool hasPrevious = false, lastTransient = false;
    double fluxMean = 0.0;
    FrameCallback frameCallback;
};

} // namespace zygote::pitch
