# Neural pitch/formant transformation and validation methodology: research notes for ZYGOTE PITCH

Date: 2026-12-20.
Scope: (A) neural approaches to pitch and formant transformation and whether they can run in real time in a C++20/JUCE/VST3 plugin; (B) objective and subjective validation, synthetic ground truth, and test material we may legally use.

Claim labels:
- [ESTABLISHED]: consensus or simple maths.
- [PAPER: ...]: peer-reviewed paper or preprint.
- [STANDARD]: ITU recommendation text.
- [VENDOR DOC]: repository README or official project page.
- [DATASET DOC]: dataset page or licence file.
- [HYPOTHESIS]: our own inference, to be tested.
- [LORE]: common practice with weak sourcing.

Verification tags:
- "verified": read in this session (abstract, README, licence file or standard text).
- "not re-checked": well-known reference cited from prior knowledge with its canonical URL or DOI, not reopened this session.
- "unverified": could not be confirmed.

---

## A1. Neural methods for pitch and formant transformation: what exists, what it achieves, limits

### Takeaway
Published neural pitch and formant methods are mostly speech-domain, monophonic resynthesis systems. They analyse F0 plus an envelope or mel spectrogram, then regenerate the waveform with a vocoder, usually at 16-24 kHz. Source-filter designs (NSF, SiFiGAN, neural formant synthesis, HiFi-Glot) match ZIPTA's pitch/formant separation most closely. None of them has been shown to beat a good DSP shifter on full-band singing, instruments or polyphonic mixes.

### Cited Findings

**Neural pitch shifting and time stretching**
- [PAPER: Morrison, Jin, Bryan, Caceres, Pardo, arXiv:2110.02360 (Oct 2021), "submitted to ICASSP 2022"; verified, abstract]
  - Controllable LPCNet (CLPCNet) is an LPCNet variant that pitch-shifts and time-stretches speech.
  - The abstract says DSP methods are still preferred over deep learning for these tasks because of speed and quality, but that they introduce artifacts.
  - On unseen datasets, CLPCNet reports high pitch-shift accuracy relative to prior neural methods.
  - Its subjective quality and naturalness "meets or exceeds" competitive neural and DSP methods.
  - The abstract gives no numbers. — https://arxiv.org/abs/2110.02360
- [VENDOR DOC: clpcnet repository; verified, README]
  - Output is "generated audio at 16 kHz"; the model is trained on VCTK.
  - Baselines: original LPCNet, TD-PSOLA (a separate GPL-licensed repository) and WORLD.
  - Objective evaluation uses VCTK, a modified DAPS and a modified RAVDESS at constant ratios, plus modified RAVDESS at variable ratios.
  - Subjective evaluation uses modified DAPS (constant ratio) and modified RAVDESS (variable ratio).
  - Replication training is estimated at about 75 h on a 12-core CPU plus a V100.
  - Variable-ratio stretching needs HTK 3.4.0 and phoneme alignment.
  - No licence text and no public pretrained-weight download appear in the README. — https://github.com/maxrmorrison/clpcnet
- [PAPER: Valin & Skoglund, "LPCNet: Improving Neural Speech Synthesis Through Linear Prediction", ICASSP 2019, arXiv:1810.11846; not re-checked]
  - WaveRNN plus linear prediction; high-quality 16 kHz speech at a complexity "under 3 GFLOPS".
  - Code: https://github.com/xiph/LPCNet (licence believed to be BSD-3-Clause; unverified). — https://arxiv.org/abs/1810.11846

**Differentiable DSP and source-filter neural vocoders**
- [PAPER: Engel, Hantrakul, Gu, Roberts, "DDSP: Differentiable Digital Signal Processing", ICLR 2020, arXiv:2001.04643; not re-checked]
  - A harmonic-plus-filtered-noise synthesiser driven by network-predicted controls.
  - The paper reports independent control of pitch and loudness, extrapolation to pitches not seen in training, and timbre transfer.
  - It needs an F0 input (CREPE in the paper) and is monophonic.
  - Code: Apache-2.0, https://github.com/magenta/ddsp. — https://arxiv.org/abs/2001.04643
- [VENDOR DOC: magenta/ddsp-vst; verified, README]
  - Real-time "DDSP Effect" and "DDSP Synth" plugins built with JUCE: VST3 on Windows, AU and VST3 on macOS. Licence Apache-2.0.
  - Build notes mention TFLite/XNNPACK.
  - No latency or CPU figures are documented.
  - The repository was archived (read-only) on 2024-10-09. — https://github.com/magenta/ddsp-vst
- [PAPER: Wang, Takaki, Yamagishi, "Neural source-filter-based waveform model for statistical parametric speech synthesis", ICASSP 2019, arXiv:1810.11946; journal version, IEEE/ACM TASLP 2020, arXiv:1904.12088; not re-checked]
  - Neural source-filter (NSF) models build a sine-based excitation from F0 and shape it with a neural filter; they are non-autoregressive. — https://arxiv.org/abs/1810.11946 ; https://arxiv.org/abs/1904.12088
- [PAPER: Yoneyama, Wu, Toda, "Source-Filter HiFi-GAN: Fast and Pitch Controllable High-Fidelity Neural Vocoder", ICASSP 2023, arXiv:2210.15533; verified, abstract]
  - The abstract says HiFi-GAN's pitch controllability is "severely limited".
  - SiFiGAN adds source-filter structure: pitch is set by the excitation, and a resonance-filtering network conditioned on that excitation shapes the output.
  - For singing voice it beats HiFi-GAN and uSFGAN on quality and on single-CPU synthesis speed, and is easier to fit into real-time systems than uSFGAN.
  - The abstract reports no figures for F0 scaling outside the training range. — https://arxiv.org/abs/2210.15533
- [PAPER: Kong, Kim, Bae, "HiFi-GAN", NeurIPS 2020, arXiv:2010.05646; not re-checked]
  - 22.05 kHz output at 167.9x real time on one V100; a small-footprint version runs 13.4x real time on CPU.
  - Code: MIT, https://github.com/jik876/hifi-gan. — https://arxiv.org/abs/2010.05646
- [PAPER: Siuzdak, "Vocos: Closing the gap between time-domain and Fourier-based neural vocoders...", arXiv:2306.00814 (2023; v3 2024); verified, abstract]
  - Generates Fourier spectral coefficients directly instead of upsampling in the time domain.
  - Claims to match state-of-the-art quality with "an order of magnitude increase in speed" over time-domain GAN vocoders.
  - Code and weights: https://github.com/gemelo-ai/vocos (licence not checked). — https://arxiv.org/abs/2306.00814
- [PAPER: Lee, Ping, Ginsburg, Catanzaro, Yoon, "BigVGAN: A Universal Neural Vocoder with Large-Scale Training", ICLR 2023, arXiv:2206.04658; not re-checked]
  - A 112M-parameter vocoder trained on LibriTTS speech and tested zero-shot on out-of-distribution material: unseen speakers, languages and recording conditions, singing, music and instruments.
  - The paper is motivated by smaller vocoders degrading out of distribution. — https://arxiv.org/abs/2206.04658

**Neural formant control**
- [PAPER: Pérez Zarazaga, Malisz, Henter, Juvela, "Speaker-independent neural formant synthesis", Interspeech 2023, arXiv:2306.01957; abstract-level, via search summary]
  - A small set of formant and pitch parameters is mapped to a mel spectrogram, which a pre-trained HiFi-GAN turns into audio.
  - Reports better subjective quality and more accurate parameter reproduction than a WaveNet driven by conventional mel spectrograms.
  - The parameter set is enough to synthesise speakers not seen in training. — https://arxiv.org/abs/2306.01957
