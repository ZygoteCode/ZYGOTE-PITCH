# ZYGOTE PITCH — Validazione misurata

Generato il 2026-12-23 01:57 da `Analysis/Python/validate.py` (render con `zpitch_render`, la stessa libreria DSP del plugin) e `Analysis/Python/report.py`. Frequenza di campionamento 48000 Hz. Durata del run: 208.1 s.

Nelle sezioni 1–3 tutti i segnali sono sintetici con verità nota. Il pitch è misurato sull'uscita allineata (latenza rimossa) come **periodicità**: picco dell'autocorrelazione raffinato a multipli crescenti del periodo. Per confronto si riporta anche la frequenza del picco spettrale della fondamentale (FFT di Hann con zero-padding). Gli stimatori sono indipendenti dall'analisi interna del plugin.

La validazione su voce reale (VocalSet) è in `docs/VALIDATION_VOCALSET.md` (sezione 6 della serie).

Per riprodurre:

```powershell
.\scripts\build.ps1
.venv\Scripts\python Analysis\Python\validate.py
.venv\Scripts\python Analysis\Python\report.py
```

## 1. Accuratezza del pitch (matrice della specifica)

Fondamentali 55, 65.406, 82.407, 110, 146.832, 220, 440, 880 e 1760 Hz; trasposizioni ±1, 2, 5, 7, 12 e 24 semitoni (108 casi per configurazione; si escludono solo i target oltre 0.45·fs). Segnale armonico con ampiezze 1/k fino a 9 kHz.

| Configurazione | Casi | Errore max | Errore medio | ≤ 1 cent | ≤ 5 cents | Senza periodicità |
|---|---|---|---|---|---|---|
| Transparent / High Quality / Phase Vocoder | 108 | 0.00 ct | 0.00 ct | 108 | 108 | 0 |
| Vocal / Balanced / Phase Vocoder | 108 | 0.00 ct | 0.00 ct | 108 | 108 | 0 |
| Vocal / Balanced / PSOLA | 108 | 1.53 ct | 0.22 ct | 86 | 98 | 10 |
| Creative / Balanced / Granular | 108 | 3.08 ct | 0.32 ct | 95 | 108 | 0 |
| Vocal / Balanced / Hybrid (Adaptive) | 108 | 1.53 ct | 0.16 ct | 98 | 108 | 0 |

Errore massimo e medio sono calcolati sui casi con periodicità misurabile. "n.p." indica un'uscita senza periodicità vicino al target (per PSOLA sotto la sua gamma: l'ingresso passa non trasposto).

### Transparent / High Quality / Phase Vocoder

Errore in cents (periodicità) per fondamentale (righe) e trasposizione (colonne).

| f0 (Hz) | +1 | -1 | +2 | -2 | +5 | -5 | +7 | -7 | +12 | -12 | +24 | -24 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 55 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 65.406 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 82.407 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 110 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 146.832 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 220 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 440 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 880 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 1760 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |

### Vocal / Balanced / Phase Vocoder

Errore in cents (periodicità) per fondamentale (righe) e trasposizione (colonne).

| f0 (Hz) | +1 | -1 | +2 | -2 | +5 | -5 | +7 | -7 | +12 | -12 | +24 | -24 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 55 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 65.406 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 82.407 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 110 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 146.832 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 220 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 440 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 880 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 1760 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |

### Vocal / Balanced / PSOLA

Errore in cents (periodicità) per fondamentale (righe) e trasposizione (colonne).

| f0 (Hz) | +1 | -1 | +2 | -2 | +5 | -5 | +7 | -7 | +12 | -12 | +24 | -24 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 55 | fuori gamma | fuori gamma | fuori gamma | fuori gamma | fuori gamma | fuori gamma | fuori gamma | fuori gamma | fuori gamma | fuori gamma | fuori gamma | fuori gamma |
| 65.406 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | 0.00 |
| 82.407 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | 0.00 | +0.01 | 0.00 |
| 110 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 |
| 146.832 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 |
| 220 | +0.07 | +0.06 | +0.06 | +0.06 | +0.06 | +0.07 | +0.07 | +0.06 | +0.06 | +0.07 | +0.06 | +0.07 |
| 440 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 |
| 880 | 0.00 | 0.00 | +0.01 | 0.00 | +0.01 | 0.00 | 0.00 | +0.01 | 0.00 | +0.01 | +0.01 | +0.01 |
| 1760 | +1.53 | +1.53 | +1.53 | +1.52 | +1.53 | +1.53 | +1.53 | +1.53 | +1.52 | +1.53 | +1.52 | +1.53 |

### Creative / Balanced / Granular

Errore in cents (periodicità) per fondamentale (righe) e trasposizione (colonne).

| f0 (Hz) | +1 | -1 | +2 | -2 | +5 | -5 | +7 | -7 | +12 | -12 | +24 | -24 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 55 | 0.00 | 0.00 | -0.01 | +0.01 | -0.02 | +0.06 | -0.04 | +0.13 | -0.27 | +0.05 | -0.41 | +0.88 |
| 65.406 | 0.00 | 0.00 | -0.01 | +0.01 | -0.06 | +0.05 | -0.10 | +0.08 | -0.14 | +0.29 | -1.10 | +1.75 |
| 82.407 | 0.00 | 0.00 | -0.01 | +0.01 | -0.07 | +0.12 | -0.05 | +0.06 | -0.04 | +0.08 | -2.29 | +1.34 |
| 110 | 0.00 | 0.00 | -0.01 | +0.01 | -0.10 | +0.09 | -0.21 | +0.29 | -0.27 | +0.55 | -0.40 | +1.64 |
| 146.832 | 0.00 | 0.00 | -0.01 | +0.01 | -0.05 | +0.02 | -0.20 | +0.06 | -0.25 | +0.29 | -0.37 | +1.52 |
| 220 | 0.00 | 0.00 | -0.01 | -0.01 | -0.10 | +0.06 | -0.09 | +0.29 | -0.27 | +0.54 | -0.40 | +1.63 |
| 440 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | +0.01 | -0.11 | -0.04 | -0.07 | +0.15 | -1.29 | +1.62 |
| 880 | 0.00 | 0.00 | -0.02 | +0.01 | 0.00 | +0.01 | -0.11 | +0.23 | -0.07 | +0.15 | -1.29 | +1.63 |
| 1760 | +0.08 | -0.09 | +0.16 | -0.18 | +0.30 | -0.49 | +0.48 | -0.60 | +0.30 | -1.45 | -0.79 | -3.08 |

