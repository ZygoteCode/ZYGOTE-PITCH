#include "DSP/Voice/VoiceModel.h"

#include "DSP/Core/MathUtils.h"

#include <algorithm>
#include <memory>

namespace zygote::pitch
{
namespace
{
#include "DSP/Voice/VoiceModelData.inc"

    constexpr int K = VoicePrint::kShapes, Q = VoicePrint::kFactors, G = VoicePrint::kNodes, D = Q + 1; // unknowns: gain, z
    constexpr double kLowHz = 80.0, kHighHz = 9000.0;    // of the grid
    constexpr double kTopHz = 8500.0, kBelow = 60.0;     // harmonics above, or this many dB below the strongest, are not looked at
    constexpr double kGainPrecision = 1.0e-4;            // the gain is unknown: 100 dB
    constexpr double kDbPerNeper = 8.685889638065035;
    constexpr double kVowelSeconds = 0.20;               // how long a vowel is taken to last when the next frame is read
    constexpr double kCurveSeconds = 0.06;              // average of the curve
    constexpr double kFitsUpTo = 3.0, kFitsNot = 6.0;    // misfit (1 = as expected): up to there trusted fully, from there not at all
    // The print (voice_model.py: COMMON, OWN, FRAMES_PER_FACT, ROUNDS).
    constexpr double kCommonSpread = 6.0, kCommonReach = 4.0, kOwnSpread = 5.0, kOwnReach = 3.0, kFactSeconds = 0.08;
    constexpr int kRounds = 6;

    double melOf (double hz) noexcept { return 2595.0 * std::log10 (1.0 + hz / 700.0); }

    struct Tables
    {
        std::array<float, K * G> mean {};
        std::array<float, K * G * Q> loading {};
        std::array<float, K * G> precision {}, logSpread {}; // 1 / psi, ln psi
        std::array<double, K> logShare {};
        double first = melOf (kLowHz), step = (melOf (kHighHz) - melOf (kLowHz)) / (G - 1);

        Tables()
        {
            for (std::size_t i = 0; i < mean.size(); ++i)
            {
                mean[i] = 0.01f * (float) kMeanData[i];
                logSpread[i] = 0.001f * (float) kSpreadData[i];
                precision[i] = std::exp (-logSpread[i]);
            }
            for (std::size_t i = 0; i < loading.size(); ++i)
                loading[i] = 0.002f * (float) kLoadingData[i];
            double sum = 0.0;
            for (int k = 0; k < K; ++k)
                sum += std::exp (0.001 * kShareData[k]);
            for (int k = 0; k < K; ++k)
                logShare[(std::size_t) k] = 0.001 * kShareData[k] - std::log (sum);
        }
        [[nodiscard]] double nodeOf (double hz) const noexcept { return (melOf (hz) - first) / step; }
    };
    const Tables& tables()
    {
        static const Tables t; // made by the first reader or learner, never on the audio thread
        return t;
    }

    /** Posterior of (gain, z) from its normal equations: precision m (lower triangle), right side b, squares s of the
        distances. Returns the log likelihood up to constants shared by the shapes; explained = b' m^-1 b. */
    struct Normal
    {
        double m[D][D] {}, b[D] {}, square = 0.0, logSpread = 0.0, explained = 0.0;

        void add (const float* loading, double precision, double distance, double logPsi, double weight = 1.0) noexcept
        {
            const double p = weight * precision, pd = p * distance;
            square += pd * distance;
            logSpread += weight * logPsi;
            m[0][0] += p;
            b[0] += pd;
            for (int i = 0; i < Q; ++i)
            {
                const double a = p * loading[i];
                m[i + 1][0] += a;
                b[i + 1] += pd * loading[i];
                for (int j = 0; j <= i; ++j)
                    m[i + 1][j + 1] += a * loading[j];
            }
        }
        double solve (double* z) noexcept
        {
            m[0][0] += kGainPrecision;
            for (int i = 1; i < D; ++i)
                m[i][i] += 1.0;
            double logDet = 0.0;
            for (int j = 0; j < D; ++j) // Cholesky
            {
                for (int i = j; i < D; ++i)
                {
                    double s = m[i][j];
                    for (int k = 0; k < j; ++k)
                        s -= m[i][k] * m[j][k];
                    m[i][j] = i == j ? std::sqrt (std::max (s, 1.0e-12)) : s / m[j][j];
                }
                logDet += 2.0 * std::log (m[j][j]);
            }
            for (int i = 0; i < D; ++i)
            {
                double s = b[i];
                for (int k = 0; k < i; ++k)
                    s -= m[i][k] * z[k];
                z[i] = s / m[i][i];
            }
            explained = 0.0;
            for (int i = 0; i < D; ++i)
                explained += z[i] * z[i];
            for (int i = D - 1; i >= 0; --i)
            {
                double s = z[i];
                for (int k = i + 1; k < D; ++k)
                    s -= m[k][i] * z[k];
                z[i] = s / m[i][i];
            }
            return -0.5 * (square - explained + logDet + logSpread);
        }
    };

