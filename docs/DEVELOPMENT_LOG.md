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

## 2026-12-21 — Release 0.4.0: formanti del vocoder sulla voce vera, Auto a 42.6 ms, voci roche

Due richieste. **Formanti del phase vocoder sulle voci vere:** se arrivano al livello di PSOLA, Auto può usare il vocoder e la
latenza predefinita scende da 82.2 a 42.6 ms. **Voci roche e vocal fry:** lì restavano quasi tutti gli errori d'ottava.
Prima di toccare il motore è stata fissata una misura nuova, `Analysis/Python/voice_eval.py`, con criteri e tolleranze
misurati sulla 0.3.0 (`Analysis/Reports/baseline_v0.3.0/voice.json`); i comparatori esistenti (`compare_runs.py`,
`material_eval.py`) e le loro tolleranze non sono cambiati.

### 1. Perché il vocoder sbagliava i formanti

Nel modo armonico l'armonica m dell'uscita veniva dall'armonica m dell'ingresso, corretta con il guadagno
`G = E_t − E(f/r)`. Un'ottava sotto, 3 kHz venivano dai 6 kHz dell'ingresso, 40–60 dB più deboli: la correzione arrivava al
suo limite e sulle voci sintetiche (tratto noto) l'errore dei livelli era 29.8 dB, la fase 44°. Sul canto registrato
7.3 / 6.5 / 5.3 / 5.9 dB a −12 / −5 / +5 / +12 contro 4.2 / 3.8 / 3.0 / 1.7 di PSOLA (prima misura, un file ogni sette).

### 2. Ricostruzione dall'inviluppo

L'armonica m nasce da ciò che l'ingresso ha **alla stessa frequenza** (`docs/MATHEMATICS.md`, 3.1.5).

- **Interpolazione.** Studio sulle armoniche di un tratto esatto: cubica nel dominio logaritmico più fase minima 0.7–0.8 dB e
  4–6° sulle voci gravi, 2.2–3 dB su quelle acute; PSOLA in teoria 1.2–1.6 dB e 10–12°; il metodo di fase della 0.3.0 28–45°.
- **Fase e impulsi.** Con `u λ` gli errori della f0 si elidono e gli impulsi d'uscita restano dove sono quelli d'ingresso.
  **Ipotesi scartata:** trattare λ come un ritardo nel tempo. L'errore fine di pitch saliva da 4.7 a 7.0 cents a +12 e da 3.1 a
  8.0 a −12.
- **Rumore e lacune.** Il primo riempimento delle lacune era coerente e a +12 rifaceva le vecchie armoniche dispari: ora ha fase
  nuova a ogni frame e il guadagno esatto di frame non coerenti (circa 2 con sovrapposizione 4, al posto di un √2 stimato). Il
  fondo si misura nel terzo centrale delle lacune; dove il vibrato spazza un'armonica, più in basso.
- **Riempimento sulle ottave esatte al 45 %.** Pieno, a +12 il respiro torna al livello giusto (spettro a lungo termine contro
  l'ideale delle voci sintetiche 4.69 → 2.25 dB), ma su 50 file di VocalSet i frame rimasti alla nota d'ingresso salgono dal 6.0
  al 6.7 % (0.3.0: 5.2) e quelli giusti scendono dal 93.4 al 91.1 %. Resta al 45 %.
- **Sotto la prima armonica** l'inviluppo scende di 6 dB per ottava (radiazione dalle labbra): spettro a lungo termine a −12 st
  3.87 → 3.57 dB.
- **Ipotesi scartate, senza guadagno:** densità di potenza costante (armoniche ×√r: a −12 st 3.87 → 4.02 dB); spostamento
  frazionario delle modulazioni (sinc a 8 punti); aggiornamento di λ pesato dalla coerenza; sovrapposizione 8 sui trilli; minimi
  quadrati con chirp (residuo nelle lacune −36.9 → −37.2 dB).

### 3. Voci roche: l'ottava

- La griglia sale quando mancano le armoniche dispari e scende quando a metà strada ci sono parziali e il segnale si ripete
  meglio dopo due periodi. Prime versioni: discesa a cascata (181 → 90 → 45 → 22 Hz), da cui i limiti (un'ottava dal tracker,
  risoluzione sufficiente, confronto con la vicina più forte); λ che saltava di π con l'alternanza, da cui i passi di due.
- Falsa alternanza su voci normali: t di Student su almeno cinque dispari, uniformità, stato "abbassata". Il testimone nel
  tempo prima stava nel tracker (tolto, tracker invariato), poi nel motore (`alternationAt`).
- **Regressione trovata dal confronto sugli accordi:** una triade maggiore nella modalità predefinita passava da −41…−52 a
  −23…−25 dB, presa per una voce roca sul periodo comune. Ora un accordo ha alcune dispari piene e altre assenti e resta al
  modo generico: accordi identici alla 0.3.0.

### 4. Fry reali: due difetti trovati dopo il primo giro

Il primo binario completo dava su VocalSet più frame giusti sul fry ma anche più frame all'ottava sbagliata (a +12 st 2.61 →
4.82 % dei frame vocalizzati d'ingresso).

- **Griglia rimasta un'ottava sotto.** Su un file il tracker leggeva il doppio periodo del fry; quando l'alternanza finiva
  risaliva, ma la griglia no: il confronto con il tracker ignora le ottave e la regola di salita vuole le dispari 30 dB sotto,
  mentre il respiro le tiene a −15…−27. Ricostruito come armoniche, il respiro diventava una sottoarmonica. Regola nuova:
  risalire quando per 20 ms il segnale si ripete dopo mezzo periodo della griglia meglio che dopo uno intero (quota alternante
  sotto −0.005) e le dispari stanno almeno 6 dB sotto. Frame all'ottava sbagliata sul fry: 1.99 / 2.12 / 3.14 / 4.82 →
  1.87 / 1.82 / 2.35 / 4.40 %.
  - **Soglia scartata:** +0.0015 (una voce sintetica perfettamente periodica dà +0.002). Sui fry veri peggio in discesa (1.98 e
    1.93 %).
  - Il test unitario nuovo copre la via della griglia abbassata dal motore; quella del tracker non si riproduce con segnali
    sintetici e la prova resta la misura su VocalSet.
- **Respiro forte tra le armoniche.** La regola della 0.3.0 (parziali tra le armoniche sopra −14 dB) manda la voce al modo
  generico, dove i picchi del rumore diventano parziali stabili a metà tra le nuove armoniche: a +12 st un file passa da 0 a 23
  frame letti un'ottava sotto. **Ipotesi scartata:** far uscire dal modo armonico solo un parziale fermo (un'altra nota). Il file
  scende a 6, ma in discesa il totale peggiora (2.07 / 1.96 contro 1.87 / 1.82 %): altrove il modo generico conservava
  sottoarmoniche irregolari vere. La regola resta quella della 0.3.0.
