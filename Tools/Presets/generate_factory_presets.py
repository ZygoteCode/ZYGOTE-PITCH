"""Generates the ZYGOTE PITCH factory preset library (Presets/Factory/*.json) and docs/PRESETS.md.

Every preset is authored here: a category with a purpose, explicit settings and the text the
plugin shows (description, intended source, intended result, limitations). Nothing is random.

Usage: python Tools/Presets/generate_factory_presets.py   (from the repository root)
"""
from __future__ import annotations

import json
import math
import re
import shutil
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT_DIR = ROOT / "Presets" / "Factory"
DOC = ROOT / "docs" / "PRESETS.md"

# Mirror of zygote::pitch::modeDefaults (Source/DSP/ZIPTA/ZiptaParameters.cpp): the identity
# settings each mode recommends. Every preset writes them explicitly, so a preset never depends on
# what the mode selector would load.
MODE_DEFAULTS = {
    "Transparent":        dict(preserve=1.0, transient=0.5, consonants=1.0, breath=1.0, smoothness=0.3),
    "Vocal":              dict(preserve=1.0, transient=0.5, consonants=1.0, breath=1.0, smoothness=0.3),
    "Polyphonic":         dict(preserve=0.0, transient=0.5, consonants=0.0, breath=0.0, smoothness=0.2),
    "Monophonic":         dict(preserve=1.0, transient=0.4, consonants=0.8, breath=0.8, smoothness=0.3),
    "Transient Preserve": dict(preserve=0.0, transient=1.0, consonants=0.0, breath=0.0, smoothness=0.2),
    "Creative":           dict(preserve=0.5, transient=0.2, consonants=0.0, breath=0.0, smoothness=0.1),
    "Extreme":            dict(preserve=1.0, transient=0.6, consonants=1.0, breath=1.0, smoothness=0.6),
}

# Parameter defaults (Source/Parameters/ParameterLayout.cpp); values equal to these are omitted.
DEFAULTS = dict(pitch=0.0, fine=0.0, formant=0.0, link=False, algorithm="Auto", stereo="Linked",
                integrity="Adaptive", brightness=0.0, tilt=0.0, intensity=1.0,
                f1Shift=0.0, f2Shift=0.0, f3Shift=0.0, f4Shift=0.0, f1Gain=0.0, f2Gain=0.0, f3Gain=0.0, f4Gain=0.0,
                lfoRate=2.0, lfoSync=False, lfoDivision="1/4", lfoPitch=0.0, lfoFormant=0.0,
                midiMode="Off", bendRange=2, mix=1.0, output=0.0,
                fixedNote=False, note=48, fixedAmount=1.0, glide=False, glideTime=120.0, glideLegato=False)

INTERVALS = {1: "a semitone", 2: "a whole tone", 3: "a minor third", 4: "a major third", 5: "a perfect fourth",
             6: "a tritone", 7: "a perfect fifth", 8: "a minor sixth", 9: "a major sixth", 10: "a minor seventh",
             11: "a major seventh", 12: "an octave", 17: "an octave and a fourth", 19: "an octave and a fifth",
             24: "two octaves"}

PRESETS: list[dict] = []


def fmt_st(v: float) -> str:
    s = f"{v:+.2f}".rstrip("0").rstrip(".")
    return s


def add(name: str, category: str, mode: str, description: str, source: str, result: str, limitations: str,
        **settings) -> None:
    params = {"mode": mode}
    params.update(MODE_DEFAULTS[mode])
    for k, v in settings.items():
        params[k] = v
    for k, v in list(params.items()):
        if k in DEFAULTS and DEFAULTS[k] == v:
            del params[k]
    for k, v in params.items():
        if isinstance(v, float):
            params[k] = round(v, 3)
    PRESETS.append(dict(name=name, category=category, description=description, intendedSource=source,
                        intendedResult=result, limitations=limitations, parameters=params))


def size_note(n: int) -> str:
    a = abs(n)
    if a <= 2:
        return "Small shifts are the least audible; consonants and breaths keep their original colour."
    if a <= 5:
        return "Vibrato depth and rate stay as performed, which can sound slightly unusual at the new pitch."
    if a < 12:
        return ("Large shifts make the processing more audible (softer attacks, some phasiness on long notes); "
                "watch the Artifact Monitor and consider a partial formant follow.")
    return ("An octave or more is at the edge of natural transposition: expect audible processing on sustained "
            "notes; a partial formant follow often sounds less constrained.")


# 1. Init ------------------------------------------------------------------------------------------
add("Init", "Init", "Vocal",
    "Neutral starting point: no transposition, full formant preservation, consonant and breath protection on.",
    "Any.", "The input delayed by the plugin latency until you move a control.",
    "None; it is a starting point.")

# 2. Natural Voice ---------------------------------------------------------------------------------
for n in list(range(1, 13)) + list(range(-1, -13, -1)):
    direction = "up" if n > 0 else "down"
    add(f"Natural Voice {fmt_st(n)} st", "Natural Voice", "Vocal",
        f"Transposes a solo voice {direction} by {INTERVALS[abs(n)]} ({fmt_st(n)} semitones) with the vowel envelope "
        "held in place, so the voice keeps its size and only the melody moves.",
        "Solo voice, sung or spoken, recorded dry or with little reverb.",
        f"The same voice {abs(n)} semitone{'s' if abs(n) > 1 else ''} {'higher' if n > 0 else 'lower'}, with its "
        "formants and consonants unchanged.",
        size_note(n), pitch=float(n))

