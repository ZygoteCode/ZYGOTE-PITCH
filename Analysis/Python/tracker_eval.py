"""Pitch tracker against reference pitch tracks: PTDB-TUG (Pirker et al., Interspeech 2011; ODbL 1.0), read speech of
20 speakers with f0 from a laryngograph. The dataset is NOT part of this repository; files are only read.

Metrics (frames of 10 ms, estimates taken at the nearest frame centre):
  octave   share of frames voiced in both whose error exceeds 600 cents (octave and larger jumps), %
  gross20  share of frames voiced in both with an error above 20 % (the usual gross pitch error), %
  fine     share of the others within 50 cents, %;  cents  their median absolute error
  recall   share of the reference's voiced frames called voiced, %
  alarms   share of the reference's unvoiced frames called voiced, %
  ece      expected calibration error of P(voiced), ten bins
"core" counts only frames whose reference is voiced for 20 ms on both sides (the reference is least certain at the
borders of a voiced stretch). Speakers F01-F05 and M01-M05 are for development, F06-F10 and M06-M10 are held out:
their numbers are looked at only to judge a finished tracker.

Tolerances for a comparison were fixed before the 0.3.0 tracker work: octave +0.05 points, recall -0.3, alarms +0.5.

Usage (repository root, after building):
    .venv/Scripts/python Analysis/Python/tracker_eval.py --ptdb "<...>/PTDB-TUG/extracted/SPEECH DATA" --out new.json
    .venv/Scripts/python Analysis/Python/tracker_eval.py --compare old.json new.json
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
BENCH = ROOT / "build" / "release" / "Tools" / "zpitch_trackbench.exe"
# Reference frame i against estimates labelled i 10 ms + 28 ms: the smallest median error (8.0 cents), found by
# --align. The label is the middle of the tracker's buffer; its comparison window lies some milliseconds before it.
OFFSET = 0.028
DEVELOPMENT = {f"{s}{i:02d}" for s in "FM" for i in range(1, 6)}
TOLERANCE = {"octave": 0.05, "recall": -0.3, "alarms": 0.5}


def list_files(root: Path) -> list[Path]:
    wavs = sorted(root.glob("*/MIC/*/*.wav"))
    return [w for w in wavs if reference_path(w).exists()]


def reference_path(wav: Path) -> Path:
    return wav.parents[2] / "REF" / wav.parent.name / ("ref_" + wav.stem[4:] + ".f0")


def read_estimates(path: Path) -> list[np.ndarray]:
    raw = np.fromfile(path, dtype=np.uint8)
    out, p = [], 0
    while p < len(raw):
        n = int(raw[p: p + 4].view(np.int32)[0])
        p += 8
        if n < 0:
            out.append(np.zeros((0, 7), np.float32))
            continue
        out.append(raw[p: p + 28 * n].view(np.float32).reshape(-1, 7))
        p += 28 * n
    return out


def collect(wavs: list[Path], estimates: list[np.ndarray], offset: float = OFFSET) -> dict:
    """One row per reference frame: speaker index, reference f0, estimate, candidate, confidence, P(voiced),
    aperiodicity, level, core flag, file, time."""
    parts, speakers = [], sorted({w.parent.name for w in wavs})
    for i, (w, e) in enumerate(zip(wavs, estimates)):
        if not len(e):
            continue
        ref = np.loadtxt(reference_path(w), usecols=(0,), ndmin=1)
        t = np.arange(len(ref)) * 0.01 + offset
        hop = e[1, 0] - e[0, 0]
        j = np.round((t - e[0, 0]) / hop).astype(int)
        ok = (j >= 0) & (j < len(e))
        v = ref > 0
        core = v.copy()
        for k in (1, 2):
            core[k:] &= v[:-k]
            core[:-k] &= v[k:]
        r = np.column_stack([np.full(len(ref), speakers.index(w.parent.name)), ref, np.zeros((len(ref), 6)), core, np.full(len(ref), i), t]).astype(np.float32)
        r[ok, 2:8] = e[j[ok], 1:7]
        parts.append(r[ok])
    return dict(speakers=speakers, rows=np.concatenate(parts))


def metrics(r: np.ndarray, core: bool = False) -> dict:
    ref, est, p = r[:, 1], r[:, 2], r[:, 5]
    v = r[:, 8] > 0 if core else ref > 0
    both = v & (est > 0)
    c = 1200.0 * np.log2(est[both] / ref[both])
    a = np.abs(c)
    small = a <= 1200.0 * np.log2(1.2)
    bins = np.clip((p * 10).astype(int), 0, 9)
    ece = sum(abs(p[bins == b].mean() - (ref[bins == b] > 0).mean()) * (bins == b).mean() for b in range(10) if (bins == b).any())
    return dict(frames=int(v.sum()), octave=100 * float((a > 600).mean()), up=100 * float((c > 600).mean()), down=100 * float((c < -600).mean()),
                gross20=100 * float((~small).mean()), fine=100 * float((a[small] <= 50).mean()), cents=float(np.median(a[small])),
                recall=100 * float((est[v] > 0).mean()), alarms=100 * float((est[ref <= 0] > 0).mean()), ece=float(ece))


def groups(d: dict) -> dict:
    s = np.array(d["speakers"])[d["rows"][:, 0].astype(int)]
    dev = np.isin(s, list(DEVELOPMENT))
    female = np.char.startswith(s, "F")
    return {"development": dev, "development, women": dev & female, "development, men": dev & ~female,
            "held out": ~dev, "held out, women": ~dev & female, "held out, men": ~dev & ~female}


def show(res: dict, names=None) -> None:
    for g, m in res.items():
        if names is None or g in names:
            print(f"{g:26s} " + "  ".join(f"{k} {m[k]:.3f}" if k in ("octave", "up", "down", "ece") else f"{k} {m[k]:.2f}" for k in m if k != "frames"))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--ptdb")
    ap.add_argument("--exe", default=str(BENCH))
    ap.add_argument("--estimates", help="use this output of zpitch_trackbench instead of running it")
    ap.add_argument("--classic", action="store_true")
    ap.add_argument("--align", action="store_true", help="search the time offset of the reference")
    ap.add_argument("--held-out", action="store_true", help="also show the held-out speakers")
    ap.add_argument("--out")
    ap.add_argument("--compare", nargs=2)
    a = ap.parse_args()
    if a.compare:
        o, n = (json.loads(Path(p).read_text())["groups"] for p in a.compare)
        worse = 0
        for g in n:
            for k, tol in TOLERANCE.items():
                d = n[g][k] - o[g][k]
                bad = d < tol if tol < 0 else d > tol
                worse += bad
                print(f"{g:26s} {k:7s} {o[g][k]:7.3f} -> {n[g][k]:7.3f}  {'REGRESSED' if bad else ''}")
        return 1 if worse else 0
    wavs = list_files(Path(a.ptdb))
    t0 = time.time()
    with tempfile.TemporaryDirectory() as d:
        out = Path(a.estimates) if a.estimates else Path(d) / "est.bin"
        if not a.estimates:
            (Path(d) / "list.txt").write_text("\n".join(map(str, wavs)))
            subprocess.run([a.exe, str(Path(d) / "list.txt"), str(out)] + (["--classic"] if a.classic else []), check=True, capture_output=True)
        est = read_estimates(out)
    if a.align:
        few = list(range(0, len(wavs), 40))
        for off in np.arange(-0.02, 0.0501, 0.002):
            m = metrics(collect([wavs[i] for i in few], [est[i] for i in few], off)["rows"], True)
            print(f"offset {1000 * off:+5.0f} ms: median {m['cents']:.2f} cents, within 50 cents {m['fine']:.2f} %, gross {m['gross20']:.2f} %")
        return 0
    d = collect(wavs, est)
    res = {}
    for g, mask in groups(d).items():
        res[g] = metrics(d["rows"][mask])
        res[g + ", core"] = metrics(d["rows"][mask], True)
    show(res, None if a.held_out else [g for g in res if g.startswith("dev")])
    print(f"{len(wavs)} files, {time.time() - t0:.0f} s")
    if a.out:
        Path(a.out).write_text(json.dumps(dict(files=len(wavs), groups=res), indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
