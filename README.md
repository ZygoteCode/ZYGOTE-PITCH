# ZYGOTE PITCH

**Pitch and formant shifting for voices and instruments — ZIPTA (ZYGOTE Identity-Preserving Transformation Architecture).**

ZYGOTE PITCH is an open-source VST3 pitch shifter that treats pitch and formants as two separate,
measurable quantities. It moves the fundamental while keeping (or deliberately reshaping) the
spectral envelope that carries vowel identity and timbre, and it reports what it is doing through
real analysis displays rather than decorative meters.

> **Status: in development (pre-0.1.0).** The DSP core and its test suite are in place; the plugin
> wrapper, the user interface, presets and the first release are in progress. This README is
> updated with every chunk of work.

## What is implemented (DSP core)

- **Pitch analysis** — YIN with FFT-based difference function, cumulative-mean normalisation,
  parabolic interpolation and a 3-frame median; causal queries so the output does not depend on
  the host block size.
- **Spectral envelope** — cepstral *true envelope* (Imai & Abe; Röbel & Rodet) with an
  F0-adaptive half-Hamming lifter ending just below the first rahmonic, started from a running
  maximum over one harmonic spacing (measured: within 0–1 dB of the harmonic peaks after two
  iterations).
- **Formant tracking** — LPC-10 on the frame's power spectrum, formants from the polynomial roots
  (frequency, bandwidth, confidence), with continuity tracking.
- **Engines**
  - Peak-based phase vocoder (Laroche & Dolson) with identity phase locking, transient phase
    reset and linked stereo.
  - Pitch-synchronous TD-PSOLA with formant scaling.
  - Low-latency two-tap granular shifter.
- **ZIPTA coordinator** — hybrid PSOLA/phase-vocoder blending, a risk estimate, adaptive
  integrity strategies (Manual / Assisted / Adaptive), formant preservation with partial follow,
  per-formant (F1–F4) shift and gain, consonant and breath protection, and explainable monitor
  indicators.

## Measured so far

All values come from the C++ test suite on synthetic signals with known ground truth (48 kHz):

| Test | Result |
|---|---|
| End-to-end pitch accuracy (110/220/440 Hz × ±1, ±5, ±12 st) | within 5 cents |
| Formant preservation, −5 / +5 st (harmonic levels vs. analytic envelope) | 1.7 / 2.2 dB RMS (9.5 / 8.8 dB without preservation) |
| Formant shift +4 st at unchanged pitch | 2.6 dB RMS against the shifted envelope |
| LPC formants of a synthetic /a/ at f0 110–230 Hz | F1–F3 within 5 % |
| Real-time contract | no allocation in the audio path (verified by an allocation counter) |

Measurements, failed hypotheses and design decisions are logged in
[`docs/DEVELOPMENT_LOG.md`](docs/DEVELOPMENT_LOG.md) (Italian).

## Building

Requirements: Windows 10/11, Visual Studio 2022 or newer with the C++ workload (CMake and Ninja
are used from the Visual Studio installation), PowerShell.

```powershell
.\scripts\fetch_dependencies.ps1   # JUCE and Catch2 at pinned versions into External/
.\scripts\build.ps1                # configure + build (Release) + run the tests
```

## License

ZYGOTE PITCH is free software under the **GNU Affero General Public License v3.0** — see
[`LICENSE`](LICENSE). It uses [JUCE](https://juce.com) under its AGPLv3 option and
[Catch2](https://github.com/catchorg/Catch2) (BSL-1.0) for tests. VST is a registered trademark of
Steinberg Media Technologies GmbH.
