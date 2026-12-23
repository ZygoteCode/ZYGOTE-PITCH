"""Compares two evaluations recording by recording: the comparators judge medians, and a median hides one recording in which a
note is lost. Prints, for every measure, how many cases moved for the worse and for the better by more than a step that a
new realisation of the same output does not reach, and the largest ones for the worse. It judges nothing: each case has to be
looked at (docs/MEASUREMENT_PROTOCOL.md, 9).

    .venv/Scripts/python Analysis/Python/compare_each.py Analysis/Reports/baseline_v0.4.1 Analysis/Reports/generated
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path

RECORDINGS = (("wrong frames", 5.0), ("lost frames", 5.0), ("rms_cents", 1.5), ("ltas_distance_db", 1.0), ("clicks", 0.5), ("level_change_db", 0.5))
VOICES = (("env_dynamic", 0.7), ("env_static", 0.7), ("noise", 2.5), ("phase", 4.0), ("octave", 2.0))
SIGNED = {"noise", "level_change_db"}  # what counts is the distance from zero


def rows(folder: Path, name: str, key: tuple[str, ...]) -> dict:
    return {tuple(r[k] for k in key): r for r in json.loads((folder / name).read_text())["rows"]}


def value(r: dict, measure: str) -> float | None:
    if measure in ("wrong frames", "lost frames"):
        gross = r["gross_rate"] if r["gross_rate"] == r["gross_rate"] else 0.0
        return r["frames"] * gross if measure == "wrong frames" else -r["frames"] * (1.0 - gross)
    v = r.get(measure)
    if v is None or v != v:
        return None
    return abs(v) if measure in SIGNED else v


def compare(old: dict, new: dict, measures, show: int, groups=lambda k: "") -> None:
    for g in dict.fromkeys(groups(k) for k in old):
        for measure, step in measures:
            moved = []
            for k in old:
                if k in new and groups(k) == g:
                    a, b = value(old[k], measure), value(new[k], measure)
                    if a is not None and b is not None:
                        moved.append((b - a, k))
            if not moved:
                continue
            worse = sorted((m for m in moved if m[0] > step), key=lambda m: -m[0])
            print(f"{g + ' ' if g else ''}{measure}: of {len(moved)}, worse by more than {step:g}: {len(worse)}, better: {sum(m[0] < -step for m in moved)}")
            for d, k in worse[:show]:
                print(f"    {d:+7.1f}  " + " | ".join(f"{x:+d}" if isinstance(x, int) else str(x) for x in k))


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("old", type=Path)
    ap.add_argument("new", type=Path)
    ap.add_argument("--show", type=int, default=5)
    a = ap.parse_args()
    key = ("config", "shift", "file")
    compare(rows(a.old, "vocalset.json", key), rows(a.new, "vocalset.json", key), RECORDINGS, a.show)
    key = ("suite", "config", "shift", "material")
    compare(rows(a.old, "voice.json", key), rows(a.new, "voice.json", key), VOICES, a.show, lambda k: k[0])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
