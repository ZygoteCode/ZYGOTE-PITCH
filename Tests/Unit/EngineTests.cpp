// Pitch Transformation Engine paths: phase vocoder, PSOLA, granular (docs/MATHEMATICS.md section 3).
#include "DSP/Core/Fft.h"
#include "DSP/Core/MathUtils.h"
#include "DSP/Engines/PsolaShifter.h"
#include "DSP/Engines/SpectralShifter.h"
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
using Layout = SpectralShifter::Layout;
constexpr Layout kLowLatency { 512, 256, 4, 11, 10, 13 }, kBalanced { 2048, 1024, 4, 11, 11, 14 }, kHigh { 2048, 3072, 4, 12, 11, 14 };

struct PvRun
{
    Signal y;
    int latency = 0;
    bool harmonic = false;      // state of the last frame
    double severalNotes = 0.0;  // last sample
    int onsets = 0;
};

/** f0: what the frame callback reports (0: unvoiced). Output not aligned (delayed by the latency). */
PvRun runPv (const Signal& x, double semitones, const Layout& layout, double f0 = 0.0, double transientBlend = 0.0)
{
    SpectralShifter pv;
    pv.prepare (kFs, 14, layout.span, 1);
    pv.configure (layout);
    pv.setTransientBlend (transientBlend);
    pv.setFrameCallback ([f0] (SpectralShifter::FrameView& v) { v.f0Hz = f0; v.f0Confidence = f0 > 0.0 ? 0.95 : 0.0; });
    PvRun out;
    out.y.resize (x.size());
    std::vector<double> ratio (x.size(), semitonesToRatio (semitones)), several (x.size());
    const double* in[1] = { x.data() };
    double* y[1] = { out.y.data() };
    pv.process (in, y, 1, (int) x.size(), ratio.data(), nullptr, several.data());
    out.latency = pv.latency();
    out.harmonic = pv.lastFrameHarmonic();
    out.severalNotes = several.back();
    out.onsets = pv.onsetCount();
    return out;
}

/** Sum of harmonic notes with 1 / k partials below 4 kHz. */
Signal chord (std::initializer_list<double> notes, double seconds)
{
    Signal x ((std::size_t) (seconds * kFs), 0.0);
    std::mt19937 rng (5);
    std::uniform_real_distribution<double> u (0.0, kTwoPi);
    for (double f : notes)
        for (int k = 1; k * f < 4000.0; ++k)
        {
            const double p = u (rng);
            for (std::size_t i = 0; i < x.size(); ++i)
                x[i] += 0.12 / k * std::sin (kTwoPi * k * f * (double) i / kFs + p);
        }
    return x;
}

/** Energy more than 8 Hz (and 10 cents) away from the partials k f r of the notes, relative to the partials (dB), in the
    last 65536 samples but 1000. */
double energyOffPartials (const Signal& y, std::initializer_list<double> notes, double r)
{
    const std::size_t n = 1 << 16, start = y.size() - n - 1000;
    std::vector<double> buf (n);
    for (std::size_t i = 0; i < n; ++i)
        buf[i] = y[start + i] * (0.5 - 0.5 * std::cos (kTwoPi * (double) i / (double) n));
    RealFft fft;
    fft.prepare (16);
    std::vector<RealFft::Complex> spec ((std::size_t) fft.numBins());
    fft.forward (buf.data(), spec.data());
    double on = 0.0, off = 0.0;
    for (int k = 40; k < fft.numBins(); ++k)
    {
        const double f = k * kFs / (double) n;
        bool near = false;
        for (double note : notes)
        {
            const double h = std::max (1.0, std::round (f / (note * r)));
            near = near || std::abs (f - h * note * r) < std::max (8.0, 0.006 * f);
        }
        (near ? on : off) += std::norm (spec[(std::size_t) k]);
    }
    return 10.0 * std::log10 (off / on);
}

PsolaShifter::PitchInfo fixedPeriod (double f0) { return { kFs / f0, 0.99 }; }
} // namespace

