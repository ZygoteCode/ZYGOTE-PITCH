#pragma once

#include "DSP/Core/MathUtils.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace zygote::pitch
{
/** AUTO LEVEL: keeps the loudness of the transposed signal at that of the input (docs/MATHEMATICS.md 4.8).

    A transposition with the formants held changes the level: the harmonics are spaced differently under the
    same envelope (fewer of them per formant after a shift up). Input (delayed by the latency) and output
    pass the K weighting of ITU-R BS.1770 and the same leaky integrator; the gain is the square root of the
    ratio of the two energies, within +-12 dB, smoothed over 30 ms. The integrator lasts 0.5 s, 0.2 s while the phase
    vocoder rebuilds one voice: there the change of level follows the voice's dynamics (a soprano's messa di voce an
    octave up: -11 dB soft, -4 dB loud, as the fundamental, missing below the new one, weighs less), and 0.5 s lagged
    into the loud part by up to 0.8 LU. Chords keep 0.5 s: their beating would modulate a faster gain.
      - The integrators run only while the input is within 20 dB of its recent loudness (the relative gate of
        BS.1770 is 10 LU): the gain holds through pauses, and breaths do not move it.
      - It starts at 0 dB and trusts the measurement after about 0.2 s of signal.
      - Equal input and output give exactly 0 dB. */
class LoudnessMatcher
{
public:
    static constexpr double kMaxDb = 12.0;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        // BS.1770 pre-filter (high shelf) and RLB high-pass, bilinear transform at any sample rate.
        {
            const double q = 0.7071752369554196, k = std::tan (kPi * 1681.974450955533 / fs);
            const double vh = std::pow (10.0, 3.999843853973347 / 20.0), vb = std::pow (vh, 0.4996667741545416);
            const double a0 = 1.0 + k / q + k * k;
            coef[0] = { (vh + vb * k / q + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0,
                        2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
        }
        {
            const double q = 0.5003270373238773, k = std::tan (kPi * 38.13547087602444 / fs);
            const double a0 = 1.0 + k / q + k * k;
            coef[1] = { 1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
        }
        aEnergy = 1.0 - onePoleCoefficient (kEnergyTauS, fs);
        aVoiceEnergy = 1.0 - onePoleCoefficient (kVoiceEnergyTauS, fs);
        aFast = 1.0 - onePoleCoefficient (0.050, fs);
        aRecent = onePoleCoefficient (10.0, fs);
        aGain = onePoleCoefficient (0.030, fs);
        reset();
    }

    void reset() noexcept
    {
        state = {};
        dryEnergy = wetEnergy = fast = recent = heard = 0.0;
        targetGain = gain = 1.0;
        counter = 0;
    }

    /** One frame of the aligned input and of the output; returns the gain of the output. */
    double process (const double* dry, const double* wet, int channels, bool enabled, bool voice = false) noexcept
    {
        const double a = voice ? aVoiceEnergy : aEnergy;
        double d = 0.0, w = 0.0;
        for (int c = 0; c < channels; ++c)
        {
            const double x = weighted (state[(std::size_t) c], dry[c]), y = weighted (state[(std::size_t) c + 2], wet[c]);
            d += x * x;
            w += y * y;
        }
        fast += aFast * (d - fast);
        recent = std::max (fast, recent * aRecent);
        if (fast > 1.0e-7 && fast > 0.01 * recent)
        {
            dryEnergy += a * (d - dryEnergy);
            wetEnergy += a * (w - wetEnergy);
            heard += 1.0;
        }
        if (++counter >= 32)
        {
            counter = 0;
            double db = 0.0;
            if (enabled && dryEnergy > 1.0e-9 && wetEnergy > 1.0e-12)
            {
                db = 10.0 * std::log10 (dryEnergy / wetEnergy) * (1.0 - std::exp (-heard / (0.1 * fs)));
                db = std::abs (db) < 0.001 ? 0.0 : std::clamp (db, -kMaxDb, kMaxDb);
            }
            targetGain = db == 0.0 ? 1.0 : dbToAmplitude (db);
        }
        gain = targetGain + aGain * (gain - targetGain);
        if (std::abs (gain - targetGain) < 1.0e-9)
            gain = targetGain;
        return gain;
    }

    [[nodiscard]] double gainDb() const noexcept { return amplitudeToDb (gain); }

    static constexpr double kEnergyTauS = 0.5, kVoiceEnergyTauS = 0.2;

private:
    using State = std::array<std::array<double, 2>, 2>;

    double weighted (State& s, double x) const noexcept
    {
        for (std::size_t i = 0; i < 2; ++i)
        {
            const auto& c = coef[i];
            const double y = c[0] * x + s[i][0];
            s[i][0] = c[1] * x - c[3] * y + s[i][1];
            s[i][1] = c[2] * x - c[4] * y;
            x = y;
        }
        return x;
    }

    double fs = 48000.0;
    std::array<std::array<double, 5>, 2> coef {}; // b0 b1 b2 a1 a2
    std::array<State, 4> state {};                // input 1, 2, output 1, 2
    double aEnergy = 0.0, aVoiceEnergy = 0.0, aFast = 0.0, aRecent = 0.0, aGain = 0.0;
    double dryEnergy = 0.0, wetEnergy = 0.0, fast = 0.0, recent = 0.0, heard = 0.0;
    double targetGain = 1.0, gain = 1.0;
    int counter = 0;
};

} // namespace zygote::pitch
