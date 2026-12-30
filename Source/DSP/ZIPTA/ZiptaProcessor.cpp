#include "DSP/ZIPTA/ZiptaProcessor.h"

#include "DSP/Core/MathUtils.h"

#include <algorithm>

namespace zygote::pitch
{
namespace
{
    constexpr double kParamTauS = 0.020, kParamTauLowLatencyS = 0.012;
    constexpr double kGainTauS = 0.010;
    constexpr double kVoiceTauS = 0.030; // VOICE PRINT and BREATH PULSE
    constexpr double kBypassFadeS = 0.020;
    constexpr double kConfigFadeS = 0.030;
    constexpr double kWeightTauS = 0.050;
    constexpr double kHeldGapSeconds = 0.06, kHeldAperiodicity = 0.75; // FIXED NOTE stays through a gap this short that is no noise
    constexpr double kGranularWindowMs = 22.0;
    constexpr double kGranularMinDelayMs = 1.5;

    int scaleOrder (double fs) noexcept { return std::clamp ((int) std::lround (std::log2 (fs / 48000.0)), -1, 2); }

    /** Frame layout of the phase vocoder per quality (docs/MATHEMATICS.md 3.1), sizes at 44.1 / 48 kHz,
        doubled at 88.2 / 96 kHz and so on. Latency = reach + span / 2 - 1. */
    SpectralShifter::Layout layoutFor (QualityMode q, int overlapBoost, double fs) noexcept
    {
        //                                  span  reach overlap main min max order
        static constexpr SpectralShifter::Layout table[kNumQualities] = {
            { 2048, 1024, 4, 11, 11, 12 },  // Eco
            { 512, 256, 4, 11, 10, 13 },    // Low Latency
            { 2048, 1024, 4, 11, 11, 14 },  // Balanced
            { 2048, 3072, 4, 12, 11, 14 },  // High Quality
            { 2048, 3072, 8, 12, 11, 14 },  // Ultra
            { 3072, 6656, 8, 13, 12, 14 },  // Offline Master
        };
        auto l = table[std::clamp ((int) q, 0, kNumQualities - 1)];
        const int scale = scaleOrder (fs);
        const auto resize = [scale] (int n) { return scale >= 0 ? n << scale : n >> -scale; };
        l.span = resize (l.span);
        l.reach = resize (l.reach);
        l.overlap = std::min (16, l.overlap * overlapBoost);
        l.mainOrder += scale;
        l.minOrder += scale;
        l.maxOrder += scale;
        return l;
    }
    constexpr int kMaxLayoutOrder = 14, kMaxLayoutSpan = 3072, kMaxLayoutLatency = 6656 + 3072 / 2; // at 48 kHz
    /** PSOLA latency: grain construction needs 0.25 + 1 + 2 maximum periods at 60 Hz (search
        window, mark spacing, grain half-length at a formant factor of 0.5): 2600 samples at
        48 kHz; plus the pitch lookahead, so that each mark gets the estimate describing its own
        position (SourceTracker::describeLookahead: YIN window ceil(fs / 50) + 1.5 hops). */
    int psolaLatencyFor (double fs) noexcept
    {
        const int window = (int) std::ceil (fs / 50.0);
        const int hop = std::max (32, (int) std::lround (256.0 * fs / 48000.0));
        return (int) std::lround (2600.0 * fs / 48000.0) + window + hop + hop / 2;
    }
    int granularLatencyFor (double fs) noexcept
    {
        return (int) std::lround (kGranularMinDelayMs * 1.0e-3 * fs + 0.5 * kGranularWindowMs * 1.0e-3 * fs);
    }

    struct ScopedNoDenormals
    {
#if defined(_M_X64) || defined(__x86_64__) || defined(_M_IX86) || defined(__SSE__)
        ScopedNoDenormals() noexcept : saved (getCsr()) { setCsr (saved | 0x8040); } // FTZ | DAZ
        ~ScopedNoDenormals() noexcept { setCsr (saved); }
        static unsigned getCsr() noexcept;
        static void setCsr (unsigned v) noexcept;
        unsigned saved;
#endif
    };
} // namespace
} // namespace zygote::pitch

#if defined(_M_X64) || defined(__x86_64__) || defined(_M_IX86) || defined(__SSE__)
 #include <xmmintrin.h>
unsigned zygote::pitch::ScopedNoDenormals::getCsr() noexcept { return _mm_getcsr(); }
void zygote::pitch::ScopedNoDenormals::setCsr (unsigned v) noexcept { _mm_setcsr (v); }
#endif

namespace zygote::pitch
{
//==================================================================================================
ZiptaProcessor::Config ZiptaProcessor::resolve (const ZiptaParameters& p, double sampleRate, int channels) noexcept
{
    const auto st = strategyFor (p.mode);

    Config c;
    c.channels = std::clamp (channels, 1, kMaxChannels);
    c.stereo = c.channels < 2 ? StereoMode::Linked : p.stereo;
    // A voice whose harmonics are rebuilt follows its own level changes with eight frames per span (as the
    // Transparent mode always has): an octave up the levels of recorded singing came out 0.6 dB less exact with four.
    // Everything else (chords, noise, consonants) keeps four, as before: frames without a voice come every other hop.
    // Eco and Low Latency keep four for the CPU.
    const bool voiceOverlap = (p.mode == ProcessingMode::Vocal || p.mode == ProcessingMode::Monophonic)
                              && (p.quality == QualityMode::Balanced || p.quality == QualityMode::High);
    c.pv = layoutFor (p.quality, st.overlapBoost * (voiceOverlap ? 2 : 1), sampleRate);
    c.pv.genericStride = voiceOverlap ? 2 : 1;

    Algorithm a = p.algorithm;
    if (a == Algorithm::Auto)
    {
        // PSOLA needs three periods of look-ahead: Low Latency uses the phase vocoder with short frames.
        if (p.quality == QualityMode::LowLatency)
            a = st.preferred == Algorithm::Granular ? Algorithm::Granular : Algorithm::PhaseVocoder;
        else
        {
            a = st.preferred;
            // Only Adaptive integrity may switch engines on its own; otherwise Auto resolves statically.
            if (a == Algorithm::Hybrid && p.integrity != IntegrityMode::Adaptive)
                a = st.allowPsola ? Algorithm::Psola : Algorithm::PhaseVocoder;
        }
    }
    c.resolved = a;
    c.hybrid = a == Algorithm::Hybrid;
    c.usePv = a == Algorithm::PhaseVocoder || a == Algorithm::Hybrid;
    c.usePsola = a == Algorithm::Psola || a == Algorithm::Hybrid;
    c.useGranular = a == Algorithm::Granular;
    c.pvLatency = c.pv.reach + c.pv.span / 2 - 1;
    c.psLatency = psolaLatencyFor (sampleRate);
    c.grLatency = granularLatencyFor (sampleRate);
    c.latency = 0;
    if (c.usePv)
        c.latency = std::max (c.latency, c.pvLatency);
    if (c.usePsola)
        c.latency = std::max (c.latency, c.psLatency);
    if (c.useGranular)
        c.latency = std::max (c.latency, c.grLatency);
    return c;
}

int ZiptaProcessor::latencyFor (const ZiptaParameters& p, double sampleRate) noexcept
{
    return resolve (p, sampleRate, kMaxChannels).latency;
}

//==================================================================================================
void ZiptaProcessor::prepare (double sampleRate, int /*maxBlockSize*/, int numChannels)
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    preparedChannels = std::clamp (numChannels, 1, kMaxChannels);
    const int scale = scaleOrder (fs);
    const auto resize = [scale] (int n) { return scale >= 0 ? n << scale : n >> -scale; };
    const int maxPvOrder = kMaxLayoutOrder + scale;
    const int maxLatency = std::max ({ resize (kMaxLayoutLatency), psolaLatencyFor (fs), granularLatencyFor (fs) }) + 16;