- **Che cosa resta.** Margine della lettura d'ingresso (`r(T)/r(2T)` contro la soglia dell'NCCF): sul 7 % di tutti i frame è al
  limite, sui frame all'ottava sbagliata il 30–45 % (0.3.0: 33–38 %). A +12 st i nuovi errori cadono per lo più dove la lettura
  d'ingresso è chiara: un eccesso reale, sparso su molti file e con cause diverse, documentato tra i limiti.

### 5. Trilli labiali

Nella 0.3.0 il vocoder lasciava il modo armonico durante i trilli. Nel modo generico però l'inviluppo dei trilli misura
6.5 / 5.9 / 5.6 / 6.5 dB contro 5.2 / 4.3 / 4.3 / 4.5 nel modo armonico (PSOLA 4.8 / 4.4 / 3.9 / 3.6): restano armonici.
Le bande laterali della modulazione oltre un quarto di spaziatura erano trattate come rumore e tagliate; durante un trillo
ora appartengono all'armonica fino a metà spaziatura. Correlazione della modulazione a 15–45 Hz 0.78 → 0.83 (PSOLA 0.84),
frame sbagliati 12.96 / 1.11 / 4.30 / 4.88 → 12.89 / 0.88 / 2.45 / 4.44 %, inviluppo invariato o migliore.

### 6. Click, spettro a lungo termine, volume: che cosa misurano

- **Click un'ottava sotto** (default 10 → 210, vocoder High 5 → 446): su sette voci sintetiche la trasposizione ideale conta 6
  eventi, spostata di 0.4 / 0.8 / 1.2 ms 52 / 242 / 264, il motore 317, PSOLA 0. Il rilevatore conta impulsi glottici nitidi che
  non cadono nello stesso millisecondo di quelli d'ingresso.
- **Spettro a terzi d'ottava contro l'ingresso.** Sulle voci sintetiche la trasposizione ideale dista 6–11 dB dal proprio
  ingresso. Contro l'ideale (bande entro 60 dB): vocoder 0.83 / 1.32 / 2.17 / 4.69 dB, PSOLA 1.29 / 1.18 / 1.62 / 3.91, vocoder
  0.3.0 25.7 / 9.0 / 3.3 / 8.2. In salita pesa il respiro tra le armoniche (punto 2).
- **Pavimento a −90 dB.** Per tenere stabile la cubica nessuna armonica scende oltre 90 dB sotto la più forte: su vocali sintetiche
  con inviluppi a −150 dB nascono armoniche a −94 dBFS dove l'ideale non ha nulla. Inudibile e assente nelle voci vere: non
  cambiato.
- **Volume senza AUTO LEVEL.** Default −2.4 / −0.8 / −2.7 / −3.3 → +2.2 / −0.1 / −2.7 / −3.5 LU: un'ottava sotto le armoniche
  sono il doppio, ciascuna al livello dell'inviluppo. Con AUTO LEVEL lo scarto medio resta 0.06–0.32 LU; 3 render su 192
  superano 0.5 LU (al massimo 0.91).
- **Sovrapposizione.** Con otto frame invece di quattro (come in Transparent) l'inviluppo a +12 st sul canto registrato scende da
  2.53 a 1.93 dB (50 file), ma il respiro cala di 1.5 dB e la CPU in Balanced sale da 6.0 a 7.6 %: non adottato.

### 7. CPU

