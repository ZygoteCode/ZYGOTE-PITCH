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
    phasiness, with vibrato too); the partials of a chord are moved one by one. With the formants held, the harmonics
    of a voice are rebuilt from its envelope at their new frequency: the vowels stay where PSOLA keeps them, at half its
    latency, and a creaky voice keeps its alternating periods.
  - Pitch-synchronous **TD-PSOLA** for monophonic voice. Vocal fry, lip trills and rough onsets that the tracker
    cannot call voiced keep the last valid period and are transposed instead of passing through.
  - **Granular** shifter: 12.5 ms and little CPU, formants follow the pitch.
  - **Hybrid** blend that uses PSOLA where a voice is confidently monophonic and the phase vocoder elsewhere.
  - **Auto**, which follows the mode: the phase vocoder everywhere except Creative (granular). Until 0.3.0 Auto used the
    hybrid in the Vocal and Monophonic modes.
- **Formant control.**
  - **Preserve** (0–100 %): keep the vowels in place, let them follow the pitch, or anything in between, since a
    partial follow often sounds more natural on large shifts.
  - **Formant** shift at unchanged pitch.
  - **Link** formants to the pitch.
  - Individual **F1–F4 shift and gain**, scaled by the tracker's confidence.
  - Formant **intensity**, spectral **tilt** and **brightness compensation**.
- **Fixed note and glide.** Both switch at any moment, without clicks; off, they leave no trace in the sound.
  - **FIXED NOTE** holds the voice on one note, the "robot" effect: choose the note, how far the voice is brought to it, or
    play it with MIDI keys. Words and timbre stay.
  - **GLIDE** slides from note to note in 5–2000 ms, always or only for legato keys, with the held note or with a plain MIDI
    transposition.
- **Your voice** (VOICE page). Three things that start from the singer instead of from the sound; all off until you turn them on.
  - **VOICE PRINT.** An octave down, half of the new harmonics fall half-way between two old ones, where the sung note says nothing. The plug-in
    knows what voices look like there, and ten seconds of A, E, I, O, U teach it yours: high notes and large shifts down come out closer to
    what the same singer would sound like, with a fundamental as strong as it should be. The print is saved with the session or as a file,
    holds no recording and never leaves the computer.
  - **BREATH PULSE.** The breath of a voice swells with every period; transposed it turns into a steady hiss that the ear takes for a second
    sound. This lets it swell with the new periods, as much as voices do at that pitch.
  - **TASTE TEST.** Eight A/B comparisons on your own phrase, equally loud, then PRESERVE, FORMANT, TILT and INTENSITY go where you liked them
    best. Nothing changes until you keep it, and it can be undone.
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
- **MIDI:** pitch bend (±1–24 st) and notes: they transpose relative to middle C, or are the note itself with FIXED NOTE (last
  note priority).
- **A/B** comparison, resizable editor (960×640 to 1920×1280), click-free bypass.
- **273 factory presets** in 23 categories, each with a description, intended source, intended result and limitations
  ([list](docs/PRESETS.md)).

![Recording a voice print](docs/images/zygote-pitch-voice.png)

![Taste test: the same phrase in two versions](docs/images/zygote-pitch-taste.png)

![Formant page](docs/images/zygote-pitch-formants.png)

![Note page: the voice held on A3](docs/images/zygote-pitch-note.png)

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
pays when partials are close to each other. PSOLA and Hybrid run at 82.2 ms and the granular engine at 12.5 ms. The
reported latency is the largest of the active engines. Until 0.3.0 Auto used the hybrid for a voice, so sessions saved
with Auto in the Vocal mode now open with 42.6 ms instead of 82.2 (Balanced); the host compensates the new latency.

## Measured results

From the C++ test suites and the Python validation ([`docs/VALIDATION.md`](docs/VALIDATION.md), Italian), at 48 kHz.

**New in 0.6.0, the VOICE page.** Turned off, the output is the one of 0.5.0 sample by sample (308 renders), so every table further down holds
unchanged. Turned on ([`voice_page_eval.py`](Analysis/Python/voice_page_eval.py), [`voice_model.py`](Analysis/Python/voice_model.py)):

| An octave down: 0.5.0 → general voice → print of the singer | Voice at 180–300 Hz | 300–420 Hz | 420–700 Hz |
|---|---|---|---|
| New fundamental, distance from the singer's own | 7.2 → 5.2 → **4.4 dB** | 9.1 → 9.9 → **7.2 dB** | 12.7 → 6.0 → **5.2 dB** |
| New overtones, 250 Hz – 5 kHz | 3.9 → 3.9 → **3.7 dB** | 5.3 → 4.8 → **4.4 dB** | 6.9 → 6.2 → **5.0 dB** |

