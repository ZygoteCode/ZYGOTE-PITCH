// ZIPTA end to end: latency, transparency, pitch and formant behaviour, stereo, real-time contract.
#include "DSP/Analysis/SpectralEnvelope.h"
#include "DSP/Core/Fft.h"
#include "DSP/ZIPTA/ZiptaProcessor.h"
#include "Support/AllocationCounter.h"
#include "Support/TestSignals.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <complex>
#include <random>
#include <sstream>

using namespace zygote::pitch;
using namespace zp::test;

namespace
{
constexpr double kFs = 48000.0;
using FSignal = std::vector<float>;

FSignal toFloat (const Signal& x)
{
    FSignal y (x.size());
    for (std::size_t i = 0; i < x.size(); ++i)
        y[i] = (float) x[i];
    return y;
}
Signal toDouble (const FSignal& x)
{
    Signal y (x.size());
    for (std::size_t i = 0; i < x.size(); ++i)
        y[i] = x[i];
    return y;
}

std::vector<FSignal> render (const std::vector<FSignal>& in, const ZiptaParameters& p, int block = 512, unsigned seed = 0,
                             int* latency = nullptr)
{
    ZiptaProcessor z;
    z.setParameters (p);
    z.prepare (kFs, 4096, (int) in.size());
    if (latency != nullptr)
        *latency = z.getLatencySamples();
    auto out = in;
    std::mt19937 rng (seed);
    std::uniform_int_distribution<int> d (1, 2000);
    const int total = (int) in[0].size();
    for (int off = 0; off < total;)
    {
        const int len = std::min (total - off, seed != 0 ? d (rng) : block);
        float* ptr[2] = { out[0].data() + off, in.size() > 1 ? out[1].data() + off : nullptr };
        z.process (ptr, (int) in.size(), len);
        off += len;
    }
    return out;
}

ZiptaParameters transparent (double semis = 0.0)
{
    auto p = modeDefaults (ProcessingMode::Transparent);
    p.algorithm = Algorithm::PhaseVocoder;
    p.pitchSemitones = semis;
    p.autoLevel = false; // the tests look at the engine itself
    return p;
}

/** Mean true-envelope level (dB) of a signal around frequency f, over several frames. */
double envelopeDb (const Signal& x, double f, double f0)
{
    constexpr int order = 12, n = 1 << order;
    RealFft fft;
    fft.prepare (order);
    SpectralEnvelope env;
    env.prepare (order, kFs);
    std::vector<double> frame (n), logMag (n / 2 + 1), e (n / 2 + 1);
    std::vector<RealFft::Complex> spec (n / 2 + 1);
    double acc = 0.0;
    int frames = 0;
    for (std::size_t start = x.size() / 3; start + n < x.size() - 4800; start += n / 2)
    {
        for (int i = 0; i < n; ++i)
            frame[(std::size_t) i] = x[start + (std::size_t) i] * (0.5 - 0.5 * std::cos (kTwoPi * i / n));
        fft.forward (frame.data(), spec.data());
        for (int k = 0; k <= n / 2; ++k)
            logMag[(std::size_t) k] = std::log (std::abs (spec[(std::size_t) k]) + 1.0e-12);
        env.estimate (logMag.data(), f0, e.data(), 8);
        const double b = f / (kFs / n);
        const int i = (int) b;
        acc += 20.0 / std::log (10.0) * (e[(std::size_t) i] + (b - i) * (e[(std::size_t) i + 1] - e[(std::size_t) i]));
        ++frames;
    }
    return acc / std::max (frames, 1);
}
/** Mean true-envelope curve (dB per bin, N = 4096) of a signal over its steady part. */
std::vector<double> meanEnvelopeDb (const Signal& x, double f0, bool harmonicPeaks = false)
{
    constexpr int order = 12, n = 1 << order;
    RealFft fft;
    fft.prepare (order);
    SpectralEnvelope env;
    env.prepare (order, kFs);
    std::vector<double> frame (n), logMag (n / 2 + 1), e (n / 2 + 1), acc (n / 2 + 1, 0.0);
    std::vector<RealFft::Complex> spec (n / 2 + 1);
    int frames = 0;
    for (std::size_t start = x.size() / 3; start + n < x.size() - 4800; start += n / 2)
    {
        for (int i = 0; i < n; ++i)
            frame[(std::size_t) i] = x[start + (std::size_t) i] * (0.5 - 0.5 * std::cos (kTwoPi * i / n));
        fft.forward (frame.data(), spec.data());
        for (int k = 0; k <= n / 2; ++k)
            logMag[(std::size_t) k] = std::log (std::abs (spec[(std::size_t) k]) + 1.0e-12);
        if (harmonicPeaks)
            env.estimateHarmonic (logMag.data(), f0, e.data());
        else
            env.estimate (logMag.data(), f0, e.data(), 6);
        for (int k = 0; k <= n / 2; ++k)
            acc[(std::size_t) k] += 20.0 / std::log (10.0) * e[(std::size_t) k];
        ++frames;
    }
    for (double& v : acc)
        v /= std::max (frames, 1);
    return acc;
}

double curveAt (const std::vector<double>& c, double f)
{
    const double b = f / (kFs / (double) ((c.size() - 1) * 2));
    const int i = std::clamp ((int) b, 0, (int) c.size() - 2);
    return c[(std::size_t) i] + (b - i) * (c[(std::size_t) i + 1] - c[(std::size_t) i]);
}

/** Levels (dB) of the harmonics k f0 (index k, up to 4 kHz), from a 2^15-point Hann spectrum of the
    steady part: the largest magnitude within +-2 bins of each harmonic. */
std::vector<double> harmonicLevelsDb (const Signal& x, double f0)
{
    constexpr int order = 15, n = 1 << order;
    RealFft fft;
    fft.prepare (order);
    std::vector<double> frame (n);
    std::vector<RealFft::Complex> spec (n / 2 + 1);
    const std::size_t start = x.size() - (std::size_t) n - 4800;
    for (int i = 0; i < n; ++i)
        frame[(std::size_t) i] = x[start + (std::size_t) i] * (0.5 - 0.5 * std::cos (kTwoPi * i / n));
    fft.forward (frame.data(), spec.data());
    std::vector<double> out (1, -200.0);
    for (int k = 1; k * f0 < 4000.0; ++k)
    {
        const int c = (int) std::lround (k * f0 / (kFs / n));
        double m = 0.0;
        for (int q = c - 2; q <= c + 2; ++q)
            m = std::max (m, std::abs (spec[(std::size_t) q]));
        out.push_back (20.0 * std::log10 (m + 1.0e-12));
    }
    return out;
}

double rmsAboutMean (const std::vector<double>& d)
{
    double mean = 0.0, acc = 0.0;
    for (double v : d)
        mean += v;
    mean /= (double) std::max<std::size_t> (d.size(), 1);
    for (double v : d)
        acc += (v - mean) * (v - mean);
    return std::sqrt (acc / (double) std::max<std::size_t> (d.size(), 1));
}
} // namespace

TEST_CASE ("Reported latency matches every quality and algorithm", "[zipta][latency]")
{
    for (int q = 0; q < kNumQualities; ++q)
        for (int a = 0; a < kNumAlgorithms; ++a)
        {
            auto p = modeDefaults (ProcessingMode::Vocal);
            p.quality = (QualityMode) q;
            p.algorithm = (Algorithm) a;
            ZiptaProcessor z;
            z.setParameters (p);
            z.prepare (kFs, 512, 2);
            INFO ("quality " << qualityName ((QualityMode) q) << " algorithm " << algorithmName ((Algorithm) a));
            CHECK (z.getLatencySamples() == ZiptaProcessor::latencyFor (p, kFs));
            CHECK (z.getLatencySamples() > 0);
        }
    auto p = transparent();
    p.quality = QualityMode::Balanced;
    CHECK (ZiptaProcessor::latencyFor (p, kFs) == 2047);
    p.quality = QualityMode::High;
    CHECK (ZiptaProcessor::latencyFor (p, kFs) == 4095);
    p.quality = QualityMode::LowLatency;
    p.algorithm = Algorithm::Auto;
    CHECK (ZiptaProcessor::latencyFor (p, kFs) == 511); // vocoder with short frames, 10.6 ms
    p.mode = ProcessingMode::Creative;
    CHECK (ZiptaProcessor::latencyFor (p, kFs) == 600); // granular, 12.5 ms
}

TEST_CASE ("Low Latency keeps the formants", "[zipta][latency][formant]")
{
    // Up to 0.2.0 Low Latency was the granular engine, whose formants follow the pitch (harmonic-level error of the
    // vowel at +5 st: 9-15 dB).
    const double f0 = GENERATE (110.0, 150.0, 220.0);
    const double st = GENERATE (-5.0, 5.0);
    const double r = semitonesToRatio (st);
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.quality = QualityMode::LowLatency;
    p.pitchSemitones = st;
    const auto x = vowel (kFs, 2.0, f0, kVowelA, 0.4);
    const auto y = toDouble (render ({ toFloat (x) }, p)[0]);
    const auto levels = harmonicLevelsDb (y, f0 * r);
    std::vector<double> d;
    for (std::size_t k = 1; k < levels.size(); ++k)
    {
        const double f = (double) k * f0 * r;
        if (f >= 300.0 && f <= 3500.0 && f / r >= 300.0 && f / r <= 3500.0)
            d.push_back (levels[k] - 20.0 * std::log10 (envelopeAt (f, kVowelA)));
    }
    INFO ("f0 " << f0 << " shift " << st << ": harmonic-level error " << rmsAboutMean (d) << " dB");
    CHECK (rmsAboutMean (d) < 5.0);
}

TEST_CASE ("AUTO LEVEL keeps the loudness and is exactly neutral without a transposition", "[zipta][level]")
{
    const double st = GENERATE (-12.0, 5.0, 12.0);
    const auto x = toFloat (vowel (kFs, 4.0, 180.0, kVowelA, 0.3));
    auto energyDb = [] (const FSignal& s, std::size_t from, std::size_t to) {
        double e = 0.0;
        for (std::size_t i = from; i < to; ++i)
            e += (double) s[i] * s[i];
        return 10.0 * std::log10 (e / (double) (to - from) + 1.0e-20);
    };
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.pitchSemitones = st;
    p.autoLevel = true;
    int lat = 0;
    const auto on = render ({ x }, p, 512, 0, &lat)[0];
    p.autoLevel = false;
    const auto off = render ({ x }, p)[0];
    const double in = energyDb (x, 96000, 144000), a = energyDb (on, 96000 + (std::size_t) lat, 144000 + (std::size_t) lat),
                 b = energyDb (off, 96000 + (std::size_t) lat, 144000 + (std::size_t) lat);
    INFO ("shift " << st << ": level change " << b - in << " dB without, " << a - in << " dB with AUTO LEVEL");
    CHECK (std::abs (a - in) < 1.5); // the gain matches the K-weighted loudness, not the plain energy
    CHECK (std::abs (a - in) < std::abs (b - in) + 0.5);

    p.autoLevel = true;
    p.pitchSemitones = 0.0;
    const auto same = render ({ x }, p, 512, 0, &lat)[0];
    float worst = 0.0f;
    for (std::size_t i = (std::size_t) lat + 4096; i < x.size(); ++i)
        worst = std::max (worst, std::abs (same[i] - x[i - (std::size_t) lat]));
    CHECK (worst < 1.0e-6f);
}

