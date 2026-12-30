#include "DSP/Engines/SpectralShifter.h"

#include "DSP/Core/MathUtils.h"

#include <algorithm>
#include <numeric>

#if defined(_M_X64) || defined(__SSE2__)
 #define ZYGOTE_SSE2 1
 #include <emmintrin.h>
#else
 #define ZYGOTE_SSE2 0
#endif

namespace zygote::pitch
{
namespace
{
    // Values found on synthetic chords, instruments with a known ideal and VocalSet recordings
    // (docs/DEVELOPMENT_LOG.md, release 0.3.0).
    constexpr double kGateSamples48k = 48.0;   // crossfade at an onset: 1 ms
    constexpr double kModelFloor = 1.0e-3;     // partials above -60 dB of the frame maximum are modelled
    constexpr double kPeakFloor = 1.0e-4;      // peaks above -80 dB define regions
    constexpr double kModelLimitHz = 9000.0;   // harmonics above are left to the residual
    constexpr double kGainSeconds = 512.0 / 48000.0; // the formant gain is renewed at least this often
    // The ratio of a frame is read this long after its reference (or at the newest sample): it makes up for the
    // smoothing of the controls (20 ms), so that automation meets the content within 7 ms whatever the reach.
    constexpr double kControlLeadSeconds = 1023.0 / 48000.0;

    // Generic mode.
    constexpr double kTrackGain = 0.08;        // smallest correction gain of a tracked frequency
    constexpr double kFollowFrom = 0.05, kFollowTo = 0.5; // corrections (bins) from averaged to followed at once
    constexpr double kBirthSeconds = 0.2;      // partials born this soon after an onset belong to it
    constexpr double kLossPerDoubling = 0.40;  // accepted loss of spectral concentration (log2) per doubling of N,
    constexpr double kLossLastDoubling = 0.40; // on average and for the last doubling

    // Harmonic mode.
    constexpr double kHarmonicBins = 2.2;      // smallest harmonic spacing in bins
    constexpr double kInharmonicCents = 5.0;   // mean deviation from a harmonic series that rules out one voice
    constexpr double kBetween = 0.04;          // -14 dB: strongest partial allowed between the lowest harmonics
    constexpr double kBetweenSeconds = 0.03, kBetweenBlock = 0.05;
    constexpr int kBetweenTop = 2;             // searched up to this harmonic
    constexpr double kRumbleHz = 160.0, kBreathHz = 350.0; // below the fundamental: up to there rumble and hum, breath
    constexpr double kNothing = 0.003;         // -25 dB: nothing between the lowest harmonics
    constexpr int kPitchHarmonics = 40;        // read for the pitch of a voice
    constexpr double kPitchWeight = 0.7;       // exponent of a harmonic's energy in the second reading of the pitch
    constexpr double kWanderSeconds = 0.05, kWanderFrom = 6.0, kWanderTo = 12.0; // cents from the pitch expected: up to there it is believed
    constexpr double kStandsOut = 10.0;        // power against the gaps beside it: a weak harmonic this strong is there
    constexpr double kWeakerOdd = -6.0;        // dB: odd harmonics this much below the even ones may be breath, not a voice's
    constexpr double kSameAgain = 0.005;       // share of the energy: repeats after half the grid's period, not alternating
    constexpr double kChordSeconds = 0.15;     // partials that fit no single note for this long are a chord

    // Octaves of a voice whose harmonics are rebuilt (dB): below the first level the odd harmonics are not there and
    // the grid moves up; above the second one there are partials half-way between the harmonics and it moves down.
    constexpr double kNoOdd = -30.0, kMiddle = -24.0;
    constexpr double kAlternateFrom = 1.0, kAlternateTo = 2.5; // dB below the neighbours: from the shape of the spectrum to alternation
    constexpr double kAlikeFrom = 2.5, kAlikeTo = 4.5;         // Student's t of that distance over the odd harmonics
    constexpr int kLeastOdd = 5;                               // odd harmonics needed for the test
    constexpr double kAlikeSpread = 8.0;                       // dB: alternation lowers them all alike, a chord some and not others
    constexpr double kDeepFrom = 6.0, kDeepTo = 12.0;          // dB: alternation this deep is believed in the first frame
    constexpr double kJumpFrom = 3.0, kJumpTo = 9.0;           // dB: changes of its depth this large are followed at once
    constexpr double kOddDip = 6.0;                            // dB: what the averaged depth may leave of the dip of an odd harmonic
    constexpr double kAlternation = 0.003, kAlternationAlone = 0.015; // shares of the energy that alternates (see alternationAt)
    // Noise between the harmonics of a rebuilt voice.
    constexpr double kOwnModulation = 0.25; // of the spacing: closer to its harmonic the residual is that harmonic's modulation
    constexpr double kTrillModulation = 0.5; // the same in a lip trill, whose sidebands lie up to half-way to the neighbours
    constexpr double kNoiseCeiling = 2.0;   // farther away it is noise, at most this many times the floor (power)
    constexpr double kStillSweep = 0.1;     // of the spacing: vibrato sweeping farther hides the floor
    // Gaps left by upward shifts: share of the breath (amplitude) read back there. Above 1: the floor it is read against
    // comes out low (the middle third of a gap, opened over three gaps, noise above twice the floor clamped); 1.25 brings
    // the breath of the synthetic voices to within 0.3 dB of the ideal transposition (1.0 left it 1.4 dB short). Frames
    // shorter than kLongFrameSeconds (Low Latency) keep 1.0: they spread the fresh phases onto the harmonics already.
    constexpr double kFillLevel = 1.25;
    constexpr double kFloorPower = kFillLevel * kFillLevel; // the same correction of the floor, in power, where the noise
                                                            // share of a harmonic is read against it
    constexpr double kFreshFromRatio = 0.55, kFreshToRatio = 0.75; // noise share of the harmonics: fresh phases fully an
                                                                   // octave down, none from -5 semitones up
    constexpr double kLongFrameSeconds = 0.02; // frames at least this long keep fresh phases within a harmonic's band
    constexpr double kFreshNoiseFromRatio = 0.65; // the noise between the harmonics: fresh phases down to -7.5 semitones
    // The middle of the gaps is where the old harmonics were: breath there, among the strong low harmonics, is read (and
    // heard) as the old pitch. Below the first frequency the fill falls to kFillMiddle between these distances from the new
    // harmonic (in old spacings), above the second one it is whole. An octave up on recordings and synthetic voices: none
    // at all left the long-term spectrum 6.6 dB from the ideal (0.3.0: 4.4), all of it 1.2 dB but 14 % of the frames of
    // vocal fry and 38 % of those of lip trills off the pitch; a half 2.0 dB, 12 and 28 %.
    constexpr double kFillFadeHz = 500.0, kFillWholeHz = 1500.0;
    constexpr double kFillNear = 0.6, kFillFar = 0.8, kFillMiddle = 0.5;
    constexpr double kTrillFill = 0.75;     // lip trills: the floor between their sidebands is partly sidebands
    constexpr double kTrillSweep = 0.03;    // relative change of the pitch over half a frame taken for granted in a lip trill
    constexpr double kHeldSeconds = 0.04;          // average of what a harmonic held on a note reads from the moving voice
    constexpr double kHeldFloorSeconds = 0.2;      // a held voice's noise is the least found lately: it may rise by e in this time
    constexpr double kGainStep = 0.06;             // log: a held note's ratio this far from the gain's renews the gain
    // VOICE PRINT.
    constexpr double kOwnDeviation = 0.7;          // half-way between two harmonics, the share of their own distance from the model that stays
    constexpr double kMostShape = 1.8;             // ln: the model moves the curve by at most 15.6 dB
    constexpr double kShapeFrom = 130.0, kShapeTo = 230.0; // Hz: below, the harmonics lie closer than the formants are wide and say it all
    // BREATH PULSE. Recordings of 20 singers: between 3 and 6 kHz the breath swells in time with the pulses of the harmonics, the
    // less the higher the note (index 0.39 at 100-160 Hz, 0.21 at 230-320 Hz, 0.08 at 420-560 Hz), more above 6 kHz, hardly at
    // all below 1.5 kHz. What is assumed until it has been heard:
    constexpr double kBreathEdges[] = { 300.0, 1500.0, 3000.0, 6000.0, 10000.0 };
    constexpr double kBreathCentres[] = { 800.0, 2100.0, 4200.0, 7700.0 };
    constexpr double kBreathStart[] = { 0.05, 0.15, 0.3, 0.35 };
    constexpr double kBreathSeconds = 0.25;        // average of the index
    constexpr double kBreathStepSeconds = 0.06;    // and of the place of a band's pulses
    constexpr double kBreathMost = 0.70;           // the largest index of noise that swells with one cosine (1 / sqrt 2)
    // What the index is multiplied by: 4 / pi because the bins keep magnitudes of their own, 1.09 for the two taps of a
    // fundamental that is no whole number of bins, 1.15 for what reading takes off it (synthetic voices of a known index).
    constexpr double kBreathLost = 1.6;
    constexpr double kNeper = 8.685889638065035;   // dB per neper