### Vocal / Balanced / Hybrid (Adaptive)

Errore in cents (periodicità) per fondamentale (righe) e trasposizione (colonne).

| f0 (Hz) | +1 | -1 | +2 | -2 | +5 | -5 | +7 | -7 | +12 | -12 | +24 | -24 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 55 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 65.406 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 82.407 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | 0.00 | 0.00 | 0.00 |
| 110 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | 0.00 | 0.00 |
| 146.832 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | 0.00 | 0.00 |
| 220 | +0.07 | +0.06 | +0.06 | +0.06 | +0.06 | +0.07 | +0.07 | +0.06 | +0.06 | +0.07 | 0.00 | 0.00 |
| 440 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | 0.00 | 0.00 |
| 880 | 0.00 | 0.00 | +0.01 | 0.00 | +0.01 | 0.00 | 0.00 | +0.01 | 0.00 | +0.01 | 0.00 | 0.00 |
| 1760 | +1.53 | +1.53 | +1.53 | +1.52 | +1.53 | +1.53 | +1.53 | +1.53 | +1.52 | +1.53 | 0.00 | 0.00 |

### Lettura

- **Phase vocoder.** Il picco spettrale della fondamentale trasposta resta entro ±0.42 cents e la periodicità entro 0.00 cents in tutte e due le configurazioni, 55 Hz compresi. Fino alla 0.2.0 Balanced non risolveva le armoniche di 55 Hz: errori fino a 6.3 cents e tre casi senza periodicità.
- **PSOLA.** Lavora sopra 60 Hz: più in basso il periodo supera quello massimo dei grani, i frame vengono trattati come non vocalizzati e passano senza trasposizione (righe "fuori gamma"). In Hybrid il peso PSOLA è zero sotto 70 Hz, quindi lì lavora il phase vocoder; dalla 0.4.0 Auto usa il phase vocoder in ogni modalità tranne Creative.
- **Granulare.** Dopo la correzione della fase delle testine (docs/DEVELOPMENT_LOG.md) la periodicità è corretta. A trasposizioni grandi e fondamentali alte il periodo d'uscita è di pochi campioni e l'errore cresce.

## 2. Preservazione dei formanti

Vocale /a/ sintetica (F1–F4 = 730, 1090, 2440, 3400 Hz; modello sorgente-filtro con radiazione) in modalità Transparent, phase vocoder, High Quality. L'errore è l'RMS, tolto lo scarto medio, tra il livello delle armoniche d'uscita e l'inviluppo analitico alle stesse frequenze. Sono valutate solo le armoniche con f e f/r in 300–3500 Hz: oltre F4 la vocale sintetica scende di decine di dB e nessun metodo può ricostruire l'inviluppo senza amplificare ciò che non è segnale.

| f0 | Trasposizione | Con preservazione | Senza preservazione |
|---|---|---|---|
| 110 Hz | -12 st | 0.59 dB | 14.55 dB |
| 110 Hz | -7 st | 0.55 dB | 10.30 dB |
| 110 Hz | -5 st | 0.49 dB | 9.34 dB |
| 110 Hz | -3 st | 0.47 dB | 7.19 dB |
| 110 Hz | +3 st | 0.22 dB | 7.07 dB |
| 110 Hz | +5 st | 0.56 dB | 9.48 dB |
| 110 Hz | +7 st | 0.31 dB | 10.32 dB |
| 110 Hz | +12 st | 0.00 dB | 15.00 dB |
| 150 Hz | -12 st | 0.67 dB | 14.82 dB |
| 150 Hz | -7 st | 0.80 dB | 10.53 dB |
| 150 Hz | -5 st | 0.75 dB | 9.37 dB |
| 150 Hz | -3 st | 0.52 dB | 7.16 dB |
| 150 Hz | +3 st | 0.53 dB | 7.42 dB |
| 150 Hz | +5 st | 0.65 dB | 9.04 dB |
| 150 Hz | +7 st | 0.55 dB | 10.34 dB |
| 150 Hz | +12 st | 0.01 dB | 14.27 dB |
| 220 Hz | -12 st | 1.56 dB | 14.99 dB |
| 220 Hz | -7 st | 1.90 dB | 10.10 dB |
| 220 Hz | -5 st | 0.91 dB | 9.33 dB |
| 220 Hz | -3 st | 1.67 dB | 7.73 dB |
| 220 Hz | +3 st | 1.26 dB | 7.43 dB |
| 220 Hz | +5 st | 0.97 dB | 9.24 dB |
| 220 Hz | +7 st | 0.71 dB | 10.59 dB |
| 220 Hz | +12 st | 0.00 dB | 13.23 dB |

Fino a ±7 semitoni la preservazione riduce l'errore di 4.6–33.2 volte (0.2–1.9 dB contro 7.1–10.6 dB). A ±12 semitoni resta di 0.0–1.6 dB: l'inviluppo stimato ha una risoluzione limitata, legata alla spaziatura armonica (F1 e F2 di /a/ distano 360 Hz), e le parziali d'uscita campionano regioni dell'inviluppo che la stima ricostruisce solo in parte.

## 3. Integrità

| Prova | Risultato |
|---|---|
| Null test (Transparent, impostazioni neutre, uscita allineata) | errore massimo 0 |
| Allineamento (impulso con elaborazione attiva) | scarto del picco 0 campioni |
| Invarianza ai blocchi Vocal +5 Hybrid (blocchi da 512 contro casuali 1–2048) | differenza massima 0 |
| Invarianza ai blocchi Polyphonic -7 PV (blocchi da 512 contro casuali 1–2048) | differenza massima 0 |
| Invarianza ai blocchi Creative +3 Granular (blocchi da 512 contro casuali 1–2048) | differenza massima 0 |

