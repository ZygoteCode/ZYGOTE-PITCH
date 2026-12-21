# ZYGOTE PITCH

**Pitch and formant shifting for voices and instruments — ZIPTA (ZYGOTE Identity-Preserving Transformation Architecture).**

ZYGOTE PITCH is an open-source VST3 pitch shifter that treats pitch and formants as two separate, measurable
quantities. It moves the fundamental while keeping, or deliberately reshaping, the spectral envelope that carries
vowel identity and timbre. It reports what it does through real analysis displays, not decorative meters, and every
claim below comes from a test or a measurement in this repository.

![ZYGOTE PITCH](docs/images/zygote-pitch-ui.png)

## Features

- **Five engines.**
  - **Phase vocoder** for any material, chords and mixes included. It models each frame as sinusoids plus a residual
    and chooses the analysis length by itself: long on steady chords, short after attacks and under vibrato, always
    with the same latency. The harmonics of one voice turn together, so each period keeps its original waveform (no
    phasiness, with vibrato too); the partials of a chord are moved one by one.
  - Pitch-synchronous **TD-PSOLA** for monophonic voice. Vocal fry, lip trills and rough onsets that the tracker
    cannot call voiced keep the last valid period and are transposed instead of passing through.
  - **Granular** shifter: 12.5 ms and little CPU, formants follow the pitch.
  - **Hybrid** blend that uses PSOLA where a voice is confidently monophonic and the phase vocoder elsewhere.
  - **Auto**, which follows the mode.
- **Formant control.**
  - **Preserve** (0–100 %): keep the vowels in place, let them follow the pitch, or anything in between, since a
    partial follow often sounds more natural on large shifts.
  - **Formant** shift at unchanged pitch.
  - **Link** formants to the pitch.
  - Individual **F1–F4 shift and gain**, scaled by the tracker's confidence.
  - Formant **intensity**, spectral **tilt** and **brightness compensation**.
- **Low latency with formants:** 10.6 ms, vowels stay in place.
- **AUTO LEVEL:** the transposed signal keeps the loudness of the input (K-weighted, up to 12 dB). With the formants held
  a shift up loses level; the button shows the gain in use.
- **Probabilistic pitch tracking.** YIN candidates weighted over a range of thresholds and followed by a causal
  hidden Markov model (after pYIN), with no added latency. Octaves are decided by the harmonics themselves and by the
  register of the voice; measured against laryngograph recordings.
- **Identity protection.** Unvoiced consonants and breaths keep their original envelope. Attacks keep their shape: frames
  never mix the sound before and after one. High voices and falsetto, whose harmonics are few, use an envelope through
  the harmonic peaks.
- **Chord hint.** Eco and Low Latency are too short-sighted for chords; when you play one, a **USE HIGH QUALITY** button
  appears.
- **ZAIC integrity control.**
  - Manual: nothing changes on its own.
  - Assisted: recommends an engine.
  - Adaptive: engine blend, transient handling, envelope smoothing and correction limit follow the measured artifact
    risk.
- **Monitors.**
  - **Formant monitor:** input and output spectra; input, target and output envelopes; tracked F1–F4.
  - **Pitch monitor:** input, target and output fundamental, error in cents.
  - **Artifact monitor:** seven separate, explained indicators, plus the risk estimate with its six factors and the
    engine blend.
- **7 modes:** Transparent, Vocal, Polyphonic, Monophonic, Transient Preserve, Creative, Extreme.
- **Stereo:** Linked, Independent, Mid/Side.
- **Modulation:** free or tempo-synced LFO for pitch and formants.
- **MIDI:** pitch bend (±1–24 st) and note transposition (relative to middle C, last note priority).
- **A/B** comparison, resizable editor (960×640 to 1920×1280), click-free bypass.
- **257 factory presets** in 22 categories, each with a description, intended source, intended result and limitations
  ([list](docs/PRESETS.md)).

![Formant page](docs/images/zygote-pitch-formants.png)

## Quality profiles and latency (48 kHz)

The latency is reported to the host, which compensates it. Presets never change the quality profile.

| Quality | Phase vocoder latency | Longest analysis | Notes |
|---|---|---|---|
| Low Latency | 10.6 ms | 8192 | Live use, formants preserved; not for chords |
| Eco | 42.6 ms | 4096 | Less resolution on chords |
| Balanced | 42.6 ms | 16384 | Default |
| High Quality | 85.3 ms | 16384 | Dense chords, strings, polyphonic instruments |
| Ultra | 85.3 ms | 16384 | More overlap |
| Offline Master | 170.6 ms | 16384 | Mixdown |