Le due versioni a turni, il valore più basso di sei, 48 kHz, quota di un core: PSOLA e granulare non cambiano (3.1 e 2.8 %),
quindi la misura regge. Vocoder in Balanced 5.2 → 5.9 %, High Quality 7.4 → 8.0, Ultra 8.4 → 9.7, Offline Master 15.1 → 16.5,
Low Latency 7.0 → 9.2; ibrido in Balanced 6.0 → 6.7. Il predefinito passa dall'ibrido (6.0 %) al vocoder (5.9 %).

### 8. Risultati finali

Criteri e tolleranze fissati prima, mai cambiati. Tutto misurato sul binario pubblicato.

**Voce** (`voice_eval.py`, 820 confronti): 539 migliorano, 255 restano nella tolleranza, 26 ne escono. Sono il respiro tra le
armoniche in salita (−0.4 → −3.1 dB a +5 st sulle voci sintetiche, −6.1 → −8.5 a +12 sul canto), l'inviluppo del canto a +12 st
(1.64 → 2.30 dB; PSOLA 1.52) e, in Low Latency, il rumore a −12 st sulle voci sintetiche (0.4 → 3.6 dB) e l'ottava roca a −5 st
(1.3 → 2.2 dB); il parlato roco a +12 st (5.1 → 6.0 dB, PSOLA 4.5).

**Voce registrata** (`compare_runs.py`, 200 file, 3200 render): 128 misure migliorano, 46 escono dalla tolleranza. Di queste 34
sono lo spettro a lungo termine e i click (punto 6); le altre sono gli errori grossolani a +12 st (0.97 → 1.45 % dei frame
validi, frame giusti 91.7 → 96.3 % dell'ingresso), sul fry a +12 e sui trilli (punti 4 e 5), il vocoder High a −12 st
(1.13 → 1.56 %) e l'errore fine del parlato a +5 st con il vocoder High (4.6 → 5.8 cents).

**Materiali non vocali, fase, volume** (`material_eval.py`, 783 confronti): 13 migliorano, 767 restano, 3 escono: il volume con
AUTO LEVEL di tre file (punto 6). Accordi, strumenti, attacchi e relazioni di fase hanno gli stessi valori della 0.3.0.

**Segnali sintetici** (`validate.py`): solo miglioramenti; preservazione dei formanti sulla vocale /a/ 0.0–1.9 dB fino a ±12 st.

## 2026-12-22 — Release 0.4.1: le regressioni della 0.4.0

Richiesta: nessuna regressione contro la 0.3.0. La 0.4.0 ne dichiarava 75 (26 di `voice_eval.py`, 46 di `compare_runs.py`, 3 di
`material_eval.py`) e un vocoder più caro dell'8–15 % (un terzo in Low Latency). Stessi comparatori, stessi criteri, stesse
tolleranze. Regola seguita: ogni segnalazione si corregge, oppure si dimostra che anche la **trasposizione ideale** viene
segnalata allo stesso modo (`Analysis/Python/artefacts.py`, punto 8).

### 1. Click un'ottava sotto

Default 10 → 210 → 4 eventi su 200 registrazioni (0.3.0 → 0.4.0 → 0.4.1), vocoder High Quality 5 → 446 → 2. Nella 0.4.0
erano stati attribuiti al rilevatore. Erano due difetti veri:

- **Impulsi fuori posto.** La rotazione comune partiva dove capitava la fase della griglia: gli impulsi d'uscita stavano fino a
  1.9 ms da quelli dell'ingresso, sempre dalla stessa parte. Ora all'aggancio partono dagli impulsi dell'ingresso: su una voce
  sintetica a 100 Hz lo scarto è 0.00 ms e gli eventi passano da 254 a 0.
- **Rumore reso coerente.** Un'armonica alta fatta per metà di respiro, ricostruita tutta con le fasi del tratto, diventa un
  impulso nitido. La sua quota di rumore riceve ora fasi nuove (`docs/MATHEMATICS.md`, 3.1.5), con lo stesso fondo corretto del
  riempimento: senza la correzione restavano 10 e 6 eventi.

**Scartato:** fasi nuove anche al rumore tra le armoniche un'ottava sotto (tornavano raffiche nella banda alta, voce belt 1 → 5).
Fino a −7.5 st invece servono (punto 3).

### 2. Inviluppo del canto un'ottava sopra: otto frame per la voce, quattro per il resto

Con otto frame per durata l'inviluppo del canto a +12 st passa da 2.30 a 1.86 dB (PSOLA 1.52). Applicati a tutto spostavano di
2 dB una decima larga tra gli accordi. Ora li usa solo una voce ricostruita: accordi, rumore e consonanti restano sulla
griglia di quattro (un hop sì e uno no) e danno gli stessi valori della 0.4.0.

### 3. Respiro tra le armoniche

- **In salita** le lacune erano riempite al 70 %, al 45 % sulle ottave. Il fondo è letto basso, e contro l'ideale delle voci sintetiche
  il valore giusto è 1.25 in ampiezza (1.0 in Low Latency): da −3.1 a +0.2 dB a +5 st, da −9.6 a 0.3 a +12.
- **A −5 st** otto frame toglievano 1.7 dB di respiro: copiato con la rotazione dell'armonica più vicina non è coerente da un
  frame all'altro. Con fasi nuove torna a −0.5 dB sul canto.
- **Un'ottava sopra il pieno riporta il pitch vecchio**, perché le lacune cadono sulle vecchie armoniche: su 30 trilli sintetici i
  frame giusti scendevano dal 97 all'80 %. **Scartato:** metà riempimento su quelle armoniche a tutte le frequenze (respiro a +12 st
  su vibrato e scale forti fino a −6.1 dB). Quello che si legge come vecchio pitch è solo il respiro sotto 1.5 kHz, tra armoniche
  forti: sopra il riempimento è pieno, sotto il centro della lacuna ne riceve metà. La quota è stata scelta così:

  | Respiro nel centro delle lacune basse, +12 st | Spettro a lungo termine dall'ideale | Fry, frame giusti | Lip trill, frame giusti |
  |---|---|---|---|
  | 0.3.0 | 4.4 dB | 87.4 % | 45.3 % |
  | niente | 6.6 dB | 89.7 % | 77.1 % |
  | **metà** | **2.0 dB** | **88.3 %** | **71.9 %** |
  | 0.7 | 1.5 dB | 87.5 % | 68.1 % |
  | tutto | 1.2 dB | 86.0 % | 62.1 % |

  "Niente" era già stato valutato per intero prima di confrontarlo con l'ideale: la valutazione è servita a scartarlo.

