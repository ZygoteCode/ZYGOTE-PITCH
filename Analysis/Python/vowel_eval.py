"""Does a voice keep its high band while the vowels change, over a rumble, and how still is it on a held note?
Criteria fixed on release 0.5.0; the same signals and measures judge every version (older ones know no held note).

Suites
  vowels         every pair of vowels sung with one glide of the formants (0.3 s), 110-520 Hz, little and much breath, against
                 the ideal: the same tract at the new pitch. Per 10 ms, the level of three bands (0.3-1.2, 1.2-2.6 and
                 2.6-4.6 kHz) against the ideal's; a "hole" is a moment in which one of them lies more than 8 dB off its own
                 median over +-200 ms.
  rumble         a voice with something under it: noise of 25-90 Hz, a tone at 45 Hz, mains hum. Share of the time in which the
                 high band lies more than 8 dB off the ideal's.
  recorded       holes in VocalSet singing on e, i, o, u, and in the breathy recordings on i and u (not included; --vocalset
                 <...>/VocalSet/FULL). No ideal exists: the output against the input, clearly periodic frames only, bands within
                 35 dB of the loudest.
  note           FIXED NOTE on synthetic voices that sing vibrato and scales, against the same tract on a constant pitch:
                 cents from the note, harmonic levels, noise between the harmonics.
  note_recorded  FIXED NOTE and MIDI keys on sung (and with --ptdb <...>/PTDB-TUG/extracted/"SPEECH DATA" spoken) recordings: share
                 of the frames within 25 cents of the note, bursts the input does not have, peak against the input's.

    .venv/Scripts/python Analysis/Python/vowel_eval.py --vocalset "<path>/VocalSet/FULL" --out vowel.json
"""
from __future__ import annotations

import argparse
import itertools
import json
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.ndimage import median_filter
from scipy.signal import butter, sosfilt

sys.path.insert(0, str(Path(__file__).parent))
import material_eval as M  # noqa: E402
import vocalset_eval as V  # noqa: E402
import voice_eval as W  # noqa: E402

FS = 48000
VOWELS = dict(W.VOWELS, u=((310, 60), (870, 90), (2250, 150), (3300, 250), (4400, 300)))
PAIRS = [(a, b) for a, b in itertools.permutations("aeiou", 2) if a < b or (a, b) in (("i", "e"), ("i", "a"))]
BANDS = ((300, 1200), (1200, 2600), (2600, 4600))
HOLE_DB = 8.0
VOCAL = dict(mode="Vocal", quality="Balanced", preserve=1.0, autolevel=0, **json.loads(os.environ.get("ZP_EVAL_SET", "{}")))  # --set
UNDER = (("none", 0), ("rumble", -12), ("rumble", -6), ("tone 45 Hz", -10), ("hum", -10), ("hum", -20))
ENGINES = {"Balanced": dict(quality="Balanced"), "Low Latency": dict(quality="Low Latency"), "PSOLA": dict(algorithm="PSOLA"),
           "Hybrid": dict(algorithm="Hybrid"), "Granular": dict(algorithm="Granular"), "Formants move": dict(preserve=0)}


def render(x: np.ndarray, settings: dict, fs: int = FS, exe: str | None = None, keys: str | None = None) -> np.ndarray:
    """First channel of the output, aligned with the input. keys: "seconds:note,seconds:-" for the MIDI keys."""
    with tempfile.TemporaryDirectory() as d:
        src, dst = os.path.join(d, "in.wav"), os.path.join(d, "out.wav")
        wavfile.write(src, fs, x.astype(np.float32))
        cmd = [exe or str(M.RENDER), "--in", src, "--out", dst, "--align", "--block", "512"] + (["--keys", keys] if keys else [])
        for k, v in dict(VOCAL, **settings).items():
            cmd += ["--set", f"{k}={v}"]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(f"zpitch_render failed: {res.stderr}")
        y = wavfile.read(dst)[1].astype(np.float64)
    return y if y.ndim == 1 else y[:, 0]


STEP = 96  # samples between two shapes of the tract


