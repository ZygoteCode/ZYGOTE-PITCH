# ZYGOTE PITCH — Diario di sviluppo

Registro cronologico delle decisioni tecniche e delle misure che le motivano. Ogni numero qui
riportato è stato misurato dai test C++ del repository (Catch2, build Release, 48 kHz) sui segnali
sintetici di `Tests/Support/TestSignals.h`; dove un valore viene da letteratura è indicato.

## 2026-12-20 — Nucleo DSP ZIPTA e prima campagna di misure

### Stato

- Analisi: YIN (FFT, CMNDF, soglia 0,15, interpolazione parabolica, mediana log su 3 frame),
  true envelope cepstrale, formanti LPC, tracker della sorgente (livello, rumore di fondo a
  statistiche minime, polifonia, onset).
- Motori: phase vocoder a picchi (Laroche & Dolson 1999) con phase locking a identità, TD-PSOLA
  pitch-sincrono, granulare a bassa latenza a due testine.
- ZIPTA: coordinatore con modalità ibrida PSOLA/PV, stima del rischio, strategie ZAIC, indicatori
  del monitor; processore dei formanti (preservazione, warping per formante, F1–F4, tilt,
  brillantezza, protezione consonanti/respiro).
- Test: 21 casi, 179 701 asserzioni, tutti verdi.

### Errore di pitch a −1 semitono con preservazione dei formanti

Sintomo: segnale armonico a 220 Hz (ampiezze 1/f fino a 8,8 kHz), shift −1 st, modalità
Transparent (preservazione 1, qualità High, N = 4096): YIN misurava 212,8 Hz invece di 207,65 Hz.
Senza preservazione o con N = 2048 il valore era corretto.

Ipotesi verificate e scartate:

1. *Guadagno di correzione a pettine.* Il processore dei formanti da solo su un frame a 220 Hz
   dava un guadagno liscio (−0,04…+0,56 dB tra 100 Hz e 4 kHz). Scartata.
2. *Energia creata fuori banda.* Energia sopra il bordo di banda spostato: −150 dB sia con sia
   senza preservazione. Scartata (il test di guardia è rimasto nella suite).
3. *Guadagno per-bin dentro le regioni del phase vocoder.* Applicare un guadagno unico per
   regione (al bin del picco) non cambiava l'errore. Scartata come causa; il guadagno per regione
   è rimasto perché coerente con il motore a regioni.

Misura decisiva: energia armonica per banda. Nella banda 8–9 kHz le armoniche uscivano a 52 dB con
preservazione contro 36 dB senza (+16 dB); sotto gli 8 kHz le bande coincidevano entro 1 dB.
Le armoniche alte rinforzate creavano un'ondulazione della funzione differenza di YIN vicino al
periodo, e YIN si fermava su un minimo locale sbagliato (τ = 226 invece di 231).

Causa: il true envelope non convergeva. Partendo dal log-spettro L, sei iterazioni lasciavano
l'inviluppo 18–21 dB sotto i picchi armonici ovunque e 37 dB sotto all'ultima armonica, perché il
silenzio digitale oltre il bordo (−240 dB) trascinava giù il lisciamento. Il guadagno
G = E(f) − E(f/r) leggeva quindi un "buco" inesistente al bordo e lo compensava.

Correzione: l'iterazione parte dal massimo mobile di L su una spaziatura armonica (±f0/2, 1 kHz
per l'inviluppo grossolano; van Herk / Gil-Werman, O(N), senza allocazioni) e il log-spettro viene
limitato a 90 dB sotto il suo massimo.

| Avvio | Soglia | Iterazioni | E − picco a 1,1 kHz | 4,4 kHz | 8,58 kHz | 8,8 kHz (bordo) |
|---|---|---|---|---|---|---|
| L | nessuna | 6 | −20,6 dB | −17,9 dB | −22,2 dB | −37,2 dB |
| L | 90 dB | 6 | −20,6 dB | −17,7 dB | −20,3 dB | −27,7 dB |
| massimo mobile | nessuna | 2 | +0,2 dB | +0,4 dB | 0,0 dB | −4,4 dB |
| massimo mobile | 90 dB | 6 | +0,6 dB | +0,8 dB | 0,0 dB | −1,9 dB |

