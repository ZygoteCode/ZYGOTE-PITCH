"""Evaluation of phase-gradient heap integration (PGHI) against the plugin's phase vocoder.

Question (ROADMAP, release 0.2.0): does a PGHI-type phase vocoder reduce "phasiness" on large
transpositions? Phasiness is the loss of the phase relations between partials (vertical coherence):
the waveform within a period changes shape and transients smear, which sounds distant and
reverberant.

Methods compared, all transposing without formant preservation (pure transposition):
  plugin PV     the plugin's phase vocoder (peak regions, Laroche-Dolson identity phase locking,
                each peak's phase propagated in time on its own), rendered with zpitch_render;
  PGHI          time-scale modification by r with real-time phase-gradient heap integration
                (Prusa & Holighaus, "Phase vocoder done right", EUSIPCO 2017; RTPGHI: IEEE Signal
                Processing Letters 24(6), 2017), then resampling by 1/r. Phase derivatives from the
                log-magnitude with the Gaussian-window relations (Hann: gamma = 0.25645 L^2):
                  phi_w(m, n) = -gamma / (a M) * d/dn log s(m, n)          (frequency direction)
                  phi_t(m, n) =  a M / gamma * d/dm log s(m, n) + 2 pi a m / M (time direction)
                the time-direction derivative scaled by the synthesis hop; coefficients below
                tol * frame maximum get zero phase. Variant "PGHI-if": phi_t from the analysis
                phase (instantaneous frequency) instead of the magnitude.
  resampling    exact resampling by r (shape-invariant reference: duration changes).

Metrics:
  relative phase error   synthetic harmonic signals with known phase trajectory: per window of 3
                         periods, least-squares harmonic phases theta_k; delta_k = theta_k - k theta_1
                         is invariant to time shifts and describes the waveform shape. Error =
                         amplitude-weighted mean |princarg(delta_k(out) - delta_k(in))| (degrees),
                         harmonics 2..K below 4 kHz. 0 = shape preserved.
  crest factor change    peak / RMS per period, output against input (dB): smeared pulses lower it.
  pitch                  periodicity at the target (cents), to check the transposition itself.

Usage: python pghi_eval.py [--quick]
"""
from __future__ import annotations

import argparse
import heapq
import json
import math
import os
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from scipy.io import wavfile
from scipy.signal import resample_poly

ROOT = Path(__file__).resolve().parents[2]
RENDER = ROOT / "build" / "release" / "Tools" / ("zpitch_render.exe" if os.name == "nt" else "zpitch_render")
FS = 48000


# ---------------------------------------------------------------------------------------------
# Test signals with a known phase trajectory
def vowel_envelope(f):
    formants = [(730.0, 90.0), (1090.0, 110.0), (2440.0, 160.0), (3400.0, 250.0)]
    g = np.ones_like(f)
    for fc, bw in formants:
        w, w0, b = 2 * np.pi * f, 2 * np.pi * fc, 2 * np.pi * bw
        g *= (w0 * w0) / np.sqrt((w0 * w0 - w * w) ** 2 + (b * w) ** 2)
    return g * 2.0 / (1.0 + (f / 100.0) ** 2) * (f / 100.0)


def glottal_vowel(f0: float, seconds: float, vibrato_cents: float = 0.0, vibrato_hz: float = 5.5):
    """Source-filter vowel with a natural phase structure: band-limited pulses at the glottal
    instants, -12 dB/oct glottal slope (two real poles at 100 Hz), four all-pole formant resonators,
    +6 dB/oct lip radiation. Built in the frequency domain per harmonic (minimum-phase filter phases)
    so the fundamental phase Phi(t) is known; returns (signal, Phi, f0 trajectory)."""
    t = np.arange(int(seconds * FS)) / FS
    f0t = f0 * 2 ** (vibrato_cents / 1200.0 * np.sin(2 * np.pi * vibrato_hz * t))
    phi = 2 * np.pi * np.cumsum(f0t) / FS
    formants = [(730.0, 90.0), (1090.0, 110.0), (2440.0, 160.0), (3400.0, 250.0)]
    def H(f):
        s = 2j * np.pi * f
        h = (2 * np.pi * 100.0) ** 2 / (s + 2 * np.pi * 100.0) ** 2 * (s / (2 * np.pi * 100.0))
        for fc, bw in formants:
            w0, b = 2 * np.pi * fc, 2 * np.pi * bw
            h = h * (w0 * w0) / (s * s + b * s + w0 * w0)
        return h
    K = int(9000.0 / (f0 * 2 ** (abs(vibrato_cents) / 1200)))
    x = np.zeros_like(t)
    for k in range(1, K + 1):
        h = H(k * f0t)
        x += np.abs(h) * np.cos(k * phi + np.angle(h))
    return (0.4 * x / np.max(np.abs(x))), phi, f0t