# 3. Partial Formant Follow ------------------------------------------------------------------------
for n, follow in [(4, 0.5), (5, 0.5), (7, 0.4), (7, 0.6), (12, 0.35), (12, 0.55),
                  (-4, 0.5), (-5, 0.5), (-7, 0.4), (-7, 0.6), (-12, 0.35), (-12, 0.55)]:
    pct = int(round(follow * 100))
    add(f"Partial Follow {fmt_st(n)} st / {pct} %", "Partial Formant Follow", "Vocal",
        f"Transposes by {fmt_st(n)} semitones and lets the formants follow {pct} % of the shift instead of holding "
        "them fixed. For large shifts some vendors recommend moving the formants part of the way, because a fully "
        "held envelope can sound constrained.",
        "Solo voice.",
        f"A voice {abs(n)} semitones {'higher' if n > 0 else 'lower'} whose timbre moves slightly with it "
        f"(formants {fmt_st(n * follow)} st).",
        "The voice changes character a little compared with full preservation; that is the point of this setting.",
        pitch=float(n), preserve=round(1.0 - follow, 3))

# 4. Timbre (formant only) -------------------------------------------------------------------------
for f in [0.5, 1, 2, 3, 4, 6, 8, -0.5, -1, -2, -3, -4, -6, -8]:
    lighter = f > 0
    word = "Lighter" if lighter else "Deeper"
    add(f"Timbre {word} {fmt_st(f)}", "Timbre", "Vocal",
        f"Moves the formants by {fmt_st(f)} semitones without changing the pitch: the vowel resonances move "
        f"{'up, which usually reads as a smaller or brighter source' if lighter else 'down, which usually reads as a larger or darker source'}.",
        "Solo voice or a monophonic instrument with clear resonances.",
        f"Same melody, {'lighter' if lighter else 'deeper'} timbre.",
        ("Formant moves change perceived size and character; they are timbre changes, not a reliable conversion "
         "of age or gender. Beyond about 4 semitones vowels begin to sound synthetic."),
        formant=float(f))

# 5. Speech & Dialogue -----------------------------------------------------------------------------
speech = [
    ("Dialogue Lift +1", 1.0, 0.0, 0.0, "Raises a spoken line by one semitone for continuity edits."),
    ("Dialogue Settle -1", -1.0, 0.0, 0.0, "Lowers a spoken line by one semitone for continuity edits."),
    ("Dialogue Match +0.5", 0.5, 0.0, 0.0, "Nudges a take up by a quarter tone so it sits with adjacent takes."),
    ("Dialogue Match -0.5", -0.5, 0.0, 0.0, "Nudges a take down by a quarter tone so it sits with adjacent takes."),
    ("Voice-Over Deepen", -2.0, -1.0, 0.0, "Lowers the pitch two semitones and the formants one, for a calmer, deeper read."),
    ("Voice-Over Brighten", 1.0, 0.7, 0.0, "Raises pitch and formants slightly for a more energetic read."),
    ("Narrator Weight", -1.0, -0.5, 0.0, "Adds a little weight to a narration without an obvious effect."),
    ("Announcer Lift", 2.0, 0.0, 0.0, "Raises an announcement two semitones, keeping the voice's size."),
    ("Podcast Even +0.3", 0.3, 0.0, 0.0, "A barely audible lift for matching guests recorded on different days."),
    ("Podcast Even -0.3", -0.3, 0.0, 0.0, "A barely audible drop for matching guests recorded on different days."),
    ("Character Voice Small", 3.0, 2.0, 0.0, "Pitch and formants up for a small-character read in audio drama."),
    ("Character Voice Large", -3.0, -2.5, 0.0, "Pitch and formants down for a large-character read in audio drama."),
]
for name, p, f, _, desc in speech:
    add(name, "Speech & Dialogue", "Vocal", desc,
        "Spoken voice, close-miked, dry.",
        "Natural-sounding speech at the new pitch; consonants and breaths unprocessed.",
        "Speech has fast pitch movements; very large shifts are not intended here.",
        pitch=p, formant=f, transient=0.6)

# 6. Retune Reference ------------------------------------------------------------------------------
def cents(f_from: float, f_to: float) -> float:
    return 1200.0 * math.log2(f_to / f_from)


retunes = [(432, 440), (440, 432), (442, 440), (440, 442), (443, 440), (440, 443), (444, 440), (440, 444),
           (435, 440), (440, 435)]
for a, b in retunes:
    c = cents(a, b)
    add(f"Reference A{a} to A{b}", "Retune Reference", "Transparent",
        f"Retunes a whole recording from A = {a} Hz to A = {b} Hz ({c:+.2f} cents) with the phase vocoder in "
        "Transparent mode, keeping the spectral envelope in place.",
        "Complete mixes or stems recorded against a different tuning reference.",
        f"The same recording tuned to A = {b} Hz.",
        "Very small shifts; at these amounts the processing is hardly audible, but dense transients still pass "
        "through the phase vocoder.",
        algorithm="Phase Vocoder", fine=round(c, 2))
for pct in (1.0, -1.0):
    c = 1200.0 * math.log2(1.0 + pct / 100.0)
    add(f"Tape Speed {pct:+.0f} %", "Retune Reference", "Transparent",
        f"Corrects the pitch of a recording played {abs(pct):.0f} % too {'slow' if pct > 0 else 'fast'} ({c:+.2f} cents) "
        "without changing its duration.",
        "Transfers from tape or vinyl with a small speed error.",
        "The original pitch with the transfer's timing kept.",
        "Corrects pitch only; the timing of the transfer is not changed.",
        algorithm="Phase Vocoder", fine=round(c, 2))

