// Source Characterization and envelope / formant analysis (docs/MATHEMATICS.md sections 2 and 4).
#include "DSP/Analysis/PitchTracker.h"
#include "DSP/Analysis/SpectralEnvelope.h"
#include "DSP/Core/Fft.h"
#include "Support/TestSignals.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace zygote::pitch;
using namespace zp::test;

namespace
{
constexpr double kFs = 48000.0;

/** Envelope (dB) of the middle frame of x estimated with the true envelope, at frequency f. */
struct EnvelopeProbe
{
    explicit EnvelopeProbe (const Signal& x, double f0, int order = 12)
    {
        const int n = 1 << order;
        fft.prepare (order);
        env.prepare (order, kFs);
        std::vector<double> frame ((std::size_t) n), logMag ((std::size_t) n / 2 + 1);
        std::vector<RealFft::Complex> spec ((std::size_t) n / 2 + 1);
        const std::size_t start = x.size() / 2 - (std::size_t) n / 2;
        for (int i = 0; i < n; ++i)
            frame[(std::size_t) i] = x[start + (std::size_t) i] * (0.5 - 0.5 * std::cos (kTwoPi * i / n));
        fft.forward (frame.data(), spec.data());
        power.resize ((std::size_t) n / 2 + 1);
        for (int k = 0; k <= n / 2; ++k)
        {
            logMag[(std::size_t) k] = std::log (std::abs (spec[(std::size_t) k]) + 1.0e-12);
            power[(std::size_t) k] = std::norm (spec[(std::size_t) k]);
        }
        e.resize ((std::size_t) n / 2 + 1);
        env.estimate (logMag.data(), f0, e.data(), 8);
        binHz = kFs / n;
    }
    double dbAt (double f) const
    {
        const double b = f / binHz;
        const int i = (int) b;
        const double v = e[(std::size_t) i] + (b - i) * (e[(std::size_t) i + 1] - e[(std::size_t) i]);
        return 20.0 / std::log (10.0) * v;
    }
    RealFft fft;
    SpectralEnvelope env;
    std::vector<double> e, power;
    double binHz = 1.0;
};
} // namespace

TEST_CASE ("YIN finds the fundamental of harmonic signals across the vocal and instrument range", "[analysis][pitch]")
{
    const double f0 = GENERATE (55.0, 65.406, 82.407, 110.0, 146.832, 220.0, 440.0, 880.0, 1760.0);
    const auto x = harmonic (kFs, 1.0, f0);
    PitchTracker t;
    t.prepare (kFs, 50.0, 2000.0);
    const auto e = t.analyse (x.data() + 12000);
    INFO ("f0 " << f0 << " estimated " << e.f0Hz << " confidence " << e.confidence);
    REQUIRE (e.voiced);
    CHECK (std::abs (centsBetween (e.f0Hz, f0)) < 2.0);
    CHECK (e.confidence > 0.9);
}

TEST_CASE ("YIN reports noise and silence as unvoiced", "[analysis][pitch]")
{
    PitchTracker t;
    t.prepare (kFs, 50.0, 2000.0);
    const auto n = noise (kFs, 0.5, 0.1, 3);
    const auto e = t.analyse (n.data() + 1000);
    CHECK ((! e.voiced || e.confidence < 0.6));
    const Signal silent ((std::size_t) t.frameLength(), 0.0);
    CHECK_FALSE (t.analyse (silent.data()).voiced);
}