    std::vector<SpectralShifter::Layout> layouts;
    for (int q = 0; q < kNumQualities; ++q)
        layouts.push_back (layoutFor ((QualityMode) q, 1, fs));
    for (int s = 0; s < 2; ++s)
    {
        auto& st = streams[(std::size_t) s];
        const int ch = s == 0 ? preparedChannels : 1;
        st.pv.prepare (fs, maxPvOrder, resize (kMaxLayoutSpan), ch, layouts);
        st.ps.prepare (fs, ch, psolaLatencyFor (fs), 60.0);
        st.gr.prepare (fs, ch, kGranularWindowMs, kGranularMinDelayMs);
        st.fp.prepare (13 + scale, fs);
        st.src.prepare (fs);
        for (int c = 0; c < kMaxChannels; ++c)
        {
            for (auto* v : { &st.in[(std::size_t) c], &st.pvOut[(std::size_t) c], &st.psOut[(std::size_t) c], &st.grOut[(std::size_t) c] })
                v->assign (kControlInterval, 0.0);
            st.pvAlign[(std::size_t) c].prepare (maxLatency);
            st.psAlign[(std::size_t) c].prepare (maxLatency);
            st.grAlign[(std::size_t) c].prepare (maxLatency);
        }
        st.psVoiced.assign (kControlInterval, 0.0);
        st.pvSeveral.assign (kControlInterval, 0.0);
        st.pvSeveralAlign.prepare (maxLatency);
        st.psVoicedAlign.prepare (maxLatency);
        setupStream (st, s);
    }
    ratioBuf.assign (kControlInterval, 1.0);
    targetBuf.assign (kControlInterval, 0.0);
    amountBuf.assign (kControlInterval, 0.0);
    granularBuf.assign (kControlInterval, 1.0);
    slopeBuf.assign (kControlInterval, 0.0);
    alphaBuf.assign (kControlInterval, 1.0);
    for (int c = 0; c < kMaxChannels; ++c)
    {
        dryIn[(std::size_t) c].assign (kControlInterval, 0.0);
        wet[(std::size_t) c].assign (kControlInterval, 0.0);
        dryDelay[(std::size_t) c].prepare (maxLatency);
    }

    // Monitor.
    monitorOrder = std::clamp (11 + scaleOrder (fs), 10, 13);
    const int mn = 1 << monitorOrder;
    monitorMask = mn - 1;
    monitorFft.prepare (monitorOrder);
    monitorEnvelope.prepare (monitorOrder, fs);
    monitorFormantsIn.prepare (monitorOrder, fs);
    monitorFormantsOut.prepare (monitorOrder, fs);
    const double monitorRate = fs / (kControlInterval * monitorEvery);
    formantTrackIn.prepare (monitorRate);
    formantTrackOut.prepare (monitorRate);
    outputTracker.prepare (fs, 50.0, 2000.0);
    inputTracker.prepare (fs, 50.0, 2000.0);
    outTrackFrame.assign ((std::size_t) outputTracker.frameLength(), 0.0);
    prevOffset.assign ((std::size_t) mn / 2 + 1, 0.0);
    nextOffset.assign ((std::size_t) mn / 2 + 1, 0.0);
    prevOffsetStamp.assign ((std::size_t) mn / 2 + 1, -1);
    nextOffsetValid.assign ((std::size_t) mn / 2 + 1, (char) 0);
    for (auto* v : { &monIn, &monOut, &monFrame, &monWindow })
        v->assign ((std::size_t) mn, 0.0);
    for (auto* v : { &monMagIn, &monMagOut, &monLogIn, &monLogOut, &monEnvIn, &monEnvOut, &monPowIn, &monPowOut })
        v->assign ((std::size_t) mn / 2 + 1, 0.0);
    prevGridIn.assign (MonitorSnapshot::kPoints, -120.0);
    prevGridOut.assign (MonitorSnapshot::kPoints, -120.0);
    monSpec.assign ((std::size_t) mn / 2 + 1, {});
    for (int i = 0; i < mn; ++i)
        monWindow[(std::size_t) i] = 0.5 - 0.5 * std::cos (kTwoPi * i / mn);
    const double fMax = std::min (16000.0, 0.45 * fs);
    for (int i = 0; i < MonitorSnapshot::kPoints; ++i)
        gridHz[(std::size_t) i] = 40.0 * std::pow (fMax / 40.0, (double) i / (MonitorSnapshot::kPoints - 1));

    loudness.prepare (fs);
    aGain = onePoleCoefficient (kGainTauS, fs);
    aWeight = onePoleCoefficient (kWeightTauS, fs);
    aVoicedShare = onePoleCoefficient (0.004, fs);
    bypassStep = 1.0 / (kBypassFadeS * fs);
    fadeStep = 1.0 / (kConfigFadeS * fs);

    prepared = true;
    config = {};
    config.latency = -1; // force applyConfig
    applyConfig (resolve (params, fs, preparedChannels));
    reset();
}

void ZiptaProcessor::setupStream (Stream& s, int index) noexcept
{
    s.pv.setFrameCallback ([this, index] (SpectralShifter::FrameView& v) {
        auto& st = streams[(std::size_t) index];
        const auto e = st.src.query (v.centreTime, v.endTime);
        v.f0Hz = e.voiced ? e.f0Hz : 0.0;
        v.f0Confidence = e.voiced ? e.confidence : 0.0;
        v.f0Time = e.describes;
        if (v.targetAmount > 0.0 && ! v.severalNotes)
        {
            // Where the pitch is uncertain for a moment, between two notes or in a rough stretch, the voice stays on the
            // note: at its own pitch for a frame or two it would chirp. Noise has no pitch to hold and passes as it is.
            if (e.voiced && e.confidence >= 0.5)
            {
                st.heldHz = e.f0Hz;
                st.heldTime = v.centreTime;
            }
            const bool holds = st.heldHz > 0.0 && v.centreTime - st.heldTime < (long long) (kHeldGapSeconds * fs)
                               && (v.centreTime == st.heldTime || e.aperiodicity < kHeldAperiodicity);
            if (holds)
            {
                // A rebuilt voice has as many harmonics under its envelope as its pitch allows: the power goes with
                // 1 / ratio. The voice wanders by octaves around the note, the level must not.
                const double plain = v.ratio;
                v.ratio = heldRatio (plain, st.heldHz, v.targetHz, v.targetAmount);
                v.level = std::pow (v.ratio / plain, 0.5 * params.preserve);
            }
        }
        if (v.gain == nullptr)
            return;
        const bool voiced = e.voiced && ! v.severalNotes;
        FrameSource src;
        src.f0Hz = voiced ? e.f0Hz : 0.0;
        src.voicedConfidence = voiced ? e.confidence : 0.0;
        src.candidateF0Hz = e.candidateF0Hz;
        src.pitchSpreadCents = pitchSpreadCents;
        src.voiceLike = ! v.severalNotes && ! (e.voiced && e.confidence > 0.5) && e.aperiodicity < 0.5 && e.levelDb > -70.0
                        && e.levelDb > st.src.voicedReferenceDb() - 30.0;
        src.levelDb = powerToDb (v.levelPower);
        if (e.voiced && e.confidence > 0.7)
            st.voicedLevelDb = src.levelDb + 0.97 * (st.voicedLevelDb - src.levelDb);
        src.voicedReferenceDb = st.voicedLevelDb;
        src.transient = v.transient;
        src.tonality = v.tonality * (1.0 - src.voicedConfidence);
        auto settings = formantSettingsFor (index);
        settings.formantRatio = v.formantRatio;
        v.residualGainLimit = dbToAmplitude (std::max (0.0, settings.maxCorrectionDb));
        st.fp.process (v.refMagnitude, v.ratio, src, settings, v.gain);
        v.sourceMap = st.fp.sourceMap().data();
        v.tone = st.fp.tone().data();
        v.formantsFollow = st.fp.followsPitch();
    });
    auto query = [this, index] (long long when, long long now) {
        const auto& src = streams[(std::size_t) index].src;
        const auto e = src.query (when, now);
        PsolaShifter::PitchInfo info;
        info.periodSamples = (e.voiced && e.f0Hz > 0.0) ? fs / e.f0Hz : 0.0;
        info.confidence = e.voiced ? e.confidence : 0.0;
        info.candidatePeriod = e.candidateF0Hz > 0.0 ? fs / e.candidateF0Hz : 0.0;
        // Voice-like: clearly periodic (d' < 0.5; noise, breaths and fricatives stay above), audible
        // (-70 dBFS) and within 30 dB of the level of voiced frames.
        info.holdable = e.aperiodicity < 0.5 && e.levelDb > -70.0 && e.levelDb > src.voicedReferenceDb() - 30.0;
        return info;
    };
    s.ps.setPitchQuery (query);
    s.ps.setPitchLookahead (s.src.describeLookahead());
    s.gr.setPitchQuery (query);
}