# 7. Doubling --------------------------------------------------------------------------------------
doubles = [
    ("Double Tight +6 ct", 6.0, 0.4, 0.0, 0.0), ("Double Tight -6 ct", -6.0, 0.4, 0.0, 0.0),
    ("Double Medium +10 ct", 10.0, 0.45, 0.0, 0.0), ("Double Medium -10 ct", -10.0, 0.45, 0.0, 0.0),
    ("Double Wide +16 ct", 16.0, 0.5, 0.0, 0.0), ("Double Wide -16 ct", -16.0, 0.5, 0.0, 0.0),
    ("Double Drift Slow", 8.0, 0.45, 0.25, 0.06), ("Double Drift Lively", -9.0, 0.45, 0.6, 0.08),
    ("Double Thick Blend", 12.0, 0.6, 0.35, 0.05), ("Double Subtle Chorus", 5.0, 0.3, 0.4, 0.04),
]
for name, ct, mix, rate, depth in doubles:
    extra = dict(lfoRate=rate, lfoPitch=depth) if depth > 0 else {}
    add(name, "Doubling", "Vocal",
        f"Blends a copy detuned by {ct:+.0f} cents at {int(mix * 100)} % mix"
        + (f", with a slow {rate:g} Hz drift of {depth:g} semitones" if depth > 0 else "")
        + " to thicken a single take.",
        "Lead or backing vocal, single take.",
        "A thicker voice, like a quick double-track.",
        "A processed copy is not a second performance: timing is identical, so it thickens rather than doubles.",
        fine=ct, mix=mix, **extra)

# 8. Harmony ---------------------------------------------------------------------------------------
for n in [3, 4, 5, 7, 8, 9, 12, -3, -4, -5, -7, -8, -9, -12]:
    add(f"Harmony {fmt_st(n)} st", "Harmony", "Vocal",
        f"Adds a parallel voice {INTERVALS[abs(n)]} {'above' if n > 0 else 'below'} at 50 % mix, formants held in place.",
        "Monophonic lead vocal.",
        "A fixed-interval two-part line. The interval is constant, not diatonic: it follows the input exactly.",
        "Fixed intervals clash with the key on some notes; automate PITCH or use MIDI notes for diatonic lines.",
        pitch=float(n), mix=0.5)
add("Fifth Above Solo", "Harmony", "Vocal",
    "Only the voice a fifth above (100 % wet), for printing a harmony to its own track.",
    "Monophonic lead vocal.", "A harmony part a perfect fifth higher.",
    "Fixed interval; check clashes with the key.", pitch=7.0)
add("Octave Below Blend", "Harmony", "Vocal",
    "Adds the voice an octave below at 35 % for weight under a lead line.",
    "Monophonic lead vocal.", "A fuller lead with a soft octave underneath.",
    "Octave-down copies reveal processing on long notes more than the dry lead does.", pitch=-12.0, mix=0.35)

# 9. Instruments -----------------------------------------------------------------------------------
instruments = [
    ("Guitar Capo +1", 1.0, "Guitar"), ("Guitar Capo +2", 2.0, "Guitar"), ("Guitar Capo +3", 3.0, "Guitar"),
    ("Guitar Capo +5", 5.0, "Guitar"), ("Guitar Capo +7", 7.0, "Guitar"),
    ("Guitar Drop -1", -1.0, "Guitar"), ("Guitar Drop -2", -2.0, "Guitar"),
    ("Piano Transpose +1", 1.0, "Piano"), ("Piano Transpose -1", -1.0, "Piano"),
    ("Piano Transpose +2", 2.0, "Piano"), ("Piano Transpose -2", -2.0, "Piano"),
    ("Ensemble Octave Up", 12.0, "Ensemble"), ("Ensemble Octave Down", -12.0, "Ensemble"),
    ("Bass Down -2", -2.0, "Bass"), ("Bass Down -5", -5.0, "Bass"), ("Bass Octave Down", -12.0, "Bass"),
    ("Mix Bus Key +1", 1.0, "Mix"), ("Mix Bus Key -1", -1.0, "Mix"),
]
for name, n, kind in instruments:
    src = {"Guitar": "Acoustic or electric guitar, chords or arpeggios.",
           "Piano": "Piano or keyboard recordings.",
           "Ensemble": "Strings, pads or other sustained polyphonic parts.",
           "Bass": "Bass guitar or synth bass.",
           "Mix": "A finished mix or a group bus."}[kind]
    add(name, "Instruments", "Polyphonic",
        f"Transposes polyphonic material by {fmt_st(n)} semitones with the phase vocoder, which handles chords and "
        "several notes at once.",
        src, f"The part in a key {abs(n)} semitone{'s' if abs(n) > 1 else ''} {'higher' if n > 0 else 'lower'}.",
        ("The body resonances of the instrument move with the pitch (preservation off), as with a varispeed but "
         "without the tempo change. Percussive attacks soften slightly at large shifts."),
        algorithm="Phase Vocoder", pitch=n)

