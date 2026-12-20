# ZYGOTE PITCH — Validazione misurata

Generato il 2026-12-20 19:17 da `Analysis/Python/validate.py` (render con `zpitch_render`, la stessa libreria DSP del plugin) e `Analysis/Python/report.py`. Frequenza di campionamento 48000 Hz. Durata del run: 290.7 s.

Tutti i segnali sono sintetici con verità nota. Il pitch è misurato sull'uscita allineata (latenza rimossa) come **periodicità**: picco dell'autocorrelazione raffinato a multipli crescenti del periodo. Per confronto si riporta anche la frequenza del picco spettrale della fondamentale (FFT di Hann con zero-padding). Gli stimatori sono indipendenti dall'analisi interna del plugin.

La validazione su voce reale (VocalSet) è in `docs/VALIDATION_VOCALSET.md`.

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
| Transparent / High Quality / Phase Vocoder | 108 | 0.01 ct | 0.00 ct | 108 | 108 | 0 |
| Vocal / Balanced / Phase Vocoder | 108 | 6.34 ct | 0.18 ct | 101 | 103 | 3 |
| Vocal / Balanced / PSOLA | 108 | 1.53 ct | 0.22 ct | 86 | 98 | 10 |
| Creative / Balanced / Granular | 108 | 3.08 ct | 0.32 ct | 95 | 108 | 0 |
| Vocal / Balanced / Hybrid (Adaptive) | 108 | 6.34 ct | 0.35 ct | 91 | 103 | 3 |

Errore massimo e medio sono calcolati sui casi con periodicità misurabile. "n.p." indica un'uscita senza periodicità vicino al target (per PSOLA sotto la sua gamma: l'ingresso passa non trasposto).

### Transparent / High Quality / Phase Vocoder

Errore in cents (periodicità) per fondamentale (righe) e trasposizione (colonne).

| f0 (Hz) | +1 | -1 | +2 | -2 | +5 | -5 | +7 | -7 | +12 | -12 | +24 | -24 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 55 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 65.406 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 82.407 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 110 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | -0.01 | 0.00 |
| 146.832 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 220 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | -0.01 | 0.00 |
| 440 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 880 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 1760 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | -0.01 | 0.00 |

### Vocal / Balanced / Phase Vocoder

Errore in cents (periodicità) per fondamentale (righe) e trasposizione (colonne).

| f0 (Hz) | +1 | -1 | +2 | -2 | +5 | -5 | +7 | -7 | +12 | -12 | +24 | -24 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 55 | +6.12 | -4.45 | +6.34 | n.p. | n.p. | n.p. | +2.08 | -0.02 | 0.00 | -0.04 | -0.05 | +0.03 |
| 65.406 | +0.01 | 0.00 | 0.00 | 0.00 | 0.00 | +0.03 | +0.01 | -0.01 | 0.00 | 0.00 | 0.00 | -0.01 |
| 82.407 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | +0.01 |
| 110 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 146.832 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 220 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | -0.01 | 0.00 |
| 440 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | -0.01 | 0.00 |
| 880 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |
| 1760 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | -0.01 | 0.00 |

Casi oltre 5 cents (periodicità / picco spettrale):

- f0 55 Hz, +1 st: +6.12 / 0.00 cents
- f0 55 Hz, +2 st: +6.34 / 0.00 cents
- f0 55 Hz, -2 st: n.p. / 0.00 cents
- f0 55 Hz, +5 st: n.p. / 0.00 cents
- f0 55 Hz, -5 st: n.p. / 0.00 cents

### Vocal / Balanced / PSOLA

Errore in cents (periodicità) per fondamentale (righe) e trasposizione (colonne).

| f0 (Hz) | +1 | -1 | +2 | -2 | +5 | -5 | +7 | -7 | +12 | -12 | +24 | -24 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 55 | fuori gamma | fuori gamma | fuori gamma | fuori gamma | fuori gamma | fuori gamma | fuori gamma | fuori gamma | fuori gamma | fuori gamma | fuori gamma | fuori gamma |
| 65.406 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | 0.00 |
| 82.407 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | 0.00 | +0.01 | 0.00 |
| 110 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 |
| 146.832 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 |
| 220 | +0.07 | +0.06 | +0.06 | +0.06 | +0.07 | +0.07 | +0.07 | +0.07 | +0.06 | +0.07 | +0.06 | +0.07 |
| 440 | +0.13 | +0.12 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 |
| 880 | 0.00 | 0.00 | +0.01 | 0.00 | +0.01 | 0.00 | 0.00 | +0.01 | 0.00 | +0.01 | +0.01 | +0.01 |
| 1760 | +1.53 | +1.53 | +1.53 | +1.52 | +1.53 | +1.53 | +1.53 | +1.53 | +1.52 | +1.53 | +1.52 | +1.53 |

