# Changelog

All notable changes to ZYGOTE PITCH are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/).

## [0.6.0] — 2026-12-30

A new **VOICE** page with three things that start from the singer: a voice print, a breath in time with the new pitch, and settings found by ear.
All of it is off until you turn it on. Off, the output is bit-identical to 0.5.0 (308 renders: eleven materials, 28 configurations), so nothing that
was measured before has changed.

### Added

- **VOICE PRINT.** An octave down, half of the new harmonics fall half-way between two old ones. On a high note nothing is there to be read, and the curve
  drawn between the harmonics guesses. The plug-in now knows what the envelopes of voices look like: 25 shapes with six factors each,
  learned from 16 singers of VocalSet in closed form, no neural network. Given the harmonics of a frame, what is to be expected between them follows from
  Bayes' rule; at the harmonics themselves nothing changes. It also knows how strong the fundamental of a voice is at the new pitch, where
  0.5.0 is 7 to 13 dB off.
- **RECORD MY VOICE.** Ten seconds of A, E, I, O, U, each sliding up an octave and back, move the model to your voice. Only singing counts, there is no
  hurry, and you hear yourself untouched meanwhile. The print is saved with the session, on request as a file
  (`Documents\ZYGOTE PITCH\Voices`). It holds the shape of a vocal tract, no recording, and stays on your computer.
- **BREATH PULSE.** The noise between the harmonics swells with every period of a voice. After a transposition it was a steady hiss; now it can swell with the
  new periods, as much as the breath of the input does with the old ones.
- **TASTE TEST.** Eight A/B comparisons of your own phrase, rendered by the real engine and equally loud; every next pair is the one whose answer
  says most about what you like. PRESERVE, FORMANT, TILT and INTENSITY go there when you keep the result; UNDO puts them back.
- Two parameters, *Voice Print* and *Breath Pulse*, after all the others: automation and sessions of older versions are unaffected. Presets neither store nor
  change them.
- `zpitch_harmonics`, `Analysis/Python/voice_model.py` (makes and examines the voice model) and `Analysis/Python/voice_page_eval.py`.

### Measured

Singers the model never heard; high voices made from low recordings by keeping one harmonic in two or four, so that the truth is known.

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

With both on and the general voice, an octave down the drops of the high band while vowels change get shorter (recorded singing 1.88 → 1.63 s, breathy
recordings 0.62 → 0.24 s). The rest moves a little, both ways: sung and spoken frames at the right pitch +1.7 / +0.9 / −0.4 / −0.6 % at −12 / −5 / +5 / +12
semitones, creaky speech 0.4 dB worse at ±12, the breath of synthetic voices 1.4 dB louder at −12 and 1.9 dB at +5. CPU was not measured. No listening
test has been run.

### Changed

- The tabs of the advanced section are a little narrower to make room for VOICE.

## [0.5.0] — 2026-12-23

A held note (the "robot" effect) and glides between notes, each with its own settings and switchable at any moment; and an octave down
the high band drops out far less while the vowels change, and hardly ever over a rumble. With the same frozen comparisons, criteria and
tolerances, nothing is flagged as worse than in 0.4.1. Against 0.3.0, 754 measures are better and 21 are flagged, all of them among
the 22 of 0.4.1: each was checked there against the ideal transposition, which is flagged too.

### Added

- **FIXED NOTE** (new NOTE page): the voice stays on one note, whatever it sings; words and timbre remain. NOTE chooses it (C1–C6), AMOUNT how
  far the voice is brought there: 100 % is the robot, half of it halves vibrato and melody. With MIDI control on Notes the key held
  down is the note. It works with every engine, in every mode and quality, Low Latency included.
- **GLIDE**: the pitch slides from one note to the next in GLIDE TIME (5–2000 ms) instead of jumping, for NOTE and for MIDI keys, with or without
  FIXED NOTE. LEGATO ONLY slides only while the previous key is still down.
- Both can be switched and automated at any time without clicks. Off, the output is bit-identical to the engine without them (308 renders).
- 16 presets in a new category, *Fixed Note And Glide*: 273 presets in 23 categories.
- `Analysis/Python/vowel_eval.py`: drops of the high band while vowels change, voices over a rumble, held notes against the ideal.

### Fixed

- **An octave down the high band of /i/ and /e/ vanished for 50–150 ms at a time** (since 0.4.0). The harmonics between two formants far apart lie
  30–40 dB below the strongest; they were taken for the missing partials of a chord, and the voice left the mode that rebuilds it.
- **Rumble, hum and breath below the voice** took it out of that mode too: anything strong under the fundamental passed for a second note. Over
  a 45 Hz tone 10 dB under the strongest harmonic the high band was lost for 31 % of the time, now never.
- **Dips of 9–17 dB for 10–20 ms in low voices while a vowel changes fast.** The moving formant turned the phases of the strongest harmonics
  and with them the pitch read from them, by up to 30 cents. A second reading that counts the high harmonics for more is used while it goes on
  from where the pitch was; rough voices keep the first one.
