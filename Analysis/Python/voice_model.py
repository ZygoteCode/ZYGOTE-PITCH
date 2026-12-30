"""The voice model behind VOICE PRINT (docs/MATHEMATICS.md 4.9): what lies between the harmonics of a voice.

A transposed voice needs its envelope at frequencies where the sung note has no harmonic. The model is a mixture of factor
analysers of the envelope on a mel grid, learned from harmonics alone (every other frequency of a frame is missing data) with
closed-form EM steps: no gradient descent, a few minutes of one processor.

    y_h = gain + mu_k (h f0) + L_k (h f0) z + e,   z ~ N (0, I),  e ~ N (0, psi_k (h f0)),  k one of 25 shapes

A print moves the means mu_k to one singer, in closed form, from ten seconds of sung vowels. Data: VocalSet (CC BY 4.0; not
included), read through the engine itself by zpitch_harmonics. Four singers take no part in the model: they are the exam.

    .venv/Scripts/python Analysis/Python/voice_model.py read  --vocalset "<path>/VocalSet/FULL" --work <folder>
    .venv/Scripts/python Analysis/Python/voice_model.py fit   --work <folder>      # writes Source/DSP/Voice/VoiceModelData.inc
    .venv/Scripts/python Analysis/Python/voice_model.py exam  --work <folder> --out Analysis/Reports/generated/voice_model.json

The exam makes high voices whose truth is known: of a low note every D-th harmonic is kept, the ones half-way between are the
truth. Room and breath move single harmonics by 5 dB from frame to frame, so the error is averaged per recording and frequency
first ("systematic") and the scatter's share is taken away.
"""
from __future__ import annotations

import os

for _v in ("OPENBLAS_NUM_THREADS", "OMP_NUM_THREADS", "MKL_NUM_THREADS"):
    os.environ.setdefault(_v, "3")

import argparse
import copy
import json
import re
import subprocess
import time
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
TOOL = ROOT / "build" / "release" / "Tools" / "zpitch_harmonics.exe"
DATA = ROOT / "Source" / "DSP" / "Voice" / "VoiceModelData.inc"
EXAM = ("female3", "female8", "male4", "male9")
CLASSES, FACTORS, NODES = 25, 6, 96
LOW_HZ, HIGH_HZ = 80.0, 9000.0
LEVELS = 96                     # columns of levels written by zpitch_harmonics
GAIN_PRECISION = 1.0e-4         # the gain of a frame is unknown: 100 dB
BELOW, TOP_HZ = 60.0, 8500.0    # harmonics this far below the strongest one are not looked at
COMMON, OWN = (6.0, 4.0), (5.0, 3.0)  # print: spread (dB) and reach (nodes) of what all shapes share, and of each one
FRAMES_PER_FACT = 2.0           # neighbouring frames (40 ms) of a held vowel say the same thing: they count for less
ROUNDS = 6
RESIDUAL = 0.7                  # half-way between two harmonics, the share of their own deviation from the model that stays
TECHNIQUES = {"straight", "vibrato", "vibrado", "slow_forte", "slow_piano", "fast_forte", "fast_piano", "belt", "breathy", "forte", "messa", "pp"}


def mel(f):
    return 2595.0 * np.log10(1.0 + np.asarray(f) / 700.0)


GRID = np.linspace(mel(LOW_HZ), mel(HIGH_HZ), NODES)
HZ = 700.0 * (10.0 ** (GRID / 2595.0) - 1.0)


def node_of(f):
    return (mel(f) - GRID[0]) / (GRID[1] - GRID[0])


def curve(y: np.ndarray, u) -> np.ndarray:
    """The engine's cubic through harmonics 1 .. H (rows of y), at the fractional harmonics u >= 1."""
    out = []
    last = y.shape[1]
    g = lambda k: y[:, min(max(k, 1), last) - 1]  # noqa: E731
    for v in np.atleast_1d(u):
        i = min(int(v), last - 1)
        x, d = v - i, g(i + 1) - g(i)
        a = 0.5 * (g(i + 1) - g(i - 1)) if i > 1 else d
        b = 0.5 * (g(i + 2) - g(i)) if i + 2 <= last else d
        out.append(g(i) + x * (a + x * (3 * d - 2 * a - b + x * (a + b - 2 * d))))
    return np.stack(out, 1)