def sung(track: np.ndarray, ratio: float, shapes: np.ndarray, breath: float, seed: int) -> np.ndarray:
    """A voice along an f0 track; shapes: formants (frequency, bandwidth) every STEP samples. ratio transposes the source,
    not the tract."""
    n, rng = len(track), np.random.default_rng(seed)
    every, at = np.arange(n), np.arange(0, n + STEP, STEP)
    f = np.interp(at, every, track) * ratio
    phase = 2 * np.pi * np.cumsum(track) * ratio / FS
    moving = [(shapes[:, i, 0], shapes[:, i, 1]) for i in range(shapes.shape[1])]
    x = np.zeros(n)
    for k in range(1, int(9500 / f.min()) + 1):
        h = W.tract(k * f, moving) * np.clip((10000 - k * f) / 500, 0, 1)
        x += np.interp(every, at, np.abs(h)) * np.cos(k * phase + np.interp(every, at, np.unwrap(np.angle(h))))
    e, w, y = rng.normal(size=n + 2048), np.hanning(1025)[:-1], np.zeros(n + 2048)
    grid = np.maximum(np.arange(513) * FS / 1024, 1.0)
    for s in range(0, n, 256):
        y[s: s + 1024] += np.fft.irfft(np.fft.rfft(e[s: s + 1024] * w) * W.tract(grid, shapes[s // STEP]), 1024) * w / 1.5
    return x + breath * np.sqrt(FS / 2) * y[:n]


def vowel_glide(f0: float, first: str, last: str, breath: float, ratio: float = 1.0, seed: int = 3) -> np.ndarray:
    n = int(1.5 * FS)
    t, a, b = np.arange(n) / FS, np.array(VOWELS[first], float), np.array(VOWELS[last], float)
    u = np.clip((np.arange(0, n + STEP, STEP) / FS - 0.55) / 0.3, 0, 1)
    shapes = a + (b - a) * (u * u * (3 - 2 * u))[:, None, None]
    return sung(f0 * 2 ** (25 / 1200 * np.sin(2 * np.pi * 5.3 * t)), ratio, shapes, breath, seed)


def bands(y: np.ndarray, f0: float, first: float = 0.2, last: float = 1.35) -> np.ndarray:
    """Level (dB) of the three bands every 10 ms, windows of two periods of f0."""
    n = int(2.0 * FS / f0) | 1
    w, f, out = np.hanning(n), np.fft.rfftfreq(8192, 1 / FS), []
    for c in range(int(first * FS), int(last * FS), 480):
        p = np.abs(np.fft.rfft(y[c - n // 2: c - n // 2 + n] * w, 8192)) ** 2
        out.append([10 * np.log10(p[(f >= a) & (f < b)].sum() + 1e-14) for a, b in BANDS])
    return np.array(out)


def holes(d: np.ndarray) -> np.ndarray:
    return np.abs(d - median_filter(d, size=(41, 1), mode="nearest")) > HOLE_DB


def vowels_case(job) -> list[dict]:
    f0, (a, b), breath, exe = job
    x = vowel_glide(f0, a, b, breath)
    g, rows = 0.3 / np.abs(x).max(), []
    for st in (-12, -5):
        r = 2 ** (st / 12)
        d = bands(render(g * x, dict(pitch=st), exe=exe), f0 * r) - bands(g * vowel_glide(f0, a, b, breath, r), f0 * r)
        rows.append(dict(suite="vowels", f0=f0, vowels=a + b, breath=breath, shift=st, holes_ms=10 * int(holes(d).any(1).sum()),
                         deepest=float((d - np.median(d, 0)).min())))
    return rows


def under(kind: str, n: int, level: float) -> np.ndarray:
    t = np.arange(n) / FS
    if kind == "none":
        return np.zeros(n)
    if kind == "tone 45 Hz":
        return level * np.sin(2 * np.pi * 45 * t)
    if kind == "hum":
        return level * (np.sin(2 * np.pi * 50 * t) + 0.5 * np.sin(2 * np.pi * 100 * t + 1) + 0.7 * np.sin(2 * np.pi * 150 * t + 2))
    y = sosfilt(butter(2, (25, 90), "band", fs=FS, output="sos"), np.random.default_rng(1).normal(size=n + FS))[FS:]
    return y / np.sqrt(np.mean(y ** 2)) * level / np.sqrt(2)


def rumble_case(job) -> list[dict]:
    """The disturbance is given in dB against the strongest harmonic."""
    f0, (a, b), (kind, db), exe = job
    x = vowel_glide(f0, a, b, 0.002)
    g = 0.3 / np.abs(x).max()
    top = (np.abs(np.fft.rfft(g * x[20000: 20000 + 16384] * np.hanning(16384))) / 4096).max()
    y = render(g * x + under(kind, len(x), top * 10 ** (db / 20)), dict(pitch=-12), exe=exe)
    d = (bands(y, f0 / 2) - bands(g * vowel_glide(f0, a, b, 0.002, 0.5), f0 / 2))[:, 2]
    return [dict(suite="rumble", f0=f0, vowels=a + b, under=f"{kind} {db} dB", lost=float(np.mean(np.abs(d) > HOLE_DB)), level=float(np.median(d)))]


def recorded_files(root: Path) -> list[tuple[str, str]]:
    out = []
    for s in sorted(p for p in root.iterdir() if p.is_dir()):
        for v in "eiou":
            q = sorted(f for f in s.rglob(f"*_{v}.wav") if not f.name.startswith("._")
                       and any(k in str(f) for k in ("straight", "vibrato", "slow", "forte", "belt", "breathy")))
            if q:
                out += [("e i o u", str(q[len(q) // 3])), ("e i o u", str(q[2 * len(q) // 3]))]
        out += [("breathy i u", str(f)) for v in "iu" for f in sorted(s.rglob(f"*breathy*_{v}.wav")) if not f.name.startswith("._")]
    return out


def recorded_case(job) -> list[dict]:
    group, path, exe = job
    fs, x = V.load(path)
    x = x[int(0.3 * fs): int(5.3 * fs)]
    hop, length = int(0.01 * fs), int(0.05 * fs)
    _, clear = V.nccf_f0(x, fs, hop)
    clear = np.where(V.energy_gate(x, fs, hop, len(clear)), clear, 0)
    n = len(clear) - 4
    ok = np.convolve(clear[:n] > 0.8, np.ones(21), "same") >= 21
    if not ok.any():
        return []
    w, f = np.hanning(length), np.fft.rfftfreq(4096, 1 / fs)

    def levels(y):
        y = np.pad(y, (0, length))
        p = np.array([np.abs(np.fft.rfft(y[i * hop: i * hop + length] * w, 4096)) ** 2 for i in range(n)])
        return np.stack([10 * np.log10(p[:, (f >= a) & (f < b)].sum(1) + 1e-12) for a, b in ((300, 1200), (1200, 2600), (2600, 5000))], 1)

    before = levels(x)
    use = ok[:, None] & (before > before[ok].max(0) - 35)
    d = levels(render(x, dict(pitch=-12), fs, exe)) - before
    return [dict(suite="recorded", group=group, file=Path(path).stem, sung_ms=10 * int(ok.sum()), holes_ms=10 * int((holes(d) & use).any(1).sum()))]


NOTE_VOICES = [(f, k, d, b, n) for f, n in ((120, 43), (120, 50), (180, 48), (260, 57), (260, 50), (380, 62))
               for k, d, b in (("vibrato", 60, 0.002), ("vibrato", 110, 0.004), ("scale", 0, 0.004))]


def note_voice(f0: float, kind: str, depth: float, breath: float, seed: int) -> np.ndarray:
    """Vibrato of 5.6 Hz, or a scale of six notes a second with 60 ms glides."""
    t = np.arange(int(2.4 * FS)) / FS
    if kind == "vibrato":
        track = f0 * 2 ** (depth / 1200 * np.sin(2 * np.pi * 5.6 * t + np.random.default_rng(seed).uniform(0, 6)))
    else:
        steps = np.array([0, 2, 4, 5, 7, 9, 11, 12, 11, 9, 7, 5, 4, 2, 0])
        k, u = np.minimum((t * 6).astype(int), len(steps) - 2), np.clip(((t * 6) % 1 - 0.64) / 0.36, 0, 1)
        track = f0 * 2 ** ((steps[k] + (steps[k + 1] - steps[k]) * u * u * (3 - 2 * u)) / 12)
    return sung(track, 1.0, np.tile(np.array(VOWELS["a"], float), (len(range(0, len(t) + STEP, STEP)), 1, 1)), breath, seed)


def harmonic_levels(y: np.ndarray, f0: float):
    """Levels (dB) of the harmonics per 20 ms, of the middle between them (mean power), and their frequencies."""
    n = 5 * int(FS / f0) + 1
    w, m, k = np.blackman(n), np.arange(n) - n // 2, np.arange(1, int(4500 / f0) + 1)
    on, off = (np.exp(-2j * np.pi * np.outer((k + s) * f0, m) / FS) * w for s in (0.0, 0.5))
    seg = [y[c - n // 2: c - n // 2 + n] for c in range(int(0.4 * FS), int(2.0 * FS), 960)]
    return (20 * np.log10(np.abs([on @ s for s in seg]) * 2 / w.sum() + 1e-9),
            10 * np.log10(np.mean([np.abs(off @ s) ** 2 for s in seg], 0) / np.sum(w ** 2) + 1e-14), k * f0)


def note_case(job) -> list[dict]:
    i, exe = job
    f0, kind, depth, breath, note = NOTE_VOICES[i]
    target = 440 * 2 ** ((note - 69) / 12)
    x = note_voice(f0, kind, depth, breath, i)
    g = 0.3 / np.abs(x).max()
    ideal = g * note_voice(target, "vibrato", 0, breath, i)
    h0, n0, f = harmonic_levels(ideal, target)
    shape = 20 * np.log10(np.abs(W.tract(f, VOWELS["a"])) + 1e-9)
    use, rows = shape > shape.max() - 50, []
    for name, y in [("ideal", ideal)] + [(e, render(g * x, dict(c, fixedNote=1, note=note), exe=exe)) for e, c in ENGINES.items() if e != "Formants move"]:
        read, clear = V.nccf_f0(y, FS, 480, fmin=40, fmax=1000)
        c = 1200 * np.log2(np.maximum(read[40:200], 1) / target)
        ok = (clear[40:200] > 0.8) & (np.abs(c) < 200)
        h, n, _ = harmonic_levels(y, target)
        e = h - shape
        e = e - e.mean(1, keepdims=True)
        rows.append(dict(suite="note", voice=f"{kind} {depth} at {f0} Hz", note=note, config=name, rms_cents=float(np.sqrt(np.mean(c[ok] ** 2))),
                         within10=float(np.mean((clear[40:200] > 0.8) & (np.abs(c) < 10))), levels=float(np.sqrt(np.mean(e[:, use] ** 2))),
                         noise=float(np.median((n - np.median(h, 0) - n0 + np.median(h0, 0))[use]))))
    return rows


def note_recorded_case(job) -> list[dict]:
    group, path, exe = job
    if group == "spoken":
        fs, x = wavfile.read(path)
        x = x.astype(np.float64) / 32768.0
    else:
        fs, x = V.load(path)
    x = x[: 6 * fs]
    hop = int(0.01 * fs)
    f0, clear = V.nccf_f0(x, fs, hop)
    ok = np.convolve((clear > 0.85) & V.energy_gate(x, fs, hop, len(clear)), np.ones(9), "same") >= 9
    if ok.sum() < 20:
        return []
    own, rows = 69 + 12 * np.log2(np.median(f0[ok]) / 440), []

    def add(config: str, y: np.ndarray, note: int | None):
        row = dict(suite="note_recorded", group=group, file=Path(path).stem, config=config, finite=bool(np.isfinite(y).all()),
                   bursts=V.clicks(y, x, fs), peak=float(np.abs(y).max() / np.abs(x).max()))
        if note is not None:
            read, sure = V.nccf_f0(y, fs, hop, fmin=50, fmax=1200)
            n = min(len(read), len(ok))
            use = ok[:n] & (sure[:n] > 0.8)
            c = np.abs(1200 * np.log2(np.maximum(read[:n], 1) / (440 * 2 ** ((note - 69) / 12))))[use]
            row.update(within25=float(np.mean(c < 25)) if use.any() else None, median_cents=float(np.median(c)) if use.any() else None)
        rows.append(row)

    for st in (-7, 0, 5):
        for e, c in ENGINES.items():
            if st == 0 or e in ("Balanced", "Low Latency"):
                note = int(round(own + st))
                add(f"{e}, {st:+d} st", render(x, dict(c, fixedNote=1, note=note), fs, exe), note)
    base = int(round(own))
    keys = ",".join(f"{0.3 + 0.5 * i:.2f}:{base + d}" for i, d in enumerate((0, 3, 7, 5, -2, 0, 12, 0, -5, 2)))
    add("MIDI keys, glide", render(x, dict(fixedNote=1, note=base, glide=1, glideTime=0.12), fs, exe, keys), None)
    add("no held note, -7 st", render(x, dict(pitch=-7), fs, exe), None)
    return rows


def report(rows: list[dict]) -> None:
    for st in (-12, -5):
        q = [r for r in rows if r["suite"] == "vowels" and r["shift"] == st]
        if q:
            print(f"vowels {st:+d} st: {sum(r['holes_ms'] for r in q)} ms of holes in {sum(r['holes_ms'] > 0 for r in q)} of {len(q)} voices | "
                  + ", ".join(f"{f} Hz {sum(r['holes_ms'] for r in q if r['f0'] == f)}" for f in sorted({r["f0"] for r in q})))
    for u in dict.fromkeys(r["under"] for r in rows if r["suite"] == "rumble"):
        q = [r for r in rows if r["suite"] == "rumble" and r["under"] == u]
        print(f"rumble, {u:16s}: high band lost {100 * np.mean([r['lost'] for r in q]):.0f} % of the time, {np.mean([r['level'] for r in q]):+.1f} dB")
    for g in dict.fromkeys(r["group"] for r in rows if r["suite"] == "recorded"):
        q = [r for r in rows if r["suite"] == "recorded" and r["group"] == g]
        print(f"recorded -12 st, {g}: {sum(r['holes_ms'] for r in q)} ms of holes in {sum(r['holes_ms'] > 0 for r in q)} of {len(q)} recordings, {sum(r['sung_ms'] for r in q) / 1000:.0f} s sung")
    for c in dict.fromkeys(r["config"] for r in rows if r["suite"] == "note"):
        q = [r for r in rows if r["suite"] == "note" and r["config"] == c]
        print(f"note, {c:12s}: {np.median([r['rms_cents'] for r in q]):5.2f} cents rms, {100 * np.mean([r['within10'] for r in q]):5.1f} % within 10 cents, "
              f"harmonic levels {np.median([r['levels'] for r in q]):.1f} dB, noise {np.median([r['noise'] for r in q]):+.1f} dB")
    for g, c in dict.fromkeys((r["group"], r["config"]) for r in rows if r["suite"] == "note_recorded"):
        q = [r for r in rows if r["suite"] == "note_recorded" and (r["group"], r["config"]) == (g, c)]
        near = [r["within25"] for r in q if r.get("within25") is not None]
        print(f"note, {g}, {c:22s}: " + (f"{100 * np.mean(near):.1f} % within 25 cents, " if near else "") + f"bursts {sum(r['bursts'] for r in q)}, "
              f"peak at most {max(r['peak'] for r in q):.2f} times the input's, all finite: {all(r['finite'] for r in q)}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--suite", nargs="*", default=["vowels", "rumble", "recorded", "note", "note_recorded"])
    ap.add_argument("--exe", help="another zpitch_render (an older version)")
    ap.add_argument("--vocalset")
    ap.add_argument("--ptdb")
    ap.add_argument("--workers", type=int, default=max(1, (os.cpu_count() or 2) - 2))
    ap.add_argument("--set", action="append", default=[], help="key=value for every render (voicePrint=1)")
    ap.add_argument("--out")
    a = ap.parse_args()
    if a.set:
        os.environ["ZP_EVAL_SET"] = json.dumps(dict(s.split("=", 1) for s in a.set))  # the workers read it when they start
    jobs = []
    if "vowels" in a.suite:
        jobs += [(vowels_case, (f, p, b, a.exe)) for f in (110, 160, 220, 300, 400, 520) for p in PAIRS for b in (0.002, 0.01)]
    if "rumble" in a.suite:
        jobs += [(rumble_case, (f, p, u, a.exe)) for f in (110, 160, 220) for p in (("a", "i"), ("o", "e")) for u in UNDER]
    if "recorded" in a.suite and a.vocalset:
        jobs += [(recorded_case, (g, p, a.exe)) for g, p in recorded_files(Path(a.vocalset))]
    if "note" in a.suite:
        jobs += [(note_case, (i, a.exe)) for i in range(len(NOTE_VOICES))]
    if "note_recorded" in a.suite:
        if a.vocalset:
            jobs += [(note_recorded_case, ("sung", i["path"], a.exe)) for i in V.find_files(Path(a.vocalset), False)[::5]]
        if a.ptdb:
            jobs += [(note_recorded_case, ("spoken", w, a.exe)) for w, _ in W.speech_files(Path(a.ptdb))[::8]]
    with ProcessPoolExecutor(a.workers) as ex:
        rows = sum((f.result() for f in [ex.submit(fn, job) for fn, job in jobs]), [])
    report(rows)
    if a.out:
        Path(a.out).write_text(json.dumps(dict(rows=rows)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