- **Low Latency an octave down** leaves 2.0 dB more noise between the harmonics than the ideal instead of 4.0 (mean of eight realisations).

### Measured against 0.3.0 and 0.4.1

Medians at −12 / −5 / +5 / +12 semitones. "Default" is the Vocal mode at Balanced quality with the engine on Auto.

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

A held note lies 1.3 cents off (RMS) with the default, 2.6 in Low Latency, about 1 with PSOLA and Hybrid, 21 with the granular engine. In
recordings 99.8 % of the sung frames and 97.6 % of the spoken ones lie within 25 cents of it; the peaks are at most 1.5 times the input's, as with a
plain shift.

The CPU was not measured again for this release.

## [0.4.1] — 2026-12-22

0.4.0 measured worse than 0.3.0 in 75 places. This release takes every one of them up again with the same frozen comparisons,
criteria and tolerances. Against 0.3.0, 728 measures are better and 22 are still flagged; none of those is a defect of the output:
each was checked against the ideal transposition (see "Measures" below). Against 0.4.0, 177 are better and one is flagged, which is
level over eight realisations of the noise. The CPU is below 0.3.0's in every configuration.

### Measured against 0.3.0 and 0.4.0

Medians at −12 / −5 / +5 / +12 semitones. "Default" is the Vocal mode at Balanced quality with the engine on Auto.

| Measure | 0.3.0 | 0.4.0 | 0.4.1 |
|---|---|---|---|
| Default latency (48 kHz) | 82.2 ms | 42.6 ms | 42.6 ms |
| Recorded singing, default: harmonic levels against the envelope, frame by frame | 4.4 / 3.9 / 3.3 / 1.6 dB | 3.2 / 2.9 / 2.6 / 2.3 dB | 2.6 / 2.5 / 2.2 / 1.9 dB |
| The same with PSOLA (unchanged) | 4.4 / 3.9 / 3.2 / 1.5 dB | 4.4 / 3.9 / 3.2 / 1.5 dB | 4.4 / 3.9 / 3.2 / 1.5 dB |
| Recorded singing, default: breath between the harmonics against the input | +8.6 / +4.9 / −1.7 / −6.1 dB | +3.9 / −0.4 / −3.2 / −8.5 dB | +3.4 / −0.5 / −1.2 / −0.7 dB |
| Synthetic voices with a known tract, default: harmonic levels | 4.0 / 3.1 / 2.7 / 0.3 dB | 1.9 / 1.6 / 2.0 / 0.4 dB | 1.9 / 1.6 / 2.0 / 0.3 dB |
| The same: phases against the ideal | 20 / 14 / 6 / 1° | 8 / 9 / 4 / 1° | 9 / 9 / 4 / 1° |
| The same: breath against the ideal | +10.5 / +5.5 / −0.4 / −6.3 dB | −0.2 / −2.0 / −3.1 / −9.6 dB | −0.1 / −1.5 / +0.2 / +0.3 dB |
| Creaky synthetic voices, default: error of the alternating series | 5.5 / 5.2 / 5.1 / 6.9 dB | 0.5 / 0.9 / 1.1 / 1.1 dB | 0.5 / 0.9 / 1.0 / 1.1 dB |
| Creaky speech (PTDB-TUG), default: the same | 7.8 / 5.0 / 3.9 / 5.1 dB | 5.5 / 3.8 / 3.1 / 6.0 dB | 5.6 / 3.6 / 2.9 / 4.5 dB |
| Recorded singing, default: frames within 50 cents of the target | 70 / 82 / 92 / 92 % | 76 / 91 / 98 / 96 % | 75 / 90 / 98 / 95 % |
| Recorded singing, default: fine pitch error | 5.0 / 5.8 / 6.7 / 7.4 cents | 3.2 / 3.0 / 3.7 / 4.8 cents | 2.9 / 2.6 / 3.2 / 4.3 cents |
| Lip trills an octave up, default: frames within 50 cents | 45 % | 77 % | 72 % |
| Vocal fry an octave up, default: the same | 87 % | 92 % | 88 % |
| Bursts an octave down in 200 recordings, default / phase vocoder High Quality | 10 / 5 | 210 / 446 | 4 / 2 |
| Loudness with AUTO LEVEL: recordings off by more than 0.5 LU, of 192 | 7 | 11 | 1 |
| Low Latency: formant error | 2.5 dB | 0.6 dB | 0.6 dB |
| Chords, instruments, attacks, phase relations |  | unchanged | unchanged |
| CPU, default (share of one core, 48 kHz) | 6.0 % (hybrid) | 5.9 % | 4.9 % |

Fewer frames of lip trills and vocal fry clear the pitch reader's threshold than in 0.4.0 (72 against 77 %, 88 against 92 %): 0.4.0
left 8 dB of breath out, and breath makes a voice less periodic. The recordings transposed exactly give 60 and 87 %.

### Fixed