### Creative / Balanced / Granular

Errore in cents (periodicità) per fondamentale (righe) e trasposizione (colonne).

| f0 (Hz) | +1 | -1 | +2 | -2 | +5 | -5 | +7 | -7 | +12 | -12 | +24 | -24 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 55 | 0.00 | 0.00 | -0.01 | +0.01 | -0.02 | +0.06 | -0.04 | +0.13 | -0.27 | +0.05 | -0.41 | +0.88 |
| 65.406 | 0.00 | 0.00 | -0.01 | +0.01 | -0.06 | +0.05 | -0.10 | +0.08 | -0.14 | +0.29 | -1.10 | +1.75 |
| 82.407 | 0.00 | 0.00 | -0.01 | +0.01 | -0.07 | +0.12 | -0.05 | +0.06 | -0.04 | +0.08 | -2.29 | +1.34 |
| 110 | 0.00 | 0.00 | -0.01 | +0.01 | -0.10 | +0.09 | -0.21 | +0.29 | -0.27 | +0.55 | -0.39 | +1.64 |
| 146.832 | 0.00 | 0.00 | -0.01 | +0.01 | -0.05 | +0.02 | -0.20 | +0.06 | -0.25 | +0.29 | -0.37 | +1.52 |
| 220 | 0.00 | 0.00 | -0.01 | -0.01 | -0.10 | +0.06 | -0.09 | +0.29 | -0.27 | +0.54 | -0.39 | +1.63 |
| 440 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | +0.01 | -0.11 | -0.04 | -0.07 | +0.15 | -1.29 | +1.62 |
| 880 | 0.00 | 0.00 | -0.02 | +0.01 | 0.00 | +0.01 | -0.11 | +0.23 | -0.07 | +0.15 | -1.29 | +1.62 |
| 1760 | +0.08 | -0.09 | +0.16 | -0.18 | +0.30 | -0.49 | +0.48 | -0.60 | +0.30 | -1.44 | -0.79 | -3.08 |

### Vocal / Balanced / Hybrid (Adaptive)

Errore in cents (periodicità) per fondamentale (righe) e trasposizione (colonne).

| f0 (Hz) | +1 | -1 | +2 | -2 | +5 | -5 | +7 | -7 | +12 | -12 | +24 | -24 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 55 | +6.12 | -4.45 | +6.34 | n.p. | n.p. | n.p. | +2.08 | -0.02 | 0.00 | -0.04 | -0.05 | +0.03 |
| 65.406 | +0.01 | 0.00 | 0.00 | 0.00 | 0.00 | +0.03 | +0.01 | -0.01 | 0.00 | 0.00 | 0.00 | -0.01 |
| 82.407 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | +0.01 | 0.00 | 0.00 | +0.01 |
| 110 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | +0.03 | 0.00 | 0.00 |
| 146.832 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | -0.01 | 0.00 | 0.00 |
| 220 | +0.07 | +0.06 | +0.06 | +0.06 | +0.07 | +0.07 | +0.07 | +0.07 | +0.06 | +0.07 | -0.01 | 0.00 |
| 440 | +0.13 | +0.12 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | +0.13 | -0.01 | 0.00 |
| 880 | 0.00 | 0.00 | +0.01 | 0.00 | +0.01 | 0.00 | 0.00 | +0.01 | 0.00 | +0.01 | 0.00 | 0.00 |
| 1760 | +1.53 | +1.53 | +1.53 | +1.52 | +1.53 | +1.53 | +1.53 | +1.53 | +1.52 | +1.53 | -0.01 | 0.00 |

Casi oltre 5 cents (periodicità / picco spettrale):

- f0 55 Hz, +1 st: +6.12 / 0.00 cents
- f0 55 Hz, +2 st: +6.34 / 0.00 cents
- f0 55 Hz, -2 st: n.p. / 0.00 cents
- f0 55 Hz, +5 st: n.p. / 0.00 cents
- f0 55 Hz, -5 st: n.p. / 0.00 cents

