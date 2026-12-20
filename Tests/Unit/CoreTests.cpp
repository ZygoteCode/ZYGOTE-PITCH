// Core primitives: FFT, windows, math helpers (docs/MATHEMATICS.md section 1).
#include "DSP/Core/Fft.h"
#include "DSP/Core/MathUtils.h"
#include "DSP/Core/Window.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <random>
#include <vector>

using namespace zygote::pitch;
using Catch::Matchers::WithinAbs;

TEST_CASE ("Real FFT matches a direct DFT and inverts exactly", "[core][fft]")
{
    const int order = GENERATE (3, 6, 10, 13);
    const int n = 1 << order;
    RealFft fft;
    fft.prepare (order);
    std::mt19937 rng (order);
    std::normal_distribution<double> d;
    std::vector<double> x ((std::size_t) n), y ((std::size_t) n);
    for (auto& v : x)
        v = d (rng);
    std::vector<RealFft::Complex> X ((std::size_t) fft.numBins());
    fft.forward (x.data(), X.data());

    if (n <= 1024)
    {
        double worst = 0.0;
        for (int k = 0; k < fft.numBins(); ++k)
        {
            RealFft::Complex ref {};
            for (int i = 0; i < n; ++i)
                ref += x[(std::size_t) i] * std::polar (1.0, -kTwoPi * k * i / n);
            worst = std::max (worst, std::abs (ref - X[(std::size_t) k]));
        }
        CHECK (worst < 1.0e-9 * n);
    }
    fft.inverse (X.data(), y.data());
    double err = 0.0;
    for (int i = 0; i < n; ++i)
        err = std::max (err, std::abs (y[(std::size_t) i] - x[(std::size_t) i]));
    CHECK (err < 1.0e-12 * order);
}

TEST_CASE ("Hann analysis x synthesis overlap-adds to a constant", "[core][window]")
{
    const int overlap = GENERATE (4, 8, 16);
    const int n = 1024, hop = n / overlap;
    std::vector<double> w;
    fillHann (w, n);
    const double g = overlapAddNormalisation (w, w, hop);
    for (int s = 0; s < hop; ++s)
    {
        double sum = 0.0;
        for (int i = s; i < n; i += hop)
            sum += w[(std::size_t) i] * w[(std::size_t) i];
        REQUIRE_THAT (sum * g, WithinAbs (1.0, 1.0e-12));
    }
}

TEST_CASE ("princarg wraps to [-pi, pi) and pitch ratios are exact", "[core]")
{
    for (double p : { -100.0, -3.5, -kPi, 0.0, 1.0, kPi, 7.0, 1000.0 })
    {
        const double w = princarg (p);
        REQUIRE (w >= -kPi);
        REQUIRE (w < kPi);
        REQUIRE_THAT (std::remainder (w - p, kTwoPi), WithinAbs (0.0, 1.0e-9));
    }
    REQUIRE_THAT (semitonesToRatio (12.0), WithinAbs (2.0, 1.0e-15));
    REQUIRE_THAT (semitonesToRatio (-12.0), WithinAbs (0.5, 1.0e-15));
    REQUIRE_THAT (centsToRatio (1200.0), WithinAbs (2.0, 1.0e-15));
    REQUIRE_THAT (ratioToCents (semitonesToRatio (7.0)), WithinAbs (700.0, 1.0e-9));
}