- **Clicks an octave down** (bursts above 4 kHz that the input does not have). The pulses of a rebuilt voice started wherever the
  phase of the grid fell, up to 1.9 ms from those of the input; they now start on them. And the share of a harmonic that is noise
  gets a fresh phase in every frame on large downward shifts, instead of being rebuilt as part of a sharp pulse. In 200 recordings:
  default 210 → 4, phase vocoder in High Quality 446 → 2 (0.3.0: 10 and 5).
- **Harmonic levels of recorded singing an octave up**: 2.30 → 1.86 dB. A rebuilt voice uses eight overlapping frames per span
  (Vocal and Monophonic, Balanced and High Quality). Chords, noise and consonants keep four and come out as before.
- **Breath between the harmonics.** Shifted up, the gaps between the new harmonics are filled at the level of the ideal transposition
  (synthetic voices at +12: −9.6 → +0.3 dB; recordings −8.5 → −0.7). Only the middle of the gaps below 1.5 kHz keeps half of it: there the old
  harmonics were, and full breath among the strong low harmonics is read as the old pitch.
- **Lip trills**: the grid follows the pitch tracker (the sidebands of the trill pulled its own reading up to two semitones off), each
  harmonic moves whole with its sidebands, and the sidebands no longer pass for breath. Frames within 50 cents an octave up:
  45 % in 0.3.0, 72 % now; fine error 18.2 → 13.9 cents.
- **Vocal fry an octave up**: deep alternation of the periods is applied from the first frame, and an almost absent harmonic is no longer
  raised to the envelope together with the breath around it (by up to 26 dB). Frames within 50 cents: 87 % in 0.3.0, 88 % now.
- **AUTO LEVEL** follows a rebuilt voice within 0.2 s instead of 0.5 s: what a voice loses in level depends on its dynamics (a soprano's
  messa di voce an octave up: −11 dB soft, −4 dB loud). Chords keep 0.5 s, where a faster gain would follow their beating.
  Recordings off by more than 0.5 LU: 11 of 192 → 1 (0.3.0: 7).

### Changed

- **CPU below 0.3.0 in every engine, quality and sample rate** (thread cycles; the default at 0.81, the closest configuration at 0.95
  at 48 kHz). The FFT keeps real and imaginary parts apart, the envelope is smoothed with cosine transforms of half the length, what
  does not depend on the channel is computed once, and the editor's monitors are computed only while the editor is open. The
  output is the same: bit-identical, or within 1e-9 for the cosine transforms.
- `zpitch_perf --cycles` prints the processor cycles of the thread instead of the time, so two versions can be compared on a busy PC.
- `ZP_EVAL_NORMAL_PRIORITY=1` keeps the workers of the evaluation scripts at normal priority.

### Added

- `Analysis/Python/artefacts.py`: the ideal transposition measured like the plug-in's output, for every measure that flags a
  difference which is not a defect.
- Tests: bursts an octave down (254 for this voice in 0.4.0, none now), lip trills an octave up, the monitor on demand, cepstral smoothing
  against its definition; breath between the harmonics within 3 dB at every shift (it was allowed to fall by 15 dB an octave up).
  "Hybrid does not let untransposed PSOLA grains through" averages four noise realisations: a single one moved it by up to 7 dB
  (0.3.0 failed 7 of 16, 0.4.0 4 of 16). Its thresholds did not change.

### Measures that read a cleaner output as worse

Against 0.3.0 the comparisons still flag 22 values. Each was read in the same way on the ideal: the recordings transposed exactly
(resampled, long-term formants put back, no pitch shifter), or synthetic signals whose ideal transposition is known.

- *Long-term spectrum* (16): read against the input, whose fundamental is missing from an output shifted up. Transposed exactly, the
  recordings lie 8.0 dB (+5) and 9.7 dB (+12) from their input; 0.4.1 7.9 and 8.6. The exact transposition is flagged in 15 of the 16
  too; in the last, scales with vibrato an octave up, 0.4.1 lies closer to it than 0.3.0 (5.5 against 6.0 dB). From the ideal of
  synthetic voices: 0.8 / 1.2 / 1.6 / 2.0 dB, 0.3.0 1.4 / 1.4 / 1.7 / 4.4.
- *Lip trills an octave down*, pitch (2): the lips keep their rate and the pitch reader locks onto it. It does so on the ideal output in
  up to 100 % of the frames; 0.3.0 passes with one engine because it halves the rate.
- *Vocal fry an octave up*, pitch and envelope (2): 4.5 % of the frames read at another pitch, 5.1 % when the recordings are transposed
  exactly; envelope of synthetic fry 4.7 dB, its ideal 6.9.
- *Speech five semitones up*, fine pitch error with the phase vocoder in High Quality (1): 6.0 cents against the reading of the input, 8.1
  when transposed exactly. Against the true pitch of synthetic speech it is the closest (8.7 cents, 0.3.0 9.2, the ideal 9.1).
- *Low Latency an octave down*, noise (1): read against the output's own harmonics, which in 0.3.0 were 15–48 dB off; now within 0.8.

### Known limits

