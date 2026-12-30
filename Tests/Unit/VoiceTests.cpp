// VOICE PRINT, BREATH PULSE and TASTE: what they promise, and that they leave everything else alone.
#include "DSP/Assist/TasteTest.h"
#include "DSP/Voice/VoiceModel.h"
#include "DSP/ZIPTA/VoiceTake.h"
#include "DSP/ZIPTA/ZiptaProcessor.h"
#include "Support/AllocationCounter.h"
#include "Support/TestSignals.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>
#include <limits>
#include <random>

using namespace zygote::pitch;
using namespace zp::test;

namespace
{
constexpr double kFs = 48000.0;
using FSignal = std::vector<float>;

/** A singer: five vowels of a tract 15 % shorter than that of kVowelA. */
const std::array<std::array<Formant, 4>, 5> kSinger { {
    { Formant { 840, 95 }, { 1254, 115 }, { 2806, 165 }, { 3910, 255 } },  // a
    { Formant { 552, 75 }, { 2128, 115 }, { 2932, 165 }, { 4025, 255 } },  // e
    { Formant { 330, 65 }, { 2587, 115 }, { 3392, 175 }, { 4025, 255 } },  // i
    { Formant { 552, 75 }, { 943, 95 }, { 2932, 165 }, { 3795, 255 } },    // o
    { Formant { 356, 65 }, { 1000, 95 }, { 2587, 155 }, { 3795, 255 } } } }; // u

std::vector<double> levelsOf (const std::array<Formant, 4>& vowel, double f0)
{
    std::vector<double> y;
    for (int h = 1; h * f0 < 9000.0; ++h)
        y.push_back (std::log (std::abs (tractAt (h * f0, vowel))));
    return y;
}

/** The engine's cubic through harmonics 1 .. n at u. */
double cubic (const std::vector<double>& y, double u)
{
    const int n = (int) y.size(), i = std::min ((int) u, n - 1);
    const auto at = [&] (int h) { return y[(std::size_t) std::clamp (h, 1, n) - 1]; };
    const double x = u - i, d = at (i + 1) - at (i);
    const double a = i > 1 ? 0.5 * (at (i + 1) - at (i - 1)) : d, b = i + 2 <= n ? 0.5 * (at (i + 2) - at (i)) : d;
    return at (i) + x * (a + x * (3.0 * d - 2.0 * a - b + x * (a + b - 2.0 * d)));
}

VoiceLearner slides (double lowHz, double seconds)
{
    VoiceLearner learner;
    std::mt19937 rng (3);
    std::normal_distribution<double> scatter (0.0, 0.17); // 1.5 dB from harmonic to harmonic, as in a room
    for (const auto& v : kSinger)
        for (double t = 0.0; t < seconds; t += 0.02)
        {
            const double f0 = lowHz * std::exp2 (0.5 - 0.5 * std::cos (kTwoPi * t / seconds));
            auto y = levelsOf (v, f0);
            for (double& l : y)
                l += scatter (rng);
            learner.add (y.data(), (int) y.size(), f0, 0.02);
        }
    return learner;
}

FSignal toFloat (const Signal& x)
{
    FSignal y (x.size());
    for (std::size_t i = 0; i < x.size(); ++i)
        y[i] = (float) x[i];
    return y;
}

std::vector<FSignal> render (const std::vector<FSignal>& in, const ZiptaParameters& p, const VoicePrint& print = {}, int block = 512, unsigned seed = 0)
{
    ZiptaProcessor z;
    z.setVoicePrint (print);
    z.setParameters (p);
    z.prepare (kFs, 4096, (int) in.size());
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

ZiptaParameters shifted (double semitones)
{
    auto p = modeDefaults (ProcessingMode::Vocal);
    p.pitchSemitones = semitones;
    p.autoLevel = false;
    return p;
}

/** Spectrum of eight periods of f around sample c at frequency hz (Blackman-Harris), amplitude scale. */
std::complex<double> bin (const FSignal& y, int c, double f, double hz)
{
    const int n = (int) std::lround (8.0 * kFs / f);
    std::complex<double> s {};
    double w = 0.0;
    const std::complex<double> turn = std::polar (1.0, -kTwoPi * hz / kFs);
    std::complex<double> e = std::polar (1.0, kTwoPi * hz / kFs * (n / 2));
    for (int i = 0; i < n; ++i, e *= turn)
    {
        const double t = kTwoPi * i / n, g = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2.0 * t) - 0.01168 * std::cos (3.0 * t);
        s += g * (double) y[(std::size_t) (c - n / 2 + i)] * e;
        w += g;
    }
    return 2.0 * s / w;
}
} // namespace