TEST_CASE ("The loudness matcher follows a level change, holds it through pauses and is limited", "[zipta][level]")
{
    LoudnessMatcher m;
    m.prepare (kFs);
    const auto x = harmonic (kFs, 1.0, 220.0, 0.4);
    auto run = [&] (double wetGain, double dryGain, int samples) {
        double g = 1.0;
        for (int i = 0; i < samples; ++i)
        {
            const double d = dryGain * x[(std::size_t) i % x.size()], w = wetGain * d;
            g = m.process (&d, &w, 1, true);
        }
        return amplitudeToDb (g);
    };
    CHECK (std::abs (run (0.5, 1.0, 96000) - 6.02) < 0.05);
    CHECK (std::abs (run (0.5, 1.0e-4, 96000) - 6.02) < 0.05); // a pause with a little noise: held
    CHECK (std::abs (run (0.01, 1.0, 144000) - 12.0) < 0.05);  // limited
    m.reset();
    CHECK (run (1.0, 1.0, 48000) == 0.0);
}

TEST_CASE ("Chords stay clean in the default mode", "[zipta][chords]")
{
    // Vocal, Balanced, Auto (hybrid): PSOLA must not take a chord for a voice. Before 0.3.0 the spurious energy of
    // these chords was between -5 and +2 dB.
    struct Chord { std::array<double, 4> notes; };
    const auto c = GENERATE (Chord { { 220.0, 261.63, 329.63, 0.0 } }, Chord { { 261.63, 329.63, 392.0, 0.0 } },
                             Chord { { 174.61, 220.0, 261.63, 329.63 } });
    const double st = 5.0, r = semitonesToRatio (st);
    Signal x ((std::size_t) (2.6 * kFs), 0.0);
    for (double f : c.notes)
        for (int k = 1; f > 0.0 && k * f < 4000.0; ++k)
            for (std::size_t i = 0; i < x.size(); ++i)
                x[i] += 0.1 / k * std::sin (kTwoPi * k * f * (double) i / kFs + 1.7 * k + f);
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.pitchSemitones = st;
    const auto y = toDouble (render ({ toFloat (x) }, p)[0]);
    constexpr int order = 16, n = 1 << order;
    RealFft fft;
    fft.prepare (order);
    std::vector<double> frame (n);
    std::vector<RealFft::Complex> spec (n / 2 + 1);
    const std::size_t start = y.size() - (std::size_t) n - 1000;
    for (int i = 0; i < n; ++i)
        frame[(std::size_t) i] = y[start + (std::size_t) i] * (0.5 - 0.5 * std::cos (kTwoPi * i / n));
    fft.forward (frame.data(), spec.data());
    double on = 0.0, off = 0.0;
    for (int k = 80; k <= n / 2; ++k)
    {
        const double f = k * kFs / n;
        bool near = false;
        for (double note : c.notes)
            near = near || (note > 0.0 && std::abs (f - std::max (1.0, std::round (f / (note * r))) * note * r) < std::max (8.0, 0.006 * f));
        (near ? on : off) += std::norm (spec[(std::size_t) k]);
    }
    INFO ("first note " << c.notes[0] << " Hz: energy off the partials " << 10.0 * std::log10 (off / on) << " dB");
    CHECK (10.0 * std::log10 (off / on) < -30.0);
}

TEST_CASE ("Neutral settings are transparent: the output is the input delayed by the latency", "[zipta][transparency]")
{
    // In every mode and engine; up to 0.2.0 PSOLA (and with it the default mode) returned the waveform moved by a
    // fraction of a period.
    const auto x = toFloat (vowel (kFs, 1.5, 140.0, kVowelA, 0.4));
    int lat = 0;
    ZiptaParameters p = modeDefaults ((ProcessingMode) GENERATE (range (0, kNumModes)));
    p.algorithm = (Algorithm) GENERATE (range (0, kNumAlgorithms));
    const auto y = render ({ x }, p, 512, 0, &lat);
    double worst = 0.0;
    for (std::size_t i = (std::size_t) lat + 4800; i < x.size(); ++i)
        worst = std::max (worst, (double) std::abs (y[0][i] - x[i - (std::size_t) lat]));
    CHECK (worst < 2.0e-6);
}

TEST_CASE ("Bypass and mix 0 deliver the delayed input exactly", "[zipta][transparency]")
{
    const auto x = toFloat (vowel (kFs, 1.0, 180.0, kVowelI, 0.4));
    auto p = transparent (5.0);
    p.bypass = true;
    int lat = 0;
    const auto y = render ({ x }, p, 256, 0, &lat);
    for (std::size_t i = (std::size_t) lat + 2400; i < x.size(); ++i)
        REQUIRE (y[0][i] == x[i - (std::size_t) lat]);
    p.bypass = false;
    p.mix = 0.0;
    const auto z = render ({ x }, p, 256);
    for (std::size_t i = (std::size_t) lat + 2400; i < x.size(); ++i)
        REQUIRE (std::abs (z[0][i] - x[i - (std::size_t) lat]) < 1.0e-7f);
}

TEST_CASE ("End-to-end pitch accuracy in cents", "[zipta][pitch]")
{
    const double f0 = GENERATE (110.0, 220.0, 440.0);
    const double st = GENERATE (-12.0, -5.0, -1.0, 1.0, 5.0, 12.0);
    const auto x = toFloat (harmonic (kFs, 2.0, f0, 0.4));
    const auto y = render ({ x }, transparent (st));
    const double measured = measureF0 (toDouble (y[0]), kFs, 0.5);
    INFO ("f0 " << f0 << " shift " << st << " measured " << measured);
    REQUIRE (measured > 0.0);
    CHECK (std::abs (centsBetween (measured, f0 * semitonesToRatio (st))) < 5.0);
}

TEST_CASE ("Formant preservation keeps the vowel envelope through a pitch shift", "[zipta][formant]")
{
    // Ground truth: the output harmonic at f = k f0' should have the analytic envelope's level at f
    // (up to a constant). Measured on the harmonics themselves, not through a second envelope
    // estimate. The bound is relative to what an ideal processor using the same true-envelope
    // estimate could reach: d_k = (E(f) - env(f)) - (E(f / r) - env(f / r)), E estimated on the input.
    const double st = GENERATE (-12.0, -5.0, 5.0, 12.0);
    const double f0 = 150.0, r = semitonesToRatio (st), f0Out = f0 * r;
    const auto x = vowel (kFs, 2.5, f0, kVowelA, 0.4);
    auto p = transparent (st);
    p.preserve = 1.0;
    const auto kept = toDouble (render ({ toFloat (x) }, p)[0]);
    p.preserve = 0.0;
    const auto moved = toDouble (render ({ toFloat (x) }, p)[0]);

    const auto levelsKept = harmonicLevelsDb (kept, f0Out);
    const auto levelsMoved = harmonicLevelsDb (moved, f0Out);
    const auto e = meanEnvelopeDb (x, f0);
    std::vector<double> dKept, dMoved, dIdeal;
    for (std::size_t k = 1; k < levelsKept.size(); ++k)
    {
        // Only where both the output frequency and its source f / r lie in the vowel's band: beyond
        // F4 the synthetic envelope falls by tens of dB (four resonators in cascade) and nothing can
        // be restored there without amplifying what is not signal.
        const double f = (double) k * f0Out;
        if (f < 300.0 || f > 3500.0 || f / r < 300.0 || f / r > 3500.0)
            continue;
        const double truth = 20.0 * std::log10 (envelopeAt (f, kVowelA));
        const double truthSrc = 20.0 * std::log10 (envelopeAt (f / r, kVowelA));
        dKept.push_back (levelsKept[k] - truth);
        dMoved.push_back (levelsMoved[k] - truth);
        dIdeal.push_back ((curveAt (e, f) - truth) - (curveAt (e, f / r) - truthSrc));
    }
    const double errKept = rmsAboutMean (dKept), errMoved = rmsAboutMean (dMoved), floor = rmsAboutMean (dIdeal);
    INFO ("shift " << st << ": harmonic-level error with preservation " << errKept << " dB, without " << errMoved
                   << " dB, estimator floor " << floor << " dB");
    CHECK (errKept < floor + 1.0);
    CHECK (errMoved > errKept + 3.0);
}

TEST_CASE ("Formant preservation adds no energy outside the source band", "[zipta][formant]")
{
    // A harmonic signal band-limited to 9 kHz, shifted down. Without preservation the band edge moves to 9 kHz * r;
    // with it the envelope stays where it was, so the output may reach 9 kHz but not beyond. Above the edge the output
    // must stay at the level of the processing's own leakage: preservation must not boost what the source does not
    // have. (Until 0.3.0 the preserved output also ended at 9 kHz * r: the envelope came back by gain, which there
    // had nothing to work on.)
    const double st = GENERATE (-1.0, -5.0, -12.0);
    const double r = semitonesToRatio (st);
    const auto x = toFloat (harmonic (kFs, 2.0, 220.0, 0.4));
    auto p = transparent (st);
    auto bandEnergyDb = [&] (const Signal& y, double lo, double hi) {
        constexpr int order = 15, n = 1 << order;
        RealFft fft;
        fft.prepare (order);
        std::vector<double> frame (n);
        std::vector<RealFft::Complex> spec (n / 2 + 1);
        const std::size_t start = y.size() - (std::size_t) n - 4800;
        for (int i = 0; i < n; ++i)
            frame[(std::size_t) i] = y[start + (std::size_t) i] * (0.5 - 0.5 * std::cos (kTwoPi * i / n));
        fft.forward (frame.data(), spec.data());
        double e = 0.0;
        for (int k = (int) (lo / (kFs / n)); k <= (int) (hi / (kFs / n)) && k <= n / 2; ++k)
            e += std::norm (spec[(std::size_t) k]);
        return 10.0 * std::log10 (e + 1.0e-30);
    };
    p.preserve = 1.0;
    const auto kept = toDouble (render ({ x }, p)[0]);
    p.preserve = 0.0;
    const auto plain = toDouble (render ({ x }, p)[0]);
    const double edge = 9000.0 * r + 400.0;
    const double total = bandEnergyDb (kept, 50.0, 23000.0);
    const double outKept = bandEnergyDb (kept, 9400.0, 23000.0) - total;
    const double outPlain = bandEnergyDb (plain, edge, 23000.0) - bandEnergyDb (plain, 50.0, 23000.0);
    INFO ("shift " << st << ": energy above 9400 Hz with preservation " << outKept << " dB, above " << edge << " Hz without " << outPlain << " dB");
    CHECK (outKept < -60.0);
    CHECK (outKept < std::max (outPlain + 6.0, -100.0));
}