Dopo la correzione: −1 st a 220 Hz misura 207,66 Hz (test di accuratezza in cents verde su 110,
220, 440 Hz × ±1, ±5, ±12 st).

### Forma del lifter del true envelope

Confronto su /a/ e /i/ maschili, f0 110/160/230 Hz, 8 iterazioni con avvio da L. L'errore è l'RMS
alle armoniche (300–3500 Hz) dopo aver tolto lo scarto medio. Il ripple è la massima discesa a metà
tra due armoniche rispetto alla retta tra i loro valori.

| Lifter (q = 0,85·fs/(2·f0)) | RMS /a/ | RMS /i/ | Ripple |
|---|---|---|---|
| half-Hamming fino a q (iniziale) | 1,9–4,0 dB | 1,8–3,7 dB | 0,2–0,3 dB |
| rettangolare fino a q | 1,4–4,3 dB | 1,3–4,3 dB | 1,6–5,2 dB |
| half-Hamming fino a 2q = 0,85·T0 (adottato) | 0,9–2,0 dB | 0,8–2,2 dB | 0,3–0,6 dB |
| Tukey fino a 1,4q | 0,5–3,0 dB | 0,5–2,8 dB | 0,8–2,3 dB |

Scelta: il half-Hamming che termina a 0,85·T0, appena sotto la prima rahmonica (le note di ricerca
citano un lifter lungo "quasi un periodo"). Con l'avvio a massimo mobile la vocale /a/ di test misura
1,3 dB (110 Hz) e 2,4 dB (220 Hz) con 0,4–0,7 dB di ripple.

### Stima dei formanti

Le note di ricerca proponevano un LPC adattato al true envelope (TE-LPC) per le voci acute.
Misure (errore percentuale su F1/F2/F3, radici del polinomio LPC):

| Sorgente | Ordine | /a/ e /i/ maschili, f0 110–230 | /a/ maschile e femminile, f0 260–400 |
|---|---|---|---|
| TE (half-Hamming 2q) | 10 | peggiore 45 % (F1 di /i/ a 230 Hz) | F3 perso a 350–400 Hz |
| TE | 12 / 14 | peggiore 51 % / 54 % (poli spuri) | — |
| spettro di potenza | 10 | peggiore 15 % | peggiore 9 % |
| spettro di potenza | 12 / 14 | peggiore 21 % / 53 % | — |

Scelta: LPC di ordine 10 sullo spettro di potenza del frame (banda 0–5,5 kHz, pre-enfasi 0,9,
finestra di lag gaussiana 60 Hz), formanti dalle radici di A(z) (Durand-Kerner con partenza dalle
radici del frame precedente). La ricerca dei picchi di |1/A| perdeva F2 di /a/ quando era una spalla
di F1. Test finale: /a/ a 110/160/230 Hz → F1 731/735/695 Hz, F2 1102/1113/1126 Hz,
F3 2452/2447/2469 Hz (riferimento 730/1090/2440).

### Modello della vocale di test

Il modello iniziale usava solo la sorgente glottale (−12 dB/ottava) senza radiazione labiale: F2 di
/a/ stava 0,3 dB sotto il livello a 900 Hz, quindi non era un picco. Aggiunta la radiazione
(+6 dB/ottava, modello sorgente-filtro di Fant 1960): inclinazione netta −6 dB/ottava come nel
parlato registrato.

### Metriche dei test sui formanti

I test di preservazione e di spostamento dei formanti misurano ora i livelli delle armoniche
d'uscita contro l'inviluppo analitico (verità di base). Non usano più un secondo true envelope
sull'uscita, che aggiungeva il proprio limite di risoluzione.

La soglia è relativa a ciò che un processore ideale con lo stesso stimatore potrebbe ottenere:
d_k = (E(f) − env(f)) − (E(f/r) − env(f/r)). Sono valutate solo le armoniche con f e f/r dentro
300–3500 Hz: oltre F4 la vocale sintetica scende di decine di dB e lì nessun algoritmo può
ricostruire l'inviluppo senza amplificare ciò che non è segnale.

| Caso | Con preservazione | Senza | Minimo dello stimatore |
|---|---|---|---|
| −5 st, /a/ 150 Hz | 1,75 dB | 9,45 dB | 1,97 dB |
| +5 st, /a/ 150 Hz | 2,17 dB | 8,79 dB | 1,75 dB |
| formanti +4 st, pitch invariato, /a/ 160 Hz | 2,63 dB (contro l'inviluppo spostato) | 7,84 dB (contro l'originale) | 2,67 dB |

