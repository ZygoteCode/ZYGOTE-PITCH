#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

/*  Numeric conventions (docs/MATHEMATICS.md, section 0)
    - Analysis/synthesis state is double precision; host audio buffers stay float.
    - Pitch and formant ratios are handled in log2 units (octaves) when smoothed or interpolated,
      so that a change of +x semitones and -x semitones is symmetric.
    - Levels: L = 20 log10(max(|a|, 1e-6)) dB for amplitudes, 10 log10(max(p, 1e-12)) for power. */

namespace zygote::pitch
{
inline constexpr double kPi    = std::numbers::pi;
inline constexpr double kTwoPi = 2.0 * std::numbers::pi;

[[nodiscard]] inline double semitonesToRatio (double semitones) noexcept { return std::exp2 (semitones / 12.0); }
[[nodiscard]] inline double centsToRatio (double cents) noexcept { return std::exp2 (cents / 1200.0); }
[[nodiscard]] inline double ratioToSemitones (double ratio) noexcept { return 12.0 * std::log2 (std::max (ratio, 1.0e-9)); }
[[nodiscard]] inline double ratioToCents (double ratio) noexcept { return 1200.0 * std::log2 (std::max (ratio, 1.0e-9)); }

[[nodiscard]] inline double amplitudeToDb (double a) noexcept { return 20.0 * std::log10 (std::max (std::abs (a), 1.0e-6)); }
[[nodiscard]] inline double powerToDb (double p) noexcept { return 10.0 * std::log10 (std::max (p, 1.0e-12)); }
[[nodiscard]] inline double dbToAmplitude (double db) noexcept { return std::pow (10.0, db / 20.0); }

/** Held on a note: the ratio that takes f0Hz the share `amount` of the way (in log frequency) from ratio f0Hz to
    targetHz, within three octaves. amount 0, or no pitch: the ratio itself. */
[[nodiscard]] inline double heldRatio (double ratio, double f0Hz, double targetHz, double amount) noexcept
{
    if (! (amount > 0.0 && f0Hz > 0.0 && targetHz > 0.0 && ratio > 0.0))
        return ratio;
    return std::clamp (std::exp ((1.0 - amount) * std::log (ratio) + amount * std::log (targetHz / f0Hz)), 0.125, 8.0);
}

template <typename T>
[[nodiscard]] constexpr T clamp01 (T x) noexcept
{
    return std::clamp (x, T (0), T (1));
}

/** S(x; lo, hi): 0 below lo, 1 above hi, C1-continuous cubic in between (confidence maps). */
[[nodiscard]] inline double smoothstep (double x, double lo, double hi) noexcept
{
    if (! (hi > lo))
        return x >= hi ? 1.0 : 0.0;
    const double t = clamp01 ((x - lo) / (hi - lo));
    return t * t * (3.0 - 2.0 * t);
}

/** Principal argument: wraps a phase to [-pi, pi). */
[[nodiscard]] inline double princarg (double phase) noexcept
{
    return phase - kTwoPi * std::floor ((phase + kPi) / kTwoPi);
}

/** One-pole coefficient a = exp(-1 / (tau fs)) (63 % step response after tau seconds). */
[[nodiscard]] inline double onePoleCoefficient (double tauSeconds, double rate) noexcept
{
    if (! (tauSeconds > 0.0) || ! (rate > 0.0))
        return 0.0;
    return std::exp (-1.0 / (tauSeconds * rate));
}

/** Replaces NaN / infinity by zero so that one corrupt host sample cannot poison recursive state. */
[[nodiscard]] inline double sanitise (double x) noexcept { return std::isfinite (x) ? x : 0.0; }

/** Smallest power of two >= n (n >= 1). */
[[nodiscard]] inline int nextPowerOfTwo (int n) noexcept
{
    int p = 1;
    while (p < n)
        p <<= 1;
    return p;
}

} // namespace zygote::pitch
