# ZYGOTE PITCH — Validazione su voce reale (VocalSet)

Generato il 2026-12-23 01:55 da `Analysis/Python/vocalset_eval.py` e `vocalset_report.py`; durata del run 685 s.

**Dataset.** VocalSet 1.1 (J. Wilkins, P. Seetharaman, A. Wahl, B. Pardo, "VocalSet: A Singing Voice Dataset", ISMIR 2018), licenza CC BY 4.0. Il dataset non è incluso nel repository: i file sono stati solo letti da una copia locale.

**Selezione.** 20 cantanti (9 voci femminili, 11 maschili) × 10 tecniche, un file per cantante e tecnica (vocale /a/ quando disponibile), primi 6 s: 200 file, 44,1 kHz.
Tecniche: Arpeggio belt, Arpeggio breathy, Arpeggio lip trill, Arpeggio vocal fry, Excerpt spoken, Excerpt vibrato, Long tone messa di voce, Scale fast forte, Scale straight, Scale vibrato.

**Che cosa è stato rimisurato.** Default e phase vocoder sul motore 0.5.0. Le righe di PSOLA, del granulare e del ricampionamento sono quelle della 0.4.1: su 160 render di 20 registrazioni l'uscita dei due motori è identica campione per campione, e il ricampionamento non passa dal plugin.