    /** sum of e^{-j phi i}, i = a .. b - 1. */
    std::complex<double> geometric (double phi, int a, int b) noexcept
    {
        const double s = std::sin (0.5 * phi);
        const double m = std::abs (s) < 1.0e-12 ? (double) (b - a) : std::sin (0.5 * phi * (b - a)) / s;
        return std::polar (1.0, -0.5 * phi * (a + b - 1)) * m;
    }
} // namespace

//==================================================================================================
void SpectralShifter::prepare (double sampleRate, int maxOrder, int maxSpan, int numChannels, const std::vector<Layout>& layouts)
{
    fs = sampleRate;
    preparedOrder = std::clamp (maxOrder, kMinOrder, kMaxOrders - 1);
    preparedSpan = maxSpan;
    preparedChannels = std::clamp (numChannels, 1, kMaxChannels);
    const int maxN = 1 << preparedOrder, maxBins = maxN / 2 + 1;
    for (int o = kMinOrder; o <= preparedOrder; ++o)
    {
        ffts[(std::size_t) o].prepare (o);
    }
    // Windows of every layout in use, so that changing it costs nothing in the audio callback; the last bank
    // is for any other layout and is filled by configure().
    banks.clear();
    for (const auto& l : layouts)
        if (findBank (checked (l)) == nullptr)
        {
            banks.emplace_back();
            buildBank (banks.back(), checked (l));
        }
    banks.emplace_back();
    for (int o = kMinOrder; o <= preparedOrder; ++o)
    {
        auto& w = banks.back().windows[(std::size_t) o];
        w.analysis.reserve ((std::size_t) 1 << o);
        w.synthesis.reserve ((std::size_t) maxSpan);
        w.re.reserve ((std::size_t) kTableSize);
        w.im.reserve ((std::size_t) kTableSize);
    }
    banks.back().product.reserve ((std::size_t) maxSpan);
    bank = nullptr;
    const int ringSize = nextPowerOfTwo (2 * maxN), accSize = nextPowerOfTwo (4 * maxSpan);
    ringMask = ringSize - 1;
    accMask = accSize - 1;
    for (int c = 0; c < kMaxChannels; ++c)
    {
        ring[(std::size_t) c].assign ((std::size_t) ringSize, 0.0);
        acc[(std::size_t) c].assign ((std::size_t) accSize, 0.0);
        spectrum[(std::size_t) c].assign ((std::size_t) maxBins, {});
        residual[(std::size_t) c].assign ((std::size_t) maxBins, {});
        output[(std::size_t) c].assign ((std::size_t) maxBins, {});
        amplitude[(std::size_t) c].assign (kMaxPartials, {});
    }
    weight.assign ((std::size_t) accSize, 0.0);
    controls.assign ((std::size_t) ringSize, {});
    refSpectrum.assign ((std::size_t) maxBins, {});
    refResidual.assign ((std::size_t) maxBins, {});
    refAmplitude.assign (kMaxPartials, {});
    for (auto* v : { &refMagnitude, &mainMagnitude, &gain, &binGain, &limitedGain })
        v->assign ((std::size_t) maxBins, 0.0);
    timeBuffer.assign ((std::size_t) maxN, 0.0);
    formantMap.assign ((std::size_t) maxBins, 0.0);
    formantTone.assign ((std::size_t) maxBins, 0.0);
    gapFloor.assign ((std::size_t) maxBins + 2, 0.0);
    for (auto& v : heldFloor)
        v.assign ((std::size_t) maxBins + 2, 0.0);
    phasors.resize (1024);
    for (std::size_t i = 0; i < phasors.size(); ++i)
        phasors[i] = std::polar (1.0, kTwoPi * (double) i / (double) phasors.size());
    freshNoise.assign ((std::size_t) maxN / 2, {});
    rebuildRead.assign ((std::size_t) maxBins, {});
    rebuildValue.assign ((std::size_t) (4 * maxBins + 4), {}); // output harmonics: spacing >= 2.2 bins x a ratio >= 1/4
    tractOrder = std::clamp ((int) std::lround (std::log2 (fs / 23.4375)), kMinOrder, preparedOrder);
    tractLog.assign (((std::size_t) 1 << tractOrder) / 2 + 1, 0.0);
    tractMinimumPhase.assign (tractLog.size(), 0.0);
    tractCepstrum.assign ((std::size_t) 1 << tractOrder, 0.0);
    tractSpectrum.assign (tractLog.size(), {});
    analysisGate.assign ((std::size_t) maxN, 1.0);
    spanGate.assign ((std::size_t) maxSpan, 1.0);
    lobeRe.assign ((std::size_t) (kMaxPartials * kLobe), 0.0);
    lobeIm.assign ((std::size_t) (kMaxPartials * kLobe), 0.0);
    lobeFirst.assign (kMaxPartials, 0);
    solveOrder.assign (kMaxTracks, 0);
    lobeEnergy.assign (kMaxPartials, 1.0);
    peaks.assign (kMaxTracks, {});
    tracks.assign (kMaxTracks, {});
    nextTracks.assign (kMaxTracks, {});
    blockSize = std::max (16, (int) std::lround (64.0 * fs / 48000.0));
    emphasised.assign ((std::size_t) (2 * blockSize), 0.0);
    Layout l;
    l.span = std::min (l.span, maxSpan);
    l.maxOrder = std::min (l.maxOrder, preparedOrder);
    configure (l);
}

SpectralShifter::Layout SpectralShifter::checked (const Layout& layout) const noexcept
{
    Layout l = layout;
    l.span = std::clamp (l.span, 64, preparedSpan);
    l.reach = std::max (l.reach, l.span / 2);
    l.maxOrder = std::clamp (l.maxOrder, kMinOrder, preparedOrder);
    l.mainOrder = std::clamp (l.mainOrder, kMinOrder, preparedOrder);
    l.minOrder = std::clamp (l.minOrder, kMinOrder, l.maxOrder);
    while ((1 << l.minOrder) < l.span && l.minOrder < l.maxOrder)
        ++l.minOrder;
    l.overlap = std::clamp (l.overlap, 3, 16);
    l.genericStride = std::clamp (l.genericStride, 1, std::max (1, l.overlap / 4));
    return l;
}

const SpectralShifter::Bank* SpectralShifter::findBank (const Layout& l) const noexcept
{
    const int lo = std::min (l.minOrder, l.mainOrder), hi = std::max (l.maxOrder, std::min (l.mainOrder + 1, preparedOrder));
    for (const auto& b : banks)
        if (b.span == l.span && b.reach == l.reach && b.loOrder <= lo && b.hiOrder >= hi)
            return &b;
    return nullptr;
}

void SpectralShifter::buildBank (Bank& b, const Layout& l) const
{
    b.span = l.span;
    b.reach = l.reach;
    b.loOrder = std::min (l.minOrder, l.mainOrder);
    b.hiOrder = std::max (l.maxOrder, std::min (l.mainOrder + 1, preparedOrder));
    const int half = l.span / 2;
    b.product.resize ((std::size_t) l.span);
    for (int i = 0; i < l.span; ++i)
    {
        const double h = 0.5 + 0.5 * std::cos (kPi * (i - half) / half);
        b.product[(std::size_t) i] = h * h;
    }
    for (int o = b.loOrder; o <= b.hiOrder; ++o)
        buildWindow (b, o);
}

void SpectralShifter::configure (const Layout& layout) noexcept
{
    lay = checked (layout);
    hopSize = std::max (1, lay.span / lay.overlap);
    bank = findBank (lay);
    if (bank == nullptr)
    {
        buildBank (banks.back(), lay); // within the reserved capacity
        bank = &banks.back();
    }
    double sum = 0.0;
    for (int i = 0; i < lay.span; i += hopSize)
        sum += bank->product[(std::size_t) i];
    weightFloor = 0.05 * sum;
    controlLead = std::min (lay.reach - 1, (int) std::lround (kControlLeadSeconds * fs));
    reset();
}

void SpectralShifter::buildWindow (Bank& bk, int order) const
{
    auto& w = bk.windows[(std::size_t) order];
    const int n = 1 << order;
    // The span must fit: a short analysis keeps at least half a span on each side.
    const int b = std::max (std::min (bk.reach, n / 2), std::min (bk.span / 2, n / 2)), a = n - b;
    w.n = n;
    w.past = a;
    w.ahead = b;
    // The peak of an asymmetric window lies a little in the past: the falling side is longer and its
    // transform narrower for the same latency.
    const int peak = a > 2 * b ? -(b / 2) : 0;
    const double rise = a + peak, fall = b - peak;
    w.analysis.resize ((std::size_t) n);
    double sum = 0.0, power = 0.0, moment = 0.0;
    for (int i = -a; i < b; ++i)
    {
        const double v = 0.5 + 0.5 * std::cos (kPi * (i - peak) / (i < peak ? rise : fall));
        w.analysis[(std::size_t) (i + a)] = v;
        sum += v;
        power += v * v;
        moment += i * v * v;
    }
    w.sum = sum;
    w.centre = moment / power;
    const int half = bk.span / 2;
    w.synthesis.resize ((std::size_t) bk.span);
    for (int i = 0; i < bk.span; ++i)
    {
        const int k = i - half + a;
        const double v = k >= 0 && k < n ? w.analysis[(std::size_t) k] : 0.0;
        w.synthesis[(std::size_t) i] = v > 1.0e-9 ? bk.product[(std::size_t) i] / v : 0.0;
    }
    // A spectrum whose phases are new in every frame overlaps without adding up coherently: after the synthesis window
    // its power is mean (wa^2) sum (p / wa)^2 against (sum p)^2 for a coherent one (sums over the frames covering a
    // sample, averaged over a hop; four frames per span as in every layout but Ultra and Offline, where the gain
    // differs by the overlap and is scaled at use).
    {
        double mean2 = 0.0;
        for (double v : w.analysis)
            mean2 += v * v;
        mean2 /= n;
        const int hop = std::max (1, bk.span / 4);
        double coherent = 0.0, incoherent = 0.0;
        for (int j = 0; j < hop; ++j)
        {
            double p = 0.0, q = 0.0;
            for (int f = j; f < bk.span; f += hop)
            {
                p += bk.product[(std::size_t) f];
                q += w.synthesis[(std::size_t) f] * w.synthesis[(std::size_t) f];
            }
            coherent += p * p;
            incoherent += mean2 * q;
        }
        w.incoherent = incoherent > 0.0 ? std::sqrt (coherent / incoherent) : 1.0;
    }
    for (std::size_t j = 0; j < w.pairing.size(); ++j)
    {
        const Complex turn = std::polar (1.0, -kTwoPi * (double) j / (double) (w.pairing.size() - 1) / n);
        Complex at = std::polar (1.0, kTwoPi * (double) j / (double) (w.pairing.size() - 1) * a / n), all {};
        for (double v : w.analysis)
        {
            all += v * v * at;
            at *= turn;
        }
        w.pairing[j] = all / power;
    }
    w.re.resize ((std::size_t) kTableSize);
    w.im.resize ((std::size_t) kTableSize);
    // Transform of the window at fractional offsets, in closed form: each side is a raised cosine,
    // i.e. three geometric sums.
    const double pr = kPi / rise, pf = kPi / fall;
    const Complex rr = std::polar (0.25, -pr * peak), rf = std::polar (0.25, -pf * peak);
    for (std::size_t j = 0; j < w.re.size(); ++j)
    {
        const double phi = kTwoPi * ((double) j / kTableStep - (kHalfLobe + 1)) / n;
        const Complex v = 0.5 * geometric (phi, -a, b) + rr * geometric (phi - pr, -a, peak) + std::conj (rr) * geometric (phi + pr, -a, peak)
                          + rf * geometric (phi - pf, peak, b) + std::conj (rf) * geometric (phi + pf, peak, b);
        w.re[j] = v.real();
        w.im[j] = v.imag();
    }
}

void SpectralShifter::reset() noexcept
{
    for (int c = 0; c < kMaxChannels; ++c)
    {
        std::fill (ring[(std::size_t) c].begin(), ring[(std::size_t) c].end(), 0.0);
        std::fill (acc[(std::size_t) c].begin(), acc[(std::size_t) c].end(), 0.0);
    }
    std::fill (weight.begin(), weight.end(), 0.0);
    std::fill (emphasised.begin(), emphasised.end(), 0.0);
    t = -1;
    trackCount = peakCount = 0;
    voice = {};
    harmonicActive = false;
    lastOrder = genericOrder = lay.maxOrder;
    orderAge = 0;
    measuredOrder = lay.minOrder;
    concentrationRoom = 0;
    polyTonal = 0.0;
    blockFill = blockCount = 0;
    blockEnergy = previousRef = levelEnergy = trillPeak = 0.0;
    levelBlocks.fill (0.0);
    trillState = {};
    trillWaves = trillLength = 0;
    trillPositive = false;
    blockHistory.fill (0.0);
    onsets.fill (0);
    onsetTotal = 0;
    onsetClock = 0.0;
    onsetAge = 1.0e9;
    voice.blockedUntil = voice.chordUntil = 0;
    severalNotes = chordConfirmed = false;
    severalFrames = 0;
    lastCentre = outputCentre = tractCentre = -(1LL << 40);
    frameHop = hopSize;
    freshCarry = false;
    mainBins = (1 << lay.mainOrder) / 2 + 1;
    gainFrames = std::max (1, (int) std::lround (kGainSeconds * fs / hopSize));
    gainAge = 0;
    residualLimit = 0.0;
    rebuild = false;
    voiceReader.reset();
    shapeShare = 0.0;
    for (std::size_t b = 0; b < breathIndex.size(); ++b)
    {
        breathIndex[b] = kBreathStart[b];
        breathStep[b] = 1.0;
    }
    breathLate.fill (0.0);
    std::fill (gain.begin(), gain.end(), 1.0);
}

//==================================================================================================
void SpectralShifter::process (const double* const* in, double* const* out, int numChannels, int numSamples,
                               const double* ratioPerSample, const double* formantRatioPerSample, double* severalNotesPerSample,
                               const double* targetHzPerSample, const double* targetAmountPerSample) noexcept
{
    const int channels = std::clamp (numChannels, 1, preparedChannels);
    const double inv = 1.0 / channels;
    const int lat = latency();
    for (int i = 0; i < numSamples; ++i)
    {
        ++t;
        double ref = 0.0;
        for (int c = 0; c < channels; ++c)
        {
            ring[(std::size_t) c][(std::size_t) (t & ringMask)] = in[c][i];
            ref += in[c][i];
        }
        detectOnset (ref * inv);
        const bool target = targetHzPerSample != nullptr && targetAmountPerSample != nullptr;
        controls[(std::size_t) (t & ringMask)] = { ratioPerSample != nullptr ? ratioPerSample[i] : 1.0,
                                                   formantRatioPerSample != nullptr ? formantRatioPerSample[i] : 1.0,
                                                   target ? targetHzPerSample[i] : 0.0, target ? targetAmountPerSample[i] : 0.0 };
        if ((t + 1) % hopSize == 0)
        {
            processFrame (channels, controls[(std::size_t) (std::max (0LL, t - lay.reach + 1 + controlLead) & ringMask)]);
        }
        const std::size_t o = (std::size_t) ((t - lat) & accMask);
        const double w = weight[o];
        const double norm = w > weightFloor ? 1.0 / w : (t >= lat ? 1.0 / weightFloor : 0.0);
        const double keep = transientBlend > 0.0 ? transientBlend * attackShare (t - lat) : 0.0;
        for (int c = 0; c < channels; ++c)
        {
            auto& a = acc[(std::size_t) c][o];
            out[c][i] = a * norm;
            a = 0.0;
            if (keep > 0.0)
                out[c][i] += keep * (ring[(std::size_t) c][(std::size_t) ((t - lat) & ringMask)] - out[c][i]);
        }
        weight[o] = 0.0;
        if (severalNotesPerSample != nullptr)
            severalNotesPerSample[i] = chordConfirmed ? 1.0 : 0.0;
    }
}

double SpectralShifter::attackShare (long long when) const noexcept
{
    // 1 from the onset (1 ms before it: the detection has that uncertainty) for 6 ms, then a raised-cosine
    // fade of 8 ms: percussive sounds carry little pitch in their attack.
    double share = 0.0;
    for (int i = 0; i < std::min (onsetTotal, kOnsetHistory); ++i)
    {
        const double ms = 1000.0 * (double) (when - onsets[(std::size_t) i]) / fs;
        if (ms > -2.0 && ms < 14.0)
            share = std::max (share, ms < -1.0 ? 2.0 + ms : (ms < 6.0 ? 1.0 : 0.5 + 0.5 * std::cos (kPi * (ms - 6.0) / 8.0)));
    }
    return share;
}

void SpectralShifter::detectTrill() noexcept
{
    // Flapping lips (lip trill, rolled r) modulate the level at 20 .. 35 Hz. The level of 21 ms Hann windows,
    // in dB every 5.3 ms, passes a 15 .. 40 Hz band-pass (Butterworth, 2nd order); a trill is a run of six
    // half-waves of 10 .. 45 ms and more than 1.2 dB. On VocalSet that holds for 82 % of the lip trills,
    // 0.2-0.6 % of plain singing and 3.5 % of speech.
    double power = 0.0;
    for (int i = 0; i < kLevelBlocks; ++i)
        power += levelBlocks[(std::size_t) ((blockCount - i + kLevelBlocks) % kLevelBlocks)] * (1.0 - std::cos (kTwoPi * (i + 0.5) / kLevelBlocks));
    const double level = std::max (-90.0, 10.0 * std::log10 (power / kLevelBlocks + 1.0e-10));
    static constexpr double b[2][3] = { { 0.10844744, 0.21689488, 0.10844744 }, { 1.0, -2.0, 1.0 } };
    static constexpr double a[2][2] = { { -0.50260948, 0.47132241 }, { -1.40161462, 0.65997369 } };
    double v = level;
    for (int i = 0; i < 2; ++i)
    {
        auto& z = trillState[(std::size_t) i];
        const double y = b[i][0] * v + z[0];
        z[0] = b[i][1] * v - a[i][0] * y + z[1];
        z[1] = b[i][2] * v - a[i][1] * y;
        v = y;
    }
    const bool positive = v >= 0.0;
    if (positive != trillPositive)
    {
        trillWaves = trillPeak > 1.2 && trillLength >= 2 && trillLength <= 8 ? trillWaves + 1 : 0;
        trillPositive = positive;
        trillPeak = 0.0;
        trillLength = 0;
    }
    trillPeak = std::max (trillPeak, std::abs (v));
    if (++trillLength > 8)
        trillWaves = 0;
}

void SpectralShifter::detectOnset (double x) noexcept
{
    // Energy of the pre-emphasised signal in blocks of 1.3 ms against the largest block of the last
    // 32 ms: the pulses of a voice do not exceed each other by the threshold (9 .. 3 dB), an attack does.
    const double d = x - previousRef;
    previousRef = x;
    const double e = d * d;
    emphasised[(std::size_t) (t % (2 * blockSize))] = e;
    blockEnergy += e;
    levelEnergy += x * x;
    if (++blockFill < blockSize)
        return;
    levelBlocks[(std::size_t) (blockCount % kLevelBlocks)] = levelEnergy / blockSize;
    levelEnergy = 0.0;
    if (blockCount % 4 == 3)
        detectTrill();
    const double mean = blockEnergy / blockSize;
    blockEnergy = 0.0;
    blockFill = 0;
    double reference = 0.0;
    for (double v : blockHistory)
        reference = std::max (reference, v);
    const double threshold = std::pow (10.0, 0.1 * (9.0 - 6.0 * clamp01 (transientSensitivity)));
    const long long last = onsetTotal > 0 ? onsets[(std::size_t) ((onsetTotal - 1) % kOnsetHistory)] : -(1LL << 40);
    if (mean > threshold * reference + 1.0e-9 && t - last > (long long) (0.025 * fs))
    {
        // First sample (8-point mean) above 15 % of the largest value of the last two blocks.
        const int span = 2 * blockSize;
        const long long first = t - span + 1;
        auto at = [&] (long long k) { return k < 0 ? 0.0 : emphasised[(std::size_t) (k % span)]; };
        double run = 0.0, top = 0.0;
        for (int k = 0; k < span; ++k)
        {
            run += at (first + k) - (k >= 8 ? at (first + k - 8) : 0.0);
            top = std::max (top, run);
        }
        run = 0.0;
        long long when = t - blockSize + 1;
        for (int k = 0; k < span; ++k)
        {
            run += at (first + k) - (k >= 8 ? at (first + k - 8) : 0.0);
            if (run > 0.15 * top)
            {
                when = first + std::max (0, k - 7);
                break;
            }
        }
        onsets[(std::size_t) (onsetTotal % kOnsetHistory)] = std::max (0LL, when);
        ++onsetTotal;
    }
    blockHistory[(std::size_t) (blockCount % kOnsetBlocks)] = mean;
    ++blockCount;
}

//==================================================================================================
void SpectralShifter::loadSpectra (int order, int channels, long long c, const double* gate) noexcept
{
    const auto& w = bank->windows[(std::size_t) order];
    auto& fft = ffts[(std::size_t) order];
    const int n = w.n, mask = n - 1, bins = n / 2 + 1;
    const long long first = c - w.past;
    channelsEqual = channels == 1;
    if (channels == 2)
    {
        channelsEqual = true;
        for (int i = 0; i < n && channelsEqual; ++i)
        {
            const std::size_t k = (std::size_t) ((first + i) & ringMask);
            channelsEqual = ring[0][k] == ring[1][k];
        }
    }
    for (int ch = 0; ch < (channelsEqual ? 1 : channels); ++ch)
    {
        const auto& r = ring[(std::size_t) ch];
        // Rotated so that index 0 is the reference: phases refer to it.
        for (int i = 0; i < n; ++i)
        {
            const double g = gate != nullptr ? gate[i] : 1.0;
            timeBuffer[(std::size_t) ((i - w.past) & mask)] = r[(std::size_t) ((first + i) & ringMask)] * w.analysis[(std::size_t) i] * g;
        }
        fft.forward (timeBuffer.data(), spectrum[(std::size_t) ch].data());
    }
    if (channelsEqual)
        std::copy (spectrum[0].begin(), spectrum[0].begin() + bins, refSpectrum.begin());
    else
        for (int k = 0; k < bins; ++k)
            refSpectrum[(std::size_t) k] = 0.5 * (spectrum[0][(std::size_t) k] + spectrum[1][(std::size_t) k]);
    for (int k = 0; k < bins; ++k)
        refMagnitude[(std::size_t) k] = std::sqrt (std::norm (refSpectrum[(std::size_t) k]));
    specOrder = order;
}

SpectralShifter::Complex SpectralShifter::windowTransform (const WindowSet& w, double offset) const noexcept
{
    const double x = (offset + kHalfLobe + 1) * kTableStep;
    if (x < 0.0 || x >= (double) w.re.size() - 1.0)
        return {};
    const std::size_t i = (std::size_t) x;
    const double f = x - (double) i;
    return { w.re[i] + f * (w.re[i + 1] - w.re[i]), w.im[i] + f * (w.im[i + 1] - w.im[i]) };
}

void SpectralShifter::lobeOf (const WindowSet& w, double freq, double* re, double* im, int& first) const noexcept
{
    const int k0 = (int) std::lround (freq);
    first = k0 - kHalfLobe;
    const double x = (first - freq + kHalfLobe + 1) * kTableStep;
    const std::size_t i = (std::size_t) x;
    const double f = x - (double) i, g = 1.0 - f;
    const double* tr = w.re.data() + i;
    const double* ti = w.im.data() + i;
    for (int j = 0; j < kLobe; ++j)
    {
        re[j] = g * tr[j * kTableStep] + f * tr[j * kTableStep + 1];
        im[j] = g * ti[j * kTableStep] + f * ti[j * kTableStep + 1];
    }
}

void SpectralShifter::solve (int count, const int* order, Complex* residualSpectrum, Complex* amplitudes, int bins, int iterations) const noexcept
{
    // Least squares by coordinate descent on the residual: every step lowers its energy.
    auto* r = reinterpret_cast<double*> (residualSpectrum);
    for (int it = 0; it < iterations; ++it)
        for (int q = 0; q < count; ++q)
        {
            const int p = order[q];
            const int first = lobeFirst[(std::size_t) p];
            const int lo = std::max (0, -first), hi = std::min (kLobe, bins - first);
            const double* vr = lobeRe.data() + p * kLobe;
            const double* vi = lobeIm.data() + p * kLobe;
            double* x = r + 2 * first;
            const double inv = 1.0 / lobeEnergy[(std::size_t) p];
#if ZYGOTE_SSE2
            __m128d re = _mm_setzero_pd(), im = _mm_setzero_pd();
            for (int j = lo; j < hi; ++j)
            {
                const __m128d v = _mm_loadu_pd (x + 2 * j);
                re = _mm_add_pd (re, _mm_mul_pd (_mm_set1_pd (vr[j]), v)); // vr xr, vr xi
                im = _mm_add_pd (im, _mm_mul_pd (_mm_set1_pd (vi[j]), v)); // vi xr, vi xi
            }
            double sr[2], si[2];
            _mm_storeu_pd (sr, re);
            _mm_storeu_pd (si, im);
            const double dr = (sr[0] + si[1]) * inv, di = (sr[1] - si[0]) * inv;
            const __m128d a = _mm_set_pd (di, dr), b = _mm_set_pd (dr, -di);
            for (int j = lo; j < hi; ++j)
                _mm_storeu_pd (x + 2 * j, _mm_sub_pd (_mm_sub_pd (_mm_loadu_pd (x + 2 * j), _mm_mul_pd (a, _mm_set1_pd (vr[j]))),
                                                      _mm_mul_pd (b, _mm_set1_pd (vi[j]))));
#else
            double dr = 0.0, di = 0.0;
            for (int j = lo; j < hi; ++j)
            {
                dr += vr[j] * x[2 * j] + vi[j] * x[2 * j + 1];
                di += vr[j] * x[2 * j + 1] - vi[j] * x[2 * j];
            }
            dr *= inv;
            di *= inv;
            for (int j = lo; j < hi; ++j)
            {
                x[2 * j] -= dr * vr[j] - di * vi[j];
                x[2 * j + 1] -= dr * vi[j] + di * vr[j];
            }
#endif
            amplitudes[p] += Complex (dr, di);
        }
}

void SpectralShifter::prepareLobes (const WindowSet& w, int count, const double* freq, int bins) noexcept
{
    for (int p = 0; p < count; ++p)
    {
        double* re = lobeRe.data() + p * kLobe;
        double* im = lobeIm.data() + p * kLobe;
        int first = 0;
        lobeOf (w, freq[p], re, im, first);
        double e = 0.0;
        for (int j = std::max (0, -first); j < std::min (kLobe, bins - first); ++j)
            e += re[j] * re[j] + im[j] * im[j];
        lobeFirst[(std::size_t) p] = first;
        lobeEnergy[(std::size_t) p] = std::max (e, 1.0e-30);
    }
}

void SpectralShifter::fitModel (const WindowSet& w, int count, int channels, int bins, int refBins) noexcept
{
    // Partials at partialFreq[], order of solution in solveOrder[]. The fit is linear in the spectrum, so
    // the model of the reference (the mean of the channels) is the mean of the channels' models; of its
    // residual only the first refBins bins are formed then.
    constexpr int iterations = 3;
    prepareLobes (w, count, partialFreq.data(), bins);
    if (channelsEqual)
    {
        std::copy (refSpectrum.begin(), refSpectrum.begin() + bins, refResidual.begin());
        std::fill (refAmplitude.begin(), refAmplitude.begin() + count, Complex {});
        solve (count, solveOrder.data(), refResidual.data(), refAmplitude.data(), bins, iterations);
        return;
    }
    for (int ch = 0; ch < channels; ++ch)
    {
        auto& r = residual[(std::size_t) ch];
        auto& a = amplitude[(std::size_t) ch];
        std::copy (spectrum[(std::size_t) ch].begin(), spectrum[(std::size_t) ch].begin() + bins, r.begin());
        std::fill (a.begin(), a.begin() + count, Complex {});
        solve (count, solveOrder.data(), r.data(), a.data(), bins, iterations);
    }
    for (int p = 0; p < count; ++p)
        refAmplitude[(std::size_t) p] = 0.5 * (amplitude[0][(std::size_t) p] + amplitude[1][(std::size_t) p]);
    for (int k = 0; k < std::min (refBins, bins); ++k)
        refResidual[(std::size_t) k] = 0.5 * (residual[0][(std::size_t) k] + residual[1][(std::size_t) k]);
}

void SpectralShifter::addPartial (const WindowSet& w, double freq, Complex a, Complex* outSpectrum, int bins) const noexcept
{
    double re[kLobe], im[kLobe];
    int first = 0;
    lobeOf (w, freq, re, im, first);
    const double ar = a.real(), ai = a.imag();
    for (int j = 0; j < kLobe; ++j)
    {
        const int k = first + j;
        const Complex v (ar * re[j] - ai * im[j], ar * im[j] + ai * re[j]);
        // A real signal also has the partial at -freq, whose lobe reaches into the positive bins.
        if (k == 0 || k == bins - 1)
            outSpectrum[k] += 2.0 * v.real();
        else if (k > 0 && k < bins)
            outSpectrum[k] += v;
        else if (k < 0 && -k < bins)
            outSpectrum[-k] += std::conj (v);
        else if (k >= bins && 2 * (bins - 1) - k >= 0)
            outSpectrum[2 * (bins - 1) - k] += std::conj (v);
    }
}

double SpectralShifter::gainAt (double hz) const noexcept
{
    const double b = std::clamp (hz * (double) (2 * (mainBins - 1)) / fs, 0.0, (double) (mainBins - 1));
    const int i = std::min ((int) b, mainBins - 2);
    return gain[(std::size_t) i] + (b - i) * (gain[(std::size_t) i + 1] - gain[(std::size_t) i]);
}

//==================================================================================================
void SpectralShifter::processFrame (int channels, const Control& control) noexcept
{
    double ratio = control.ratio;
    const double formantRatio = control.formantRatio;
    const bool held = control.targetAmount > 0.0 && control.targetHz > 0.0;
    const long long c = t - lay.reach + 1;
    const int half = lay.span / 2;

    // Onsets around the reference: the last one before it and the next one within reach.
    long long before = -(1LL << 40), after = 1LL << 40;
    for (int i = 0; i < std::min (onsetTotal, kOnsetHistory); ++i)
    {
        const long long o = onsets[(std::size_t) i];
        if (o <= c)
            before = std::max (before, o);
        else
            after = std::min (after, o);
    }
    const bool fresh = (before > lastCentre && lastCentre > -(1LL << 39)) || freshCarry;
    lastCentre = c;
    freshCarry = false;
    // Frames without a voice come every genericStride hops (four per span); a frame between two of them is made only if
    // a voice goes on in it. The hop of a frame is the distance from the last frame that was made.
    const long long index = (t + 1) / hopSize;
    const bool between = lay.genericStride > 1 && index % lay.genericStride != 0 && ! harmonicActive;
    frameHop = c - outputCentre > 0 && c - outputCentre <= (long long) lay.genericStride * hopSize ? (double) (c - outputCentre) : (double) hopSize;
    const double fade = std::max (8.0, kGateSamples48k * fs / 48000.0);
    const bool splitLeft = c - before < half + (long long) fade, splitRight = after - c < half;

    onsetClock = fresh ? (ratio - 1.0) * (double) (c - before) / fs : onsetClock + (ratio - 1.0) * hopSize / fs;
    onsetAge = (double) (c - before) / fs;

    auto gateFor = [&] (const WindowSet& w, bool& gated) -> const double* {
        gated = c - before < w.past || after - c < w.ahead;
        if (! gated)
            return nullptr;
        for (int i = 0; i < w.n; ++i)
        {
            const double at = (double) (c - w.past + i);
            analysisGate[(std::size_t) i] = clamp01 ((at - (double) before + fade) / fade) * clamp01 (((double) after - at) / fade);
        }
        return analysisGate.data();
    };

    // Pitch, and the per-bin gain (formant processing) from the main spectrum. Overlapping frames share
    // the gain: it is renewed every 10.7 ms and at onsets.
    specOrder = 0;
    bool gated = false;
    const double* gate = nullptr;
    double f0 = 0.0, confidence = 0.0, level = 1.0;
    long long f0Time = c;
    if (frameCallback)
    {
        FrameView v;
        bool renew = (lay.genericStride > 1 ? index % gainFrames == 0 : gainAge == 0) || fresh, several = chordConfirmed;
        if ((renew && between) || held)
        {
            // Only the pitch is asked for.
            FrameView p;
            p.numBins = mainBins;
            p.ratio = ratio;
            p.formantRatio = formantRatio;
            p.centreTime = p.f0Time = c;
            p.endTime = t;
            p.transient = fresh;
            p.tonality = polyTonal;
            p.severalNotes = chordConfirmed;
            p.targetHz = held ? control.targetHz : 0.0;
            p.targetAmount = held ? control.targetAmount : 0.0;
            frameCallback (p);
            // An onset between two frames of the stride: the gain is renewed now only if a voice may start here.
            if (between)
                renew = renew && voiceMayStart (p.f0Hz, p.f0Confidence, c);
            else
            {
                // On a held note the ratio jumps with the pitch that is read, and falls back to the plain one where there
                // is no single voice: the gain must be the one of the ratio used. One made for another ratio raised what
                // did not move by up to 17 dB, where a note ended and its last resonance was read as a voice.
                several = several || (p.f0Hz > 0.0 && p.f0Confidence >= 0.5 && ! voice.valid && notOneVoice (p.f0Hz, c));
                renew = renew || ! voice.valid || std::abs (std::log ((several ? ratio : p.ratio) / gainRatio)) > kGainStep;
            }
        }
        if (renew)
        {
            gainAge = 0;
            gate = gateFor (bank->windows[(std::size_t) lay.mainOrder], gated);
            loadSpectra (lay.mainOrder, channels, c, gate);
            std::copy (refMagnitude.begin(), refMagnitude.begin() + mainBins, mainMagnitude.begin());
            std::fill (gain.begin(), gain.begin() + mainBins, 1.0);
            v.refMagnitude = mainMagnitude.data();
            v.gain = gain.data();
            double power = 0.0;
            for (int i = 0; i < lay.span; ++i)
            {
                double x = 0.0;
                for (int ch = 0; ch < channels; ++ch)
                    x += ring[(std::size_t) ch][(std::size_t) ((c - half + i) & ringMask)];
                power += x * x;
            }
            v.levelPower = power / ((double) lay.span * channels * channels);
        }
        if (++gainAge >= gainFrames)
            gainAge = 0;
        v.numBins = mainBins;
        v.ratio = ratio;
        v.formantRatio = formantRatio;
        v.centreTime = c;
        v.f0Time = c;
        v.endTime = t;
        v.transient = fresh;
        v.tonality = harmonicActive ? 0.0 : polyTonal;
        v.severalNotes = several;
        v.targetHz = held ? control.targetHz : 0.0;
        v.targetAmount = held ? control.targetAmount : 0.0;
        frameCallback (v);
        if (held)
        {
            onsetClock += (v.ratio - ratio) * (fresh ? (double) (c - before) : (double) hopSize) / fs;
            ratio = v.ratio;
            level = v.level;
        }
        f0 = v.f0Hz;
        confidence = v.f0Confidence;
        f0Time = v.f0Time;
        if (v.gain != nullptr)
        {
            gainRatio = ratio;
            residualLimit = v.residualGainLimit;
            rebuild = v.sourceMap != nullptr && ! v.formantsFollow;
            if (rebuild)
            {
                std::copy (v.sourceMap, v.sourceMap + mainBins, formantMap.begin());
                std::copy (v.tone, v.tone + mainBins, formantTone.begin());
            }
        }
    }
    bool unity = true;
    for (int k = 0; k < mainBins && unity; ++k)
        unity = gain[(std::size_t) k] == 1.0;

    const bool identity = std::abs (ratio - 1.0) < 1.0e-9;
    if (identity && unity && ! (held && f0 > 0.0 && confidence >= 0.5))
    {
        outputCentre = c;
        // The input itself, weighted by p: overlap-added frames return it exactly. Rotations start from
        // zero when a shift begins.
        for (int i = 0; i < lay.span; ++i)
        {
            const std::size_t o = (std::size_t) ((c - half + i) & accMask), k = (std::size_t) ((c - half + i) & ringMask);
            for (int ch = 0; ch < channels; ++ch)
                acc[(std::size_t) ch][o] += ring[(std::size_t) ch][k] * bank->product[(std::size_t) i];
            weight[o] += bank->product[(std::size_t) i];
        }
        trackCount = 0;
        voice.valid = false;
        harmonicActive = false;
        onsetClock = 0.0;
        return;
    }

    for (int i = 0; i < lay.span; ++i)
    {
        const double at = (double) (c - half + i);
        spanGate[(std::size_t) i] = (splitLeft ? clamp01 ((at - (double) before + fade) / fade) : 1.0)
                                    * (splitRight ? clamp01 (((double) after - at) / fade) : 1.0);
    }

    bool done = false, skipped = false;
    const bool periodic = f0 > 0.0 && confidence >= 0.5;
    if (periodic && ! voice.valid)
        severalNotes = notOneVoice (f0, c);
    // A rebuilt voice stays harmonic through lip trills: its harmonics carry their modulation along.
    if (periodic && (trillWaves < kTrillWaves || rebuild) && (voice.valid || (c >= voice.blockedUntil && ! severalNotes)))
    {
        // Over hum or a rumble the tracker may read three periods of a voice as one. It is right when there are partials at the
        // thirds (a vocal fry), and wrong when the voice had nothing between its harmonics.
        if (rebuild && voice.valid && voice.alone && std::abs (std::log (voice.hz / (3.0 * f0))) < 0.06)
            f0 *= 3.0;
        // The shortest analysis that tells the harmonics apart.
        int order = std::min (lay.minOrder, lay.mainOrder);
        const double grid = rebuild && voice.valid ? std::min (voice.hz, f0) : f0;
        while (grid * (1 << order) / fs < kHarmonicBins && order <= lay.mainOrder && order < preparedOrder)
            ++order;
        if (order != specOrder)
        {
            gate = gateFor (bank->windows[(std::size_t) order], gated);
            loadSpectra (order, channels, c, gate);
        }
        done = harmonicFrame (channels, control, f0, f0Time, gated, fresh);
    }
    if (! done)
    {
        voice.valid = false;
        skipped = between;
        if (! skipped)
        {
            const int order = chooseOrder (channels, c, c - before);
            if (order != specOrder)
            {
                gate = gateFor (bank->windows[(std::size_t) order], gated);
                loadSpectra (order, channels, c, gate);
            }
            // Several notes have no single pitch to hold: they keep the plain ratio.
            genericFrame (channels, held && severalNotes ? control.ratio : ratio, periodic && ! severalNotes ? f0 : 0.0, gated, fresh);
        }
    }
    if (done)
        severalNotes = false;
    // The hybrid gives up PSOLA only on lasting evidence: consonants and rough onsets have stray partials too.
    severalFrames = severalNotes ? severalFrames + 1 : 0;
    chordConfirmed = severalNotes && (c < voice.chordUntil || severalFrames * hopSize > kChordSeconds * fs);
    harmonicActive = done;
    if (skipped)
    {
        freshCarry = fresh;
        return;
    }
    lastOrder = specOrder;
    outputCentre = c;

    // Inverse transforms, synthesis window, overlap-add.
    const auto& w = bank->windows[(std::size_t) specOrder];
    const int mask = w.n - 1, bins = w.n / 2 + 1;
    for (int ch = 0; ch < channels; ++ch)
    {
        if (ch == 0 || ! channelsEqual)
        {
            auto& o = output[(std::size_t) ch];
            o[0] = Complex (o[0].real(), 0.0);
            o[(std::size_t) bins - 1] = Complex (o[(std::size_t) bins - 1].real(), 0.0);
            ffts[(std::size_t) specOrder].inverse (o.data(), timeBuffer.data());
        }
        auto& a = acc[(std::size_t) ch];
        for (int i = 0; i < lay.span; ++i)
            a[(std::size_t) ((c - half + i) & accMask)] += timeBuffer[(std::size_t) ((i - half) & mask)] * w.synthesis[(std::size_t) i] * spanGate[(std::size_t) i] * level;
    }
    for (int i = 0; i < lay.span; ++i)
        weight[(std::size_t) ((c - half + i) & accMask)] += bank->product[(std::size_t) i] * spanGate[(std::size_t) i] * spanGate[(std::size_t) i];
}

//==================================================================================================
void SpectralShifter::gridGain (int bins) noexcept
{
    // The gain curve on the grid of the current analysis, for what is moved bin by bin.
    unityGain = true;
    for (int k = 0; k < mainBins && unityGain; ++k)
        unityGain = gain[(std::size_t) k] == 1.0;
    if (unityGain)
        return;
    const double limit = residualLimit > 0.0 ? residualLimit : 1.0e30;
    const double step = (double) (mainBins - 1) / (bins - 1);
    for (int k = 0; k < bins; ++k)
    {
        const double x = k * step;
        const int i = std::min ((int) x, mainBins - 2);
        binGain[(std::size_t) k] = gain[(std::size_t) i] + (x - i) * (gain[(std::size_t) i + 1] - gain[(std::size_t) i]);
        limitedGain[(std::size_t) k] = std::min (binGain[(std::size_t) k], limit);
    }
}

double SpectralShifter::refineF0 (double hz, int bins) const noexcept
{
    // The tracker's estimate may be some milliseconds old: weighted least-squares fit to the spectral
    // peaks near its harmonics, from the lowest one up.
    const double* m = refMagnitude.data();
    const double binsPerHz = 2.0 * (bins - 1) / fs;
    double w0 = hz * binsPerHz, num = 0.0, den = 0.0;
    for (int h = 1; h <= 12 && (h + 0.5) * w0 < bins - 2; ++h)
    {
        const double reach = std::min (0.4 * w0, 0.06 * h * w0 + 0.5);
        const int lo = std::max (1, (int) std::ceil (h * w0 - reach)), hi = std::min (bins - 2, (int) (h * w0 + reach));
        int best = -1;
        for (int k = lo; k <= hi; ++k)
            if (m[k] >= m[k - 1] && m[k] > m[k + 1] && (best < 0 || m[k] > m[best]))
                best = k;
        if (best < 0)
            continue;
        const double a = std::log (m[best - 1] + 1.0e-30), b = std::log (m[best] + 1.0e-30), c = std::log (m[best + 1] + 1.0e-30), d = a - 2.0 * b + c;
        const double w = best + (d < 0.0 ? std::clamp (0.5 * (a - c) / d, -0.5, 0.5) : 0.0);
        num += m[best] * h * w;
        den += m[best] * h * h;
        if (den > 0.0)
            w0 = std::clamp (num / den, 0.94 * hz * binsPerHz, 1.06 * hz * binsPerHz);
    }
    return w0 / binsPerHz;
}

bool SpectralShifter::voiceMayStart (double f0, double confidence, long long c) const noexcept
{
    // The conditions of processFrame for a harmonic frame, with no voice going on.
    if (! (f0 > 0.0 && confidence >= 0.5) || (trillWaves >= kTrillWaves && ! rebuild) || c < voice.blockedUntil)
        return false;
    return ! notOneVoice (f0, c);
}

bool SpectralShifter::notOneVoice (double f0, long long c) const noexcept
{
    return trillWaves < kTrillWaves && (c < voice.chordUntil || ! tracksHarmonic (f0));
}

bool SpectralShifter::tracksHarmonic (double hz) const noexcept
{
    // Steady partials that are not multiples of one fundamental (a chord whose period the tracker found)
    // stay in the generic mode: energy-weighted RMS distance from the best harmonic series. Only partials
    // followed for 0.1 s count: at a note's start there is no evidence yet.
    const int steady = (int) std::ceil (0.1 * fs / ((double) hopSize * lay.genericStride));
    double num = 0.0, den = 0.0;
    for (int i = 0; i < trackCount; ++i)
    {
        const auto& k = tracks[(std::size_t) i];
        const double h = std::max (1.0, std::round (k.hz / hz));
        if (k.age >= steady && k.hz < 5000.0 && std::abs (k.hz - h * hz) < 0.03 * k.hz)
        {
            num += k.level * k.level * h * k.hz;
            den += k.level * k.level * h * h;
        }
    }
    if (den <= 0.0)
        return true;
    const double f = num / den;
    double energy = 0.0, distance = 0.0;
    for (int i = 0; i < trackCount; ++i)
    {
        const auto& k = tracks[(std::size_t) i];
        if (k.age < steady || k.hz >= 5000.0)
            continue;
        const double h = std::max (1.0, std::round (k.hz / f)), e = k.level * k.level;
        const double cents = std::min (50.0, 1200.0 * std::abs (std::log2 (k.hz / (h * f))));
        energy += e;
        distance += e * cents * cents;
    }
    return distance < kInharmonicCents * kInharmonicCents * energy;
}

bool SpectralShifter::harmonicFrame (int channels, const Control& control, double trackerHz, long long trackerTime, bool gated, bool fresh) noexcept
{
    double ratio = control.ratio;
    const auto& w = bank->windows[(std::size_t) specOrder];
    const int bins = w.n / 2 + 1;
    const double hop = hopSize, binsPerHz = w.n / fs;
    const double ahead = 0.5 * hop - w.centre; // from the measured frequency to the reference

    // Fundamental: predicted from the shifter's own track; the tracker starts it and replaces it when
    // the two disagree by more than a semitone for 30 ms (compared at the instant the tracker's
    // estimate describes, which may lie before this frame).
    const bool wasValid = voice.valid;
    bool restart = ! wasValid;
    if (wasValid)
    {
        double own = voice.hz;
        for (int i = 0; i < std::min (voice.frames, kVoiceHistory); ++i)
        {
            const auto& e = voice.history[(std::size_t) ((voice.frames - 1 - i) % kVoiceHistory)];
            own = e.second;
            if (e.first <= trackerTime)
                break;
        }
        double away = std::log (own / trackerHz);
        if (rebuild)
            away -= std::clamp (std::round (away / std::log (2.0)), -1.0, 1.0) * std::log (2.0); // the grid is chosen below
        voice.mismatch = std::abs (away) > 0.06 ? voice.mismatch + 1 : 0;
        restart = voice.mismatch * hop > 0.030 * fs;
    }
    if (restart)
    {
        voice.hz = refineF0 (trackerHz, bins);
        voice.frames = 0;
        voice.slope = 0.0;
        voice.count = 0;
        voice.mismatch = 0;
        voice.previousReference = 0.0;
        voice.deviation.fill (0.0);
        voice.deviationWeight = voice.inharmonicity = 0.0;
        voice.meanCents = voice.spreadCents2 = 0.0;
        voice.wander = 0.0;
        voice.alone = false;
        voice.heldCount = voice.heldGaps = 0;
        voice.oddFrames = voice.betweenFrames = 0;
        voice.oddLevel.fill (0.0);
        voice.oddPhase.fill (0.0);
        voice.weakOdd = voice.strongMiddle = voice.sameAgain = 0;
        voice.lowered = false;
    }
    const double predictedHz = voice.hz * (1.0 + voice.slope * hop);
    double reference = predictedHz * (1.0 + voice.slope * ahead);
    if (! (reference > 20.0) || reference > 0.4 * fs)
        return false;

    int count = 0;
    auto place = [&] {
        count = std::clamp ((int) (std::min (kModelLimitHz, 0.45 * fs) / reference), 1, kMaxPartials);
        for (int h = 1; h <= count; ++h)
        {
            partialFreq[(std::size_t) h - 1] = h * reference * binsPerHz;
            solveOrder[(std::size_t) h - 1] = h - 1;
        }
        fitModel (w, count, channels, bins, (int) std::max ((kBetweenTop + 1) * partialFreq[0], rebuild ? 2600.0 * binsPerHz : 0.0) + 2);
    };
    place();
    bool middle = false;
    if (rebuild && ! gated)
    {
        // The octave. Whatever the tracker says: no odd harmonics, twice the pitch; partials in the middle, half of it.
        // At most one octave from the tracker, and downwards only where the analysis tells the two series apart.
        const auto odd = oddAgainstEven (count, reference);
        if (odd.mean < kNoOdd && odd.present < 0.15 && reference < 1.5 * trackerHz)
        {
            if (restart)
            {
                voice.hz *= 2.0;
                reference *= 2.0;
                place();
            }
            else
                ++voice.weakOdd;
        }
        else
            voice.weakOdd = 0;
        // Two witnesses for the lower octave: the spectrum has partials in the middle, and the signal repeats better
        // after two periods (breath has the first, not the second). Where the analysis is too short to tell the two
        // series apart the second one decides alone.
        if (reference > 0.75 * trackerHz && 0.5 * reference * 2.0 * w.n / fs >= kHarmonicBins)
        {
            const double share = alternationAt (lastCentre, fs / reference, channels);
            middle = 0.5 * partialFreq[0] >= kHarmonicBins ? share > kAlternation && middleAgainstHarmonics (w, count, reference) > kMiddle
                                                           : share > kAlternationAlone;
        }
        voice.strongMiddle = middle ? voice.strongMiddle + 1 : 0;
        // Back up when the periods do not alternate: the signal repeats after half the grid's period better than after
        // the whole one, and the odd harmonics of the grid lie lower. Whoever lowered the grid, the engine or the tracker
        // reading the double period of a fry: its odd harmonics are then the breath between the true ones, never 30 dB
        // below them, and rebuilt as harmonics they would sound an octave too low.
        voice.sameAgain = odd.mean < kWeakerOdd && reference < 1.5 * trackerHz && alternationAt (lastCentre, 0.5 * fs / reference, channels) < -kSameAgain
                              ? voice.sameAgain + 1 : 0;
    }

    // One voice or a chord on a common fundamental? A voice has no missing harmonics below its strongest
    // ones, a chord does. Odd harmonics missing altogether mean that f0 is half the real one.
    if (! gated)
    {
        const int top = std::min (10, count);
        double strongest = 0.0, odd = 0.0, even = 0.0;
        for (int h = 1; h <= top; ++h)
        {
            const double m = std::abs (refAmplitude[(std::size_t) h - 1]);
            strongest = std::max (strongest, m);
            ((h & 1) != 0 ? odd : even) = std::max ((h & 1) != 0 ? odd : even, m);
        }
        if (top >= 4 && odd < 0.04 * even && restart)
        {
            voice.hz *= 2.0;
            reference *= 2.0;
            place();
        }
        else if (top >= 4)
        {
            int highest = 0, missing = 0, places = 0;
            for (int h = 1; h <= top; ++h)
                if (std::abs (refAmplitude[(std::size_t) h - 1]) > 0.1 * strongest)
                    highest = h;
            const auto series = oddAgainstEven (count, reference);
            const int each = rebuild && series.mean < -6.0 && series.spread < kAlikeSpread ? 2 : 1; // evenly weaker odd harmonics are no gaps
            // Between two formants far apart (/i/ at 220 Hz) the harmonics of a voice lie 30-40 dB below the strongest:
            // weak, but there. The missing ones of a chord are not: their places hold no more than the gaps beside
            // them. Taken for missing, they sent the voice to the generic mode for 50-150 ms at a time, where a large
            // shift down has nothing to make the high band of (3 kHz comes from 6 kHz): it dropped by up to 80 dB.
            auto standsOut = [&] (int h) {
                double around = 0.0;
                for (int g = h - 1; g <= h; ++g)
                {
                    int lo = (int) std::ceil ((g + 1.0 / 3.0) * partialFreq[0]), hi = (int) ((g + 2.0 / 3.0) * partialFreq[0]);
                    if (lo > hi)
                        lo = hi = (int) std::lround ((g + 0.5) * partialFreq[0]);
                    double power = 0.0;
                    for (int k = lo; k <= std::min (hi, bins - 1); ++k)
                        power += std::norm (channelsEqual ? refResidual[(std::size_t) k] : 0.5 * (residual[0][(std::size_t) k] + residual[1][(std::size_t) k]));
                    around = std::max (around, power / (hi - lo + 1));
                }
                return std::norm (refAmplitude[(std::size_t) h - 1]) * w.sum * w.sum > kStandsOut * around;
            };
            for (int h = each; h < highest; h += each, ++places)
                missing += std::abs (refAmplitude[(std::size_t) h - 1]) < 0.03 * strongest && ! (rebuild && standsOut (h)) ? 1 : 0;
            const bool gaps = highest >= 3 && missing * 10 >= (each == 1 ? highest : places + 1) * 3;
            voice.doubt = gaps ? voice.doubt + 1 : 0;
            if (gaps && (! harmonicActive || voice.doubt >= 3))
                return false;
        }
    }

    // Strong partials between the harmonics (subharmonics of a vocal fry, another note) do not belong to this voice
    // and are better moved one by one. Below the fundamental there may be something else: rumble and hum (below 160 Hz), or
    // breath sounding at the first formant of a high /i/ or /u/ (below 350 Hz, and nothing between the harmonics farther up,
    // where another note and the pulses of a fry have partials too). A rebuilt voice goes on over them: moved one by one, an
    // octave down, nothing makes its high band.
    if (! gated)
    {
        double top = 0.0;
        for (int h = 1; h <= count; ++h)
            top = std::max (top, std::norm (refAmplitude[(std::size_t) h - 1]) * w.sum * w.sum);
        const auto strongest = [&] (double from, double to) {
            double m = 0.0;
            for (int k = (int) std::ceil (from); k <= (int) to; ++k)
                m = std::max (m, std::norm (refResidual[(std::size_t) k]));
            return m;
        };
        double between = 0.0;
        for (int h = 1; h <= std::min (kBetweenTop, count - 1); ++h)
            between = std::max (between, strongest ((h + 0.25) * partialFreq[0], (h + 0.75) * partialFreq[0]));
        voice.alone = between < kNothing * top;
        const double tellsFrom = ! rebuild ? 0.0 : (voice.alone ? kBreathHz : kRumbleHz) * binsPerHz;
        between = std::max (between, strongest (std::max (0.25 * partialFreq[0], tellsFrom), 0.75 * partialFreq[0]));
        voice.betweenFrames = between > kBetween * top && ! middle ? voice.betweenFrames + 1 : 0;
        if (voice.betweenFrames * hop > kBetweenSeconds * fs)
        {
            voice.blockedUntil = lastCentre + (long long) (kBetweenBlock * fs);
            return false;
        }
    }

    // Phase advance of the fundamental since the previous frame, from all harmonics (low ones first:
    // the unwrapping error grows with h), at the centre of gravity of the window.
    for (int h = 1; h <= count; ++h)
        harmonicPhase[(std::size_t) h - 1] = std::arg (refAmplitude[(std::size_t) h - 1]) + kTwoPi * h * reference * w.centre / fs;
    if (! restart && voice.order == specOrder && voice.count > 0)
    {
        const int common = std::min (count, voice.count);
        const int read = std::min (common, kPitchHarmonics);
        std::array<double, kPitchHarmonics> pull {};
        const auto fitAdvance = [&]
        {
            double found = kTwoPi * predictedHz * hop / fs;
            for (const int limit : { 4, 12, kPitchHarmonics })
            {
                double num = 0.0, den = 0.0;
                for (int h = 1; h <= std::min (read, limit); ++h)
                {
                    const double expected = h * found;
                    const double measured = expected + princarg (harmonicPhase[(std::size_t) h - 1] - voice.phase[(std::size_t) h - 1] - expected);
                    const double g = pull[(std::size_t) h - 1];
                    num += g * h * measured;
                    den += g * h * h;
                }
                if (den > 0.0)
                    found = num / den;
            }
            return found;
        };
        for (int h = 1; h <= read; ++h)
            pull[(std::size_t) h - 1] = std::abs (refAmplitude[(std::size_t) h - 1]) * voice.level[(std::size_t) h - 1];
        double advance = fitAdvance();
        // When a vowel changes fast its first formant sweeps across the strongest harmonics and turns their phases: weighted
        // by energy they moved the pitch by up to 30 cents, which is half the spacing at the 25th harmonic, and the high band
        // dipped for 10-20 ms. The weaker, higher ones feel it h times less: a second reading counts them for more, and is
        // believed while it goes on from where the pitch was. In a rough voice, whose high harmonics have phases of their
        // own, it jumps by tens of cents from frame to frame: there the first one stays.
        if (rebuild && ! voice.alternates && ! voice.lowered)
        {
            for (int h = 1; h <= read; ++h)
                pull[(std::size_t) h - 1] = std::pow (pull[(std::size_t) h - 1] + 1.0e-30, kPitchWeight);
            const double other = fitAdvance(), expected = kTwoPi * predictedHz * hop / fs;
            const double jump = 1200.0 * std::abs (std::log2 (std::max (0.1, other / expected)));
            voice.wander += (1.0 - std::exp (-hop / (kWanderSeconds * fs))) * (std::min (jump, 50.0) - voice.wander);
            advance += (1.0 - smoothstep (std::max (jump, voice.wander), kWanderFrom, kWanderTo)) * (other - advance);
        }
        const double measuredHz = advance * fs / (kTwoPi * hop);
        // Do the partials lie on one harmonic series? Deviation of each from h f0, averaged over 0.15 s
        // and weighted by energy: a voice stays below 5 cents or returns there at once, the tempered
        // third of a chord is off by 14 cents all the time.
        const double follow = 1.0 - std::exp (-hop / (0.15 * fs));
        voice.deviationWeight += follow * (1.0 - voice.deviationWeight);
        double top = 0.0, num = 0.0, den = 0.0;
        for (int h = 1; h <= common; ++h)
            top = std::max (top, std::abs (refAmplitude[(std::size_t) h - 1]));
        for (int h = 1; h <= common; ++h)
        {
            const double level = std::abs (refAmplitude[(std::size_t) h - 1]);
            const double hz = princarg (harmonicPhase[(std::size_t) h - 1] - voice.phase[(std::size_t) h - 1] - h * advance) * fs / (kTwoPi * hop);
            auto& d = voice.deviation[(std::size_t) h - 1];
            d += follow * (1200.0 * std::log2 (std::max (0.5, 1.0 + hz / (h * measuredHz))) - d);
            if (level > 0.1 * top)
            {
                num += level * level * d * d;
                den += level * level;
            }
        }
        voice.inharmonicity = den > 0.0 ? std::sqrt (num / den) / voice.deviationWeight : 0.0;
        // Only on a steady pitch: vibrato smears the upper partials and disturbs their phases.
        const double cents = 1200.0 * std::log2 (measuredHz / 100.0);
        const double away = voice.deviationWeight > follow ? cents - voice.meanCents : 0.0;
        if (away == 0.0)
            voice.meanCents = cents;
        voice.meanCents += follow / voice.deviationWeight * away;
        voice.spreadCents2 += follow / voice.deviationWeight * (away * away - voice.spreadCents2);
        const bool steady = voice.deviationWeight > 0.4 && voice.spreadCents2 < 100.0;
        voice.oddFrames = steady && voice.inharmonicity > kInharmonicCents ? voice.oddFrames + 1 : 0;
        if (voice.oddFrames * hop > 0.15 * fs)
        {
            voice.blockedUntil = voice.chordUntil = lastCentre + (long long) (0.25 * fs);
            severalNotes = true;
            for (int i = 0; i < trackCount; ++i)
                tracks[(std::size_t) i].age = 0; // multiples of f0, not measured frequencies
            return false;
        }
        if (std::abs (std::log (measuredHz / predictedHz)) < 0.06)
        {
            const double s = std::clamp (std::log (measuredHz / voice.hz) / hop, -8.0 / fs, 8.0 / fs);
            const double a = std::exp (-hop / (0.012 * fs));
            voice.slope = s + a * (voice.slope - s);
            voice.hz = measuredHz;
        }
        else
            voice.hz = predictedHz;
    }
    else if (! restart)
        voice.hz = predictedHz;
    // A lip trill chops the voice 20-35 times a second: its sidebands pull the phase advance of the harmonics up to two
    // semitones away, while the tracker, reading the waveform, stays within a few cents. A rebuilt voice follows it.
    if (rebuild && trillWaves >= kTrillWaves && ! restart)
    {
        voice.hz = trackerHz;
        voice.slope = 0.0;
    }
    reference = voice.hz * (1.0 + voice.slope * ahead);

    // Held on a note: the ratio that takes the voice there at this instant. The grid of a creaky voice lies an octave
    // below the pitch that is heard.
    const bool held = control.targetAmount > 0.0 && control.targetHz > 0.0;
    const double octave = voice.lowered ? 2.0 : 1.0;
    if (held)
        ratio = heldRatio (control.ratio, octave * reference, control.targetHz, control.targetAmount);

    // Where the envelope of output harmonic m comes from, in harmonics of the input.
    auto sourceOf = [&] (int m) {
        const double toMain = (double) (mainBins - 1) / (bins - 1), at = ratio * m * partialFreq[0] * toMain;
        return onMainGrid (formantMap, at) / (partialFreq[0] * toMain);
    };

    // Rotation of the fundamental.
    if (wasValid && ! restart)
    {
        // voice.hz is the mean f0 between the centres of gravity of the last two frames; the references
        // lie w.centre before them.
        const double advance = kTwoPi * voice.hz * (1.0 - voice.slope * w.centre) * hop / fs;
        // Kept modulo 4 pi, so that half of it is defined modulo 2 pi.
        double turn = (ratio - 1.0) * advance;
        if (held && ratio > 0.1251 && ratio < 7.99)
        {
            // The output's fundamental advances by the phase of the note itself (its mean between the two references while
            // it glides), not by r times what was measured of the input: it stands still whatever the voice does.
            const double note = kTwoPi * std::sqrt (control.targetHz * (voice.previousTarget > 0.0 ? voice.previousTarget : control.targetHz)) / octave * hop / fs;
            turn = std::exp ((1.0 - control.targetAmount) * std::log (control.ratio * advance) + control.targetAmount * std::log (note)) - advance;
        }
        voice.rotation = 2.0 * princarg (0.5 * (voice.rotation + turn));
        voice.turn = 2.0 * princarg (0.5 * (voice.turn + advance)); // modulo 4 pi, for a change of octave
    }
    else
        voice.leanValid = false;
    describeTract (count, channels, partialFreq[0] / binsPerHz);
    if (rebuild && harmonicTap)
        harmonicTap ({ lastCentre, partialFreq[0] / binsPerHz, voice.slope, count, harmonicLog.data(), ! gated && ! voice.alternates && ! voice.lowered });
    if (! wasValid || restart)
    {
        // Start: the rotation that the partials of the previous frame already follow best, so that nothing
        // jumps; after an onset (or from silence) the phases agree at the onset. A rebuilt voice starts with its pulses
        // on those of the input instead: the output's fundamental turns r times as fast from the input's, D = (r - 1) T
        // at the reference. Continuity with the frames before put them anywhere in the period, and a fraction of a
        // millisecond away from the input's they are new, sharp events in the high band.
        voice.rotation = princarg (kTwoPi * reference * onsetClock);
        if (rebuild)
            voice.rotation = 2.0 * princarg (0.5 * (ratio - 1.0) * voice.turn);
        else if (! fresh && trackCount > 0)
        {
            double best = -1.0e300;
            const double start = voice.rotation;
            for (int j = 0; j < 64; ++j)
            {
                const double d = start + kTwoPi * j / 64.0;
                double score = 0.0;
                int q = 0;
                for (int h = 1; h <= std::min (count, 24); ++h)
                {
                    const double hz = h * reference;
                    while (q + 1 < trackCount && std::abs (tracks[(std::size_t) q + 1].hz - hz) <= std::abs (tracks[(std::size_t) q].hz - hz))
                        ++q;
                    const auto& k = tracks[(std::size_t) q];
                    if (std::abs (k.hz - hz) >= 0.25 * reference)
                        continue;
                    score += std::abs (refAmplitude[(std::size_t) h - 1]) * std::cos (k.theta + (ratio - 1.0) * kTwoPi * k.hz * frameHop / fs - h * d);
                }
                if (score > best)
                {
                    best = score;
                    voice.rotation = princarg (d);
                }
            }
        }
    }
    voice.valid = true;
    voice.history[(std::size_t) (voice.frames++ % kVoiceHistory)] = { lastCentre, reference };
    voice.order = specOrder;
    voice.count = count;
    voice.reference = voice.previousReference = reference;
    if (held && rebuild)
    {
        // A held harmonic stands at one frequency while the voice's harmonics sweep past it: what is read there flutters
        // with them (the envelope is only known at the harmonics). It is averaged over 40 ms, less while the note glides.
        const double moved = voice.previousTarget > 0.0 && wasValid && ! restart ? 12.0 * std::abs (std::log2 (control.targetHz / voice.previousTarget)) : 1.0e3;
        voice.heldFollow = std::max (1.0 - std::exp (-hop / (kHeldSeconds * fs)), std::min (1.0, moved * kHeldSeconds * fs / hop / 2.0));
    }
    voice.previousTarget = held ? control.targetHz : 0.0;
    for (int h = 1; h <= count; ++h)
    {
        voice.phase[(std::size_t) h - 1] = harmonicPhase[(std::size_t) h - 1];
        voice.level[(std::size_t) h - 1] = std::abs (refAmplitude[(std::size_t) h - 1]);
    }

    if (rebuild)
    {
        rebuildVoice (w, channels, ratio, count, partialFreq[0] / binsPerHz, gated, held ? control.targetAmount : 0.0);
        trackCount = count;
        for (int h = 1; h <= count; ++h)
        {
            // Output harmonic h is where a generic frame would put partial h.
            auto& k = tracks[(std::size_t) h - 1];
            k.hz = h * reference;
            k.phase = std::arg (refAmplitude[(std::size_t) h - 1]);
            k.theta = princarg (h * (voice.rotation + voice.turn) + tractPhase (sourceOf (h), count, partialFreq[0] / binsPerHz)
                                + at (voice.oddPhase, h, count) - k.phase);
            k.level = std::abs (refAmplitude[(std::size_t) h - 1]);
            k.age = 64;
        }
        if (voice.weakOdd * hop > 0.02 * fs || voice.sameAgain * hop > 0.02 * fs)
            changeOctave (2.0);
        else if (voice.strongMiddle * hop > 0.02 * fs)
            changeOctave (0.5);
        return true;
    }

    // Output: residual regions around each harmonic, then the harmonics at their exact place.
    gridGain (bins);
    const double w0 = partialFreq[0];
    const int regions = (int) (0.5 * w.n / w0 + 0.5);
    for (int ch = 0; ch < (channelsEqual ? 1 : channels); ++ch)
    {
        auto& o = output[(std::size_t) ch];
        std::fill (o.begin(), o.begin() + bins, Complex {});
        const Complex* source = spectrum[(std::size_t) ch].data();
        const Complex* a = refAmplitude.data();
        if (! gated)
        {
            source = channelsEqual ? refResidual.data() : residual[(std::size_t) ch].data();
            a = channelsEqual ? refAmplitude.data() : amplitude[(std::size_t) ch].data();
        }
        // The residual moves with the nearest harmonic. Downwards the noise between two harmonics would land on the
        // neighbour that way: there the middle band moves as the subharmonic (h + 1/2) f0. (Upwards that would gather
        // the noise half-way between the harmonics, where it sounds like a tone an octave lower.)
        const double* limited = unityGain ? nullptr : limitedGain.data();
        auto sweepOf = [&] (int h) { return 1.0 + 0.25 * w.n * std::abs (voice.slope) * h * w0; };
        auto halfWidth = [&] (int h) { return ratio < 1.0 ? std::min (0.5 * w0, std::max (0.25 * w0, sweepOf (h))) : 0.5 * w0; };
        for (int h = 0, next = 0; h <= regions && next < bins; ++h)
        {
            // What vibrato spreads around the harmonic is part of it and gets the full gain; the noise, and all of a
            // gated frame (the noise of an attack), stays below the residual limit.
            const double sweep = sweepOf (h);
            const int end = std::min (bins - 1, (int) (h * w0 + halfWidth (h))), shift = (int) std::lround ((ratio - 1.0) * h * w0);
            const double angle = h * voice.rotation;
            if (limited == nullptr || h == 0 || gated)
                translate (source, o.data(), next, end, shift, angle, limited, bins);
            else
            {
                const int from = std::clamp ((int) std::ceil (h * w0 - sweep), next, end + 1), to = std::clamp ((int) (h * w0 + sweep), from - 1, end);
                translate (source, o.data(), next, from - 1, shift, angle, limited, bins);
                translate (source, o.data(), from, to, shift, angle, binGain.data(), bins);
                translate (source, o.data(), to + 1, end, shift, angle, limited, bins);
            }
            const int between = std::min (bins - 1, (int) std::ceil ((h + 1) * w0 - halfWidth (h + 1)) - 1);
            translate (source, o.data(), end + 1, between, (int) std::lround ((ratio - 1.0) * (h + 0.5) * w0), (h + 0.5) * voice.rotation, limited, bins);
            next = std::max (end, between) + 1;
        }
        if (! gated)
            for (int h = 1; h <= count; ++h)
            {
                const double target = ratio * h * w0;
                if (target < bins - 1)
                    addPartial (w, target, a[h - 1] * std::polar (gainAt (ratio * h * reference), h * voice.rotation), o.data(), bins);
            }
    }

    // The harmonics become tracks, so that a generic frame continues them.
    trackCount = count;
    for (int h = 1; h <= count; ++h)
    {
        auto& k = tracks[(std::size_t) h - 1];
        k.hz = h * reference;
        k.phase = std::arg (refAmplitude[(std::size_t) h - 1]);
        k.theta = princarg (h * voice.rotation);
        k.level = std::abs (refAmplitude[(std::size_t) h - 1]);
        k.age = 64;
    }
    return true;
}

//==================================================================================================
double SpectralShifter::onMainGrid (const std::vector<double>& v, double bin) const noexcept
{
    const double b = std::clamp (bin, 0.0, (double) (mainBins - 1));
    const int i = std::min ((int) b, mainBins - 2);
    return v[(std::size_t) i] + (b - i) * (v[(std::size_t) i + 1] - v[(std::size_t) i]);
}

double SpectralShifter::tractLevel (double u, int count) const noexcept
{
    // Below the first harmonic a voice falls with frequency (the radiation from the lips, +6 dB per octave): an octave
    // down the new fundamental gets 6 dB less than the old one had, not as much.
    if (u >= 1.0 && count < 2)
        return harmonicLog[0];
    if (u >= count)
        return harmonicLog[(std::size_t) (count - 1)];
    const double own = u < 1.0 ? harmonicLog[0] + std::log (std::max (u, 0.05)) : through (harmonicLog, u, count);
    if (! (shapeShare > 0.0))
        return own;
    // VOICE PRINT. The curve of the model, moved onto the harmonics by the same cubic through its distances from them: exact at
    // every harmonic, and between them shaped as voices are. Of those distances half-way to the neighbour a part is the
    // scatter of single harmonics (the room, the breath), which has no business there. Below the first harmonic the model
    // knows how strong the fundamental of a voice at that pitch is.
    const double shape = voiceReader.at (u * tractHz);
    if (u < 1.0)
        return own + shapeShare * std::clamp (harmonicLog[0] + shape - harmonicShape[0] - own, -kMostShape, kMostShape);
    const double line = through (harmonicShape, u, count), x = u - std::floor (u), middle = 4.0 * x * (1.0 - x);
    return own + shapeShare * std::clamp (shape - line - (1.0 - kOwnDeviation) * middle * middle * (own - line - shapeGain), -kMostShape, kMostShape);
}

double SpectralShifter::through (const std::array<double, kMaxPartials>& levels, double u, int count) noexcept
{
    // Cubic (Catmull-Rom) through the harmonics in the log domain, 1 <= u < count: exact at every harmonic, and a formant
    // between two of them bulges the curve.
    const auto y = [&] (int h) { return levels[(std::size_t) (h - 1)]; };
    const int i = std::min ((int) u, count - 1);
    const double x = u - i, d = y (i + 1) - y (i);
    const double m0 = i > 1 ? 0.5 * (y (i + 1) - y (i - 1)) : d, m1 = i + 2 <= count ? 0.5 * (y (i + 2) - y (i)) : d;
    return y (i) + x * (m0 + x * (3.0 * d - 2.0 * m0 - m1 + x * (m0 + m1 - 2.0 * d)));
}

double SpectralShifter::tractPhase (double u, int count, double f0Hz) const noexcept
{
    // Phase of the tract at u f0 against u turns of the fundamental: minimum phase of the envelope, the lean, and
    // what the harmonics have beyond both, interpolated between them along the shorter way. The lean also takes up
    // the drift of the turn against the true fundamental: with u lean the output's phases do not depend on it, and
    // its pulses stay where the input's are.
    const double g = std::clamp (u * f0Hz * (double) tractCepstrum.size() / fs, 0.0, (double) (tractLog.size() - 1));
    const int k = std::min ((int) g, (int) tractLog.size() - 2);
    const double minimum = tractMinimumPhase[(std::size_t) k] + (g - k) * (tractMinimumPhase[(std::size_t) k + 1] - tractMinimumPhase[(std::size_t) k]);
    const int i = std::clamp ((int) u, 1, count);
    double extra = harmonicExtra[(std::size_t) (i - 1)];
    if (i < count && u > i)
        extra += (u - i) * princarg (harmonicExtra[(std::size_t) i] - extra);
    return minimum + u * voice.lean + extra;
}

double SpectralShifter::pulsePhase (double u, double f0Hz) const noexcept
{
    // tractPhase without what single harmonics have of their own: where the pulses of the source are, seen through the tract. In
    // the high bands they need not come at the same moment as in the low harmonics, which set the lean.
    const double v = std::clamp (u, 0.0, (double) kMaxPartials - 1.0), late = breathLate[(std::size_t) v] + (v - (int) v) * (breathLate[(std::size_t) v + 1] - breathLate[(std::size_t) v]);
    const double g = std::clamp (u * f0Hz * (double) tractCepstrum.size() / fs, 0.0, (double) (tractLog.size() - 1));
    const int k = std::min ((int) g, (int) tractLog.size() - 2);
    return tractMinimumPhase[(std::size_t) k] + (g - k) * (tractMinimumPhase[(std::size_t) k + 1] - tractMinimumPhase[(std::size_t) k]) + u * voice.lean + late;
}

double SpectralShifter::betweenBands (double hz, int& band) noexcept
{
    band = 0;
    while (band + 2 < kBreathBands && hz > kBreathCentres[band + 1])
        ++band;
    return clamp01 (std::log (std::max (hz, 1.0) / kBreathCentres[band]) / std::log (kBreathCentres[band + 1] / kBreathCentres[band]));
}

void SpectralShifter::listenToBreath (const WindowSet& w, int channels, int count, double f0Hz) noexcept
{
    // Breath that swells once per period, n (t) with the power 1 + 2 Re (c e^{j phi (t)}), phi the phase of the pulses, is
    // correlated with itself one fundamental away: E [R (k + f0) R* (k)] = c e^{j phi} E |R|^2. The middles of two neighbouring
    // gaps are that far apart and hold nothing but breath, as long as vibrato does not sweep the harmonics into them.
    //
    // First the pulses of every band: the mean step of the phase from one of its harmonics to the next, against the turn of the
    // fundamental, the lean and the tract.
    breathLate.fill (0.0);
    {
        std::array<Complex, kBreathBands> steps {};
        for (int h = 1, band = 0; h < count; ++h)
        {
            while (band < kBreathBands && (h + 0.5) * f0Hz >= kBreathEdges[band + 1])
                ++band;
            if (band >= kBreathBands)
                break;
            const Complex z = refAmplitude[(std::size_t) h] * std::conj (refAmplitude[(std::size_t) h - 1]);
            steps[(std::size_t) band] += std::exp (-harmonicLog[(std::size_t) h] - harmonicLog[(std::size_t) h - 1]) * z
                                         * std::polar (1.0, -voice.turn - pulsePhase (h + 1.0, f0Hz) + pulsePhase (h, f0Hz));
        }
        const double follow = 1.0 - std::exp (-hopSize / (kBreathStepSeconds * fs));
        for (std::size_t b = 0; b < steps.size(); ++b)
            if (std::norm (steps[b]) > 0.0)
                breathStep[b] += follow * (steps[b] / std::abs (steps[b]) - breathStep[b]);
        for (int h = 1; h < (int) breathLate.size(); ++h)
        {
            int b = 0;
            const double x = betweenBands ((h - 0.5) * f0Hz, b);
            breathLate[(std::size_t) h] = breathLate[(std::size_t) h - 1] + std::arg (breathStep[(std::size_t) b] + x * (breathStep[(std::size_t) b + 1] - breathStep[(std::size_t) b]));
        }
    }
    const double w0 = partialFreq[0], sweep = 0.25 * w.n * std::abs (voice.slope) * w0;
    const int reach = (int) (w0 / 6.0), bins = w.n / 2 + 1;
    std::array<Complex, kBreathBands> sum {};
    std::array<double, kBreathBands> power {};
    std::array<int, kBreathBands> pairs {};
    for (int h = 2, band = 0; h < count && sweep * (h + 0.5) < kStillSweep * w0; ++h)
    {
        const double hz = h * f0Hz;
        while (band < kBreathBands && hz >= kBreathEdges[band + 1])
            ++band;
        const int lower = (int) std::lround ((h - 0.5) * w0), upper = (int) std::lround ((h + 0.5) * w0);
        if (band >= kBreathBands || upper + reach >= bins)
            break;
        if (hz < kBreathEdges[0])
            continue;
        const double off = upper - lower - w0; // -1 .. 1 bins from one fundamental
        Complex lost = w.pairing[(std::size_t) std::lround (std::min (std::abs (off), 1.0) * (double) (w.pairing.size() - 1))];
        if (off < 0.0)
            lost = std::conj (lost);
        Complex z {};
        double p = 0.0;
        for (int ch = 0; ch < (channelsEqual ? 1 : channels); ++ch)
        {
            const Complex* r = channelsEqual ? refResidual.data() : residual[(std::size_t) ch].data();
            for (int j = -reach; j <= reach; ++j)
            {
                z += r[upper + j] * std::conj (r[lower + j]);
                p += 0.5 * (std::norm (r[upper + j]) + std::norm (r[lower + j]));
            }
        }
        // Every pair counts against the harmonics beside it: the loud end of the spectrum must not decide alone.
        const double level = std::exp (-2.0 * harmonicLog[(std::size_t) h - 1]), advance = voice.turn + 0.5 * (pulsePhase (h + 1.0, f0Hz) - pulsePhase (h - 1.0, f0Hz));
        sum[(std::size_t) band] += level * z * std::conj (lost) * std::polar (1.0, -advance);
        power[(std::size_t) band] += level * p * std::norm (lost);
        ++pairs[(std::size_t) band];
    }
    const double follow = 1.0 - std::exp (-hopSize / (kBreathSeconds * fs));
    for (std::size_t b = 0; b < breathIndex.size(); ++b)
        if (pairs[b] >= 2 && power[b] > 0.0)
            breathIndex[b] += follow * std::min (1.0, pairs[b] / 6.0) * (sum[b] / power[b] - breathIndex[b]);
}

void SpectralShifter::describeTract (int count, int channels, double f0Hz) noexcept
{
    if (! rebuild)
        return;
    // 1. Levels. Harmonics in a deep notch count at most 30 dB below their neighbours: the cubic would overshoot.
    double top = -1.0e300;
    for (int h = 0; h < count; ++h)
    {
        double power = std::norm (refAmplitude[(std::size_t) h]);
        if (! channelsEqual)
        {
            power = 0.0;
            for (int ch = 0; ch < channels; ++ch)
                power += std::norm (amplitude[(std::size_t) ch][(std::size_t) h]);
            power /= channels;
        }
        harmonicLog[(std::size_t) h] = 0.5 * std::log (power + 1.0e-30);
        top = std::max (top, harmonicLog[(std::size_t) h]);
    }
    // Alternating periods: the odd harmonics lie below the even ones by an amount that changes slowly with frequency
    // and is not the tract's. Distance from the middle of the neighbours, averaged over seven odd harmonics; small
    // distances are taken for the shape of the spectrum.
    {
        std::array<double, kMaxPartials> distance {};
        for (int h = 3; h < count; h += 2)
            distance[(std::size_t) h - 1] = harmonicLog[(std::size_t) h - 1] - 0.5 * (harmonicLog[(std::size_t) h - 2] + harmonicLog[(std::size_t) h]);
        // Alternation is there in every odd harmonic, a formant moves one down and the next one up: Student's t of the
        // distances up to 4.5 kHz, where the neighbours are within 40 dB of the strongest harmonic.
        if (! voice.lowered)
        {
            double sum = 0.0, square = 0.0, evidence = 0.0, sure = 0.0;
            int n = 0;
            for (int h = 3; h < count && h * f0Hz < 4500.0; h += 2)
                if (0.5 * (harmonicLog[(std::size_t) h - 2] + harmonicLog[(std::size_t) h]) > top - 40.0 / kNeper)
                {
                    const double v = std::max (distance[(std::size_t) h - 1], -4.0);
                    sum += v;
                    square += v * v;
                    ++n;
                    // Displaced pulses alternate less and less towards high frequencies: the best stretch from the
                    // bottom counts.
                    if (n >= kLeastOdd)
                    {
                        const double mean = sum / n, variance = std::max (0.0, square / n - mean * mean) * n / (n - 1) + 0.01;
                        const double here = smoothstep (-mean / std::sqrt (variance / n), kAlikeFrom, kAlikeTo)
                                            * (1.0 - smoothstep (std::sqrt (variance) * kNeper, kAlikeSpread - 2.0, kAlikeSpread + 2.0));
                        evidence = std::max (evidence, here);
                        sure = std::max (sure, here * smoothstep (-mean * kNeper, kDeepFrom, kDeepTo));
                    }
                }
            // Eased in from frame to frame, except deep alternation, which is no accident of one frame.
            voice.evidence = voice.leanValid && ! voice.newGrid ? std::max (voice.evidence + 0.3 * (evidence - voice.evidence), sure) : evidence;
        }
        else
            voice.evidence = 1.0;
        voice.alternates = false;
        for (int h = 1; h <= count; h += 2)
        {
            double sum = 0.0, share = 0.0;
            for (int j = -3; j <= 3; ++j)
            {
                const int q = h + 2 * j;
                if (q >= 3 && q < count)
                {
                    const double g = 4 - std::abs (j), v = std::max (distance[(std::size_t) q - 1], -4.0);
                    sum += g * v;
                    share += g;
                }
            }
            const double mean = share > 0.0 ? sum / share : 0.0;
            const double target = voice.evidence * std::min (0.0, mean) * smoothstep (-mean * kNeper, kAlternateFrom, kAlternateTo);
            auto& level = voice.oddLevel[(std::size_t) h - 1];
            // Eased in from frame to frame, except on a new grid: there the odd harmonics of the old one are gone, and
            // easing the alternation in from nothing let the new odd harmonics through at full level for two or three
            // frames, enough for the old pitch to come back (vocal fry an octave up: the series 25-30 dB down came out
            // 13 dB down in the first frame). Large changes on the same grid are followed at once for the same reason.
            level = voice.leanValid && ! voice.newGrid ? level + (0.5 + 0.5 * smoothstep (std::abs (target - level) * kNeper, kJumpFrom, kJumpTo)) * (target - level)
                                                       : target;
            voice.alternates = voice.alternates || level < -0.4;
            harmonicLog[(std::size_t) h - 1] -= level;
        }
        voice.newGrid = false;
        // The depth is an average over seven odd harmonics. One that is almost absent keeps the rest of its dip, and
        // whatever is rebuilt from it is raised to the envelope with all its surroundings: by up to 26 dB, breath
        // included, which in a vocal fry an octave up sounded at the old pitch. So the rest of the dip is limited.
        if (voice.alternates && count > 1)
            for (int h = 1; h <= count; h += 2)
            {
                if (voice.oddLevel[(std::size_t) h - 1] > -0.4)
                    continue;
                const double below = harmonicLog[(std::size_t) (h > 1 ? h - 2 : h)], above = harmonicLog[(std::size_t) (h < count ? h : h - 2)];
                harmonicLog[(std::size_t) h - 1] = std::max (harmonicLog[(std::size_t) h - 1], 0.5 * (below + above) - kOddDip / kNeper);
            }
        top = -1.0e300;
        for (int h = 0; h < count; ++h)
            top = std::max (top, harmonicLog[(std::size_t) h]);
    }
    double before = harmonicLog[0];
    for (int h = 0; h < count; ++h)
    {
        const double own = harmonicLog[(std::size_t) h], after = h + 1 < count ? harmonicLog[(std::size_t) h + 1] : own;
        harmonicLog[(std::size_t) h] = std::max ({ own, top - 10.4, std::max (before, after) - 3.45 });
        before = own;
    }
    // What the voice model expects between them (VOICE PRINT).
    shapeShare = 0.0;
    if (voiceShare > 0.0)
    {
        if (! voice.leanValid)
            voiceReader.reset(); // another voice, or the same one after a pause
        voiceReader.read (harmonicLog.data(), count, f0Hz, hopSize / fs);
        tractHz = f0Hz;
        shapeShare = voiceShare * voiceReader.trust() * smoothstep (f0Hz, kShapeFrom, kShapeTo);
        double sum = 0.0, heard = 0.0;
        for (int h = 0; h < count; ++h)
        {
            harmonicShape[(std::size_t) h] = voiceReader.at ((h + 1) * f0Hz);
            const double counts = smoothstep (harmonicLog[(std::size_t) h] - top, -6.0, -4.0); // up to 35 .. 52 dB below the strongest
            sum += counts * (harmonicLog[(std::size_t) h] - harmonicShape[(std::size_t) h]);
            heard += counts;
        }
        shapeGain = sum / heard;
    }

    // 2. Its minimum phase, from the folded cepstrum. Renewed every 10.7 ms, as the formant gain, and when a voice starts:
    //    the envelope moves slowly, and what the harmonics have beyond it (step 3) is measured in every frame, so that
    //    at the harmonics the phases come out the same.
    const int bins = (int) tractLog.size(), n = (int) tractCepstrum.size();
    if (! voice.leanValid || (double) (lastCentre - tractCentre) >= kGainSeconds * fs - 0.5 * hopSize)
    {
        tractCentre = lastCentre;
        const double perBin = fs / (n * f0Hz); // harmonics per bin
        for (int k = 0; k < bins; ++k)
            tractSpectrum[(std::size_t) k] = Complex (tractLevel (k * perBin, count), 0.0);
        ffts[(std::size_t) tractOrder].inverse (tractSpectrum.data(), tractCepstrum.data());
        for (int i = 1; i < n / 2; ++i)
        {
            tractCepstrum[(std::size_t) i] *= 2.0;
            tractCepstrum[(std::size_t) (n - i)] = 0.0;
        }
        ffts[(std::size_t) tractOrder].forward (tractCepstrum.data(), tractSpectrum.data());
        for (int k = 0; k < bins; ++k)
            tractMinimumPhase[(std::size_t) k] = tractSpectrum[(std::size_t) k].imag();
    }

    // 3. What is left is mostly a delay: the mean phase step from one harmonic to the next. Followed continuously, so
    //    that the pulses never jump by a period.
    auto minimumAt = [&] (int h) {
        const double g = std::min (h * f0Hz * n / fs, (double) (bins - 1));
        const int k = std::min ((int) g, bins - 2);
        return tractMinimumPhase[(std::size_t) k] + (g - k) * (tractMinimumPhase[(std::size_t) k + 1] - tractMinimumPhase[(std::size_t) k]);
    };
    Complex step {};
    if (! voice.leanValid)
        voice.lean = 0.0;
    for (int pass = 0; pass < 2; ++pass)
    {
        for (int h = 1; h <= count; ++h)
            harmonicExtra[(std::size_t) h - 1] = std::arg (refAmplitude[(std::size_t) h - 1]) - h * voice.turn - minimumAt (h);
        step = {};
        // Alternating periods: the odd harmonics may be turned against the even ones, so steps of two are compared.
        const int stride = voice.alternates && voice.leanValid ? 2 : 1;
        for (int h = 1; h + stride <= count; ++h)
        {
            step += std::exp (harmonicLog[(std::size_t) h - 1] + harmonicLog[(std::size_t) (h + stride) - 1] - 2.0 * top)
                    * std::polar (1.0, harmonicExtra[(std::size_t) (h + stride) - 1] - harmonicExtra[(std::size_t) h - 1] - stride * voice.lean);
        }
        step = std::polar (std::abs (step), std::arg (step) / stride);
        if (voice.leanValid || pass > 0)
            break;
        voice.turn = princarg (voice.turn + std::arg (step) + voice.lean); // a new voice: the reference is its own pulse
        voice.lean = 0.0;
    }
    voice.lean += std::arg (step);
    voice.leanValid = true;
    for (int h = 1; h <= count; ++h)
        harmonicExtra[(std::size_t) h - 1] = princarg (harmonicExtra[(std::size_t) h - 1] - h * voice.lean);
    voice.oddPhase.fill (0.0);
    if (voice.alternates)
    {
        std::array<Complex, kMaxPartials> offset {};
        for (int h = 3; h < count; h += 2)
        {
            const double a = harmonicExtra[(std::size_t) h - 2], middle = a + 0.5 * princarg (harmonicExtra[(std::size_t) h] - a);
            offset[(std::size_t) h - 1] = std::exp (0.5 * (harmonicLog[(std::size_t) h - 1] - top)) * std::polar (1.0, harmonicExtra[(std::size_t) h - 1] - middle);
        }
        for (int h = 1; h <= count; h += 2)
        {
            Complex mean {};
            for (int j = -3; j <= 3; ++j)
                if (h + 2 * j >= 3 && h + 2 * j < count)
                    mean += (4.0 - std::abs (j)) * offset[(std::size_t) (h + 2 * j) - 1];
            voice.oddPhase[(std::size_t) h - 1] = std::norm (mean) > 0.0 ? std::arg (mean) : 0.0;
        }
        for (int h = 1; h <= count; h += 2)
            harmonicExtra[(std::size_t) h - 1] = princarg (harmonicExtra[(std::size_t) h - 1] - voice.oddPhase[(std::size_t) h - 1]);
    }
}

SpectralShifter::OddStats SpectralShifter::oddAgainstEven (int count, double f0Hz) const noexcept
{
    // Distance (dB, at most 35 below) of the odd harmonics from the middle of their neighbours, up to 2.5 kHz, where the
    // neighbours are within 30 dB of the strongest harmonic: mean, spread and the share of those that are there at all
    // (above -20 dB). A voice at its own pitch: mean about 0. A pitch read an octave too low: all of them missing.
    // Alternating periods: all of them lower by a similar amount. A chord on a common period: some fully there, the
    // others missing.
    double top = 0.0;
    for (int h = 1; h <= std::min (count, 24); ++h)
        top = std::max (top, std::norm (refAmplitude[(std::size_t) h - 1]));
    double sum = 0.0, square = 0.0;
    int n = 0, there = 0;
    for (int h = 3; h < std::min (count, 24) && (h * f0Hz < 2500.0 || h <= 5); h += 2)
    {
        const double near2 = std::sqrt (std::norm (refAmplitude[(std::size_t) h - 2]) * std::norm (refAmplitude[(std::size_t) h]));
        if (near2 < 1.0e-3 * top)
            continue;
        const double d = std::max (-35.0, 10.0 * std::log10 ((std::norm (refAmplitude[(std::size_t) h - 1]) + 1.0e-30) / (near2 + 1.0e-30)));
        sum += d;
        square += d * d;
        there += d > -20.0 ? 1 : 0;
        ++n;
    }
    OddStats o;
    if (n >= 2)
    {
        o.mean = sum / n;
        o.spread = std::sqrt (std::max (0.0, square / n - o.mean * o.mean));
        o.present = (double) there / n;
    }
    return o;
}

double SpectralShifter::middleAgainstHarmonics (const WindowSet& w, int count, double f0Hz) const noexcept
{
    // The same for the partials half-way between the harmonics, read from what the fit left. Most of the places must
    // be taken: another note has only some of its partials there.
    const double w0 = partialFreq[0];
    double top = 0.0;
    for (int h = 1; h <= std::min (count, 24); ++h)
        top = std::max (top, std::norm (refAmplitude[(std::size_t) h - 1]));
    double sum = 0.0;
    std::array<double, 24> each {};
    int n = 0;
    for (int h = 1; h < std::min (count, 24) && (h * f0Hz < 2500.0 || h <= 3); ++h)
    {
        const double near2 = std::max (std::norm (refAmplitude[(std::size_t) h - 1]), std::norm (refAmplitude[(std::size_t) h]));
        if (near2 < 1.0e-3 * top)
            continue;
        const double at = (h + 0.5) * w0, reach = std::max (0.75, 0.1 * w0);
        double peak = 0.0;
        for (int k = (int) std::ceil (at - reach); k <= (int) (at + reach); ++k)
            peak = std::max (peak, std::norm (refResidual[(std::size_t) k]));
        each[(std::size_t) n] = 10.0 * std::log10 ((peak / (w.sum * w.sum) + 1.0e-30) / (near2 + 1.0e-30));
        sum += each[(std::size_t) n++];
    }
    if (n < 2)
        return -100.0;
    int taken = 0;
    for (int i = 0; i < n; ++i)
        taken += each[(std::size_t) i] > sum / n - 8.0 ? 1 : 0;
    return taken * 10 >= n * 7 ? sum / n : -100.0;
}

double SpectralShifter::alternationAt (long long c, double period, int channels) const noexcept
{
    // Share of the energy that changes sign from one period to the next: x (n + T) = even - odd, x (n + 2 T) = even +
    // odd, so half the difference of the two normalised distances is odd / (even + odd); noise cancels out of it.
    const int length = (int) (2.0 * period), whole = (int) period;
    const double part = period - whole;
    const int twice = (int) (2.0 * period);
    const double rest = 2.0 * period - twice;
    const long long first = std::min (c - (long long) (2.0 * period), t - 1 - twice - length);
    if (first < 0 || t - first > ringMask - 2)
        return 0.0;
    auto read = [&] (long long n) {
        double x = 0.0;
        for (int ch = 0; ch < channels; ++ch)
            x += ring[(std::size_t) ch][(std::size_t) (n & ringMask)];
        return x;
    };
    double d1 = 0.0, d2 = 0.0, e0 = 1.0e-12, e1 = 0.0, e2 = 0.0;
    for (int i = 0; i < length; ++i)
    {
        const long long n = first + i;
        const double x = read (n), a = read (n + whole), b = read (n + twice);
        const double y = a + part * (read (n + whole + 1) - a), z = b + rest * (read (n + twice + 1) - b);
        d1 += (x - y) * (x - y);
        d2 += (x - z) * (x - z);
        e0 += x * x;
        e1 += y * y;
        e2 += z * z;
    }
    return 0.5 * (d1 / (e0 + e1) - d2 / (e0 + e2));
}

void SpectralShifter::changeOctave (double factor) noexcept
{
    // The grid of the next frame: every phase per harmonic scales with it. Rotation and turn are known modulo 4 pi.
    voice.hz *= factor;
    voice.reference *= factor;
    voice.previousReference *= factor;
    voice.rotation = 2.0 * princarg (0.5 * factor * voice.rotation);
    voice.turn = 2.0 * princarg (0.5 * factor * voice.turn);
    voice.lean *= factor;
    voice.oddLevel.fill (0.0);
    voice.oddPhase.fill (0.0);
    voice.alternates = false;
    voice.lowered = factor < 1.0;
    voice.newGrid = true;
    voice.count = 0; // no phase advance to measure in the next frame
    voice.weakOdd = voice.strongMiddle = voice.sameAgain = voice.betweenFrames = 0;
    voice.deviation.fill (0.0);
    voice.deviationWeight = voice.inharmonicity = 0.0;
    voice.meanCents = voice.spreadCents2 = 0.0;
}

void SpectralShifter::rebuildVoice (const WindowSet& w, int channels, double ratio, int count, double f0Hz, bool gated, double still) noexcept
{
    // Every output harmonic is built from what the input has at the same place of the envelope: level and phase of the
    // tract between the two nearest harmonics, and the surroundings (modulation, noise) of the nearest one. Moving
    // harmonic m to r m f0 and correcting its level fails for large shifts: an octave down, 3 kHz would come from the
    // 6 kHz of the input, 40-60 dB weaker in a voice.
    const int bins = w.n / 2 + 1;
    const double w0 = partialFreq[0], step = ratio * w0, toMain = (double) (mainBins - 1) / (bins - 1);
    const double noiseGain = w.incoherent * std::sqrt (0.25 * lay.overlap); // frames that do not add up coherently
    const double fillGain = (lay.span >= kLongFrameSeconds * fs ? kFillLevel : 1.0) * noiseGain;
    const int gaps = (int) ((bins - 1) / w0);
    // Fresh phases where coherent ones go wrong, in frames long enough to keep them within the band of a harmonic (the
    // 10.7 ms frames of Low Latency would spread them between the harmonics):
    //  - the share of a harmonic that is noise, on large downward shifts: there the output's harmonics, twice as dense,
    //    are built from the same noisy input harmonic, and rebuilt whole with the phases of the tract they come out as
    //    sharp pulses (clicks) that the input does not have;
    //  - the noise between the harmonics on moderate downward shifts: copied with the turn of the nearest harmonic it does
    //    not add up from one frame to the next, and eight overlapping frames take 1.7 dB of breath off it at -5 (four
    //    took none). Not on large ones, where the share above takes over: there fresh phases between the harmonics too
    //    brought high-band bursts back (clicks an octave down, belt 1 -> 5).
    //    Upward, where the gaps are filled with fresh phases already, the noise next to a harmonic keeps its own: fresh
    //    phases there would move the harmonic's level from frame to frame.
    const bool longFrames = lay.span >= kLongFrameSeconds * fs;
    const double freshShare = longFrames ? 1.0 - smoothstep (ratio, kFreshFromRatio, kFreshToRatio) : 0.0;
    const bool freshGaps = longFrames && ratio < 1.0 && ratio >= kFreshNoiseFromRatio;
    // In a lip trill every harmonic moves whole, with its sidebands, as a region that turns with the fundamental
    // (the level still comes from the envelope): a carrier rebuilt from the fit would take the phase that the
    // sidebands lend it, and its pitch with it.
    const bool whole = trillWaves >= kTrillWaves && ! gated;

    // BREATH PULSE. The breath of a voice is noise that swells with every period; copied into the gaps with fresh phases it is a
    // steady hiss. So the noise between the harmonics is drawn anew with the magnitudes it has now: every bin a random phase,
    // correlated with the bins one new fundamental away as the breath of the input is with itself one old fundamental away. In
    // time that is noise times 1 + 2 Re (b e^{j phi}), phi the phase of the new pulses. Noise that is copied with the turn of its
    // harmonic (large shifts down, short frames downwards) swells already, measured on recordings as much as in the input.
    const bool pulsing = breathShare > 0.0 && ! gated && ! whole && gaps > 1 && (freshGaps || ratio > 1.0);
    const double stays = pulsing ? std::cos (0.5 * kPi * breathShare) : 1.0, swells = pulsing ? std::sin (0.5 * kPi * breathShare) : 0.0;
    const int drawn = w.n / 2 - 1; // mask of freshNoise
    if (pulsing)
    {
        listenToBreath (w, channels, count, f0Hz);
        unsigned seed = (unsigned) (lastCentre / hopSize) * 2654435761u;
        for (int k = 0; k <= drawn; ++k)
        {
            unsigned hash = seed ^ (unsigned) (k + 104729) * 40503u;
            hash ^= hash >> 15;
            hash *= 2246822519u;
            hash ^= hash >> 13;
            freshNoise[(std::size_t) k] = phasors[(std::size_t) ((hash >> 7) & 1023u)];
        }
    }
    const auto swellAt = [&] (double hz) { // b at a frequency, from the index c = 2 b / (1 + 2 b^2)
        int i = 0;
        const double x = betweenBands (hz, i);
        const Complex c = breathIndex[(std::size_t) i] + x * (breathIndex[(std::size_t) i + 1] - breathIndex[(std::size_t) i]);
        const double size = std::abs (c), index = std::min (kBreathMost, kBreathLost * size);
        return size > 1.0e-6 ? c / size * ((1.0 - std::sqrt (std::max (0.0, 1.0 - 2.0 * index * index))) / (2.0 * index)) : Complex {};
    };
    // Phase of the new pulses at any bin, read at u harmonics of the input: from one new harmonic to the next it advances by
    // the phase of the new fundamental, and evenly in between (a jump half-way would undo the swell just where breath is heard).
    const double advance = princarg (voice.rotation + voice.turn);
    const auto pulseAt = [&] (double bin, double u) {
        const double phase = bin / step * advance + pulsePhase (u, f0Hz);
        return phasors[(std::size_t) ((long long) std::floor (phase * (double) phasors.size() / kTwoPi) & (long long) (phasors.size() - 1))];
    };
    const int whole0 = (int) step;
    const double part0 = step - whole0, power0 = (1.0 - part0) * (1.0 - part0) + part0 * part0;
    const auto breathOf = [&] (int k, Complex b) { // unit noise at bin k
        const auto at = [&] (int i) { return freshNoise[(std::size_t) (i & drawn)]; };
        const Complex below = (1.0 - part0) * at (k - whole0) + part0 * at (k - whole0 - 1), above = (1.0 - part0) * at (k + whole0) + part0 * at (k + whole0 + 1);
        return (at (k) + b * below + std::conj (b) * above) / std::sqrt (1.0 + 2.0 * std::norm (b) * power0);
    };

    // Held on a note: how much of each harmonic of the voice its own movement within the frame has spread into the bins
    // around it (above the noise), as a gain in natural log. A shifted voice takes that along as the modulation of the
    // harmonic; a held one must not move, so the harmonic gets the energy back instead: vibrato of 110 cents took 7 dB off
    // it above 3 kHz.
    if (still > 0.0)
        for (int h = 1; h <= std::min (count, (int) harmonicSpread.size() - 1); ++h)
        {
            const int lo = std::max (0, (int) std::ceil ((h - 0.5) * w0)), hi = std::min (bins - 1, (int) ((h + 0.5) * w0));
            double spread = 0.0, line = 1.0e-30, least = 1.0e300;
            for (int ch = 0; ch < (channelsEqual ? 1 : channels) && ! gated; ++ch)
            {
                const Complex* r = channelsEqual ? refResidual.data() : residual[(std::size_t) ch].data();
                for (int k = lo; k <= hi; ++k)
                    spread += std::norm (r[k]);
                for (const double middle : { h - 0.5, h + 0.5 })
                {
                    const int k = std::clamp ((int) std::lround (middle * w0), 1, bins - 2);
                    least = std::min (least, (std::norm (r[k - 1]) + std::norm (r[k]) + std::norm (r[k + 1])) / 3.0);
                }
                line += std::norm ((channelsEqual ? refAmplitude.data() : amplitude[(std::size_t) ch].data())[h - 1]) * lobeEnergy[(std::size_t) h - 1];
            }
            harmonicSpread[(std::size_t) h] = gated ? 0.0 : std::min (1.5, 0.5 * std::log1p (std::max (0.0, spread - least * (hi - lo + 1) * (channelsEqual ? 1 : channels)) / line));
        }
    const auto spreadAt = [&] (double u) {
        const double x = std::clamp (u, 1.0, (double) std::min (count, (int) harmonicSpread.size() - 1));
        const int i = std::min ((int) x, std::max (1, std::min (count, (int) harmonicSpread.size() - 1) - 1));
        const double b = harmonicSpread[(std::size_t) std::min (i + 1, std::min (count, (int) harmonicSpread.size() - 1))];
        return harmonicSpread[(std::size_t) i] + (x - i) * (b - harmonicSpread[(std::size_t) i]);
    };

    // 1. What does not depend on the channel, worked out once: per output harmonic the input harmonic it is read
    //    around, its value and its bins; per bin where it is read, whether it is noise, and the fresh phase of a filled gap.
    int made = 0;
    for (int m = 0; m < (int) rebuildValue.size(); ++m)
    {
        // Output bins nearest to harmonic m, read around harmonic h of the input.
        const int lo = m == 0 ? 0 : (int) std::ceil ((m - 0.5) * step), hi = std::min (bins - 1, (int) std::ceil ((m + 0.5) * step) - 1);
        if (lo >= bins)
            break;
        const double target = m * step, u = m == 0 ? 0.0 : onMainGrid (formantMap, target * toMain) / (w0 * toMain);
        int h = (int) std::lround (u);
        if (voice.alternates && m > 0 && ((h ^ m) & 1) != 0)
            h += u > h || h < 2 ? 1 : -1; // from the same series: the other one has another level
        const double tone = onMainGrid (formantTone, target * toMain);
        Complex c (std::exp (tone), 0.0), around = c;
        if (m > 0 && h > 0)
        {
            const double level = h <= count ? tractLevel (u, count) - harmonicLog[(std::size_t) h - 1] : 0.0;
            // The alternation belongs to the source: harmonic m has that of harmonic m of the input.
            const double odd = at (voice.oddLevel, m, count) - at (voice.oddLevel, h, count), turn = at (voice.oddPhase, m, count) - at (voice.oddPhase, h, count);
            c = std::polar (std::exp (std::min (level + odd, 3.0) + tone),
                            whole ? m * voice.rotation + (m - h) * voice.turn
                                  : m * voice.rotation + (m - h) * voice.turn + turn + tractPhase (u, count, f0Hz) - tractPhase (h, count, f0Hz));
            around = c;
            // Only the harmonic is brought to the level it has on the note. Where the pitch was misread for a moment its
            // line is almost empty and the gain large, while what lies around it holds the energy: raised as much, it
            // came out seven times too loud.
            if (still > 0.0 && h <= count)
                c *= std::exp (std::min (level + odd + still * spreadAt (u), 3.0) - std::min (level + odd, 3.0));
            if (still > 0.0 && ! whole && h <= count && m < (int) heldLevel.size())
            {
                const double own = std::min (level + odd + still * spreadAt (u), 3.0) + harmonicLog[(std::size_t) h - 1], phase = tractPhase (u, count, f0Hz) + at (voice.oddPhase, m, count);
                auto& meanLevel = heldLevel[(std::size_t) m];
                auto& meanPhase = heldPhase[(std::size_t) m];
                const double follow = m < voice.heldCount ? voice.heldFollow : 1.0; // one that was not there starts as read
                meanLevel += follow * (own - meanLevel);
                meanPhase = princarg (meanPhase + follow * princarg (phase - meanPhase));
                c *= std::polar (std::exp (still * std::clamp (meanLevel - own, -3.0, 3.0)), still * princarg (meanPhase - phase));
            }
        }
        const int shift = (int) std::lround (target - h * w0);
        const Complex swell = pulsing && m > 0 ? swellAt (target * fs / w.n) : Complex {};
        for (int k = lo; k <= hi; ++k)
        {
            // Up to a quarter of the spacing from harmonic h (half of it in a lip trill): its own modulation. Farther
            // away: noise only. Beyond half-way (upward shifts leave gaps) the middle of the gap is read back and forth,
            // which keeps away from the neighbour, whose modulation would sound at the old pitch.
            auto& r = rebuildRead[(std::size_t) k];
            r.from = -1;
            r.swells = false;
            double d = k - shift - h * w0;
            const double side = d < 0.0 ? -1.0 : 1.0, far = std::abs (d) / w0;
            r.noise = std::abs (d) > (trillWaves >= kTrillWaves ? kTrillModulation : kOwnModulation) * w0;
            r.fill = false;
            int from = k - shift;
            if (std::abs (d) > 0.5 * w0)
            {
                if (gated)
                    continue;
                const double beyond = std::fmod (std::abs (d) - 0.5 * w0, 0.5 * w0);
                d = side * (0.5 * w0 + (beyond < 0.25 * w0 ? beyond : 0.5 * w0 - beyond));
                from = (int) std::lround (h * w0 + d);
                r.fill = true;
            }
            if (from < 0 || from >= bins)
                continue;
            r.from = from;
            r.turned = r.fill || (r.noise && freshGaps && ! gated);
            r.swells = pulsing && m > 0 && (r.noise || r.fill); // closer to a harmonic its own modulation cannot be told from breath
            if (r.swells)
                r.swell = pulseAt (k, onMainGrid (formantMap, k * toMain) / (w0 * toMain)) * breathOf (k, swell) * noiseGain;
            if (r.turned)
            {
                // Breath read back in a gap: in its own place it pulses with the old periods, so it gets a fresh phase
                // in every frame (the same for every channel). Frames that do not add up coherently overlap with
                // half the power per doubling of the overlap: the gain makes that up.
                unsigned hash = (unsigned) (lastCentre / hopSize) * 2654435761u ^ (unsigned) k * 40503u;
                hash ^= hash >> 15;
                hash *= 2246822519u;
                hash ^= hash >> 13;
                const double low = (1.0 - kFillMiddle) * (1.0 - smoothstep (k * fs / w.n, kFillFadeHz, kFillWholeHz));
                const double amount = (1.0 - low * clamp01 ((far - kFillNear) / (kFillFar - kFillNear))) * (whole ? kTrillFill : 1.0);
                r.turn = std::polar (r.fill ? amount * fillGain : noiseGain, kTwoPi * (double) (hash >> 8) / 16777216.0);
                if (r.swells && r.fill)
                    r.swell *= amount * fillGain / noiseGain;
            }
        }
        auto& e = rebuildValue[(std::size_t) m];
        e.c = c;
        e.around = around;
        e.size = pulsing ? std::abs (around) : 0.0;
        e.lo = lo;
        e.hi = hi;
        e.h = h;
        e.target = target;
        e.partial = ! gated && ! whole && m > 0 && h > 0 && h <= count && target < bins - 1;
        if (e.partial && gaps > 1 && freshShare > 0.0)
        {
            unsigned hash = (unsigned) (lastCentre / hopSize) * 2654435761u ^ (unsigned) (m + 7919) * 40503u;
            hash ^= hash >> 15;
            hash *= 2246822519u;
            hash ^= hash >> 13;
            e.turn = std::polar (1.0, kTwoPi * (double) (hash >> 8) / 16777216.0);
        }
        made = m + 1;
    }
    voice.heldCount = still > 0.0 && ! whole ? made : 0;
    if (! (still > 0.0) || gated)
        voice.heldGaps = 0;

    // 2. Per channel.
    for (int ch = 0; ch < (channelsEqual ? 1 : channels); ++ch)
    {
        auto& o = output[(std::size_t) ch];
        std::fill (o.begin(), o.begin() + bins, Complex {});
        const Complex* source = spectrum[(std::size_t) ch].data();
        const Complex* a = channelsEqual ? refAmplitude.data() : amplitude[(std::size_t) ch].data();
        if (! gated)
        {
            source = channelsEqual ? refResidual.data() : residual[(std::size_t) ch].data();
            // Noise half-way between the harmonics: the middle third of every gap.
            for (int g = 0; g < gaps; ++g)
            {
                int lo = (int) std::ceil ((g + 1.0 / 3.0) * w0), hi = (int) ((g + 2.0 / 3.0) * w0);
                if (lo > hi)
                    lo = hi = (int) std::lround ((g + 0.5) * w0);
                double power = 0.0;
                for (int k = lo; k <= std::min (hi, bins - 1); ++k)
                    power += std::norm (source[k]);
                gapFloor[(std::size_t) g] = power / (hi - lo + 1);
            }
            // Where vibrato sweeps a harmonic across much of the gap, the middle holds the harmonic, not noise: there the
            // noise is read as the share of the harmonics' level found in the gaps below, where they keep still. A lip
            // trill sweeps them back and forth within a frame: its slope is held at zero, its sweep is not.
            {
                const double sweepPerHarmonic = std::max (0.25 * w.n * std::abs (voice.slope), whole ? kTrillSweep : 0.0) * w0;
                double share = -1.0;
                for (int g = 0; g < gaps; ++g)
                {
                    const double level = 0.5 * (g > 0 && g <= count ? std::norm (a[g - 1]) : 0.0) + 0.5 * (g < count ? std::norm (a[g]) : 0.0);
                    const double harmonics = level * w.sum * w.sum + 1.0e-30;
                    if (sweepPerHarmonic * (g + 0.5) < kStillSweep * w0)
                        share = share < 0.0 ? gapFloor[(std::size_t) g] / harmonics : share + 0.3 * (gapFloor[(std::size_t) g] / harmonics - share);
                    else if (share >= 0.0 && g < count)
                        gapFloor[(std::size_t) g] = std::min (gapFloor[(std::size_t) g], share * harmonics);
                }
            }
            // A strong harmonic with vibrato spills into the gaps on both sides: peaks narrower than three gaps are
            // not noise (opening: running minimum, then running maximum, over three gaps).
            for (const bool lowest : { true, false })
            {
                double last = gaps > 0 ? gapFloor[0] : 0.0;
                for (int g = 0; g < gaps; ++g)
                {
                    const double own = gapFloor[(std::size_t) g], next = g + 1 < gaps ? gapFloor[(std::size_t) g + 1] : own;
                    gapFloor[(std::size_t) g] = lowest ? std::min ({ last, own, next }) : std::max ({ last, own, next });
                    last = own;
                }
            }
            // Held on a note nothing of the voice's movement may be left, and vibrato fills the gaps of the high harmonics
            // with it. It stands still at its turning points, ten times a second or more: the noise is what was found in
            // the gap, against the harmonics beside it, at the stillest moment lately.
            if (still > 0.0)
            {
                auto& lowest = heldFloor[(std::size_t) ch];
                const double rise = std::exp (hopSize / (kHeldFloorSeconds * fs));
                const auto powerOf = [&] (int h) { return h < 1 || h > count ? 0.0 : std::norm (a[h - 1]) * std::exp (2.0 * harmonicSpread[(std::size_t) std::min (h, (int) harmonicSpread.size() - 1)]); };
                for (int g = 0; g < std::min (gaps, count); ++g)
                {
                    const double harmonics = 0.5 * (powerOf (g) + powerOf (g + 1)) * w.sum * w.sum + 1.0e-30, now = gapFloor[(std::size_t) g] / harmonics;
                    auto& least = lowest[(std::size_t) g];
                    least = g < voice.heldGaps ? std::min (now, least * rise) : now;
                    gapFloor[(std::size_t) g] += still * (least * harmonics - gapFloor[(std::size_t) g]);
                }
            }
        }
        if (whole)
            source = spectrum[(std::size_t) ch].data();
        for (int m = 0; m < made; ++m)
        {
            const auto& e = rebuildValue[(std::size_t) m];
            const Complex c = e.c, around = e.around;
            for (int k = e.lo; k <= e.hi; ++k)
            {
                const auto& r = rebuildRead[(std::size_t) k];
                if (r.from < 0)
                    continue;
                Complex v = source[r.from];
                // Close to a harmonic the residual is its modulation: how the voice's own pitch moves within the frame.
                // A voice held on a note must not move: there it counts as noise too, by the share it is held.
                if ((r.noise || still > 0.0) && ! gated && gaps > 0)
                {
                    const double at = std::clamp (r.from / w0 - 0.5, 0.0, (double) (gaps - 1));
                    const int g = std::min ((int) at, std::max (0, gaps - 2));
                    const double floor = gapFloor[(std::size_t) g] + (at - g) * (gapFloor[(std::size_t) std::min (g + 1, gaps - 1)] - gapFloor[(std::size_t) g]);
                    const double power = std::norm (v);
                    if (power > kNoiseCeiling * floor)
                    {
                        const double limit = std::sqrt (kNoiseCeiling * floor / power);
                        v *= r.noise ? limit : 1.0 + still * (limit - 1.0);
                    }
                }
                if (r.swells)
                {
                    // Channels keep their differences in level and phase: the noise takes the phase of a bin against that of
                    // their sum.
                    Complex own = std::abs (v);
                    if (! channelsEqual)
                    {
                        const Complex both = residual[0][(std::size_t) r.from] + residual[1][(std::size_t) r.from];
                        own = v * std::conj (both) / (std::abs (both) + 1.0e-30);
                    }
                    o[(std::size_t) k] += stays * (r.turned ? v * r.turn : v) * around + swells * e.size * own * r.swell;
                    continue;
                }
                if (r.turned)
                    v *= r.turn;
                o[(std::size_t) k] += v * around;
            }
            if (e.partial)
            {
                // What of a harmonic is noise (breath in the high band, the irregular periods of a rough voice) stays
                // noise on large downward shifts: its power against the noise around it, as in spectral subtraction, is
                // rebuilt with a fresh phase in every frame (see freshShare above). The floor is corrected as for the fill:
                // read low, it left the high harmonics too coherent, and the sparser pulses an octave down too sharp
                // (clicks of the recordings an octave down, default 10 -> 4, phase vocoder High Quality 6 -> 2).
                const int h = e.h;
                Complex part = a[h - 1] * c;
                if (gaps > 1 && freshShare > 0.0)
                {
                    const double floor = 0.5 * (gapFloor[(std::size_t) std::min (h - 1, gaps - 1)] + gapFloor[(std::size_t) std::min (h, gaps - 1)]);
                    const double coherent = std::sqrt (std::max (0.0, 1.0 - freshShare * kFloorPower * floor / (std::norm (a[h - 1]) * w.sum * w.sum + 1.0e-30)));
                    if (coherent < 1.0)
                        part *= coherent + std::sqrt (1.0 - coherent * coherent) * noiseGain * e.turn;
                }
                addPartial (w, e.target, part, o.data(), bins);
            }
        }
    }
    if (still > 0.0 && ! gated)
        voice.heldGaps = std::min (gaps, count);
}

void SpectralShifter::translate (const Complex* from, Complex* to, int lo, int hi, int shift, double angle, const double* g, int bins) noexcept
{
    // Region [lo, hi] moved by an integer number of bins, rotated, with a gain per target bin.
    const int a = std::max (lo, -shift), b = std::min (hi, bins - 1 - shift);
    const double fr = std::cos (angle), fi = std::sin (angle);
    if (g != nullptr)
    {
        for (int k = a; k <= b; ++k)
        {
            const double x = from[k].real() * g[k + shift], y = from[k].imag() * g[k + shift];
            to[k + shift] += Complex (x * fr - y * fi, x * fi + y * fr);
        }
        return;
    }
    for (int k = a; k <= b; ++k)
    {
        const double x = from[k].real(), y = from[k].imag();
        to[k + shift] += Complex (x * fr - y * fi, x * fi + y * fr);
    }
}

//==================================================================================================
int SpectralShifter::chooseOrder (int channels, long long c, long long room) noexcept
{
    // The longest analysis that keeps the spectrum concentrated: C_N = sum |S|^4 / (sum |S|^2)^2 stays
    // the same for steady partials when N doubles, falls to a half for noise and in between for
    // vibrato. Read every fourth generic frame, on the mean of 60 Hz - 1 kHz and 1 - 4 kHz, for the
    // lengths that fit behind the last onset, and smoothed over about 0.15 s (beating partials move a
    // single reading by +-0.25).
    int fits = lay.minOrder;
    while (fits < lay.maxOrder && bank->windows[(std::size_t) fits + 1].past <= room)
        ++fits;
    if (concentrationRoom > room)
        measuredOrder = lay.minOrder; // a new onset since the last reading
    concentrationRoom = room;
    if (fits > lay.minOrder && (++orderAge >= 4 || fits > measuredOrder))
    {
        orderAge = 0;
        const double inv = 1.0 / channels;
        double base = 0.0;
        bool audible = true;
        for (int o = lay.minOrder; o <= fits && audible; ++o)
        {
            const auto& w = bank->windows[(std::size_t) o];
            const int n = w.n, mask = n - 1;
            for (int i = 0; i < n; ++i)
            {
                double x = 0.0;
                for (int ch = 0; ch < channels; ++ch)
                    x += ring[(std::size_t) ch][(std::size_t) ((c - w.past + i) & ringMask)];
                timeBuffer[(std::size_t) ((i - w.past) & mask)] = x * inv * w.analysis[(std::size_t) i];
            }
            ffts[(std::size_t) o].forward (timeBuffer.data(), refResidual.data());
            double score = 0.0, energy = 0.0;
            const double edges[3] = { 60.0, 1000.0, 4000.0 };
            for (int b = 0; b < 2; ++b)
            {
                double s2 = 0.0, s4 = 0.0;
                for (int k = (int) (edges[b] * n / fs); k < std::min (n / 2, (int) (edges[b + 1] * n / fs)); ++k)
                {
                    const double p = std::norm (refResidual[(std::size_t) k]);
                    s2 += p;
                    s4 += p * p;
                }
                score += 0.5 * std::log2 (std::max (s4, 1.0e-60) / std::max (s2 * s2, 1.0e-60));
                energy += s2;
            }
            audible = energy > 1.0e-9;
            if (o == lay.minOrder)
                base = score;
            auto& smooth = concentration[(std::size_t) o];
            smooth = o <= measuredOrder ? smooth + 0.25 * (score - base - smooth) : score - base;
        }
        if (audible)
        {
            measuredOrder = fits;
            int best = lay.minOrder;
            double tonal = -10.0;
            for (int o = lay.minOrder + 1; o <= fits; ++o)
            {
                const double doublings = o - lay.minOrder;
                const double slack = o <= genericOrder ? 0.06 : -0.06;
                const double step = concentration[(std::size_t) o] - (o > lay.minOrder + 1 ? concentration[(std::size_t) o - 1] : 0.0);
                if (concentration[(std::size_t) o] > -(kLossPerDoubling + slack) * doublings && step > -(kLossLastDoubling + slack))
                    best = o;
                tonal = std::max (tonal, concentration[(std::size_t) o] / doublings);
            }
            genericOrder = best;
            polyTonal += 0.3 * (smoothstep (tonal, -2.0 * kLossPerDoubling, -kLossPerDoubling) - polyTonal);
        }
    }
    return std::min (genericOrder, fits);
}

void SpectralShifter::genericFrame (int channels, double ratio, double harmonicHz, bool gated, bool fresh) noexcept
{
    const auto& w = bank->windows[(std::size_t) specOrder];
    const int bins = w.n / 2 + 1;
    const double hop = frameHop, binHz = fs / w.n, omega = kTwoPi * hop / w.n;
    const double* m = refMagnitude.data();
    const int outChannels = channelsEqual ? 1 : channels;
    double top = 0.0;
    for (int k = 0; k < bins; ++k)
        top = std::max (top, m[k]);
    if (top < 1.0e-9)
    {
        for (int ch = 0; ch < outChannels; ++ch)
            std::fill (output[(std::size_t) ch].begin(), output[(std::size_t) ch].begin() + bins, Complex {});
        trackCount = 0;
        return;
    }

    // 1. Peaks (maxima over +-2 bins) and regions of influence (borders at the minima between them).
    peakCount = 0;
    const double floor = kPeakFloor * top;
    for (int k = 2; k < bins - 2 && peakCount < kMaxTracks; ++k)
    {
        const double v = m[k];
        if (v > floor && v > m[k - 1] && v >= m[k + 1] && v > m[k - 2] && v >= m[k + 2])
        {
            auto& p = peaks[(std::size_t) peakCount++];
            p = {};
            p.bin = k;
            const double a = std::log (m[k - 1] + 1.0e-30), b = std::log (v), d = std::log (m[k + 1] + 1.0e-30), den = a - 2.0 * b + d;
            p.w = k + (den < 0.0 ? std::clamp (0.5 * (a - d) / den, -0.5, 0.5) : 0.0);
        }
    }
    if (peakCount == 0)
    {
        peaks[0] = {};
        peaks[0].bin = (int) (std::max_element (m, m + bins) - m);
        peaks[0].w = peaks[0].bin;
        peakCount = 1;
    }
    for (int p = 0; p < peakCount; ++p)
    {
        auto& k = peaks[(std::size_t) p];
        k.lo = p == 0 ? 0 : peaks[(std::size_t) p - 1].hi + 1;
        k.hi = bins - 1;
        if (p + 1 < peakCount)
        {
            const int next = peaks[(std::size_t) p + 1].bin;
            int lowest = k.bin + 1;
            for (int q = k.bin + 1; q < next; ++q)
                if (m[q] < m[lowest])
                    lowest = q;
            k.hi = std::min (lowest, next - 1);
        }
    }

    // 2. Tracks: every peak takes the nearest track within about one bin, every track its nearest peak.
    //    In the first frame after an onset only partials that keep their level continue (a sustained
    //    chord under a drum hit); the others are born at the onset.
    double gateSum = w.sum;
    if (gated)
    {
        gateSum = 0.0;
        for (int i = 0; i < w.n; ++i)
            gateSum += w.analysis[(std::size_t) i] * analysisGate[(std::size_t) i];
        gateSum = std::max (gateSum, 1.0e-3 * w.sum);
    }
    if (trackCount > 0)
    {
        int q = 0;
        const double reach = binHz + 3.0;
        for (int p = 0; p < peakCount; ++p)
        {
            const double hz = peaks[(std::size_t) p].w * binHz;
            while (q + 1 < trackCount && std::abs (tracks[(std::size_t) q + 1].hz - hz) <= std::abs (tracks[(std::size_t) q].hz - hz))
                ++q;
            const auto& k = tracks[(std::size_t) q];
            const double distance = std::abs (k.hz - hz);
            if (distance >= reach)
                continue;
            if (fresh)
            {
                const double level = m[peaks[(std::size_t) p].bin] / gateSum;
                if (level > 1.6 * k.level || level < 0.6 * k.level)
                    continue;
            }
            if (p > 0 && peaks[(std::size_t) p - 1].track == q)
            {
                if (std::abs (peaks[(std::size_t) p - 1].w * binHz - k.hz) <= distance)
                    continue;
                peaks[(std::size_t) p - 1].track = -1;
            }
            peaks[(std::size_t) p].track = q;
        }
    }

    // 3. Model: least-squares amplitudes of the strong peaks. Tracked partials bring their smoothed
    //    frequency, corrected by the phase advance measured at the centre of gravity of the window.
    int modelled = 0;
    if (! gated)
    {
        int candidates = 0;
        for (int p = 0; p < peakCount; ++p)
            if (m[peaks[(std::size_t) p].bin] > kModelFloor * top)
                solveOrder[(std::size_t) candidates++] = p;
        std::sort (solveOrder.begin(), solveOrder.begin() + candidates, [&] (int a, int b) {
            const double x = m[peaks[(std::size_t) a].bin], y = m[peaks[(std::size_t) b].bin];
            return x > y || (x == y && a < b);
        });
        modelled = std::min (candidates, kMaxPartials);
        for (int q = 0; q < modelled; ++q)
        {
            modelIndex[(std::size_t) q] = solveOrder[(std::size_t) q];
            peaks[(std::size_t) modelIndex[(std::size_t) q]].modelled = true;
        }
        for (int q = 0; q < modelled; ++q)
            solveOrder[(std::size_t) q] = q;
    }
    bool tracked = false;
    for (int p = 0; p < peakCount; ++p)
    {
        auto& k = peaks[(std::size_t) p];
        if (k.track >= 0)
        {
            tracked = true;
            k.w = tracks[(std::size_t) k.track].hz / binHz;
            k.age = tracks[(std::size_t) k.track].age + 1;
        }
    }
    auto fit = [&] {
        for (int q = 0; q < modelled; ++q)
            partialFreq[(std::size_t) q] = peaks[(std::size_t) modelIndex[(std::size_t) q]].w;
        fitModel (w, modelled, channels, bins, 0);
    };
    auto readAmplitudes = [&] {
        for (int q = 0; q < modelled; ++q)
            peakAmplitude[(std::size_t) modelIndex[(std::size_t) q]] = refAmplitude[(std::size_t) q];
        for (int p = 0; p < peakCount; ++p)
        {
            const auto& k = peaks[(std::size_t) p];
            if (! k.modelled)
            {
                const Complex v = windowTransform (w, k.bin - k.w);
                peakAmplitude[(std::size_t) p] = std::norm (v) > 0.0 ? refSpectrum[(std::size_t) k.bin] / v : refSpectrum[(std::size_t) k.bin] / w.sum;
            }
        }
    };
    if (modelled > 0)
        fit();
    readAmplitudes();
    if (tracked)
    {
        for (int p = 0; p < peakCount; ++p)
        {
            auto& k = peaks[(std::size_t) p];
            if (k.track < 0)
                continue;
            const auto& old = tracks[(std::size_t) k.track];
            const double now = std::arg (peakAmplitude[(std::size_t) p]) + kTwoPi * k.w * w.centre / w.n;
            const double then = old.phase + kTwoPi * old.hz * w.centre / fs;
            const double innovation = princarg (now - then - omega * k.w) / omega;
            // Small corrections (interference of close partials) are averaged, large ones (vibrato,
            // glides) are followed at once.
            if (std::abs (innovation) < 1.5)
                k.w += std::max ({ 1.0 / (k.age + 1.0), kTrackGain, smoothstep (std::abs (innovation), kFollowFrom, kFollowTo) }) * innovation;
        }
        if (modelled > 0)
            fit();
        readAmplitudes();
    }

    // 4. Rotations.
    int nearest = 0;
    for (int p = 0; p < peakCount; ++p)
    {
        auto& k = peaks[(std::size_t) p];
        if (k.track >= 0)
        {
            const auto& old = tracks[(std::size_t) k.track];
            const double expected = kPi * (k.w * binHz + old.hz) * hop / fs;
            const double advance = expected + princarg (std::arg (peakAmplitude[(std::size_t) p]) - old.phase - expected);
            k.theta = princarg (old.theta + (ratio - 1.0) * advance);
        }
        else if (trackCount == 0 || onsetAge < kBirthSeconds)
            k.theta = princarg (kTwoPi * k.w * binHz * onsetClock); // born at the onset: phases agree there
        else
        {
            // Born later: it was part of the region of a neighbour and keeps turning with it.
            while (nearest + 1 < trackCount && std::abs (tracks[(std::size_t) nearest + 1].hz - k.w * binHz) <= std::abs (tracks[(std::size_t) nearest].hz - k.w * binHz))
                ++nearest;
            const auto& old = tracks[(std::size_t) nearest];
            k.theta = princarg (old.theta + (ratio - 1.0) * kTwoPi * old.hz * hop / fs);
        }
    }

    // 5. Output.
    gridGain (bins);
    for (int ch = 0; ch < outChannels; ++ch)
    {
        auto& o = output[(std::size_t) ch];
        std::fill (o.begin(), o.begin() + bins, Complex {});
        const Complex* source = spectrum[(std::size_t) ch].data();
        const Complex* a = refAmplitude.data();
        if (modelled > 0)
        {
            source = channelsEqual ? refResidual.data() : residual[(std::size_t) ch].data();
            a = channelsEqual ? refAmplitude.data() : amplitude[(std::size_t) ch].data();
        }
        for (int p = 0; p < peakCount; ++p)
        {
            const auto& k = peaks[(std::size_t) p];
            // Harmonics of the f0 the tracker gives may need more than the residual limit.
            const double h = harmonicHz > 0.0 ? std::round (k.w * binHz / harmonicHz) : 0.0;
            const bool full = ! gated && h >= 1.0 && std::abs (k.w * binHz - h * harmonicHz) < 0.2 * harmonicHz;
            double g = gainAt (ratio * k.w * binHz);
            if (residualLimit > 0.0 && ! full)
                g = std::min (g, residualLimit);
            peakGain[(std::size_t) p] = g;
            translate (source, o.data(), k.lo, k.hi, (int) std::lround ((ratio - 1.0) * k.w), k.theta,
                       unityGain ? nullptr : (full ? binGain.data() : limitedGain.data()), bins);
        }
        for (int q = 0; q < modelled; ++q)
        {
            const int p = modelIndex[(std::size_t) q];
            const auto& k = peaks[(std::size_t) p];
            if (ratio * k.w < bins - 1)
                addPartial (w, ratio * k.w, a[q] * std::polar (peakGain[(std::size_t) p], k.theta), o.data(), bins);
        }
    }

    // 6. Tracks of the next frame, sorted by frequency.
    int n = 0;
    for (int p = 0; p < peakCount; ++p)
    {
        const auto& k = peaks[(std::size_t) p];
        auto& q = nextTracks[(std::size_t) n++];
        q.hz = k.w * binHz;
        q.phase = std::arg (peakAmplitude[(std::size_t) p]);
        q.theta = k.theta;
        q.level = m[k.bin] / gateSum;
        q.age = k.age;
        for (int j = n - 1; j > 0 && nextTracks[(std::size_t) j].hz < nextTracks[(std::size_t) j - 1].hz; --j)
            std::swap (nextTracks[(std::size_t) j], nextTracks[(std::size_t) j - 1]);
    }
    trackCount = n;
    tracks.swap (nextTracks);
}

} // namespace zygote::pitch
