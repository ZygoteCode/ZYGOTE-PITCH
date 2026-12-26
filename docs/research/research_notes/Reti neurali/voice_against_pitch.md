# How one voice changes with pitch, and what a model could learn from it

**Takeaway**
1. The "move harmonics, freeze the envelope" ideal is incomplete, but the within-person change depends on vowel, sex, register and training; no single curve was found.
2. F1 follows F0: about +30 % per octave in women's speech, about 0 in men's; classical sopranos at high notes lock R1 to F0.
3. No study found that gives the preferred formant follow for +-3, +-5 or +-12 semitones; the one singing test found gained about 1.4 points out of 100.
4. No dB figure found for a learned envelope prior against true envelope at 300-800 Hz; this has to be measured on synthetic voices with a known envelope.
5. The prediction idea is plausible but unproven: validate it first on same-singer pairs, with a listening test.

**Marking.** "verified" = the page or PDF was opened and read (HTML pages through an automatic page summariser; the two ISCA PDFs as extracted text). "not re-checked" = seen only in a search-result excerpt. "Derived" = my arithmetic. Search budget: about 18 searches and fetches. Envelope methods already covered in `formant_envelope_methods.md` are not repeated.

## 1. Voice source against F0

- In a large study of talkers of different ages and both sexes (Iseli, Shue, Alwan, JASA 2007), H1*-H2* rises with F0 for low-pitched talkers (F0 below about 175 Hz). For high-pitched talkers it depends on F1 or vowel height instead. No dB-per-octave slope was read. https://typeset.io/pdf/age-sex-and-vowel-dependencies-of-acoustic-measures-related-1wg9yhqwru.pdf (not re-checked)
- In the same abstract, age effects are stronger for men, vowel effects stronger for women, and high-pitched talkers show no significant sex difference in H1*-H2* or H1*-A3*. Same URL (not re-checked)
- In speech, H1-H2 is reported as largest (laxest voice) in the middle of a speaker's range and smaller towards both limits, where the voice is tenser or creakier (Kuang and Liberman). The relation with F0 is therefore not monotonic. https://www.ldc.upenn.edu/sites/www.ldc.upenn.edu/files/interspeech2016-pitch-range%20perception.pdf (not re-checked)
- Male operatic singers: glottal contact quotient correlates with SPL in the chest mechanism (M1) and with F0 in falsetto (M2); it is generally below 50 % in M2 and can reach 70 % in M1 (Henrich and colleagues). https://www.phys.unsw.edu.au/jw/reprints/m1m2.pdf (not re-checked; the excerpt did not tie the claim firmly to this link)
- Level: Titze and Sundberg (1992) give an SPL rise of 8-9 dB per octave of F0, under the condition that lung pressure rises in proportion to phonation threshold pressure. It is not a rule for any performance. https://iro.uiowa.edu/esploro/outputs/journalArticle/Vocal-intensity-in-speakers-and-singers/9984719570502771 (not re-checked)
- Soft phonation: SPL is set mainly by the fundamental; loud phonation: mainly by overtones (Gramming 1991). Level and tilt are therefore coupled. https://pmc.ncbi.nlm.nih.gov/articles/PMC4782147 (not re-checked; excerpt attribution uncertain)

**Gaps:** no figures with between-person spread for spectral slope, open quotient per octave, singer's formant, breathiness (HNR/CPP), jitter or vibrato against F0.

## 2. Formants against F0, within one person

**Speech** (Chladkova, Boersma, Podlipsky, Interspeech 2009; 9 Czech women, 9 men; low, normal, high intended pitch). https://www.fon.hum.uva.nl/paul/papers/IS090423.PDF (verified)
- High/Low F0 ratio 1.37 (95 % CI 1.24-1.50).
- Women raised F1 by a factor of 1.125 (CI 1.07-1.18) between Low and High. Men: CI 0.95-1.03, slightly or not at all.
- Derived: women about +30 % F1 per octave; men between about -11 % and +7 % per octave.
- F2 also changed with intended pitch, without a sex interaction (size not read). Female F2 range grew by 1.06.
- The authors attribute the female F1 rise to sparse harmonic sampling (speakers keeping vowels clear), not only to larynx height. It is partly behaviour, not anatomy.

**Singing** (Santacruz et al., Applied Sciences 2017; 76 sustained notes, 4 untrained amateurs, 2 men and 2 women, vowels a e i o u). https://www.mdpi.com/2076-3417/6/11/368 (verified)
- Linear model F1' = F1 + A x dF0, with A = 0.89 (harmonic part) and 0.84 (residual).
- Derived: one octave up from 200 Hz gives about +178 Hz on F1.
- F2 and F3 are modelled with a logarithmic/exponential relation to the new F1; F3 varies less than F2.
- Bandwidths, gain and slope showed no meaningful pitch relation and were held constant.
- Shifts under about a fifth gave changes too small to notice.
- Caution: a very small sample, and formant measurement at high F0 is itself biased towards harmonics, which can inflate A.

**Trained singers** (Henrich, Smith, Wolfe, JASA 2011; 22 classical singers, resonances measured by external acoustic excitation, so not read from the harmonics). https://hal.science/hal-00569451 and https://www.phys.unsw.edu.au/jw/reprints/SATB.pdf (not re-checked)
- Sopranos generally tune R1 to F0 in the upper range (100 % follow, roughly, once F0 passes the speech value of R1); many also tune R2 to 2F0.
- Altos use R1:F0 or R1:2F0. Tenors and baritones use R1:2F0 and R1:3F0 over part of the range.
- So the follow is vowel-dependent and piecewise: it starts where a harmonic meets a resonance. A single global percentage cannot express it.

