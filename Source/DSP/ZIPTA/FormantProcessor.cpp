#include "DSP/ZIPTA/FormantProcessor.h"

#include "DSP/Core/MathUtils.h"

#include <algorithm>

namespace zygote::pitch
{
namespace
{
    constexpr double kNeperPerDb = 0.11512925464970228; // ln(10) / 20
} // namespace

void FormantProcessor::prepare (int maxOrder, double sampleRate)
{
    fs = sampleRate;
    for (int o = 9; o <= maxOrder && o < (int) envelopes.size(); ++o)
    {
        envelopes[(std::size_t) o].prepare (o, fs);
        estimators[(std::size_t) o].prepare (o, fs);
    }
    const int maxBins = (1 << maxOrder) / 2 + 1;
    for (auto* v : { &logMag, &power, &env, &rawEnv, &harmEnv, &target, &smoothTmp, &mapSrc, &toneLog })
        v->assign ((std::size_t) maxBins, 0.0);
    configure (std::min (maxOrder, 11), 100.0);
}

void FormantProcessor::configure (int newOrder, double framesPerSecond)
{
    order = newOrder;
    bins = (1 << order) / 2 + 1;
    framesPerSec = framesPerSecond;
    tracker.prepare (framesPerSecond);
    reset();
}

void FormantProcessor::reset() noexcept
{
    std::fill (env.begin(), env.end(), 0.0);
    std::fill (target.begin(), target.end(), 0.0);
    tracker.reset();
    hasPrevious = false;
    frameCounter = 0;
    lastFlatness = lastUnvoiced = lastKeepOriginal = clipFraction = 0.0;
    lastAlpha = 1.0;
}

double FormantProcessor::interp (const std::vector<double>& e, double bin) const noexcept
{
    const double b = std::clamp (bin, 0.0, (double) (bins - 1));
    const int i = std::min ((int) b, bins - 2);
    const double f = b - i;
    return e[(std::size_t) i] + f * (e[(std::size_t) i + 1] - e[(std::size_t) i]);
}

void FormantProcessor::process (const double* magnitude, double ratio, const FrameSource& src, const FormantSettings& s,
                                double* gain) noexcept
{
    auto& envelope = envelopes[(std::size_t) order];
    auto& estimator = estimators[(std::size_t) order];
    const int n = (1 << order);
    const double binHz = fs / n;

    // 1. Log magnitude, power, spectral flatness (200 Hz - 8 kHz).
    double logSum = 0.0, powSum = 0.0;
    int count = 0;
    const int kf0 = std::max (1, (int) (200.0 / binHz)), kf1 = std::min (bins - 1, (int) (8000.0 / binHz));
    for (int k = 0; k < bins; ++k)
    {
        const double m = magnitude[k];
        logMag[(std::size_t) k] = std::log (m + 1.0e-12);
        power[(std::size_t) k] = m * m;
        if (k >= kf0 && k <= kf1)
        {
            logSum += std::log (m * m + 1.0e-24);
            powSum += m * m;
            ++count;
        }
    }
    lastFlatness = (count > 0 && powSum > 1.0e-24) ? std::exp (logSum / count) / (powSum / count) : 0.0;

    // 2. Identity decisions for unvoiced frames.
    const double unvoiced = (1.0 - clamp01 (src.voicedConfidence)) * smoothstep (lastFlatness, 0.06, 0.25);
    const double breath = unvoiced * smoothstep (src.voicedReferenceDb - src.levelDb, 10.0, 20.0);
    const double consonant = unvoiced - breath;
    lastUnvoiced = unvoiced;
    lastKeepOriginal = clamp01 (clamp01 (s.preserveConsonants) * consonant + clamp01 (s.preserveBreath) * breath);

    // 3. Source envelope, temporally smoothed except on transients.
    //    - Voiced: true envelope with the lifter of f0.
    //    - Voice-like frames the tracker does not call voiced (fry, lip trills): the lifter of the
    //      tracker's candidate, floored at 100 Hz (irregular pulses: the fine structure is not
    //      harmonic), instead of the coarse 1 kHz envelope meant for noise, which merged F1 and F2.
    //    - Sparse harmonics (high voices, falsetto), confidently voiced: the envelope through the
    //      harmonic peaks, blended in from f0 = 200 to 300 Hz. On the synthetic /a/ the estimator
    //      floor of the preservation measurement fell from 2.6-13 dB (true envelope, f0 220-784 Hz)
    //      to 0.1-6 dB: the lifter 0.85 fs / f0 cannot follow the level changes from one harmonic to
    //      the next when the harmonics are few (docs/DEVELOPMENT_LOG.md). Only on steady pitch (spread
    //      over 300 ms below 10-25 cents): under vibrato the smeared harmonic peaks made the envelope
    //      move with the vibrato (VocalSet vibrato scales, -5 st: pitch RMS error 7.7 -> 8.8 cents).
    double f0ForLifter = src.voicedConfidence > 0.5 ? src.f0Hz : 0.0;
    if (f0ForLifter <= 0.0 && src.voiceLike && src.candidateF0Hz > 0.0)
        f0ForLifter = std::max (100.0, src.candidateF0Hz);
    const double harmonicShare = src.voicedConfidence > 0.8 && src.f0Hz > 0.0
                                     ? smoothstep (src.f0Hz, 200.0, 300.0) * (1.0 - smoothstep (src.pitchSpreadCents, 10.0, 25.0))
                                     : 0.0;
    if (harmonicShare < 1.0)
        envelope.estimate (logMag.data(), f0ForLifter, rawEnv.data(), 6);
    if (harmonicShare > 0.0)
    {
        envelope.estimateHarmonic (logMag.data(), src.f0Hz, harmEnv.data());
        for (int k = 0; k < bins; ++k)
            rawEnv[(std::size_t) k] = harmonicShare >= 1.0 ? harmEnv[(std::size_t) k]
                                                           : rawEnv[(std::size_t) k] + harmonicShare * (harmEnv[(std::size_t) k] - rawEnv[(std::size_t) k]);
    }
    // The partials of a chord beat: their envelope is averaged over 0.2 s, or its corrections would modulate
    // the steady partials.
    const double tau = std::max (0.040 * clamp01 (s.smoothness), 0.2 * clamp01 (src.tonality));
    const double a = (hasPrevious && ! src.transient) ? onePoleCoefficient (tau, framesPerSec) : 0.0;
    for (int k = 0; k < bins; ++k)
        env[(std::size_t) k] = rawEnv[(std::size_t) k] + a * (env[(std::size_t) k] - rawEnv[(std::size_t) k]);
    hasPrevious = true;

    // 4. Formants (LPC-10 on the frame's power spectrum, roots of A(z)), every second frame.
    if ((frameCounter++ & 1) == 0)
        tracker.update (estimator.estimate (power.data()), src.voicedConfidence > 0.5);
    const auto& formants = tracker.current();

    // 5. Net envelope scaling and the per-formant warp map M (output bin -> source bin).
    const double log2Alpha = (1.0 - lastKeepOriginal) * (std::log2 (std::max (s.formantRatio, 1.0e-3))
                                                          + (1.0 - clamp01 (s.preserve)) * std::log2 (std::max (ratio, 1.0e-3)));
    const double alpha = std::exp2 (log2Alpha);
    lastAlpha = alpha;
    std::array<double, 6> knotOut {}, knotSrc {};
    int knots = 0;
    knotOut[0] = 0.0;
    knotSrc[0] = 0.0;
    knots = 1;
    bool warped = false;
    for (int i = 0; i < 4; ++i)
    {
        const auto& f = formants[(std::size_t) i];
        if (f.frequencyHz <= 0.0 || f.confidence <= 0.05 || s.shiftSemitones[(std::size_t) i] == 0.0)
            continue;
        const double beta = std::exp2 (f.confidence * (1.0 - lastKeepOriginal) * s.shiftSemitones[(std::size_t) i] / 12.0);
        const double srcBin = f.frequencyHz / binHz;
        const double outBin = srcBin * alpha * beta;
        if (outBin <= knotOut[(std::size_t) knots - 1] + 2.0 || srcBin <= knotSrc[(std::size_t) knots - 1] + 2.0 || outBin >= bins - 2)
            continue; // keep the map monotonic
        knotOut[(std::size_t) knots] = outBin;
        knotSrc[(std::size_t) knots] = srcBin;
        ++knots;
        warped = true;
    }
    knotOut[(std::size_t) knots] = (double) (bins - 1);
    knotSrc[(std::size_t) knots] = (double) (bins - 1) / alpha;
    ++knots;
    if (knotOut[(std::size_t) knots - 1] <= knotOut[(std::size_t) knots - 2])
        warped = false;

    int seg = 0;
    for (int k = 0; k < bins; ++k)
    {
        double srcBin = k / alpha;
        if (warped)
        {
            while (seg + 2 < knots && k > knotOut[(std::size_t) seg + 1])
                ++seg;
            const double x0 = knotOut[(std::size_t) seg], x1 = knotOut[(std::size_t) seg + 1];
            const double y0 = knotSrc[(std::size_t) seg], y1 = knotSrc[(std::size_t) seg + 1];
            srcBin = y0 + (k - x0) * (y1 - y0) / std::max (x1 - x0, 1.0e-9);
        }
        mapSrc[(std::size_t) k] = srcBin;
        target[(std::size_t) k] = interp (env, srcBin);
    }
    std::copy (target.begin(), target.begin() + bins, toneLog.begin());
    follows = ! warped && std::abs (log2Alpha - std::log2 (std::max (ratio, 1.0e-3))) < 1.0e-9;

    // 6. Contrast (formant intensity) around a smoother version of the target.
    const double gamma = std::clamp (s.intensity, 0.0, 3.0);
    if (std::abs (gamma - 1.0) > 1.0e-6)
    {
        envelope.smooth (target.data(), std::max (4, envelope.lifterFor (f0ForLifter) / 4), smoothTmp.data());
        for (int k = 0; k < bins; ++k)
            target[(std::size_t) k] = smoothTmp[(std::size_t) k] + gamma * (target[(std::size_t) k] - smoothTmp[(std::size_t) k]);
    }

    // 7. Individual formant levels (log-frequency Gaussian bumps at the moved formants).
    for (int i = 0; i < 4; ++i)
    {
        const auto& f = formants[(std::size_t) i];
        const double gDb = s.gainDb[(std::size_t) i] * f.confidence * (1.0 - lastKeepOriginal);
        if (f.frequencyHz <= 0.0 || std::abs (gDb) < 1.0e-6)
            continue;
        const double beta = std::exp2 (f.confidence * (1.0 - lastKeepOriginal) * s.shiftSemitones[(std::size_t) i] / 12.0);
        const double centre = std::log2 (f.frequencyHz * alpha * beta);
        const double width = std::clamp (f.bandwidthHz / std::max (f.frequencyHz, 1.0), 0.08, 0.5); // octaves
        for (int k = 1; k < bins; ++k)
        {
            const double d = (std::log2 (k * binHz) - centre) / width;
            if (std::abs (d) < 4.0)
                target[(std::size_t) k] += gDb * kNeperPerDb * std::exp (-0.5 * d * d);
        }
    }

    // 8. Tilt and brightness preservation (both linear in log2 frequency around 1 kHz).
    double slope = s.tiltDbPerOctave * (1.0 - lastKeepOriginal);
    if (s.preserveBrightness > 0.0)
    {
        auto balance = [&] (const std::vector<double>& e, bool shifted) {
            double hi = 0.0, lo = 0.0;
            int nh = 0, nl = 0;
            for (int k = 1; k < bins; ++k)
            {
                const double f = k * binHz;
                const double v = shifted ? e[(std::size_t) k] : interp (e, k);
                if (f >= 2000.0 && f <= 8000.0) { hi += v; ++nh; }
                else if (f >= 200.0 && f <= 1000.0) { lo += v; ++nl; }
            }
            return (nh > 0 ? hi / nh : 0.0) - (nl > 0 ? lo / nl : 0.0);
        };
        const double delta = (balance (target, true) - balance (env, false)) / kNeperPerDb; // dB
        slope -= clamp01 (s.preserveBrightness) * delta / std::log2 (4000.0 / 450.0);
    }
    if (std::abs (slope) > 1.0e-9)
        for (int k = 0; k < bins; ++k)
            target[(std::size_t) k] += slope * kNeperPerDb * std::log2 (std::max (k * binHz, 60.0) / 1000.0);
    for (int k = 0; k < bins; ++k)
        toneLog[(std::size_t) k] = target[(std::size_t) k] - toneLog[(std::size_t) k];

    // 9. Correction of the shifted spectrum, regularised (docs/MATHEMATICS.md 4.6):
    //    - |G| <= G_max (mode-dependent, 24 dB by default), scaled by d / 8 (at most x2) when the
    //      shifted envelope lies d > 8 semitones from the target one: a feature moved by d semitones
    //      needs a correction of about the envelope's slope times d. The test vowel needs up to 36.5 dB
    //      at 12 st (3 dB per semitone): with a fixed 24 dB the corrections clipped there and the
    //      harmonic-level error was 6.3-6.5 dB against an estimator floor of 1.7-2.3 dB;
    //    - the correction is weighted by the level of the shifted envelope E(f / r): full within
    //      60 dB of the frame's envelope maximum, none 72 dB below it. Where the source envelope
    //      falls away (beyond the source bandwidth, deep nulls, the floor of the estimate) the
    //      spectrum holds leakage, region tails or noise, and boosting it would add energy the
    //      input did not have (guarded by the test "Formant preservation adds no energy outside the
    //      source band"). The 60 dB span covers the dynamics of the synthetic test vowels up to F4
    //      (3-3.5 kHz sits 59-62 dB below F1 there; -5 st needs boosts of up to 21 dB).
    const double displacement = 12.0 * std::abs (std::log2 (std::max (ratio, 1.0e-3)) - log2Alpha); // semitones
    const double gMax = std::max (0.0, s.maxCorrectionDb) * std::clamp (displacement / 8.0, 1.0, 2.0) * kNeperPerDb;
    const double gBoost = gMax;
    double envMax = -1.0e9;
    for (int k = 0; k < bins; ++k)
        envMax = std::max (envMax, env[(std::size_t) k]);
    const double fullLevel = envMax - 60.0 * kNeperPerDb, noneLevel = envMax - 72.0 * kNeperPerDb;
    int clipped = 0;
    for (int k = 0; k < bins; ++k)
    {
        const double shifted = interp (env, k / std::max (ratio, 1.0e-3));
        double g = target[(std::size_t) k] - shifted;
        if (g > gBoost || g < -gMax)
        {
            ++clipped;
            g = std::clamp (g, -gMax, gBoost);
        }
        if (g != 0.0)
        {
            g *= smoothstep (shifted, noneLevel, fullLevel);
            gain[k] *= std::exp (g);
        }
    }
    clipFraction = (double) clipped / bins;
}

} // namespace zygote::pitch
