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

From the C++ test suites and the Python validation ([`docs/VALIDATION.md`](docs/VALIDATION.md), Italian), at 48 kHz.

**What changed since 0.2.0.** Same measurements on both versions, criteria fixed before the work started. Means over the
shifts −12, −5, +5 and +12 semitones, unless stated.

| Measure | 0.2.0 | 0.3.0 |
|---|---|---|
| Chords, default settings: energy away from the notes | −5 dB | −43 dB |
| Chords, Polyphonic, Balanced / High Quality | −10 / −29 dB | −44 / −50 dB |
| Instruments against an ideal transposition (log-spectral distance), Balanced / High Quality | 4.6 / 3.7 dB | 3.5 / 3.2 dB |
| Drum attack at ±5 (2 ms at the input), Balanced / High Quality | 6 / 10 ms | 3 / 3 ms |
| The same in Transient Preserve | 2 / 12 ms | 2 / 2 ms |
| Pre-echo before the attack at ±5, Balanced / High Quality | −29 / −23 dB | −85 / −97 dB |
| Phase relations of the harmonics, recorded singing at −5, +5 and +12, Balanced / High Quality | 41 / 75° | 3 / 3° |
| Loudness an octave up, Auto / phase vocoder | −3.3 / −6.3 LU | −0.1 / −0.1 LU |
| Low Latency: latency and formant error | 12.5 ms, 11.9 dB | 10.6 ms, 2.5 dB |
| Octave errors, held-out speech (women / men) | 4.98 / 1.05 % | 4.54 / 0.42 % |

**Pitch accuracy.** Specification matrix: 9 fundamentals from 55 to 1760 Hz × ±1, 2, 5, 7, 12, 24 semitones (108
cases per configuration). Measured as periodicity on the latency-aligned output.

| Configuration | Result |
|---|---|
| Phase vocoder, Balanced and High Quality | all 108 cases within 0.003 cents, 55 Hz included |
| PSOLA | within 1.5 cents from 60 Hz up; below 60 Hz the input passes untransposed by design, and Auto / Hybrid use the phase vocoder there |
| Granular | all 108 cases within 3.1 cents |

**Formant preservation.** Synthetic /a/ vowel, output harmonic levels against the analytic envelope.

| Shift | With preservation | Without |
|---|---|---|
| up to ±7 semitones, f0 110–220 Hz | 1.7–4.7 dB RMS | 7.1–10.6 dB |
| ±12 semitones, f0 110–220 Hz | 2.1–4.5 dB | 13.2–15.0 dB |
| ±5 and ±12 semitones, f0 330–587 Hz (high voice, falsetto) | 0.6–3.6 dB | 7.1–15.6 dB |

**Integrity.**

- With nothing to change the output is the delayed input (null test error 0), in every mode and engine.
- An impulse comes out exactly at the reported latency.
- The output is identical for any host block size.
- No allocation in the audio path, quality and engine changes included.
- The built VST3 loads and processes correctly in a VST3 host at 44.1, 48, 96 and 192 kHz.

**Real singing (VocalSet).** 200 recordings from VocalSet (20 singers × 10 techniques: belt, breathy, vocal fry,
lip trill, vibrato, straight and fast scales, messa di voce, speech; Wilkins et al., ISMIR 2018, CC BY 4.0, not
distributed here), 3200 renders. Details in [`docs/VALIDATION_VOCALSET.md`](docs/VALIDATION_VOCALSET.md) (Italian).

- **Pitch:** at ±5 semitones 0.3–0.9 % of the frames are off by more than 50 cents, as many as on exactly resampled input
  (0.7–0.9 %, the floor of the measurement). At ±12 semitones 1.0–1.3 % against 2.6–4.5 %. The fine error of the phase vocoder
  at ±5 semitones went from 5.1 / 5.0 to 3.3 / 3.1 cents.
- **Formants:** with preservation the long-term spectral envelope stays about twice as close to the input (5.2–6.6 dB
  against 10.7–11.2 dB). On recorded voices PSOLA keeps the formants better than the phase vocoder (about 1.2 against 3 dB,
  measured on the harmonics), so Auto uses it for a voice.
- **Glitches:** 8 short clicks in 800 phase vocoder renders, 5 of them an octave down, where the glottal pulses of rough voices
  are no longer smeared. No non-finite output in 3200 renders.

**Speech (PTDB-TUG).** The pitch tracker was tuned on ten speakers and judged on ten others, against the pitch of a
laryngograph (Pirker et al., Interspeech 2011, ODbL, not distributed here). Octave errors on the held-out speakers went from 3.16
to 2.63 % of the voiced frames: downwards 1.64 → 0.47 %, upwards 1.52 → 2.16 %. What is left is mostly upwards, in a few creaky
voices whose vocal folds alternate long and short periods.

**CPU.** Share of one core of the development machine (3.6 GHz), stereo, 48 kHz, +5 semitones, fastest of six runs, the two
versions measured in turns:

| Engine | Quality | 0.2.0 | 0.3.0 |
|---|---|---|---|
| Phase vocoder | Balanced / High Quality / Ultra / Offline Master | 10.2 / 10.3 / 17.7 / 18.6 % | 5.3 / 7.4 / 8.3 / 14.6 % |
| Hybrid (Auto on a voice) | Balanced / High Quality / Ultra / Offline Master | 10.9 / 11.0 / 18.7 / 19.4 % | 6.1 / 7.8 / 9.2 / 15.2 % |
| Phase vocoder | Eco | 6.5 % | 5.1 % |
| Auto in Low Latency | Low Latency | 3.2 % (granular) | 7.3 % (phase vocoder) |
| PSOLA | Balanced | 3.3 % | 3.1 % |
| Granular | Balanced | 3.1 % | 2.9 % |

**Limits.** No listening test has been run yet, and low measured errors do not rule out audible artifacts. Eco and Low Latency
are too short-sighted for chords. Large shifts (beyond about ±7 semitones) remain audible with any method.

## Installation (Windows 10/11 x64)

1. Download `ZYGOTE-PITCH-v0.3.0-windows-x64-VST3.zip` from the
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
