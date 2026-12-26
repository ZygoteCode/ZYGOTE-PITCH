# Neural pitch shifting of voice: what it adds beyond a good source-filter DSP (2020-2026)

**Takeaway**
1. The clearest octave evidence (singing, 44.1 kHz) puts the best neural system about 30 MUSHRA points above WORLD and TD-PSOLA at -12, but only 8-11 above at +12.
2. It took 580 h of singing and 1M steps on 8 data-centre GPUs; that cannot be reproduced on an RTX 2060 in a few hours.
3. No result was found at 48 kHz, against a sinusoidal/residual phase vocoder, or against commercial shifters with listener scores.
4. No evidence was found that a network under 1M parameters improves a DSP pitch shift; it is a hypothesis to test, not a known gain.
5. Realistic: DSP keeps the signal and a small network predicts parameters; a full neural engine only as an optional pretrained or fine-tuned model whose weight licence has been checked.

Marking: **verified** = page or PDF opened and read for this note; **not re-checked** = search snippet or secondary mention only. Items already in `neural_and_validation.md` are not repeated.

## 1. Controllable-f0 systems and their listening scores

### Neurodyne (Interspeech 2025): the best octave table found
Source: https://arxiv.org/pdf/2505.15368 (**verified**, v4).

MUSHRA-like, 1-100, 15 listeners experienced in audio generation, global key shift of singing. Quality score / singer-similarity score:

| System | -12 | -6 | 0 | +6 | +12 |
|---|---|---|---|---|---|
| WORLD | 42 / 42 | 53 / 57 | 76 / 83 | 64 / 68 | 55 / 60 |
| TD-PSOLA | 42 / 44 | 55 / 59 | 90 / 92 | 61 / 65 | 58 / 62 |
| DiffPitcher | 26 / 33 | 37 / 48 | 57 / 75 | 42 / 54 | 27 / 40 |
| SiFi-GAN | 58 / 51 | 67 / 65 | 89 / 90 | 74 / 74 | 66 / 66 |
| PC-NSF | 59 / 53 | 66 / 66 | 90 / 91 | 72 / 74 | 52 / 57 |
| Neurodyne | 73 / 64 | 78 / 75 | 88 / 91 | 76 / 75 | 62 / 64 |

Ground truth: 93. Reading the table:
- At +12, SiFi-GAN (66) beats Neurodyne (62) on quality; at -12 Neurodyne leads clearly.
- Neurodyne still loses 16 quality points at -12 and 26 at +12 relative to its own zero shift. The problem is not solved.
- F0 RMSE at +12: Neurodyne 81, WORLD 96, TD-PSOLA 90, SiFi-GAN 102, PC-NSF 232 (units as printed).
- Setup: 44.1 kHz, 128 mel bins, hop 512, 580 h training mix, batch "maximum available", 1M steps on 8 MI250X. No parameter count, CPU speed or licence was found in the text.
- Commercial plug-ins: compared only through 8 samples on a demo page ("equivalently or even better"), with no scores.

### SiFi-GAN (ICASSP 2023), numbers not in the earlier note
Source: https://arxiv.org/pdf/2210.15533 (**verified**).

Singing, 24 kHz, one female singer, 4.35 h of data, 400k steps, 20 listeners, MOS 1-5:

| Factor | WORLD | uSFGAN | HiFi-GAN+Sine | SiFi-GAN |
|---|---|---|---|---|
| x1.0 | 2.98 | 3.55 | 3.86 | 3.90 |
| x0.5 | 2.63 | 2.97 | 2.95 | 3.29 |
| x2.0 | 2.74 | 3.23 | 2.69 | 3.05 |

Ground truth 3.99. 11.3M parameters; single-CPU real-time factor 0.74 (AMD EPYC 7542), uSFGAN 3.97. Inference from this: at 48 kHz the cost would roughly double, so beyond real time on one core.

### Other work
- Pseudo-cepstrum (Dec 2025): a DSP edit of the mel spectrogram lets unmodified vocoders shift pitch. Speech, 24 kHz, 10 utterances, crowd MOS, -12 to +12. TD-PSOLA, HiFi-GAN and Vocos score highest, then WaveFM; BigVGAN is worst. All decline towards the ends. Exact values are only in a figure. https://arxiv.org/pdf/2512.16519 (**verified**)
- Shallow-diffusion restoration of pitch-shifted singing (Jan 2026): a diffusion model cleans a WORLD shift. 44.1 kHz, 20 residual layers of 512 channels, 100-step schedule with DPM-Solver, trained on an RTX 3090. Objective scores only at ±3/6/12; no listening scores found; TD-PSOLA still wins on log-spectral distance. https://arxiv.org/html/2601.10345v1 (**verified**)
- PC-NSF-HiFiGAN / OpenVPI: fine-tuning needs 44.1 kHz audio, about 2000 steps for a small set; key augmentation only x0.9-1.4. The repository page shows an MIT label and also says the vocoder is based on CC BY-NC-SA 4.0. https://github.com/openvpi/SingingVocoders (**verified**). The release page shows AGPL-3.0 and says nothing clear about weights: https://github.com/openvpi/vocoders (**verified**). Treat weights as unusable until the licence is settled.
- PitchFlower, a pitch-controllable neural codec (2025): https://arxiv.org/pdf/2510.25566 (**not re-checked**).

