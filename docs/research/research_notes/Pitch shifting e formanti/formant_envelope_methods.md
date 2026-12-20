# Spectral-envelope estimation, formant estimation, formant preservation and formant warping: technical notes for ZYGOTE PITCH (ZIPTA formant engine)

Scope: (a) estimate the spectral envelope reliably for voice and instruments, (b) preserve it while the pitch changes, (c) shift, scale or warp it independently of the pitch, (d) estimate F1-F4 (frequency, bandwidth, amplitude) with a confidence value and stable trajectories, inside a deterministic real-time C++20 / JUCE / VST3 engine.

Labels: **[ESTABLISHED]** textbook or standard result; **[PAPER: x]** claim taken from a specific paper; **[VENDOR DOC]** documentation of a tool or a standard; **[HYPOTHESIS]** my own engineering inference, untested; **[LORE]** common practice for which no primary source was found here.
How deeply each source was checked: "read" means I read the relevant text of the source in this session; "abstract-level" means I saw only the bibliographic record, abstract or a search snippet; "unverified" means I could not confirm the detail.
Notation: `ln` is the natural log and `log10` the decimal log; `fs` is the sample rate; `F0` the fundamental; `T0 = fs/F0` the pitch period in samples; an envelope `E(f)` is a linear magnitude and `L(f) = ln E(f)`.

---

## 1. LPC (all-pole) envelopes and LPC formant estimation: methods, stability, pre-processing, order, high-F0 failure, pole-to-formant conversion

### Takeaway
LPC is the cheapest way to get formant *parameters*: each pole gives a frequency, a bandwidth and an amplitude, and the all-pole fit hugs spectral peaks. It is only reliable when each formant bandwidth contains enough harmonics. At high F0 the harmonic line spectrum biases the autocorrelation: poles are pulled toward harmonics ("harmonic attraction") and bandwidths come out too narrow.
- **How to use it:** in a reduced analysis band (resample to about 2x the formant ceiling, order about 2x the number of formants), with pre-emphasis, a Gaussian-like window and a lag window. Or fit it to a pre-smoothed (true-envelope) spectrum.
- **What not to use it for:** a full-band 44.1/48 kHz envelope.

### Cited Findings