### Lettura

- **Phase vocoder.** La fondamentale trasposta è esatta: il picco spettrale resta entro ±0.10 cents in tutti i casi delle due configurazioni. Con frame di 2048 punti (Eco, Low Latency, Balanced a 48 kHz) le armoniche di una fondamentale di 55 Hz distano 2.35 bin e non sono risolte: l'uscita diventa in parte inarmonica e a 55 Hz la periodicità si scosta fino a 6.3 cents, con 3 casi in cui non è più misurabile (n.p.). Questo riguarda anche la modalità Vocal con qualità Balanced, perché sotto 70 Hz l'ibrido usa il phase vocoder. Con High Quality (4096 punti) lo stesso materiale resta entro 0.01 cents: per bassi profondi va scelto High Quality o Ultra.
- **PSOLA.** Lavora sopra 60 Hz: più in basso il periodo supera quello massimo dei grani, i frame vengono trattati come non vocalizzati e passano senza trasposizione (righe "fuori gamma"). In Auto e Hybrid il peso PSOLA è zero sotto 70 Hz, quindi lì lavora il phase vocoder.
- **Granulare.** Dopo la correzione della fase delle testine (docs/DEVELOPMENT_LOG.md) la periodicità è corretta. A trasposizioni grandi e fondamentali alte il periodo d'uscita è di pochi campioni e l'errore cresce.

## 2. Preservazione dei formanti

Vocale /a/ sintetica (F1–F4 = 730, 1090, 2440, 3400 Hz; modello sorgente-filtro con radiazione) in modalità Transparent, phase vocoder, High Quality. L'errore è l'RMS, tolto lo scarto medio, tra il livello delle armoniche d'uscita e l'inviluppo analitico alle stesse frequenze. Sono valutate solo le armoniche con f e f/r in 300–3500 Hz: oltre F4 la vocale sintetica scende di decine di dB e nessun metodo può ricostruire l'inviluppo senza amplificare ciò che non è segnale.

| f0 | Trasposizione | Con preservazione | Senza preservazione |
|---|---|---|---|
| 110 Hz | -12 st | 6.44 dB | 14.67 dB |
| 110 Hz | -7 st | 2.15 dB | 10.30 dB |
| 110 Hz | -5 st | 1.96 dB | 9.41 dB |
| 110 Hz | -3 st | 2.04 dB | 7.30 dB |
| 110 Hz | +3 st | 1.90 dB | 7.07 dB |
| 110 Hz | +5 st | 2.07 dB | 9.48 dB |
| 110 Hz | +7 st | 2.23 dB | 10.28 dB |
| 110 Hz | +12 st | 6.68 dB | 14.88 dB |
| 150 Hz | -12 st | 6.42 dB | 14.82 dB |
| 150 Hz | -7 st | 2.27 dB | 10.44 dB |
| 150 Hz | -5 st | 1.83 dB | 9.47 dB |
| 150 Hz | -3 st | 2.10 dB | 7.26 dB |
| 150 Hz | +3 st | 2.86 dB | 7.66 dB |
| 150 Hz | +5 st | 2.11 dB | 8.81 dB |
| 150 Hz | +7 st | 2.00 dB | 10.71 dB |
| 150 Hz | +12 st | 6.39 dB | 14.52 dB |
| 220 Hz | -12 st | 7.41 dB | 15.14 dB |
| 220 Hz | -7 st | 3.35 dB | 10.10 dB |
| 220 Hz | -5 st | 2.89 dB | 9.44 dB |
| 220 Hz | -3 st | 3.81 dB | 7.92 dB |
| 220 Hz | +3 st | 3.23 dB | 7.46 dB |
| 220 Hz | +5 st | 3.02 dB | 9.27 dB |
| 220 Hz | +7 st | 5.12 dB | 10.88 dB |
| 220 Hz | +12 st | 6.86 dB | 13.54 dB |