TEST_CASE ("Phase vocoder at ratio 1 is a pure delay of its latency", "[engine][pv]")
{
    const auto layout = GENERATE (kLowLatency, kBalanced, kHigh);
    const auto x = vowel (kFs, 1.0, 150.0, kVowelA);
    const auto run = runPv (x, 0.0, layout, 150.0);
    CHECK (run.latency == layout.reach + layout.span / 2 - 1);
    double worst = 0.0;
    for (std::size_t i = (std::size_t) run.latency + 4096; i < x.size(); ++i)
        worst = std::max (worst, std::abs (run.y[i] - x[i - (std::size_t) run.latency]));
    CHECK (worst < 1.0e-12);
}

TEST_CASE ("Phase vocoder transposes harmonic signals accurately", "[engine][pv]")
{
    const double f0 = GENERATE (110.0, 220.0, 440.0);
    const double st = GENERATE (-12.0, -5.0, 2.0, 7.0, 12.0);
    const bool voiced = GENERATE (true, false); // harmonic and generic mode
    const auto x = harmonic (kFs, 2.0, f0);
    const auto run = runPv (x, st, kBalanced, voiced ? f0 : 0.0);
    CHECK (run.harmonic == voiced);
    const double target = f0 * semitonesToRatio (st);
    const double measured = measureF0 (run.y, kFs, 0.4);
    INFO ("f0 " << f0 << " shift " << st << " target " << target << " measured " << measured);
    REQUIRE (measured > 0.0);
    CHECK (std::abs (centsBetween (measured, target)) < 1.0);
}

TEST_CASE ("Phase vocoder moves every partial of a chord on its own", "[engine][pv][chords]")
{
    // The defect of 0.2.0 this engine was written for: with 2048-point frames the partials of a chord share
    // spectral peaks and the output of a minor triad held spurious energy only 5-10 dB below the notes.
    const double st = GENERATE (-5.0, 5.0, 12.0);
    const auto layout = GENERATE (kBalanced, kHigh);
    const auto notes = { 220.0, 261.63, 329.63 };
    const auto run = runPv (chord (notes, 2.4), st, layout);
    const double off = energyOffPartials (run.y, notes, semitonesToRatio (st));
    INFO ("shift " << st << ", reach " << layout.reach << ": energy off the partials " << off << " dB");
    CHECK (off < -35.0);
}

TEST_CASE ("A chord whose common period the tracker follows is not shifted as one voice", "[engine][pv][chords]")
{
    // Equal-tempered major tenth over an octave: nearly harmonics 1, 2, 5 of 130.81 Hz, but the third is 14 cents
    // sharp. Treated as one voice its partials would land on the wrong frequencies.
    const auto notes = { 130.81, 261.63, 659.26 };
    const auto run = runPv (chord (notes, 3.0), 7.0, kBalanced, 131.4);
    INFO ("several notes " << run.severalNotes << ", harmonic " << run.harmonic);
    CHECK (run.severalNotes == 1.0);
    CHECK_FALSE (run.harmonic);
    CHECK (energyOffPartials (run.y, notes, semitonesToRatio (7.0)) < -30.0);
    // A real harmonic series stays one voice.
    const auto voice = runPv (harmonic (kFs, 2.0, 131.4), 7.0, kBalanced, 131.4);
    CHECK (voice.harmonic);
    CHECK (voice.severalNotes == 0.0);
}

