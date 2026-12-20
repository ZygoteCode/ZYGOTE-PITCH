# Causal F0 Estimation and Source Characterisation for ZYGOTE PITCH (Source Characterization Engine)

Scope: fundamental-frequency (F0) estimation with confidence, voiced/unvoiced probability, HNR, onsets/transients,
breath and sibilant detection, vocal fry / falsetto / breathy / whisper / distorted behaviour, polyphony indicators,
and real-time (causal, low-latency, deterministic) constraints for a C++20 / JUCE / VST3 pitch-and-formant engine.

Label legend: [ESTABLISHED] = textbook/consensus; [PAPER: x] = stated in the cited paper; [VENDOR DOC] = software
manual/docs; [HYPOTHESIS] = our inference, to be verified by measurement; [LORE] = practitioner folklore, unverified.
"unverified" marks any detail that could not be confirmed against a primary source during this research pass.

Notation used throughout: x_j = input samples, fs = sample rate, tau = lag in samples, T = period in samples,
W = integration window length (samples), Tmax = largest expected period (samples) = fs / F0min.

---

## Q1. YIN (de Cheveigne & Kawahara 2002): equations, threshold, interpolation, best local estimate, error rates, window vs lowest F0

### Takeaway
YIN is a six-step refinement of autocorrelation whose key ingredients (difference function + cumulative mean
normalisation + absolute threshold that picks the *smallest* acceptable lag) cut gross errors from 10.0 % (plain
ACF) to 0.78 % with a threshold of 0.1, and to 0.50 % with the (non-causal) "best local estimate"; it needs about
2*Tmax of signal (reducible to Tmax + T with early termination) and its d'(T) dip value is a ready-made confidence.

### Cited Findings
- [PAPER: YIN] Bibliographic: A. de Cheveigne, H. Kawahara, "YIN, a fundamental frequency estimator for speech and
  music", J. Acoust. Soc. Am. 111(4), 1917-1930, April 2002, DOI 10.1121/1.1458024 — [PDF mirror](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf); [DOI](https://doi.org/10.1121/1.1458024)
- [PAPER: YIN] Step 1, autocorrelation over an integration window W: r_t(tau) = sum_{j=t+1}^{t+W} x_j x_{j+tau}
  (restated as Eq. 2 in the pYIN paper). Gross error of the plain (unbiased) ACF method = 10.0 %. — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf); [pYIN PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2014/MauchDixon-PYIN-ICASSP2014.pdf)
- [PAPER: YIN] Step 2, difference function d_t(tau) = sum_{j=1}^{W} (x_j - x_{j+tau})^2, computable as
  d_t(tau) = r_t(0) + r_{t+tau}(0) - 2 r_t(tau); the two energy terms must be computed separately (they are not the
  same as r_t(0)). Error fell from 10.0 % to 1.95 %. The ACF is hurt by amplitude changes (growing amplitude makes
  later peaks larger -> "too low" errors; decreasing amplitude the opposite). — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf); [pYIN PDF, Eqs. 1-3](https://webspace.eecs.qmul.ac.uk/simond/pub/2014/MauchDixon-PYIN-ICASSP2014.pdf)
- [PAPER: YIN] Step 3, cumulative mean normalised difference function (Eq. 8):
  d'_t(tau) = 1 if tau = 0; otherwise d'_t(tau) = d_t(tau) / [ (1/tau) * sum_{j=1}^{tau} d_t(j) ].
  It starts at 1, stays large at low lags, and dips below 1 only where d falls below its running average. Effect:
  error 1.95 % -> 1.69 % (fewer "too high" errors, i.e. it suppresses dips caused by the first formant F1, whose
  range overlaps F0's), removes the need for an upper F0 limit, and normalises the function for thresholding. — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf)
- [PAPER: YIN] Step 4, absolute threshold: choose the *smallest* tau giving a minimum of d' deeper than the threshold;
  if none, choose the global minimum. With threshold 0.1 the error drops 1.69 % -> 0.78 % (fewer "too low" =
  subharmonic errors, very slight increase in "too high"). The threshold "can be interpreted as the proportion of
  aperiodic power tolerated within a periodic signal". A value of 0.1 was used for all reported statistics, and
  Fig. 4b shows the threshold "does not require fine tuning, at least for this task". — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf)
- [PAPER: pYIN summary of YIN] Usual YIN thresholds are s = 0.1 or s = 0.15; when all d' values exceed s, YIN outputs
  argmin d' as the period, or alternatively the frame can be declared unvoiced (as done in Tarsos). — [pYIN PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2014/MauchDixon-PYIN-ICASSP2014.pdf)
- [PAPER: YIN] Step 5, parabolic interpolation of each local minimum and its two neighbours: accurate "unless the
  signal contains strong high-frequency components (in practice, above about one-quarter of the sampling rate)";
  gross error 0.78 % -> 0.77 % on speech (F0 small relative to fs), but on synthetic stimuli it "reduced fine error at
  all F0 and avoided gross errors at high F0". The estimate taken from d' is slightly biased; the pYIN paper restates
  that YIN refines the frequency by parabolic interpolation on the raw difference function d (not d'). — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf); [pYIN PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2014/MauchDixon-PYIN-ICASSP2014.pdf)
- [PAPER: YIN] Step 6, best local estimate: for each time t, search for the minimum of d'_theta(T_theta) over theta in
  [t - Tmax/2, t + Tmax/2] (T_theta = estimate at time theta), then re-run the estimator with a restricted search range
  around that estimate. With Tmax = 25 ms and a final range of +/-20 % of the initial estimate, error 0.77 % -> 0.50 %.
  It chooses on *quality* (low d') rather than continuity, unlike median/DP smoothing. — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf)
- [PAPER: YIN] Table I conditions: integration window 25 ms, window shift one sample, search range 40-800 Hz,
  threshold 0.1, subset of the speech database. Step-wise gross error: Step1 10.0 %, Step2 1.95 %, Step3 1.69 %,
  Step4 0.78 %, Step5 0.77 %, Step6 0.50 %. — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf)
- [PAPER: YIN] Table II (four laryngograph-referenced speech databases, common search range 40-800 Hz): YIN gross
  error DB1 0.30 %, DB2 1.4 %, DB3 2.0 %, DB4 1.3 %, average 1.03 % (too-low/too-high split 0.37/0.66). The best
  competing methods averaged roughly 3.1-3.4 % (rows appear to be "additive" 3.1 % and TEMPO 3.4 %; Praat-style ac
  ~5.1 %, cc ~4.5 %, shs ~8.7 %, pda 16.8 %) — the per-method row mapping was reconstructed from a garbled two-column
  PDF extraction and should be re-checked; the paper's own summary is that error rates were "a factor of 3 smaller
  than the best competing methods, without postprocessing". — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf)
- [PAPER: YIN] Upper limit: YIN needs no upper F0 search limit but "tends to fail for F0's beyond one quarter of the
  sampling rate". — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf)
- [PAPER: YIN] Window vs lowest F0: the integration window "must be no shorter than the largest expected period";
  this and the lag range justify the rule of thumb that F0 estimation needs "enough signal to cover twice the largest
  expected period". Larger windows give fewer errors but poorer time resolution. Reported statistics used W = 25 ms
  and a 25 ms period search range, "the shortest compatible with a 40 Hz lower bound". Pre-filter: convolution with a
  1-ms square window (zero at 1 kHz); low-pass prefiltering generally reduces errors, but a cutoff below F0 fails. — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf)
- [PAPER: YIN] Latency: nominally a chunk of at least 2*Tmax is required, but because step 4 stops at the first
  acceptable dip, "latency can be reduced to Tmax + T" (T = period found). Going below Tmax of integration risks
  locking onto the fine structure of a long period. — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf)
- [PAPER: YIN] Confidence: the dip value d'(T) "may be used as a confidence indicator" (large values = unreliable F0);
  this scheme is implemented in MPEG-7. — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf)
- [PAPER: YIN] Cost: Eq. 1 can be implemented by a running recursion over time (add new term, subtract old; square
  window) or via FFT-based ACF. Extensions (variable-amplitude model, DC-ramp removal for breath "pops" from a close
  microphone, additive-noise models) are described but none improved error rates on the speech databases. — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf)
- [PAPER: YIN] Irregular phonation: database sentences produced in vocal fry were excluded "because it is not obvious
  how to define F0 when phonation is not periodic"; irregularly voiced portions (diplophony, creak) were removed from
  the statistics. YIN's numbers therefore say nothing about fry/creak behaviour. — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf)

