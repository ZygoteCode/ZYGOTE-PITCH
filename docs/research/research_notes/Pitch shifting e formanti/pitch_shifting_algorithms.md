# Pitch-shifting algorithms: state of the art, equations, artefacts, latency (research notes for ZYGOTE PITCH)

Scope: algorithm families for pitch shifting (phase vocoder family, time-domain family, hybrids, constant-Q, sinusoidal models), stereo coherence, and what to build first. Formant/envelope estimation and F0 tracking are covered only where they touch the shifting engine; other notes cover them in depth.

Labels used on every claim:
- [ESTABLISHED]: textbook-level or directly derivable (derivation shown so it can be checked).
- [PAPER: X]: stated in paper X. Unless marked "abstract-level" or "citation-level", the paper was read in full in this session.
- [VENDOR DOC]: product documentation.
- [HYPOTHESIS]: my inference or design proposal. Tests must confirm it.
- [LORE]: practitioner knowledge without a primary source.

Verification status:
- Read in full this session: Laroche & Dolson 1997 (WASPAA, "phasiness"); Laroche & Dolson 1999 (WASPAA, peak-based pitch shifting); Petkov & Kleijn 2007 (Interspeech); Průša & Holighaus "Phase Vocoder Done Right" (arXiv 2202.07382); the Průša–Balazs–Søndergaard PGHI paper (arXiv 1609.00291, HTML plus extracted text); the Driedger & Müller 2016 review (HTML); the Driedger & Müller TSM-toolbox paper (DAFx-14, extracted text).
- Abstract or metadata only: Laroche & Dolson 1999 (IEEE TSAP), Röbel 2003, Schörkhuber et al. 2012/2013, Derrien 2007, Kraft et al. 2012, Driedger–Müller–Ewert 2014, Stylianou 2001.
- Citation-level only. These were confirmed to exist through the reference lists of the papers above, but their content was not read: Puckette 1995, Moinet & Dutoit 2011, Duxbury et al. 2002, Fitzgerald 2010, Nagel & Walther 2009, Ravelli et al. 2005, McAulay & Quatieri 1986, Serra & Smith 1990, Quatieri & McAulay 1992, George & Smith 1992, Moulines & Laroche 1995, Griffin & Lim 1984, Portnoff 1976/1981, Röbel 2010, Liuni & Röbel 2013.
- Unreachable this session: dafx.de (repeated timeouts), HAL (bot wall), the Griffith University server (timeout), core.ac.uk (403), LTFAT docs (404).

Notation: N is the window/FFT length (samples) and M the FFT size when zero-padded. H_a and H_s (also written R_a and R_s, or a_a and a_s) are the analysis and synthesis hops. α = H_s/H_a is the time-stretch factor. ρ (written β in Laroche–Dolson/Petkov) is the pitch ratio, 2^(s/12) for s semitones. Ω_k = 2πk/N. princarg(x) = x − 2π·round(x/2π), which maps to (−π, π]. Ratios for the target shifts:
- ±1 st: 1.0595 / 0.9439
- ±5 st: 1.3348 / 0.7492
- ±12 st: 2 / 0.5
- ±24 st: 4 / 0.25

---

## 1. Phase-vocoder fundamentals: STFT analysis/synthesis, instantaneous frequency, phase propagation, validity conditions; pitch shifting by TSM + resampling versus direct frequency-domain shifting

### Takeaway
The classical phase vocoder (PV) works per bin:
1. It estimates the instantaneous frequency (IF) from the princarg of the heterodyned phase increment.
2. It re-integrates that IF at the synthesis hop.

This is exact only for stable sinusoids that the window resolves. The IF must also stay within ±π/H_a of the bin centre, which for a Hann main lobe means H_a ≤ N/4. The PV's signature artefacts, phasiness and transient smearing, come from lost *vertical* (inter-bin) phase coherence.

Pitch is shifted in one of two ways:
- **TSM by ρ, then resampling by 1/ρ.** Cost, window behaviour and echo direction all depend on ρ and on the stage order.
- **Direct frequency-domain peak translation with a cumulative per-peak phasor.** Cost does not depend on ρ, any frequency map is possible, and identity phase locking comes built in.

### Cited Findings