TEST_CASE ("Formant shift without pitch shift keeps the fundamental and moves the envelope", "[zipta][formant]")
{
    // Ground truth as in the preservation test: after a +4 semitone formant shift at unchanged pitch
    // the harmonic k f0 should carry the level of the analytic envelope at k f0 / alpha.
    const double f0 = 160.0, alpha = semitonesToRatio (4.0);
    const auto x = vowel (kFs, 2.5, f0, kVowelA, 0.4);
    auto p = transparent (0.0);
    p.formantSemitones = 4.0;
    const auto y = toDouble (render ({ toFloat (x) }, p)[0]);
    const double measured = measureF0 (y, kFs, 0.5);
    CHECK (std::abs (centsBetween (measured, f0)) < 3.0);

    const auto levels = harmonicLevelsDb (y, f0);
    const auto e = meanEnvelopeDb (x, f0);
    std::vector<double> dMoved, dSame, dIdeal;
    for (std::size_t k = 1; k < levels.size(); ++k)
    {
        const double f = (double) k * f0;
        if (f < 300.0 || f > 3500.0 || f / alpha < 300.0 || f / alpha > 3500.0)
            continue;
        const double moved = 20.0 * std::log10 (envelopeAt (f / alpha, kVowelA));
        const double same = 20.0 * std::log10 (envelopeAt (f, kVowelA));
        dMoved.push_back (levels[k] - moved);
        dSame.push_back (levels[k] - same);
        dIdeal.push_back ((curveAt (e, f / alpha) - moved) - (curveAt (e, f) - same));
    }
    const double errMoved = rmsAboutMean (dMoved), errSame = rmsAboutMean (dSame), floor = rmsAboutMean (dIdeal);
    INFO ("harmonic-level error against the shifted envelope " << errMoved << " dB, against the original "
                                                                  << errSame << " dB, estimator floor " << floor << " dB");
    CHECK (errMoved < floor + 1.0);
    CHECK (errSame > errMoved + 3.0);
}

TEST_CASE ("The default mode applies the formant controls to a voice", "[zipta][formant]")
{
    // Up to 0.3.0 Auto gave a voice to PSOLA, which knew only the formant shift: F1-F4, tilt and intensity changed nothing.
    const double f0 = 150.0, r = semitonesToRatio (3.0);
    const auto x = toFloat (vowel (kFs, 2.0, f0, kVowelA, 0.4));
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.pitchSemitones = 3.0;
    p.autoLevel = false;
    const auto plain = harmonicLevelsDb (toDouble (render ({ x }, p)[0]), f0 * r);
    p.formantGain[0] = 9.0;
    const auto louder = harmonicLevelsDb (toDouble (render ({ x }, p)[0]), f0 * r);
    double nearF1 = -100.0, far = 0.0;
    for (std::size_t k = 1; k < std::min (plain.size(), louder.size()); ++k)
    {
        const double f = (double) k * f0 * r, d = louder[k] - plain[k];
        if (std::abs (f - 730.0) < 160.0)
            nearF1 = std::max (nearF1, d);
        if (f > 2000.0)
            far = std::max (far, std::abs (d));
    }
    INFO ("F1 gain +9 dB: largest change near F1 " << nearF1 << " dB, above 2 kHz " << far << " dB");
    CHECK (nearF1 > 5.0);
    CHECK (far < 1.5);
}

TEST_CASE ("Shifted a long way, the harmonics keep the level of the vocal tract", "[zipta][formant]")
{
    // The envelope of an output harmonic comes from the input at the same frequency. Until 0.3.0 harmonic m came from
    // harmonic m of the input and its level was corrected by gain: an octave down, 4 kHz was made of the 8 kHz of the
    // input, 40-60 dB weaker, and the correction ran into its limit.
    const double f0 = 220.0, st = GENERATE (-12.0, 12.0);
    const double r = semitonesToRatio (st);
    const auto x = toFloat (vowel (kFs, 2.5, f0, kVowelA, 0.4));
    auto p = transparent (st);
    p.preserve = 1.0;
    const auto levels = harmonicLevelsDb (toDouble (render ({ x }, p)[0]), f0 * r);
    std::vector<double> d;
    for (std::size_t k = 1; k < levels.size(); ++k)
    {
        const double f = (double) k * f0 * r;
        if (f >= 300.0 && f <= 3900.0)
            d.push_back (levels[k] - 20.0 * std::log10 (envelopeAt (f, kVowelA)));
    }
    INFO ("shift " << st << ": harmonic-level error " << rmsAboutMean (d) << " dB over " << d.size() << " harmonics");
    CHECK (rmsAboutMean (d) < 2.5);
}

TEST_CASE ("A voice whose periods alternate keeps the alternation, whatever octave the pitch is read in", "[zipta][formant]")
{
    // Every second pulse weaker (creaky voice): on the grid of the lower octave the odd harmonics lie 14 dB below the
    // even ones. The ideal transposition keeps that. Moved as one series at the higher octave they would vanish, moved
    // as one at the lower octave they would take the level of the even ones.
    const double low = 105.0, st = GENERATE (-5.0, 5.0);
    const double r = semitonesToRatio (st);
    const auto x = toFloat (harmonicSignal (kFs, 2.5, low, 0.4, [&] (double f) {
        const int k = (int) std::lround (f / low);
        return envelopeAt (f, kVowelA) * ((k & 1) != 0 ? 0.2 : 1.0);
    }));
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.pitchSemitones = st;
    p.autoLevel = false;
    const auto levels = harmonicLevelsDb (toDouble (render ({ x }, p)[0]), low * r);
    std::vector<double> d;
    for (std::size_t k = 3; k + 1 < levels.size(); k += 2)
        if ((double) k * low * r < 2500.0)
            d.push_back (levels[k] - 0.5 * (levels[k - 1] + levels[k + 1]));
    double mean = 0.0;
    for (double v : d)
        mean += v / (double) d.size();
    INFO ("shift " << st << ": odd harmonics " << mean << " dB against their neighbours (input -14 dB)");
    CHECK (std::abs (mean + 14.0) < 3.0);
}

TEST_CASE ("A voice that stops alternating goes back to its own octave", "[zipta][formant]")
{
    // A creaky start (every second period weaker: the grid of the lower octave, 110 Hz) turns into a plain 220 Hz voice
    // with breath between its harmonics (white noise rising 6 dB per octave). The breath is never 30 dB below the
    // harmonics, so the odd harmonics of the low grid do not vanish; rebuilt on that grid they would become a steady
    // subharmonic, and an octave up the output would repeat better after two of its periods than after one. The input
    // repeats after one.
    const double low = 110.0, st = 12.0, r = semitonesToRatio (st);
    const int n = (int) (2.5 * kFs);
    Signal v ((std::size_t) n, 0.0);
    std::mt19937 rng (7);
    std::uniform_real_distribution<double> ph (0.0, kTwoPi);
    for (int k = 1; k * low < 9000.0; ++k)
    {
        const double a = envelopeAt (k * low, kVowelA), p0 = ph (rng), w = kTwoPi * k * low / kFs;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / kFs, fade = std::clamp ((t - 0.8) / 0.03, 0.0, 1.0);
            const double g = (k & 1) != 0 ? 0.2 * (0.5 + 0.5 * std::cos (kPi * fade)) : 1.0;
            v[(std::size_t) i] += a * g * std::sin (w * i + p0);
        }
    }
    double peak = 1.0e-12;
    for (double s0 : v)
        peak = std::max (peak, std::abs (s0));
    const auto breath = noise (kFs, 2.5, 0.03, 5);
    for (std::size_t i = 0; i < v.size(); ++i)
        v[i] = 0.4 * v[i] / peak + (breath[i] - (i > 0 ? breath[i - 1] : 0.0));
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.pitchSemitones = st;
    p.autoLevel = false;
    const auto y = toDouble (render ({ toFloat (v) }, p)[0]);
    auto alternation = [&] (const Signal& s, double period) {
        // Normalised correlation two periods later minus one period later, 40 ms windows over the plain voice.
        const int win = (int) (0.04 * kFs);
        auto best = [&] (std::size_t c, double lag) {
            double m = -1.0;
            for (int l = (int) (0.98 * lag); l <= (int) std::ceil (1.02 * lag); ++l)
            {
                double ab = 0.0, aa = 1.0e-20, bb = 1.0e-20;
                for (int i = 0; i < win; ++i)
                {
                    const double a = s[c + (std::size_t) i], b = s[c + (std::size_t) (i + l)];
                    ab += a * b;
                    aa += a * a;
                    bb += b * b;
                }
                m = std::max (m, ab / std::sqrt (aa * bb));
            }
            return m;
        };
        double sum = 0.0;
        int count = 0;
        for (std::size_t c = (std::size_t) (1.3 * kFs); c + (std::size_t) (win + 3 * period) < (std::size_t) (2.3 * kFs); c += (std::size_t) (0.02 * kFs), ++count)
            sum += best (c, 2.0 * period) - best (c, period);
        return sum / count;
    };
    const double in = alternation (v, kFs / (2.0 * low)), out = alternation (y, kFs / (2.0 * low * r));
    INFO ("two periods against one: input " << in << ", output " << out);
    CHECK (out < in + 0.02);
}

