#pragma once

#include "DSP/Analysis/PitchTracker.h"

#include <array>
#include <vector>

namespace zygote::pitch
{
/** Source Characterization Engine, time-domain part (docs/MATHEMATICS.md section 2).

    Runs the pitch tracker on one reference signal every hop (5.3 ms at 48 kHz) and keeps a
    history of estimates stamped with the time they were computed and the instant they describe.
    query(when, now) returns the estimate that best describes `when` among those computed from
    samples up to `now`: engines therefore see the same estimates whatever the host block size.
    Also tracks: level, noise floor (minimum of hop levels over 8 s), level of voiced frames (for
    breath detection), polyphony indicator (tonal-but-aperiodic frames), onset rate. */
class SourceTracker
{
public:
    struct Entry
    {
        long long computedAt = -1;
        long long describes = 0;
        double f0Hz = 0.0;
        double candidateF0Hz = 0.0; // best periodic candidate, also when unvoiced
        double confidence = 0.0;
        double aperiodicity = 1.0;
        double levelDb = -120.0;
        bool voiced = false;
    };

    void prepare (double sampleRate);
    void reset() noexcept;
    void push (double x) noexcept;
    [[nodiscard]] Entry query (long long when, long long now) const noexcept;

    [[nodiscard]] long long time() const noexcept { return t; }
    /** Delay (samples) between an input position and the moment an estimate describing it to
        within half a hop is available: frame centre, median and hop granularity. */
    [[nodiscard]] int describeLookahead() const noexcept { return tracker.analysisDelay() + hop + hop / 2; }
    [[nodiscard]] int analysisDelay() const noexcept { return tracker.analysisDelay(); }
    [[nodiscard]] const Entry& latest() const noexcept { return history[(std::size_t) ((head + kHistory - 1) % kHistory)]; }
    [[nodiscard]] double levelDb() const noexcept { return level; }
    [[nodiscard]] double floorDb() const noexcept { return floor; }
    [[nodiscard]] double voicedReferenceDb() const noexcept { return voicedRef; }
    [[nodiscard]] double polyphony() const noexcept { return poly; }
    [[nodiscard]] double onsetRate() const noexcept { return onsets; }
    [[nodiscard]] double smoothedConfidence() const noexcept { return confSmooth; }

private:
    static constexpr int kHistory = 512;
    static constexpr int kFloorWindows = 32;

    double fs = 48000.0;
    PitchTracker tracker;
    int hop = 256, ringMask = 0;
    std::vector<double> ring, frame;
    long long t = -1;
    std::array<Entry, kHistory> history {};
    int head = 0, count = 0;
    double level = -120.0, floor = -20.0, voicedRef = -120.0, poly = 0.0, onsets = 0.0, confSmooth = 0.0;
    double hopEnergy = 0.0;
    std::array<double, 4> recentEnergy {};
    std::array<double, kFloorWindows> floorMins {};
    double floorCurrent = 1.0e9;
    int floorFilled = 0, floorPos = 0, hopsInWindow = 0, hopsPerWindow = 47;
    double aPoly = 0.0, aOnset = 0.0, aRef = 0.0, aConf = 0.0;
};

} // namespace zygote::pitch