- [PAPER: Gu, Pérez Zarazaga, Wang, Wu, Malisz, Henter, Juvela, "HiFi-Glot: High-Fidelity Neural Formant Synthesis", arXiv:2409.14823 (2024, revised); abstract-level, via search summary]
  - A neural vocoder generates a glottal waveform; differentiable resonant (all-pole) filters then impose the formants explicitly.
  - Claims higher quality and naturalness, and more precise formant control, than industry-standard tools, with Praat as the benchmark.
  - Numbers not checked. — https://arxiv.org/abs/2409.14823

**Neural F0 trackers (validation references, not in the audio path)**
- [PAPER: Kim, Salamon, Li, Bello, "CREPE: A Convolutional Representation for Pitch Estimation", ICASSP 2018, arXiv:1802.06182; not re-checked]
  - A CNN on 1024-sample frames of 16 kHz audio, with 360 pitch bins at 20-cent spacing.
  - Evaluated on resynthesised datasets with exact F0 (RWC-synth, MDB-stem-synth).
  - Code and weights: MIT, https://github.com/marl/crepe. — https://arxiv.org/abs/1802.06182
- [PAPER: Morrison et al., "Cross-domain neural pitch and periodicity estimation" (PENN), arXiv:2301.12258; unverified, not opened this session] — https://arxiv.org/abs/2301.12258

### Inferences
- [HYPOTHESIS] **Waveform detail is lost.** Every system above resynthesises from features (F0 plus envelope or mel). Detail those features cannot carry (breath noise, room tail, micro-dynamics, inharmonic components) is regenerated rather than kept. Identity can therefore drift even when the pitch is correct, which conflicts with ZIPTA's "identity preservation" goal unless that drift is measured and bounded.
- [HYPOTHESIS] **They need one F0.** All F0-conditioned methods (CLPCNet, DDSP, NSF, SiFiGAN, neural formant synthesis) assume a single dominant F0. They are structurally unsuited to Case F (polyphonic mix) and to unvoiced or ambiguous frames. Any neural mode would need a confidence-gated fallback to the DSP path.
- [HYPOTHESIS] **The CLPCNet comparison does not transfer.** CLPCNet's advantage was shown on 16 kHz speech against TD-PSOLA and WORLD. That says nothing about a formant-preserving phase-vocoder or hybrid DSP design at 44.1/48 kHz. A listening test that compares 16 kHz neural output with full-band DSP output would confound bandwidth with method.
- [HYPOTHESIS] **Source-filter designs fit ZIPTA.** Source-filter neural designs (excitation from F0 plus a learned or differentiable resonant filter) map directly onto ZIPTA's pitch/formant separation. They are the most plausible candidate for a future "neural resynthesis" mode for monophonic voice.

### Gaps
- No numeric CLPCNet results (MOS, F0 error in cents) were extracted; the abstract has none, and the full paper would be needed.
- No peer-reviewed comparison of neural and DSP pitch shifting on full-band (44.1/48 kHz) singing or polyphonic music was found.
- Standalone neural spectral-envelope or formant estimators (e.g., DeepFormants) were not researched this session (unverified).
- Licences of the CLPCNet and Vocos code and weights, and of the NSF repository, were not confirmed this session.

---

## A2. Real-time feasibility in a plugin: latency, CPU/GPU, model size, quantisation, determinism, licences, risks

### Takeaway
Real-time neural audio plugins exist: DDSP-VST, and RAVE via nn~ or a beta VST. Streaming needs causal or cached convolutions, otherwise it clicks, and it adds frame latency. Each of the following is a release risk:
- model sample rates (most speech vocoders run at 16-24 kHz);
- CPU cost;
- bit-exact determinism across machines;
- licences of weights and training data.

For a first release, neural models belong in the offline validation harness, not in the audio path.

### Cited Findings
- [VENDOR DOC: acids-ircam/RAVE README; verified]
  - Runs live in Max/MSP or PureData via nn~. A VST is in beta, and a "raspberry" configuration runs in real time on a Raspberry Pi 4.
  - Real-time export needs `--streaming` (cached convolutions); without it, models loaded in Max produce clicks.
  - Convolutions are non-causal by default; a `causal` config lowers latency.
  - The model exposes `receptive_field` in samples. Default preprocessing resamples to 44.1 kHz.
  - No latency figures are given, and no licence text was visible in the README (unverified; check the LICENSE file before any reuse). — https://github.com/acids-ircam/RAVE
- [PAPER: Caillon & Esling, "Streamable neural audio synthesis with non-causal convolutions", DAFx 2022, arXiv:2204.07064; title and ID from memory, unverified] Makes non-causal convolutional models streamable with cached convolutions, at some cost in latency. — https://arxiv.org/abs/2204.07064
- [VENDOR DOC: magenta/ddsp-vst; verified] A real-time JUCE DDSP plugin under Apache-2.0, archived since 2024-10-09, with no latency or CPU documentation. Reusing its code carries a maintenance risk. — https://github.com/magenta/ddsp-vst
- [PAPER: Valin & Skoglund 2019; not re-checked] LPCNet needs under 3 GFLOPS at 16 kHz and targets embedded and mobile devices. — https://arxiv.org/abs/1810.11846
- [PAPER: Kong et al. 2020; not re-checked] The small HiFi-GAN runs 13.4x real time on CPU at 22.05 kHz. — https://arxiv.org/abs/2010.05646
- [PAPER: Yoneyama et al. 2023; verified, abstract] SiFiGAN synthesises faster than HiFi-GAN on a single CPU. — https://arxiv.org/abs/2210.15533
- [PAPER: Chowdhury, "RTNeural: Fast Neural Inferencing for Real-Time Systems", arXiv:2106.03037; not re-checked] A C++ inference library designed for real-time audio threads, with Eigen, xsimd and STL backends, under BSD-3-Clause. — https://arxiv.org/abs/2106.03037 ; https://github.com/jatinchowdhury18/RTNeural
- [VENDOR DOC: clpcnet; verified] Weight availability is unclear, the README names no licence, the TD-PSOLA baseline is GPL, and the variable-ratio mode depends on HTK. — https://github.com/maxrmorrison/clpcnet
- [ESTABLISHED] Floating-point addition is not associative. Outputs can therefore differ bit for bit across SIMD instruction sets, thread counts and library versions, and bit-exact neural inference is only guaranteed for a fixed build, CPU code path and thread configuration. This is a general numerical-computing fact; no single source was fetched.

### Inferences
- [HYPOTHESIS, derived] **Latency.** A 64-sample buffer at 48 kHz leaves 1.33 ms of compute per block, and a 32-sample buffer leaves 0.67 ms. Frame-based mel vocoders typically use a hop of 256 samples at 22.05-24 kHz (about 10.7-11.6 ms). They need at least one hop plus the lookahead of any non-causal layers. The latency reported to the host (JUCE `setLatencySamples`) would then be tens of milliseconds, against a few milliseconds for short-window DSP modes. That is acceptable for mixing, not for live monitoring.
- [HYPOTHESIS, derived] **CPU.** Autoregressive LPCNet-class cost scales with output rate. At 48 kHz it would be roughly 3x the 16 kHz figure, about 9 GFLOPS per channel, before stereo and multiple instances. That is heavy next to a DSP path.
- [HYPOTHESIS] **Quantisation.** Int8 quantisation or pruning cuts size and CPU but changes the output bits and possibly the quality. Every quantised model must pass the same metric set (§B1) plus an ABX test against the float model.
- [HYPOTHESIS] **Licence chain for AGPL-3.0 distribution.**
  - Apache-2.0, MIT and BSD code is compatible with AGPLv3.
  - Weights trained on CC BY 4.0 data (VCTK, LibriTTS) are plausibly distributable with attribution.
  - Weights or code under non-commercial terms (CC BY-NC) conflict with the AGPL's "no further restrictions" clause and must not ship.
  - Whether training-data licences bind model weights is legally unsettled, so record the provenance of every shipped weight.