TEST_CASE ("Breath between the harmonics keeps its level", "[zipta][formant]")
{
    // Harmonics with a flat envelope and white noise 35 dB below them. Until 0.3.0 the noise moved with the nearest
    // harmonic: shifted up, the new gaps stayed empty (-20 dB at +5 st, -55 dB at +12); 0.4.0 kept it 8 dB low an octave up.
    // Since 0.4.1 only the middle of the gaps below 1.5 kHz stays emptier (there it would bring the old pitch back).
    const double f0 = 180.0, st = GENERATE (-5.0, 5.0, 12.0);
    const double r = semitonesToRatio (st);
    auto v = harmonicSignal (kFs, 2.5, f0, 0.4, [] (double f) { return 1.0 / std::sqrt (f / 180.0); });
    const auto n = noise (kFs, 2.5, 0.4 * 0.0178, 3);
    for (std::size_t i = 0; i < v.size(); ++i)
        v[i] += n[i];
    auto p = transparent (st);
    p.preserve = 1.0;
    const auto y = toDouble (render ({ toFloat (v) }, p)[0]);
    auto middle = [&] (const Signal& s, double spacing) {
        // Mean power half-way between the harmonics, 1-3 kHz, against the mean power of the harmonics there; frames of
        // 8192 points, averaged.
        constexpr int order = 13, size = 1 << order;
        RealFft fft;
        fft.prepare (order);
        std::vector<double> frame (size), acc (size / 2 + 1, 0.0);
        std::vector<RealFft::Complex> spec (size / 2 + 1);
        for (std::size_t start = (std::size_t) (0.6 * kFs); start + size < s.size(); start += size / 2)
        {
            for (int i = 0; i < size; ++i)
                frame[(std::size_t) i] = s[start + (std::size_t) i] * (0.5 - 0.5 * std::cos (kTwoPi * i / size));
            fft.forward (frame.data(), spec.data());
            for (int k = 0; k <= size / 2; ++k)
                acc[(std::size_t) k] += std::norm (spec[(std::size_t) k]);
        }
        const double bin = kFs / size;
        double between = 0.0, at = 0.0;
        int nb = 0, na = 0;
        for (int k = 1; (k + 1) * spacing < 3000.0; ++k)
        {
            if (k * spacing < 1000.0)
                continue;
            const int c = (int) std::lround (k * spacing / bin), m = (int) std::lround ((k + 0.5) * spacing / bin);
            double peak = 0.0;
            for (int q = c - 3; q <= c + 3; ++q)
                peak = std::max (peak, acc[(std::size_t) q]);
            at += peak;
            ++na;
            for (int q = m - 2; q <= m + 2; ++q, ++nb)
                between += acc[(std::size_t) q];
        }
        return 10.0 * std::log10 ((between / nb) / (at / na));
    };
    const double in = middle (v, f0), out = middle (y, f0 * r);
    INFO ("shift " << st << ": breath against the harmonics, input " << in << " dB, output " << out << " dB");
    CHECK (std::abs (out - in) < 3.0);
}

namespace
{
/** Bursts above 4 kHz (1 ms bands more than 25 dB over the median of the 50 ms around them) where the input is within
    10 dB of its own median: the click detector of Analysis/Python/vocalset_eval.py. */
int newBursts (const Signal& y, const Signal& x)
{
    auto bands = [] (const Signal& s) {
        Signal h = s;
        for (const double q : { 0.541196, 1.306563 }) // fourth-order Butterworth high-pass
        {
            const double w = kTwoPi * 4000.0 / kFs, a = std::sin (w) / (2.0 * q), c = std::cos (w), a0 = 1.0 + a;
            const double b0 = 0.5 * (1.0 + c) / a0, b1 = -(1.0 + c) / a0, a1 = -2.0 * c / a0, a2 = (1.0 - a) / a0;
            double z1 = 0.0, z2 = 0.0;
            for (double& v : h)
            {
                const double o = b0 * v + z1;
                z1 = b1 * v - a1 * o + z2;
                z2 = b0 * v - a2 * o;
                v = o;
            }
        }
        const std::size_t m = (std::size_t) (0.001 * kFs);
        std::vector<double> e (s.size() / m);
        for (std::size_t i = 0; i < e.size(); ++i)
        {
            double sum = 1.0e-14;
            for (std::size_t j = 0; j < m; ++j)
                sum += h[i * m + j] * h[i * m + j];
            e[i] = 10.0 * std::log10 (sum);
        }
        return e;
    };
    auto median = [] (const std::vector<double>& v, std::size_t a, std::size_t b) {
        std::vector<double> w (v.begin() + (std::ptrdiff_t) a, v.begin() + (std::ptrdiff_t) b);
        std::nth_element (w.begin(), w.begin() + (std::ptrdiff_t) (w.size() / 2), w.end());
        return w[w.size() / 2];
    };
    const auto ey = bands (y), ex = bands (x);
    int count = 0;
    for (std::size_t i = 25; i + 25 < std::min (ex.size(), ey.size()); ++i)
        if (ey[i] > median (ey, i - 25, i + 25) + 25.0 && ex[i] < median (ex, i - 25, i + 25) + 10.0 && ey[i] > -80.0)
            ++count;
    return count;
}

/** The output for a mono input without the reported latency: sample i belongs to sample i of the input. */
Signal renderAligned (const Signal& x, const ZiptaParameters& p)
{
    int latency = 0;
    const auto y = toDouble (render ({ toFloat (x) }, p, 512, 0, &latency)[0]);
    return Signal (y.begin() + latency, y.end());
}
} // namespace

TEST_CASE ("An octave down a voice has no bursts that the input does not have", "[zipta][formant][clicks]")
{
    // The harmonics of a voice are rebuilt with the phases of the tract: one sharp pulse per period. In 0.4.0 the pulses
    // started wherever the phase of the grid fell, up to a period away from those of the input, and the harmonics that are
    // half noise came out as coherent as the others: 254 bursts for this voice, none now.
    const bool high = GENERATE (false, true);
    const auto x = pulseVoice (kFs, 2.6, [] (double) { return 100.0; }, [] (double) { return 1.0; }, kVowelA, 0.004, 0.3, 4);
    auto p = high ? transparent (-12.0) : modeDefaults (ProcessingMode::Vocal);
    p.quality = high ? QualityMode::High : QualityMode::Balanced;
    p.pitchSemitones = -12.0;
    p.preserve = 1.0;
    p.autoLevel = false;
    const auto y = renderAligned (x, p);
    const int count = newBursts (y, x);
    INFO ((high ? "Transparent, High Quality: " : "Vocal, Balanced: ") << count << " bursts");
    CHECK (count <= 3);
}

TEST_CASE ("A lip trill an octave up comes out at the new pitch", "[zipta][formant][trill]")
{
    // The lips modulate level and pitch 28 times a second. An octave up the gaps between the new harmonics lie where the
    // old ones were: with too much breath there, or with the sidebands of the trill taken for breath, the output repeats
    // better after the period of the input, two of its own.
    const double f0 = GENERATE (180.0, 290.0);
    const auto x = pulseVoice (kFs, 2.5, [&] (double t) { return f0 * (1.0 + 0.03 * std::sin (kTwoPi * 28.0 * t)); },
                               [] (double t) { return 1.0 - 0.6 * (0.5 + 0.5 * std::sin (kTwoPi * 28.0 * t + 0.7)); }, kVowelA, 0.008, 0.3, 5);
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.pitchSemitones = 12.0;
    p.autoLevel = false;
    const auto y = renderAligned (x, p);
    const int win = (int) (0.04 * kFs);
    auto best = [&] (std::size_t c, double lag) {
        double m = -1.0;
        for (int l = (int) (0.96 * lag); l <= (int) std::ceil (1.04 * lag); ++l)
        {
            double ab = 0.0, aa = 1.0e-20, bb = 1.0e-20;
            for (int i = 0; i < win; ++i)
            {
                const double a = y[c + (std::size_t) i], b = y[c + (std::size_t) (i + l)];
                ab += a * b;
                aa += a * a;
                bb += b * b;
            }
            m = std::max (m, ab / std::sqrt (aa * bb));
        }
        return m;
    };
    int right = 0, count = 0;
    for (std::size_t c = (std::size_t) (0.6 * kFs); c + (std::size_t) (win + 2 * kFs / f0) < y.size(); c += (std::size_t) (0.01 * kFs), ++count)
        right += best (c, 0.5 * kFs / f0) > 0.97 * best (c, kFs / f0) ? 1 : 0;
    INFO (f0 << " Hz: " << right << " of " << count << " windows repeat after the new period");
    CHECK (right >= 0.9 * count);
}

TEST_CASE ("A vowel whose harmonics are weak between two formants stays one voice", "[zipta][formant][vowels]")
{
    // From /a/ to /i/ at 220 Hz: between F1 (270 Hz) and F2 (2290 Hz) the harmonics fall 30-40 dB below the strongest. Until
    // 0.4.1 they were taken for the missing partials of a chord, the vocoder left the one-voice mode, and an octave down
    // the band above 2.6 kHz, which the generic mode has to make from 5 kHz up, vanished for 50-150 ms at a time.
    const double f0 = 220.0, st = GENERATE (-12.0, -5.0);
    const int n = (int) (1.6 * kFs);
    Signal x ((std::size_t) n, 0.0);
    auto mix = [&] (double t) { const double u = std::clamp ((t - 0.6) / 0.3, 0.0, 1.0); return u * u * (3.0 - 2.0 * u); };
    auto shape = [&] (double t) {
        std::array<Formant, 4> f {};
        for (std::size_t i = 0; i < 4; ++i)
            f[i] = { kVowelA[i].f + mix (t) * (kVowelI[i].f - kVowelA[i].f), kVowelA[i].bw + mix (t) * (kVowelI[i].bw - kVowelA[i].bw) };
        return f;
    };
    for (int k = 1; k * f0 < 9000.0; ++k)
    {
        double a = 0.0;
        for (int i = 0; i < n; ++i)
        {
            if (i % 96 == 0)
                a = envelopeAt (k * f0, shape (i / kFs));
            x[(std::size_t) i] += a * std::cos (kTwoPi * std::fmod (k * f0 * i / kFs, 1.0));
        }
    }
    double peak = 1.0e-12;
    for (double v : x)
        peak = std::max (peak, std::abs (v));
    const auto e = noise (kFs, 1.6, 2.0e-5, 9);
    for (int i = 0; i < n; ++i)
        x[(std::size_t) i] = 0.3 * x[(std::size_t) i] / peak + e[(std::size_t) i];
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.pitchSemitones = st;
    p.autoLevel = false;
    const auto y = renderAligned (x, p);
    // Level of 2.6-4.2 kHz every 10 ms, output against input: it may differ, but not drop out.
    constexpr int order = 12, size = 1 << order;
    RealFft fft;
    fft.prepare (order);
    std::vector<double> frame (size);
    std::vector<RealFft::Complex> spec (size / 2 + 1);
    auto band = [&] (const Signal& s, std::size_t c) {
        for (int i = 0; i < size; ++i)
            frame[(std::size_t) i] = s[c + (std::size_t) i] * (0.5 - 0.5 * std::cos (kTwoPi * i / size));
        fft.forward (frame.data(), spec.data());
        double sum = 1.0e-20;
        for (int k = (int) (2600.0 * size / kFs); k < (int) (4200.0 * size / kFs); ++k)
            sum += std::norm (spec[(std::size_t) k]);
        return 10.0 * std::log10 (sum);
    };
    double lowest = 0.0;
    for (std::size_t c = (std::size_t) (0.3 * kFs); c + size < std::min (x.size(), y.size()) - 4800; c += 480)
        lowest = std::min (lowest, band (y, c) - band (x, c));
    INFO ("shift " << st << ": the high band falls at most " << -lowest << " dB below the input's");
    CHECK (lowest > -10.0);
}

