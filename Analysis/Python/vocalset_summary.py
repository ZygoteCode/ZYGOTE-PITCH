"""Summaries of vocalset_eval.py results (tables by configuration and technique)."""
import json
import sys
from collections import defaultdict

import numpy as np

r = json.load(open(sys.argv[1]))
rows = r["rows"]


def agg(sel):
    def m(key, f=np.nanmedian):
        v = [x[key] for x in sel if x.get(key) is not None and x[key] == x[key]]
        return f(v) if v else float("nan")
    return dict(n=len(sel), rms=m("rms_cents"), gross=m("gross_rate", np.nanmean), ltas=m("ltas_distance_db"),
                clicks=m("clicks", np.nansum), lvl=m("level_change_db"), finite=all(x["finite"] for x in sel),
                ltas_np=m("ltas_distance_db_no_preservation"))


print("== by configuration and shift")
by = defaultdict(list)
for x in rows:
    by[(x["config"], x["shift"])].append(x)
for k in sorted(by):
    a = agg(by[k])
    print(f"{k[0]:32s} {k[1]:+3d}: n={a['n']:3d} rmsCt(med)={a['rms']:6.2f} gross={100*a['gross']:5.1f}% ltasDb(med)={a['ltas']:5.2f}"
          + (f" (noPres {a['ltas_np']:5.2f})" if a['ltas_np'] == a['ltas_np'] else "") + f" clicks={a['clicks']:4.0f} lvl={a['lvl']:+5.1f}dB finite={a['finite']}")
print("== by technique (Vocal / Balanced / Auto, +-5)")
bt = defaultdict(list)
for x in rows:
    if x["config"] == "Vocal / Balanced / Auto" and abs(x["shift"]) == 5:
        bt[x["technique"]].append(x)
for k in sorted(bt):
    a = agg(bt[k])
    print(f"{k:26s}: n={a['n']:3d} rmsCt={a['rms']:6.2f} gross={100*a['gross']:5.1f}% ltas={a['ltas']:5.2f} (noPres {a['ltas_np']:5.2f}) clicks={a['clicks']:4.0f} lvl={a['lvl']:+5.1f}")
print("== by technique and engine: gross % / clicks")
for tech in sorted({x["technique"] for x in rows}):
    parts = []
    for c in ["Reference: resampling", "Vocal / Balanced / Auto", "Transparent / High / PV", "Vocal / Balanced / PSOLA", "Creative / Balanced / Granular"]:
        sel = [x for x in rows if x["technique"] == tech and x["config"] == c and abs(x["shift"]) == 5]
        a = agg(sel)
        parts.append(f"{c.split('/')[-1].split(':')[0].strip()[:5]} {100*a['gross']:4.1f}%/{a['rms']:4.1f}ct/{a['clicks']:3.0f}c")
    print(f"{tech:26s} " + " | ".join(parts))