### Inferences
- [HYPOTHESIS] Steps 1-5 are causal per frame; step 6 needs Tmax/2 of look-ahead in *analysis-frame time* (12.5 ms
  at Tmax = 25 ms). In a plugin that already reports latency, step 6 is affordable as a fixed look-ahead; otherwise a
  causal surrogate is "keep the best d' among the last K hops within +/-20 % of the current estimate".
- [HYPOTHESIS] For 55 Hz (Tmax = 18.18 ms, 873 samples at 48 kHz) the minimum YIN buffer is W + Tmax ~ 2*Tmax =
  36.4 ms (1746 samples); for 1760 Hz (T = 27.3 samples at 48 kHz) the period is close to the fs/4 failure region only
  above 12 kHz, so 1760 Hz is safe, but sub-sample (parabolic) refinement is essential because a 1-sample lag error at
  T = 27.3 is ~63 cents.
- [HYPOTHESIS] The threshold's "aperiodic power fraction" interpretation gives a physically meaningful confidence:
  c = 1 - d'(T) (clipped to [0,1]) approximates the periodic power fraction; this links directly to HNR (see Q6).

### Gaps
- The exact per-method mapping of YIN's Table II rows could not be verified because the PDF text is two-column garbled.
- YIN reports no results on singing, vibrato, polyphony, fry or whisper; behaviour there must be measured.

---

## Q2. pYIN (Mauch & Dixon 2014): probabilistic thresholds, HMM smoothing, voicing probability, causal variants

### Takeaway
pYIN keeps YIN's front end but integrates over a Beta prior on the threshold (100 thresholds, 0.01-1.00), turning
each frame into weighted F0 candidates plus an implicit unvoiced mass; an HMM over 480 pitch bins x {voiced, unvoiced}
with 0.99/0.01 voicing persistence and a <=2.5-semitone-per-frame triangular pitch-jump kernel is then Viterbi-decoded.
The published method is offline (full-sequence Viterbi); a causal version needs fixed-lag decoding (our design choice).

### Cited Findings
- [PAPER: pYIN] M. Mauch, S. Dixon, "pYIN: A fundamental frequency estimator using probabilistic threshold
  distributions", ICASSP 2014, pp. 659-663, DOI 10.1109/ICASSP.2014.6853678; open-source C++ Vamp plugin. — [PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2014/MauchDixon-PYIN-ICASSP2014.pdf); [DOI](https://doi.org/10.1109/ICASSP.2014.6853678); [code](https://github.com/c4dm/pyin)
- [PAPER: pYIN] Stage 1: thresholds s_i from 0.01 to 1.00 in steps of 0.01 (N = 100) with prior P(s_i) from Beta
  distributions with means 0.10, 0.15, 0.20 (beta = 18, 11 1/3, 8; the alpha value is garbled in the extracted PDF
  text, but those means require alpha = 2). Candidate probability (Eq. 4):
  P(tau = tau0 | S, x_t) = sum_i a(s_i, tau) * P(s_i) * [Y(x_t, s_i) = tau], with a(s_i, tau) = 1 if d'(tau) < s_i,
  else p_a (Eq. 5), p_a = 0.01 (prior probability of the "absolute minimum" fallback). Probabilities need not sum to 1;
  the remaining mass is interpreted as the probability that the frame is unvoiced. Frequencies are refined by
  parabolic interpolation on d. Overhead over YIN is small (one YIN loop). — [pYIN PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2014/MauchDixon-PYIN-ICASSP2014.pdf)
- [PAPER: pYIN] Table 1 (pitch recall of the full candidate set vs single-threshold YIN .10/.15/.20): original
  0.993 vs 0.988/0.989/0.980; noise 0.993 vs 0.980/0.988/0.986; "sound" degradation 0.990 vs 0.886/0.934/0.953; live
  recording 0.750 vs 0.648/0.644/0.632; phone 0.953 vs 0.880/0.843/0.803; clipping 0.985 vs 0.979/0.958/0.931. — [pYIN PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2014/MauchDixon-PYIN-ICASSP2014.pdf)
- [PAPER: pYIN] Stage 2 HMM: M = 480 pitch bins from 55 Hz (A1) to just under 880 Hz (A5) in 10-cent steps; one voiced
  and one unvoiced state per bin (2M states); P(v=1) = P(v=0) = 0.5; observation p_{m,1} = 0.5*p_m (candidate mass
  assigned to nearest bin), p_{m,0} = 0.5*(1 - sum_k p_k). Voicing transition: 0.99 stay / 0.01 switch. Pitch
  transition: triangular weights, maximum jump 25 bins = 2.5 semitones per frame, peak at 0, normalised to sum 1;
  voicing and pitch transitions multiply. Initial probabilities uniform over unvoiced states; sparse Viterbi. — [pYIN PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2014/MauchDixon-PYIN-ICASSP2014.pdf)
- [PAPER: pYIN] Evaluation: singing synthesised from RWC Popular Music F0 tracks (100 songs, 44.1 kHz) plus five
  Audio Degradation Toolbox presets, > 30 h; hop 256 samples (5.8 ms), frame 2048 (46.4 ms); a frame is correct if
  within one semitone. Median recall PYIN .10/.15/.20 = 0.977/0.982/0.984 vs all YIN variants < 0.951; octave errors
  0.5 %/0.9 %/1.7 %; voicing recall 92.5/94.1/95.0 %, specificity 91.9/90.6/88.9 %. Qualitatively, YIN .15 made many
  octave errors on a breathy female singer where PYIN .15 did not. — [pYIN PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2014/MauchDixon-PYIN-ICASSP2014.pdf)
- [PAPER: pYIN] The paper describes no real-time, online or fixed-lag mode; Viterbi decoding is run over the whole
  track. — [pYIN PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2014/MauchDixon-PYIN-ICASSP2014.pdf)
- [PAPER: pYIN, citing Babacan et al. 2013] In a comparative study on singing, YIN was found state of the art and
  particularly good at fine pitch accuracy. — [pYIN PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2014/MauchDixon-PYIN-ICASSP2014.pdf)

### Inferences
- [HYPOTHESIS] 2.5 semitones per 5.8 ms frame = ~431 semitones/s (~36 octaves/s): the transition kernel only forbids
  physiologically impossible jumps, so it does not slow real glides/vibrato; for a different hop h (s), keep the
  *rate* constant: max jump in bins = round(431 st/s * h / 0.1 st).
- [HYPOTHESIS] Causal pYIN: run the forward (Viterbi max-product) recursion every hop and emit the state at
  t - L from the back-pointers (fixed-lag decoding, lag L frames); L = 0 is a pure "argmax of the forward message"
  filter. Latency added = L * hop. With hop = 2.67 ms (128 @ 48 kHz) and L = 4, extra latency is ~11 ms.
- [HYPOTHESIS] The pYIN voicing probability (1 - sum of candidate masses, then HMM posterior) is a better V/UV
  confidence for a pitch shifter than a hard YIN threshold, because it degrades gracefully in breathy/noisy frames.

### Gaps
- No peer-reviewed fixed-lag/online pYIN evaluation was found in this pass; the causal variant is our design.
- librosa's pyin documentation page (defaults such as beta_parameters=(2,18), max_transition_rate=35.92 oct/s,
  switch_prob=0.01, no_trough_prob=0.01) could not be fetched (404); these defaults are from memory: unverified.

---

## Q3. RAPT, SWIPE', Praat autocorrelation (Boersma 1993), MPM, CREPE: mechanisms and comparative results

### Takeaway
Most of the evidence favours autocorrelation-family trackers that keep several candidates and then decode over time.
Praat's window-corrected ACF (Boersma 1993: r_x = r_a / r_w, sinc-interpolated peaks, octave cost, Viterbi path) is the
most fully documented, and it found voicing boundaries best on singing. RAPT (NCCF, multi-rate, dynamic programming)
and post-processed YIN made the fewest gross errors on singing (0.65 % and 0.91 %), and YIN had the best fine
accuracy (about 8-13 cents vs about 17-22 cents). SWIPE' (sawtooth-template spectral matching restricted to the first
and prime harmonics) targets subharmonic errors. MPM's NSDF and "clarity" (2-period windows) suit low latency but
could not be verified here. CREPE is a data-driven reference point only.