TEST_CASE ("Phase vocoder keeps the phase relations between harmonics, with and without vibrato", "[engine][pv][shape]")
{
    // A harmonic signal with fixed random phases theta_h. delta_h = theta_h - h theta_1 does not depend on the time
    // origin and fixes the waveform of a period; a shift that keeps the shape keeps delta_h. The f0 follows
    // f0 (1 + d sin (2 pi 5.5 t)); harmonic h is fitted in 25 ms Hann windows by demodulation with h times the exact
    // phase of the fundamental. 0.2.0 lost the relations under vibrato (14-48 degrees).
    const double cents = GENERATE (0.0, 50.0);
    const double st = GENERATE (-12.0, -5.0, 5.0, 12.0);
    const auto layout = GENERATE (kLowLatency, kBalanced);
    const double f0 = 170.0, r = semitonesToRatio (st), depth = std::exp2 (cents / 1200.0) - 1.0;
    constexpr int harmonics = 10;
    std::array<double, harmonics + 1> theta {};
    std::mt19937 rng (7);
    std::uniform_real_distribution<double> u (-kPi, kPi);
    for (auto& t : theta)
        t = u (rng);
    const std::size_t n = (std::size_t) (2.0 * kFs);
    std::vector<double> phase (n), hz (n);
    Signal x (n);
    double p = 0.0;
    for (std::size_t i = 0; i < n; ++i)
    {
        hz[i] = f0 * (1.0 + depth * std::sin (kTwoPi * 5.5 * (double) i / kFs));
        p += kTwoPi * hz[i] / kFs;
        phase[i] = p;
        for (int h = 1; h <= harmonics; ++h)
            x[i] += 0.3 / h * std::cos (h * p + theta[(std::size_t) h]);
    }
    SpectralShifter pv;
    pv.prepare (kFs, 14, layout.span, 1);
    pv.configure (layout);
    pv.setFrameCallback ([&] (SpectralShifter::FrameView& v) {
        // What a tracker with 20 ms of delay would say.
        v.f0Time = v.endTime - 1000;
        v.f0Hz = v.f0Time > 0 ? hz[(std::size_t) v.f0Time] : f0;
        v.f0Confidence = 0.95;
    });
    Signal y (n);
    std::vector<double> ratio (n, r);
    const double* in[1] = { x.data() };
    double* out[1] = { y.data() };
    pv.process (in, out, 1, (int) n, ratio.data());
    double err = 0.0;
    int count = 0;
    const int len = 1200, lat = pv.latency();
    for (std::size_t c = 40000; c + 6000 < n; c += 1700, ++count)
    {
        std::array<double, harmonics + 1> ph {};
        for (int h = 1; h <= harmonics; ++h)
        {
            std::complex<double> z;
            for (int i = -len / 2; i < len / 2; ++i)
            {
                const std::size_t t = c + (std::size_t) (i + len) - (std::size_t) len;
                z += y[t + (std::size_t) lat] * (0.5 + 0.5 * std::cos (kTwoPi * i / len)) * std::polar (1.0, -h * r * (phase[t] - phase[c]));
            }
            ph[(std::size_t) h] = std::arg (z);
        }
        double e = 0.0, w = 0.0;
        for (int h = 2; h <= harmonics; ++h)
        {
            const double dIn = theta[(std::size_t) h] - h * theta[1], dOut = ph[(std::size_t) h] - h * ph[1];
            e += std::abs (princarg (dOut - dIn)) * 180.0 / kPi / h;
            w += 1.0 / h;
        }
        err += e / w;
    }
    err /= count;
    INFO ("vibrato " << cents << " cents, shift " << st << ", span " << layout.span << ": phase-relation error " << err << " deg");
    CHECK (pv.lastFrameHarmonic());
    CHECK (err < (cents > 0.0 ? 8.0 : 2.0));
}

TEST_CASE ("Phase vocoder keeps attacks: no pre-echo, untransposed attack on request", "[engine][pv][transient]")
{
    const auto layout = GENERATE (kLowLatency, kBalanced, kHigh);
    Signal x ((std::size_t) (1.5 * kFs), 0.0);
    std::mt19937 rng (3);
    std::normal_distribution<double> g (0.0, 1.0);
    const std::size_t hit = 36000;
    for (std::size_t i = hit; i < x.size(); ++i)
    {
        const double t = (double) (i - hit) / kFs;
        x[i] = 0.2 * std::exp (-t / 0.03) * g (rng) + 0.4 * std::exp (-t / 0.08) * std::sin (kTwoPi * 180.0 * t);
    }
    const auto shifted = runPv (x, 5.0, layout);
    REQUIRE (shifted.onsets == 1);
    const std::size_t lat = (std::size_t) shifted.latency;
    double before = 0.0, after = 0.0, attack = 0.0;
    for (std::size_t i = hit - 2880; i < hit - 96; ++i)
        before += shifted.y[i + lat] * shifted.y[i + lat];
    for (std::size_t i = hit; i < hit + 2880; ++i)
        after += shifted.y[i + lat] * shifted.y[i + lat];
    for (std::size_t i = hit; i < hit + 144; ++i) // the first 3 ms
        attack += shifted.y[i + lat] * shifted.y[i + lat];
    double attackIn = 0.0;
    for (std::size_t i = hit; i < hit + 144; ++i)
        attackIn += x[i] * x[i];
    INFO ("span " << layout.span << ", reach " << layout.reach << ": energy before the hit " << 10.0 * std::log10 (before / after + 1.0e-20)
                  << " dB, first 3 ms against the input " << 10.0 * std::log10 (attack / attackIn) << " dB");
    CHECK (before < 1.0e-6 * after);
    CHECK (std::abs (10.0 * std::log10 (attack / attackIn)) < 3.0);

    const auto kept = runPv (x, 5.0, layout, 0.0, 1.0);
    double worst = 0.0;
    for (std::size_t i = hit; i < hit + 240; ++i) // 5 ms of the untransposed attack
        worst = std::max (worst, std::abs (kept.y[i + lat] - x[i]));
    CHECK (worst < 1.0e-9);
}