# 10. Octaver ----------------------------------------------------------------------------------------
octavers = [
    ("Sub Octave Bass 50 %", "Monophonic", -12.0, 0.5, "Bass guitar or monophonic synth bass."),
    ("Sub Octave Bass Solo", "Monophonic", -12.0, 1.0, "Bass guitar or monophonic synth bass."),
    ("Two Octaves Down Blend", "Monophonic", -24.0, 0.35, "Monophonic bass or lead lines."),
    ("Octave Up Shimmer 30 %", "Polyphonic", 12.0, 0.3, "Guitars, pads, pianos."),
    ("Octave Up Blend 50 %", "Polyphonic", 12.0, 0.5, "Guitars, pads, pianos."),
    ("Octave Down Pad", "Polyphonic", -12.0, 0.45, "Sustained pads and string parts."),
    ("Octave Down Lead Voice", "Vocal", -12.0, 0.4, "Monophonic lead vocal."),
    ("Octave Up Lead Voice", "Vocal", 12.0, 0.3, "Monophonic lead vocal."),
    ("Twelfth Up Organ Tone", "Polyphonic", 19.0, 0.25, "Organ, synth or clean guitar."),
    ("Octave Up Solo Line", "Monophonic", 12.0, 1.0, "Monophonic melodies."),
]
for name, mode, n, mix, src in octavers:
    add(name, "Octaver", mode,
        f"{'Blends' if mix < 1.0 else 'Replaces the input with'} a copy {INTERVALS[abs(int(n))]} {'below' if n < 0 else 'above'}"
        + (f" at {int(mix * 100)} % mix." if mix < 1.0 else "."),
        src, "A thicker or octave-doubled sound.",
        "Shifts of an octave or more expose the processing on sustained notes; the dry blend masks part of it.",
        pitch=n, mix=mix)

# 11. Drums & Percussion -------------------------------------------------------------------------------
drums = [
    ("Kick Tune -2", -2.0, "Kick drum"), ("Kick Tune -1", -1.0, "Kick drum"), ("Kick Tune +1", 1.0, "Kick drum"),
    ("Kick Tune +2", 2.0, "Kick drum"), ("Snare Tune +1", 1.0, "Snare drum"), ("Snare Tune +2", 2.0, "Snare drum"),
    ("Snare Tune -2", -2.0, "Snare drum"), ("Toms Lower -3", -3.0, "Tom-toms"), ("Toms Higher +3", 3.0, "Tom-toms"),
    ("Percussion Bright +3", 3.0, "Hand percussion"), ("Drum Loop Key +1", 1.0, "Drum loops"),
    ("Drum Loop Key -1", -1.0, "Drum loops"),
]
for name, n, src in drums:
    add(name, "Drums & Percussion", "Transient Preserve",
        f"Retunes {src.lower()} by {fmt_st(n)} semitones in Transient Preserve mode: phases restart on every hit "
        "and part of the unshifted attack is kept, so the hit stays sharp.",
        src + ".", "The same hits at a new pitch, attacks intact.",
        "The decay is shifted with the pitch; noisy components (snare wires, cymbals) change less than tonal ones.",
        algorithm="Phase Vocoder", pitch=n)

# 12. Live Low Latency ----------------------------------------------------------------------------------
live = [
    ("Live Monitor +2", 2.0, 1.0, "A quick lift for a singer's monitor mix."),
    ("Live Monitor -2", -2.0, 1.0, "A quick drop for a singer's monitor mix."),
    ("Live Harmony Fifth", 7.0, 0.5, "A parallel fifth for live use."),
    ("Live Harmony Third", 4.0, 0.5, "A parallel major third for live use."),
    ("Live Octave Down", -12.0, 0.5, "An octave-down blend for live use."),
    ("Live Octave Up", 12.0, 0.35, "An octave-up blend for live use."),
    ("Live Detune Double", 0.12, 0.45, "A detuned double for live vocals."),
    ("Live Deep Character", -5.0, 1.0, "A deeper character voice for live performance."),
    ("Live Small Character", 5.0, 1.0, "A smaller character voice for live performance."),
    ("Live Guitar Drop -2", -2.0, 1.0, "Drop tuning for a guitar on stage."),
]
for name, n, mix, desc in live:
    is_detune = abs(n) < 1.0
    settings = dict(algorithm="Granular", mix=mix)
    if is_detune:
        settings["fine"] = round(n * 100.0, 1)
    else:
        settings["pitch"] = n
    add(name, "Live Low Latency", "Vocal",
        desc + " Uses the granular engine, whose latency is about 12.5 ms at 48 kHz.",
        "Live voice or instrument where latency matters more than polish.",
        "Real-time transposition with low delay.",
        "The granular engine is rougher than the phase vocoder, more so for large shifts and complex sounds.",
        **settings)

# 13. Creative Character ----------------------------------------------------------------------------------
creative = [
    ("Chipmunk", 12.0, 0.0, 0.0, 1.0, "Pitch up an octave with the formants following fully (preservation off): the classic sped-up voice."),
    ("Giant", -12.0, 0.0, 0.0, 1.0, "Pitch down an octave with the formants following fully: the classic slowed-down voice."),
    ("Cartoon High", 7.0, 3.0, 1.0, 1.0, "Pitch up a fifth with extra formant lift for an animated character."),
    ("Ogre", -7.0, -4.0, 1.0, 1.0, "Pitch down a fifth and formants down four semitones for a heavy character."),
    ("Formant Flip Up", -5.0, 5.0, 1.0, 1.0, "Pitch down, formants up: an unusual small-but-low voice."),
    ("Formant Flip Down", 5.0, -5.0, 1.0, 1.0, "Pitch up, formants down: an unusual large-but-high voice."),
    ("Alien Resonance", 0.0, 9.0, 1.0, 1.0, "Formants far up at unchanged pitch: a synthetic, small resonance."),
    ("Cave Resonance", 0.0, -9.0, 1.0, 1.0, "Formants far down at unchanged pitch: a hollow, large resonance."),
    ("Hollow Voice", 0.0, 0.0, 1.0, 0.3, "Flattens the formant contrast to 30 %: vowels blur into a hollow tone."),
    ("Exaggerated Vowels", 0.0, 0.0, 1.0, 1.8, "Raises the formant contrast to 180 %: vowels become pronounced."),
    ("Squeak", 19.0, 6.0, 1.0, 1.0, "An octave and a fifth up with lighter formants for comedic effects."),
    ("Rumble", -19.0, -6.0, 1.0, 1.0, "An octave and a fifth down with deeper formants for creature design."),
    ("Half Follow Up", 7.0, 0.0, 0.5, 1.0, "A fifth up with the formants following half way (Creative mode default)."),
    ("Half Follow Down", -7.0, 0.0, 0.5, 1.0, "A fifth down with the formants following half way."),
    ("Bright Puppet", 4.0, 4.0, 1.0, 1.2, "Pitch and formants up a major third with slightly stronger vowels."),
    ("Dark Puppet", -4.0, -4.0, 1.0, 1.2, "Pitch and formants down a major third with slightly stronger vowels."),
    ("Thin Radio Voice", 0.0, 2.0, 1.0, 0.6, "Formants up with softer contrast and a bright tilt for a thin sound."),
    ("Muffled Giant", -5.0, -3.0, 1.0, 0.7, "Lower pitch and formants with softer contrast and a dark tilt."),
    ("Tiny Helper", 9.0, 5.0, 1.0, 1.0, "Pitch up a major sixth, formants up five semitones."),
    ("Old Machine", -2.0, 0.0, 1.0, 0.4, "Slightly lower, with formant contrast reduced to 40 % for a dull, mechanical tone."),
]
for name, p, f, pres, inten, desc in creative:
    extra = {}
    if name == "Thin Radio Voice":
        extra["tilt"] = 2.5
    if name == "Muffled Giant":
        extra["tilt"] = -2.5
    add(name, "Creative Character", "Creative", desc,
        "Voice for sound design, animation, games or audio drama.",
        "A deliberately transformed voice.",
        "Intended as an effect: artefacts are part of the character at these settings.",
        pitch=p, formant=f, preserve=pres, intensity=inten, **extra)