TEST_CASE ("The true envelope follows the formant peaks of a synthetic vowel", "[analysis][envelope]")
{
    const double f0 = GENERATE (110.0, 220.0);
    const auto x = vowel (kFs, 1.0, f0, kVowelA);
    EnvelopeProbe probe (x, f0);
    // Compared at the harmonics (between them the source carries no envelope information), after
    // removing the constant offset between estimate and analytic envelope.
    std::vector<double> diff;
    for (double f = f0 * std::ceil (300.0 / f0); f <= 3500.0; f += f0)
        diff.push_back (probe.dbAt (f) - 20.0 * std::log10 (envelopeAt (f, kVowelA)));
    double mean = 0.0;
    for (double d : diff)
        mean += d;
    mean /= (double) diff.size();
    double rms = 0.0;
    for (double d : diff)
        rms += (d - mean) * (d - mean);
    rms = std::sqrt (rms / (double) diff.size());
    // The envelope must not follow the harmonic structure: midway between two harmonics it may not
    // fall more than 1 dB below the straight line joining its values at the harmonics.
    double ripple = 0.0;
    for (double f = f0 * std::ceil (300.0 / f0); f + f0 <= 3500.0; f += f0)
        ripple = std::max (ripple, 0.5 * (probe.dbAt (f) + probe.dbAt (f + f0)) - probe.dbAt (f + 0.5 * f0));
    INFO ("f0 " << f0 << " envelope RMS error " << rms << " dB, inter-harmonic ripple " << ripple << " dB");
    CHECK (rms < 3.0);
    CHECK (ripple < 1.0);
}

TEST_CASE ("Cepstral smoothing equals its definition", "[analysis][envelope]")
{
    // The envelope uses cosine transforms of N / 2 points. The definition: inverse transform of N points, half-Hamming
    // lifter over the quefrencies up to q on both sides, transform back.
    const int order = GENERATE (9, 11, 12), n = 1 << order, bins = n / 2 + 1;
    SpectralEnvelope env;
    env.prepare (order, 48000.0);
    RealFft fft;
    fft.prepare (order);
    std::mt19937 rng (11);
    std::normal_distribution<double> d (-8.0, 4.0);
    std::vector<double> x ((std::size_t) bins), y ((std::size_t) bins), cep ((std::size_t) n);
    std::vector<RealFft::Complex> spec ((std::size_t) bins);
    double worst = 0.0;
    for (const int q : { 16, 37, n / 8, n / 4 })
    {
        for (int k = 0; k < bins; ++k)
            spec[(std::size_t) k] = x[(std::size_t) k] = d (rng);
        fft.inverse (spec.data(), cep.data());
        for (int i = 0; i < n; ++i)
        {
            const int at = std::min (i, n - i);
            cep[(std::size_t) i] *= at <= q ? 0.54 + 0.46 * std::cos (kPi * at / (q + 1)) : 0.0;
        }
        fft.forward (cep.data(), spec.data());
        env.smooth (x.data(), q, y.data());
        for (int k = 0; k < bins; ++k)
            worst = std::max (worst, std::abs (y[(std::size_t) k] - spec[(std::size_t) k].real()));
    }
    INFO ("N " << n << ": largest difference " << worst);
    CHECK (worst < 1.0e-11);
}

TEST_CASE ("LPC-10 estimates the first formants of synthetic vowels", "[analysis][formants]")
{
    const double f0 = GENERATE (110.0, 160.0, 230.0);
    const auto x = vowel (kFs, 1.0, f0, kVowelA);
    EnvelopeProbe probe (x, f0);
    FormantEstimator fe;
    fe.prepare (12, kFs);
    const auto f = fe.estimate (probe.power.data());
    INFO ("f0 " << f0 << " F1 " << f[0].frequencyHz << " F2 " << f[1].frequencyHz << " F3 " << f[2].frequencyHz);
    CHECK (std::abs (f[0].frequencyHz / kVowelA[0].f - 1.0) < 0.12);
    CHECK (std::abs (f[1].frequencyHz / kVowelA[1].f - 1.0) < 0.12);
    CHECK (std::abs (f[2].frequencyHz / kVowelA[2].f - 1.0) < 0.10);
}

TEST_CASE ("A formant missing for a few frames does not merge two trajectories", "[analysis][formants]")
{
    FormantTracker t;
    t.prepare (90.0);
    auto set = [] (std::initializer_list<double> hz) {
        FormantEstimator::Set s {};
        std::size_t i = 0;
        for (double f : hz)
            s[i++] = { f, 100.0, -20.0, 0.9 };
        return s;
    };
    for (int i = 0; i < 20; ++i)
        t.update (set ({ 720.0, 1100.0, 2430.0 }), true);
    for (int i = 0; i < 5; ++i)
        t.update (set ({ 1100.0, 2430.0 }), true); // F1 not found
    const auto during = t.current();
    CHECK (std::abs (during[0].frequencyHz - 720.0) < 1.0); // held, with falling confidence
    CHECK (during[0].confidence < 0.7);
    for (int i = 0; i < 10; ++i)
        t.update (set ({ 720.0, 1100.0, 2430.0 }), true);
    const auto& f = t.current();
    CHECK (std::abs (f[0].frequencyHz - 720.0) < 1.0);
    CHECK (std::abs (f[1].frequencyHz - 1100.0) < 1.0);
    CHECK (std::abs (f[2].frequencyHz - 2430.0) < 1.0);
    CHECK (f[3].frequencyHz == 0.0);
}

