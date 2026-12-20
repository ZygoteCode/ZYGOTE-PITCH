// Pitch Transformation Engine paths: phase vocoder, PSOLA, granular (docs/MATHEMATICS.md section 3).
#include "DSP/Core/Fft.h"
#include "DSP/Core/MathUtils.h"
#include "DSP/Engines/PhaseVocoderShifter.h"
#include "DSP/Engines/PsolaShifter.h"
#include "Support/TestSignals.h"
#include <complex>
#include <random>
#include <sstream>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace zygote::pitch;
using namespace zp::test;

namespace
{
constexpr double kFs = 48000.0;

Signal runPv (const Signal& x, double semitones, int order, int overlap)
{
    PhaseVocoderShifter pv;
    pv.prepare (kFs, 13, 1);
    pv.configure (order, overlap);
    Signal y (x.size());
    std::vector<double> ratio (x.size(), semitonesToRatio (semitones));
    const double* in[1] = { x.data() };
    double* out[1] = { y.data() };
    pv.process (in, out, 1, (int) x.size(), ratio.data());
    return y;
}

PsolaShifter::PitchInfo fixedPeriod (double f0) { return { kFs / f0, 0.99 }; }
} // namespace

TEST_CASE ("Phase vocoder at ratio 1 is a pure delay of N - 1 samples", "[engine][pv]")
{
    const int order = GENERATE (11, 12);
    const auto x = vowel (kFs, 1.0, 150.0, kVowelA);
    const auto y = runPv (x, 0.0, order, 8);
    const int d = (1 << order) - 1;
    double worst = 0.0;
    for (std::size_t i = (std::size_t) d + 4096; i < x.size(); ++i)
        worst = std::max (worst, std::abs (y[i] - x[i - (std::size_t) d]));
    CHECK (worst < 1.0e-9);
}

TEST_CASE ("Phase vocoder transposes harmonic signals accurately", "[engine][pv]")
{
    const double f0 = GENERATE (110.0, 220.0, 440.0);
    const double st = GENERATE (-12.0, -5.0, 2.0, 7.0, 12.0);
    const auto x = harmonic (kFs, 2.0, f0);
    const auto y = runPv (x, st, 12, 8);
    const double target = f0 * semitonesToRatio (st);
    const double measured = measureF0 (y, kFs, 0.4);
    INFO ("f0 " << f0 << " shift " << st << " target " << target << " measured " << measured);
    REQUIRE (measured > 0.0);
    CHECK (std::abs (centsBetween (measured, target)) < 3.0);
}

TEST_CASE ("Phase vocoder output of steady partials carries no frame-rate modulation", "[engine][pv][modulation]")
{
    // Two steady partials (220 and 440 Hz) shifted by +5 st. Each region is translated by an integer
    // number of bins; if the translation is rounded against the peak bin instead of the partial's own
    // frequency, the frequency inside each frame misses the target by up to one bin and the
    // overlap-add of frames whose phases agree only at their centres modulates the partial
    // (sidebands at multiples of the frame rate fs / hop). Measured: energy away from the two target
    // partials, relative to them, in a long Hann-windowed spectrum of the steady part.
    const double st = GENERATE (5.0, -5.0, 7.0, 12.0);
    const int order = GENERATE (11, 12);
    Signal x ((std::size_t) (2.0 * kFs));
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / kFs;
        x[i] = 0.3 * std::cos (kTwoPi * 220.0 * t) + 0.3 * std::cos (kTwoPi * 440.0 * t + 1.0);
    }
    const auto y = runPv (x, st, order, 8);
    const std::size_t n = 1 << 16, start = y.size() - n - 1000;
    std::vector<double> buf (n);
    for (std::size_t i = 0; i < n; ++i)
        buf[i] = y[start + i] * (0.5 - 0.5 * std::cos (kTwoPi * (double) i / (double) n));
    zygote::pitch::RealFft fft;
    fft.prepare (16);
    std::vector<zygote::pitch::RealFft::Complex> spec ((std::size_t) fft.numBins());
    fft.forward (buf.data(), spec.data());
    const double binHz = kFs / (double) n, r = semitonesToRatio (st);
    double partial = 0.0, other = 0.0;
    for (int k = 1; k < fft.numBins(); ++k)
    {
        const double f = k * binHz, e = std::norm (spec[(std::size_t) k]);
        const bool near = std::abs (f - 220.0 * r) < 8.0 || std::abs (f - 440.0 * r) < 8.0;
        (near ? partial : other) += e;
    }
    const double ratioDb = 10.0 * std::log10 (other / partial);
    INFO ("shift " << st << " order " << order << ": energy away from the partials " << ratioDb << " dB");
    CHECK (ratioDb < -40.0);
}

