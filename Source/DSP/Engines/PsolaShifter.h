#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <vector>

namespace zygote::pitch
{
/** Time-domain pitch-synchronous overlap-add shifter (TD-PSOLA, Moulines & Charpentier 1990) for
    monophonic voiced material (docs/MATHEMATICS.md 3.2).

    Analysis marks m_i are placed one period apart, each refined to the energy maximum within
    +-T/4 of its prediction so that marks stay pitch-synchronous. Synthesis marks s_j advance by
    T_a / r in voiced regions; each takes the grain of the nearest analysis mark,
        g(t) = x(m + t) h(t / T_h),  |t| < T_h,  T_h = max(T_a, T_s / 2)   (Hann h)
    read with a step alpha (alpha = formant ratio: the grain is time-scaled by 1/alpha, which scales
    its spectral envelope by alpha while the pitch is set by the synthesis spacing), and is
    overlap-added; the output is normalised by the summed windows. Because grains keep their own
    spectral envelope, formants are preserved without any envelope estimation. Unvoiced regions
    (consonants, breaths, noise) use fixed 5 ms marks with r = 1 and alpha = 1: they pass unshifted,
    which preserves consonants and breaths by construction. Frames the tracker cannot call voiced but
    that the caller marks as voice-like (periodic enough, at voice level: fry, lip trills, rough
    onsets) are held: they keep the last valid period, following the tracker's candidate while it
    stays within a semitone of it (each such candidate renews the hold; without one the hold ends
    after the hold time), and a stretch with no voiced frame before it starts from its candidate once
    the candidate has agreed (within a semitone) over 15 ms of consecutive marks. Held frames are transposed instead of passing at their own
    pitch. The pitch track comes from the caller.
    Fixed latency (reported), no allocation after prepare(). Linked channels share marks and grains. */
class PsolaShifter
{
public:
    static constexpr int kMaxChannels = 2;

    struct PitchInfo
    {
        double periodSamples = 0.0;   // 0 = unvoiced
        double confidence = 0.0;
        double candidatePeriod = 0.0; // best periodic candidate when unvoiced (0 = none)
        bool holdable = false;        // voice-like although not voiced: may keep the last valid period
    };
    /** Returns the pitch estimate that best describes input time `when`, using only estimates
        computed from samples up to `now` (so the result never depends on the host block size). */
    using PitchQuery = std::function<PitchInfo (long long when, long long now)>;

    void prepare (double sampleRate, int numChannels, int latencySamples, double minF0Hz = 60.0);
    void reset() noexcept;
    void setPitchQuery (PitchQuery q) { pitchQuery = std::move (q); }
    /** How far behind the newest input sample analysis marks are placed, so that the pitch query
        for a mark finds an estimate that describes the mark's own position instead of an older
        one (the tracker's analysis delay plus 1.5 hops). The latency must cover it. */
    void setPitchLookahead (int samples) noexcept { pitchLookahead = samples > 0 ? samples : 0; }
    /** Longest stretch after the last voiced mark through which holdable frames keep the last
        valid period (0 = off: such frames pass at their own pitch). Default 600 ms. */
    void setHoldTime (double seconds) noexcept { holdSeconds = std::max (0.0, seconds); }

    /** ratio / alpha per sample (sampled when a grain is created). voiced (optional) receives, per
        output sample, the window-weighted share of grains taken from voiced marks: 1 where the output
        is transposed, 0 where unvoiced input passes at its own pitch (used by the hybrid blend).
        With targetHz and amount (0..1) voiced grains are set at the period of that note instead (heldRatio). */
    void process (const double* const* in, double* const* out, int numChannels, int numSamples,
                  const double* ratio, const double* alpha, double* voiced = nullptr,
                  const double* targetHz = nullptr, const double* amount = nullptr) noexcept;
    /** How much the formants follow the pitch, 0..1: alpha holds that for the ratio, a held note adds its own part. */
    void setFormantFollow (double share) noexcept { formantFollow = share; }