# 14. Formant Sculpt ------------------------------------------------------------------------------------
sculpt = [
    ("F1 Up 2 st", dict(f1Shift=2.0), "Raises F1, which phonetics associates with a more open vowel (lower tongue and jaw)."),
    ("F1 Down 2 st", dict(f1Shift=-2.0), "Lowers F1, associated with a more closed vowel."),
    ("F1 Up 4 st", dict(f1Shift=4.0), "A strong F1 raise: vowels sound clearly more open."),
    ("F1 Down 4 st", dict(f1Shift=-4.0), "A strong F1 drop: vowels sound clearly more closed."),
    ("F2 Up 2 st", dict(f2Shift=2.0), "Raises F2, associated with a more front vowel."),
    ("F2 Down 2 st", dict(f2Shift=-2.0), "Lowers F2, associated with a more back (rounded) vowel."),
    ("F2 Up 4 st", dict(f2Shift=4.0), "A strong F2 raise: vowels move towards the front."),
    ("F2 Down 4 st", dict(f2Shift=-4.0), "A strong F2 drop: vowels move towards the back."),
    ("F3 Up 2 st", dict(f3Shift=2.0), "Raises F3, which changes the voice's colour in the upper midrange."),
    ("F3 Down 2 st", dict(f3Shift=-2.0), "Lowers F3, darkening the upper midrange colour."),
    ("F1 Boost +4 dB", dict(f1Gain=4.0), "Emphasises the first formant: a fuller, more open vowel colour."),
    ("F1 Cut -4 dB", dict(f1Gain=-4.0), "Softens the first formant: a lighter vowel colour."),
    ("F2 Boost +4 dB", dict(f2Gain=4.0), "Emphasises the second formant for vowel clarity."),
    ("F2 Cut -4 dB", dict(f2Gain=-4.0), "Softens the second formant."),
    ("F3 Presence +3 dB", dict(f3Gain=3.0), "Lifts the third formant region for presence."),
    ("F4 Air +3 dB", dict(f4Gain=3.0), "Lifts the fourth formant region for a more open top."),
]
for name, settings, desc in sculpt:
    add(name, "Formant Sculpt", "Vocal",
        desc + " The amount is scaled by the tracker's confidence in that formant.",
        "Solo voice with clear vowels.",
        "The same performance with one formant moved or reshaped.",
        "Formant tracking follows the strongest resonances; on breathy, noisy or high-pitched material the "
        "confidence drops and the effect weakens on purpose.",
        **settings)

# 15. Tone Shaping --------------------------------------------------------------------------------------
tone = [
    ("Warm Tilt", dict(tilt=-1.5), "A gentle downward tilt (-1.5 dB per octave around 1 kHz) for a warmer tone."),
    ("Bright Tilt", dict(tilt=1.5), "A gentle upward tilt (+1.5 dB per octave around 1 kHz) for a brighter tone."),
    ("Dark Tilt", dict(tilt=-3.0), "A stronger downward tilt for a dark tone."),
    ("Airy Tilt", dict(tilt=3.0), "A stronger upward tilt (+3 dB per octave around 1 kHz) for an airy, open top."),
    ("Flatten Formants 50 %", dict(intensity=0.5), "Halves the formant contrast for a smoother, less vowel-specific tone."),
    ("Focus Formants 140 %", dict(intensity=1.4), "Strengthens the formant contrast for more defined vowels."),
    ("Smooth Formants", dict(smoothness=0.8), "Strong temporal smoothing of the envelope to calm formant flutter."),
    ("Responsive Formants", dict(smoothness=0.05), "Minimal smoothing so the envelope follows fast vowel changes."),
    ("Up 5 With Brightness Comp", dict(pitch=5.0, brightness=1.0), "A fourth up with brightness compensation, which counters the centroid rise of the shift."),
    ("Down 5 With Brightness Comp", dict(pitch=-5.0, brightness=1.0), "A fourth down with brightness compensation, which counters the darkening of the shift."),
    ("Up 12 Brightness Comp", dict(pitch=12.0, brightness=0.7, preserve=0.75), "An octave up with partial follow and brightness compensation."),
    ("Down 12 Brightness Comp", dict(pitch=-12.0, brightness=0.7, preserve=0.75), "An octave down with partial follow and brightness compensation."),
]
for name, settings, desc in tone:
    add(name, "Tone Shaping", "Vocal", desc,
        "Voice or a monophonic instrument.",
        "A colour change that stays inside the formant processing.",
        "These are broad spectral moves; for precise EQ use an equaliser.",
        **settings)