namespace
{
/** A voice of four formants going from one vowel to another in 0.3 s (from 0.55 s), with the phases of real resonances and a
    vibrato of 25 cents; ratio transposes the source and leaves the tract alone: the ideal output. */
Signal sungGlide (double f0, const std::array<Formant, 4>& from, const std::array<Formant, 4>& to, double ratio)
{
    constexpr int n = (int) (1.4 * kFs), step = 96;
    Signal x ((std::size_t) n, 0.0);
    std::vector<double> turns ((std::size_t) n);
    double turn = 0.0;
    auto pitchAt = [&] (int i) { return ratio * f0 * std::exp2 (25.0 / 1200.0 * std::sin (kTwoPi * 5.3 * i / kFs)); };
    for (int i = 0; i < n; ++i)
        turns[(std::size_t) i] = turn = std::fmod (turn + pitchAt (i) / kFs, 1.0e6);
    auto tract = [&] (double hz, double t) {
        const double u = std::clamp ((t - 0.55) / 0.3, 0.0, 1.0), m = u * u * (3.0 - 2.0 * u);
        const std::complex<double> s (0.0, kTwoPi * hz), g = s / (kTwoPi * 150.0);
        std::complex<double> h = g / ((1.0 + g) * (1.0 + g));
        for (std::size_t i = 0; i < 4; ++i)
        {
            const double f = from[i].f + m * (to[i].f - from[i].f), b = from[i].bw + m * (to[i].bw - from[i].bw);
            const std::complex<double> pole (-0.5 * kTwoPi * b, kTwoPi * f);
            h *= std::norm (pole) / ((s - pole) * (s - std::conj (pole)));
        }
        return h;
    };
    for (int k = 1; k * f0 * ratio * 1.02 < 9000.0; ++k)
    {
        std::complex<double> before = tract (k * pitchAt (0), 0.0), after = before;
        for (int i = 0; i < n; ++i)
        {
            if (i % step == 0)
            {
                before = after;
                after = tract (k * pitchAt (i + step), (i + step) / kFs);
            }
            const auto h = before + (double) (i % step) / step * (after - before);
            x[(std::size_t) i] += std::real (h * std::polar (1.0, kTwoPi * std::fmod (k * turns[(std::size_t) i], 1.0)));
        }
    }
    return x;
}

/** Level (dB) of 2.6-4.6 kHz every 10 ms between 0.25 and 1.15 s. */
std::vector<double> highBand (const Signal& x)
{
    constexpr int order = 11, size = 1 << order;
    RealFft fft;
    fft.prepare (order);
    std::vector<double> frame (size), out;
    std::vector<RealFft::Complex> spec (size / 2 + 1);
    for (int c = (int) (0.25 * kFs); c < (int) (1.15 * kFs); c += 480)
    {
        for (int i = 0; i < size; ++i)
            frame[(std::size_t) i] = x[(std::size_t) (c + i)] * (0.5 - 0.5 * std::cos (kTwoPi * i / size));
        fft.forward (frame.data(), spec.data());
        double sum = 1.0e-20;
        for (int k = (int) (2600.0 * size / kFs); k < (int) (4600.0 * size / kFs); ++k)
            sum += std::norm (spec[(std::size_t) k]);
        out.push_back (10.0 * std::log10 (sum));
    }
    return out;
}

/** Distance (dB) of the high band from the ideal's, once the median distance is taken off: the largest, and the share of the
    time it is beyond 8 dB. */
std::pair<double, double> unsteadiness (const Signal& y, const Signal& ideal)
{
    auto a = highBand (y);
    const auto b = highBand (ideal);
    for (std::size_t i = 0; i < a.size(); ++i)
        a[i] -= b[i];
    auto sorted = a;
    std::sort (sorted.begin(), sorted.end());
    double worst = 0.0, lost = 0.0;
    for (double v : a)
    {
        const double d = std::abs (v - sorted[sorted.size() / 2]);
        worst = std::max (worst, d);
        lost += d > 8.0 ? 1.0 / (double) a.size() : 0.0;
    }
    return { worst, lost };
}
} // namespace

TEST_CASE ("An octave down a vowel that changes fast keeps its high band", "[zipta][formant][vowels]")
{
    // The first formant sweeping across the strongest harmonics turned their phases, and with them the pitch read from
    // them, by up to 30 cents for a frame or two: the high harmonics of successive frames no longer agreed (until 0.4.1 a
    // dip of 15 dB, 10-20 ms long).
    const double f0 = GENERATE (110.0, 160.0);
    const bool up = GENERATE (true, false);
    const auto &from = up ? kVowelI : kVowelA, &to = up ? kVowelA : kVowelI;
    const auto x = sungGlide (f0, from, to, 1.0), ideal = sungGlide (f0, from, to, 0.5);
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.pitchSemitones = -12.0;
    p.autoLevel = false;
    const double worst = unsteadiness (renderAligned (x, p), ideal).first;
    INFO (f0 << " Hz, " << (up ? "i to a" : "a to i") << ": the high band strays at most " << worst << " dB from the ideal's");
    CHECK (worst < 8.0);
}

TEST_CASE ("Rumble under a voice does not take its high band away", "[zipta][formant][rumble]")
{
    // Breath on the microphone, the rumble of a room: a strong tone below the fundamental and nothing of its own above it.
    // Until 0.4.1, 14 dB below the voice, it was taken for a second note: the voice left the one-voice mode, and an octave
    // down its high band was lost for a third of the time.
    const double f0 = GENERATE (110.0, 160.0, 220.0);
    const bool open = GENERATE (true, false);
    auto x = sungGlide (f0, open ? kVowelA : kVowelI, open ? kVowelI : kVowelA, 1.0);
    const auto ideal = sungGlide (f0, open ? kVowelA : kVowelI, open ? kVowelI : kVowelA, 0.5);
    double power = 0.0;
    for (double v : x)
        power += v * v / (double) x.size();
    for (std::size_t i = 0; i < x.size(); ++i)
        x[i] += std::sqrt (2.0 * 0.04 * power) * std::sin (kTwoPi * 45.0 * (double) i / kFs);
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.pitchSemitones = -12.0;
    p.autoLevel = false;
    const auto [worst, lost] = unsteadiness (renderAligned (x, p), ideal);
    INFO (f0 << " Hz, " << (open ? "a to i" : "i to a") << " over a 45 Hz tone: the high band strays by more than 8 dB for " << 100.0 * lost << " % of the time, " << worst << " dB at most");
    CHECK (lost < 0.05);
}

namespace
{
/** f0 (cents from a note, median and largest over 40 ms windows) of a signal between two times. */
std::pair<double, double> awayFrom (const Signal& y, double note, double from, double to)
{
    PitchTracker t;
    t.prepare (kFs, 40.0, 1200.0);
    const double hz = 440.0 * std::exp2 ((note - 69.0) / 12.0);
    std::vector<double> cents;
    for (std::size_t c = (std::size_t) (from * kFs); c + (std::size_t) t.frameLength() < std::min (y.size(), (std::size_t) (to * kFs)); c += 480)
    {
        const auto e = t.analyse (y.data() + c);
        if (e.voiced)
            cents.push_back (std::abs (centsBetween (e.f0Hz, hz)));
    }
    if (cents.empty())
        return { 1.0e6, 1.0e6 };
    std::sort (cents.begin(), cents.end());
    return { cents[cents.size() / 2], cents.back() };
}

double largestStep (const Signal& y)
{
    double m = 0.0;
    for (std::size_t i = 1; i < y.size(); ++i)
        m = std::max (m, std::abs (y[i] - y[i - 1]));
    return m;
}

/** Processes x in blocks of 256, calling change (p, seconds) before each. */
template <typename Change>
Signal renderChanging (const Signal& x, ZiptaParameters p, Change change)
{
    ZiptaProcessor z;
    change (p, 0.0);
    z.setParameters (p);
    z.prepare (kFs, 256, 1);
    const int latency = z.getLatencySamples();
    auto b = toFloat (x);
    b.resize (x.size() + (std::size_t) latency, 0.0f);
    for (std::size_t off = 0; off < b.size(); off += 256)
    {
        change (p, (double) off / kFs);
        z.setParameters (p);
        float* ptr[1] = { b.data() + off };
        z.process (ptr, 1, (int) std::min<std::size_t> (256, b.size() - off));
    }
    return toDouble (FSignal (b.begin() + latency, b.end()));
}

Signal singing (double f0, double seconds, double cents = 60.0)
{
    return pulseVoice (kFs, seconds, [=] (double t) { return f0 * std::exp2 (cents / 1200.0 * std::sin (kTwoPi * 5.5 * t)); }, [] (double) { return 1.0; }, kVowelA, 0.003, 0.3, 3);
}
} // namespace

TEST_CASE ("FIXED NOTE holds a singing voice on the note, with every engine", "[zipta][note]")
{
    const auto [a, largest] = GENERATE (table<Algorithm, double> ({ { Algorithm::PhaseVocoder, 12.0 }, { Algorithm::Psola, 12.0 }, { Algorithm::Hybrid, 12.0 }, { Algorithm::Granular, 120.0 } }));
    const double note = GENERATE (45.0, 57.0);
    const auto x = singing (196.0, 1.8);
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.algorithm = a;
    p.autoLevel = false;
    p.fixedNote = true;
    p.fixedPitch = note;
    const auto held = awayFrom (renderAligned (x, p), note, 0.4, 1.6);
    p.fixedAmount = 0.5;
    const auto half = awayFrom (renderAligned (x, p), 0.5 * (note + 69.0 + 12.0 * std::log2 (196.0 / 440.0)), 0.4, 1.6);
    INFO (algorithmName (a) << ", note " << note << ": " << held.first << " cents away (median), " << held.second << " at most; half held " << half.first);
    CHECK (held.first < 0.3 * largest);
    CHECK (held.second < largest);
    CHECK (half.first < 40.0); // half the way there, with half of the 60 cents of vibrato
}

