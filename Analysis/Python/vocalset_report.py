"""Writes docs/VALIDATION_VOCALSET.md (Italian) from Analysis/Reports/generated/vocalset.json."""
from __future__ import annotations

import json
import sys
from collections import defaultdict
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
SRC = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "Analysis" / "Reports" / "generated" / "vocalset.json"
OUT = ROOT / "docs" / "VALIDATION_VOCALSET.md"
ORDER = ["Reference: resampling", "Vocal / Balanced / Auto", "Transparent / High / PV", "Vocal / Balanced / PSOLA",
         "Creative / Balanced / Granular"]


def med(v):
    v = [x for x in v if x == x]
    return float(np.median(v)) if v else float("nan")


def mean(v):
    v = [x for x in v if x == x]
    return float(np.mean(v)) if v else float("nan")


def f(v, d=1, suffix=""):
    return "–" if v != v else f"{v:.{d}f}{suffix}"


def main() -> None:
    r = json.loads(SRC.read_text())
    rows = r["rows"]
    files = r["files"]
    singers = sorted({x["singer"] for x in rows})
    techniques = sorted({x["technique"] for x in rows})
    L = ["# ZYGOTE PITCH — Validazione su voce reale (VocalSet)", "",
         f"Generato il {r['generated']} da `Analysis/Python/vocalset_eval.py` e `vocalset_report.py`; durata del run "
         f"{r['seconds']:.0f} s.", "",
         "**Dataset.** VocalSet 1.1 (J. Wilkins, P. Seetharaman, A. Wahl, B. Pardo, \"VocalSet: A Singing Voice "
         "Dataset\", ISMIR 2018), licenza CC BY 4.0. Il dataset non è incluso nel repository: i file sono stati solo "
         "letti da una copia locale.", "",
         f"**Selezione.** {len(singers)} cantanti (9 voci femminili, 11 maschili) × {len(techniques)} tecniche, un file "
         f"per cantante e tecnica (vocale /a/ quando disponibile), primi 6 s: {files} file, 44,1 kHz.",
         "Tecniche: " + ", ".join(techniques) + ".", "",
         "**Configurazioni.** Vocal / Balanced / Auto (default del plugin), Transparent / High / Phase Vocoder, "
         "Vocal / Balanced / PSOLA, Creative / Balanced / Granular. Trasposizioni ±5 semitoni per tutte, ±12 per il "
         "default e per il phase vocoder; preservazione dei formanti al 100 % (il granulare non preserva i formanti).", "",
         "## Metodo", "",
         "La voce reale non ha una verità esatta, quindi si misurano proprietà verificabili, con stimatori diversi da "
         "quelli interni del plugin:", "",
         "- **Pitch.**",
         "  - f0 di ingresso e uscita (allineata con la latenza) frame per frame (10 ms, finestra 40 ms) con "
         "correlazione incrociata normalizzata (NCCF);",
         "  - frame validi: NCCF > 0,85 sia in ingresso sia in uscita;",
         "  - errore: uscita contro ingresso × rapporto;",
         "  - si riportano la mediana dell'errore RMS fine (|e| ≤ 50 cents) e la quota di errori grossolani "
         "(|e| > 50 cents).",
         "- **Pavimento di misura.**",
         "  - L'ingresso viene ricampionato esattamente di r (pitch esatto, formanti spostate, durata / r) e misurato "
         "con la stessa pipeline.",
         "  - Gli errori che compaiono anche qui vengono dallo stimatore e dal materiale (attacchi, trilli, parlato), "
         "non dal plugin.",
         "- **Inviluppo.**",
         "  - Spettro medio a lungo termine in bande di terzo d'ottava 200 Hz – 5 kHz sui frame vocalizzati;",
         "  - distanza RMS in dB tra uscita e ingresso, tolto il livello medio;",
         "  - con preservazione deve essere minore che senza.",
         "- **Click e buchi:** bande di 1 ms di energia sopra 4 kHz oltre 25 dB sopra la mediana locale (50 ms), assenti "
         "nell'ingresso.",
         "- **Livello:** differenza di potenza media uscita/ingresso. Con preservazione un salto verso l'alto riduce "
         "il livello anche idealmente, perché le parziali campionano l'inviluppo dove è più basso: su una vocale "
         "sintetica a +5 st il valore teorico è −3,3 dB.", ""]

    by = defaultdict(list)
    for x in rows:
        by[(x["config"], x["shift"])].append(x)
    L += ["## Risultati per configurazione", "",
          "| Configurazione | Shift | File | Errore RMS (mediana) | Errori grossolani | Distanza inviluppo (mediana) | Click (totale) | Livello (mediana) |",
          "|---|---|---|---|---|---|---|---|"]
    for c in ORDER:
        for s in sorted({k[1] for k in by if k[0] == c}):
            sel = by[(c, s)]
            ltas = med([x["ltas_distance_db"] for x in sel])
            np_ = med([x.get("ltas_distance_db_no_preservation", float("nan")) for x in sel])
            ltxt = f(ltas, 1, " dB") + (f" (senza preservazione {np_:.1f} dB)" if np_ == np_ else "")
            L.append(f"| {c} | {s:+d} st | {len(sel)} | {f(med([x['rms_cents'] for x in sel]), 1, ' ct')} | "
                     f"{f(100 * mean([x['gross_rate'] for x in sel]), 1, ' %')} | {ltxt} | "
                     f"{int(sum(x['clicks'] for x in sel)) if c != ORDER[0] else '–'} | "
                     f"{f(med([x['level_change_db'] for x in sel]), 1, ' dB')} |")
    nonfinite = sum(1 for x in rows if not x["finite"])
    L += ["", f"Uscite con valori non finiti: {nonfinite} su {len(rows)} render.", ""]

    L += ["## Errori grossolani per tecnica (±5 semitoni)", "",
          "Quota di frame con |errore| > 50 cents. La colonna del ricampionamento è il pavimento della misura.", "",
          "| Tecnica | " + " | ".join(c.replace("Reference: ", "") for c in ORDER) + " |",
          "|---|" + "---|" * len(ORDER)]
    for t in techniques:
        cells = []
        for c in ORDER:
            sel = [x for x in rows if x["technique"] == t and x["config"] == c and abs(x["shift"]) == 5]
            cells.append(f(100 * mean([x["gross_rate"] for x in sel]), 1, " %"))
        L.append(f"| {t} | " + " | ".join(cells) + " |")
    L.append("")

    L += ["## Inviluppo per tecnica (default, ±5 semitoni)", "",
          "| Tecnica | Distanza con preservazione | Senza preservazione | Click | Livello |", "|---|---|---|---|---|"]
    for t in techniques:
        sel = [x for x in rows if x["technique"] == t and x["config"] == "Vocal / Balanced / Auto" and abs(x["shift"]) == 5]
        L.append(f"| {t} | {f(med([x['ltas_distance_db'] for x in sel]), 1, ' dB')} | "
                 f"{f(med([x.get('ltas_distance_db_no_preservation', float('nan')) for x in sel]), 1, ' dB')} | "
                 f"{int(sum(x['clicks'] for x in sel))} | {f(med([x['level_change_db'] for x in sel]), 1, ' dB')} |")
    L.append("")
    def cfg(c, s, key, fn=med):
        sel = by.get((c, s), [])
        return fn([x[key] for x in sel]) if sel else float("nan")
    ref5 = [100 * cfg("Reference: resampling", s, "gross_rate", mean) for s in (-5, 5)]
    ref12 = [100 * cfg("Reference: resampling", s, "gross_rate", mean) for s in (-12, 12)]
    eng5 = [100 * cfg(c, s, "gross_rate", mean) for c in ORDER[1:] for s in (-5, 5)]
    L += ["## Lettura", "",
          f"- **Pitch.** A ±5 semitoni gli errori grossolani di tutti i motori ({min(eng5):.1f}–{max(eng5):.1f} %) sono "
          f"allo stesso livello del pavimento della misura ({min(ref5):.1f}–{max(ref5):.1f} %): ciò che resta viene dallo "
          f"stimatore e dal materiale (lip trill, vocal fry, parlato), non dalla trasposizione. A ±12 semitoni il pavimento "
          f"sale a {min(ref12):.1f}–{max(ref12):.1f} % e i motori restano sotto o vicino a esso.",
          "- **Inviluppo.** Con la preservazione la distanza dello spettro medio a lungo termine si dimezza circa rispetto "
          "alla trasposizione senza preservazione. Sui toni lunghi (messa di voce) la distanza è più alta per tutti: con "
          "poche altezze le bande di terzo d'ottava basse contengono una o due armoniche, e spostarle cambia l'energia di "
          "banda anche se l'inviluppo è conservato.",
          "- **Click.** Nessuno nel phase vocoder; pochi in PSOLA, nel granulare e in Auto (al massimo circa uno ogni 70 s di "
          "audio). Gli eventi ispezionati sono attacchi dopo il silenzio (pre-eco di metà grano o di metà frame, tipico "
          "dell'overlap-add) e impulsi irregolari di lip trill e vocal fry nel granulare.",
          "- **Livello.** Con la preservazione una trasposizione verso l'alto abbassa il livello: le parziali spostate in "
          "alto campionano l'inviluppo dove è più basso. L'entità dipende dall'inviluppo della voce.", "",
          "## Correzioni nate da queste prove", "",
          "Dettagli e misure prima/dopo in `docs/DEVELOPMENT_LOG.md`:", "",
          "1. **Phase vocoder.** Inquadratura a fase zero. Con vibrato i frame si cancellavano in parte: il PV High perdeva "
          "−3,2 / −6,3 dB a −5 / +5 semitoni, ora −0,7 / −3,3 dB, cioè il valore atteso.",
          "2. **YIN.** Verifica dei multipli del periodo. Sulla voce belt la terza armonica dominante faceva restituire "
          "3·f0, e PSOLA sbagliava di ottave e quinte.",
          "3. **Ibrido.**",
          "   - Il peso PSOLA ora riguarda l'istante del contenuto: prima anticipava di circa 57 ms.",
          "   - Il peso è moltiplicato per la quota di grani PSOLA vocalizzati, con dissolvenza di 4 ms: niente più "
          "componente non trasposta quando la confidenza cala (−15 dB prima, −28 dB dopo, su segnale di prova).", "",
          "## Limiti", "",
          "- Un file per cantante e tecnica, primi 6 s.",
          "- Stimatore NCCF con i suoi errori, quantificati dal pavimento del ricampionamento.",
          "- Nessun test d'ascolto: le misure non escludono artefatti udibili come phasiness o attacchi ammorbiditi.",
          "- PSOLA forzato lascia non trasposti i frame a bassa confidenza (lip trill, fry, breathy), per scelta di "
          "progetto come per le consonanti; Auto e Hybrid li affidano al phase vocoder.", ""]
    OUT.write_text("\n".join(L), encoding="utf-8")
    print(f"wrote {OUT}")


if __name__ == "__main__":
    main()