# 16. Modulation (free) ---------------------------------------------------------------------------------
mods = [
    ("Vibrato Gentle", 5.0, 0.15, 0.0, "A gentle 5 Hz vibrato of 0.15 semitones added on top of the performance."),
    ("Vibrato Deep", 6.0, 0.5, 0.0, "A pronounced 6 Hz vibrato of half a semitone."),
    ("Slow Drift", 0.2, 0.08, 0.0, "A slow 0.2 Hz pitch drift, like a slightly unstable tape."),
    ("Warble", 9.0, 0.3, 0.0, "A fast 9 Hz pitch warble of 0.3 semitones for an unsteady, wobbly effect."),
    ("Seasick", 0.5, 0.6, 0.0, "A slow, wide pitch sway (0.5 Hz, 0.6 semitones) for a disorienting effect."),
    ("Siren", 0.3, 3.0, 0.0, "A very wide, slow pitch sweep for sound design."),
    ("Formant Wobble", 3.0, 0.0, 2.0, "Formants move two semitones up and down at 3 Hz at unchanged pitch."),
    ("Formant Sweep Slow", 0.1, 0.0, 4.0, "A slow formant sweep of four semitones at 0.1 Hz, at unchanged pitch."),
    ("Formant Flutter", 7.0, 0.0, 1.0, "A fast 7 Hz formant flutter of one semitone."),
    ("Pitch And Formant Sway", 4.0, 0.2, 1.5, "Pitch and formants modulated together at 4 Hz."),
]
for name, rate, pd, fd, desc in mods:
    add(name, "Modulation", "Vocal", desc,
        "Voice or monophonic instruments.",
        "A moving, modulated version of the input.",
        "The LFO is a sine; deep pitch modulation exposes processing on sustained notes.",
        lfoRate=rate, lfoPitch=pd, lfoFormant=fd)

# 17. Modulation (synced) -------------------------------------------------------------------------------
synced = [
    ("Sync Vibrato 1/16", "1/16", 0.25, 0.0), ("Sync Vibrato 1/8T", "1/8T", 0.3, 0.0),
    ("Sync Pitch Pulse 1/8", "1/8", 0.5, 0.0), ("Sync Pitch Sway 1/2", "1/2", 0.7, 0.0),
    ("Sync Formant Pulse 1/8", "1/8", 0.0, 2.0), ("Sync Formant Pulse 1/4", "1/4", 0.0, 3.0),
    ("Sync Formant Sweep 1 Bar", "1 bar", 0.0, 4.0), ("Sync Formant Sweep 2 Bars", "2 bars", 0.0, 5.0),
    ("Sync Dotted Wobble 1/4.", "1/4.", 0.2, 1.5), ("Sync Slow Swell 4 Bars", "4 bars", 0.3, 2.0),
]
for name, div, pd, fd in synced:
    add(name, "Tempo-Synced Modulation", "Vocal",
        f"An LFO locked to the host tempo with a period of {div}; pitch depth {pd:g} st, formant depth {fd:g} st. "
        "While the transport plays, the phase follows the song position.",
        "Voice, synths or loops in a tempo-based session.",
        "Rhythmic pitch or formant movement in time with the song.",
        "Needs a host that reports tempo; without one the LFO runs at 120 BPM.",
        lfoSync=True, lfoDivision=div, lfoPitch=pd, lfoFormant=fd)

# 18. MIDI Control --------------------------------------------------------------------------------------
midi = [
    ("MIDI Notes Transpose", dict(midiMode="Notes"), "A held MIDI note transposes relative to middle C (MIDI 60); release returns to the original pitch."),
    ("MIDI Pitch Bend 2", dict(midiMode="Pitch Bend", bendRange=2), "The pitch wheel bends the input up to two semitones either way."),
    ("MIDI Pitch Bend 12", dict(midiMode="Pitch Bend", bendRange=12), "The pitch wheel bends the input up to an octave either way."),
    ("MIDI Bend And Notes", dict(midiMode="Bend + Notes", bendRange=2), "Notes set the transposition and the wheel adds bends on top."),
    ("MIDI Notes Harmony", dict(midiMode="Notes", mix=0.5), "MIDI notes set a harmony voice blended at 50 % with the dry input."),
    ("MIDI Notes Linked Formants", dict(midiMode="Notes", link=True), "MIDI transposition with formants following it, for character shifts played from a keyboard."),
]
for name, settings, desc in midi:
    add(name, "MIDI Control", "Vocal", desc,
        "Any monophonic source; route a MIDI track to the plugin.",
        "Pitch played or automated from MIDI.",
        "Changes take effect at the next 256-sample control step (about 5 ms at 48 kHz).",
        **settings)

