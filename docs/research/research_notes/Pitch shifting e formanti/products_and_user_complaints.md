# Pitch & formant processors: product landscape, documented features, user/reviewer complaints

Research notes for ZYGOTE PITCH, an original pitch and formant processor built on the ZIPTA architecture. Compiled 2026-12-20. Status: COMPLETE for this pass. The gaps are listed per section.

**Label legend.** [VENDOR DOC] = vendor product page, manual or help centre ("via retailer" = vendor copy reproduced by a shop). [REVIEW: source]. [FORUM: source]. [ESTABLISHED] = well-known DSP fact stated by a technical source. [HYPOTHESIS] = my own technical inference, not stated by any source. [LORE] = widely repeated advice whose origin I could not pin down. **"via snippet"** = the wording comes from a search-engine summary of that URL and the page itself was not fetched, so confidence is lower. **"unverified"** = could not confirm.

**Method and limits.** About 32 tool calls. Pages fetched in full: Slate MetaPitch manual, SOS Waves Vocal Bender review, SOS "Creative Pitch Processing" (John Walden), reaper.blog stress test, a Steinberg forum thread and a Waves forum thread. Gearspace returned HTTP 403 to the fetcher, so its content appears only via snippets. No Reddit threads surfaced in search. KVR and MusicTech reviews were not fetched. The forum side of the complaint catalogue is therefore thinner than the vendor side; see the Gaps sections. Adjacent notes in this folder cover algorithms (`pitch_shifting_algorithms.md`), envelope methods (`formant_envelope_methods.md`), pitch tracking (`pitch_tracking_voice_analysis.md`) and validation (`neural_and_validation.md`). This file does not repeat them.

---

## Q1. Product landscape: which job does each product actually do?

### Takeaway
The named products do at least eight different jobs. Only one subset compares directly with a pitch+formant shifter: MetaPitch, élastique Pitch, Little AlterBoy, Vocal Bender, UltraPitch, plus the formant sections of RX Time & Pitch, Ableton Complex Pro and Logic Flex Pitch. Four other groups share building blocks but must not be benchmarked as equivalents:
- tuners: Auto-Tune, Waves Tune Real-Time, Melodyne, Flex Pitch;
- time-stretch engines and libraries: élastique SDK, Rubber Band, SoundTouch, iZotope Radius, Ableton warp;
- harmonizers and pitch delays: Eventide H910/H949, PitchLoop89, Kilohearts;
- vocoder and voice-synthesis suites: VocalSynth.

### Cited Findings

The taxonomy below is a working taxonomy for this project [HYPOTHESIS]. Products are assigned to it from their own documentation.
- **A.** Real-time pitch shifting: fixed or automated transposition.
- **B.** Pitch correction (tuning): detects f0 and moves it toward target notes.
- **C.** Formant shifting: moves the spectral-envelope resonances independently of f0.
- **D.** Time stretching. Many engines pitch-shift by stretching and then resampling.
- **E.** Harmonizing and pitch-shift delays.
- **F.** Voice conversion or vocal-tract modelling.
- **G.** Vocoding, robot and monotone effects.
- **H.** Offline note-level editing.