### 4. Trilli labiali

- La lettura della `f0` nel vocoder seguiva le bande laterali del trillo e sbagliava fino a due semitoni: ora comanda il tracker,
  e ogni armonica si sposta intera con le proprie bande laterali.
- La guardia contro le armoniche spazzate dal vibrato usa la pendenza della `f0`, che nei trilli era tenuta a zero: la guardia era
  spenta, e il "fondo" delle lacune erano bande laterali. Con una pendenza minima del 3 % per mezzo frame e il riempimento a tre
  quarti i trilli sintetici tornano al 98.6 % di frame giusti (ideale 99.2), quelli registrati a +12 st dal 45.3 % della
  0.3.0 al 71.9 %.

### 5. Vocal fry un'ottava sopra

I frame sbagliati sono stati classificati uno per uno (264 su 5600 circa): verso l'alto o verso il basso, tipo di frame, ottava
della griglia, esito della 0.3.0 nello stesso punto.

- **Causa trovata.** Quando la griglia sta sull'ottava bassa, una dispari quasi assente veniva alzata all'inviluppo con tutti i
  dintorni, respiro compreso, fino a +26 dB: l'alternanza è una media su sette dispari, levigata nel tempo, e correggeva troppo
  poco. Ora l'alternanza profonda vale dal primo frame e la valle che resta a una singola dispari è limitata a 6 dB.
- Frame giusti 87.4 → 88.3 % (0.3.0 → 0.4.1).
- **Scartati, tutti misurati:** fasi casuali in salita; tetto al guadagno sotto la fondamentale; alternanza senza soglia; meno
  riempimento quando i periodi alternano; sottrazione spettrale sulle dispari; guadagni separati per lobo e respiro; livello
  normalizzato con il rapporto d'energia (voci roche sintetiche 0.55 → 2.84 dB); decisione d'ottava più rapida (265 frame
  sbagliati contro 260).

### 6. AUTO LEVEL

Tre registrazioni uscivano di oltre 0.5 LU. Con le formanti ferme il volume perso dipende dalla dinamica (soprano in messa di voce a
+12 st: −11 dB nel piano, −4 nel forte) e l'integratore da 0.5 s restava indietro. Con 0.2 s le segnalazioni spariscono; con
0.2 s su tutto, però, i battimenti di una triade minore modulavano il guadagno (+1.2…2.3 dB di energia fuori dai parziali): i
0.2 s valgono solo mentre il vocoder ricostruisce una voce.

**Difetto introdotto e trovato dai test prima del rilascio:** lo stato "voce" era letto una volta per blocco dell'host, quindi
l'uscita dipendeva dalla dimensione dei blocchi. Ora si legge ai tick di controllo; il test sulle cinque configurazioni è di nuovo
esatto.

### 7. CPU

- FFT con parte reale e immaginaria separate, due farfalle per istruzione SSE2; finestra del cepstrum e parte della ricostruzione
  comune ai canali calcolate una volta: uscita identica al bit su 308 render.
- Inviluppo: uno spettro logaritmico e il suo cepstrum sono reali e simmetrici, quindi due trasformate coseno su FFT di N/2 punti
  sostituiscono due FFT di N (Press et al., *Numerical Recipes*, 12.4.2). Scarto dalla definizione 7e-14; 296 render su 308
  identici al bit, gli altri entro 9e-10. Era il 17 % del costo del vocoder in Balanced.
- Fase minima del tratto rinnovata ogni 10.7 ms invece che a ogni frame.
- Monitor dell'editor calcolati solo mentre l'editor li legge.
- Cicli di thread contro la 0.3.0, stesso segnale, le due versioni a turni: a 48 kHz tra 0.95 (vocoder in Balanced) e 0.59; il
  predefinito 0.81, Low Latency 0.83, Offline Master 0.73. Il caso più vicino è 0.93 a 44.1 kHz e 0.81 a 96. I cicli non
  dipendono da ciò che gira accanto (`zpitch_perf --cycles`); le quote di core pubblicate per la 0.4.1 sono quelle della 0.3.0
  per questi rapporti. PSOLA e granulare scendono perché con l'editor chiuso i monitor non si calcolano più.