TEST_CASE ("A print of ten seconds knows what lies between the harmonics of the singer", "[voice][print]")
{
    const auto print = slides (260.0, 2.0).learn();
    REQUIRE (print.learned);
    CHECK (std::abs (print.seconds - 10.0f) < 0.3f);
    CHECK (print.lowHz < 275.0f);
    CHECK (print.highHz > 490.0f);
    VoiceReader reader;
    reader.setPrint (print);
    double today = 0.0, known = 0.0;
    int n = 0;
    for (double f0 : { 311.0, 349.0, 392.0, 440.0 })
        for (const auto& v : kSinger)
        {
            const auto y = levelsOf (v, f0);
            reader.reset();
            for (int i = 0; i < 20; ++i)
                reader.read (y.data(), (int) y.size(), f0, 256.0 / kFs);
            CHECK (reader.trust() > 0.95);
            std::vector<double> shape;
            for (std::size_t h = 1; h <= y.size(); ++h)
                shape.push_back (reader.at ((double) h * f0));
            for (double u = 1.5; u * f0 < 4500.0; u += 1.0, ++n)
            {
                const double truth = std::log (std::abs (tractAt (u * f0, v))), own = cubic (y, u);
                today += std::pow (8.686 * (own - truth), 2.0);
                known += std::pow (8.686 * (own + reader.at (u * f0) - cubic (shape, u) - truth), 2.0);
            }
        }
    today = std::sqrt (today / n);
    known = std::sqrt (known / n);
    INFO ("error half-way between the harmonics: " << today << " dB from the harmonics alone, " << known << " dB with the print");
    CHECK (known < 0.65 * today);
}

TEST_CASE ("A print needs enough voice, is made the same every time, and goes on below the lowest note", "[voice][print]")
{
    CHECK_FALSE (slides (260.0, 0.4).learn().learned);
    CHECK_FALSE (VoiceLearner().learn().learned);
    const auto a = slides (260.0, 1.0).learn(), b = slides (260.0, 1.0).learn();
    REQUIRE (a.learned);
    CHECK (a == b);
    int lowest = 0;
    while (voiceNodeHz (lowest + 1) < 255.0)
        ++lowest;
    for (int k = 0; k < VoicePrint::kShapes; ++k)
        for (int g = 0; g < lowest; ++g)
            REQUIRE (std::abs (a.shift[(std::size_t) (k * VoicePrint::kNodes + g)] - a.shift[(std::size_t) (k * VoicePrint::kNodes)]) < 1.0e-6f);
}

TEST_CASE ("The voice model tells voices from sounds no throat makes", "[voice][print]")
{
    VoiceReader reader;
    const auto trust = [&] (const std::vector<double>& y, double f0) {
        reader.reset();
        for (int i = 0; i < 40; ++i)
            reader.read (y.data(), (int) y.size(), f0, 256.0 / kFs);
        return reader.trust();
    };
    for (double f0 : { 120.0, 220.0, 440.0 })
    {
        for (const auto& v : kSinger)
            CHECK (trust (levelsOf (v, f0), f0) > 0.9);
        std::vector<double> square; // every second harmonic missing: 30 dB below its neighbours, as the engine enters it
        for (int h = 1; h * f0 < 9000.0; ++h)
            square.push_back (-std::log ((double) h) - ((h & 1) != 0 ? 0.0 : 3.45));
        INFO ("square wave at " << f0 << " Hz");
        if (f0 > 130.0) // below, the harmonics say it all and the model has no part (kShapeFrom)
            CHECK (trust (square, f0) < 0.1);
    }
    CHECK (std::isfinite (reader.at (0.0)));
    CHECK (std::isfinite (reader.at (1.0e5)));
}