# 19. Extreme -------------------------------------------------------------------------------------------
extreme = [
    ("Extreme +24", 24.0, 0.0), ("Extreme -24", -24.0, 0.0), ("Extreme +19", 19.0, 0.0), ("Extreme -19", -19.0, 0.0),
    ("Extreme +17", 17.0, 0.0), ("Extreme -17", -17.0, 0.0), ("Extreme Formant +12", 0.0, 12.0),
    ("Extreme Formant -12", 0.0, -12.0), ("Extreme Up With Formants Down", 12.0, -6.0),
    ("Extreme Down With Formants Up", -12.0, 6.0),
]
for name, p, f in extreme:
    add(name, "Extreme", "Extreme",
        f"Pitch {fmt_st(p)} st, formants {fmt_st(f)} st in Extreme mode, which raises overlap and envelope smoothing "
        "to keep very large moves as clean as the method allows.",
        "Voice or monophonic sources for sound design.",
        "A drastic transformation.",
        "No method transposes this far without audible artefacts; select the Ultra or Offline Master quality for "
        "the cleanest result (presets never change the quality).",
        pitch=p, formant=f)

# 20. Stereo --------------------------------------------------------------------------------------------
stereo = [
    ("Stereo Bus Linked +2", "Linked", 2.0, "One analysis for both channels: the stereo image of a mix stays intact."),
    ("Stereo Bus Linked -2", "Linked", -2.0, "One analysis for both channels: the stereo image of a mix stays intact."),
    ("Dual Mono +3", "Independent", 3.0, "Each channel analysed and processed on its own, for two unrelated mono sources on one track."),
    ("Dual Mono -3", "Independent", -3.0, "Each channel analysed and processed on its own."),
    ("Mid Side +1", "Mid/Side", 1.0, "Mid and side processed independently, for wide recordings whose side signal is mostly ambience."),
    ("Mid Side -1", "Mid/Side", -1.0, "Mid and side processed independently."),
]
for name, st, p, desc in stereo:
    add(name, "Stereo", "Polyphonic", desc + f" Transposes by {fmt_st(p)} semitones.",
        "Stereo material.", "Transposed stereo material.",
        "Independent and Mid/Side processing can loosen the image slightly; the Artifact Monitor reports the change "
        "of inter-channel correlation.",
        algorithm="Phase Vocoder", stereo=st, pitch=p)

# 21. Utility -------------------------------------------------------------------------------------------
utility = [
    ("Null Test Transparent", "Transparent", dict(), "No shift in Transparent mode: the output equals the input delayed by the latency, for checking delay compensation and phase alignment."),
    ("Consonant Guard Max", "Vocal", dict(pitch=3.0, consonants=1.0, breath=1.0, transient=0.8), "A shift that leaves consonants, breaths and attacks as untouched as possible."),
    ("Process Everything", "Vocal", dict(pitch=3.0, consonants=0.0, breath=0.0), "A shift where consonants and breaths are formant-processed like vowels, for comparison."),
    ("Manual Integrity +5", "Vocal", dict(pitch=5.0, integrity="Manual"), "A shift with integrity control set to Manual: nothing changes on its own."),
    ("Assisted Integrity +5", "Vocal", dict(pitch=5.0, integrity="Assisted"), "A shift with integrity control set to Assisted: the Engine page recommends an engine without applying it."),
    ("PSOLA Voice +4", "Monophonic", dict(pitch=4.0, algorithm="PSOLA"), "Forces the PSOLA engine, which keeps attacks and consonants intact on monophonic voice."),
    ("Phase Vocoder Voice +4", "Vocal", dict(pitch=4.0, algorithm="Phase Vocoder"), "Forces the phase vocoder on a voice, for comparison with PSOLA and Hybrid."),
    ("Hybrid Voice +4", "Vocal", dict(pitch=4.0, algorithm="Hybrid"), "Forces the hybrid engine: PSOLA where the voice is confidently monophonic, phase vocoder elsewhere."),
]
for name, mode, settings, desc in utility:
    add(name, "Utility", mode, desc,
        "Any.", "A reference setting for comparisons and checks.",
        "Utility presets are references, not finished sounds.",
        **settings)


# 22. Vocal Production ----------------------------------------------------------------------------------
production = [
    ("Belt Down -1", "Vocal", dict(pitch=-1.0),
     "Lowers a belted take by a semitone with the formants held, so the power of the vowels stays."),
    ("Breathy Take +2", "Vocal", dict(pitch=2.0, consonants=1.0, breath=1.0, transient=0.7),
     "Two semitones up with breath, consonant and attack protection at their strongest, for airy pop vocals."),
    ("Head Voice Steady +2", "Vocal", dict(pitch=2.0, smoothness=0.5),
     "Two semitones up with more envelope smoothing (50 %), which steadies the envelope estimate on light, "
     "airy passages whose upper harmonics are weak."),
    ("Creaky Voice -2", "Monophonic", dict(pitch=-2.0, transient=0.8),
     "Two semitones down with transient preservation raised, so the irregular pulses of creaky voice keep their edge."),
    ("Backing Stack Octave Up", "Vocal", dict(pitch=12.0, mix=0.4),
     "An octave-up copy at 40 % for a lighter backing stack."),
    ("Rap Octave Down Blend", "Vocal", dict(pitch=-12.0, mix=0.3),
     "An octave-down copy at 30 % under a rap vocal for weight, a common production technique."),
    ("Ad-Lib Character", "Vocal", dict(pitch=5.0, formant=2.0, mix=0.8),
     "A fourth up with lighter formants at 80 % for ad-libs that stand apart from the lead."),
    ("Choir Thickener", "Polyphonic", dict(fine=8.0, mix=0.4, algorithm="Phase Vocoder"),
     "A copy detuned by 8 cents at 40 % on a choir or ensemble bus for a denser texture."),
]
for name, mode, settings, desc in production:
    add(name, "Vocal Production", mode, desc,
        "Vocal tracks in a production.", "A production-ready variation of the take.",
        "Settings are a starting point; adjust the amount to the take.",
        **settings)