**Analysis/synthesis framework**
- [PAPER: Driedger & Müller 2016]
  - Frames: x_m(r) = x(r + m·H_a) for r ∈ [−N/2 : N/2−1]. α = H_s/H_a. Output: y(r) = Σ_m y_m(r − m·H_s).
  - STFT: X(m,k) = Σ_r x_m(r)·w(r)·exp(−2πikr/N). Inverse frame: x_m^Mod(r) = (1/N)·Σ_k X_Mod(m,k)·exp(2πikr/N).
  - Synthesis frame, a weighted overlap-add normalised by the squared window at the *synthesis* hop: y_m(r) = w(r)·x_m^Mod(r) / Σ_n w(r − n·H_s)².
  - Recommendations: Hann window; PV frames ≈ 100 ms, WSOLA ≈ 50 ms, OLA on percussive material ≈ 10 ms; H_s = N/2 or N/4 is common.
  — [Driedger & Müller, "A Review of Time-Scale Modification of Music Signals", Applied Sciences 6(2):57, 2016](https://www.mdpi.com/2076-3417/6/2/57)
- [PAPER: Průša & Holighaus] Equivalent formulation:
  - c(m,n) = Σ_l f(l + n·a_a)·g_a(l)·e^(−i2πml/M), with α = a_s/a_a.
  - Synthesis window: g_s(l) = (1/M)·g_a(l)/Σ_n g_a(l − n·a_s)².
  - Analysis frequency step b_a = L/M; synthesis frequency step b_s = α·b_a.
  — [Průša & Holighaus, "Phase Vocoder Done Right", arXiv:2202.07382](https://arxiv.org/abs/2202.07382)
- [PAPER: Driedger & Müller 2016] A Hann window satisfies Σ_n w(r − n·N/2) = 1 (partition of unity at 50% overlap). The review defines Hann with an (N−1) denominator. — [review](https://www.mdpi.com/2076-3417/6/2/57)
- [ESTABLISHED] Exact COLA/WOLA constants (periodic Hann, denominator N):
  - Σ w(n − mN/2) = 1 and Σ w(n − mN/4) = 2.
  - With Hann for both analysis and synthesis at H = N/4, Σ w²(n − mN/4) = 3/2, so scale by 2/3.
  - The sine (√Hann) window gives Σ w² = 1 at 50% overlap. Petkov & Kleijn use exactly this power-complementary condition (their eq. 4). — [Petkov & Kleijn 2007](https://doi.org/10.21437/Interspeech.2007-555)

**Instantaneous frequency and phase propagation**
- [PAPER: Laroche & Dolson 1997]
  - Heterodyned increment: ΔΦ_k^u = ∠X(t_a^u, Ω_k) − ∠X(t_a^(u−1), Ω_k) − R_a·Ω_k.
  - IF: ω̂_k(t_a^u) = Ω_k + Δ_pΦ_k^u / R_a, where Δ_p is the principal determination in ±π.
  - Propagation: ∠Y(t_s^u, Ω_k) = ∠Y(t_s^(u−1), Ω_k) + R_s·ω̂_k(t_a^u).
  — [Laroche & Dolson, "Phase-vocoder: about this phasiness business", IEEE WASPAA 1997](https://www.ee.columbia.edu/~dpwe/papers/LaroD97-phasiness.pdf)
- [PAPER: Driedger & Müller 2016] The same equations in normalised-phase units (φ ∈ [0,1)):
  - F_IF(m,k) = ω + Ψ(φ_2 − φ_1 − ω·Δt)/Δt, with Δt = H_a/F_s.
  - φ_Mod(m+1,k) = φ_Mod(m,k) + F_IF(m,k)·H_s/F_s, initialised with φ_Mod(0,k) = φ(0,k).
  — [review](https://www.mdpi.com/2076-3417/6/2/57)
- [PAPER: Průša & Holighaus] Trapezoidal propagation and three difference schemes:
  - Propagation: φ_s(m,n) = φ_s(m,n−1) + (a_s/2)·[(Δ_tφ_a)(m,n−1) + (Δ_tφ_a)(m,n)].
  - Backward difference: (Δ_t,back φ_a)(m,n) = (1/a_a)·[φ_a(m,n) − φ_a(m,n−1) − 2πm·a_a/M]_2π + 2πm/M.
  - The forward difference is analogous. The centred difference is their mean and the authors found it most suitable. It needs one future frame.
  — [PVDR](https://arxiv.org/abs/2202.07382)
- [PAPER: Laroche & Dolson 1997] Closed form for constant α:
  - ∠Y(t_s^u, k) = φ_s(0,k) + α·[∠X(t_a^u, k) − ∠X(0,k)] + α·Σ_(i=1..u) 2π·m_k^i, where m_k^i are the unwrapping integers.
  - A mis-estimated analysis phase only affects its own frame, provided the unwrapping integer is right.
  - Unwrapping errors add multiples of 2πα, so for **integer α they vanish**. Integer-factor stretching can then skip unwrapping entirely.
  - Initialising φ_s(0,k) = α·∠X(0,Ω_k) makes θ_k = φ_s(0,k) − α∠X(0,Ω_k) constant across k. That removes the "channel-crossing" phase jumps and gives very high quality.
  — [LaroD97](https://www.ee.columbia.edu/~dpwe/papers/LaroD97-phasiness.pdf)
- [PAPER: Laroche & Dolson 1997] Phase coherence has two parts:
  - *Horizontal*: frame to frame.
  - *Vertical*: between neighbouring channels within one frame. For a stationary sinusoid, the channels around the peak have identical phases, or alternate by ±π with a causal window.
  - If θ_k varies with k, a sinusoid that crosses channels produces phase jumps and amplitude modulation.
  - Their demonstration: FFT 1024, R_a = 128, R_s = 256 (α = 2), Hann windows, a constant-amplitude chirp sweeping from bin 30 to bin 40 over 10240 samples. The result shows strong AM and synthesis-phase jumps at frames 22, 38 and 53. With correct initial phases the AM almost disappears. — [LaroD97](https://www.ee.columbia.edu/~dpwe/papers/LaroD97-phasiness.pdf)
- [PAPER: Laroche & Dolson 1997]
  - "Phasiness" is the same artefact as "reverberation" and "loss of presence": time-expanded speech sounds as if the speaker were farther from the microphone.
  - They also argue that magnitudes should be modified, because a time-scaled sweep has a main lobe whose width depends on α. — [LaroD97](https://www.ee.columbia.edu/~dpwe/papers/LaroD97-phasiness.pdf)
- [PAPER: Průša & Holighaus]
  - The classical PV integrates only the *time-direction* phase derivative. The *frequency-direction* derivative (local group delay) is zero only for stationary sinusoids and is large for chirps and impulses. Ignoring it is why the classical PV fails on non-stationary and non-sinusoidal parts.
  - The artefacts named are transient smearing, "echo" and "loss of presence", collectively called phasiness and attributed to lost vertical coherence. — [PVDR](https://arxiv.org/abs/2202.07382)

**Validity conditions (window, overlap, stationarity)**
- [ESTABLISHED, derivation] Unambiguous IF requires |ω − Ω_k|·H_a < π, that is |Δk| < N/(2·H_a) bins.
  - The Hann main lobe spans ±2 bins, so H_a ≤ N/4 (75% overlap) unwraps every main-lobe bin correctly.
  - At H_a = N/2 only bins within ±1 bin of the sinusoid do.
- [PAPER: Laroche & Dolson 1997] This is consistent with their result: with peak locking, unwrapping is done only on peak channels, whose frequency is close to the bin centre, so 50% overlap suffices instead of the "standard 75%". That gives a factor-2 speed-up. — [LaroD97](https://www.ee.columbia.edu/~dpwe/papers/LaroD97-phasiness.pdf)
- [ESTABLISHED, derivation] Harmonic resolution: the Hann main-lobe width 4·f_s/N must not exceed the harmonic spacing F0, so N ≥ 4·f_s/F0. At 48 kHz:

  | F0 | Minimum N | Power of two |
  |---|---|---|
  | 50 Hz | 3840 | 4096 |
  | 100 Hz | 1920 | 2048 |
  | 200 Hz | 960 | 1024 |
  | 400 Hz | 480 | 512 |

- [ESTABLISHED, arithmetic] Stationarity under vibrato (Case E):
  - Vibrato with rate r and depth d (fractional) gives a maximum sweep rate of f·d·2πr. Take r = 6 Hz and ±50 cents (d ≈ 0.0293).
  - A 1 kHz harmonic then sweeps about 1.1 kHz/s, which is about 47 Hz ≈ 2 bins per 42.7 ms window (N = 2048 at 48 kHz, bin = 23.4 Hz).
  - A 4 kHz harmonic sweeps about 8 bins per window.
  - So upper harmonics of a vibrato voice cross channels within one frame. That is the case in which peak tracking or frequency-direction phase integration is required.

**Pitch shifting by TSM + resampling (the "standard" scheme)**
- [PAPER: Laroche & Dolson 1999 WASPAA]
  - Stretch by β, then resample at period β·ΔT.
  - The stages can be swapped if the window is multiplied by β.
  - Cost depends on β and on the order: for upward shifts it is cheaper to resample first, for downward shifts to time-scale first.
  - Only linear frequency maps are possible, and harmonizing requires repeated processing.
  — [Laroche & Dolson, "New phase-vocoder techniques for pitch-shifting, harmonizing and other exotic effects", Proc. IEEE WASPAA 1999, pp. 91–94](https://www.ee.columbia.edu/~dpwe/papers/LaroD99-pvoc.pdf)
- [PAPER: Driedger & Müller 2016]
  - Resampling 44.1 → 22.05 kHz and then stretching by α = 2 raises the pitch one octave.
  - Formants move with the spectrum (the "chipmunk effect").
  - Envelope correction: X_Mod(m,k) = X_Shift(m,k)·Γ_m(k)/Γ_m^Shift(k). Envelope estimation is error-prone and may need parameters such as the source pitch range.
  — [review](https://www.mdpi.com/2076-3417/6/2/57)
- [PAPER: Laroche & Dolson 1997] Residual phasiness remains audible for large factors (α > 3) even with their best phase locking. — [LaroD97](https://www.ee.columbia.edu/~dpwe/papers/LaroD97-phasiness.pdf)
- [ESTABLISHED, derivation] Hop constraints for TSM-based shifting:
  - Keep H_a ≤ N/4 (IF validity) and H_s ≤ N/4 (synthesis overlap). Hence H_a = N/(4·max(1, α)) and H_s = α·H_a.
  - Upward shifts (α = ρ > 1) raise the analysis frame rate in proportion to α: ×4 at +24 st.
  - Downward shifts keep the analysis rate but need heavy synthesis overlap: H_s = N/16 at −24 st.
- [ESTABLISHED, derivation] Effective window and echo direction after resampling:
  - A synthesis frame of N samples spans N/ρ samples of output time.
  - Inside a frame, content is not time-scaled. An event at offset τ in the analysis frame lands at offset τ/ρ in the output.
  - So TSM-based pitch-**up** pulls copies of an onset *earlier*: pre-echo up to (N−1)(1−1/ρ).
  - Pitch-**down** pushes them *later*: post-echo/smear up to (N−1)(1/ρ−1).
- [ESTABLISHED] Upward resampling needs an anti-alias low-pass at f_s/(2ρ). Downward resampling leaves the band above ρ·f_s/2 empty.

**Direct frequency-domain (peak-translation) shifting**
- [PAPER: Laroche & Dolson 1999 WASPAA] Principle:
  - For x(n) = A·exp(jωn + jφ), X(Ω, t_a^u) = A·H(Ω − ω)·e^(jφ).
  - Shifting the content around ω by Δω gives Y(Ω) = X(Ω − Δω), whose short-time signal is y_u(n) = h(n)·A·e^(jφ)·e^(j(ω+Δω)n): the same window, a new frequency.
  - Coherence between frames needs only a rotation of Δω·R per hop. No arctangent and no unwrapping are needed, and the absolute frequency ω need not be known.
  — [LaroD99](https://www.ee.columbia.edu/~dpwe/papers/LaroD99-pvoc.pdf)
- [PAPER: Laroche & Dolson 1999 WASPAA] Algorithm:
  - **Peaks:** a bin is a peak if it is larger than its two neighbours on each side. Region-of-influence limits sit halfway between peaks, or at the lowest bin between them.
  - **Shift amount:** Δω = ω(β − 1). ω comes from a parabola through the 3 largest bins on a dB scale, which is exact for a pure sinusoid with a Gaussian window.
  - **Integer-bin shifts:** copy the region; overlapping shifted regions are added; spill onto negative frequencies is reflected back with complex conjugation.
  - **Fractional shifts:** need frequency-domain interpolation. With linear interpolation the worst case (a half-bin shift) turns the window into h(n)·sin(πn/N). With Hann that gives side-bands of −21 dB at 50% overlap but −51 dB at 75%. **Use 75% overlap** with linear interpolation; Lagrange or all-pass fractional delays are alternatives.
  - **Phase:** multiply the region by Z_u = e^(jΔω·R), cumulated as Z_(u+1) = Z_u·e^(jΔω_(u+1)·R). The shift may change from frame to frame.
  - **Integer-bin case with R = N/K:** the rotation is a multiple of 2π/K. At 50% overlap it is just ±1.
  - **Other effects:** harmonizing (copy peaks to several targets), chorusing (shift by a few Hz), partial stretching (ω → βω + αω²).
  - **Cost and quality:** cost does not depend on the shift amount. The integer version costs barely more than a 50% "frequency-domain wire". Both variants implicitly implement identity phase locking.
  — [LaroD99](https://www.ee.columbia.edu/~dpwe/papers/LaroD99-pvoc.pdf)
- [PAPER: Laroche & Dolson, abstract-level] A journal version exists: "New phase-vocoder techniques are real-time pitch shifting, chorusing, harmonizing, and other exotic audio modifications", J. Audio Eng. Soc. 47(11):928–936, 1999. — [AES E-Library 12086](https://aes2.org/publications/elibrary-page/?id=12086)

**History (citation-level)**
- The PV was introduced by Flanagan & Golden (Bell Syst. Tech. J. 45:1493–1509, 1966; DOI 10.1002/j.1538-7305.1966.tb01706.x). Portnoff gave the FFT implementation (IEEE TASSP 24:243–248, 1976; DOI 10.1109/TASSP.1976.1162810). Dolson wrote the standard tutorial (Computer Music J. 10(4):14–27, 1986; DOI 10.2307/3680093). Bibliographic data comes from the reference list in [review](https://www.mdpi.com/2076-3417/6/2/57). Portnoff's TSM paper is IEEE TASSP 29(3):374–390, 1981, per [LaroD99 refs](https://www.ee.columbia.edu/~dpwe/papers/LaroD99-pvoc.pdf).

### Inferences
- [HYPOTHESIS] Direct frequency-domain peak shifting is a better core for ZYGOTE PITCH's main PV path than TSM + resampling:
  - CPU cost is the same at any shift.
  - There is no resampler, so no resampler delay or aliasing.
  - Each peak's target frequency is explicit, so the formant/envelope layer can set amplitudes after shifting. That is what independent pitch/formant control needs.
  - The cumulative phasor already tolerates a ratio that changes every frame (automation, Case G).
  - There is no systematic pre-echo or post-echo: the shift is applied in frequency, so the windowed segment keeps its time envelope h(n).
  - Costs: a reliable peak frequency (parabolic interpolation plus zero-padding) and 75% overlap for fractional shifts.
- [HYPOTHESIS] For exact octave-up multiples (+12 st, +24 st, so ρ = 2 or 4), Laroche–Dolson's integer-α result allows a special case: TSM with φ_s = α·φ_a and no unwrapping, initialised with θ_k constant, then resampling. This removes channel-crossing jumps. The Case D tests should check it against the general path.
- [HYPOTHESIS] Downward shifts are the harder PV case in output time. The effective window N/ρ is longer and the smear lands after the onset, which explains the "cavernous/metallic" risk in Case B. For downward shifts, use a shorter N, or the "resample first" order with the window scaled by ρ.

### Gaps
- The full text of Laroche & Dolson 1999 (IEEE TSAP 7(3):323–332, DOI [10.1109/89.759041](https://doi.org/10.1109/89.759041)) could not be retrieved (HTTP 500). The journal version may refine the scaled-locking β rule and the peak tracking described in the 1997 workshop paper that I did read. I found no verified closed-form β(α) rule.
- I found no published quantitative comparison of TSM + resampling against direct peak shifting at specific semitone values.

---

## 2. Phase coherence: Puckette's phase-locked vocoder, Laroche–Dolson identity and scaled locking, peak-based frequency-domain shifting, Petkov & Kleijn, PGHI and its real-time / phase-vocoder variants

### Takeaway
Vertical coherence can be enforced in four ways:
1. **Locally around detected peaks:** Puckette's loose locking (cheap, limited gain); Laroche–Dolson identity locking (one complex multiply per bin, allows 50% overlap) and scaled locking (better at 75% overlap with β = α).
2. **By moving whole lobes in frequency** with a cumulative phasor (Laroche–Dolson 1999 WASPAA), improved by lobe-aware region extraction and onset phase resets (Petkov & Kleijn 2007).
3. **By integrating both phase-gradient components with a magnitude-ordered heap** (PGHI / "Phase Vocoder Done Right"). This needs no peak picking and no transient detection, and is competitive with commercial stretchers. It costs one frame of look-ahead and, as published, uses random phase for small coefficients.
4. **Magnitude-only reconstruction** (Griffin–Lim). It is expensive, sounds "rough", and copes poorly with large factors.

### Cited Findings
- [PAPER: Laroche & Dolson 1997, describing Puckette 1995]
  - Puckette observed that around the maximum of a stationary sinusoid the synthesis phases should alternate by ±π, and constrained them to do so.
  - The method costs only a few extra multiplications per channel. Phasiness drops by a signal-dependent amount but the improvement is limited.
  - Laroche & Dolson call this "loose phase-locking". The original is M. Puckette, "Phase-locked vocoder", IEEE ASSP Workshop on Applications of Signal Processing to Audio and Acoustics, 1995 (citation-level).
  — [LaroD97](https://www.ee.columbia.edu/~dpwe/papers/LaroD97-phasiness.pdf)
  - [unverified equation form] A commonly reproduced formulation sets each channel's phase to the phase of the sum of the standard-PV synthesis values in channels k−1, k and k+1, for a zero-phase window. I could not check this against Puckette 1995 or Laroche & Dolson 1999 TSAP in this session.
- [PAPER: Laroche & Dolson 1997] Peak phase locking:
  - **Peak rule:** in the simplest form, a channel is a peak if it is larger than its 4 nearest neighbours (two on each side).
  - **Phase propagation:** done with equation (2) for peaks only.
  - **Region of influence:** the upper limit is the midpoint frequency (Ω_kl + Ω_kl+1)/2, or alternatively the lowest-amplitude channel between the two peaks.
  - **Identity phase locking:** ∠Y(t_s^u, Ω_k) = ∠Y(t_s^u, Ω_kl) + ∠X(t_a^u, Ω_k) − ∠X(t_a^u, Ω_kl) for every k in the region.
    - Implementation: compute the rotation θ that takes X(t_a^u, Ω_kl) to Y(t_s^u, Ω_kl), form Z = e^(jθ), then Y(t_s^u, Ω_k) = Z·X(t_a^u, Ω_k). Trigonometry is needed only for peaks; each neighbour costs one complex multiply.
    - Because only peaks are unwrapped, 50% overlap works: a factor-2 speed-up.
  - **Peak tracking:** the peak in frame u−1 that corresponds to peak k0 in frame u is the dominant peak of the region that contained k0 in frame u−1. Its analysis and synthesis phases are used in equations (1) and (2), which prevents slow phase drift.
  - **Scaled phase locking:** ∠Y(t_s^u, Ω_k) = ∠Y(t_s^u, Ω_kl) + β·[∠X(t_a^u, Ω_k) − ∠X(t_a^u, Ω_kl)], after vertically unwrapping the analysis phases around each peak.
    - β lies between 1 and α. At 75% overlap β = α is consistently better than β = 1 (identity). At 50% overlap β must stay close to 1 to avoid roughness.
    - It is costlier, because the single-multiply trick no longer applies.
  - **Results (informal listening):** both techniques beat loose locking clearly, and scaled beats identity. Speech gains "presence" and unvoiced segments sound more natural. For integer factors, the standard algorithm with proper initial phases matches them. Residual phasiness remains for α > 3.
  — [LaroD97](https://www.ee.columbia.edu/~dpwe/papers/LaroD97-phasiness.pdf)
- [PAPER: Laroche & Dolson 1999 TSAP, abstract-level] The paper examines phasiness in TSM and proposes two extensions that significantly improve quality and halve the computational cost. — [DOI 10.1109/89.759041](https://doi.org/10.1109/89.759041)
- [PAPER: Petkov & Kleijn 2007] Improvements to peak-based frequency-domain pitch shifting:
  - **Problem 1, side lobes:** the 2+2-neighbour peak rule mistakes window side lobes for separate peaks. Hard region borders also leak energy between tones and pair lobes of one tone with the phase of another.
  - **Fix 1, lobe-aware regions:**
    - Treat the spectrum as a sum of window-spectrum copies, one per tone.
    - Take the highest coefficient k, form its full contribution c_k,n ⊗ c^g_m,n, where c^g is the Gabor transform of a unit constant (the window spectrum).
    - Subtract it: ċ_m,n = c_m,n − c_k,n ⊗ c^g_m,n. Repeat.
    - Stop when the level drop matches the main-lobe to first-side-lobe ratio of the window. The authors call this "a step closer to a sinusoidal model".
  - **Fractional positions:** use 2× zero-padding (ideal band-limited interpolation) plus 3-point parabolic peak interpolation.
  - **Out-of-range coefficients:** coefficients shifted past DC or Nyquist are *discarded*. Laroche–Dolson reflect them with conjugation instead; Petkov & Kleijn argue reflection destroys the structure of periodic spectra.
  - **Phase compensation:**
    - Shifted region: c̃^k_(βm),n = (c_k,n ⊗ c^g_m,n)·Z_n, with Z_n = e^(j2π·m(β−1)·a/M).
    - Accumulation: Z_(n+1) = Z_n·e^(j2π(m+i)(β−1)a/M), which follows a peak that moved i bins.
    - Rule for deciding between "same track" and "new tone": the main-lobe width.
  - **Problem 2, transient smearing.** Fix 2: reset the phase compensation when the energy within a Gabor window changes by a predefined factor. This mainly helps unvoiced→voiced transitions; in the other direction the voiced energy masks the transition.
  - **Formants:** the residual of a regularised LPC filter (order 16) is shifted and then re-filtered.
  - **Setup:** frame 19 ms at 16 kHz, 75% overlap, √Hann (power-complementary), LP window 23.5 ms.
  - **Test:** 7 subjects, TIMIT, factors 1.2 and 0.8 (about ±3–4 st). The new peak method was preferred at p < 0.01 and the phase reset at p < 0.05.
  - **Remaining artefacts:** audible artefacts on noise, possibly due to phase locking. Percussion remains hard; the authors suggest asymmetric windows.
  — [Petkov & Kleijn, "Improving the phase vocoder approach to pitch-shifting", Interspeech 2007, pp. 1985–1988](https://doi.org/10.21437/Interspeech.2007-555)
- [PAPER: Průša, Balazs & Søndergaard, PGHI] Continuous relations for a Gaussian window φ_λ:
  - Frequency-direction derivative: ∂Φ/∂ω = −λ·∂(log M)/∂t.
  - Time-direction derivative: ∂Φ/∂t = (1/λ)·∂(log M)/∂ω + 2πω, in the paper's frequency-invariant phase convention.
  — [arXiv:1609.00291 (ar5iv)](https://ar5iv.labs.arxiv.org/html/1609.00291)
- [PAPER: PGHI] Discrete form, with central differences recommended:
  - Frequency-direction component: −(λL/(aM))·(D_t s_log).
  - Time-direction component: (aM/(λL))·(D_ω s_log) + 2π·a·m/M.
  - The experiments use λ = aM/L. Equation (11) gives the Gaussian's width at relative height h in terms of λL. My reconstruction from g(l) = exp(−πl²/(λL)) is w_h = √(−4·log(h)·λL/π).
  - **Heap integration:** coefficients are integrated with the trapezoidal rule, largest magnitude first. Each connected "island" takes its maximum coefficient as the zero-phase reference.
  - **Small coefficients:** below tol·max they get *uniform random phase*. The authors say this avoids impulsive disturbances.
  - **Two-pass tolerance:** tol = 10⁻¹, then 10⁻¹⁰.
  - **Settings and results:** 87.5% overlap with redundancy M/a = 8 is "a good compromise". Hann and Hamming windows give about 2 dB worse spectral convergence than Gaussian.
  - **Cost:** about 2–4 Griffin–Lim iterations (Gaussian) or 4–10 (compact windows). On SQAM, Griffin–Lim never reaches PGHI's spectral convergence even after 200 iterations.
  - **Venue:** IEEE/ACM TASLP 25(5), May 2017, per the reference list in [PVDR](https://arxiv.org/abs/2202.07382).
  — [ar5iv 1609.00291](https://ar5iv.labs.arxiv.org/html/1609.00291)
- [PAPER: Průša & Holighaus, PVDR] PGHI applied to the phase vocoder:
  - **Both gradients from the analysis phase.**
    - Time direction: Δ_t via the centred heterodyned differences of eqs. (13)–(15).
    - Frequency direction: (Δ_f φ_a)(m,n) = (1/b_a)·[φ_a(m+1,n) − φ_a(m,n)]_2π (forward), with backward and centred variants in eqs. (16)–(18).
  - **Algorithm 1, run per frame:**
    1. abstol = tol·max(s(·,n) ∪ s(·,n−1)).
    2. Set I = {m : s(m,n) > abstol}. Bins outside I get random phase.
    3. Push every (m, n−1) with m ∈ I onto a max-heap.
    4. Pop the top of the heap.
       - If it comes from frame n−1, propagate in time: φ_s(m,n) = φ_s(m,n−1) + (a_s/2)·(Δ_tφ_a(m,n−1) + Δ_tφ_a(m,n)).
       - If it comes from frame n, propagate to m±1 in frequency: φ_s(m±1,n) = φ_s(m,n) ± (b_s/2)·(Δ_fφ_a(m,n) + Δ_fφ_a(m±1,n)).
       - Each newly computed bin is pushed back onto the heap. Each bin's phase is computed once.
  - **Look-ahead:** with centred time differences the algorithm needs frames n−1, n and n+1, so **one frame of look-ahead**.
  - **Evaluation setup:** Hann window "4092 samples" (sic, as printed), M = 8192, a_s = 1024, a_a = round(a_s/α), 44.1 kHz, tol = 10⁻⁶.
  - **Comparators:** classical PV, élastique PRO, IRCAM Lab TS 1.0.11 (high quality, polyphonic, transient preservation on), Melodyne 4.1.0 (universal mode).
  - **Listening test:** CCR scale from −3 to +3 relative to the proposed method; α ∈ {1.5, 2}; 8 subjects, 2 removed.
  - **Mean CCR per algorithm** (negative = worse than the proposed method):

    | α | PV | élastique | Melodyne | IRCAM |
    |---|---|---|---|---|
    | 2 | −1.7 | −1.5 | −1.4 | +0.2 |
    | 1.5 | −2.1 | −0.3 | −0.9 | −0.2 |

    IRCAM's lead on complex mixes is attributed to its active transient preservation. Its female voice sounded slightly more "phasy".
  - **Authors' stated limits:**
    - Transients are preserved but stretched; sharpening them needs detection, for example Röbel's method, which uses the already computed Δ_fφ_a.
    - The method is not optimal for voiced monophonic speech, possibly because of the phase relation between the fundamental and its partials. Specialised variants such as PVSOLA do better there.
    - A filter bank with variable time-frequency resolution is proposed as future work.
  — [PVDR](https://arxiv.org/abs/2202.07382)
- [PAPER: citation-level, via PVDR references]
  - The real-time variant is Průša & Søndergaard, "Real-time spectrogram inversion using phase gradient heap integration", DAFx-16, pp. 17–21 ([DAFx archive entry](https://dafx.de/paper-archive/details/KyhYU44R13wwkkqNs3bgPw)).
  - Průša & Rajmic, "Toward high-quality real-time signal reconstruction from STFT magnitude", IEEE SPL 24(6), 2017, combines RTPGHI with GSRTISI-LA, according to the search-result abstract.
  — [PVDR refs](https://arxiv.org/abs/2202.07382)
- [PAPER: Laroche & Dolson 1997] Magnitude-only iterative reconstruction (Griffin & Lim 1984) does not always reduce phasiness, is very costly, and often sounds "rough". — [LaroD97](https://www.ee.columbia.edu/~dpwe/papers/LaroD97-phasiness.pdf)
- [PAPER: PVDR] Even the newer efficient real-time magnitude-only algorithms do poorly at large stretch factors, because the magnitude does not match the new synthesis hop. — [PVDR](https://arxiv.org/abs/2202.07382)
- [VENDOR DOC: Rubber Band, R2 engine] Two phase options:
  - "Laminar" (the default) keeps the phase relationships between neighbouring bins that behave similarly, i.e. a phase-locking scheme.
  - "Independent" adjusts each bin separately and sounds softer but phasier.
  — [Rubber Band API docs](https://breakfastquay.com/rubberband/code-doc/classRubberBand_1_1RubberBandStretcher.html)

### Inferences
- [HYPOTHESIS, derived from PVDR eqs. (6) and (16)–(18) and Algorithm 1] PVDR's frequency-direction step equals scaled locking with β = α:
  - The step is b_s·Δ_fφ_a, with b_s = α·b_a and Δ_f = [Δ_m φ_a]_2π / b_a.
  - So the synthesis inter-bin phase difference is α·[Δ_m φ_a]_2π.
  - That is Laroche–Dolson scaled locking with β = α, applied adaptively over *all* significant bins instead of within peak regions. It explains why PVDR also behaves well on chirps and impulses.
  - The same argument says it does *not* preserve the inter-harmonic phase relations (shape) of voice. That matches the authors' own caveat.
- [HYPOTHESIS] The published PGHI is not deterministic, which conflicts with the determinism requirement.
  - Fix: replace the random phase with a deterministic hash-based pseudo-random phase, φ = 2π·hash(m, n, seed)/2³².
  - Break heap ties in a fixed order (magnitude first, then bin index) so the output is bit-reproducible.
- [HYPOTHESIS] Heap integration costs O(M log M) per frame and the cost varies with the content.
  - For real-time safety, pre-allocate a heap of fixed capacity (≤ M/2+1 entries per frame) and measure the worst-case time per frame.
  - Fallback if over budget: use identity locking for that frame.
- [HYPOTHESIS] For direct frequency-domain shifting, use Petkov's lobe-aware region extraction. It keeps the full main lobe and its side lobes together, which reduces leakage and AM.
  - It costs more than the 2+2-neighbour rule because it subtracts tones one by one.
  - A cheaper approximation: suppress peaks whose level is below a larger neighbour by about the window's side-lobe level (≈ 31.5 dB for Hann [ESTABLISHED]) and that lie within that neighbour's main-lobe width.

### Gaps
- The constant γ ≈ 0.25645·L_w² for Hann windows, used by PGHI/RTPGHI implementations, could not be verified: the LTFAT doc page returned 404 and dafx.de was down. The PGHI journal paper itself gives no such table (confirmed by text search). Treat it as **unverified**.
- Puckette 1995 was not retrieved. Its exact equations are unverified.
- No published study compares identity, scaled and PGHI locking for *pitch shifting* (rather than time stretching) at specific semitone values.

---

## 3. Transient handling in the phase vocoder: phase reset at onsets, Röbel's bin-wise detection, Duxbury et al., harmonic–percussive separation

### Takeaway
Three families exist:
1. **Detect onsets and reset or lock phases there.** Examples: Duxbury 2002, Röbel 2003 (bin-wise, locates the transient position), Petkov & Kleijn 2007 (energy-ratio reset). Rubber Band "crisp" mode works this way.
2. **Do not stretch transient regions** (Nagel & Walther 2009; Ravelli et al. 2005).
3. **Separate harmonic and percussive parts first** (median-filter HPSS after Fitzgerald 2010), then process the harmonic part with a long-window phase-locked PV and the percussive part with short-window OLA. This is Driedger, Müller & Ewert 2014.

PGHI keeps transients coherent without detection but does not sharpen them.

### Cited Findings
- [PAPER: Driedger & Müller 2016] PV-TSM causes transient smearing and phasiness, both from lost vertical coherence. — [review](https://www.mdpi.com/2076-3417/6/2/57)
- [PAPER: PVDR, survey statement] Published remedies:
  - Phase reset or phase locking at transients: Duxbury et al. 2002; Röbel 2003; Ravelli, Sandler & Bello 2005.
  - Disabling time scaling at transients: Nagel & Walther 2009.
  - Different window lengths for harmonic and transient parts: Driedger et al. 2014; Ottosen & Dörfler 2016.
  - All of these depend on correct transient detection.
  — [PVDR](https://arxiv.org/abs/2202.07382)
- [PAPER: Röbel 2003, abstract-level]
  - Studies the spectral properties of transients in simple sinusoids and proposes a new detection criterion.
  - Detection and processing work on *individual spectral bins*, which limits artefacts in nearby stationary components.
  - The criterion is closely tied to the transient's position, so a point can be chosen at which to *reinitialise the phase spectrum*.
  - It places no constraint on the time-dilation parameter inside transient segments.
  - Venue: DAFx-03, London, pp. 344–349 (page numbers from a patent citation).
  — [DAFx archive entry](https://dafx.de/paper-archive/details/svqqbE0vLRFuz4BsmGhoDg); [HAL hal-01161124](https://hal.archives-ouvertes.fr/hal-01161124)
- [PAPER: PVDR] Röbel's detector "uses the already computed" frequency-direction phase derivative Δ_fφ_a (the local group delay). That makes it a natural companion to PGHI. — [PVDR](https://arxiv.org/abs/2202.07382)
- [PAPER: citation-level]
  - Duxbury, Davies & Sandler, "Improved time-scaling of musical audio using phase locking at transients", AES 112th Convention, Munich, 2002.
  - Duxbury, Davies & Sandler, "Separation of transient information in audio using multiresolution analysis techniques", DAFx-01, Limerick.
  - Nagel & Walther, "A novel transient handling scheme for time stretching algorithms", AES 127th Convention, 2009.
  — [review refs](https://www.mdpi.com/2076-3417/6/2/57)
- [PAPER: Petkov & Kleijn 2007]
  - Ravelli et al. (DAFx-05, pp. 182–185) classify the signal and modify only the steady-state parts.
  - Sussman & Laroche (WASPAA 1999) reset the phase update because instantaneous frequency is hard to estimate.
  - Petkov & Kleijn's own reset triggers on an energy-ratio threshold. It works best at unvoiced→voiced transitions and was significant at p < 0.05.
  — [Petkov & Kleijn 2007](https://doi.org/10.21437/Interspeech.2007-555)
- [PAPER: Driedger & Müller 2016] Fitzgerald-style HPSS:
  - Horizontal median: Ỹ_h(m,k) = median{Y(m−ℓ_h,k) … Y(m+ℓ_h,k)}.
  - Vertical median: Ỹ_p(m,k) = median{Y(m,k−ℓ_p) … Y(m,k+ℓ_p)}.
  - Binary masks: M_h = 1 where Ỹ_h > Ỹ_p; M_p = 1 where Ỹ_p ≥ Ỹ_h. Then X_h = X·M_h and X_p = X·M_p.
  - In HPS-TSM, OLA still doubles transients, but this is inaudible with short frames.
  — [review](https://www.mdpi.com/2076-3417/6/2/57). Original: Fitzgerald, "Harmonic/percussive separation using median filtering", DAFx-10, Graz, pp. 246–253 (citation-level).
- [PAPER: Driedger, Müller & Ewert 2014, abstract-level] The harmonic component goes through a phase vocoder with a *large* frame, the percussive component through OLA with a *short* frame. Transients are kept without explicit detection. — [DOI 10.1109/LSP.2013.2294023](https://doi.org/10.1109/LSP.2013.2294023); [FAU record](https://cris.fau.de/publications/224397177/)
- [PAPER: Driedger & Müller, TSM toolbox, DAFx-14] Default demo parameters, where "sin-window(len, β)" is a sin^β window:

  | Method | Synthesis hop | Window | Other |
  |---|---|---|---|
  | OLA | 128 | 256, β = 2 (half overlap) | tolerance 0 |
  | WSOLA | 512 | 1024, β = 2 | tolerance Δ_max = 512 |
  | PV, without and with identity locking | 512 | 2048, β = 1 (75% overlap) | — |
  | HP-TSM | PV part: 512; OLA part: 128 | PV part: 2048, β = 1; OLA part: 128, β = 2 (as printed) | median filters ℓ_h = ℓ_p = 10 |

  The HP-TSM OLA line prints both hop and window as 128. The paper says elsewhere that the window length sets the frame size, so this line may be a typo. Pitch shifting is provided as pitchShiftViaTSM(x, n cents).
  — [TSM toolbox paper](https://dafx14.fau.de/papers/dafx14_jonathan_driedger_tsm_toolbox_matlab_imple.pdf)
- [VENDOR DOC: Rubber Band, R2 only]
  - "Crisp" (default): phase reset at each transient peak. Clear but not always consistent; stable sounds can be interrupted.
  - "Mixed": resets only outside a typical musical fundamental range. More regular, but sounds "phasier".
  - "Smooth": no resets.
  - The detector can be "compound", "percussive" or "soft".
  — [Rubber Band docs](https://breakfastquay.com/rubberband/code-doc/classRubberBand_1_1RubberBandStretcher.html)
- [PAPER: Derrien 2007, abstract-level]
  - A multi-scale Gabor analysis handles the low frequencies; a phase-locked vocoder with locking on transients handles the residual and the high frequencies.
  - Compared with a phase-locking vocoder alone, it reduces both phasiness and transient smearing, most at high time-scale factors.
  - Contraction (factors below 1) is more signal-dependent.
  — [DAFx archive entry](https://dafx.de/paper-archive/details/ycBIOtuIpgqXPSFM7I3usQ); [HAL hal-00467531](https://hal.archives-ouvertes.fr/hal-00467531)
- [PAPER: arXiv, title-level only] A 2026 preprint, "Variable-Rate Harmonic-Percussive Time-Scale Modification with Real-Time Playback in Python", exists. Its content was not reviewed. — [arXiv:2609.18999](https://arxiv.org/abs/2609.18999)

### Inferences
- [HYPOTHESIS] For *pitch* shifting, output duration equals input duration, so the transient's *duration* is not the issue. Its waveform sharpness and its time position are.
  - In the TSM + resampling path, onset copies move early (pitch-up) or late (pitch-down) by up to (N−1)·|1 − 1/ρ| (Section 1). Phase reset at onsets is therefore particularly effective there.
  - In the direct frequency-domain path, the equivalent is to set Z = 1 for the affected regions in the onset frame. The output phase is then the analysis phase (vertically coherent, as in the input) and accumulation restarts from it. Petkov's energy-ratio rule is a ready-made trigger.
- [HYPOTHESIS] A centred horizontal median filter of length 2ℓ_h+1 needs ℓ_h future frames.
  - With ℓ_h = 10 and H = 512 at 48 kHz, that adds about 107 ms of latency. This is acceptable only in a high-quality/offline path.
  - Real-time options: a causal (one-sided) median, or bin-wise group-delay transient detection in the style of Röbel.
- [HYPOTHESIS] Bin-wise detection: use the local group delay (time reassignment) already computed by Δ_f for PGHI. Mark a bin as transient when its energy centroid lies inside the frame. Reset phases when the centroid passes the frame centre.
  - This is consistent with Röbel's abstract (detection tied to transient position), but the exact thresholds are unverified.

### Gaps
- Röbel 2003's equations and thresholds could not be read (HAL bot wall, dafx.de timeouts).
- Driedger et al. 2014's exact frame sizes and listening results could not be read (core.ac.uk returned 403). Only the toolbox defaults above are verified.
- Duxbury 2002's detection function and reset rule were not read.

---

## 4. Time-domain methods: OLA, SOLA, WSOLA, TD-PSOLA, PVSOLA (and Kraft et al.'s polyphonic extension), granular / dual-delay-line shifters

### Takeaway
Time-domain methods have no phasiness and can be very cheap and low-latency, but each fails in its own way:
- **WSOLA** (waveform-similarity alignment, frames ≈ 50 ms, search ±25 ms) suits monophonic signals. It doubles or skips transients and leaves residual warble on polyphony.
- **TD-PSOLA** moves pitch-synchronous two-period grains and preserves the spectral envelope implicitly. It needs reliable pitch marks and fails on polyphony and on unvoiced or noise segments.
- **Dual-delay-line ("granular") shifters** need about one grain of latency and O(1) cost per sample. Their crossfades between correlated copies produce comb-filter flanging and amplitude modulation at the grain rate |1−ρ|·f_s/W.
- **PVSOLA hybrids** combine the PV with SOLA-type resynchronisation. They are reported to give better results than PGHI on voiced monophonic speech.

### Cited Findings
- [PAPER: Driedger & Müller 2016] OLA and WSOLA equations:
  - OLA synthesis frame: y_m(r) = w(r)·x_m(r) / Σ_n w(r − n·H_s).
  - WSOLA shifted analysis frame: x'_m(r) = x(r + m·H_a + Δ_m), with Δ_m ∈ [−Δ_max : Δ_max].
  - "Natural progression": x̃_m(r) = x(r + m·H_a + Δ_m + H_s).
  - Shift selection: Δ_(m+1) = argmax_Δ c(x̃_m, x⁺_(m+1), Δ), with c(q,p,Δ) = Σ_r q(r)·p(r+Δ), over the extended frame x⁺_(m+1)(r) = x(r + (m+1)·H_a) for r ∈ [−N/2 − Δ_max : N/2 − 1 + Δ_max]. Δ_0 = 0.
  - Parameters: N ≈ 50 ms; Δ_max ≈ 25 ms ("at least half a period", assuming a lowest frequency around 20 Hz).
  - Artefacts:
    - OLA: clicks, amplitude fluctuation, and warbling (periodic FM) on harmonic signals.
    - WSOLA: transient doubling or stuttering (α > 1), transient skipping (α < 1), and residual warble on polyphony, because it preserves only the dominant periodicity.
  — [review](https://www.mdpi.com/2076-3417/6/2/57)
- [PAPER: citation-level]
  - SOLA: Roucos & Wilgus, "High quality time-scale modification for speech", ICASSP 1985, pp. 493–496.
  - WSOLA: Verhelst & Roelands, "An overlap-add technique based on waveform similarity (WSOLA) for high quality time-scale modification of speech", ICASSP 1993.
  - WSOLA with transient management: Grofit & Lavner, IEEE TASLP 16:106–115, 2008, DOI [10.1109/TASL.2007.909444](https://doi.org/10.1109/TASL.2007.909444).
  — [review refs](https://www.mdpi.com/2076-3417/6/2/57)
- [PAPER: Laroche & Dolson 1997] Time-domain methods do not show phasiness. Frequency-domain methods handle polyphony and large factors better. — [LaroD97](https://www.ee.columbia.edu/~dpwe/papers/LaroD97-phasiness.pdf)
- [PAPER: Petkov & Kleijn 2007] The same point: time-domain artefacts are absent in spectral methods, and the PV performs better at large factors and on polyphony. — [Petkov & Kleijn 2007](https://doi.org/10.21437/Interspeech.2007-555)
- [PAPER: citation-level]
  - Moulines & Charpentier, "Pitch-synchronous waveform processing techniques for text-to-speech synthesis using diphones", Speech Communication 9:453–467, 1990, DOI [10.1016/0167-6393(90)90021-Z](https://doi.org/10.1016/0167-6393(90)90021-Z).
  - Review: Moulines & Laroche, "Non-parametric techniques for pitch-scale and time-scale modification of speech", Speech Communication 16(2):175–205, 1995 ([cited in PVDR](https://arxiv.org/abs/2202.07382)).
- [ESTABLISHED] TD-PSOLA algorithm:
  1. Analysis pitch marks t_a(i) are placed once per period, at glottal-closure or energy maxima.
  2. Each grain is g_i(n) = h_i(n)·x(n + t_a(i)), with h_i a Hann window two local periods long (2P_i), centred on the mark.
  3. Synthesis marks follow t_s(j+1) = t_s(j) + P(t_s(j))/ρ.
  4. Each synthesis mark copies the grain whose analysis mark is closest on the time-mapped axis. For pure pitch shifting the map is the identity, so i(j) = argmin_i |t_a(i) − t_s(j)|.
  5. Output: y(n) = Σ_j g_(i(j))(n − t_s(j)).
- [ESTABLISHED] Why TD-PSOLA preserves the envelope:
  - Model voiced speech as an excitation train convolved with a vocal-tract response v.
  - A two-period grain approximates w·v, whose spectrum is a smoothed envelope.
  - Re-spacing the grains at P/ρ samples that envelope at the new harmonics k·ρ/P, so formants stay in place without explicit envelope estimation.
  - Failure modes:
    - v decays more slowly than one period (high F0): grains contain overlapping responses and the envelope is contaminated.
    - Marks are misaligned: roughness.
    - Unvoiced segments: repeating grains imposes artificial periodicity.
    - Polyphony: no single period exists.
- [ESTABLISHED, arithmetic] Grain overlap count = 2P/(P/ρ) = 2ρ:
  - ρ = 4: 8 overlapping grains, smooth.
  - ρ = 0.5: Hann grains just touch, giving strong AM at the new F0 (a "buzzy" quality).
  - ρ = 0.25: gaps of silence between grains.
  - So large downward PSOLA shifts need longer grains or a different method.
- [PAPER: Stylianou 2001, abstract-level] In listening tests, HNM beat TD-PSOLA on intelligibility, naturalness and pleasantness. — [DOI 10.1109/89.890068](https://doi.org/10.1109/89.890068)
- [PAPER: citation-level] Moinet & Dutoit, "PVSOLA: A phase vocoder with synchronized overlap-add", DAFx-11, Paris, pp. 269–275. — [DAFx archive entry](https://dafx.de/paper-archive/details/9UQ9PWY6URdHRFgtlSGduA)
- [PAPER: PVDR] For voiced monophonic speech, specialised PV variants such as PVSOLA give perceptually better results than PVDR. — [PVDR](https://arxiv.org/abs/2202.07382)
- [PAPER: Kraft, Holters, von dem Knesebeck & Zölzer 2012, abstract-level]
  - Builds on PVSOLA, which is known to work well on monophonic speech, and extends it to polyphonic material by *separating sinusoidal and noisy frequency components*.
  - Reduces latency, adds transient detection and resampling for pitch shifting, and evaluates with a subjective listening test.
  - Venue: DAFx-12, York.
  — [DAFx archive entry](https://dafx.de/paper-archive/details/2P-TV49ZRjU-FPFzwQXTZw)
- [ESTABLISHED, derivation] Delay-line (Doppler) pitch shifting:
  - y(n) = x(n − d(n)). For a sinusoid input the output frequency is ω·(1 − d′(n)), so ratio ρ requires d′(n) = 1 − ρ.
  - A sawtooth delay of range W wraps every W/|1−ρ| samples. That is a grain rate f_g = |1−ρ|·f_s/W.
  - Two taps half a period apart are mixed with complementary gains: w(φ) + w(φ+½) = 1 (amplitude-complementary, e.g. triangular or Hann), or w² + w² = 1 (power-complementary, suited to uncorrelated material).
  - Latency: on average about W/2, at most W.
  - Cost: two interpolated reads per sample.
- [VENDOR DOC / course notes] Practice:
  - Two read taps with a power-preserving crossfade is the standard way to hide the wrap discontinuity.
  - Too long a crossfade causes spurious modulation and comb filtering.
  - A longer buffer improves quality and low-frequency handling at the cost of latency.
  - Fractional-delay interpolation strongly affects quality.
  — [MathWorks "Delay-Based Pitch Shifter"](https://www.mathworks.com/help/audio/ug/delay-based-pitch-shifter.html); [McGill MUMT 618 notes](https://caml.music.mcgill.ca/~gary/618/week2/node12.html); [chowdsp PitchShifter docs](https://ccrma.stanford.edu/~jatin/chowdsp/chowdsp_utils/classchowdsp_1_1PitchShifter.html); [Dattorro, "Effect Design Part 2: Delay-Line Modulation and Chorus"](https://ccrma.stanford.edu/~dattorro/EffectDesignPart2.pdf). These were seen at search-summary level only.
- [ESTABLISHED, arithmetic] Grain rate for W = 1440 samples (30 ms at 48 kHz):

  | Shift | ρ | f_g |
  |---|---|---|
  | +1 st | 1.0595 | 2.0 Hz |
  | +5 st | 1.3348 | 11.2 Hz |
  | −5 st | 0.7492 | 8.4 Hz |
  | +12 st | 2 | 33.3 Hz |
  | −12 st | 0.5 | 16.7 Hz |
  | +24 st | 4 | 100 Hz |
  | −24 st | 0.25 | 25 Hz |

  At the higher rates the crossfade modulation becomes audible roughness or buzz.

### Inferences
- [HYPOTHESIS] A pitch-synchronous splice removes most dual-delay-line flanging on periodic material. When a tap wraps, choose its new delay within ±Δ (for example ±5 ms) at the maximum normalised cross-correlation between the outgoing and incoming segments (the WSOLA principle). This makes the result a low-latency WSOLA/PSOLA hybrid.
- [HYPOTHESIS] TD-PSOLA is the natural *low-latency voice* engine for Cases A and E. It preserves formants implicitly, has no phasiness, and has latency of about 2 periods plus the F0 detector.
  - For ρ ≥ 0.5 keep grains at 2P. Below that, lengthen the grains or hand off to the PV path.
  - Shift formants independently by resampling each grain by a factor γ_f before overlap-add ([LORE]: the standard PSOLA formant trick).
- [HYPOTHESIS] For unvoiced frames, PSOLA should not repeat grains. Pass the noise through unshifted, or pick grain positions without periodicity, to avoid "tonal noise". This follows from the failure mode above; the specific remedy in Moulines & Charpentier was not verified.

### Gaps
- PVSOLA's mechanism (how often and how the PV is resynchronised by cross-correlation) and Kraft et al.'s exact sinusoid/noise split and latency figures could not be read (dafx.de down). Treat any mechanism description as unverified.
- None of the sources gives published latency or quality numbers for delay-line shifters.
- The original TD-PSOLA parameter choices (window shape, unvoiced handling) were not read.

---

## 5. Constant-Q and multi-resolution approaches: invertible CQT pitch shifting, multi-scale Gabor, nonstationary Gabor phase vocoders, multi-resolution STFT

### Takeaway
In a log-frequency transform, a pitch shift becomes a pure translation by r·B/12 bins (B bins per octave) followed by a phase update. Its high time resolution at high frequencies helps transients, and the authors demonstrated good results up to an octave on monophonic and dense polyphonic material.

The price is latency: the low-frequency atoms are long (≈ 0.3 s at 50 Hz for B = 12), so a pure CQT path is not a low-latency candidate. Multi-resolution STFT or Gabor hybrids keep most of the benefit at bounded latency. Examples: Derrien 2007, Ottosen & Dörfler 2016, and Rubber Band R3's multi-resolution scheme.

### Cited Findings
- [PAPER: Schörkhuber, Klapuri & Sontacchi 2012, abstract-level]
  - Frequency-domain pitch shifting based on the CQT.
  - Shifting becomes a translation of partials along the frequency axis, instead of the spectral stretching required in Fourier-domain methods.
  - The CQT's high time resolution at high frequencies helps preserve transients.
  - Venue: DAFx-12, York.
  — [DAFx archive entry](https://dafx.de/paper-archive/details/6iiTM28-9rVxc8qxLphG8g)
- [PAPER: Schörkhuber, Klapuri & Sontacchi 2013, abstract-level]
  - "Audio Pitch Shifting Using the Constant-Q Transform", JAES 61(7/8):562–572, 2013.
  - Monophonic and dense polyphonic music are pitch-scaled by a linear translation of the CQT representation followed by a phase-update stage.
  - Examples cover scaling factors up to one octave.
  — [AES E-Library 16871](https://aes2.org/publications/elibrary-page/?id=16871)
- [PAPER: thesis, metadata] C. Schörkhuber, "Application of a constant-Q transform for time- and pitch-scale modifications", diploma thesis, KUG/TU Graz, 2012. Advisers: Sontacchi and Klapuri. — [Phaidra o:2699](https://phaidra.kug.ac.at/o:2699)
- [PAPER: Derrien 2007, abstract-level] Multi-scale Gabor for low frequencies plus a phase-locked PV for the residual and high frequencies. It reduces phasiness and smearing compared with a phase-locked vocoder. — [DAFx archive entry](https://dafx.de/paper-archive/details/ycBIOtuIpgqXPSFM7I3usQ)
- [PAPER: citation-level]
  - Ottosen & Dörfler, "A phase vocoder based on nonstationary Gabor frames", arXiv:1612.05156, 2016 ([arXiv](https://arxiv.org/abs/1612.05156)).
  - Liuni & Röbel, "Phase vocoder and beyond", Musica/Tecnologia 7, 2013 (cited in [PVDR](https://arxiv.org/abs/2202.07382)).
  - PVDR's authors name a variable-resolution filter-bank PV as future work, building on their EUSIPCO 2017 filter-bank PGHI ([PVDR](https://arxiv.org/abs/2202.07382)).
- [VENDOR DOC: Rubber Band]
  - R3 ("finer") gives higher quality than R2, especially on complex mixes, vocals, soft onsets and bass, but uses much more CPU.
  - With the standard window, R3 uses its full multi-resolution scheme. "WindowShort" restricts R3 to a single window for faster processing and lower delay, at some cost in quality.
  — [Rubber Band docs](https://breakfastquay.com/rubberband/code-doc/classRubberBand_1_1RubberBandStretcher.html)
- [ESTABLISHED, arithmetic] CQT latency:
  - Q = 1/(2^(1/B) − 1) and the window is N_k = Q·f_s/f_k.
  - B = 12: Q ≈ 16.8, so the 50 Hz bin at 48 kHz spans ≈ 16,140 samples ≈ 336 ms.
  - B = 24: Q ≈ 34.1, ≈ 680 ms.
  - A shift of r semitones is r·B/12 bins: an integer for B ∈ {12, 24, 36, 48, …}, with quarter-tone steps at B = 48.

### Inferences
- [HYPOTHESIS, derivation, not the verified Schörkhuber equation] Why the CQT translation needs a phase update:
  - A coefficient moved from bin k to bin k+r keeps its analysis phase progression, which still corresponds to the old frequency f.
  - The correction per frame of hop H is Δφ = 2π·f̂·(2^(r/B) − 1)·H/f_s, accumulated over frames like Laroche–Dolson's Z_u, with f̂ the IF estimate.
  - Where octaves use different hops, a translation that crosses an octave boundary also needs re-rasterisation.
- [HYPOTHESIS] For a real-time plugin, a two- or three-band multi-resolution STFT approximates CQT behaviour at a fraction of the latency. Example: N = 4096 below about 500–1000 Hz, N = 1024 above, joined by complementary spectral crossovers. Pair it with peak shifting (Section 1).
  - Its latency is set by the longest window, so use it in the high-quality path only.
- [HYPOTHESIS] Large shifts (±24 st) are where multi-resolution pays off most: harmonic resolution is needed low down, transient resolution high up.

### Gaps
- The exact CQT phase-update equation, the choice of B and hop sizes, and the transient handling in Schörkhuber et al. were not read; dafx.de was down and the thesis PDF was not reachable.
- Holighaus et al.'s framework for invertible real-time constant-Q transforms (IEEE TASLP, 2013) was not verified in this session.

---

## 6. Sinusoidal and harmonic-plus-noise modelling: McAulay–Quatieri, SMS (sinusoids + noise), peak detection and parabolic interpolation, partial tracking, resynthesis, HNM; monophonic voice versus polyphony

### Takeaway
Parametric models (MQ, SMS, HNM) give the most explicit control:
- Partial frequencies are multiplied by ρ.
- Amplitudes are taken from any envelope, which gives independent formant control.
- The noise or residual can stay unshifted, which is natural for breaths and consonants.

The weak points are partial tracking (polyphony, crossing partials, vibrato), transients, and the "metallic" sound produced when noise is modelled as sinusoids. Laroche–Dolson peak shifting gives the same kind of manipulation "in real time, without the hassle of the preliminary analysis stage", and Petkov's lobe-subtraction moves the PV towards a sinusoidal model.

### Cited Findings
- [PAPER: citation-level]
  - McAulay & Quatieri, "Speech analysis/synthesis based on a sinusoidal representation", IEEE TASSP 34(4):744–754, 1986.
  - Serra & Smith, "Spectral modeling synthesis: a sound analysis/synthesis system based on a deterministic plus stochastic decomposition", Computer Music J. 14(4):12–24, 1990.
  - George & Smith, analysis-by-synthesis/overlap-add sinusoidal modelling, JAES 40(6):497–516, 1992.
  — [LaroD99 refs](https://www.ee.columbia.edu/~dpwe/papers/LaroD99-pvoc.pdf)
- [PAPER: Laroche & Dolson 1999 WASPAA] Peak shifting in the phase vocoder makes the manipulations of sinusoidal representations possible in real time, without a separate analysis stage. — [LaroD99](https://www.ee.columbia.edu/~dpwe/papers/LaroD99-pvoc.pdf)
- [PAPER: Laroche & Dolson 1999 WASPAA] Parabolic interpolation through the 3 largest bins on a dB scale gives the exact frequency for a pure sinusoid with a Gaussian window. — [LaroD99](https://www.ee.columbia.edu/~dpwe/papers/LaroD99-pvoc.pdf)
- [ESTABLISHED] The interpolation formula: with a, b and c the dB magnitudes at bins k−1, k and k+1:
  - offset p = ½·(a − c)/(a − 2b + c), with p ∈ [−½, ½];
  - peak frequency = (k + p)·f_s/N;
  - peak level = b − ¼·(a − c)·p.
  - With Hann windows there is a small bias, which zero-padding reduces. Petkov uses 2× zero-padding plus a parabola.
- [ESTABLISHED; standard form of McAulay–Quatieri 1986, not re-verified against the original PDF] Cubic phase interpolation between frames k and k+1, a frame period T apart:
  - θ(t) = θ_k + ω_k·t + a·t² + b·t³.
  - a = (3/T²)·(θ_(k+1) − θ_k − ω_k·T + 2πM*) − (ω_(k+1) − ω_k)/T.
  - b = −(2/T³)·(θ_(k+1) − θ_k − ω_k·T + 2πM*) + (ω_(k+1) − ω_k)/T².
  - M* = round{(1/2π)·[(θ_k + ω_k·T − θ_(k+1)) + (ω_(k+1) − ω_k)·T/2]} is the maximally smooth unwrapping.
  - Partials are matched by nearest frequency within a tolerance. Unmatched peaks start (birth) or end (death) a track with a fade.
- [PAPER: citation-level] Quatieri & McAulay, "Shape invariant time-scale and pitch modification of speech", IEEE TSP 40(3):497–510, 1992. PVDR adds that not preserving the relative phase between fundamental and partials is perceived as unnatural, and that methods preserving it are called "shape preserving". Röbel, "A shape-invariant phase vocoder for speech transformation", DAFx-10. — [PVDR](https://arxiv.org/abs/2202.07382)
- [PAPER: Stylianou 2001, abstract-level]
  - HNM represents speech as a time-varying harmonic part plus a modulated noise part, applied to concatenative TTS.
  - It beat TD-PSOLA in listening tests.
  - Citation: IEEE TSAP 9(1):21–29, 2001.
  — [DOI 10.1109/89.890068](https://doi.org/10.1109/89.890068); [PDF copy](https://ee.columbia.edu/~dpwe/classes/e6820-2007-05/papers/Styl01-hnm.pdf)
  - [unverified detail] The split between the harmonic and noise bands at a time-varying "maximum voiced frequency" comes from general knowledge of HNM. I did not re-check it in this session.
- [PAPER: Petkov & Kleijn 2007] Subtracting each tone's full window contribution in turn is "a step closer to a sinusoidal model" than region-based shifting. Noise remains a problem: the authors report audible artefacts on noise. — [Petkov & Kleijn 2007](https://doi.org/10.21437/Interspeech.2007-555)

### Inferences
- [HYPOTHESIS] For monophonic voice (Cases A, C and E), a harmonic-plus-noise decomposition is the cleanest way to meet "pitch without formant change" and "formant without pitch change":
  - Harmonic amplitudes come from the envelope at the new harmonic frequencies.
  - Harmonic phases are kept shape-invariant relative to the F0 track.
  - Noise and breath are resynthesised unshifted, or with an envelope shift only.
- [HYPOTHESIS] For polyphony (Case F), explicit partial tracking is fragile. Frame-local peak shifting with Laroche–Dolson/Petkov regions, without long tracks, is more robust. This is why the peak-based PV, not a full sinusoidal model, should be the general engine.
- [HYPOTHESIS] Latency of a tracked sinusoidal model ≈ N + H, because birth and death decisions need at least one frame of look-ahead. For example 2048 + 512 samples is about 53 ms at 48 kHz.

### Gaps
- I re-read neither the original MQ nor the SMS paper. The cubic-phase equations are given in their standard form; check them against the source before implementation.
- I found no source quantifying sinusoidal-model artefacts on polyphonic material at specific shift sizes.

---

## 7. Stereo and multichannel coherence in phase-vocoder processing

### Takeaway
Processing L and R independently lets each channel's phase evolve separately. That alters inter-channel phase (and therefore level) relations, giving a wider, more diffuse image, weaker mono compatibility and a less clear centre.

The cure is to share the phase decisions between channels:
- linked processing ("channels together");
- mid/side or sum/difference processing;
- post-alignment, for example cross-correlation at transients.

A per-bin common rotation preserves inter-channel phase and level differences exactly.

### Cited Findings
- [VENDOR DOC: Rubber Band]
  - "ChannelsApart" (the default) processes each channel for maximum individual fidelity "at the expense of synchronisation". The result is a wider, more diffuse image and weaker mono compatibility.
  - "ChannelsTogether" trades some per-channel fidelity for synchronisation. It keeps centre clarity and mono compatibility and reduces stereo width.
  — [Rubber Band docs](https://breakfastquay.com/rubberband/code-doc/classRubberBand_1_1RubberBandStretcher.html)
- [PAPER: Roberts & Paliwal, ICSPCS 2018, search-snippet level; exact title unverified]
  - Independent TSM of channels breaks the left/right phase relationship and distorts the stereo field.
  - They propose a post-stretch phase adjustment, which works at fast rates but suffers at slow time scales and with independent channels.
  - Keywords include sum/difference and mid/side processing.
  - Metrics: Stereo Phase Coherence (linked to perceived width) and Balance.
  — [Griffith SPL PDF](https://maxwell.ict.griffith.edu.au/spl/publications/papers/icspcs18_roberts_stereotsm.pdf)
- [PAPER: Ravelli, Sandler & Bello 2005, citation plus snippet] "Fast implementation for non-linear time-scaling of stereo signals", DAFx-05, pp. 182–185. It aligns the channels by cross-correlation at transient onsets, raising inter-channel coherence. — [Petkov & Kleijn refs](https://doi.org/10.21437/Interspeech.2007-555); [Roberts & Paliwal snippet](https://maxwell.ict.griffith.edu.au/spl/publications/papers/icspcs18_roberts_stereotsm.pdf)
- [PATENT, snippet] Phase-change amounts differ between frequency components and between stereo channels, which can prevent high-quality stretching. — [US 8,296,143](https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/8296143)
- [PAPER: Driedger & Müller 2016] The TSM review does not discuss stereo. — [review](https://www.mdpi.com/2076-3417/6/2/57)
- [ESTABLISHED, derivation] Common rotation preserves inter-channel relations:
  - Apply Y_c(k) = X_c(k)·e^(jΘ(k)) with the same Θ(k) for every channel c.
  - Then Y_L(k)·Y_R*(k) = X_L(k)·X_R*(k): the inter-channel phase difference and level difference of every bin are preserved exactly.
  - The same holds for frequency-domain peak shifting if both channels share one peak set, one set of region boundaries, the same shifts S_l and the same phasors Z_u.

### Inferences
- [HYPOTHESIS] Make ZYGOTE PITCH channel-linked by default:
  - Compute peaks, regions, IF and the rotation Θ(k) from a reference spectrum. Candidates: the mid channel (L+R)/2, or the power sum |X_L|² + |X_R|² with the phase of the stronger channel per bin.
  - Apply that same rotation and the same shifts to every channel.
  - Offer "independent" processing only as an option for wide or decorrelated sources.
- [HYPOTHESIS] Mid/side processing alone does not guarantee coherence if M and S are processed independently. The fix is the same: share the rotation between M and S.
- [HYPOTHESIS] Seed any deterministic pseudo-random phase (for PGHI's small coefficients) identically across channels for correlated content. Otherwise the noise floor decorrelates and widens.

### Gaps
- The full Roberts & Paliwal paper could not be read (server timeout), so its method details and exact title are unverified.
- I found no peer-reviewed listening study comparing linked, M/S and independent PV pitch shifting.

---

## 8. Method comparison: window, hop, algorithmic latency, complexity, robustness to polyphony, quality at ±1 / ±5 / ±12 / ±24 semitones

### Takeaway
No single method covers all cases:
- PV variants scale best to polyphony and large shifts but pay N samples of latency and risk phasiness.
- PSOLA is best on clean monophonic voice at small-to-medium shifts, with low latency.
- Delay lines are the cheapest and fastest but degrade quickly beyond a few semitones.
- PGHI-type phase integration is the published state of the art for polyphonic stretching.

The quality columns below are mostly [HYPOTHESIS]/[LORE] anchored on the few published data points. The ZYGOTE PITCH test suite must replace them with measurements.

### Cited Findings
- [ESTABLISHED, derivation] Streaming STFT/OLA latency:
  - Output sample t is complete only after every frame covering it has been processed. The last such frame ends at input index ≤ t + N − 1.
  - So the constant algorithmic latency is **N − 1 samples**, whatever the hop. Plugins usually report N.
  - Centred time differences (PVDR) add H_a. A resampler adds its group delay.
  - At 48 kHz: N = 1024 → 21.3 ms; 2048 → 42.7 ms; 4096 → 85.3 ms.
- Published anchors:
  - PVDR at α ∈ {1.5, 2} beats the classical PV, élastique PRO and Melodyne 4, and roughly ties IRCAM TS ([PVDR](https://arxiv.org/abs/2202.07382)).
  - Laroche–Dolson scaled locking leaves residual phasiness for α > 3 ([LaroD97](https://www.ee.columbia.edu/~dpwe/papers/LaroD97-phasiness.pdf)).
  - Petkov & Kleijn tested only factors 1.2 and 0.8 ([Interspeech 2007](https://doi.org/10.21437/Interspeech.2007-555)).
  - The CQT method was demonstrated up to an octave ([JAES 2013](https://aes2.org/publications/elibrary-page/?id=16871)).
  - Derrien reports contraction as more signal-dependent ([DAFx-07](https://dafx.de/paper-archive/details/ycBIOtuIpgqXPSFM7I3usQ)).
  - WSOLA shows warbling on polyphony and doubling or skipping on transients ([review](https://www.mdpi.com/2076-3417/6/2/57)).

**Configuration, latency and complexity.** Latency is at 48 kHz.

| Method | Typical window / hop | Algorithmic latency | Complexity per output sample | Polyphony |
|---|---|---|---|---|
| Delay-line (2 taps) | W = 20–50 ms; continuous | ≈ W/2 average, W max (10–50 ms) | O(1): 2 interpolated reads | Poor: comb filtering on any correlated content |
| WSOLA | N ≈ 50 ms, H_s = N/2, Δ_max ≈ 25 ms [review] | ≈ N + Δ_max ≈ 75 ms (shorter for speech settings) | O(N·Δ_max/H) correlation; FFT correlation is cheaper | Poor to fair (warble) |
| TD-PSOLA | 2 periods per grain; pitch-synchronous | ≈ 1–2 periods + F0 detector (≈ 15–35 ms for F0 ≥ 60–70 Hz) | O(1) to O(grain) + F0 tracking | Fails |
| PV + identity locking (TSM + resample) | N = 2048–4096, H = N/4 (or N/2 with peak-only unwrapping) | ≈ N + resampler (43–85 ms + ~1–2 ms) | 2 FFTs per hop; cost ∝ ρ upward | Good |
| PV peak shifting (direct FD) | N = 2048, H = N/4 for fractional shifts | ≈ N (43 ms) | 2 FFTs per hop + O(N); constant in ρ | Good (lobe overlap at dense spectra) |
| PVDR / PGHI (TSM + resample) | Hann 4096, M = 8192, a_s = 1024 [PVDR] | ≈ N + a_a + resampler (≈ 107 ms) | 2 FFTs per hop + O(M log M) heap | Very good |
| HP-TSM (Fitzgerald HPSS + PV + OLA) | PV 2048/512; OLA short; medians ≈ 10 [toolbox] | N + centred-median look-ahead (≥ 100 ms) | 2 STFT paths + median filters | Very good, transient-friendly |
| CQT translation | B = 12–48 bins per octave; long LF atoms | ≥ 0.3 s at 50 Hz (B = 12) | NSGT/CQT transforms, large constants | Good (up to one octave demonstrated) |
| Sinusoidal / HNM | N = 2048–4096 + tracking | ≈ N + H (≈ 53 ms) | O(partials) synthesis + peak picking | Monophonic only (tracking) |

**Expected quality by shift size and main artefacts.** These columns are [HYPOTHESIS] unless the cell names a source.

| Method | ±1 st | ±5 st | ±12 st | ±24 st | Main artefacts |
|---|---|---|---|---|---|
| Delay-line (2 taps) | Good (f_g ≈ 2 Hz) | Fair (f_g ≈ 8–11 Hz roughness) | Poor (f_g 17–33 Hz) | Unusable (f_g 25–100 Hz) | Flanging, "doubling", AM at f_g |
| WSOLA | Good | Good (mono) | Fair | Poor | Transient doubling or skipping, warble |
| TD-PSOLA | Excellent (voice) | Very good (voice) | Up: good; down: buzzy (overlap 2ρ = 1) | Up: fair; down: gaps (overlap 0.5) | Buzziness at low ρ, tonal noise, mark errors |
| PV + identity locking | Very good (α ≈ 1) | Good | Fair–good | Residual phasiness (α = 4 > 3) [LaroD97] | Phasiness, smearing, pre/post-echo |
| PV peak shifting | Very good | Good | Good | Fair | Side-lobe mis-assignment, AM on fractional shifts, noise artefacts [Petkov] |
| PVDR / PGHI | Excellent | Very good | Very good (α = 2 competitive [PVDR]) | Good? (untested) | Stretched transients; less natural on voice [PVDR] |
| HP-TSM | Excellent | Very good | Very good | Good? | Mask leakage, OLA doubling (masked) |
| CQT translation | Very good | Very good | Good [JAES] | Unknown | Latency, LF smearing |
| Sinusoidal / HNM | Excellent (voice) | Very good (voice) | Good (voice) | Fair | Metallic noise, tracking errors |

### Inferences
- [HYPOTHESIS] The table supports a three-path architecture:
  - a low-latency time-domain path for live and monitoring use;
  - a constant-cost peak-shifting PV as the default;
  - a PGHI + HPS + multi-resolution path as the high-quality mode.
- [HYPOTHESIS] Large *downward* shifts (−12 and −24 st) are the weakest area for almost every method. The design should give them extra attention: shorter effective windows, phase resets, envelope-aware noise handling.

### Gaps
- No published source gives per-semitone quality for most methods. The quality columns must be measured; see the tests in Section 9.

---

## 9. Implications for ZYGOTE PITCH: what to implement first (low-latency, balanced and high-quality paths), equations, parameters, phase-locking variant, and verification tests

### Takeaway
Implement these, in this order:
1. **Path B (balanced, default):** direct frequency-domain peak shifting with Laroche–Dolson regions refined after Petkov & Kleijn, a cumulative per-peak phasor, and identity locking. Constant cost, about 43 ms latency, independent formant control.
2. **Path L (low latency):** pitch-synchronous TD-PSOLA for confident monophonic voice, with a correlation-spliced dual-delay-line fallback.
3. **Path Q (high quality):** PGHI/PVDR phase integration, made deterministic, with transient handling and optional HPS and multi-resolution.

An adaptive selector works *within* a user-chosen latency mode, so the reported latency stays constant. Every path ships with a measurable test battery derived from the papers' own stimuli: the Laroche–Dolson chirp, the half-bin worst case, the PVDR sinusoid + chirp + impulse, and CCR/MUSHRA listening tests.

### Cited Findings
These are the facts the proposal rests on. Each is sourced in Sections 1–8.
- Fractional frequency-domain shifts with linear interpolation need 75% overlap (worst-case side-bands −51 dB versus −21 dB at 50%). The phasor Z_(u+1) = Z_u·e^(jΔω_(u+1)·R) supports frame-varying shifts. Cost does not depend on ρ. — [LaroD99](https://www.ee.columbia.edu/~dpwe/papers/LaroD99-pvoc.pdf)
- Peak rule: larger than 2 neighbours on each side. Region boundaries at the midpoint or the minimum bin. Identity locking costs one complex multiply per bin; scaled locking with β = α is better at 75% overlap. Integer-α stretching needs no unwrapping. — [LaroD97](https://www.ee.columbia.edu/~dpwe/papers/LaroD97-phasiness.pdf)
- Lobe-aware regions, 2× zero-padding plus parabolic interpolation, discarding out-of-band coefficients, phase reset on energy jumps, and LPC-residual shifting for formants. — [Petkov & Kleijn 2007](https://doi.org/10.21437/Interspeech.2007-555)
- PGHI-PV parameters (Hann 4096, M = 8192, a_s = 1024, tol 10⁻⁶), centred differences with one-frame look-ahead, competitive listening results, weaker on voiced speech. — [PVDR](https://arxiv.org/abs/2202.07382)
- PGHI uses random phase below tol; redundancy 8 is a good compromise. — [PGHI](https://ar5iv.labs.arxiv.org/html/1609.00291)
- HP-TSM: PV 2048/512 plus short OLA, medians of length 10. — [TSM toolbox](https://dafx14.fau.de/papers/dafx14_jonathan_driedger_tsm_toolbox_matlab_imple.pdf)
- Channel linking preserves centre clarity and mono compatibility. — [Rubber Band docs](https://breakfastquay.com/rubberband/code-doc/classRubberBand_1_1RubberBandStretcher.html)
- Listening-test methods used in the field: the CCR scale (ITU-T P.800) and MUSHRA (ITU-R BS.1534-3), both used by PVDR. — [PVDR](https://arxiv.org/abs/2202.07382)

### Inferences (concrete proposal: all [HYPOTHESIS] unless tagged)

#### Path B: balanced (default; latency N − 1 = 2047 samples ≈ 42.6 ms at 48 kHz)

**Setup**
- Analysis: periodic Hann, N = 2048, zero-padded to M = 4096 (Petkov's 2× oversampling for peak location), H = 512 (75%). For 88.2/96 kHz, double N and H to keep the same time and frequency resolution.
- Synthesis: periodic Hann, weighted overlap-add, scaled by 2/3 (Σ w² = 3/2 at H = N/4) [ESTABLISHED].

**Peak picking (per frame, on |X| in dB)**
- Bin k is a peak if both hold:
  - |X(k)| > |X(k±1)| and |X(k)| > |X(k±2)| (Laroche–Dolson, applied to the 2× padded grid);
  - |X(k)| > T_abs, a floor around −90 dBFS to be tuned.
- Side-lobe rejection (cheap Petkov approximation): drop a peak that lies within the main-lobe half-width of a stronger peak (±2 analysis bins, i.e. ±4 padded bins) and is at least about 30 dB below it.
- Region boundaries: the minimum-magnitude bin between neighbouring peaks. This is Laroche–Dolson's alternative rule and is fairer to peaks of unequal size than the midpoint.

**Peak frequency**
- ω_l = 2π(k_l + p_l)/M, with p_l = ½·(a − c)/(a − 2b + c) on dB values.

**Shift**
- Target ω′_l = ρ_l·ω_l. ρ_l can vary per peak (harmonizer, formant logic) and per frame (automation).
- Δω_l = ω′_l − ω_l; integer bin offset S_l = round(Δω_l·M/2π).
- For each bin k in region R_l: Y(k + S_l) += Z_l,u·X(k).
- Drop anything shifted below DC or above Nyquist (Petkov's choice, better for periodic spectra).

**Phasor**
- Z_l,u = Z_(l′,u−1)·e^(jΔω_l·H), where l′ is the predecessor peak: the dominant peak of the region in frame u−1 that contained k_l (Laroche–Dolson tracking).
- Track continuation requires |k_l − k_l′| ≤ the main-lobe width (Petkov). Otherwise start the track with Z = 1.
- Because Z uses the *exact* Δω_l, the output frequency is exact even though the magnitude lobe is placed at an integer bin offset. The residual misplacement (≤ ½ padded bin = ¼ analysis bin) acts like the worst case analysed by Laroche & Dolson, but smaller. Test T-B2 must confirm that the AM side-bands stay at or below −50 dB.
- Optional refinement: linear interpolation of the region by the fractional part, valid at 75% overlap.

**Phase-locking variant**
- Identity locking, which is implicit in the region-wide rotation.
- Variant B+: scaled locking with β = α_equiv. This applies only in the TSM sub-mode used for the integer-octave special case: ρ = 2 or 4, TSM with φ_s = α·φ_a, no unwrapping, θ_k constant.

**Onsets**
- Reset Z_l,u = 1 for regions in frames where the band energy ratio E_u/E_(u−1) exceeds a threshold. The threshold value (for example 4, i.e. +6 dB) and the bands must be tuned.
- Optional bin-wise refinement with Röbel-style group-delay detection.

**Noise regions**
- Do not lock regions that have low peak prominence or high local spectral flatness; Petkov reports noise artefacts tied to locking. Shift these bins with per-bin propagation instead, or leave them unshifted when "breath/noise preservation" is on.

**Formants**
- Multiply the shifted spectrum by Γ(k)/Γ^Shift(k) (Driedger–Müller eq. 36). The envelope estimator is covered in the formant notes.

**Stereo**
- Compute peaks, regions and phasors once from the mid/power-sum reference and apply them identically to L and R (Section 7).

**Tests for Path B**
- **T-B1, Laroche–Dolson chirp test:** a constant-amplitude chirp sweeping 10 bins over 10·N samples, shifted by every ratio in {2^(±1/12), 2^(±5/12), 2, 0.5, 4, 0.25}. Pass: envelope ripple ≤ 0.5 dB (target to be tuned), no phase jumps at bin crossings.
- **T-B2, half-bin worst case:** sinusoids placed so that Δω falls exactly halfway between bins. Pass: side-bands ≤ −50 dB relative to the carrier (Laroche–Dolson predict −51 dB at 75% overlap).
- **T-B3, frequency accuracy:** stationary sinusoids from 50 Hz to 15 kHz at all target shifts. Pass: |error| < 0.1 cent, measured with a long-window parabolic estimate.
- **T-B4, close partials:** two partials 1.5–3 bins apart. Measure leakage and intermodulation products. Compare the 2+2-neighbour rule with the lobe-aware rule.
- **T-B5, vertical coherence:** a pulse train or glottal-like source with harmonics in known phase. Compare crest factor and waveform correlation against an analytically synthesised ideal shift. This is a phasiness proxy.
- **T-B6, transients:** castanets, clicks and plosives. Measure pre-echo energy in the 20 ms before the onset, attack time (10–90%), and the number of peaks per onset (doubling). Compare with and without onset resets.
- **T-B7, automation (Case G):** a glide from −12 to +12 st over 2 s and step changes. Pass: no sample-difference outliers (second difference above a k·RMS threshold), smooth F0 trajectory, no level jumps above 0.5 dB.
- **T-B8, noise:** shift white and pink noise and breath recordings. Pass: no tonal peaks (spectral peakiness metric) and spectral tilt within tolerance.
- **T-B9, stereo:** panned sources and decorrelated stereo noise. Measure the per-bin inter-channel phase-difference error, mono-sum energy change and stereo phase coherence (the metric from Section 7).
- **T-B10, latency and determinism:** an impulse comes out at exactly the reported latency. Output is bit-identical across runs and across host block sizes (32–4096).

#### Path L: low latency (live/tracking; about 10–35 ms depending on F0_min and detector)

**Engine L1 (voiced, monophonic, confident F0): TD-PSOLA**
- Causal pitch marks at local maxima of the low-passed signal or epoch estimates, constrained to one per period.
- Grains: Hann of length 2P_i. Synthesis marks: t_s(j+1) = t_s(j) + P/ρ. Grain choice: nearest analysis mark. Normalise by the local Σ of synthesis windows.
- For ρ < 0.5, lengthen grains to keep overlap ≥ 1.5, or hand off to Path B.
- Formant shift: resample each grain by γ_f [LORE].
- Unvoiced frames: pass through unshifted.

**Engine L2 (fallback for polyphonic, unvoiced or low-confidence input): dual delay line**
- W = 1440 samples (30 ms at 48 kHz), two taps, Hann (amplitude-complementary) crossfade.
- At each wrap, the new delay is chosen within ±240 samples (±5 ms) at the maximum normalised cross-correlation (WSOLA principle).
- Latency ≈ W/2 on average. To keep the reported latency fixed, pad to W.

**Tests for Path L**
- **T-L1:** F0 accuracy < 1 cent for synthetic glottal trains at 80, 160 and 320 Hz, shifts ±1, ±5 and ±12 st.
- **T-L2:** envelope preservation. Log-spectral distance between input and output envelopes ≤ 1–2 dB at ±5 st (target to be tuned).
- **T-L3:** click-free glides (as in T-B7).
- **T-L4:** comb-filter ripple of L2 on noise and chords. The spliced version must show lower ripple (smoothed log-spectrum deviation) than a blind splice.
- **T-L5:** latency equals the reported value.
- **T-L6:** switching between L1 and L2 is click-free and aligned by correlation.

#### Path Q: high quality (mixdown / "HQ" mode; latency ≈ N + a_a + resampler ≈ 5200 samples ≈ 108 ms at 48 kHz)

**Core**
- PVDR (Algorithm 1 in Section 2): Hann N = 4096, M = 8192, a_s = 1024 (redundancy 8, as recommended for PGHI), a_a = round(a_s/α), tol = 10⁻⁶. Centred Δ_t and Δ_f.
- TSM by α = ρ, then a high-quality polyphase windowed-sinc resampler with anti-alias cut-off at f_s/(2ρ) for ρ > 1. A specific design (for example 64 taps per phase, Kaiser β ≈ 9) is a [HYPOTHESIS] to be validated by aliasing tests.
- Alternatively, use PGHI's frequency-direction integration *inside* the Path-B peak shifter (integrate inter-bin phase from the shifted peak outwards). This is untested.

**Determinism**
- Hash-based phase below tol; stable heap ordering by (magnitude, bin index).

**Transients**
- Röbel-style bin-wise reset using the Δ_f already computed, which is the PVDR authors' own suggestion.
- Or HPS split: a causal or limited-look-ahead median (ℓ_h ≤ 4 frames) plus a short OLA path (N_p = 256–512) for the percussive layer.

**Multi-resolution (for |shift| ≥ 12 st)**
- Two STFTs, 4096 below about 800 Hz and 1024 above, with complementary spectral crossovers (Derrien / Rubber Band R3 idea).

**Voice sub-mode**
- Shape-invariant harmonic phase: lock harmonic phases to the F0-track phase, after Quatieri–McAulay / Röbel 2010. This addresses PVDR's admitted weakness on voice.

**Tests for Path Q**
- **T-Q1:** the PVDR stimulus (sinusoid + exponential chirp + impulse). Pass: impulse peak-to-RMS within 3 dB of input; no AM on the chirp.
- **T-Q2:** CCR (ITU-T P.800) and MUSHRA (BS.1534-3) listening tests of Paths Q, B and L at ±1, ±5, ±12 and ±24 st, on voice, mix and drum items. Anchors: a plain PV and a delay line.
- **T-Q3:** determinism and block-size invariance, bit-exact.
- **T-Q4:** worst-case CPU per frame. Measure heap operations on dense noise, which the PGHI paper notes is the slow case. Pass: below 50% of the real-time budget at 48 kHz with 64-sample buffers.
- **T-Q5:** aliasing. Sweep at +24 st; measure mirrored components below −90 dB.

#### Adaptive selector (operates inside a fixed-latency mode)

**Features (per frame, deterministic)**
- Periodicity confidence (YIN-type aperiodicity) and F0.
- Polyphony index: significant peaks not explained by one harmonic series.
- Transientness: energy ratio, or the share of energy in bins whose group-delay centroid lies inside the frame.
- Noisiness: spectral flatness.
- |shift| in semitones.
- Formant settings.

**Rules**
- Live mode: L1 if confidence > θ_v and polyphony ≤ 1; otherwise L2.
- Balanced mode: Path B, with a voice sub-mode (shape-invariant phases) when the input is monophonic.
- HQ mode: Path Q. Multi-resolution on when |shift| ≥ 12. HPS on when transientness is high.

**Switching**
- Run the candidate engines in parallel, aligned to one reported latency.
- Crossfade over 20–50 ms, starting at a cross-correlation maximum.
- Hold decisions for ≥ 200 ms (hysteresis).
- Keep the *reported* latency constant within a mode. Hosts set delay compensation at configuration time, so changing latency at runtime is risky [LORE].

**Selector tests**
- **T-S1:** a decision log on labelled corpora (solo voice, choir, mixes, drums) against the intended rule outcomes.
- **T-S2:** forced switching every 300 ms on sustained material. Pass: no clicks; comb-filter ripple below threshold.
- **T-S3:** the latency reported by each mode matches the measured latency.

### Gaps
- The proposal relies on several items that are verified only at abstract level or not at all:
  - Röbel 2003's detector thresholds.
  - PVSOLA's resynchronisation rule.
  - The exact CQT phase update.
  - PGHI's Hann γ constant.
  - The scaled-locking β rule of the TSAP journal version.
  
  Read these primary sources before implementing the corresponding features.
- Every numeric pass/fail threshold above is a starting proposal. None comes from a paper, except the −51 dB half-bin side-band figure (Laroche & Dolson 1999) and the PVDR stimulus and parameters.
- Commercial references named in the brief (MetaPitch, élastique PITCH, SoundShifter, Little AlterBoy, Melodyne) were not researched here. Only élastique PRO, IRCAM Lab TS and Melodyne 4 appear, as comparators in PVDR's listening test.