TEST_CASE ("A held note does not burst where a note ends and the pitch read jumps", "[zipta][note][level]")
{
    // Between two notes the tracker reads what still rings, here a voice at 742 Hz that dies away: from one frame to the
    // next the way to the note is three times as long. The gain made for the ratio before raised it to 3-8 times the input,
    // and three times as many harmonics at full level did the rest.
    const auto quality = GENERATE (QualityMode::Balanced, QualityMode::LowLatency);
    const double note = GENERATE (40.0, 46.0, 53.0);
    const bool unequal = GENERATE (false, true);
    const int n = (int) (2.2 * kFs), first = (int) (0.9 * kFs), second = (int) (1.25 * kFs);
    Signal x ((std::size_t) n, 0.0);
    const auto low = vowel (kFs, 0.9, 256.0, kVowelA, 0.3), ring = vowel (kFs, 0.35, 742.0, kVowelA, 0.2), next = vowel (kFs, 0.95, 200.0, kVowelA, 0.3);
    auto edge = [] (int i, int length) { return std::min (1.0, (double) std::min (i, length - 1 - i) / 480.0); };
    for (int i = 0; i < first; ++i)
        x[(std::size_t) i] += low[(std::size_t) i] * edge (i, first);
    for (int i = 0; i < (int) (0.35 * kFs); ++i)
        x[(std::size_t) (first - 240 + i)] += ring[(std::size_t) i] * std::exp (-i / (0.12 * kFs));
    for (int i = second; i < n; ++i)
        x[(std::size_t) i] += next[(std::size_t) (i - second)] * edge (i - second, 2 * n);
    double peak = 0.0;
    for (double v : x)
        peak = std::max (peak, std::abs (v));

    auto p = modeDefaults (ProcessingMode::Vocal);
    p.quality = quality;
    p.autoLevel = false;
    p.fixedNote = true;
    p.fixedPitch = note;
    ZiptaProcessor z;
    z.setParameters (p);
    z.prepare (kFs, 256, 2);
    auto left = toFloat (x), right = left;
    if (unequal)
        for (std::size_t i = right.size(); i-- > 20;)
            right[i] = 0.4f * right[i - 20];
    double out = 0.0;
    for (int i = 0; i + 256 <= n; i += 256)
    {
        float* c[2] = { left.data() + i, right.data() + i };
        z.process (c, 2, 256);
        for (int k = 0; k < 256; ++k)
            out = std::max (out, (double) std::max (std::abs (c[0][k]), std::abs (c[1][k])));
    }
    INFO ((quality == QualityMode::Balanced ? "Balanced" : "Low Latency") << ", note " << note << (unequal ? ", unequal channels" : "") << ": peak " << out / peak << " times the input's");
    CHECK (out < 2.0 * peak);
}

TEST_CASE ("Low Latency holds the note too, and consonants pass", "[zipta][note][latency]")
{
    auto x = singing (196.0, 1.6);
    const auto hiss = noise (kFs, 1.6, 0.05, 4);
    for (std::size_t i = (std::size_t) (0.7 * kFs); i < (std::size_t) (0.85 * kFs); ++i)
        x[i] = hiss[i] - hiss[i - 1];
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.quality = QualityMode::LowLatency;
    p.autoLevel = false;
    p.fixedNote = true;
    p.fixedPitch = 50.0;
    const auto y = renderAligned (x, p);
    const auto held = awayFrom (y, 50.0, 0.25, 0.65);
    INFO ("held " << held.first << " cents away (median), " << held.second << " at most");
    CHECK (held.second < 20.0);
    double in = 0.0, out = 0.0;
    for (std::size_t i = (std::size_t) (0.74 * kFs); i < (std::size_t) (0.81 * kFs); ++i)
        in += x[i] * x[i], out += y[i] * y[i];
    INFO ("consonant, output against input: " << 10.0 * std::log10 (out / in) << " dB");
    CHECK (std::abs (10.0 * std::log10 (out / in)) < 1.5);
}

TEST_CASE ("GLIDE takes its time from note to note, evenly; LEGATO ONLY needs a key still down", "[zipta][note][glide]")
{
    const bool held = GENERATE (true, false), legato = GENERATE (false, true);
    const auto x = singing (220.0, 1.9, 0.0);
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.autoLevel = false;
    p.fixedNote = held;
    p.glide = true;
    p.glideSeconds = 0.4;
    p.glideLegato = legato;
    // C4 from the start (from silence, so nothing slides), G4 at 0.8 s with C4 still down.
    const auto y = renderChanging (x, p, [&] (ZiptaParameters& q, double t) {
        q.midiNote = t < 0.8 ? 60 : 67;
        q.midiLegato = t >= 0.8;
        q.midiNoteOffset = q.midiPitchOffset = q.midiNote - 60.0;
    });
    const double base = held ? 60.0 : 57.0; // held on the key, or A3 moved by it
    const auto before = awayFrom (y, base, 0.4, 0.75), middle = awayFrom (y, base + 3.5, 0.97, 1.05), after = awayFrom (y, base + 7.0, 1.35, 1.8);
    INFO ("held " << held << " legato " << legato << ": before " << before.second << ", half-way " << middle.first << ", after " << after.second << " cents away");
    CHECK (before.second < 10.0);
    CHECK (middle.first < 60.0); // seven semitones in 0.4 s: 175 cents per 0.1 s
    CHECK (after.second < 10.0);
}

TEST_CASE ("A detached key does not slide with LEGATO ONLY", "[zipta][note][glide]")
{
    const auto x = singing (220.0, 1.5, 0.0);
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.autoLevel = false;
    p.fixedNote = p.glide = p.glideLegato = true;
    p.glideSeconds = 0.5;
    p.fixedPitch = 60.0;
    const auto y = renderChanging (x, p, [] (ZiptaParameters& q, double t) { q.midiNote = t < 0.7 ? -1 : 67; });
    const auto after = awayFrom (y, 67.0, 0.85, 1.1);
    INFO ("150 ms after the key: " << after.second << " cents away at most");
    CHECK (after.second < 10.0);
}

TEST_CASE ("FIXED NOTE and GLIDE can be switched at any moment without a click, and off they leave no trace", "[zipta][note][realtime]")
{
    const auto x = singing (196.0, 2.0);
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.pitchSemitones = 3.0;
    p.autoLevel = false;
    const auto plain = renderChanging (x, p, [] (ZiptaParameters&, double) {});
    const auto y = renderChanging (x, p, [] (ZiptaParameters& q, double t) {
        q.fixedNote = std::fmod (t, 0.4) > 0.2;
        q.glide = std::fmod (t, 0.6) > 0.3;
        q.fixedPitch = t > 1.0 ? 57.0 : 48.0;
    });
    INFO ("largest step between samples: plain " << largestStep (plain) << ", switched five times " << largestStep (y));
    CHECK (largestStep (y) < 1.6 * largestStep (plain));
    // Settings that are off do nothing at all, whatever they are set to.
    const auto unused = renderChanging (x, p, [] (ZiptaParameters& q, double) { q.fixedPitch = 30.0; q.fixedAmount = 0.3; q.glideSeconds = 2.0; q.glideLegato = true; });
    CHECK (unused == plain);
}

TEST_CASE ("A held, gliding voice does not depend on the host block size", "[zipta][note][realtime]")
{
    const auto a = GENERATE (Algorithm::PhaseVocoder, Algorithm::Hybrid, Algorithm::Granular);
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.algorithm = a;
    p.fixedNote = p.glide = true;
    p.fixedPitch = 52.0;
    p.pitchLfoDepth = 0.4;
    const auto x = toFloat (singing (170.0, 1.0));
    CHECK (render ({ x }, p, 512) == render ({ x }, p, 0, 99));
}

TEST_CASE ("The monitor runs only while it is read, and never changes the output", "[zipta][monitor]")
{
    const auto x = toFloat (vowel (kFs, 3.0, 180.0, kVowelA, 0.4));
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.pitchSemitones = 4.0;
    auto run = [&] (ZiptaProcessor& z, std::size_t& at, double seconds, bool read, FSignal& out) {
        MonitorSnapshot s;
        bool got = false;
        const std::size_t end = std::min (x.size(), at + (std::size_t) (seconds * kFs));
        while (at < end)
        {
            FSignal b (x.begin() + (std::ptrdiff_t) at, x.begin() + (std::ptrdiff_t) std::min (end, at + 512));
            float* ptr[1] = { b.data() };
            z.process (ptr, 1, (int) b.size());
            out.insert (out.end(), b.begin(), b.end());
            at += b.size();
            if (read)
                got = z.readMonitor (s) || got;
        }
        return got;
    };
    ZiptaProcessor closed, open;
    FSignal silent, watched;
    std::size_t a = 0, b = 0;
    for (auto* z : { &closed, &open })
    {
        z->setParameters (p);
        z->prepare (kFs, 512, 1);
    }
    // Nobody reads: nothing is computed. The first read starts it.
    MonitorSnapshot s;
    run (closed, a, 1.0, false, silent);
    CHECK_FALSE (closed.readMonitor (s));
    run (closed, a, 0.2, false, silent);
    REQUIRE (closed.readMonitor (s));
    // Half a second after the last read it stops: of the 42 snapshots of the next 1.8 s it makes the first 12.
    const auto first = s.serial;
    run (closed, a, 1.8, false, silent);
    REQUIRE (closed.readMonitor (s));
    INFO ("snapshots in the 1.8 s after a read: " << s.serial - first);
    CHECK (s.serial - first >= 10);
    CHECK (s.serial - first <= 14);
    // Reading after every block, as an open editor does, leaves the audio untouched.
    CHECK (run (open, b, 3.0, true, watched));
    CHECK (silent == watched);
}

TEST_CASE ("Linked stereo keeps identical channels identical and preserves level differences", "[zipta][stereo]")
{
    const auto v = vowel (kFs, 1.5, 200.0, kVowelI, 0.4);
    const auto l = toFloat (v);
    FSignal r (l.size());
    for (std::size_t i = 0; i < l.size(); ++i)
        r[i] = 0.5f * l[i];
    auto p = transparent (4.0);
    const auto same = render ({ l, l }, p);
    REQUIRE (same[0] == same[1]);
    const auto y = render ({ l, r }, p);
    double el = 0.0, er = 0.0;
    for (std::size_t i = 20000; i < y[0].size(); ++i)
    {
        el += (double) y[0][i] * y[0][i];
        er += (double) y[1][i] * y[1][i];
    }
    CHECK_THAT (10.0 * std::log10 (el / er), Catch::Matchers::WithinAbs (6.0206, 0.05));
}

