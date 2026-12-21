# ZYGOTE PITCH — Validazione misurata

Generato il 2026-12-21 19:15 da `Analysis/Python/validate.py` (render con `zpitch_render`, la stessa libreria DSP del plugin) e `Analysis/Python/report.py`. Frequenza di campionamento 48000 Hz. Durata del run: 187.7 s.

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

- **Phase vocoder.** Il picco spettrale della fondamentale trasposta resta entro ±0.00 cents e la periodicità entro 0.00 cents in tutte e due le configurazioni, 55 Hz compresi. Fino alla 0.2.0 Balanced non risolveva le armoniche di 55 Hz: errori fino a 6.3 cents e tre casi senza periodicità.
- **PSOLA.** Lavora sopra 60 Hz: più in basso il periodo supera quello massimo dei grani, i frame vengono trattati come non vocalizzati e passano senza trasposizione (righe "fuori gamma"). In Auto e Hybrid il peso PSOLA è zero sotto 70 Hz, quindi lì lavora il phase vocoder.
- **Granulare.** Dopo la correzione della fase delle testine (docs/DEVELOPMENT_LOG.md) la periodicità è corretta. A trasposizioni grandi e fondamentali alte il periodo d'uscita è di pochi campioni e l'errore cresce.

## 2. Preservazione dei formanti

Vocale /a/ sintetica (F1–F4 = 730, 1090, 2440, 3400 Hz; modello sorgente-filtro con radiazione) in modalità Transparent, phase vocoder, High Quality. L'errore è l'RMS, tolto lo scarto medio, tra il livello delle armoniche d'uscita e l'inviluppo analitico alle stesse frequenze. Sono valutate solo le armoniche con f e f/r in 300–3500 Hz: oltre F4 la vocale sintetica scende di decine di dB e nessun metodo può ricostruire l'inviluppo senza amplificare ciò che non è segnale.

| f0 | Trasposizione | Con preservazione | Senza preservazione |
|---|---|---|---|
| 110 Hz | -12 st | 2.11 dB | 14.55 dB |
| 110 Hz | -7 st | 2.12 dB | 10.30 dB |
| 110 Hz | -5 st | 1.94 dB | 9.34 dB |
| 110 Hz | -3 st | 2.06 dB | 7.19 dB |
| 110 Hz | +3 st | 1.83 dB | 7.07 dB |
| 110 Hz | +5 st | 2.00 dB | 9.48 dB |
| 110 Hz | +7 st | 2.07 dB | 10.32 dB |
| 110 Hz | +12 st | 2.22 dB | 15.00 dB |
| 150 Hz | -12 st | 2.22 dB | 14.82 dB |
| 150 Hz | -7 st | 2.15 dB | 10.53 dB |
| 150 Hz | -5 st | 1.96 dB | 9.37 dB |
| 150 Hz | -3 st | 2.25 dB | 7.16 dB |
| 150 Hz | +3 st | 2.72 dB | 7.42 dB |
| 150 Hz | +5 st | 1.75 dB | 9.04 dB |
| 150 Hz | +7 st | 2.06 dB | 10.34 dB |
| 150 Hz | +12 st | 2.33 dB | 14.27 dB |
| 220 Hz | -12 st | 3.94 dB | 14.99 dB |
| 220 Hz | -7 st | 3.11 dB | 10.10 dB |
| 220 Hz | -5 st | 2.37 dB | 9.33 dB |
| 220 Hz | -3 st | 3.63 dB | 7.73 dB |
| 220 Hz | +3 st | 2.96 dB | 7.43 dB |
| 220 Hz | +5 st | 2.35 dB | 9.24 dB |
| 220 Hz | +7 st | 4.71 dB | 10.59 dB |
| 220 Hz | +12 st | 4.54 dB | 13.23 dB |

Fino a ±7 semitoni la preservazione riduce l'errore di 2.1–5.2 volte (1.7–4.7 dB contro 7.1–10.6 dB). A ±12 semitoni resta di 2.1–4.5 dB: l'inviluppo stimato ha una risoluzione limitata, legata alla spaziatura armonica (F1 e F2 di /a/ distano 360 Hz), e le parziali d'uscita campionano regioni dell'inviluppo che la stima ricostruisce solo in parte.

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