# ---------------------------------------------------------------------------------------------
# PGHI time-scale modification
def stft(x, N, a):
    w = np.hanning(N + 1)[:N]
    frames = 1 + (len(x) - N) // a
    X = np.empty((N // 2 + 1, frames), dtype=complex)
    for n in range(frames):
        seg = x[n * a: n * a + N] * w
        X[:, n] = np.fft.rfft(np.roll(seg, -N // 2))  # zero-phase framing (phases refer to the frame centre)
    return X, w


def istft(Y, N, a_s, w, length):
    y = np.zeros(length + N)
    norm = np.zeros(length + N)
    for n in range(Y.shape[1]):
        frame = np.roll(np.fft.irfft(Y[:, n], N), N // 2) * w
        y[n * a_s: n * a_s + N] += frame
        norm[n * a_s: n * a_s + N] += w * w
    return y[:length] / np.maximum(norm[:length], 1e-9 + 0.1 * norm.max() * (norm[:length] < 1e-6))


def rtpghi_tsm(x, r, N=2048, a=256, tol=1e-5, tgrad_from_phase=False):
    a_s = int(round(r * a))
    X, w = stft(x, N, a)
    s = np.abs(X)
    M = N
    gamma = 0.25645 * N * N
    slog = np.log(s + 1e-12)
    bins, frames = s.shape
    m = np.arange(bins)
    # phase time-derivative per synthesis hop
    if tgrad_from_phase:
        ph = np.angle(X)
        dph = np.diff(ph, axis=1, prepend=ph[:, :1])
        inst = 2 * np.pi * m[:, None] / N + (np.angle(np.exp(1j * (dph - 2 * np.pi * m[:, None] * a / N)))) / a
        inst[:, 0] = 2 * np.pi * m / N
        tgrad = inst * a_s
    else:
        dm = np.zeros_like(slog)
        dm[1:-1] = 0.5 * (slog[2:] - slog[:-2])
        tgrad = (a_s * M / gamma) * dm + 2 * np.pi * a_s * m[:, None] / M
    # phase frequency-derivative (per bin), from the time derivative of the log magnitude (analysis hop)
    dn = np.zeros_like(slog)
    dn[:, 1:-1] = 0.5 * (slog[:, 2:] - slog[:, :-2])
    fgrad = -(gamma / (a * M)) * dn
    # With zero-phase framing the bin-frequency term of the frequency derivative is absent.
    phase = np.zeros_like(s)
    for n in range(frames):
        mx = s[:, n].max()
        done = s[:, n] < tol * mx
        phase[done, n] = 0.0
        heap = []
        if n > 0:
            for mm in range(bins):
                if s[mm, n - 1] >= tol * s[:, n - 1].max():
                    heapq.heappush(heap, (-s[mm, n - 1], mm, n - 1))
        while not done.all():
            if not heap:
                mm = int(np.argmax(np.where(done, -1, s[:, n])))
                phase[mm, n] = 0.0 if n == 0 else phase[mm, n - 1] + 0.5 * (tgrad[mm, n - 1] + tgrad[mm, n])
                done[mm] = True
                heapq.heappush(heap, (-s[mm, n], mm, n))
                continue
            _, mm, k = heapq.heappop(heap)
            if k == n - 1:
                if not done[mm]:
                    phase[mm, n] = phase[mm, n - 1] + 0.5 * (tgrad[mm, n - 1] + tgrad[mm, n])
                    done[mm] = True
                    heapq.heappush(heap, (-s[mm, n], mm, n))
            else:
                for nb in (mm - 1, mm + 1):
                    if 0 <= nb < bins and not done[nb]:
                        phase[nb, n] = phase[mm, n] + (1 if nb > mm else -1) * 0.5 * (fgrad[mm, n] + fgrad[nb, n])
                        done[nb] = True
                        heapq.heappush(heap, (-s[nb, n], nb, n))
    Y = s * np.exp(1j * phase)
    length = (frames - 1) * a_s + N
    return istft(Y, N, a_s, w, length), a_s / a


def pghi_shift(x, st, tgrad_from_phase=False, tol=1e-5, N=2048, a=256):
    r = 2 ** (st / 12.0)
    stretched, actual = rtpghi_tsm(x, r, N=N, a=a, tol=tol, tgrad_from_phase=tgrad_from_phase)
    a_s = int(round(r * a))
    y = resample_poly(stretched, a, a_s)
    return y, math.log2(actual) * 12.0  # actual transposition in semitones


def plugin_shift(x, st, quality="Balanced"):
    with tempfile.TemporaryDirectory() as d:
        src, dst = os.path.join(d, "in.wav"), os.path.join(d, "out.wav")
        wavfile.write(src, FS, x.astype(np.float32))
        cmd = [str(RENDER), "--in", src, "--out", dst, "--align", "--set", f"pitch={st}", "--set", "mode=Transparent",
               "--set", "algorithm=Phase Vocoder", "--set", "preserve=0", "--set", f"quality={quality}"]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(res.stderr)
        _, y = wavfile.read(dst)
        return y.astype(np.float64), float(st)


# ---------------------------------------------------------------------------------------------
# Metrics
def harmonic_phases(y, phi_out, f0_out, start, periods=3, kmax_hz=4000.0):
    """Least-squares harmonic amplitudes/phases on [start, start + periods T) with basis cos/sin(k Phi)."""
    T = int(FS / f0_out[start])
    seg = slice(start, start + periods * T)
    ph = phi_out[seg]
    K = max(2, int(kmax_hz / f0_out[start]))
    A = np.column_stack([f(k * ph) for k in range(1, K + 1) for f in (np.cos, np.sin)])
    c, *_ = np.linalg.lstsq(A, y[seg], rcond=None)
    amp = np.hypot(c[0::2], c[1::2])
    theta = np.arctan2(-c[1::2], c[0::2])
    return amp, theta


def relative_phase_error(y, x, phi_in, f0_in, r, t0, t1, step_s=0.02):
    """Output phase trajectory: Phi_out(t) = r Phi_in(t - delay); the delay is absorbed by delta_k."""
    errs, weights = [], []
    phi_out = r * phi_in
    f0_out = r * f0_in
    for s in np.arange(t0, t1, step_s):
        i = int(s * FS)
        if i + 3 * int(FS / f0_out[i]) >= min(len(y), len(x)):
            break
        ai, ti = harmonic_phases(x, phi_in, f0_in, i)
        ao, to = harmonic_phases(y, phi_out, f0_out, i)
        K = min(len(ai), len(ao))
        di = ti[:K] - np.arange(1, K + 1) * ti[0]
        do = to[:K] - np.arange(1, K + 1) * to[0]
        d = np.abs(np.angle(np.exp(1j * (do[1:] - di[1:]))))
        w = ao[1:K]
        errs.append(np.sum(w * d) / max(np.sum(w), 1e-12))
    return float(np.degrees(np.mean(errs))) if errs else float("nan")


def crest_db(y, f0, t0, t1):
    T = int(FS / f0)
    vals = []
    for i in range(int(t0 * FS), int(t1 * FS) - T, T):
        seg = y[i: i + T]
        rms = np.sqrt(np.mean(seg ** 2))
        if rms > 1e-6:
            vals.append(20 * np.log10(np.max(np.abs(seg)) / rms))
    return float(np.median(vals)) if vals else float("nan")


def band_crest_db(y, f0, t0, t1, lo=1500.0, hi=5000.0):
    """Median crest factor per period of the 1.5-5 kHz band: the pulse structure of unresolved
    harmonics, which phasiness smears."""
    from scipy.signal import butter, sosfiltfilt
    sos = butter(4, [lo, hi], btype="band", fs=FS, output="sos")
    return crest_db(sosfiltfilt(sos, y), f0, t0, t1)


def delta_series(y, phi_out, f0_out, t0, t1, step_s=0.02):
    out = []
    for s in np.arange(t0, t1, step_s):
        i = int(s * FS)
        if i + 3 * int(FS / f0_out[i]) >= len(y):
            break
        a, th = harmonic_phases(y, phi_out, f0_out, i)
        K = len(a)
        out.append((a, th - np.arange(1, K + 1) * th[0]))
    return out


def compare_deltas(ref, out):
    """Amplitude-weighted mean |delta_out - delta_ref| (degrees) and the temporal spread of the
    output's deltas around their circular mean (drift), harmonics 2..K."""
    n = min(len(ref), len(out))
    errs = []
    for i in range(n):
        (ar, dr), (ao, do) = ref[i], out[i]
        K = min(len(dr), len(do))
        d = np.abs(np.angle(np.exp(1j * (do[1:K] - dr[1:K]))))
        w = ao[1:K]
        errs.append(np.sum(w * d) / max(np.sum(w), 1e-12))
    K = min(len(d_[1]) for d_ in out[:n])
    D = np.array([o[1][1:K] for o in out[:n]])
    W = np.array([o[0][1:K] for o in out[:n]]).mean(axis=0)
    R = np.abs(np.mean(np.exp(1j * D), axis=0))      # 1 = constant relation, 0 = uniformly drifting
    spread = np.degrees(np.sqrt(-2 * np.log(np.maximum(R, 1e-9))))  # circular standard deviation
    return float(np.degrees(np.mean(errs))), float(np.sum(W * spread) / np.sum(W))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--quick", action="store_true")
    ap.add_argument("--out", default=str(ROOT / "Analysis" / "Reports" / "generated" / "pghi_eval.json"))
    args = ap.parse_args()
    cases = [(110.0, 0.0), (220.0, 0.0), (220.0, 50.0)] if not args.quick else [(220.0, 0.0)]
    shifts = [-12, -5, 5, 12] if not args.quick else [-12, 12]
    rows = []
    for f0, vib in cases:
        x, phi, f0t = glottal_vowel(f0, 2.5, vibrato_cents=vib)
        ref_in = delta_series(x, phi, f0t, 0.6, 2.0)
        for st in shifts:
            r = 2 ** (st / 12.0)
            methods = {
                "resampling": lambda: (resample_poly(x, 1000, int(round(1000 * r))), 12 * math.log2(int(round(1000 * r)) / 1000)),
                "plugin PV Balanced": lambda: plugin_shift(x, st, "Balanced"),
                "plugin PV High": lambda: plugin_shift(x, st, "High Quality"),
                "PGHI": lambda: pghi_shift(x, st),
                "PGHI-if": lambda: pghi_shift(x, st, tgrad_from_phase=True),
            }
            for name, fn in methods.items():
                y, actual = fn()
                ra = 2 ** (actual / 12.0)
                n = min(len(y), len(x))
                if name.startswith("PGHI"):
                    lag = int(np.argmax(np.correlate(y[: n // 2], x[: n // 4], mode="valid")))
                    y = y[lag:]
                # Reference for the waveform shape: the input's harmonic phase relations (what exact
                # resampling keeps, and what a phase vocoder keeps when it is consistent).
                if name == "resampling":
                    tt = np.arange(len(y)) / FS
                    phi_o = np.interp(tt * ra, np.arange(len(phi)) / FS, phi)
                    f0_o = np.interp(tt * ra, np.arange(len(f0t)) / FS, f0t) * ra
                    out_d = delta_series(y, phi_o, f0_o, 0.6 / ra, 2.0 / ra)
                else:
                    out_d = delta_series(y, ra * phi, ra * f0t, 0.6, 2.0)
                err, drift = compare_deltas(ref_in, out_d)
                xr = resample_poly(x, 1000, int(round(1000 * ra)))  # exact resampling: same shape
                crest_ref = band_crest_db(xr, f0 * ra, 0.6 / ra, 2.0 / ra)
                crest_out = band_crest_db(y, f0 * ra, 0.6, 2.0)
                rows.append(dict(f0=f0, vibrato_cents=vib, shift=st, method=name, relative_phase_error_deg=err,
                                 relative_phase_drift_deg=drift, band_crest_vs_resampled_db=crest_out - crest_ref))
                print(f"f0 {f0:5.0f} vib {vib:3.0f} st {st:+3d} {name:20s} shape err {err:6.1f} deg  drift {drift:6.1f} deg  "
                      f"band crest vs resampled {crest_out - crest_ref:+5.2f} dB")
    Path(args.out).parent.mkdir(parents=True, exist_ok=True)
    Path(args.out).write_text(json.dumps(dict(rows=rows), indent=1))
    return 0


if __name__ == "__main__":
    sys.exit(main())
