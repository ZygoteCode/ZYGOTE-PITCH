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

## 2026-12-20 — Release 0.2.0: tracciamento probabilistico, phase locking armonico, formanti a ±12, fry e falsetto

**Obiettivo.** Sei punti, senza regressioni: suggerire High Quality sui bassi; non lasciare passare non trasposti fry e
lip trill con PSOLA forzato; tracciamento in stile pYIN; trattamento dedicato di fry e falsetto; errore dei formanti a
±12 st (6–7 dB); meno phasiness sulle trasposizioni grandi, valutando un phase vocoder di tipo PGHI.

**Metodo di confronto.** `Analysis/Python/compare_runs.py` confronta ogni run con la base congelata della v0.1.1
(`Analysis/Reports/baseline_v0.1.1/`, prodotta con l'eseguibile della v0.1.1): matrice di pitch, formanti, integrità,
latenza, CPU e, su VocalSet, errori grossolani, errore RMS, distanza dell'inviluppo, click, livello, per configurazione
e per tecnica. Esce con codice 1 a ogni regressione oltre tolleranza.

### 1. Suggerimento High Quality per i bassi

Il controllo tiene un anello di 384 tick (circa 2 s): un tick conta se il frame è vocalizzato con confidenza > 0.7 sopra
−70 dBFS, ed è "basso" sotto 70 Hz. Con almeno un quarto di tick vocalizzati, il 60 % dei quali bassi, e un profilo a
frame da 2048 punti, il monitor espone la qualità consigliata e l'interfaccia mostra **USE HIGH QUALITY**.

- Prima versione: il criterio "udibile" (livello oltre il rumore di fondo + 20 dB) non era mai vero su segnali
  stazionari, perché il rumore di fondo per statistiche minime coincide con il segnale; sostituito con −70 dBFS.
- Test: 55 Hz Balanced e 62 Hz Eco → suggerito; 110 Hz Balanced e 55 Hz High → nessun suggerimento.

### 2. Tracciamento probabilistico (stile pYIN, causale)

Progetto in docs/MATHEMATICS.md 2.1. Scelte rispetto a pYIN (Mauch & Dixon 2014): filtro in avanti invece del Viterbi
a posteriori (nessuna latenza aggiunta); un termine di salto uniforme dello 0.5 % per gli arpeggi d'ottava; Beta con
media 0.15, la soglia classica del progetto.

**Bug trovato dai test.** La prima selezione dei candidati teneva i 16 minimi più profondi. Una voce acuta pulita
(880 Hz) ha 17 multipli del periodo tutti con `d' ≈ 0`: il periodo vero restava fuori e la stima scendeva di un'ottava
(3 test falliti, errore 1200 cents). Ora: i primi 8 minimi per ritardo più gli 8 più profondi tra gli altri.

Test (Tests/Unit/AnalysisTests.cpp): arpeggio 110–220–440–220–110 Hz con salti d'ottava, 0 errori su 140 frame;
voce e rumore alternati, `P(vocalizzato)` medio 1.00 contro 0.0001; voce soffiata con fondamentale debole, errori
d'ottava 0 come il classico.

Su VocalSet (frame attivi, 20 file per tecnica):

| Tecnica | Vocalizzati, classico | Probabilistico |
|---|---|---|
| lip trill | 82.6 % | 91.3 % |
| vocal fry | 82.3 % | 79.6 % |
| belt | 96.7 % | 97.3 % |
| breathy | 98.0 % | 97.9 % |
| dritta | 99.4 % | 99.4 % |

Il primo confronto (solo tracker) dava 10 miglioramenti e 8 regressioni, quasi tutte su lip trill:

- **errori grossolani PSOLA −5 st su lip trill, 3.75 → 7.70 %:** la media per file era dominata da due file con 2–8
  frame validi (m10: 0.375 → 0.667 su 8 → 6 frame; m3: 0 → 0.333 su 2 → 3 frame). Il comparatore e il report ora
  pesano i tassi con il numero di frame di ogni file;
- **click Auto −12 st su lip trill, 4 → 16:** spariti con la correzione del rilevatore di transienti (sezione 4); sul
  file f6, 9 → 2 click (2 nella v0.1.1).

### 3. PSOLA: mantenimento del periodo

Progetto in docs/MATHEMATICS.md 3.2. Test: voce a 150 Hz con 0.4 s centrali che il tracker non chiama vocalizzati ma
marca come simili a voce; a +5 st l'uscita al centro è 200.227 Hz (obiettivo 200.226); senza mantenimento 150.001 Hz;
un tratto non simile a voce passa sempre (150.001 Hz).

**Fry su VocalSet.** Nei frame che restavano non trasposti (file f3, PSOLA −5 st) 141 su 182 erano non vocalizzati ma
periodici, e il candidato del tracker coincideva con il pitch NCCF nel 79 % dei casi. La prima versione non partiva
perché non c'era un frame vocalizzato prima da cui tenere il periodo. Ora un tratto simile a voce parte dal suo
candidato quando resta coerente per 15 ms, e ogni candidato coerente rinnova il mantenimento: f3 da 53 a 44 % di
frame non trasposti, m4 da 50 a 43 %.

Il resto è in gran parte un limite della misura: nel fry l'NCCF di riferimento salta tra il ritmo degli impulsi
(95 Hz), gli anelli dei formanti (333 Hz) e altre periodicità (685 Hz) da un frame all'altro, e gli anelli dei
formanti, conservati dalla preservazione, risultano "non trasposti". Il phase vocoder, che traspone tutto, misura
3–20 % su fry: è il pavimento di questa metrica.

### 4. Phase vocoder: rilevatore di transienti

Indagando la phasiness: due parziali stazionari (220 e 440 Hz) trasposti di +5 st uscivano spezzati in componenti a
pochi hertz l'una dall'altra, con energia fuori dai parziali pari a quella nei parziali (−1.8…+4.6 dB). Un modello
numerico dell'overlap-add con le stesse fasi dava un parziale pulito (−70 dB), quindi il difetto era nel codice.

Causa: sul tono a 220 Hz 90 frame su 375 (24 %) erano presi per transienti. La soglia di 60 dB del flusso era riferita
al massimo sopra 1 kHz, dove un tono basso ha solo dispersione della finestra, che oscilla di molti dB con la fase del
parziale. Ogni transiente faceva ripartire le fasi.

Correzione: soglia riferita al massimo dell'intero spettro, almeno 4 bin. Transienti sul tono: 0. Energia fuori dai
parziali: −68…−81 dB (test con soglia −40 dB a ±5, +7, +12 st, N = 2048 e 4096).

### 5. Phasiness: valutazione di PGHI e phase locking armonico

Metriche e tabella di PGHI in docs/MATHEMATICS.md 3.1.2 (`Analysis/Python/pghi_eval.py`). La prima metrica, con
armoniche a fase casuale, non distingueva nulla: PGHI ricostruisce la fase dal modulo e non può recuperare relazioni
di fase arbitrarie tra armoniche risolte. La valutazione usa quindi una vocale sorgente-filtro a fase naturale e il
ricampionamento esatto come riferimento di forma (errore 0.0°).

PGHI non conserva le relazioni di fase della voce (errore di forma 68–100°, come il PV della v0.1.1). Il phase locking
armonico sì. Ci sono volute tre versioni:

1. **Legato alla fondamentale** (`ψ_h = h ψ_1 + φ_h − h φ_1`): forma perfetta sul sintetico, ma il run completo su
   VocalSet ha dato 33 regressioni di pitch. Causa: l'errore di frequenza stimato sul picco della fondamentale torna
   moltiplicato per `h` in ogni armonica; a 55 Hz con N = 2048 le armoniche non sono nemmeno risolte. Lip trill a
   −12 st: errori grossolani dall'8.2 al 47.6 %; sintetico a 55 Hz in Balanced: 39.4 cents.
2. **Fondamentale virtuale ai minimi quadrati** con `D` accumulato (MATHEMATICS 3.1, punto 5b), solo con armoniche
   risolte e fit coerente: lip trill −12 st 9.4 %, 55 Hz di nuovo 6.3 cents (come la v0.1.1). Restava un test: con
   vibrato ±1 st il livello a +5 st scendeva a −1.81 dB (soglia 1.5; senza locking −1.32). Causa: a ogni riaggancio
   le fasi venivano tirate verso un `D` non più coerente.
3. **Aggancio senza salto:** `D` scelto all'aggancio come quello che le fasi seguono già, più una soglia sulla
   velocità della f0. Livello −1.40 dB.

| Misura (vocale sorgente-filtro) | PV v0.1.1 | PV 0.2.0 |
|---|---|---|
| Errore di forma, stazionaria 110/220 Hz | 62–128° | 0.0–0.4° |
| Cresta degli impulsi 1.5–5 kHz contro il ricampionamento | −0.3…−6.1 dB | −0.20…+0.05 dB |
| Errore di forma con vibrato ±50 cents | 70–97° | 14–48° |
| Cresta con vibrato | −2.8…−0.3 dB | −1.3…−0.1 dB |

Test unitario: relazioni di fase 0.0002–0.03° con il locking, 75–132° senza.

### 6. Formanti a ±12 semitoni

Diagnosi per armonica (vocale /a/ a 150 Hz): a ±12 st la correzione ideale arriva a ±36.5 dB e quella applicata si
fermava a ±24.85 dB, il limite `G_max`. Lo stimatore non c'entrava: il suo pavimento a ±12 st è 1.7–2.3 dB. Con il
limite scalato con lo spostamento (MATHEMATICS 4.6) l'errore del test C++ passa da 6.3–6.5 a 2.2–2.3 dB; a ±5 st non
cambia nulla.

### 7. Fry e falsetto

- **Falsetto e voci acute:** con armoniche rade il true envelope ha un pavimento di 2.6–13 dB a f0 220–784 Hz;
  l'inviluppo per i picchi armonici 0.1–6 dB. Prima versione con segmenti lineari: livello d'uscita di una vocale a
  440 Hz a +5 st 4.0 dB sotto l'ideale, perché F1 cadeva tra due armoniche e la corda la tagliava. Con Hermite cubica
  3.2 dB, e livello più vicino all'ideale in 20 casi su 24 (262–587 Hz, ±5 e ±12 st). Test "high voices with sparse
  harmonics": a 330, 440 e 587 Hz l'errore di preservazione scende da 4.2–10.0 dB a 0.5–3.5 dB.
  Su VocalSet l'inviluppo armonico sotto vibrato faceva salire l'errore RMS di pitch delle scale con vibrato a −5 st
  da 7.7 a 8.8 cents: le armoniche spalmate dal vibrato muovevano l'inviluppo con il vibrato. Ora si usa solo su pitch
  stabile (deviazione su 300 ms sotto 10–25 cents): 7.7 cents.
- **Fry e lip trill:** mantenimento del periodo in PSOLA (sezione 3) e inviluppo con il lifter del candidato (almeno
  100 Hz) invece dell'inviluppo grossolano a 1 kHz.

### 8. Granulare

Con il tracker nuovo l'errore RMS di pitch del granulare su lip trill a +5 st era salito da 10.1 a 11.4 cents: la
finestra si agganciava al periodo anche nei frame più ruvidi che il tracker ora chiama vocalizzati (confidenza
0.6–0.7, `d'` 0.3–0.5), il cui periodo oscilla. Soglia di aggancio da 0.6 a 0.7, cioè `d' < 0.3` come con YIN
classico: 10.4 cents a +5 st, 14.9 a −5 st (14.9 nella v0.1.1).

### 9. Limite di correzione e rumore a −12 st

Con il limite scalato, il lip trill a −12 st aveva gli stessi errori grossolani (23 frame) ma meno frame validi
(periodici in uscita): 378 nella v0.1.1, 245. A −12 st la preservazione alza la zona alta spostata in basso, e nel lip
trill quella zona è soprattutto rumore. Con il limite fisso a 24 dB tornavano 384 frame. Correzione: oltre il limite
base solo le regioni armoniche (MATHEMATICS 3.1 punto 7 e 4.6): 338 frame, errori grossolani 8.3 % (v0.1.1 8.2 %);
voce soffiata a −12 st 1.7 % (v0.1.1 2.2 %).

### 10. Cambi della misura

- **Tassi pesati con i frame** (sezione 2).
- **Livello con preservazione:** a spostamenti grandi il livello ideale non è 0 dB, perché le parziali campionano
  l'inviluppo con un'altra densità. Vocale sintetica, f0 110–220 Hz: −12 st da +2.4 a +3.6 dB, +12 st da −3.6 a
  −7.0 dB. Il comparatore non segna come regressione uno spostamento verso il segno atteso (|livello| ≤ 4.5 dB).
- **Distanza dell'inviluppo sui toni lunghi a ±12 st:** alcune bande di terzo d'ottava restano senza parziali
  d'uscita, e lì un'uscita più pulita aumenta la distanza. Auto +12 st, messa di voce: mediana 7.5 → 9.0 dB per un solo
  file (m3, 5.2 → 10.0 dB), con energia tra le armoniche scesa da −14.3 a −24.0 dB; il ricampionamento esatto ha −41 e
  −33 dB nelle bande di 400 e 630 Hz, prive di parziali.

### 11. Risultati finali

Run completo finale contro la base 0.1.1 (`compare_runs.py`): 30 misure migliorano, 4 escono dalla tolleranza.

| Misura | 0.1.1 | 0.2.0 |
|---|---|---|
| Matrice di pitch sintetica (108 casi per motore) | PV High ≤ 0.005 ct; Balanced ≤ 6.3 ct | identica |
| Formanti a ±12 st, f0 110 / 150 / 220 Hz | 6.4–6.7 / 6.4 / 6.9–7.4 dB | 2.2 / 2.2–2.5 / 4.2–4.9 dB |
| VocalSet, errori grossolani a ±12 st (Auto, PV; pavimento 2.6–4.5 %) | 1.0–1.4 % | 0.9–1.5 % |
| VocalSet, distanza dell'inviluppo PV a −12 / +12 st | 7.3 / 12.0 dB | 5.5 / 11.1 dB |
| VocalSet, click PSOLA a +5 st | 17 | 9 |
| VocalSet, click totali (PV, PSOLA, Auto, granulare) | 0, 30, 23, 24 | 0, 25, 25, 24 |
| Uscite non finite | 0 | 0 |

Le quattro segnalazioni:

1. **Errore fine di pitch del PV a +12 st, 5.8 → 6.2 cents** (e il sottogruppo lip trill, 25.2 → 26.6). Senza
   preservazione è identico nelle due versioni, tecnica per tecnica (in totale 5.10 = 5.10 cents su 80 file): la
   trasposizione non è cambiata. Viene dalle correzioni dei formanti più ampie, che a +12 st tagliano di più le zone
   alte e spostano la stima NCCF. Già nella 0.1.1 la preservazione portava questo valore da 5.10 a 5.76 cents.
2. **Click del granulare su lip trill a +5 st, 2 → 6.** Il totale del granulare è invariato (24 = 24): i click si sono
   spostati tra le tecniche con le giunzioni (vocal fry −5 st: 7 → 2).
3. **Distanza dell'inviluppo dei toni lunghi in Auto a +12 st, mediana 7.5 → 9.0 dB:** un solo file attraversa la
   mediana; la sua uscita è più pulita (sezione 10).
4. Nessuna regressione di latenza, integrità o pitch sintetico.

**CPU.** Il benchmark a tempo reale (`zpitch_perf`) non era utilizzabile: la macchina era condivisa con altre
compilazioni e con un DAW, e anche il motore granulare, invariato, risultava più lento del 30–90 %; perfino il tempo
CPU di processo variava del 10–17 % tra due esecuzioni dello stesso eseguibile. Misura interlacciata nello stesso
processo, robusta al carico: tracker 79.7 µs per chiamata nel modo classico, 101.4 µs nel probabilistico, cioè 1.49 e
1.90 % di un core a 48 kHz (+0.4 punti per flusso); phase vocoder con e senza phase locking 1.99 / 1.97 % (N = 2048) e
1.95 / 1.94 % (N = 4096). Il benchmark completo va ripetuto su macchina scarica.


## 2026-12-21 — Release 0.3.0: vocoder riscritto, accordi, bassa latenza con formanti, volume, ottave

Sei difetti misurati sulla 0.2.0, tutti già presenti prima di questo giro: accordi sporchi in Balanced, errori d'ottava,
niente formanti a bassa latenza, perdita di volume verso l'alto, attacchi allungati in High Quality, phasiness con vibrato.
Metriche, segnali e tolleranze sono stati fissati sulla 0.2.0 prima di toccare il motore
(`Analysis/Reports/baseline_v0.2.0/material.json` e `tracker.json`) e non sono più cambiati.

### 0. Correzione su quanto scritto per la 0.2.0

Le note della 0.2.0 dicevano "meno errori d'ottava" con il tracciamento probabilistico. Una verifica su 200 registrazioni di
VocalSet contro un NCCF indipendente non lo conferma: 0.594 % dei frame chiaramente periodici contro 0.641 % di YIN
classico; nei 341 frame in cui i due differivano di un'ottava aveva ragione il primo 154 volte e il secondo 159. README,
CHANGELOG e note della release sono stati corretti.

### 1. Il motore: durata fissa, risoluzione libera

Causa comune a tre dei sei difetti: in un phase vocoder la finestra decide insieme risoluzione, dispersione nel tempo e
latenza. Prototipi in Python su accordi a +5 st (energia fuori dai parziali, 10 cents):

| Struttura | Accordo minore | Note |
|---|---|---|
| Regioni, 2048 punti (0.2.0) | −11.8 dB | parziali non risolti |
| Regioni, 4096 punti | −33.5 dB | doppia latenza, attacchi più lunghi |
| Regioni, durata 2048 e analisi 8192 nel passato | −26 dB | il limite diventa lo spostamento per bin interi |
| Sinusoidi ai minimi quadrati, frequenza da un frame all'altro | nessun guadagno | la sovrapposizione amplifica il rumore di fase |
| Sinusoidi, frequenza seguita sulla traccia | −36…−40 dB | adottata |

- L'aggiornamento simultaneo delle ampiezze divergeva (+50 dB); la discesa per coordinate sul residuo no.
- La frequenza va misurata nel baricentro di `w_a²`: con finestre asimmetriche, misurata al riferimento, la f0 seguita dal
  vocoder era instabile (100–390 riagganci per file).
- **Ipotesi scartata:** finestre lunghe sui bassi e corte sugli acuti nello stesso frame. Accordi uguali, arpeggio
  peggiore (3.2 contro 2.3 dB di distanza log-spettrale): una sola lunghezza adattiva basta.
- **Ipotesi scartata:** deformare il tempo del frame per annullare il vibrato. Con i parziali modellati non aggiunge nulla.
- **Scelta di N:** la concentrazione `C_N` di un solo frame oscilla di ±0.25 per i battimenti e faceva cambiare finestra a
  metà accordo (−18 invece di −38 dB); letta ogni quattro frame, levigata e con isteresi no.
- La componente continua dei parziali risintetizzati era dimezzata (l'immagine a frequenza negativa cade sullo stesso
  bin): a −12 st, con durata 512 e f0 110 Hz, 54° di errore di forma; corretta, 0.2°.

### 2. Una voce o un accordo?

Le armoniche di una voce devono ruotare insieme, i parziali di un accordo no. La confidenza del tracker non distingue: una
triade maggiore temperata ha un periodo comune a 66 Hz e confidenza 0.94. Regole, con le misure che le hanno decise:

- **Scarto dalla serie armonica** (energia, 0.15 s): decima temperata 7.5 cents, voce 0.1–2 (95 % sotto 5). Con altezza ferma e
  per almeno 0.15 s: senza la prima condizione il vibrato ampio faceva uscire la voce dal modo armonico.
- **Parziali tra le armoniche** sopra −14 dB: fry −19 dB in mediana, altre voci −27…−38.
- **Lip trill:** la f0 oscilla con le labbra, il vocoder la inseguiva e l'errore di pitch era 17 cents contro 8.5 del modo
  generico. Prima prova, l'imprevedibilità della f0: separava bene i trilli ma scacciava anche vibrati ampi e parlato.
  Seconda, la modulazione del livello a 15–40 Hz: 82 % dei trilli, 0.2–0.6 % del canto normale.
- **Ibrido:** lo stesso verdetto toglie PSOLA dagli accordi. La prima versione lo toglieva anche a trilli (quota PSOLA
  0.88 → 0.67) e parlato (0.95 → 0.88) per parziali spuri di pochi frame; con 0.15 s di conferma la quota torna quella
  della 0.2.0 (0.88 e 0.94).

### 3. Un'ottava sotto: due errori trovati dal confronto

Il primo candidato completo aveva 18 misure oltre la tolleranza su VocalSet, quasi tutte del phase vocoder a −12 st.

- **Inviluppo sotto vibrato:** 4.0 → 5.1 dB. A −12 st le correzioni dei formanti superano 24 dB, il limite del rumore. Il
  vibrato sparge una parte di ogni armonica nel residuo, che riceveva quel limite. Ora la parte vicina all'armonica
  (lobo e corsa della frequenza nel frame) riceve il guadagno pieno: 4.1 dB.
- **Rumore sulle armoniche:** il residuo tra due armoniche si spostava con la più vicina; scendendo di un'ottava finiva
  esattamente sull'armonica successiva dell'uscita. Ora, scendendo, la fascia a metà strada si muove come `(h + ½) f0`. Salendo
  no: a +12 st raccoglieva il rumore a metà tra le armoniche, dove suona come un tono un'ottava sotto (errori grossolani 1.4 →
  2.3 %; con l'armonica più vicina 1.0 %). Frame con il
  pitch giusto, in quota dell'ingresso periodico (belt, soffiata, fry, parlato): 72.0 % nella 0.2.0, 77.2 %. Errori
  grossolani sui frame periodici in entrambe le versioni: soffiata 0.42 = 0.42 %, fry 1.36 = 1.36 %.

### 4. Bassa latenza, volume, attacchi, automazione

- **Low Latency:** durata 512, 256 campioni in avanti: 511 campioni. Errore dei formanti 11.9 → 2.5 dB.
- **Attacchi:** nessun frame vede o scrive da entrambe le parti di un attacco. La quota non trasposta di Transient Preserve è
  ora una dissolvenza nel tempo invece di una miscela del primo frame: attacco 2 ms in tutte le qualità.
- **AUTO LEVEL:** integratori uguali per ingresso e uscita, fermi nelle pause. Loudness media 0.0 LU in Auto e −0.1 nel phase
  vocoder, dove la 0.2.0 perdeva fino a 3.3 e 6.3 LU a +12 st.
- **Automazione:** il rapporto di trasposizione letto a fine frame arrivava sul contenuto 28 ms prima in High Quality e 71 in
  Offline Master (LFO su un tono fermo); letto 21 ms dopo il riferimento compensa la levigatura e resta entro 7 ms.
- **Impostazioni neutre:** in Vocal, a 0 st, la 0.2.0 restituiva una forma d'onda spostata di una frazione di periodo (differenza
  +5 dB rispetto all'ingresso, inudibile da sola ma non in miscela). Ora passa l'ingresso ritardato, in ogni modalità.
- **Voci basse:** con le armoniche separate dai minimi quadrati bastano 2.2 bin di spaziatura. Errore dei formanti a
  55–82 Hz in Balanced: 13.7–23.3 → 0.7–1.4 dB. Il suggerimento High Quality per le voci basse non serve più.

### 5. Tracciamento: ottave

Strumento nuovo (`zpitch_trackbench`, 9.6 ore di audio in due minuti) e PTDB-TUG, con dieci parlanti per lo sviluppo e dieci
mai guardati prima della fine. Allineamento del riferimento cercato (+28 ms, errore mediano 8.0 cents).

- Sullo sviluppo la 0.2.0 sbaglia ottava nell'1.41 % dei frame, due volte su tre verso il basso: la valle a due periodi è un
  po' più profonda perché i periodi si alternano leggermente.
- Decisione su un frame, regressione logistica: solo le valli 1.7–1.9 % di errore, con armoniche dispari/pari 1.3 %, con il
  registro della voce 0.9 %.
- La **differenza** tra le valli funzionava sul parlato e peggiorava il canto (0.62 → 0.64 %): su una voce acuta pulita, con la
  seconda armonica dominante, preferiva l'ottava sopra. Con il **rapporto** 0.50 %.
- Un registro che pesa troppo blocca la voce un'ottava lontano: oltre un certo peso gli errori risalgono.

Esito: sviluppo 1.41 → 0.80 %, parlanti mai usati 3.16 → 2.63 % (uomini 1.05 → 0.42, donne 4.98 → 4.54). Sui mai usati il
guadagno è minore: tre voci roche hanno il 4–7 % di errori verso l'alto, dove il laringografo legge metà frequenza.
Non ho ritoccato i pesi dopo aver visto quei numeri.

### 6. CPU

FFT radix-4 con SSE2 (coppia diretta e inversa di 16384 punti in 173 µs), un solo sistema per canale invece di tre, formanti
rinnovati ogni 10.7 ms invece che a ogni frame. Le finestre di tutte le qualità sono calcolate in `prepare()`.

### 7. Tracce dei formanti: due sulla stessa formante

Trovato guardando l'immagine per il README, dove F1 e F2 d'uscita erano sovrapposte. Ogni traccia cercava da sola la stima più
vicina: una formante mancata per due frame portava la sua traccia su quella accanto, e da lì in poi le due restavano unite.
C'era già nella 0.1.1.

- Nel monitor due formanti d'uscita coincidevano nell'84.6 % dei frame vocali (40 file di VocalSet, ±5 st); ora nello 0.1 %.
- Sul suono, con +9 dB su una formante alla volta (25 file): F3 GAIN e F4 GAIN avevano in comune l'87 % dell'effetto, F1 e F2 il
  57 %. Ora il 16 e il 26 %, e i quattro guadagni sono centrati a 675, 1320, 2750 e 3800 Hz.
- Sulla vocale sintetica, stabile, non si vedeva nulla: F1–F3 rispondevano già bene. F4 lì non viene trovata, né prima né ora.
- Effetto sulla modalità Adaptive, che allunga lo smoothing quando le formanti d'uscita si muovono più di quelle d'ingresso:
  attivo nel 17.1 % dei frame, ora nel 19.1 %. Con i controlli per formante a zero l'uscita cambia di poco (differenza mediana
  −77 dB in Auto, −35 nel vocoder) e le misure su VocalSet non si spostano.

