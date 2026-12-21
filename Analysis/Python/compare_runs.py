"""Regression check: compares a new validation / VocalSet run with a baseline and lists every metric that got worse
beyond its measurement tolerance. Exit code 1 when anything regressed.

Usage (repository root):
    .venv/Scripts/python Analysis/Python/compare_runs.py [--baseline Analysis/Reports/baseline_v0.4.0]
                                                         [--new Analysis/Reports/generated] [--allow-latency]

Tolerances are the noise of each measurement (deterministic renders repeat exactly; the VocalSet medians move a
little when files change engine decisions), so a flagged item is a real change to look at, not noise.
"""
from __future__ import annotations

import argparse
import json
import math
import re
import sys
from collections import defaultdict
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]


def nan(v):
    return v is None or (isinstance(v, float) and math.isnan(v))


def compare_validation(old: dict, new: dict, allow_latency: bool, out: list, better: list):
    # Pitch matrix, per configuration.
    for cfg, o in old["pitch"].items():
        n = new["pitch"].get(cfg)
        if n is None:
            out.append(f"pitch [{cfg}]: missing in the new run")
            continue
        checks = [("max_abs_cents", 0.5, +1), ("mean_abs_cents", 0.05, +1), ("within_1_cent", 0, -1),
                  ("within_5_cents", 0, -1), ("not_periodic", 0, +1)]
        for key, tol, sign in checks:
            a, b = o.get(key, 0), n.get(key, 0)
            if nan(a) or nan(b):
                continue
            d = (b - a) * sign
            if d > tol:
                out.append(f"pitch [{cfg}] {key}: {a:.3f} -> {b:.3f}")
            elif d < -tol:
                better.append(f"pitch [{cfg}] {key}: {a:.3f} -> {b:.3f}")
    # Formant preservation rows.
    orows = {(x["f0"], x["shift"]): x for x in old["formants"]["rows"]}
    for x in new["formants"]["rows"]:
        o = orows.get((x["f0"], x["shift"]))
        if o is None:
            continue
        if x["preserved_db"] > o["preserved_db"] + 0.3:
            out.append(f"formants f0 {x['f0']:g} {x['shift']:+d} st: {o['preserved_db']:.2f} -> {x['preserved_db']:.2f} dB")
        elif x["preserved_db"] < o["preserved_db"] - 0.3:
            better.append(f"formants f0 {x['f0']:g} {x['shift']:+d} st: {o['preserved_db']:.2f} -> {x['preserved_db']:.2f} dB")
    # Integrity.
    gi, ni = old["integrity"], new["integrity"]
    for key in ("null_max_abs_error", "impulse_peak_offset_samples"):
        if abs(ni.get(key, 0)) > abs(gi.get(key, 0)) + 1e-9:
            out.append(f"integrity {key}: {gi.get(key)} -> {ni.get(key)}")
    for key, v in ni.items():
        if key.startswith("block_invariance") and v > 1e-9:
            out.append(f"integrity {key}: {v}")
    for k, v in ni["latency_samples_48k"].items():
        ov = gi["latency_samples_48k"].get(k)
        if ov is not None and v != ov:
            (better if v < ov else (better if allow_latency else out)).append(f"latency {k}: {ov} -> {v} samples")
    # CPU (fastest of three runs; 20 % tolerance for machine noise).
    def perf_table(text):
        t = {}
        for line in text.splitlines():
            m = re.match(r"^(\d+)\s+(.+?)\s{2,}(.+?)\s{2,}([\d.]+) ms\s+([\d.]+)", line)
            if m:
                t[(m.group(1), m.group(2).strip(), m.group(3).strip())] = float(m.group(5))
        return t
    if "perf" in old and "perf" in new:
        po, pn = perf_table(old["perf"]), perf_table(new["perf"])
        for k, v in pn.items():
            if k in po and v > po[k] * 1.2 + 0.002:
                out.append(f"cpu {k}: {po[k]:.4f} -> {v:.4f} (x RT)")