**Bibliographic anchors**
- [PAPER: Makhoul 1975, abstract-level] "Linear prediction: a tutorial review", *Proc. IEEE* 63(4):561-580, April 1975 (BBN).
  - The abstract gives a spectral interpretation of the normalized minimum prediction error.
  - Secondary summaries say the spectral-matching formulation can model selected portions of a spectrum (selective LP) and supports arbitrary spectral shaping and both continuous and discrete spectra.
  - The PDF I found is a scan without a text layer, so I could not check exact wording or equation numbers.
  - DOI 10.1109/PROC.1975.9792, as commonly cited (not re-resolved here).
  - Sources: [Scilit record](https://www.scilit.net/publications/e8f8ab45b4327ea3d842eec65a5af011), [DOI](https://doi.org/10.1109/PROC.1975.9792).
- [PAPER: El-Jaroudi & Makhoul 1991, abstract-level] "Discrete all-pole modeling", *IEEE Trans. Signal Processing* 39(2):411-423, 1991, DOI 10.1109/78.80824.
  - Fits an all-pole envelope when only a discrete set of spectral points (e.g. harmonics) is known.
  - Uses a discrete form of the Itakura-Saito measure and derives an autocorrelation-matching condition.
  - The iterative algorithm converges to a unique global minimum and extends to frequency-dependent weighting.
  - The ICASSP 1987 precursor is "Discrete all-pole modeling for voiced speech".
  - Sources: [metadata](https://manuscript.isc.ac/Inventory/49/1275677.htm), [DOI](https://doi.org/10.1109/78.80824), [dblp ICASSP'87](https://dblp.uni-trier.de/rec/conf/icassp/El-JaroudiM87.html).
- [PAPER: Tohkura, Itakura & Hashimoto 1978, abstract-level] "Spectral smoothing technique in PARCOR speech analysis-synthesis", *IEEE TASSP* 26(6):587-596.
  - Adds lag-window spectral smoothing to autocorrelation LPC.
  - The abstract lists bandwidth underestimation as one of the most serious formant-parameter errors, and the lag window removes it.
  - It also reduces the spectral sensitivity of PARCOR coefficients.
  - The exact window form was not read.
  - Source: [record](https://manuscript.isc.ac/Inventory/49/1091585.htm).

**Core equations** (all [ESTABLISHED]; Makhoul 1975 is the canonical reference, but I could not check its notation: [DOI](https://doi.org/10.1109/PROC.1975.9792))
```
Model:        x[n] ~ -sum_{j=1..p} a_j x[n-j] + G e[n];   A(z) = 1 + sum_{j=1..p} a_j z^-j;   H(z) = G / A(z)
Autocorr.:    x_w[n] = w[n] x[n], n = 0..N-1;   R[k] = sum_{n=k..N-1} x_w[n] x_w[n-k]   (biased estimate)
Normal eqs.:  sum_{j=1..p} a_j R[|i-j|] = -R[i],  i = 1..p        (Toeplitz)
Levinson-Durbin:
   E_0 = R[0]
   for i = 1..p:
      k_i      = -( R[i] + sum_{j=1..i-1} a_j^(i-1) R[i-j] ) / E_{i-1}
      a_i^(i)  = k_i
      a_j^(i)  = a_j^(i-1) + k_i * a_{i-j}^(i-1),   j = 1..i-1
      E_i      = (1 - k_i^2) * E_{i-1}
   G^2 = E_p   (prediction-error power; model magnitude |H(e^jw)| = sqrt(E_p) / |A(e^jw)|)
Burg (lattice, no data window needed at frame edges):
   f_0[n] = b_0[n] = x[n]
   k_m = -2 * sum_n f_{m-1}[n] b_{m-1}[n-1] / sum_n ( f_{m-1}[n]^2 + b_{m-1}[n-1]^2 )
   f_m[n] = f_{m-1}[n] + k_m b_{m-1}[n-1];   b_m[n] = b_{m-1}[n-1] + k_m f_{m-1}[n]
   (a^(m) from a^(m-1) and k_m with the same step-up recursion as Levinson)
Covariance:   phi(i,j) = sum_{n=p..N-1} x[n-i] x[n-j];   sum_j a_j phi(i,j) = -phi(i,0)   (symmetric; Cholesky)
```
- **Stability** [ESTABLISHED]:
  - Autocorrelation method: the biased autocorrelation of a windowed finite sequence gives a positive-definite Toeplitz matrix. Then |k_i| < 1 and A(z) is minimum-phase, i.e. a stable all-pole model.
  - Burg: |k_m| <= 1 always, by Cauchy-Schwarz (2|sum f b| <= sum(f^2 + b^2)).
  - Covariance method: no stability guarantee.
  - Praat's formant analysis uses Burg's algorithm, citing Childers (1978) and Press et al. (1992) [VENDOR DOC] — [Praat: Sound: To Formant (burg)](https://www.fon.hum.uva.nl/praat/manual/Sound__To_Formant__burg____.html).

**Pre-emphasis and windowing**
- [VENDOR DOC] Praat pre-emphasis is `x_i <- x_i - alpha * x_{i-1}` with `alpha = exp(-2*pi*F*dt)`. F is "the frequency F above which the spectral slope will increase by 6 dB/octave" (default 50 Hz) — [Praat: Pre-emphasize](https://www.fon.hum.uva.nl/praat/manual/Sound__Pre-emphasize__in-place____.html).
  - Computed here: alpha = 0.972 at 11 kHz, 0.981 at 16 kHz, 0.9929 at 44.1 kHz, 0.9935 at 48 kHz.
- [VENDOR DOC] Praat Burg analysis, step by step:
  - resamples to 2x the "formant ceiling", pre-emphasizes, applies a Gaussian-like window and uses LPC order = 2 x the number of formants;
  - the physical window is twice the "window length" setting; sidelobes are below -120 dB; -3 dB resolution is 1.298/window length (about 52 Hz at 25 ms);
  - it removes "formants" below 50 Hz and above (ceiling - 50 Hz) as LPC artefacts;
  - source: [Praat: Sound: To Formant (burg)](https://www.fon.hum.uva.nl/praat/manual/Sound__To_Formant__burg____.html).
- [PAPER: Schiel & Zitzelsberger 2018, read] Default settings of four open-source trackers — [LREC 2018](https://aclanthology.org/L18-1449.pdf):

  | Tracker | LPC order | Pre-emphasis | Window |
  |---|---|---|---|
  | ASSP | 18 | 0.96 | Blackman |
  | SNACK | 12 | 0.7 | cos^4 |
  | PRAAT | 10 | 50 Hz/oct | Gaussian |

  All use 25 ms windows with a 10 ms step.

**Lag windowing and bandwidth expansion**
- [VENDOR DOC] The G.729 lag window applies a 60 Hz bandwidth expansion to the autocorrelation and multiplies the zero lag by 1.0001 (white-noise correction) — [Intel IPP G.729 LagWindow doc](https://www.smcm.iqfr.csic.es/docs/intel/ipp/ipp_manual/IPPS/ipps_ch9/functn_LagWindow_G729.htm).
  - A patent describes the window as Gaussian, with f0 = 60 Hz and fs typically 8000 Hz — [US 8560329](https://patents.justia.com/patent/8560329).
  - Standard form [ESTABLISHED]: `w[k] = exp(-0.5 * (2*pi*f_lag*k/fs)^2)`. In frequency this is Gaussian smoothing of the power spectrum with standard deviation f_lag.
  - Computed here for 60 Hz at 8 kHz: w[1..10] = 0.99889, 0.99557, 0.99006, 0.98239, 0.97262, 0.96082, 0.94705, 0.93140, 0.91399, 0.89491.
- [PAPER: Kabal, abstract-level / search snippet] Lag windowing gives both bandwidth expansion and better conditioning of the LP equations, but experiments show the conditioning benefit is minimal — [Kabal report](https://mmsp.ece.mcgill.ca/Documents/Reports/2003/KabalR2003a.pdf). Which of Kabal's reports the snippet came from is unclear.
- [ESTABLISHED, derived from the pole-radius relation below] Scaling `a_k -> gamma^k a_k` moves every pole radially (`z_i -> gamma z_i`).
  - Each bandwidth grows by `dB = -(fs/pi) ln gamma`, so `gamma = exp(-pi*dB/fs)`.
  - Computed here: dB = 20 Hz needs gamma = 0.99432 at 11.025 kHz and 0.99869 at 48 kHz.

**Choice of order**
- Rules of thumb:
  - [LORE/teaching] Order = fs in kHz + 2: about one formant per 1000 Hz, two coefficients per formant, plus two "to account for the effects of higher formants and/or the glottal spectrum" — [MIT OCW 24.915 lecture 6](https://ocw.mit.edu/courses/24-915-linguistic-phonetics-fall-2015/78f61398c66588fb29664f345ce41262_MIT24_915F15_lec6.pdf).
  - [LORE/teaching] p = 4 + fs/1000. The glottal pulse spectrum (low-pass) and lip radiation (high-pass) are modelled by 1-2 extra complex pole pairs — [TAMU lecture](https://people.engr.tamu.edu/rgutier/lectures/sp/l7.pdf).
  - [PAPER: ICPhS 1979 p9.3_151, abstract-level, authors unverified] From Fs+2 to Fs+4, with Fs in kHz — [ICPhS 1979](https://www.coli.uni-saarland.de/Phonetics/icphs/ICPhS1979/p9.3_151.pdf).
  - [ESTABLISHED/textbook] For voice, the order should be about twice the number of formants, "perhaps a little larger" to model the shape away from the formants. For a sum of sinusoids it should be "significantly less than twice the number of sinusoids" — [JOS SASP: LP order selection](https://ccrma.stanford.edu/~jos/sasp/Linear_Prediction_Order_Selection.html).
- Where "one formant per kHz" comes from [ESTABLISHED, textbook acoustics]:
  - A uniform tube closed at the glottis and open at the lips resonates at `F_n = (2n-1) c / (4 L)`.
  - With L about 17.5 cm and c about 350 m/s this gives about 500, 1500, 2500 Hz, i.e. a spacing of `c/(2L)` = about 1 kHz.
  - So the band 0..fs/2 holds about fs/2000 formants, which need fs/1000 poles, plus 2-4 poles for glottal and radiation tilt.
  - Resonances scale reciprocally with vocal-tract length (Turner & Patterson, citing Flanagan 1972) — [Turner & Patterson 2003](https://www.pdn.cam.ac.uk/system/files/documents/TPjasj03.pdf).
- [VENDOR DOC] Praat ceilings:
  - 5500 Hz is the standard ceiling, about 5000 Hz suits an average adult male, and 8000 Hz a young child; "maximum number of formants" 5 is recommended.
  - A ceiling that is too high leaves too few low formants. Praat's example: [u] analysed with one formant near 500 Hz instead of two near 300 and 600 Hz.
  - Source: [Praat](https://www.fon.hum.uva.nl/praat/manual/Sound__To_Formant__burg____.html).
- [PAPER: Vallabha & Tuller 2002, abstract-level] "Systematic errors in the formant analysis of steady-state vowels", *Speech Communication* 38:141-160, DOI 10.1016/S0167-6393(01)00049-8 — [DOI](https://doi.org/10.1016/S0167-6393(01)00049-8).
  - Four error sources: F0-related quantization, wrong LP order, root-solving, and three-point parabolic interpolation.
  - Order errors vary between speakers and phonetic classes.
  - Root-solving is unreliable for low or closely spaced formants.
  - The paper proposes an optimal-order heuristic.
- [PAPER: Schiel & Zitzelsberger 2018, read] Tracker results are "biased considerably" when settings are not adjusted to the speaker's sex.
  - Praat with its default (female-tuned) settings over-estimated all three formants of male speakers by about 120 Hz on average.
  - SNACK sometimes tracked F4 in place of F3 for male speakers: a second error peak at about -1000 Hz.
  - Source: [LREC 2018](https://aclanthology.org/L18-1449.pdf).

**High F0**
- [PAPER: Shadle, Nam & Whalen 2016, abstract-level] "Comparing measurement errors for formants in synthetic and natural vowels", *JASA* 139(2):713-727 — [record](https://bvbvf1.bib-bvb.de/vufind/PrimoRecord/cdi_proquest_miscellaneous_1770868874); [PubMed record](https://buscaintegrada.ufrj.br/Record/pubmed-4752539).
  - Synthetic vowels with 5 F1 values x 9 F0 values.
  - Almost every automatic method except WLP-AME and reassigned spectrograms made large errors pulled toward the strongest harmonic.
  - In natural speech, F0 bias affected every automatic method, WLP-AME included.
- [PAPER: Röbel, Villavicencio & Rodet 2007, abstract-level] "On cepstral and all-pole based spectral envelope modeling with unknown model order", *Pattern Recognition Letters* 28(11):1343-1350, DOI 10.1016/j.patrec.2006.11.021.
  - With harmonic excitation, LP order selection is more critical and the LP model has systematic errors.
  - The paper proposes a two-step procedure (true envelope, then all-pole).
  - Sources: [dblp](https://dblp.dagstuhl.de/rec/journals/prl/RobelVR07.html), [DOI](https://doi.org/10.1016/j.patrec.2006.11.021).
- [PAPER: Villavicencio, Röbel & Rodet 2006, abstract-level] "Improving LPC spectral envelope extraction of voiced speech by true-envelope estimation", ICASSP 2006 (Toulouse), pp. I-869-872, DOI 10.1109/ICASSP.2006.1660159.
  - Band-limited interpolation of the observed spectrum with the true-envelope estimator, then an all-pole fit ("TE-LPC").
  - The authors report it "significantly increases the spectral flatness" for the low-order harmonics.
  - Sources: [HAL](https://hal.archives-ouvertes.fr/hal-01161354), [dblp](https://dblp.org/rec/conf/icassp/VillavicencioRR06.html).
- Why high F0 breaks LPC [ESTABLISHED reasoning; the canonical formal treatment is El-Jaroudi & Makhoul 1991, whose exact derivation I did not read — [DOI](https://doi.org/10.1109/78.80824)]:
  - For periodic excitation, the long-term autocorrelation is the vocal-tract autocorrelation repeated every T0 lags: `R_x[k] ~ sum_m R_h[k - m*T0]`.
  - When T0 shrinks (high F0), neighbouring replicas overlap within lags 0..p.
  - The normal equations then fit an aliased autocorrelation: poles drift toward harmonics and resonances are under-damped.

**Pole-to-formant conversion and pole selection**
- [ESTABLISHED] A pole `z = r*exp(j*theta)` maps to `F = theta*fs/(2*pi)`.
  - The 3-dB bandwidth satisfies `r = exp(-pi*B/fs)`, i.e. `B = -(fs/pi) ln r`. The relation is approximate and good when r is near 1 — [JOS: relating pole radius to bandwidth](https://ccrma.stanford.edu/~jos/filters05/Relating_Pole_Radius_Bandwidth.html); [JOS: resonator bandwidth](https://ccrma.stanford.edu/~jos/fp2/Resonator_Bandwidth_Terms_Pole.html).
- [ESTABLISHED] The formant amplitude is the model magnitude at the pole angle: `A_i(dB) = 20 log10( sqrt(E_p) / |A(e^{j theta_i})| )`. Its source is the Levinson output above — [Makhoul 1975](https://doi.org/10.1109/PROC.1975.9792).
- [VENDOR DOC] Praat:
  - discards candidates below 50 Hz and above ceiling - 50 Hz;
  - says that low or high "formants" are often artefacts fitting a spectral slope different from 6 dB/octave;
  - its tracker penalises wide poles with a bandwidth cost `B/F` instead of a hard threshold;
  - sources: [To Formant](https://www.fon.hum.uva.nl/praat/manual/Sound__To_Formant__burg____.html), [Formant: Track](https://www.fon.hum.uva.nl/praat/manual/Formant__Track___.html).

### Inferences
- [HYPOTHESIS] A full-band all-pole envelope at 48 kHz would need p of about 50-52.
  - It is badly conditioned and, at singing F0s, it fits individual harmonics; the JOS remark that sinusoids need an order well below 2x their count shows the danger.
  - So LPC should not be the envelope used for preservation. Reserve it for formant parameters in a 0..ceiling band. Either resample to 2x the ceiling, as Praat does, or use selective LP on the smoothed envelope's power spectrum over [0, ceiling].
- [HYPOTHESIS] Harmonic-attraction risk can be predicted per formant from the ratio `F0 / B_i`.
  - When F0 is several times larger than the bandwidth, fewer than about one harmonic falls inside the resonance and the pole is determined by one or two harmonic amplitudes.
  - This ratio makes a natural confidence input (§8).
- [HYPOTHESIS] Use double precision for Levinson and root-finding.
  - Clamp |k_i| <= 0.9999, apply the 1.0001 white-noise correction, and stop the recursion if E_i <= 0.
  - This keeps the output bounded and deterministic for pure tones and digital silence.
- [HYPOTHESIS] Because the ceiling must follow speaker size (LREC 2018 bias results; Praat's 5000/5500/8000 Hz guidance), choose the ceiling per signal from a long-term size estimate (§5, §8), not as a fixed constant.

### Gaps
- Makhoul 1975 is a scan without a text layer, so I could not confirm in the original wording the "LP fits peaks better than valleys" property, the selective-LP equations or the order recommendations. The property itself is [ESTABLISHED] lore of LP spectral matching.
- I did not read the exact El-Jaroudi & Makhoul DAP iteration, nor the Tohkura et al. lag-window shape and parameter values.
- The numerical error magnitudes in Vallabha & Tuller (2002) and Shadle et al. (2016) were not extracted (abstract-level only).
- I gathered no source tabulating typical formant bandwidths, so the bandwidth values in §8 tests are placeholders.
- The original WLP-AME reference (named in Shadle et al. 2016) was not verified.

---

## 2. Cepstral envelopes: real cepstrum and lifter versus F0, true envelope, discrete cepstrum, harmonic-aware and multi-resolution envelopes

### Takeaway
- **Plain liftered cepstrum:** a linear low-pass smoothing of the log spectrum. It lands between harmonic peaks and inter-harmonic valleys, and its level depends on the window and noise. The lifter must stay below the pitch rahmonic at T0.
- **True envelope (TE):** alternates cepstral smoothing with `max(original, smoothed)`. It converges to a smooth curve that rests on the harmonic peaks. Its order rule is set by the harmonic sampling: O <= fs/(2 F0). IRCAM chose it for envelope-preserving phase-vocoder (PV) pitch shifting, and its main cost is the iterations.
- **Regularized discrete cepstrum:** a closed-form, deterministic alternative when reliable harmonic peaks are available. With Tikhonov regularization and a Bark axis it gave HNM resynthesis that listeners could not tell from the original.

### Cited Findings

**Real cepstrum and liftering**
- [ESTABLISHED/textbook] JOS recipe:
  - 40 ms Hamming frame; Nfft = 4 x frame length; real cepstrum = real part of IFFT(ln|X|).
  - Zero-phase rectangular lifter of length `nw = 2*round(fs/F0) - 4` (made odd), i.e. "almost 1 period left and right"; then FFT back.
  - A Hann lifter of the same length makes "the spectral envelope ... smoother".
  - Source: [JOS SASP: spectral envelope by cepstral windowing](https://ccrma.stanford.edu/~jos/sasp/Spectral_Envelope_Cepstral_Windowing.html).
```
c[n]  = (1/N) sum_k ln|X[k]| exp(+j 2 pi k n / N)          (real cepstrum)
L[k]  = sum_n l[n] c[n] exp(-j 2 pi k n / N)                (l[n] = 1 for |n| <= n_c, else 0; or a tapered window)
plain cepstral smoothing:   n_c < T0 = fs/F0      (JOS: n_c ~ T0 - 2)
```

**True envelope (Imai & Abe; Röbel & Rodet)**
- [PAPER: Imai & Abe 1979, abstract-level]
  - Bibliography: "Spectral envelope extraction by improved cepstral method", Trans. IECE (A) J62-A, 1979. A patent gives pp. 217-223 and a Crossref record gives first page 10; the sources conflict, so the page numbers are unverified.
  - A patent describes Imai's method as needing "a great number of operations" — [US 4914749](https://patents.google.com/patent/US4914749).
  - A later speech paper names the real-cepstrum method of Imai & Abe 1979 / Röbel & Rodet 2005 "true envelope estimation" — [ACL O09-6002](https://aclanthology.org/O09-6002.pdf).
- [PAPER: Röbel & Rodet 2005, abstract-level; full text not readable in this session] "Efficient spectral envelope estimation and its application to pitch shifting and envelope preservation", DAFx-05, Madrid, 20-22 Sept 2005 — [DAFx archive](https://dafx.de/paper-archive/details/EDSTSaO17Gd_0LV03iwDfw), [Typeset record](https://typeset.io/papers/efficient-spectral-envelope-estimation-and-its-application-30w5wf4s19).
  - The authors pick the cepstrum-based iterative true-envelope estimator as the most promising of existing approaches.
  - They replace the rectangular lifter with a Hamming window to reduce ringing.
  - They derive the order from the maximum F0, which makes order selection "semi-automatic".
  - They identify the main problems of envelope-preserving PV pitch shifting and propose "a simple" solution; the specifics are unverified (§3 Gaps).
- [PAPER: Röbel & Rodet 2005 ICMC, snippet-level] "Real time signal transposition with envelope preservation in the phase vocoder" — [HAL](https://hal.archives-ouvertes.fr/hal-01161347).
  - The TE update is a max over the previous target and the previous cepstral envelope.
  - Cepstral order constraint: `P_c <= R/(2*dF)`, with R the sample rate and dF the frequency spacing of the spectral samples, i.e. F0 for harmonic spectra.
  - **Conflict:** the run-time reduction from the efficiency measures is quoted as about 2-9x in a summary of the ICMC paper and about 2.5-11x in a summary of the DAFx paper.
- [VENDOR DOC, snippet-level; the page could not be fetched (expired TLS certificate)] IRCAM AudioSculpt "True Envelope" documentation — [AudioSculpt doc](https://support.ircam.fr/docs/AudioSculpt/3.0/co/True%20Envelope.html).
  - The default maximum F0 is 1000 Hz.
  - For polyphonic sounds, choose the F0 of the highest pitch.
  - A snippet gives the command-line order bound as "below SR/(F0 Max x 0.5)". This is probably garbled; compare the ICMC constraint above.
- [PAPER: Al-Radhi thesis, secondary, read] A thesis restates the TE iteration as `M_i(k) = max(S(k), C_{i-1}(k))` with C the cepstrally smoothed spectrum — [arXiv 2101.10278](https://arxiv.org/pdf/2101.10278).
  - The same thesis uses CheapTrick with a 60-order mel-generalized cepstrum and alpha = 0.58 at 16 kHz.
  - That alpha matches the Smith & Abel Bark formula value of 0.576 computed in §5.
- The iteration as I state it [ESTABLISHED in structure, from the sources above; the stopping threshold value is unverified]:
```
A_0(k) = ln|X(k)|,  V_0(k) = -inf
repeat i = 1, 2, ...
   A_i(k) = max( A_{i-1}(k), V_{i-1}(k) )
   V_i    = Cepstral_Smooth_O( A_i )        (order O, Hamming-tapered lifter)
until  max_k ( A_0(k) - V_i(k) ) <= Delta   (Delta in dB; the value used by Röbel & Rodet is unverified)
TE order:   O <= fs / (2 F0)     (harmonic sampling at spacing F0: "Nyquist" in the quefrency domain)
```

**Discrete cepstrum (Galas & Rodet 1990; Cappé, Laroche & Moulines 1995; Cappé & Moulines 1996)**
- [PAPER: Cappé, Laroche & Moulines 1995, read] "Regularized estimation of cepstrum envelope from discrete frequency points" (ENST; venue unverified) — [PDF](https://www.di.ens.fr/olivier.cappe/Publications/Self-archive/rdc_mo95.pdf); [portal](https://researchportal.ip-paris.fr/en/publications/regularized-estimation-of-cepstrum-envelope-from-discrete-frequen/). Exact formulations:
```
A_c(f) = c_0 + 2 sum_{i=1..p} c_i cos(2 pi f i)                    (dB, f normalized, harmonics f_k with amplitudes a_k)
eps    = sum_{k=1..L} w_k | 20 log10 a_k - A_c(f_k) |^2 = (a - M c)^T W (a - M c)
M[k,:] = [1, 2cos(2 pi f_k), 2cos(2 pi f_k 2), ..., 2cos(2 pi f_k p)]
c      = (M^T W M)^-1 M^T W a                                       (needs p < L)
eps_r  = eps + lambda * integral_{-1/2}^{1/2} ( dA_c/df )^2 df = eps + lambda c^T R c,
R      = 8 pi^2 diag(0, 1^2, 2^2, ..., p^2)
c      = (M^T W M + lambda R)^-1 M^T W a                            (lambda ~ 1e-4; their figures use 5e-4)
warped axis: replace f_k by G(f_k) (Bark)
```
  - Ill-conditioning arises with broad regions that contain no points, with close points of very different magnitude, or when p approaches L.
  - Their example went from a condition number of about 1e5 (p = 27) to about 60 after regularization.
  - Galas & Rodet's remedy (clustering extra points) breaks down when broad regions contain no points.
  - With a Bark axis the unregularized method was ill-conditioned "almost systematically"; the regularized one worked.
  - Test: male voice, F0 95-100 Hz, 8 kHz, about 40 harmonics per frame, 17 coefficients. Modelling-error std was 3-4 dB for all harmonics on a linear axis; the Bark axis was better at low frequencies and slightly worse at high ones.
  - HNM resynthesis with Bark-axis amplitudes was "indistinguishable from the original"; linear-axis amplitudes slightly lost "presence".
  - The method was "much more robust for pitch-scale modifications" than autoregressive, piecewise-linear or standard discrete-cepstrum envelopes.
- [PAPER: Galas & Rodet 1990, bibliographic data from the citing paper] "An improved cepstral method for deconvolution of source-filter systems with discrete spectra: application to musical sounds", Proc. ICMC Glasgow, pp. 82-84.
  - Sources: [Cappé et al. 1995 reference list](https://www.di.ens.fr/olivier.cappe/Publications/Self-archive/rdc_mo95.pdf); [code citation](https://code.soundsoftware.ac.uk/hg/adaptinstrspec/raw-annotate/tip/functions/dceps.m).
- [PAPER: Cappé & Moulines 1996, abstract-level] "Regularization techniques for discrete cepstrum estimation", *IEEE SPL* 3(4):100-102, DOI 10.1109/97.489060.
  - Modifies the regularization criterion to include prior knowledge of the envelope's spectral tilt, guaranteeing a well-behaved envelope without extra cost.
  - Sources: [portal](https://researchportal.ip-paris.fr/en/publications/regularization-techniques-for-discrete-cepstrum-estimation/), [DOI](https://doi.org/10.1109/97.489060).
- [PAPER: Cappé et al. 1995, read] McAulay & Quatieri's approach linearly interpolates the harmonic points and then cepstrum-models the result. It is accurate only with enough cepstral coefficients — [PDF](https://www.di.ens.fr/olivier.cappe/Publications/Self-archive/rdc_mo95.pdf).

**F0-adaptive / harmonic-aware estimators**
- [PAPER: Morise 2015, abstract-level] "CheapTrick, a spectral envelope estimator for high-quality speech synthesis", *Speech Communication* 67:1-7 — [researchr](https://researchr.org/publication/Morise15).
  - Three steps: F0-adaptive Hann window, smoothing of the power spectrum, spectral recovery in the quefrency domain — [secondary: arXiv 2101.10278](https://arxiv.org/pdf/2101.10278).
  - The IEICE follow-up reports it beats two modern estimators for robustness to additive noise and to F0 errors — [IEICE 2015](https://www.jstage.jst.go.jp/article/transinf/E98.D/7/E98.D_2015EDL8015/_article/-char/en).
- [PAPER: Röbel, Villavicencio & Rodet 2007, abstract-level] TE "offers the ability to estimate the optimal cepstral order". In real signals the envelope is not regularly sampled, which creates an order-selection problem — [dblp](https://dblp.dagstuhl.de/rec/journals/prl/RobelVR07.html).

### Inferences
- [ESTABLISHED, derivation] Why the plain cepstral envelope follows the mean:
  - Liftering is a linear convolution of `ln|X|` with the lifter's transform, a smoothing kernel. The output is a local weighted average of peaks and valleys and therefore lies below the harmonic peaks.
  - Its level depends on valley depth, which in turn depends on window sidelobes, noise and aperiodicity.
  - TE removes the valley contribution: the max step replaces every value below the current envelope with the envelope, so the fixed point is (approximately) the smoothest order-O curve that does not fall below any spectral peak.
- [HYPOTHESIS, derivation from the two constraints above] Plain cepstrum and TE have different order ceilings.
  - Plain cepstrum must exclude the rahmonic at quefrency T0, so n_c < T0.
  - TE must be uniquely determined by samples spaced F0 apart, so O <= T0/2.
  - Computed values of `O = fs/(2 F0)`:

  | F0 (Hz) | 80 | 100 | 150 | 200 | 300 | 440 | 660 | 1000 |
  |---|---|---|---|---|---|---|---|---|
  | O at 48 kHz | 300 | 240 | 160 | 120 | 80 | 54.5 | 36.4 | 24 |
  | O at 44.1 kHz | 276 | 220 | 147 | 110 | 73.5 | 50 | 33.4 | 22 |
- [ESTABLISHED, math] In every preservation formula of §3, the gain is a difference of two values of the *same* frame's log-envelope at two frequencies.
  - Any frequency-independent bias of the estimator cancels: TE sits a few dB above the mean level of noise, and the plain cepstrum sits below the peaks.
  - Only frequency-dependent errors matter: residual harmonic ripple, smeared peaks, wrong tilt.
- [HYPOTHESIS] TE warm start:
  - The max step makes A_i non-decreasing, so starting from an envelope that is too high can never come down.
  - A warm start from the previous frame must therefore begin *below* it, e.g. `A_1 = max(A_0, V_prev - 6 dB)`.
  - Apply it only when frame energy and F0 are stable.
- [HYPOTHESIS] Cost reduction without changing the fixed point:
  - The TE needs only quefrencies <= O (O <= 300 at 48 kHz), while the PV FFT may be 2048-4096 points.
  - Max-pool `ln|X|` onto a coarser grid of M/2+1 bins (M >= 4*O_max) before iterating. Max-pooling preserves peaks, which is consistent with the TE objective.
  - Each iteration then costs two M-point real FFTs instead of two N-point ones.
- [HYPOTHESIS] Multi-resolution envelope:
  - Compute a fine TE with O_fine = kappa*fs/(2 F0) and a coarse one with O_coarse = fs/(2*1000 Hz) (24 at 48 kHz; the AudioSculpt default max F0).
  - Blend in the log domain by envelope confidence.
  - Use the coarse envelope alone for unvoiced, polyphonic or low-confidence frames.
- [HYPOTHESIS] The regularized discrete cepstrum is the natural *harmonic-aware*, non-iterative estimator.
  - Cost per frame: about L*(p+1) cosines plus a (p+1)^2 Cholesky solve (p <= about 60).
  - It is deterministic and cheap, but needs a trustworthy F0 and harmonic peak picking, so it suits monophonic voiced frames only.

### Gaps
- I could not read the full text of Röbel & Rodet 2005 (DAFx and ICMC). Still unverified:
  - the dB value of the TE stopping threshold;
  - the exact acceleration scheme and its parameters;
  - typical iteration counts and absolute CPU costs;
  - the specific "main problems" and the "simple solution";
  - which speedup range (2-9x or 2.5-11x) is correct.
- I did not see Imai & Abe's original formulation, and its page numbers conflict.
- CheapTrick's exact window lengths and lifter constants were not verified.
- I found no head-to-head published accuracy comparison of TE, plain cepstrum and LPC across F0 (see §7).

---

## 3. Envelope preservation in phase-vocoder pitch shifting: divide by the source envelope, multiply by the target, regularize

### Takeaway
After transposition, correct each frame with a smooth spectral gain: the target envelope divided by the source envelope that the transposition carried to that frequency.
- Compute both from the input frame's envelope, evaluated at warped frequencies. No second analysis of the processed signal is needed.
- Regularize with an envelope floor, a soft fade near the floor, gain limits and temporal smoothing.
- On unvoiced, polyphonic or low-confidence frames, use a lower-order (coarser) envelope rather than switching the correction off.

### Cited Findings
- [PAPER: Röbel & Rodet 2005 DAFx, abstract-level] The paper's application is pitch shifting in a PV while keeping the spectral envelope intact. It identifies the main problems of envelope preservation in that setting and offers a simple fix (specifics unverified) — [DAFx archive](https://dafx.de/paper-archive/details/EDSTSaO17Gd_0LV03iwDfw).
- [PAPER: Röbel & Rodet 2005 ICMC, snippet-level] Shows real-time transposition with envelope preservation in the PV, using the TE estimator with the order constraint `P_c <= fs/(2 dF)` — [HAL](https://hal.archives-ouvertes.fr/hal-01161347).
- [PAPER: Cappé et al. 1995, read] A continuous envelope is needed for pitch-scale modification "because the amplitudes of the modified harmonics must be extrapolated from the knowledge of the original harmonic amplitudes" — [PDF](https://www.di.ens.fr/olivier.cappe/Publications/Self-archive/rdc_mo95.pdf).
- [PAPER: Laroche & Dolson 1999 WASPAA, read] — [PDF](https://www.ee.columbia.edu/~dpwe/papers/LaroD99-pvoc.pdf)
  - Peak-based PV pitch shifting: detect STFT peaks, translate each peak's region of bins while preserving the relative amplitudes and phases of the bins around it.
  - Rotate the peak phase by `dw * R` (dw = frequency shift, R = hop) for frame-to-frame coherence; no phase unwrapping is needed.
  - The simplest variant works with 50% overlap; the more flexible one needs 75%.
  - The paper does not discuss envelope or formant preservation: the words "envelope" and "formant" do not occur in the machine-extracted text.
- [VENDOR DOC, snippet-level] For polyphonic sounds, AudioSculpt sets the TE order from the highest pitch present — [AudioSculpt doc](https://support.ircam.fr/docs/AudioSculpt/3.0/co/True%20Envelope.html).
- [VENDOR DOC: patent, not reviewed] A patent titled "Frequency-domain spectral envelope estimation for monophonic and polyphonic signals" exists — [US5870704A](https://patents.google.com/patent/US5870704A/en).
  - Phase-vocoder pitch-shifting patents also exist — [US6549884B1](https://patents.google.com/patent/US6549884).
  - Their legal status and claims were not checked.

### Inferences
- [ESTABLISHED, derivation] Exact preservation and warping formulas for the two common PV architectures:
```
L_x(f) = ln E_x(f): input-frame envelope (TE, §2);  beta = 2^(P/12) pitch ratio;  gamma = 2^(Phi/12) formant ratio
Target envelope: L_t(f) = L_x( W^-1(f) ),  linear warp W(f) = gamma*f  ->  L_t(f) = L_x(f/gamma)

(A) Frequency-domain transposition (bin/peak moved f -> beta*f, e.g. Laroche-Dolson peak shifting):
      ln G(f_o) = L_t(f_o) - L_x(f_o/beta) = L_x(f_o/gamma) - L_x(f_o/beta)     (apply at the destination bin f_o)
(B) PV time-stretch by beta, then resampling by 1/beta (a component at f ends up at beta*f):
      ln G(f)   = L_t(beta*f) - L_x(f)     = L_x(beta*f/gamma) - L_x(f)         (apply in the PV before resampling)
Equivalent "whitening" form:  Z = T_beta{ X / E_x } * E_t
Special cases:  gamma = 1 -> full preservation;  gamma = beta -> G = 1 (formants move with pitch);  beta = 1 -> pure formant shift
```
- [HYPOTHESIS] A single generalized control covers all cases: `gamma = beta^m * 2^(Phi/12)`.
  - m in [0,1] is "formant follows pitch" (0 = preserve, 1 = move with pitch).
  - Phi is an independent formant shift in semitones.
- [HYPOTHESIS] Regularization recipe (all constants are starting points to tune by measurement):
```
1) envelope floor:  L_x(f) <- max( L_x(f), L_floor ),  L_floor = max_f L_x(f) - D_floor   (D_floor ~ 70-90 dB) or a tracked noise floor
2) soft fade:       s(f) = clamp( (L_x(f_src) - L_floor) / D_s, 0, 1 );  ln G <- s(f) * ln G     (D_s ~ 10 dB)
3) gain clamp:      ln G <- clamp( ln G, -g_max, +g_max )         (g_max ~ 18-24 dB = 2.07-2.76 nepers)
4) time smoothing:  cepstral coefficients c_t = c_{t-1} + a*(c_hat_t - c_{t-1}),  a = 1 - exp(-H/(tau*fs)), tau ~ 5-10 ms
                    plus a per-hop slew limit |ln G_t(f) - ln G_{t-1}(f)| <= d_max; smooth beta and gamma per sample/frame
5) out of band:     if a source frequency f/gamma or f/beta exceeds fs/2, hold L_x(fs/2) (or extrapolate with a fixed negative slope)
6) low confidence:  replace L_x by the coarse envelope (O_coarse) instead of forcing G -> 1 (G = 1 would let formants move with pitch)
```
- [HYPOTHESIS] Evaluating off-grid frequencies:
  - L_x(f/beta) and L_x(f/gamma) fall between FFT bins.
  - Linear interpolation of the dense log-envelope is enough, because the envelope is smooth at bin scale.
  - Direct evaluation of the cepstral series `c_0 + 2 sum c_n cos(2 pi n f/fs)` is exact but costs O(O) per bin (about 2.5e5 cosines per frame at O = 240, N = 2048), so use it only for verification.
- [HYPOTHESIS] Why reuse the input envelope instead of estimating the output's:
  - It halves analysis cost (one TE per analysis frame) and is deterministic.
  - It does not feed PV artefacts (phasiness, smearing) back into the correction.
  - It does not need an order matched to the new F0 (beta*F0).
  - The price: in architecture (B), analysis and synthesis frames are not aligned one to one, so interpolate the envelope (cepstral coefficients) to the synthesis frame times.
- [HYPOTHESIS] Unvoiced frames:
  - Noise is transposed too and needs the same correction, otherwise sibilants change colour.
  - With no F0, use the fixed coarse order.
  - The constant level bias of TE on noise (it rides on random peaks) cancels in ln G (§2).
- [HYPOTHESIS] Polyphonic material:
  - There is no single F0, so use the order from the highest plausible F0 (AudioSculpt guidance).
  - The correction then restores the broad timbre (tilt, formant regions) but not narrow resonances.
  - This is the right trade-off for "Caso F" (polyphonic mix), because a high-order envelope on a mixture would imprint harmonic fine structure.
- [HYPOTHESIS] Downward shifts leave the band (beta*fs/2, fs/2] empty, which dulls the sound.
  - Envelope preservation cannot restore missing content there.
  - One option is a separate envelope-shaped noise or band-replication generator; this is out of scope for this note.

### Gaps
- The specific problems and the fix published by Röbel & Rodet 2005 could not be confirmed.
- I found no published numerical comparison of "reuse input envelope" versus "re-estimate on output".
- I found no published regularization constants (floors, gain limits) for envelope-ratio correction. All values above are hypotheses to tune by measurement (§8 tests).
- The patents above were not reviewed. If ZYGOTE PITCH is commercial, check them for originality and freedom-to-operate.

---

## 4. Time-domain formant-corrected shifting: Bristow-Johnson 1995, why PSOLA preserves formants, LPC residual shifting

### Takeaway
- **PSOLA-type grain repositioning** preserves the envelope implicitly: each pitch-synchronous grain of about two periods carries a locally smoothed spectrum that is re-sampled at the new harmonic spacing.
- **Resampling-based shifters** move formants with F0.
- **Bristow-Johnson (JAES 1995)** analysed such a time-domain formant-corrected method against commercial envelope-shifting methods.
- **LPC residual shifting** separates source and filter explicitly, but inherits the LPC envelope errors (§1). Those errors leak formant structure into the residual, where it gets shifted along with the pitch.

### Cited Findings
- [PAPER: Bristow-Johnson 1995, abstract-level; full text paywalled] — [AES E-Library (journal)](https://aes.org/publications/elibrary-page/?id=7947); [AES JAES forum record](https://secure.aes.org/forum/pubs/journal/?elib=7947); [AES convention record](https://aes2.org/publications/elibrary-page/?id=6514)
  - Bibliography: "A detailed analysis of a time-domain formant-corrected pitch-shifting algorithm", *JAES* 43(5):340-352, May 1995 (Fostex R&D, Hanover NH).
  - The abstract describes a functional and analytical comparison between this method and most commercial methods, which shift the spectral envelope with F0. The method attempts to preserve the envelope, like frequency-domain methods.
  - A version is also listed as AES 95th Convention preprint 3718 (October 1993).
- [PAPER: Moulines & Charpentier 1990, abstract-level] "Pitch-synchronous waveform processing techniques for text-to-speech synthesis using diphones", *Speech Communication* 9(5-6):453-467 — [portal](https://researchportal.ip-paris.fr/en/publications/pitch-synchronous-waveform-processing-techniques-for-text-to-spee/); [Praat reference](https://www.fon.hum.uva.nl/praat/manual/Moulines___Charpentier__1990_.html).
  - It sets out PSOLA as one framework for prosody modification and waveform concatenation and discusses the distortions these algorithms introduce.
  - A paper with the same title appeared at Eurospeech 1989.
- [PAPER: Röbel, Villavicencio & Rodet 2007, abstract-level] The LP model has systematic errors under harmonic excitation, which is the root cause of residual leakage — [dblp](https://dblp.dagstuhl.de/rec/journals/prl/RobelVR07.html).

### Inferences
- [ESTABLISHED theory; the PSOLA source above covers it at framework level, not checked in detail]
  - Overlap-adding grains `g_m[n] = w[n - t_m] x[n]` (window about 2*T0) at new spacing T0' = T0/beta gives output harmonics at beta*F0.
  - Their amplitudes are samples of the grain spectrum `|X * W|(f)`.
  - The window spectrum's main lobe spans about one harmonic spacing, so `X * W` approximates the envelope. The formants stay where they were while the harmonic comb moves.
- [HYPOTHESIS/LORE] Typical PSOLA artefacts:
  - Large upward shifts make grains overlap heavily; residual harmonic ripple in the grain spectrum gives roughness or "reverb".
  - Large downward shifts (beta < 0.5) leave gaps between grains, giving buzz and amplitude modulation.
  - High F0: the vocal-tract impulse response is longer than the grain, so truncation broadens formant bandwidths.
  - Pitch-mark (GCI) errors cause jitter.
  - Unvoiced segments need separate handling, e.g. no repositioning or randomized grains.
- [HYPOTHESIS] Typical artefacts of LPC residual shifting (excitation `e = A(z)x` shifted, then refiltered by `1/A(z)` or a warped `1/A'(z)`):
  - High-F0 harmonic attraction leaves formant peaks in the residual, which then move with the pitch.
  - Zeros (nasals, side branches) cannot be modelled and stay in the residual.
  - Frame-wise filter switching causes discontinuities unless coefficients are interpolated in a stable domain (reflection coefficients or line spectral frequencies).
  - Resampling the residual also rescales the glottal-pulse shape.
- [HYPOTHESIS] For ZYGOTE PITCH, a PSOLA-like path is attractive as a low-latency monophonic-voice mode.
  - It needs reliable pitch marks and degrades on polyphony.
  - The frequency-domain TE path (§3) should be the general engine.

### Gaps
- The Bristow-Johnson paper's content is not accessible: grain window, pitch-marking method and the analytical results comparing envelope behaviour.
- I found no primary source quantifying PSOLA or residual-shifting formant errors versus shift ratio.

---

## 5. Formant shifting and frequency warping: linear, bilinear, piecewise-linear; VTLN; perceptual scales; reference formant data

### Takeaway
Formant shifting is a warp W of the envelope's frequency axis, applied independently of the pitch transposition.
- **Linear scaling** `L_t(f) = L_x(f/gamma)` is the physical model of vocal-tract length change. Turner & Patterson found that scale is the dominant source of vowel variability in Peterson & Barney's data and that the scaling is uniform to a good approximation.
- **First-order all-pass (bilinear) warp** keeps 0 and Nyquist fixed and is exactly invertible. Its low-frequency scaling is (1+rho)/(1-rho).
- **Piecewise-linear VTLN-style warp** keeps the band edge in place.
- **Mel, Bark and ERB** are perceptual scales: use them for control mapping and fitting, not as anatomy.

### Cited Findings
- [PAPER: Lee & Rose 1998, abstract-level] "A frequency warping approach to speaker normalization", *IEEE Trans. Speech Audio Proc.* 6(1):49-60 — [dblp](https://dblp.dagstuhl.de/rec/journals/taslp/LeeR98.html); [MIT thesis](https://dspace.mit.edu/handle/1721.1/39062).
  - Efficient maximum-likelihood estimation of a *linear* warping factor, applied by modifying the mel filterbank.
  - About 20% word-error-rate reduction on telephone digits.
- [PAPER: Eide & Gish 1996, abstract-level] "A parametric approach to vocal tract length normalization", ICASSP 1996 (Atlanta), vol. 1, p. 346 (BBN) — [record](https://manuscript.isc.ac/Inventory/49/302302.htm); [Typeset](https://typeset.io/papers/a-parametric-approach-to-vocal-tract-length-normalization-37pab89mpr).
  - Later papers describe it as formant-based: the warp factor is derived from formant estimates.
  - The exact warp function and statistic are unverified.
- [PAPER: Smith & Abel 1999, read] "The Bark and ERB bilinear transforms", *IEEE Trans. Speech Audio Proc.* — [CCRMA PDF](https://ccrma.stanford.edu/~jos/bbt/bbt.pdf); [HTML](https://ccrma.stanford.edu/~jos/bbt/); [IEEE](https://ieeexplore.ieee.org/document/799695). Volume and pages were not re-verified (commonly cited as 7(6):697-708).
  - The conformal map is `z = A_rho(zeta) = (zeta + rho)/(1 + zeta*rho)`, and the inverse of A_rho is A_-rho. The warped frequency is `a(w) = angle{A_-rho(e^{jw})}` (Eqs. 1, 5).
  - Optimal Bark coefficient (fs in kHz): `rho = 1.0674 * sqrt( (2/pi) * atan(0.06583*fs) ) - 0.1916` (Eq. 26).
  - Relative-bandwidth-error variant: `rho = 1.0480*sqrt((2/pi)atan(0.07212 fs)) - 0.1957` (Eq. 27).
  - ERB: `rho = 0.7446*sqrt((2/pi)atan(0.1418 fs)) + 0.03237` (Eq. 30), and `0.7164*sqrt((2/pi)atan(0.09669 fs)) + 0.08667` (Eq. 31).
  - `ERB(f) = 0.108 f + 24.7` (Eq. 28) and `ERBS(f) = 21.4 log10(0.00437 f + 1)` (Eq. 29).
  - The ERB fit is noticeably less accurate than the Bark fit (the abstract says the error is 2-3x larger).
- [PAPER: Cappé et al. 1995, read] A warped (Bark) frequency axis in envelope fitting enlarges the low-frequency region. A good low-frequency fit was "necessary to preserve the voice presence" — [PDF](https://www.di.ens.fr/olivier.cappe/Publications/Self-archive/rdc_mo95.pdf).
- [PAPER: Turner & Patterson 2003, read] "An analysis of the size information in classical formant data: Peterson and Barney (1952) revisited", Trans. Tech. Comm. Psychol. Physiol. Acoust., ASJ, vol. 33 — [PDF](https://www.pdn.cam.ac.uk/system/files/documents/TPjasj03.pdf).
  - Vowel clusters elongate along lines through the origin of formant space: the scaling hypothesis is "8 powers of ten more likely" than a uniform-orientation model.
  - In a scale-normalized space the cluster lengths along the scale axis are 0.29 +/- 0.04, "indicating that scaling is uniform to a good approximation".
  - Classification: 84% with f1/f2/f3, 79% with the two angle coordinates only, 86% with scale added. PB listeners scored 91%.
- [VENDOR DOC] Peterson & Barney 1952: 10 American-English vowels in /hVd/, 76 speakers (33 men, 28 women, 15 children), each vowel twice; F0 and F1-F3 measured.
  - Praat can generate the full table ("Create formant table (Peterson & Barney 1952)") — [Praat](https://www.fon.hum.uva.nl/praat/manual/Create_formant_table__Peterson___Barney_1952_.html).
- [PAPER: Peterson & Barney 1952 via Cook 1999, secondary] "Nominal male" F1/F2/F3 values (Hz) — [Princeton CS325 page](https://www.cs.princeton.edu/courses/archive/spr99/cs325/formants.html):

  | Vowel | Word | F1 | F2 | F3 |
  |---|---|---|---|---|
  | /i/ | beet | 270 | 2290 | 3010 |
  | /I/ | bit | 390 | 1990 | 2550 |
  | /e/ | bet | 530 | 1840 | 2480 |
  | /ae/ | bat | 660 | 1720 | 2410 |
  | /a/ | father | 730 | 1090 | 2440 |
  | /aw/ | bought | 570 | 840 | 2410 |
  | /U/ | book | 440 | 1020 | 2240 |
  | /u/ | boot | 300 | 870 | 2240 |
  | /L/ | but | 640 | 1190 | 2390 |
  | /r/ | bird | 490 | 1350 | 1690 |
- [PAPER: secondary table citing PB 1952] PB /ɑ/ F1 is 850 Hz for women and 730 Hz for men, a ratio of about 1.16 — [PMC table](https://pmc.ncbi.nlm.nih.gov/articles/PMC2677316/table/t3).
- [PAPER: Hillenbrand, Getty, Clark & Wheeler 1995, abstract-level] "Acoustic characteristics of American English vowels", *JASA* 97(5):3099-3111.
  - 45 men, 48 women, 46 children; /hVd/ syllables.
  - The vowels were more poorly separated than in the PB data.
  - Raw data are public: [GitHub](https://github.com/santiagobarreda/hillenbrand_et_al_1995); [phonTools h95](https://search.r-project.org/CRAN/refmans/phonTools/html/h95.html).
- [VENDOR DOC] Praat's ceiling recommendation scales the same way: 5000 Hz for male, 5500 Hz standard, 8000 Hz for a young child — [Praat](https://www.fon.hum.uva.nl/praat/manual/Sound__To_Formant__burg____.html).

### Inferences
- [ESTABLISHED, derivation from Smith & Abel Eqs. 1 and 5] All-pass warp in closed form:
```
a(w)   = w + 2 atan( rho sin w / (1 - rho cos w) )          (w in rad/sample; a(0) = 0, a(pi) = pi)
a'(0)  = (1 + rho)/(1 - rho),   a'(pi) = (1 - rho)/(1 + rho)
inverse: same formula with -rho
formant-scaling use: for a low-frequency formant ratio kappa, rho = (kappa - 1)/(kappa + 1)
   (kappa = 1.1 -> rho = 0.0476;  1.2 -> 0.0909;  1.5 -> 0.2;  0.8 -> -0.111)
target envelope per output bin w_k:   L_t(w_k) = L_x( w_k - 2 atan( rho sin w_k / (1 + rho cos w_k) ) )
```
- [HYPOTHESIS] Warps to offer:
  - **Linear** `W(f) = gamma f`: physical VTL scaling, the "formant shift" knob in semitones.
  - **Bilinear** with rho = (gamma-1)/(gamma+1): scales low formants by about gamma, compresses toward Nyquist and never pushes energy past fs/2. Likely gentler at extreme settings; to be checked by listening.
  - **Piecewise-linear** `W(f) = gamma f` for f <= f_c, then a straight line to (fs/2, fs/2), with `f_c = min(1, 1/gamma) * 0.85 * fs/2`. This is the VTLN-style warp; its exact parameters in HTK and similar tools are unverified.
  - **Per-formant monotone map** through anchor points (F_i -> F_i'), for individual-formant edits (§6).
- [ESTABLISHED, computed from Eq. 26/30] Coefficient values (Bark scale is defined only up to about 15.5 kHz, so values above fs of about 32 kHz extrapolate the scale):

  | fs (kHz) | 16 | 22.05 | 32 | 44.1 | 48 | 88.2 | 96 |
  |---|---|---|---|---|---|---|---|
  | rho, Bark | 0.576 | 0.646 | 0.713 | 0.756 | 0.766 | 0.816 | 0.821 |
  | rho, ERB | 0.671 | 0.700 | 0.724 | 0.738 | 0.742 | 0.758 | 0.759 |

  Use these to build perceptually uniform frequency grids (e.g. warped-axis discrete cepstrum or TE, display), not for "anatomical" shifts.
- [HYPOTHESIS] Reference ratios are for preset calibration only, not for gender conversion.
  - The PB /ɑ/ F1 ratio of about 1.16 (women/men) and Praat's 5000/5500/8000 Hz ceilings suggest "size" moves of roughly 0.85x-1.6x (gamma) cover adult-male to child space.
  - Turner & Patterson support a single uniform gamma as the primary control.
  - Leave room for small non-uniform per-formant offsets (Fant 1966; see Gaps).

### Gaps
- Fant 1966 ("A note on vocal tract size factors and non-uniform F-pattern scalings", STL-QPSR 7(4):22-30, according to a search snippet) is known for non-uniform per-formant scale factors, but I did not obtain the numbers.
- Hillenbrand per-group means and the PB women/children tables were not extracted. Generate them from the public datasets or Praat's built-in table.
- I did not verify the exact Eide & Gish warp function, Lee & Rose ICASSP 1996, or HTK's piecewise-linear warp cut-offs.

---

## 6. Formant tracking and stability: continuity constraints, Viterbi trackers, confidence, low-lag smoothing, individual formant manipulation

### Takeaway
Robust tracking separates candidate generation (poles or envelope peaks per frame) from trajectory selection.
- **Trajectory selection:** Viterbi or dynamic programming with costs for deviation from reference formants, bandwidth and transitions (Praat), under ordering constraints.
- **Delay:** fixed-lag decisions keep it bounded; Mustafa & Bruce show a real-time, roughly 10 ms delay adaptive-filterbank alternative.
- **Accuracy:** open LPC-based trackers reach an RMSE of about 100-500 Hz on real speech, about 2x human inter-labeller disagreement, and are biased when the ceiling does not match speaker size.
- **Usage in ZYGOTE PITCH:** use tracking for per-formant controls, display and artifact intelligence. Global preservation and warping need no tracking.

### Cited Findings
- [VENDOR DOC, read] Praat "Formant: Track..." — [Praat](https://www.fon.hum.uva.nl/praat/manual/Formant__Track___.html)
  - A multi-plane Viterbi picks N tracks from the per-frame candidates (e.g. 10 combinations for 3 tracks out of 5 candidates) and minimizes the total cost.
  - Cost of track 3, for example:
```
sum_i frequencyCost * |F3_i - referenceF3| / 1000
+ sum_i bandwidthCost * B3_i / F3_i
+ sum_{i=1..N-1} transitionCost * |log2( F3_i / F3_{i+1} )|
```
  - Suggested references for an average adult female: F1 550, F2 1650, F3 2750, F4 3850, F5 4950 Hz.
  - Three tracks are recommended (F4 is usually not tracked), and the procedure fails if any frame has fewer than 3 formants.
- [PAPER: Mustafa & Bruce 2006, read] "Robust formant tracking for continuous speech with speaker variability", *IEEE TASLP* 14(2):435-444, DOI 10.1109/TSA.2005.855840 — [PDF](https://www.ece.mcmaster.ca/~ibruce/papers/mustafa_IEEE-TASLP_2006.pdf).
  - Structure: a time-varying adaptive filterbank on the analytic signal, one band per formant (F1-F4). Each band is an all-zero filter with zeros at the other three formants' previous estimates, followed by a single-pole dynamic tracking filter at the band's own previous estimate. Coefficients are updated every sample.
  - Estimation: each formant comes from *first-order* LPC (autocorrelation method) on a 20 ms Hamming-windowed band signal.
  - Gating: estimation runs only if the previous 20 ms was voiced and the band energy is above an adaptive threshold; otherwise the estimate decays to a moving average.
  - Gender detector: a simple, fast center-clipping pitch estimator with a 60-320 Hz range. Average delay is about 10 ms (voicing detector also about 10 ms).
  - Reported issues:
    - wrong tracks when the initial estimates are far from the truth;
    - "choppy" estimates below about 5 dB SNR.
  - Suggested remedies: gender-dependent ranges, smoothing, bandwidths that follow LPC pole magnitudes.
- [PAPER: Schiel & Zitzelsberger 2018, read] Evaluation on VTR-TIMIT (default outputs filtered), RMSE in Hz — [LREC 2018](https://aclanthology.org/L18-1449.pdf):

  | Tracker | F1 f | F1 m | F2 f | F2 m | F3 f | F3 m |
  |---|---|---|---|---|---|---|
  | SNACK | 126 | 100 | 291 | 227 | 313 | 375 |
  | ASSP | 113 | 96 | 479 | 211 | 512 | 225 |
  | PRAAT | 116 | 234 | 217 | 338 | 249 | 404 |
  | DEEP | 120 | 97 | 195 | 167 | 252 | 169 |

  - LPC-based trackers average about 210 Hz error, about 2x human inter-labeller error (about 96 Hz).
  - VTR inter-labeller deviations are about 78 / 100 / 111 Hz for F1 / F2 / F3 (citing Deng et al. 2006).
  - DEEP outperformed the LPC trackers in general but not in vowels; its comparison is unfair because it was trained on VTR.
- [PAPER: Dissen, Keshet, Goldberger & Clopper 2016 arXiv, read] Mean absolute errors in Hz (F1 / F2 / F3) — [arXiv 1611.01783](https://arxiv.org/pdf/1611.01783.pdf):

  | Dataset | WaveSurfer | DeepFormants | Domain-adapted network |
  |---|---|---|---|
  | VTR | 70 / 96 / 154 | 48 / 83 / 109 | 50 / 86 / 104 |
  | Hillenbrand | 68 / 190 / 182 | 71 / 160 / 131 | 36 / 100 / 116 |
  | Clopper (F1 / F2 only) | 128 / 181 | 228 / 168 | 103 / 157 |

  - The JASA 2019 journal paper by Dissen & Keshet exists: 145(2):642-653 — [BIU record](https://cris.biu.ac.il/en/publications/formant-estimation-and-tracking-a-deep-learning-approach-a-deep-l-2/).

### Inferences
- [HYPOTHESIS] Tracking scheme for ZYGOTE PITCH:
  - **Candidates per frame:** TE-LPC poles (order 10-12 in a 0..ceiling band) plus TE envelope peaks (parabolic interpolation in dB), merged by proximity.
  - **States:** ordered assignments of K <= 7 candidates to 4 tracks; C(7,4) = 35 states, or about 1225 transitions per frame, which is trivial at 100-200 frames/s.
  - **Missing formants:** add one "virtual" candidate per track, placed at the predicted value with a fixed penalty. This avoids Praat's failure when a frame has too few formants.
  - **Costs:** Praat's three terms, plus an ordering constraint F1 < F2 < F3 < F4 with a minimum separation (e.g. 150-200 Hz), plus a confidence term `-w * ln(c_i)`.
  - **Reference formants:** scale them by the long-term size factor (§5).
  - **Decisions:** fixed-lag Viterbi with D frames (e.g. D*hop of about 20-30 ms). The lookahead can be hidden inside the PV latency, because analysis runs ahead of synthesis.
  - **Post-smoothing:** confidence-weighted one-pole smoothing in log-frequency, `F_hat = F_hat_prev + g * c * (F - F_hat_prev)`. Hold the value, or decay to the long-term mean as Mustafa & Bruce do, when voicing or band energy is low.
- [HYPOTHESIS] Formant confidence `c_i` is a product or weighted geometric mean of:
  - voicing/periodicity from the pitch module;
  - pole sharpness `F_i/B_i`;
  - peak prominence in the TE envelope (dB above the adjacent minima);
  - LPC-TE agreement `|F_LPC - F_TE| / (F0/2)`;
  - harmonic sampling density `B_i/F0` (§1);
  - Viterbi local cost.
- [ESTABLISHED for the resonator algebra, from the JOS pole-radius relation and the Makhoul model; HYPOTHESIS for the use] Individual formant edits by pole manipulation:
```
theta_i' = 2 pi F_i' / fs,   r_i' = exp(-pi B_i' / fs)    (move and/or widen pole pair i of the TE-LPC model A(z))
spectral correction:  G_i(w) = |A(e^{jw})| / |A'(e^{jw})|,  normalized (e.g. G_i(0) = 1 or equal broadband energy)
constraint:  F_{i-1}' + dmin < F_i' < F_{i+1}' - dmin        (no crossing; dmin ~ 150-200 Hz)
```
- [HYPOTHESIS] Individual formant edits by non-parametric envelope reshaping:
  - **Move:** a monotone piecewise-linear (or monotone cubic) frequency map with anchors (F_{i-1} -> F_{i-1}, F_i -> F_i', F_{i+1} -> F_{i+1}).
  - **Widen or narrow:** add `dL(f) = ln|R(f;F_i,B_i')| - ln|R(f;F_i,B_i)|` to the log-envelope, where R is the two-pole resonator response with r = exp(-pi B/fs).
  - Reshaping avoids pole-labelling errors, because it acts on the envelope that is actually used for synthesis.
  - Both kinds of correction multiply the §3 preservation gain and share its clamps and smoothing.

### Gaps
- Talkin 1987, "Speech formant trajectory estimation using dynamic programming with modulated transition costs" (JASA 82(S1), S55, a meeting abstract), could not be verified: unverified title, venue and content.
- The relation of SNACK/WaveSurfer's tracker to Talkin's ESPS "formant" program is [LORE], unverified.
- Mustafa & Bruce's numerical RMSE values were not extracted, because the formant subscripts were lost in PDF text extraction. Only the qualitative results above are used.
- I found no published tracker evaluated specifically on sung voice (vibrato, high F0).

---

## 7. Typical accuracy figures and failure modes at high F0

### Takeaway
I found no single study that compares LPC, plain cepstrum and TE formant errors on synthetic vowels from low male to soprano F0. What does exist:
- **Synthetic vowels:** errors are pulled toward the strongest harmonic for almost all automatic methods (Shadle et al. 2016).
- **LP error sources:** four are known (Vallabha & Tuller 2002).
- **Real-speech trackers:** RMSE of about 100-500 Hz, about 2x human disagreement (LREC 2018), and MAE of about 50-190 Hz (Dissen et al.).
- **Envelope modelling:** errors of about 3-4 dB per harmonic for a regularized discrete cepstrum on low-pitched male speech (Cappé et al. 1995).

ZYGOTE PITCH therefore has to produce its own accuracy-versus-F0 table with synthetic tests (§8).

### Cited Findings
- [PAPER: Shadle, Nam & Whalen 2016, abstract-level]
  - Synthetic set: 5 F1 x 9 F0. Large errors pulled toward the strongest harmonic for nearly all automatic methods except WLP-AME and reassigned spectrograms.
  - Natural speech: F0 bias persisted in every automatic method; only manual measurement on reassigned spectrograms "appeared accurate".
  - Source: [record](https://bvbvf1.bib-bvb.de/vufind/PrimoRecord/cdi_proquest_miscellaneous_1770868874).
- [PAPER: Vallabha & Tuller 2002, abstract-level] Error sources:
  - F0-related quantization;
  - wrong LP order (correlated with speaker and phonetic class);
  - root-solving (unreliable for low or close formants);
  - parabolic interpolation.
  - Source: [DOI](https://doi.org/10.1016/S0167-6393(01)00049-8).
- [PAPER: Schiel & Zitzelsberger 2018, read] RMSE table in §6; LPC trackers average about 210 Hz; settings mismatched to speaker sex cause biases of about 120-200 Hz; F3/F4 confusions in male voices — [LREC 2018](https://aclanthology.org/L18-1449.pdf).
- [PAPER: Dissen et al. 2016, read] MAE: WaveSurfer 70/96/154 Hz on VTR and 68/190/182 Hz on Hillenbrand vowels — [arXiv](https://arxiv.org/pdf/1611.01783.pdf).
- [PAPER: Cappé et al. 1995, read] Regularized discrete cepstrum, 17 coefficients, 8 kHz, F0 95-100 Hz: modelling-error std of 3-4 dB per harmonic (linear axis). A Bark axis improved the low-frequency fit — [PDF](https://www.di.ens.fr/olivier.cappe/Publications/Self-archive/rdc_mo95.pdf).
- [VENDOR DOC] Praat: a ceiling that is too high merges F1 and F2 of [u] into one formant near 500 Hz — [Praat](https://www.fon.hum.uva.nl/praat/manual/Sound__To_Formant__burg____.html).
- [PAPER: Villavicencio et al. 2006 / Röbel et al. 2007, abstract-level] LP envelopes of harmonic signals have systematic errors; TE-based band-limited interpolation before the LP fit improves spectral flatness for low harmonics — [HAL](https://hal.archives-ouvertes.fr/hal-01161354); [dblp](https://dblp.dagstuhl.de/rec/journals/prl/RobelVR07.html).

### Inferences
- [HYPOTHESIS, using PB nominal male values] Failure modes by F0 range:
  - **Below about 150 Hz:** there are at least 2 harmonics per 300 Hz, so all estimators work; LPC gives the sharpest F/B.
  - **About 150-350 Hz (female and child speech, most singing):**
    - F1 of high vowels (/i/ 270 Hz, /u/ 300 Hz) is sampled by only one or two harmonics;
    - LPC F1 locks to H1 or H2 (harmonic attraction);
    - TE and the discrete cepstrum interpolate smoothly but cannot recover a peak lying between harmonics;
    - formant *preservation* still works, because it only needs the envelope at harmonic positions;
    - formant *measurement* (F, B) becomes unreliable.
  - **Above about 350-1000 Hz (soprano):**
    - F0 can exceed F1, so the envelope below F0 is unobservable;
    - TE order must fall to 24-70 at 48 kHz, which smooths away narrow resonances;
    - treat measured F1 as undefined (confidence about 0) and preserve only the coarse envelope.
  - **Vocal fry or irregular pulses:** harmonics are not resolved. Treat the frame as unvoiced, with the coarse order.
- [HYPOTHESIS] For the user-facing "artifact intelligence", the harmonic-sampling ratio `B_i/F0` together with TE order is a principled predictor of when formant edits will be imprecise. The UI can flag this instead of pretending to be accurate, as the requirement "Caso D" asks.

### Gaps
- No published head-to-head TE vs LPC vs cepstrum formant-error-vs-F0 table was found.
- The specific numbers from Shadle et al. 2016 and Vallabha & Tuller 2002 were not extracted.
- Formant "tuning" by sopranos (resonance tracking F0) is a known phenomenon that matters for high-F0 behaviour, but no source was verified in this session.

---

## 8. Implications for ZYGOTE PITCH

### Takeaway
1. **Envelope estimator to build first:** an F0-adaptive cepstral true envelope (Hamming lifter, order `O = kappa*fs/(2*F0_ref)`, capped iterations, coarse/fine multi-resolution). Use it as the single master envelope for preservation and warping; it works for voice, instruments, noise and polyphony.
2. **Second:** TE-LPC on the 0..ceiling band for formant parameters (F, B, A).
3. **Third:** a regularized Bark-axis discrete cepstrum as a non-iterative, harmonic-aware high-quality path for confident monophonic voiced frames.
4. **Correction formula:** apply `ln G = L_t(f_o) - L_x(f_o/beta)` with `L_t(f) = L_x(W^-1(f))`, with floors, soft fade, a ±18-24 dB clamp and about 5-10 ms smoothing.
5. **Tracking:** fixed-lag Viterbi with Praat-style costs and confidence weighting.
6. **Verification:** every block is verified against synthetic vowels with known resonances over an F0 grid from 80 Hz to 1 kHz.

### Cited Findings
- **TE choice:** Röbel & Rodet chose TE for envelope-preserving PV pitch shifting and implemented it in real time — [DAFx 2005](https://dafx.de/paper-archive/details/EDSTSaO17Gd_0LV03iwDfw); [ICMC 2005 HAL](https://hal.archives-ouvertes.fr/hal-01161347).
  - TE order is bounded by `fs/(2*dF)` and derived from the maximum F0.
  - For polyphony, use the highest pitch — [AudioSculpt doc](https://support.ircam.fr/docs/AudioSculpt/3.0/co/True%20Envelope.html).
- **TE-LPC:** fitting LPC to a TE band-limited interpolation reduces LP errors on harmonic signals — [Villavicencio et al. 2006](https://hal.archives-ouvertes.fr/hal-01161354); [Röbel et al. 2007](https://dblp.dagstuhl.de/rec/journals/prl/RobelVR07.html).
- **Discrete cepstrum:** the regularized closed form `c = (M^T W M + lambda R)^-1 M^T W a`, with R = 8 pi^2 diag(i^2), lambda ~ 1e-4 and a Bark axis — [Cappé et al. 1995](https://www.di.ens.fr/olivier.cappe/Publications/Self-archive/rdc_mo95.pdf).
- **Formant analysis settings:** resample to 2x the ceiling, order = 2 x number of formants, ceilings 5000/5500/8000 Hz, pre-emphasis from 50 Hz, Gaussian-like 25 ms window, discard candidates below 50 Hz or above ceiling - 50 Hz — [Praat](https://www.fon.hum.uva.nl/praat/manual/Sound__To_Formant__burg____.html).
- **Lag window:** Gaussian 60 Hz plus 1.0001 white-noise correction — [Intel IPP G.729](https://www.smcm.iqfr.csic.es/docs/intel/ipp/ipp_manual/IPPS/ipps_ch9/functn_LagWindow_G729.htm).
- **Viterbi costs:** frequency deviation per kHz, bandwidth B/F, transition |log2 ratio| — [Praat Track](https://www.fon.hum.uva.nl/praat/manual/Formant__Track___.html).
- **Low-delay real-time tracking:** feasible at about 10 ms delay — [Mustafa & Bruce 2006](https://www.ece.mcmaster.ca/~ibruce/papers/mustafa_IEEE-TASLP_2006.pdf).
- **Accuracy benchmarks:** LPC trackers reach about 2x human error; settings that do not match speaker size bias results — [LREC 2018](https://aclanthology.org/L18-1449.pdf).
- **All-pass warp:** closed form, exactly invertible, Bark/ERB coefficients available — [Smith & Abel 1999](https://ccrma.stanford.edu/~jos/bbt/bbt.pdf).
- **Size control:** uniform VTL scaling is the dominant inter-speaker formant variation — [Turner & Patterson 2003](https://www.pdn.cam.ac.uk/system/files/documents/TPjasj03.pdf).

### Inferences

**8.1 Estimator stack and order rules (as a function of F0 and fs)** [HYPOTHESIS]
```
F0_ref  = voiced & conf >= c_v ?  clamp(F0_est * 2^(vib_cents/1200), 50, 1000)  :  F0_uv        (F0_uv = 600-1000 Hz)
O_fine  = floor( kappa * fs / (2 * F0_ref) ),  kappa = 0.85-0.9   (margin for F0 error and intra-frame vibrato;
          +-100 cents of vibrato needs kappa <= 1/2^(100/1200) = 0.944)
O_coarse= floor( fs / (2 * 1000) )        (22 at 44.1 kHz, 24 at 48 kHz, 48 at 96 kHz)
quantize O_fine to steps of 4 with hysteresis; lifter = Hamming taper over |n| <= O (Röbel & Rodet lifter change)
L_env   = c_env * L_TE(O_fine) + (1 - c_env) * L_TE(O_coarse)          (log domain)
Formant analysis band: ceiling C in {5000, 5500, ..., 8000} Hz from the long-term size factor;
          TE-LPC order p = 10 (5 formants below C) via selective LP on exp(2*L_env) over [0, C]
          (or Burg on a signal resampled to 2C with 50 Hz pre-emphasis and a 25 ms Gaussian window as a low-F0 cross-check)
```
- At fs = 44.1/48/96 kHz, the TE order scales with fs automatically. The formant analysis does not depend on fs, because it runs on a 0..C band.
- Window length must resolve harmonics, about 3-4 T0 or more. At F0 = 80 Hz that is about 40-50 ms, i.e. N >= 2048-4096 at 48 kHz.
  - A shorter PV frame falls back toward O_coarse at low F0 because c_env drops.
  - Alternatively, the envelope can run on its own longer analysis frames.

**8.2 Deterministic real-time TE** [HYPOTHESIS]
- Floor the spectrum before the log: `|X|^2 + eps * max|X|^2`, with eps = 1e-10 (-100 dB).
- Max-pool `ln|X|` onto M/2+1 bins with M = next pow2 >= 4 * O_max, to cut FFT cost.
- Iterate `A_i = max(A_{i-1}, V_{i-1})`, `V_i = lifter(A_i)` until `max(A_0 - V_i) <= Delta`, with Delta = 1-2 dB as a starting point, or until a fixed cap of K_max iterations (e.g. 16-32).
- Report the residual `r_TE = max(A_0 - V_K)` as a convergence-confidence input.
- Optional acceleration: over-relax the cepstral update (Röbel & Rodet report 2-11x speedups; their exact method is unverified). Allow it only if it passes the determinism and accuracy tests below.
- Warm-start only from below: `A_1 = max(A_0, V_prev - 6 dB)`.
- Same input gives bit-identical output: fixed caps, no data-dependent threading, flush-to-zero, double-precision accumulators in Levinson and root-finding.

**8.3 Fusion and confidence** [HYPOTHESIS]
- Do *not* fuse envelopes in the preservation path. Use TE (fine/coarse blend) alone, because it is smooth, peak-consistent and works for any source. Fuse only the formant *parameters*.
```
c_env  = v * clamp(1 - (r_TE - Delta)/6dB, 0, 1) * clamp(N_h/N_min, 0, 1) * (1 - flux_norm)
         (v = voicing/periodicity, N_h = harmonics below C = C/F0, flux_norm = normalized spectral flux)
D_LT   = sqrt( mean_{f<C} ( 20log10 E_LPC(f) - 20log10 E_TE(f) )^2 )         (dB; low-F0 cross-check only)
c_i    = c_env * clamp((F_i/B_i)/5, 0, 1) * clamp(P_i/6dB, 0, 1) * clamp(2*B_i/F0, 0, 1) * exp(-(D_LT/3dB)^2)
F_i    = ( w_LPC*F_i^LPC + w_TE*F_i^TEpeak ) / (w_LPC + w_TE),  computed in log-frequency,
         w = c / sigma^2,  sigma_LPC grows with F0 (up to F0/2 when locked to a harmonic), sigma_TE ~ const
A_i    = 20 log10 E_TE(F_i);   B_i from the TE-LPC pole radius (lag-window-free; flag B_i < 30 Hz as suspicious)
```

**8.4 Preservation and warping formulas with regularization** [ESTABLISHED derivation + HYPOTHESIS constants]
```
gamma = beta^m * 2^(Phi/12)     (m = formant-follows-pitch amount, Phi = formant shift in semitones)
W(f): linear gamma*f | all-pass rho = (gamma-1)/(gamma+1) | piecewise-linear | per-formant map
Architecture A (frequency-domain shift):   ln G(f_o) = L_env(W^-1(f_o)) - L_env(f_o / beta)
Architecture B (stretch + resample):       ln G(f)   = L_env(W^-1(beta*f)) - L_env(f)
Regularize:  L_env >= max L_env - 80 dB;  ln G *= s(f) (10 dB soft fade above the floor);  |ln G| <= 24 dB;
             cepstral smoothing tau = 5-10 ms;  slew limit per hop;  out-of-band source -> hold the value at Nyquist;
             low confidence -> L_env tends to the coarse envelope (never force G = 1)
Individual formants: multiply by G_i(w) = |A(e^jw)|/|A'(e^jw)| (pole edit) or exp(dL(f)) (envelope reshaping), same clamps.
```

**8.5 Formant tracking** [HYPOTHESIS]
- Candidates: TE-LPC poles plus TE peaks, merged.
- States: up to 35 ordered 4-of-7 assignments plus virtual "missing" candidates.
- Costs: Praat's three terms, an ordering and minimum-gap constraint, and a `-w ln c_i` term.
- References: Praat's adult-female values (550/1650/2750/3850 Hz) times the long-term size factor 1/gamma_spk.
- Decision: fixed-lag D, about 20-30 ms, hidden inside the PV latency.
- Smoothing: confidence-weighted one-pole in log-frequency; hold or decay to the long-term mean when unvoiced or low in energy (as Mustafa & Bruce do).
- Use: per-formant controls, the UI display and artifact prediction only. Global shift and preservation never depend on track labels.

**8.6 Verification tests with synthetic vowels of known formants** [HYPOTHESIS]
- **Generator:** a cascade of two-pole resonators, each normalized to unity DC gain:
  - `H_i(z) = (1 - 2 r_i cos(theta_i) + r_i^2) / (1 - 2 r_i cos(theta_i) z^-1 + r_i^2 z^-2)`, with `r_i = exp(-pi B_i/fs)` and `theta_i = 2 pi F_i/fs`.
  - Excitation: an impulse train at F0 with -12 dB/oct glottal tilt and +6 dB/oct radiation, or white noise for unvoiced frames.
  - Ground-truth envelope: `|H_tilt * prod H_i|`, which is analytic.
- **Formant sets:**
  - PB nominal male values (Princeton table: /i/ 270/2290/3010, /a/ 730/1090/2440, /u/ 300/870/2240, ...) with F4 = 3500 and F5 = 4500 Hz (placeholders);
  - the full PB table from Praat, and the Hillenbrand data;
  - uniformly scaled versions (gamma = 1.16, 1.3, 1.6) for female- and child-like sets.
  - Bandwidths are placeholders (e.g. 60/90/120/150/200 Hz) until a bandwidth reference is gathered.
- **F0 grid and sample rates:** 80, 100, 150, 200, 250, 300, 400, 500, 700, 1000 Hz, at fs = 44.1, 48 and 96 kHz.
- **Envelope tests:** log-spectral distance (dB RMS) between the estimate and the truth, on harmonic positions and on the full grid over 0-5 kHz and 0-fs/2.
  - A constant offset is removed first; it cancels in §3 anyway.
  - Proposed pass criteria: <= 2 dB for F0 <= 300 Hz and <= 4 dB up to 1 kHz. They are anchored loosely to Cappé et al.'s 3-4 dB per-harmonic errors on real speech; tune by measurement.
- **Formant tests:** F/B/A error (Hz, %, dB) versus F0, plus a "harmonic-attraction index": the correlation of the F error with the distance to the nearest harmonic.
  - Compare TE-peaks, TE-LPC, direct Burg and the discrete cepstrum.
  - This produces the missing accuracy-versus-F0 table of §7.
- **Vibrato invariance ("Caso E"):**
  - Input: fixed formants, F0 vibrato of ±50-100 cents at 5-6 Hz, plus glissando.
  - Measure: modulation of the envelope at formant peaks (dB peak-to-peak) and of the tracked F1-F3. Target: below about 1 dB and below about 2% respectively.
  - Harmonic amplitudes are *supposed* to modulate; the envelope must not.
- **Preservation tests:**
  - beta = ±3, ±7, ±12 semitones with gamma = 1: the output envelope matches the input truth within the envelope-test criteria, and output F0 = beta*F0 (pitch-module check).
  - beta = 1, gamma = 0.8 / 1.2: output F0 is unchanged and output formants are scaled by gamma within about 3%.
  - beta = gamma: G is identically 1, an exact identity check.
- **Automation ("Caso G"):** continuous sweeps of beta and gamma (0.5-2 over 2 s). Check for no clicks (sample-difference and spectral-flux outliers) and that the per-hop gain slew stays within its limit.
- **Robustness:** silence, DC, a pure sinusoid, white and pink noise, sibilant-band noise (4-10 kHz), a three-voice polyphonic chord, castanet-like transients, and vocal-fry pulse trains with jitter. Check that confidence falls and the output stays bounded.
- **Determinism:** repeated runs and different block sizes give bit-identical output, given the fixed caps and a fixed analysis hop independent of the host block size.

### Gaps
- Several constants above are placeholders to set by the §8.6 tests:
  - the TE stopping threshold and iteration cap;
  - the acceleration method;
  - kappa, the gain-clamp value, the smoothing time constants and the confidence weights;
  - the formant bandwidth values used in the tests.
- The engine-level claims (fine/coarse blend, max-pooled TE, fixed-lag Viterbi hidden in PV latency) are untested design hypotheses.
- The listening quality of linear versus all-pass versus piecewise-linear warps at extreme gamma is untested. I found no published perceptual comparison.
- Check patents in this field (e.g. US5870704A, US6549884B1) for freedom-to-operate if the plugin is distributed commercially.
