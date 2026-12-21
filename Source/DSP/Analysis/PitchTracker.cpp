#include "DSP/Analysis/PitchTracker.h"

#include "DSP/Core/MathUtils.h"

#include <algorithm>

namespace zygote::pitch
{
namespace
{
    constexpr double kFallbackMass = 0.01;   // pYIN's p_a: share of a threshold's weight given to the global minimum
    constexpr double kVoicingStay = 0.99;    // pYIN: voiced/unvoiced stay probability per hop
    constexpr double kJumpShare = 0.005;     // uniform pitch-jump term (arpeggio leaps; pYIN has none)
    constexpr int kMaxStep = 12;             // 12 bins of 20 cents = 2.4 semitones per hop (pYIN: 2.5)
    constexpr double kBinsPerOctave = 60.0;  // 20-cent bins

    // Octave decision (log-odds that the upper of two octave-related candidates is right). The proportions come from
    // a logistic regression on frames of ten PTDB-TUG speakers with a laryngograph reference, the scale and the final
    // values from the error rates on them and on VocalSet singing (docs/DEVELOPMENT_LOG.md, release 0.3.0).
    constexpr double kOctaveDip = 6.0, kOctaveHarmonics = 4.4, kOctaveRegister = 5.0;
    constexpr double kDipFloor = 0.02;       // d' values below this are equally good
    constexpr double kUnknownRegister = 0.3; // neutral value while the voice has no register yet
    constexpr double kRegisterSeconds = 2.5;
    constexpr int kRegisterStart = 10;       // confident hops before the register counts
} // namespace

void PitchTracker::prepare (double sampleRate, double minF0Hz, double maxF0Hz)
{
    fs = sampleRate;
    minF0 = std::max (minF0Hz, 20.0);
    maxLag = (int) std::ceil (fs / minF0);
    minLag = std::max (2, (int) std::floor (fs / std::max (maxF0Hz, minF0Hz * 2.0)));
    window = maxLag;
    const int order = (int) std::log2 ((double) nextPowerOfTwo (2 * window + 1));
    fft.prepare (order);
    const int n = fft.size();
    bufA.assign ((std::size_t) n, 0.0);
    bufB.assign ((std::size_t) n, 0.0);
    corr.assign ((std::size_t) n, 0.0);
    energyPrefix.assign ((std::size_t) (2 * window + 1), 0.0);
    cmnd.assign ((std::size_t) (maxLag + 2), 1.0);
    specA.assign ((std::size_t) fft.numBins(), {});
    specB.assign ((std::size_t) fft.numBins(), {});

    // Beta(2, 34/3) prior over the thresholds 0.01 .. 1.00 (mean 0.15, YIN's threshold in classic mode).
    double sum = 0.0;
    for (int i = 0; i < 100; ++i)
    {
        const double s = 0.01 * (i + 1);
        const double w = s * std::pow (std::max (0.0, 1.0 - s), 34.0 / 3.0 - 1.0);
        thresholdWeight[(std::size_t) i] = w;
        sum += w;
    }
    for (double& w : thresholdWeight)
        w /= sum;

    spectrumFft.prepare (order + 1);
    spectrumFrame.assign ((std::size_t) spectrumFft.size(), 0.0);
    spectrum.assign ((std::size_t) spectrumFft.numBins(), {});
    hann.assign ((std::size_t) (2 * window), 0.0);
    for (int i = 0; i < 2 * window; ++i)
        hann[(std::size_t) i] = 0.5 - 0.5 * std::cos (kTwoPi * (i + 0.5) / (2 * window));
    compressed.assign ((std::size_t) std::ceil (2100.0 * spectrumFft.size() / fs) + 2, 0.0);

    minima.assign ((std::size_t) maxLag + 2, 0);
    bins = (int) std::ceil (kBinsPerOctave * std::log2 ((fs / minLag) / minF0)) + 2;
    for (auto* v : { &alphaV, &alphaU, &emitV, &scratchV, &scratchU })
        v->assign ((std::size_t) bins, 0.0);
    reset();
}

void PitchTracker::reset() noexcept
{
    history.fill (0.0);
    historyCount = 0;
    smoothed = {};
    started = false;
    registerLog2 = 0.0;
    registerCount = 0;
}

double PitchTracker::oddToEven (double hz) const noexcept
{
    // log2 of the mean compressed magnitude at the odd harmonics of hz over that at the even ones, up to 2 kHz.
    const double step = hz * spectrumFft.size() / fs;
    double odd = 0.0, even = 0.0;
    int k = 1;
    for (; k * hz < 2000.0; ++k)
    {
        const double x = k * step;
        const std::size_t i = (std::size_t) x;
        const double v = compressed[i] + (x - (double) i) * (compressed[i + 1] - compressed[i]);
        ((k & 1) != 0 ? odd : even) += v;
    }
    const int last = k - 1, nOdd = (last + 1) / 2, nEven = last / 2;
    if (nEven == 0)
        return 0.0;
    return std::log2 ((odd / nOdd + 1.0e-9) / (even / nEven + 1.0e-9));
}

int PitchTracker::multipleOf (int index, int count) const noexcept
{
    // A dip at an integer multiple k * tau (k = 2..4) at least twice as deep and 0.04 lower means tau is a fraction
    // of the period, picked because one harmonic dominates (VocalSet belt voice: d' 0.07-0.16 at T/3 and 2T/3,
    // 0.005-0.02 at T). For a true period d'(2T) is about d'(T), so a correct estimate does not move down.
    const auto& c = cand[(std::size_t) index];
    for (int k = 2; k <= 4; ++k)
    {
        const double centre = k * c.tau, span = std::max (2.0, 0.1 * centre);
        for (int j = index + 1; j < count; ++j)
        {
            const auto& m = cand[(std::size_t) j];
            if (m.tau < centre - span)
                continue;
            if (m.tau > centre + span)
                break;
            if (m.value <= 0.5 * c.value && c.value - m.value >= 0.04)
                return j;
        }
    }
    return index;
}

PitchTracker::Estimate PitchTracker::analyse (const double* frame) noexcept
{
    const int w = window;
    const int len = 2 * w;

    // Energy and silence gate.
    energyPrefix[0] = 0.0;
    for (int i = 0; i < len; ++i)
        energyPrefix[(std::size_t) i + 1] = energyPrefix[(std::size_t) i] + frame[i] * frame[i];
    Estimate e;
    e.rmsDb = powerToDb (energyPrefix[(std::size_t) len] / len);
    const bool silent = e.rmsDb < -80.0;
    if (silent)
    {
        historyCount = 0;
        smoothed = mode == Mode::Probabilistic ? probabilistic (e, true) : e;
        return smoothed;
    }

    // r(tau) by FFT cross-correlation of the first W samples with the whole frame.
    std::fill (bufA.begin(), bufA.end(), 0.0);
    std::fill (bufB.begin(), bufB.end(), 0.0);
    std::copy (frame, frame + w, bufA.begin());
    std::copy (frame, frame + len, bufB.begin());
    fft.forward (bufA.data(), specA.data());
    fft.forward (bufB.data(), specB.data());
    for (int k = 0; k < fft.numBins(); ++k)
        specA[(std::size_t) k] = std::conj (specA[(std::size_t) k]) * specB[(std::size_t) k];
    fft.inverse (specA.data(), corr.data());

    // Difference function and cumulative mean normalisation.
    const double e0 = energyPrefix[(std::size_t) w] - energyPrefix[0];
    cmnd[0] = 1.0;
    double running = 0.0;
    for (int tau = 1; tau <= maxLag; ++tau)
    {
        const double etau = energyPrefix[(std::size_t) (tau + w)] - energyPrefix[(std::size_t) tau];
        const double d = std::max (0.0, e0 + etau - 2.0 * corr[(std::size_t) tau]);
        running += d;
        cmnd[(std::size_t) tau] = running > 0.0 ? d * tau / running : 1.0;
    }
    if (mode == Mode::Probabilistic)
    {
        for (int i = 0; i < len; ++i)
            spectrumFrame[(std::size_t) i] = frame[i] * hann[(std::size_t) i];
        spectrumFft.forward (spectrumFrame.data(), spectrum.data());
        for (std::size_t i = 0; i < compressed.size(); ++i)
            compressed[i] = std::sqrt (std::sqrt (std::norm (spectrum[i])));
    }
    smoothed = mode == Mode::Probabilistic ? probabilistic (e, false) : classic (e);
    return smoothed;
}

PitchTracker::Estimate PitchTracker::classic (Estimate e) noexcept
{
    // Absolute threshold: first dip below the threshold, followed to its local minimum.
    int best = -1;
    for (int tau = minLag; tau < maxLag; ++tau)
    {
        if (cmnd[(std::size_t) tau] < kThreshold)
        {
            while (tau + 1 < maxLag && cmnd[(std::size_t) tau + 1] < cmnd[(std::size_t) tau])
                ++tau;
            best = tau;
            break;
        }
    }
    if (best < 0)
    {
        best = minLag;
        for (int tau = minLag + 1; tau < maxLag; ++tau)
            if (cmnd[(std::size_t) tau] < cmnd[(std::size_t) best])
                best = tau;
    }
    else
    {
        // Multiple check (see multipleOf()).
        const double here = cmnd[(std::size_t) best];
        for (int k = 2; k <= 4; ++k)
        {
            const int centre = k * best, span = std::max (2, centre / 10);
            if (centre + span + 1 >= maxLag)
                break;
            int m = centre - span;
            for (int tau = centre - span + 1; tau <= centre + span; ++tau)
                if (cmnd[(std::size_t) tau] < cmnd[(std::size_t) m])
                    m = tau;
            if (m > centre - span && m < centre + span && cmnd[(std::size_t) m] <= 0.5 * here
                && here - cmnd[(std::size_t) m] >= 0.04)
            {
                e.periodDoubled = k == 2;
                best = m;
                break;
            }
        }
    }

    // Parabolic interpolation of the minimum.
    double tauRefined = best;
    if (best > 1 && best < maxLag)
    {
        const double a = cmnd[(std::size_t) best - 1], b = cmnd[(std::size_t) best], c = cmnd[(std::size_t) best + 1];
        const double den = a - 2.0 * b + c;
        if (std::abs (den) > 1.0e-12)
            tauRefined = best + std::clamp (0.5 * (a - c) / den, -0.5, 0.5);
    }

    e.aperiodicity = cmnd[(std::size_t) best];
    e.confidence = clamp01 (1.0 - e.aperiodicity);
    e.voiced = e.aperiodicity < 0.3;
    e.voicedProbability = e.voiced ? e.confidence : 0.0;
    e.candidateF0Hz = fs / tauRefined;
    e.f0Hz = e.voiced ? e.candidateF0Hz : 0.0;

    // 3-frame median of log2 f0 over voiced frames (isolated octave errors are removed).
    if (e.voiced)
    {
        history[(std::size_t) (historyCount % 3)] = std::log2 (e.f0Hz);
        ++historyCount;
        if (historyCount >= 3)
        {
            auto h = history;
            std::sort (h.begin(), h.end());
            const double med = std::exp2 (h[1]);
            if (std::abs (std::log2 (e.f0Hz / med)) > 0.5) // more than 6 semitones from the median
                e.f0Hz = med;
        }
    }
    else
    {
        historyCount = 0;
    }
    return e;
}

PitchTracker::Estimate PitchTracker::probabilistic (Estimate e, bool silent) noexcept
{
    // 1. Candidates: the first 8 local minima of d' by lag, plus the 8 deepest of the others, in lag order.
    int count = 0;
    if (! silent)
    {
        int found = 0;
        for (int tau = std::max (minLag, 1); tau < maxLag; ++tau)
        {
            const double v = cmnd[(std::size_t) tau];
            if (v < cmnd[(std::size_t) tau - 1] && v <= cmnd[(std::size_t) tau + 1] && v < 1.0)
                minima[(std::size_t) found++] = tau;
        }
        constexpr int kFirst = kMaxCandidates / 2;
        for (int i = 0; i < found && count < kFirst; ++i)
            cand[(std::size_t) count++] = Candidate { (double) minima[(std::size_t) i], cmnd[(std::size_t) minima[(std::size_t) i]], minima[(std::size_t) i], 0, 0.0 };
        for (int i = kFirst; i < found; ++i)
        {
            const int tau = minima[(std::size_t) i];
            const double v = cmnd[(std::size_t) tau];
            if (count < kMaxCandidates)
            {
                cand[(std::size_t) count++] = Candidate { (double) tau, v, tau, 0, 0.0 };
                continue;
            }
            int worst = kFirst;
            for (int j = kFirst + 1; j < count; ++j)
                if (cand[(std::size_t) j].value > cand[(std::size_t) worst].value)
                    worst = j;
            if (v < cand[(std::size_t) worst].value)
                cand[(std::size_t) worst] = Candidate { (double) tau, v, tau, 0, 0.0 };
        }
        std::sort (cand.begin(), cand.begin() + count, [] (const Candidate& a, const Candidate& b) { return a.lag < b.lag; });
        for (int j = 0; j < count; ++j)
        {
            auto& c = cand[(std::size_t) j];
            const int t = c.lag;
            const double a = cmnd[(std::size_t) t - 1], b = cmnd[(std::size_t) t], d = cmnd[(std::size_t) t + 1];
            const double den = a - 2.0 * b + d;
            if (den > 1.0e-12)
            {
                const double off = std::clamp (0.5 * (a - d) / den, -0.5, 0.5);
                c.tau = t + off;
                c.value = std::max (0.0, b - 0.25 * (a - d) * off);
            }
        }
        for (int j = 0; j < count; ++j)
            cand[(std::size_t) j].target = multipleOf (j, count);
    }

    // 2. Candidate probabilities from the threshold prior.
    double unvoicedMass = 0.0;
    int globalMin = 0;
    for (int j = 1; j < count; ++j)
        if (cand[(std::size_t) j].value < cand[(std::size_t) globalMin].value)
            globalMin = j;
    for (int i = 0; i < 100; ++i)
    {
        const double s = 0.01 * (i + 1), wgt = thresholdWeight[(std::size_t) i];
        int chosen = -1;
        for (int j = 0; j < count; ++j)
            if (cand[(std::size_t) j].value < s)
            {
                chosen = j;
                break;
            }
        if (chosen >= 0)
            cand[(std::size_t) cand[(std::size_t) chosen].target].mass += wgt;
        else if (count > 0)
        {
            cand[(std::size_t) cand[(std::size_t) globalMin].target].mass += kFallbackMass * wgt;
            unvoicedMass += (1.0 - kFallbackMass) * wgt;
        }
        else
            unvoicedMass += wgt;
    }

    // 2b. Octave decision. A candidate and the one at twice its lag are often both deep (a voice with slightly
    //     alternating periods, or one whose even harmonics dominate): their joint mass is shared by three pieces of
    //     evidence: the ratio of the two dips, the odd against the even harmonics of the lower one (between the
    //     harmonics of the upper one there is nothing, if that is right), and the distance of both from the
    //     running register of the voice.
    for (int j = count - 1; j > 0; --j)
    {
        auto& lower = cand[(std::size_t) j]; // longer lag, lower pitch
        int i = -1;
        for (int q = 0; q < j; ++q)
            if (std::abs (2.0 * cand[(std::size_t) q].tau - lower.tau) < 0.04 * lower.tau
                && (i < 0 || cand[(std::size_t) q].value < cand[(std::size_t) i].value))
                i = q;
        if (i < 0)
            continue;
        auto& upper = cand[(std::size_t) i];
        const double both = upper.mass + lower.mass;
        if (both <= 1.0e-6)
            continue;
        const double low = std::log2 (fs / lower.tau);
        const double away = registerCount > kRegisterStart ? std::abs (low - registerLog2) - std::abs (low + 1.0 - registerLog2) : kUnknownRegister;
        const double z = kOctaveDip * std::log ((lower.value + kDipFloor) / (upper.value + kDipFloor))
                         - kOctaveHarmonics * oddToEven (fs / lower.tau) + kOctaveRegister * away;
        upper.mass = both / (1.0 + std::exp (-z));
        lower.mass = both - upper.mass;
    }

    // 3. Emissions on the 20-cent grid (candidate mass split between the two nearest bins).
    std::fill (emitV.begin(), emitV.end(), 1.0e-12);
    for (int j = 0; j < count; ++j)
    {
        const auto& c = cand[(std::size_t) j];
        if (c.mass <= 0.0)
            continue;
        const double u = kBinsPerOctave * std::log2 ((fs / c.tau) / minF0);
        const int b0 = (int) std::floor (u);
        const double frac = u - b0;
        if (b0 >= 0 && b0 + 1 < bins)
        {
            emitV[(std::size_t) b0] += c.mass * (1.0 - frac);
            emitV[(std::size_t) b0 + 1] += c.mass * frac;
        }
    }
    const double emitU = std::max (unvoicedMass, 1.0e-9) / bins;

    // 4. Forward step of the hidden Markov model.
    if (! started)
    {
        std::fill (alphaV.begin(), alphaV.end(), 0.5 / bins);
        std::fill (alphaU.begin(), alphaU.end(), 0.5 / bins);
        started = true;
    }
    auto move = [&] (const std::vector<double>& a, std::vector<double>& out) {
        double total = 0.0;
        for (int b = 0; b < bins; ++b)
            total += a[(std::size_t) b];
        const double norm = 1.0 / ((kMaxStep + 1.0) * (kMaxStep + 1.0));
        for (int b = 0; b < bins; ++b)
        {
            double acc = 0.0;
            const int lo = std::max (0, b - kMaxStep), hi = std::min (bins - 1, b + kMaxStep);
            for (int k = lo; k <= hi; ++k)
                acc += a[(std::size_t) k] * (kMaxStep + 1 - std::abs (k - b));
            out[(std::size_t) b] = (1.0 - kJumpShare) * acc * norm + kJumpShare * total / bins;
        }
    };
    move (alphaV, scratchV);
    move (alphaU, scratchU);
    double total = 0.0;
    for (int b = 0; b < bins; ++b)
    {
        const double pv = kVoicingStay * scratchV[(std::size_t) b] + (1.0 - kVoicingStay) * scratchU[(std::size_t) b];
        const double pu = kVoicingStay * scratchU[(std::size_t) b] + (1.0 - kVoicingStay) * scratchV[(std::size_t) b];
        alphaV[(std::size_t) b] = emitV[(std::size_t) b] * pv;
        alphaU[(std::size_t) b] = emitU * pu;
        total += alphaV[(std::size_t) b] + alphaU[(std::size_t) b];
    }
    double pVoiced = 0.0;
    int best = 0;
    const double inv = total > 0.0 ? 1.0 / total : 0.0;
    for (int b = 0; b < bins; ++b)
    {
        alphaV[(std::size_t) b] *= inv;
        alphaU[(std::size_t) b] *= inv;
        pVoiced += alphaV[(std::size_t) b];
        if (alphaV[(std::size_t) b] > alphaV[(std::size_t) best])
            best = b;
    }
    if (total <= 0.0)
        started = false;

    // 5. Output: the candidate nearest the most probable voiced bin.
    int pick = -1;
    double nearest = 2.5;
    for (int j = 0; j < count; ++j)
    {
        const auto& c = cand[(std::size_t) j];
        if (c.mass <= 0.0)
            continue;
        const double dist = std::abs (kBinsPerOctave * std::log2 ((fs / c.tau) / minF0) - best);
        if (dist < nearest)
        {
            nearest = dist;
            pick = j;
        }
    }
    e.voicedProbability = pVoiced;
    if (pick >= 0)
    {
        const auto& c = cand[(std::size_t) pick];
        e.aperiodicity = c.value;
        e.voiced = pVoiced > 0.5;
        e.candidateF0Hz = fs / c.tau;
        e.f0Hz = e.voiced ? e.candidateF0Hz : 0.0;
        e.confidence = clamp01 (pVoiced * (1.0 - c.value));
        if (e.voiced && e.confidence > 0.7)
        {
            // Running mean; successive calls are one hop (about 5.3 ms) apart.
            const double a = std::max (1.0 / ++registerCount, 1.0 - std::exp (-256.0 / 48000.0 / kRegisterSeconds));
            registerLog2 += a * (std::log2 (e.f0Hz) - registerLog2);
        }
        // Period doubling: the pick is the image of a candidate at half its lag.
        for (int j = 0; j < count; ++j)
            if (cand[(std::size_t) j].target == pick && j != pick && std::abs (2.0 * cand[(std::size_t) j].tau - c.tau) < 0.1 * c.tau)
                e.periodDoubled = true;
    }
    return e;
}

} // namespace zygote::pitch