### 8. Segnalazioni che dipendono dalla misura

L'ideale, misurato allo stesso modo: segnali sintetici di cui è nota la trasposizione, oppure le registrazioni trasposte esattamente.

| Segnalazione contro la 0.3.0 | Prova |
|---|---|
| Lip trill a −12 st, errori grossolani | il ritmo delle labbra (20–35 Hz) non si traspone, e il lettore cerca da 30 Hz in su: sull'ideale con labbra a 28 Hz sbaglia il 99.7–100 % dei frame. La 0.3.0 in Transparent passa perché dimezza il ritmo |
| Spettro a lungo termine | l'ideale dista 6–11 dB dal proprio ingresso. Dall'ideale: 0.8 / 1.2 / 1.6 / 2.0 dB contro 1.4 / 1.4 / 1.7 / 4.4 della 0.3.0. Sulle registrazioni: punto 10 |
| Low Latency a −12 st, rumore | misurato contro le armoniche d'uscita, che nella 0.3.0 erano 15–48 dB fuori posto; ora sono entro 0.8 dB |
| Vocal fry a +12 st, errori grossolani | 4.48 % contro 2.86 della 0.3.0. Le stesse registrazioni trasposte **esattamente** (ricampionate, formanti rimesse a posto, nessun pitch shifter) ne danno 5.06; su 40 fry sintetici l'ideale 31.7, il motore 23.5 |
| Vocal fry a +12 st, inviluppo | 2.87 dB contro 1.85. Su fry sintetici l'ideale 6.85, il motore 4.71, la 0.3.0 4.30: la misura conta come errore l'alternanza dei periodi trasposta |
| Parlato a +5 st, errore fine | il comparatore prende per vera la lettura dell'ingresso, che sul parlato sbaglia di 13.1 cents contro il laringografo. Su parlato sintetico, contro la lettura dell'ingresso: ideale 7.2 cents, 0.3.0 4.3, motore 6.4; contro l'altezza vera: 9.1, 9.2, **8.7**. Il vocoder della 0.3.0 copiava anche gli errori della lettura |

**Il lettore di altezza ha un margine proprio:** la stessa registrazione di fry, riletta dopo un'equalizzazione lieve che non
tocca l'altezza, cambia ottava nello 0.5–3.0 % dei frame (canto normale 0.1–2.5 %).

### 9. Low Latency un'ottava sotto, contro la 0.4.0

Rumore delle voci sintetiche a −12 st 3.55 → 4.61 dB, limite 4.55. Il comparatore usa una sola realizzazione del respiro; su otto, voce per voce, la media è 3.29 → 3.23: nessuna differenza. **Scartati:** levigare fasi o livelli misurati, tenere ferme le fasi casuali, limitare la modulazione alla
spaziatura d'uscita, togliere il residuo: tutti peggio.

### 10. Risultati finali

| Confronto | Contro la 0.3.0 | Contro la 0.4.0 |
|---|---|---|
| Voce registrata (`compare_runs.py`, 200 file, 3200 render) | 108 migliorano, 20 segnalate | 45 migliorano, 0 segnalate |
| Voce (`voice_eval.py`, 820 confronti) | 581 migliorano, 237 uguali, 2 segnalate | 131 migliorano, 688 uguali, 1 segnalata |
| Materiali, fase, volume (`material_eval.py`, 783 confronti) | 15 migliorano, 768 uguali, 0 segnalate | 1 migliora, 782 uguali, 0 segnalate |
| Segnali sintetici (`validate.py`) | 24 migliorano, 0 segnalate | 0 segnalate |

Le 22 segnalazioni contro la 0.3.0 (75 nella 0.4.0) sono quelle del punto 8: 16 dello spettro a lungo termine, 2 dei trilli a −12 st, 2
del fry a +12, 1 del parlato, 1 di Low Latency. Per lo spettro a lungo termine l'ideale è stato misurato anche sulle registrazioni:
trasposte esattamente distano dal proprio ingresso 8.0 dB a +5 st e 9.7 a +12, il motore 7.9 e 8.6. In 15 casi su 16 anche la
trasposizione esatta supera la tolleranza; nel sedicesimo (scale con vibrato, +12 st) no, ma lì il motore è più vicino a essa della
0.3.0 (5.5 contro 6.0 dB, in 14 registrazioni su 20).

**Come è stato misurato.** Le righe di PSOLA, del granulare e del ricampionamento vengono dalla 0.4.0: su 160 render di 20
registrazioni l'uscita dei due motori è identica campione per campione. In Vocal, Auto è il phase vocoder (1300 righe su 1300
uguali nella 0.4.0): una misura vale per entrambi. Gli shift verso l'alto sono stati misurati sul motore pubblicato; quelli verso il
basso su quello prima delle ultime due modifiche, che non li toccano (metà respiro nelle lacune basse: 154 render su 154
identici; trasformate coseno: scarto massimo 9e-10).

## Release 0.5.0 (2026-12-23)

Richiesta: ottava sotto più nitida, nota fissa (effetto robot) e glide tra le note, nessuna regressione.

### 1. "Dal 75 all'81 %": il traguardo era sbagliato