**Configurazioni.** Vocal / Balanced / Auto (default del plugin: dalla 0.4.0 il phase vocoder, fino alla 0.3.0 l'ibrido con PSOLA), Transparent / High / Phase Vocoder, Vocal / Balanced / PSOLA, Creative / Balanced / Granular. Trasposizioni ±5 semitoni per tutte, ±12 per il default e per il phase vocoder; preservazione dei formanti al 100 % (il granulare non preserva i formanti).

## Metodo

La voce reale non ha una verità esatta, quindi si misurano proprietà verificabili, con stimatori diversi da quelli interni del plugin:

- **Pitch.**
  - f0 di ingresso e uscita (allineata con la latenza) frame per frame (10 ms, finestra 40 ms) con correlazione incrociata normalizzata (NCCF);
  - frame validi: NCCF > 0,85 sia in ingresso sia in uscita;
  - errore: uscita contro ingresso × rapporto;
  - si riportano la mediana dell'errore RMS fine (|e| ≤ 50 cents) e la quota di errori grossolani (|e| > 50 cents).
- **Pavimento di misura.**
  - L'ingresso viene ricampionato esattamente di r (pitch esatto, formanti spostate, durata / r) e misurato con la stessa pipeline.
  - Gli errori che compaiono anche qui vengono dallo stimatore e dal materiale (attacchi, trilli, parlato), non dal plugin.
- **Inviluppo.**
  - Spettro medio a lungo termine in bande di terzo d'ottava 200 Hz – 5 kHz sui frame vocalizzati;
  - distanza RMS in dB tra uscita e ingresso, tolto il livello medio;
  - con preservazione deve essere minore che senza.
- **Click e buchi:** bande di 1 ms di energia sopra 4 kHz oltre 25 dB sopra la mediana locale (50 ms), assenti nell'ingresso.
- **Livello:** differenza di potenza media uscita/ingresso. Dalla 0.3.0 le istanze nuove hanno AUTO LEVEL acceso, che porta la loudness a quella dell'ingresso; senza, con le formanti ferme una trasposizione verso l'alto perde livello, perché le parziali campionano l'inviluppo dove è più basso.

## Risultati per configurazione

| Configurazione | Shift | File | Errore RMS (mediana) | Errori grossolani | Distanza inviluppo (mediana) | Click (totale) | Livello (mediana) |
|---|---|---|---|---|---|---|---|
| Reference: resampling | -12 st | 200 | 12.1 ct | 2.6 % | – | – | – |
| Reference: resampling | -5 st | 200 | 6.9 ct | 0.9 % | – | – | – |
| Reference: resampling | +5 st | 200 | 7.2 ct | 0.7 % | – | – | – |
| Reference: resampling | +12 st | 200 | 13.9 ct | 4.5 % | – | – | – |
| Vocal / Balanced / Auto | -12 st | 200 | 2.7 ct | 1.3 % | 3.7 dB | 4 | 0.0 dB |
| Vocal / Balanced / Auto | -5 st | 200 | 2.4 ct | 0.4 % | 4.9 dB (senza preservazione 10.8 dB) | 1 | 0.0 dB |
| Vocal / Balanced / Auto | +5 st | 200 | 3.0 ct | 0.5 % | 7.8 dB (senza preservazione 12.2 dB) | 0 | -0.0 dB |
| Vocal / Balanced / Auto | +12 st | 200 | 4.3 ct | 0.9 % | 8.7 dB | 0 | -0.0 dB |
| Transparent / High / PV | -12 st | 200 | 2.6 ct | 1.4 % | 3.5 dB | 5 | 0.0 dB |
| Transparent / High / PV | -5 st | 200 | 2.4 ct | 0.4 % | 4.9 dB | 0 | 0.0 dB |
| Transparent / High / PV | +5 st | 200 | 3.0 ct | 0.5 % | 7.9 dB | 0 | -0.0 dB |
| Transparent / High / PV | +12 st | 200 | 4.2 ct | 0.9 % | 8.6 dB | 1 | -0.0 dB |
| Vocal / Balanced / PSOLA | -5 st | 200 | 5.8 ct | 0.9 % | 5.2 dB | 15 | 0.0 dB |
| Vocal / Balanced / PSOLA | +5 st | 200 | 6.8 ct | 0.9 % | 6.2 dB | 7 | -0.1 dB |
| Creative / Balanced / Granular | -5 st | 200 | 7.7 ct | 0.9 % | 10.8 dB | 14 | 0.4 dB |
| Creative / Balanced / Granular | +5 st | 200 | 5.3 ct | 0.3 % | 11.8 dB | 10 | -0.4 dB |

Uscite con valori non finiti: 0 su 3200 render.

## Errori grossolani per tecnica (±5 semitoni)

Quota di frame con |errore| > 50 cents, pesata con il numero di frame validi di ogni file. La colonna del ricampionamento è il pavimento della misura.

| Tecnica | resampling | Vocal / Balanced / Auto | Transparent / High / PV | Vocal / Balanced / PSOLA | Creative / Balanced / Granular |
|---|---|---|---|---|---|
| Arpeggio belt | 0.2 % | 0.2 % | 0.1 % | 0.3 % | 0.1 % |
| Arpeggio breathy | 0.5 % | 0.2 % | 0.2 % | 0.6 % | 0.4 % |
| Arpeggio lip trill | 2.6 % | 0.6 % | 0.6 % | 1.1 % | 2.7 % |
| Arpeggio vocal fry | 2.9 % | 2.4 % | 2.4 % | 2.2 % | 1.5 % |
| Excerpt spoken | 1.8 % | 0.9 % | 1.0 % | 1.5 % | 1.6 % |
| Excerpt vibrato | 0.5 % | 0.2 % | 0.2 % | 1.1 % | 0.3 % |
| Long tone messa di voce | 0.6 % | 0.5 % | 0.5 % | 0.7 % | 0.5 % |
| Scale fast forte | 0.7 % | 0.3 % | 0.3 % | 0.7 % | 0.2 % |
| Scale straight | 0.2 % | 0.1 % | 0.1 % | 0.8 % | 0.1 % |
| Scale vibrato | 0.5 % | 0.2 % | 0.1 % | 0.9 % | 0.2 % |

## Frame non trasposti per tecnica (±5 semitoni)

Frame energici con un minimo di periodicità in entrambi i segnali (NCCF > 0,5) in cui il pitch d'uscita è più vicino a quello d'ingresso che all'obiettivo; pesata con il numero di frame. Il phase vocoder traspone tutto: la sua colonna è di fatto il pavimento della misura, alto su vocal fry e lip trill dove l'NCCF salta tra periodicità diverse (impulsi, anelli dei formanti, sottoarmoniche).

| Tecnica | Vocal / Balanced / Auto | Transparent / High / PV | Vocal / Balanced / PSOLA | Creative / Balanced / Granular |
|---|---|---|---|---|
| Arpeggio belt | 2.3 % | 2.1 % | 3.9 % | 0.8 % |
| Arpeggio breathy | 0.6 % | 0.6 % | 1.6 % | 0.4 % |
| Arpeggio lip trill | 0.5 % | 0.5 % | 2.7 % | 0.6 % |
| Arpeggio vocal fry | 8.2 % | 8.1 % | 16.7 % | 4.8 % |
| Excerpt spoken | 1.2 % | 1.2 % | 4.2 % | 1.3 % |
| Excerpt vibrato | 0.4 % | 0.4 % | 1.9 % | 0.4 % |
| Long tone messa di voce | 0.7 % | 0.7 % | 1.2 % | 0.5 % |
| Scale fast forte | 2.8 % | 2.7 % | 5.7 % | 1.2 % |
| Scale straight | 0.2 % | 0.2 % | 0.6 % | 0.1 % |
| Scale vibrato | 2.0 % | 2.0 % | 3.8 % | 0.9 % |

## Inviluppo per tecnica (default, ±5 semitoni)

| Tecnica | Distanza con preservazione | Senza preservazione | Click | Livello |
|---|---|---|---|---|
| Arpeggio belt | 3.7 dB | 10.9 dB | 0 | -0.0 dB |
| Arpeggio breathy | 5.4 dB | 10.2 dB | 0 | 0.0 dB |
| Arpeggio lip trill | 6.1 dB | 9.7 dB | 1 | 0.1 dB |
| Arpeggio vocal fry | 3.3 dB | 9.7 dB | 0 | 0.0 dB |
| Excerpt spoken | 5.8 dB | 8.3 dB | 0 | 0.0 dB |
| Excerpt vibrato | 9.7 dB | 13.6 dB | 0 | -0.0 dB |
| Long tone messa di voce | 12.9 dB | 17.5 dB | 0 | 0.0 dB |
| Scale fast forte | 4.2 dB | 11.5 dB | 0 | 0.1 dB |
| Scale straight | 6.5 dB | 12.1 dB | 0 | 0.0 dB |
| Scale vibrato | 4.8 dB | 12.6 dB | 0 | 0.0 dB |

## Lettura

- **Pitch.** A ±5 semitoni gli errori grossolani di tutti i motori (0.3–0.9 %) sono allo stesso livello del pavimento della misura (0.7–0.9 %): ciò che resta viene dallo stimatore e dal materiale (lip trill, vocal fry, parlato), non dalla trasposizione. A ±12 semitoni il pavimento sale a 2.6–4.5 % e i motori restano sotto o vicino a esso.
- **Inviluppo.** Con la preservazione la distanza dello spettro medio a lungo termine si dimezza circa rispetto alla trasposizione senza preservazione. Sui toni lunghi (messa di voce) la distanza è più alta per tutti: con poche altezze le bande di terzo d'ottava basse contengono una o due armoniche, e spostarle cambia l'energia di banda anche se l'inviluppo è conservato. A ±12 semitoni alcune bande restano senza parziali d'uscita: lì un'uscita più pulita (meno energia tra le armoniche) aumenta la distanza.
- **Click.** Nel phase vocoder 6 in 80 minuti di audio reso. Nella 0.4.0 erano 446, quasi tutti un'ottava sotto: gli impulsi d'uscita stavano fino a 1,9 ms da quelli dell'ingresso e le armoniche rumorose uscivano coerenti. Ora gli impulsi partono da quelli dell'ingresso e la quota di rumore di un'armonica resta rumore (`docs/DEVELOPMENT_LOG.md`, 0.4.1). Negli altri motori sono attacchi dopo il silenzio e impulsi irregolari di lip trill e vocal fry.
- **Livello.** AUTO LEVEL tiene la mediana entro pochi decimi di dB in tutti i motori.

## Correzioni nate da queste prove

Dettagli e misure prima/dopo in `docs/DEVELOPMENT_LOG.md`.

**0.5.0**

1. **Vocali con armoniche deboli** tra due formanti lontane (/i/, /e/): non passano più per un accordo, e un'ottava sotto la banda alta non cade più per 50–150 ms. Trovato su registrazioni di e, i, o, u: il canto di questa tabella è quasi tutto su /a/.
2. **Rombo e fiato sotto la fondamentale** non passano più per una seconda nota.
3. **Due letture dell'altezza:** mentre la vocale cambia contano di più le armoniche alte, che la formante in movimento non sposta.

**0.4.1**

1. **Click un'ottava sotto.** Impulsi allineati a quelli dell'ingresso e fasi nuove per la quota di rumore delle armoniche.
2. **Inviluppo un'ottava sopra.** Otto frame sovrapposti per una voce ricostruita, quattro per tutto il resto.
3. **Lip trill.** Comanda la f0 del tracker, ogni armonica si sposta intera con le proprie bande laterali, e il fondo delle lacune non conta più le bande laterali.
4. **Vocal fry.** L'alternanza profonda vale dal primo frame, e un'armonica quasi assente non viene più alzata con tutto il respiro che ha intorno.
5. **Respiro nelle lacune** al livello giusto, tranne dove riporterebbe il pitch vecchio (centro delle lacune sotto 1,5 kHz).
6. **AUTO LEVEL** segue in 0,2 s una voce ricostruita: il volume che perde dipende dalla dinamica.

**0.4.0**

1. **Armoniche di una voce ricostruite dall'inviluppo** alla loro nuova frequenza (prima: l'armonica m dalla m, corretta con un guadagno). Auto usa il phase vocoder anche in Vocal e Monophonic.
2. **Ottava delle voci roche.** La griglia scende dove i periodi alternano e risale quando smettono: su un fry di VocalSet il tracker leggeva il doppio periodo e la griglia restava un'ottava sotto per tutta la nota.
3. **Lip trill.** Ogni armonica porta con sé tutta la propria modulazione, fino a metà spaziatura.