# ---------------------------------------------------------------------------------------------------------------
# Data
def recordings(root: Path) -> list[dict]:
    rows = []
    for s in sorted(p for p in root.iterdir() if p.is_dir()):
        for cat in ("scales", "arpeggios", "long_tones", "excerpts"):
            for tech in sorted(p for p in (s / cat).iterdir() if p.is_dir()) if (s / cat).is_dir() else []:
                if tech.name not in TECHNIQUES:
                    continue
                for f in sorted(tech.glob("*.wav")):
                    m = re.search(r"_([aeiou])(\(\d+\))?$", f.stem)
                    if not f.name.startswith("._") and (m or cat == "excerpts"):
                        rows.append(dict(path=str(f), singer=s.name, cat=cat, tech=tech.name, vowel=m.group(1) if m and cat != "excerpts" else ""))
    return rows


def load(work: Path):
    """(recordings, frames x (time, f0, slope, count, levels), index of the recording per frame)"""
    meta = json.loads((work / "voices.json").read_text())
    raw = np.fromfile(work / "voices.bin", dtype=np.float32)
    ints, at, rows, which = raw.view(np.int32), 0, [], []
    for i in range(len(meta)):
        n = int(ints[at])
        at += 1
        if n > 0:
            rows.append(raw[at: at + n * (4 + LEVELS)].reshape(n, 4 + LEVELS))
            which.append(np.full(n, i))
            at += n * (4 + LEVELS)
    return meta, np.concatenate(rows), np.concatenate(which)


def dense(x: np.ndarray):
    """Weights and levels per node of the grid (nearest node; the nodes are finer than the harmonics of any voice)."""
    n = np.arange(1, LEVELS + 1)
    f, y = x[:, 1:2] * n, x[:, 4:]
    ok = (n <= x[:, 3:4]) & (f > LOW_HZ) & (f < TOP_HZ) & (y > y.max(1, keepdims=True) - BELOW)
    g = np.clip(np.round(node_of(np.maximum(f, LOW_HZ))).astype(int), 0, NODES - 1)
    t = np.repeat(np.arange(len(x)), LEVELS).reshape(len(x), LEVELS)
    w, v = np.zeros((len(x), NODES)), np.zeros((len(x), NODES))
    np.add.at(w, (t[ok], g[ok]), 1.0)
    np.add.at(v, (t[ok], g[ok]), y[ok].astype(np.float64))
    return w, np.where(w > 0, v / np.maximum(w, 1), 0.0)


def smooth_prior(spread: float, reach: float) -> np.ndarray:
    d = np.arange(NODES)[:, None] - np.arange(NODES)
    return spread ** 2 * np.exp(-0.5 * (d / reach) ** 2)


