#include "DSP/Engines/PhaseVocoderShifter.h"

#include "DSP/Core/MathUtils.h"
#include "DSP/Core/Window.h"

#include <algorithm>

namespace zygote::pitch
{
void PhaseVocoderShifter::prepare (double sampleRate, int maxOrder, int numChannels)
{
    fs = sampleRate;
    maxN = 1 << maxOrder;
    preparedChannels = std::clamp (numChannels, 1, kMaxChannels);
    for (int o = 8; o <= maxOrder && o < (int) ffts.size(); ++o)
        ffts[(std::size_t) o].prepare (o);
    const int maxBins = maxN / 2 + 1;
    for (int c = 0; c < kMaxChannels; ++c)
    {
        inRing[(std::size_t) c].assign ((std::size_t) maxN, 0.0);
        outAcc[(std::size_t) c].assign ((std::size_t) maxN, 0.0);
        frame[(std::size_t) c].assign ((std::size_t) maxN, 0.0);
        spectrum[(std::size_t) c].assign ((std::size_t) maxBins, {});
        outSpectrum[(std::size_t) c].assign ((std::size_t) maxBins, {});
    }
    refSpectrum.assign ((std::size_t) maxBins, {});
    for (auto* v : { &refMag, &refPhase, &prevRefPhase, &prevRefLogMag, &refLogMag, &gain })
        v->assign ((std::size_t) maxBins, 0.0);
    refFrameRaw.assign ((std::size_t) maxN, 0.0);
    refFrameWin.assign ((std::size_t) maxN, 0.0);
    timeBuffer.assign ((std::size_t) maxN, 0.0);
    peaks.assign ((std::size_t) maxBins, {});
    prevPeaks.assign ((std::size_t) maxBins, {});
    window.reserve ((std::size_t) maxN);
    configure (std::min (maxOrder, 11), 4);
}

void PhaseVocoderShifter::configure (int order, int overlap) noexcept
{
    n = std::min (1 << order, maxN);
    overlapFactor = std::clamp (overlap, 2, 16);
    hopSize = std::max (1, n / overlapFactor);
    window.resize ((std::size_t) n); // within the reserved capacity: no allocation
    for (int i = 0; i < n; ++i)
        window[(std::size_t) i] = 0.5 - 0.5 * std::cos (kTwoPi * i / n);
    olaGain = overlapAddNormalisation (window, window, hopSize);
    reset();
}

void PhaseVocoderShifter::reset() noexcept
{
    for (int c = 0; c < kMaxChannels; ++c)
    {
        std::fill (inRing[(std::size_t) c].begin(), inRing[(std::size_t) c].end(), 0.0);
        std::fill (outAcc[(std::size_t) c].begin(), outAcc[(std::size_t) c].end(), 0.0);
    }
    std::fill (prevRefPhase.begin(), prevRefPhase.end(), 0.0);
    std::fill (prevRefLogMag.begin(), prevRefLogMag.end(), -120.0);
    peakCount = prevPeakCount = 0;
    sampleIndex = 0;
    writePos = 0;
    hasPrevious = false;
    lastTransient = false;
    fluxMean = 0.0;
}

void PhaseVocoderShifter::process (const double* const* in, double* const* out, int numChannels, int numSamples,
                                   const double* ratioPerSample, const double* formantRatioPerSample) noexcept
{
    const int channels = std::clamp (numChannels, 1, preparedChannels);
    for (int i = 0; i < numSamples; ++i)
    {
        for (int c = 0; c < channels; ++c)
            inRing[(std::size_t) c][(std::size_t) writePos] = in[c][i];
        writePos = (writePos + 1 == n) ? 0 : writePos + 1;
        ++sampleIndex;
        if (sampleIndex % hopSize == 0)
            processFrame (channels, ratioPerSample != nullptr ? ratioPerSample[i] : 1.0,
                          formantRatioPerSample != nullptr ? formantRatioPerSample[i] : 1.0);
        for (int c = 0; c < channels; ++c)
        {
            auto& acc = outAcc[(std::size_t) c];
            out[c][i] = acc[(std::size_t) writePos];
            acc[(std::size_t) writePos] = 0.0;
        }
    }
}

bool PhaseVocoderShifter::detectTransient() noexcept
{
    // Mean positive rise (dB) of the log magnitude above 1 kHz, over bins within 60 dB of the
    // maximum of the whole frame; compared with an absolute threshold and with the running mean of
    // the flux. The 60 dB gate refers to the whole spectrum: referred to the maximum above 1 kHz it
    // admitted pure window leakage when a frame has no content there (a low tone), whose level
    // swings by many dB from frame to frame with the partial's phase; 24 % of the frames of a steady
    // 220 Hz tone were taken as transients and their phases restarted, which split the shifted
    // partial into components spaced by a few hertz (docs/DEVELOPMENT_LOG.md).
    const int bins = n / 2 + 1;
    const int k0 = std::max (1, (int) (1000.0 / fs * n));
    double maxDb = -240.0, fullMaxDb = -240.0;
    for (int k = 1; k < bins; ++k)
    {
        fullMaxDb = std::max (fullMaxDb, refLogMag[(std::size_t) k]);
        if (k >= k0)
            maxDb = std::max (maxDb, refLogMag[(std::size_t) k]);
    }
    double rise = 0.0;
    int count = 0;
    for (int k = k0; k < bins; ++k)
    {
        if (refLogMag[(std::size_t) k] < fullMaxDb - 60.0)
            continue;
        rise += std::max (0.0, refLogMag[(std::size_t) k] - prevRefLogMag[(std::size_t) k]);
        ++count;
    }
    const double flux = count >= 4 ? rise / count : 0.0;
    const double absolute = 9.0 - 6.0 * clamp01 (transientSensitivity); // 9 dB .. 3 dB
    const bool t = hasPrevious && flux > absolute && flux > 2.5 * fluxMean && maxDb > -90.0;
    if (! t)
        fluxMean = 0.9 * fluxMean + 0.1 * flux;
    return t;
}

void PhaseVocoderShifter::processFrame (int channels, double ratio, double formantRatio) noexcept
{
    auto& fft = ffts[(std::size_t) std::lround (std::log2 ((double) n))];
    const int bins = n / 2 + 1;

    // 1. Frames, windowing, spectra; reference = mean of the linked channels.
    //    Zero-phase framing: the windowed frame is rotated by N/2 before the transform, so every
    //    phase refers to the frame centre. A region moved by an integer number of bins carries a
    //    frequency error of up to one bin within the frame; referred to the frame start it became a
    //    phase error of up to pi at the centre, constant for a steady partial but changing from frame
    //    to frame under vibrato, and overlapping frames cancelled (measured: -3 to -6 dB with a 5 Hz
    //    vibrato at N = 4096; docs/DEVELOPMENT_LOG.md). Referred to the centre the error is zero where
    //    the window is largest. Phase differences per bin (instantaneous frequency) are unchanged.
    const int half = n / 2, mask = n - 1;
    for (int c = 0; c < channels; ++c)
    {
        const auto& ring = inRing[(std::size_t) c];
        auto& f = frame[(std::size_t) c];
        for (int i = 0; i < n; ++i)
        {
            const int idx = writePos + i < n ? writePos + i : writePos + i - n;
            f[(std::size_t) ((i + half) & mask)] = ring[(std::size_t) idx] * window[(std::size_t) i];
        }
        fft.forward (f.data(), spectrum[(std::size_t) c].data());
    }
    const double inv = 1.0 / channels;
    for (int i = 0; i < n; ++i)
    {
        double raw = 0.0;
        for (int c = 0; c < channels; ++c)
        {
            const int idx = writePos + i < n ? writePos + i : writePos + i - n;
            raw += inRing[(std::size_t) c][(std::size_t) idx];
        }
        refFrameRaw[(std::size_t) i] = raw * inv;
        refFrameWin[(std::size_t) i] = raw * inv * window[(std::size_t) i];
    }
    for (int k = 0; k < bins; ++k)
    {
        Complex s {};
        for (int c = 0; c < channels; ++c)
            s += spectrum[(std::size_t) c][(std::size_t) k];
        s *= inv;
        refSpectrum[(std::size_t) k] = s;
        const double m = std::abs (s);
        refMag[(std::size_t) k] = m;
        refPhase[(std::size_t) k] = std::arg (s);
        refLogMag[(std::size_t) k] = 20.0 * std::log10 (m + 1.0e-12);
    }

    lastTransient = detectTransient();

    // 2. Per-bin output gain (formant processing and analysis hooks).
    std::fill (gain.begin(), gain.begin() + bins, 1.0);
    frameF0 = frameF0Confidence = 0.0;
    if (frameCallback)
    {
        FrameView view { refMag.data(), refFrameWin.data(), refFrameRaw.data(), bins, ratio, formantRatio,
                         sampleIndex - 1, lastTransient, gain.data() };
        frameCallback (view);
        frameF0 = view.f0Hz;
        frameF0Confidence = view.f0Confidence;
    }

    // The gain is read per region of influence, at the region's target (peak) bin, and applied to
    // the whole region, as the region is the unit the peak-based shifter moves: a sinusoid's main
    // lobe and sidelobes are scaled together. Scaling the bins of one region differently would
    // change the shape of the analysis window around the sinusoid (an amplitude modulation within
    // the frame). For smooth envelopes the two differ little; noise-like spectra have small
    // regions, so the correction stays fine-grained there.
    bool unityGain = true;
    for (int k = 0; k < bins && unityGain; ++k)
        unityGain = gain[(std::size_t) k] == 1.0;
    const bool identity = std::abs (ratio - 1.0) < 1.0e-9;
    if (identity && unityGain)
    {
        for (int c = 0; c < channels; ++c)
            std::copy (spectrum[(std::size_t) c].begin(), spectrum[(std::size_t) c].begin() + bins, outSpectrum[(std::size_t) c].begin());
        prevPeakCount = 0; // a later shift restarts its phase tracks from the analysis phases
    }
    else
    {
        // 3. Peaks of the reference spectrum and their regions of influence.
        double maxMag = 0.0;
        for (int k = 0; k < bins; ++k)
            maxMag = std::max (maxMag, refMag[(std::size_t) k]);
        const double floor = std::max (maxMag * 1.0e-4, 1.0e-10); // -80 dB
        peakCount = 0;
        for (int k = 1; k < bins - 1; ++k)
        {
            const double m = refMag[(std::size_t) k];
            if (m <= floor || m <= refMag[(std::size_t) k - 1] || m < refMag[(std::size_t) k + 1])
                continue;
            if (k >= 2 && m <= refMag[(std::size_t) k - 2])
                continue;
            if (k + 2 < bins && m < refMag[(std::size_t) k + 2])
                continue;
            peaks[peakCount++].bin = k;
        }
        if (peakCount == 0)
        {
            peaks[0].bin = 1;
            peakCount = 1;
        }
        for (std::size_t p = 0; p < peakCount; ++p)
        {
            auto& pk = peaks[p];
            pk.lo = (p == 0) ? 0 : peaks[p - 1].hi + 1;
            if (p + 1 == peakCount)
            {
                pk.hi = bins - 1;
                continue;
            }
            // Boundary at the spectral minimum between this peak and the next one.
            const int next = peaks[p + 1].bin;
            int minBin = std::min (pk.bin + 1, next - 1);
            for (int k = pk.bin + 1; k < next; ++k)
                if (refMag[(std::size_t) k] < refMag[(std::size_t) minBin])
                    minBin = k;
            pk.hi = std::clamp (minBin, pk.bin, next - 1);
        }

        // 4. Instantaneous frequency, target bin, synthesis phase (tracked by target bin). Without a
        //    pitch shift (gain only) every region stays in place with its analysis phase.
        const double omegaHop = kTwoPi * hopSize / n;
        std::size_t prevIdx = 0;
        for (std::size_t p = 0; p < peakCount; ++p)
        {
            auto& pk = peaks[p];
            const int k = pk.bin;
            if (identity)
            {
                pk.target = k;
                pk.psi = refPhase[(std::size_t) k];
                pk.w = k;
                continue;
            }
            double w = k;
            if (hasPrevious)
                w = k + princarg (refPhase[(std::size_t) k] - prevRefPhase[(std::size_t) k] - omegaHop * k) / omegaHop;
            pk.w = w;
            const double wTarget = ratio * w;
            pk.target = (int) std::lround (wTarget);
            double psi = refPhase[(std::size_t) k];
            if (! lastTransient && hasPrevious)
            {
                while (prevIdx + 1 < prevPeakCount && prevPeaks[prevIdx + 1].target <= pk.target)
                    ++prevIdx;
                const Peak* best = nullptr;
                for (std::size_t q = (prevIdx > 0 ? prevIdx - 1 : 0); q < std::min (prevPeakCount, prevIdx + 2); ++q)
                    if (std::abs (prevPeaks[q].target - pk.target) <= 1
                        && (best == nullptr || std::abs (prevPeaks[q].target - pk.target) < std::abs (best->target - pk.target)))
                        best = &prevPeaks[q];
                if (best != nullptr)
                    psi = princarg (best->psi + omegaHop * wTarget);
            }
            pk.psi = psi;
        }

        // 4b. Shape-invariant harmonic locking: harmonics h >= 2 (peaks within 0.2 w_1 of h w_1)
        //     take their synthesis phase from the fundamental's, psi_h = h psi_1 + phi_h - h phi_1.
        //     The fundamental is the peak within 25 % of the tracker's f0 and within 40 dB of the
        //     strongest peak; without one (weak fundamental, unvoiced, uncertain) nothing changes.
        if (harmonicLocking && ! identity && ! lastTransient && hasPrevious && frameF0 > 0.0 && frameF0Confidence > 0.7)
        {
            const double w0 = frameF0 * n / fs;
            double strongest = 0.0;
            for (std::size_t p = 0; p < peakCount; ++p)
                strongest = std::max (strongest, refMag[(std::size_t) peaks[p].bin]);
            std::size_t h1 = peakCount;
            double bestDist = 0.25 * w0;
            for (std::size_t p = 0; p < peakCount; ++p)
            {
                const double d = std::abs (peaks[p].w - w0);
                if (d < bestDist && refMag[(std::size_t) peaks[p].bin] > 0.01 * strongest)
                {
                    bestDist = d;
                    h1 = p;
                }
            }
            if (h1 < peakCount && peaks[h1].w > 0.5)
            {
                const double w1 = peaks[h1].w, psi1 = peaks[h1].psi, phi1 = refPhase[(std::size_t) peaks[h1].bin];
                for (std::size_t p = 0; p < peakCount; ++p)
                {
                    if (p == h1)
                        continue;
                    const double h = std::round (peaks[p].w / w1);
                    if (h < 2.0 || std::abs (peaks[p].w - h * w1) > 0.2 * w1)
                        continue;
                    peaks[p].psi = princarg (h * psi1 + refPhase[(std::size_t) peaks[p].bin] - h * phi1);
                }
            }
        }

        // 5. Translate and rotate every region, identically for all linked channels.
        for (int c = 0; c < channels; ++c)
        {
            auto& outS = outSpectrum[(std::size_t) c];
            std::fill (outS.begin(), outS.begin() + bins, Complex {});
            const auto& inS = spectrum[(std::size_t) c];
            for (std::size_t p = 0; p < peakCount; ++p)
            {
                const auto& pk = peaks[p];
                const int shift = pk.target - pk.bin;
                const double theta = pk.psi - refPhase[(std::size_t) pk.bin];
                const double g = gain[(std::size_t) std::clamp (pk.target, 0, bins - 1)];
                const Complex rot = Complex (std::cos (theta), std::sin (theta)) * g;
                const int kStart = std::max (pk.lo, -shift);
                const int kEnd = std::min (pk.hi, bins - 1 - shift);
                for (int kk = kStart; kk <= kEnd; ++kk)
                    outS[(std::size_t) (kk + shift)] += inS[(std::size_t) kk] * rot;
            }
            // Attack preservation: in transient frames part of the unshifted spectrum is kept, so the
            // onset keeps its original time structure (percussive attacks carry little pitch).
            if (lastTransient && transientBlend > 0.0)
            {
                const double b = clamp01 (transientBlend);
                for (int k = 0; k < bins; ++k)
                    outS[(std::size_t) k] = (1.0 - b) * outS[(std::size_t) k] + b * inS[(std::size_t) k];
            }
        }
        std::copy (peaks.begin(), peaks.begin() + (std::ptrdiff_t) peakCount, prevPeaks.begin());
        prevPeakCount = identity ? 0 : peakCount;
    }

    // 6. Inverse transforms, synthesis window, overlap-add.
    for (int c = 0; c < channels; ++c)
    {
        auto& outS = outSpectrum[(std::size_t) c];
        outS[0] = Complex (outS[0].real(), 0.0);
        outS[(std::size_t) bins - 1] = Complex (outS[(std::size_t) bins - 1].real(), 0.0);
        fft.inverse (outS.data(), timeBuffer.data());
        auto& acc = outAcc[(std::size_t) c];
        for (int i = 0; i < n; ++i)
        {
            const int idx = writePos + i < n ? writePos + i : writePos + i - n;
            acc[(std::size_t) idx] += timeBuffer[(std::size_t) ((i + half) & mask)] * window[(std::size_t) i] * olaGain;
        }
    }

    std::copy (refPhase.begin(), refPhase.begin() + bins, prevRefPhase.begin());
    std::copy (refLogMag.begin(), refLogMag.begin() + bins, prevRefLogMag.begin());
    hasPrevious = true;
}

} // namespace zygote::pitch