def vs_aggregate(rows):
    agg = defaultdict(list)
    for x in rows:
        agg[(x["config"], x["shift"])].append(x)
        agg[(x["config"], x["shift"], x["technique"])].append(x)
    res = {}
    for k, sel in agg.items():
        def med(key):
            v = [x[key] for x in sel if not nan(x.get(key))]
            return float(np.median(v)) if v else float("nan")
        def mean(key):
            v = [x[key] for x in sel if not nan(x.get(key))]
            return float(np.mean(v)) if v else float("nan")
        def pooled(key, weight):
            # Frame-weighted rate over the group: a file with 2 valid frames must not weigh as much as one
            # with 600 (lip trills and fry often have only a handful of frames voiced in both signals).
            v = [(x[key], x[weight]) for x in sel if not nan(x.get(key)) and x.get(weight, 0) > 0]
            w = sum(n for _, n in v)
            return float(sum(r * n for r, n in v) / w) if w > 0 else float("nan")
        res[k] = dict(n=len(sel), gross=100 * pooled("gross_rate", "frames"), rms=med("rms_cents"), ltas=med("ltas_distance_db"),
                      clicks=sum(x["clicks"] for x in sel), level=med("level_change_db"),
                      untransposed=(100 * (pooled("untransposed_rate", "untransposed_frames")
                                           if all("untransposed_frames" in x for x in sel) else mean("untransposed_rate"))
                                    if any("untransposed_rate" in x for x in sel) else float("nan")),
                      finite=all(x["finite"] for x in sel))
    return res


def compare_vocalset(old: dict, new: dict, out: list, better: list):
    a, b = vs_aggregate(old["rows"]), vs_aggregate(new["rows"])
    for k, o in a.items():
        n = b.get(k)
        if n is None:
            continue
        name = " / ".join(str(p) for p in k)
        per_technique = len(k) == 3
        # Per-technique groups have 20 files: allow a little more movement there.
        tol = dict(gross=0.3 if not per_technique else 1.0, rms=0.3 if not per_technique else 0.8,
                   ltas=0.3 if not per_technique else 0.8, clicks=3 if not per_technique else 3)
        for key in ("gross", "rms", "ltas", "clicks"):
            if nan(o[key]) or nan(n[key]):
                continue
            d = n[key] - o[key]
            if d > tol[key]:
                out.append(f"vocalset {name} {key}: {o[key]:.2f} -> {n[key]:.2f}")
            elif d < -tol[key]:
                better.append(f"vocalset {name} {key}: {o[key]:.2f} -> {n[key]:.2f}")
        if o["finite"] and not n["finite"]:
            out.append(f"vocalset {name}: non-finite output")
        if not per_technique and not nan(o["level"]) and not nan(n["level"]) and abs(n["level"] - o["level"]) > 0.5:
            # With the envelope preserved the ideal level change is not 0 dB at large shifts: the partials
            # sample the envelope at a different density (synthetic vowel, f0 110-220 Hz: -12 st +2.4 to
            # +3.6 dB, +12 st -3.6 to -7.0 dB). There a move towards the expected sign is not a regression.
            shift = k[1]
            preserved = "Granular" not in k[0] and "Reference" not in k[0]
            if preserved and abs(shift) >= 7:
                expected = -1.0 if shift > 0 else 1.0
                worse = (n["level"] - o["level"]) * expected < 0.0 or abs(n["level"]) > 4.5
            else:
                worse = abs(n["level"]) > abs(o["level"])
            (out if worse else better).append(f"vocalset {name} level: {o['level']:+.2f} -> {n['level']:+.2f} dB")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--baseline", default=str(ROOT / "Analysis" / "Reports" / "baseline_v0.4.0"))
    ap.add_argument("--new", default=str(ROOT / "Analysis" / "Reports" / "generated"))
    ap.add_argument("--allow-latency", action="store_true")
    args = ap.parse_args()
    out, better = [], []
    bdir, ndir = Path(args.baseline), Path(args.new)
    if (bdir / "validation.json").exists() and (ndir / "validation.json").exists():
        compare_validation(json.loads((bdir / "validation.json").read_text()),
                           json.loads((ndir / "validation.json").read_text()), args.allow_latency, out, better)
    if (bdir / "vocalset.json").exists() and (ndir / "vocalset.json").exists():
        compare_vocalset(json.loads((bdir / "vocalset.json").read_text()),
                         json.loads((ndir / "vocalset.json").read_text()), out, better)
    print(f"== improved ({len(better)})")
    for line in better:
        print("  +", line)
    print(f"== regressed ({len(out)})")
    for line in out:
        print("  -", line)
    return 1 if out else 0


if __name__ == "__main__":
    sys.exit(main())