# 23. Fixed Note And Glide ------------------------------------------------------------------------------
# (name, settings, description, needs MIDI)
fixed = [
    ("Robot C3", dict(fixedNote=True, note=48), "Holds the voice on C3 whatever it sings: the plain robot, with the vowels where they were.", False),
    ("Robot G3", dict(fixedNote=True, note=55), "The same robot on G3, closer to where a female voice speaks, so the consonants sit better.", False),
    ("Robot Low A2", dict(fixedNote=True, note=45, formant=-2.0), "Held on A2 with formants two semitones lower, a larger machine.", False),
    ("Robot Giant", dict(fixedNote=True, note=36, formant=-5.0), "Held on C2 with formants five semitones lower: separate pulses, a very large speaker.", False),
    ("Robot Small", dict(fixedNote=True, note=60, formant=4.0), "Held on C4 with formants four semitones higher, a small toy-like machine.", False),
    ("Half Robot", dict(fixedNote=True, note=48, fixedAmount=0.5), "Takes half of the melody out: the voice still moves, but always leans towards C3.", False),
    ("Monotone Speech", dict(fixedNote=True, note=50, fixedAmount=0.85, transient=0.7), "Flattens speech to a near monotone on D3 and leaves 15 % of the intonation, which keeps it understandable.", False),
    ("Robot Layer", dict(fixedNote=True, note=48, mix=0.5), "A robot on C3 at 50 % under the untouched voice, for a doubled machine-and-human effect.", False),
    ("Robot With Vibrato", dict(fixedNote=True, note=50, lfoPitch=0.35, lfoRate=5.5), "Replaces the singer's own vibrato with an even one of a third of a semitone at 5.5 Hz on D3.", False),
    ("Robot Formant Pulse", dict(fixedNote=True, note=43, lfoFormant=2.5, lfoRate=6.0), "Held on G2 while the formants pulse by two and a half semitones six times a second.", False),
    ("MIDI Robot", dict(fixedNote=True, note=48, midiMode="Notes"), "Plays the voice from the keyboard: the key you hold is the note it speaks on; with no key down it rests on C3.", True),
    ("MIDI Robot Glide", dict(fixedNote=True, note=48, midiMode="Bend + Notes", glide=True, glideTime=120.0), "The keyboard plays the voice and every note slides into the next in 120 ms; the wheel bends on top.", True),
    ("MIDI Robot Legato", dict(fixedNote=True, note=48, midiMode="Notes", glide=True, glideTime=180.0, glideLegato=True), "Overlapping keys slide in 180 ms, detached ones start at their pitch, as on a mono synthesiser.", True),
    ("MIDI Talking Lead", dict(fixedNote=True, note=57, midiMode="Bend + Notes", glide=True, glideTime=60.0, intensity=1.35), "A talking lead line: quick 60 ms slides and formants 35 % stronger, so the vowels cut through.", True),
    ("MIDI Transpose Glide", dict(midiMode="Notes", glide=True, glideTime=90.0), "Keys transpose the voice relative to middle C, its own melody kept, and the transposition slides in 90 ms.", True),
    ("MIDI Slow Portamento", dict(midiMode="Bend + Notes", glide=True, glideTime=450.0), "Transposition from the keyboard with a slow 450 ms slide between notes, for sweeps and risers.", True),
]
for name, settings, desc, midi in fixed:
    add(name, "Fixed Note And Glide", "Vocal", desc,
        "One voice at a time" + ("; route a MIDI track to the plugin." if midi else ", spoken or sung."),
        "A voice played like an instrument." if midi else "A voice held on one note.",
        "Chords are not held: they keep their notes. A note far from the sung pitch (more than an octave) sounds artificial.",
        **settings)


def slug(s: str) -> str:
    return re.sub(r"[^a-z0-9]+", "-", s.lower()).strip("-")


def main() -> None:
    names = [p["name"] for p in PRESETS]
    dupes = {n for n in names if names.count(n) > 1}
    if dupes:
        raise SystemExit(f"duplicate preset names: {sorted(dupes)}")
    if OUT_DIR.exists():
        shutil.rmtree(OUT_DIR)
    OUT_DIR.mkdir(parents=True)
    categories: dict[str, list[dict]] = {}
    for i, p in enumerate(PRESETS):
        doc = {"schema": "zygote-pitch-preset", "schemaVersion": 1, "name": p["name"], "category": p["category"],
               "description": p["description"], "intendedSource": p["intendedSource"],
               "intendedResult": p["intendedResult"], "limitations": p["limitations"], "author": "ZygoteCode",
               "version": "1.0.0", "parameters": p["parameters"]}
        fname = f"{i:03d}_{slug(p['category'])}__{slug(p['name'])}.json"
        (OUT_DIR / fname).write_text(json.dumps(doc, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        categories.setdefault(p["category"], []).append(p)

    lines = ["# ZYGOTE PITCH — Libreria dei preset di fabbrica", "",
             f"{len(PRESETS)} preset in {len(categories)} categorie, generati da "
             "`Tools/Presets/generate_factory_presets.py` e inclusi nel plugin. Testi in inglese, come "
             "nell'interfaccia. Nessun preset cambia il profilo di qualità (latenza) né il bypass.", ""]
    for cat, items in categories.items():
        lines += [f"## {cat} ({len(items)})", "", "| Preset | Description |", "|---|---|"]
        for p in items:
            lines.append(f"| {p['name']} | {p['description']} |")
        lines.append("")
    DOC.write_text("\n".join(lines), encoding="utf-8")
    print(f"{len(PRESETS)} presets in {len(categories)} categories -> {OUT_DIR}")


if __name__ == "__main__":
    main()