`zpitch_perf`: stereo, +5 semitoni, preservazione attiva, blocchi da 512, build Release, un core. Il fattore tempo reale è tempo di calcolo / durata dell'audio; la quota di core è lo stesso numero in percento. Ogni valore è il più veloce di almeno tre run, perché altri processi possono solo rallentarne uno. Valori della macchina di sviluppo: indicativi, non garantiti.

| fs | Profilo | Motore | Latenza | Fattore RT | Core |
|---|---|---|---|---|---|
| 44100 | Eco | Phase Vocoder | 46.4 ms | 0.0469 | 4.7% |
| 44100 | Eco | PSOLA | 82.2 ms | 0.0278 | 2.8% |
| 44100 | Eco | Granular | 12.5 ms | 0.0293 | 2.9% |
| 44100 | Eco | Hybrid | 82.2 ms | 0.0578 | 5.8% |
| 44100 | Low Latency | Phase Vocoder | 11.6 ms | 0.0699 | 7.0% |
| 44100 | Low Latency | PSOLA | 82.2 ms | 0.0290 | 2.9% |
| 44100 | Low Latency | Granular | 12.5 ms | 0.0280 | 2.8% |
| 44100 | Low Latency | Hybrid | 82.2 ms | 0.0719 | 7.2% |
| 44100 | Balanced | Phase Vocoder | 46.4 ms | 0.0494 | 4.9% |
| 44100 | Balanced | PSOLA | 82.2 ms | 0.0295 | 2.9% |
| 44100 | Balanced | Granular | 12.5 ms | 0.0284 | 2.8% |
| 44100 | Balanced | Hybrid | 82.2 ms | 0.0539 | 5.4% |
| 44100 | High Quality | Phase Vocoder | 92.9 ms | 0.0660 | 6.6% |
| 44100 | High Quality | PSOLA | 82.2 ms | 0.0302 | 3.0% |
| 44100 | High Quality | Granular | 12.5 ms | 0.0291 | 2.9% |
| 44100 | High Quality | Hybrid | 92.9 ms | 0.0814 | 8.1% |
| 44100 | Ultra | Phase Vocoder | 92.9 ms | 0.0824 | 8.2% |
| 44100 | Ultra | PSOLA | 82.2 ms | 0.0278 | 2.8% |
| 44100 | Ultra | Granular | 12.5 ms | 0.0260 | 2.6% |
| 44100 | Ultra | Hybrid | 92.9 ms | 0.0872 | 8.7% |
| 44100 | Offline Master | Phase Vocoder | 185.7 ms | 0.1365 | 13.7% |
| 44100 | Offline Master | PSOLA | 82.2 ms | 0.0285 | 2.9% |
| 44100 | Offline Master | Granular | 12.5 ms | 0.0270 | 2.7% |
| 44100 | Offline Master | Hybrid | 185.7 ms | 0.1439 | 14.4% |
| 48000 | Eco | Phase Vocoder | 42.6 ms | 0.0514 | 5.1% |
| 48000 | Eco | PSOLA | 82.2 ms | 0.0292 | 2.9% |
| 48000 | Eco | Granular | 12.5 ms | 0.0273 | 2.7% |
| 48000 | Eco | Hybrid | 82.2 ms | 0.0578 | 5.8% |
| 48000 | Low Latency | Phase Vocoder | 10.6 ms | 0.0731 | 7.3% |
| 48000 | Low Latency | PSOLA | 82.2 ms | 0.0310 | 3.1% |
| 48000 | Low Latency | Granular | 12.5 ms | 0.0293 | 2.9% |
| 48000 | Low Latency | Hybrid | 82.2 ms | 0.0801 | 8.0% |
| 48000 | Balanced | Phase Vocoder | 42.6 ms | 0.0534 | 5.3% |
| 48000 | Balanced | PSOLA | 82.2 ms | 0.0306 | 3.1% |
| 48000 | Balanced | Granular | 12.5 ms | 0.0288 | 2.9% |
| 48000 | Balanced | Hybrid | 82.2 ms | 0.0612 | 6.1% |
| 48000 | High Quality | Phase Vocoder | 85.3 ms | 0.0739 | 7.4% |
| 48000 | High Quality | PSOLA | 82.2 ms | 0.0306 | 3.1% |
| 48000 | High Quality | Granular | 12.5 ms | 0.0273 | 2.7% |
| 48000 | High Quality | Hybrid | 85.3 ms | 0.0783 | 7.8% |
| 48000 | Ultra | Phase Vocoder | 85.3 ms | 0.0830 | 8.3% |
| 48000 | Ultra | PSOLA | 82.2 ms | 0.0314 | 3.1% |
| 48000 | Ultra | Granular | 12.5 ms | 0.0291 | 2.9% |
| 48000 | Ultra | Hybrid | 85.3 ms | 0.0916 | 9.2% |
| 48000 | Offline Master | Phase Vocoder | 170.6 ms | 0.1456 | 14.6% |
| 48000 | Offline Master | PSOLA | 82.2 ms | 0.0292 | 2.9% |
| 48000 | Offline Master | Granular | 12.5 ms | 0.0271 | 2.7% |
| 48000 | Offline Master | Hybrid | 170.6 ms | 0.1521 | 15.2% |
| 96000 | Eco | Phase Vocoder | 42.7 ms | 0.1132 | 11.3% |
| 96000 | Eco | PSOLA | 82.2 ms | 0.0774 | 7.7% |
| 96000 | Eco | Granular | 12.5 ms | 0.0745 | 7.4% |
| 96000 | Eco | Hybrid | 82.2 ms | 0.1319 | 13.2% |
| 96000 | Low Latency | Phase Vocoder | 10.7 ms | 0.1441 | 14.4% |
| 96000 | Low Latency | PSOLA | 82.2 ms | 0.0776 | 7.8% |
| 96000 | Low Latency | Granular | 12.5 ms | 0.0754 | 7.5% |
| 96000 | Low Latency | Hybrid | 82.2 ms | 0.1654 | 16.5% |
| 96000 | Balanced | Phase Vocoder | 42.7 ms | 0.1209 | 12.1% |
| 96000 | Balanced | PSOLA | 82.2 ms | 0.0748 | 7.5% |
| 96000 | Balanced | Granular | 12.5 ms | 0.0746 | 7.5% |
| 96000 | Balanced | Hybrid | 82.2 ms | 0.1483 | 14.8% |
| 96000 | High Quality | Phase Vocoder | 85.3 ms | 0.1740 | 17.4% |
| 96000 | High Quality | PSOLA | 82.2 ms | 0.0793 | 7.9% |
| 96000 | High Quality | Granular | 12.5 ms | 0.0788 | 7.9% |
| 96000 | High Quality | Hybrid | 85.3 ms | 0.1783 | 17.8% |
| 96000 | Ultra | Phase Vocoder | 85.3 ms | 0.1905 | 19.1% |
| 96000 | Ultra | PSOLA | 82.2 ms | 0.0754 | 7.5% |
| 96000 | Ultra | Granular | 12.5 ms | 0.0716 | 7.2% |
| 96000 | Ultra | Hybrid | 85.3 ms | 0.2000 | 20.0% |
| 96000 | Offline Master | Phase Vocoder | 170.7 ms | 0.3221 | 32.2% |
| 96000 | Offline Master | PSOLA | 82.2 ms | 0.0733 | 7.3% |
| 96000 | Offline Master | Granular | 12.5 ms | 0.0704 | 7.0% |
| 96000 | Offline Master | Hybrid | 170.7 ms | 0.3327 | 33.3% |

