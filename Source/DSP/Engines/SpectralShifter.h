#pragma once

#include "DSP/Core/Fft.h"
#include "DSP/Voice/VoiceModel.h"

#include <array>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace zygote::pitch
{
/** Frequency-domain pitch shifter of the Pitch Transformation Engine (docs/MATHEMATICS.md 3.1): a phase
    vocoder whose frames are modelled as sinusoids plus a residual.

    Frames. Every frame has a reference instant c. The product of analysis and synthesis window is the same
    p = Hann^2 of length Ls (the span) around c for every frame, whatever the analysis length N: the analysis
    window reaches A = N - B samples into the past and B ahead, and the synthesis window is p / wa. So the
    latency is B + Ls / 2 - 1 and the time spread of a frame is Ls, while N (the frequency resolution) can
    change from frame to frame: long for steady chords, short after an onset, for noise and for vibrato.

    Partials. The amplitudes of the partials are the least-squares fit of window transforms W (k - w_p) to the
    spectrum (coordinate descent, strongest first); each partial is written again as W around r w_p, i.e. moved
    by its exact, fractional shift. What the model does not explain (noise, modulation) stays in the residual,
    whose regions of influence are translated by the nearest integer and rotated like their partial. In harmonic
    mode, downwards, the band half-way between two harmonics moves as (h + 1/2) f0 instead.

    Rotation. Partial p is rotated by theta_p, the accumulated difference between synthesis and analysis phase:
    d theta_p = (r - 1) (measured phase advance of p between two references).
      Harmonic mode (one voice): theta_h = h D, d D = (r - 1) (phase advance of the fundamental), so every
      period keeps the waveform of the input. f0 is acquired from the pitch tracker and then followed by the
      shifter itself from the phase advance of all harmonics, measured at the centre of gravity of wa^2, where
      a frequency error does not disturb the phase.
      Generic mode (chords, noise, anything): partials are tracked one by one, with a smoothed frequency.

    Onsets. A jump of the high-frequency energy marks an onset at a sample t0. Frames with c < t0 see only the
    signal before it and write only before it, frames with c >= t0 only after it (1 ms crossfade, normalised by
    the summed windows), and partials born there start with theta = (r - 1) w (c - t0): their phases agree at
    t0, so the attack stays an attack.

    Linked channels share partials, rotations and gains, so their level and phase differences are unchanged.
    With r = 1 and unit gain the output is the delayed input. No allocation after prepare(). */
class SpectralShifter
{
public:
    static constexpr int kMaxChannels = 2;
    using Complex = RealFft::Complex;

    /** Frame layout (sizes in samples, orders as powers of two). */
    struct Layout
    {
        int span = 2048;     // Ls
        int reach = 1024;    // B, >= Ls / 2; for an N-point analysis min (B, N / 2) is used
        int overlap = 4;     // hop = Ls / overlap
        int mainOrder = 11;  // spectrum handed to the frame callback; harmonic mode
        int minOrder = 11;   // shortest analysis of the generic mode
        int maxOrder = 13;   // longest analysis of the generic mode
        int genericStride = 1; // frames without a voice come every this many hops: eight frames per span for a voice,
                               // four for the rest
        bool operator== (const Layout&) const = default;
    };

    /** Per-frame information handed to the frame callback (formant processing, pitch, analysis). */
    struct FrameView
    {
        const double* refMagnitude = nullptr; // main spectrum of the reference signal, N / 2 + 1 magnitudes; null in
                                              // frames that keep the last gain (only the pitch is asked for)
        int numBins = 0;
        double ratio = 1.0;
        double formantRatio = 1.0;            // passed through from the caller
        double targetHz = 0.0;                // a note the output is held on (0 = none), and how much of the way there:
        double targetAmount = 0.0;            // the callback turns ratio into the one that takes f0Hz to it (heldRatio),
        double level = 1.0;                   // and sets the gain of the whole frame that keeps the power of the input
        long long centreTime = 0;             // input time of the frame's reference
        long long endTime = 0;                // input time of the newest sample
        double levelPower = 0.0;              // mean power within the span
        bool transient = false;               // the first frame after an onset
        double tonality = 0.0;                // 0 .. 1: steady partials that are not one voice (chords), previous frame
        bool severalNotes = false;            // the tracker's f0 is only the common period of several notes, previous frame
        double* gain = nullptr;               // N / 2 + 1 output gains on the main grid (pre-filled with 1), or null
        double f0Hz = 0.0;                    // written by the callback: fundamental at the reference, 0 = unknown
        double f0Confidence = 0.0;            // written by the callback
        long long f0Time = 0;                 // written by the callback: the input time f0Hz describes
        double residualGainLimit = 0.0;       // written by the callback: largest gain of what is not a harmonic (0 = none)
        // Written by the callback together with gain, on the main grid: the source bin whose envelope belongs at an
        // output bin, and what is added to that envelope (natural log). With them the harmonics of a voice are
        // rebuilt from the envelope instead of being moved and corrected with gain.
        const double* sourceMap = nullptr;
        const double* tone = nullptr;
        bool formantsFollow = true;           // the formants move with the pitch: nothing to rebuild
    };
    using FrameCallback = std::function<void (FrameView&)>;

    /** What the harmonic mode read in a frame of a voice whose harmonics are rebuilt: the levels that make its envelope. */
    struct HarmonicFrame
    {
        long long time = 0;                   // input time of the reference
        double f0Hz = 0.0;
        double slope = 0.0;                   // d ln f0 / d sample
        int count = 0;
        const double* level = nullptr;        // natural log of the amplitudes of harmonics 1 .. count
        bool whole = true;                    // no onset within the analysis, periods that do not alternate
    };
    using HarmonicTap = std::function<void (const HarmonicFrame&)>;

    /** layouts: the ones that will be used; their windows are computed here. */
    void prepare (double sampleRate, int maxOrder, int maxSpan, int numChannels, const std::vector<Layout>& layouts = {});
    /** Selects the frame layout (within the prepared maxima) and resets the state. No allocation; the windows
        of a layout that prepare() did not get are computed here (a few milliseconds). */
    void configure (const Layout& layout) noexcept;
    void reset() noexcept;

    /** Onset sensitivity 0..1 (0.5: energy four times the maximum of the last 32 ms). */
    void setTransientSensitivity (double s) noexcept { transientSensitivity = s; }
    /** Share of the untransposed signal in the first milliseconds after an onset, 0..1. */
    void setTransientBlend (double b) noexcept { transientBlend = b; }
    void setFrameCallback (FrameCallback cb) { frameCallback = std::move (cb); }
    /** Called for every frame of a rebuilt voice; for the tools and for learning a voice. It changes nothing in the output. */
    void setHarmonicTap (HarmonicTap tap) { harmonicTap = std::move (tap); }

    /** VOICE PRINT, 0 .. 1: how much of what the voice model expects between the harmonics goes into the envelope of a
        rebuilt voice (docs/MATHEMATICS.md 4.9). 0: the curve through the harmonics alone, exactly as without the model. */
    void setVoiceShare (double share) noexcept { voiceShare = share; }
    void setVoicePrint (const VoicePrint& print) noexcept { voiceReader.setPrint (print); }
    /** BREATH PULSE, 0 .. 1: how much of the breath of a rebuilt voice swells with its new periods as it does with the old
        ones in the input (docs/MATHEMATICS.md 3.1.10). 0: exactly as without it. */
    void setBreathPulse (double share) noexcept { breathShare = share; }
    /** How far the breath of the input swells once per period (0 .. about 0.7), above 3 kHz, lately. */
    [[nodiscard]] double breathSwell() const noexcept { return std::abs (breathIndex[2]); }
    /** 0 .. 1: whether the harmonics of the last frame look like a voice to the model (0 while it is not used). */
    [[nodiscard]] double voiceTrust() const noexcept { return voiceShare > 0.0 && harmonicActive ? voiceReader.trust() : 0.0; }

    /** ratio and formant ratio are sampled at frame boundaries. severalNotesPerSample receives 1 while the material
        is periodic for the tracker but its partials do not belong to one note (the state of the frame whose
        reference lies reach - 1 samples before the sample). With targetHz and targetAmount (0..1) one voice is held on
        a note whatever it sings; what has no single pitch keeps the ratio. */
    void process (const double* const* in, double* const* out, int numChannels, int numSamples, const double* ratioPerSample,
                  const double* formantRatioPerSample = nullptr, double* severalNotesPerSample = nullptr,
                  const double* targetHzPerSample = nullptr, const double* targetAmountPerSample = nullptr) noexcept;

    [[nodiscard]] int latency() const noexcept { return lay.reach + lay.span / 2 - 1; }
    [[nodiscard]] int hop() const noexcept { return hopSize; }
    [[nodiscard]] int mainFftSize() const noexcept { return 1 << lay.mainOrder; }
    /** State of the last frame (monitoring and tests). */
    [[nodiscard]] bool lastFrameHarmonic() const noexcept { return harmonicActive; }
    [[nodiscard]] int lastFrameOrder() const noexcept { return lastOrder; }
    [[nodiscard]] int onsetCount() const noexcept { return onsetTotal; }
    [[nodiscard]] double trackedF0() const noexcept { return harmonicActive ? voice.reference : 0.0; }
    /** 0..1: the material is tonal but not one voice (chords, several notes). */
    [[nodiscard]] double polyphonicTonality() const noexcept { return polyTonal; }
    [[nodiscard]] bool severalNotesActive() const noexcept { return chordConfirmed; }
    [[nodiscard]] int reach() const noexcept { return lay.reach; }
    /** Renewals of the gain per second. */
    [[nodiscard]] double gainRate() const noexcept { return fs / (hopSize * gainFrames); }

private:
    static constexpr int kMinOrder = 9, kMaxOrders = 17;
    static constexpr int kHalfLobe = 16;     // window transforms are used within +- 16 bins
    static constexpr int kTableStep = 64;    // samples per bin of the window transform table
    static constexpr int kLobe = 2 * kHalfLobe + 1;
    static constexpr int kTableSize = 2 * (kHalfLobe + 1) * kTableStep + 1;
    static constexpr int kMaxPartials = 192;
    static constexpr int kMaxTracks = 1024;

    struct WindowSet
    {
        int n = 0, past = 0, ahead = 0;      // N, A, B
        double centre = 0.0;                 // centre of gravity of wa^2 (samples from the reference)
        double sum = 1.0;                    // sum of wa (amplitude scale)
        double incoherent = 1.0;             // amplitude gain that brings a spectrum with fresh phases to its power
        std::array<Complex, 33> pairing {};  // transform of wa^2 at 0 .. 1 bins, 1 at 0: what is left of a correlation of two
                                             // bins that are not exactly as far apart as the fundamental
        std::vector<double> analysis;        // wa, index 0 = reference - A
        std::vector<double> synthesis;       // p / wa over the span
        std::vector<double> re, im;          // W on the 1 / kTableStep grid
    };

    struct Bank                              // everything that depends on span and reach only
    {
        int span = 0, reach = 0, loOrder = 0, hiOrder = -1;
        std::vector<double> product;         // p = Hann^2
        std::array<WindowSet, kMaxOrders> windows;
    };

    struct Peak
    {
        int bin = 0, lo = 0, hi = 0;         // region of influence [lo, hi]
        double w = 0.0;                      // frequency (bins)
        double theta = 0.0;
        int track = -1, age = 0;
        bool modelled = false;
    };

    struct Track
    {
        double hz = 0.0, phase = 0.0, theta = 0.0, level = 0.0;
        int age = 0;
    };

    static constexpr int kVoiceHistory = 64;
    struct Voice                             // harmonic mode
    {
        bool valid = false;
        double hz = 0.0;                     // f0 at the centre of gravity
        double slope = 0.0;                  // d ln f0 / d sample
        bool alone = false;                  // nothing between its lowest harmonics in the last frame
        double wander = 0.0;                 // cents: how far the pitch read lands from the one expected, lately
        double reference = 0.0;              // f0 at the reference
        double previousReference = 0.0;
        double rotation = 0.0;               // D
        double previousTarget = 0.0;         // the note the last frame was held on (Hz), 0 = none
        double heldFollow = 1.0;             // held on a note: share of a new reading that its harmonics take per frame
        int heldCount = 0;                   // and how many of them have an average already
        int heldGaps = 0;                    // gaps between harmonics whose least noise is known
        double turn = 0.0;                   // phase of the input's fundamental, advanced with f0
        double lean = 0.0;                   // linear phase of the tract against turn (radians per harmonic), continuous
        bool leanValid = false;
        // Alternating periods (creaky voice, or a pitch read an octave too low): level (ln) and phase of every odd
        // harmonic against its even neighbours. 0 for a plain voice; the entries of the even harmonics stay 0.
        std::array<double, kMaxPartials> oddLevel {}, oddPhase {};
        bool alternates = false, lowered = false; // the grid lies an octave below the tracker's pitch
        bool newGrid = false; // the octave of the grid changed: the alternation is taken as measured, not eased in
        double evidence = 0.0;               // 0..1: the odd harmonics lie lower throughout, not here and there
        int weakOdd = 0, strongMiddle = 0;   // consecutive frames that ask for the higher / the lower octave
        int sameAgain = 0;                   // lowered grid: consecutive frames whose periods do not alternate
        int order = 0, count = 0, mismatch = 0, doubt = 0;
        std::array<double, kMaxPartials> phase {}, level {};
        std::array<std::pair<long long, double>, kVoiceHistory> history {}; // (reference, f0) of the last frames
        int frames = 0;
        std::array<double, kMaxPartials> deviation {}; // of each partial from h f0 (cents), averaged
        double inharmonicity = 0.0;          // their energy-weighted RMS (cents)
        double deviationWeight = 0.0;        // 1 - e^{-time / averaging time}
        double meanCents = 0.0, spreadCents2 = 0.0; // mean and variance of the pitch over the same time
        int oddFrames = 0, betweenFrames = 0; // consecutive frames that do not fit one harmonic series / with other partials
        long long blockedUntil = 0, chordUntil = 0; // no harmonic mode before this time; several notes until
    };

    struct Control { double ratio = 1.0, formantRatio = 1.0, targetHz = 0.0, targetAmount = 0.0; };
    void processFrame (int channels, const Control& control) noexcept;
    void detectOnset (double reference) noexcept;
    void detectTrill() noexcept;
    [[nodiscard]] Layout checked (const Layout& layout) const noexcept;
    [[nodiscard]] const Bank* findBank (const Layout& layout) const noexcept;
    void buildBank (Bank& b, const Layout& layout) const;
    void buildWindow (Bank& b, int order) const;
    void loadSpectra (int order, int channels, long long c, const double* gate) noexcept;
    [[nodiscard]] Complex windowTransform (const WindowSet& w, double offset) const noexcept;
    void lobeOf (const WindowSet& w, double freq, double* re, double* im, int& first) const noexcept;
    void prepareLobes (const WindowSet& w, int count, const double* freq, int bins) noexcept;
    void solve (int count, const int* order, Complex* residualSpectrum, Complex* amplitudes, int bins, int iterations) const noexcept;
    void fitModel (const WindowSet& w, int count, int channels, int bins, int refBins) noexcept;
    void addPartial (const WindowSet& w, double freq, Complex a, Complex* outSpectrum, int bins) const noexcept;
    static void translate (const Complex* from, Complex* to, int lo, int hi, int shift, double angle, const double* g, int bins) noexcept;
    void gridGain (int bins) noexcept;
    [[nodiscard]] double attackShare (long long when) const noexcept;
    bool harmonicFrame (int channels, const Control& control, double trackerHz, long long trackerTime, bool gated, bool fresh) noexcept;
    [[nodiscard]] double refineF0 (double hz, int bins) const noexcept;
    [[nodiscard]] bool tracksHarmonic (double hz) const noexcept;
    [[nodiscard]] bool voiceMayStart (double f0, double confidence, long long c) const noexcept;
    [[nodiscard]] bool notOneVoice (double f0, long long c) const noexcept;
    void describeTract (int count, int channels, double f0Hz) noexcept;
    struct OddStats { double mean = 0.0, spread = 0.0, present = 1.0; };
    [[nodiscard]] OddStats oddAgainstEven (int count, double f0Hz) const noexcept;
    [[nodiscard]] double middleAgainstHarmonics (const WindowSet& w, int count, double f0Hz) const noexcept;
    [[nodiscard]] double alternationAt (long long c, double period, int channels) const noexcept;
    void changeOctave (double factor) noexcept;
    [[nodiscard]] static double at (const std::array<double, kMaxPartials>& v, int h, int count) noexcept
    {
        return (h & 1) == 0 ? 0.0 : v[(std::size_t) (h <= count ? h : (count & 1) != 0 ? count : std::max (1, count - 1)) - 1];
    }
    [[nodiscard]] static double through (const std::array<double, kMaxPartials>& levels, double u, int count) noexcept;
    [[nodiscard]] double tractLevel (double u, int count) const noexcept;
    [[nodiscard]] double pulsePhase (double u, double f0Hz) const noexcept;
    void listenToBreath (const WindowSet& w, int channels, int count, double f0Hz) noexcept;
    [[nodiscard]] static double betweenBands (double hz, int& band) noexcept;
    [[nodiscard]] double tractPhase (double u, int count, double f0Hz) const noexcept;
    [[nodiscard]] double onMainGrid (const std::vector<double>& v, double bin) const noexcept;
    void rebuildVoice (const WindowSet& w, int channels, double ratio, int count, double f0Hz, bool gated, double still) noexcept;
    void genericFrame (int channels, double ratio, double harmonicHz, bool gated, bool fresh) noexcept;
    int chooseOrder (int channels, long long c, long long room) noexcept;
    [[nodiscard]] double gainAt (double hz) const noexcept;

    double fs = 48000.0;
    int preparedChannels = 1, preparedOrder = 13, preparedSpan = 4096;
    Layout lay;
    int hopSize = 512;
    double transientSensitivity = 0.5, transientBlend = 0.0;
    FrameCallback frameCallback;
    HarmonicTap harmonicTap;

    std::array<RealFft, kMaxOrders> ffts;
    std::vector<Bank> banks;                 // the last one is for layouts not announced in prepare()
    const Bank* bank = nullptr;
    double weightFloor = 0.05;
    std::vector<double> spanGate, analysisGate;

    std::array<std::vector<double>, kMaxChannels> ring, acc;
    std::vector<double> weight;
    std::vector<Control> controls;           // of the last samples
    int controlLead = 0;
    int ringMask = 0, accMask = 0;
    long long t = -1;                        // newest input time

    // Spectra of the current analysis (channels, their mean) and work buffers.
    int specOrder = 0;
    bool channelsEqual = false;
    std::array<std::vector<Complex>, kMaxChannels> spectrum, residual, output;
    std::vector<Complex> refSpectrum, refResidual;
    std::vector<double> refMagnitude, mainMagnitude, gain, timeBuffer;
    std::vector<double> binGain, limitedGain; // gain on the current grid; the same below the residual limit
    bool unityGain = true;
    std::array<std::vector<Complex>, kMaxChannels> amplitude;
    std::vector<Complex> refAmplitude;
    std::vector<double> lobeRe, lobeIm;      // window transforms of the partials being fitted
    std::vector<int> lobeFirst, solveOrder;
    std::vector<double> lobeEnergy;
    std::array<double, kMaxPartials> partialFreq {}, harmonicPhase {};
    std::array<int, kMaxPartials> modelIndex {};
    std::array<Complex, kMaxTracks> peakAmplitude {};
    std::array<double, kMaxTracks> peakGain {};
    double residualLimit = 0.0;
    // Rebuilding the harmonics of a voice (docs/MATHEMATICS.md 3.1.5).
    bool rebuild = false;
    std::vector<double> formantMap, formantTone;         // from the frame callback, main grid
    int tractOrder = 11;                                 // grid of the envelope: 2^order points up to fs
    std::vector<double> tractLog, tractMinimumPhase, tractCepstrum;
    std::vector<Complex> tractSpectrum;
    std::array<double, kMaxPartials> harmonicLog {}, harmonicExtra {}; // ln level; phase beyond minimum phase and lean
    // VOICE PRINT: the curve the model expects, at the harmonics; its share in this frame; how much louder the frame is
    // than that curve (ln); the pitch they belong to.
    VoiceReader voiceReader;
    std::array<double, kMaxPartials> harmonicShape {};
    double voiceShare = 0.0, shapeShare = 0.0, shapeGain = 0.0, tractHz = 0.0;
    // BREATH PULSE: complex correlation of the breath with itself one fundamental away, per band, against the pulses.
    static constexpr int kBreathBands = 4;
    std::array<Complex, kBreathBands> breathIndex {}, breathStep {}; // breathStep: how much later or earlier the pulses of a band
                                         // are than those of the strong low harmonics, as a turn per harmonic
    std::array<double, kMaxPartials + 1> breathLate {}; // the same added up, per harmonic
    double breathShare = 0.0;
    std::vector<Complex> phasors, freshNoise; // unit phasors; those drawn for this frame, one per bin
    std::vector<double> gapFloor;                        // noise between the harmonics (mean power per gap)
    std::array<std::vector<double>, kMaxChannels> heldFloor; // held note: its least share of the harmonics lately, per gap
    std::array<double, kMaxPartials + 1> harmonicSpread {}; // held note: what the voice's movement spread around harmonic h (ln)
    std::array<double, 512> heldLevel {}, heldPhase {};  // held note: averaged tract at output harmonic m (ln, radians)
    struct RebuildRead { int from = -1; bool noise = false, fill = false, turned = false, swells = false; Complex turn {}, swell {}; }; // per output bin of a rebuilt voice
    struct RebuildValue { Complex c {}, around {}, turn {}; double target = 0.0, size = 0.0; int lo = 0, hi = -1, h = 0; bool partial = false; }; // per output harmonic
    std::vector<RebuildRead> rebuildRead;
    std::vector<RebuildValue> rebuildValue;
    int mainBins = 0;
    double gainRatio = 1.0;                  // the ratio the gain was made for
    int gainFrames = 1, gainAge = 0;         // frames per renewal of the gain

    std::vector<Peak> peaks;
    int peakCount = 0;
    std::vector<Track> tracks, nextTracks;
    int trackCount = 0;
    Voice voice;
    bool harmonicActive = false, severalNotes = false, chordConfirmed = false;
    int severalFrames = 0;
    int lastOrder = 0, genericOrder = 0, orderAge = 0;
    double polyTonal = 0.0;
    std::array<double, kMaxOrders> concentration {}; // log2 C_N relative to the shortest analysis, smoothed
    long long concentrationRoom = 0;
    int measuredOrder = 0;                   // longest analysis read since the last onset

    // Onsets.
    static constexpr int kOnsetBlocks = 24, kOnsetHistory = 8;
    int blockSize = 64, blockFill = 0, blockCount = 0;
    double blockEnergy = 0.0, previousRef = 0.0;
    std::array<double, kOnsetBlocks> blockHistory {};
    std::vector<double> emphasised;          // squared pre-emphasised signal of the last two blocks
    std::array<long long, kOnsetHistory> onsets {};
    int onsetTotal = 0;
    double onsetClock = 0.0;                 // integral of (r - 1) dt since the last onset (seconds)
    double onsetAge = 0.0;                   // time since the last onset (seconds)
    long long lastCentre = 0;
    long long outputCentre = 0; // reference of the last frame that was made (frames between two of the stride are not)
    long long tractCentre = 0;  // reference of the frame whose envelope gave the minimum phase
    double frameHop = 0.0;      // samples from that frame to this one
    bool freshCarry = false;    // an onset in a frame that was not made belongs to the next one

    // Trills (level modulated at 15 .. 40 Hz).
    static constexpr int kTrillWaves = 6, kLevelBlocks = 16;
    std::array<double, kLevelBlocks> levelBlocks {}; // mean power of the last blocks
    double levelEnergy = 0.0, trillPeak = 0.0;
    std::array<std::array<double, 2>, 2> trillState {};
    int trillWaves = 0, trillLength = 0;
    bool trillPositive = false;
};

} // namespace zygote::pitch