## 2026-12-20 — Plugin, interfaccia, preset e correzione della temporizzazione PSOLA

### Plugin e interfaccia

- Processor JUCE: 35 parametri con ID stabili, controllo MIDI (pitch bend con range 1–24 st, note
  relative al Do centrale, MIDI 60, ultima nota prioritaria, blocco diviso agli eventi), LFO
  sincronizzabile al tempo dell'host (fase dalla posizione del brano durante la riproduzione),
  Link dei formanti al pitch, latenza calcolata dai parametri e comunicata all'host, stato
  versionato, confronto A/B.
- Editor nello stile di ZYGOTE COMP: monitor dei formanti (spettri, inviluppi d'ingresso, target e
  uscita, F1–F4 con confidenza), monitor del pitch (f0 d'ingresso, target e uscita su scala di
  semitoni, notazione scientifica A4 = 440 Hz), monitor degli artefatti (7 indicatori spiegati nei
  tooltip, rischio con 6 fattori, miscela dei motori, strategie ZAIC), quattro pagine avanzate.
- 257 preset di fabbrica in 22 categorie, generati da tabelle d'autore
  (`Tools/Presets/generate_factory_presets.py`), ognuno con descrizione, sorgente prevista,
  risultato e limiti. I preset non cambiano qualità (latenza) né bypass.

### Ritardo del contorno di pitch in PSOLA

Il primo snapshot della UI su una vocale con vibrato (5 Hz, ±0,35 st) mostrava un errore di
+30 cents nel monitor del pitch con il motore PSOLA. Misura con
`Analysis/Python` (contorno di f0 da picchi FFT su finestre di 40 ms, uscita allineata con la
latenza dichiarata): PSOLA 22,3 cents RMS, ma 2,1 cents con l'uscita anticipata di 30 ms. Quindi
l'uscita era accurata ma in ritardo. Il phase vocoder non aveva ritardo (9,6 cents RMS: il vibrato
è smussato dalla finestra di 43 ms, come previsto dalle note di ricerca).

Causa: i mark di analisi venivano piazzati appena arrivava il campione più recente. La stima di
pitch più vicina disponibile descriveva però il centro di un frame YIN (W = 960 campioni), più un
hop per la mediana su 3 frame, più la granularità dell'hop: circa 30 ms prima.

Correzione:

- `SourceTracker` data ogni stima includendo il ritardo della mediana.
- PSOLA piazza un mark solo quando esiste una stima che descrive la sua posizione entro mezzo hop
  (anticipo W + 1,5 hop = 1344 campioni a 48 kHz).
- La latenza PSOLA sale da 2600 a 3944 campioni (54 → 82 ms a 48 kHz), e con essa quella del
  motore Hybrid.

| Motore | Prima | Dopo |
|---|---|---|
| PSOLA (+3 st, vibrato 5 Hz) | 22,3 cents RMS | 3,15 cents RMS |
| Phase vocoder | 9,6 cents RMS | invariato |

Nuovo test di regressione: "PSOLA follows a vibrato without a time lag beyond the reported
latency" (soglia 6 cents; misurato 3,1).

### Modulazione d'ampiezza del motore granulare

La prima validazione Python misurava errori di 20–72 cents nel motore granulare per ±1–2 st a 147/220 Hz,
usando il picco spettrale. L'autocorrelazione dava però il periodo corretto. Lo spettro mostrava bande
laterali a ±6 Hz dalla parziale, più forti della parziale stessa: modulazione d'ampiezza profonda (flutter).

Causa: le due testine distano mezza finestra. La finestra era di un numero intero di periodi, a volte
**dispari**: allora le testine erano in opposizione di fase e la dissolvenza sin² passava per una cancellazione.

Correzione:

- finestra di un numero **pari** di periodi;
- la testina che esce dall'intervallo, dove il suo peso è 0 e quindi senza click, rientra a ±W/2 dall'altra.

| Misura | Prima | Dopo |
|---|---|---|
| Bande laterali | da −11 a +7,6 dB rispetto alla parziale | da −29 a −41,5 dB |
| Variazione dell'inviluppo RMS a 10 ms (CV) | 0,08–0,22 | 0,005–0,058 |