TEST_CASE ("With the singer's print an octave down is closer to the singer's own low voice", "[voice][print][zipta]")
{
    // The take is audio here: the engine reads it itself.
    Signal take;
    for (const auto& v : kSinger)
    {
        const auto x = pulseVoice (kFs, 1.4, [] (double t) { return 280.0 * std::exp2 (0.5 - 0.5 * std::cos (kTwoPi * t / 1.4)); }, [] (double) { return 1.0; }, v, 0.004, 0.4);
        take.insert (take.end(), x.begin(), x.end());
        take.insert (take.end(), 4800, 0.0);
    }
    const auto sound = toFloat (take);
    const auto print = learnVoice (&sound, 1, (int) sound.size(), kFs);
    REQUIRE (print.learned);
    INFO ("learned from " << print.seconds << " s, " << print.lowHz << " to " << print.highHz << " Hz");
    double error[2] {}, low[2] {};
    for (int vowel : { 0, 1, 3 })
        for (double f0 : { 392.0, 440.0 })
        {
            const auto& v = kSinger[(std::size_t) vowel];
            const auto x = toFloat (pulseVoice (kFs, 1.3, [f0] (double) { return f0; }, [] (double) { return 1.0; }, v, 0.002, 0.4));
            for (int with = 0; with < 2; ++with)
            {
                auto p = shifted (-12.0);
                p.voicePrint = with;
                const auto y = render ({ x }, p, print)[0];
                std::vector<double> e, old;
                for (int k = 1; k * 0.5 * f0 < 4500.0; ++k)
                {
                    double power = 0.0;
                    for (int c = 36000; c < 56000; c += 2000)
                        power += std::norm (bin (y, c, 0.5 * f0, k * 0.5 * f0));
                    const double d = 10.0 * std::log10 (power / 10.0 + 1.0e-20) - 20.0 * std::log10 (std::abs (tractAt (k * 0.5 * f0, v)));
                    ((k & 1) != 0 ? e : old).push_back (d);
                }
                auto s = old;
                std::sort (s.begin(), s.end());
                const double gain = s[s.size() / 2]; // the harmonics that were there before
                low[with] += std::abs (e[0] - gain) / 6.0;
                double sum = 0.0;
                for (std::size_t i = 1; i < e.size(); ++i)
                    sum += std::pow (e[i] - gain, 2.0);
                error[with] += std::sqrt (sum / (double) (e.size() - 1)) / 6.0;
            }
        }
    INFO ("new harmonics against the tract: " << error[0] << " -> " << error[1] << " dB; new fundamental " << low[0] << " -> " << low[1] << " dB");
    CHECK (error[1] < 0.75 * error[0]);
    CHECK (low[1] < low[0] + 0.5);
}

TEST_CASE ("BREATH PULSE lets the breath swell with the new periods and keeps its level", "[voice][breath][zipta]")
{
    // Above 3 kHz, against the pulses of the harmonics; the ideal is the same voice at the new pitch.
    const double st = GENERATE (-5.0, 5.0), f0 = 200.0, f = f0 * semitonesToRatio (st);
    const auto voice = [&] (double hz, unsigned seed) {
        return toFloat (pulseVoice (kFs, 3.0, [hz] (double) { return hz; }, [] (double) { return 1.0; }, kVowelA, 0.004, 0.4, seed, 0.5));
    };
    const auto listen = [&] (const FSignal& y) {
        std::complex<double> num {};
        double power = 0.0, harmonics = 0.0;
        for (int c = 40000; c < 130000; c += 480)
        {
            std::complex<double> h {}, z {};
            std::complex<double> a = bin (y, c, f, std::ceil (3000.0 / f) * f), m = bin (y, c, f, (std::ceil (3000.0 / f) + 0.5) * f);
            for (int k = (int) std::ceil (3000.0 / f) + 1; k * f < 6000.0; ++k)
            {
                const auto a1 = bin (y, c, f, k * f), m1 = bin (y, c, f, (k + 0.5) * f);
                h += a1 * std::conj (a);
                z += m1 * std::conj (m);
                power += 0.5 * (std::norm (m) + std::norm (m1));
                harmonics += std::norm (a1);
                a = a1;
                m = m1;
            }
            num += z * std::conj (h) / (std::abs (h) + 1.0e-30);
        }
        return std::pair { (num / power).real(), 10.0 * std::log10 (power / harmonics) };
    };
    const auto x = voice (f0, 1);
    auto p = shifted (st);
    const auto off = listen (render ({ x }, p)[0]);
    p.breathPulse = 1.0;
    const auto on = listen (render ({ x }, p)[0]);
    const auto ideal = listen (voice (f, 9));
    INFO (st << " semitones: swell " << off.first << " off, " << on.first << " on, " << ideal.first << " ideal; breath against the harmonics " << off.second << ", " << on.second << ", " << ideal.second << " dB");
    CHECK (off.first < 0.12);
    CHECK (on.first > 0.6 * ideal.first);
    CHECK (on.first < 1.4 * ideal.first);
    CHECK (std::abs (on.second - off.second) < 1.0);
}

