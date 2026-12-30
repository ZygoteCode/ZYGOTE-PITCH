# ZYGOTE PITCH — Protocollo di misura

Come si misura ZYGOTE PITCH e perché. Le note di ricerca (`docs/research/`) mostrano che **non esiste una metrica
oggettiva validata** per la qualità percepita del pitch shifting. Il protocollo misura perciò grandezze con verità
nota su segnali sintetici e lascia la qualità percepita ai test d'ascolto, che non sono ancora stati fatti.

## 1. Principi

- **Verità nota.** Ogni segnale di prova è sintetico con f0, armoniche e inviluppo noti (`Tests/Support/TestSignals.h`,
  `Analysis/Python/validate.py`). Il modello delle vocali è sorgente-filtro (Fant 1960): risonanze con guadagno
  unitario in continua, sorgente glottale −12 dB/ottava sopra 100 Hz, radiazione +6 dB/ottava.
- **Stimatori indipendenti.** La validazione Python misura con metodi diversi da quelli interni del plugin:
  - periodicità dall'autocorrelazione raffinata a multipli crescenti del periodo;
  - picco spettrale con zero-padding 16×;
  - livelli delle armoniche da FFT lunghe.
- **Uscita allineata.** Prima di confrontare si rimuove la latenza dichiarata (`zpitch_render --align`); la prova
  d'allineamento verifica che sia quella giusta.
- **Soglie motivate.** Ogni soglia dei test ha una ragione scritta accanto, per esempio il minimo teorico dello
  stimatore per la preservazione dei formanti. Quando una misura ha contraddetto un'ipotesi, l'ipotesi è stata
  scartata e annotata in `docs/DEVELOPMENT_LOG.md`.

## 2. Test automatici C++ (Catch2)

`zpitch_tests` (DSP) e `zpitch_plugin_tests` (plugin), eseguiti da `scripts/build.ps1`.