- Low Latency an octave down leaves 4–5 dB more noise between the harmonics than the ideal (frames of 10.7 ms). The one value flagged
  against 0.4.0 is this one (3.6 → 4.6 dB for one realisation of the breath); averaged over eight it is level (3.3 dB in 0.4.0, 3.2 now).
- An octave up PSOLA still keeps the harmonic levels of recorded singing closer (1.5 against 1.9 dB).
- No listening test has been run yet.

## [0.4.0] — 2026-12-22

The phase vocoder keeps the formants of a real voice as well as PSOLA does, or better, at half its latency: Auto now uses it
in the Vocal and Monophonic modes, and the default latency falls from 82.2 to 42.6 ms. Creaky voices keep their alternating
periods whatever octave the pitch is read in. The new voice measurements were fixed on 0.3.0 before the engine changed;
the older comparisons, their criteria and tolerances did not change.

### Measured against 0.3.0

Medians at −12 / −5 / +5 / +12 semitones. "Default" is the Vocal mode at Balanced quality with the engine on Auto.

| Measure | 0.3.0 | 0.4.0 |
|---|---|---|
| Default latency (48 kHz) | 82.2 ms | 42.6 ms |
| Recorded singing (VocalSet, 200 files), default: harmonic levels against the envelope, frame by frame | 4.4 / 3.9 / 3.3 / 1.6 dB | 3.2 / 2.9 / 2.6 / 2.3 dB |
| The same, time-averaged | 1.3 / 1.3 / 1.1 / 0.2 dB | 1.3 / 1.0 / 0.8 / 0.6 dB |
| The same with the phase vocoder, High Quality | 8.1 / 6.8 / 5.5 / 6.0 dB | 2.6 / 2.5 / 2.1 / 1.8 dB |
| Synthetic voices with a known tract, phase vocoder: harmonic levels | 29.8 / 6.9 / 2.3 / 3.2 dB | 1.9 / 1.6 / 2.0 / 0.3 dB |
| The same: phases against the ideal | 44 / 40 / 28 / 25° | 8 / 9 / 4 / 1° |
| Creaky synthetic voices, default: error of the alternating series | 5.5 / 5.2 / 5.1 / 6.9 dB | 0.6 / 0.9 / 1.1 / 1.1 dB |
| Creaky speech (PTDB-TUG), default: the same | 7.8 / 5.0 / 3.9 / 5.1 dB | 5.5 / 3.8 / 3.1 / 6.0 dB |
| Recorded singing, default: frames within 50 cents of the target | 70 / 82 / 92 / 92 % | 76 / 91 / 98 / 96 % |
| Recorded singing, default: fine pitch error | 5.0 / 5.8 / 6.7 / 7.4 cents | 3.2 / 3.0 / 3.7 / 4.8 cents |
| Low Latency: formant error on a synthetic vowel | 2.5 dB | 0.6 dB |
| Chords, instruments, attacks, phase relations | | identical |
| CPU, default (share of one core, 48 kHz) | 6.0 % (hybrid) | 5.9 % (phase vocoder) |

### Changed

- **Auto uses the phase vocoder in the Vocal and Monophonic modes** (was the hybrid with PSOLA). Hybrid and PSOLA stay
  available. Sessions saved with Auto there reopen with the lower latency; the host compensates it.
- **The formant controls reach a voice in the default mode.** PSOLA, and with it the default up to 0.3.0, received only the
  global formant shift: F1–F4 shift and gain, tilt and intensity had no effect on a voice.
- **Lip trills stay in the one-voice mode**, and each harmonic carries its whole modulation, up to half-way to its
  neighbours: the 15–45 Hz pitch modulation of the output follows the input with a correlation of 0.83 (PSOLA 0.84). In 0.3.0
  the phase vocoder left the one-voice mode on trills and followed it more closely (0.92), with the old, much larger formant
  errors.

### Added

- **The harmonics of a voice are rebuilt from its envelope** when the formants stay in place (preservation above 0, a
  formant shift, F1–F4, tilt, intensity). Output harmonic m takes the level of the envelope at its own frequency (a cubic
  through the input harmonics) and the phase of the vocal tract there (minimum phase plus what the harmonics add), so its
  pulses stay where the input's are. Breath between the harmonics keeps its level, and the gaps left by a shift upwards are
  filled with breath read from between the input harmonics. Before, harmonic m came from input harmonic m with a gain: an
  octave down, 3 kHz came from the input's 6 kHz, 40–60 dB weaker, and the correction hit its limit (29.8 dB of error on
  synthetic voices).
- **The octave of a creaky voice.** The grid of harmonics goes an octave down where the signal repeats better after two
  periods than after one and partials sit half-way, an octave up where the odd harmonics are missing, and back up when
  the periods stop alternating. The alternation itself (level and phase of the odd harmonics) belongs to the source and
  moves with the pitch. A chord on a common period does not pass for a creaky voice.
- `voice_eval.py`: envelope, phase, breath and octave of synthetic voices with a known ideal, of creaky voices, of
  recorded singing and of creaky speech, with `--compare`; baseline of 0.3.0 in `Analysis/Reports/baseline_v0.3.0/voice.json`.