Sulle 200 registrazioni un'ottava sotto il 75 % dei frame sta entro 50 cents dall'obiettivo; ricampionate esattamente, l'81 %. Sembrava un
margine di sei punti. Non lo è: il ricampionamento rallenta della metà anche il vibrato e i passaggi tra le note, e un vibrato
lento si legge meglio. Contro l'ideale vero (stesso vibrato, metà altezza), voci sintetiche con vibrato di ±110 e ±60 cents e scale:

| Frame giusti a −12 st | ±110 cents | ±60 cents | Scale |
|---|---|---|---|
| Ideale | 47 % | 70 % | 78 % |
| 0.4.1 | 47 % | 70 % | 78 % |
| 0.3.0 | 43 % | 66 % | 73 % |

La nitidezza dei periodi, senza vibrato, è già quella dell'ideale (rumore tra le armoniche −3.1 / −3.7 dB contro −3.4 / −4.8). Un inviluppo
ricavato da più frame, provato su carta, guadagna 0.08 dB e perde sulle voci gravi: scartato. Il difetto stava altrove.

### 2. La banda alta che cade per 50–150 ms

Le misure usate finora sono mediane sul tempo e le registrazioni cantano quasi tutte /a/. Cercando nel tempo, su altre vocali, sono usciti
quattro difetti, uno nato con la 0.4.0 e tre più vecchi. Tutti fanno uscire la voce dal modo armonico o ne sfasano la banda alta.

| Difetto | Causa | Rimedio |
|---|---|---|
| /i/, /e/ a 220 Hz: −80 dB sopra 2.6 kHz a −12 st, −36 a −5 (dalla 0.4.0) | armoniche 30–40 dB sotto la più forte tra due formanti lontane prese per le armoniche mancanti di un accordo | manca solo ciò che non supera di 10 dB le lacune accanto |
| Cali di 9–17 dB per 10–20 ms mentre la vocale cambia, voci gravi | la formante che passa sulle armoniche forti ne gira la fase: altezza letta male di 30 cents | seconda lettura, che conta di più le armoniche alte |
| Rombo, ronzio, fiato sotto la fondamentale: banda alta persa per un terzo del tempo | un parziale forte sotto la fondamentale passava per una seconda nota | sotto 160 Hz non conta; tra 160 e 350 Hz solo se c'è qualcosa anche tra le armoniche |
| Lo stesso, con il tracker che legge un terzo dell'altezza | tre periodi letti come uno sopra il rombo | la voce in corso non gli crede se tra le sue armoniche non c'era nulla |

Risultati (`vowel_eval.py`), un'ottava sotto, 0.3.0, 0.4.1 e 0.5.0:

| | 0.3.0 | 0.4.1 | 0.5.0 |
|---|---|---|---|
| 144 voci sintetiche che cambiano vocale | 2290 ms | 4540 ms | 1850 ms |
| 150 registrazioni di e, i, o, u | 5450 ms | 4750 ms | 1880 ms |
| 80 registrazioni soffiate di i, u | 1340 ms | 1240 ms | 620 ms |
| Voce sopra un tono a 45 Hz (−10 dB), banda alta persa | 15 % | 31 % | 0 % |

Nelle registrazioni il disturbo sotto la voce sta quasi sempre a 43–90 Hz: fiato sul microfono e rumore di stanza. Con un disturbo forte quasi quanto la
voce cede il tracker, che non è stato toccato: un filtro davanti all'analisi va provato su fry e voci gravi.

**La seconda lettura: tre strade sbagliate prima di quella giusta.** Applicata a ogni voce peggiorava il parlato roco in Low Latency (+0.52 ± 0.12 dB
a +5 st, pesato sui frame). Escludere le voci con periodi alternati bastava a metà (+0.45), aggiungere la confidenza del tracker pure
(+0.32). Una prova statistica sull'accordo tra le armoniche alte (scarto diviso l'incertezza, togliendone una alla volta) toglieva quasi
tutto il beneficio. La mediana tra le due letture e il valore atteso rendeva neutro il parlato ma faceva andare l'altezza per inerzia sulle
voci gravi (buchi a 110 Hz 10 → 210 ms). Misurate le distribuzioni, il segnale c'era: dove le due letture differiscono, in una voce
pulita la seconda sta a 2 cents dal valore atteso (mediana; 13 al 95 %), nel parlato roco a 25. Creduta entro 6–12 cents, anche nella media degli
ultimi 50 ms, lascia il parlato come nella 0.4.1 (+0.01 ± 0.09) e tiene tutto il resto.

**Le regole sul rombo erano troppo larghe, e le mediane non lo dicevano.** La prima versione ignorava tutto ciò che sta sotto la fondamentale, non
credeva mai a un tracker che legge un terzo e triplicava la griglia di una voce che comincia con soli multipli di tre dal quarto posto in su.
I comparatori: nessuna segnalazione. Registrazione per registrazione (`compare_each.py`) sono usciti due guasti: una nota morbida a 450 Hz,
con la terza armonica sulla seconda formante, triplicata per 0.35 s (+1900 cents), e un fry in Low Latency agganciato alla griglia sbagliata
(inviluppo da 3.8 a 10.7 dB). La terza regola è stata tolta: non serviva. Le altre due valgono solo se tra le armoniche non c'è nulla, tranne
sotto 160 Hz, dove c'è solo rombo e ronzio.