TEST_CASE ("What lies between two harmonics stays between them", "[engine][pv][shape]")
{
    // A 200 Hz voice with a weak subharmonic at 300 Hz (alternating periods). An octave down it belongs at 150 Hz; moved
    // with the nearest harmonic it would land on 200 Hz, the second harmonic of the output.
    auto x = harmonic (kFs, 2.0, 200.0, 0.5);
    const double level = 0.01;
    for (std::size_t i = 0; i < x.size(); ++i)
        x[i] += level * std::sin (kTwoPi * 300.0 * (double) i / kFs);
    const auto run = runPv (x, -12.0, kBalanced, 200.0);
    REQUIRE (run.harmonic);
    const std::size_t n = 1 << 15, start = run.y.size() - n - 1000;
    std::complex<double> at150;
    for (std::size_t i = 0; i < n; ++i)
        at150 += run.y[start + i] * (1.0 - std::cos (kTwoPi * (double) i / (double) n)) * std::polar (1.0, -kTwoPi * 150.0 * (double) (start + i) / kFs);
    const double db = 20.0 * std::log10 (2.0 * std::abs (at150) / (double) n / level);
    INFO ("level at 150 Hz relative to the input's subharmonic " << db << " dB");
    CHECK (std::abs (db) < 1.5);
}

TEST_CASE ("Lip trills leave the one-voice mode, steady voices do not", "[engine][pv][trill]")
{
    const bool trill = GENERATE (true, false);
    auto x = harmonic (kFs, 1.5, 200.0);
    if (trill)
        for (std::size_t i = 0; i < x.size(); ++i)
            x[i] *= 0.55 + 0.45 * std::sin (kTwoPi * 26.0 * (double) i / kFs);
    CHECK (runPv (x, 5.0, kBalanced, 200.0).harmonic == ! trill);
}

TEST_CASE ("Linked channels of the phase vocoder keep their level difference", "[engine][pv][stereo]")
{
    const bool voiced = GENERATE (true, false);
    const auto l = harmonic (kFs, 1.0, 196.0);
    Signal r = l;
    for (double& v : r)
        v *= -0.5;
    SpectralShifter pv;
    pv.prepare (kFs, 14, 2048, 2);
    pv.configure (kBalanced);
    pv.setFrameCallback ([&] (SpectralShifter::FrameView& v) { v.f0Hz = voiced ? 196.0 : 0.0; v.f0Confidence = voiced ? 0.9 : 0.0; });
    Signal yl (l.size()), yr (l.size());
    std::vector<double> ratio (l.size(), semitonesToRatio (4.0));
    const double* in[2] = { l.data(), r.data() };
    double* out[2] = { yl.data(), yr.data() };
    pv.process (in, out, 2, (int) l.size(), ratio.data());
    double worst = 0.0;
    for (std::size_t i = 0; i < l.size(); ++i)
        worst = std::max (worst, std::abs (yr[i] + 0.5 * yl[i]));
    CHECK (worst < 1.0e-9);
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
