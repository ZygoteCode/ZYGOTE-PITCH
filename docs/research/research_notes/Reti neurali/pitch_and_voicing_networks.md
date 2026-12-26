# Small neural networks for F0, voicing, creak and mono/poly

**Takeaway**
1. Yes for robustness: recent small estimators far outscore classical trackers on degraded audio, but no public figure compares them with our own tracker.
2. The fit for a causal plug-in is a tiny DSP-feature hybrid (about 69k parameters, 59 MFLOPS, 10 ms delay), not an off-the-shelf model.
3. Creak and strong subharmonics stay unsolved; no source found covers rumble or a mono/poly decision.
4. Training is cheap (published example: 3.9 h on a laptop GPU); labels and data licences are the real risks.
5. Recommendation: first run an existing small model on our held-out set, then train our own causal multi-head network.

Marking: **[V]** = page opened and read during this research (through a summarising fetch tool); **[NR]** = not re-checked (search snippet or prior knowledge). "Inference" = our reasoning, not a source.

## 1. Estimators

| Model | Size | CPU cost | Delay / look-ahead | Licence |
|---|---|---|---|---|
| CREPE full / tiny | 22.2M [V1]; tiny about 0.49M [NR2] | full 282 GFLOPS, tiny 7.4 [V3]; 0.4x real time [V4] | about 32 ms before Viterbi [V3] | MIT [NR2] |
| FCN-F0 | not checked | not checked | not checked | [NR5] |
| PENN (FCNF0++) | not reported [V6] | RTF 0.089 [V6] | not reported | MIT [NR7] |
| SPICE | not checked | 86x real time [V4] | not checked | TF-Hub [NR8] |
| PESTO | about 130k [V1] | RTF 0.035, i9-12900H [V1] | about 70 ms default; lower with buffer refilling [V1] | code LGPL-3.0, weights licence not stated [V9] |
| RMVPE | large U-Net, size not checked [NR10] | 13.6x real time [V4] | not checked | Apache-2.0 [NR11] |
| FCPE | not checked | 27.8x real time [V4] | not checked | MIT [NR12] |
| SwiftF0 (current) | 14,386 [V13] | 180x batch; 16x streaming in 20 ms chunks [V13] | **176 ms look-ahead** [V13] | code and weights MIT; part of training data non-commercial [V13] |
| Basic Pitch (polyphonic notes) | under 17k [NR14] | not checked | not checked | Apache-2.0 [NR15] |
| DSP-assisted "Joint" | 68,769 | 59 MFLOPS | 10 ms | see [V3] |

The SwiftF0 paper describes an older 95,842-parameter version, about 42x faster than CREPE on CPU, with 91.80 % harmonic mean at 10 dB SNR (more than 12 points above CREPE) [V16].

### Accuracy, clean and degraded

Independent-looking but **not independent**: this benchmark is maintained by the SwiftF0 author. Score is pitch F1 at 50 cents; 10 corpora, 65-400 Hz for most [V17].

| Tracker | Clean | Background | Reverb | All three | Voicing F1 | Octave up / down |
|---|---|---|---|---|---|---|
| SwiftF0 | .949 | .754 | .784 | .628 | .844 | .34 / .42 |
| RMVPE | .943 | .749 | .786 | .591 | .837 | .76 / .52 |
| FCPE | .935 | .716 | .744 | .513 | .812 | .73 / 1.02 |
| CREPE | .914 | .657 | .696 | .489 | .781 | 1.53 / .37 |
| PESTO | .868 | .663 | .674 | .485 | .850 | 3.39 / .80 |
| PENN | .854 | .427 | .645 | .303 | .720 | 1.22 / 1.55 |
| Praat | .925 | .557 | .706 | .416 | .815 | .40 / 4.47 |
| pYIN | .678 | .407 | .605 | .336 | .656 | .54 / 1.79 |

"All three" = background + room + microphone filtering. Octave figures are rates as published (apparently percent). Our 2.6 % comes from other data and another definition, so it must not be compared with this table.

Other self-reported figures:
- PENN: RPA 98.25 %, voicing F1 0.982 on PTDB + MDB-stem-synth test splits, trained on those same corpora [V6]. The benchmark above shows how much this drops out of domain.
- PESTO: RPA 97.7 % on MIR-1K. With accompaniment, trained on clean vocals only, 46.8 % at 0 dB; with music augmentation 95.9 % at 10 dB and 79.2-82.5 % at 0 dB, still below CREPE (85.8 %) at 0 dB [V1].
- DSP-assisted Joint: raw cent accuracy 92.02 % against CREPE 92.31 % on clean PTDB; reported more robust than CREPE at low SNR (figure only) [V3].

## 2. Hard cases

- **Subharmonics** (sustained vowels, 15,941 intervals): overall accuracy FCN-F0 96 %, CREPE 95 %, Harvest 95 %, Praat 88 %. On intervals with subharmonic-to-harmonic ratio above -10 dB, correct estimates fall to 63.7 % (FCN-F0), 54.3 % (Harvest), 53.4 % (CREPE), 3.4 % (Praat). None is reliable above -3 dB [V18].
- **Creaky voice:** many classical trackers call creaky regions unvoiced [NR19]. None of the estimator sources above reports a creak score.
- **Very low latency:** PESTO's VQT needs long windows (8192 samples at 48 kHz); refilling the buffer cuts lag, with RPA 97.4 % against 97.7 % at maximum refill (zero-filling 95.4 %) [V1].
- **Reverberation:** even the best models lose about 16 points (0.949 to 0.784) [V17].
- **Backing vocals:** no number found. Inference: a second voice at similar level is ill-posed for a single-F0 head, so it needs the mono/poly head.
- **Rumble:** no source isolates it. Inference: it is easy to synthesise with exact labels, and a harmonic-evidence front end plus augmentation should handle it; this must be tested, not assumed.