    [[nodiscard]] int latency() const noexcept { return latencySamples; }
    [[nodiscard]] double lastSpliceMismatch() const noexcept { return spliceMismatch; }

private:
    struct Mark
    {
        long long pos = 0;
        double period = 0.0;
        bool voiced = false;
    };

    void placeMarks() noexcept;
    void synthesise (int channels) noexcept;
    [[nodiscard]] double readInput (int c, double pos) const noexcept;

    double fs = 48000.0;
    int preparedChannels = 1, latencySamples = 0, maxPeriod = 0, uvPeriod = 0, pitchLookahead = 0;
    double lastVoicedShare = 0.0;
    int ringMask = 0;
    std::array<std::vector<double>, kMaxChannels> ring, ola;
    std::vector<double> wsum, vsum, energy;
    std::vector<Mark> marks;     // circular queue of analysis marks
    int markHead = 0, markCount = 0;
    long long t = -1;            // newest input time
    long long lastMarkPos = 0;
    double lastMarkPeriod = 0.0;
    double holdSeconds = 0.6;
    long long lastAnchorPos = -(1LL << 40); // last voiced mark, or held mark that followed a candidate
    double holdPeriod = 0.0;                // period of the last voiced or held mark
    double lastCandidate = 0.0;             // candidate period of the previous voice-like mark
    long long candidateSince = -1;          // first mark of the current run of agreeing candidates
    double nextSynth = 0.0;      // next synthesis mark (input-time axis)
    double currentRatio = 1.0, currentAlpha = 1.0;
    double currentTarget = 0.0, currentAmount = 0.0, formantFollow = 0.0;
    double spliceMismatch = 0.0;
    double smoothedEnergy = 0.0;
    PitchQuery pitchQuery;
};

/** Pitch-synchronous granular shifter for low latency (docs/MATHEMATICS.md 3.3).

    Two read taps on a delay line move at speed r (delay changes by 1 - r per sample) inside a
    window [D_min, D_min + W]; each is weighted by sin^2(pi phase), the taps are half a window
    apart, so the weights sum to one. When a tap leaves the window it jumps by W. W is made an
    integer number of detected periods when the input is periodic, so the two taps read waveform
    segments that are in phase: the crossfade then has no comb filtering (the splice principle of
    the classic delay-line shifters, with the jump locked to the period). Formants move with the
    pitch (time-domain resampling). Latency = D_min + W_nominal / 2. Linked channels share taps. */
class GranularShifter
{
public:
    static constexpr int kMaxChannels = 2;
    using PitchQuery = PsolaShifter::PitchQuery;

    void prepare (double sampleRate, int numChannels, double windowMs = 22.0, double minDelayMs = 1.5);
    void reset() noexcept;
    void setPitchQuery (PitchQuery q) { pitchQuery = std::move (q); }
    /** slope (optional): how fast ln (ratio) must change along the input, per sample. The two taps read moments up to a
        window apart: held on a note each needs the ratio of the moment it reads; ratio is that of the reported latency. */
    void process (const double* const* in, double* const* out, int numChannels, int numSamples,
                  const double* ratio, const double* slope = nullptr) noexcept;

    [[nodiscard]] int latency() const noexcept { return (int) std::lround (minDelay + nominalWindow * 0.5); }
    [[nodiscard]] double lastSpliceMismatch() const noexcept { return spliceMismatch; }

private:
    [[nodiscard]] double read (int c, double delay) const noexcept;

    double fs = 48000.0;
    int preparedChannels = 1, ringMask = 0;
    std::array<std::vector<double>, kMaxChannels> ring;
    long long t = -1;
    double minDelay = 0.0, nominalWindow = 0.0, window = 0.0;
    std::array<double, 2> delay {};
    double spliceMismatch = 0.0;
    PitchQuery pitchQuery;
};

} // namespace zygote::pitch