The quality sets how far the engine looks ahead. On synthetic vowels a single voice measures the same from Low Latency up; the look-ahead
pays when partials are close to each other. PSOLA and Hybrid (what Auto uses in the Vocal and Monophonic modes) run at
82.2 ms and the granular engine at 12.5 ms. The reported latency is the largest of the active engines.

## Measured results

From the C++ test suites and the Python validation ([`docs/VALIDATION.md`](docs/VALIDATION.md), Italian) on synthetic
signals with known ground truth, at 48 kHz.

**Pitch accuracy.** Specification matrix: 9 fundamentals from 55 to 1760 Hz × ±1, 2, 5, 7, 12, 24 semitones (108
cases per configuration). Measured as periodicity on the latency-aligned output.

| Configuration | Result |
|---|---|
| Phase vocoder, High Quality | all 108 cases within 0.005 cents |
| Phase vocoder, Balanced | 101 cases within 1 cent; the transposed fundamental is exact everywhere, but at 55 Hz the 2048-point frame cannot resolve the harmonics and the output turns partly inharmonic (up to 6.3 cents, 3 cases without measurable periodicity): use High Quality for very low fundamentals |
| PSOLA | within 1.6 cents from 60 Hz up; below 60 Hz the input passes untransposed by design, and Auto / Hybrid use the phase vocoder there |
| Granular | all 108 cases within 3.1 cents |

**Formant preservation.** Synthetic /a/ vowel, output harmonic levels against the analytic envelope.

| Shift | With preservation | Without |
|---|---|---|
| up to ±7 semitones, f0 110–220 Hz | 1.8–5.0 dB RMS | 7.1–10.9 dB |
| ±12 semitones, f0 110–220 Hz | 2.2–4.9 dB (0.1.1: 6.4–7.4 dB) | 13.5–15.1 dB |
| ±5 and ±12 semitones, f0 330–587 Hz (high voice, falsetto) | 0.5–3.5 dB (0.1.1: 4.2–10.0 dB) | 7.2–15.9 dB |

**Phasiness.** Source-filter vowel with natural phase, phase relations between harmonics against the input's (exact
resampling: 0°): 0.0–0.4° on steady vowels (0.1.1: 62–128°), 14–48° with ±50-cent vibrato (0.1.1: 70–97°); pulse
sharpness in 1.5–5 kHz within 0.2 dB of exact resampling on steady vowels (0.1.1: up to 6.1 dB lower).


**Integrity.**

- Neutral settings return the input exactly (null test error 0).
- An impulse comes out exactly at the reported latency.
- The output is identical for any host block size.
- No allocation in the audio path.
- The built VST3 loads and processes correctly in a VST3 host at 44.1, 48, 96 and 192 kHz.

**Real singing (VocalSet).** 200 recordings from VocalSet (20 singers × 10 techniques: belt, breathy, vocal fry,
lip trill, vibrato, straight and fast scales, messa di voce, speech; Wilkins et al., ISMIR 2018, CC BY 4.0, not
distributed here), 3200 renders. Details in [`docs/VALIDATION_VOCALSET.md`](docs/VALIDATION_VOCALSET.md) (Italian).

- **Pitch:** at ±5 semitones every engine's gross error rate (0.3–0.9 % of frames off by more than 50 cents, pooled
  over frames) matches the measurement floor (0.7–1.0 %, the same estimator on exactly resampled input). At
  ±12 semitones the engines stay below the floor (0.9–1.5 % against 2.6–4.5 %).
- **Formants:** with preservation, the long-term spectral envelope stays about twice as close to the input
  (5.2–6.5 dB against 10.7–11.2 dB without). Phase vocoder at −12 / +12 semitones: 5.5 / 11.1 dB (0.1.1: 7.3 /
  12.0 dB).
- **Forced PSOLA on lip trills and vocal fry:** frames left at their own pitch from 6–8 % to 3–5 % (lip trill) and from
  19–27 % to 15–20 % (fry; part of what remains is the estimator jumping between pulse rate and formant ringing).
- **Glitches:** no click in the phase vocoder; at most about one every 75 s of audio in the other engines (onsets
  after silence, lip trills and vocal fry). No non-finite output in 3200 renders.