**0.3.0**

1. **Phase vocoder riscritto** (sinusoidi e residuo, lunghezza d'analisi libera, una voce o più note): vibrato, fry e trilli guidano le regole che distinguono una voce da un accordo.
2. **Rumore tra le armoniche.** Scendendo di pitch, spostato con l'armonica più vicina finiva sulla successiva: un'ottava sotto i frame con il pitch giusto passano dal 72 al 77 % dell'ingresso periodico.
3. **Guadagno dei formanti sotto vibrato.** Ciò che il vibrato sparge attorno a un'armonica riceve il guadagno dell'armonica, non il limite pensato per il rumore.
4. **Ibrido.** PSOLA cede al phase vocoder solo dopo 0,15 s di prove che le note sono più d'una.
5. **Tracce dei formanti.** Una stima serve una sola traccia: con quella vecchia F3 GAIN e F4 GAIN agivano quasi sullo stesso punto (87 % dell'effetto in comune su 25 file, ora 16 %).

**0.2.0**

1. **Phase vocoder, rilevatore di transienti.** La soglia di 60 dB si riferisce ora al massimo dell'intero spettro. Riferita al massimo sopra 1 kHz contava come transienti le oscillazioni della dispersione della finestra su toni con poca energia alta: le fasi ripartivano e i parziali trasposti si spezzavano.
2. **Phase vocoder, phase locking armonico.** Le fasi delle armoniche seguono quella della fondamentale, così la forma d'onda del periodo resta quella dell'ingresso (niente phasiness sulle vocali stazionarie).
3. **Tracciamento del pitch probabilistico** (stile pYIN, causale) e **mantenimento del periodo in PSOLA** su fry e lip trill.
4. **Formanti a ±12 semitoni:** limite di correzione proporzionale allo spostamento; inviluppo sui picchi armonici per le voci acute.

**0.1.1**

1. **Phase vocoder.** Inquadratura a fase zero: con vibrato i frame si cancellavano in parte.
2. **YIN.** Verifica dei multipli del periodo (terza armonica dominante sulla voce belt).
3. **Ibrido.** Peso PSOLA all'istante del contenuto e moltiplicato per la quota di grani vocalizzati.

## Limiti

- Un file per cantante e tecnica, primi 6 s.
- Stimatore NCCF con i suoi errori, quantificati dal pavimento del ricampionamento; su vocal fry e lip trill anche la quota di frame non trasposti ha un pavimento alto (si veda la colonna del phase vocoder).
- Distanza dell'inviluppo a bande di terzo d'ottava: sui toni lunghi dipende da quante armoniche cadono in ogni banda.
- Nessun test d'ascolto: le misure non escludono artefatti udibili come attacchi ammorbiditi.