TEST_CASE ("YIN finds the period when one upper harmonic dominates", "[analysis][pitch]")
{
    // Belt voice with F1 near the third harmonic: the dips at T/3 and 2T/3 fell below the YIN
    // threshold and the plain first-dip rule returned 3 f0 (seen on VocalSet). The multiple check
    // must return f0; a steady signal must not be moved down an octave.
    const double f0 = GENERATE (220.0, 330.0, 440.0);
    const int dominant = GENERATE (2, 3);
    const auto x = harmonicSignal (kFs, 1.0, f0, 0.5, [&] (double f) {
        const int k = (int) std::lround (f / f0);
        return k == dominant ? 1.0 : (k == 1 ? 0.3 : 0.25 / k);
    });
    const double measured = measureF0 (x, kFs, 0.2);
    INFO ("f0 " << f0 << ", dominant harmonic " << dominant << ": measured " << measured << " Hz");
    CHECK (std::abs (centsBetween (measured, f0)) < 5.0);
}

namespace
{
/** Runs a tracker over a signal at a 256-sample hop; returns the estimates. */
std::vector<PitchTracker::Estimate> trackAll (const Signal& x, PitchTracker::Mode mode)
{
    PitchTracker t;
    t.prepare (kFs, 50.0, 2000.0);
    t.setMode (mode);
    std::vector<PitchTracker::Estimate> out;
    for (std::size_t s = 0; s + (std::size_t) t.frameLength() < x.size(); s += 256)
        out.push_back (t.analyse (x.data() + s));
    return out;
}
} // namespace

TEST_CASE ("Probabilistic tracker follows octave leaps within a few hops", "[analysis][pitch][pyin]")
{
    // Arpeggio of 0.25 s notes: 110, 220, 440, 220, 110 Hz (octave leaps).
    const double notes[] = { 110.0, 220.0, 440.0, 220.0, 110.0 };
    Signal x;
    for (double f : notes)
    {
        const auto seg = harmonic (kFs, 0.25, f, 0.4);
        x.insert (x.end(), seg.begin(), seg.end());
    }
    const auto est = trackAll (x, PitchTracker::Mode::Probabilistic);
    // The estimate of hop i describes the frame centre: sample i * 256 + W.
    const int w = (int) std::ceil (kFs / 50.0);
    int wrong = 0, counted = 0;
    for (std::size_t i = 0; i < est.size(); ++i)
    {
        const double centre = (double) (i * 256 + (std::size_t) w) / kFs;
        const int note = (int) (centre / 0.25);
        const double into = centre - note * 0.25;
        if (note >= 5 || into < 0.05 || into > 0.20)
            continue; // away from note boundaries, where the 40 ms frame straddles two notes
        ++counted;
        if (! est[i].voiced || std::abs (centsBetween (est[i].f0Hz, notes[note])) > 50.0)
            ++wrong;
    }
    INFO (wrong << " wrong of " << counted);
    CHECK (wrong == 0);
}

