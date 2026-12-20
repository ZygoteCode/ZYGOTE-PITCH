#include "DSP/Analysis/PitchTracker.h"

#include "DSP/Core/MathUtils.h"

#include <algorithm>

namespace zygote::pitch
{
void PitchTracker::prepare (double sampleRate, double minF0Hz, double maxF0Hz)
{
    fs = sampleRate;
    maxLag = (int) std::ceil (fs / std::max (minF0Hz, 20.0));
    minLag = std::max (2, (int) std::floor (fs / std::max (maxF0Hz, minF0Hz * 2.0)));
    window = maxLag;
    const int order = (int) std::log2 ((double) nextPowerOfTwo (2 * window + 1));
    fft.prepare (order);
    const int n = fft.size();
    bufA.assign ((std::size_t) n, 0.0);
    bufB.assign ((std::size_t) n, 0.0);
    corr.assign ((std::size_t) n, 0.0);
    energyPrefix.assign ((std::size_t) (2 * window + 1), 0.0);
    cmnd.assign ((std::size_t) (maxLag + 2), 1.0);
    specA.assign ((std::size_t) fft.numBins(), {});
    specB.assign ((std::size_t) fft.numBins(), {});
    reset();
}

void PitchTracker::reset() noexcept
{
    history.fill (0.0);
    historyCount = 0;
    smoothed = {};
}

PitchTracker::Estimate PitchTracker::analyse (const double* frame) noexcept
{
    const int w = window;
    const int len = 2 * w;
    const int n = fft.size();

    // Energy and silence gate.
    energyPrefix[0] = 0.0;
    for (int i = 0; i < len; ++i)
        energyPrefix[(std::size_t) i + 1] = energyPrefix[(std::size_t) i] + frame[i] * frame[i];
    Estimate e;
    e.rmsDb = powerToDb (energyPrefix[(std::size_t) len] / len);
    if (e.rmsDb < -80.0)
    {
        historyCount = 0;
        smoothed = e;
        return smoothed;
    }

    // r(tau) by FFT cross-correlation of the first W samples with the whole frame.
    std::fill (bufA.begin(), bufA.end(), 0.0);
    std::fill (bufB.begin(), bufB.end(), 0.0);
    std::copy (frame, frame + w, bufA.begin());
    std::copy (frame, frame + len, bufB.begin());
    fft.forward (bufA.data(), specA.data());
    fft.forward (bufB.data(), specB.data());
    for (int k = 0; k < fft.numBins(); ++k)
        specA[(std::size_t) k] = std::conj (specA[(std::size_t) k]) * specB[(std::size_t) k];
    fft.inverse (specA.data(), corr.data());
    (void) n;

    // Difference function and cumulative mean normalisation.
    const double e0 = energyPrefix[(std::size_t) w] - energyPrefix[0];
    cmnd[0] = 1.0;
    double running = 0.0;
    for (int tau = 1; tau <= maxLag; ++tau)
    {
        const double etau = energyPrefix[(std::size_t) (tau + w)] - energyPrefix[(std::size_t) tau];
        const double d = std::max (0.0, e0 + etau - 2.0 * corr[(std::size_t) tau]);
        running += d;
        cmnd[(std::size_t) tau] = running > 0.0 ? d * tau / running : 1.0;
    }

    // Absolute threshold: first dip below the threshold, followed to its local minimum.
    int best = -1;
    for (int tau = minLag; tau < maxLag; ++tau)
    {
        if (cmnd[(std::size_t) tau] < kThreshold)
        {
            while (tau + 1 < maxLag && cmnd[(std::size_t) tau + 1] < cmnd[(std::size_t) tau])
                ++tau;
            best = tau;
            break;
        }
    }
    if (best < 0)
    {
        best = minLag;
        for (int tau = minLag + 1; tau < maxLag; ++tau)
            if (cmnd[(std::size_t) tau] < cmnd[(std::size_t) best])
                best = tau;
    }

    // Parabolic interpolation of the minimum.
    double tauRefined = best;
    if (best > 1 && best < maxLag)
    {
        const double a = cmnd[(std::size_t) best - 1], b = cmnd[(std::size_t) best], c = cmnd[(std::size_t) best + 1];
        const double den = a - 2.0 * b + c;
        if (std::abs (den) > 1.0e-12)
            tauRefined = best + std::clamp (0.5 * (a - c) / den, -0.5, 0.5);
    }

    e.aperiodicity = cmnd[(std::size_t) best];
    e.confidence = clamp01 (1.0 - e.aperiodicity);
    e.voiced = e.aperiodicity < 0.3;
    e.f0Hz = e.voiced ? fs / tauRefined : 0.0;

    // 3-frame median of log2 f0 over voiced frames (isolated octave errors are removed).
    if (e.voiced)
    {
        history[(std::size_t) (historyCount % 3)] = std::log2 (e.f0Hz);
        ++historyCount;
        if (historyCount >= 3)
        {
            auto h = history;
            std::sort (h.begin(), h.end());
            const double med = std::exp2 (h[1]);
            if (std::abs (std::log2 (e.f0Hz / med)) > 0.5) // more than 6 semitones from the median
                e.f0Hz = med;
        }
    }
    else
    {
        historyCount = 0;
    }
    smoothed = e;
    return smoothed;
}

} // namespace zygote::pitch