Nuovo test di regressione con soglia CV < 0,08.

### Metrica del pitch nella validazione

Il picco spettrale misura la frequenza della parziale fondamentale. Con bande laterali forti può agganciare una banda
invece della portante. La validazione misura quindi il pitch come **periodicità**: picco dell'autocorrelazione
raffinato a multipli crescenti del periodo (k = 2, 4, 8…), fermandosi se la periodicità scende sotto 0,5.

Una prima versione raffinava subito a k ≈ 480 e, se la stima grezza sbagliava anche dello 0,1 %, agganciava il
multiplo sbagliato: produceva errori apparenti di 78 cents dove il picco spettrale era esatto. È stata sostituita
prima di pubblicare i risultati. Il picco spettrale resta riportato accanto per confronto.

### Risultati della validazione v0.1.0 (sintesi)

Dettagli in `docs/VALIDATION.md`.

- **Phase vocoder:** High Quality esatto (≤ 0,005 cents) su tutta la matrice. In Balanced, a 55 Hz le armoniche non
  sono risolte (frame da 2048) e l'uscita diventa inarmonica.
- **PSOLA:** ≤ 1,6 cents sopra 60 Hz.
- **Granulare:** ≤ 3,1 cents.
- **Formanti:** 1,8–5,1 dB fino a ±7 st; 6,4–7,4 dB a ±12 st.
- **CPU:** misura rumorosa con altre sessioni attive sulla stessa macchina (un run dava valori 2–3 volte più alti).
  `zpitch_perf` ora tiene il più veloce di tre run.


## 2026-12-20 — Prove su voce reale (VocalSet) e correzioni (v0.1.1)

**Dataset.** VocalSet 1.1 (Wilkins et al., ISMIR 2018, CC BY 4.0), copia locale indicata dall'utente, solo letta e
non inclusa nel repository.

**Selezione.** 20 cantanti × 10 tecniche (belt, breathy, vocal fry, lip trill, vibrato, scala dritta e veloce, messa
di voce, parlato, estratto con vibrato), primi 6 s. Suite: `Analysis/Python/vocalset_eval.py`; risultati in
`docs/VALIDATION_VOCALSET.md`.

### Metrica e suo pavimento

Senza verità esatta:

- f0 di ingresso e uscita con correlazione incrociata normalizzata (NCCF), uno stimatore diverso dallo YIN interno;
- spettro medio a lungo termine in terzi d'ottava;
- click: energia sopra 4 kHz oltre 25 dB sopra la mediana locale, assente nell'ingresso;
- livello.

Il pavimento della misura è l'ingresso ricampionato esattamente di r, misurato con la stessa pipeline. Lungo la strada
sono stati corretti due difetti della metrica:

- picchi NCCF al bordo dell'intervallo o con raffinamento parabolico degenere producevano f0 assurdi (negativi,
  30 kHz), contati come errori grossolani;
- prima della voce, rumore periodico di basso livello passava come vocalizzato: aggiunto un gate di energia (35 dB
  sotto il frame più forte).

Le percentuali dei primi run (3–12 % di errori grossolani) erano in buona parte questi artefatti. Con la metrica
corretta il pavimento è 0,9–1,3 %.

### 1. Phase vocoder: perdita di livello con vibrato

Sintomo: in High Quality il PV perdeva −3,2 dB a −5 st e −6,3 dB a +5 st sulla voce reale; peggio con vibrato e
scale veloci, mentre PSOLA perdeva −0,8 e −2,5 dB. Su segnali sintetici stazionari il livello coincideva con la teoria
(Σ env² delle armoniche) entro 0,5 dB. Riprodotto su vocale sintetica con vibrato di 5 Hz, preservazione disattivata
(livello atteso invariato):

| Vibrato | N = 4096 | N = 2048 |
|---|---|---|
| ±0,35 st | −3,2 / −4,4 dB | −0,9 / −1,6 dB |
| ±1 st | −3,8 / −6,5 dB | −1,9 / −3,7 dB |

Causa: lo spostamento per bin interi lascia dentro il frame un errore di frequenza fino a ±1 bin. Con la fase
riferita all'inizio del frame diventava uno sfasamento al centro fino a π, che cambia da frame a frame sotto vibrato,
e i frame sovrapposti si cancellavano.