FormantSettings ZiptaProcessor::formantSettingsFor (int) const noexcept
{
    FormantSettings s;
    s.preserve = params.preserve;
    s.tiltDbPerOctave = params.formantTilt;
    s.intensity = params.formantIntensity;
    s.smoothness = clamp01 (params.formantSmoothness + smoothnessBoost);
    s.maxCorrectionDb = std::min (strategy.maxCorrectionDb, correctionLimitDb);
    s.preserveConsonants = params.preserveConsonants;
    s.preserveBreath = params.preserveBreath;
    s.preserveBrightness = params.preserveBrightness;
    s.shiftSemitones = params.formantShift;
    s.gainDb = params.formantGain;
    return s;
}

void ZiptaProcessor::applyConfig (const Config& c) noexcept
{
    config = c;
    // Low Latency has no look-ahead to make up for the smoothing of the controls: it is shorter there.
    aParam = onePoleCoefficient (c.latency < fs * 0.015 ? kParamTauLowLatencyS : kParamTauS, fs);
    for (auto& st : streams)
    {
        st.pv.configure (c.pv);
        st.fp.configure (c.pv.mainOrder, st.pv.gainRate());
        st.ps.reset();
        st.gr.reset();
        st.src.reset(); // keeps the trackers on the engines' time base
        st.voicedLevelDb = -120.0;
        st.heldHz = 0.0;
        st.heldTime = 0;
        for (int ch = 0; ch < kMaxChannels; ++ch)
        {
            st.pvAlign[(std::size_t) ch].reset();
            st.psAlign[(std::size_t) ch].reset();
            st.grAlign[(std::size_t) ch].reset();
        }
        st.psVoicedAlign.reset();
        st.pvSeveralAlign.reset();
    }
    for (auto& d : dryDelay)
        d.reset();
    weightPsola = c.hybrid ? 0.0 : (c.usePsola ? 1.0 : 0.0);
    voicedShareSmoothed = 0.0;
    fadeIn = 0.0;
}

void ZiptaProcessor::reset() noexcept
{
    applyConfig (config);
    loudness.reset();
    voiceLevel = false;
    chordRing.fill (0);
    pitchMeanCents = pitchVarCents = 0.0;
    pitchSpreadCents = 1.0e3;
    pitchSpreadValid = false;
    chordPos = audibleTicks = chordTicks = 0;
    suggestedQuality = QualityMode::Count;
    pitchSemis = std::clamp (params.pitchSemitones + params.pitchCents / 100.0 + params.midiPitchOffset, -36.0, 36.0);
    formantSemis = std::clamp (params.formantSemitones, -36.0, 36.0);
    keyGlide.stop();
    noteGlide.stop();
    heldAmount = params.fixedNote ? params.fixedAmount : 0.0;
    voiceShare = params.voicePrint;
    breathShare = params.breathPulse;
    takePrint();
    noteSemis = std::clamp (noteTarget (params) + params.pitchSemitones + params.pitchCents / 100.0 + params.midiPitchOffset - params.midiNoteOffset, 0.0, 136.0);
    mixNow = params.mix;
    gainNow = dbToAmplitude (params.outputGainDb);
    bypassMix = params.bypass ? 1.0 : 0.0;
    neutralMix = pitchSemis == 0.0 && formantSemis == 0.0 && heldAmount == 0.0 ? 1.0 : 0.0;
    fadeIn = 1.0;
    lfoPhase = 0.0;
    sampleCounter = 0;
    strategies = 0;
    risk = 0.0;
    riskParts.fill (0.0);
    transientSensitivity = strategy.transientSensitivity;
    transientBlend = strategy.transientBlend;
    smoothnessBoost = 0.0;
    correctionLimitDb = 24.0;
    monitorTicks = 0;
    std::fill (monIn.begin(), monIn.end(), 0.0);
    std::fill (monOut.begin(), monOut.end(), 0.0);
    formantTrackIn.reset();
    formantTrackOut.reset();
    outputTracker.reset();
    inputTracker.reset();
    std::fill (prevOffsetStamp.begin(), prevOffsetStamp.end(), -1);
    std::fill (nextOffsetValid.begin(), nextOffsetValid.end(), (char) 0);
    pitchErrVar = formantExcess = fluxExcess = transientLoss = partialWobble = stereoDiff = spliceLevel = 0.0;
    prevF1Out = prevF2Out = prevF1In = prevF2In = 0.0;
    corrInXY = corrInXX = corrInYY = corrOutXY = corrOutXX = corrOutYY = 0.0;
    block = {};
}

//==================================================================================================
void ZiptaProcessor::setParameters (const ZiptaParameters& p) noexcept
{
    ZiptaParameters q = p;
    q.pitchSemitones = std::clamp (p.pitchSemitones, -24.0, 24.0);
    q.pitchCents = std::clamp (p.pitchCents, -100.0, 100.0);
    q.formantSemitones = std::clamp (p.formantSemitones, -24.0, 24.0);
    q.preserve = clamp01 (p.preserve);
    q.mode = (int) p.mode < kNumModes ? p.mode : ProcessingMode::Vocal;
    q.quality = (int) p.quality < kNumQualities ? p.quality : QualityMode::Balanced;
    q.algorithm = (int) p.algorithm < kNumAlgorithms ? p.algorithm : Algorithm::Auto;
    q.stereo = (int) p.stereo < kNumStereoModes ? p.stereo : StereoMode::Linked;
    q.integrity = (int) p.integrity < kNumIntegrityModes ? p.integrity : IntegrityMode::Adaptive;
    q.transientPreserve = clamp01 (p.transientPreserve);
    q.preserveConsonants = clamp01 (p.preserveConsonants);
    q.preserveBreath = clamp01 (p.preserveBreath);
    q.preserveBrightness = clamp01 (p.preserveBrightness);
    q.formantTilt = std::clamp (p.formantTilt, -12.0, 12.0);
    q.formantIntensity = std::clamp (p.formantIntensity, 0.0, 2.0);
    q.formantSmoothness = clamp01 (p.formantSmoothness);
    for (int i = 0; i < 4; ++i)
    {
        q.formantShift[(std::size_t) i] = std::clamp (p.formantShift[(std::size_t) i], -12.0, 12.0);
        q.formantGain[(std::size_t) i] = std::clamp (p.formantGain[(std::size_t) i], -18.0, 18.0);
    }
    q.lfoRateHz = std::clamp (p.lfoRateHz, 0.01, 40.0);
    q.pitchLfoDepth = std::clamp (p.pitchLfoDepth, 0.0, 24.0);
    q.formantLfoDepth = std::clamp (p.formantLfoDepth, 0.0, 24.0);
    q.midiPitchOffset = std::clamp (p.midiPitchOffset, -48.0, 48.0);
    q.midiNoteOffset = std::clamp (p.midiNoteOffset, -48.0, 48.0);
    q.midiNote = std::clamp (p.midiNote, -1, 127);
    q.fixedPitch = std::clamp (p.fixedPitch, 0.0, 127.0);
    q.fixedAmount = clamp01 (p.fixedAmount);
    q.glideSeconds = std::clamp (p.glideSeconds, 0.001, 10.0);
    if (prepared)
    {
        // A new note: the way from the old one is run off in the time of GLIDE, or at once (the smoothing of the controls
        // still rounds the step). GLIDE switched off in the middle of a glide ends it.
        auto move = [&] (Glide& g, double from, double to, bool byKey) {
            if (! q.glide)
                g.stop();
            else if (to != from)
                g.start (from - to, ! q.glideLegato || ! byKey || q.midiLegato ? q.glideSeconds * fs : 0.0);
        };
        move (keyGlide, params.midiNoteOffset, q.midiNoteOffset, true);
        move (noteGlide, noteTarget (params), noteTarget (q), params.midiNote != q.midiNote);
    }
    q.voicePrint = clamp01 (p.voicePrint);
    q.breathPulse = clamp01 (p.breathPulse);
    q.mix = clamp01 (p.mix);
    q.outputGainDb = std::clamp (p.outputGainDb, -48.0, 24.0);
    params = q;
    strategy = strategyFor (params.mode);
    if (prepared)
    {
        const auto c = resolve (params, fs, preparedChannels);
        if (! (c == config))
            applyConfig (c);
    }
}