- **Regression check:** against the frozen 0.1.1 results, 30 measures improve and 4 move beyond tolerance, each
  explained in [`docs/DEVELOPMENT_LOG.md`](docs/DEVELOPMENT_LOG.md) (measurement effects of the larger formant
  corrections, cleaner output on long tones, and click counts moving between techniques with the same total).

**CPU.** One core of the development machine, stereo, +5 semitones, fastest of three runs, measured on version
0.1.1 with an idle machine; 0.2.0 adds about 0.4 % of a core for the probabilistic pitch tracker (1.5 → 1.9 % per
tracker at 48 kHz) and 0.02 % for the harmonic phase locking, both measured interleaved in one process.

| Engine | Quality | CPU (0.1.1 + measured 0.2.0 increment) |
|---|---|---|
| Phase vocoder | Balanced / High Quality / Ultra | 10.4 / 10.5 / 18.0 % |
| Hybrid | Balanced | 10.9 % |
| PSOLA | — | 3.4 % |
| Granular | — | 3.3 % |

The validation uses synthetic signals and recorded singing (VocalSet). No listening test has been run yet, and low
measured errors do not rule
out audible artifacts. Large shifts (beyond about ±7 semitones) remain audible with any method.

## Installation (Windows 10/11 x64)

1. Download `ZYGOTE-PITCH-v0.2.0-windows-x64-VST3.zip` from the
   [releases](https://github.com/ZygoteCode/ZYGOTE-PITCH/releases).
2. Copy the `ZYGOTE PITCH.vst3` folder to `C:\Program Files\Common Files\VST3\`.
3. Rescan plug-ins in your host. The plug-in appears as **ZYGOTE PITCH** by ZygoteCode, category Fx | Pitch Shift.
   For MIDI control, route a MIDI track to it.

A standalone application is in the `Standalone` zip. The binaries are not code-signed and need no Visual C++
redistributable.

## Building from source

Requirements: Windows 10/11, Visual Studio 2022 or newer with the C++ workload (its bundled CMake and Ninja are used),
PowerShell.

```powershell
.\scripts\fetch_dependencies.ps1   # JUCE 9.0.7 and Catch2 3.16.1 at pinned versions into External/
.\scripts\build.ps1                # configure, build (Release) and run the tests
.\scripts\package_release.ps1      # zips under dist/ with licence, notices and checksums
```

Validation (needs Python 3.11+ with NumPy and SciPy, for example through `uv venv .venv`):

```powershell
.venv\Scripts\python Analysis\Python\validate.py
.venv\Scripts\python Analysis\Python\report.py
```

Real-voice evaluation, with a local copy of VocalSet 1.1 (its `FULL` folder):

```powershell
.venv\Scripts\python Analysis\Python\vocalset_eval.py --root "<path>\VocalSet\FULL"
.venv\Scripts\python Analysis\Python\vocalset_report.py
```

## Documentation

Written in Italian, like the rest of the project documentation.

| Document | Content |
|---|---|
| [User manual](docs/USER_MANUAL.md) | Controls, monitors, advice, known limits |
| [Validation](docs/VALIDATION.md) | Every measured number, with the method |
| [Real-voice validation](docs/VALIDATION_VOCALSET.md) | VocalSet results by engine and singing technique |
| [Mathematics](docs/MATHEMATICS.md) | The formulas implemented, with sources |
| [Architecture](docs/ARCHITECTURE.md) | Layers, the nine ZIPTA engines in the code, real-time contract |
| [Measurement protocol](docs/MEASUREMENT_PROTOCOL.md) | What is tested and why |
| [Research](docs/RESEARCH.md) | Products, literature, user complaints and the decisions taken ([full report](docs/research/reports/Pitch%20shifting%20e%20formanti.md)) |
| [Development log](docs/DEVELOPMENT_LOG.md) | Measurements behind each decision, including the failed hypotheses |
| [Roadmap](docs/ROADMAP.md) | Status and next steps |
| [Changelog](CHANGELOG.md) | English |

## License

ZYGOTE PITCH is free software under the **GNU Affero General Public License v3.0**; see [`LICENSE`](LICENSE). It uses
[JUCE](https://juce.com) under its AGPLv3 option. Third-party components are listed in
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md). VST is a registered trademark of Steinberg Media Technologies GmbH.
Product names in the research documents belong to their owners; ZYGOTE PITCH is not affiliated with or derived from
any of them.