    /** x of (I + S C S) x = r with S = diag (sqrt (n)): Cholesky, the matrix is symmetric and at least 1 in every direction. */
    void solveSmooth (const std::vector<double>& c, const double* n, const double* r, double* out, std::vector<double>& work)
    {
        // C (I + N C)^-1 r = C S (I + S C S)^-1 S^-1 r; where nothing was heard n and r are 0.
        std::array<double, G> s {}, x {};
        for (int i = 0; i < G; ++i)
            s[(std::size_t) i] = std::sqrt (n[i]);
        for (int i = 0; i < G; ++i)
            for (int j = 0; j <= i; ++j)
                work[(std::size_t) (i * G + j)] = (i == j ? 1.0 : 0.0) + s[(std::size_t) i] * c[(std::size_t) (i * G + j)] * s[(std::size_t) j];
        for (int j = 0; j < G; ++j)
            for (int i = j; i < G; ++i)
            {
                double v = work[(std::size_t) (i * G + j)];
                for (int k = 0; k < j; ++k)
                    v -= work[(std::size_t) (i * G + k)] * work[(std::size_t) (j * G + k)];
                work[(std::size_t) (i * G + j)] = i == j ? std::sqrt (v) : v / work[(std::size_t) (j * G + j)];
            }
        for (int i = 0; i < G; ++i)
        {
            double v = s[(std::size_t) i] > 0.0 ? r[i] / s[(std::size_t) i] : 0.0;
            for (int k = 0; k < i; ++k)
                v -= work[(std::size_t) (i * G + k)] * x[(std::size_t) k];
            x[(std::size_t) i] = v / work[(std::size_t) (i * G + i)];
        }
        for (int i = G - 1; i >= 0; --i)
        {
            double v = x[(std::size_t) i];
            for (int k = i + 1; k < G; ++k)
                v -= work[(std::size_t) (k * G + i)] * x[(std::size_t) k];
            x[(std::size_t) i] = v / work[(std::size_t) (i * G + i)];
        }
        for (int i = 0; i < G; ++i)
        {
            double v = 0.0;
            for (int k = 0; k < G; ++k)
                v += c[(std::size_t) (i * G + k)] * s[(std::size_t) k] * x[(std::size_t) k];
            out[i] = v;
        }
    }
} // namespace

double voiceNodeHz (int node) noexcept
{
    const auto& t = tables();
    return 700.0 * (std::pow (10.0, (t.first + node * t.step) / 2595.0) - 1.0);
}

//==================================================================================================
VoiceReader::VoiceReader()
{
    setPrint ({});
    reset();
}

void VoiceReader::setPrint (const VoicePrint& print) noexcept
{
    const auto& t = tables();
    for (std::size_t i = 0; i < mean.size(); ++i)
        mean[i] = t.mean[i] + (print.learned ? print.shift[i] : 0.0f);
}

void VoiceReader::reset() noexcept
{
    fresh = true;
    trusted = lastMisfit = 0.0;
    curve.fill (0.0);
}

void VoiceReader::read (const double* level, int count, double f0Hz, double seconds) noexcept
{
    const auto& t = tables();
    std::array<int, kMaxHarmonics> node {};
    std::array<float, kMaxHarmonics> part {};
    std::array<double, kMaxHarmonics> y {};
    double top = -1.0e300;
    count = std::min ({ count, kMaxHarmonics, (int) (kTopHz / std::max (f0Hz, 1.0)) });
    for (int h = 0; h < count; ++h)
        top = std::max (top, kDbPerNeper * level[h]);
    int used = 0;
    for (int h = 0; h < count; ++h)
    {
        const double db = kDbPerNeper * level[h], hz = (h + 1) * f0Hz;
        if (hz < kLowHz || db < top - kBelow)
            continue;
        const double g = std::clamp (t.nodeOf (hz), 0.0, G - 1.001);
        node[(std::size_t) used] = (int) g;
        part[(std::size_t) used] = (float) (g - (int) g);
        y[(std::size_t) used++] = db;
    }
    if (used < 3)
        return; // nothing to tell one shape from another: the curve of the last frame stays

    // Likelihood of every shape and what it expects; the vowel of the last frame probably goes on.
    std::array<std::array<double, D>, K> z {};
    std::array<double, K> likely {}, excess {};
    const double stays = fresh ? 0.0 : std::exp (-seconds / kVowelSeconds);
    double best = -1.0e300;
    for (int k = 0; k < K; ++k)
    {
        const float* mu = mean.data() + k * G;
        const float* load = t.loading.data() + k * G * Q;
        const float* precise = t.precision.data() + k * G;
        const float* spread = t.logSpread.data() + k * G;
        Normal n;
        for (int h = 0; h < used; ++h)
        {
            const int i = node[(std::size_t) h];
            const float a = part[(std::size_t) h];
            float l[Q];
            for (int q = 0; q < Q; ++q)
                l[q] = load[i * Q + q] + a * (load[(i + 1) * Q + q] - load[i * Q + q]);
            n.add (l, precise[i] + a * (precise[i + 1] - precise[i]), y[(std::size_t) h] - (mu[i] + a * (mu[i + 1] - mu[i])),
                   spread[i] + a * (spread[i + 1] - spread[i]));
        }
        const double prior = stays * share[(std::size_t) k] + (1.0 - stays) * std::exp (t.logShare[(std::size_t) k]);
        likely[(std::size_t) k] = n.solve (z[(std::size_t) k].data()) + std::log (prior + 1.0e-30);
        excess[(std::size_t) k] = std::max (0.0, n.square - n.explained) / used;
        best = std::max (best, likely[(std::size_t) k]);
    }
    double sum = 0.0;
    for (int k = 0; k < K; ++k)
        sum += share[(std::size_t) k] = std::exp (likely[(std::size_t) k] - best);
    lastMisfit = 0.0;
    std::array<double, G> now {};
    for (int k = 0; k < K; ++k)
    {
        const double p = share[(std::size_t) k] /= sum;
        lastMisfit += p * excess[(std::size_t) k];
        if (p < 1.0e-3)
            continue;
        const float* mu = mean.data() + k * G;
        const float* load = t.loading.data() + k * G * Q;
        for (int g = 0; g < G; ++g)
        {
            double v = mu[g];
            for (int q = 0; q < Q; ++q)
                v += load[g * Q + q] * z[(std::size_t) k][(std::size_t) q + 1];
            now[(std::size_t) g] += p * v;
        }
    }
    const double follow = fresh ? 1.0 : 1.0 - std::exp (-seconds / kCurveSeconds);
    for (int g = 0; g < G; ++g)
        curve[(std::size_t) g] += follow * (now[(std::size_t) g] - curve[(std::size_t) g]);
    trusted += (fresh ? 1.0 : follow) * (1.0 - smoothstep (lastMisfit, kFitsUpTo, kFitsNot) - trusted);
    fresh = false;
}

double VoiceReader::at (double hz) const noexcept
{
    const double g = std::clamp (tables().nodeOf (std::max (hz, 1.0)), 0.0, G - 1.001);
    const int i = (int) g;
    return (curve[(std::size_t) i] + (g - i) * (curve[(std::size_t) i + 1] - curve[(std::size_t) i])) / kDbPerNeper;
}

//==================================================================================================
void VoiceLearner::add (const double* level, int count, double f0Hz, double seconds)
{
    const auto& t = tables();
    count = std::min (count, (int) (kTopHz / std::max (f0Hz, 1.0)));
    double top = -1.0e300;
    for (int h = 0; h < count; ++h)
        top = std::max (top, kDbPerNeper * level[h]);
    if (count < 3 || top < -140.0)
        return;
    const std::size_t row = weight.size();
    weight.resize (row + G, 0.0);
    level_.resize (row + G, 0.0);
    for (int h = 0; h < count; ++h)
    {
        const double db = kDbPerNeper * level[h], hz = (h + 1) * f0Hz;
        if (hz <= kLowHz || db <= top - kBelow)
            continue;
        const auto g = row + (std::size_t) std::clamp ((int) std::lround (t.nodeOf (hz)), 0, G - 1);
        level_[g] = (level_[g] * weight[g] + db) / (weight[g] + 1.0);
        weight[g] += 1.0;
    }
    pitches.push_back (f0Hz);
    spacing.push_back (std::clamp (seconds, 0.0, kFactSeconds));
    heard += seconds;
}

VoicePrint VoiceLearner::learn() const
{
    VoicePrint print;
    if (heard < kLeastSeconds || frames() < 30)
        return print;
    const auto& t = tables();
    std::vector<double> common ((std::size_t) (G * G)), own ((std::size_t) (G * G)), work ((std::size_t) (G * G));
    for (int i = 0; i < G; ++i)
        for (int j = 0; j < G; ++j)
        {
            const double d = i - j;
            common[(std::size_t) (i * G + j)] = kCommonSpread * kCommonSpread * std::exp (-0.5 * d * d / (kCommonReach * kCommonReach));
            own[(std::size_t) (i * G + j)] = kOwnSpread * kOwnSpread * std::exp (-0.5 * d * d / (kOwnReach * kOwnReach));
        }
    std::vector<double> shared ((std::size_t) G, 0.0), each ((std::size_t) (K * G), 0.0), n ((std::size_t) (K * G)), r ((std::size_t) (K * G));
    std::vector<double> shift ((std::size_t) (K * G), 0.0), z ((std::size_t) (K * D)), likely ((std::size_t) K), total ((std::size_t) G), right ((std::size_t) G);
    for (int round = 0; round < kRounds; ++round)
    {
        // What the frames say about every shape: precisions n and precision-weighted distances r from the general mean.
        std::fill (n.begin(), n.end(), 0.0);
        std::fill (r.begin(), r.end(), 0.0);
        for (int f = 0; f < frames(); ++f)
        {
            const double* w = weight.data() + (std::size_t) f * G;
            const double* y = level_.data() + (std::size_t) f * G;
            double best = -1.0e300, sum = 0.0;
            for (int k = 0; k < K; ++k)
            {
                Normal e;
                for (int g = 0; g < G; ++g)
                    if (w[g] > 0.0)
                        e.add (t.loading.data() + (k * G + g) * Q, t.precision[(std::size_t) (k * G + g)],
                               y[g] - t.mean[(std::size_t) (k * G + g)] - shift[(std::size_t) (k * G + g)], t.logSpread[(std::size_t) (k * G + g)], w[g]);
                likely[(std::size_t) k] = e.solve (z.data() + k * D) + t.logShare[(std::size_t) k];
                best = std::max (best, likely[(std::size_t) k]);
            }
            for (int k = 0; k < K; ++k)
                sum += likely[(std::size_t) k] = std::exp (likely[(std::size_t) k] - best);
            const double counts = spacing[(std::size_t) f] / kFactSeconds; // neighbouring frames say the same thing
            for (int k = 0; k < K; ++k)
            {
                const double p = likely[(std::size_t) k] / sum * counts;
                if (p < 1.0e-6)
                    continue;
                const double* q = z.data() + k * D;
                for (int g = 0; g < G; ++g)
                    if (w[g] > 0.0)
                    {
                        const std::size_t at = (std::size_t) (k * G + g);
                        double fit = q[0] + t.mean[at];
                        for (int i = 0; i < Q; ++i)
                            fit += t.loading[at * Q + (std::size_t) i] * q[i + 1];
                        const double a = p * w[g] * t.precision[at];
                        n[at] += a;
                        r[at] += a * (y[g] - fit);
                    }
            }
        }
        // A shift that all shapes share and one of each, both smooth along frequency.
        for (int pass = 0; pass < 3; ++pass)
        {
            for (int g = 0; g < G; ++g)
            {
                total[(std::size_t) g] = right[(std::size_t) g] = 0.0;
                for (int k = 0; k < K; ++k)
                {
                    const std::size_t at = (std::size_t) (k * G + g);
                    total[(std::size_t) g] += n[at];
                    right[(std::size_t) g] += r[at] - n[at] * each[at];
                }
            }
            solveSmooth (common, total.data(), right.data(), shared.data(), work);
            for (int k = 0; k < K; ++k)
            {
                for (int g = 0; g < G; ++g)
                    right[(std::size_t) g] = r[(std::size_t) (k * G + g)] - n[(std::size_t) (k * G + g)] * shared[(std::size_t) g];
                solveSmooth (own, n.data() + k * G, right.data(), each.data() + k * G, work);
            }
        }
        for (int k = 0; k < K; ++k)
            for (int g = 0; g < G; ++g)
                shift[(std::size_t) (k * G + g)] = shared[(std::size_t) g] + each[(std::size_t) (k * G + g)];
    }
    // Below the lowest note sung nothing was heard: the shift stays there what it is at that note. The prior alone would take it
    // back to the general voice, and the fundamental of a voice taken down would come out wrong by the difference.
    std::array<int, G> times {};
    for (std::size_t i = 0; i < weight.size(); ++i)
        times[i % G] += weight[i] > 0.0 ? 1 : 0;
    int lowest = 0;
    for (int seen = times[0]; seen * 50 < frames() && lowest + 1 < G; seen += times[(std::size_t) lowest])
        ++lowest;
    for (int k = 0; k < K; ++k)
        for (int g = 0; g < lowest; ++g)
            shift[(std::size_t) (k * G + g)] = shift[(std::size_t) (k * G + lowest)];
    for (std::size_t i = 0; i < shift.size(); ++i)
        print.shift[i] = (float) shift[i];
    auto sorted = pitches;
    std::sort (sorted.begin(), sorted.end());
    print.lowHz = (float) sorted[sorted.size() / 50];
    print.highHz = (float) sorted[sorted.size() - 1 - sorted.size() / 50];
    print.seconds = (float) heard;
    print.learned = true;
    return print;
}

} // namespace zygote::pitch