TEST_CASE ("Print and breath: any block size, no allocation, stereo kept, finite on anything", "[voice][realtime][zipta]")
{
    const auto print = slides (200.0, 1.0).learn();
    REQUIRE (print.learned);
    auto p = shifted (GENERATE (-12.0, 4.0));
    p.voicePrint = 1.0;
    p.breathPulse = 1.0;
    const auto l = toFloat (pulseVoice (kFs, 1.2, [] (double t) { return 300.0 + 40.0 * std::sin (30.0 * t); }, [] (double t) { return std::fmod (t, 0.5) < 0.42 ? 1.0 : 0.0; }, kSinger[0], 0.01, 0.4));
    auto quiet = l;
    for (float& v : quiet)
        v *= 0.5f;
    const auto a = render ({ l, quiet }, p, print, 512);
    REQUIRE (a == render ({ l, quiet }, p, print, 1));
    REQUIRE (a == render ({ l, quiet }, p, print, 0, 77));
    double worst = 0.0;
    for (std::size_t i = 0; i < l.size(); ++i)
        worst = std::max (worst, (double) std::abs (a[1][i] - 0.5f * a[0][i]));
    CHECK (worst < 1.0e-6);

    ZiptaProcessor z;
    z.setParameters (p);
    z.prepare (kFs, 512, 2);
    auto x = l, y = toFloat (noise (kFs, 1.2, 0.05, 5));
    x[9000] = std::numeric_limits<float>::quiet_NaN();
    y[12000] = 1.0e6f;
    {
        zygote::test::ScopedAllocationCounter counter;
        for (std::size_t off = 0; off + 480 <= x.size(); off += 480)
        {
            if (off == 14400)
                z.setVoicePrint (print);
            p.voicePrint = off % 9600 < 4800 ? 1.0 : 0.0;
            p.breathPulse = off % 14400 < 7200 ? 1.0 : 0.3;
            z.setParameters (p);
            float* ptr[2] = { x.data() + off, y.data() + off };
            z.process (ptr, 2, 480);
        }
        REQUIRE (counter.allocations() == 0);
    }
    for (std::size_t i = 0; i < x.size(); ++i)
        REQUIRE ((std::isfinite (x[i]) && std::isfinite (y[i])));
}

//==================================================================================================
TEST_CASE ("TASTE finds what a listener likes in eight answers", "[taste]")
{
    // Listeners with a favourite of their own, ears of their own and slips now and then.
    std::mt19937 rng (21);
    std::normal_distribution<double> n;
    std::uniform_real_distribution<double> u;
    const auto apart = [] (const TasteOffset& a, const TasteOffset& b) {
        double d = 0.0;
        for (int i = 0; i < 3; ++i)
            d += std::pow ((a[i] - b[i]) / TasteTest::kStep[(std::size_t) i], 2.0);
        return std::sqrt (d);
    };
    std::vector<double> before, after;
    for (unsigned listener = 0; listener < 80; ++listener)
    {
        const TasteOffset likes { std::clamp (2.0 * n (rng), -5.0, 5.0), std::clamp (1.1 * n (rng), -2.5, 2.5), std::clamp (0.22 * n (rng), -0.5, 0.5) };
        const double ears = 1.2 * std::exp (0.4 * n (rng));
        TasteTest t;
        t.start (true, true, true, listener);
        for (int q = 0; q < TasteTest::kQuestions; ++q)
        {
            const auto p = TasteTest::likely (t.pair().first, t.pair().second, likes, ears);
            double x = u (rng);
            int a = 0;
            while (a < 4 && x > p[(std::size_t) a])
                x -= p[(std::size_t) a++];
            t.answer ((TasteTest::Answer) a);
        }
        before.push_back (apart ({}, likes));
        after.push_back (apart (t.best(), likes));
    }
    std::sort (before.begin(), before.end());
    std::sort (after.begin(), after.end());
    INFO ("distance from the favourite in just noticeable steps, median: " << before[40] << " -> " << after[40] << ", worst tenth " << before[72] << " -> " << after[72]);
    CHECK (after[40] < 0.9);
    CHECK (after[40] < 0.6 * before[40]);
    CHECK (after[72] < before[72]);
}