### 3. Nota fissa e glide

Sei parametri nuovi in coda ai 36, spenti; pagina NOTE; 16 preset. Spenti, 308 render su 308 identici al bit. Il disegno è in
`docs/MATHEMATICS.md`, 3.5. Ciò che le misure hanno cambiato:

- **Altezza del vocoder, non del tracker**, letta al centro di ogni frame: con quella del tracker il vibrato passava per il suo ritardo.
- **Energia sparsa dal vibrato:** senza restituirla la banda alta perdeva 7 dB con ±110 cents.
- **Media a 40 ms** di livello e fase: un'armonica ferma legge un inviluppo che oscilla con la voce.
- **Compensare il ritardo comune** (`λ`) peggiorava in due versioni: tolto.
- **Granulare:** su una voce grave da 33 a 29 cents di scarto quando ogni testina usa il rapporto dell'istante che legge.

**Le registrazioni hanno mostrato ciò che le voci sintetiche nascondevano.** Tra due note di un arpeggio belt l'uscita saliva fino a 8 volte
l'ingresso. Tre cause, in quest'ordine:

1. il rapporto salta con l'altezza letta, il guadagno dei formanti era rinnovato ogni due frame: per un frame un guadagno di 40–48 dB,
   giusto per un altro rapporto, alzava ciò che restava fermo. Ora si rinnova a ogni salto;
2. "una voce o più note?" si decideva dopo aver fatto il guadagno, e la risposta "più note" cambiava il rapporto. Ora prima;
3. con canali diversi un'altezza letta male per tre frame svuota la riga dell'armonica: il suo guadagno saliva di 29 dB, e con esso il
   residuo accanto, che teneva tutta l'energia. Ora il residuo prende solo il guadagno dell'inviluppo.

Provato e tolto: far proseguire la voce per conto suo nei momenti incerti. Nel parlato portava i frame all'ottava sbagliata dall'1.3 al 9.1 %.

Il rumore tra le armoniche di una nota tenuta era 13–17 dB sopra l'ideale nella banda alta di una voce a 120 Hz con vibrato: le armoniche che
spazzano le lacune passavano per fondo. Letto nel punto più fermo degli ultimi istanti, 4–7 dB.

Sulle 18 voci sintetiche il rumore passa da +2.9 a −0.9 dB contro l'ideale (mediana). Sulle registrazioni sta entro 25 cents dalla nota il 99.8 % dei frame di
canto e il 97.6 % di quelli di parlato, con picchi al massimo 1.46 volte l'ingresso (1.6 per una trasposizione normale di −7 st).

### 4. Risultati finali

| Confronto | Contro la 0.3.0 | Contro la 0.4.1 |
|---|---|---|
| Voce registrata (`compare_runs.py`, 200 file, 3200 render) | 135 migliorano, 20 segnalate | 0 segnalate |
| Voce (`voice_eval.py`, 820 confronti) | 580 migliorano, 239 uguali, 1 segnalata | 12 migliorano, 808 uguali, 0 segnalate |
| Materiali, fase, volume (`material_eval.py`, 783 confronti) | 15 migliorano, 768 uguali, 0 segnalate | 783 uguali, 0 segnalate |
| Segnali sintetici (`validate.py`) | 24 migliorano, 0 segnalate | 0 segnalate |

Le 21 segnalazioni contro la 0.3.0 erano già tra le 22 della 0.4.1 (punto 8 di quel rilascio): anche la trasposizione ideale le dà. Registrazione
per registrazione, contro la 0.4.1: 68 frame sbagliati in meno e 162 giusti in più, inviluppo migliore di oltre 0.7 dB in 263 casi e peggiore in 6. I colpi un'ottava sotto
del vocoder in High Quality passano da 2 a 5 senza che ne nasca uno: agli stessi millisecondi, gli stessi impulsi di note belt stanno 25.2–25.9 dB
sopra la mediana invece di 24.7–25.5, e la soglia del contatore è 25.

**Come è stato misurato.** Il motore valutato è quello pubblicato. Le righe di PSOLA e del granulare vengono dalla 0.4.1 (160 render su 160 identici). La CPU non è stata rimisurata.

## Release 0.6.0 (2026-12-30)

Richiesta: Impronta, Respiro a tempo e Gusto dallo studio del 26 dicembre, al meglio, senza la minima regressione. Tutto è facoltativo e spento all'inizio: spento, 308 render su 308
identici bit per bit alla 0.5.0.

### 1. Impronta: il tetto T3, misurato

La regola dello studio era: si fa se toglie almeno 0.7 dB sopra 300 Hz e non peggiora sotto.

- **Prima sorpresa.** A metà tra due armoniche la curva di oggi sbaglia di 6–9 dB, non di 2–3. Ma quasi tutto è rumore: stanza e fiato spostano ogni armonica di 4–5 dB da un istante all'altro. Il primo confronto,
  istante per istante, diceva che un modello toglie 0.2–0.3 dB, cioè nulla. La misura giusta è l'errore sistematico, mediato per registrazione e frequenza: lì oggi
  si sbaglia di 3–4.5 dB e c'è da guadagnare.