## 5. Accordi, strumenti, attacchi, fase, volume

`Analysis/Python/material_eval.py`: stessi segnali, criteri e tolleranze per le due versioni, fissati prima di cambiare il motore. Media e, tra parentesi, minimo e massimo dei casi.

**Accordi** (5 accordi stazionari × ±5 e ±12 semitoni): energia lontana più di 10 cents dai parziali attesi, rispetto ai parziali. Più è bassa, più l'accordo è pulito.

| Misura | 0.2.0 | 0.3.0 |
|---|---|---|
| Vocal / Balanced (predefinita) | -5.4 dB [-16.7 … 4.9] | -42.8 dB [-53.3 … -22.3] |
| Polyphonic / Balanced | -9.8 dB [-30.0 … 2.1] | -44.0 dB [-54.0 … -22.7] |
| Polyphonic / High Quality | -28.9 dB [-53.5 … -12.1] | -49.7 dB [-63.7 … -22.8] |

**Strumenti sintetici** (archi con vibrati indipendenti, accordi di pianoforte, arpeggio pizzicato): distanza log-spettrale dallo stesso brano sintetizzato già trasposto.

| Misura | 0.2.0 | 0.3.0 |
|---|---|---|
| Polyphonic / Balanced | 4.59 dB [3.13 … 7.77] | 3.46 dB [2.39 … 4.31] |
| Polyphonic / High Quality | 3.71 dB [2.78 … 5.12] | 3.19 dB [2.12 … 4.08] |

