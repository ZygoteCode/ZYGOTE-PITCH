#pragma once

#include "DSP/Analysis/SourceTracker.h"
#include "DSP/Analysis/SpectralEnvelope.h"
#include "DSP/Core/Buffers.h"
#include "DSP/Engines/PsolaShifter.h"
#include "DSP/Engines/SpectralShifter.h"
#include "DSP/ZIPTA/FormantProcessor.h"
#include "DSP/ZIPTA/LoudnessMatcher.h"
#include "DSP/ZIPTA/Telemetry.h"
#include "DSP/ZIPTA/ZiptaParameters.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace zygote::pitch
{
/** ZYGOTE Identity-Preserving Transformation Architecture — top-level processor.

    Coordinates the Source Characterization (SourceTracker), Pitch Transformation (phase vocoder,
    PSOLA, granular), Formant Preservation/Transformation and Identity Preservation
    (FormantProcessor), Artifact Prediction (risk estimate), Artifact Suppression and ZAIC
    (adaptive strategies), Temporal Continuity (smoothing, crossfades, latency alignment) and
    Reconstruction & Verification (output analysis and indicators). Signal flow and equations:
    docs/ARCHITECTURE.md, docs/MATHEMATICS.md.

    Real-time contract: all memory is allocated in prepare(); process() never allocates, locks or
    performs I/O. Processing runs in chunks aligned to a global 256-sample control grid and every
    engine sees pitch estimates through causal queries, so the output does not depend on the host
    block size. The reported latency depends on the quality and algorithm (latencyFor()). */
class ZiptaProcessor
{
public:
    static constexpr int kMaxChannels = 2;
    static constexpr int kControlInterval = 256;

    /** Bit field of the ZAIC strategies currently active. */
    enum Strategy : int
    {
        kStratPsolaVoice       = 1 << 0, // confident monophonic voice routed to PSOLA (hybrid)
        kStratPvFallback       = 1 << 1, // uncertain / polyphonic material routed to the phase vocoder
        kStratTransientBoost   = 1 << 2, // dense onsets: stronger transient handling
        kStratFormantSmoothing = 1 << 3, // unstable formants: more envelope smoothing
        kStratCorrectionLimit  = 1 << 4, // envelope correction clipping: lower correction limit
        kStratConsonantGuard   = 1 << 5, // unvoiced frames keep their original envelope
        kStratLowLatency       = 1 << 6, // granular low-latency path
    };

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset() noexcept;
    void setParameters (const ZiptaParameters& p) noexcept;
    [[nodiscard]] const ZiptaParameters& getParameters() const noexcept { return params; }

    /** In-place processing of 1 or 2 channels. */
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    [[nodiscard]] int getLatencySamples() const noexcept { return config.latency; }
    /** Latency (samples) of a parameter set at a sample rate, without processing. */
    static int latencyFor (const ZiptaParameters& p, double sampleRate) noexcept;

    [[nodiscard]] const BlockTelemetry& getBlockTelemetry() const noexcept { return block; }
    /** The newest pitch reading of the input (audio thread). */
    [[nodiscard]] const SourceTracker::Entry& latestPitch() const noexcept { return streams[0].src.latest(); }
    /** The engine these settings run on (Auto resolved). */
    static Algorithm engineFor (const ZiptaParameters& p) noexcept { return resolve (p, 48000.0, kMaxChannels).resolved; }
    /** The print VOICE PRINT uses (one that is not learned: the general voice). Any thread but the audio thread, one at a
        time; taken over at the next control tick. */
    void setVoicePrint (const VoicePrint& print) noexcept
    {
        printInbox.writeSlot() = print;
        printInbox.publish();
    }
    /** The harmonics read in every frame of a rebuilt voice (first stream): for the tools and for learning a voice. */
    void setHarmonicTap (SpectralShifter::HarmonicTap tap) { streams[0].pv.setHarmonicTap (std::move (tap)); }
    /** GUI thread: copies the newest monitor snapshot; false if none since the last call. */
    bool readMonitor (MonitorSnapshot& out) noexcept
    {
        // The monitor is only computed while something reads it: half a second after the last read (the editor
        // closed) it stops, and it costs nothing.
        monitorRead.store (true, std::memory_order_relaxed);
        return monitor.read (out);
    }

private:
    struct Config
    {
        SpectralShifter::Layout pv;
        bool usePv = true, usePsola = false, useGranular = false;
        bool hybrid = false;
        Algorithm resolved = Algorithm::PhaseVocoder;
        StereoMode stereo = StereoMode::Linked;
        int channels = 2;
        int latency = 2047;
        int pvLatency = 2047, psLatency = 0, grLatency = 0;
        bool operator== (const Config&) const = default;
    };
    static Config resolve (const ZiptaParameters& p, double sampleRate, int channels) noexcept;

    struct Stream
    {
        SpectralShifter pv;
        PsolaShifter ps;
        GranularShifter gr;
        FormantProcessor fp;
        SourceTracker src;
        int channels = 1;
        std::array<std::vector<double>, kMaxChannels> in, pvOut, psOut, grOut;
        std::array<DelayLine, kMaxChannels> pvAlign, psAlign, grAlign;
        std::vector<double> psVoiced;   // PSOLA voiced share per output sample (hybrid blend)
        DelayLine psVoicedAlign;
        std::vector<double> pvSeveral;  // 1 where the vocoder finds several notes (hybrid blend)
        DelayLine pvSeveralAlign;
        double voicedLevelDb = -120.0;
        double heldHz = 0.0;            // FIXED NOTE: the last pitch that was sure, and when
        long long heldTime = 0;
    };

    void applyConfig (const Config& c) noexcept;
    void processChunk (float* const* channels, int numChannels, int offset, int len) noexcept;
    void controlTick() noexcept;
    void runMonitor() noexcept;
    void setupStream (Stream& s, int index) noexcept;
    [[nodiscard]] FormantSettings formantSettingsFor (int streamIndex) const noexcept;

    double fs = 48000.0;
    int preparedChannels = 2;
    bool prepared = false;
    ZiptaParameters params;
    ModeStrategy strategy = strategyFor (ProcessingMode::Vocal);
    Config config;
    std::array<Stream, 2> streams;

    // Per-chunk buffers.
    std::vector<double> ratioBuf, alphaBuf, targetBuf, amountBuf, granularBuf, slopeBuf;
    std::array<std::vector<double>, kMaxChannels> dryIn, wet;
    std::array<DelayLine, kMaxChannels> dryDelay;
    LoudnessMatcher loudness;

    // Smoothed controls and temporal continuity.
    double pitchSemis = 0.0, formantSemis = 0.0, aParam = 0.0;
    /** What is left of the way from the previous note to the new one (semitones), run off linearly. */
    struct Glide
    {
        double offset = 0.0, step = 0.0;
        int left = 0;
        void start (double jump, double samples) noexcept
        {
            offset += jump;
            left = (int) samples;
            step = left > 0 ? offset / left : 0.0;
            if (left <= 0)
                offset = 0.0;
        }
        void stop() noexcept { offset = step = 0.0; left = 0; }
        double next() noexcept
        {
            if (left > 0)
                offset = --left > 0 ? offset - step : 0.0;
            return offset;
        }
    };
    Glide keyGlide, noteGlide;          // of the transposition by MIDI notes, and of the fixed note
    double noteSemis = 48.0;            // the fixed note, smoothed (MIDI note number)
    double heldAmount = 0.0;            // FIXED NOTE, smoothed: 0 = the plain transposition, exactly
    [[nodiscard]] double noteTarget (const ZiptaParameters& p) const noexcept { return p.midiNote >= 0 ? (double) p.midiNote : p.fixedPitch; }
    [[nodiscard]] double shiftOf (double f0Hz) const noexcept; // semitones the voice is moved by now
    TripleBuffer<VoicePrint> printInbox;
    VoicePrint printNow;
    void takePrint() noexcept;
    double voiceShare = 0.0, breathShare = 0.0; // VOICE PRINT and BREATH PULSE, smoothed at the control ticks
    double mixNow = 1.0, gainNow = 1.0, bypassMix = 0.0, bypassStep = 0.0, aGain = 0.0;
    double neutralMix = 0.0; // 1: nothing to change, the delayed input passes
    double fadeIn = 1.0, fadeStep = 0.0;
    double lfoPhase = 0.0;
    double weightPsola = 0.0, aWeight = 0.0;
    double voicedShareSmoothed = 0.0, aVoicedShare = 0.0; // PSOLA voiced share, 4 ms crossfade
    long long sampleCounter = 0;

    // ZAIC state.
    int strategies = 0;
    double risk = 0.0;
    std::array<double, 6> riskParts {};
    double transientSensitivity = 0.5, transientBlend = 0.0, smoothnessBoost = 0.0, correctionLimitDb = 24.0;
    Algorithm recommended = Algorithm::Auto;

    // Chord detector (control rate): audible ticks of the last ~2 s and how many hold several notes.
    static constexpr int kChordWindow = 384;
    std::array<std::uint8_t, kChordWindow> chordRing {}; // 0 = silent, 1 = audible, 2 = several notes
    int chordPos = 0, audibleTicks = 0, chordTicks = 0;
    QualityMode suggestedQuality = QualityMode::Count;
    // Pitch spread (cents, standard deviation of 1200 log2 f0 over ~300 ms of confidently voiced ticks):
    // vibrato and glides raise it; it gates the harmonic-peak envelope (FormantProcessor).
    double pitchMeanCents = 0.0, pitchVarCents = 0.0, pitchSpreadCents = 1.0e3;
    bool pitchSpreadValid = false;

    // Monitor (Reconstruction & Verification).
    int monitorOrder = 11, monitorTicks = 0, monitorEvery = 8;
    std::vector<double> monIn, monOut, monFrame, monWindow, monMagIn, monMagOut, monLogIn, monLogOut, monEnvIn, monEnvOut;
    std::vector<double> monPowIn, monPowOut, prevGridIn, prevGridOut;
    std::vector<RealFft::Complex> monSpec;
    int monitorMask = 0;
    RealFft monitorFft;
    SpectralEnvelope monitorEnvelope;
    FormantEstimator monitorFormantsIn, monitorFormantsOut;
    FormantTracker formantTrackIn, formantTrackOut;
    PitchTracker outputTracker, inputTracker;
    std::vector<double> outTrackFrame, prevOffset, nextOffset;
    std::vector<long long> prevOffsetStamp;
    std::vector<char> nextOffsetValid;
    std::array<double, MonitorSnapshot::kPoints> gridHz {};
    double pitchErrVar = 0.0, formantExcess = 0.0, fluxExcess = 0.0, transientLoss = 0.0, partialWobble = 0.0,
           stereoDiff = 0.0, spliceLevel = 0.0;
    double prevF1Out = 0.0, prevF2Out = 0.0, prevF1In = 0.0, prevF2In = 0.0;
    double corrInXY = 0.0, corrInXX = 0.0, corrInYY = 0.0, corrOutXY = 0.0, corrOutXX = 0.0, corrOutYY = 0.0;
    long long monitorSerial = 0;
    TripleBuffer<MonitorSnapshot> monitor;
    std::atomic<bool> monitorRead { false };
    int monitorIdle = 1 << 20; // monitor intervals since the last read
    bool voiceLevel = false;   // AUTO LEVEL follows a rebuilt voice faster; read at the control ticks, so that the
                               // output does not depend on the host's block size

    BlockTelemetry block;
};

} // namespace zygote::pitch