### Cited Findings
- [VENDOR DOC: Praat] "Sound: To Pitch (ac)" defaults: time step 0.0 (= automatic 0.75 / pitch floor, e.g. 0.01 s at
  75 Hz; i.e. 4 estimates per window length), pitch floor 75 Hz, max candidates 15, very accurate off, silence
  threshold 0.03, voicing threshold 0.45, octave cost 0.01 per octave, octave-jump cost 0.35, voiced/unvoiced cost
  0.14, pitch ceiling 600 Hz. The command was superseded in 2023 by "To Pitch (raw autocorrelation)" (same parameters,
  different order); Praat now recommends "filtered autocorrelation" for speech. — [Praat: To Pitch (ac)](https://www.fon.hum.uva.nl/praat/manual/Sound__To_Pitch__ac____.html); [Praat: raw autocorrelation](https://www.fon.hum.uva.nl/praat/manual/pitch_analysis_by_raw_autocorrelation.html)
- [VENDOR DOC: Praat] Window: Hanning window of physical length 3 / pitch floor (effectively three longest periods,
  0.04 s at 75 Hz); "very accurate" uses a Gaussian window of 6 / pitch floor. Core estimator (Boersma 1993): the
  short-term autocorrelation of the signal is estimated by dividing the autocorrelation of the windowed signal by the
  autocorrelation of the window, r_x(tau) ~ r_xw(tau) / r_w(tau); pitch = 1/lag of the maximum; the ~15 highest peaks
  per frame are kept as candidates and a path-finder picks the best path. Octave cost favours high-frequency candidates
  (because all undertones of a periodic signal are equally strong ACF peaks); voicing threshold = strength of the
  unvoiced candidate; silence threshold = amplitude (re global maximum) below which a frame is probably silent; path
  costs (octave-jump, voiced/unvoiced) are scaled by 0.01 s / TimeStep. Lower the voicing threshold well below 0.45 for
  pathological (irregular) voices; lower the silence threshold to ~0.01 for prevoiced plosives. — [Praat: raw autocorrelation](https://www.fon.hum.uva.nl/praat/manual/pitch_analysis_by_raw_autocorrelation.html)
- [PAPER: YIN appendix] In the YIN comparison Praat's ac was run as "To Pitch ac... 0.01 40 15 no 0.0 0.0 0.01 0.0
  0.0 800" (time step 0.01 s, 40-800 Hz, 15 candidates, silence/voicing thresholds 0, octave cost 0.01, octave-jump
  and voiced/unvoiced costs 0, i.e. path finder effectively off). — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf)
