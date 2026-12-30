# ZYGOTE PITCH — Architettura

## 1. Livelli

```
Source/DSP        zpitch_dsp: tutta l'elaborazione, C++20, nessuna dipendenza da JUCE
  Core/           FFT reale, finestre, utilità matematiche, buffer (linee di ritardo, triplo buffer)
  Analysis/       pitch probabilistico (PitchTracker), descrittori della sorgente (SourceTracker),
                  true envelope e formanti LPC (SpectralEnvelope)
  Engines/        SpectralShifter (vocoder a sinusoidi e residuo), PsolaShifter, GranularShifter
  Voice/          modello della voce: VoiceReader (tempo reale), VoiceLearner (impronta), tabelle VoiceModelData.inc
  Assist/         TasteTest (confronti A/B) e volume di un brano (BS.1770)
  ZIPTA/          ZiptaProcessor (coordinamento), FormantProcessor, LoudnessMatcher (AUTO LEVEL), parametri, telemetria
Source/           plugin JUCE (processor, editor, parametri, preset, UI): adatta host, parametri,
                  MIDI, trasporto, stato e misuratori alla libreria DSP
  Assistant/      VoiceAssistant (registra l'impronta, prepara e fa ascoltare i confronti), VoiceProfile (voce in sessioni e file)
Tools/            zpitch_render (render offline per la validazione), zpitch_perf (CPU), zpitch_analyze e
                  zpitch_trackbench (stime del tracker su uno o molti file), zpitch_harmonics (armoniche lette dal motore: dati del modello
                  della voce), zpitch_ui_snapshot (render dell'editor in PNG), Presets/ (generatore dei preset)
Tests/            zpitch_tests (DSP), zpitch_plugin_tests (plugin, stato, preset)
Analysis/Python   suite di validazione (numpy/scipy) che usa zpitch_render
```

Plugin, test d'integrazione e strumento di snapshot compilano lo stesso codice attraverso la libreria INTERFACE
`zpitch_plugin_shared`.

## 2. I nove motori ZIPTA nel codice