- Tests: formant controls in the default mode, harmonic levels of a vowel shifted ±12 st, alternation kept on either
  octave, breath between the harmonics, a voice that stops alternating.

### Known limits (measured)

- An octave up PSOLA keeps the harmonic levels of recorded singing closer (1.5 against 2.3 dB).
- Shifted up, less breath stays between the harmonics (−3.2 / −8.5 dB against the input at +5 / +12; PSOLA −1.7 / −6.0).
- Vocal fry and lip trills: more frames come out right, but more are read wrong too (fry at +12: 2.6 → 4.4 % of the voiced
  input frames; lip trills at +5: 0.6 → 2.4 %).
- An octave down the click detector of the recorded-voice suite counts 210 events in the default (was 10): sharp glottal
  pulses a fraction of a millisecond away from the input's. The ideal transposition of synthetic voices, moved by 0.8 ms,
  scores 242.
- Without AUTO LEVEL the default is 2.2 LU louder an octave down (was 2.4 LU quieter): twice as many harmonics at the level
  of the envelope. With AUTO LEVEL the integrated loudness stays within 0.06–0.32 LU on average; 3 of 192 renders go beyond
  0.5 LU (at most 0.91).

## [0.3.0] — 2026-12-21

A new phase vocoder, clean chords from Balanced quality up, formants at 10.6 ms of latency, automatic level
compensation and a pitch tracker with fewer octave errors. Metrics and tolerances were fixed on 0.2.0 before the
work started and did not change since.

### Measured against 0.2.0

Means over the shifts −12, −5, +5 and +12 semitones, unless stated.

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

### Added

- **New spectral engine** (`SpectralShifter`, replaces the peak-based phase vocoder). Partials are fitted by least
  squares and moved by their exact, fractional shift; the rest (noise, modulation) moves with its region.
  - **The analysis length is free.** Every frame has the same time span and latency whatever its length, so the engine
    uses long windows on steady chords (up to 16384 points) and short ones after onsets, on vibrato and on noise.
  - **One voice or several notes?** The harmonics of one voice turn together, so each period keeps its waveform, with
    vibrato too; the engine follows the fundamental by itself. Partials that do not fit one harmonic series (chords,
    subharmonics of vocal fry, lip trills, inharmonic instruments) are moved one by one.
  - **Attacks** split the frames: nothing from after an attack leaks before it.
- **Low Latency keeps the formants:** 10.6 ms with the engine on Auto (was the granular engine: 12.5 ms, formants
  following the pitch).
- **AUTO LEVEL:** keeps the loudness of the transposed signal at that of the input (K-weighted as in ITU-R BS.1770,
  half a second, up to 12 dB). On in new instances, off in sessions saved before 0.3.0, never touched by presets.
- **Octave decision in the pitch tracker:** two candidates an octave apart are weighed by the depth of their dips, by
  the odd against the even harmonics of the lower one and by the running register of the voice. Errors an octave down
  fell to about a third or less; errors an octave up grew in a few creaky voices.
- **High Quality hint for chords** in Eco and Low Latency, whose frames are too short for them.
- Tools: `material_eval.py` (chords, instruments with a known ideal, attacks, phase relations, loudness),
  `tracker_eval.py` with `zpitch_trackbench` (tracker against the laryngograph pitch of PTDB-TUG; the dataset is not
  included).

### Fixed

- **Chords in the default mode.** Vocal / Balanced / Auto turned a minor triad at +5 semitones into notes with spurious
  energy only 5 dB below them. The hybrid engine now also notices when the period the tracker found belongs to a
  chord, and leaves it to the phase vocoder.
- **Nothing to change, nothing changed.** With pitch and formants at zero the output is now the delayed input in every
  mode and engine. PSOLA, and with it the default mode, returned the same waveform moved by a fraction of a period,
  which combed when mixed with the dry signal.
- **Low voices.** Fundamentals from 55 to 90 Hz lost their formants in Balanced (errors of 14–23 dB); now 0.7–1.4 dB in
  every quality. The old hint to use High Quality for low voices is gone.
- **Formant controls on recorded voices.** A formant missed for two frames sent its track onto the neighbour's, and the
  two stayed together: on 25 recordings of singing F3 GAIN and F4 GAIN shared 87 % of their effect. Each estimate now
  serves one track (16 % shared), and the four gains centre on 675, 1320, 2750 and 3800 Hz. The formant monitor showed
  the same fault as two output formants at one frequency.
- **Automation timing.** Pitch changes reached the content 28 ms early in High Quality and 71 ms early in Offline Master;
  now within 7 ms in every quality of the phase vocoder.

### Changed

- Quality profiles set how far the engine looks ahead, not the FFT size: see the table in the README. Latencies are
  unchanged except Low Latency (600 → 511 samples at 48 kHz).
- Less CPU: the phase vocoder goes from 10.2 to 5.3 % of a core in Balanced, 10.3 to 7.4 in High Quality, 17.7 to 8.3 in
  Ultra and 18.6 to 14.6 in Offline Master (radix-4 SSE2 FFT, formant envelope shared by overlapping frames). Low Latency
  costs more than the granular engine it replaces (7.3 against 3.2 %).