TEST_CASE ("Probabilistic tracker gives a voicing probability that separates voice from noise", "[analysis][pitch][pyin]")
{
    Signal x;
    for (int k = 0; k < 3; ++k)
    {
        const auto v = vowel (kFs, 0.4, 150.0, kVowelA, 0.4);
        const auto n = noise (kFs, 0.4, 0.05, 11u + (unsigned) k);
        x.insert (x.end(), v.begin(), v.end());
        x.insert (x.end(), n.begin(), n.end());
    }
    const auto est = trackAll (x, PitchTracker::Mode::Probabilistic);
    const int w = (int) std::ceil (kFs / 50.0);
    double pv = 0.0, pn = 0.0;
    int nv = 0, nn = 0;
    for (std::size_t i = 0; i < est.size(); ++i)
    {
        const double centre = (double) (i * 256 + (std::size_t) w) / kFs;
        const double into = std::fmod (centre, 0.4);
        if (into < 0.08 || into > 0.32)
            continue;
        const bool voicedSegment = ((int) (centre / 0.4)) % 2 == 0;
        (voicedSegment ? pv : pn) += est[i].voicedProbability;
        ++(voicedSegment ? nv : nn);
    }
    pv /= std::max (nv, 1);
    pn /= std::max (nn, 1);
    INFO ("mean P(voiced): voice " << pv << ", noise " << pn);
    CHECK (pv > 0.95);
    CHECK (pn < 0.1);
}

TEST_CASE ("Probabilistic tracker makes no more octave errors than classic YIN on a breathy voice", "[analysis][pitch][pyin]")
{
    // Weak fundamental, strong second harmonic, aspiration noise: a classic case for octave errors.
    const double f0 = GENERATE (98.0, 196.0, 330.0);
    auto x = harmonicSignal (kFs, 2.0, f0, 0.3, [&] (double f) {
        const int k = (int) std::lround (f / f0);
        return k == 1 ? 0.15 : (k == 2 ? 1.0 : 0.6 / k);
    });
    const auto n = noise (kFs, 2.0, 0.04, 99u);
    for (std::size_t i = 0; i < x.size(); ++i)
        x[i] += n[i];
    auto octaveErrors = [&] (PitchTracker::Mode m) {
        int errors = 0;
        for (const auto& e : trackAll (x, m))
            if (e.voiced && std::abs (centsBetween (e.f0Hz, f0)) > 600.0)
                ++errors;
        return errors;
    };
    const int classic = octaveErrors (PitchTracker::Mode::Classic), prob = octaveErrors (PitchTracker::Mode::Probabilistic);
    INFO ("f0 " << f0 << ": octave errors classic " << classic << ", probabilistic " << prob);
    CHECK (prob <= classic);
}

TEST_CASE ("The octave decision keeps a voice whose periods start to alternate, and a low voice with strong even harmonics", "[analysis][pitch][octave]")
{
    // Both signals have the period of 95 Hz at the end; their correct reading differs. (1) A 190 Hz voice; after 0.6 s
    // every second period becomes a little weaker (the odd harmonics of 95 Hz appear 16.5 dB below the others). The
    // dip at twice the period gets deeper, and the 0.2.0 tracker jumped to 95 Hz. (2) A 95 Hz voice whose odd
    // harmonics are 5 dB below the even ones.
    const bool alternating = GENERATE (true, false);
    const double low = 95.0, fs = kFs;
    const int n = (int) (1.6 * fs);
    std::vector<double> x ((std::size_t) n);
    std::mt19937 rng (11);
    std::normal_distribution<double> g (0.0, 1.0);
    for (int k = 1; k * low < 4000.0; ++k)
    {
        const double a = 0.2 / std::sqrt ((double) k);
        for (int i = 0; i < n; ++i)
        {
            const double odd = alternating ? 0.15 * std::clamp (((double) i / fs - 0.6) / 0.1, 0.0, 1.0) : 0.56;
            x[(std::size_t) i] += a * ((k & 1) != 0 ? odd : 1.0) * std::cos (kTwoPi * k * low * i / fs + 0.4 * k * k);
        }
    }
    for (double& v : x)
        v += 0.004 * g (rng);
    PitchTracker t;
    t.prepare (fs);
    int right = 0, voiced = 0;
    for (int start = 0; start + t.frameLength() <= n; start += 256)
    {
        const auto e = t.analyse (x.data() + start);
        if (start < 38400 || ! e.voiced)
            continue;
        ++voiced;
        right += std::abs (1200.0 * std::log2 (e.f0Hz / (alternating ? 190.0 : 95.0))) < 50.0 ? 1 : 0;
    }
    INFO ((alternating ? "alternating periods of 190 Hz" : "95 Hz with strong even harmonics") << ": right in " << right << " of " << voiced);
    REQUIRE (voiced > 100);
    CHECK (right > 0.98 * voiced);
}