//==================================================================================================
void ZiptaProcessor::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    if (! prepared || numSamples <= 0 || numChannels <= 0)
        return;
    ScopedNoDenormals noDenormals;
    block = {};
    if (params.lfoPhase >= 0.0)
        lfoPhase = params.lfoPhase - std::floor (params.lfoPhase);

    double sumIn = 0.0, sumOut = 0.0;
    int offset = 0;
    while (offset < numSamples)
    {
        const int toBoundary = kControlInterval - (int) (sampleCounter % kControlInterval);
        const int len = std::min (numSamples - offset, toBoundary);
        processChunk (channels, numChannels, offset, len);
        offset += len;
        if (sampleCounter % kControlInterval == 0)
            controlTick();
    }
    const int C = std::min (numChannels, kMaxChannels);
    for (int c = 0; c < C; ++c)
        for (int i = 0; i < numSamples; ++i)
            sumOut += (double) channels[c][i] * channels[c][i];
    (void) sumIn;
    block.outputRmsDb = (float) powerToDb (sumOut / ((double) numSamples * C));
}

void ZiptaProcessor::processChunk (float* const* channels, int numChannels, int offset, int len) noexcept
{
    const int C = std::min (numChannels, preparedChannels);
    const auto& cfg = config;
    const bool twoStreams = C == 2 && cfg.stereo != StereoMode::Linked;
    auto& A = streams[0];
    auto& B = streams[1];

    // 1. Smoothed pitch and formant controls (log domain) with the LFO; the note of FIXED NOTE. While it is off and has
    //    faded out, the engines get no note at all and do exactly what they did without it.
    const bool holding = params.fixedNote || heldAmount > 0.0;
    if (! holding)
        noteGlide.stop();
    const double* targetHz = holding ? targetBuf.data() : nullptr;
    const double* targetAmount = holding ? amountBuf.data() : nullptr;
    const double lfoInc = params.lfoRateHz / fs;
    for (int n = 0; n < len; ++n)
    {
        lfoPhase += lfoInc;
        lfoPhase -= std::floor (lfoPhase);
        const double lfo = std::sin (kTwoPi * lfoPhase);
        // With FIXED NOTE the keys choose the note, not a transposition: what has no pitch does not move with them.
        const double keys = keyGlide.next();
        const double tp = std::clamp (params.pitchSemitones + params.pitchCents / 100.0
                                          + (params.fixedNote ? params.midiPitchOffset - params.midiNoteOffset : params.midiPitchOffset + keys)
                                          + lfo * params.pitchLfoDepth, -36.0, 36.0);
        const double tf = std::clamp (params.formantSemitones + lfo * params.formantLfoDepth, -36.0, 36.0);
        pitchSemis = tp + aParam * (pitchSemis - tp);
        formantSemis = tf + aParam * (formantSemis - tf);
        ratioBuf[(std::size_t) n] = std::exp2 (pitchSemis / 12.0);
        if (holding)
        {
            // The note itself, moved by the same controls; it is taken up at once where nothing was held before.
            const double note = std::clamp (noteTarget (params) + noteGlide.next() + params.pitchSemitones + params.pitchCents / 100.0
                                                + (params.midiPitchOffset - params.midiNoteOffset) + lfo * params.pitchLfoDepth, 0.0, 136.0);
            noteSemis = heldAmount > 0.0 ? note + aParam * (noteSemis - note) : note;
            const double amount = params.fixedNote ? params.fixedAmount : 0.0;
            heldAmount = amount + aParam * (heldAmount - amount);
            if (std::abs (heldAmount - amount) < 1.0e-4)
                heldAmount = amount;
            if (heldAmount == 0.0)
                noteGlide.stop();
            targetBuf[(std::size_t) n] = 440.0 * std::exp2 ((noteSemis - 69.0) / 12.0);
            amountBuf[(std::size_t) n] = heldAmount;
        }
        alphaBuf[(std::size_t) n] = std::exp2 (formantSemis / 12.0);
    }

    // 2. Input routing.
    A.channels = twoStreams ? 1 : C;
    B.channels = 1;
    for (int n = 0; n < len; ++n)
    {
        const double x0 = sanitise ((double) channels[0][offset + n]);
        const double x1 = C > 1 ? sanitise ((double) channels[1][offset + n]) : x0;
        dryIn[0][(std::size_t) n] = x0;
        dryIn[1][(std::size_t) n] = x1;
        block.inputPeak[0] = std::max (block.inputPeak[0], (float) std::abs (x0));
        block.inputPeak[1] = std::max (block.inputPeak[1], (float) std::abs (x1));
        if (cfg.stereo == StereoMode::MidSide && twoStreams)
        {
            A.in[0][(std::size_t) n] = 0.5 * (x0 + x1);
            B.in[0][(std::size_t) n] = 0.5 * (x0 - x1);
        }
        else
        {
            A.in[0][(std::size_t) n] = x0;
            if (twoStreams)
                B.in[0][(std::size_t) n] = x1;
            else
                A.in[1][(std::size_t) n] = x1;
        }
    }

    // 3. Source characterization (pitch history) on each stream's reference signal.
    for (int n = 0; n < len; ++n)
    {
        const double ref = A.channels == 2 ? 0.5 * (A.in[0][(std::size_t) n] + A.in[1][(std::size_t) n]) : A.in[0][(std::size_t) n];
        A.src.push (ref);
        if (twoStreams)
            B.src.push (B.in[0][(std::size_t) n]);
    }

    // 4. Engines. PSOLA receives alpha r^(1 - p): with p < 1 its formants follow the pitch partly.
    const double follow = 1.0 - params.preserve;
    for (int s = 0; s < (twoStreams ? 2 : 1); ++s)
    {
        auto& st = streams[(std::size_t) s];
        const double* in[2] = { st.in[0].data(), st.in[1].data() };
        if (cfg.usePv)
        {
            double* out[2] = { st.pvOut[0].data(), st.pvOut[1].data() };
            st.pv.process (in, out, st.channels, len, ratioBuf.data(), alphaBuf.data(), st.pvSeveral.data(), targetHz, targetAmount);
        }
        if (cfg.usePsola)
        {
            double* out[2] = { st.psOut[0].data(), st.psOut[1].data() };
            // alphaBuf is reused for PSOLA after the phase vocoder has consumed it.
            for (int n = 0; n < len; ++n)
                wet[0][(std::size_t) n] = std::clamp (alphaBuf[(std::size_t) n] * std::pow (ratioBuf[(std::size_t) n], follow), 0.5, 2.0);
            st.ps.setFormantFollow (follow);
            st.ps.process (in, out, st.channels, len, ratioBuf.data(), wet[0].data(), st.psVoiced.data(), targetHz, targetAmount);
        }
        if (cfg.useGranular)
        {
            double* out[2] = { st.grOut[0].data(), st.grOut[1].data() };
            if (holding)
            {
                // The taps move at the speed that takes the pitch of what they read to the note. The newest estimate
                // describes a moment before that: the pitch is carried on with its slope (at most a semitone).
                const long long first = st.src.time() - len + 1;
                for (int n = 0; n < len; ++n)
                {
                    const long long now = first + n;
                    const auto e = st.src.query (now, now);
                    double f0 = e.voiced && e.confidence >= 0.5 ? e.f0Hz : 0.0;
                    const auto p = st.src.query (e.describes - (long long) (0.011 * fs), now);
                    double slope = 0.0; // of ln f0, per sample
                    if (f0 > 0.0 && p.voiced && p.f0Hz > 0.0 && e.describes > p.describes)
                    {
                        slope = std::clamp (std::log (f0 / p.f0Hz) / (double) (e.describes - p.describes), -4.0 / fs, 4.0 / fs);
                        f0 *= std::exp (std::clamp (slope * (double) (now - cfg.grLatency - e.describes), -0.06, 0.06));
                    }
                    slopeBuf[(std::size_t) n] = -amountBuf[(std::size_t) n] * slope;
                    granularBuf[(std::size_t) n] = heldRatio (ratioBuf[(std::size_t) n], f0, targetBuf[(std::size_t) n], amountBuf[(std::size_t) n]);
                }
            }
            st.gr.process (in, out, st.channels, len, holding ? granularBuf.data() : ratioBuf.data(), holding ? slopeBuf.data() : nullptr);
        }
    }

    // 5. Alignment, engine weights, recombination, mix, bypass.
    const long long chunkStart = A.src.time() - len + 1;
    const double mixTarget = params.mix, gainTarget = dbToAmplitude (params.outputGainDb);
    const double bypassTarget = params.bypass ? 1.0 : 0.0;
    bool staticNeutral = params.pitchLfoDepth == 0.0 && params.formantLfoDepth == 0.0 && params.formantTilt == 0.0 && params.formantIntensity == 1.0;
    for (std::size_t i = 0; i < 4; ++i)
        staticNeutral = staticNeutral && params.formantShift[i] == 0.0 && params.formantGain[i] == 0.0;
    for (int n = 0; n < len; ++n)
    {
        double wPs = cfg.usePsola ? 1.0 : 0.0;
        double psVoicedShare = 1.0;
        if (cfg.hybrid)
        {
            // The blend is decided for the input sample this output sample comes from (tn - latency):
            // queried at tn the weight ran ahead of the content by the latency minus the analysis delay
            // (about 57 ms), so at voice onsets PSOLA was weighted while it still passed unvoiced grains
            // at the original pitch (docs/DEVELOPMENT_LOG.md).
            const long long tn = chunkStart + n;
            const auto e = A.src.query (tn - cfg.latency, tn);
            // PSOLA moves one voice; the vocoder tells when the partials belong to several notes (a chord
            // whose common period the tracker follows).
            A.pvSeveralAlign.push (A.pvSeveral[(std::size_t) n]);
            const double oneNote = 1.0 - A.pvSeveralAlign.read (cfg.latency - cfg.pv.reach);
            const double target = (strategy.allowPsola || params.algorithm == Algorithm::Hybrid)
                                      ? oneNote * smoothstep (e.voiced ? e.confidence : 0.0, 0.55, 0.85)
                                            * (std::abs (holding && e.voiced ? shiftOf (e.f0Hz) : pitchSemis) <= 12.0 ? 1.0 : 0.0) * (e.f0Hz >= 70.0 ? 1.0 : 0.0)
                                      : 0.0;
            weightPsola = target + aWeight * (weightPsola - target);
            wPs = weightPsola;
        }
        if (cfg.hybrid)
        {
            // PSOLA counts only for the share of its output that is transposed (grains from voiced
            // marks); unvoiced grains pass at the original pitch, so there the phase vocoder takes over
            // at once instead of after the 50 ms weight smoothing.
            // A 4 ms crossfade instead of a step: the two engines' outputs are not phase-aligned, so
            // switching between them within one sample clicked at voicing transitions.
            A.psVoicedAlign.push (A.psVoiced[(std::size_t) n]);
            psVoicedShare = A.psVoicedAlign.read (cfg.latency - cfg.psLatency);
            voicedShareSmoothed = psVoicedShare + aVoicedShare * (voicedShareSmoothed - psVoicedShare);
            wPs *= voicedShareSmoothed;
        }
        const double wPv = cfg.usePv ? (cfg.hybrid ? 1.0 - wPs : 1.0) : 0.0;
        const double wGr = cfg.useGranular ? 1.0 : 0.0;

        double streamOut[2][2] = {};
        for (int s = 0; s < (twoStreams ? 2 : 1); ++s)
        {
            auto& st = streams[(std::size_t) s];
            for (int ch = 0; ch < st.channels; ++ch)
            {
                double y = 0.0;
                if (cfg.usePv)
                {
                    st.pvAlign[(std::size_t) ch].push (st.pvOut[(std::size_t) ch][(std::size_t) n]);
                    y += wPv * st.pvAlign[(std::size_t) ch].read (cfg.latency - cfg.pvLatency);
                }
                if (cfg.usePsola)
                {
                    st.psAlign[(std::size_t) ch].push (st.psOut[(std::size_t) ch][(std::size_t) n]);
                    y += wPs * st.psAlign[(std::size_t) ch].read (cfg.latency - cfg.psLatency);
                }
                if (cfg.useGranular)
                {
                    st.grAlign[(std::size_t) ch].push (st.grOut[(std::size_t) ch][(std::size_t) n]);
                    y += wGr * st.grAlign[(std::size_t) ch].read (cfg.latency - cfg.grLatency);
                }
                streamOut[s][ch] = y;
            }
        }
        double w0, w1;
        if (! twoStreams)
        {
            w0 = streamOut[0][0];
            w1 = A.channels == 2 ? streamOut[0][1] : w0;
        }
        else if (cfg.stereo == StereoMode::MidSide)
        {
            w0 = streamOut[0][0] + streamOut[1][0];
            w1 = streamOut[0][0] - streamOut[1][0];
        }
        else
        {
            w0 = streamOut[0][0];
            w1 = streamOut[1][0];
        }

        dryDelay[0].push (dryIn[0][(std::size_t) n]);
        dryDelay[1].push (dryIn[1][(std::size_t) n]);
        const double d0 = dryDelay[0].read (cfg.latency), d1 = dryDelay[1].read (cfg.latency);

        // With nothing to change the output is the delayed input itself, whatever the engine: PSOLA at ratio 1
        // returns the same waveform moved by a fraction of a period, which would comb with a dry signal.
        const bool neutral = staticNeutral && std::abs (ratioBuf[(std::size_t) n] - 1.0) < 1.0e-5
                             && std::abs (alphaBuf[(std::size_t) n] - 1.0) < 1.0e-5 && ! (holding && amountBuf[(std::size_t) n] > 0.0);
        neutralMix = std::clamp (neutralMix + (neutral ? bypassStep : -bypassStep), 0.0, 1.0);
        if (neutralMix >= 1.0)
        {
            w0 = d0;
            w1 = d1;
        }
        else if (neutralMix > 0.0)
        {
            w0 += neutralMix * (d0 - w0);
            w1 += neutralMix * (d1 - w1);
        }

        // AUTO LEVEL acts on the transposed signal, before mix and output gain.
        {
            const double dry[2] = { d0, d1 }, wetNow[2] = { w0, w1 };
            const double g = loudness.process (dry, wetNow, C, params.autoLevel, voiceLevel);
            w0 *= g;
            w1 *= g;
        }

        mixNow = mixTarget + aGain * (mixNow - mixTarget);
        gainNow = gainTarget + aGain * (gainNow - gainTarget);
        if (bypassMix < bypassTarget)
            bypassMix = std::min (bypassTarget, bypassMix + bypassStep);
        else if (bypassMix > bypassTarget)
            bypassMix = std::max (bypassTarget, bypassMix - bypassStep);
        fadeIn = std::min (1.0, fadeIn + fadeStep);

        double o0 = gainNow * (mixNow * w0 + (1.0 - mixNow) * d0);
        double o1 = gainNow * (mixNow * w1 + (1.0 - mixNow) * d1);
        o0 += bypassMix * (d0 - o0);
        o1 += bypassMix * (d1 - o1);
        if (bypassMix >= 1.0)
        {
            o0 = d0;
            o1 = d1;
        }
        o0 *= fadeIn;
        o1 *= fadeIn;
        channels[0][offset + n] = (float) o0;
        if (C > 1)
            channels[1][offset + n] = (float) o1;
        block.outputPeak[0] = std::max (block.outputPeak[0], (float) std::abs (o0));
        block.outputPeak[1] = std::max (block.outputPeak[1], (float) std::abs (C > 1 ? o1 : o0));

        // Monitor rings: the delayed input and the wet output are time-aligned.
        const std::size_t mi = (std::size_t) (sampleCounter & monitorMask);
        monIn[mi] = C > 1 ? 0.5 * (d0 + d1) : d0;
        monOut[mi] = C > 1 ? 0.5 * (w0 + w1) : w0;
        if (C > 1)
        {
            corrInXY += d0 * d1; corrInXX += d0 * d0; corrInYY += d1 * d1;
            corrOutXY += w0 * w1; corrOutXX += w0 * w0; corrOutYY += w1 * w1;
        }
        ++sampleCounter;
    }
}