Latenza dichiarata a 48 kHz:

| Motore / profilo | Campioni | ms |
|---|---|---|
| Phase Vocoder / Eco | 2047 | 42.6 |
| Phase Vocoder / Low Latency | 511 | 10.6 |
| Phase Vocoder / Balanced | 2047 | 42.6 |
| Phase Vocoder / High Quality | 4095 | 85.3 |
| Phase Vocoder / Ultra | 4095 | 85.3 |
| Phase Vocoder / Offline Master | 8191 | 170.6 |
| PSOLA / Balanced | 3944 | 82.2 |
| Granular / Balanced | 600 | 12.5 |
| Hybrid / Balanced | 3944 | 82.2 |

## 4. Costo CPU

`zpitch_perf --cycles`: stereo, +5 semitoni, preservazione attiva, blocchi da 512, build Release. Cicli di processore spesi dal thread, 0.4.1 divisi per 0.3.0, le due versioni a turni, il valore più basso di due giri: non dipendono da ciò che gira accanto. Editor chiuso (i monitor si calcolano solo quando l'editor li legge). Sotto 1 la 0.4.1 costa meno. La 0.5.0 non è stata rimisurata.

| Profilo, 48 kHz | Phase vocoder | Hybrid | PSOLA | Granular |
|---|---|---|---|---|
| Low Latency | 0.83 | 0.87 | 0.69 | 0.61 |
| Eco | 0.72 | 0.75 | 0.64 | 0.66 |
| Balanced | 0.95 | 0.91 | 0.63 | 0.61 |
| High Quality | 0.83 | 0.87 | 0.64 | 0.62 |
| Ultra | 0.76 | 0.80 | 0.65 | 0.61 |
| Offline Master | 0.73 | 0.74 | 0.64 | 0.59 |

Configurazione più vicina a 1: 0.93 a 44.1 kHz, 0.95 a 48 kHz, 0.81 a 96 kHz.

## 5. Accordi, strumenti, attacchi, fase, volume

`Analysis/Python/material_eval.py`: stessi segnali, criteri e tolleranze per tutte le versioni, fissati prima di cambiare il motore. Media e, tra parentesi, minimo e massimo dei casi.

**Accordi** (5 accordi stazionari × ±5 e ±12 semitoni): energia lontana più di 10 cents dai parziali attesi, rispetto ai parziali. Più è bassa, più l'accordo è pulito.

| Misura | 0.3.0 | 0.4.1 | 0.5.0 |
|---|---|---|---|
| Vocal / Balanced (predefinita) | -42.8 dB [-53.3 … -22.3] | -42.8 dB [-53.3 … -22.3] | -42.8 dB [-53.3 … -22.3] |
| Polyphonic / Balanced | -44.0 dB [-54.0 … -22.7] | -44.0 dB [-54.0 … -22.7] | -44.0 dB [-54.0 … -22.7] |
| Polyphonic / High Quality | -49.7 dB [-63.7 … -22.8] | -49.7 dB [-63.7 … -22.8] | -49.7 dB [-63.7 … -22.8] |

**Strumenti sintetici** (archi con vibrati indipendenti, accordi di pianoforte, arpeggio pizzicato): distanza log-spettrale dallo stesso brano sintetizzato già trasposto.

| Misura | 0.3.0 | 0.4.1 | 0.5.0 |
|---|---|---|---|
| Polyphonic / Balanced | 3.46 dB [2.39 … 4.31] | 3.46 dB [2.40 … 4.31] | 3.46 dB [2.40 … 4.31] |
| Polyphonic / High Quality | 3.19 dB [2.12 … 4.08] | 3.19 dB [2.12 … 4.08] | 3.19 dB [2.12 … 4.08] |

**Attacchi** (colpi di batteria sintetici, da soli e su un accordo tenuto; attacco d'ingresso 2 ms).

| Misura | 0.3.0 | 0.4.1 | 0.5.0 |
|---|---|---|---|
| Polyphonic / Balanced, tempo d'attacco | 3.0 ms [2.0 … 4.0] | 3.0 ms [2.0 … 4.0] | 3.0 ms [2.0 … 4.0] |
| Polyphonic / Balanced, pre-eco | -85 dB [-86 … -84] | -85 dB [-86 … -84] | -85 dB [-86 … -84] |
| Polyphonic / High Quality, tempo d'attacco | 3.0 ms [2.0 … 4.0] | 3.0 ms [2.0 … 4.0] | 3.0 ms [2.0 … 4.0] |
| Polyphonic / High Quality, pre-eco | -97 dB [-100 … -93] | -97 dB [-100 … -93] | -97 dB [-100 … -93] |
| Transient Preserve / Balanced, tempo d'attacco | 2.0 ms [2.0 … 2.0] | 2.0 ms [2.0 … 2.0] | 2.0 ms [2.0 … 2.0] |
| Transient Preserve / Balanced, pre-eco | -85 dB [-86 … -84] | -85 dB [-86 … -84] | -85 dB [-86 … -84] |
| Transient Preserve / High Quality, tempo d'attacco | 2.0 ms [2.0 … 2.0] | 2.0 ms [2.0 … 2.0] | 2.0 ms [2.0 … 2.0] |
| Transient Preserve / High Quality, pre-eco | -96 dB [-100 … -93] | -97 dB [-100 … -93] | -97 dB [-100 … -93] |

**Relazioni di fase tra le armoniche** (0° = stessa forma d'onda; a caso 90°). La vocale sintetica è stazionaria e con vibrato ±50 cents; il canto registrato è VocalSet (dritto e vibrato, −5, +5, +12 semitoni).

| Misura | 0.3.0 | 0.4.1 | 0.5.0 |
|---|---|---|---|
| Phase vocoder Balanced, sintetica | 1.3° [0.0 … 4.3] | 1.3° [0.0 … 4.3] | 1.3° [0.0 … 4.3] |
| Phase vocoder Balanced, canto registrato | 3.2° [0.9 … 7.7] | 3.2° [0.9 … 7.9] | 3.2° [0.9 … 7.9] |
| Phase vocoder High Quality, sintetica | 1.3° [0.0 … 4.3] | 1.3° [0.0 … 4.3] | 1.3° [0.0 … 4.3] |
| Phase vocoder High Quality, canto registrato | 3.1° [0.9 … 7.7] | 3.1° [0.9 … 7.9] | 3.1° [0.9 … 7.9] |
| PSOLA, canto registrato | 3.3° [0.9 … 12.1] | 3.3° [0.9 … 12.1] | 3.3° [0.9 … 12.1] |

**Low Latency con motore Auto** (vocale /a/ a 110, 150 e 220 Hz).

| Misura | 0.3.0 | 0.4.1 | 0.5.0 |
|---|---|---|---|
| Latenza | 511 campioni [511 … 511] | 511 campioni [511 … 511] | 511 campioni [511 … 511] |
| Errore dei formanti | 2.5 dB [1.8 … 4.8] | 0.6 dB [0.0 … 1.6] | 0.6 dB [0.0 … 1.6] |
| Errore di forma | 0.3° [0.0 … 1.1] | 0.3° [0.1 … 1.1] | 0.3° [0.1 … 1.1] |

**Volume** su canto registrato: differenza di loudness integrata (ITU-R BS.1770) tra uscita e ingresso, con AUTO LEVEL acceso, come nelle istanze nuove.

| Misura | 0.3.0 | 0.4.1 | 0.5.0 |
|---|---|---|---|
| Auto (predefinita), -12 st | 0.0 LU [-0.1 … 0.2] | -0.0 LU [-0.2 … 0.0] | -0.0 LU [-0.2 … 0.1] |
| Auto (predefinita), -5 st | 0.0 LU [-0.2 … 0.3] | -0.0 LU [-0.1 … 0.2] | -0.0 LU [-0.1 … 0.2] |
| Auto (predefinita), +5 st | 0.0 LU [-0.3 … 0.4] | -0.0 LU [-0.3 … 0.2] | -0.0 LU [-0.3 … 0.2] |
| Auto (predefinita), +12 st | -0.1 LU [-0.8 … 0.8] | -0.0 LU [-0.3 … 0.5] | -0.0 LU [-0.3 … 0.5] |
| Phase vocoder, High Quality, -12 st | -0.1 LU [-0.6 … 0.1] | -0.0 LU [-0.1 … 0.0] | -0.0 LU [-0.1 … 0.1] |
| Phase vocoder, High Quality, -5 st | -0.1 LU [-0.6 … 0.1] | -0.0 LU [-0.1 … 0.2] | -0.0 LU [-0.1 … 0.2] |
| Phase vocoder, High Quality, +5 st | -0.1 LU [-0.6 … 0.1] | -0.0 LU [-0.3 … 0.2] | -0.0 LU [-0.3 … 0.2] |
| Phase vocoder, High Quality, +12 st | -0.1 LU [-0.3 … 0.5] | 0.0 LU [-0.3 … 0.5] | 0.0 LU [-0.3 … 0.5] |

## 6. Voce: inviluppo, fase, respiro, voci roche

`Analysis/Python/voice_eval.py`, criteri e tolleranze fissati sulla 0.3.0. Ogni segnale è letto lungo la propria traccia di pitch (NCCF, indipendente dal plugin), così il vibrato non sfuma lo spettro. Mediane.

- **env_dynamic / env_static:** livello di ogni armonica d'uscita contro l'inviluppo di riferimento (dB): frame per frame e mediato nel tempo. Riferimento: il tratto vero (sintetiche) o la linea per le armoniche d'ingresso (registrazioni).
- **noise:** ciò che sta a metà tra le armoniche contro il riferimento alla stessa frequenza (dB, 0 = respiro conservato).
- **phase:** fase delle armoniche contro la voce ideale, dopo il miglior spostamento nel tempo (gradi).
- **octave:** livello della seconda serie (periodi alternati) contro la prima, uscita contro ingresso o ideale (dB).

**Voci sintetiche** (7 voci 100–600 Hz, vocali che cambiano, vibrato, glissando, respiro): l'ideale è la stessa voce alla nuova altezza.

| Configurazione | Shift | env_dynamic 0.3.0 → 0.4.1 → 0.5.0 | noise 0.3.0 → 0.4.1 → 0.5.0 | phase 0.3.0 → 0.4.1 → 0.5.0 |
|---|---|---|---|---|
| Auto (predefinita) | -12 st | 4.04 → 1.92 → 1.44 | 10.5 → -0.1 → -0.4 | 20.1 → 8.5 → 8.5 |
| Auto (predefinita) | -5 st | 3.13 → 1.62 → 1.62 | 5.5 → -1.5 → -1.8 | 13.8 → 9.5 → 9.5 |
| Auto (predefinita) | +5 st | 2.65 → 1.98 → 1.98 | -0.4 → 0.2 → 0.1 | 6.2 → 3.6 → 3.6 |
| Auto (predefinita) | +12 st | 0.34 → 0.34 → 0.33 | -6.3 → 0.3 → 0.4 | 1.2 → 1.2 → 1.2 |
| Phase vocoder, High Quality | -12 st | 29.79 → 1.92 → 1.44 | -7.0 → -0.1 → -0.6 | 43.8 → 8.5 → 8.5 |
| Phase vocoder, High Quality | -5 st | 6.87 → 1.62 → 1.62 | -8.9 → -1.4 → -1.8 | 40.1 → 9.5 → 9.5 |
| Phase vocoder, High Quality | +5 st | 2.33 → 1.98 → 1.98 | -8.1 → 0.3 → 0.1 | 27.9 → 3.6 → 3.6 |
| Phase vocoder, High Quality | +12 st | 3.17 → 0.34 → 0.33 | -17.0 → 0.3 → 0.4 | 24.8 → 1.2 → 1.2 |
| PSOLA | -12 st | 4.04 → 4.04 → 4.04 | 10.5 → 10.5 → 10.5 | 20.1 → 20.1 → 20.1 |
| PSOLA | -5 st | 3.13 → 3.13 → 3.13 | 5.5 → 5.5 → 5.5 | 13.8 → 13.8 → 13.8 |
| PSOLA | +5 st | 2.65 → 2.65 → 2.65 | -0.4 → -0.4 → -0.4 | 6.2 → 6.2 → 6.2 |
| PSOLA | +12 st | 0.34 → 0.34 → 0.34 | -6.3 → -6.3 → -6.3 | 1.2 → 1.2 → 1.2 |

**Voci roche sintetiche** (ogni secondo impulso più debole e spostato, da una traccia a mezza ottava sotto).

| Configurazione | Shift | octave 0.3.0 → 0.4.1 → 0.5.0 | env_dynamic 0.3.0 → 0.4.1 → 0.5.0 |
|---|---|---|---|
| Auto (predefinita) | -12 st | 5.5 → 0.5 → 0.5 | 8.70 → 2.70 → 2.70 |
| Auto (predefinita) | -5 st | 5.2 → 0.9 → 0.9 | 4.71 → 1.08 → 1.08 |
| Auto (predefinita) | +5 st | 5.1 → 1.0 → 1.0 | 3.05 → 0.89 → 0.89 |
| Auto (predefinita) | +12 st | 6.9 → 1.1 → 1.1 | 3.95 → 0.93 → 0.93 |
| Phase vocoder, High Quality | -12 st | 0.8 → 0.5 → 0.5 | 22.50 → 2.71 → 2.71 |
| Phase vocoder, High Quality | -5 st | 0.9 → 0.9 → 0.9 | 4.94 → 1.08 → 1.08 |
| Phase vocoder, High Quality | +5 st | 2.0 → 1.0 → 1.0 | 2.24 → 0.89 → 0.89 |
| Phase vocoder, High Quality | +12 st | 1.5 → 1.1 → 1.1 | 3.04 → 0.93 → 0.93 |
| PSOLA | -12 st | 7.1 → 7.1 → 7.1 | 5.49 → 5.49 → 5.49 |
| PSOLA | -5 st | 7.1 → 7.1 → 7.1 | 5.26 → 5.26 → 5.26 |
| PSOLA | +5 st | 6.2 → 6.2 → 6.2 | 3.16 → 3.16 → 3.16 |
| PSOLA | +12 st | 9.1 → 9.1 → 9.1 | 4.41 → 4.41 → 4.41 |

**Canto registrato** (VocalSet, 200 file).

| Configurazione | Shift | env_dynamic 0.3.0 → 0.4.1 → 0.5.0 | env_static 0.3.0 → 0.4.1 → 0.5.0 | noise 0.3.0 → 0.4.1 → 0.5.0 |
|---|---|---|---|---|
| Auto (predefinita) | -12 st | 4.42 → 2.63 → 2.43 | 1.26 → 0.79 → 0.75 | 8.6 → 3.4 → 3.1 |
| Auto (predefinita) | -5 st | 3.94 → 2.55 → 2.40 | 1.27 → 0.74 → 0.75 | 4.9 → -0.5 → -0.7 |
| Auto (predefinita) | +5 st | 3.28 → 2.21 → 2.05 | 1.10 → 0.54 → 0.52 | -1.7 → -1.2 → -1.3 |
| Auto (predefinita) | +12 st | 1.64 → 1.86 → 1.60 | 0.18 → 0.25 → 0.20 | -6.1 → -0.7 → -0.7 |
| Phase vocoder, High Quality | -12 st | 8.12 → 2.68 → 2.41 | 4.08 → 0.80 → 0.76 | 11.3 → 3.3 → 3.0 |
| Phase vocoder, High Quality | -5 st | 6.81 → 2.58 → 2.37 | 3.23 → 0.75 → 0.74 | 4.1 → -0.5 → -0.7 |
| Phase vocoder, High Quality | +5 st | 5.54 → 2.20 → 2.05 | 2.51 → 0.54 → 0.53 | -10.6 → -1.3 → -1.3 |
| Phase vocoder, High Quality | +12 st | 5.96 → 1.86 → 1.59 | 2.66 → 0.25 → 0.19 | -23.7 → -0.7 → -0.8 |
| PSOLA | -12 st | 4.35 → 4.35 → 4.35 | 1.25 → 1.25 → 1.25 | 8.5 → 8.5 → 8.5 |
| PSOLA | -5 st | 3.92 → 3.92 → 3.92 | 1.29 → 1.29 → 1.29 | 4.9 → 4.9 → 4.9 |
| PSOLA | +5 st | 3.24 → 3.24 → 3.24 | 1.10 → 1.10 → 1.10 | -1.7 → -1.7 → -1.7 |
| PSOLA | +12 st | 1.52 → 1.52 → 1.52 | 0.14 → 0.14 → 0.14 | -6.0 → -6.0 → -6.0 |

**Parlato roco** (PTDB-TUG, parlanti di sviluppo; frame in cui tutte le armoniche dispari dell'ottava bassa stanno sotto le pari). Pavimento della misura: 2.0 dB tra due istanti a 10 ms, 3.7 a 20 ms.

| Configurazione | Shift | octave 0.3.0 → 0.4.1 → 0.5.0 |
|---|---|---|
| Auto (predefinita) | -12 st | 7.78 → 5.63 → 5.63 |
| Auto (predefinita) | -5 st | 4.98 → 3.58 → 3.48 |
| Auto (predefinita) | +5 st | 3.91 → 2.88 → 2.90 |
| Auto (predefinita) | +12 st | 5.07 → 4.47 → 4.38 |
| Phase vocoder, High Quality | -12 st | 7.76 → 5.38 → 5.57 |
| Phase vocoder, High Quality | -5 st | 3.06 → 3.58 → 3.55 |
| Phase vocoder, High Quality | +5 st | 6.96 → 2.93 → 2.98 |
| Phase vocoder, High Quality | +12 st | 18.27 → 4.68 → 4.57 |
| PSOLA | -12 st | 7.37 → 7.37 → 7.37 |
| PSOLA | -5 st | 5.32 → 5.32 → 5.32 |
| PSOLA | +5 st | 4.15 → 4.15 → 4.15 |
| PSOLA | +12 st | 4.49 → 4.49 → 4.49 |

## 7. Tracciamento del pitch sul parlato

PTDB-TUG (Pirker, Wohlmayr, Petrik, Pernkopf, Interspeech 2011; ODbL 1.0, non incluso): 4718 frasi di 20 parlanti con la f0 di un laringografo. Il tracker è stato messo a punto su F01–F05 e M01–M05; gli altri dieci parlanti servono solo al giudizio. Ottave: frame vocalizzati in entrambi con errore oltre 600 cents. Il tracker non cambia dalla 0.3.0.

| Gruppo | Ottave 0.2.0 → 0.3.0 | di cui verso il basso | verso l'alto | Riconosciuto | Falsi allarmi |
|---|---|---|---|---|---|
| Sviluppo | 1.41 → 0.80 % | 0.95 → 0.22 % | 0.46 → 0.58 % | 82.9 → 83.3 % | 3.4 → 3.4 % |
| – donne | 2.34 → 1.39 % | 1.55 → 0.34 % | 0.79 → 1.05 % | 89.3 → 89.8 % | 5.4 → 5.5 % |
| – uomini | 0.37 → 0.14 % | 0.27 → 0.09 % | 0.10 → 0.05 % | 76.8 → 77.2 % | 1.2 → 1.2 % |
| Mai usati | 3.16 → 2.63 % | 1.64 → 0.47 % | 1.52 → 2.16 % | 84.5 → 85.1 % | 2.6 → 2.7 % |
| – donne | 4.98 → 4.54 % | 2.29 → 0.66 % | 2.69 → 3.88 % | 88.8 → 89.3 % | 3.7 → 3.8 % |
| – uomini | 1.05 → 0.42 % | 0.88 → 0.25 % | 0.17 → 0.17 % | 80.0 → 80.6 % | 1.5 → 1.6 % |

Gli errori verso il basso scendono di 3.1–4.5 volte; quelli verso l'alto aumentano, perché nel dubbio vince più spesso il periodo breve. Sono quasi tutti in poche voci roche (F06, F08, F10): le corde vocali alternano i periodi e il laringografo legge metà frequenza, mentre nell'audio, nel 60 % di quei frame, il periodo più breve è almeno altrettanto regolare.

## 8. Vocali che cambiano, rombo sotto la voce, nota fissa

`Analysis/Python/vowel_eval.py` (`docs/MEASUREMENT_PROTOCOL.md`, 9). Un buco è un istante in cui una banda dista più di 8 dB dalla propria mediana su ±200 ms, contro l'ideale (sintetiche) o l'ingresso (registrazioni).

| Buchi | 0.3.0 | 0.4.1 | 0.5.0 |
|---|---|---|---|
| 144 voci sintetiche, vocali che cambiano, -12 st | 2290 ms in 61 su 144 | 4540 ms in 62 su 144 | 1850 ms in 40 su 144 |
| 144 voci sintetiche, vocali che cambiano, -5 st | 3000 ms in 68 su 144 | 2560 ms in 68 su 144 | 2150 ms in 55 su 144 |
| VocalSet, vocali e, i, o, u, −12 st | 5450 ms in 45 su 150 | 4750 ms in 55 su 150 | 1880 ms in 27 su 150 |
| VocalSet, voce soffiata su i, u, −12 st | 1340 ms in 23 su 80 | 1240 ms in 25 su 80 | 620 ms in 15 su 80 |

Voce con un disturbo grave, un'ottava sotto: quota del tempo in cui la banda alta (2.6–4.6 kHz) dista più di 8 dB dall'ideale. Il livello è contro l'armonica più forte.

| Disturbo | 0.3.0 | 0.4.1 | 0.5.0 |
|---|---|---|---|
| nessuno | 8 % | 2 % | 0 % |
| rumore 25–90 Hz, −12 dB | 7 % | 4 % | 0 % |
| rumore 25–90 Hz, −6 dB | 25 % | 37 % | 1 % |
| tono a 45 Hz, −10 dB | 15 % | 31 % | 0 % |
| ronzio 50/100/150 Hz, −10 dB | 30 % | 39 % | 2 % |
| ronzio, −20 dB | 7 % | 2 % | 0 % |

**Nota fissa** (0.5.0). Diciotto voci sintetiche con vibrato (±60 e ±110 cents) o scale, tenute su una nota; l'ideale è lo stesso tratto su un'altezza costante. Mediane.

| Motore | Scarto dalla nota (RMS) | Entro 10 cents | Livelli delle armoniche | Rumore contro l'ideale |
|---|---|---|---|---|
| Ideale | 0.3 cents | 100 % | 0.2 dB | +0.0 dB |
| Balanced | 1.3 cents | 100 % | 2.0 dB | -0.9 dB |
| Low Latency | 2.6 cents | 100 % | 1.9 dB | -1.0 dB |
| PSOLA | 1.1 cents | 100 % | 3.1 dB | +5.9 dB |
| Hybrid | 1.0 cents | 100 % | 3.2 dB | +5.4 dB |
| Granular | 21.0 cents | 35 % | 13.3 dB | +19.6 dB |

Il granulare sposta le formanti con l'altezza: i suoi livelli distano dal tratto per scelta.

Registrazioni (canto VocalSet, parlato PTDB-TUG), note a −7, 0 e +5 semitoni dall'altezza media di chi canta o parla:

| Materiale, configurazione | Entro 25 cents | Colpi | Picco contro l'ingresso, al massimo |
|---|---|---|---|
| canto, Balanced, -7 st | 99.8 % | 152 | 1.45 |
| canto, Low Latency, -7 st | 99.9 % | 100 | 1.46 |
| canto, Balanced, +0 st | 99.8 % | 0 | 1.18 |
| canto, Low Latency, +0 st | 99.9 % | 0 | 1.21 |
| canto, PSOLA, +0 st | 99.9 % | 0 | 1.00 |
| canto, Hybrid, +0 st | 99.9 % | 0 | 1.00 |
| canto, Granular, +0 st | 98.4 % | 0 | 1.00 |
| canto, formanti libere, +0 st | 99.7 % | 0 | 1.05 |
| canto, Balanced, +5 st | 99.8 % | 0 | 1.07 |
| canto, Low Latency, +5 st | 99.8 % | 0 | 1.08 |
| canto, tasti MIDI con glide | – | 0 | 1.19 |
| canto, senza nota fissa, -7 st | – | 0 | 1.57 |
| parlato, Balanced, -7 st | 97.3 % | 0 | 1.14 |
| parlato, Low Latency, -7 st | 98.7 % | 0 | 1.23 |
| parlato, Balanced, +0 st | 97.6 % | 0 | 0.99 |
| parlato, Low Latency, +0 st | 96.5 % | 0 | 1.01 |
| parlato, PSOLA, +0 st | 99.2 % | 7 | 1.00 |
| parlato, Hybrid, +0 st | 98.9 % | 0 | 0.97 |
| parlato, Granular, +0 st | 88.5 % | 14 | 1.00 |
| parlato, formanti libere, +0 st | 95.9 % | 0 | 1.01 |
| parlato, Balanced, +5 st | 95.6 % | 0 | 1.00 |
| parlato, Low Latency, +5 st | 98.5 % | 1 | 1.00 |
| parlato, tasti MIDI con glide | – | 0 | 1.00 |
| parlato, senza nota fissa, -7 st | – | 0 | 1.60 |

I colpi del canto a −7 st vengono, tranne uno, da una sola registrazione belt tenuta su 110 Hz: distano sempre periodi interi della nota. Sono gli impulsi di una voce grave, che il contatore prende per colpi quando tra l'uno e l'altro c'è silenzio.

## 9. Pagina VOICE (0.6.0)

Spenta, l'uscita è quella della 0.5.0 bit per bit (308 render): le sezioni 1–8 valgono anche per la 0.6.0. Metodo nel protocollo di misura, sezione 10.

### Modello della voce, quattro cantanti mai sentiti

Errore sistematico a metà tra le armoniche (dB), voci acute ricavate da note gravi:

| Materiale, altezza | | Tutto | sotto 1 kHz | 1–2 kHz | 2–5 kHz | nuova fondamentale |
|---|---|---|---|---|---|---|
| canzoni, 200–300 Hz | 0.5.0 | 2.17 | 2.55 | 2.86 | 1.70 | 4.8 |
| canzoni, 200–300 Hz | voce generale | 2.11 | 2.63 | 2.48 | 1.77 | 6.7 |
| canzoni, 200–300 Hz | impronta | 2.04 | 2.28 | 2.69 | 1.64 | 5.0 |
| canzoni, 300–420 Hz | 0.5.0 | 2.89 | 3.31 | 2.67 | 2.87 | 5.2 |
| canzoni, 300–420 Hz | voce generale | 2.75 | 2.54 | 2.47 | 2.88 | 5.3 |
| canzoni, 300–420 Hz | impronta | 2.52 | 2.41 | 2.89 | 2.41 | 4.8 |
| canzoni, 420–560 Hz | 0.5.0 | 4.10 | 4.20 | 2.75 | 4.69 | 12.6 |
| canzoni, 420–560 Hz | voce generale | 3.97 | 4.88 | 2.08 | 4.61 | 8.0 |
| canzoni, 420–560 Hz | impronta | 2.85 | 4.38 | 2.18 | 2.91 | 7.7 |
| vocali, 200–300 Hz | 0.5.0 | 3.06 | 5.54 | 2.64 | 1.71 | 6.4 |
| vocali, 200–300 Hz | voce generale | 2.65 | 4.25 | 2.04 | 2.06 | 6.3 |
| vocali, 200–300 Hz | impronta | 2.75 | 4.41 | 2.08 | 2.15 | 5.8 |
| vocali, 300–420 Hz | 0.5.0 | 3.18 | 6.22 | 2.97 | 2.40 | 8.6 |
| vocali, 300–420 Hz | voce generale | 2.83 | 4.90 | 2.72 | 2.36 | 8.6 |
| vocali, 300–420 Hz | impronta | 2.79 | 5.21 | 2.48 | 2.26 | 7.5 |
| vocali, 420–560 Hz | 0.5.0 | 4.34 | 7.37 | 3.82 | 4.12 | 15.2 |
| vocali, 420–560 Hz | voce generale | 3.95 | 7.19 | 3.01 | 3.90 | 9.0 |
| vocali, 420–560 Hz | impronta | 3.39 | 5.56 | 2.57 | 3.49 | 9.2 |

### VOICE PRINT nel plug-in, un'ottava sotto

Registrazioni di due cantanti mai sentiti dal modello (24 brani, 48 voci). Tra parentesi l'errore dei singoli istanti, che contiene stanza e fiato.

| Voce a | | Nuova fondamentale: errore (media) | Nuove armoniche, 250 Hz – 5 kHz |
|---|---|---|---|
| 180–300 Hz | 0.5.0 | 7.2 dB (-3.9) | 3.90 dB (5.4) |
| 180–300 Hz | voce generale | 5.2 dB (+2.3) | 3.91 dB (5.2) |
| 180–300 Hz | impronta | 4.4 dB (+2.0) | 3.69 dB (5.1) |
| 300–420 Hz | 0.5.0 | 9.1 dB (+2.7) | 5.30 dB (7.0) |
| 300–420 Hz | voce generale | 9.9 dB (+6.5) | 4.82 dB (6.6) |
| 300–420 Hz | impronta | 7.2 dB (+2.5) | 4.41 dB (6.2) |
| 420–700 Hz | 0.5.0 | 12.7 dB (-8.3) | 6.90 dB (9.1) |
| 420–700 Hz | voce generale | 6.0 dB (-1.4) | 6.17 dB (8.4) |
| 420–700 Hz | impronta | 5.2 dB (-1.8) | 4.99 dB (7.7) |

### BREATH PULSE

Indice del battito del fiato (0 = fruscio fermo), mediana su 80 registrazioni:

| Voci a | 3–6 kHz | 6–10 kHz |
|---|---|---|
| 100–160 Hz, per natura | 0.39 | 0.55 |
| 160–230 Hz, per natura | 0.22 | 0.42 |
| 230–320 Hz, per natura | 0.21 | 0.31 |
| 320–420 Hz, per natura | 0.19 | 0.17 |
| 420–560 Hz, per natura | 0.08 | 0.06 |

| Trasposizione, da | 3–6 kHz: spento → acceso (voci vere lì) | 6–10 kHz |
|---|---|---|
| −12 st, 160–230 Hz | 0.45 → 0.45 | 0.57 → 0.57 |
| −12 st, 230–320 Hz | 0.40 → 0.40 (0.39) | 0.49 → 0.49 (0.55) |
| −12 st, 320–420 Hz | 0.37 → 0.37 (0.22) | 0.40 → 0.40 (0.42) |
| −5 st, 160–230 Hz | 0.17 → 0.29 (0.39) | 0.37 → 0.45 (0.55) |
| −5 st, 230–320 Hz | 0.09 → 0.18 (0.22) | 0.16 → 0.29 (0.42) |
| −5 st, 320–420 Hz | 0.06 → 0.12 (0.21) | 0.14 → 0.22 (0.31) |
| +5 st, 160–230 Hz | 0.01 → 0.13 (0.21) | 0.09 → 0.23 (0.31) |
| +5 st, 230–320 Hz | 0.02 → 0.08 (0.19) | 0.03 → 0.14 (0.17) |
| +5 st, 320–420 Hz | 0.01 → 0.09 (0.08) | 0.01 → 0.06 (0.06) |
| +12 st, 160–230 Hz | 0.01 → 0.08 (0.19) | 0.02 → 0.13 (0.17) |
| +12 st, 230–320 Hz | −0.00 → 0.05 (0.08) | 0.01 → 0.07 (0.06) |
| +12 st, 320–420 Hz | 0.03 → 0.04 | −0.01 → −0.01 |

Voci sintetiche con un battito noto (test automatici): a −5 semitoni 0.00 spento, 0.40 acceso, 0.44 l'ideale; a +5 semitoni 0.02, 0.28, 0.29.

### Tutto il resto, con le manopole accese

34 registrazioni (canto e parlato):

| | | Frame giusti | Altezza sbagliata | Cents | Colpi | Fiato contro l'ingresso |
|---|---|---|---|---|---|---|
| −12 st | spento | 6689 | 71 | 2.6 | 0 | +3.5 dB |
| −12 st | VOICE PRINT | 6803 | 74 | 2.7 | 0 | +3.5 dB |
| −12 st | BREATH PULSE | 6689 | 71 | 2.6 | 0 | +3.5 dB |
| −12 st | tutte e due | 6803 | 74 | 2.7 | 0 | +3.5 dB |
| −5 st | spento | 8233 | 40 | 2.5 | 1 | −0.2 dB |
| −5 st | VOICE PRINT | 8301 | 46 | 2.9 | 1 | −0.2 dB |
| −5 st | BREATH PULSE | 8244 | 43 | 2.5 | 1 | −0.1 dB |
| −5 st | tutte e due | 8306 | 49 | 2.9 | 1 | −0.0 dB |
| +5 st | spento | 9093 | 71 | 3.4 | 0 | −1.2 dB |
| +5 st | VOICE PRINT | 9097 | 75 | 4.4 | 0 | −1.0 dB |
| +5 st | BREATH PULSE | 9051 | 61 | 3.4 | 0 | −0.5 dB |
| +5 st | tutte e due | 9061 | 67 | 4.2 | 0 | −0.4 dB |
| +12 st | spento | 8816 | 155 | 5.4 | 0 | −1.2 dB |
| +12 st | VOICE PRINT | 8816 | 154 | 5.4 | 0 | −1.2 dB |
| +12 st | BREATH PULSE | 8762 | 151 | 5.3 | 0 | −1.1 dB |
| +12 st | tutte e due | 8760 | 157 | 5.4 | 0 | −1.1 dB |

Con VOICE PRINT l'altezza letta oscilla mezzo cent o uno in più. Non è un difetto: su 15 voci sintetiche con vibrato la trasposizione ideale si legge a 3.1 e 3.9 cents (−5 e +5 semitoni), la 0.5.0 a 2.0, con
l'impronta a 2.2 e 2.7. Le armoniche seguono di più le formanti che attraversano, come in una voce vera.

Le altre suite con tutte e due accese e la voce generale (`voice_eval.py`, mediane a −12 / −5 / +5 / +12): inviluppo delle voci sintetiche 1.4 / 1.6 / 2.0 / 0.3 → 1.6 / 1.7 / 1.4 / 0.3 dB, fiato contro l'ideale
−0.4 / −1.8 / +0.1 / +0.4 → +1.0 / −1.7 / +2.0 / +0.2 dB, voci roche invariate entro 0.1 dB, parlato roco entro 0.4 dB (39 frasi).

Buchi della banda alta (sezione 8) con tutte e due: voci sintetiche 1850 → 1730 ms a −12 e 2150 → 2040 a −5; canto registrato 1880 → 1630 ms; registrazioni soffiate 620 → 240 ms.

### TASTE

Ottanta ascoltatori simulati (test automatici), trecento nella prova di progetto: dopo otto risposte la distanza mediana dalla regolazione preferita scende da 1.7 a 0.7 passi appena
udibili, nel decimo peggiore da 2.7 a 1.5. Con coppie a caso si ferma a 1.05.

## 10. Limiti di questa validazione

- Le sezioni 1–3 usano segnali sintetici; quelle su registrazioni (fase e volume in 5, voce in 6, tracciamento in 7) dataset non inclusi nel repository. Nessun test d'ascolto è stato svolto.
- Le misure non sostituiscono un giudizio percettivo: un errore basso di pitch o di inviluppo non esclude artefatti udibili (phasiness, attacchi ammorbiditi).
- Il costo CPU è misurato su una sola macchina.
