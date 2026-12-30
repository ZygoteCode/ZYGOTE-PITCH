"""Writes docs/VALIDATION.md (Italian) from the JSON produced by validate.py.

Usage (from the repository root):
    .venv/Scripts/python Analysis/Python/report.py [Analysis/Reports/generated/validation.json]
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "Analysis" / "Reports" / "generated" / "validation.json"
OUT = ROOT / "docs" / "VALIDATION.md"

PSOLA_MIN_F0 = 60.0
BEFORE, CURRENT = ("0.3.0", "0.4.1"), "0.5.0"   # the frozen baselines the sections 5 and 6 compare with, and this release


def fmt(v: float, d: int = 2) -> str:
    if v != v:  # NaN: no periodicity found near the target
        return "n.p."
    s = f"{v:+.{d}f}"
    return s.replace("-0.00", "0.00").replace("+0.00", "0.00")


def versions(name: str) -> list[list[dict]]:
    """Rows of the frozen baselines and of this release, in the order of the columns; empty if one is missing."""
    files = [ROOT / "Analysis" / "Reports" / f"baseline_v{v}" / name for v in BEFORE] + [SRC.parent / name]
    return [json.loads(p.read_text())["rows"] for p in files] if all(p.exists() for p in files) else []


def material_section() -> list[str]:
    """Chords, instruments, attacks, phase relations, Low Latency and loudness against the previous releases."""
    every = versions("material.json")
    if not every:
        return []

    def val(rows, suite, config, key, material=None, shifts=None):
        v = [x[key] for x in rows if x["suite"] == suite and x["config"] == config and x.get(key) == x.get(key) and x.get(key) is not None
             and (material is None or x["material"].startswith(material)) and (shifts is None or x["shift"] in shifts)]
        return v

    def cell(v, d=1, unit=""):
        if not v:
            return "–"
        return f"{sum(v) / len(v):.{d}f}{unit} [{min(v):.{d}f} … {max(v):.{d}f}]"

    def row(label, suite, config, key, d=1, unit="", **k):
        return f"| {label} | " + " | ".join(cell(val(rows, suite, config, key, **k), d, unit) for rows in every) + " |"

    head = ["| Misura | " + " | ".join(BEFORE + (CURRENT,)) + " |", "|---|" + "---|" * len(every)]
    B, H, V = "Polyphonic / Balanced", "Polyphonic / High", "Vocal / Balanced (default)"
    L = ["## 5. Accordi, strumenti, attacchi, fase, volume", "",
         "`Analysis/Python/material_eval.py`: stessi segnali, criteri e tolleranze per tutte le versioni, fissati prima di "
         "cambiare il motore. Media e, tra parentesi, minimo e massimo dei casi.", "",
         "**Accordi** (5 accordi stazionari × ±5 e ±12 semitoni): energia lontana più di 10 cents dai parziali attesi, "
         "rispetto ai parziali. Più è bassa, più l'accordo è pulito.", ""] + head
    L += [row(n, "chords", c, "off10c", 1, " dB") for n, c in (("Vocal / Balanced (predefinita)", V), ("Polyphonic / Balanced", B), ("Polyphonic / High Quality", H))]
    L += ["", "**Strumenti sintetici** (archi con vibrati indipendenti, accordi di pianoforte, arpeggio pizzicato): distanza "
          "log-spettrale dallo stesso brano sintetizzato già trasposto.", ""] + head
    L += [row(n, "reference", c, "lsd", 2, " dB") for n, c in (("Polyphonic / Balanced", B), ("Polyphonic / High Quality", H))]
    L += ["", "**Attacchi** (colpi di batteria sintetici, da soli e su un accordo tenuto; attacco d'ingresso 2 ms).", ""] + head
    for n, c in (("Polyphonic / Balanced", B), ("Polyphonic / High Quality", H), ("Transient Preserve / Balanced", "Transient Preserve / Balanced"), ("Transient Preserve / High Quality", "Transient Preserve / High")):
        L += [row(f"{n}, tempo d'attacco", "attacks", c, "attack_ms", 1, " ms"), row(f"{n}, pre-eco", "attacks", c, "pre_echo", 0, " dB")]
    L += ["", "**Relazioni di fase tra le armoniche** (0° = stessa forma d'onda; a caso 90°). La vocale sintetica è stazionaria e "
          "con vibrato ±50 cents; il canto registrato è VocalSet (dritto e vibrato, −5, +5, +12 semitoni).", ""] + head
    for n, c in (("Balanced", "Transparent / Balanced / PV"), ("High Quality", "Transparent / High / PV")):
        L += [row(f"Phase vocoder {n}, sintetica", "phase", c, "shape_error", 1, "°"), row(f"Phase vocoder {n}, canto registrato", "voicephase", c, "voice_shape_error", 1, "°")]
    L += [row("PSOLA, canto registrato", "voicephase", "PSOLA (reference)", "voice_shape_error", 1, "°")]
    c = "Vocal / Low Latency / Auto"
    L += ["", "**Low Latency con motore Auto** (vocale /a/ a 110, 150 e 220 Hz).", ""] + head
    L += [row("Latenza", "lowlatency", c, "latency", 0, " campioni"), row("Errore dei formanti", "lowlatency", c, "formant_error", 1, " dB"),
          row("Errore di forma", "lowlatency", c, "shape_error", 1, "°")]
    L += ["", "**Volume** su canto registrato: differenza di loudness integrata (ITU-R BS.1770) tra uscita e ingresso, con AUTO "
          "LEVEL acceso, come nelle istanze nuove.", ""] + head
    for n, c in (("Auto (predefinita)", "Vocal / Balanced / Auto"), ("Phase vocoder, High Quality", "Transparent / High / PV")):
        L += [row(f"{n}, {s:+d} st", "level", c, "loudness_change", 1, " LU", shifts=(s,)) for s in (-12, -5, 5, 12)]
    return L + [""]


def voice_section() -> list[str]:
    """Envelope, phase, breath and creaky voices (Analysis/Python/voice_eval.py) against the previous releases."""
    every = versions("voice.json")
    if not every:
        return []

    def med(rows, suite, config, shift, key):
        v = sorted(x[key] for x in rows if x["suite"] == suite and x["config"] == config and x["shift"] == shift and key in x and x[key] == x[key])
        if not v:
            return float("nan")
        n = len(v)
        return v[n // 2] if n % 2 else 0.5 * (v[n // 2 - 1] + v[n // 2])

    def table(suite, keys, configs):
        L = ["| Configurazione | Shift | " + " | ".join(k + " " + " → ".join(BEFORE + (CURRENT,)) for k, _ in keys) + " |", "|---|---|" + "---|" * len(keys)]
        for name, c in configs:
            for st in (-12, -5, 5, 12):
                cells = []
                for k, d in keys:
                    v = [med(rows, suite, c, st, k) for rows in every]
                    cells.append("–" if any(x != x for x in v) else " → ".join(f"{x:.{d}f}" for x in v))
                L.append(f"| {name} | {st:+d} st | " + " | ".join(cells) + " |")
        return L

    A, P, H = "Vocal / Balanced / Auto", "Vocal / Balanced / PSOLA", "Transparent / High / PV"
    cfg = [("Auto (predefinita)", A), ("Phase vocoder, High Quality", H), ("PSOLA", P)]
    L = ["## 6. Voce: inviluppo, fase, respiro, voci roche", "",
         "`Analysis/Python/voice_eval.py`, criteri e tolleranze fissati sulla " + BEFORE[0] + ". Ogni segnale è letto lungo la "
         "propria traccia di pitch (NCCF, indipendente dal plugin), così il vibrato non sfuma lo spettro. Mediane.", "",
         "- **env_dynamic / env_static:** livello di ogni armonica d'uscita contro l'inviluppo di riferimento (dB): frame per frame "
         "e mediato nel tempo. Riferimento: il tratto vero (sintetiche) o la linea per le armoniche d'ingresso (registrazioni).",
         "- **noise:** ciò che sta a metà tra le armoniche contro il riferimento alla stessa frequenza (dB, 0 = respiro "
         "conservato).",
         "- **phase:** fase delle armoniche contro la voce ideale, dopo il miglior spostamento nel tempo (gradi).",
         "- **octave:** livello della seconda serie (periodi alternati) contro la prima, uscita contro ingresso o ideale (dB).", "",
         "**Voci sintetiche** (7 voci 100–600 Hz, vocali che cambiano, vibrato, glissando, respiro): l'ideale è la stessa voce "
         "alla nuova altezza.", ""]
    L += table("synthetic", (("env_dynamic", 2), ("noise", 1), ("phase", 1)), cfg)
    L += ["", "**Voci roche sintetiche** (ogni secondo impulso più debole e spostato, da una traccia a mezza ottava sotto).", ""]
    L += table("creaky", (("octave", 1), ("env_dynamic", 2)), cfg)
    L += ["", "**Canto registrato** (VocalSet, 200 file).", ""]
    L += table("recorded", (("env_dynamic", 2), ("env_static", 2), ("noise", 1)), cfg)
    L += ["", "**Parlato roco** (PTDB-TUG, parlanti di sviluppo; frame in cui tutte le armoniche dispari dell'ottava bassa stanno "
          "sotto le pari). Pavimento della misura: 2.0 dB tra due istanti a 10 ms, 3.7 a 20 ms.", ""]
    L += table("speech", (("octave", 2),), cfg)
    return L + [""]


def vowel_section() -> list[str]:
    """Moments in which the high band drops, rumble under the voice, and the held note (vowel_eval.py)."""
    every = versions("vowel.json")
    if not every:
        return []
    head = lambda first: ["| " + first + " | " + " | ".join(BEFORE + (CURRENT,)) + " |", "|---|" + "---|" * len(every)]
    pick = lambda rows, **k: [x for x in rows if all(x.get(a) == b for a, b in k.items())]
    ms = lambda q: f"{sum(x['holes_ms'] for x in q)} ms in {sum(x['holes_ms'] > 0 for x in q)} su {len(q)}"
    L = ["## 8. Vocali che cambiano, rombo sotto la voce, nota fissa", "",
         "`Analysis/Python/vowel_eval.py` (`docs/MEASUREMENT_PROTOCOL.md`, 9). Un buco è un istante in cui una banda dista più di 8 dB dalla "
         "propria mediana su ±200 ms, contro l'ideale (sintetiche) o l'ingresso (registrazioni).", ""] + head("Buchi")
    L += [f"| 144 voci sintetiche, vocali che cambiano, {st:+d} st | " + " | ".join(ms(pick(r, suite="vowels", shift=st)) for r in every) + " |" for st in (-12, -5)]
    for g, n in (("e i o u", "VocalSet, vocali e, i, o, u, −12 st"), ("breathy i u", "VocalSet, voce soffiata su i, u, −12 st")):
        L.append(f"| {n} | " + " | ".join(ms(pick(r, suite="recorded", group=g)) for r in every) + " |")
    L += ["", "Voce con un disturbo grave, un'ottava sotto: quota del tempo in cui la banda alta (2.6–4.6 kHz) dista più di 8 dB dall'ideale. Il livello "
          "è contro l'armonica più forte.", ""] + head("Disturbo")
    names = {"none 0 dB": "nessuno", "rumble -12 dB": "rumore 25–90 Hz, −12 dB", "rumble -6 dB": "rumore 25–90 Hz, −6 dB", "tone 45 Hz -10 dB": "tono a 45 Hz, −10 dB",
             "hum -10 dB": "ronzio 50/100/150 Hz, −10 dB", "hum -20 dB": "ronzio, −20 dB"}
    for u, n in names.items():
        L.append(f"| {n} | " + " | ".join(f"{100 * sum(x['lost'] for x in q) / len(q):.0f} %" for q in (pick(r, suite="rumble", under=u) for r in every)) + " |")
    def median(v):
        v = sorted(v)
        return 0.5 * (v[(len(v) - 1) // 2] + v[len(v) // 2])
    rows = every[-1]
    L += ["", f"**Nota fissa** ({CURRENT}). Diciotto voci sintetiche con vibrato (±60 e ±110 cents) o scale, tenute su una nota; l'ideale è lo stesso tratto "
          "su un'altezza costante. Mediane.", "", "| Motore | Scarto dalla nota (RMS) | Entro 10 cents | Livelli delle armoniche | Rumore contro l'ideale |", "|---|---|---|---|---|"]
    for c in dict.fromkeys(x["config"] for x in rows if x["suite"] == "note"):
        q = pick(rows, suite="note", config=c)
        L.append(f"| {'Ideale' if c == 'ideal' else c} | {median([x['rms_cents'] for x in q]):.1f} cents | {100 * sum(x['within10'] for x in q) / len(q):.0f} % | "
                 f"{median([x['levels'] for x in q]):.1f} dB | {median([x['noise'] for x in q]):+.1f} dB |")
    L += ["", "Il granulare sposta le formanti con l'altezza: i suoi livelli distano dal tratto per scelta.", "",
          "Registrazioni (canto VocalSet, parlato PTDB-TUG), note a −7, 0 e +5 semitoni dall'altezza media di chi canta o parla:", "",
          "| Materiale, configurazione | Entro 25 cents | Colpi | Picco contro l'ingresso, al massimo |", "|---|---|---|---|"]
    for g, n in (("sung", "canto"), ("spoken", "parlato")):
        for c in dict.fromkeys(x["config"] for x in rows if x["suite"] == "note_recorded" and x["group"] == g):
            q = pick(rows, suite="note_recorded", group=g, config=c)
            near = [x["within25"] for x in q if x.get("within25") is not None]
            label = c.replace("no held note", "senza nota fissa").replace("MIDI keys, glide", "tasti MIDI con glide").replace("Formants move", "formanti libere")
            L.append(f"| {n}, {label} | " + (f"{100 * sum(near) / len(near):.1f} %" if near else "–") + f" | {sum(x['bursts'] for x in q)} | {max(x['peak'] for x in q):.2f} |")
    return L + ["", "I colpi del canto a −7 st vengono, tranne uno, da una sola registrazione belt tenuta su 110 Hz: distano sempre periodi interi della nota. "
                "Sono gli impulsi di una voce grave, che il contatore prende per colpi quando tra l'uno e l'altro c'è silenzio.", ""]


def voice_page_section() -> list[str]:
    """Section 9, the VOICE page (0.6.0), is written by hand from voice_page_eval.py and voice_model.py: it is kept as it is."""
    if not OUT.exists():
        return []
    text = OUT.read_text(encoding="utf-8")
    start, end = text.find("## 9. Pagina VOICE"), text.find("## 10. Limiti di questa validazione")
    return text[start:end].rstrip("\n").split("\n") + [""] if 0 <= start < end else []


def tracker_section() -> list[str]:
    new, old = SRC.parent / "tracker.json", ROOT / "Analysis" / "Reports" / "baseline_v0.2.0" / "tracker.json"
    if not new.exists() or not old.exists():
        return []
    N, O = (json.loads(p.read_text())["groups"] for p in (new, old))
    L = ["## 7. Tracciamento del pitch sul parlato", "",
         "PTDB-TUG (Pirker, Wohlmayr, Petrik, Pernkopf, Interspeech 2011; ODbL 1.0, non incluso): 4718 frasi di 20 parlanti con "
         "la f0 di un laringografo. Il tracker è stato messo a punto su F01–F05 e M01–M05; gli altri dieci parlanti servono solo "
         "al giudizio. Ottave: frame vocalizzati in entrambi con errore oltre 600 cents. Il tracker non cambia dalla 0.3.0.", "",
         "| Gruppo | Ottave 0.2.0 → 0.3.0 | di cui verso il basso | verso l'alto | Riconosciuto | Falsi allarmi |", "|---|---|---|---|---|---|"]
    names = {"development": "Sviluppo", "development, women": "– donne", "development, men": "– uomini",
             "held out": "Mai usati", "held out, women": "– donne", "held out, men": "– uomini"}
    for g, n in names.items():
        o, w = O[g], N[g]
        L.append(f"| {n} | {o['octave']:.2f} → {w['octave']:.2f} % | {o['down']:.2f} → {w['down']:.2f} % | {o['up']:.2f} → {w['up']:.2f} % | "
                 f"{o['recall']:.1f} → {w['recall']:.1f} % | {o['alarms']:.1f} → {w['alarms']:.1f} % |")
    ratios = [O[g]["down"] / N[g]["down"] for g in names]
    return L + ["", f"Gli errori verso il basso scendono di {min(ratios):.1f}–{max(ratios):.1f} volte; quelli verso l'alto aumentano, perché nel "
                "dubbio vince più spesso il periodo breve. Sono quasi tutti in poche voci roche (F06, F08, F10): le corde vocali alternano i periodi e il laringografo legge metà frequenza, mentre nell'audio, nel 60 % di quei "
                "frame, il periodo più breve è almeno altrettanto regolare.", ""]


def main() -> None:
    r = json.loads(SRC.read_text())
    L: list[str] = []
    L += ["# ZYGOTE PITCH — Validazione misurata", "",
          f"Generato il {r['generated']} da `Analysis/Python/validate.py` (render con `zpitch_render`, la stessa "
          f"libreria DSP del plugin) e `Analysis/Python/report.py`. Frequenza di campionamento {r['sampleRate']} Hz. "
          f"Durata del run: {r['seconds']} s.", "",
          "Nelle sezioni 1–3 tutti i segnali sono sintetici con verità nota. Il pitch è misurato sull'uscita allineata (latenza "
          "rimossa) come **periodicità**: picco dell'autocorrelazione raffinato a multipli crescenti del periodo. "
          "Per confronto si riporta anche la frequenza del picco spettrale della fondamentale (FFT di Hann con "
          "zero-padding). Gli stimatori sono indipendenti dall'analisi interna del plugin.", "",
          "La validazione su voce reale (VocalSet) è in `docs/VALIDATION_VOCALSET.md` (sezione 6 della serie).", "",
          "Per riprodurre:", "", "```powershell", ".\\scripts\\build.ps1",
          ".venv\\Scripts\\python Analysis\\Python\\validate.py",
          ".venv\\Scripts\\python Analysis\\Python\\report.py", "```", ""]

    # Pitch summary.
    L += ["## 1. Accuratezza del pitch (matrice della specifica)", "",
          "Fondamentali 55, 65.406, 82.407, 110, 146.832, 220, 440, 880 e 1760 Hz; trasposizioni ±1, 2, 5, 7, 12 e "
          "24 semitoni (108 casi per configurazione; si escludono solo i target oltre 0.45·fs). Segnale armonico con "
          "ampiezze 1/k fino a 9 kHz.", "",
          "| Configurazione | Casi | Errore max | Errore medio | ≤ 1 cent | ≤ 5 cents | Senza periodicità |",
          "|---|---|---|---|---|---|---|"]
    for name, d in r["pitch"].items():
        L.append(f"| {name} | {d['count']} | {d['max_abs_cents']:.2f} ct | {d['mean_abs_cents']:.2f} ct | "
                 f"{d['within_1_cent']} | {d['within_5_cents']} | {d.get('not_periodic', 0)} |")
    L += ["", "Errore massimo e medio sono calcolati sui casi con periodicità misurabile. \"n.p.\" indica "
          "un'uscita senza periodicità vicino al target (per PSOLA sotto la sua gamma: l'ingresso passa non "
          "trasposto).", ""]
    for name, d in r["pitch"].items():
        shifts = sorted({x["shift"] for x in d["rows"]}, key=lambda s: (abs(s), -s))
        freqs = sorted({x["f0"] for x in d["rows"]})
        cell = {(x["f0"], x["shift"]): x for x in d["rows"]}
        L += [f"### {name}", "", "Errore in cents (periodicità) per fondamentale (righe) e trasposizione (colonne).", "",
              "| f0 (Hz) | " + " | ".join(f"{s:+d}" for s in shifts) + " |",
              "|---|" + "---|" * len(shifts)]
        for f in freqs:
            row = []
            for s in shifts:
                x = cell.get((f, s))
                if x is None:
                    row.append("–")
                elif "PSOLA" in name and "Hybrid" not in name and f < PSOLA_MIN_F0:
                    row.append("fuori gamma")
                else:
                    row.append(fmt(x["cents"]))
            L.append(f"| {f:g} | " + " | ".join(row) + " |")
        bad = [x for x in d["rows"] if not (abs(x["cents"]) <= 5) and not ("PSOLA" in name and "Hybrid" not in name and x["f0"] < PSOLA_MIN_F0)]
        if bad:
            L += ["", "Casi oltre 5 cents (periodicità / picco spettrale):", ""]
            for x in bad:
                L.append(f"- f0 {x['f0']:g} Hz, {x['shift']:+d} st: {fmt(x['cents'])} / {fmt(x['spectral_peak_cents'])} cents")
        L.append("")

    pv_spec = max(abs(x["spectral_peak_cents"]) for n, d in r["pitch"].items() if "Phase Vocoder" in n for x in d["rows"])
    pv_per = max(abs(x["cents"]) for n, d in r["pitch"].items() if "Phase Vocoder" in n for x in d["rows"] if x["cents"] == x["cents"])
    pv_np = sum(d.get("not_periodic", 0) for n, d in r["pitch"].items() if "Phase Vocoder" in n)
    L += ["### Lettura", "",
          f"- **Phase vocoder.** Il picco spettrale della fondamentale trasposta resta entro ±{pv_spec:.2f} cents e la "
          f"periodicità entro {pv_per:.2f} cents in tutte e due le configurazioni"
          + (f", con {pv_np} casi senza periodicità misurabile." if pv_np else ", 55 Hz compresi. Fino alla 0.2.0 Balanced "
             "non risolveva le armoniche di 55 Hz: errori fino a 6.3 cents e tre casi senza periodicità."),
          f"- **PSOLA.** Lavora sopra {PSOLA_MIN_F0:g} Hz: più in basso il periodo supera quello massimo dei grani, i "
          "frame vengono trattati come non vocalizzati e passano senza trasposizione (righe \"fuori gamma\"). In "
          "Hybrid il peso PSOLA è zero sotto 70 Hz, quindi lì lavora il phase vocoder; dalla 0.4.0 Auto usa il phase vocoder "
          "in ogni modalità tranne Creative.",
          "- **Granulare.** Dopo la correzione della fase delle testine (docs/DEVELOPMENT_LOG.md) la periodicità è "
          "corretta. A trasposizioni grandi e fondamentali alte il periodo d'uscita è di pochi campioni e l'errore "
          "cresce.", ""]

    # Formants.
    L += ["## 2. Preservazione dei formanti", "",
          "Vocale /a/ sintetica (F1–F4 = 730, 1090, 2440, 3400 Hz; modello sorgente-filtro con radiazione) in "
          "modalità Transparent, phase vocoder, High Quality. L'errore è l'RMS, tolto lo scarto medio, tra il livello "
          "delle armoniche d'uscita e l'inviluppo analitico alle stesse frequenze. Sono valutate solo le armoniche con "
          "f e f/r in 300–3500 Hz: oltre F4 la vocale sintetica scende di decine di dB e nessun metodo può "
          "ricostruire l'inviluppo senza amplificare ciò che non è segnale.", "",
          "| f0 | Trasposizione | Con preservazione | Senza preservazione |", "|---|---|---|---|"]
    for x in r["formants"]["rows"]:
        L.append(f"| {x['f0']:g} Hz | {x['shift']:+d} st | {x['preserved_db']:.2f} dB | {x['not_preserved_db']:.2f} dB |")
    small = [x for x in r["formants"]["rows"] if abs(x["shift"]) <= 7]
    big = [x for x in r["formants"]["rows"] if abs(x["shift"]) >= 12]
    ratios = [x["not_preserved_db"] / x["preserved_db"] for x in small]
    L += ["", f"Fino a ±7 semitoni la preservazione riduce l'errore di {min(ratios):.1f}–{max(ratios):.1f} volte "
          f"({min(x['preserved_db'] for x in small):.1f}–{max(x['preserved_db'] for x in small):.1f} dB contro "
          f"{min(x['not_preserved_db'] for x in small):.1f}–{max(x['not_preserved_db'] for x in small):.1f} dB). "
          f"A ±12 semitoni resta di {min(x['preserved_db'] for x in big):.1f}–{max(x['preserved_db'] for x in big):.1f} dB: "
          "l'inviluppo stimato ha una risoluzione limitata, legata alla spaziatura armonica (F1 e F2 di /a/ distano "
          "360 Hz), e le parziali d'uscita campionano regioni dell'inviluppo che la stima ricostruisce solo in parte.",
          ""]

    # Integrity.
    g = r["integrity"]
    L += ["## 3. Integrità", "",
          "| Prova | Risultato |", "|---|---|",
          f"| Null test (Transparent, impostazioni neutre, uscita allineata) | errore massimo {g['null_max_abs_error']:.3g} |",
          f"| Allineamento (impulso con elaborazione attiva) | scarto del picco {g['impulse_peak_offset_samples']} campioni |"]
    for k, v in g.items():
        if k.startswith("block_invariance_max_diff"):
            L.append(f"| Invarianza ai blocchi {k.split('[')[1].rstrip(']')} (blocchi da 512 contro casuali 1–2048) | differenza massima {v:.3g} |")
    L += ["", "Latenza dichiarata a 48 kHz:", "", "| Motore / profilo | Campioni | ms |", "|---|---|---|"]
    for k, v in g["latency_samples_48k"].items():
        L.append(f"| {k} | {v} | {1000.0 * v / 48000.0:.1f} |")
    L.append("")

    # CPU.
    if "perf" in r:
        L += ["## 4. Costo CPU", "",
              "`zpitch_perf`: stereo, +5 semitoni, preservazione attiva, blocchi da 512, build Release, un core. "
              "Il fattore tempo reale è tempo di calcolo / durata dell'audio; la quota di core è lo stesso numero in "
              "percento. Ogni valore è il più veloce di almeno tre run, perché altri processi possono solo rallentarne uno. "
              "Valori della macchina di sviluppo: indicativi, non garantiti. Il confronto tra versioni è in cicli di thread "
              "(`docs/DEVELOPMENT_LOG.md`, 0.4.1), che non dipendono da ciò che gira accanto.", "",
              "| fs | Profilo | Motore | Latenza | Fattore RT | Core |", "|---|---|---|---|---|---|"]
        for line in r["perf"].splitlines():
            parts = line.split()
            if not parts or not parts[0].replace(".", "").isdigit():
                continue
            fs = parts[0]
            rest = line[len(fs):].strip()
            # quality and engine names may contain spaces: split on 2+ spaces
            import re
            cols = [c for c in re.split(r"\s{2,}", rest) if c]
            if len(cols) >= 5:
                L.append(f"| {fs} | {cols[0]} | {cols[1]} | {cols[2]} | {cols[3]} | {cols[4]} |")
        L.append("")
    elif (SRC.parent / "cycles.json").exists():
        c = json.loads((SRC.parent / "cycles.json").read_text())
        L += ["## 4. Costo CPU", "",
              f"`zpitch_perf --cycles`: stereo, +5 semitoni, preservazione attiva, blocchi da 512, build Release. Cicli di processore "
              f"spesi dal thread, {c['version']} divisi per {c['before']}, le due versioni a turni, il valore più basso di due giri: non dipendono "
              "da ciò che gira accanto. Editor chiuso (i monitor si calcolano solo quando l'editor li legge). Sotto 1 la "
              f"{c['version']} costa meno." + (f" La {CURRENT} non è stata rimisurata." if c["version"] != CURRENT else ""), "",
              "| Profilo, 48 kHz | Phase vocoder | Hybrid | PSOLA | Granular |", "|---|---|---|---|---|"]
        L += [f"| {q} | " + " | ".join(f"{v:.2f}" for v in r) + " |" for q, r in c["ratio"].items()]
        L += ["", "Configurazione più vicina a 1: " + ", ".join(f"{v:.2f} a {int(k) / 1000:g} kHz" for k, v in c["worst"].items()) + ".", ""]

    L += material_section()
    L += voice_section()
    L += tracker_section()
    L += vowel_section()
    L += voice_page_section()
    L += ["## 10. Limiti di questa validazione", "",
          "- Le sezioni 1–3 usano segnali sintetici; quelle su registrazioni (fase e volume in 5, voce in 6, tracciamento in 7) "
          "dataset non inclusi nel repository. Nessun test d'ascolto è stato svolto.",
          "- Le misure non sostituiscono un giudizio percettivo: un errore basso di pitch o di inviluppo non esclude "
          "artefatti udibili (phasiness, attacchi ammorbiditi).",
          "- Il costo CPU è misurato su una sola macchina.", ""]
    OUT.write_text("\n".join(L), encoding="utf-8")
    print(f"wrote {OUT}")


if __name__ == "__main__":
    main()