Fino a ±7 semitoni la preservazione riduce l'errore di 2.1–5.4 volte (1.8–5.1 dB contro 7.1–10.9 dB). A ±12 semitoni resta di 6.4–7.4 dB: l'inviluppo stimato ha una risoluzione limitata, legata alla spaziatura armonica (F1 e F2 di /a/ distano 360 Hz), e le parziali d'uscita campionano regioni dell'inviluppo che la stima ricostruisce solo in parte.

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
| Phase Vocoder / Low Latency | 2047 | 42.6 |
| Phase Vocoder / Balanced | 2047 | 42.6 |
| Phase Vocoder / High Quality | 4095 | 85.3 |
| Phase Vocoder / Ultra | 4095 | 85.3 |
| Phase Vocoder / Offline Master | 8191 | 170.6 |
| PSOLA / Balanced | 3944 | 82.2 |
| Granular / Balanced | 600 | 12.5 |
| Hybrid / Balanced | 3944 | 82.2 |

## 4. Costo CPU

`zpitch_perf`: stereo, +5 semitoni, preservazione attiva, blocchi da 512, build Release, un core. Il fattore tempo reale è tempo di calcolo / durata dell'audio; la quota di core è lo stesso numero in percento. Ogni valore è il più veloce di tre run, perché altri processi possono solo rallentarne uno. Valori della macchina di sviluppo: indicativi, non garantiti.