- [HYPOTHESIS] **Hallucination and identity risk.** Input outside the training distribution can produce artifacts or timbre changes that have no DSP analogue: buzzy excitation, phonetic smearing, "speaker averaging". Examples are singing fed to speech models, polyphony, heavy reverb and distortion. For a product whose selling point is identity preservation this is a correctness risk, and it would need an artifact detector or confidence gate.

### Gaps
- Neither the DDSP-VST nor the RAVE documentation gives measured latency or CPU figures.
- No neural pitch shifter benchmarked as a real-time 44.1/48 kHz VST with published CPU and latency figures was found.
- The RAVE licence is unconfirmed; memory suggests a non-commercial Creative Commons licence, but this is unverified and the LICENSE file must be checked.

---

## B1. Objective measures for pitch- and formant-shift quality, and their perceptual limits

### Takeaway
No single objective metric has been validated for pitch- or formant-shift quality:
- Roberts & Paliwal found that published objective measures were poor indicators of subjective time-scale modification (TSM) quality.
- Their learned measure built on PEAQ features covers TSM only.

The defensible approach is a battery of targeted, interpretable measures computed mainly against synthetic ground truth: F0 error in cents, formant and envelope error, harmonic versus non-harmonic energy, transient and click metrics, and null tests. Global perceptual models (PEAQ, ViSQOL) should be used only where a valid, time-aligned reference exists.

### Cited Findings
- [PAPER: Roberts & Paliwal, "A Time-Scale Modification Dataset with Subjective Quality Labels", JASA 2020, arXiv:2006.00848; abstract via search summary] The training set has 88 source files x 6 TSM methods x 10 time-scales, plus a separate test set. Comparing published objective measures with subjective scores showed the measures to be poor indicators of subjective quality. — https://arxiv.org/abs/2006.00848
- [PAPER: Roberts & Paliwal, "An Objective Measure of Quality for Time-Scale Modification of Audio", JASA 149:1843-1854 (2021), DOI 10.1121/10.0003753; arXiv:2006.06153; abstract via search summary]
  - Hand-crafted features derived from PEAQ, mapped to quality by deep learning, trained on the dataset above.
  - Preprint figures: mean RMSE 0.487, mean Pearson r 0.865, stated as the 98th and 82nd percentiles of subjective sessions. A later citation gives 97th/82nd, so check the journal version before quoting.
  - Code: https://github.com/zygurt/TSM. — https://arxiv.org/abs/2006.06153 ; https://doi.org/10.1121/10.0003753
- [PAPER: Driedger & Müller, "A Review of Time-Scale Modification of Music Signals", Applied Sciences 6(2):57 (2016), DOI 10.3390/app6020057, CC BY 4.0; verified]
  - Artifact taxonomy by method:

    | Method | Artifacts |
    |---|---|
    | OLA | clicks and amplitude fluctuation without proper windowing; phase jumps and "warbling" on harmonic sounds |
    | WSOLA | transient doubling ("stuttering") when stretching; transient skipping when compressing; warbling on polyphonic material, because it locks only to the dominant periodicity |
    | Phase vocoder | phasiness (reverberant, "less bite") and transient smearing, both caused by lost vertical phase coherence |
    | HPSS hybrid | the harmonic part goes through a phase vocoder with identity phase locking and the percussive part through short-frame OLA, which reduces artifacts |

  - Pitch shifting is described as resampling plus TSM. Formants move with the harmonics ("chipmunk effect"); envelope compensation fixes this, but envelope estimation is error-prone.
  - The review gives no objective or subjective evaluation protocol.
  - The MATLAB TSM Toolbox includes test and demo material. — https://doi.org/10.3390/app6020057