Correzione: inquadratura a fase zero, con il frame ruotato di N/2 attorno alla FFT.

| Misura | Prima | Dopo |
|---|---|---|
| Vibrato sintetico ±0,35 st, N = 4096 | −3,2 / −4,4 dB | −0,4 / −0,4 dB |
| Vibrato sintetico ±1 st, N = 4096 | −3,8 / −6,5 dB | −0,6 / −1,3 dB |
| VocalSet, PV High, livello a −5 / +5 st | −3,2 / −6,3 dB | −0,7 / −3,3 dB |
| VocalSet, PV High, errore RMS di pitch a −5 / +5 st | 6,2 / 9,0 cents | 4,8 / 6,5 cents |

I −3,3 dB residui a +5 st sono attesi: le parziali spostate in alto campionano l'inviluppo dove è più basso.

Test di regressione: livello entro 1,5 dB con vibrato ±0,35 e ±1 st.

### 2. YIN: periodo scambiato per un terzo su voce belt

Sintomo: PSOLA sbagliava di ottave e quinte su f4 belt (18 % di errori grossolani contro 1,1 % del PV) e sul
controtenore m9.

Causa: con la terza armonica rinforzata da F1 vicino a 1 kHz, le valli CMNDF a T/3 e 2T/3 (0,07–0,16) stavano sotto
la soglia 0,15. Quella al periodo vero valeva 0,005–0,02. La regola del primo minimo restituiva 3·f0, e PSOLA
piazzava i mark ogni T/3.

Correzione: verifica dei multipli. Una valle a k·τ (k = 2…4) almeno due volte più profonda e 0,04 più bassa sposta la
stima a k·τ. La prima versione, senza margine assoluto, spostava di un'ottava i periodi corretti di segnali quasi
perfetti, dove d' ≈ 0,001: lo hanno rilevato i test del phase vocoder.

Risultato: f4 belt −5 st da 18 % a 2,1 %; m9 scala dritta −5 / +5 st da 19 % / 28 % a 0 % / 11,7 %. Misure fatte
con la metrica prima della correzione NCCF, quindi confrontabili tra loro. Test di regressione: armonica dominante 2
o 3, a 220/330/440 Hz.

### 3. Ibrido: componente non trasposta

Due difetti di temporizzazione:

- il peso PSOLA usava la confidenza dell'istante d'ingresso più recente, ma si applicava a un campione d'uscita che
  viene dall'ingresso di una latenza prima: anticipava il contenuto di circa 57 ms;
- dove PSOLA lascia passare grani non vocalizzati al pitch originale, il peso scendeva solo con la levigatura di
  50 ms.

Correzione:

- la confidenza viene letta all'istante del contenuto;
- PSOLA esporta per campione la quota di grani vocalizzati, che moltiplica il suo peso, con dissolvenza di 4 ms.

Misura (voce sintetica con brevi raffiche di rumore, +5 st): componente alla fondamentale non trasposta −15,3 dB
prima, −28,3 dB dopo; il phase vocoder puro dà −30,4 dB. Test di regressione con soglia −25 dB.

**Regressione introdotta e corretta nella stessa sessione.** A −12 st i grani PSOLA si toccano agli estremi e tra un
grano e l'altro la copertura delle finestre va a zero. La prima versione della quota vocalizzata valeva 0 lì e
faceva oscillare il peso a ogni grano: 1241 click su VocalSet in Auto −12 st, contro 15 prima. Correzione: la quota
mantiene l'ultimo valore dove la copertura è nulla, e la dissolvenza di 4 ms evita il salto tra motori non in fase.
Sui 40 file del sottoinsieme rapido Auto −12 st è sceso a 2 click (3 prima delle modifiche all'ibrido).

### Osservazioni non corrette (comportamenti del metodo)

- **PSOLA forzato:** i frame a bassa confidenza (lip trill, fry, breathy) passano non trasposti, per scelta di
  progetto, come per le consonanti. Auto e Hybrid li affidano al phase vocoder.
- **Pre-eco agli attacchi dopo il silenzio:** i metodi a overlap-add anticipano di metà grano o di metà frame.
  L'unico "click" PSOLA ispezionato era questo.
- **Granulare su vocal fry:** gli impulsi irregolari producono qualche giunzione udibile.