| fs | Profilo | Motore | Latenza | Fattore RT | Core |
|---|---|---|---|---|---|
| 44100 | Eco | Phase Vocoder | 46.4 ms | 0.0584 | 5.8% |
| 44100 | Eco | PSOLA | 82.2 ms | 0.0278 | 2.8% |
| 44100 | Eco | Granular | 12.5 ms | 0.0262 | 2.6% |
| 44100 | Eco | Hybrid | 82.2 ms | 0.0622 | 6.2% |
| 44100 | Low Latency | Phase Vocoder | 46.4 ms | 0.0571 | 5.7% |
| 44100 | Low Latency | PSOLA | 82.2 ms | 0.0276 | 2.8% |
| 44100 | Low Latency | Granular | 12.5 ms | 0.0263 | 2.6% |
| 44100 | Low Latency | Hybrid | 82.2 ms | 0.0625 | 6.2% |
| 44100 | Balanced | Phase Vocoder | 46.4 ms | 0.0900 | 9.0% |
| 44100 | Balanced | PSOLA | 82.2 ms | 0.0277 | 2.8% |
| 44100 | Balanced | Granular | 12.5 ms | 0.0271 | 2.7% |
| 44100 | Balanced | Hybrid | 82.2 ms | 0.0978 | 9.8% |
| 44100 | High Quality | Phase Vocoder | 92.9 ms | 0.0902 | 9.0% |
| 44100 | High Quality | PSOLA | 82.2 ms | 0.0279 | 2.8% |
| 44100 | High Quality | Granular | 12.5 ms | 0.0262 | 2.6% |
| 44100 | High Quality | Hybrid | 92.9 ms | 0.0985 | 9.8% |
| 44100 | Ultra | Phase Vocoder | 92.9 ms | 0.1625 | 16.3% |
| 44100 | Ultra | PSOLA | 82.2 ms | 0.0279 | 2.8% |
| 44100 | Ultra | Granular | 12.5 ms | 0.0268 | 2.7% |
| 44100 | Ultra | Hybrid | 92.9 ms | 0.1620 | 16.2% |
| 44100 | Offline Master | Phase Vocoder | 185.7 ms | 0.1688 | 16.9% |
| 44100 | Offline Master | PSOLA | 82.2 ms | 0.0276 | 2.8% |
| 44100 | Offline Master | Granular | 12.5 ms | 0.0272 | 2.7% |
| 44100 | Offline Master | Hybrid | 185.7 ms | 0.1717 | 17.2% |
| 48000 | Eco | Phase Vocoder | 42.6 ms | 0.0605 | 6.1% |
| 48000 | Eco | PSOLA | 82.2 ms | 0.0306 | 3.1% |
| 48000 | Eco | Granular | 12.5 ms | 0.0289 | 2.9% |
| 48000 | Eco | Hybrid | 82.2 ms | 0.0682 | 6.8% |
| 48000 | Low Latency | Phase Vocoder | 42.6 ms | 0.0604 | 6.0% |
| 48000 | Low Latency | PSOLA | 82.2 ms | 0.0295 | 2.9% |
| 48000 | Low Latency | Granular | 12.5 ms | 0.0276 | 2.8% |
| 48000 | Low Latency | Hybrid | 82.2 ms | 0.0670 | 6.7% |
| 48000 | Balanced | Phase Vocoder | 42.6 ms | 0.0961 | 9.6% |
| 48000 | Balanced | PSOLA | 82.2 ms | 0.0293 | 2.9% |
| 48000 | Balanced | Granular | 12.5 ms | 0.0277 | 2.8% |
| 48000 | Balanced | Hybrid | 82.2 ms | 0.1045 | 10.5% |
| 48000 | High Quality | Phase Vocoder | 85.3 ms | 0.1042 | 10.4% |
| 48000 | High Quality | PSOLA | 82.2 ms | 0.0309 | 3.1% |
| 48000 | High Quality | Granular | 12.5 ms | 0.0284 | 2.8% |
| 48000 | High Quality | Hybrid | 85.3 ms | 0.1077 | 10.8% |
| 48000 | Ultra | Phase Vocoder | 85.3 ms | 0.1707 | 17.1% |
| 48000 | Ultra | PSOLA | 82.2 ms | 0.0306 | 3.1% |
| 48000 | Ultra | Granular | 12.5 ms | 0.0277 | 2.8% |
| 48000 | Ultra | Hybrid | 85.3 ms | 0.1798 | 18.0% |
| 48000 | Offline Master | Phase Vocoder | 170.6 ms | 0.1846 | 18.5% |
| 48000 | Offline Master | PSOLA | 82.2 ms | 0.0295 | 3.0% |
| 48000 | Offline Master | Granular | 12.5 ms | 0.0278 | 2.8% |
| 48000 | Offline Master | Hybrid | 170.6 ms | 0.1925 | 19.2% |
| 96000 | Eco | Phase Vocoder | 42.7 ms | 0.1546 | 15.5% |
| 96000 | Eco | PSOLA | 82.2 ms | 0.0904 | 9.0% |
| 96000 | Eco | Granular | 12.5 ms | 0.0827 | 8.3% |
| 96000 | Eco | Hybrid | 82.2 ms | 0.1687 | 16.9% |
| 96000 | Low Latency | Phase Vocoder | 42.7 ms | 0.1545 | 15.4% |
| 96000 | Low Latency | PSOLA | 82.2 ms | 0.0862 | 8.6% |
| 96000 | Low Latency | Granular | 12.5 ms | 0.0848 | 8.5% |
| 96000 | Low Latency | Hybrid | 82.2 ms | 0.1694 | 16.9% |
| 96000 | Balanced | Phase Vocoder | 42.7 ms | 0.2300 | 23.0% |
| 96000 | Balanced | PSOLA | 82.2 ms | 0.0855 | 8.5% |
| 96000 | Balanced | Granular | 12.5 ms | 0.0825 | 8.2% |
| 96000 | Balanced | Hybrid | 82.2 ms | 0.2403 | 24.0% |
| 96000 | High Quality | Phase Vocoder | 85.3 ms | 0.2385 | 23.9% |
| 96000 | High Quality | PSOLA | 82.2 ms | 0.0877 | 8.8% |
| 96000 | High Quality | Granular | 12.5 ms | 0.0843 | 8.4% |
| 96000 | High Quality | Hybrid | 85.3 ms | 0.2518 | 25.2% |
| 96000 | Ultra | Phase Vocoder | 85.3 ms | 0.3977 | 39.8% |
| 96000 | Ultra | PSOLA | 82.2 ms | 0.0852 | 8.5% |
| 96000 | Ultra | Granular | 12.5 ms | 0.0845 | 8.5% |
| 96000 | Ultra | Hybrid | 85.3 ms | 0.4125 | 41.3% |
| 96000 | Offline Master | Phase Vocoder | 170.7 ms | 0.4143 | 41.4% |
| 96000 | Offline Master | PSOLA | 82.2 ms | 0.0862 | 8.6% |
| 96000 | Offline Master | Granular | 12.5 ms | 0.0827 | 8.3% |
| 96000 | Offline Master | Hybrid | 170.7 ms | 0.4217 | 42.2% |

## 5. Limiti di questa validazione

- Solo segnali sintetici: nessun corpus vocale reale è incluso nel repository (licenze dei dataset da verificare caso per caso, vedi docs/RESEARCH.md). Nessun test d'ascolto è stato svolto.
- Le misure non sostituiscono un giudizio percettivo: un errore basso di pitch o di inviluppo non esclude artefatti udibili (phasiness, attacchi ammorbiditi).
- Il costo CPU è misurato su una sola macchina.