TEST_CASE ("Phase vocoder keeps the phase relations between harmonics (shape-invariant locking)", "[engine][pv][shape]")
{
    // A steady harmonic signal with fixed random harmonic phases theta_h. delta_h = theta_h - h theta_1
    // does not depend on the time origin and fixes the waveform of a period; a shift that keeps the
    // shape keeps delta_h. Measured on the output by DFT at the exact harmonic frequencies over 20
    // periods. Locking off is the plain peak-based phase vocoder (each partial on its own).
    const double st = GENERATE (-12.0, -5.0, 5.0, 12.0);
    const int order = GENERATE (11, 12);
    const double f0 = 150.0, r = semitonesToRatio (st), fOut = f0 * r;
    const int harmonics = 10;
    std::array<double, harmonics + 1> theta {};
    std::mt19937 rng (7);
    std::uniform_real_distribution<double> u (-kPi, kPi);
    for (auto& t : theta)
        t = u (rng);
    Signal x ((std::size_t) (2.5 * kFs));
    for (std::size_t i = 0; i < x.size(); ++i)
        for (int h = 1; h <= harmonics; ++h)
            x[i] += 0.3 / h * std::cos (kTwoPi * h * f0 * (double) i / kFs + theta[(std::size_t) h]);
    auto run = [&] (bool locking) {
        PhaseVocoderShifter pv;
        pv.prepare (kFs, 13, 1);
        pv.configure (order, 8);
        pv.setHarmonicLocking (locking);
        pv.setFrameCallback ([&] (PhaseVocoderShifter::FrameView& v) { v.f0Hz = f0; v.f0Confidence = 0.99; });
        Signal y (x.size());
        std::vector<double> ratio (x.size(), r);
        const double* in[1] = { x.data() };
        double* out[1] = { y.data() };
        pv.process (in, out, 1, (int) x.size(), ratio.data());
        const std::size_t start = (std::size_t) (1.5 * kFs), len = (std::size_t) std::lround (20.0 * kFs / fOut);
        std::array<double, harmonics + 1> ph {};
        for (int h = 1; h <= harmonics; ++h)
        {
            std::complex<double> c;
            for (std::size_t i = 0; i < len; ++i)
                c += y[start + i] * std::polar (1.0, -kTwoPi * h * fOut * (double) i / kFs);
            ph[(std::size_t) h] = std::arg (c);
        }
        double err = 0.0, wsum = 0.0;
        for (int h = 2; h <= harmonics; ++h)
        {
            const double dIn = theta[(std::size_t) h] - h * theta[1], dOut = ph[(std::size_t) h] - h * ph[1];
            const double d = std::abs (princarg (dOut - dIn)) * 180.0 / kPi;
            err += d / h;
            wsum += 1.0 / h;
        }
        return err / wsum;
    };
    const double locked = run (true), free = run (false);
    INFO ("shift " << st << " order " << order << ": phase-relation error locked " << locked << " deg, unlocked " << free << " deg");
    CHECK (locked < 5.0);
}

TEST_CASE ("PSOLA transposes monophonic voice accurately and keeps unvoiced input unchanged", "[engine][psola]")
{
    const double f0 = 150.0;
    const double st = GENERATE (-4.0, 3.0, 7.0);
    const auto x = vowel (kFs, 2.0, f0, kVowelA);
    PsolaShifter ps;
    ps.prepare (kFs, 1, 2600, 60.0);
    ps.setPitchQuery ([] (long long, long long) { return fixedPeriod (150.0); });
    Signal y (x.size());
    std::vector<double> ratio (x.size(), semitonesToRatio (st)), alpha (x.size(), 1.0);
    const double* in[1] = { x.data() };
    double* out[1] = { y.data() };
    ps.process (in, out, 1, (int) x.size(), ratio.data(), alpha.data());
    const double measured = measureF0 (y, kFs, 0.4);
    INFO ("shift " << st << " measured " << measured);
    CHECK (std::abs (centsBetween (measured, f0 * semitonesToRatio (st))) < 5.0);

    // Unvoiced (no pitch): grains at r = 1, alpha = 1 reproduce the input delayed by the latency.
    PsolaShifter uv;
    uv.prepare (kFs, 1, 2600, 60.0);
    uv.setPitchQuery ([] (long long, long long) { return PsolaShifter::PitchInfo {}; });
    const auto n = noise (kFs, 1.0, 0.1, 9);
    Signal z (n.size());
    const double* in2[1] = { n.data() };
    double* out2[1] = { z.data() };
    std::vector<double> r2 (n.size(), semitonesToRatio (st));
    uv.process (in2, out2, 1, (int) n.size(), r2.data(), alpha.data());
    double err = 0.0, ref = 0.0;
    for (std::size_t i = 10000; i < n.size(); ++i)
    {
        err += (z[i] - n[i - 2600]) * (z[i] - n[i - 2600]);
        ref += n[i - 2600] * n[i - 2600];
    }
    CHECK (10.0 * std::log10 (err / ref) < -60.0);
}