| Motore (specifica) | Implementazione |
|---|---|
| SCE — Source Characterization | `PitchTracker` (candidati YIN, decisione d'ottava, modello di Markov), `SourceTracker` (livello, rumore di fondo, polifonia, onset, interrogazioni causali), piattezza spettrale in `FormantProcessor` |
| PTE — Pitch Transformation | `SpectralShifter`, `PsolaShifter`, `GranularShifter`, miscela ibrida in `ZiptaProcessor` |
| FPE — Formant Preservation | `SpectralEnvelope` (true envelope), correzione `G = E_t − E(f/r)` in `FormantProcessor`; dalla 0.4.0 il `FormantProcessor` passa anche la mappa uscita → sorgente e il tono, e `SpectralShifter` ricostruisce da essi le armoniche di una voce (`docs/MATHEMATICS.md`, 3.1.5) |
| FTE — Formant Transformation | mappa di warping, spostamenti e guadagni F1–F4, intensità, tilt, brillantezza in `FormantProcessor`; stima `FormantEstimator`/`FormantTracker` |
| IPE — Identity Preservation | protezione di consonanti e respiri, preservazione dei transienti, stereo Linked |
| APE — Artifact Prediction | stima del rischio a sei fattori in `ZiptaProcessor::controlTick` |
| ASE — Artifact Suppression | strategie ZAIC (Manual / Assisted / Adaptive) |
| TCE — Temporal Continuity | tracce di fase, traiettorie dei formanti, levigature, dissolvenze |
| RVE — Reconstruction & Verification | monitor: rianalisi di ingresso allineato e uscita, indicatori, errore d'inviluppo |

Le formule sono in `docs/MATHEMATICS.md`.

## 3. Flusso del segnale

```
ingresso ─► SourceTracker (f0, confidenza, livelli, onset)  ──┐ interrogazioni causali
   │                                                         │
   ├─► Phase vocoder (analisi ─► FormantProcessor ─► una voce o più note? ─► armoniche ricostruite o parziali, e residuo ─► sintesi;
   │     una voce ricostruita usa otto frame per durata, il resto quattro: Vocal e Monophonic, Balanced e High Quality)
   ├─► PSOLA (mark ─► grani, fattore di formante α)          │
   └─► Granulare (due testine)                               │
         │ allineamento alla latenza comune (linee di ritardo)
         ▼
   miscela dei motori (pesi ibridi) ─► AUTO LEVEL ─► mix dry/wet (dry ritardato) ─► guadagno ─► bypass ─► uscita
         │
         └─► monitor (ingresso allineato e uscita) ─► triplo buffer ─► interfaccia
```

L'elaborazione procede a blocchi allineati a una griglia globale di 256 campioni (tick di controllo). Parametri, pesi
e strategie cambiano solo ai tick, quindi il risultato non dipende dalla dimensione dei blocchi dell'host.

**Nota fissa e glide (0.5.0).** `ZiptaProcessor` calcola per ogni campione la nota (manopola o tasto, più il glide che resta) e la
quantità, levigate; ogni motore ne ricava il proprio rapporto dall'altezza che legge lui (`heldRatio` in `MathUtils.h`), nell'istante che
sta scrivendo. Spenta la nota e finita la dissolvenza i motori ricevono puntatori nulli e percorrono il codice di prima.

**Pagina VOICE (0.6.0).** Il modello della voce entra solo in `SpectralShifter::tractLevel`, la curva tra le armoniche; il respiro a tempo solo nei bin di
rumore di `rebuildVoice`. A zero le due quote saltano il codice nuovo e l'uscita è identica bit per bit alla 0.5.0. L'impronta passa dal thread dei messaggi a quello audio per un triplo
buffer e viene presa a un tick di controllo.

`VoiceAssistant` è una macchina a stati mossa dal timer dell'editor:

```
RecordVoice ─► LearnVoice ─► VoiceLearned            (impronta)
CapturePhrase ─► Prepare ─► Ask ─► Prepare ─► … ─► Decide   (gusto)
```

- Il thread audio copia campioni in memoria allocata prima e legge clip che nessuno sta scrivendo; non aspetta mai. Tre posti per le coppie: uno si sente, uno può stare sfumando, uno è
  libero. Il thread audio annuncia il posto prima di leggerlo e ricontrolla.
- Apprendimento e render stanno su un thread di servizio con un motore proprio (`learnVoice`, `ZiptaProcessor`).
- Mentre l'host renderizza offline l'assistente non partecipa: niente di tutto questo può finire in un bounce. Chiudere l'editor lo annulla.

## 4. Contratto tempo reale

- Tutta la memoria viene allocata in `prepare()`. Nel callback audio niente allocazioni, lock o I/O; un contatore di
  allocazioni nei test lo verifica.
- Lo stato condiviso con l'interfaccia passa per atomici (misuratori) e per un triplo buffer (snapshot del monitor):
  un solo scrittore (audio) e un solo lettore (interfaccia), senza attese.
- Denormali disattivati (FTZ/DAZ) nel callback; ingressi non finiti sanificati (test con NaN, infiniti e valori
  estremi).
- Le finestre di ogni qualità sono calcolate in `prepare()`: cambiare qualità azzera lo stato e non costa altro.
- Ciò che dipende dallo stato di un motore (pesi, strategie, integratore di AUTO LEVEL) si legge ai tick di controllo, mai una
  volta per blocco dell'host: l'uscita è identica per qualsiasi dimensione dei blocchi (test su cinque configurazioni).
- La latenza dipende da qualità, modalità, motore e integrità, ed è calcolata con la stessa funzione che il motore usa
  (`ZiptaProcessor::latencyFor`). Il plugin la comunica all'host dal thread dei messaggi (timer a 10 Hz) prima che il
  cambiamento raggiunga il thread audio.

## 5. Plugin

- **Parametri:** 44, con ID stabili (`Source/Parameters/ParameterLayout.h`); le scelte (modalità, motore…) sono salvate
  per nome nei preset. I sei della nota fissa e del glide (0.5.0) e i due della voce (0.6.0) stanno dopo tutti gli altri, spenti: automazioni e
  progetti delle versioni precedenti non cambiano.
- **MIDI:**
  - pitch bend (±1–24 st);
  - note relative al Do centrale (MIDI 60), ultima nota prioritaria; con la nota fissa accesa il tasto premuto **è** la nota;
  - il blocco viene diviso agli eventi; un cambiamento ha effetto al tick successivo (≤ 5.3 ms a 48 kHz).
- **LFO:** sinusoidale, libero o sincronizzato al tempo dell'host; durante la riproduzione la fase segue la posizione
  del brano.
- **Link:** la formante segue la trasposizione (e quella MIDI); il controllo FORMANT diventa un offset.
- **Stato:** XML dell'APVTS con `stateVersion` (3 dalla 0.6.0), più un nodo `VOICE` con l'impronta, se c'è. I parametri assenti in una sessione vecchia prendono il valore di
  default, tranne AUTO LEVEL che resta spento: quella sessione era stata bilanciata senza.
- **A/B:** due copie complete dello stato (thread dei messaggi); il primo passaggio a B parte da A.

## 6. Interfaccia

Stile condiviso con ZYGOTE COMP (`Source/UI/Theme.h`, `ZygoteLookAndFeel`). Monitor alimentati dallo snapshot del motore
(circa 23 al secondo a 48 kHz). Dalla 0.4.1 il motore li calcola solo mentre qualcuno li legge: mezzo secondo dopo l'ultima
lettura (editor chiuso) si ferma, e l'audio è lo stesso in entrambi i casi (test):

- **Formant monitor:** spettri, inviluppi d'ingresso, obiettivo e uscita, F1–F4 con confidenza.
- **Pitch monitor:** storia di f0 d'ingresso, obiettivo e uscita su scala di semitoni (A4 = 440 Hz).
- **Artifact monitor:** sette indicatori con spiegazione nel tooltip, rischio con i sei fattori, miscela dei motori,
  strategie ZAIC o raccomandazione.

Sei pagine avanzate: Identity, Formants, Voice, Note, Modulation, Engine. Il pannello guidato (`UI/AssistantPanel`) copre i monitor mentre si registra una voce o si
risponde ai confronti. L'editor si ridimensiona da 960×640 a 1920×1280.

## 7. Preset

File JSON versionati (`schema: zygote-pitch-preset`, `schemaVersion: 1`), leggibili:

```json
{ "schema": "zygote-pitch-preset", "schemaVersion": 1, "name": "...", "category": "...",
  "description": "...", "intendedSource": "...", "intendedResult": "...", "limitations": "...",
  "author": "...", "version": "1.0.0",
  "parameters": { "mode": "Vocal", "pitch": 3.0, "preserve": 1.0 } }
```

- **Fabbrica:** 273 preset in 23 categorie, inclusi nel binario (`juce_add_binary_data`) e generati da
  `Tools/Presets/generate_factory_presets.py`.
- **Utente:** in `Documents/ZYGOTE PITCH/Presets/User`.
- **Regole di caricamento:**
  - i parametri mancanti tornano al default, così un preset suona sempre uguale;
  - le chiavi sconosciute vengono ignorate;
  - i valori vengono limitati all'intervallo del parametro;
  - qualità (latenza), AUTO LEVEL, bypass e le due manopole della voce (VOICE PRINT, BREATH PULSE) non vengono mai salvati né applicati.
- **Voci** (0.6.0): `Documents/ZYGOTE PITCH/Voices/<nome>.json` (`schema: zygote-pitch-voice`), scritte solo su richiesta. Contengono la forma del tratto vocale, nessun suono; il campo
  `model` lega un'impronta alle tabelle con cui è stata fatta.

## 8. Build e rilascio

- **Strumenti:** CMake 3.25+, Ninja, MSVC (`scripts/build.ps1`). JUCE 9.0.7 e Catch2 3.16.1 vengono scaricati a
  versioni fissate da `scripts/fetch_dependencies.ps1`.
- **Runtime:** statico, quindi nessun redistribuibile Visual C++.
- **Pacchetti:** `scripts/package_release.ps1` crea gli zip VST3 e Standalone con licenza, avvisi di terze parti,
  istruzioni e SHA-256.