TEST_CASE ("Output does not depend on the host block size, in every engine configuration", "[zipta][realtime]")
{
    struct Case
    {
        ProcessingMode mode;
        QualityMode quality;
        Algorithm algorithm;
        StereoMode stereo;
        IntegrityMode integrity;
    };
    const Case c = GENERATE (Case { ProcessingMode::Vocal, QualityMode::Balanced, Algorithm::Auto, StereoMode::Linked, IntegrityMode::Adaptive },
                             Case { ProcessingMode::Polyphonic, QualityMode::High, Algorithm::Auto, StereoMode::Independent, IntegrityMode::Manual },
                             Case { ProcessingMode::Creative, QualityMode::LowLatency, Algorithm::Auto, StereoMode::MidSide, IntegrityMode::Adaptive },
                             Case { ProcessingMode::Vocal, QualityMode::Balanced, Algorithm::Psola, StereoMode::Linked, IntegrityMode::Assisted },
                             Case { ProcessingMode::TransientPreserve, QualityMode::Eco, Algorithm::PhaseVocoder, StereoMode::Linked, IntegrityMode::Adaptive });
    auto p = modeDefaults (c.mode);
    p.quality = c.quality;
    p.algorithm = c.algorithm;
    p.stereo = c.stereo;
    p.integrity = c.integrity;
    p.pitchSemitones = 3.0;
    p.formantSemitones = -1.0;
    p.pitchLfoDepth = 0.3;
    const auto l = toFloat (vowel (kFs, 1.2, 150.0, kVowelA, 0.4));
    auto rr = toFloat (vowel (kFs, 1.2, 190.0, kVowelI, 0.3));
    const auto a = render ({ l, rr }, p, 512);
    const auto b = render ({ l, rr }, p, 1);
    const auto d = render ({ l, rr }, p, 0, 4242);
    REQUIRE (a == b);
    REQUIRE (a == d);
}

TEST_CASE ("Processing never allocates and stays finite on pathological input", "[zipta][realtime]")
{
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.algorithm = Algorithm::Hybrid;
    p.pitchSemitones = -7.0;
    p.formantShift = { 2.0, -1.0, 0.0, 1.0 };
    p.formantGain = { 3.0, 0.0, -3.0, 0.0 };
    p.preserveBrightness = 0.5;
    p.formantIntensity = 1.4;
    ZiptaProcessor z;
    z.setParameters (p);
    z.prepare (kFs, 512, 2);
    auto l = toFloat (vowel (kFs, 1.0, 140.0, kVowelA, 0.4));
    auto r = toFloat (noise (kFs, 1.0, 0.05, 5));
    l[1000] = std::numeric_limits<float>::quiet_NaN();
    r[2000] = std::numeric_limits<float>::infinity();
    l[3000] = 1.0e6f;
    {
        zygote::test::ScopedAllocationCounter counter;
        for (std::size_t off = 0; off + 480 <= l.size(); off += 480)
        {
            float* ptr[2] = { l.data() + off, r.data() + off };
            // Every quality and engine in turn: the windows were computed in prepare().
            const int step = (int) (off / 480) / 8;
            p.quality = (QualityMode) (step % kNumQualities);
            p.algorithm = step % 2 == 0 ? Algorithm::Hybrid : Algorithm::PhaseVocoder;
            z.setParameters (p);
            z.process (ptr, 2, 480);
        }
        REQUIRE (counter.allocations() == 0);
    }
    for (std::size_t i = 0; i < l.size(); ++i)
    {
        REQUIRE (std::isfinite (l[i]));
        REQUIRE (std::isfinite (r[i]));
    }
}

TEST_CASE ("PSOLA follows a vibrato without a time lag beyond the reported latency", "[zipta][pitch][psola]")
{
    // A sung vowel with a 5 Hz, +-0.35 st vibrato, shifted +3 st by PSOLA. The output pitch contour,
    // aligned by the reported latency, must match the input contour times the ratio. Before the
    // pitch lookahead, each mark took the period of an estimate ~30 ms old: 22 cents RMS.
    const double r = semitonesToRatio (3.0);
    const int n = (int) (3.0 * kFs);
    Signal x ((std::size_t) n, 0.0), f0 ((std::size_t) n, 0.0);
    std::vector<double> phase (40, 0.0);
    for (int i = 0; i < n; ++i)
    {
        f0[(std::size_t) i] = 196.0 * std::exp2 (0.35 / 12.0 * std::sin (kTwoPi * 5.0 * i / kFs));
        for (int k = 1; k < 40; ++k)
        {
            phase[(std::size_t) k] += kTwoPi * k * f0[(std::size_t) i] / kFs;
            x[(std::size_t) i] += envelopeAt (k * 196.0, kVowelA) * std::sin (phase[(std::size_t) k]);
        }
    }
    double peak = 1.0e-9;
    for (double v : x) peak = std::max (peak, std::abs (v));
    for (double& v : x) v *= 0.4 / peak;

    auto p = modeDefaults (ProcessingMode::Vocal);
    p.algorithm = Algorithm::Psola;
    p.pitchSemitones = 3.0;
    int lat = 0;
    const auto y = toDouble (render ({ toFloat (x) }, p, 512, 0, &lat)[0]);

    auto peakHz = [] (const Signal& s, std::size_t start) {
        constexpr int order = 16, nfft = 1 << order, win = 1920;
        RealFft fft;
        fft.prepare (order);
        std::vector<double> frame (nfft, 0.0);
        std::vector<RealFft::Complex> spec (nfft / 2 + 1);
        for (int i = 0; i < win; ++i)
            frame[(std::size_t) i] = s[start + (std::size_t) i] * (0.5 - 0.5 * std::cos (kTwoPi * i / win));
        fft.forward (frame.data(), spec.data());
        const double bin = kFs / nfft;
        int k = (int) (150.0 / bin);
        for (int q = k; q < (int) (330.0 / bin); ++q)
            if (std::abs (spec[(std::size_t) q]) > std::abs (spec[(std::size_t) k])) k = q;
        const double a = std::log (std::abs (spec[(std::size_t) k - 1])), b = std::log (std::abs (spec[(std::size_t) k])),
                     c = std::log (std::abs (spec[(std::size_t) k + 1]));
        return (k + 0.5 * (a - c) / (a - 2.0 * b + c)) * bin;
    };
    double acc = 0.0;
    int count = 0;
    for (std::size_t s = 24000; s + 1920 + (std::size_t) lat < (std::size_t) n - 4800; s += 480)
    {
        const double in = peakHz (x, s) * r, out = peakHz (y, s + (std::size_t) lat);
        acc += std::pow (centsBetween (out, in), 2.0);
        ++count;
    }
    const double rms = std::sqrt (acc / count);
    INFO ("contour RMS error " << rms << " cents over " << count << " frames, latency " << lat);
    CHECK (rms < 6.0);
}

TEST_CASE ("Granular engine keeps its two taps in phase: no deep amplitude modulation", "[zipta][granular]")
{
    // With a window of an odd number of periods the two taps (half a window apart) were in
    // opposite phase and the crossfade cancelled the signal periodically: RMS-envelope variation
    // 0.08-0.22 and sidebands stronger than the shifted partial. Measured on the 10 ms RMS envelope.
    const double f0 = GENERATE (110.0, 146.832, 220.0);
    const double st = GENERATE (1.0, 2.0, 7.0, -5.0);
    auto p = modeDefaults (ProcessingMode::Creative);
    p.algorithm = Algorithm::Granular;
    p.pitchSemitones = st;
    const auto y = toDouble (render ({ toFloat (harmonic (kFs, 2.0, f0, 0.4)) }, p)[0]);
    std::vector<double> rms;
    for (std::size_t s = 38400; s + 480 < y.size() - 4800; s += 480)
    {
        double a = 0.0;
        for (std::size_t i = s; i < s + 480; ++i)
            a += y[i] * y[i];
        rms.push_back (std::sqrt (a / 480.0));
    }
    double mean = 0.0, var = 0.0;
    for (double v : rms) mean += v;
    mean /= (double) rms.size();
    for (double v : rms) var += (v - mean) * (v - mean);
    const double cv = std::sqrt (var / (double) rms.size()) / mean;
    INFO ("f0 " << f0 << " shift " << st << ": RMS-envelope coefficient of variation " << cv);
    CHECK (cv < 0.08);
    CHECK (std::abs (centsBetween (measureF0 (y, kFs, 0.8), f0 * semitonesToRatio (st))) < 5.0);
}

TEST_CASE ("Phase vocoder keeps the level of a vibrato voice (zero-phase framing)", "[zipta][pv]")
{
    // With phases referred to the frame start, the within-frame frequency error of integer-bin shifts
    // changed from frame to frame under vibrato and overlapping frames cancelled: -3.2 to -6.5 dB at
    // N = 4096 (preservation off, where the level should not change). Referred to the frame centre: within 1 dB.
    const double depth = GENERATE (0.35, 1.0);
    const double st = GENERATE (-5.0, 5.0);
    const int n = (int) (3.0 * kFs);
    Signal x ((std::size_t) n, 0.0);
    std::vector<double> phase (60, 0.0);
    for (int i = 0; i < n; ++i)
    {
        const double f0 = 150.0 * std::exp2 (depth / 12.0 * std::sin (kTwoPi * 5.0 * i / kFs));
        for (int k = 1; k < 60; ++k)
        {
            phase[(std::size_t) k] += kTwoPi * k * f0 / kFs;
            x[(std::size_t) i] += envelopeAt (k * 150.0, kVowelA) * std::sin (phase[(std::size_t) k]);
        }
    }
    double peak = 1.0e-9;
    for (double v : x) peak = std::max (peak, std::abs (v));
    for (double& v : x) v *= 0.4 / peak;
    auto p = transparent (st);
    p.preserve = 0.0;
    int lat = 0;
    const auto y = toDouble (render ({ toFloat (x) }, p, 512, 0, &lat)[0]);
    double ex = 0.0, ey = 0.0;
    for (std::size_t i = 38400; i + (std::size_t) lat < (std::size_t) n - 4800; ++i)
    {
        ex += x[i] * x[i];
        ey += y[i + (std::size_t) lat] * y[i + (std::size_t) lat];
    }
    const double levelDb = 10.0 * std::log10 (ey / ex);
    INFO ("vibrato +-" << depth << " st, shift " << st << ": level change " << levelDb << " dB");
    CHECK (std::abs (levelDb) < 1.0);
}

