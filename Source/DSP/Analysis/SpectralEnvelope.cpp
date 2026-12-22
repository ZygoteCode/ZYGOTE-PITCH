#include "DSP/Analysis/SpectralEnvelope.h"

#include "DSP/Core/MathUtils.h"

#include <algorithm>

namespace zygote::pitch
{
//==================================================================================================
void SpectralEnvelope::prepare (int fftOrder, double sampleRate)
{
    fs = sampleRate;
    length = 1 << fftOrder;
    const int half = length / 2;
    fft.prepare (fftOrder - 1);
    spec.assign ((std::size_t) fft.numBins(), {});
    cep.assign ((std::size_t) numBins(), 0.0);
    folded.assign ((std::size_t) half, 0.0);
    sines.resize ((std::size_t) half);
    for (int j = 0; j < half; ++j)
        sines[(std::size_t) j] = std::sin (kPi * j / half);
    current.assign ((std::size_t) numBins(), 0.0);
    const std::size_t padSize = (std::size_t) numBins() * 2 + 8;
    padded.assign (padSize, 0.0);
    prefixMax.assign (padSize, 0.0);
    suffixMax.assign (padSize, 0.0);
    harmonicPos.assign ((std::size_t) numBins(), 0.0);
    harmonicLevel.assign ((std::size_t) numBins(), 0.0);
    lifter.assign ((std::size_t) numBins(), 0.0);
    lifterQ = -1;
}

int SpectralEnvelope::lifterFor (double f0Hz) const noexcept
{
    // Taper end L = 0.85 T0 (voiced) or 0.85 fs / 1000 Hz (coarse); see the class comment.
    const int q = (int) std::lround (0.85 * fs / (f0Hz > 30.0 ? f0Hz : 1000.0));
    return std::clamp (q, 16, length / 4);
}

void SpectralEnvelope::cosineTransform (const double* x, int last, int top, double* out) noexcept
{
    // F[k] = x[0] / 2 + (-1)^k x[m] / 2 + sum_{j=1}^{m-1} x[j] cos (pi j k / m) for k = 0 .. top, m = N / 2; x is zero beyond
    // `last`. A log spectrum and its cepstrum are both real and even: a Fourier transform of N points computes everything
    // twice, this one takes a real FFT of m points (Press et al., Numerical Recipes, 12.4.2). With
    // y[j] = (x[j] + x[m-j]) / 2 - sin (pi j / m) (x[j] - x[m-j]) and Y its transform, F[2 k] = Re Y[k] and
    // F[2 k + 1] = F[2 k - 1] - Im Y[k].
    const int m = length / 2;
    const auto value = [&] (int j) { return j <= last ? x[j] : 0.0; };
    const int edge = std::min (last, m / 2);
    double first = 0.5 * (x[0] - value (m));
    folded[0] = 0.5 * (x[0] + value (m));
    for (int j = 1; j <= edge; ++j)
    {
        const double a = x[j], b = value (m - j), sum = 0.5 * (a + b), turn = sines[(std::size_t) j] * (a - b);
        folded[(std::size_t) j] = sum - turn;
        folded[(std::size_t) (m - j)] = sum + turn; // sin (pi (m - j) / m) = sin (pi j / m)
        first += sines[(std::size_t) (m / 2 - j)] * (j < m - j ? a - b : a); // cos (pi j / m), odd about m / 2
    }
    for (int j = edge + 1; j < m - edge; ++j)
        folded[(std::size_t) j] = 0.0;
    fft.forward (folded.data(), spec.data());
    for (int k = 0; 2 * k <= top; ++k)
        out[2 * k] = spec[(std::size_t) k].real();
    double odd = first;
    for (int k = 0; 2 * k + 1 <= top; ++k)
    {
        odd -= k > 0 ? spec[(std::size_t) k].imag() : 0.0;
        out[2 * k + 1] = odd;
    }
}

void SpectralEnvelope::smooth (const double* logSpectrum, int q, double* out) noexcept
{
    const int m = length / 2;
    q = std::min (q, m / 2);
    if (q != lifterQ)
    {
        // Half-Hamming lifter over the quefrencies 0..q. The two transforms need 1 / m and 2 in all.
        for (int i = 0; i <= q; ++i)
            lifter[(std::size_t) i] = (0.54 + 0.46 * std::cos (kPi * i / (q + 1))) * 2.0 / m;
        lifterQ = q;
    }
    cosineTransform (logSpectrum, m, q, cep.data()); // the cepstrum, as far as it is kept
    for (int i = 0; i <= q; ++i)
        cep[(std::size_t) i] *= lifter[(std::size_t) i];
    cosineTransform (cep.data(), q, m, out);
}

void SpectralEnvelope::estimate (const double* logMag, double f0Hz, double* envelope, int maxIterations) noexcept
{
    const int bins = numBins();
    const int q = lifterFor (f0Hz);

    // Floor of the dynamic range: below (max - floorDb) a spectrum holds leakage, dither or digital
    // silence, whose depth (down to the -240 dB of log(1e-12)) would drag the smoothing down near a
    // band edge and slow the iteration.
    double top = -1.0e300;
    for (int k = 0; k < bins; ++k)
        top = std::max (top, logMag[k]);
    const double floorLevel = top - floorDecibels * 0.1151292546497023; // dB -> nepers (ln 10 / 20)
    for (int k = 0; k < bins; ++k)
        current[(std::size_t) k] = std::max (logMag[k], floorLevel);

    // Start of the iteration: the running maximum of L over one harmonic spacing (+-f0/2; 1 kHz
    // for the coarse envelope), computed in O(N) (van Herk / Gil-Werman). It lies on the harmonic
    // peaks from the start, so the iteration refines a curve that is already above L instead of
    // lifting it out of the inter-harmonic valleys: with L itself as the start, six iterations left
    // the envelope 18-21 dB under the peaks of a harmonic signal, and 37 dB under them at a sharp
    // band edge (docs/DEVELOPMENT_LOG.md).
    if (useMaxFilter)
    {
        const double binHz = fs / length;
        const double spacing = (f0Hz > 30.0) ? f0Hz : 1000.0;
        const int w = std::clamp ((int) std::lround (0.5 * spacing / binHz), 0, bins / 2);
        if (w > 0)
        {
            const int block = 2 * w + 1, m = bins + 2 * w;
            for (int i = 0; i < m; ++i)
                padded[(std::size_t) i] = (i >= w && i < w + bins) ? current[(std::size_t) (i - w)] : floorLevel;
            for (int i = 0; i < m; ++i)
                prefixMax[(std::size_t) i] = (i % block == 0) ? padded[(std::size_t) i]
                                                              : std::max (prefixMax[(std::size_t) i - 1], padded[(std::size_t) i]);
            for (int i = m - 1; i >= 0; --i)
                suffixMax[(std::size_t) i] = (i % block == block - 1 || i == m - 1) ? padded[(std::size_t) i]
                                                                                  : std::max (suffixMax[(std::size_t) i + 1], padded[(std::size_t) i]);
            for (int k = 0; k < bins; ++k)
                current[(std::size_t) k] = std::max (suffixMax[(std::size_t) k], prefixMax[(std::size_t) (k + 2 * w)]);
        }
    }
    iterationsUsed = 0;
    for (int it = 0; it < std::max (1, maxIterations); ++it)
    {
        smooth (current.data(), q, envelope);
        ++iterationsUsed;
        double worst = 0.0;
        for (int k = 0; k < bins; ++k)
        {
            const double v = envelope[k];
            worst = std::max (worst, current[(std::size_t) k] - v);
            current[(std::size_t) k] = std::max (current[(std::size_t) k], v);
        }
        if (worst < kConvergenceNepers)
            break;
    }
}

void SpectralEnvelope::estimateHarmonic (const double* logMag, double f0Hz, double* envelope) noexcept
{
    const int bins = numBins();
    const double spacing = f0Hz * length / fs; // bins
    double top = -1.0e300;
    for (int k = 0; k < bins; ++k)
        top = std::max (top, logMag[k]);
    const double floorLevel = top - floorDecibels * 0.1151292546497023;
    int count = 0;
    if (spacing >= 2.0)
    {
        for (int h = 1; count < bins; ++h)
        {
            const double c = h * spacing;
            const int lo = std::max (1, (int) std::floor (c - 0.3 * spacing));
            const int hi = std::min (bins - 2, (int) std::ceil (c + 0.3 * spacing));
            if (lo > hi || c + 0.3 * spacing > bins - 2)
                break;
            int m = lo;
            for (int k = lo + 1; k <= hi; ++k)
                if (logMag[k] > logMag[m])
                    m = k;
            const double a = logMag[m - 1], b = logMag[m], d = logMag[m + 1];
            const double den = a - 2.0 * b + d;
            const double off = den < -1.0e-12 ? std::clamp (0.5 * (a - d) / den, -0.5, 0.5) : 0.0;
            harmonicPos[(std::size_t) count] = m + off;
            harmonicLevel[(std::size_t) count] = std::max (b - 0.25 * (a - d) * off, floorLevel);
            ++count;
        }
    }
    if (count == 0)
    {
        estimate (logMag, f0Hz, envelope);
        return;
    }
    int seg = 0;
    for (int k = 0; k < bins; ++k)
    {
        if (k <= harmonicPos[0])
            envelope[k] = harmonicLevel[0];
        else if (k >= harmonicPos[(std::size_t) count - 1])
            envelope[k] = harmonicLevel[(std::size_t) count - 1];
        else
        {
            while (seg + 1 < count && harmonicPos[(std::size_t) seg + 1] < k)
                ++seg;
            // Cubic Hermite (Catmull-Rom) through the harmonic levels: exact at the harmonics, with
            // slopes from the neighbours, so a formant peak that falls between two harmonics bulges the
            // curve instead of being cut by a chord (linear segments put the level of a 440 Hz vowel
            // shifted +5 st 4 dB below the ideal; docs/DEVELOPMENT_LOG.md).
            const auto P = [&] (int i) { return harmonicPos[(std::size_t) std::clamp (i, 0, count - 1)]; };
            const auto V = [&] (int i) { return harmonicLevel[(std::size_t) std::clamp (i, 0, count - 1)]; };
            const double x0 = P (seg), x1 = P (seg + 1), h = std::max (x1 - x0, 1.0e-9);
            const double u = (k - x0) / h;
            const double m0 = seg > 0 ? (V (seg + 1) - V (seg - 1)) / std::max (P (seg + 1) - P (seg - 1), 1.0e-9) * h : V (seg + 1) - V (seg);
            const double m1 = seg + 2 < count ? (V (seg + 2) - V (seg)) / std::max (P (seg + 2) - P (seg), 1.0e-9) * h : V (seg + 1) - V (seg);
            const double u2 = u * u, u3 = u2 * u;
            envelope[k] = (2.0 * u3 - 3.0 * u2 + 1.0) * V (seg) + (u3 - 2.0 * u2 + u) * m0
                          + (-2.0 * u3 + 3.0 * u2) * V (seg + 1) + (u3 - u2) * m1;
        }
    }
}

//==================================================================================================
void FormantEstimator::prepare (int fftOrder, double sampleRate, double cutoffHz, int order)
{
    fs = sampleRate;
    n = 1 << fftOrder;
    p = std::clamp (order, 2, kMaxOrder);
    kc = std::clamp ((int) std::lround (cutoffHz / fs * n), 16, n / 2);
    fc = kc * fs / n;
    rootsValid = false;
    autocorr.assign ((std::size_t) p + 1, 0.0);
    lpc.assign ((std::size_t) p + 1, 0.0);
    tmp.assign ((std::size_t) p + 1, 0.0);
    lagWindow.assign ((std::size_t) p + 1, 1.0);
    // Gaussian lag window for 60 Hz of bandwidth expansion at the band-limited rate 2 f_c.
    const double bandRate = 2.0 * kc * fs / n;
    for (int t = 0; t <= p; ++t)
        lagWindow[(std::size_t) t] = std::exp (-0.5 * std::pow (kTwoPi * 60.0 * t / bandRate, 2.0));
    preEmphasis.assign ((std::size_t) kc + 1, 1.0);
    const double mu = 0.9;
    for (int k = 0; k <= kc; ++k)
        preEmphasis[(std::size_t) k] = 1.0 + mu * mu - 2.0 * mu * std::cos (kPi * k / kc);
    envDb.assign ((std::size_t) kc + 1, -120.0);
    cosTable.assign ((std::size_t) p + 1, std::vector<double> ((std::size_t) kc + 1, 0.0));
    sinTable.assign ((std::size_t) p + 1, std::vector<double> ((std::size_t) kc + 1, 0.0));
    for (int t = 0; t <= p; ++t)
        for (int k = 0; k <= kc; ++k)
        {
            cosTable[(std::size_t) t][(std::size_t) k] = std::cos (kPi * k * t / kc);
            sinTable[(std::size_t) t][(std::size_t) k] = std::sin (kPi * k * t / kc);
        }
}

FormantEstimator::Set FormantEstimator::estimate (const double* power) noexcept
{
    Set out {};
    // Autocorrelation of the pre-emphasised band-limited spectrum (endpoints weighted 1/2).
    for (int t = 0; t <= p; ++t)
    {
        double acc = 0.0;
        const auto& row = cosTable[(std::size_t) t];
        for (int k = 0; k <= kc; ++k)
        {
            const double w = (k == 0 || k == kc) ? 0.5 : 1.0;
            acc += w * power[k] * preEmphasis[(std::size_t) k] * row[(std::size_t) k];
        }
        autocorr[(std::size_t) t] = acc * lagWindow[(std::size_t) t];
    }
    if (! (autocorr[0] > 1.0e-18))
        return out;
    autocorr[0] *= 1.0001; // white-noise correction (-40 dB)

    // Levinson-Durbin.
    std::fill (lpc.begin(), lpc.end(), 0.0);
    lpc[0] = 1.0;
    double err = autocorr[0];
    for (int i = 1; i <= p; ++i)
    {
        double acc = autocorr[(std::size_t) i];
        for (int j = 1; j < i; ++j)
            acc += lpc[(std::size_t) j] * autocorr[(std::size_t) (i - j)];
        const double kRefl = -acc / err;
        if (! std::isfinite (kRefl) || std::abs (kRefl) >= 1.0)
            return out; // numerically unstable frame: no formants rather than wrong ones
        std::copy (lpc.begin(), lpc.end(), tmp.begin());
        for (int j = 1; j < i; ++j)
            lpc[(std::size_t) j] = tmp[(std::size_t) j] + kRefl * tmp[(std::size_t) (i - j)];
        lpc[(std::size_t) i] = kRefl;
        err *= (1.0 - kRefl * kRefl);
    }

    // |1/A(e^{j pi k / kc})|^2 in dB.
    for (int k = 0; k <= kc; ++k)
    {
        double re = 0.0, im = 0.0;
        for (int j = 0; j <= p; ++j)
        {
            re += lpc[(std::size_t) j] * cosTable[(std::size_t) j][(std::size_t) k];
            im -= lpc[(std::size_t) j] * sinTable[(std::size_t) j][(std::size_t) k];
        }
        envDb[(std::size_t) k] = 10.0 * std::log10 (std::max (err, 1.0e-30) / std::max (re * re + im * im, 1.0e-30));
    }

    // Formants from the roots of A(z).
    if (! solveRoots())
        return out;
    double envMax = -1.0e9;
    for (int k = 0; k <= kc; ++k)
        envMax = std::max (envMax, envDb[(std::size_t) k]);
    std::array<Formant, kMaxOrder> cand {};
    int count = 0;
    for (int i = 0; i < p; ++i)
    {
        const auto z = roots[(std::size_t) i];
        const double r = std::abs (z);
        if (z.imag() <= 1.0e-9 || r <= 1.0e-6 || r >= 1.0)
            continue;
        Formant f;
        f.frequencyHz = std::arg (z) * fc / kPi;
        f.bandwidthHz = -std::log (r) * 2.0 * fc / kPi;
        if (f.frequencyHz <= 90.0 || f.frequencyHz >= fc - 100.0 || f.bandwidthHz >= 800.0)
            continue;
        const double b = f.frequencyHz / fc * kc;
        const int k0 = std::clamp ((int) b, 0, kc - 1);
        f.levelDb = envDb[(std::size_t) k0] + (b - k0) * (envDb[(std::size_t) k0 + 1] - envDb[(std::size_t) k0]);
        f.confidence = (1.0 - smoothstep (f.bandwidthHz, 200.0, 800.0)) * smoothstep (f.levelDb - envMax, -45.0, -25.0);
        if (f.confidence > 0.05)
            cand[(std::size_t) count++] = f;
    }
    std::sort (cand.begin(), cand.begin() + count, [] (const Formant& x, const Formant& y) { return x.frequencyHz < y.frequencyHz; });
    for (int i = 0; i < std::min (count, kMaxFormants); ++i)
        out[(std::size_t) i] = cand[(std::size_t) i];
    return out;
}

bool FormantEstimator::solveRoots() noexcept
{
    // Durand-Kerner (Weierstrass) iteration on the monic z^p + a_1 z^(p-1) + ... + a_p, updated in
    // place. Warm start from the previous frame's roots (they move little between hops); a cold
    // start uses points on a circle of radius 0.9, rotated off the real axis.
    using C = std::complex<double>;
    bool finite = rootsValid;
    for (int i = 0; i < p && finite; ++i)
        finite = std::isfinite (roots[(std::size_t) i].real()) && std::isfinite (roots[(std::size_t) i].imag());
    if (! finite)
        for (int i = 0; i < p; ++i)
            roots[(std::size_t) i] = std::polar (0.9, kTwoPi * (i + 0.25) / p + 0.4);
    for (int iter = 0; iter < 100; ++iter)
    {
        double worst = 0.0;
        for (int i = 0; i < p; ++i)
        {
            const C z = roots[(std::size_t) i];
            C num (1.0, 0.0);
            for (int j = 1; j <= p; ++j)
                num = num * z + lpc[(std::size_t) j];
            C den (1.0, 0.0);
            for (int j = 0; j < p; ++j)
                if (j != i)
                    den *= z - roots[(std::size_t) j];
            if (std::abs (den) < 1.0e-200)
                den = C (1.0e-12, 0.0);
            const C delta = num / den;
            roots[(std::size_t) i] = z - delta;
            worst = std::max (worst, std::abs (delta));
        }
        if (! std::isfinite (worst))
            break;
        if (worst < 1.0e-11)
        {
            rootsValid = true;
            return true;
        }
    }
    rootsValid = false;
    return false;
}

//==================================================================================================
void FormantTracker::prepare (double framesPerSecond)
{
    a = onePoleCoefficient (0.015, framesPerSecond);
    decay = onePoleCoefficient (0.150, framesPerSecond);
    reset();
}

void FormantTracker::reset() noexcept
{
    tracks = {};
    pendingJump.fill (0);
}

const FormantEstimator::Set& FormantTracker::update (const FormantEstimator::Set& est, bool voiced) noexcept
{
    constexpr std::size_t count = FormantEstimator::kMaxFormants;
    // Assignment, nearest pairs first (log frequency), every estimate to one trajectory at most: when each
    // trajectory looked for its nearest estimate on its own, a formant missing for two frames sent its
    // trajectory onto the neighbour's, and the two stayed together.
    std::array<const FormantEstimator::Formant*, count> match {};
    std::array<double, count> distance {};
    std::array<bool, count> taken {};
    if (voiced)
        for (std::size_t round = 0; round < count; ++round)
        {
            std::size_t bestTrack = count, bestEst = count;
            double best = 1.0e9;
            for (std::size_t i = 0; i < count; ++i)
                for (std::size_t j = 0; j < count; ++j)
                {
                    if (match[i] != nullptr || taken[j] || tracks[i].frequencyHz <= 0.0 || est[j].frequencyHz <= 0.0)
                        continue;
                    const double d = std::abs (std::log2 (est[j].frequencyHz / tracks[i].frequencyHz));
                    if (d < best)
                    {
                        best = d;
                        bestTrack = i;
                        bestEst = j;
                    }
                }
            if (bestTrack == count)
                break;
            match[bestTrack] = &est[bestEst];
            distance[bestTrack] = best;
            taken[bestEst] = true;
        }
    for (std::size_t i = 0; i < count; ++i)
    {
        auto& t = tracks[i];
        if (match[i] == nullptr)
        {
            t.confidence *= decay;
            continue;
        }
        const auto& e = *match[i];
        if (distance[i] > 1.0 / 3.0 && ++pendingJump[i] < 2)
        {
            t.confidence *= decay; // wait for a second consistent frame before jumping
            continue;
        }
        pendingJump[i] = 0;
        t.frequencyHz = std::exp2 (std::log2 (e.frequencyHz) + a * (std::log2 (t.frequencyHz) - std::log2 (e.frequencyHz)));
        t.bandwidthHz = e.bandwidthHz + a * (t.bandwidthHz - e.bandwidthHz);
        t.levelDb = e.levelDb + a * (t.levelDb - e.levelDb);
        t.confidence = e.confidence + a * (t.confidence - e.confidence);
    }
    // An estimate nobody follows starts a free trajectory, or replaces one that has faded.
    if (voiced)
        for (std::size_t j = 0; j < count; ++j)
        {
            if (taken[j] || est[j].frequencyHz <= 0.0)
                continue;
            for (std::size_t i = 0; i < count; ++i)
                if (match[i] == nullptr && (tracks[i].frequencyHz <= 0.0 || tracks[i].confidence < 0.05))
                {
                    tracks[i] = est[j];
                    match[i] = &est[j];
                    pendingJump[i] = 0;
                    break;
                }
        }
    // Keep the trajectories ordered by frequency (free ones last), each with its own jump counter.
    for (std::size_t i = 1; i < count; ++i)
        for (std::size_t k = i; k > 0; --k)
        {
            const double x = tracks[k - 1].frequencyHz, y = tracks[k].frequencyHz;
            if (y <= 0.0 || (x > 0.0 && x <= y))
                break;
            std::swap (tracks[k - 1], tracks[k]);
            std::swap (pendingJump[k - 1], pendingJump[k]);
        }
    return tracks;
}

} // namespace zygote::pitch
