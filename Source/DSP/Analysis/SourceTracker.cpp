#include "DSP/Analysis/SourceTracker.h"

#include "DSP/Core/MathUtils.h"

#include <algorithm>

namespace zygote::pitch
{
void SourceTracker::prepare (double sampleRate)
{
    fs = sampleRate;
    tracker.prepare (fs, 50.0, 2000.0);
    hop = std::max (32, (int) std::lround (256.0 * fs / 48000.0));
    const int size = nextPowerOfTwo (tracker.frameLength() + hop + 16);
    ringMask = size - 1;
    ring.assign ((std::size_t) size, 0.0);
    frame.assign ((std::size_t) tracker.frameLength(), 0.0);
    const double hopsPerSecond = fs / hop;
    hopsPerWindow = std::max (1, (int) std::lround (0.25 * hopsPerSecond)); // 32 x 250 ms = 8 s
    aPoly = onePoleCoefficient (0.5, hopsPerSecond);
    aOnset = onePoleCoefficient (1.0, hopsPerSecond);
    aRef = onePoleCoefficient (2.0, hopsPerSecond);
    aConf = onePoleCoefficient (0.25, hopsPerSecond);
    reset();
}

void SourceTracker::reset() noexcept
{
    tracker.reset();
    std::fill (ring.begin(), ring.end(), 0.0);
    t = -1;
    history.fill ({});
    head = count = 0;
    level = -120.0;
    floor = -20.0;
    voicedRef = -120.0;
    poly = onsets = confSmooth = 0.0;
    hopEnergy = 0.0;
    recentEnergy.fill (0.0);
    floorMins.fill (1.0e9);
    floorCurrent = 1.0e9;
    floorFilled = floorPos = hopsInWindow = 0;
}

void SourceTracker::push (double x) noexcept
{
    ++t;
    ring[(std::size_t) (t & ringMask)] = x;
    hopEnergy += x * x;
    if ((t + 1) % hop != 0)
        return;

    const int len = tracker.frameLength();
    for (int i = 0; i < len; ++i)
    {
        const long long k = t - len + 1 + i;
        frame[(std::size_t) i] = k < 0 ? 0.0 : ring[(std::size_t) (k & ringMask)];
    }
    const auto e = tracker.analyse (frame.data());

    Entry entry;
    entry.computedAt = t;
    // Centre of the analysis frame, one hop earlier again for the tracker's 3-frame median.
    entry.describes = t - tracker.analysisDelay() - hop;
    entry.f0Hz = e.f0Hz;
    entry.candidateF0Hz = e.candidateF0Hz;
    entry.confidence = e.confidence;
    entry.aperiodicity = e.aperiodicity;
    entry.levelDb = e.rmsDb;
    entry.voiced = e.voiced;
    history[(std::size_t) head] = entry;
    head = (head + 1) % kHistory;
    count = std::min (count + 1, kHistory);

    // Hop level, noise floor by minimum statistics, onset rate.
    const double energy = hopEnergy / hop;
    hopEnergy = 0.0;
    level = powerToDb (energy);
    floorCurrent = std::min (floorCurrent, level);
    if (++hopsInWindow >= hopsPerWindow)
    {
        floorMins[(std::size_t) floorPos] = floorCurrent;
        floorPos = (floorPos + 1) % kFloorWindows;
        floorFilled = std::min (floorFilled + 1, kFloorWindows);
        floorCurrent = 1.0e9;
        hopsInWindow = 0;
    }
    double m = floorCurrent;
    for (int i = 0; i < floorFilled; ++i)
        m = std::min (m, floorMins[(std::size_t) i]);
    floor = std::clamp (m < 1.0e8 ? m : -20.0, -120.0, -20.0);

    double meanPrev = 0.0;
    for (double v : recentEnergy)
        meanPrev += v;
    meanPrev *= 0.25;
    const bool onset = energy > 6.3 * meanPrev && level > floor + 20.0; // +8 dB over the last 21 ms
    std::rotate (recentEnergy.begin(), recentEnergy.begin() + 1, recentEnergy.end());
    recentEnergy.back() = energy;
    onsets = onsets * aOnset + (onset ? 1.0 : 0.0) * (1.0 - aOnset) * (fs / hop);

    // Level of voiced frames, polyphony (tonal but aperiodic), smoothed confidence.
    if (e.voiced && e.confidence > 0.7)
        voicedRef = level + aRef * (voicedRef - level);
    const bool audible = level > floor + 20.0;
    const double p = audible ? smoothstep (e.aperiodicity, 0.2, 0.45) : 0.0;
    poly = p + aPoly * (poly - p);
    const double c = audible ? e.confidence : 0.0;
    confSmooth = c + aConf * (confSmooth - c);
}

SourceTracker::Entry SourceTracker::query (long long when, long long now) const noexcept
{
    // Newest entry computed from samples up to `now`, then walk back to the one nearest `when`.
    int idx = -1;
    for (int i = 0; i < count; ++i)
    {
        const int k = (head + kHistory - 1 - i) % kHistory;
        if (history[(std::size_t) k].computedAt <= now)
        {
            idx = i;
            break;
        }
    }
    if (idx < 0)
        return {};
    Entry best = history[(std::size_t) ((head + kHistory - 1 - idx) % kHistory)];
    for (int i = idx + 1; i < count; ++i)
    {
        const Entry& e = history[(std::size_t) ((head + kHistory - 1 - i) % kHistory)];
        if (std::llabs (e.describes - when) < std::llabs (best.describes - when))
            best = e;
        else if (e.describes < when)
            break;
    }
    return best;
}

} // namespace zygote::pitch