- Changing the quality no longer computes windows in the audio callback.

### Evaluated, not adopted

- **Long windows for the lows and short ones for the highs** in the same frame. One adaptive length for the whole
  spectrum measured the same on chords and better on arpeggios (log-spectral distance 2.3 against 3.2 dB).
- Time-warping each frame to a constant pitch before the analysis: no gain once the partials are fitted.

### Corrected

- The 0.2.0 notes said its probabilistic tracker makes "fewer octave errors". A check on 200 recordings of singing did not
  support it: 0.59 % of clearly periodic frames against 0.64 % for classic YIN, and in the frames where the two
  disagreed each was right as often as the other. Since
  0.3.0 the octave errors on speech with a laryngograph reference are 0.80 % (1.41 % in 0.2.0) on ten development
  speakers and 2.63 % (3.16 %) on ten held-out ones.

## [0.2.0] — 2026-12-20

Probabilistic pitch tracking, shape-invariant phase vocoder, formants at ±12 semitones, dedicated handling of vocal
fry and falsetto. Every change was checked against a frozen 0.1.1 baseline with an automatic comparator.

### Added

- **Probabilistic pitch tracking** (default), after pYIN and run causally, with no added latency: YIN candidates
  weighted over 100 thresholds (Beta prior), multiple check per candidate, a forward-filtered hidden Markov model over
  20-cent bins with voicing states. The confidence is now P(voiced) × (1 − d'). Classic YIN remains as a mode.
  - Octave-leap arpeggio 110–440 Hz: 0 errors in 140 frames. Voice against noise: mean P(voiced) 1.00 against 0.0001.
  - Lip trill on VocalSet: voiced frames from 82.6 % to 91.3 % (the technique is voiced throughout).
- **Shape-invariant harmonic phase locking** in the phase vocoder: in voiced frames with resolved harmonics each
  harmonic's phase is tied to a least-squares virtual fundamental, so every period keeps the input's waveform. It
  engages without moving the phases and stays off on fast pitch movement.
  - Source-filter vowel, steady: phase-relation (shape) error 62–128° → 0.0–0.4°; pulse crest in 1.5–5 kHz within
    0.2 dB of exact resampling (was up to 6.1 dB lower, the smearing heard as phasiness).
  - With ±50-cent vibrato: 70–97° → 14–48°.
- **PSOLA period hold:** frames the tracker cannot call voiced but that are voice-like (periodic, at voice level:
  vocal fry, lip trills, rough onsets) keep the last valid period, follow a stable candidate, or start from one, and
  are transposed instead of passing at their original pitch.
- **Envelope through the harmonic peaks** for high voices and falsetto (cubic between harmonics, blended in from
  200 to 300 Hz, on steady pitch): preservation error at 330–587 Hz from 4.2–10.0 dB to 0.5–3.5 dB.
- **USE HIGH QUALITY hint** when the voice stays below 70 Hz on a 2048-point quality profile.
- Tools: `zpitch_analyze` (per-hop tracker output of a WAV file as CSV), `Analysis/Python/compare_runs.py`
  (regression comparator against a frozen baseline), `Analysis/Python/pghi_eval.py` (phasiness metrics and the PGHI
  evaluation).

### Fixed

- **Phase vocoder transient detector.** Its 60 dB gate referred to the maximum above 1 kHz, so on tones with little
  high-frequency energy it read window leakage, whose level swings by many dB from frame to frame: 24 % of the frames
  of a steady 220 Hz tone restarted their phases and the shifted partial split into components a few hertz apart.
  The gate now refers to the whole spectrum: energy away from shifted partials from −1.8 dB to −77 dB.
- **Formants at ±12 semitones.** The correction limit (24 dB) clipped the corrections that large shifts need (up to
  36.5 dB on the test vowel). It now scales with the distance between the shifted and the target envelope beyond
  8 semitones: harmonic-level error from 6.3–6.5 dB to 2.2–2.3 dB, the estimator's own floor. Nothing changes up to
  8 semitones. The extra range applies to harmonic regions only; noise between harmonics keeps the 24 dB limit, so
  lip trills and breathy voices do not get noisier at −12 semitones.

### Changed

- Voice-like frames that are not called voiced use their candidate's envelope resolution (at least 100 Hz) instead
  of the coarse 1 kHz envelope meant for noise.
- Granular engine: the splice window locks to the detected period only on clearly periodic frames (confidence
  > 0.7, i.e. d' < 0.3 as before); the new tracker also calls rougher frames voiced, whose period jitters.
- VocalSet evaluation: rates are pooled over frames (a file with 2 valid frames no longer weighs as much as one with
  600); new untransposed-frame metric.

### Evaluated, not adopted

- **PGHI** (phase-gradient heap integration, Průša & Holighaus 2017), in its published time-stretch-and-resample
  form. It rebuilds the phase from the magnitude, which for resolved harmonics does not contain the voice's phase
  relations: shape error 68–100°, the same as the 0.1.1 phase vocoder. Harmonic phase locking was adopted instead.

### Measured

Synthetic signals (`docs/VALIDATION.md`) and VocalSet, 200 recordings, 3200 renders (`docs/VALIDATION_VOCALSET.md`),
compared with the frozen 0.1.1 results by `Analysis/Python/compare_runs.py`.

| Measure | 0.1.1 | 0.2.0 |
|---|---|---|
| Formant error, ±12 st, f0 110–220 Hz | 6.4–7.4 dB | 2.2–4.9 dB |
| Formant error, ±5 and ±12 st, f0 330–587 Hz | 4.2–10.0 dB | 0.5–3.5 dB |
| Phase relations between harmonics, steady vowel | 62–128° | 0.0–0.4° |
| VocalSet, phase vocoder envelope distance at −12 / +12 st | 7.3 / 12.0 dB | 5.5 / 11.1 dB |
| VocalSet, forced PSOLA frames left untransposed, lip trill / vocal fry | 6–8 % / 19–27 % | 3–5 % / 15–20 % |
| VocalSet, gross pitch errors at ±12 st, Auto and phase vocoder (floor 2.6–4.5 %) | 1.0–1.4 % | 0.9–1.5 % |
| Synthetic pitch matrix (108 cases per engine) | unchanged | unchanged |
| CPU at 48 kHz (interleaved measurement) | — | +0.4 % of a core (tracker), +0.02 % (phase locking) |

30 measures improve. Four move beyond the comparator's tolerance, all explained in `docs/DEVELOPMENT_LOG.md`:

- phase vocoder fine pitch error at +12 st, 5.8 → 6.2 cents: without preservation it is identical in both versions
  (5.10 cents), so it comes from the larger formant corrections acting on the pitch estimator, not from the
  transposition (the lip-trill subgroup moves the same way, 25.2 → 26.6 cents);
- granular clicks on lip trills at +5 st, 2 → 6: the granular total is unchanged (24 = 24), the clicks moved between
  techniques (vocal fry −5 st: 7 → 2);
- envelope distance of long tones at +12 st in Auto, 7.5 → 9.0 dB: one recording moves across the median, and its
  output is cleaner (energy between harmonics −14.3 → −24.0 dB), which a third-octave measure counts as distance when
  bands hold no partial.

## [0.1.1] — 2026-12-20

Fixes found by testing on real singing (VocalSet).

### Fixed

- **Phase vocoder level under vibrato.** Phases now refer to the frame centre (zero-phase framing). With integer-bin
  shifts, a frame-start reference turned the within-frame frequency error into a centre phase error that changed from
  frame to frame under vibrato, so overlapping frames partly cancelled.
  - Synthetic 5 Hz vibrato at N = 4096: −3.2 to −6.5 dB before, −0.4 to −1.3 dB now.
  - Real singing, High Quality, level at −5 / +5 st: from −3.2 / −6.3 dB to −0.7 / −3.3 dB (the expected value).
  - 2048-point frames at 55 Hz: worst periodicity error from 48 to 6.3 cents.
- **Pitch tracking with a dominant upper harmonic.** YIN now checks integer multiples of the first dip. On belt voice
  the third harmonic, boosted by F1 near 1 kHz, made it return 3·f0, and PSOLA produced octave and fifth errors (one
  recording: 18 % of frames off by more than 50 cents, now 2 %).
- **Hybrid engine blend.**
  - The PSOLA weight now follows the input time of the output sample; it ran about 57 ms ahead.
  - It is multiplied by the share of voiced PSOLA grains, with a 4 ms crossfade. Where confidence dips, PSOLA no
    longer leaks grains at the original pitch: that component went from −15 to −28 dB on a test signal.

### Added

- Real-voice evaluation on VocalSet (`Analysis/Python/vocalset_eval.py`, report in `docs/VALIDATION_VOCALSET.md`): pitch
  error against a resampling measurement floor, long-term envelope with and without preservation, clicks, level. The
  dataset itself is not distributed.
- Regression tests: phase-vocoder level with vibrato, YIN with a dominant second or third harmonic, hybrid
  untransposed component.

### Changed

- The DSP version string is generated from the project version.

### Measured (VocalSet, 200 recordings, 3200 renders)

- **Pitch:** at ±5 semitones the gross error rate is 0.4–1.3 % for every engine, the same as the measurement floor
  (0.9–1.3 %); at ±12 semitones 2.2–4.0 %, against a floor of 3.8–4.5 %.
- **Formants:** long-term envelope distance with preservation 5.2–6.3 dB, against 10.7–11.1 dB without.
- **Glitches:** none in the phase vocoder; at most about one every 70 s of audio in the other engines.

## [0.1.0] — 2026-12-20

First release.

### Added

- **ZIPTA DSP library** (C++20, JUCE-independent):
  - YIN pitch tracking with causal queries, so the output never depends on the host block size;
  - cepstral true envelope with an F0-adaptive lifter, started from a running maximum over one harmonic spacing;
  - LPC-10 formant tracking from the polynomial roots, with confidence and continuity;
  - peak-based phase vocoder (Laroche & Dolson) with identity phase locking, transient phase reset and linked stereo;
  - pitch-synchronous TD-PSOLA with formant scaling;
  - low-latency two-tap granular shifter;
  - hybrid PSOLA / phase-vocoder blending.
- **Formant processing:**
  - continuous formant preservation (0–100 %, partial follow included);
  - global formant shift;
  - per-formant F1–F4 shift and gain, scaled by tracker confidence;
  - formant intensity, spectral tilt and brightness compensation;
  - consonant, breath and transient protection.
- **Integrity:**
  - artifact risk estimate with six factors;
  - ZAIC integrity control (Manual, Assisted with engine recommendation, Adaptive strategies);
  - monitor with seven explainable artifact indicators, envelope error and pitch error.
- **Options:**
  - 7 processing modes: Transparent, Vocal, Polyphonic, Monophonic, Transient Preserve, Creative, Extreme;
  - 6 quality profiles with declared latency: Eco, Low Latency, Balanced, High Quality, Ultra, Offline Master;
  - 5 engines: Auto, Phase Vocoder, PSOLA, Granular, Hybrid;
  - 3 stereo modes: Linked, Independent, Mid/Side.
- **VST3 and Standalone plug-in** (Windows x64):
  - 35 automatable parameters with stable IDs;
  - MIDI pitch bend (±1–24 st) and note transposition relative to middle C;
  - free or tempo-synced LFO for pitch and formants;
  - formant link;
  - A/B comparison;
  - latency computed from the settings and reported to the host;
  - versioned state.
- **Editor in the ZYGOTE COMP visual style:**
  - formant monitor: spectra, input / target / output envelopes, F1–F4 with confidence;
  - pitch monitor and artifact monitor;
  - four advanced pages (Identity, Formants, Modulation, Engine);
  - resizable from 960×640 to 1920×1280.
- **257 factory presets** in 22 categories, each with a description, intended source, intended result and limitations.
  Presets never change the quality profile (latency) or bypass.
- **Tools:**
  - `zpitch_render`: offline renderer with monitor dump and settings sidecar;
  - `zpitch_perf`: CPU cost;
  - `zpitch_ui_snapshot`: off-screen editor render;
  - Python validation suite and report generator.
- **Documentation** (Italian): research report and summary, architecture, mathematics, measurement protocol, user
  manual, validation results, development log, roadmap.

### Fixed during development (measured; see docs/DEVELOPMENT_LOG.md)

- The true envelope stayed 18–37 dB under the harmonic peaks after six iterations. At a sharp band edge, formant
  preservation therefore boosted the top harmonics by 16 dB, which misled pitch measurement at −1 semitone.
- PSOLA assigned each analysis mark the period of a pitch estimate about 30 ms old, so its output pitch lagged a
  vibrato (22 cents RMS). Marks now wait for the estimate that describes their position: 3.1 cents RMS. The PSOLA
  latency rose from 2600 to 3944 samples at 48 kHz.
- The granular engine's two taps could sit half a period apart, so the crossfade cancelled the signal periodically.
  Sidebands were stronger than the shifted partial; they are now −29 to −41 dB.

### Measured (synthetic signals, 48 kHz; details in docs/VALIDATION.md)

- **Pitch accuracy:** specification matrix of 9 fundamentals (55–1760 Hz) × ±1, 2, 5, 7, 12, 24 semitones.
  - Phase vocoder in High Quality: all 108 cases within 0.005 cents.
  - Granular: all within 3.1 cents.
  - PSOLA: within 1.6 cents from 60 Hz up.
  - Phase vocoder in Balanced: 101 of 108 within 1 cent; at 55 Hz the 2048-point frame does not resolve the harmonics
    (use High Quality).
- **Formant preservation:** up to ±7 semitones 1.8–5.1 dB RMS against 7.1–10.9 dB without; at ±12 semitones 6.4–7.4 dB
  against 13.5–15.1 dB.
- **Integrity:** null test exact, latency alignment exact, output independent of the host block size, no allocation in
  the audio path. The built VST3 passes host tests at 44.1/48/96/192 kHz.
- **CPU:** one core, stereo, 48 kHz.
  - Phase vocoder Balanced 10.0 %, High Quality 10.1 %, Ultra 17.6 %.
  - Hybrid 10.5 %, PSOLA 3.0 %, granular 2.9 %.

### Known limitations

- PSOLA works from 60 Hz up; Auto and Hybrid use the phase vocoder below 70 Hz.
- With 2048-point frames (Eco, Low Latency, Balanced) fundamentals below about 60 Hz are not resolved; choose High
  Quality.
- Formant preservation is less accurate at ±12 semitones (6–7 dB RMS on the synthetic vowel).
- No dedicated handling of creaky voice or falsetto yet.
- Validation on synthetic signals only; no listening tests yet.
- Windows x64 only; binaries are not code-signed.

