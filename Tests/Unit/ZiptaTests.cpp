// ZIPTA end to end: latency, transparency, pitch and formant behaviour, stereo, real-time contract.
#include "DSP/Analysis/SpectralEnvelope.h"
#include "DSP/Core/Fft.h"
#include "DSP/ZIPTA/ZiptaProcessor.h"
#include "Support/AllocationCounter.h"
#include "Support/TestSignals.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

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
    CHECK (ZiptaProcessor::latencyFor (p, kFs) < 1000); // granular path, about 12.5 ms
}

TEST_CASE ("Neutral settings are transparent: the output is the input delayed by the latency", "[zipta][transparency]")
{
    const auto x = toFloat (vowel (kFs, 1.5, 140.0, kVowelA, 0.4));
    int lat = 0;
    const auto y = render ({ x }, transparent(), 512, 0, &lat);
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
    // A harmonic signal band-limited to 9 kHz, shifted down: with or without preservation the
    // output above the shifted band edge (9 kHz * r) must stay at the level of the processing's
    // own leakage; preservation must not boost region tails where the source envelope falls away.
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
    const double outKept = bandEnergyDb (kept, edge, 23000.0) - total;
    const double outPlain = bandEnergyDb (plain, edge, 23000.0) - bandEnergyDb (plain, 50.0, 23000.0);
    INFO ("shift " << st << ": energy above " << edge << " Hz with preservation " << outKept << " dB, without " << outPlain << " dB");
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
    CHECK (std::abs (levelDb) < 1.5);
}

TEST_CASE ("Hybrid does not let untransposed PSOLA grains through when confidence dips", "[zipta][hybrid]")
{
    // A steady voice with short noise bursts (YIN confidence dips). PSOLA passes the frames it treats as
    // unvoiced at the original pitch; the hybrid blend must hand those samples to the phase vocoder
    // (PSOLA's voiced share) instead of fading PSOLA out over 50 ms. Measured as the level at the
    // untransposed fundamental against the transposed one.
    const double f0 = 196.0, st = 5.0;
    auto x = vowel (kFs, 3.0, f0, kVowelA, 0.3);
    std::mt19937 rng (3);
    std::normal_distribution<double> g (0.0, 1.0);
    for (std::size_t i = 0; i < x.size(); ++i)
        if (std::fmod ((double) i / kFs, 0.25) < 0.03)
            x[i] = 0.3 * x[i] + 0.12 * g (rng);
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
    const double hybrid = ghostDb (Algorithm::Hybrid), pv = ghostDb (Algorithm::PhaseVocoder);
    INFO ("untransposed fundamental relative to the transposed one: hybrid " << hybrid << " dB, phase vocoder " << pv << " dB");
    CHECK (hybrid < pv + 6.0);
    CHECK (hybrid < -25.0);
}

TEST_CASE ("Low voices get a High Quality suggestion, nothing else does", "[zipta][quality]")
{
    struct Case { double f0; QualityMode quality; int expected; };
    const auto c = GENERATE (Case { 55.0, QualityMode::Balanced, (int) QualityMode::High },
                             Case { 62.0, QualityMode::Eco, (int) QualityMode::High },
                             Case { 110.0, QualityMode::Balanced, -1 },
                             Case { 55.0, QualityMode::High, -1 });
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.quality = c.quality;
    p.pitchSemitones = 3.0;
    ZiptaProcessor z;
    z.setParameters (p);
    z.prepare (kFs, 512, 1);
    auto x = toFloat (harmonic (kFs, 3.0, c.f0, 0.4));
    MonitorSnapshot snap, last;
    bool any = false;
    for (std::size_t off = 0; off < x.size(); off += 512)
    {
        float* ch[1] = { x.data() + off };
        z.process (ch, 1, (int) std::min<std::size_t> (512, x.size() - off));
        if (z.readMonitor (snap)) { last = snap; any = true; }
    }
    REQUIRE (any);
    INFO ("f0 " << c.f0 << ": suggested quality " << last.recommendedQuality << ", low-voice share " << last.lowVoiceShare);
    CHECK (last.recommendedQuality == c.expected);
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