L'errore d'inviluppo del monitor contava anche il guadagno di AUTO LEVEL: tolto.

### 8. Risultati finali

Criteri e tolleranze fissati sulla 0.2.0 e mai cambiati. Tutto misurato sul binario pubblicato.

**Materiali non vocali, fase, volume** (`material_eval.py`, 783 confronti): 576 migliorano, 206 restano nella tolleranza, 1 ne
esce. È il livello delle parziali di una quinta grave a +12 st in High Quality (1.92 → 2.46 dB): due parziali deboli a 5.8 Hz
l'una dall'altra vicino a 10 kHz. L'energia fuori posto dello stesso accordo è scesa da −51 a −62 dB.

**Segnali sintetici** (`validate.py`): solo miglioramenti. Vocoder in Balanced: 108 casi su 108 entro 0.003 cents, 55 Hz compresi
(prima 101 entro 1 cent e 3 senza periodicità misurabile).

**Voce registrata** (`compare_runs.py`, 200 file, 3200 render): 64 misure migliorano, 12 escono dalla tolleranza.

| Segnalazione | 0.2.0 → 0.3.0 | Che cosa succede |
|---|---|---|
| Livello, Auto a +12 st e vocoder a ±12 st (3) | −3.7, +0.8, −6.5 → 0.0, +0.1, 0.0 dB | È AUTO LEVEL. Il comparatore, fissato prima, si aspetta il calo |
| Inviluppo a terzi d'ottava, Auto a +12 st | 6.85 → 7.25 dB | File per file la variazione mediana è 0.00 dB (26 file salgono e 24 scendono di oltre 0.5). La mediana del gruppo cade nel vuoto tra voci gravi (3–6 dB) e acute (9–12) |
| Lo stesso, scale veloci e forti | 6.93 → 8.00 dB | 19 file su 20 cambiano di meno di 0.5 dB; il ventesimo sta a cavallo della mediana. Sui picchi delle armoniche: 2.06 → 2.05 dB |
| Lo stesso, vocoder a +12 st, voci soffiate | 12.4 → 13.5 dB | Il residuo alla nota originale scende da −38 a −56 dB: le bande senza armoniche sono più vuote, e la distanza in dB le conta |
| Click, vocoder a −12 st | 0 → 5 in 200 render | Impulsi glottici di voci ruvide, prima spalmati, a pochi ms da quelli dell'ingresso |
| Errore fine, lip trill in Auto a −5 st | 10.7 → 12.0 cents | Sugli stessi frame 10.87 → 10.93 |
| Errori grossolani, lip trill in Auto a −12 st | 51.0 → 52.2 % | In entrambe lo stimatore aggancia il ritmo del trillo (32–37 Hz), non la nota |
| Errori grossolani ed errore fine, lip trill con il vocoder a −12 st (2) | 8 → 40 %; 9.9 → 11.8 cents | Idem: cercando da 45 Hz in su gli errori sono 4.9 → 2.0 %. L'errore fine resta sotto quello di una trasposizione perfetta (16.9) |
| Errore fine, parlato con il vocoder a −12 st | 6.7 → 8.2 cents | Una trasposizione perfetta (ricampionamento) ne misura 11.6: sotto quella soglia vince chi liscia di più |

**Errori grossolani in Auto e PSOLA a ±5 st**, dentro la tolleranza ma sempre nello stesso verso (0.80 → 0.92 % in PSOLA a −5):
un confronto appaiato su 100 file dà frame giusti dal 75.5 al 76.1 % e frame rimasti alla nota d'ingresso dallo 0.70 allo
0.42 %. Quattro su cinque dei nuovi frame sbagliati prima non erano nemmeno periodici, quindi non contavano.

**CPU.** Le due versioni a turni sullo stesso PC, il valore più basso di sei: la 0.2.0 ridà i numeri pubblicati, quindi la misura
regge anche con altri programmi aperti. In quota di un core a 48 kHz: vocoder in Balanced 10.2 → 5.3 %, High Quality
10.3 → 7.4, Ultra 17.7 → 8.3, Offline Master 18.6 → 14.6; ibrido in Balanced 10.9 → 6.1. Low Latency costa 7.3 % invece del 3.2
del granulare che sostituisce. PSOLA e granulare: 3.1 e 2.9 % (prima 3.3 e 3.1).