//==================================================================================================
void ZiptaProcessor::takePrint() noexcept
{
    const bool fresh = printInbox.read (printNow);
    for (auto& st : streams)
    {
        if (fresh)
            st.pv.setVoicePrint (printNow);
        st.pv.setVoiceShare (voiceShare);
        st.pv.setBreathPulse (breathShare);
    }
}

double ZiptaProcessor::shiftOf (double f0Hz) const noexcept
{
    return heldAmount > 0.0 ? 12.0 * std::log2 (heldRatio (std::exp2 (pitchSemis / 12.0), f0Hz, 440.0 * std::exp2 ((noteSemis - 69.0) / 12.0), heldAmount)) : pitchSemis;
}

void ZiptaProcessor::controlTick() noexcept
{
    auto& A = streams[0];
    const auto& src = A.src;
    const auto e = src.query (src.time(), src.time());
    const bool audible = src.levelDb() > src.floorDb() + 20.0;
    voiceLevel = config.usePv && A.pv.lastFrameHarmonic();

    // Chord detector: share of the audible ticks of the last ~2 s with steady partials of several notes. The
    // vocoder finds steady partials outside its one-voice mode; several notes are either not periodic for the
    // tracker or do not fit the harmonic series of the period it found.
    {
        const bool several = config.usePv && ! A.pv.lastFrameHarmonic() && A.pv.polyphonicTonality() > 0.6
                             && (A.pv.severalNotesActive() || ((! e.voiced || e.confidence < 0.7) && e.aperiodicity > 0.1));
        auto& slot = chordRing[(std::size_t) chordPos];
        audibleTicks -= slot != 0 ? 1 : 0;
        chordTicks -= slot == 2 ? 1 : 0;
        slot = src.levelDb() > -60.0 ? (several ? 2 : 1) : 0; // not relative to the floor: a held chord is its own floor
        audibleTicks += slot != 0 ? 1 : 0;
        chordTicks += slot == 2 ? 1 : 0;
        chordPos = (chordPos + 1) % kChordWindow;
    }

    // Pitch spread over ~300 ms (exponential mean and variance of the pitch in cents).
    {
        if (e.voiced && e.confidence > 0.7 && e.f0Hz > 0.0)
        {
            const double c = 1200.0 * std::log2 (e.f0Hz);
            const double a = 1.0 - onePoleCoefficient (0.3, fs / kControlInterval);
            if (! pitchSpreadValid)
            {
                pitchMeanCents = c;
                pitchVarCents = 0.0;
                pitchSpreadValid = true;
            }
            const double d = c - pitchMeanCents;
            pitchMeanCents += a * d;
            pitchVarCents += a * (d * d - pitchVarCents);
            pitchSpreadCents = std::sqrt (std::max (0.0, pitchVarCents));
        }
        else
        {
            pitchSpreadValid = false;
            pitchSpreadCents = 1.0e3;
        }
        // Eco and Low Latency cannot separate close partials: chords are worth more look-ahead. The quality is
        // never changed automatically because it changes the latency.
        const bool shortFrames = config.usePv && (params.quality == QualityMode::Eco || params.quality == QualityMode::LowLatency);
        const bool chords = audibleTicks >= kChordWindow / 3 && chordTicks * 10 >= audibleTicks * 6;
        suggestedQuality = (chords && shortFrames) ? QualityMode::High : QualityMode::Count;
    }

    // Artifact Prediction Engine: risk factors and per-engine risk.
    const double shift = std::abs (e.voiced ? shiftOf (e.f0Hz) : pitchSemis);
    double formantMotion = std::abs (formantSemis) + (1.0 - params.preserve) * shift;
    for (double v : params.formantShift)
        formantMotion += 0.25 * std::abs (v);
    riskParts[0] = smoothstep (shift, 2.0, 19.0);
    riskParts[1] = audible ? 1.0 - (e.voiced ? e.confidence : 0.0) : 0.0;
    riskParts[2] = audible ? smoothstep (e.aperiodicity, 0.2, 0.45) : 0.0;
    riskParts[3] = smoothstep (src.onsetRate(), 1.0, 6.0);
    riskParts[4] = smoothstep (formantMotion, 2.0, 12.0);
    riskParts[5] = smoothstep (-(src.levelDb() - src.floorDb()), -35.0, -15.0);
    const double riskPv = 0.35 * riskParts[0] + 0.25 * riskParts[3] + 0.2 * riskParts[4] + 0.1 * riskParts[5]
                          + (params.quality == QualityMode::Eco ? 0.1 : 0.0);
    const double riskPs = 0.35 * riskParts[1] + 0.35 * riskParts[2] + 0.2 * riskParts[0] + 0.1 * riskParts[4];
    const double riskGr = 0.5 * riskParts[0] + 0.3 * riskParts[2] + 0.2 * riskParts[3];
    const double wPs = config.usePsola ? (config.hybrid ? weightPsola : 1.0) : 0.0;
    const double wPv = config.usePv ? (config.hybrid ? 1.0 - wPs : 1.0) : 0.0;
    const double wGr = config.useGranular ? 1.0 : 0.0;
    risk = clamp01 (wPv * riskPv + wPs * riskPs + wGr * riskGr);
    if (params.quality == QualityMode::LowLatency)
        recommended = riskPs < riskGr && strategy.allowPsola ? Algorithm::Psola : Algorithm::Granular;
    else
        recommended = (strategy.allowPsola && riskPs < riskPv) ? Algorithm::Psola : Algorithm::PhaseVocoder;

    // ZAIC: strategies. Manual and Assisted keep the user's settings; Adaptive adjusts.
    strategies = 0;
    double sens = std::clamp (strategy.transientSensitivity + 0.4 * (params.transientPreserve - 0.5), 0.0, 1.0);
    double blend = clamp01 (strategy.transientBlend * 2.0 * params.transientPreserve);
    smoothnessBoost = 0.0;
    correctionLimitDb = 24.0;
    if (params.integrity == IntegrityMode::Adaptive)
    {
        if (riskParts[3] > 0.5)
        {
            sens = std::min (1.0, sens + 0.2);
            blend = std::min (1.0, blend + 0.2 * params.transientPreserve);
            strategies |= kStratTransientBoost;
        }
        if (formantExcess > 0.05)
        {
            smoothnessBoost = 0.3;
            strategies |= kStratFormantSmoothing;
        }
        if (A.fp.lastCorrectionClipFraction() > 0.1)
        {
            correctionLimitDb = 18.0;
            strategies |= kStratCorrectionLimit;
        }
    }
    if (config.hybrid)
        strategies |= (wPs > 0.5) ? kStratPsolaVoice : kStratPvFallback;
    if (config.useGranular)
        strategies |= kStratLowLatency;
    if (params.preserveConsonants > 0.0 && A.fp.keepOriginalWeight() > 0.3)
        strategies |= kStratConsonantGuard;
    transientSensitivity = sens;
    transientBlend = blend;
    const auto towards = [this] (double& now, double target) {
        now = target + onePoleCoefficient (kVoiceTauS, fs / kControlInterval) * (now - target);
        if (std::abs (now - target) < 1.0e-3)
            now = target;
    };
    towards (voiceShare, params.voicePrint);
    towards (breathShare, params.breathPulse);
    for (auto& st : streams)
    {
        st.pv.setTransientSensitivity (transientSensitivity);
        st.pv.setTransientBlend (transientBlend);
    }
    takePrint();

    if (++monitorTicks >= monitorEvery)
    {
        monitorTicks = 0;
        if (monitorRead.exchange (false, std::memory_order_relaxed))
            monitorIdle = 0;
        else if (monitorIdle < (1 << 20))
            ++monitorIdle;
        if ((double) monitorIdle * kControlInterval * monitorEvery < 0.5 * fs)
            runMonitor();
    }
}

