# Listening assistants and automatic judges for a vocal pitch/formant shifter

**Takeaway**
1. Commercial assistants give a fast starting point (measure, build a chain, let the user accept and tweak); none of the pages read shows evidence that the result beats hand settings.
2. No off-the-shelf no-reference judge is good enough to choose between renders: best weighted utterance SRCC on singing is 0.53, and speech judges get 0.33-0.36.
3. No study was found validating round-trip or engine-agreement checks as quality measures; none validating any judge on pitch-shifted singing.
4. A few A/B choices by the user is the best-supported alternative (11 parameters, 11-24 comparisons in one small hearing-aid study).
5. Likely real gain: measuring the voice (pitch range, breaths, consonants, noise) to set analysis parameters. Likely decoration: an AI choosing shift and formant amounts.

Marks: **verified** = page opened in this round (read through an automatic page summariser, except the Bayesian-optimisation PDF, read as extracted text); **not re-checked** = search snippet or background knowledge only.

## 1. What music-software assistants do

**iZotope Nectar 3 Vocal Assistant** ([manual](https://s3.amazonaws.com/izotopedownloads/docs/nectar300/en/vocal-assistant/index.html), verified)
- The user first picks Assist and/or Unmask, then a "Vibe" and an intensity. Intent comes from the user, not from the audio.
- It needs playback; no duration is stated, and clips under 20 s should be looped.
- It sets input gain, EQ (character curve plus subtractive bands), dynamics, the vocal register for pitch correction, de-esser cutoff and threshold (only if sibilance is detected) and a little reverb.
- Nothing is applied until Accept; the user can go back or cancel.
- For pitch, the only setting listed is the register, a range measurement.
- The page does not say which parts are neural and which are rules.

**Other iZotope assistants** ([overview, 2021](https://www.izotope.com/en/learn/meet-the-izotope-assistants), verified): Neutron auto-detects the instrument and builds EQ, dynamics and saturation; Ozone builds a master with optional reference matching and a target level; RX Repair Assistant works on a selection and offers three chains of increasing strength. The article does not separate classifiers from rules.

**Nectar 4 review** ([Sound on Sound](https://soundonsound.com/reviews/izotope-nectar-4-advanced), verified): after a short analysis it builds a full chain that stays inspectable; the reviewer calls it a time-saving head start and an easy point of entry, to be adjusted slightly if needed. Harmony creation asks the user to confirm the key (a Detect button suggests it). This is one review, not user statistics.

**sonible smart:EQ** (not re-checked): the user picks a source profile, plays a few seconds, gets a curve, and is expected to adjust it ([search source](https://www.sonible.com/blog/smarteq-2-profiles/), [manual](https://www.sonible.com/wp-content/uploads/2018/12/manual-smartEQ-2-3.pdf)).

**Antares Auto-Key** (not re-checked): detects key and scale and sends them to Auto-Tune; reviewers treat it as a time-saver; it uses a third-party key-detection engine ([Sound on Sound](https://www.soundonsound.com/reviews/antares-auto-tune-pro), [Tape Op](https://tapeop.com/reviews/gear/132/auto-tune-access-auto-key-plug-ins)).

**Not covered:** Waves, FabFilter, LANDR. No forum evidence on how often users keep or discard proposals was found.

## 2. Automatic parameter setting in research

**ST-ITO** ([arXiv 2410.21233](https://arxiv.org/html/2410.21233), verified): black-box search (CMA-ES, population 64, up to 25 steps) over real plug-in parameters, scored by distance in a learned effect-style embedding.
- 36 to 73 parameters; about 1 minute per transfer, against about 1 s for a network that predicts parameters directly.
- Zero-shot style classification: 0.86, against 0.78 (DeepAFx-ST+), 0.74 (MFCC), 0.56 (CLAP).
- Listening test with 23 experienced listeners, 10 cases: better than the differentiable baseline on three vocal cases, unclear elsewhere.
- It needs a reference recording and a suitable effect chain. It imitates a style; it does not decide what sounds good.

**DeepAFx-ST** ([arXiv 2207.08759](https://arxiv.org/pdf/2207.08759), not re-checked): a network predicts parameters of differentiable effects so that the output matches a reference's style.

**Preference learning with A/B choices** ([arXiv 2103.13192](https://arxiv.org/pdf/2103.13192), verified)
- 11 hearing-aid parameters (gains and noise suppression); at most 24 comparisons to reach settings the user was satisfied with; one subject needed 24, another 11 from the same starting condition.
- In simulation: under 3 % RMSE after 30 comparisons, against 8-11 % for Gaussian-process baselines; a good estimate in under 20.
- The human study is small and its size is not clearly stated. It assumes each user has a single optimum. No network or GPU is needed, only a small probabilistic model.

## 3. No-reference judges

**SingMOS-Pro benchmark** ([arXiv 2510.01812](https://arxiv.org/html/2510.01812v4), verified). Weighted-average correlation with listeners, on generated singing:

| Judge | Utterance SRCC | System SRCC |
|---|---|---|
| DNSMOS, as released | 0.33 | 0.41 |
| UTMOS, as released | 0.36 | 0.54 |
| SHEET-ssqa, as released | 0.50 | 0.69 |
| SingMOS, as released | 0.53 | 0.69 |
| wav2vec2-large, fine-tuned on singing | 0.50 | 0.77 |

- SingMOS collapses to 0.09 utterance SRCC on one test split (0.70 on another).
- All experiments use 16 kHz audio, so a judge of this kind cannot hear anything above 8 kHz (my inference: breath, sibilance and "air" artefacts would be partly invisible).
- Pitch shifting is not evaluated. The data are synthesis and conversion systems, not DSP shifters.
- 7,981 clips, at least five ratings each; dataset listed as CC-BY-4.0 ([card](https://huggingface.co/datasets/TangRain/SingMOS-Pro/blob/main/README.md), not re-checked).

**Audiobox Aesthetics**: CC-BY 4.0 for most of the code and weights, built partly on WavLM ([model card](https://huggingface.co/facebook/audiobox-aesthetics), [paper](https://arxiv.org/pdf/2502.05139), not re-checked). Not in the singing table; size and speed not checked.

**NISQA** ([repo](https://github.com/gabrielmittag/NISQA), not re-checked): speech-transmission judge; from memory, code MIT but weights non-commercial (CC BY-NC-SA), to be checked before any use. **UTMOS** ([repo](https://github.com/sarulab-speech/UTMOS22)) and **DNSMOS** ([repo](https://github.com/microsoft/DNS-Challenge)): not re-checked. **PAM**: not researched.

Local speed and model sizes were not established in this round.

## 4. Self-consistency measures

- No study was found that uses shift-up-then-down error, or agreement between engines, as a quality measure and tests it against listeners.
- Round trips are used as a **training** constraint in pitch manipulation ([Neurodyne, arXiv 2505.15368](https://arxiv.org/pdf/2505.15368), not re-checked), not as a validated score.
- Cycle consistency alone admits degenerate but consistent solutions, including globally pitch-shifted ones, in a transcription setting ([arXiv 2605.24193](https://arxiv.org/pdf/2605.24193.pdf), not re-checked).
- My assessment: a round trip doubles the processing, rewards engines that are invertible (or that do little), and cannot see an error that the inverse cancels, such as a consistently wrong formant move. Usable as a developer alarm for gross failures, not to rank settings, unless a listening test on our own material shows otherwise.

## 5. Real-time adaptive control

- Adaptive effects drive parameters from features of the signal; the compressor is the classic case ([Frontiers review](https://www.frontiersin.org/articles/10.3389/fdigh.2018.00017), not re-checked).
- Reiss and De Man's *Intelligent Music Production* has sections on system stability and live processing; their content was not retrieved.
- No source on pumping or user surprise specifically was found. The following is engineering judgement, not literature: continuous changes to formant amount or engine choice are audible and make two playbacks differ; engine switching also risks latency and phase jumps. Safer: fast adaptation only of protection (voiced/unvoiced, breath) with hysteresis and fixed ranges; slow or one-shot, visible, user-accepted changes for everything else.

## 6. Where an assistant would matter (assessment, not proven)

| Candidate | Value | Method |
|---|---|---|
| Voice pitch range for the tracker and PSOLA | High: a wrong range causes audible errors | Measurement; a small pitch network only if the current tracker fails |
| Breath, consonant and noise thresholds | Medium to high | Level statistics or a small classifier |
| Key and note for fixed note mode | Convenience | Classical key detection |
| Engine and profile choice | Uncertain: depends on shift amount and taste | Offer 2-3 rendered candidates and let the user choose |
| Shift and formant amounts | Low: artistic intent | Leave to the user; offer presets |
| Automatic ranking by a neural judge | Not justified today | Would first need our own listening data |

Test before building: compare assistant settings with defaults on many recordings in a blind listening test. If the difference is not heard, the feature is decoration.