TEST_CASE ("PSOLA holds the last valid period through uncertain voice-like stretches", "[engine][psola][hold]")
{
    // A steady 150 Hz voice whose middle (0.8 .. 1.2 s) the tracker cannot call voiced but marks as
    // voice-like (fry, lip trill): with the hold it is transposed like its surroundings; without it
    // the stretch passes at its own pitch. A stretch that is not voice-like always passes.
    const double f0 = 150.0, st = 5.0;
    const auto x = vowel (kFs, 2.0, f0, kVowelA);
    auto run = [&] (double holdSeconds, bool holdable) {
        PsolaShifter ps;
        ps.prepare (kFs, 1, 2600, 60.0);
        ps.setHoldTime (holdSeconds);
        ps.setPitchQuery ([holdable] (long long when, long long) {
            const double sec = (double) when / kFs;
            if (sec >= 0.8 && sec < 1.2)
            {
                PsolaShifter::PitchInfo info;
                info.holdable = holdable;
                return info;
            }
            return fixedPeriod (150.0);
        });
        Signal y (x.size());
        std::vector<double> ratio (x.size(), semitonesToRatio (st)), alpha (x.size(), 1.0);
        const double* in[1] = { x.data() };
        double* out[1] = { y.data() };
        ps.process (in, out, 1, (int) x.size(), ratio.data(), alpha.data());
        // Middle of the stretch, in output time (latency 2600 samples).
        const auto a = (std::size_t) (0.9 * kFs) + 2600, b = (std::size_t) (1.1 * kFs) + 2600;
        return measureF0 (Signal (y.begin() + (long) a, y.begin() + (long) b), kFs, 0.0);
    };
    const double target = f0 * semitonesToRatio (st);
    const double held = run (0.6, true), passed = run (0.0, true), notVoiceLike = run (0.6, false);
    INFO ("held " << held << ", hold off " << passed << ", not voice-like " << notVoiceLike);
    CHECK (std::abs (centsBetween (held, target)) < 10.0);
    CHECK (std::abs (centsBetween (passed, f0)) < 10.0);
    CHECK (std::abs (centsBetween (notVoiceLike, f0)) < 10.0);
}

TEST_CASE ("Granular shifter transposes and is an exact delay at ratio 1", "[engine][granular]")
{
    GranularShifter gr;
    gr.prepare (kFs, 1);
    const auto x = harmonic (kFs, 2.0, 200.0);
    Signal y (x.size());
    std::vector<double> ratio (x.size(), 1.0);
    const double* in[1] = { x.data() };
    double* out[1] = { y.data() };
    gr.process (in, out, 1, (int) x.size(), ratio.data());
    const int d = gr.latency();
    double worst = 0.0;
    for (std::size_t i = (std::size_t) d + 10; i < x.size(); ++i)
        worst = std::max (worst, std::abs (y[i] - x[i - (std::size_t) d]));
    CHECK (worst < 1.0e-9);

    gr.reset();
    gr.setPitchQuery ([] (long long, long long) { return fixedPeriod (200.0); });
    std::fill (ratio.begin(), ratio.end(), semitonesToRatio (3.0));
    gr.process (in, out, 1, (int) x.size(), ratio.data());
    const double measured = measureF0 (y, kFs, 0.3);
    CHECK (std::abs (centsBetween (measured, 200.0 * semitonesToRatio (3.0))) < 5.0);
}

#include "DSP/ZIPTA/FormantProcessor.h"