## 3. Joint tasks

- **Creak:** DeepFry (under 5M parameters, raw waveform, 5 ms frames) predicts creak, voicing and pitch together. Creak F1 is 71.57 (precision 67.4, recall 76.3) against 41.5 (Kane et al.) and 42.7 (Praat). Adding the voicing and pitch heads raised F1 from 68.99 to 71.57. Trained on only about 24 minutes [V20]. Software licence not stated on the paper page.
- **Polyphony:** Basic Pitch jointly predicts onsets, multipitch and notes; the multi-head output improved note accuracy [V21]. It is a note transcriber, not a low-latency "one voice or several" switch.
- Inference: a shared small trunk with heads for F0 posterior, voicing, creak and mono/poly adds very little CPU. No source found has exactly this combination. The mono/poly labels can be exact by mixing stems.

## 4. Training recipes

- **Supervised on a mixed corpus with heavy augmentation:** SwiftF0 0.3.0 trains 14k parameters for 270 epochs in 3.9 h on an RTX 4070 Laptop (noise, music, speech, room impulses, MP3). The prepared data is CC BY-NC-SA 4.0 [V22].
- **Distillation from a big teacher:** the DSP-assisted model used about 200 h of speech labelled by CREPE + Viterbi (20-cent steps, confidence as voicing proxy), additive noise, random filters and gain (-60 to +10 dB), 10 epochs on one V100 [V3].
- **Label pitfalls:** the same authors had to remove female PTDB reference values below 125 Hz because of period doubling and labelling errors [V3]. Inference: a student copies the teacher's octave errors, so require teacher/DSP agreement, mask disagreements and frames near onsets and offsets, and never use CREPE as the only judge of creak.
- **Self-supervision (pitch equivariance):** PESTO trains without annotations, batch 256, 50 epochs, about 845 MB on a GTX 1080 Ti; wall-clock time not reported [V1]. Transfer is weaker (PTDB RPA 87.7 % when trained on MIR-1K) [V1], and it gives no creak or polyphony labels. SPICE follows the same idea [NR8].
- **Synthetic exact truth:** SwiftF0 added TTS-generated SpeechSynth data [V16]. Inference: a glottal-source synthesiser with controlled jitter, pulse skipping, subharmonics, rumble and reverb gives exact labels where human ones are worst.
- Inference, order by value per training minute: synthetic exact truth + augmentation, then filtered distillation, then self-supervision as optional fine-tuning. No source compares them per minute.

## 5. Hybrids

- **DSP features in, small network decides:** instantaneous-frequency plus cross-correlation features give 92.02 % against about 91 % for either alone and 83.39 % for the classical baseline, at about 5000x less compute than CREPE [V3]. This is the strongest evidence for our case.
- A version of this idea ships in the Opus codec's neural tools [NR23].
- **Network as prior, DSP for the fine value:** no paper measuring exactly this gain was found. Inference: add the network posterior as an HMM observation term over YIN candidates, keep YIN's parabolic refinement for cents, and fall back to DSP alone when the network is disabled. It keeps current precision and targets the octave and voicing decisions.

## Fit with our latency budgets (inference)

- 10.6 ms (live): only a causal, short-context model (past samples allowed, zero or one hop ahead).
- 42.6 ms (default): same network, plus a few frames of HMM look-ahead.
- 170 ms (studio): SwiftF0's 176 ms is slightly over even this budget.
- CPU: 59 MFLOPS should be well under 1 % of a desktop core; not measured here.

## Sources

1. PESTO real-time paper: https://arxiv.org/html/2508.01488v1 (last part of the page not read)
2. CREPE: https://github.com/marl/crepe
3. DSP-assisted neural pitch: https://arxiv.org/html/2309.14507
4. Benchmark leaderboard: https://github.com/lars76/pitch-benchmark
5. FCN-F0: https://github.com/ardaillon/FCN-f0
6. PENN paper: https://arxiv.org/html/2301.12258v3
7. PENN code: https://github.com/interactiveaudiolab/penn
8. SPICE: https://arxiv.org/abs/1910.11664
9. PESTO code: https://github.com/SonyCSLParis/pesto
10. RMVPE paper: https://arxiv.org/abs/2306.15412
11. RMVPE code: https://github.com/Dream-High/RMVPE
12. FCPE: https://github.com/CNChTu/FCPE
13. SwiftF0 repository: https://github.com/lars76/swift-f0
14. Basic Pitch paper (parameter count not on the abstract page): https://arxiv.org/abs/2203.09893
15. Basic Pitch code: https://github.com/spotify/basic-pitch
16. SwiftF0 paper (abstract): https://arxiv.org/abs/2508.18440
17. Benchmark tables: https://raw.githubusercontent.com/lars76/pitch-benchmark/main/BENCHMARK.md
18. Subharmonic comparison: https://arxiv.org/html/2501.04789v1
19. Creaky voice patterns: https://arxiv.org/pdf/2006.00518
20. DeepFry: https://arxiv.org/html/2203.17019
21. Basic Pitch abstract: https://arxiv.org/abs/2203.09893
22. SwiftF0 training: https://github.com/lars76/swift-f0-training
23. Opus neural tools: https://github.com/xiph/opus
