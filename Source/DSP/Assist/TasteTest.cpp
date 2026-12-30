#include "DSP/Assist/TasteTest.h"

#include "DSP/Core/MathUtils.h"

#include <algorithm>

namespace zygote::pitch
{
namespace
{
    constexpr std::array<double, 3> kSpread { 2.0, 1.1, 0.22 };  // favourites before any answer: standard deviation around the start
    constexpr std::array<int, 3> kPoints { 17, 11, 9 };
    constexpr std::array<double, 3> kSensitivityShare { 0.25, 0.5, 0.25 };
    constexpr double kSameUpTo = 0.5, kMuchFrom = 1.6, kSlips = 0.04;

    double normal (double x) noexcept { return 0.5 * std::erfc (-x / 1.4142135623730951); }
    double distance (const TasteOffset& a, const TasteOffset& b) noexcept
    {
        double d = 0.0;
        for (int i = 0; i < 3; ++i)
            d += std::pow ((a[i] - b[i]) / TasteTest::kStep[(std::size_t) i], 2.0);
        return std::sqrt (d);
    }
    TasteOffset make (const std::array<double, 3>& v) noexcept { return { v[0], v[1], v[2] }; }
} // namespace

std::array<double, 5> TasteTest::likely (const TasteOffset& a, const TasteOffset& b, const TasteOffset& t, double k) noexcept
{
    const double z = k * (distance (b, t) - distance (a, t)) / 1.4142135623730951; // > 0: A is nearer
    const double below[4] = { normal (kMuchFrom - z), normal (kSameUpTo - z), normal (-kSameUpTo - z), normal (-kMuchFrom - z) };
    std::array<double, 5> p { 1.0 - below[0], below[0] - below[1], below[1] - below[2], below[2] - below[3], below[3] };
    for (double& v : p)
        v = kSlips / 5.0 + (1.0 - kSlips) * std::max (v, 0.0);
    return p;
}

void TasteTest::start (bool formant, bool tilt, bool intensity, unsigned seed)
{
    free = { formant, tilt, intensity };
    order = seed * 2654435761u | 1u;
    history.clear();
    points.clear();
    prior.clear();
    std::array<std::vector<double>, 3> axis;
    for (std::size_t i = 0; i < 3; ++i)
    {
        const int n = free[i] ? kPoints[i] : 1;
        for (int j = 0; j < n; ++j)
            axis[i].push_back (n == 1 ? 0.0 : kRange[i] * (2.0 * j / (n - 1) - 1.0));
    }
    double sum = 0.0;
    for (double x : axis[0])
        for (double y : axis[1])
            for (double z : axis[2])
            {
                points.push_back ({ x, y, z });
                double e = 0.0;
                for (int i = 0; i < 3; ++i)
                    e += std::pow (points.back()[i] / kSpread[(std::size_t) i], 2.0);
                for (double s : kSensitivityShare)
                {
                    prior.push_back (s * std::exp (-0.5 * e));
                    sum += prior.back();
                }
            }
    for (double& p : prior)
        p /= sum;
    weight = prior;
    choose();
}

void TasteTest::weigh (const Given& g)
{
    double sum = 0.0;
    for (std::size_t p = 0; p < points.size(); ++p)
        for (std::size_t k = 0; k < kSensitivity.size(); ++k)
            sum += weight[p * 3 + k] *= likely (g.pair.first, g.pair.second, points[p], kSensitivity[k])[(std::size_t) g.answer];
    for (double& w : weight)
        w /= sum;
}

void TasteTest::answer (Answer a)
{
    history.push_back ({ now, a });
    weigh (history.back());
    choose();
}

bool TasteTest::back()
{
    if (history.empty())
        return false;
    now = history.back().pair;
    history.pop_back();
    weight = prior;
    for (const auto& g : history)
        weigh (g);
    return true;
}

TasteOffset TasteTest::best() const noexcept
{
    std::array<double, 3> m {};
    for (std::size_t p = 0; p < points.size(); ++p)
        for (std::size_t k = 0; k < 3; ++k)
            for (int i = 0; i < 3; ++i)
                m[(std::size_t) i] += weight[p * 3 + k] * points[p][i];
    return make (m);
}

TasteOffset TasteTest::uncertainty() const noexcept
{
    const auto m = best();
    std::array<double, 3> v {};
    for (std::size_t p = 0; p < points.size(); ++p)
        for (std::size_t k = 0; k < 3; ++k)
            for (int i = 0; i < 3; ++i)
                v[(std::size_t) i] += weight[p * 3 + k] * std::pow (points[p][i] - m[i], 2.0);
    for (double& x : v)
        x = std::sqrt (x);
    return make (v);
}

void TasteTest::choose()
{
    static constexpr double directions[9][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 1, 0 }, { 1, -1, 0 }, { 1, 0, 1 }, { 1, 0, -1 }, { 0, 1, 1 }, { 0, 1, -1 } };
    const auto m = best(), s = uncertainty();
    double most = -1.0;
    std::pair<TasteOffset, TasteOffset> chosen;
    for (const auto& d : directions)
    {
        if ((d[0] != 0.0 && ! free[0]) || (d[1] != 0.0 && ! free[1]) || (d[2] != 0.0 && ! free[2]))
            continue;
        const double norm = std::sqrt (d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        for (double apart : { 2.0, 3.0, 4.0, 5.0 })
        {
            std::array<double, 3> a {}, b {};
            for (std::size_t i = 0; i < 3; ++i)
            {
                const double h = 0.5 * apart * d[i] / norm * std::max (s[(int) i], 0.4 * kStep[i]);
                a[i] = std::clamp (m[(int) i] + h, -kRange[i], kRange[i]);
                b[i] = std::clamp (m[(int) i] - h, -kRange[i], kRange[i]);
            }
            const auto x = make (a), y = make (b);
            std::array<double, 5> mean {};
            double known = 0.0; // - entropy of the answer when t and k are known
            for (std::size_t p = 0; p < points.size(); ++p)
                for (std::size_t k = 0; k < 3; ++k)
                {
                    const double w = weight[p * 3 + k];
                    if (w < 1.0e-9)
                        continue;
                    const auto q = likely (x, y, points[p], kSensitivity[k]);
                    for (std::size_t c = 0; c < 5; ++c)
                    {
                        mean[c] += w * q[c];
                        known += w * q[c] * std::log (q[c]);
                    }
                }
            double information = known;
            for (double q : mean)
                information -= q * std::log (q);
            if (information > most)
            {
                most = information;
                chosen = { x, y };
            }
        }
    }
    unsigned h = order ^ (unsigned) (history.size() + 1) * 40503u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    now = (h & 1u) != 0 ? std::pair { chosen.second, chosen.first } : chosen;
}

//==================================================================================================
TasteKnobs knobsFor (const TasteKnobs& now, double shift, bool onlyFormant, const TasteOffset& taste) noexcept
{
    TasteKnobs k = now;
    k.tilt = std::clamp (now.tilt + taste.tilt, -6.0, 6.0);
    k.intensity = std::clamp (now.intensity + taste.intensity, 0.0, 2.0);
    if (onlyFormant || std::abs (shift) < 1.0)
    {
        k.formant = std::clamp (now.formant + taste.formant, -24.0, 24.0);
        return k;
    }
    const double place = now.formant + (1.0 - now.preserve) * shift + taste.formant;
    k.preserve = std::clamp (1.0 - place / shift, 0.0, 1.0);
    k.formant = std::clamp (place - (1.0 - k.preserve) * shift, -24.0, 24.0);
    if (std::abs (k.formant) < 1.0e-9)
        k.formant = 0.0;
    return k;
}

double clipLoudness (const float* const* channels, int numChannels, int numSamples, double fs)
{
    // K weighting as in LoudnessMatcher (BS.1770 at any sample rate).
    double c[2][5];
    {
        const double q = 0.7071752369554196, k = std::tan (kPi * 1681.974450955533 / fs), vh = std::pow (10.0, 3.999843853973347 / 20.0), vb = std::pow (vh, 0.4996667741545416), a0 = 1.0 + k / q + k * k;
        const double v[5] = { (vh + vb * k / q + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
        std::copy (v, v + 5, c[0]);
    }
    {
        const double q = 0.5003270373238773, k = std::tan (kPi * 38.13547087602444 / fs), a0 = 1.0 + k / q + k * k;
        const double v[5] = { 1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
        std::copy (v, v + 5, c[1]);
    }
    const int step = std::max (1, (int) (0.1 * fs)), parts = numSamples / step;
    std::vector<double> power ((std::size_t) std::max (parts, 1), 0.0); // of 100 ms
    for (int ch = 0; ch < numChannels; ++ch)
    {
        double z[2][2] {};
        for (int i = 0; i < parts * step; ++i)
        {
            double x = channels[ch][i];
            for (int s = 0; s < 2; ++s)
            {
                const double y = c[s][0] * x + z[s][0];
                z[s][0] = c[s][1] * x - c[s][3] * y + z[s][1];
                z[s][1] = c[s][2] * x - c[s][4] * y;
                x = y;
            }
            power[(std::size_t) (i / step)] += x * x / step;
        }
    }
    std::vector<double> blocks;
    for (int i = 0; i + 4 <= parts; ++i)
        blocks.push_back (0.25 * (power[(std::size_t) i] + power[(std::size_t) i + 1] + power[(std::size_t) i + 2] + power[(std::size_t) i + 3]));
    const auto gated = [&] (double gate) {
        double sum = 0.0;
        int n = 0;
        for (double b : blocks)
            if (b > gate)
            {
                sum += b;
                ++n;
            }
        return n > 0 ? sum / n : 0.0;
    };
    const double loud = gated (std::pow (10.0, (-70.0 + 0.691) / 10.0));
    const double mean = gated (std::max (0.1 * loud, std::pow (10.0, (-70.0 + 0.691) / 10.0)));
    return mean > 0.0 ? -0.691 + 10.0 * std::log10 (mean) : -120.0;
}
} // namespace zygote::pitch