| Area | Test |
|---|---|
| Fondamenti | FFT contro DFT diretta; somma costante dell'overlap-add di Hann; `princarg`; rapporti di pitch esatti |
| Analisi | YIN alle 9 fondamentali della specifica; rumore e silenzio non vocalizzati; true envelope (errore RMS alle armoniche, ripple tra armoniche < 1 dB); formanti LPC-10 di /a/ a 110/160/230 Hz |
| Motori | phase vocoder accurato e ritardo puro a r = 1; accordi (energia fuori dai parziali), accordo con periodo comune non scambiato per una voce, relazioni di fase tra armoniche con e senza vibrato, attacchi senza pre-eco, trilli labiali, canali collegati; PSOLA accurato con passaggio invariato del non vocalizzato; granulare accurato e ritardo esatto a r = 1 |
| ZIPTA | latenza dichiarata per ogni profilo e motore; trasparenza a impostazioni neutre in ogni modalità e motore; formanti in Low Latency e su voci basse; AUTO LEVEL; accordi nella modalità predefinita; suggerimento di High Quality; bypass e mix 0 esatti; accuratezza end-to-end in cents (110/220/440 Hz × ±1, ±5, ±12 st); preservazione dei formanti contro il minimo teorico; nessuna energia creata fuori banda; spostamento dei formanti a pitch invariato; stereo Linked; indipendenza dal blocco dell'host in ogni configurazione; nessuna allocazione e uscita finita su ingressi patologici; PSOLA su vibrato senza ritardo; granulare senza modulazione d'ampiezza profonda; banda alta un'ottava sotto su vocali con armoniche deboli, vocali che cambiano in fretta e voce sopra un rombo (0.5.0) |
| Nota fissa e glide (0.5.0) | la voce resta sulla nota con ogni motore e in Low Latency, consonanti invariate; nessun picco dove una nota finisce e l'altezza letta salta, anche con canali diversi; durata del glide, legato e tasti staccati; accensione e spegnimento in ogni momento senza click e uscita identica da spenti; indipendenza dal blocco dell'host |
| Plugin | ID dei parametri unici; salvataggio e ripristino dello stato; parametri mancanti al default; latenza dichiarata; bypass; MIDI note e pitch bend (con misura del pitch d'uscita); 42 ID e posizioni dei parametri, nomi delle note, tasto MIDI come nota fissa (0.5.0); A/B; raccomandazioni delle modalità; Link |
| Preset | ≥ 250 preset di fabbrica documentati con nomi unici; ogni preset si carica, non cambia qualità né bypass e produce audio finito; salvataggio, ricarica e cancellazione dei preset utente |

## 3. Validazione Python

`Analysis/Python/validate.py` → JSON in `Analysis/Reports/generated/`; `Analysis/Python/report.py` →
`docs/VALIDATION.md`.

1. **Accuratezza del pitch.** Matrice della specifica: 9 fondamentali × ±1, 2, 5, 7, 12, 24 semitoni, per cinque
   configurazioni (phase vocoder in High Quality e in Balanced, PSOLA, granulare, ibrido). Segnali armonici di 2–3 s;
   misura sulla parte stabile, da 0.8 s fino a 0.1 s dalla fine.
2. **Preservazione dei formanti.** Vocale /a/ a 110/150/220 Hz, trasposizioni ±3, 5, 7, 12, con e senza
   preservazione.
3. **Integrità.**
   - null test a impostazioni neutre;
   - impulso allineato con elaborazione attiva;
   - invarianza ai blocchi (512 fissi contro lunghezze casuali);
   - latenza dichiarata per profilo e motore.
4. **CPU.** `zpitch_perf` (5 s per configurazione, 44.1/48/96 kHz).

## 4. Voce reale (VocalSet)

`Analysis/Python/vocalset_eval.py` → `Analysis/Python/vocalset_report.py` → `docs/VALIDATION_VOCALSET.md`. Il dataset
(VocalSet 1.1, CC BY 4.0) viene solo letto da una copia locale e non è distribuito.

- **Selezione:** 20 cantanti × 10 tecniche, un file ciascuno, primi 6 s.
- **Pitch:** f0 frame per frame con NCCF su ingresso e uscita allineata, solo frame vocalizzati con sicurezza ed
  energetici (entro 35 dB dal frame più forte). Si riportano l'errore RMS fine e la quota di errori grossolani
  (> 50 cents).
- **Pavimento della misura:** l'ingresso ricampionato esattamente di r, misurato allo stesso modo.
- **Inviluppo:** spettro medio a lungo termine in terzi d'ottava, con e senza preservazione.
- **Altro:** click (energia sopra 4 kHz oltre 25 dB sopra la mediana locale, assente nell'ingresso), livello, valori
  non finiti.

## 5. Materiale non vocale e fase (dalla 0.3.0)

`Analysis/Python/material_eval.py`, con criteri e tolleranze fissati prima di cambiare il motore e misurati sulla 0.2.0
(`Analysis/Reports/baseline_v0.2.0/material.json`):

- **accordi:** energia fuori da ±5 Hz e ±10 cents dai parziali attesi, livelli dei parziali contro l'accordo ideale;
- **strumenti sintetici con ideale noto** (archi con vibrati indipendenti, accordi di pianoforte, arpeggio pizzicato):
  distanza log-spettrale dallo stesso brano sintetizzato già trasposto;
- **attacchi:** pre-eco, tempo d'attacco, livello di picco;
- **fase:** relazioni tra armoniche su vocali sintetiche e su canto registrato (VocalSet);
- **Low Latency:** latenza, formanti, pitch, forma;
- **volume:** differenza di loudness integrata BS.1770 su canto registrato.

`--compare vecchio.json nuovo.json` elenca ogni caso peggiorato oltre la tolleranza.

## 6. Tracciamento del pitch (PTDB-TUG)

`Analysis/Python/tracker_eval.py` con `zpitch_trackbench`: 4718 frasi lette da 20 parlanti con la f0 di un laringografo
(PTDB-TUG, ODbL 1.0, solo letto da una copia locale). F01–F05 e M01–M05 servono allo sviluppo, gli altri dieci soltanto
al giudizio finale. Misure: errori oltre 600 cents, oltre il 20 %, entro 50 cents, vocalizzato riconosciuto, falsi
allarmi, calibrazione. Tolleranze fissate prima: ottave +0.05 punti, riconoscimento −0.3, falsi allarmi +0.5.

## 7. Voce: inviluppo, fase, respiro, voci roche (dalla 0.4.0)

`Analysis/Python/voice_eval.py`, con criteri e tolleranze fissati e misurati sulla 0.3.0 prima di cambiare il motore
(`Analysis/Reports/baseline_v0.3.0/voice.json`). Ogni segnale è letto lungo la propria traccia di pitch (NCCF, indipendente
dal plugin): le finestre seguono i periodi, così il vibrato non sfuma lo spettro.

- **Voci sintetiche** (sorgente e filtro, 100–600 Hz, vocali che cambiano, vibrato, glissando, respiro), con l'ideale
  noto: la stessa voce sintetizzata alla nuova altezza. Livello di ogni armonica contro il tratto vero, frame per frame
  (`env_dynamic`) e mediato nel tempo (`env_static`); ciò che sta a metà tra le armoniche contro l'ideale (`noise`); fase
  delle armoniche contro l'ideale dopo il miglior spostamento nel tempo (`phase`).
- **Voci roche sintetiche:** ogni secondo impulso più debole e spostato; `octave` è l'errore del livello della seconda
  serie (le armoniche dispari dell'ottava bassa) rispetto alla prima, uscita contro ideale.
- **Canto registrato** (VocalSet, 200 file, primi 5 s): l'inviluppo di riferimento è la linea per le armoniche
  d'ingresso, letta alla frequenza d'uscita; respiro contro l'ingresso alla stessa frequenza.
- **Parlato roco** (PTDB-TUG, parlanti di sviluppo): frame in cui almeno cinque armoniche dispari dell'ottava bassa
  stanno tutte sotto le pari (t di Student oltre 4); `octave` come sopra, uscita contro ingresso. Pavimento della
  misura: 2.0 dB tra due istanti a 10 ms, 3.7 a 20 ms.
- **Tolleranze:** inviluppo 0.3 dB, respiro 1 dB, fase 3°, ottava 0.7 dB; per tecnica di canto il doppio.

`--compare vecchio.json nuovo.json` confronta le mediane per configurazione, shift e tecnica.

## 8. Quando il comparatore legge peggio un'uscita migliore (dalla 0.4.1)

Criteri e tolleranze restano fissi, quindi ogni segnalazione dei comparatori va corretta o spiegata. Una spiegazione vale solo
se la **trasposizione ideale**, misurata allo stesso modo, viene segnalata anch'essa. `Analysis/Python/artefacts.py` lo
verifica su segnali di cui l'ideale è noto:

| Caso | Segnale | Che cosa mostra |
|---|---|---|
| `trill` | lip trill sintetici, −12 st | il ritmo delle labbra non cambia con l'altezza: anche l'ideale viene letto sul ritmo |
| `ltas` | voci sintetiche | spettro a lungo termine: distanza dall'ingresso contro distanza dall'ideale |
| `lowlatency` | voci sintetiche, Low Latency −12 st | armoniche e respiro per banda contro l'ideale |
| `breath` | le stesse voci, otto realizzazioni del respiro | quanto di una differenza è la realizzazione |
| `fry` | 40 fry sintetici impulso per impulso, +12 st | altezza e inviluppo che il comparatore legge sull'ideale |
| `speech` | dieci voci parlate sintetiche, +5 st | errore contro la lettura dell'ingresso e contro l'altezza vera |
| `recordings` | VocalSet ricampionato esattamente, con le formanti rimesse a posto | errori che il comparatore vede dove non ce ne sono |

L'ultimo caso chiede `--vocalset`; gli altri non dipendono da alcun dataset. `--old` aggiunge il renderer di una versione
precedente.

**Tempi.** `ZP_EVAL_NORMAL_PRIORITY=1` tiene i processi di misura a priorità normale: sotto la normale, su un PC occupato, non
avanzano. Le configurazioni che una versione non tocca non si rimisurano: si dimostra su un campione che l'uscita è identica
campione per campione e si riusano le righe della versione precedente (0.4.1: PSOLA e granulare, 160 render su 160).

## 9. Vocali che cambiano, rombo sotto la voce, nota fissa (dalla 0.5.0)

`Analysis/Python/vowel_eval.py`. Le misure della sezione 7 sono mediane sul tempo e non vedono un difetto di 50 ms. Qui si cerca
proprio quello.

- **Vocali** (`vowels`): 144 voci sintetiche, dodici passaggi da una vocale a un'altra in 0.3 s, da 110 a 520 Hz, poco e molto respiro.
  Ogni 10 ms il livello di tre bande (0.3–1.2, 1.2–2.6, 2.6–4.6 kHz) contro l'ideale: la stessa voce sintetizzata alla nuova altezza. Un
  **buco** è un istante in cui una banda dista più di 8 dB dalla propria mediana su ±200 ms.
- **Rombo** (`rumble`): una voce con sotto rumore a 25–90 Hz, un tono a 45 Hz o il ronzio di rete, un'ottava sotto. Quota del tempo
  in cui la banda alta dista più di 8 dB dall'ideale.
- **Canto registrato** (`recorded`): buchi su 160 registrazioni di e, i, o, u e su 80 soffiate di i, u di VocalSet, un'ottava sotto,
  uscita contro ingresso, solo nei tratti chiaramente periodici e nelle bande entro 35 dB dalla più forte.
- **Nota fissa** (`note`): 18 voci sintetiche con vibrato di ±60 e ±110 cents o scale di sei note al secondo, tenute su una nota.
  Riferimento: lo stesso tratto e lo stesso respiro su un'altezza costante. Cents dalla nota, livelli delle armoniche, rumore a metà
  tra le armoniche.
- **Nota fissa su registrazioni** (`note_recorded`): 40 di canto e, con `--ptdb`, 15 di parlato, su tre note, con ogni motore e con
  tasti MIDI. Quota dei frame entro 25 cents, colpi che l'ingresso non ha, picco contro quello dell'ingresso. Il contatore dei
  colpi conta anche gli impulsi di una voce grave, quando il periodo supera i 9 ms e tra l'uno e l'altro c'è silenzio.

**Registrazione per registrazione.** `Analysis/Python/compare_each.py vecchia nuova` elenca, per ogni misura, i casi che peggiorano e che
migliorano oltre un passo minimo. I comparatori giudicano mediane, e una mediana nasconde una registrazione in cui una nota si perde: nella
0.5.0 una regola nuova triplicava l'altezza di una nota morbida per 0.35 s e teneva un fry sulla griglia sbagliata, e nessuna mediana
lo segnalava. Non dà un verdetto: ogni caso in cima all'elenco va aperto.

## 10. Pagina VOICE (dalla 0.6.0)

**Spenta non cambia nulla.** Le due manopole a zero danno la stessa uscita della versione precedente, campione per campione: 308 render (undici materiali, 28
configurazioni) confrontati bit per bit. Per questo le righe delle altre sezioni restano quelle della 0.5.0.

**Modello della voce** (`voice_model.py exam`). Quattro cantanti di VocalSet, mai usati per il modello. Di una nota grave si tiene un'armonica ogni `D`: è una voce acuta di cui si
conosce la verità, le armoniche tolte. Impronta: due secondi di scala veloce su ciascuna di cinque vocali, registrazioni diverse da quelle d'esame. Stanza e fiato spostano le singole
armoniche di 4–5 dB da un istante all'altro: l'errore **sistematico** è la media per registrazione e nodo di frequenza, tolta la parte che quella dispersione vi lascia.

**Dentro il plug-in** (`voice_page_eval.py`).

- `print`: la stessa idea con suono vero. La media di `D` copie spostate di `1/D` di periodo lascia passare un'armonica ogni `D`. Il plug-in canta il risultato un'ottava sotto e le armoniche
  nuove si confrontano con quelle tolte. Controllo: le armoniche vecchie devono uscire com'erano.
- `breath`: indice del battito del fiato (`docs/MATHEMATICS.md`, 3.1.10), letto fuori dal motore. In ingresso per altezza: com'è per natura. In uscita, spento e acceso, accanto al valore
  delle voci vere a quell'altezza.
- `side`: tutto il resto su registrazioni, con ciascuna manopola e con tutte e due: frame giusti e sbagliati, cents, colpi, livello del fiato.
- `vowel_eval.py --set voicePrint=1 --set breathPulse=1` ripete buchi e rombo con le manopole accese.

**Gusto.** Ascoltatori simulati con una regolazione preferita nascosta, acutezza diversa e una svista ogni 25 risposte: distanza dalla preferita, in passi appena udibili, prima e
dopo otto risposte. Dice se il metodo trova un gusto che c'è, non se il risultato piace.

## 11. Test d'ascolto (non ancora svolti)

Proposta per le prossime versioni, dalle note di ricerca:

- **Formato:** test di tipo MUSHRA (ITU-R BS.1534) con riferimento nascosto e ancora.
- **Materiale:** voce parlata e cantata, maschile e femminile, strumenti monofonici e polifonici, batteria.
- **Trasposizioni:** ±2, ±5, ±12 semitoni.
- **Confronti:** ZYGOTE PITCH nei suoi motori e, come riferimenti esterni, librerie open source come Rubber Band e
  SoundTouch. Queste sono usate solo come baseline A/B, mai come codice distribuito.
- **Dataset con licenze permissive:** VCTK (CC BY 4.0), VocalSet (CC BY 4.0), Common Voice (CC0).