# ---------------------------------------------------------------------------------------------------------------
class Model:
    def __init__(self):
        self.mu = np.zeros((CLASSES, NODES))
        self.load_ = np.zeros((CLASSES, NODES, FACTORS))
        self.psi = np.full((CLASSES, NODES), 30.0)
        self.pi = np.full(CLASSES, 1.0 / CLASSES)

    def start(self, w, y, label, rng):
        g = (w * y).sum(1) / w.sum(1)
        self.base = (w * (y - g[:, None])).sum(0) / np.maximum(w.sum(0), 1)
        for k in range(CLASSES):
            u = label == k
            r = (w[u] * (y[u] - g[u, None] - self.base)).sum(0) / (w[u].sum(0) + 5.0)
            self.mu[k] = self.base + np.convolve(np.pad(r, 2, "edge"), np.ones(5) / 5, "valid")
        for j in range(FACTORS):
            c = np.cos(np.pi * (j + 1) * (np.arange(NODES) + 0.5) / NODES)
            self.load_[:, :, j] = 3.0 * c / (1 + 0.3 * j) * (1 + 0.1 * rng.normal(size=(CLASSES, 1)))

    def expect(self, w, y, k, log=True):
        """log likelihood, posterior mean and covariance of (gain, z) under shape k."""
        a = np.concatenate([np.ones((NODES, 1)), self.load_[k]], 1)
        q, ip = FACTORS + 1, 1.0 / self.psi[k]
        m = (w @ (a[:, :, None] * a[:, None, :] * ip[:, None, None]).reshape(NODES, -1)).reshape(-1, q, q)
        m[:, np.arange(q), np.arange(q)] += np.r_[GAIN_PRECISION, np.ones(FACTORS)]
        d = w * (y - self.mu[k])
        b = d @ (a * ip[:, None])
        v = np.linalg.inv(m)
        z = np.einsum("tij,tj->ti", v, b)
        ll = -0.5 * ((d * (y - self.mu[k])) @ ip - (b * z).sum(1) + np.linalg.slogdet(m)[1] + w @ np.log(self.psi[k])) if log else None
        return ll, z, v

    def shares(self, w, y):
        l = np.stack([self.expect(w, y, k)[0] for k in range(CLASSES)], 1) + np.log(self.pi)
        top = l.max(1, keepdims=True)
        p = np.exp(l - top)
        s = p.sum(1, keepdims=True)
        return p / s, float((top + np.log(s)).mean())

    def step(self, w, y) -> float:
        """One EM step. Where a shape was never heard it falls back on the common curve, without factors."""
        g, ll = self.shares(w, y)
        p_mu = np.linalg.inv(smooth_prior(8.0, 5.0) + 0.05 * np.eye(NODES))
        p_l = np.linalg.inv(smooth_prior(4.0, 6.0) + 0.05 * np.eye(NODES))
        for k in range(CLASSES):
            use = g[:, k] > 1e-3
            if use.sum() < 50:
                continue
            wk, yk = w[use], y[use]
            _, z, v = self.expect(wk, yk, k, log=False)
            e = np.concatenate([np.ones((len(z), 1)), z], 1)          # 1, gain, z
            s = e[:, :, None] * e[:, None, :]
            s[:, 1:, 1:] += v
            gw = g[use, k: k + 1] * wk
            n2 = FACTORS + 2
            ss = (gw.T @ s.reshape(len(z), -1)).reshape(NODES, n2, n2)
            r = (gw * yk).T @ e
            keep = [0] + list(range(2, n2))
            a, ip = len(keep), 1.0 / self.psi[k]
            bb = ss[:, keep][:, :, keep] * ip[:, None, None]
            rr = (r[:, keep] - ss[:, keep, 1]) * ip[:, None]
            rr[:, 0] += p_mu @ self.base
            q = np.zeros((NODES * a, NODES * a))
            for n in range(NODES):
                q[n * a: n * a + a, n * a: n * a + a] = bb[n]
            for i in range(a):
                q[i::a, i::a] += p_mu if i == 0 else p_l
            th = np.linalg.solve(q, rr.reshape(-1)).reshape(NODES, a)
            self.mu[k], self.load_[k] = th[:, 0], th[:, 1:]
            full = np.concatenate([th[:, :1], np.ones((NODES, 1)), th[:, 1:]], 1)
            res = (gw * yk * yk).sum(0) - 2 * (full * r).sum(1) + np.einsum("gi,gij,gj->g", full, ss, full)
            psi = (res + 20 * 15.0) / (gw.sum(0) + 20)
            self.psi[k] = np.maximum(np.convolve(np.pad(psi, 1, "edge"), (0.25, 0.5, 0.25), "valid"), 1.0)
        self.pi = (g.sum(0) + 1) / (len(g) + CLASSES)
        return ll

    def shape(self, w, y) -> np.ndarray:
        """Expected curve on the grid, up to the gain of the frame."""
        l, c = [], []
        for k in range(CLASSES):
            ll, z, _ = self.expect(w, y, k)
            l.append(ll + np.log(self.pi[k]))
            c.append(self.mu[k] + z[:, :1] + z[:, 1:] @ self.load_[k].T)
        l = np.stack(l, 1)
        p = np.exp(l - l.max(1, keepdims=True))
        return np.einsum("tk,ktg->tg", p / p.sum(1, keepdims=True), np.stack(c))

    def printed(self, w, y) -> "Model":
        """The same model moved to one singer: a shift all shapes share plus one of each, both smooth along frequency."""
        out = copy.deepcopy(self)
        kc, ko, eye = smooth_prior(*COMMON), smooth_prior(*OWN), np.eye(NODES)
        common, own = np.zeros(NODES), np.zeros((CLASSES, NODES))
        for _ in range(ROUNDS):
            g, _ = out.shares(w, y)
            n, r = np.zeros((CLASSES, NODES)), np.zeros((CLASSES, NODES))
            for k in range(CLASSES):
                _, z, _ = out.expect(w, y, k, log=False)
                a = g[:, k: k + 1] * w / out.psi[k] / FRAMES_PER_FACT
                n[k] = a.sum(0)
                r[k] = (a * (y - z[:, :1] - z[:, 1:] @ out.load_[k].T)).sum(0) - n[k] * self.mu[k]
            for _ in range(3):
                common = kc @ np.linalg.solve(eye + n.sum(0)[:, None] * kc, (r - n * own).sum(0))
                for k in range(CLASSES):
                    own[k] = ko @ np.linalg.solve(eye + n[k][:, None] * ko, r[k] - n[k] * common)
            out.mu = self.mu + common + own
        # Below the lowest note sung (2 % of the frames) nothing was heard: the shift stays there what it is at that note.
        lowest = int(np.argmax(np.cumsum((w > 0).sum(0)) >= 0.02 * len(w)))
        shift = out.mu - self.mu
        shift[:, :lowest] = shift[:, lowest: lowest + 1]
        out.mu = self.mu + shift
        return out

    # The tables of the plug-in: 16-bit integers, 0.01 dB, 0.002 dB and 0.001 ln.
    def export(self, path: Path) -> None:
        def block(name, v, scale):
            q = np.round(np.asarray(v) * scale).astype(int).reshape(-1)
            assert np.abs(q).max() < 32768, name
            lines = [",".join(str(i) for i in q[j: j + 24]) for j in range(0, len(q), 24)]
            return f"inline constexpr short {name}[] = {{\n" + ",\n".join(lines) + " };\n"

        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("// Made by Analysis/Python/voice_model.py from VocalSet (Wilkins, Seetharaman, Wahl, Pardo 2018, CC BY 4.0). Do not edit.\n"
                        + block("kMeanData", self.mu, 100) + block("kLoadingData", self.load_, 500) + block("kSpreadData", np.log(self.psi), 1000)
                        + block("kShareData", np.log(self.pi), 1000), newline="\n")

    @staticmethod
    def tables(path: Path = DATA) -> "Model":
        m, text = Model(), path.read_text()
        get = lambda name: np.array([int(v) for v in re.search(name + r"\[\] = \{(.*?)\}", text, re.S).group(1).replace("\n", "").split(",")])  # noqa: E731
        m.mu = get("kMeanData").reshape(CLASSES, NODES) / 100
        m.load_ = get("kLoadingData").reshape(CLASSES, NODES, FACTORS) / 500
        m.psi, m.pi = np.exp(get("kSpreadData").reshape(CLASSES, NODES) / 1000), np.exp(get("kShareData") / 1000)
        return m


