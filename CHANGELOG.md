# Changelog

All notable changes to ZYGOTE PITCH are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/).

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

