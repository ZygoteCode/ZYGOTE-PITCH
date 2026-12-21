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
    constexpr double kChordSeconds = 0.15;     // partials that fit no single note for this long are a chord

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
    controls.assign ((std::size_t) ringSize, { 1.0, 1.0 });
    refSpectrum.assign ((std::size_t) maxBins, {});
    refResidual.assign ((std::size_t) maxBins, {});
    refAmplitude.assign (kMaxPartials, {});
    for (auto* v : { &refMagnitude, &mainMagnitude, &gain, &binGain, &limitedGain })
        v->assign ((std::size_t) maxBins, 0.0);
    timeBuffer.assign ((std::size_t) maxN, 0.0);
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
    lastCentre = -(1LL << 40);
    mainBins = (1 << lay.mainOrder) / 2 + 1;
    gainFrames = std::max (1, (int) std::lround (kGainSeconds * fs / hopSize));
    gainAge = 0;
    residualLimit = 0.0;
    std::fill (gain.begin(), gain.end(), 1.0);
}

//==================================================================================================
void SpectralShifter::process (const double* const* in, double* const* out, int numChannels, int numSamples,
                               const double* ratioPerSample, const double* formantRatioPerSample, double* severalNotesPerSample) noexcept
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
        controls[(std::size_t) (t & ringMask)] = { ratioPerSample != nullptr ? ratioPerSample[i] : 1.0,
                                                   formantRatioPerSample != nullptr ? formantRatioPerSample[i] : 1.0 };
        if ((t + 1) % hopSize == 0)
        {
            const auto& control = controls[(std::size_t) (std::max (0LL, t - lay.reach + 1 + controlLead) & ringMask)];
            processFrame (channels, control.first, control.second);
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
void SpectralShifter::processFrame (int channels, double ratio, double formantRatio) noexcept
{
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
    const bool fresh = before > lastCentre && lastCentre > -(1LL << 39);
    lastCentre = c;
    const double fade = std::max (8.0, kGateSamples48k * fs / 48000.0);
    const bool splitLeft = c - before < half + (long long) fade, splitRight = after - c < half;

    const bool identity = std::abs (ratio - 1.0) < 1.0e-9;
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
    double f0 = 0.0, confidence = 0.0;
    long long f0Time = c;
    if (frameCallback)
    {
        FrameView v;
        if (gainAge == 0 || fresh)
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
        v.severalNotes = chordConfirmed;
        frameCallback (v);
        f0 = v.f0Hz;
        confidence = v.f0Confidence;
        f0Time = v.f0Time;
        if (v.gain != nullptr)
            residualLimit = v.residualGainLimit;
    }
    bool unity = true;
    for (int k = 0; k < mainBins && unity; ++k)
        unity = gain[(std::size_t) k] == 1.0;

    if (identity && unity)
    {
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

    bool done = false;
    const bool periodic = f0 > 0.0 && confidence >= 0.5;
    if (periodic && ! voice.valid)
        severalNotes = trillWaves < kTrillWaves && (c < voice.chordUntil || ! tracksHarmonic (f0));
    if (periodic && trillWaves < kTrillWaves && (voice.valid || (c >= voice.blockedUntil && ! severalNotes)))
    {
        // The shortest analysis that tells the harmonics apart.
        int order = std::min (lay.minOrder, lay.mainOrder);
        while (f0 * (1 << order) / fs < kHarmonicBins && order <= lay.mainOrder && order < preparedOrder)
            ++order;
        if (order != specOrder)
        {
            gate = gateFor (bank->windows[(std::size_t) order], gated);
            loadSpectra (order, channels, c, gate);
        }
        done = harmonicFrame (channels, ratio, f0, f0Time, gated, fresh);
    }
    if (! done)
    {
        voice.valid = false;
        const int order = chooseOrder (channels, c, c - before);
        if (order != specOrder)
        {
            gate = gateFor (bank->windows[(std::size_t) order], gated);
            loadSpectra (order, channels, c, gate);
        }
        genericFrame (channels, ratio, periodic && ! severalNotes ? f0 : 0.0, gated, fresh);
    }
    if (done)
        severalNotes = false;
    // The hybrid gives up PSOLA only on lasting evidence: consonants and rough onsets have stray partials too.
    severalFrames = severalNotes ? severalFrames + 1 : 0;
    chordConfirmed = severalNotes && (c < voice.chordUntil || severalFrames * hopSize > kChordSeconds * fs);
    harmonicActive = done;
    lastOrder = specOrder;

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
            a[(std::size_t) ((c - half + i) & accMask)] += timeBuffer[(std::size_t) ((i - half) & mask)] * w.synthesis[(std::size_t) i] * spanGate[(std::size_t) i];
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

bool SpectralShifter::tracksHarmonic (double hz) const noexcept
{
    // Steady partials that are not multiples of one fundamental (a chord whose period the tracker found)
    // stay in the generic mode: energy-weighted RMS distance from the best harmonic series. Only partials
    // followed for 0.1 s count: at a note's start there is no evidence yet.
    const int steady = (int) std::ceil (0.1 * fs / hopSize);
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

bool SpectralShifter::harmonicFrame (int channels, double ratio, double trackerHz, long long trackerTime, bool gated, bool fresh) noexcept
{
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
        voice.mismatch = std::abs (std::log (own / trackerHz)) > 0.06 ? voice.mismatch + 1 : 0;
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
        voice.oddFrames = voice.betweenFrames = 0;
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
        fitModel (w, count, channels, bins, (int) ((kBetweenTop + 1) * partialFreq[0]) + 2);
    };
    place();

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
            int highest = 0, missing = 0;
            for (int h = 1; h <= top; ++h)
                if (std::abs (refAmplitude[(std::size_t) h - 1]) > 0.1 * strongest)
                    highest = h;
            for (int h = 1; h < highest; ++h)
                missing += std::abs (refAmplitude[(std::size_t) h - 1]) < 0.03 * strongest ? 1 : 0;
            const bool gaps = highest >= 3 && missing * 10 >= highest * 3;
            voice.doubt = gaps ? voice.doubt + 1 : 0;
            if (gaps && (! harmonicActive || voice.doubt >= 3))
                return false;
        }
    }

    // Strong partials between the harmonics (subharmonics of a vocal fry, another note) do not belong to this voice
    // and are better moved one by one.
    if (! gated)
    {
        double top = 0.0, between = 0.0;
        for (int h = 1; h <= count; ++h)
            top = std::max (top, std::norm (refAmplitude[(std::size_t) h - 1]) * w.sum * w.sum);
        for (int h = 0; h <= std::min (kBetweenTop, count - 1); ++h)
            for (int k = (int) std::ceil ((h + 0.25) * partialFreq[0]); k <= (int) ((h + 0.75) * partialFreq[0]); ++k)
                between = std::max (between, std::norm (refResidual[(std::size_t) k]));
        voice.betweenFrames = between > kBetween * top ? voice.betweenFrames + 1 : 0;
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
        double advance = kTwoPi * predictedHz * hop / fs;
        const int common = std::min (count, voice.count);
        for (const int limit : { 4, 12, 40 })
        {
            double num = 0.0, den = 0.0;
            for (int h = 1; h <= std::min (common, limit); ++h)
            {
                const double expected = h * advance;
                const double measured = expected + princarg (harmonicPhase[(std::size_t) h - 1] - voice.phase[(std::size_t) h - 1] - expected);
                const double g = std::abs (refAmplitude[(std::size_t) h - 1]) * voice.level[(std::size_t) h - 1];
                num += g * h * measured;
                den += g * h * h;
            }
            if (den > 0.0)
                advance = num / den;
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
    reference = voice.hz * (1.0 + voice.slope * ahead);


    // Rotation of the fundamental.
    if (wasValid && ! restart)
        // voice.hz is the mean f0 between the centres of gravity of the last two frames; the references
        // lie w.centre before them.
        // Kept modulo 4 pi, so that half of it is defined modulo 2 pi.
        voice.rotation = 2.0 * princarg (0.5 * (voice.rotation + (ratio - 1.0) * kTwoPi * voice.hz * (1.0 - voice.slope * w.centre) * hop / fs));
    else
    {
        // Start: the rotation that the partials of the previous frame already follow best, so that nothing
        // jumps; after an onset (or from silence) the phases agree at the onset.
        voice.rotation = princarg (kTwoPi * reference * onsetClock);
        if (! fresh && trackCount > 0)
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
                    if (std::abs (k.hz - hz) < 0.25 * reference)
                        score += std::abs (refAmplitude[(std::size_t) h - 1]) * std::cos (k.theta + (ratio - 1.0) * kTwoPi * k.hz * hop / fs - h * d);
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
    for (int h = 1; h <= count; ++h)
    {
        voice.phase[(std::size_t) h - 1] = harmonicPhase[(std::size_t) h - 1];
        voice.level[(std::size_t) h - 1] = std::abs (refAmplitude[(std::size_t) h - 1]);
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
        // The residual moves in two bands per harmonic: around the harmonic with it, half-way to the next one as
        // the subharmonic (h + 1/2) f0. Moved as a whole with the nearest harmonic, the noise between two harmonics
        // would land on the neighbour of a downward shift; and a voice whose periods alternate keeps its waveform.
        const double* limited = unityGain ? nullptr : limitedGain.data();
        for (int h = 0, next = 0; h <= regions && next < bins; ++h)
        {
            // What vibrato spreads around the harmonic is part of it and gets the full gain; the noise, and all of a
            // gated frame (the noise of an attack), stays below the residual limit.
            const double sweep = 1.0 + 0.25 * w.n * std::abs (voice.slope) * h * w0;
            const double half = std::min (0.5 * w0, std::max (0.25 * w0, sweep));
            const int end = std::min (bins - 1, (int) (h * w0 + half)), shift = (int) std::lround ((ratio - 1.0) * h * w0);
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
            const double nextSweep = 1.0 + 0.25 * w.n * std::abs (voice.slope) * (h + 1) * w0;
            const int between = std::min (bins - 1, (int) std::ceil ((h + 1) * w0 - std::min (0.5 * w0, std::max (0.25 * w0, nextSweep))) - 1);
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
    const double hop = hopSize, binHz = fs / w.n, omega = kTwoPi * hop / w.n;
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