void ZiptaProcessor::runMonitor() noexcept
{
    const int mn = 1 << monitorOrder;
    const int bins = mn / 2 + 1;
    const long long newest = sampleCounter - 1;
    double winSum = 0.0;
    for (double w : monWindow)
        winSum += w;
    const double norm = 2.0 / winSum;

    auto analyse = [&] (const std::vector<double>& ring, std::vector<double>& mag, std::vector<double>& logMag, std::vector<double>& pow) {
        for (int i = 0; i < mn; ++i)
            monFrame[(std::size_t) i] = ring[(std::size_t) ((newest - mn + 1 + i) & monitorMask)] * monWindow[(std::size_t) i];
        monitorFft.forward (monFrame.data(), monSpec.data());
        for (int k = 0; k < bins; ++k)
        {
            const double m = std::abs (monSpec[(std::size_t) k]) * norm;
            mag[(std::size_t) k] = m;
            logMag[(std::size_t) k] = std::log (m + 1.0e-9);
            pow[(std::size_t) k] = m * m;
        }
    };
    analyse (monIn, monMagIn, monLogIn, monPowIn);
    analyse (monOut, monMagOut, monLogOut, monPowOut);

    // Pitch of the aligned input and of the output (same method for both).
    auto pitchOf = [&] (const std::vector<double>& ring, PitchTracker& tr) {
        const int len = tr.frameLength();
        for (int i = 0; i < len; ++i)
            outTrackFrame[(std::size_t) i] = ring[(std::size_t) ((newest - len + 1 + i) & monitorMask)];
        return tr.analyse (outTrackFrame.data());
    };
    const auto pin = pitchOf (monIn, inputTracker);
    const auto pout = pitchOf (monOut, outputTracker);

    monitorEnvelope.estimate (monLogIn.data(), pin.voiced ? pin.f0Hz : 0.0, monEnvIn.data(), 4);
    monitorEnvelope.estimate (monLogOut.data(), pout.voiced ? pout.f0Hz : 0.0, monEnvOut.data(), 4);
    // Formants of the aligned input and of the output (same estimator settings for both; separate
    // instances, since each warm-starts its root solve from its own previous frame).
    const auto& fIn = formantTrackIn.update (monitorFormantsIn.estimate (monPowIn.data()), pin.voiced);
    const auto& fOut = formantTrackOut.update (monitorFormantsOut.estimate (monPowOut.data()), pout.voiced);

    auto& snap = monitor.writeSlot();
    snap.gridMaxHz = (float) gridHz[(std::size_t) MonitorSnapshot::kPoints - 1];
    const double ratio = std::exp2 ((pin.voiced ? shiftOf (pin.f0Hz) : pitchSemis) / 12.0);
    const double alphaDisplay = std::exp2 (formantSemis / 12.0) * std::pow (ratio, 1.0 - params.preserve);
    const double binHz = fs / mn;
    constexpr double kDbPerNeper = 8.685889638065035;
    double envErr = 0.0;
    int envCount = 0;
    const double levelDb = loudness.gainDb(); // AUTO LEVEL raises or lowers the whole output envelope: not a formant error
    double fluxIn = 0.0, fluxOut = 0.0;
    for (int i = 0; i < MonitorSnapshot::kPoints; ++i)
    {
        const double f = gridHz[(std::size_t) i];
        const double fLo = i > 0 ? std::sqrt (f * gridHz[(std::size_t) i - 1]) : f;
        const double fHi = i + 1 < MonitorSnapshot::kPoints ? std::sqrt (f * gridHz[(std::size_t) i + 1]) : f;
        const int k0 = std::clamp ((int) std::floor (fLo / binHz), 0, bins - 1);
        const int k1 = std::clamp ((int) std::ceil (fHi / binHz), k0, bins - 1);
        double mi = 0.0, mo = 0.0;
        for (int k = k0; k <= k1; ++k)
        {
            mi = std::max (mi, monMagIn[(std::size_t) k]);
            mo = std::max (mo, monMagOut[(std::size_t) k]);
        }
        auto envAt = [&] (const std::vector<double>& env, double hz) {
            const double b = std::clamp (hz / binHz, 0.0, (double) bins - 1.001);
            const int j = (int) b;
            return env[(std::size_t) j] + (b - j) * (env[(std::size_t) j + 1] - env[(std::size_t) j]);
        };
        const double dbIn = amplitudeToDb (mi), dbOut = amplitudeToDb (mo);
        const double envIn = kDbPerNeper * envAt (monEnvIn, f);
        const double envOut = kDbPerNeper * envAt (monEnvOut, f);
        const double envTgt = kDbPerNeper * envAt (monEnvIn, f / alphaDisplay);
        snap.inputSpectrumDb[(std::size_t) i] = (float) dbIn;
        snap.outputSpectrumDb[(std::size_t) i] = (float) dbOut;
        snap.inputEnvelopeDb[(std::size_t) i] = (float) envIn;
        snap.outputEnvelopeDb[(std::size_t) i] = (float) envOut;
        snap.targetEnvelopeDb[(std::size_t) i] = (float) envTgt;
        if (f >= 150.0 && f <= 6000.0 && envIn > -90.0)
        {
            const double e = envOut - levelDb - envTgt;
            envErr += e * e;
            ++envCount;
        }
        fluxIn += std::max (0.0, dbIn - prevGridIn[(std::size_t) i]);
        fluxOut += std::max (0.0, dbOut - prevGridOut[(std::size_t) i]);
        prevGridIn[(std::size_t) i] = dbIn;
        prevGridOut[(std::size_t) i] = dbOut;
    }
    fluxIn /= MonitorSnapshot::kPoints;
    fluxOut /= MonitorSnapshot::kPoints;

    for (int i = 0; i < 4; ++i)
    {
        snap.inputFormantHz[(std::size_t) i] = (float) fIn[(std::size_t) i].frequencyHz;
        snap.inputFormantConf[(std::size_t) i] = (float) fIn[(std::size_t) i].confidence;
        snap.outputFormantHz[(std::size_t) i] = (float) fOut[(std::size_t) i].frequencyHz;
        snap.outputFormantConf[(std::size_t) i] = (float) fOut[(std::size_t) i].confidence;
    }

    // Pitch accuracy against the target.
    const bool bothVoiced = pin.voiced && pout.voiced && pin.confidence > 0.8 && pout.confidence > 0.8;
    const double target = pin.voiced ? pin.f0Hz * ratio : 0.0;
    const double errCents = (bothVoiced && target > 0.0) ? ratioToCents (pout.f0Hz / target) : 0.0;
    if (bothVoiced)
        pitchErrVar = 0.9 * pitchErrVar + 0.1 * errCents * errCents;

    // Formant motion of the output beyond the input's.
    if (fIn[0].frequencyHz > 0.0 && fOut[0].frequencyHz > 0.0 && prevF1In > 0.0 && prevF1Out > 0.0 && pin.voiced)
    {
        const double dOut = std::abs (std::log2 (fOut[0].frequencyHz / prevF1Out)) + std::abs (std::log2 (std::max (fOut[1].frequencyHz, 1.0) / std::max (prevF2Out, 1.0)));
        const double dIn = std::abs (std::log2 (fIn[0].frequencyHz / prevF1In)) + std::abs (std::log2 (std::max (fIn[1].frequencyHz, 1.0) / std::max (prevF2In, 1.0)));
        formantExcess = 0.9 * formantExcess + 0.1 * std::max (0.0, dOut - dIn);
    }
    prevF1In = fIn[0].frequencyHz; prevF2In = fIn[1].frequencyHz;
    prevF1Out = fOut[0].frequencyHz; prevF2Out = fOut[1].frequencyHz;

    fluxExcess = 0.9 * fluxExcess + 0.1 * std::max (0.0, fluxOut - fluxIn);
    if (fluxIn > 3.0)
        transientLoss = 0.8 * transientLoss + 0.2 * clamp01 (1.0 - fluxOut / fluxIn);

    // Partial amplitude wobble ("Phase" indicator): for the strongest input partials, the level
    // offset between each partial and its transposed output counterpart is compared with the offset
    // measured at the same input bin in the previous monitor frame. Envelope correction changes this
    // offset slowly; phase incoherence (beating, phasiness) makes it fluctuate.
    {
        std::array<int, 64> cand {};
        int nc = 0;
        for (int k = 3; k < bins - 3 && nc < (int) cand.size(); ++k)
        {
            const double m = monMagIn[(std::size_t) k];
            if (m > 1.0e-5 && m > monMagIn[(std::size_t) k - 1] && m >= monMagIn[(std::size_t) k + 1])
                cand[(std::size_t) nc++] = k;
        }
        const int top = std::min (8, nc);
        std::partial_sort (cand.begin(), cand.begin() + top, cand.begin() + nc,
                           [&] (int a, int b) { return monMagIn[(std::size_t) a] > monMagIn[(std::size_t) b]; });
        double wob = 0.0;
        int used = 0;
        for (int j = 0; j < top; ++j)
        {
            const int k = cand[(std::size_t) j];
            const int kt = (int) std::lround (k * ratio);
            double mo = 0.0;
            for (int q = std::max (1, kt - 2); q <= std::min (bins - 1, kt + 2); ++q)
                mo = std::max (mo, monMagOut[(std::size_t) q]);
            const double offset = amplitudeToDb (mo) - amplitudeToDb (monMagIn[(std::size_t) k]);
            for (int q = std::max (0, k - 1); q <= std::min (bins - 1, k + 1); ++q)
                if (prevOffsetStamp[(std::size_t) q] == monitorSerial)
                {
                    wob += std::abs (offset - prevOffset[(std::size_t) q]);
                    ++used;
                    break;
                }
            nextOffset[(std::size_t) k] = offset;
            nextOffsetValid[(std::size_t) k] = 1;
        }
        // The offsets of this frame become the reference of the next one.
        for (int k = 0; k < bins; ++k)
            if (nextOffsetValid[(std::size_t) k])
            {
                prevOffset[(std::size_t) k] = nextOffset[(std::size_t) k];
                prevOffsetStamp[(std::size_t) k] = monitorSerial + 1;
                nextOffsetValid[(std::size_t) k] = 0;
            }
        if (used > 0)
            partialWobble = 0.9 * partialWobble + 0.1 * (wob / used);
    }

    // Stereo correlation change.
    const auto corr = [] (double xy, double xx, double yy) { return (xx > 1.0e-12 && yy > 1.0e-12) ? xy / std::sqrt (xx * yy) : 1.0; };
    const double cIn = corr (corrInXY, corrInXX, corrInYY), cOut = corr (corrOutXY, corrOutXX, corrOutYY);
    stereoDiff = 0.9 * stereoDiff + 0.1 * std::abs (cOut - cIn);
    corrInXY = corrInXX = corrInYY = corrOutXY = corrOutXX = corrOutYY = 0.0;

    // Grain splices (time-domain engines), relative to the output level.
    double outRms = 0.0;
    for (int i = 0; i < mn; ++i)
        outRms += monOut[(std::size_t) i] * monOut[(std::size_t) i];
    outRms = std::sqrt (outRms / mn);
    const double splice = config.useGranular ? streams[0].gr.lastSpliceMismatch() : 0.0;

    snap.inputF0 = (float) (pin.voiced ? pin.f0Hz : 0.0);
    snap.inputConfidence = (float) pin.confidence;
    snap.outputF0 = (float) (pout.voiced ? pout.f0Hz : 0.0);
    snap.targetF0 = (float) target;
    snap.pitchErrorCents = (float) errCents;
    snap.envelopeErrorDb = (float) (envCount > 0 ? std::sqrt (envErr / envCount) : 0.0);
    auto centroid = [&] (const std::vector<double>& p) {
        double num = 0.0, den = 0.0;
        for (int k = 1; k < bins; ++k) { num += k * binHz * std::max (p[(std::size_t) k], 0.0); den += std::max (p[(std::size_t) k], 0.0); }
        return den > 0.0 ? num / den : 0.0;
    };
    const double cenIn = centroid (monPowIn), cenOut = centroid (monPowOut);
    snap.centroidShiftOct = (float) ((cenIn > 0.0 && cenOut > 0.0) ? std::log2 (cenOut / cenIn) : 0.0);
    snap.risk = (float) risk;
    for (int i = 0; i < 6; ++i)
        snap.riskParts[(std::size_t) i] = (float) riskParts[(std::size_t) i];
    snap.indicators[kIndPitchInstability] = (float) smoothstep (std::sqrt (pitchErrVar), 5.0, 40.0);
    snap.indicators[kIndFormantInstability] = (float) smoothstep (formantExcess, 0.01, 0.12);
    snap.indicators[kIndSpectralDiscontinuity] = (float) smoothstep (fluxExcess, 0.5, 4.0);
    snap.indicators[kIndTransientDegradation] = (float) smoothstep (transientLoss, 0.15, 0.6);
    snap.indicators[kIndPhaseInstability] = (float) smoothstep (partialWobble, 0.5, 4.0);
    snap.indicators[kIndGrainArtifacts] = (float) (outRms > 1.0e-5 ? smoothstep (splice / outRms, 0.05, 0.3) : 0.0);
    snap.indicators[kIndStereoIncoherence] = (float) (preparedChannels > 1 ? smoothstep (stereoDiff, 0.05, 0.3) : 0.0);
    const double wPs = config.usePsola ? (config.hybrid ? weightPsola : 1.0) : 0.0;
    snap.weightPsola = (float) wPs;
    snap.weightPv = (float) (config.usePv ? (config.hybrid ? 1.0 - wPs : 1.0) : 0.0);
    snap.weightGranular = config.useGranular ? 1.0f : 0.0f;
    snap.polyphony = (float) riskParts[2];
    snap.unvoiced = (float) streams[0].fp.unvoicedWeight();
    snap.transientRate = (float) streams[0].src.onsetRate();
    snap.stereoCorrelationIn = (float) cIn;
    snap.stereoCorrelationOut = (float) cOut;
    snap.autoLevelDb = params.autoLevel ? (float) loudness.gainDb() : 0.0f;
    snap.breathSwell = config.usePv && breathShare > 0.0 ? (float) streams[0].pv.breathSwell() : 0.0f;
    snap.voiceTrust = config.usePv ? (float) streams[0].pv.voiceTrust() : 0.0f;
    snap.latencySamples = config.latency;
    snap.strategies = strategies;
    snap.recommendedAlgorithm = (int) recommended;
    snap.recommendedQuality = suggestedQuality == QualityMode::Count ? -1 : (int) suggestedQuality;
    snap.chordShare = audibleTicks > 0 ? (float) chordTicks / (float) audibleTicks : 0.0f;
    snap.serial = ++monitorSerial;
    monitor.publish();
}

} // namespace zygote::pitch