TEST_CASE ("TASTE changes nothing without a reason, can take an answer back and asks only what matters", "[taste]")
{
    TasteTest t;
    t.start();
    CHECK (std::abs (t.best().formant) < 1.0e-9);
    const auto first = t.pair();
    for (int i = 0; i < 8; ++i)
        t.answer (TasteTest::Answer::Same);
    CHECK (std::abs (t.best().formant) < 0.6);
    CHECK (std::abs (t.best().tilt) < 0.35);
    CHECK (std::abs (t.best().intensity) < 0.1);

    t.start();
    t.answer (TasteTest::Answer::MuchA);
    const auto second = t.pair();
    const auto liked = t.best();
    t.answer (TasteTest::Answer::B);
    REQUIRE (t.back());
    CHECK (t.answered() == 1);
    CHECK (std::abs (t.pair().first.formant - second.first.formant) < 1.0e-12);
    CHECK (std::abs (t.best().formant - liked.formant) < 1.0e-9);
    REQUIRE (t.back());
    CHECK (std::abs (t.pair().first.formant - first.first.formant) < 1.0e-12);
    CHECK_FALSE (t.back());

    t.start (true, false, false);
    for (int i = 0; i < 6; ++i)
    {
        CHECK (t.pair().first.tilt == 0.0);
        CHECK (t.pair().second.intensity == 0.0);
        CHECK (t.pair().first.formant != t.pair().second.formant);
        t.answer (t.pair().first.formant < t.pair().second.formant ? TasteTest::Answer::A : TasteTest::Answer::B);
    }
    CHECK (t.best().formant < -1.5);
    CHECK (t.best().tilt == 0.0);
}

TEST_CASE ("A taste becomes PRESERVE between the voice and the shift, FORMANT beyond", "[taste]")
{
    const TasteKnobs now { 1.0, 0.0, 0.5, 1.0 };
    const auto partly = knobsFor (now, -12.0, false, { -3.0, 0.5, -0.1 });
    CHECK (std::abs (partly.preserve - 0.75) < 1.0e-9);
    CHECK (partly.formant == 0.0);
    CHECK (std::abs (partly.tilt - 1.0) < 1.0e-9);
    CHECK (std::abs (partly.intensity - 0.9) < 1.0e-9);
    const auto against = knobsFor (now, -12.0, false, { 2.0, 0.0, 0.0 });
    CHECK (against.preserve == 1.0);
    CHECK (std::abs (against.formant - 2.0) < 1.0e-9);
    const auto beyond = knobsFor (now, 3.0, false, { 4.0, 0.0, 0.0 });
    CHECK (beyond.preserve == 0.0);
    CHECK (std::abs (beyond.formant - 1.0) < 1.0e-9);
    // No transposition, LINK or a held note: FORMANT alone. Nothing asked, nothing changed.
    CHECK (std::abs (knobsFor (now, 0.0, false, { 1.5, 0.0, 0.0 }).formant - 1.5) < 1.0e-9);
    CHECK (knobsFor ({ 0.6, 1.0, 0.0, 1.0 }, -12.0, true, { 1.5, 0.0, 0.0 }).preserve == 0.6);
    // The place of the formants is what was asked for, whatever knobs it takes.
    for (double shift : { -12.0, -5.0, 4.0, 12.0 })
        for (double d : { -4.0, -1.0, 0.0, 2.5 })
        {
            const TasteKnobs k { 0.7, 0.8, 0.0, 1.0 };
            const auto q = knobsFor (k, shift, false, { d, 0.0, 0.0 });
            CHECK (std::abs (q.formant + (1.0 - q.preserve) * shift - (k.formant + (1.0 - k.preserve) * shift + d)) < 1.0e-9);
        }
}

TEST_CASE ("Clip loudness follows BS.1770", "[taste][loudness]")
{
    std::vector<float> x (96000 * 3);
    for (std::size_t i = 0; i < x.size(); ++i)
        x[i] = (float) (0.1 * std::sin (kTwoPi * 997.0 * (double) i / 48000.0)); // -20 dBFS
    const float* both[2] = { x.data(), x.data() };
    CHECK (std::abs (clipLoudness (both, 2, (int) x.size(), 48000.0) + 20.0) < 0.1);
    CHECK (std::abs (clipLoudness (both, 1, (int) x.size(), 48000.0) + 23.01) < 0.1);
    // Silence between phrases does not count.
    auto y = x;
    std::fill (y.begin() + (long) (y.size() / 2), y.end(), 0.0f);
    const float* half[1] = { y.data() };
    CHECK (std::abs (clipLoudness (half, 1, (int) y.size(), 48000.0) + 23.01) < 0.3);
    std::fill (y.begin(), y.end(), 0.0f);
    CHECK (clipLoudness (half, 1, (int) y.size(), 48000.0) < -100.0);
}
