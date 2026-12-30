#pragma once

// Deterministic test signals with known ground truth (pitch, formants) for the C++ tests.
#include "DSP/Analysis/PitchTracker.h"
#include "DSP/Core/Fft.h"
#include "DSP/Core/MathUtils.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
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

/** Complex response of the vocal tract with the radiated glottal slope (-12 dB per octave above 150 Hz, +6 from the
    lips). Minimum phase: harmonics with these phases add up to one sharp pulse per period, as in a voice. */
inline std::complex<double> tractAt (double f, const std::array<Formant, 4>& fm)
{
    const std::complex<double> s (0.0, kTwoPi * f);
    std::complex<double> h = 1.0;
    for (const auto& x : fm)
    {
        const std::complex<double> p (-kPi * x.bw, kTwoPi * x.f);
        h *= std::norm (p) / ((s - p) * (s - std::conj (p)));
    }
    const auto g = s / (kTwoPi * 150.0);
    return h * g / ((1.0 + g) * (1.0 + g));
}

/** A voice with the phases of its tract and breath through the same tract: pitch f0 (t) in Hz and level a (t) as
    functions of the time in seconds; `breath` is the amplitude of the aspiration noise per root Hz against the
    harmonics (0.004: 25 dB below them at 100 Hz); its power swells with the pulses, 1 + 2 swell cos (their phase), 0 .. 0.7.
    Peak-normalised. */
template <typename PitchFn, typename LevelFn>
inline Signal pulseVoice (double fs, double seconds, PitchFn f0, LevelFn level, const std::array<Formant, 4>& fm,
                          double breath, double peak, unsigned seed = 1, double swell = 0.0)
{
    const int n = (int) std::lround (seconds * fs), step = 48;
    Signal x ((std::size_t) n, 0.0), cycles ((std::size_t) n);
    double lowest = 1.0e9, at = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double f = f0 (i / fs);
        lowest = std::min (lowest, f);
        cycles[(std::size_t) i] = at += f / fs;
    }
    for (int k = 1; k * lowest < 10000.0; ++k)
    {
        auto h0 = tractAt (k * f0 (0.0), fm);
        double a0 = std::abs (h0), p0 = std::arg (h0);
        for (int i = 0; i < n; i += step)
        {
            const double f = k * f0 ((i + step) / fs);
            const auto h1 = tractAt (f, fm);
            const double a1 = f < 10000.0 ? std::abs (h1) : 0.0, p1 = p0 + std::arg (h1 * std::polar (1.0, -p0));
            for (int j = 0; j < step && i + j < n; ++j)
            {
                const double u = (double) j / step, c = cycles[(std::size_t) (i + j)] * k;
                x[(std::size_t) (i + j)] += (a0 + u * (a1 - a0)) * std::cos (kTwoPi * (c - std::floor (c)) + p0 + u * (p1 - p0));
            }
            a0 = a1;
            p0 = p1;
        }
    }
    constexpr int order = 10, size = 1 << order;
    zygote::pitch::RealFft fft;
    fft.prepare (order);
    std::vector<double> frame (size);
    std::vector<std::complex<double>> spec (size / 2 + 1);
    auto e = noise (fs, seconds + 2.0 * size / fs, breath * std::sqrt (0.5 * fs), seed);
    if (swell > 0.0)
    {
        const double b = (1.0 - std::sqrt (1.0 - 2.0 * swell * swell)) / (2.0 * swell);
        for (int i = 0; i < n; ++i)
            e[(std::size_t) i] *= (1.0 + 2.0 * b * std::cos (kTwoPi * cycles[(std::size_t) i])) / std::sqrt (1.0 + 2.0 * b * b);
    }
    for (int start = 0; start < n; start += size / 4)
    {
        for (int i = 0; i < size; ++i)
            frame[(std::size_t) i] = e[(std::size_t) (start + i)] * (0.5 - 0.5 * std::cos (kTwoPi * i / size));
        fft.forward (frame.data(), spec.data());
        for (int k = 0; k <= size / 2; ++k)
            spec[(std::size_t) k] *= tractAt (std::max (1.0, k * fs / size), fm);
        fft.inverse (spec.data(), frame.data());
        for (int i = 0; i < size && start + i < n; ++i)
            x[(std::size_t) (start + i)] += frame[(std::size_t) i] * (0.5 - 0.5 * std::cos (kTwoPi * i / size)) / 1.5;
    }
    double m = 1.0e-12;
    for (int i = 0; i < n; ++i)
    {
        x[(std::size_t) i] *= level (i / fs);
        m = std::max (m, std::abs (x[(std::size_t) i]));
    }
    for (double& v : x)
        v *= peak / m;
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
