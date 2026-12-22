#include "DSP/Engines/PsolaShifter.h"

#include "DSP/Core/MathUtils.h"

#include <algorithm>

namespace zygote::pitch
{
namespace
{
    constexpr int kMarkCapacity = 2048;

    /** 4-point cubic Hermite interpolation (Catmull-Rom). */
    inline double hermite (double xm1, double x0, double x1, double x2, double f) noexcept
    {
        const double c1 = 0.5 * (x1 - xm1);
        const double c2 = xm1 - 2.5 * x0 + 2.0 * x1 - 0.5 * x2;
        const double c3 = 0.5 * (x2 - xm1) + 1.5 * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
} // namespace

//==================================================================================================
void PsolaShifter::prepare (double sampleRate, int numChannels, int latency, double minF0Hz)
{
    fs = sampleRate;
    preparedChannels = std::clamp (numChannels, 1, kMaxChannels);
    latencySamples = latency;
    maxPeriod = (int) std::ceil (fs / minF0Hz);
    uvPeriod = std::max (8, (int) std::lround (0.005 * fs));
    const int size = nextPowerOfTwo (latency + 6 * maxPeriod + 4096);
    ringMask = size - 1;
    for (int c = 0; c < kMaxChannels; ++c)
    {
        ring[(std::size_t) c].assign ((std::size_t) size, 0.0);
        ola[(std::size_t) c].assign ((std::size_t) size, 0.0);
    }
    wsum.assign ((std::size_t) size, 0.0);
    vsum.assign ((std::size_t) size, 0.0);
    energy.assign ((std::size_t) size, 0.0);
    marks.assign (kMarkCapacity, {});
    reset();
}

void PsolaShifter::reset() noexcept
{
    for (int c = 0; c < kMaxChannels; ++c)
    {
        std::fill (ring[(std::size_t) c].begin(), ring[(std::size_t) c].end(), 0.0);
        std::fill (ola[(std::size_t) c].begin(), ola[(std::size_t) c].end(), 0.0);
    }
    std::fill (wsum.begin(), wsum.end(), 0.0);
    std::fill (vsum.begin(), vsum.end(), 0.0);
    std::fill (energy.begin(), energy.end(), 0.0);
    markHead = markCount = 0;
    lastVoicedShare = 0.0;
    t = -1;
    lastMarkPos = 0;
    lastMarkPeriod = uvPeriod;
    lastAnchorPos = -(1LL << 40);
    holdPeriod = 0.0;
    lastCandidate = 0.0;
    candidateSince = -1;
    nextSynth = 0.0;
    spliceMismatch = 0.0;
    smoothedEnergy = 0.0;
}

double PsolaShifter::readInput (int c, double pos) const noexcept
{
    const auto& r = ring[(std::size_t) c];
    const double fl = std::floor (pos);
    const long long i = (long long) fl;
    const double f = pos - fl;
    auto at = [&] (long long k) { return (k < 0 || k > t) ? 0.0 : r[(std::size_t) (k & ringMask)]; };
    return hermite (at (i - 1), at (i), at (i + 1), at (i + 2), f);
}

void PsolaShifter::placeMarks() noexcept
{
    for (int guard = 0; guard < 64; ++guard)
    {
        // Predicted position from the period at the last mark, refined with the period found there.
        double period = lastMarkPeriod;
        long long predicted = lastMarkPos + (long long) std::lround (period);
        const PitchInfo info = pitchQuery ? pitchQuery (predicted, t) : PitchInfo {};
        bool voiced = info.periodSamples > 0.0 && info.periodSamples <= maxPeriod && info.confidence > 0.5;
        bool anchor = voiced;
        const double candidate = (info.candidatePeriod > 0.0 && info.candidatePeriod <= maxPeriod) ? info.candidatePeriod : 0.0;
        auto near = [] (double a, double b) { return a > 0.0 && b > 0.0 && std::abs (std::log2 (a / b)) < 1.0 / 12.0; };
        if (voiced)
            period = info.periodSamples;
        else if (holdSeconds > 0.0 && info.holdable && holdPeriod > 0.0 && (double) (predicted - lastAnchorPos) <= holdSeconds * fs)
        {
            // Keep the last valid period; follow (and renew the hold with) a candidate within a semitone.
            period = holdPeriod;
            if (near (candidate, holdPeriod))
            {
                period = candidate;
                anchor = true;
            }
            voiced = true;
        }
        else if (holdSeconds > 0.0 && info.holdable && near (candidate, lastCandidate) && candidateSince >= 0
                 && (double) (predicted - candidateSince) >= 0.015 * fs)
        {
            // A voice-like stretch with no voiced frame before it: start from its candidate once it has
            // agreed over 15 ms of consecutive marks (several tracker hops).
            period = candidate;
            voiced = anchor = true;
        }
        else
            period = (double) uvPeriod;
        if (! (info.holdable && candidate > 0.0))
            candidateSince = -1;
        else if (! near (candidate, lastCandidate) || candidateSince < 0)
            candidateSince = predicted;
        lastCandidate = info.holdable ? candidate : 0.0;
        predicted = lastMarkPos + (long long) std::lround (voiced ? 0.5 * (period + (lastMarkPeriod > uvPeriod ? lastMarkPeriod : period))
                                                                  : period);
        const int search = voiced ? (int) (0.25 * period) : 0;
        if (predicted + search + pitchLookahead > t)
            return; // the pitch estimate describing this position is not available yet
        long long pos = predicted;
        if (voiced)
        {
            double best = -1.0;
            for (long long k = predicted - search; k <= predicted + search; ++k)
            {
                // Energy maximum, mildly weighted towards the prediction to keep the spacing regular.
                const double w = 1.0 - 0.3 * std::abs ((double) (k - predicted)) / std::max (1, search);
                const double e = energy[(std::size_t) (k & ringMask)] * w;
                if (e > best)
                {
                    best = e;
                    pos = k;
                }
            }
            if (pos <= lastMarkPos)
                pos = lastMarkPos + 1;
        }
        if (markCount == kMarkCapacity)
        {
            markHead = (markHead + 1) % kMarkCapacity;
            --markCount;
        }
        marks[(std::size_t) ((markHead + markCount) % kMarkCapacity)] = { pos, period, voiced };
        ++markCount;
        lastMarkPos = pos;
        lastMarkPeriod = period;
        holdPeriod = voiced ? period : 0.0; // a frame that is neither voiced nor held ends the hold
        if (anchor)
            lastAnchorPos = pos;
    }
}

void PsolaShifter::synthesise (int channels) noexcept
{
    const long long outputPos = t - latencySamples;
    for (int guard = 0; guard < 64 && markCount > 0; ++guard)
    {
        const double s = nextSynth;
        const Mark& newest = marks[(std::size_t) ((markHead + markCount - 1) % kMarkCapacity)];
        if ((double) newest.pos < s)
            return; // the analysis mark at or after s is not known yet

        // Drop marks that can no longer be the nearest one.
        while (markCount > 1)
        {
            const Mark& a = marks[(std::size_t) markHead];
            const Mark& b = marks[(std::size_t) ((markHead + 1) % kMarkCapacity)];
            if ((double) b.pos <= s)
            {
                markHead = (markHead + 1) % kMarkCapacity;
                --markCount;
            }
            else
            {
                (void) a;
                break;
            }
        }
        const Mark& a = marks[(std::size_t) markHead];
        const Mark* m = &a;
        if (markCount > 1)
        {
            const Mark& b = marks[(std::size_t) ((markHead + 1) % kMarkCapacity)];
            if (std::abs ((double) b.pos - s) < std::abs ((double) a.pos - s))
                m = &b;
        }

        const double ta = m->voiced ? m->period : (double) uvPeriod;
        const double r = m->voiced ? heldRatio (currentRatio, fs / m->period, currentTarget, currentAmount) : 1.0;
        const double follow = currentAmount > 0.0 && formantFollow > 0.0 && m->voiced ? std::pow (r / currentRatio, formantFollow) : 1.0;
        const double alpha = m->voiced ? std::clamp (currentAlpha * follow, 0.5, 2.0) : 1.0;
        const double ts = ta / std::max (r, 0.25);
        const double h = std::min (std::max (ta, 0.5 * ts), 1.0 * maxPeriod);
        const double ho = h / alpha;
        if ((double) m->pos + h + 2.0 > (double) t)
            return; // grain data not complete yet

        const long long o0 = (long long) std::ceil (s - ho);
        const long long o1 = (long long) std::floor (s + ho);
        for (long long o = std::max (o0, outputPos + 1); o <= o1; ++o)
        {
            const double u = (o - s) / ho;
            const double w = 0.5 + 0.5 * std::cos (kPi * u);
            const double inPos = (double) m->pos + (o - s) * alpha;
            for (int c = 0; c < channels; ++c)
                ola[(std::size_t) c][(std::size_t) (o & ringMask)] += w * readInput (c, inPos);
            wsum[(std::size_t) (o & ringMask)] += w;
            if (m->voiced)
                vsum[(std::size_t) (o & ringMask)] += w;
        }
        nextSynth = s + ts;
    }
}

void PsolaShifter::process (const double* const* in, double* const* out, int numChannels, int numSamples,
                            const double* ratio, const double* alpha, double* voiced, const double* targetHz, const double* amount) noexcept
{
    const int channels = std::clamp (numChannels, 1, preparedChannels);
    const double aEnergy = onePoleCoefficient (0.0007, fs);
    for (int i = 0; i < numSamples; ++i)
    {
        ++t;
        double e = 0.0;
        for (int c = 0; c < channels; ++c)
        {
            const double x = in[c][i];
            ring[(std::size_t) c][(std::size_t) (t & ringMask)] = x;
            e += x * x;
        }
        smoothedEnergy = e + aEnergy * (smoothedEnergy - e);
        energy[(std::size_t) (t & ringMask)] = smoothedEnergy;
        currentRatio = ratio != nullptr ? ratio[i] : 1.0;
        currentAlpha = alpha != nullptr ? alpha[i] : 1.0;
        currentTarget = targetHz != nullptr ? targetHz[i] : 0.0;
        currentAmount = amount != nullptr ? amount[i] : 0.0;

        placeMarks();
        synthesise (channels);

        const long long o = t - latencySamples;
        const std::size_t idx = (std::size_t) (o & ringMask);
        const double norm = 1.0 / std::max (wsum[idx], 0.5);
        for (int c = 0; c < channels; ++c)
        {
            out[c][i] = o < 0 ? 0.0 : ola[(std::size_t) c][idx] * norm;
            ola[(std::size_t) c][idx] = 0.0;
        }
        if (voiced != nullptr)
        {
            // Between grains that barely overlap (large downward shifts) the window coverage reaches
            // zero and the share is undefined: hold the last value there. Setting it to 0 made the
            // hybrid blend flip between the engines at every grain (1241 clicks on VocalSet at -12 st).
            if (o >= 0 && wsum[idx] > 0.05)
                lastVoicedShare = std::min (1.0, vsum[idx] / wsum[idx]);
            voiced[i] = o < 0 ? 0.0 : lastVoicedShare;
        }
        wsum[idx] = 0.0;
        vsum[idx] = 0.0;
    }
}

//==================================================================================================
void GranularShifter::prepare (double sampleRate, int numChannels, double windowMs, double minDelayMs)
{
    fs = sampleRate;
    preparedChannels = std::clamp (numChannels, 1, kMaxChannels);
    nominalWindow = windowMs * 1.0e-3 * fs;
    minDelay = minDelayMs * 1.0e-3 * fs;
    const int size = nextPowerOfTwo ((int) (minDelay + 3.0 * nominalWindow) + 64);
    ringMask = size - 1;
    for (int c = 0; c < kMaxChannels; ++c)
        ring[(std::size_t) c].assign ((std::size_t) size, 0.0);
    reset();
}

void GranularShifter::reset() noexcept
{
    for (int c = 0; c < kMaxChannels; ++c)
        std::fill (ring[(std::size_t) c].begin(), ring[(std::size_t) c].end(), 0.0);
    t = -1;
    window = nominalWindow;
    // Integer start delay = the reported latency, so that r = 1 is an exact delay.
    delay[0] = (double) latency();
    delay[1] = std::max (minDelay, delay[0] - 0.5 * window);
    spliceMismatch = 0.0;
}

double GranularShifter::read (int c, double d) const noexcept
{
    const auto& r = ring[(std::size_t) c];
    const double pos = (double) t - d;
    const double fl = std::floor (pos);
    const long long i = (long long) fl;
    const double f = pos - fl;
    auto at = [&] (long long k) { return (k < 0 || k > t) ? 0.0 : r[(std::size_t) (k & ringMask)]; };
    return hermite (at (i - 1), at (i), at (i + 1), at (i + 2), f);
}

void GranularShifter::process (const double* const* in, double* const* out, int numChannels, int numSamples,
                               const double* ratio, const double* slope) noexcept
{
    const int channels = std::clamp (numChannels, 1, preparedChannels);
    for (int i = 0; i < numSamples; ++i)
    {
        ++t;
        for (int c = 0; c < channels; ++c)
            ring[(std::size_t) c][(std::size_t) (t & ringMask)] = in[c][i];
        const double r = ratio != nullptr ? ratio[i] : 1.0;

        for (int k = 0; k < 2; ++k)
        {
            delay[(std::size_t) k] += 1.0 - (slope == nullptr ? r : r * std::exp (slope[i] * ((double) latency() - delay[(std::size_t) k])));
            const bool below = delay[(std::size_t) k] < minDelay;
            const bool above = delay[(std::size_t) k] > minDelay + window;
            if (below || above)
            {
                // Periodic input: the window spans an EVEN number of periods, so the two taps, half a
                // window apart, read the waveform in phase. With an odd number they were half a
                // period apart and the crossfade passed through a cancellation: amplitude
                // modulation at the splice rate with sidebands as strong as the shifted partial
                // (docs/DEVELOPMENT_LOG.md).
                double w = nominalWindow;
                if (pitchQuery)
                {
                    const auto info = pitchQuery (t - (long long) (minDelay + 0.5 * nominalWindow), t);
                    // Clearly periodic frames only (confidence > 0.7, i.e. d' < 0.3 as with classic YIN): the
                    // probabilistic tracker also calls rougher frames voiced, whose period jitters, and locking
                    // the window to them raised the pitch error of lip trills (VocalSet +5 st: 10.1 -> 11.4 ct).
                    if (info.periodSamples > 0.0 && info.confidence > 0.7)
                        w = std::max (2.0, 2.0 * std::round (nominalWindow / (2.0 * info.periodSamples))) * info.periodSamples;
                }
                window = w;
                // The leaving tap has zero weight at the edge of the range; it re-enters at the
                // opposite edge exactly half a window from the other tap (whole periods away from
                // it, so the two stay in phase), which is also about one window from where it left.
                const double before = read (0, delay[(std::size_t) k]);
                const double other = delay[(std::size_t) (1 - k)];
                delay[(std::size_t) k] = below ? other + 0.5 * window : other - 0.5 * window;
                delay[(std::size_t) k] = std::clamp (delay[(std::size_t) k], minDelay, minDelay + window);
                const double after = read (0, delay[(std::size_t) k]);
                spliceMismatch = 0.95 * spliceMismatch + 0.05 * std::abs (after - before);
            }
        }
        auto weight = [&] (double d) {
            const double ph = clamp01 ((d - minDelay) / std::max (window, 1.0));
            const double s = std::sin (kPi * ph);
            return s * s;
        };
        const double w0 = weight (delay[0]), w1 = weight (delay[1]);
        const double norm = 1.0 / std::max (w0 + w1, 1.0e-3);
        for (int c = 0; c < channels; ++c)
            out[c][i] = (w0 * read (c, delay[0]) + w1 * read (c, delay[1])) * norm;
    }
}

} // namespace zygote::pitch