| Swell of the breath, 3–6 kHz (0 = steady hiss) | 0.5.0 | BREATH PULSE | Real voices at that pitch |
|---|---|---|---|
| −5 semitones, from 160–230 Hz | 0.17 | 0.29 | 0.39 |
| −5 semitones, from 230–320 Hz | 0.09 | 0.18 | 0.22 |
| +5 semitones, from 160–230 Hz | 0.01 | 0.13 | 0.21 |
| +5 semitones, from 230–320 Hz | 0.02 | 0.08 | 0.19 |

TASTE TEST on 300 simulated listeners with a hidden favourite, ears of their own and one slip in 25 answers: eight answers bring the setting from 1.7 to 0.7 just
noticeable steps from the favourite (median). Whether you like the result only you can tell.

**What changed.** Same measurements on the three versions; their criteria were fixed before the engine changed and have not
moved since. Medians at −12 / −5 / +5 / +12 semitones; "default" is the Vocal mode at Balanced quality with the engine on Auto.

| Measure | 0.3.0 | 0.4.1 | 0.5.0 |
|---|---|---|---|
| Default latency (48 kHz) | 82.2 ms | 42.6 ms | 42.6 ms |
| Octave down, synthetic voices that change vowel (144): time in which a band of the spectrum drops or jumps by more than 8 dB | 2.3 s | 4.5 s | 1.9 s |
| The same in recordings of e, i, o, u (150) / breathy i, u (80) | 5.5 / 1.3 s | 4.8 / 1.2 s | 1.9 / 0.6 s |
| Octave down over a 45 Hz tone / strong mains hum: high band lost | 15 / 30 % of the time | 31 / 39 % of the time | 0 / 2 % of the time |
| Recorded singing, default: harmonic levels against the envelope, frame by frame | 4.4 / 3.9 / 3.3 / 1.6 dB | 2.6 / 2.5 / 2.2 / 1.9 dB | 2.4 / 2.4 / 2.1 / 1.6 dB |
| The same with PSOLA (unchanged) | 4.4 / 3.9 / 3.2 / 1.5 dB | 4.4 / 3.9 / 3.2 / 1.5 dB | 4.4 / 3.9 / 3.2 / 1.5 dB |
| Recorded singing, default: breath between the harmonics against the input | +8.6 / +4.9 / −1.7 / −6.1 dB | +3.4 / −0.5 / −1.2 / −0.7 dB | +3.1 / −0.7 / −1.3 / −0.7 dB |
| Synthetic voices with a known tract, default: harmonic levels | 4.0 / 3.1 / 2.7 / 0.3 dB | 1.9 / 1.6 / 2.0 / 0.3 dB | 1.4 / 1.6 / 2.0 / 0.3 dB |
| The same: phases against the ideal | 20 / 14 / 6 / 1° | 9 / 9 / 4 / 1° | 9 / 9 / 4 / 1° |
| The same: breath against the ideal | +10.5 / +5.5 / −0.4 / −6.3 dB | −0.1 / −1.5 / +0.2 / +0.3 dB | −0.4 / −1.8 / +0.1 / +0.4 dB |
| Creaky synthetic voices, default: error of the alternating series | 5.5 / 5.2 / 5.1 / 6.9 dB | 0.5 / 0.9 / 1.0 / 1.1 dB | 0.5 / 0.9 / 1.0 / 1.1 dB |
| Creaky speech (PTDB-TUG), default: the same | 7.8 / 5.0 / 3.9 / 5.1 dB | 5.6 / 3.6 / 2.9 / 4.5 dB | 5.6 / 3.5 / 2.9 / 4.4 dB |
| Recorded singing, default: frames within 50 cents of the target | 70 / 82 / 92 / 92 % | 75 / 90 / 98 / 95 % | 75 / 90 / 98 / 95 % |
| Recorded singing, default: fine pitch error | 5.0 / 5.8 / 6.7 / 7.4 cents | 2.9 / 2.6 / 3.2 / 4.3 cents | 2.7 / 2.4 / 3.0 / 4.3 cents |
| Lip trills an octave up, default: frames within 50 cents | 45 % | 72 % | 72 % |
| Vocal fry an octave up, default: the same | 87 % | 88 % | 89 % |
| Bursts an octave down in 200 recordings, default / phase vocoder High Quality | 10 / 5 | 4 / 2 | 4 / 5 |
| Loudness with AUTO LEVEL: recordings off by more than 0.5 LU, of 192 | 7 | 1 | 1 |
| Low Latency: formant error | 2.5 dB | 0.6 dB | 0.6 dB |
| Chords, instruments, attacks, phase relations |  | unchanged | unchanged |

The bursts of the High Quality vocoder an octave down are the same events in both versions, at the same milliseconds: pulses of belted
notes that lie 25 dB above what is between them, the threshold of the counter, and now pass it by up to 1 dB more often.

