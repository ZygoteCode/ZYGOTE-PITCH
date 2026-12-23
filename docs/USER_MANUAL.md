# ZYGOTE PITCH — Manuale d'uso

ZYGOTE PITCH sposta l'altezza di un suono (pitch) e, separatamente, le sue risonanze (formanti), che determinano il
timbro e l'identità delle vocali. L'interfaccia è in inglese; questo manuale usa i nomi dei controlli come appaiono.

## Installazione

1. Copia la cartella `ZYGOTE PITCH.vst3` in `C:\Program Files\Common Files\VST3\` (servono i diritti di amministratore).
2. Fai rieseguire la scansione dei plug-in all'host. ZYGOTE PITCH appare come "ZYGOTE PITCH" di "ZygoteCode",
   categoria Fx | Pitch Shift.
3. In alternativa avvia `ZYGOTE PITCH.exe` (versione standalone) e scegli il dispositivo audio nelle impostazioni.

## Panoramica

- **Intestazione:**
  - preset (precedente, successivo, lista, preferito, SAVE, menu "...");
  - confronto **A/B** (A, B, copia nell'altro slot);
  - **BYPASS**.
- **Modalità:** TRANSPARENT, VOCAL, POLYPHONIC, MONOPHONIC, TRANSIENT (Transient Preserve), CREATIVE, EXTREME.
  - Un clic carica le impostazioni consigliate della modalità: preservazione, protezioni, levigatura, qualità e motore
    Auto. Pitch, formanti, modulazione, MIDI, mix e uscita non vengono toccati.
  - Ctrl+clic cambia solo la strategia interna e lascia le tue impostazioni.
- **QUALITY:** quanto il motore guarda avanti, CPU e latenza (vedi sotto). La latenza corrente appare in basso a destra
  ed è comunicata all'host, che la compensa.
  - Se suoni **accordi** in Eco o Low Latency, in basso compare il pulsante **USE HIGH QUALITY**: un clic passa a High
    Quality. I frame di quei due profili sono troppo corti per separare parziali vicini. In Balanced gli accordi sono
    puliti e il suggerimento non serve. Il pulsante sparisce quando l'accordo finisce o cambi qualità.
- **ENGINE:**
  - Auto: il motore preferito della modalità. Dalla 0.4.0 in VOCAL e MONOPHONIC è il phase vocoder (42.6 ms in Balanced);
    fino alla 0.3.0 era Hybrid (82.2 ms). Chi vuole il suono della 0.3.0 sceglie Hybrid.
  - Phase Vocoder: qualsiasi materiale, polifonico incluso. Su una voce tutte le armoniche seguono la fondamentale,
    vibrato compreso, così la forma d'onda di ogni periodo resta quella originale (niente "phasiness"); negli accordi
    ogni parziale si sposta per conto suo. Il motore capisce da solo quale dei due casi ha davanti. Quando le formanti
    restano ferme (PRESERVE sopra 0, FORMANT, F1–F4, tilt, intensità) le armoniche di una voce vengono ricostruite
    dall'inviluppo alla loro nuova frequenza: le vocali restano al loro posto come con PSOLA, il respiro tra le armoniche
    tiene il suo livello e una voce roca tiene l'alternanza dei suoi periodi, qualunque ottava legga il tracciamento.
  - PSOLA: voce monofonica, attacchi e consonanti integri. Fry, lip trill e attacchi ruvidi, che il tracciamento non
    riesce a dichiarare vocalizzati, mantengono l'ultimo periodo valido e vengono trasposti invece di passare al pitch
    originale.
  - Granular: 12.5 ms e poca CPU; le formanti seguono il pitch.
  - Hybrid: PSOLA sulla voce monofonica sicura, phase vocoder altrove.

## Controlli principali

| Controllo | Funzione |
|---|---|
| PITCH | Trasposizione in semitoni (−24…+24). Doppio clic: reset. |
| FINE | Trasposizione fine in cents (±100). |
| FORMANT | Sposta le formanti in semitoni senza cambiare il pitch: valori positivi suonano più piccoli o chiari, negativi più grandi o scuri. |
| PRESERVE | Quanto delle formanti originali resta durante una trasposizione: 100 % le vocali restano al loro posto (voce naturale); 0 % le formanti seguono il pitch (carattere da ricampionamento). Valori intermedi le fanno seguire in parte, scelta spesso più naturale per trasposizioni grandi. |
| LINK | Le formanti seguono la trasposizione, MIDI inclusa; FORMANT diventa uno scostamento rispetto a essa. |
| MIX | Bilanciamento dry/wet; il segnale dry è ritardato della stessa latenza, quindi il mix è allineato. |
| OUTPUT | Guadagno finale. |
| AUTO LEVEL | Tiene il volume del suono trasposto uguale a quello d'ingresso (misura K come nello standard BS.1770, mezzo secondo di media, 0.2 s su una voce, al massimo 12 dB). Salendo di pitch con le formanti ferme il suono perde volume: a +12 semitoni in media 3.5 dB, fino a 9; un'ottava sotto ne guadagna circa 2. L'interruttore mostra il guadagno applicato, che resta fermo nelle pause. Acceso nelle istanze nuove, spento nei progetti salvati con versioni precedenti; i preset non lo toccano. |

## Monitor

- **FORMANT MONITOR:**
  - spettro d'ingresso (grigio) e d'uscita (blu);
  - inviluppi: ingresso (viola), obiettivo (bianco tratteggiato), uscita (verde);
  - marcatori F1–F4 dell'ingresso (in alto) e dell'uscita (in basso), con opacità pari alla confidenza;
  - "Envelope error": quanto l'inviluppo d'uscita si scosta dall'obiettivo;
  - "Centroid": spostamento del baricentro spettrale.
- **PITCH MONITOR:**
  - storia della fondamentale d'ingresso, dell'obiettivo (ingresso × trasposizione) e dell'uscita, misurata sull'uscita
    con lo stesso stimatore;
  - in basso, valori, nota (A4 = 440 Hz) ed errore in cents;
  - le interruzioni sono tratti non vocalizzati o incerti.
- **ARTIFACT MONITOR:**
  - sette indicatori tecnici (Pitch, Formants, Spectral, Transients, Phase, Grains, Stereo), ognuno una misura
    separata su ingresso e uscita, spiegata nel tooltip; 0 = nessun segno del problema;
  - **non** sono percentuali di qualità;
  - a destra il rischio previsto per la configurazione corrente (con i sei fattori), la miscela dei motori e le
    strategie attive del controllo d'integrità.

## Pagine avanzate

- **IDENTITY**

  | Controllo | Funzione |
  |---|---|
  | Transients | Sensibilità agli attacchi. Prima e dopo un attacco il motore usa frame separati, quindi niente pre-eco. In TRANSIENT regola anche quanta parte dei primi millisecondi resta non trasposta |
  | Consonants | Consonanti non vocalizzate col loro inviluppo originale |
  | Breath | Respiri col loro inviluppo originale |
  | Brightness | Compensazione del baricentro spettrale |
  | Smoothing | Levigatura temporale dell'inviluppo |
  | Intensity | Contrasto delle formanti, 0–200 % |
  | Tilt | Inclinazione spettrale in dB/ottava |

- **FORMANTS:** spostamento e guadagno di F1, F2, F3, F4 singolarmente, scalati dalla confidenza del tracciamento. A
  destra le frequenze misurate. In fonetica F1 è legata all'apertura della vocale, F2 alla sua anteriorità.
- **NOTE** (dalla 0.5.0): tiene la voce su una nota e fa scivolare un'altezza nell'altra. I due interruttori si accendono e si spengono
  in ogni momento, anche in automazione, senza click; spenti, il suono è identico a prima.

  | Controllo | Funzione |
  |---|---|
  | FIXED NOTE | Accende la nota fissa, l'effetto "robot": qualunque cosa canti la voce, l'uscita sta sulla nota. Vibrato e melodia spariscono, parole e timbro restano. |
  | NOTE | La nota (C1–C6; C4 è il Do centrale, 60). Si può scrivere: "A3", "F#2". PITCH e FINE la spostano. |
  | AMOUNT | Quanto la voce viene portata sulla nota: 100 % robot; a metà vibrato e melodia si dimezzano; 0 % nessun effetto. |
  | GLIDE | L'altezza scivola da una nota alla successiva invece di saltare: vale quando cambia NOTE e per i tasti MIDI, anche senza nota fissa. |
  | GLIDE TIME | Durata dello scivolamento, 5–2000 ms, uguale per intervalli piccoli e grandi. |
  | LEGATO ONLY | Scivola solo se il tasto precedente è ancora premuto; con le note staccate salta. |

  - **Suonare il robot:** in MODULATION metti il controllo MIDI su Notes (o Bend + Notes) e accendi FIXED NOTE. Il tasto premuto diventa
    la nota; al rilascio torna quella di NOTE.
  - Le consonanti e i respiri non hanno altezza e passano come sono. Un accordo non viene tenuto.
  - Con Phase Vocoder (Auto) la nota è ferma entro 1–2 cents, con PSOLA e Hybrid entro 1; con Granular oscilla di circa 20, fino a 30 su
    una voce grave con molto vibrato: per il robot scegli un altro motore.
- **MODULATION:**
  - LFO: velocità, SYNC al tempo dell'host, divisione, profondità su pitch e formanti;
  - controllo MIDI: Pitch Bend (± Bend Range), Notes (una nota trattenuta traspone rispetto al Do centrale, MIDI 60;
    vince l'ultima nota; al rilascio si torna a 0), Bend + Notes. Con FIXED NOTE accesa il tasto è la nota stessa.
  - Nell'host instrada una traccia MIDI verso il plug-in.
- **ENGINE:**
  - Stereo: Linked (stessa analisi per i due canali, immagine conservata), Independent (due mono), Mid/Side.
  - Integrity (ZAIC): Manual (nessun cambiamento automatico), Assisted (raccomanda un motore; APPLY RECOMMENDED
    ENGINE lo applica), Adaptive (le strategie seguono il rischio misurato).
  - Stato dei motori.

## Qualità e latenza (48 kHz)

| QUALITY | Latenza phase vocoder | Note |
|---|---|---|
| Low Latency | 10.6 ms | Uso dal vivo, formanti preservate; non per accordi |
| Eco | 42.6 ms | Come Balanced, con meno risoluzione sugli accordi |
| Balanced | 42.6 ms | Default |
| High Quality | 85.3 ms | Accordi fitti, archi, strumenti polifonici |
| Ultra | 85.3 ms | Come High, più sovrapposizione |
| Offline Master | 170.6 ms | Mixdown |

Sulle vocali sintetiche una voce sola misura allo stesso modo da Low Latency in su: la qualità conta quando i parziali sono fitti. PSOLA e Hybrid
hanno 82.2 ms di latenza, il granulare 12.5 ms. La latenza effettiva è il massimo dei motori attivi. Fino alla 0.3.0 Hybrid
era il motore Auto di VOCAL e MONOPHONIC: un progetto salvato così si riapre con 42.6 ms invece di 82.2 (in Balanced), e
l'host compensa da solo la nuova latenza.

## Consigli

- **Voce naturale:** VOCAL, PRESERVE 100 %, trasposizioni entro ±5 semitoni.
- **Trasposizioni grandi:** PRESERVE tra 40 e 65 % (le formanti seguono in parte). Con
  PRESERVE al 100 % le vocali restano al loro posto anche a ±12 semitoni (errore misurato fino a 1.6 dB sulla vocale di
  prova, 13–15 dB senza preservazione).
- **Voci acute e falsetto:** la preservazione usa un inviluppo che passa per i picchi delle armoniche, adatto alle
  armoniche rade delle voci sopra 200–300 Hz.
- **Accordi, mix, strumenti:** POLYPHONIC o Phase Vocoder, da Balanced in su. Anche VOCAL riconosce un accordo e lo passa
  al phase vocoder.
- **Batteria:** TRANSIENT.
- **Dal vivo:** QUALITY Low Latency con ENGINE Auto (10.6 ms, formanti preservate); ENGINE Granular se la CPU non basta.
- **Voci basse:** nessun accorgimento, tutte le qualità risolvono fondamentali da 55 Hz in su.
- **Effetto robot:** VOCAL, FIXED NOTE accesa, AMOUNT 100 %, una nota vicina all'altezza media della voce (più lontana, più artificiale). Per un
  parlato intonato ma ancora umano AMOUNT 60–80 %.
- **Scivolate da sintetizzatore:** FIXED NOTE, controllo MIDI su Notes, GLIDE acceso con 80–200 ms, LEGATO ONLY per scegliere le note che scivolano.
- **Rombo e ronzio** sotto la voce non fanno più cadere la banda alta un'ottava sotto (0.5.0), ma un taglio dei bassi (low cut) a 60–80 Hz
  prima del plugin aiuta sempre il rilevatore d'altezza.
- Controlla l'ARTIFACT MONITOR: indicatori alti indicano dove il processo diventa udibile.

## Limiti noti

- Nessun algoritmo traspone senza artefatti: oltre ±7 semitoni l'elaborazione diventa udibile su note lunghe e
  attacchi.
- PSOLA lavora sopra 60 Hz; in Hybrid sotto 70 Hz lavora il phase vocoder.
- Low Latency ed Eco non separano i parziali vicini di un accordo; due parziali a meno di 5–6 Hz l'uno dall'altro restano
  uniti in ogni qualità.
- Voce molto roca (fry): l'altezza che il tracciamento legge può essere un'ottava sopra quella delle corde vocali. Il phase
  vocoder ricostruisce la voce nell'ottava in cui i periodi alternano, qualunque ottava legga il tracciamento. Sul fry di
  VocalSet a +12 semitoni il 4.5 % dei frame si legge a un'altra altezza; la stessa registrazione trasposta esattamente ne
  misura il 5.1 %, quindi oltre questo punto la misura non distingue più.
- Un'ottava sopra PSOLA (o Hybrid) tiene ancora un po' meglio l'inviluppo del canto registrato (1.5 contro 1.9 dB).
- Low Latency un'ottava sotto lascia tra le armoniche 4–5 dB di rumore più dell'ideale: i frame durano 10.7 ms.
- Le etichette di genere o età nei nomi dei timbri descrivono un carattere, non una conversione affidabile.
- Le misure pubblicate usano segnali sintetici (`docs/VALIDATION.md`) e registrazioni di canto VocalSet
  (`docs/VALIDATION_VOCALSET.md`); non ci sono ancora test d'ascolto.
- Con il motore PSOLA forzato i tratti simili a voce senza un periodo leggibile all'inizio di una frase (fry prima
  di qualsiasi nota) partono solo quando il candidato del tracciamento resta coerente per 15 ms; le consonanti non
  vocalizzate passano invariate per scelta. In Auto e Hybrid i tratti incerti li elabora il phase vocoder.