# ---------------------------------------------------------------------------------------------------------------
# The exam
def at_hz(c: np.ndarray, f: np.ndarray) -> np.ndarray:
    p = np.clip(node_of(np.maximum(f, LOW_HZ)), 0, NODES - 1.001)
    i = p.astype(int)
    return np.take_along_axis(c, i, 1) * (1 - p + i) + np.take_along_axis(c, i + 1, 1) * (p - i)


def systematic(key: np.ndarray, v: np.ndarray) -> float:
    """RMS of the means per cell (recording and node) without the part that scatter leaves in them."""
    o = np.argsort(key, kind="stable")
    k, v = key[o], v[o]
    e = np.nonzero(np.r_[True, k[1:] != k[:-1]])[0]
    n = np.diff(np.r_[e, len(k)])
    s, s2, ok = np.add.reduceat(v, e), np.add.reduceat(v * v, e), n >= 10
    n, s, s2 = n[ok], s[ok], s2[ok]
    var = (s2 - s * s / n) / (n - 1)
    return float(np.sqrt(max(0.0, np.average((s / n) ** 2 - 4 * var / n, weights=n))))


def exam(x, which, meta, singers, models: dict, use, ranges, low=(75.0, 280.0), cap=900, seed=3) -> list[dict]:
    """models: name -> Model or {singer: Model}; use (recording) tells which recordings are read."""
    f0, who, fine = x[:, 1], np.array([m["singer"] for m in meta])[which], np.array([use(m) for m in meta])[which]
    rows = []
    for lo, hi in ranges:
        rng = np.random.default_rng(seed)
        err, fr, key, below = [], [], [], []
        got: dict = {k: [] for k in models}
        half: dict = {k: [] for k in models}
        for d in range(2, 8):
            for s in singers:
                q = np.nonzero((who == s) & fine & (f0 > low[0]) & (f0 < low[1]) & (x[:, 3] > 27) & (f0 * d >= lo) & (f0 * d < hi))[0]
                if len(q) < 30:
                    continue
                q = np.sort(rng.permutation(q)[:cap])
                y, count = x[q, 4:], int(8000 // (f0[q].max() * d))
                seen = y[:, d - 1: d * count: d].astype(np.float64)
                n = np.arange(d + 1, d * count)
                n = n[(n % d != 0) & (np.abs((n / d) % 1 - 0.5) <= (0.5 / d if d % 2 else 0.01))]
                truth, f = y[:, n - 1], n * f0[q][:, None]
                row = np.full((len(q), 4 + LEVELS), -200.0, np.float32)
                row[:, 1], row[:, 3], row[:, 4: 4 + count] = f0[q] * d, count, seen
                w, v = dense(row)
                now = curve(seen, n / d)
                ok = (truth > seen.max(1, keepdims=True) - 55) & (f > 250) & (f < 5000)
                err.append((truth - now)[ok])
                fr.append(f[ok])
                key.append((which[q][:, None] * 100 + np.round(node_of(f)).astype(int))[ok])
                if d % 2 == 0:
                    below.append(y[:, d // 2 - 1] - seen[:, 0])
                for name, m in models.items():
                    c = (m[s] if isinstance(m, dict) else m).shape(w, v)
                    h = at_hz(c, row[:, 1:2] * np.arange(1, count + 1))
                    got[name].append((at_hz(c, f) + RESIDUAL * curve(seen - h, n / d) - now)[ok])
                    if d % 2 == 0:
                        half[name].append((at_hz(c, 0.5 * row[:, 1:2]) - h[:, :1])[:, 0])
        if not err:
            continue
        err, fr, key = np.concatenate(err), np.concatenate(fr), np.concatenate(key)
        for name in ["today"] + list(models):
            e = err - (0 if name == "today" else np.concatenate(got[name]))
            row = dict(f0=[lo, hi], model=name, points=len(e), per_frame=float(np.sqrt(np.mean(e ** 2))))
            for band, (a, b) in dict(all=(250, 5000), below_1k=(250, 1000), from_1k_to_2k=(1000, 2000), above_2k=(2000, 5000)).items():
                i = (fr >= a) & (fr < b)
                row[band] = systematic(key[i], e[i])
            if below:
                t = np.concatenate(below)
                row["new_fundamental"] = float(np.sqrt(np.mean((t - (-6.02 if name == "today" else np.concatenate(half[name]))) ** 2)))
            rows.append(row)
    return rows


def print_frames(x, which, meta, singer, seconds=2.0):
    """Ten seconds of the singer: the first two of a fast scale on every vowel, the nearest thing VocalSet has to a slide."""
    out = []
    for i, m in enumerate(meta):
        if m["singer"] == singer and m["cat"] == "scales" and m["tech"] == "fast_forte":
            j = np.nonzero(which == i)[0]
            if len(j):
                t = x[j, 0] - x[j[0], 0]
                out.append(j[(t > 0.3) & (t < 0.3 + seconds)])
    return x[np.concatenate(out)]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", choices=("read", "fit", "exam"))
    ap.add_argument("--work", type=Path, required=True)
    ap.add_argument("--vocalset", type=Path)
    ap.add_argument("--threads", type=int, default=6)
    ap.add_argument("--steps", type=int, default=20)
    ap.add_argument("--out", type=Path)
    a = ap.parse_args()
    if a.what == "read":
        rows = recordings(a.vocalset)
        a.work.mkdir(parents=True, exist_ok=True)
        (a.work / "voices.json").write_text(json.dumps(rows))
        (a.work / "voices.txt").write_text("\n".join(r["path"] for r in rows))
        return subprocess.run([str(TOOL), str(a.work / "voices.txt"), str(a.work / "voices.bin"), "--every", "40", "--threads", str(a.threads)]).returncode
    meta, x, which = load(a.work)
    singer, song = np.array([m["singer"] for m in meta])[which], np.array([m["cat"] == "excerpts" for m in meta])[which]
    if a.what == "fit":
        rng, take, label = np.random.default_rng(1), [], []
        vowel = np.array(["aeiou".find(m["vowel"]) for m in meta])[which]
        for s in sorted(set(singer)):
            if s not in EXAM:
                for part in (~song, song):
                    q = rng.permutation(np.nonzero((singer == s) & part)[0])[:1200]
                    take.append(q)
                    label.append(np.where(vowel[q] >= 0, vowel[q], rng.integers(0, 5, len(q))))
        take, label = np.concatenate(take), np.concatenate(label)
        w, y = dense(x[take])
        lf = np.log2(x[take, 1])
        zone = np.digitize(lf, np.quantile(lf, np.linspace(0, 1, CLASSES // 5 + 1)[1:-1]))
        m, t = Model(), time.time()
        m.start(w, y, label * (CLASSES // 5) + zone, rng)
        for i in range(a.steps):
            ll = m.step(w, y)
            print(f"step {i + 1}: log likelihood per frame {ll:.3f} ({time.time() - t:.0f} s, {len(take)} frames)", flush=True)
        m.export(DATA)
        return 0
    m = Model.tables()
    prints = {s: m.printed(*dense(print_frames(x, which, meta, s))) for s in EXAM}
    isprint = lambda r: r["cat"] == "scales" and r["tech"] == "fast_forte"  # noqa: E731
    report = {}
    for part, use in (("songs", lambda r: r["cat"] == "excerpts"), ("vowels", lambda r: r["cat"] != "excerpts" and not isprint(r))):
        report[part] = exam(x, which, meta, EXAM, {"general voice": m, "voice print": prints}, use, ((200, 300), (300, 420), (420, 560)))
        print(f"{part}: systematic error half-way between the harmonics (dB): all, below 1 kHz, 1-2 kHz, 2-5 kHz | per frame | new fundamental an octave down")
        for r in report[part]:
            print(f"  f0 {r['f0'][0]}-{r['f0'][1]}  {r['model']:14s} {r['all']:5.2f} {r['below_1k']:5.2f} {r['from_1k_to_2k']:5.2f} {r['above_2k']:5.2f} | {r['per_frame']:5.2f} | {r.get('new_fundamental', float('nan')):5.1f}")
    if a.out:
        a.out.parent.mkdir(parents=True, exist_ok=True)
        a.out.write_text(json.dumps(dict(exam_singers=EXAM, print_seconds=10, rows=report), indent=1))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