| Product | Category (from docs) | Evidence |
|---|---|---|
| Slate MetaPitch | A + C + G ("Robotic" mode, MIDI note) | [VENDOR DOC](https://docs.slatedigital.com/MetaPitch/MetaPitch.html) |
| zplane élastique Pitch 2/2.5 | A + C | [VENDOR DOC, via snippet](https://products.zplane.de/products/elastiquepitch/page/2/?et_blog) |
| Soundtoys Little AlterBoy | A + C + G (Robot, MIDI) | [VENDOR DOC: manual copy](https://r2.gear4music.com/media/70/702833/download_702833.pdf) |
| Waves Vocal Bender | A + C + G (Flatten) + modulators | [REVIEW: SOS](https://www.soundonsound.com/reviews/waves-vocal-bender) |
| Waves UltraPitch | A + C (+E): formant-corrected, not polyphonic | [VENDOR DOC copy, via snippet](https://manualmachine.com/wavesaudio/ultrapitch/6484032-user-guide) |
| Waves SoundShifter | A (real-time Pitch component) + D (Parametric/Graphic) | [VENDOR DOC copy, via snippet](https://manualmachine.com/wavesaudio/soundshifter/6486488-user-guide) |
| Kilohearts Pitch Shifter | A (grain delay) | [VENDOR DOC](https://kilohearts.com/products/pitch_shifter); [KVR](https://www.kvraudio.com/product/pitch-shifter-by-kilohearts) |
| Eventide H910 / H949 plugins | E (delay-line Harmonizer) | [VENDOR DOC, via snippet](https://www.eventideaudio.com/?p=91751) |
| Ableton PitchLoop89 | E (two pitch-shifting delays with feedback) | [Robert Henke](https://www.roberthenke.com/technology/pitchloop89.html); [VENDOR DOC](https://www.ableton.com/en/packs/pitchloop89/) |
| Cockos ReaPitch | A (algorithm menu unverified) | n/a |
| Antares Auto-Tune Pro | B + C (Formant correction, Throat modelling) | [REVIEW: MusicRadar, via snippet](https://www.musicradar.com/reviews/antares-auto-tune-pro) |
| Waves Tune Real-Time | B (real time) | [REVIEW: SOS, via snippet](https://www.soundonsound.com/reviews/waves-tune-real-time) |
| Celemony Melodyne 5 | H + B + C (Formant tool) | [VENDOR DOC, via snippet](https://helpcenter.celemony.com/M5/doc/melodyneStudio5/en/M5tour_AudioAlgorithms) |
| Logic Pro Flex Pitch | H + B + C (Formant Track, Formant Shift) | [VENDOR DOC, via snippet](https://help.apple.com/logicpro/mac/10.4/en.lproj/lgcpba8e3301.html) |
| iZotope RX Time & Pitch / Variable Pitch | D + A + C, offline (Radius) | [VENDOR DOC, via snippet](https://s3.amazonaws.com/izotopedownloads/docs/rx9/en/time-and-pitch/index.html) |
| iZotope VocalSynth 2 | G + E + F (Vocoder, Compuvox, Polyvox, Talkbox, Biovox) | [VENDOR DOC, via snippet](https://www.izotope.com/en/products/vocalsynth/features); [REVIEW: SOS](https://www.soundonsound.com/reviews/izotope-vocalsynth-2) |
| Ableton Live warp modes | D (+C in Complex Pro: Formants, Envelope) | [VENDOR DOC](https://www.ableton.com/en/live-manual/12/audio-clips-tempo-and-warping) |
| élastique (SDK inside DAWs) | D + A (+C in "Pro Formant") | [VENDOR DOC: Steinberg, via snippet](https://steinberg.help/nuendo/v8/en/cubase_nuendo/topics/time_stretch_and_pitch_shift_algorithms/time_stretch_and_pitch_shift_algorithms_elastique_r.html) |
| Rubber Band Library | D + A engine library (R2/R3) | [VENDOR DOC](https://breakfastquay.com/rubberband/license.html) |
| SoundTouch | D + A engine library (WSOLA-like) | [README mirror](https://sources.debian.org/src/soundtouch/2.2%2Bds1-2/README.html) |

Category evidence worth keeping:
- **Robot and monotone modes are standard in A+C products.** MetaPitch Robotic mode ("the audio signal is locked on a fixed pitch", note set by knob or MIDI) [VENDOR DOC](https://docs.slatedigital.com/MetaPitch/MetaPitch.html). Little AlterBoy Robot locks the voice to one note, MIDI-drivable [VENDOR DOC: manual copy](https://r2.gear4music.com/media/70/702833/download_702833.pdf); [REVIEW: Produce Like A Pro](https://producelikeapro.com/blog/little-alterboy-review/). Vocal Bender Flatten [REVIEW: SOS](https://www.soundonsound.com/reviews/waves-vocal-bender).
- **Melodyne's formant editing is offline and per note.** It lives in the editor and is "not designed for real-time use" (paraphrase) [REVIEW: LANDR blog, via snippet](https://blog.landr.com/formant-shifting).
- **Antares Throat is presented as a vocal-tract model, not a spectral shift.** Antares claims this makes it more convincing at larger values [VENDOR DOC: Antares blog, via snippet](https://www.antarestech.com/blog/what-is-formant-shifting-the-hidden-vocal-effect-producers-use).
- **VocalSynth 2 Biovox** controls nasality, vowel shapes and formants. SOS describes throat and vowel modelling applied to the synth or side-chain input. Polyvox does harmonies and doubles and is disabled in sidechain mode [VENDOR DOC, via snippet](https://www.izotope.com/en/products/vocalsynth/features); [REVIEW: SOS, via snippet](https://www.soundonsound.com/reviews/izotope-vocalsynth-2); [Splice blog, via snippet](https://splice.com/blog/vocalsynth-2-master-the-modules/).

### Inferences
- **The direct comparator set for ZYGOTE PITCH is the A+C group** (MetaPitch, élastique Pitch, Little AlterBoy, Vocal Bender, UltraPitch) [HYPOTHESIS].
- **Tuners matter for their complaints, not as a quality benchmark.** Their user reports on real-time f0 tracking (pops, warble, note transitions) are useful. Their transposition quality is not a fair benchmark [HYPOTHESIS].
- **Engines (élastique, Rubber Band, SoundTouch, Radius) sit inside many DAW features.** A complaint about "Cubase stretching" or "REAPER pitch" is often a complaint about one of these engines [HYPOTHESIS].
- **Offline tools are the quality ceiling for monophonic material.** Melodyne, RX and Flex Pitch can look ahead without limit and segment notes. Compare against them only in a separate "offline-quality" bracket, never as real-time competitors [HYPOTHESIS].
- **None of the named products is a neural speaker-conversion tool.** Antares Throat and Biovox are vocal-tract and formant models [HYPOTHESIS based on vendor wording].

### Gaps
- ReaPitch's own algorithm list and formant controls were not verified: Cockos docs were not fetched, and reaper.blog only links a ReaPitch tutorial.
- Eventide H3000 Factory and Slate MetaTune were not researched in this pass.
- Neural voice-conversion products were outside the named list and were not researched.

---

## Q2. What each product publicly documents

### Takeaway
Vendors document their controls well, but say little about algorithms, latency numbers or stereo handling.
- **Latency.** Among the A+C comparators, zplane publishes a figure (150 ms @ 48 kHz), Slate publishes none, and Waves states "zero latency" for Vocal Bender.
- **Algorithm families** are disclosed only by Eventide (delay-line splicing), Kilohearts (grain delay), SoundTouch (WSOLA-like) and Antares (vocal-tract model for Throat). iZotope names its engine (Radius) without describing it.
- **Mode splits are the industry norm**: mono vs poly, low-latency vs high-quality, efficient vs best.

### Cited Findings

**Summary table.** "n/d" = not documented in the sources seen; "unv." = unverified.

| Product | Algorithm family (as documented) | Formant controls | Latency (documented) | Quality / modes | Stereo / M-S | MIDI |
|---|---|---|---|---|---|---|
| MetaPitch | n/d | Formant moves "the formant curve"; Link (varispeed-like) | No figures; Low Latency mode trades quality | Shift / Robotic; Low Latency on/off | Widener; pitch processing of stereo n/d | Note in Robotic mode |
| élastique Pitch 2/2.5 | n/d (in material seen) | Independent; ±1 octave (via snippet) | 150 ms @ 48 kHz (~7170 samples) | Plugin modes unv. (SDK in Cubase: Pro / Pro Formant / Efficient) | unv. | unv. |
| Little AlterBoy | n/d; FORMANT "warps" spectral curves | Formant knob | unv. | Robot mode (other modes unv.) | unv. | Drives Robot note |
| Vocal Bender | n/d | ±1 oct, Link, Fine mode | "designed to add zero latency" | Flatten; 4 modulators | n/d | Not mentioned in review |
| UltraPitch | "formant-corrected pitch shifter" | Yes (details unv.) | unv. | Not polyphonic | unv. | unv. |
| SoundShifter | n/d; does not detect source pitch (via snippet) | None documented in sources seen | Fixed; value not found | Parametric / Pitch / Graphic components | unv. | n/d |
| Kilohearts Pitch Shifter | Grain delay | None documented | unv. | Grain Size ("more advanced algorithm"), Correlate, Jitter | unv. | n/d |
| Eventide H910/H949 (+H90) | 2-tap delay-line crossfade; H949 autocorrelation de-glitch | None | unv. | H949-1 vs H949-2 splice (H90) | H949 Dual: widening/doubling | unv. |
| PitchLoop89 | Two independent pitch-shifting delays, cross-feedback | None | unv. | n/a | 2 channels | Appears as a MIDI destination |
| Auto-Tune Pro | Correction; "Classic" = Auto-Tune 5 algorithm; Throat = tract model | Formant correction; Throat Length | Auto Mode optimised for low latency (figures unv.) | Auto / Graph; Classic | unv. | unv. (this pass) |
| Waves Tune Real-Time | Real-time correction | None found | 0–4 ms depending on note frequency; reports 0 to host (SOS, via snippet) | Speed, Note Transition, Tolerance | unv. | unv. |
| Melodyne 5 | Melodic / Polyphonic / Percussive / Percussive Pitched / Universal | Formant tool; auto-correction on transpose; Formants Up/Down; Formant Center | Offline editing | Algorithm choice | n/a | n/a |
| Logic Flex Pitch | n/d | Formant Track (tracking interval); Formant Shift | Offline/region | n/a | n/a | n/a |
| RX Time & Pitch | Radius engine: Solo (mono), Radius (poly, slower, higher quality), Radius RT (faster) | Shift Formants toggle, Strength, semitones; (RX6) Width | Offline | Solo / Radius / Radius RT | n/d | n/a |
| VocalSynth 2 | 5 modules (Vocoder, Compuvox, Polyvox, Talkbox, Biovox) | Biovox formant/vowel/nasality | unv. | Module blend | unv. | Carrier from synth or sidechain (SOS, via snippet) |
| Ableton warp | Complex, Complex Pro (others exist) | Complex Pro: Formants amount, Envelope | n/a | Complex ~10× CPU; Pro higher | n/a | n/a |
| Rubber Band | R2 (default) / R3 "Finer" | Formant option unv. (this pass) | n/d here | R2 / R3 | n/d here | n/a |
| SoundTouch | WSOLA-like time-domain | None | n/d | n/d | n/d | n/a |

**Per-product details.**

- **Slate Digital MetaPitch**
  - *Controls.* Pitch is stepped in semitones by default and continuous in fine mode. Formant shifts "the formant curve" independently. Link moves both together like a varispeed with tempo unchanged. Drive, Widener, 12 dB/oct HP/LP filters, Mix, Output. Up to 4 instance groups (same plugin format only) [VENDOR DOC](https://docs.slatedigital.com/MetaPitch/MetaPitch.html).
  - *Low Latency mode.* "optimised for achieving very low latency at the cost of slightly degrading" the shifting quality; meant for monitoring and live use. The manual publishes no latency figures, no algorithm and no stereo-processing description [VENDOR DOC](https://docs.slatedigital.com/MetaPitch/MetaPitch.html).
  - *Sources.* Designed for "monophonic sound sources" [VENDOR DOC](https://docs.slatedigital.com/MetaPitch/MetaPitch.html).
  - *Range.* ±12 semitones on Pitch and Formant [VENDOR DOC via retailer: Thomann](https://www.thomann.co.uk/slate_digital_metapitch.htm).
  - *Price and bundles.* $199 per SOS, also included in the Slate All Access Pass and SSL Complete Access [REVIEW: SOS, via snippet](https://www.soundonsound.com/node/4931527). $149 at [Plugin Boutique](https://www.pluginboutique.com/products/15798).
- **zplane élastique Pitch**
  - *Controls and latency.* Pitch and formant set individually; formant range ±1 octave; latency 150 ms @ 48 kHz [VENDOR DOC, via snippet](https://products.zplane.de/products/elastiquepitch/page/2/?et_blog).
  - *User and reviewer reports.* ~7170 samples, and a user notes high latency [Plugin Boutique, via snippet](https://www.pluginboutique.com/product/2-Effects/35-Pitch-Shifter/4185-ElastiquePitch-2). MusicRadar calls the formant shifting smooth and natural [REVIEW: MusicRadar, via snippet](https://musicradar.com/reviews/tech/zplane-elastique-pitch-2-624801).
  - *élastique inside Cubase/Nuendo.* Pro (best quality, no formant preservation), Pro Formant (formant preservation), Efficient (less CPU, lower quality) [VENDOR DOC: Steinberg, via snippet](https://steinberg.help/nuendo/v8/en/cubase_nuendo/topics/time_stretch_and_pitch_shift_algorithms/time_stretch_and_pitch_shift_algorithms_elastique_r.html).
- **Soundtoys Little AlterBoy**
  - *Robot mode.* Locks the voice to one note; PITCH 0.0 = one octave above middle C; MIDI can set the note.
  - *FORMANT.* "Warps" the spectral curves.
  - *Placement.* The manual says to insert it before other effects. Sources: [VENDOR DOC: manual copy](https://r2.gear4music.com/media/70/702833/download_702833.pdf); [REVIEW: Produce Like A Pro](https://producelikeapro.com/blog/little-alterboy-review/).
  - *Latency.* unverified.
- **Waves Vocal Bender** (Paul White, SOS, May 2021)
  - *Controls.* Pitch and Formant ±1 octave, semitone steps unless Fine. Flatten = robotic, note-locked. Link, Mix. Four modulators: M1/M2 LFO or 16-step sequencers, AM envelope follower, PT pitch tracker.
  - *Latency.* "designed to add zero latency".
  - *Verdict.* "none comes close to sounding as smooth as Vocal Bender", but the extremes "stray into 'cartoon' territory". Best on a clean monophonic source placed before reverb or delay.
  - *Price.* $149 list.
  - Source: [REVIEW: SOS](https://www.soundonsound.com/reviews/waves-vocal-bender).
- **Waves SoundShifter / UltraPitch**
  - *SoundShifter.* Three components: Parametric, Pitch (real-time, parametric) and Graphic. Fixed latency, no value found. No pitch detection [VENDOR DOC copy, via snippet](https://manualmachine.com/wavesaudio/soundshifter/6486488-user-guide). In Pro Tools, Parametric and Graphic exist only as AudioSuite offline processes [FORUM: Waves, via snippet](https://forum.waves.com/t/confused-about-the-soundshifter-gui-and-latency/8141).
  - *UltraPitch.* Formant-corrected; "does not support polyphonic pitch shifting" [VENDOR DOC copy, via snippet](https://manualmachine.com/wavesaudio/ultrapitch/6484032-user-guide).
- **Kilohearts Pitch Shifter.** Grain-delay based.
  - *Jitter* randomises pitch (unison-like when high) and is only available with Correlate off.
  - *Grain Size* enables "a more advanced algorithm", clearer on many inputs but it "may struggle with complex pads and textures".
  - Sources: [VENDOR DOC, via snippet](https://kilohearts.com/products/pitch_shifter); [KVR](https://www.kvraudio.com/product/pitch-shifter-by-kilohearts).
- **Eventide H910 / H949**
  - *History.* H910 was the first real-time pro-audio pitch changer and is known for "glitching"; H949 was the first "de-glitched" Harmonizer. The plugin includes H949 Dual for widening, doubling and reverse-link pitch. $199 at Eventide, AAX/AU/VST2/VST3 [VENDOR DOC, via snippet](https://www.eventideaudio.com/?p=91751).
  - *Mechanism.* Two read taps from delay memory are read at a different rate and crossfaded. A shorter crossfade means less comb filtering but an audible stutter. The H949 board used autocorrelation to choose matching splice points. This works best on a single periodic monophonic line; chords and drums offer few good splice points [ESTABLISHED: Valhalla DSP, via snippet](https://valhalladsp.com/2010/05/07/pitch-shifting-the-h949-and-de-glitching/).
  - *H90 manual.* H949-1 "may cause glitches with increasing frequency as the pitch ratio deviates from 1:1". H949-2's "intelligent splicing" greatly reduces glitching but adds "varying degrees of coloration", which suits extreme ratios [VENDOR DOC, via snippet](https://cdn.eventideaudio.com/manuals/h90/1.7.1/content/algorithms/pitch.html).
- **Ableton PitchLoop89.** Inspired by the Publison DHM 89 [VENDOR DOC](https://www.ableton.com/en/packs/pitchloop89/).
  - *Design.* Two independent pitch-shifting delays; feedback can return to the same channel or cross to the other, giving pitched cascades. It appears as a MIDI destination in Live [Robert Henke](https://www.roberthenke.com/technology/pitchloop89.html).
  - *Hardware date.* Sources disagree: Henke says 1978, Ableton says 1979 (via snippet).
- **Cockos REAPER.** reaper.blog's stress test compares élastique 3.2.3 Pro, élastique Soloist, élastique Efficient, Rubber Band (new in REAPER 5.60), SoundTouch High Quality, Simple Windowed (50 ms, 50% fade) and CDP Stretch. It notes that real-world artefacts are "much more subtle" than in the test [VENDOR-ADJACENT BLOG: reaper.blog](https://reaper.blog/2017/10/extreme-time-stretching).
- **Antares Auto-Tune Pro**
  - *Features.* Formant correction, vibrato controls, Throat Length modelling, and a Classic mode reverting to the Auto-Tune 5 algorithm. Formant correction "works the same" as in earlier versions [REVIEW: MusicRadar, via snippet](https://www.musicradar.com/reviews/antares-auto-tune-pro).
  - *Throat.* Adjust Throat Length to complement the transposition [VENDOR DOC copy, via snippet](https://r2.gear4music.com/media/70/709346/download_709346.pdf).
  - *Latency.* Auto Mode is optimised for low-latency real-time use. One search summary attributes 2.3 ms (Modern) and 0.8 ms (Classic) to an SOS review, but the product version and context are unclear: **unverified** [SOS, via snippet](https://www.soundonsound.com/reviews/antares-auto-tune-pro-11).
- **Waves Tune Real-Time.** Latency varies 0–4 ms with note frequency. The plugin reports zero latency to the host, so the host applies no compensation [REVIEW: SOS 2017, via snippet](https://www.soundonsound.com/reviews/waves-tune-real-time).
- **Celemony Melodyne 5**
  - *Algorithms.* Melodic (voice, speech, monophonic instruments), Polyphonic, Percussive, Percussive Pitched and Universal. In essential and assistant, polyphonic material is never auto-detected as polyphonic.
  - *Formants.* Formants are corrected automatically on transposition to avoid the "Mickey Mouse" effect; Formants Up/Down set the amount. Formant Center applies only to Universal and Percussive; elsewhere the centre derives from the detected pitches.
  - Source: [VENDOR DOC, via snippet](https://helpcenter.celemony.com/M5/doc/melodyneStudio5/en/M5tour_AudioAlgorithms).
- **Logic Pro Flex Pitch**
  - *Formant parameters.* Formant Track = the interval at which formants are tracked. Formant Shift: "0 means formants are adjusted together with pitch shifts" (snippet wording; check the page).
  - *Access and limits.* Needs Show Advanced Tools. Enabling Flex Pitch disables some destructive edits in the Audio File Editor.
  - Source: [VENDOR DOC, via snippet](https://help.apple.com/logicpro/mac/10.4/en.lproj/lgcpba8e3301.html).
- **iZotope RX**
  - *Time & Pitch.* Radius engine with Solo, Radius and Radius RT modes. Formant Correction offers Shift Formants (formants processed separately from pitch and time), Strength, and a semitone amount; RX 6 adds Width. The docs suggest Strength ~0.1–0.2 for single instruments, and a formant shift *partway* toward the pitch shift (for +4 st pitch, about +2 to +3 st formant).
  - *Variable Pitch* (replaced Pitch Contour in RX 7). Preserve Time uses Radius; with it off, plain resampling. Pitch Coherence and Transient Sensitivity apply only with Preserve Time on.
  - Sources: [VENDOR DOC, via snippet](https://s3.amazonaws.com/izotopedownloads/docs/rx9/en/time-and-pitch/index.html); [VENDOR DOC](https://s3.amazonaws.com/izotopedownloads/docs/rx9/en/variable-pitch/index.html).
- **Ableton Live warp**
  - *Complex* is for composite signals and whole songs, at roughly 10× the CPU. *Complex Pro* may be better at higher CPU. Ableton recommends the Complex modes only when other modes fail.
  - *Formants* sets how much formants are compensated. *Envelope*: low-pitched material may sound better with higher values, the reverse of the advice for high-pitched material [VENDOR DOC, via snippet](https://www.ableton.com/en/live-manual/12/audio-clips-tempo-and-warping).
  - *Simpler.* Complex and Pro can cause dropouts with several notes or very short loops [VENDOR DOC](https://help.ableton.com/hc/en-us/articles/209072629-Warping-in-Simpler).
- **Rubber Band Library**
  - *Licence.* GPL, or a paid commercial licence that lifts the GPL obligations (no royalties) [VENDOR DOC](https://breakfastquay.com/rubberband/license.html). No Mac App Store distribution without a commercial licence [README mirror, via snippet](https://donkey.abanbytes.eu/david/librubberband/src/branch/build2/README.md).
  - *Engines.* v3.0.0 added R3 "Finer" (OptionEngineFiner). R2 remains the default. R3 sounds better on most material but uses much more CPU [VENDOR DOC, via snippet](https://breakfastquay.com/news/20220707.html).
  - *GPL version and exact formant option.* unverified in this pass.
- **SoundTouch (Olli Parviainen)**
  - *What it is.* Independent tempo, pitch and rate; WSOLA-like time-domain routines. Site soundtouch.surina.net, repo gitlab.com/soundtouch/soundtouch [README mirror](https://sources.debian.org/src/soundtouch/2.2%2Bds1-2/README.html).
  - *Licence.* LGPL-2.1 is shown only on mirrors; verify upstream [mirror, via snippet](https://github.com/mirror/soundtouch).

### Inferences
- **Disclosure is the norm gap.** Almost no vendor publishes latency per mode, algorithm family, stereo strategy or objective measurements. A product that publishes measured latency, f0 error and formant error per mode would stand out on transparency alone [HYPOTHESIS].
- **Mode splitting is the industry's main quality lever.** Examples: élastique Soloist / Pro / Efficient, RX Solo / Radius / RT, Melodyne algorithms, Ableton modes, H949-1/-2. No vendor claims one universal algorithm [HYPOTHESIS from the cited mode lists].
- **Vendors' own guidance favours partial formant follow, not full preservation.** iZotope recommends shifting formants partway toward the pitch shift, and Antares asks users to "complement" transposition with Throat [HYPOTHESIS supported by vendor guidance].
- **The latency range runs from "zero" to 150 ms.** At one end, Vocal Bender is zero-latency (likely time-domain or low-look-ahead processing [HYPOTHESIS]). At the other, élastique Pitch has 150 ms of look-ahead. Slate and Antares state the quality cost of low latency explicitly.
- **Reporting zero latency while having up to 4 ms is a misalignment risk.** Waves Tune Real-Time does this, which can cause phasing in parallel chains [HYPOTHESIS].

### Gaps
- **Latency figures missing** for MetaPitch, Little AlterBoy, Kilohearts, the Eventide plugins, UltraPitch, SoundShifter (exact value) and current Auto-Tune.
- **Stereo and M/S processing** is undocumented for nearly all products.
- **élastique Pitch's own mode list** (e.g. mono/poly switches) is unverified.
- **Little AlterBoy's other modes** are unverified.
- **Rubber Band's formant option and GPL version** are unverified.

---

## Q3. Catalogue of user/reviewer complaints and possible technical causes

### Takeaway
The best-documented complaints are:
1. unnatural tone and glitches on large shifts, especially an octave;
2. a chipmunk or "cartoon" character when formants follow pitch, or at extreme formant settings;
3. glitch, comb-filter and stutter artefacts in time-domain splice shifters, and their failure on chords and drums;
4. transient echo in WSOLA-type engines;
5. the trade-off between quality and latency;
6. pops, clicks and ringing in real-time pitch tools;
7. limits on polyphonic material, and the CPU cost of composite-signal modes.

Several "artefacts" are also used deliberately. Robot modes, H910-style glitching and cartoon formants are taste, not defects.

### Cited Findings

**1. Unnatural tone and glitches on large upward shifts (octave)**
- *Report.* "artifacts and glitches"; "the tone is very unnatural" (ieaston, clean NT1 vocal shifted +12 in Cubase, Mar 2020) [FORUM: Steinberg](https://forums.steinberg.net/t/pitch-shifting-vocals-up-an-octave/143933).
- *Replies.* "One octave is of course a hell of a lot." (Elien). Suggestions: Ableton Complex/Complex Pro, élastique Pitch, Little AlterBoy, Melodyne. Practical workaround: record a 4th/5th higher and shift the remainder. VariAudio forces "Standard Solo": "Algorithm switched automatically to Standard Solo as variaudio requires it." [FORUM: Steinberg](https://forums.steinberg.net/t/pitch-shifting-vocals-up-an-octave/143933).
- *Review.* When a part is moved far from the original pitch, "things will not be quite as believable as you'd wish" (John Walden, Dec 2015) [REVIEW: SOS](https://www.soundonsound.com/techniques/creative-pitch-processing).
- *Gearspace.* A post on a formant shifter (FORME01) warns that larger settings bring unnatural artefacts (via snippet; fetch blocked) [FORUM: Gearspace, unverified](https://gearspace.com/posts/17871473/).
- *Defect or taste:* a defect for natural use.
- *Possible causes* [HYPOTHESIS]:
  - At +12 st the harmonic spacing doubles, so the preserved envelope is sampled at half as many points and envelope-estimation errors become audible.
  - Breath, consonant and noise components are transposed together with the harmonics.
  - Phase-vocoder phase incoherence grows with the ratio.
  - A real singer changes source spectrum (tilt, register) and formant tuning across an octave; a fixed-envelope shifter cannot reproduce that.

**2. Chipmunk / Mickey-Mouse / "cartoon" / monster voice**
- *Vendors.* Melodyne auto-corrects formants on transposition to avoid the "Mickey Mouse" effect [VENDOR DOC](https://helpcenter.celemony.com/M5/doc/melodyneStudio5/en/M5tour_AudioAlgorithms). In RX, without formant correction the resonant frequencies move with the pitch [VENDOR DOC](https://s3.amazonaws.com/izotopedownloads/docs/rx9/en/time-and-pitch/index.html).
- *Reviews.* Vocal Bender's extremes "stray into 'cartoon' territory" [REVIEW: SOS](https://www.soundonsound.com/reviews/waves-vocal-bender). Walden treats extremes as an effect: "think chipmunk or Darth Vader vocals". He suggests about ±3 st formant shifts for subtle results [REVIEW: SOS](https://www.soundonsound.com/techniques/creative-pitch-processing).
- *Defect or taste:* a defect when unintended (formants dragged by pitch); taste when chosen (a core use of Little AlterBoy and Vocal Bender).
- *Cause* [ESTABLISHED, per the RX and Melodyne statements]: shifting without envelope awareness scales the spectral envelope by the pitch ratio.

**3. Loss of identity ("a different singer")**
- *Review.* Overdone formant shifts "will sound like two different singers" [REVIEW: SOS](https://www.soundonsound.com/techniques/creative-pitch-processing).
- *Vendor guidance.* iZotope advises a formant shift partway toward the pitch shift [VENDOR DOC](https://s3.amazonaws.com/izotopedownloads/docs/rx9/en/time-and-pitch/index.html). Antares advises matching Throat Length to the transposition [VENDOR DOC copy, via snippet](https://r2.gear4music.com/media/70/709346/download_709346.pdf).
- *Cause* [HYPOTHESIS]: identity depends on more than formant centre frequencies. Bandwidths, spectral tilt, aperiodicity, vibrato pattern and f0-dependent formant tuning all matter, so both full preservation and full shifting can sound "wrong".

**4. Glitch / stutter / comb filtering / flanging in time-domain splice and granular shifters**
- *Mechanism.* Short crossfades stutter; long crossfades comb-filter. De-glitching through autocorrelation needs near-periodic monophonic input [ESTABLISHED: Valhalla DSP](https://valhalladsp.com/2010/05/07/pitch-shifting-the-h949-and-de-glitching/).
- *Eventide H90.* H949-1 glitches more as the ratio moves away from 1:1; H949-2 trades glitches for "varying degrees of coloration" [VENDOR DOC](https://cdn.eventideaudio.com/manuals/h90/1.7.1/content/algorithms/pitch.html).
- *Kilohearts.* The grain-size algorithm "may struggle with complex pads and textures" [VENDOR DOC, via snippet](https://kilohearts.com/products/pitch_shifter).
- *Defect or taste:* a defect for transparent use. Taste for vintage character: Eventide markets the H910's glitching [VENDOR DOC](https://www.eventideaudio.com/?p=91751).
- *Cause* [ESTABLISHED]: splice discontinuities and phase mismatch between overlapping read taps or grains.

**5. Transient echo / flam / smeared attacks**
- *SoundTouch.* Fast enough for real time, but percussive transients tend to echo (paraphrase, via snippet) [FORUM: Audacity GitHub](https://github.com/audacity/audacity/discussions/1524).
- *Stress testing.* Stress tests exaggerate artefacts; real-world artefacts are "much more subtle" [reaper.blog](https://reaper.blog/2017/10/extreme-time-stretching).
- *Cause* [ESTABLISHED]: WSOLA overlap-add can duplicate onsets, and phase-vocoder windows smear attacks over the analysis length.

**6. Robotic / metallic / warbly tone**
- *Adobe Audition.* For voices, FFT size 2048 or 4096 sounds most natural and 1024 creates robotic effects; an extremely fast attack in pitch correction yields a robotic quality [VENDOR DOC: Adobe, via snippet](https://helpx.adobe.com/au/audition/desktop/effects-reference/time-pitch-manipulation-effects.html).
- *Waves.* Some producers deliberately prefer these artefacts [VENDOR DOC: Waves article, via snippet](https://www.waves.com/how-to-correct-vocal-pitch-more-naturally).
- *Defect or taste:* robot and flatten modes are sold as features (MetaPitch, Little AlterBoy, Vocal Bender; see Q1).
- *Causes* [HYPOTHESIS / ESTABLISHED]:
  - Analysis windows too short for the f0 leave harmonics unresolved, which causes beating and a "robotic" sound.
  - Loss of vertical phase coherence causes "phasiness".
  - f0-tracker octave errors and jitter cause warble.

**7. Pops / clicks / ringing in real-time pitch tools**
- *Report.* Waves Tune Real-Time on a live vocal via SoundGrid: "very fast popping and click happening repeatedly as well as a ring" (luafloramusic, Mar 2025) [FORUM: Waves](https://forum.waves.com/t/waves-tune-real-time-artifacts/11189).
- *Replies.* "My usual guess would be buffer size issues, since those tend to cause pops." The same poster thinks the ringing may be the tuner reacting to the pops (steve.dower). "Try increasing the Speed, Note Transition and give it some Tolerance." (simon.a.billington). The thread is unresolved [FORUM: Waves](https://forum.waves.com/t/waves-tune-real-time-artifacts/11189).
- *Causes* [HYPOTHESIS]: buffer underruns; a pitch detector reacting to broadband clicks; retargeting too often without smoothing.

**8. Latency (tracking and monitoring vs quality)**
- *Figures and trade-offs:*
  - élastique Pitch: 150 ms @ 48 kHz, and a user notes the high latency [VENDOR DOC / retailer, via snippet](https://www.pluginboutique.com/product/2-Effects/35-Pitch-Shifter/4185-ElastiquePitch-2).
  - MetaPitch: Low Latency mode costs quality [VENDOR DOC](https://docs.slatedigital.com/MetaPitch/MetaPitch.html).
  - Vocal Bender: zero latency [REVIEW: SOS](https://www.soundonsound.com/reviews/waves-vocal-bender).
  - Waves Tune Real-Time: 0–4 ms, reported to the host as 0 [REVIEW: SOS, via snippet](https://www.soundonsound.com/reviews/waves-tune-real-time).
  - Auto-Tune: the low-latency option sacrifices "only a little" quality (via snippet) [REVIEW: MusicRadar](https://www.musicradar.com/reviews/antares-auto-tune-pro).
- *Cause* [ESTABLISHED]: frequency-domain analysis needs windows of several f0 periods to resolve harmonics, longer for low voices. Look-ahead for transient and pitch decisions adds more.
- *Defect or taste:* not a defect in itself. It becomes a complaint when it is undisclosed or misreported to the host [HYPOTHESIS].

**9. Polyphonic / composite material**
- *Vendors limit the scope.* MetaPitch is for "monophonic sound sources" [VENDOR DOC](https://docs.slatedigital.com/MetaPitch/MetaPitch.html). UltraPitch is not polyphonic [VENDOR DOC copy, via snippet](https://manualmachine.com/wavesaudio/ultrapitch/6484032-user-guide). Vocal Bender is best on a clean monophonic source [REVIEW: SOS](https://www.soundonsound.com/reviews/waves-vocal-bender).
- *Review.* Polyphonic artefacts "can usually be tracked down to one or two notes". A transparent result "might not always be possible" for large changes; re-record where possible [REVIEW: SOS](https://www.soundonsound.com/techniques/creative-pitch-processing).
- *Engines split by material.* Melodyne Melodic / Polyphonic / Universal; RX Solo vs Radius; élastique Soloist vs Pro; Ableton Complex modes for composite signals (sources above).
- *Cause* [ESTABLISHED]: single-f0 assumptions break when several f0s overlap. These include pitch-synchronous splicing, PSOLA and an f0-dependent envelope order.

**10. Effects placed before the shifter**
- *Guidance.* Little AlterBoy's manual says to insert it before other effects [VENDOR DOC](https://r2.gear4music.com/media/70/702833/download_702833.pdf). Vocal Bender works best before reverb or delay [REVIEW: SOS](https://www.soundonsound.com/reviews/waves-vocal-bender).
- *Cause* [HYPOTHESIS]: reverb tails make the signal effectively polyphonic and aperiodic, which breaks f0 tracking and envelope estimation.

**11. CPU load / dropouts**
- *Evidence.* Ableton Complex costs ~10× CPU, and Simpler drops out with Complex/Pro [VENDOR DOC](https://help.ableton.com/hc/en-us/articles/209072629-Warping-in-Simpler). Rubber Band R3 uses "much more CPU" than R2 [VENDOR DOC, via snippet](https://breakfastquay.com/news/20220707.html).
- *Cause* [ESTABLISHED]: large FFTs, multi-resolution analysis and per-voice instances.

**12. Automation and modulation**
- *Vendor and user evidence.* MetaPitch: automating the same control on two grouped tracks conflicts, so automate one track per group [VENDOR DOC](https://docs.slatedigital.com/MetaPitch/MetaPitch.html). Ableton users (2012–15) asked to automate or MIDI-map Formants and Envelope in Complex Pro [FORUM: Ableton](https://forum.ableton.com/viewtopic.php?p=1668137).
- *Review.* For Vocal Bender, good results depend on automation and modulation [REVIEW: SOS](https://www.soundonsound.com/reviews/waves-vocal-bender).
- *Gap.* No source found on zipper noise or clicks while automating pitch or formant.

**13. Note transitions and vibrato in tuners**
- *Evidence.* Waves Tune Real-Time's Speed, Note Transition and Tolerance trade correction against naturalness [FORUM: Waves](https://forum.waves.com/t/waves-tune-real-time-artifacts/11189). Auto-Tune Pro includes vibrato controls [REVIEW: MusicRadar, via snippet](https://www.musicradar.com/reviews/antares-auto-tune-pro).
- *Cause* [HYPOTHESIS]: correction speed fights natural f0 modulation. A shifter, unlike a tuner, should pass that modulation through unchanged.

**14. Low vs high voices**
- *Evidence.* Ableton's Envelope advice reverses between low- and high-pitched material [VENDOR DOC, via snippet](https://www.ableton.com/en/live-manual/12/audio-clips-tempo-and-warping).
- *Cause* [HYPOTHESIS]: envelope resolution must track f0. Low voices have dense harmonics and need finer detail. High voices have sparse harmonics, so the envelope risks following individual harmonics.

**15. Requested complaint types with no reachable source in this pass:** consonant intelligibility, sibilance, vocal fry, breaths, formant instability, vowel inconsistency, stereo collapse. See Gaps; their causes appear in the matrix as hypotheses.

### Inferences
- **Defect vs taste.** Glitching (H910), robot and monotone (MetaPitch, Little AlterBoy, Vocal Bender) and cartoon formants are marketed features. Unintended chipmunking, octave-shift roughness, clicks and pops, transient echo and latency misreporting are defects [HYPOTHESIS].
- **Vendors answer quality problems by restricting scope rather than solving them.** They state "monophonic only", recommend placement before reverb, offer separate poly modes, or advise re-recording [HYPOTHESIS].
- **A complaint pattern runs across all real-time vendors.** Quality degrades with distance from 1:1, with polyphony and with lower latency. That is exactly the brief's Case D ("extreme transformation"), and it points to a need for artefact-awareness rather than better promises [HYPOTHESIS].

### Gaps
- Gearspace (403 to fetcher), Reddit (not surfaced), KVR user reviews, MusicTech reviews and Cockos forum threads were not read, so no quotes were obtained on consonants, sibilance, breaths, fry, vowel inconsistency or stereo collapse.
- No vendor or reviewer publishes objective measurements (f0 error, formant error, transient smearing, phasiness) for any product.
- **Excluded as unpinned.** Search summaries mentioned a user saying "free options suffer from weird artifacting" and that Little AlterBoy's robot mode introduces artefacts. They also said "1–2 semitone shifts produce fewer artefacts than an octave", "tune before shifting" and "EQ/compress after pitch processing". No exact source URL could be tied to these, so they are excluded from the findings [LORE].

---

## Complaint matrix

"Problem" is evidence-based (sources in Q3). "Possible cause" carries its label. "Proposed solution" and "Test" are my design proposals for ZYGOTE PITCH [HYPOTHESIS]. They are not claims about any product.

| Problem | Possible cause | Algorithm involved | Proposed solution | Test |
|---|---|---|---|---|
| Chipmunk/"Mickey Mouse" on transposition (Melodyne, RX docs) | Spectral envelope scaled by the pitch ratio [ESTABLISHED] | Resampling; phase vocoder (PV) without envelope preservation | Explicit envelope estimation and re-imposition (f0-adaptive cepstral/true-envelope); formant ratio independent of pitch ratio | Track F1–F3 (LPC) on input vs output over ±12 st and 5 vowels. Log-spectral distance between input and output envelopes |
| "Cartoon" at extreme formant settings (SOS, Vocal Bender) | Envelope warped beyond plausible vocal-tract range; sparse harmonics sample a distorted envelope [HYPOTHESIS] | Linear envelope warping | Non-linear vocal-tract-length-style warping with a soft range limit; show a "plausibility" indicator; keep extremes available as a deliberate effect | Listening panel per formant step. Check F1/F2 against vowel-space bounds |
| Unnatural tone at ±12 st (Steinberg forum; SOS) | Sparse envelope sampling; source tilt and register unchanged; noise transposed with harmonics [HYPOTHESIS] | PV / PSOLA + envelope | Harmonic + noise split: shift harmonics, re-shape noise by envelope only; optional spectral-tilt (register) compensation | Compare with a real sung octave by the same singer (spectral tilt, HNR, envelope distance). MUSHRA |
| Loss of identity / "two different singers" (SOS) | Identity carried by bandwidths, tilt, aperiodicity, vibrato, not only F1–F3 [HYPOTHESIS] | Any | "Formant follow %" control (partial tracking, cf. RX guidance); preserve jitter, shimmer and vibrato statistics | Speaker-embedding similarity input vs output (tool choice to be validated); listening ABX |
| Splice glitch / stutter (Valhalla; H90 manual) | Discontinuity at grain or tap boundaries; phase mismatch [ESTABLISHED] | Delay-line, granular, (W)SOLA | Period-synchronous splice selection by cross-correlation; crossfade length tied to period; confidence-gated fallback | Click detector (HF energy spikes) on sine and voice; ratio sweep 0.5–2.0; count events per second |
| Comb filtering / flanging / pseudo-doubling | Overlapping taps summed with time offset [ESTABLISHED] | 2-tap delay-line, granular | Long crossfades only where correlation is high; phase-aligned taps; keep the "comb" sound only in a labelled Character mode | Notch detection on steady tones and pink noise through the shifter |
| Transient echo / flam (SoundTouch report) | Segment repetition at onsets (WSOLA); window smearing (PV) [ESTABLISHED] | WSOLA, PV | Transient detection: phase reset or local bypass at onsets; multi-resolution windows | Pre-echo energy before onsets and attack-time change on drum loops and plosives (/p t k/) |
| Phasiness / metallic / robotic (Adobe FFT guidance) | Loss of vertical phase coherence; window too short for f0 [ESTABLISHED / HYPOTHESIS] | PV | Phase locking around spectral peaks; f0-adaptive window length; peak tracking | Inter-harmonic phase-coherence metric; A/B vs Rubber Band R3 as an open baseline |
| Warble / pitch jitter | f0-tracker octave errors; unstable period decisions [HYPOTHESIS] | PSOLA, pitch-synchronous, tuners | Probabilistic f0 with confidence and hysteresis; non-f0 fallback mode when confidence is low | Output f0 vs input×ratio on steady notes (cents RMS); octave-error count |
| Pops, clicks and ringing in real time (Waves forum) | Buffer underruns; detector reacting to clicks; abrupt retargeting [HYPOTHESIS] | Real-time tuners and shifters | Real-time-safe code (no allocation or locks), bounded per-block cost, smoothed retargeting, click-robust detection | 32/64-sample buffer stress runs; x-run counter; click detector on output |
| Latency too high for tracking (élastique 150 ms; MetaPitch LL trade-off) | Long analysis windows and look-ahead [ESTABLISHED] | PV, high-quality modes | Separate Live (low-latency) and HQ modes; publish per-mode figures | Impulse offset measured vs reported, at 44.1/48/96 kHz and every mode |
| Latency misreported to host (Waves Tune RT, SOS) | Variable internal delay reported as 0 [REVIEW-based] | Pitch-synchronous real-time | Constant latency per mode, always reported to the host | Dry/wet null test at ratio 1.0, mix 50%: no comb |
| Polyphonic failure (MetaPitch/UltraPitch scope; SOS) | Single-f0 assumption [ESTABLISHED] | PSOLA, splice | Poly/Mix mode without f0 dependency (phase-locked PV, transient handling); automatic periodicity detection that suggests the mode | Chords, guitar, full mix; spectral-flux artefact index; listening |
| Degradation when reverb or delay precede it (Little AlterBoy manual; SOS) | Tails make input aperiodic [HYPOTHESIS] | All f0-dependent | Periodicity-confidence-driven adaptation; user guidance in the UI | Same phrase dry vs reverberant (RT60 0.5/1.5/3 s); compare metrics |
| CPU spikes / dropouts (Ableton Complex; Rubber Band R3) | Large FFTs, variable per-block cost [ESTABLISHED] | PV, multi-resolution | Amortised FFT scheduling, worst-case-bounded work per block, voice limits | Worst-case block-time profiling vs buffer size; long-run x-run test |
| Automation clicks / zipper (gap: no source) | Parameter jumps applied per block [HYPOTHESIS] | All | Per-sample smoothing of the ratio in the log domain; crossfaded envelope changes | Ramped and stepped automation on sine and voice; discontinuity detector |
| Consonant / sibilance damage (gap) | Unvoiced frames processed as voiced; envelope estimator unstable on noise [HYPOTHESIS] | PV / PSOLA | Voiced/unvoiced classification; unvoiced frames get envelope-only processing or bypass; protect the sibilance band | /s ʃ t k/ HF energy ratio input vs output; intelligibility (STOI-type) |
| Breaths and vocal fry (gap) | Aperiodic or sub-harmonic input confuses f0 and splice [HYPOTHESIS] | Pitch-synchronous | Treat low-confidence frames as noise; irregular-period (fry) detection | Corpus with fry, breath and falsetto; f0-confidence logs; listening |
| Formant instability / vowel inconsistency (gap) | Frame-to-frame envelope jitter; envelope following harmonics [HYPOTHESIS] | Envelope estimation | Temporal smoothing of the envelope; f0-adaptive cepstral order | F1/F2 trajectory variance on sustained vowels and during vibrato |
| Stereo collapse / image wander (gap) | Independent L/R analysis gives different splice and phase decisions [HYPOTHESIS] | All | Linked analysis (shared f0, splice and phase decisions); M/S option | Inter-channel coherence and image-position stability over time |
| Low vs high voices behave differently (Ableton Envelope advice) | Fixed envelope or frame resolution [HYPOTHESIS] | PV + envelope | f0-adaptive analysis parameters | Register test set (bass to soprano, children's voice); all metrics per register |
| Vibrato / glissando flattened or smeared (tuner parameters) | Over-smoothing or look-ahead in pitch handling [HYPOTHESIS] | Tuners, PSOLA | Shifter applies the ratio multiplicatively without quantisation, so natural f0 modulation passes through | Vibrato rate and depth (cents) input vs output; glide linearity |

---

## Implications for ZYGOTE PITCH

These implications follow from the findings above. They are labelled [HYPOTHESIS] unless a source is cited.

1. **Benchmark only within categories.** Four separate brackets:
   - Real-time pitch+formant: MetaPitch, élastique Pitch, Little AlterBoy, Vocal Bender, UltraPitch.
   - Offline ceiling: Melodyne, RX Radius, Flex Pitch.
   - Open engines: Rubber Band R3, SoundTouch.
   - Character: Eventide H910/H949, PitchLoop89, Kilohearts.

   Tuners (Auto-Tune, Waves Tune RT) are inputs to the complaint list, not quality benchmarks.
2. **Make modes really different and explain why.** The industry splits by source type, latency, CPU and character (élastique, RX, Melodyne, Ableton, Eventide H949-1/-2; see Q2). A defensible ZYGOTE set:
   - Voice HQ: envelope-preserving, pitch-synchronous, with look-ahead.
   - Voice Live: low latency, stated cost.
   - Poly/Mix: f0-independent, phase-locked, transient-aware.
   - Character: splice or granular with deliberate artefacts.
   - Robot/Monotone: MIDI note.

   Robot with MIDI note input is table stakes (MetaPitch, Little AlterBoy, Vocal Bender).
3. **Be honest about latency.**
   - Publish measured latency per mode and sample rate.
   - Keep it constant and always report it to the host. Waves Tune RT reports 0 despite 0–4 ms ([SOS, via snippet](https://www.soundonsound.com/reviews/waves-tune-real-time)).
   - State the quality cost of the low-latency mode, as Slate does ([VENDOR DOC](https://docs.slatedigital.com/MetaPitch/MetaPitch.html)).
4. **Offer formant tracking as a continuum, not a switch.**
   - Expose "formant follow %" (0 = preserve, 100 = move with pitch) besides the absolute formant shift. iZotope recommends partial formant shift ([VENDOR DOC](https://s3.amazonaws.com/izotopedownloads/docs/rx9/en/time-and-pitch/index.html)), and Antares ties Throat to transposition.
   - Consider a vocal-tract-length style warp instead of a linear scale for large moves (cf. Antares' claim about Throat, via snippet).
5. **Preserve identity beyond F1–F3.** Spectral tilt, bandwidths, aperiodicity, vibrato and jitter carry identity (the "two different singers" complaint). ZIPTA should measure them and report them as preserved or modified quantities.
6. **Implement artefact intelligence as real-time confidence signals, plus an offline suite.**
   - Real time: f0 confidence, periodicity (mono vs poly, reverberant), transient flags, splice-correlation quality, envelope stability. These drive strategy switches and a visible "artefact risk" meter.
   - Offline: each test in the matrix becomes a regression test mapped to brief cases A–G.
   - This meets the brief's "do not pretend" requirement for Case D, and no vendor in this survey offers it.
7. **Treat polyphony and reverb as first-class.** Vendors restrict scope instead ("monophonic sound sources"; "insert before other effects"). ZYGOTE should at least detect these conditions and adapt or warn, and its Poly/Mix mode should be tested on chords and full mixes (brief Case F).
8. **Handle stereo explicitly.** Stereo handling is undocumented nearly everywhere. Linked-channel analysis plus an M/S option, documented and measured (coherence, image stability), is cheap differentiation. Eventide's H949 Dual shows stereo doubling and widening as a valued use ([VENDOR DOC](https://www.eventideaudio.com/?p=91751)).
9. **Make automation safe by design.** Smooth the ratio per sample in the log domain, crossfade envelope changes, and make every parameter automatable. Ableton users asked for Formants/Envelope automation, and Vocal Bender's value lies in modulation (brief Case G).
10. **Give presets concrete purposes** that map to documented uses:
    - Doubling and widening: small detune; cf. Walden on "slight pitch and timing differences" and H949 Dual.
    - Gender and character moves within ±3 st formant (Walden).
    - Octave harmonies with formant follow.
    - Live monitoring.
    - Deliberate character: H910-style glitch, robot.
11. **Licensing.**
    - Rubber Band is GPL or commercial ([VENDOR DOC](https://breakfastquay.com/rubberband/license.html)). SoundTouch shows LGPL-2.1 on mirrors; verify upstream.
    - The brief requires an original architecture, so use both only as external A/B baselines in the test harness, not as shipped code.
    - Licence compatibility (including Rubber Band's exact GPL version) must be checked before any reuse.
12. **Make distinguishing defects from taste part of the product.** Label character effects as such (Character and Robot modes). Keep the transparent modes judged by objective metrics, so "artefacts" in a creative mode are never confused with defects in a transparent one.