TEST_CASE ("Hybrid does not let untransposed PSOLA grains through when confidence dips", "[zipta][hybrid]")
{
    // A steady voice with short noise bursts (YIN confidence dips). PSOLA passes the frames it treats as
    // unvoiced at the original pitch; the hybrid blend must hand those samples to the phase vocoder
    // (PSOLA's voiced share) instead of fading PSOLA out over 50 ms. Measured as the level at the
    // untransposed fundamental against the transposed one. The bursts put noise of their own at both frequencies:
    // one realisation of them moves the measure by up to +-7 dB, so it is the mean over four (0.4.1; with a single one
    // 0.3.0 failed 7 of 16 realisations and 0.4.0 4 of 16, docs/DEVELOPMENT_LOG.md).
    const double f0 = 196.0, st = 5.0;
    Signal x;
    auto ghostDb = [&] (Algorithm a) {
        auto p = modeDefaults (ProcessingMode::Vocal);
        p.algorithm = a;
        p.pitchSemitones = st;
        const auto y = toDouble (render ({ toFloat (x) }, p)[0]);
        constexpr int order = 16, n = 1 << order;
        RealFft fft;
        fft.prepare (order);
        std::vector<double> frame (n);
        std::vector<RealFft::Complex> spec (n / 2 + 1);
        const std::size_t start = y.size() - (std::size_t) n - 4800;
        for (int i = 0; i < n; ++i)
            frame[(std::size_t) i] = y[start + (std::size_t) i] * (0.5 - 0.5 * std::cos (kTwoPi * i / n));
        fft.forward (frame.data(), spec.data());
        auto level = [&] (double f) {
            const int c = (int) std::lround (f / (kFs / n));
            double m = 0.0;
            for (int q = c - 4; q <= c + 4; ++q)
                m = std::max (m, std::abs (spec[(std::size_t) q]));
            return 20.0 * std::log10 (m + 1.0e-12);
        };
        return level (f0) - level (f0 * semitonesToRatio (st));
    };
    double hybrid = 0.0, pv = 0.0;
    for (unsigned seed = 3; seed < 7; ++seed)
    {
        x = vowel (kFs, 3.0, f0, kVowelA, 0.3);
        std::mt19937 rng (seed);
        std::normal_distribution<double> g (0.0, 1.0);
        for (std::size_t i = 0; i < x.size(); ++i)
            if (std::fmod ((double) i / kFs, 0.25) < 0.03)
                x[i] = 0.3 * x[i] + 0.12 * g (rng);
        hybrid += 0.25 * ghostDb (Algorithm::Hybrid);
        pv += 0.25 * ghostDb (Algorithm::PhaseVocoder);
    }
    INFO ("untransposed fundamental relative to the transposed one: hybrid " << hybrid << " dB, phase vocoder " << pv << " dB");
    CHECK (hybrid < pv + 6.0);
    CHECK (hybrid < -25.0);
}

TEST_CASE ("Chords get a High Quality suggestion where the frames are short, nothing else does", "[zipta][quality]")
{
    struct Case { const char* what; std::array<double, 3> notes; QualityMode quality; int expected; };
    const auto c = GENERATE (Case { "chord, Low Latency", { 220.0, 261.63, 329.63 }, QualityMode::LowLatency, (int) QualityMode::High },
                             Case { "major triad, Low Latency", { 261.63, 329.63, 392.0 }, QualityMode::LowLatency, (int) QualityMode::High },
                             Case { "chord, Eco", { 220.0, 261.63, 329.63 }, QualityMode::Eco, (int) QualityMode::High },
                             Case { "chord, Balanced", { 220.0, 261.63, 329.63 }, QualityMode::Balanced, -1 },
                             Case { "low voice, Low Latency", { 62.0, 0.0, 0.0 }, QualityMode::LowLatency, -1 },
                             Case { "voice, Eco", { 180.0, 0.0, 0.0 }, QualityMode::Eco, -1 },
                             Case { "noise, Low Latency", { 0.0, 0.0, 0.0 }, QualityMode::LowLatency, -1 });
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.quality = c.quality;
    p.pitchSemitones = 3.0;
    ZiptaProcessor z;
    z.setParameters (p);
    z.prepare (kFs, 512, 1);
    Signal s ((std::size_t) (3.0 * kFs), 0.0);
    for (double f : c.notes)
        if (f > 0.0)
        {
            const auto n = harmonic (kFs, 3.0, f, 0.2);
            for (std::size_t i = 0; i < s.size(); ++i)
                s[i] += n[i];
        }
    if (c.notes[0] == 0.0)
        s = noise (kFs, 3.0, 0.1, 4);
    auto x = toFloat (s);
    MonitorSnapshot snap, last;
    bool any = false;
    for (std::size_t off = 0; off < x.size(); off += 512)
    {
        float* ch[1] = { x.data() + off };
        z.process (ch, 1, (int) std::min<std::size_t> (512, x.size() - off));
        if (z.readMonitor (snap)) { last = snap; any = true; }
    }
    REQUIRE (any);
    INFO (c.what << ": suggested quality " << last.recommendedQuality << ", chord share " << last.chordShare);
    CHECK (last.recommendedQuality == c.expected);
}

TEST_CASE ("Low voices keep their formants in every quality", "[zipta][formant]")
{
    // Up to 0.2.0 fundamentals below 90 Hz were not resolved by 2048-point frames: errors of 14-23 dB in Balanced.
    const double f0 = GENERATE (55.0, 70.0, 82.0);
    const auto q = GENERATE (QualityMode::LowLatency, QualityMode::Balanced, QualityMode::High);
    const double st = GENERATE (-5.0, 5.0), r = semitonesToRatio (st);
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.quality = q;
    p.algorithm = Algorithm::PhaseVocoder;
    p.pitchSemitones = st;
    const auto levels = harmonicLevelsDb (toDouble (render ({ toFloat (vowel (kFs, 2.5, f0, kVowelA, 0.4)) }, p)[0]), f0 * r);
    std::vector<double> d;
    for (std::size_t k = 1; k < levels.size(); ++k)
    {
        const double f = (double) k * f0 * r;
        if (f >= 300.0 && f <= 3500.0 && f / r >= 300.0 && f / r <= 3500.0)
            d.push_back (levels[k] - 20.0 * std::log10 (envelopeAt (f, kVowelA)));
    }
    INFO (qualityName (q) << ", f0 " << f0 << " shift " << st << ": harmonic-level error " << rmsAboutMean (d) << " dB");
    CHECK (rmsAboutMean (d) < 2.5);
}

TEST_CASE ("Formant preservation holds for high voices with sparse harmonics", "[zipta][formant][falsetto]")
{
    // High voices and falsetto: few harmonics sample the envelope, and the true envelope's lifter
    // (0.85 fs / f0) cannot follow the level changes from one harmonic to the next; above 200-300 Hz
    // the processor uses the envelope through the harmonic peaks. Ground truth as in the test above.
    // Before: 4.2-10.0 dB at these f0 (the true-envelope estimator's own floor was 4.2-9.7 dB).
    const double f0 = GENERATE (330.0, 440.0, 587.0);
    const double st = GENERATE (-12.0, -5.0, 5.0, 12.0);
    const double r = semitonesToRatio (st), f0Out = f0 * r;
    const auto x = vowel (kFs, 2.5, f0, kVowelA, 0.4);
    auto p = transparent (st);
    p.preserve = 1.0;
    const auto kept = toDouble (render ({ toFloat (x) }, p)[0]);
    p.preserve = 0.0;
    const auto moved = toDouble (render ({ toFloat (x) }, p)[0]);
    const auto levelsKept = harmonicLevelsDb (kept, f0Out);
    const auto levelsMoved = harmonicLevelsDb (moved, f0Out);
    std::vector<double> dKept, dMoved;
    for (std::size_t k = 1; k < levelsKept.size(); ++k)
    {
        const double f = (double) k * f0Out;
        if (f < 300.0 || f > 3500.0 || f / r < 300.0 || f / r > 3500.0)
            continue;
        const double truth = 20.0 * std::log10 (envelopeAt (f, kVowelA));
        dKept.push_back (levelsKept[k] - truth);
        dMoved.push_back (levelsMoved[k] - truth);
    }
    const double errKept = rmsAboutMean (dKept), errMoved = rmsAboutMean (dMoved);
    INFO ("f0 " << f0 << " shift " << st << ": harmonic-level error with preservation " << errKept << " dB, without " << errMoved << " dB");
    CHECK (errKept < 5.0);
    CHECK (errMoved > errKept + 3.0);
}

TEST_CASE ("Diagnostic: estimator floors of the true envelope and of the harmonic-peak envelope", "[.diagnostic]")
{
    // Not a pass/fail test: prints the preservation measurement's floor for both estimators
    // (docs/DEVELOPMENT_LOG.md, release 0.2.0). Run with: zpitch_tests "[.diagnostic]"
    for (double f0 : { 110.0, 150.0, 196.0, 220.0, 262.0, 294.0, 330.0, 392.0, 440.0, 587.0, 784.0 })
    {
        const auto x = vowel (kFs, 2.5, f0, kVowelA, 0.4);
        const auto eTe = meanEnvelopeDb (x, f0, false), eH = meanEnvelopeDb (x, f0, true);
        std::printf ("f0 %4.0f:", f0);
        for (double st : { -12.0, -5.0, 5.0, 12.0 })
        {
            const double r = semitonesToRatio (st), f0Out = f0 * r;
            std::vector<double> dT, dH;
            for (int k = 1; k * f0Out < 4000.0; ++k)
            {
                const double f = k * f0Out;
                if (f < 300.0 || f > 3500.0 || f / r < 300.0 || f / r > 3500.0)
                    continue;
                const double truth = 20.0 * std::log10 (envelopeAt (f, kVowelA)), truthSrc = 20.0 * std::log10 (envelopeAt (f / r, kVowelA));
                dT.push_back ((curveAt (eTe, f) - truth) - (curveAt (eTe, f / r) - truthSrc));
                dH.push_back ((curveAt (eH, f) - truth) - (curveAt (eH, f / r) - truthSrc));
            }
            std::printf ("  %+3.0f: TE %5.2f H %5.2f", st, rmsAboutMean (dT), rmsAboutMean (dH));
        }
        std::printf ("\n");
    }
}