**Attacchi** (colpi di batteria sintetici, da soli e su un accordo tenuto; attacco d'ingresso 2 ms).

| Misura | 0.2.0 | 0.3.0 |
|---|---|---|
| Polyphonic / Balanced, tempo d'attacco | 6.2 ms [5.5 … 7.5] | 3.0 ms [2.0 … 4.0] |
| Polyphonic / Balanced, pre-eco | -29 dB [-30 … -28] | -85 dB [-86 … -84] |
| Polyphonic / High Quality, tempo d'attacco | 9.9 ms [9.0 … 11.0] | 3.0 ms [2.0 … 4.0] |
| Polyphonic / High Quality, pre-eco | -23 dB [-24 … -23] | -97 dB [-100 … -93] |
| Transient Preserve / Balanced, tempo d'attacco | 2.0 ms [2.0 … 2.0] | 2.0 ms [2.0 … 2.0] |
| Transient Preserve / Balanced, pre-eco | -38 dB [-39 … -38] | -85 dB [-86 … -84] |
| Transient Preserve / High Quality, tempo d'attacco | 12.0 ms [11.0 … 13.5] | 2.0 ms [2.0 … 2.0] |
| Transient Preserve / High Quality, pre-eco | -30 dB [-30 … -29] | -96 dB [-100 … -93] |

**Relazioni di fase tra le armoniche** (0° = stessa forma d'onda; a caso 90°). La vocale sintetica è stazionaria e con vibrato ±50 cents; il canto registrato è VocalSet (dritto e vibrato, −5, +5, +12 semitoni).

| Misura | 0.2.0 | 0.3.0 |
|---|---|---|
| Phase vocoder Balanced, sintetica | 12.2° [0.0 … 34.4] | 1.3° [0.0 … 4.3] |
| Phase vocoder Balanced, canto registrato | 41.2° [3.3 … 113.2] | 3.2° [0.9 … 7.7] |
| Phase vocoder High Quality, sintetica | 22.0° [0.0 … 53.4] | 1.3° [0.0 … 4.3] |
| Phase vocoder High Quality, canto registrato | 75.1° [6.6 … 113.0] | 3.1° [0.9 … 7.7] |
| PSOLA, canto registrato | 3.3° [0.9 … 12.1] | 3.3° [0.9 … 12.1] |

**Low Latency con motore Auto** (vocale /a/ a 110, 150 e 220 Hz).

| Misura | 0.2.0 | 0.3.0 |
|---|---|---|
| Latenza | 600 campioni [600 … 600] | 511 campioni [511 … 511] |
| Errore dei formanti | 11.9 dB [9.0 … 15.1] | 2.5 dB [1.8 … 4.8] |
| Errore di forma | 0.3° [0.0 … 0.7] | 0.3° [0.0 … 1.1] |

**Volume** su canto registrato: differenza di loudness integrata (ITU-R BS.1770) tra uscita e ingresso. Nella 0.3.0 con AUTO LEVEL acceso, come nelle istanze nuove.

| Misura | 0.2.0 | 0.3.0 |
|---|---|---|
| Auto (predefinita), -12 st | -2.4 LU [-2.6 … -1.9] | 0.0 LU [-0.1 … 0.2] |
| Auto (predefinita), -5 st | -0.8 LU [-1.1 … -0.3] | 0.0 LU [-0.2 … 0.3] |
| Auto (predefinita), +5 st | -2.7 LU [-6.3 … -0.3] | 0.0 LU [-0.3 … 0.4] |
| Auto (predefinita), +12 st | -3.3 LU [-9.1 … 0.3] | -0.1 LU [-0.8 … 0.8] |
| Phase vocoder, High Quality, -12 st | 0.2 LU [-4.4 … 2.0] | -0.1 LU [-0.6 … 0.1] |
| Phase vocoder, High Quality, -5 st | -1.3 LU [-3.4 … 0.1] | -0.1 LU [-0.6 … 0.1] |
| Phase vocoder, High Quality, +5 st | -3.9 LU [-7.1 … -2.4] | -0.1 LU [-0.6 … 0.1] |
| Phase vocoder, High Quality, +12 st | -6.3 LU [-9.3 … -1.7] | -0.1 LU [-0.3 … 0.5] |

## 7. Tracciamento del pitch sul parlato

PTDB-TUG (Pirker, Wohlmayr, Petrik, Pernkopf, Interspeech 2011; ODbL 1.0, non incluso): 4718 frasi di 20 parlanti con la f0 di un laringografo. Il tracker è stato messo a punto su F01–F05 e M01–M05; gli altri dieci parlanti servono solo al giudizio. Ottave: frame vocalizzati in entrambi con errore oltre 600 cents.

| Gruppo | Ottave 0.2.0 → 0.3.0 | di cui verso il basso | verso l'alto | Riconosciuto | Falsi allarmi |
|---|---|---|---|---|---|
| Sviluppo | 1.41 → 0.80 % | 0.95 → 0.22 % | 0.46 → 0.58 % | 82.9 → 83.3 % | 3.4 → 3.4 % |
| – donne | 2.34 → 1.39 % | 1.55 → 0.34 % | 0.79 → 1.05 % | 89.3 → 89.8 % | 5.4 → 5.5 % |
| – uomini | 0.37 → 0.14 % | 0.27 → 0.09 % | 0.10 → 0.05 % | 76.8 → 77.2 % | 1.2 → 1.2 % |
| Mai usati | 3.16 → 2.63 % | 1.64 → 0.47 % | 1.52 → 2.16 % | 84.5 → 85.1 % | 2.6 → 2.7 % |
| – donne | 4.98 → 4.54 % | 2.29 → 0.66 % | 2.69 → 3.88 % | 88.8 → 89.3 % | 3.7 → 3.8 % |
| – uomini | 1.05 → 0.42 % | 0.88 → 0.25 % | 0.17 → 0.17 % | 80.0 → 80.6 % | 1.5 → 1.6 % |

Gli errori verso il basso scendono di 3.1–4.5 volte; quelli verso l'alto aumentano, perché nel dubbio vince più spesso il periodo breve. Sono quasi tutti in poche voci roche (F06, F08, F10): le corde vocali alternano i periodi e il laringografo legge metà frequenza, mentre nell'audio, nel 60 % di quei frame, il periodo più breve è almeno altrettanto regolare.

## 8. Limiti di questa validazione

- Le sezioni 1–3 usano segnali sintetici; quelle su registrazioni (fase e volume in 5, tracciamento in 7) dataset non inclusi nel repository. Nessun test d'ascolto è stato svolto.
- Le misure non sostituiscono un giudizio percettivo: un errore basso di pitch o di inviluppo non esclude artefatti udibili (phasiness, attacchi ammorbiditi).
- Il costo CPU è misurato su una sola macchina.