- [PAPER: Laroche & Dolson, "Improved phase vocoder time-scale modification of audio", IEEE TSAP 7(3):323-332 (1999), DOI 10.1109/89.759041; not re-checked] Attributes phasiness to lost vertical phase coherence and proposes peak-locking remedies. — https://doi.org/10.1109/89.759041
- [ESTABLISHED] PEAQ (ITU-R BS.1387) is a full-reference model aimed at the small impairments of perceptual codecs. It needs a time-aligned reference with the same content, which a pitch-shifted output by definition lacks. — https://www.itu.int/rec/R-REC-BS.1387
- [PAPER: Chinen, Lim, Skoglund, Gureev, O'Gorman, Hines, "ViSQOL v3: An Open Source Production Ready Objective Speech and Audio Metric", QoMEX 2020, arXiv:2004.09584; not re-checked] A full-reference metric with speech and audio modes; open-source C++ under Apache-2.0. — https://arxiv.org/abs/2004.09584 ; https://github.com/google/visqol
- [PAPER: Kubichek, "Mel-cepstral distance measure for objective speech quality assessment", IEEE PACRIM 1993; DOI 10.1109/PACRIM.1993.407206 (DOI unverified)] The origin of mel-cepstral distortion (MCD), now standard in TTS and voice-conversion evaluation. — https://doi.org/10.1109/PACRIM.1993.407206
- [PAPER: Raffel et al., "mir_eval: A transparent implementation of common MIR metrics", ISMIR 2014; not re-checked] Reference implementations of melody and F0 metrics: raw pitch accuracy within 50 cents, voicing recall, voicing false alarm and overall accuracy. MIT licence. — https://github.com/craffel/mir_eval
- [PAPER: Taal, Hendriks, Heusdens, Jensen, STOI, IEEE TASLP 19(7):2125-2136 (2011), DOI 10.1109/TASL.2011.2114881; not re-checked] An intelligibility index that needs a clean, time-aligned reference with the same content. — https://doi.org/10.1109/TASL.2011.2114881
- [PAPER: Desplanques, Thienpondt, Demuynck, "ECAPA-TDNN", Interspeech 2020, arXiv:2005.07143; not re-checked] A speaker-embedding network. Cosine similarity of embeddings is a common speaker-similarity proxy in voice-conversion studies [LORE]. — https://arxiv.org/abs/2005.07143
- [PAPER: Kilgour, Zuluaga, Roblek, Sharifi, "Fréchet Audio Distance", arXiv:1812.08466; not re-checked] A reference-free, distribution-level metric built from embedding statistics. It is meaningful over sets of clips, not per item. — https://arxiv.org/abs/1812.08466

### Inferences
- [HYPOTHESIS] **Core limitation of full-reference metrics.** PEAQ, ViSQOL, STOI, LSD and MCD all assume the reference is the intended output, and for a pitch shift the unprocessed input is not. They become valid only in three cases:
  - (a) against synthetic ground truth re-rendered at the target F0 and formant setting;
  - (b) in null tests: 0-semitone processing, or a +s / -s round trip;
  - (c) in deliberate feature-domain comparisons: envelope against envelope, or the F0 track against the scaled input F0 track.
- [HYPOTHESIS] **Envelope metrics have an estimation floor that rises with F0.** At high F0 the harmonics sample the envelope sparsely, which biases LPC and cepstral estimates. Calibrate the floor by measuring the unprocessed synthetic input against its known envelope, and report errors relative to that floor.
- [HYPOTHESIS] **Phase artifacts need dedicated measures.** Phasiness, transient smearing and doubling barely register in magnitude-envelope metrics (LSD, MCD). Detecting them needs time-domain or coherence-sensitive measures: crest factor per period, pre-echo energy, onset spread and the modulation depth of partials.
- [HYPOTHESIS] **Metrics must be validated before they gate releases.** Roberts & Paliwal's result implies that every objective metric we adopt should first be correlated with our own listening data (MUSHRA scores). Until then, a metric improvement is not a quality claim.

### Gaps
- No published objective measure has been validated against listening tests for pitch or formant shifting specifically; the closest is the TSM work above.
- No standard objective phasiness index was found. The measures proposed in the Implications section are our own and need calibration.
- No source read this session quantifies how PEAQ behaves on large, intended modifications.

---

## B2. Listening-test methods (MUSHRA, BS.1116, ABX), level matching, anchors, listeners, statistics

### Takeaway
ITU-R BS.1534-3 (MUSHRA) is the right primary method for the medium-to-large impairments typical of pitch and formant shifts. It requires:
- a hidden reference, plus 3.5 kHz and 7 kHz low-pass anchors;
- at most 12 signals per trial, with items of about 10 s;
- mandatory training and defined post-screening;
- statistical analysis by repeated-measures ANOVA (rmANOVA) or non-parametric methods, with effect sizes reported.

BS.1116 (double-blind triple stimulus with hidden reference) suits small impairments. ABX with a binomial test suits transparency claims.

### Cited Findings
Everything tagged [STANDARD] in this list was verified from the official ITU-R BS.1534-3 text (PDF; the text notes editorial amendments made in March 2023). — https://www.itu.int/rec/R-REC-BS.1534-3-201510-I/en

- [STANDARD] **Purpose and naming.**
  - MUSHRA stands for "MUlti Stimulus test with Hidden Reference and Anchor". It targets intermediate quality and is "more appropriate for evaluating medium and large impairments".
  - BS.1116 uses a "double-blind triple-stimulus with hidden reference" method.
  - The recommendation notes that the name MUSHRA "is often misused for tests not using reference and anchors".
- [STANDARD] **Anchors.**
  - At least two hidden anchors are mandatory: a low anchor low-passed at 3.5 kHz and a mid anchor low-passed at 7 kHz.
  - The 3.5 kHz filter must have pass-band ripple of at most 0.1 dB, at least 25 dB attenuation at 4 kHz and at least 50 dB at 4.5 kHz.
  - Additional non-standard anchors are allowed if described in detail (Attachment 5 covers optimum anchor behaviour). The recommendation's considerations say it is "desirable that anchors resemble the systems' artefacts being tested".
- [STANDARD] **Trial design and material.**
  - No more than 12 signals per trial, e.g. 9 systems + hidden reference + 2 anchors; larger sets need a blocked design.
  - Items of about 10 s, preferably no longer than 12 s.
  - Training is mandatory.
  - Critical items are chosen from a larger pool by a small group of expert listeners; the selection must cover all systems and be documented. Without truly critical material, experiments "will fail to reveal differences".
- [STANDARD] **Level.** Skilled assessors adjust the loudness of each excerpt subjectively before the test, so that playback runs at one fixed gain.
- [STANDARD] **Post-screening and listener count.**
  - Exclude an assessor who rates the hidden reference below 90 for more than 15% of items.
  - Exclude an assessor who rates the mid anchor above 90 for more than 15% of items. If more than 25% of assessors rate the mid anchor above 90 on an item, nobody is excluded on that item.
  - Listener count: under tight control, "data from no more than 20 assessors are often sufficient"; sequential analysis may stop earlier.
- [STANDARD] **Statistics.**
  - Start by visualising the data (histograms, boxplots, Q-Q plots); medians and IQRs are robust summaries.
  - Non-parametric randomisation or bootstrap comparisons are allowed (Attachment 3, normative).
  - The parametric route is ANOVA, or rmANOVA over condition x item including 2- and 3-way interactions. Check homogeneity of variance (Brown-Forsythe or Levene; heterogeneity at most about a factor of 4) and normality of residuals (K-S or Lilliefors test, Q-Q plot).
  - Use post-hoc tests such as Fisher's LSD or Tukey's HSD. Report effect sizes, means with 95% confidence intervals, and boxplots. The 0.05 significance level is the traditional choice.
  - Attachment 4 warns that in repeated-measures designs, non-normal difference variables bias the Type I error rate, and increasing the sample size does not cure this.
- [PAPER: Clark, "High-Resolution Subjective Testing Using a Double-Blind Comparator", JAES 30(5):330-338 (1982); URL unverified] The origin of the ABX comparator.
- [ESTABLISHED, binomial maths] One-sided ABX significance at alpha = 0.05:
  - at least 12/16 correct (p = 2517/65536, about 0.038);
  - or at least 15/20 correct (p about 0.021);
  - 14/20 gives p about 0.058, which is not significant.
- [STANDARD, not re-checked] ITU-R BS.1116-3 covers small impairments: double-blind triple stimulus with hidden reference, a continuous 1.0-5.0 impairment scale and expert listeners. — https://www.itu.int/rec/R-REC-BS.1116
- [STANDARD, not re-checked] ITU-R BS.1770 defines loudness in LKFS/LUFS and can be used to pre-align levels before subjective fine adjustment. — https://www.itu.int/rec/R-REC-BS.1770
- [PAPER: Schoeffler et al., "webMUSHRA - A Comprehensive Framework for Web-based Listening Tests", Journal of Open Research Software 2018; DOI 10.5334/jors.187 and MIT licence unverified] An open web framework for MUSHRA, AB/ABX and related test designs. — https://github.com/audiolabs/webMUSHRA

### Inferences
- [HYPOTHESIS] **There is no natural reference.** A pitch-shifted voice has no "true" reference recording. Two options:
  - (a) keep the original as an open reference and define the attribute as "freedom from artefacts / naturalness, disregarding the intended pitch change";
  - (b) for synthetic material, render a ground-truth reference at the target pitch.

  Option (a) changes the task. Report it as a "MUSHRA-style test with modified attribute", since BS.1534-3 warns against misusing the name.
- [HYPOTHESIS] **Add task-specific anchors.** The standard low-pass anchors do not resemble pitch-shift artefacts. Following the recommendation's own consideration, add documented, reproducible anchors:
  - a resampling shift with no formant correction ("chipmunk" anchor) for formant-preservation tests;
  - a phase vocoder without phase locking (phasiness anchor);
  - plain OLA (warble/doubling anchor).

### Gaps
- No pitch-shift-specific listening-test standard was found, and no public subjective dataset for pitch or formant shifting.
- BS.1116-3's details (scale anchors, listener numbers) were not reread this session.

---

## B3. Ground-truth synthetic material

### Takeaway
Source-filter synthesis provides exact ground truth for F0, formants, onsets and stereo cues. It also lets us render the ideal output (the same vowel at the target F0, or with scaled formants), which makes full-reference metrics valid. The assets are entirely ours to publish.

### Cited Findings
- [PAPER: Klatt, "Software for a cascade/parallel formant synthesizer", JASA 67(3):971-995 (1980), DOI 10.1121/1.383940; not re-checked] A cascade/parallel formant synthesiser with second-order resonators defined by formant frequency and bandwidth. It is the standard recipe for synthetic vowels with known formants. — https://doi.org/10.1121/1.383940
- [PAPER: Peterson & Barney, "Control methods used in a study of the vowels", JASA 24(2):175-184 (1952), DOI 10.1121/1.1906875; not re-checked] Classic F0 and F1-F3 measurements of American English vowels from men, women and children. — https://doi.org/10.1121/1.1906875
- [PAPER: Hillenbrand, Getty, Clark, Wheeler, "Acoustic characteristics of American English vowels", JASA 97(5):3099-3111 (1995), DOI 10.1121/1.411872; not re-checked]
  - Replicates and extends Peterson & Barney: men, women and children; F0, F1-F4, durations and formant trajectories.
  - The data tables were historically downloadable from the author's site (URL not re-checked: https://homepages.wmich.edu/~hillenbr/voweldata.html). — https://doi.org/10.1121/1.411872
- [PAPER: Fant, Liljencrants, Lin, "A four-parameter model of glottal flow", STL-QPSR 26(4):1-13 (1985); URL unverified] The LF glottal-flow-derivative model: a realistic excitation with controllable open quotient and return phase.
- [PAPER: Morise, Yokomori, Ozawa, "WORLD: a vocoder-based high-quality speech synthesis system for real-time applications", IEICE Trans. Inf. Syst. E99-D(7):1877-1884 (2016), DOI 10.1587/transinf.2015EDP7457; not re-checked] A DSP analysis/synthesis vocoder (F0, CheapTrick envelope, D4C aperiodicity), usable as a baseline and as an analysis tool. — https://doi.org/10.1587/transinf.2015EDP7457
- [PAPER: Driedger & Müller 2016; verified] The artifact classes listed in §B1 determine which synthetic stimuli are needed:
  - isolated transients (doubling, skipping, smearing);
  - polyphonic harmonic mixtures (warbling);
  - stationary harmonic tones (phasiness). — https://doi.org/10.3390/app6020057
- [PAPER: Kim et al. 2018 (CREPE); not re-checked] CREPE's resynthesised datasets with exact F0 (MDB-stem-synth, RWC-synth) are precedent in pitch research for analysis-resynthesis ground truth. — https://arxiv.org/abs/1802.06182

### Inferences
- [HYPOTHESIS] Formant and F0 values are facts, so published formant tables can serve as synthesis targets. Audio rendered by our own deterministic code (fixed seeds) is our copyright and can be published as CC0 or under the AGPL together with the results.
- [HYPOTHESIS] The original vowel recordings are not needed. Published averages give realistic targets, and the synthesis provides exact truth.

### Gaps
- The licence of the Hillenbrand data files was not checked; only factual values would be used.
- Per-formant bandwidth defaults (for example, Klatt's) were not re-read this session.

---

## B4. Openly licensed recordings usable for testing and for publishing derived results

### Takeaway
These datasets permit derived audio in a public repository, with attribution or notices:
- VCTK 0.92 (CC BY 4.0) and VocalSet 1.2 (CC BY 4.0);
- PTDB-TUG (ODbL with DbCL contents);
- Common Voice (CC0);
- probably LibriSpeech, LibriTTS and NSynth (believed CC BY 4.0, not re-checked).

MUSDB18 (academic use only, per-track licences) and MedleyDB (CC BY-NC-SA 4.0) are for internal measurement only. The licences of Keele, MIR-1K and CMU ARCTIC could not be confirmed this session.

### Cited Findings

| Dataset | Relevant content | Licence (status) | Derived audio in a public AGPL repo? |
|---|---|---|---|
| CSTR VCTK 0.92 (DOI 10.7488/ds/2645) | 110 English speakers with various accents; recorded at 96 kHz/24-bit, distributed at 48 kHz/16-bit; DPA 4035 and Sennheiser MKH 800 microphones; one transcript (p315) lost | **CC BY 4.0**, verified from `license_text.txt`. Newspaper prompt texts used "with permission from Herald & Times Group" | **Yes**, with credit, licence link and a note of modifications (CC BY 4.0 §3(a)) |
| VocalSet 1.2 (Zenodo 1442513; Wilkins, Seetharaman, Wahl, Pardo, ISMIR 2018) | 10.1 h of monophonic singing; 20 professional singers (9 male, 11 female); standard and extended techniques; scales, arpeggios, long tones, excerpts; 5 vowels | **CC BY 4.0**, verified | **Yes**, with attribution. Covers Case E (techniques); the exact technique list and sample rate were not re-checked |
| PTDB-TUG (Pirker, Wohlmayr, Petrik, Pernkopf, Interspeech 2011) | 2342 TIMIT-derived sentences; 10 male and 10 female speakers; laryngograph-based F0 ground truth | **ODbL 1.0**, with contents under **DbCL 1.0**, per the lab page (via search summary; a third-party mirror says "public domain", which conflicts) | **Probably yes**, with an ODbL notice and citation [HYPOTHESIS: legal reading]. Its main value is F0-tracker validation |
| Mozilla Common Voice | Crowd-sourced read speech in many languages, released periodically | **CC0** (Mozilla release and Wikipedia; sentences must also be CC0) | **Yes** legally. Current Mozilla Data Collective download terms are unknown; historic terms asking users not to re-identify speakers are unverified. Clips are believed to be MP3 (unverified), so the lossy source is unsuitable for artifact-level tests |
| LibriSpeech (OpenSLR 12) / LibriTTS (OpenSLR 60) / LibriTTS-R (OpenSLR 141) | Read audiobook speech, 16 kHz (LibriSpeech) or 24 kHz (LibriTTS) | Believed **CC BY 4.0** (not re-checked) | Likely yes, with attribution. Band-limited and lossy in origin (LibriVox), so use for intelligibility and robustness, not high-frequency artifacts |
| NSynth | Single instrument notes, 4 s at 16 kHz | Believed **CC BY 4.0** (not re-checked) | Likely yes, with attribution. Useful for pitch-range sweeps on instruments; 16 kHz limits high-frequency analysis |
| Freesound | Mixed licences per sound | CC0 / CC BY / CC BY-NC per item (not re-checked) | CC0 items yes; CC BY yes with credit; **avoid CC BY-NC** in the repo |
| MUSDB18 / MUSDB18-HQ (Zenodo 1117372 / 3338373) | 150 stereo tracks at 44.1 kHz with stems; MUSDB18 is AAC 256 kbps (16 kHz bandwidth), HQ is WAV | Tracks "can only be used for academic purposes"; access requests checked manually; per-track sources: DSD100/Mixing Secrets, 46 MedleyDB tracks under CC BY-NC-SA 4.0, 2 Native Instruments tracks with no licence stated, 2 Easton Ellises tracks under CC BY-NC-SA 3.0. Verified | **No.** Internal tests only; publish aggregate numbers at most, and only if the use counts as academic [HYPOTHESIS] |
| MedleyDB | Multitrack music with stems | **CC BY-NC-SA 4.0** (verified through the MUSDB page's statement on its MedleyDB tracks) | **No** for the AGPL repo (non-commercial and share-alike); internal only |
| CMU ARCTIC (Kominek & Black, SSW5 2004) | About 1100 phonetically balanced US English prompts per speaker | **Unverified**: festvox.org did not resolve during this session. Memory suggests a permissive Festvox-style licence | Check the COPYING file in the archive before publishing anything |
| Keele pitch database (Plante, Meyer, Ainsworth, Eurospeech 1995) | Speech with laryngograph F0 reference | **Unverified** | Internal only until the licence is found |
| MIR-1K (Hsu & Jang, IEEE TASLP 2010) | Karaoke clips with pitch labels | **Unverified** | Internal only until the licence is found |
| Roberts & Paliwal TSM dataset (zygurt/TSM) | TSM outputs with subjective scores | **Unverified** | Internal only; useful for checking whether our metrics correlate with TSM ratings |

Sources:
- VCTK: https://datashare.ed.ac.uk/handle/10283/3443 and https://datashare.ed.ac.uk/bitstream/handle/10283/3443/license_text.txt
- VocalSet: https://zenodo.org/records/1442513
- PTDB-TUG: https://www.spsc.tugraz.at/databases-and-tools/ptdb-tug-pitch-tracking-database-from-graz-university-of-technology.html ; paper https://www.isca-archive.org/interspeech_2011/pirker11_interspeech.html
- Licence texts: ODbL https://opendatacommons.org/licenses/odbl/1-0/ ; DbCL https://opendatacommons.org/licenses/dbcl/1-0/ ; CC0 https://creativecommons.org/publicdomain/zero/1.0/
- Common Voice: https://en.wikipedia.org/wiki/Common_Voice ; https://blog.mozilla.org/en/mozilla/news/sharing-our-common-voices-mozilla-releases-the-largest-to-date-public-domain-transcribed-voice-dataset/ ; FAQ https://commonvoice.mozilla.org/en/faq
- LibriSpeech, LibriTTS, LibriTTS-R: https://www.openslr.org/12 ; https://www.openslr.org/60 ; https://www.openslr.org/141 (not re-checked)
- NSynth: https://magenta.tensorflow.org/datasets/nsynth (not re-checked)
- MUSDB18: https://sigsep.github.io/datasets/musdb.html
- MedleyDB: https://medleydb.weebly.com (not re-checked)
- CMU ARCTIC: http://www.festvox.org/cmu_arctic/ (unreachable this session)
- MIR-1K paper: DOI 10.1109/TASL.2009.2026503 (unverified)

### Inferences
- [HYPOTHESIS] Keep test audio in a separate folder (for example `test-data/` with its own LICENSES/ATTRIBUTION file), apart from the AGPL code. Each excerpt records its source, licence, author credit and the modifications made, which meets CC BY 4.0 §3(a) and ODbL notice duties.
- [HYPOTHESIS] CC0 settles copyright, but voices are personal data. Publish short excerpts only, strip speaker IDs and metadata, and never attempt re-identification.
- [HYPOTHESIS] Lossy or band-limited sources (Common Voice MP3, LibriSpeech/LibriTTS, NSynth at 16 kHz, MUSDB18 AAC) hide or imitate high-frequency artifacts. Use them for robustness and intelligibility only. Base artifact verdicts on VCTK (48 kHz), VocalSet, our own recordings and synthetic material.
- [HYPOTHESIS] The cleanest real-world material is our own recordings of consenting singers and speakers, released under CC0 or CC BY with signed releases. This covers vocal fry, falsetto, breaths and consonants exactly as the spec's Case E requires.

### Gaps
- Licences of CMU ARCTIC, Keele, MIR-1K and the Roberts & Paliwal TSM dataset.
- Current Common Voice / Mozilla Data Collective terms.
- Re-check of the LibriTTS, LibriSpeech, NSynth and Freesound licence pages.
- VocalSet sample rate and exact technique list.

---

## Implications for ZYGOTE PITCH

### 1. Neural processing in the first release: recommendation
**Recommendation: no neural network in the real-time audio path for v1.** Ship deterministic DSP (ZIPTA) only. Reasons:
- **Bandwidth.** CLPCNet runs at 16 kHz and HiFi-GAN-class vocoders at 22-24 kHz (§A1). A 44.1-96 kHz product would need new full-band models.
- **Domain.** Speech-trained vocoders degrade out of distribution (BigVGAN's motivation; SiFiGAN: HiFi-GAN pitch control is "severely limited"). All F0-conditioned methods fail by design on polyphony (Case F).
- **Identity.** Resynthesis replaces the waveform and can change timbre, breath or noise. This contradicts "identity preservation" unless measured.
- **Real time.** Streaming needs causal or cached convolutions (RAVE) and adds frame latency of tens of ms (§A2 inference). CPU cost at 48 kHz is significant.
- **Reproducibility and licences.** Bit-exact output across CPUs is not guaranteed. CLPCNet's weights and licence are unclear and the RAVE licence is unverified. DDSP-VST, the only Apache-2.0 JUCE example, is archived.

**Where neural models do help now (offline only, not shipped):**
- (a) A second, independent F0 tracker in the validation harness: CREPE (MIT; or PENN, unverified) to cross-check our DSP tracker on real recordings.
- (b) A speaker-identity similarity proxy (ECAPA-TDNN cosine) for ranking identity preservation.
- (c) Optional global scores (ViSQOL v3, Apache-2.0) in null and synthetic-reference tests.

These live in `tools/validation/`, so their licences affect only the test scripts.

**Research track for v2 and later: "Neural Resynthesis (mono voice)" mode.**
- Prototype a source-filter vocoder (NSF, SiFiGAN or HiFi-Glot style) trained at 48 kHz on CC BY data (VCTK, VocalSet).
- Run inference with RTNeural (BSD-3) or another allocation-free runtime.
- Gate per frame on F0 confidence, with a crossfade fallback to the DSP path.
- Ship it only if all of the following hold:
  - (i) a statistically significant MUSHRA improvement over the DSP mode on the target material class (rmANOVA plus post-hoc test, alpha 0.05, effect size reported);
  - (ii) no regression on the safety metrics M1, M7, M8 and M9 below;
  - (iii) documented CPU use per instance and reported latency;
  - (iv) bit-identical output across repeated runs on the same platform;
  - (v) every weight's provenance and training-data licence documented and AGPL-compatible.

### 2. Objective metric set: formulas, what each tells and what it cannot
Notation:
- s = pitch shift in semitones, so the target ratio is r = 2^(s/12).
- alpha = formant ratio (1 = preserve).
- f0_in(t) is the input F0; F_i are the input formants; E_in(f) is the input spectral envelope.
- Targets: f0* = r * f0_in, F_i* = alpha * F_i, E*(f) = E_in(f/alpha).

All metrics are [HYPOTHESIS] adaptations of standard measures unless a source is given; thresholds must be calibrated (§B1).

- **M1. F0 accuracy (cents).**
  - Formula: e(t) = 1200 * log2(f0_out(t) / f0*(t)) over frames voiced in both input and output.
  - Report: median |e|, 95th percentile |e|, gross pitch error (share of frames with |e| > 50 cents, as in mir_eval raw pitch accuracy), voicing-decision error and octave-error rate.
  - Tells: whether the pitch went where intended, including vibrato depth (a vibrato of d cents should stay d cents).
  - Cannot tell: timbre or artifacts. It depends on the tracker; use the analytic F0 for synthetic signals and two independent trackers (DSP plus CREPE) on recordings. It is undefined for polyphony, where M5 on synthetic chords replaces it.
- **M2. Formant frequency error (semitones).**
  - Formula: dF_i = 12 * log2(F_hat_i / F_i*) for i = 1..3, with F_hat estimated by LPC root-finding (order about fs/1000 + 2, on a fs = 10-16 kHz resampled copy) or by fitting the known resonator model.
  - Tells: whether formants were preserved (alpha = 1) or moved by exactly alpha.
  - Cannot tell: quality. LPC is biased at high F0 because harmonics sample the envelope sparsely, so subtract the floor measured on the unprocessed input.
- **M3. Envelope distance.**
  - Formula: D_env = sqrt( (1/K) * sum_k ( 20*log10 E_out(f_k) - 20*log10 E*(f_k) )^2 ) in dB over 80 Hz-8 kHz (optionally Bark-weighted), with E estimated by true-envelope or cepstral smoothing.
  - Alternative: MCD = (10/ln 10) * sqrt( 2 * sum_{d=1..D} (c_d - c_hat_d)^2 ) dB on mel-cepstra excluding c0 (Kubichek 1993).
  - Tells: global timbre/envelope fidelity, which is the core of Case A (formants preserved) and Case C (formants changed with stable pitch).
  - Cannot tell: phase artifacts, transients or noise. It needs time alignment (use DTW for time-varying material) and depends on the estimator, with the same floor issue as M2.
- **M4. Log-spectral distance against a synthetic ground truth.**
  - Formula: LSD = (1/T) * sum_t sqrt( (1/K) * sum_k ( 10*log10(|Y_t(k)|^2 + eps) - 10*log10(|R_t(k)|^2 + eps) )^2 ), where R is our re-render at the target F0 and formants.
  - Tells: overall spectral fidelity when a true reference exists.
  - Cannot tell: phase. It overreacts to tiny F0 offsets (misaligned harmonics), so use it only with M5. It is invalid against the unprocessed input.
- **M5. Harmonic amplitude error and non-harmonic energy ratio.**
  - Harmonic error: dA_h = 20*log10(A_hat_h / A*_h), with partial h measured at h*f0* and the target A*_h = E*(h*f0*).
  - Non-harmonic ratio: R_nh = 10*log10( E_total - E_harm ) - 10*log10( E_harm ), where E_harm is the energy within +/- delta of the target partials. Calibrate the window-leakage floor on the reference render.
  - Tells: spectral-envelope sampling accuracy, aliasing, ghost or duplicated partials, warble sidebands, and noise added by the shifter.
  - Cannot tell: whether the added energy is audible (no masking model); it needs harmonic stimuli.
- **M6. Phasiness and coherence on stationary harmonic signals.**
  - Partial modulation depth: m_h = (max A_h(t) - min A_h(t)) / (max + min) over a steady segment.
  - Instantaneous-frequency jitter per partial, in cents.
  - Per-period crest factor: CF = 20*log10( max|y| / rms(y) ) on a synthetic glottal-pulse train, compared with the reference render. Loss of vertical phase coherence spreads pulse energy and lowers CF.
  - Tells: phase-vocoder phasiness and beating, the artifact class Driedger & Müller and Laroche & Dolson attribute to lost vertical coherence.
  - Cannot tell: perceptual weight. This is our own proposed index (no standard found) and must be correlated with listening results.
- **M7. Transient fidelity on synthetic onsets with known time t0.**
  - Use a 1 ms RMS envelope e(t).
  - Pre-echo ratio: PER = 10*log10( sum over [t0-20 ms, t0-1 ms] of e / sum over [t0, t0+20 ms] of e ).
  - Onset spread: sigma_t = sqrt( sum (t - t_bar)^2 e(t) / sum e(t) ) within +/-30 ms.
  - Doubling count: number of envelope peaks within 50 ms that come within 12 dB of the main peak.
  - Skipping: missing onsets.
  - Tells: transient smearing, doubling and skipping, plus consonant crispness by proxy (Case A).
  - Cannot tell: the effect on natural, overlapping transients. Use it with isolated events, plus listening checks.
- **M8. Discontinuities and clicks under automation (Case G).**
  - Spectral flux: SF(t) = sum_k max(0, |Y_t(k)| - |Y_{t-1}(k)|)^2 on frames of a few milliseconds.
  - Flag frames where SF_out exceeds median + 6*MAD and the input has no matching flux event. Also flag second-difference energy above 8 kHz.
  - Count frame-RMS jumps above 1 dB that are not present in the input.
  - Tells: clicks, zipper noise and gain steps during parameter sweeps.
  - Cannot tell: subtle phase-reset artifacts below the threshold. Thresholds need calibration on artifact-free renders.
- **M9. Identity proxy (voice).**
  - Formula: cosine similarity of ECAPA-TDNN embeddings between input and output, at fixed s.
  - Tells: the relative ranking of algorithms or modes for "sounds like the same person".
  - Cannot tell: absolute identity. Embeddings partly encode pitch, so values are comparable only at equal s. It is also a neural, offline-only tool.
- **M10. Null and round-trip tests.**
  - (a) Neutral setting (s = 0, alpha = 1): after latency compensation, the residual level 20*log10(rms(y - x) / rms(x)) should be at the numerical floor, or exactly zero if the design bypasses processing.
  - (b) Round trip (+s, then -s): LSD and M5 against the input.
  - (c) Reported latency equals the measured cross-correlation lag.
  - (d) Determinism: two renders are bit-identical.
  - Tells: transparency, accumulated degradation and latency-reporting bugs.
  - Cannot tell: absolute quality of one-way shifts.
- **M11. Global perceptual models.**
  - Use ViSQOL v3 (audio mode) or PEAQ only in null, round-trip and synthetic-reference tests.
  - Tells: a coarse, familiar score.
  - Cannot tell: much about large, intended changes. PEAQ was calibrated on small codec impairments, and Roberts & Paliwal found published objective measures to be poor indicators of TSM quality. Never use it as the sole gate.
- **M12. Stereo integrity.**
  - For L = R inputs: 20*log10( rms(L - R) / rms(L + R) ) must stay at the floor (mono compatibility).
  - For inputs with an inter-channel time difference (ITD) or level difference (ILD): the output cross-correlation lag and level difference must match the input.
  - Tells: image stability and phase coherence between channels.
  - Cannot tell: spaciousness in perceptual terms.

**Online artifact metering.** M5, M6 and M8 can be computed online at low cost and could feed the "Artifact Intelligence" meters and automatic mitigation (Case D), as DSP heuristics first [HYPOTHESIS].

### 3. Synthetic test-signal plan
All signals come from deterministic code with fixed seeds, at 44.1, 48, 88.2 and 96 kHz, are stored as 32-bit float, and are re-rendered at the target settings to serve as ground truth.

- **S1. Harmonic tones.**
  - F0 values: 55, 82.41, 110, 220, 440, 880 and 1760 Hz.
  - Spectra: flat and -12 dB/oct; phases zero, alternating and random; all partials band-limited below Nyquist.
  - Shifts: s in {-24, -12, -7, -3, -1, +1, +3, +7, +12, +24}.
  - Metrics: M1, M4, M5, M6.
- **S2. Source-filter vowels** (Case A, B, C).
  - Excitation: an LF or Rosenberg-style glottal pulse train, or a band-limited impulse train.
  - Filter: a Klatt-style cascade of resonators for F1-F5 with explicit bandwidths.
  - Formant targets: published averages for men, women and children (Peterson & Barney 1952; Hillenbrand et al. 1995), with F0 in each group's typical range.
  - Renders: pitch shift with alpha = 1, then formant shift alone (s = 0, alpha in {0.8, 0.9, 1.1, 1.25}), then both combined.
  - Metrics: M1, M2, M3, M5.
- **S3. Glides** (Case E: glissando, note transitions). Exponential F0 sweeps of 1-2 octaves at 0.5-4 oct/s through fixed vowel filters, plus legato steps between notes. Metrics: M1 (tracking lag), M8.
- **S4. Vibrato.** f0(t) = f0 * 2^((d/1200) * sin(2*pi*f_v*t)), with f_v of 4.5-7 Hz and d of 25-150 cents, optionally with delayed onset. Check that vibrato rate and depth survive (M1) and that no AM appears (M6).
- **S5. Voice-quality variants** (Case E).
  - Breathy: aspiration noise added to the source at known HNR.
  - Vocal fry: irregular pulses at 30-80 Hz with jitter.
  - Falsetto: high F0 with a steep source tilt.
  - Jitter and shimmer at known percentages.
  - Unvoiced fricative-like noise bursts with known spectra, standing in for consonants.
  - Metrics: M3, M5, M7, and the voicing errors in M1.
- **S6. Transients.**
  - Signals: Dirac impulses, click trains (2-50 Hz), a synthetic kick (sine sweep plus decay), a snare (filtered noise burst) and a plucked string (Karplus-Strong), each with known onsets.
  - Metric: M7.
- **S7. Polyphony and noise** (Case F).
  - Signals: two- to four-note chords of S1 tones; inharmonic bell partials; pink and white noise (stationarity and coloration check); a chord with a harmonic and a percussive layer.
  - Metrics: M5 and M7.
- **S8. Stereo.** Identical L/R; independent L/R; ITD of 0.3-0.7 ms; ILD of 3-6 dB; signals panned with known gains. Metric: M12.
- **S9. Automation** (Case G).
  - Sweeps: s ramps from -12 to +12 over 2 s; step changes; 0.5-5 Hz sinusoidal modulation of s and of alpha; bypass toggles.
  - Metrics: M8 and M1 (target tracking).
- **S10. Robustness.** Silence, DC, denormal-range signals, full-scale square waves (true-peak overs), sample-rate changes and buffer-size changes (1-4096 samples). Metric: M10.

**Initial targets [HYPOTHESIS, to be calibrated against listening results].** On S1 and S2 with |s| up to 12:
- median |F0 error| of a few cents;
- |dF_i| within the measurement floor plus a small margin;
- M8 zero flagged frames.

**Publishing.** Publish the generator scripts and rendered files (CC0) with every release so anyone can reproduce the numbers.

### 4. Datasets we may legally use and publish results from
- **Tier 1: use, and publish short derived excerpts with attribution or notice.**
  - VCTK 0.92 (CC BY 4.0, verified; best 48 kHz speech source).
  - VocalSet 1.2 (CC BY 4.0, verified; singing techniques).
  - PTDB-TUG (ODbL/DbCL; F0 ground truth for tracker validation; include an ODbL notice).
  - Common Voice (CC0; robustness only, lossy).
  - LibriSpeech, LibriTTS and LibriTTS-R, and NSynth (believed CC BY 4.0; re-check before the first publication).
  - Freesound items marked CC0 (or CC BY, with credit).
  - Our own recordings with signed CC0 or CC BY releases.
  - Our synthetic signals.
- **Tier 2: internal measurement only; publish aggregate numbers at most, never audio.**
  - MUSDB18 and MUSDB18-HQ (academic purposes only, per-track licences, manual access approval). Even aggregate publication should be checked against "academic purposes".
  - MedleyDB (CC BY-NC-SA 4.0).
  - The Roberts & Paliwal TSM dataset, until its licence is confirmed.
- **Tier 3: unknown licence; do not use for anything published until checked.** Keele, MIR-1K, CMU ARCTIC.
- **Repository practice.** Keep test audio in a separately licensed folder with an ATTRIBUTION file: source, licence and link, author, and the modification ("pitch-shifted +7 st by ZYGOTE PITCH vX.Y"). Keep the code AGPL-3.0.

### 5. Listening-test protocol (reproducible)
- **Design.**
  - Methods:
    - MUSHRA per ITU-R BS.1534-3 for shifts of ±3 semitones or more and for formant moves;
    - ABX for transparency claims, such as the neutral setting, small corrections, a quantised versus float model, or the DSP versus neural mode on a single item;
    - BS.1116-3 for small-impairment comparisons.
  - Rate two separate attributes in separate sessions:
    - (A) artefact freedom / naturalness;
    - (B) identity similarity to the original speaker or instrument, ignoring the intended pitch change.
- **Reference handling.**
  - Synthetic and sampled-instrument items: hidden reference = the ground-truth render at the target pitch, so the test is true MUSHRA.
  - Recorded voice: the open reference is the unprocessed original, under the modified attribute definition. Report it as "MUSHRA-style (modified attribute)", following BS.1534-3's warning about misusing the name.
- **Conditions per trial (at most 12).**
  - The ZYGOTE PITCH modes under test.
  - 2-4 external reference processors, anonymised in the report if their licences require it.
  - The hidden reference.
  - The mandatory 3.5 kHz and 7 kHz low-pass anchors, with the BS.1534-3 filter specification.
  - Up to two documented task-specific anchors: resampling without formant correction, and a phase vocoder without phase locking.
- **Items.**
  - 8-12 critical excerpts of about 10 s (at most 12 s), pre-selected by 2-3 expert listeners from a larger pool, with the selection documented.
  - Coverage: male and female speech, sung vibrato and glissando, fry and falsetto, consonant-dense speech, a solo instrument with transients, and a polyphonic mix.
  - Shifts of -12, -5, +5 and +12 semitones, plus a formant-only shift.
- **Level.** Pre-align all stimuli to equal integrated loudness (ITU-R BS.1770). Have skilled assessors fine-tune subjectively, as BS.1534-3 requires, then play back at one fixed gain. Note the true-peak headroom.
- **Listeners and screening.**
  - Recruit about 20 or more listeners, aiming for about 20 after screening ("no more than 20 assessors are often sufficient" under tight control).
  - Training phase is mandatory.
  - Post-screening per BS.1534-3: hidden reference below 90 for more than 15% of items, or mid anchor above 90 for more than 15% of items (with the 25% exception).
  - Report the headphone or loudspeaker setup. For remote tests (webMUSHRA), add a headphone check and treat the results as lower-control data.
- **Statistics.**
  - Pre-register hypotheses, e.g. "mode X > mode Y for item class Z".
  - Visualise first (boxplots, Q-Q plots).
  - Run rmANOVA (condition x item) with assumption checks, Tukey's HSD or Fisher's LSD post hoc, effect sizes, and means with 95% confidence intervals. Where residuals are non-normal, use the non-parametric bootstrap or randomisation tests (BS.1534-3 Attachment 3).
  - Alpha = 0.05.
  - ABX: at least 16 trials per listener and item, judged by a one-sided binomial test (at least 12/16, or at least 15/20).
- **Close the loop.**
  - Correlate every objective metric (M1-M12) with the MUSHRA means per item and condition, using Pearson and Spearman correlation.
  - Keep only metrics that correlate as regression gates. This applies Roberts & Paliwal's lesson.
  - Publish anonymised raw scores, scripts, stimuli (Tier 1 only) and the analysis notebook with each FULL release changelog.