- [PAPER: Boersma 1993] P. Boersma, "Accurate short-term analysis of the fundamental frequency and the
  harmonics-to-noise ratio of a sampled sound", IFA Proceedings 17, 1993 (Table 1 is on p. 97; end page 110 from
  memory, unverified). Algorithm: take a window-length segment, subtract its mean, multiply by a Hanning window;
  compute (by FFT) the normalised ACF of the windowed segment r_a and of the window r_w; estimate
  r_x(tau) = r_a(tau) / r_w(tau) (exact for a constant signal; brings periodic peaks very near 1); the estimate is less
  reliable beyond half the window length. The Hanning window "performs much better" than rectangular, Welch and Hamming
  windows in sensitivity to pulse-train phase. On a raw lag grid, fs = 10 kHz gives only 9 Hz resolution near 300 Hz;
  after discussing parabolic interpolation, the paper adopts windowed sin(x)/x interpolation of r in the lag domain as
  "the solution" (N = min(500, samples up to half the window) on each side). A soft-upsampling preprocessing step
  removes the Hanning sidelobe problem near Nyquist. — [PDF](https://www.fon.hum.uva.nl/paul/papers/Proceedings_1993.pdf)
- [PAPER: Boersma 1993] Candidate strengths: unvoiced candidate
  R = VoicingThreshold + max(0, 2 - (localAbsPeak / globalAbsPeak) / (SilenceThreshold / (1 + VoicingThreshold)));
  voiced candidates R = r(tau_max) - OctaveCost * log2(MinimumPitch * tau_max). Path cost = sum of
  transitionCost(F_{n-1}, F_n) minus sum of R_n, with transitionCost = 0 (both unvoiced), VoicedUnvoicedCost (exactly one
  unvoiced), OctaveJumpCost * |log2(F1/F2)| (both voiced); the paper says both costs "could both be 0.2" (current Praat
  defaults are 0.14 and 0.35); minimised by Viterbi dynamic programming. For stationary signals the path finder removes
  local octave errors even when they are 40 % of the locally best candidates; for most dynamic signals it copes with
  10 %. — [PDF](https://www.fon.hum.uva.nl/paul/papers/Proceedings_1993.pdf)
- [PAPER: Boersma 1993] Accuracy (Table 1; fs = 10 kHz, 40 ms window for pitch and 80 ms for HNR, valid up to 80 % of
  Nyquist): with >3 / >6 / >12 / >24 periods per Hanning window, relative pitch error dF/F < 5e-4 / 3e-5 / 4e-7 / 2e-8
  (sine) and < 5e-5 / 5e-6 / 2e-7 / 2e-8 (pulse train); HNR resolution > 27 / 40 / 55 / 72 dB (sine) and
  > 12 / 29 / 44 / 58 dB (pulse train). Conclusion: at least 3 periods per window for pitch, at least 6 for HNR. Very short
  windows (< 20 samples, MinimumPitch > 30 % of Nyquist) raise the relative pitch error to 1e-4. — [PDF](https://www.fon.hum.uva.nl/paul/papers/Proceedings_1993.pdf)
- [PAPER: SWIPE, according to PubMed] A. Camacho, J. G. Harris, "A sawtooth waveform inspired pitch estimator for speech
  and music", JASA 124(3):1638-1652, Sept. 2008: the pitch is the F0 of the sawtooth whose spectrum best matches the
  input spectrum, compared via a normalised inner product with a modified cosine; the window size is chosen so that the
  spectral main-lobe width matches the positive lobes of the cosine; SWIPE' uses only the first and prime harmonics,
  "which significantly reduces subharmonic errors"; SWIPE/SWIPE' performed better than the compared algorithms on two
  speech databases, one disordered-voice database and one musical-instrument database. — [DOI](https://doi.org/10.1121/1.2951592) (PMID 19045655)
- [PAPER: Babacan et al.; pYIN reference list] RAPT is described as "a robust algorithm that uses a multi-rate approach",
  released in ESPS and evaluated through SPTK 3.5. Citation: D. Talkin, "A Robust Algorithm for Pitch Tracking", in
  Speech Coding and Synthesis (Kleijn & Paliwal, eds.), pp. 495-518, 1995. — [Babacan arXiv PDF](https://arxiv.org/pdf/1912.12609); [pYIN PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2014/MauchDixon-PYIN-ICASSP2014.pdf)
- [unverified] RAPT internals, from memory and not re-checked: a normalised cross-correlation function (NCCF) computed
  first on a downsampled signal to find candidate lags, then refined at full rate, followed by dynamic programming over
  the candidates plus an unvoiced hypothesis, with costs for voicing transitions and octave jumps. Commonly quoted ESPS
  get_f0 defaults: min_f0 50 Hz, max_f0 550 Hz, frame_step 10 ms, wind_dur 7.5 ms, cand_thresh 0.3, lag_weight 0.3,
  freq_weight 0.02, trans_cost 0.005, trans_amp 0.5, trans_spec 0.5, voice_bias 0, double_cost 0.35, n_cands 20. No
  primary source was fetched for these.
- [PAPER: Babacan et al. 2013/2019] Singing comparison (ICASSP 2013, pp. 7815-7819, DOI 10.1109/ICASSP.2013.6639185;
  extended version arXiv:1912.12609). Data: 13 trained singers from the LYRICS database (7 bass-baritones,
  3 countertenors, 3 sopranos); vowels only; sustained notes, crescendo-decrescendo, arpeggios and ascending/descending
  glissandos, in laryngeal mechanisms M1 and M2 where possible. Reference F0: RAPT run on synchronised EGG/dEGG, checked
  manually; 524 recordings. Whole-dataset results as GPE % / FPE (cents, read from a column labelled "FPE (C)") /
  VDE % / FFE %:
  RAPT 1.01/21.96/1.05/1.99; RAPT* 0.65/21.98/1.05/1.66; PRAAT 1.41/21.93/0.81/2.15; SRH* 1.61/17.36/1.33/2.84;
  SSH* 1.91/19.43/1.39/3.16; STRAIGHTv* 1.25/17.22/1.05/2.21; YINv 2.44/12.79/1.05/3.32; YINv* 0.91/12.95/1.05/1.9;
  YINvu FPE 8.38 cents (the lowest). The suffixes are partly inferred from the text: * = optimised and post-processed,
  v = V/UV decisions borrowed from RAPT, u = default parameters. The authors conclude that PRAAT, then RAPT, finds
  voicing boundaries best; RAPT* and YIN* make the fewest gross errors; and YIN has the lowest fine pitch error. Both
  singing-specific parameter tuning and post-processing reduced gross errors. — [arXiv PDF](https://arxiv.org/pdf/1912.12609); [HAL](https://hal.archives-ouvertes.fr/hal-00923967); [DOI](https://doi.org/10.1109/ICASSP.2013.6639185)
- [PAPER: Babacan et al.] Singer category: for all methods but SRH, GPE falls toward higher voices, divided by 2-4 from
  baritones (F2-F4) to sopranos (C4-C6). FPE spread improves by 2-7 cents, and YIN* is best (15 cents for baritones,
  8.4 cents for sopranos). M2 gives lower FPE for every method and lower GPE for all except SRH*. Reverberation: GPE rises
  3-6 % as T60 goes from 100 to 500 ms. FPE rises 3-5 cents already at T60 = 100 ms, and 9-13 cents from the lightest to
  the strongest condition. YIN* degrades most in GPE under reverberation but keeps the best fine accuracy. — [arXiv PDF](https://arxiv.org/pdf/1912.12609)
- [unverified] MPM: P. McLeod, G. Wyvill, "A Smarter Way to Find Pitch", Proc. ICMC 2005. The fetch failed with an SSL
  error: [URL attempted](https://www.cs.otago.ac.nz/graphics/Geoff/tartini/papers/A_Smarter_Way_to_Find_Pitch.pdf). From memory, not re-checked:
  normalised square difference function n'(tau) = 2 r'(tau) / m'(tau), with r'(tau) = sum_{j=0}^{W-1-tau} x_j x_{j+tau}
  and m'(tau) = sum_{j=0}^{W-1-tau} (x_j^2 + x_{j+tau}^2), bounded in [-1, 1]. "Key maxima" are the highest maximum
  between each positive-going zero crossing and the next negative-going one. The method picks the first key maximum
  >= k * (highest key maximum), with k about 0.8-1.0 (0.9 often quoted), then refines it by parabolic interpolation.
  The peak height is called "clarity" (a confidence value). The method is said to work with windows of about two
  periods; r' is computed by FFT and m' incrementally.
- [unverified] CREPE: J. W. Kim, J. Salamon, P. Li, J. P. Bello, "CREPE: A Convolutional Representation for Pitch
  Estimation", ICASSP 2018, arXiv:1802.06182 — [arXiv](https://arxiv.org/abs/1802.06182). The fetch was blocked in
  this pass. From memory: 1024-sample frames at 16 kHz (64 ms), 360 output bins of 20 cents (about C1-B7), and higher
  reported raw pitch accuracy and noise robustness than pYIN and SWIPE on synthesised datasets. As a large CNN it is a
  reference point only, not a candidate for the deterministic DSP core.

### Inferences
- [HYPOTHESIS] Trackers built on autocorrelation or the difference function, with candidate sets and temporal decoding
  (Praat path finder, RAPT DP, pYIN HMM), are the right family for a deterministic plugin. The YIN family has the best
  fine accuracy, which sets the precision of the shift ratio; Praat/RAPT-style decoding finds the best voicing
  boundaries.
- [HYPOTHESIS] Boersma's window correction r_a / r_w carries over to a YIN-style difference function computed with a
  tapered window: normalise the energy terms by the window's own lag-dependent energy. This allows a Hann-windowed,
  FFT-computed d(tau) without lag-dependent bias.
- [HYPOTHESIS] SWIPE's prime-harmonic idea is cheap to use as a *verification* step for octave decisions (check
  spectral energy at the candidate's 1st, 2nd, 3rd, 5th, 7th harmonics) rather than as the main estimator.

### Gaps
- RAPT defaults, MPM equations and its constant k, and CREPE figures could not be checked against primary sources
  (fetch failures or blocks), so they are marked unverified.
- No head-to-head study comparing MPM with YIN/pYIN under the same latency constraint was found.

---

## Q4. Octave-error prevention, tracking through glides/vibrato/note transitions, confidence measures

### Takeaway
Octave errors (strictly, "too low"/subharmonic and "too high" errors) are fought at three levels:
1. The periodicity function: YIN's d' and smallest-lag rule; SWIPE' prime harmonics.
2. Candidate scoring with an explicit octave cost (Praat/Boersma).
3. Temporal decoding: Praat Viterbi, RAPT DP, pYIN HMM, YIN step 6.

The cheap published confidence measures are YIN's d'(T), Praat's candidate strength R, pYIN's candidate mass and
voicing probability, and MPM's clarity (unverified).

### Cited Findings
- [PAPER: YIN] "Too low" (subharmonic) errors happen when a higher-order dip is deeper than the period dip. The paper
  says this is "sometimes called 'octave error' improperly because not necessarily in a power of 2 ratio". "Too high"
  errors come from formant (F1) dips. The CMNDF targets "too high" errors; the absolute threshold targets "too low"
  errors. — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf)
- [PAPER: Boersma 1993] Why an octave cost: in a perfectly periodic signal all ACF peaks at multiples of the period are
  equally high, so the lowest lag must be favoured; additive noise causes local downward octave jumps; and the perceived
  pitch of x(t) = (1 + d sin 2 pi F t) sin 4 pi F t is 2F for modulation depths below 20-30 %. Setting
  OctaveCost = criterion^2 gives 0.04 for a perception-like 20 % criterion and 0.0025 for a 5 % "vocal-fold
  periodicity" criterion; the default 0.01 is a 10 % criterion. At F = MinimumPitch, a modulation depth of 5 % already
  causes 10 % local octave errors. — [PDF](https://www.fon.hum.uva.nl/paul/papers/Proceedings_1993.pdf)
- [PAPER: pYIN] HMM decoding of multi-candidate YIN gives octave errors of 0.5-1.7 %. Its pitch-jump kernel is
  triangular, at most 25 bins (2.5 semitones) per 5.8 ms frame. On a breathy singer, YIN .15 made many octave errors
  that pYIN .15 avoided. — [pYIN PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2014/MauchDixon-PYIN-ICASSP2014.pdf)
- [PAPER: YIN] Step 6 chooses by quality (lowest d') within +/-Tmax/2 rather than by continuity. A large d'(T) flags an
  unreliable estimate, which can be used in post-processing and for MPEG-7 descriptors. — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf)
- [PAPER: SWIPE, according to PubMed] Restricting matching to the first and prime harmonics "significantly reduces
  subharmonic errors". — [DOI](https://doi.org/10.1121/1.2951592)
- [PAPER: Babacan et al.] A post-process designed for YIN on music data cut GPE appreciably, especially for RAPT and
  YIN, without changing VDE and FPE much. The test material includes glissandos and arpeggios. — [arXiv PDF](https://arxiv.org/pdf/1912.12609)
- [LORE, unverified] Singing vibrato rates are usually quoted as about 5-7 Hz, with an extent of about +/-0.5-1
  semitone. No measurement source was fetched in this pass.

### Inferences
- [HYPOTHESIS, arithmetic] Vibrato at 7 Hz and +/-100 cents has a peak slope of 2*pi*7*100 = ~4,400 cents/s
  (~44 semitones/s), about 10x below pYIN's ~431 semitones/s jump limit, so that HMM kernel does not smear vibrato. The
  real smoothing risk is the analysis window. Averaging a sinusoidal F0 modulation of rate r over a rectangular window of
  length D scales its depth by sin(pi r D)/(pi r D):
  - D = 46 ms, r = 7 Hz: factor 0.84 (16 % depth loss).
  - D = 25 ms: factor 0.95 (5 % loss).

  So the F0 window should be as short as the lowest F0 allows (about 2 periods). Tapered windows reduce the loss further.
- [HYPOTHESIS] Note transitions: with pYIN's per-time limit (431 semitones/s), a 12-semitone legato step takes about
  28 ms to be followed unless voicing switches. Following instantaneous jumps needs the kernel widened briefly after a
  detected onset (onset-gated transition widening).
- [HYPOTHESIS] Confidence fusion: c = P_voiced (HMM) * (1 - d'(T)) * s, where the stability term s penalises per-hop
  pitch changes larger than vibrato can produce. This gives a bounded [0,1] value the shifter can use to crossfade
  toward a non-pitch-synchronous algorithm.

### Gaps
- No primary vibrato rate/extent measurements were fetched, so the vibrato test ranges rest on folklore values.
- No published comparison of causal (fixed-lag) and offline Viterbi pitch-tracking error rates was found.

---

## Q5. Voiced/unvoiced, breath, sibilant/fricative and onset detection

### Takeaway
- Voiced/unvoiced: best derived from periodicity (YIN d', pYIN's unvoiced mass, or Praat's unvoiced-candidate strength
  with voicing threshold 0.45 and silence threshold 0.03), gated by energy.
- Breath: classically detected with templates and features (MFCC template plus energy, ZCR, spectral slope and
  duration), with about 98 % reported detection.
- Sibilants: separated from non-sibilant fricatives by spectral peak location, spectral moments and amplitude.
- Onsets: half-wave-rectified spectral flux with adaptive-threshold peak picking (w = 3, m = 3).

### Cited Findings
- [PAPER: Boersma 1993; VENDOR DOC: Praat] V/UV inside the path finder uses the unvoiced-candidate strength
  R = VoicingThreshold + max(0, 2 - (local peak / global peak) / (SilenceThreshold / (1 + VoicingThreshold))). Defaults:
  voicing threshold 0.45, silence threshold 0.03 (relative to the global peak), voiced/unvoiced cost 0.14. — [PDF](https://www.fon.hum.uva.nl/paul/papers/Proceedings_1993.pdf); [Praat manual](https://www.fon.hum.uva.nl/praat/manual/pitch_analysis_by_raw_autocorrelation.html)
- [PAPER: pYIN] Voicing from candidate mass: the unvoiced probability is 1 - sum of candidate probabilities (the
  fallback minimum is weighted by p_a = 0.01), with 0.99/0.01 voicing persistence. Voicing recall 92.5-95.0 %,
  specificity 88.9-91.9 %. — [pYIN PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2014/MauchDixon-PYIN-ICASSP2014.pdf)
- [PAPER: Babacan et al.] On singing, PRAAT had the lowest voicing decision error (VDE 0.81 %), then RAPT (1.05 %).
  STRAIGHT's own V/UV gave VDE above 30 %. — [arXiv PDF](https://arxiv.org/pdf/1912.12609)
- [PAPER: Hillenbrand, Cleveland & Erickson 1994, according to PubMed] Sustained vowels from 15 normal speakers in
  normal, moderately breathy and very breathy phonation: periodicity measures predicted about 80 % of the variance in
  breathiness ratings; first-harmonic amplitude correlated moderately and two spectral-tilt measures weakly. J. Speech
  Hear. Res. 37(4):769-778. — [DOI](https://doi.org/10.1044/jshr.3704.769)
- [PAPER: Hillenbrand & Houde 1996, according to PubMed] With 20 pathological and 5 normal talkers, a frequency-domain
  periodicity measure explained 92 % of the variance for sustained vowels; for sentences, periodicity and spectral tilt
  explained 70-85 %. J. Speech Hear. Res. 39(2):311-321. — [DOI](https://doi.org/10.1044/jshr.3902.311)
- [PAPER: Ruinskiy & Lavner 2007] D. Ruinskiy, Y. Lavner, "An Effective Algorithm for Automatic Detection and Exact
  Demarcation of Breath Sounds in Speech and Song Signals", IEEE TASLP 15(3):838-850, 2007.
  - Method: a three-phase template-matching detector (MFCC-based breath template), refined by edge detection on
    waveform parameters; secondary summaries list short-time energy, ZCR, spectral slope and duration.
  - Results: the index abstract reports 98 % correct identification with 96 % specificity on a speech-and-song database
    with several hundred breaths. A secondary source quotes 97.6 % precision and 95.7 % recall, so the figures conflict
    slightly. Full text not checked.
  — [dblp](https://dblp.org/rec/journals/taslp/RuinskiyL07)
- [PAPER: Jongman, Wayland & Wong 2000, according to PubMed] In a large study of English fricatives, every cue except
  locus equations separated sibilant from non-sibilant fricatives. Spectral peak location, spectral moments, and
  normalised and relative amplitude separated all four places of articulation, robustly across speaker, vowel context
  and voicing. JASA 108(3 Pt 1):1252-1263. — [DOI](https://doi.org/10.1121/1.1288413)
- [PAPER: Dixon 2006] S. Dixon, "Onset Detection Revisited", Proc. DAFx-06, 2006 — [PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2006/dafx.pdf)
  - Analysis: STFT with N = 2048 (46 ms at 44.1 kHz), hop 441 (10 ms). Spectral flux
    SF(n) = sum_k H(|X(n,k)| - |X(n-1,k)|), with half-wave rectifier H(x) = (x + |x|)/2. The L1 norm was empirically
    better than L2.
  - Peak picking, on a detection function f normalised to zero mean and unit variance: n is an onset if
    (1) f(n) >= f(k) for all n-w <= k <= n+w;
    (2) f(n) >= sum_{k=n-m*w}^{n+w} f(k) / (m*w + w + 1) + delta;
    (3) f(n) >= g(n-1), with g(n) = max(f(n), alpha*g(n-1) + (1-alpha)*f(n)).
    Here w = 3 and m = 3; delta and alpha are tuned (g adds only marginal gains). Matching tolerance is +/-50 ms.
  - Results: spectral flux, weighted phase deviation and complex domain performed similarly. On 13 Mozart piano sonatas
    (106,054 onsets), spectral flux and complex domain were marginally better, the differences were not significant,
    and the choice "could be based on other factors such as simplicity".
- [PAPER: Bello et al. 2005] J. P. Bello et al., "A Tutorial on Onset Detection in Music Signals", IEEE Trans. Speech
  Audio Process. 13(5):1035-1047, 2005, is the reference survey (spectral flux, HFC, phase deviation, complex domain,
  adaptive thresholding). DOI 10.1109/TSA.2005.851998 is from memory and unverified; full text not fetched.

### Inferences
- [HYPOTHESIS] Dixon's conditions (1)-(2) look w = 3 frames (30 ms) into the future. A causal plugin can use one future
  hop at a ~2.7 ms hop and a past-only mean (m*w past frames), accepting a few ms of detection delay.
- [HYPOTHESIS] Sibilant rule (to be tuned): P_voiced < 0.3 AND E(4-12 kHz)/E(0.1-12 kHz) > 0.55 AND spectral centroid
  > 3.5 kHz AND flatness(2-12 kHz) < 0.6. The flatness term reflects the clear spectral peak and higher amplitude of
  sibilants compared with flat, weak non-sibilants such as /f/, consistent with Jongman et al.'s cues.
- [HYPOTHESIS] Breath rule (to be tuned): P_voiced < 0.2 AND level 20-50 dB below the running phrase peak AND
  flatness(0.3-8 kHz) > 0.3 AND centroid 1-4 kHz AND duration >= 80 ms. On detection the engine should pass the breath
  through, or shift formants only, rather than pitch-shift noise.

### Gaps
- The Jongman abstract gives no sibilant peak frequencies (for example /s/ vs /sh/); the full text was not fetched.
- Ruinskiy & Lavner's thresholds and feature values were not checked.

---

## Q6. HNR, spectral flatness, centroid

### Takeaway
Boersma's lag-domain HNR, 10*log10(r/(1-r)) from the window-corrected normalised ACF peak, is the most accurate
published short-term method; it needs at least 6 periods per window. De Krom's cepstral HNR falls almost linearly with
both noise and jitter, so HNR should be read as a "stability" measure rather than pure noise. YIN's d'(T)
approximates the aperiodic power fraction, which gives a cheap, equivalent HNR proxy at the hop rate.

### Cited Findings
- [PAPER: Boersma 1993] HNR(dB) = 10 * log10( r'_x(tau_max) / (1 - r'_x(tau_max)) ), where r'_x(tau_max) is the
  normalised autocorrelation at the period, i.e. the relative periodic power. Settings for HNR: path finder off,
  OctaveCost = VoicingThreshold = 0, MaximumPitch = Nyquist, at least 6 periods per window. Resolution at >= 6 periods
  is > 40 dB (sine) and > 29 dB (pulse train). The abstract claims the method is "several orders of magnitude more
  accurate" than the methods commonly used in speech analysis. — [PDF](https://www.fon.hum.uva.nl/paul/papers/Proceedings_1993.pdf)
- [PAPER: de Krom 1993, according to PubMed] G. de Krom, "A cepstrum-based technique for determining a harmonics-to-noise
  ratio in speech signals", J. Speech Hear. Res. 36(2):254-266, 1993. — [DOI](https://doi.org/10.1044/jshr.3602.254)
  - Method: harmonic and noise energy are separated in the magnitude spectrum by comb-liftering in the cepstrum. Tested
    on synthetic vowel-like signals at 10 F0s and three window lengths.
  - Findings: HNR falls almost linearly as noise or jitter increases. F0 and window length barely affect jittered
    signals, but for noise signals HNR rises considerably with F0 or window length. HNR "integrates several aspects of
    the acoustic stability of the signal".
- [PAPER: Hillenbrand et al. 1994/1996] Periodicity measures are the best acoustic predictors of perceived breathiness
  (80 % and 92 % of variance for sustained vowels). — [DOI 1994](https://doi.org/10.1044/jshr.3704.769); [DOI 1996](https://doi.org/10.1044/jshr.3902.311)
- [ESTABLISHED, no source fetched] Spectral flatness = geometric mean / arithmetic mean of the power spectrum (0..1;
  1 for white noise). Spectral centroid = sum_k f_k |X_k| / sum_k |X_k|. These are the standard definitions; no primary
  source was checked in this pass.

### Inferences
- [HYPOTHESIS, derivation] For x = periodic s + white noise n, d(T) ~ 2W*P_n, and the cumulative mean of d over lags
  1..T is about 2W*(P_s + P_n), because a zero-mean periodic signal's ACF averages about 0 over one period. So
  d'(T) ~ P_n / (P_s + P_n), YIN's "aperiodic power fraction", and HNR_proxy(dB) ~ 10*log10((1 - d'(T)) / d'(T)):

  | d'(T) | HNR_proxy |
  |---|---|
  | 0.01 | 20 dB |
  | 0.05 | 12.8 dB |
  | 0.1 | 9.5 dB |
  | 0.2 | 6.0 dB |
  | 0.5 | 0 dB |

  To be verified on synthetic tone + noise at known in-band SNR; the low-pass prefilter removes out-of-band noise.
- [HYPOTHESIS] At 55 Hz, 6 periods need at least 109 ms. HNR should therefore be a slow descriptor (for example a
  100-120 ms window with a 20 ms hop) for metering and identity metrics, while d'(T) drives control at the fast rate.

### Gaps
- De Krom's exact lifter design and window lengths are not in the abstract.
- No HNR evaluation specific to real-time operation was found.

---

## Q7. Vocal fry / creak, falsetto (M2), breathy, whisper, distorted vocals: expected tracker behaviour

### Takeaway
Fry/creak lies outside the validity domain of periodic trackers: YIN excluded fry because F0 is ill-defined there, and
dedicated creak detectors use LP-residual excitation features instead. Falsetto/M2 and high voices are *easier* for F0
trackers (lower GPE and FPE). Breathy voices raise the risk of octave errors, which pYIN handles better. Whisper has no
F0. In all these cases a robust tracker should lower its confidence, flag the condition and fall back, rather than
output an unstable F0.

### Cited Findings
- [PAPER: YIN] Fry sentences were excluded because "it is not obvious how to define F0 when phonation is not periodic".
  Irregular phonation (diplophony, creak, glottalisation) is listed as a source of aperiodicity. — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf)
- [PAPER: Kane, Drugman & Gobl 2013] "Improved automatic detection of creak", Computer Speech & Language, 2013, DOI
  10.1016/j.csl.2012.11.002 (volume and issue unverified). Abstract-level summary via an aggregator: the method analyses
  creak's excitation characteristics in the linear-prediction residual; it was reported to beat existing methods over a
  large range of speech data and to be robust to white and babble noise; adding Ishi et al.'s parameters to a
  decision-tree classifier improved detection but increased false alarms. — [DOI](https://doi.org/10.1016/j.csl.2012.11.002)
- [PAPER: Drugman, Kane & Gobl 2012] An earlier "Resonator-based creaky voice detection" paper (Interspeech 2012) reported
  beating the state of the art across several speech databases. — [ISCA](https://www.isca-archive.org/interspeech_2012/drugman12c_interspeech.html); [TCD PDF](https://www.tcd.ie/slscs/assets/documents/postgraduate/clcs/papers/TD_JK_creakDetect_IS12.pdf)
- [unverified] arXiv:2006.00518 appears to be the same group's later data-driven creak paper; the title was not confirmed
  in this pass. — [arXiv](https://arxiv.org/abs/2006.00518)
- [PAPER: Babacan et al.] M2 (head/falsetto mechanism) gave lower FPE for all algorithms and lower GPE for all except
  SRH*. GPE falls as the pitch range rises. — [arXiv PDF](https://arxiv.org/pdf/1912.12609)
- [PAPER: pYIN] A breathy timbre probably caused YIN's octave errors on a real singer; pYIN tracked the same passage
  correctly. — [pYIN PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2014/MauchDixon-PYIN-ICASSP2014.pdf)
- [VENDOR DOC: Praat; PAPER: Boersma 1993] For pathological (irregular) voices, lower the voicing threshold well below 0.45
  to get pitch in irregular parts. The octave-cost criterion (for example 5 %, i.e. 0.0025) decides between vocal-fold
  periodicity and perceived pitch in subharmonic/AM-like phonation. — [Praat manual](https://www.fon.hum.uva.nl/praat/manual/pitch_analysis_by_raw_autocorrelation.html); [PDF](https://www.fon.hum.uva.nl/paul/papers/Proceedings_1993.pdf)
- [PAPER: YIN] A singer's breath close to the microphone produces a time-varying DC offset; YIN gives a variant of the
  difference function that is robust to DC ramps. — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf)
- [PAPER: pYIN] Clipping cost little: full-candidate recall was 0.985 vs 0.993 on the original (Table 1). — [pYIN PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2014/MauchDixon-PYIN-ICASSP2014.pdf)
- [ESTABLISHED, no source fetched] Whisper has no vocal-fold vibration and therefore no F0.

### Inferences
- [HYPOTHESIS] Fry indicators computable from the YIN machinery:
  1. The best candidate is below 70-75 Hz with high d' (> 0.25).
  2. d'(2T) is clearly lower than d'(T) (period doubling or diplophonia).
  3. Period-to-period jitter over the last 5 periods exceeds 5 %.
  4. Low energy and a low spectral centroid.

  Behaviour on fry: hold the last confident F0 for computing the shift ratio (the shifter needs a ratio, not an F0),
  flag "fry", and route to a non-pitch-synchronous mode, or a granular mode with jittered marks.
- [HYPOTHESIS] Falsetto and high F0: tracking is reliable, but harmonics are sparse (spacing > 350 Hz). The *formant*
  estimator must adapt, for example by tying the cepstral or true-envelope order to F0; send a "sparse harmonics" flag to
  the formant engine.
- [HYPOTHESIS] Distorted vocals: memoryless saturation keeps the periodicity (it adds harmonics at multiples of F0), so
  YIN still works, consistent with pYIN's clipping result. Expect "too high" risks from strong upper harmonics; keep the
  octave cost and the low-pass prefilter.
- [HYPOTHESIS] Whisper: P_voiced goes to 0, so process formants only; noise must not produce "pitch" artefacts.

### Gaps
- Creak-detector feature formulas (for example H2-H1 of the residual, residual peak prominence) and thresholds were not
  verified; full texts not fetched.
- No published data on tracker behaviour for distorted or screamed vocals was found.

---

## Q8. Cheap polyphony indicators

### Takeaway
Klapuri's harmonic-summation salience is a cheap, published multi-F0 front end: whitened spectrum, weights
(f0 + alpha)/(m*f0 + beta), iterative cancellation, and a polyphony stopping rule S(j) = sum of saliences / j^0.70. For a
mono/poly mode switch, the 2nd-candidate salience plus YIN aperiodicity should be enough.

### Cited Findings
- [PAPER: Klapuri 2006] A. Klapuri, "Multiple fundamental frequency estimation by summing harmonic amplitudes", ISMIR 2006 — [ISMIR PDF](https://archives.ismir.net/ismir2006/paper/000125.pdf); [Essentia MultiPitchKlapuri](https://essentia.upf.edu/reference/std_MultiPitchKlapuri.html)
  - Whitening: the spectrum is first flattened by bandwise compression gamma_b = sigma_b^(nu - 1), nu = 0.33.
  - Salience: s(tau) = sum_m g(tau,m) |Y(f_{tau,m})|, f_{tau,m} = m*fs/tau. In practice each harmonic takes the maximum
    of |Y(k)| within a bin range around m*K/tau.
  - Weights: the learned weights are modelled as g(tau,m) = (fs/tau + alpha) / (m*fs/tau + beta). Reported parameters
    (alpha, beta, cancellation d): beta = 320 Hz and d = 1.0 for a 46 ms frame; alpha = 52 Hz, beta = 320 Hz, d = 0.89
    for a 93 ms frame. The 46 ms alpha value is cut off in the extracted text; 27 Hz is the commonly quoted value
    (unverified).
  - Estimators: direct (pick the P highest maxima), iterative estimation and cancellation, and joint.
  - Polyphony estimation: stop when a newly detected F0 no longer increases S(j) = sum_{i=1}^{j} s(tau_i) / j^gamma, with
    gamma = 0.70 for the iterative method and 0.73 for the joint method. A fast branch-and-bound search finds the
    salience maximum.
  - Training and evaluation used random mixtures of musical-instrument sounds, with 46 and 93 ms frames.
- [PAPER: pYIN] Under the "live recording" degradation, even the full candidate set's recall drops to 0.750, which
  suggests that ambient or mixed material breaks monophonic assumptions. — [pYIN PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2014/MauchDixon-PYIN-ICASSP2014.pdf)

### Inferences
- [HYPOTHESIS] P_poly from three cheap features:
  - (a) aperiodicity a = d'(T) staying above 0.35 while energy is high and spectral flatness low (tonal but not
    periodic);
  - (b) Klapuri salience ratio rho2 = s(tau2)/s(tau1), where tau2 is the best candidate not within 3 % of an integer
    ratio of tau1;
  - (c) h = fraction of tonal energy within +/-1/4 harmonic spacing of m*F0 (m <= 20).

  Fused logistically: P_poly = 1/(1 + exp(-z)), with z = 4*(a - 0.35) + 5*(rho2 - 0.5) + 4*(0.6 - h), plus ~200 ms
  hysteresis. Because this is a mode decision, 40-90 ms analysis frames are acceptable.

### Gaps
- Klapuri's per-condition error rates appear only in figures and were not extracted. No benchmark of polyphony
  indicators on vocal mixes was found.

---

## Q9. Real-time considerations: window sizes (55 Hz vs 1760 Hz), latency, CPU

### Takeaway
The lowest F0 sets the window length: at least 2 periods for YIN-type, 3 for Praat-type pitch and 6 for HNR. At the
highest F0, precision is set by lag resolution and interpolation. At 55 Hz the minimum YIN buffer is about 36 ms; at
1760 Hz the period is only about 27 samples at 48 kHz, so sub-sample interpolation is mandatory.

### Cited Findings
- [PAPER: YIN] Needs at least 2*Tmax of signal, reducible to Tmax + T by early termination. Used a 25 ms window for a
  40 Hz floor. Fails above fs/4. — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf)
- [VENDOR DOC: Praat] Windows of 3/floor (Hann) or 6/floor (Gaussian); time step 0.75/floor. — [Praat manual](https://www.fon.hum.uva.nl/praat/manual/pitch_analysis_by_raw_autocorrelation.html)
- [PAPER: Boersma 1993] At least 3 periods for pitch and 6 for HNR (Table 1). — [PDF](https://www.fon.hum.uva.nl/paul/papers/Proceedings_1993.pdf)
- [PAPER: pYIN] 2048-sample frame (46.4 ms) at 44.1 kHz, hop 256 (5.8 ms), F0 range 55-880 Hz. — [pYIN PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2014/MauchDixon-PYIN-ICASSP2014.pdf)
- [PAPER: Klapuri 2006] 46 or 93 ms frames. — [ISMIR PDF](https://archives.ismir.net/ismir2006/paper/000125.pdf)
- [PAPER: Dixon 2006] 46 ms window and 10 ms hop for onset detection. — [PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2006/dafx.pdf)
- [PAPER: Babacan et al.] RAPT uses a multi-rate approach. — [arXiv PDF](https://arxiv.org/pdf/1912.12609)

### Inferences
- [HYPOTHESIS, arithmetic] Periods at 48 kHz and the error caused by a one-sample lag mistake, 1200*log2(T/(T-1)) cents:

  | F0 (Hz) | period (ms) | period (samples @ 48 kHz) | 2-period buffer (ms) | 1-sample lag error (cents) |
  |---|---|---|---|---|
  | 55 | 18.18 | 872.7 | 36.4 | 2.0 |
  | 65.4 | 15.29 | 733.9 | 30.6 | 2.4 |
  | 82.4 | 12.14 | 582.5 | 24.3 | 3.0 |
  | 110 | 9.09 | 436.4 | 18.2 | 4.0 |
  | 146.8 | 6.81 | 327.0 | 13.6 | 5.3 |
  | 220 | 4.55 | 218.2 | 9.1 | 8.0 |
  | 440 | 2.27 | 109.1 | 4.5 | 15.9 |
  | 880 | 1.14 | 54.5 | 2.3 | 32.0 |
  | 1760 | 0.57 | 27.3 | 1.1 | 64.7 |

- [HYPOTHESIS, arithmetic] CPU at a decimated analysis rate fs_a = 24 kHz with F0min = 50 Hz (Tmax = W = 480,
  FFT 1024) and a hop of 64 samples (2.67 ms, 375 hops/s): about 3 real 1024-point FFTs per hop, i.e. ~1,125 FFTs/s at
  ~25.6 kflop each, or about 29 MFLOP/s plus O(Tmax) running sums. That is well under 1 % of a modern core per channel.
  At full rate (48 kHz, 4096-point FFTs) it is about 8-10x more, still a few % of a core.
- [HYPOTHESIS] Multi-rate design in the spirit of RAPT: search candidates coarsely at fs/2 (fs/4 or fs/8 at high sample
  rates), then refine around them at full rate with parabolic interpolation on d. This keeps high-F0 accuracy at low
  CPU cost.

### Gaps
- No published latency or CPU benchmarks of YIN/pYIN/MPM under plugin conditions were found.

---

## Implications for ZYGOTE PITCH

### Takeaway
Build the Source Characterization Engine (SCE) as a deterministic, fixed-hop, multi-rate YIN/pYIN core:
- a fixed-lag online HMM;
- a Praat-style octave cost;
- d'-based confidence and an HNR proxy;
- a few detectors sharing one STFT: flux onsets, sibilant, breath, fry, polyphony.

Report the total analysis look-ahead as plugin latency: about 26-34 ms with a 4-hop fixed lag, or about 15 ms in a
no-lag low-latency mode with an 80 Hz floor. Verify everything with the synthetic test matrix below. All design values
in this section are [HYPOTHESIS] until measured.

### Cited Findings (design anchors)
- YIN: threshold 0.1 and its aperiodic-power meaning; smallest-lag rule; parabolic interpolation on d; d'(T) as
  confidence; Tmax + T latency. — [YIN PDF](https://cagnazzo.wp.imt.fr/files/2013/05/2002_JASA_YIN.pdf)
- pYIN: 100 thresholds with a Beta prior of mean 0.1 (Beta(2,18)); p_a = 0.01; 10-cent HMM; 0.99/0.01 voicing;
  jump kernel of at most 2.5 semitones per 5.8 ms. — [pYIN PDF](https://webspace.eecs.qmul.ac.uk/simond/pub/2014/MauchDixon-PYIN-ICASSP2014.pdf)
- Boersma/Praat: octave cost (0.01 = 10 % criterion), path costs, window correction, at least 3 periods for pitch and
  6 for HNR. — [Boersma 1993](https://www.fon.hum.uva.nl/paul/papers/Proceedings_1993.pdf); [Praat manual](https://www.fon.hum.uva.nl/praat/manual/pitch_analysis_by_raw_autocorrelation.html)
- Spectral flux with adaptive peak picking (w = 3, m = 3). — [Dixon 2006](https://webspace.eecs.qmul.ac.uk/simond/pub/2006/dafx.pdf)
- Harmonic-summation salience and the gamma = 0.70 polyphony rule. — [Klapuri 2006](https://archives.ismir.net/ismir2006/paper/000125.pdf)
- Singing: M2 and high voices are easier; YIN has the best fine accuracy; DP trackers find voicing best; reverberation
  raises GPE by 3-6 %. — [Babacan et al.](https://arxiv.org/pdf/1912.12609)

### Inferences (concrete design; every value is a hypothesis to be verified by the tests)

1. Analysis framing (deterministic, independent of host block size)
   - Internal analysis rate fs_a = fs/2 at 44.1/48 kHz, fs/4 at 88.2/96 kHz, fs/8 at 176.4/192 kHz, using linear-phase
     polyphase half-band decimators whose fixed group delay is counted in the latency.
   - Analysis hop H_a = 64 samples at fs_a (2.67-2.9 ms). All analysis runs from a FIFO in fixed hops, so results are
     bit-identical for any host block size (test T11).
   - Prefilters: a DC blocker (1st-order HPF at ~20 Hz, which also handles breath DC ramps), and on the periodicity path
     a 2nd-order low-pass at min(6 kHz, fs_a/4). YIN's interpolation is accurate below fs/4; low-passing reduces errors
     but must stay above F0max.

2. F0 core ("ZYIN" = YIN steps 1-5 + pYIN stage 1)
   - Range presets: Bass 40-500 Hz, Voice (default) 50-1100 Hz, High 100-2000 Hz, Wide 40-2100 Hz.
     Tmax = fs_a/F0min, tau_min = fs_a/F0max.
   - Window: W = Tmax, buffer W + Tmax. Compute d(tau) by FFT cross-correlation with exact running energies (YIN's
     separate energy terms), and d' by a running cumulative mean.
   - Thresholds: s_i = 0.01..1.00 (100 values), prior Beta(2,18) (mean 0.10), p_a = 0.01. Candidate probabilities follow
     pYIN Eq. 4; keep at most 8 dips with non-zero mass.
   - Octave tie-break: R_i = (1 - d'(tau_i)) - 0.01*log2(tau_i/tau_min) (Boersma's octave cost, 10 % criterion). Multiply
     the pYIN masses by exp((R_i - R_max)/0.05) before the HMM.
   - Refinement: parabolic interpolation on d (not d') at each kept dip. For candidates above ~600 Hz, recompute d at
     full rate around (decimation factor * tau) and interpolate there.

3. Online tracker
   - States: 10-cent bins over the preset range (Voice 50-1100 Hz: 1200*log2(22)/10 = 535 bins), each voiced or
     unvoiced.
   - Pitch transition: triangular, half-width J = ceil(431 st/s * hop_s / 0.1 st), about 12 bins at a 2.67 ms hop, i.e.
     pYIN's physical rate. For 3 hops after a detected onset, widen J by 4x so legato jumps can be followed.
   - Voicing transition per hop: p_stay = 0.99^(hop / 5.8 ms), about 0.9954 at 2.67 ms, keeping pYIN's persistence per
     unit time.
   - Decoding: forward max-product each hop with fixed-lag traceback L = 4 hops (~10.7 ms), plus a forward sum-product
     filter for P_voiced. Sparse beam (bins within J of observed candidates); deterministic tie-breaking (lowest
     index).
   - Outputs per hop: F0 (refined value of the winning candidate), P_voiced, periodicity p = 1 - d'(T), and confidence
     c = P_voiced * p * s, where s = exp(-max(0, |delta cents per hop| - 15)/50); 15 cents/hop is ~5,600 cents/s, above
     the slope of 7 Hz / +/-100-cent vibrato.
   - Control smoothing for the shift ratio: a one-pole smoother on log-F0 (tau = 5 ms) when c > 0.5; hold the last
     confident value when c < 0.2.

4. Detectors (one shared STFT at fs_a: N = 512 Hann (21 ms at 24 kHz), hop 64; Klapuri salience on N = 2048 with a
   256 hop)
   - Onset: L1 spectral flux on log(1 + 10|X|), half-wave rectified, z-normalised with a running mean/std over ~1 s.
     Causal peak test on frame n-1, using one hop of look-ahead:
     - f(n-1) >= f(n-2) and f(n-1) >= f(n);
     - f(n-1) >= mean(f[n-1-m*w .. n]) + delta, with w = 3, m = 3, delta ~ 1.0;
     - f(n-1) >= g(n-2), with g = max(f, alpha*g + (1-alpha)*f), alpha = 0.9.

     Refractory period 30 ms. On an onset: widen the HMM kernel, and notify the shifter (transient preservation or
     phase reset).
   - Voicing decision: voiced if P_voiced rises above 0.6 and stays so until it falls below 0.4 (hysteresis), and the
     level is above a silence gate of -30 dB relative to the running phrase peak (in the spirit of Praat's 0.03 silence
     threshold).
   - Sibilant, breath, fry: the rules in Q5 and Q7. Breath and fry decisions may lag by 30-80 ms because they drive
     modes and gains, not per-sample switching. While fry is flagged, the shift ratio is held and confidence is capped
     at 0.3.
   - Sparse-harmonic flag: F0 > 350 Hz, sent to the formant engine.
   - Whisper / unvoiced speech: sustained P_voiced < 0.1 with speech-level energy and non-flat (formant) spectra triggers
     a formant-only mode.
   - HNR proxy: 10*log10((1 - d')/d'), clipped to [-10, 40] dB, at the hop rate. A slow Boersma-style HNR (window of at
     least 6 periods) feeds metering.
   - Polyphony: P_poly as in Q8, with 200 ms hysteresis. When P_poly > 0.5, the engine switches to its polyphonic
     (non-pitch-synchronous) algorithm.

5. Latency budget (48 kHz)
   - Voice preset, F0min = 50 Hz: the 40 ms buffer is attributed to its centre (20 ms) + fixed lag 10.7 ms + one hop
     2.7 ms + decimator about 0.5-1 ms = about 34 ms.
   - Low-latency preset, F0min = 80 Hz: 12.5 + 10.7 + 2.7, about 26 ms; with L = 0, about 15 ms.
   - Run the SCE on the shifter's own look-ahead buffer so analysis and synthesis latency overlap. Report the total
     through setLatencySamples.

6. Verification tests (automated and deterministic; pass thresholds are first targets)

   | Test | Signals | Pass criteria (first targets) |
   |---|---|---|
   | T1 steady tones | F0 in {55, 65.4, 82.4, 110, 146.8, 220, 440, 880, 1760} Hz; waveforms: sine, band-limited sawtooth (1/m), odd-harmonic square, missing fundamental (harmonics 2-10), glottal-like source (-12 dB/oct) through /a/, /i/, /u/ formant filters; fs 44.1/48/96 kHz; levels -6/-30/-50 dBFS | After 50 ms settling: GPE (>50 cents) = 0 %; median error < 1 cent up to 880 Hz and < 3 cents at 1760 Hz; P_voiced > 0.95; c > 0.8 |
   | T2 octave traps | Boersma AM signal (1 + d sin 2 pi F t) sin 4 pi F t, d in {0.03, 0.05, 0.1, 0.2, 0.3}, F = 110 and 220 Hz; F1 trap: F0 = 300 Hz with a strong 2nd harmonic / F1 at 600 Hz | With octave cost 0.01, 2F expected for d below ~10 % and F above (record the switch point); no "too high" errors in the F1 trap |
   | T3 noise | White and pink noise at SNR {40, 20, 10, 5, 0} dB on T1 signals; pure white, pink and 4-10 kHz band-pass noise | Report GPE vs SNR; HNR_proxy within +/-2 dB of in-band SNR over 0-20 dB; on pure noise, P_voiced < 0.1 on > 99 % of hops and no F0 emitted with c > 0.2 |
   | T4 vibrato | 220 and 440 Hz; rate {4, 5.5, 7, 8} Hz; extent {+/-25, 50, 100, 200} cents | RMS error < 5 cents after delay compensation; depth loss < 5 %; zero octave errors |
   | T5 glides | Exponential sweeps 55 -> 1760 -> 55 Hz over {0.5, 1, 2} s (10, 5, 2.5 oct/s); 12-semitone portamento in 50 ms | Error < 25 cents after delay compensation; no octave jumps |
   | T6 note steps | +/-1, 5, 7, 12, 19 semitones, hard and with 5 ms crossfade | Settling < 15 ms; no transient octave flip; onset-gated widening confirmed |
   | T7 onsets | Synthetic plucks (0.3 s exponential decay) and clicks at known times; steady vibrato tone | Causal delay <= 6 ms; F-measure >= 0.98; no detections on the vibrato tone |
   | T8 sibilant / breath / voice | 4-10 kHz band-pass noise at -20 dB (sibilant-like); pink noise low-passed at 6 kHz, -40 dB, 300 ms (breath-like); T1 vowels | >= 95 % frame accuracy on synthetic; then a real annotated corpus |
   | T9 fry | Pulse trains at 30-70 Hz, jitter {2, 5, 10, 20} %, period doubling (alternate pulses at 50 % amplitude) | Fry flag within 50 ms; shift ratio held; at most 1 octave flip per second |
   | T10 polyphony | Dyads 220+277.2, 220+329.6, 220+440 Hz and triads of harmonic tones; single tones | P_poly > 0.7 for non-octave dyads and triads; < 0.2 for single tones; octave dyad documented as ambiguous |
   | T11 determinism | Host block sizes {1, 17, 64, 512, 4096}; repeated runs; transport reset | Bit-exact identical output |
   | T12 automation | F0-range preset changes during playback | No NaN/Inf; no discontinuity longer than one hop |
   | T13 CPU | SCE on one mono channel at 48 kHz, reference CPU | < 1 % of one core (measure) |

### Gaps
- Every detector threshold above (sibilant, breath, fry, polyphony, confidence slope) is a first guess. They must be
  tuned on real annotated singing and speech, ideally EGG-referenced singing like the LYRICS data used by Babacan et
  al.; corpus availability was not checked.
- The accuracy of the fixed-lag HMM against offline pYIN must be measured; no published reference was found.
- Several sources were reachable only as abstracts (Ruinskiy & Lavner, Kane et al., Jongman et al.). MPM, RAPT internals,
  CREPE and the librosa pyin defaults are from memory and unverified.