**Held note.** FIXED NOTE on synthetic voices that sing vibrato and scales, against the same voice on a constant pitch, and on recordings
of singing (VocalSet) and speech (PTDB-TUG); [`vowel_eval.py`](Analysis/Python/vowel_eval.py).

| Engine | Off the note, RMS | Harmonic levels | Noise against the ideal | Sung / spoken frames within 25 cents |
|---|---|---|---|---|
| Phase vocoder (Auto), Balanced | 1.3 cents | 2.0 dB | −0.9 dB | 99.8 / 97.6 % |
| Phase vocoder (Auto), Low Latency | 2.6 cents | 1.9 dB | −1.0 dB | 99.9 / 96.5 % |
| PSOLA | 1.1 cents | 3.1 dB | +5.9 dB | 99.9 / 99.2 % |
| Hybrid | 1.0 cents | 3.2 dB | +5.4 dB | 99.9 / 98.9 % |
| Granular (formants follow) | 21.0 cents | 13.3 dB | +19.6 dB | 98.4 / 88.5 % |

**Pitch accuracy.** Specification matrix: 9 fundamentals from 55 to 1760 Hz × ±1, 2, 5, 7, 12, 24 semitones (108
cases per configuration). Measured as periodicity on the latency-aligned output.

| Configuration | Result |
|---|---|
| Phase vocoder, Balanced and High Quality | all 108 cases within 0.003 cents, 55 Hz included |
| PSOLA | within 1.5 cents from 60 Hz up; below 60 Hz the input passes untransposed by design, and Hybrid uses the phase vocoder there |
| Granular | all 108 cases within 3.1 cents |

**Formant preservation.** Synthetic /a/ vowel, output harmonic levels against the analytic envelope.

| Shift | With preservation | Without |
|---|---|---|
| up to ±7 semitones, f0 110–220 Hz | 0.2–1.9 dB RMS (0.3.0: 1.7–4.7) | 7.1–10.6 dB |
| ±12 semitones, f0 110–220 Hz | 0.0–1.6 dB (0.3.0: 2.1–4.5) | 13.2–15.0 dB |
| ±5 and ±12 semitones, f0 330–587 Hz (high voice, falsetto) | 0.4–3.6 dB (0.3.0: 0.6–3.6) | 7.1–15.6 dB |

**Integrity.**

- With nothing to change the output is the delayed input (null test error 0), in every mode and engine.
- An impulse comes out exactly at the reported latency.
- The output is identical for any host block size.
- No allocation in the audio path, quality and engine changes included.
- The built VST3 loads and processes correctly in a VST3 host at 44.1, 48, 96 and 192 kHz.

**Real singing (VocalSet).** 200 recordings from VocalSet (20 singers × 10 techniques: belt, breathy, vocal fry,
lip trill, vibrato, straight and fast scales, messa di voce, speech; Wilkins et al., ISMIR 2018, CC BY 4.0, not
distributed here), 3200 renders (those of PSOLA and the granular engine, whose output is identical sample by sample, are taken from
0.4.1). Details in [`docs/VALIDATION_VOCALSET.md`](docs/VALIDATION_VOCALSET.md) (Italian).

- **Pitch, default:** within 50 cents of the target in 75 / 90 / 98 / 95 % of the voiced input frames at −12 / −5 / +5 / +12
  semitones (0.3.0: 70 / 82 / 92 / 92 %); fine error 2.7 / 2.4 / 3.0 / 4.3 cents (0.3.0: 5.0 / 5.8 / 6.7 / 7.4). Frames off by more than
  50 cents: 1.3 / 0.4 / 0.5 / 0.9 % (0.3.0: 1.3 / 0.7 / 0.8 / 1.0); on exactly resampled input the same reader finds
  2.6 / 0.9 / 0.7 / 4.5 %, the floor of the measurement. An octave down the voice keeps the rate of its vibrato, which is
  harder to read at half the pitch: the ideal output of synthetic voices with vibrato gets the same share of frames as the plug-in's.
- **Formants:** on the harmonics the default keeps the envelope of recorded singing within 2.4 / 2.4 / 2.1 / 1.6 dB, PSOLA
  within 4.4 / 3.9 / 3.2 / 1.5 dB ([`docs/VALIDATION.md`](docs/VALIDATION.md), section 6). On the long-term spectrum (third
  octaves) the distance from the input is 3.7 / 4.9 / 7.8 / 8.7 dB. That measure is no ground truth: on synthetic voices the ideal
  transposition itself lies 6–11 dB from its input.
- **Glitches:** an octave down the click detector counts 4 events in the 200 recordings with the default and 5 with the phase vocoder
  in High Quality (0.3.0: 10 and 5). No non-finite output in 3200 renders.

