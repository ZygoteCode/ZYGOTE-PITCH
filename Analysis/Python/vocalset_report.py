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


def pooled(sel, key="gross_rate", weight="frames"):
    """Frame-weighted rate over a group of renders: a file with 2 valid frames must not weigh as much as one with
    600 (lip trills and fry often have few frames voiced in both signals)."""
    v = [(x[key], x.get(weight, 0)) for x in sel if x.get(key) == x.get(key) and x.get(key) is not None and x.get(weight, 0) > 0]
    w = sum(n for _, n in v)
    return float(sum(r * n for r, n in v) / w) if w > 0 else float("nan")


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
         "**Che cosa è stato rimisurato.** Default e phase vocoder sul motore 0.5.0. Le righe di PSOLA, del granulare e del "
         "ricampionamento sono quelle della 0.4.1: su 160 render di 20 registrazioni l'uscita dei due motori è identica campione "
         "per campione, e il ricampionamento non passa dal plugin.", "",
         "**Configurazioni.** Vocal / Balanced / Auto (default del plugin: dalla 0.4.0 il phase vocoder, fino alla 0.3.0 "
         "l'ibrido con PSOLA), Transparent / High / Phase Vocoder, "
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
         "- **Livello:** differenza di potenza media uscita/ingresso. Dalla 0.3.0 le istanze nuove hanno AUTO LEVEL acceso, "
         "che porta la loudness a quella dell'ingresso; senza, con le formanti ferme una trasposizione verso l'alto perde "
         "livello, perché le parziali campionano l'inviluppo dove è più basso.", ""]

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
                     f"{f(100 * pooled(sel), 1, ' %')} | {ltxt} | "
                     f"{int(sum(x['clicks'] for x in sel)) if c != ORDER[0] else '–'} | "
                     f"{f(med([x['level_change_db'] for x in sel]), 1, ' dB')} |")
    nonfinite = sum(1 for x in rows if not x["finite"])
    L += ["", f"Uscite con valori non finiti: {nonfinite} su {len(rows)} render.", ""]

    L += ["## Errori grossolani per tecnica (±5 semitoni)", "",
          "Quota di frame con |errore| > 50 cents, pesata con il numero di frame validi di ogni file. La colonna del "
          "ricampionamento è il pavimento della misura.", "",
          "| Tecnica | " + " | ".join(c.replace("Reference: ", "") for c in ORDER) + " |",
          "|---|" + "---|" * len(ORDER)]
    for t in techniques:
        cells = []
        for c in ORDER:
            sel = [x for x in rows if x["technique"] == t and x["config"] == c and abs(x["shift"]) == 5]
            cells.append(f(100 * pooled(sel), 1, " %"))
        L.append(f"| {t} | " + " | ".join(cells) + " |")
    L.append("")

    eng = ORDER[1:]
    L += ["## Frame non trasposti per tecnica (±5 semitoni)", "",
          "Frame energici con un minimo di periodicità in entrambi i segnali (NCCF > 0,5) in cui il pitch d'uscita è più "
          "vicino a quello d'ingresso che all'obiettivo; pesata con il numero di frame. Il phase vocoder traspone tutto: "
          "la sua colonna è di fatto il pavimento della misura, alto su vocal fry e lip trill dove l'NCCF salta tra "
          "periodicità diverse (impulsi, anelli dei formanti, sottoarmoniche).", "",
          "| Tecnica | " + " | ".join(eng) + " |", "|---|" + "---|" * len(eng)]
    for t in techniques:
        cells = []
        for c in eng:
            sel = [x for x in rows if x["technique"] == t and x["config"] == c and abs(x["shift"]) == 5]
            v = pooled(sel, "untransposed_rate", "untransposed_frames") if all("untransposed_frames" in x for x in sel) \
                else mean([x.get("untransposed_rate", float("nan")) for x in sel])
            cells.append(f(100 * v, 1, " %"))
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
    ref5 = [100 * pooled(by.get(("Reference: resampling", s), [])) for s in (-5, 5)]
    ref12 = [100 * pooled(by.get(("Reference: resampling", s), [])) for s in (-12, 12)]
    eng5 = [100 * pooled(by.get((c, s), [])) for c in ORDER[1:] for s in (-5, 5)]
    L += ["## Lettura", "",
          f"- **Pitch.** A ±5 semitoni gli errori grossolani di tutti i motori ({min(eng5):.1f}–{max(eng5):.1f} %) sono "
          f"allo stesso livello del pavimento della misura ({min(ref5):.1f}–{max(ref5):.1f} %): ciò che resta viene dallo "
          f"stimatore e dal materiale (lip trill, vocal fry, parlato), non dalla trasposizione. A ±12 semitoni il pavimento "
          f"sale a {min(ref12):.1f}–{max(ref12):.1f} % e i motori restano sotto o vicino a esso.",
          "- **Inviluppo.** Con la preservazione la distanza dello spettro medio a lungo termine si dimezza circa rispetto "
          "alla trasposizione senza preservazione. Sui toni lunghi (messa di voce) la distanza è più alta per tutti: con "
          "poche altezze le bande di terzo d'ottava basse contengono una o due armoniche, e spostarle cambia l'energia di "
          "banda anche se l'inviluppo è conservato. A ±12 semitoni alcune bande restano senza parziali d'uscita: lì "
          "un'uscita più pulita (meno energia tra le armoniche) aumenta la distanza.",
          f"- **Click.** Nel phase vocoder {sum(x['clicks'] for x in rows if x['config'] == ORDER[2])} in {len([x for x in rows if x['config'] == ORDER[2]]) * 6 / 60:.0f} minuti "
          "di audio reso. Nella 0.4.0 erano 446, quasi tutti un'ottava sotto: gli impulsi d'uscita stavano fino a 1,9 ms da quelli "
          "dell'ingresso e le armoniche rumorose uscivano coerenti. Ora gli impulsi partono da quelli dell'ingresso e la quota di "
          "rumore di un'armonica resta rumore (`docs/DEVELOPMENT_LOG.md`, 0.4.1). Negli altri motori sono attacchi dopo il "
          "silenzio e impulsi irregolari di lip trill e vocal fry.",
          "- **Livello.** AUTO LEVEL tiene la mediana entro pochi decimi di dB in tutti i motori.", "",
          "## Correzioni nate da queste prove", "",
          "Dettagli e misure prima/dopo in `docs/DEVELOPMENT_LOG.md`.", "",
          "**0.5.0**", "",
          "1. **Vocali con armoniche deboli** tra due formanti lontane (/i/, /e/): non passano più per un accordo, e un'ottava sotto la "
          "banda alta non cade più per 50–150 ms. Trovato su registrazioni di e, i, o, u: il canto di questa tabella è quasi tutto su /a/.",
          "2. **Rombo e fiato sotto la fondamentale** non passano più per una seconda nota.",
          "3. **Due letture dell'altezza:** mentre la vocale cambia contano di più le armoniche alte, che la formante in movimento non sposta.", "",
          "**0.4.1**", "",
          "1. **Click un'ottava sotto.** Impulsi allineati a quelli dell'ingresso e fasi nuove per la quota di rumore delle armoniche.",
          "2. **Inviluppo un'ottava sopra.** Otto frame sovrapposti per una voce ricostruita, quattro per tutto il resto.",
          "3. **Lip trill.** Comanda la f0 del tracker, ogni armonica si sposta intera con le proprie bande laterali, e il fondo delle "
          "lacune non conta più le bande laterali.",
          "4. **Vocal fry.** L'alternanza profonda vale dal primo frame, e un'armonica quasi assente non viene più alzata con tutto il "
          "respiro che ha intorno.",
          "5. **Respiro nelle lacune** al livello giusto, tranne dove riporterebbe il pitch vecchio (centro delle lacune sotto 1,5 kHz).",
          "6. **AUTO LEVEL** segue in 0,2 s una voce ricostruita: il volume che perde dipende dalla dinamica.", "",
          "**0.4.0**", "",
          "1. **Armoniche di una voce ricostruite dall'inviluppo** alla loro nuova frequenza (prima: l'armonica m dalla m, "
          "corretta con un guadagno). Auto usa il phase vocoder anche in Vocal e Monophonic.",
          "2. **Ottava delle voci roche.** La griglia scende dove i periodi alternano e risale quando smettono: su un fry di "
          "VocalSet il tracker leggeva il doppio periodo e la griglia restava un'ottava sotto per tutta la nota.",
          "3. **Lip trill.** Ogni armonica porta con sé tutta la propria modulazione, fino a metà spaziatura.", "",
          "**0.3.0**", "",
          "1. **Phase vocoder riscritto** (sinusoidi e residuo, lunghezza d'analisi libera, una voce o più note): vibrato, "
          "fry e trilli guidano le regole che distinguono una voce da un accordo.",
          "2. **Rumore tra le armoniche.** Scendendo di pitch, spostato con l'armonica più vicina finiva sulla successiva: "
          "un'ottava sotto i frame con il pitch giusto passano dal 72 al 77 % dell'ingresso periodico.",
          "3. **Guadagno dei formanti sotto vibrato.** Ciò che il vibrato sparge attorno a un'armonica riceve il guadagno "
          "dell'armonica, non il limite pensato per il rumore.",
          "4. **Ibrido.** PSOLA cede al phase vocoder solo dopo 0,15 s di prove che le note sono più d'una.",
          "5. **Tracce dei formanti.** Una stima serve una sola traccia: con quella vecchia F3 GAIN e F4 GAIN agivano quasi sullo "
          "stesso punto (87 % dell'effetto in comune su 25 file, ora 16 %).", "",
          "**0.2.0**", "",
          "1. **Phase vocoder, rilevatore di transienti.** La soglia di 60 dB si riferisce ora al massimo dell'intero "
          "spettro. Riferita al massimo sopra 1 kHz contava come transienti le oscillazioni della dispersione della "
          "finestra su toni con poca energia alta: le fasi ripartivano e i parziali trasposti si spezzavano.",
          "2. **Phase vocoder, phase locking armonico.** Le fasi delle armoniche seguono quella della fondamentale, così "
          "la forma d'onda del periodo resta quella dell'ingresso (niente phasiness sulle vocali stazionarie).",
          "3. **Tracciamento del pitch probabilistico** (stile pYIN, causale) e **mantenimento del periodo in PSOLA** su "
          "fry e lip trill.",
          "4. **Formanti a ±12 semitoni:** limite di correzione proporzionale allo spostamento; inviluppo sui picchi "
          "armonici per le voci acute.", "",
          "**0.1.1**", "",
          "1. **Phase vocoder.** Inquadratura a fase zero: con vibrato i frame si cancellavano in parte.",
          "2. **YIN.** Verifica dei multipli del periodo (terza armonica dominante sulla voce belt).",
          "3. **Ibrido.** Peso PSOLA all'istante del contenuto e moltiplicato per la quota di grani vocalizzati.", "",
          "## Limiti", "",
          "- Un file per cantante e tecnica, primi 6 s.",
          "- Stimatore NCCF con i suoi errori, quantificati dal pavimento del ricampionamento; su vocal fry e lip trill "
          "anche la quota di frame non trasposti ha un pavimento alto (si veda la colonna del phase vocoder).",
          "- Distanza dell'inviluppo a bande di terzo d'ottava: sui toni lunghi dipende da quante armoniche cadono in ogni "
          "banda.",
          "- Nessun test d'ascolto: le misure non escludono artefatti udibili come attacchi ammorbiditi.", ""]
    OUT.write_text("\n".join(L), encoding="utf-8")
    print(f"wrote {OUT}")


if __name__ == "__main__":
    main()