- **Quante forme.** Una sola con 16 fattori: niente. Dieci con 4–12 fattori: meglio. Venticinque con 6: −0.8 dB sui cantanti di prova, −2.5/−3 sotto 1 kHz. Quaranta: lo stesso.
- **Quanto deve durare la registrazione.** Un secondo per vocale basta quanto venti. Dieci in tutto sono abbondanti.
- **Il canto libero non serve.** Un'impronta fatta con 10–80 secondi di canzoni non migliora la voce generale, a volte la peggiora. Per questo il plug-in chiede A E I O U e non offre "impara da questa traccia".
- **La prova onesta** è fare l'impronta con le vocali e cantare una canzone: funziona (cantanti di prova, voce a 300–420 Hz: 3.45 → 2.64 dB).
- **Sotto la prima armonica** la regola dei 6 dB per ottava sbagliava di 11–15 dB: un'ottava sotto la nuova fondamentale usciva troppo debole. Il modello ne sbaglia 7.
- **Estrapolare.** Fatta con una voce acuta, l'impronta non sa nulla sotto la nota più bassa, e il prior la riportava alla voce generale: nuova fondamentale peggio di prima (5.1 → 7.7 dB). Tenere lo scarto
  della nota più bassa rimette le cose a posto (5.6) senza toccare il resto. Un termine costante o uno più lungo nel prior non bastavano.

Sui quattro cantanti d'esame, mai usati per scegliere nulla, la regola è rispettata da 420 Hz in su (−1.0 e −1.3 dB); tra 300 e 420 Hz il guadagno è 0.4 dB, sotto 300 è 0.1–0.3.

**Nel motore.** Tre errori trovati provando:

1. lo scarto delle armoniche dal modello conteneva il volume della frase: 9 dB d'errore invece di 1. La curva del modello è definita a meno di una costante, e la costante va tolta prima di
   pesare lo scarto;
2. con la curva libera di cambiare a ogni frame le armoniche tremolavano: errore d'altezza da 3.4 a 4.4 cents a +5. Memoria della vocale 0.2 s e media di 60 ms: 3.2 (spento 3.0);
3. su voci gravi non c'è niente da aggiungere e qualcosa da perdere (0.1 dB): il modello entra tra 130 e 230 Hz.

Anche il banco di prova ha avuto il suo errore: ricostruire una voce acuta sommando armoniche interpolate ogni 10 ms ne sbagliava la banda alta di 16 dB. Il pettine esatto (media di `D` copie spostate di
`1/D` di periodo) lascia le armoniche vecchie entro 1.8 dB, come devono uscire.

### 2. Respiro a tempo

Misurato prima di scrivere: in 80 registrazioni l'indice del battito sopra i 3 kHz è 0.2–0.4, in tempo con gli impulsi. All'uscita della 0.5.0 è zero salendo, la metà a −5, e un'ottava sotto già quello di una voce vera
(ogni regione d'ingresso esce due volte).

- **Fase a scatti.** La prima versione teneva una fase costante attorno a ogni armonica: il salto cadeva a metà lacuna e annullava il battito proprio lì. Resa continua.
- **Rumore al posto del vibrato.** Trattare come fiato anche ciò che sta vicino a un'armonica scambiava per rumore le bande del vibrato (+2 dB di fiato, +0.4 dB d'inviluppo su una voce a 130 Hz). Ora lavora solo
  oltre un quarto di spaziatura, dove c'è fiato di sicuro.
- **Un'ottava sotto e in Low Latency scendendo** non serve: il fiato copiato pulsa già. Aggiungerne faceva battere troppo. Tolto.
- **Impulsi della banda, non della voce.** Con il riferimento preso dalle armoniche gravi le voci sintetiche tornavano perfette e le registrazioni no: nelle voci vere la banda alta non batte nello stesso istante.
  Preso il passo di fase di ogni banda, da 0.17 a 0.29 a −5 e da 0.01 a 0.13 a +5 (voci a 160–230 Hz).
- **Quanto è naturale.** Il battito cala con l'altezza: 0.39 a 100–160 Hz, 0.21 a 230–320, 0.08 a 420–560 (3–6 kHz). Salendo di un'ottava non c'è quasi nulla da rimettere, ed è giusto così.

A −12 il contatore dei colpi passa da 0 a 8 in una sola registrazione (messa di voce a 130 Hz): gli impulsi sono gli stessi, allo stesso millisecondo e livello (−18 contro −18 dB); scende il fruscio
tra l'uno e l'altro, e con esso la mediana su cui il contatore misura. La versione finale non tocca più quel caso.

### 3. Gusto

Provato su ascoltatori simulati prima di scriverlo. Cinque risposte invece di tre ("molto meglio") portano la distanza dalla preferita da 0.83 a 0.75 passi dopo otto domande; coppie più larghe a 0.69; coppie a caso si fermano
a 1.05. Due delle quattro manopole dello studio erano una sola: PRESERVE e FORMANT mettono le formanti nello stesso posto, e si sceglie il posto.

### 4. Risultati finali

Le tabelle sono in `docs/VALIDATION.md`, sezione 9. La CPU non è stata misurata (scelta del proprietario): a manopole spente il lavoro è quello della 0.5.0; accese si aggiungono, per ogni frame di voce, 25 sistemi 7 × 7
e il sorteggio del rumore. Nessun test d'ascolto.