## 3. Listener studies and pitch-dependent timbre models

**Assmann, Dembling, Nearey, Interspeech 2006** (STRAIGHT; sentences from 2 men and 2 women; 10 mean-F0 steps 60-450 Hz crossed with 10 formant-mean steps 850-2500 Hz; 10 listeners in the naturalness group). https://www.isca-archive.org/interspeech_2006/assmann06_interspeech.pdf (verified)
- Matched F0/formant combinations sounded more natural than mismatched ones; naturalness correlated r = 0.83 with distance from the natural F0-formant regression line.
- Formant position explained more variance in naturalness (r2 = 0.65) than F0 (r2 = 0.35).
- This covariation is across speakers (men, women, children). It supports changing formants when the goal is to sound like a different, plausible person; it does not tell how much to move them to remain the same person.

**Santacruz et al. 2017, listening test** (23 listeners, 0-100 scale; proposed envelope change vs Logic Pro X vs PSOLA with formant preservation). https://www.mdpi.com/2076-3417/6/11/368 (verified)
- Isolated notes, all listeners: 61.4 / 60.8 / 60.0.
- Headphones, melodies: 52.6 / 47.3 / 47.9.
- Headphones, musically professional listeners: notes 65.2 / 58.0 / 54.7; melodies 55.9 / 46.5 / 43.9.
- Listeners with elementary background on headphones preferred the other two on notes (53.9 vs 58.6 and 58.8).
- Reading: the gain exists mostly for trained ears on headphones, and the test is small.

**Singing synthesis.** Work comparing deep-learning envelope predictors for singing synthesis exists (https://arxiv.org/pdf/1903.01161, not re-checked), and multi-frame F0-adaptive analysis has been proposed (https://staff.aist.go.jp/m.goto/PAPER/SAPA2012nakano.pdf, not re-checked). No study was found that isolates the listening gain of "pitch-dependent timbre" in Vocaloid, HMM, NPSS or MIDI-to-voice systems.

**Gap:** no preferred follow percentage at +-3, +-5, +-12 semitones.

## 4. Envelope estimation at high F0

- True Envelope was reported to over-estimate low-frequency amplitude for high-pitched speech (Voice Conversion Challenge 2016 entry, which added a correction). https://www.cstr.inf.ed.ac.uk/downloads/publications/2016/0305.PDF (not re-checked)
- Penalised envelope estimation was proposed to do better than older methods on high-pitched and noisy signals, using pitch and voicing information. https://www.di.ens.fr/~cappe/Publications/Self-archive/env99.pdf (not re-checked; attribution from a multi-result excerpt)
- Vibrato as extra sampling: the vocal tract filter can stay fairly stable while vibrato moves the harmonics, which multi-frame estimators exploit (Degottex, Ardaillon, Roebel, "Simple multi-frame analysis methods..."). https://www.aminer.cn/pub/57a4e901ac44365e35c94c89/multi-frame-amplitude-envelope-estimation-for-modification-of-singing-voice (not re-checked)

**Gap:** no verified dB gains for multi-frame, GMM or neural priors. Synthetic source-filter data with known envelopes (several F0 values, vibrato, vowels) would give this number directly.

## 5. Datasets: same person, many pitches

| Name | Size | Licence | Address | Status |
|---|---|---|---|---|
| GTSinger | 20 professionals, 9 languages, 80.59 h singing + 16.16 h speech; control and technique versions in the same key, falsetto version may be raised | CC BY-NC-SA 4.0 | https://arxiv.org/html/2409.13832v8 | verified |
| CVT vocal modes set (2026) | 4 singers over their entire range, 4 modes, 3,752 samples, 4 microphones | CC BY-NC-SA 4.0 | https://zenodo.org/records/14276415 (paper https://arxiv.org/abs/2601.18339) | not re-checked |
| M4Singer | 20 professionals, 29.77 h (size verified in GTSinger table) | CC BY-NC-SA 4.0 | https://arxiv.org/pdf/2402.13071 | licence not re-checked |
| OpenSinger | 66 singers, 50 h (size verified in GTSinger table) | CC BY-NC-SA 2.0 | https://arxiv.org/pdf/2402.13071 | licence not re-checked |

- GTSinger notes fall mostly between MIDI 50 and 70 (D3-B4), with narrow per-singer ranges in the examples given (e.g. G3-A4): little coverage of 500-800 Hz. https://arxiv.org/html/2409.13832v8 (verified)
- M4Singer and OpenSinger are song corpora: pitch varies, but vowel and pitch are not controlled.
- All four are non-commercial. Whether weights trained on them may ship in an AGPL plug-in needs a separate legal reading.

## 6. Implications for the two ideas (my inferences, not findings)

- **Pitch-conditioned warp/gain/noise model.** Predict small corrections, default to zero change, and fade them in above about a fifth. Condition on vowel (or envelope shape), absolute source and target F0, and shift direction; semitones alone are insufficient. Offer it as an amount control.
- **Check before any training:** on VocalSet scales, compare the real envelope of the same singer at the target pitch with (a) frozen envelope, (b) a simple F1-follows-F0 rule, (c) a small model. If (c) does not beat (b) clearly on unseen singers, stop.
- **Envelope prior at high F0.** This has a cleaner target and measurable ground truth, so it is the lower-risk experiment. Its baseline should include multi-frame vibrato fitting, not only true envelope.