## 2. Known failures

- **Octave up breaks voicing.** At x2.0 the voiced/unvoiced error is 19-26% for HiFi-GAN variants, 10% for SiFi-GAN, 7% for WORLD. https://arxiv.org/pdf/2210.15533 (**verified**)
- **F0 outside training data.** GAN vocoders differ widely; some mostly produce the training-set median pitch. https://www.isca-archive.org/interspeech_2021/perrotin21_interspeech.html (**not re-checked**)
- **Metallic noise from leakage.** Without adversarial disentanglement the latent keeps the old pitch; the output turns metallic or contains both pitches. https://arxiv.org/pdf/2505.15368 (**verified**)
- **Timbre drift.** Source-filter decomposition assumes pitch and envelope are independent; the authors say this is incomplete and hurts identity at large shifts. Same URL (**verified**).
- **Buzz** from hand-made sine excitation (uSFGAN); weak high frequencies when the excitation lacks harmonics. https://arxiv.org/pdf/2210.15533 (**verified**)
- **Gender or data bias.** A SiFi-GAN pretrained on female singers struggled with male voices. https://arxiv.org/html/2601.10345v1 (**verified**)
- **Loss with no shift.** WORLD scores 76 and DiffPitcher 57 at zero shift against 93 for the original. https://arxiv.org/pdf/2505.15368 (**verified**)
- **Breath and consonants:** no measured, pitch-shift-specific study was found. **48 kHz:** no listening result found.

## 3. Hybrids and small networks

- Neural homomorphic vocoder: network-controlled DSP filters, about 0.6M parameters. Not tested here for pitch shifting. https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/11842722 (**not re-checked**)
- Ultra-lightweight DDSP vocoder (speech): 15 MFLOPS, real-time factor 0.003 on one 2 GHz Xeon thread. No pitch-shift test seen. https://arxiv.org/html/2401.10460v1 (**not re-checked**)
- DDSP vocoder driven by a network for speech enhancement: improves STOI 4% and DNSMOS 19% over baselines. Enhancement, not shifting. https://arxiv.org/html/2508.14709v1 (**not re-checked**)
- SawSing: a network estimates time-varying filters applied to a sawtooth, harmonic part of singing. https://arxiv.org/pdf/2208.04756 (**not re-checked**)

**Verdict on evidence:** small networks can drive DSP synthesis efficiently. None of these shows that one improves an already good DSP pitch shifter in a listening test.

## 4. Commercial shifters

This part is thin: two searches and one review.
- Waves Vocal Bender: the Sound on Sound review reports no AI claim; Waves claims zero added latency; extreme settings can sound "cartoon"-like. https://www.soundonsound.com/reviews/waves-vocal-bender (**verified**)
- Neural DSP Mantra (2025): a multi-module vocal processor from a neural-modelling company. Which of its pitch functions, if any, are neural was not established. https://www.soundonsound.com/reviews/neural-dsp-mantra (**not re-checked**)
- Slate MetaPitch: its low-latency mode trades some pitch and formant quality. No AI statement seen. https://docs.slatedigital.com/MetaPitch/MetaPitch.html (**not re-checked**)
- No pitch or formant shifter with a documented neural engine, stated latency and independent quality score was found. This is absence of evidence, not proof none exists.

## 5. Best published octave result and its judge

Neurodyne at -12: quality 73, similarity 64 (GT 93), best of the six. At +12: SiFi-GAN 66 / 66 against Neurodyne 62 / 64, within overlapping intervals (±4 to ±6). Judge: 15 human listeners, MUSHRA-like, by the authors. https://arxiv.org/pdf/2505.15368 (**verified**). It is one author-run test with basic DSP baselines, not an independent benchmark.

## What this means for the decision (inferences, not sourced facts)

- The neural advantage is largest downward, where TD-PSOLA and WORLD fall to 42. A good sinusoidal/residual engine may already sit above those baselines, so the real gap is unknown. Measure it first: same MUSHRA design, our engine against SiFi-GAN and PC-NSF at ±12, downsampled and full band.
- Zero-shift transparency favours keeping the signal in DSP: resynthesis pays a cost even without shifting.
- Within 2060 hours, in order of risk:
  1. A network under 1M parameters predicting noise share per band and envelope correction for the rebuilt harmonics. Ground truth: the same singer at both octaves (e.g. VocalSet), or analysis-resynthesis self-supervision.
  2. A small post-repair network on DSP output.
  3. Fine-tuning a pretrained vocoder for the "studio" engine, only if its weight licence permits.
  4. Training a Neurodyne-class model from scratch: not realistic.
- For the 10.6 ms mode, none of the published systems above documents a latency that fits; treat neural work as optional at 85-170 ms or offline until measured.