**Speech (PTDB-TUG).** The pitch tracker was tuned on ten speakers and judged on ten others, against the pitch of a
laryngograph (Pirker et al., Interspeech 2011, ODbL, not distributed here). Octave errors on the held-out speakers went from 3.16
to 2.63 % of the voiced frames: downwards 1.64 → 0.47 %, upwards 1.52 → 2.16 %. What is left is mostly upwards, in a few creaky
voices whose vocal folds alternate long and short periods.

**CPU.** Share of one core of the development machine (3.6 GHz), stereo, 48 kHz, +5 semitones. The figures of 0.3.0 and 0.4.0 are
the fastest of six runs in turns; those of 0.4.1 are 0.3.0's times the ratio of the processor cycles the two versions spend
(`zpitch_perf --cycles`), which does not depend on what else the machine is doing, with the editor closed. 0.5.0 and 0.6.0 were not measured.

| Engine | Quality | 0.3.0 | 0.4.0 | 0.4.1 |
|---|---|---|---|---|
| Phase vocoder (Auto on a voice from 0.4.0) | Balanced / High Quality / Ultra / Offline Master | 5.2 / 7.4 / 8.4 / 15.1 % | 5.9 / 8.0 / 9.7 / 16.5 % | 4.9 / 6.1 / 6.4 / 11.0 % |
| Hybrid (Auto on a voice until 0.3.0) | Balanced / High Quality / Ultra / Offline Master | 6.0 / 8.0 / 9.1 / 16.0 % | 6.7 / 8.7 / 10.4 / 17.4 % | 5.5 / 7.0 / 7.3 / 11.8 % |
| Phase vocoder | Eco | 5.2 % | 5.9 % | 3.7 % |
| Auto in Low Latency (phase vocoder) | Low Latency | 7.0 % | 9.2 % | 5.8 % |
| PSOLA | Balanced | 3.1 % | 3.1 % | 2.0 % |
| Granular | Balanced | 2.8 % | 2.8 % | 1.7 % |

At 44.1 and 96 kHz too every engine and quality costs less than in 0.3.0. The spectra and envelopes of the editor's monitors are
computed only while the editor is open.

**Limits.** No listening test has been run yet, and low measured errors do not rule out audible artifacts. Eco and Low Latency
are too short-sighted for chords. Large shifts (beyond about ±7 semitones) remain audible with any method.

- An octave up PSOLA and the phase vocoder keep the harmonic levels of recorded singing equally well (1.5 and 1.6 dB).
- Low Latency an octave down leaves about 2 dB more noise between the harmonics than the ideal: its frames last 10.7 ms.
- Vocal fry an octave up: 3.9 % of the frames are read at another pitch (0.3.0: 2.9 %). The recordings transposed exactly give 5.1 %, so this
  measure cannot tell better from worse any more; 89 % of the frames come out right (0.3.0: 87 %).
- Lip trills an octave down are read at the rate of the lips instead of the note. So is the ideal transposition, since the lips do not
  slow down with the pitch.
- FIXED NOTE with the granular engine wavers by about 20 cents, up to 30 on a low voice with a wide vibrato. Chords are not held.
- A rumble nearly as strong as the voice still confuses the pitch tracker. A low cut before the plug-in helps.
- VOICE PRINT does little for low voices, whose harmonics already say it all, and nothing below 130 Hz. It works in the phase vocoder (Auto), with the
  formants held. Without a recording it uses a general voice made from real singers: on synthetic vowels that is slightly less exact than no print.
- BREATH PULSE is a subtle improvement. Far upwards there is little to restore: the breath of real high voices hardly swells either.

Where a comparison reads a cleaner output as worse, [`artefacts.py`](Analysis/Python/artefacts.py) shows what the same measure says of the
ideal transposition.

## Installation (Windows 10/11 x64)

1. Download `ZYGOTE-PITCH-v0.6.0-windows-x64-VST3.zip` from the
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
.venv\Scripts\python Analysis\Python\vowel_eval.py --vocalset "<path>\VocalSet\FULL"
.venv\Scripts\python Analysis\Python\voice_page_eval.py --vocalset "<path>\VocalSet\FULL"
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
| [Neural study](docs/NEURAL_STUDY.md) | Where small networks or an assistant would raise the quality, and where not; three of its six proposals are in 0.6.0 |
| [Development log](docs/DEVELOPMENT_LOG.md) | Measurements behind each decision, including the failed hypotheses |
| [Roadmap](docs/ROADMAP.md) | Status and next steps |
| [Changelog](CHANGELOG.md) | English |

## License

ZYGOTE PITCH is free software under the **GNU Affero General Public License v3.0**; see [`LICENSE`](LICENSE). It uses
[JUCE](https://juce.com) under its AGPLv3 option. Third-party components are listed in
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md). VST is a registered trademark of Steinberg Media Technologies GmbH.
Product names in the research documents belong to their owners; ZYGOTE PITCH is not affiliated with or derived from
any of them.
