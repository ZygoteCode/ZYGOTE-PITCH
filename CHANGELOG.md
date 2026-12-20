# Changelog

All notable changes to ZYGOTE PITCH are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/).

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

