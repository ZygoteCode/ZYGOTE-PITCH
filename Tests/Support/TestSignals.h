#pragma once

// Deterministic test signals with known ground truth (pitch, formants) for the C++ tests.
#include "DSP/Analysis/PitchTracker.h"
#include "DSP/Core/MathUtils.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <vector>

namespace zp::test
{
using Signal = std::vector<double>;
using zygote::pitch::kPi;
using zygote::pitch::kTwoPi;

/** A formant: centre frequency and -3 dB bandwidth (Hz). */
struct Formant
{
    double f, bw;
};

/** Vowel /a/ of an adult male voice (Peterson & Barney style textbook values). */
inline const std::array<Formant, 4> kVowelA { Formant { 730, 90 }, { 1090, 110 }, { 2440, 160 }, { 3400, 250 } };
inline const std::array<Formant, 4> kVowelI { Formant { 270, 60 }, { 2290, 100 }, { 3010, 170 }, { 3700, 250 } };

/** Analytic spectral envelope (linear magnitude) of the source-filter model (Fant 1960): cascade of
    second-order resonances with unity DC gain, a -12 dB/octave glottal source above 100 Hz and the
    +6 dB/octave lip radiation, so the net tilt is -6 dB/octave as in recorded speech. */
inline double envelopeAt (double f, const std::array<Formant, 4>& fm)
{
    double g = 1.0;
    for (const auto& x : fm)
    {
        // |H(jw)| of a resonator w0^2 / (s^2 + B s + w0^2) (B in rad/s)
        const double w = kTwoPi * f, w0 = kTwoPi * x.f, b = kTwoPi * x.bw;
        g *= (w0 * w0) / std::sqrt ((w0 * w0 - w * w) * (w0 * w0 - w * w) + (b * w) * (b * w));
    }
    const double source = 2.0 / (1.0 + (f / 100.0) * (f / 100.0)); // -12 dB/oct above 100 Hz
    const double radiation = f / 100.0;                               // +6 dB/oct
    return g * source * radiation;
}

/** Harmonic synthesis: x(t) = sum_k A(k f0) sin(2 pi k f0 t + phi_k), with A from a function of the
    harmonic frequency; harmonics up to fMax. Peak-normalised to `peak`. */
template <typename AmpFn>
inline Signal harmonicSignal (double fs, double seconds, double f0, double peak, AmpFn amp, double fMax = 9000.0,
                              unsigned seed = 1)
{
    const int n = (int) std::lround (seconds * fs);
    Signal x ((std::size_t) n, 0.0);
    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> ph (0.0, kTwoPi);
    for (int k = 1; k * f0 < std::min (fMax, 0.45 * fs); ++k)
    {
        const double a = amp (k * f0), p = ph (rng), w = kTwoPi * k * f0 / fs;
        for (int i = 0; i < n; ++i)
            x[(std::size_t) i] += a * std::sin (w * i + p);
    }
    double m = 1.0e-12;
    for (double v : x)
        m = std::max (m, std::abs (v));
    for (double& v : x)
        v *= peak / m;
    return x;
}

inline Signal harmonic (double fs, double seconds, double f0, double peak = 0.5)
{
    return harmonicSignal (fs, seconds, f0, peak, [] (double f) { return 100.0 / std::max (f, 1.0); });
}

inline Signal vowel (double fs, double seconds, double f0, const std::array<Formant, 4>& fm, double peak = 0.5)
{
    return harmonicSignal (fs, seconds, f0, peak, [&] (double f) { return envelopeAt (f, fm); });
}

inline Signal noise (double fs, double seconds, double rms, unsigned seed)
{
    std::mt19937 rng (seed);
    std::normal_distribution<double> d (0.0, rms);
    Signal x ((std::size_t) std::lround (seconds * fs));
    for (auto& v : x)
        v = d (rng);
    return x;
}

/** Median YIN estimate over the central part of a signal (skipping `skipSeconds` at the start). */
inline double measureF0 (const Signal& x, double fs, double skipSeconds = 0.3, double minF0 = 40.0)
{
    zygote::pitch::PitchTracker t;
    t.prepare (fs, minF0, 2500.0);
    const int len = t.frameLength();
    std::vector<double> est;
    for (int start = (int) (skipSeconds * fs); start + len < (int) x.size(); start += len / 2)
    {
        const auto e = t.analyse (x.data() + start);
        if (e.voiced && e.confidence > 0.8)
            est.push_back (e.f0Hz);
    }
    if (est.empty())
        return 0.0;
    std::sort (est.begin(), est.end());
    return est[est.size() / 2];
}

inline double centsBetween (double measured, double target) { return 1200.0 * std::log2 (measured / target); }

} // namespace zp::test
