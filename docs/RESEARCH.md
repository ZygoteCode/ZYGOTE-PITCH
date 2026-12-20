# Ricerca: pitch shifting e formanti

Sintesi della ricerca su pitch e formant shifting professionale in tempo reale per ZYGOTE PITCH (motore ZIPTA). Il rapporto completo, con tutte le citazioni, la matrice dei problemi completa e l'elenco di ogni URL e DOI, è in [research/reports/Pitch shifting e formanti.md](research/reports/Pitch%20shifting%20e%20formanti.md). Le note di ricerca di partenza sono cinque:

- [Prodotti e lamentele degli utenti](research/research_notes/Pitch%20shifting%20e%20formanti/products_and_user_complaints.md)
- [Algoritmi di pitch shifting](research/research_notes/Pitch%20shifting%20e%20formanti/pitch_shifting_algorithms.md)
- [Inviluppo spettrale e formanti](research/research_notes/Pitch%20shifting%20e%20formanti/formant_envelope_methods.md)
- [Pitch tracking e analisi della voce](research/research_notes/Pitch%20shifting%20e%20formanti/pitch_tracking_voice_analysis.md)
- [Approcci neurali e validazione](research/research_notes/Pitch%20shifting%20e%20formanti/neural_and_validation.md)

Le etichette di confidenza seguono le note. **verified** indica una fonte letta per intero; **abstract-only** solo abstract o record; **via snippet** un riassunto del motore di ricerca; **unverified** un dato non confermato; **calculated** una derivazione delle note; **hypothesis** una proposta da misurare. Le misure del progetto sono indicate come *misurato nel progetto, vedi docs/DEVELOPMENT_LOG.md*.

## Panorama prodotti

Il gruppo direttamente confrontabile (trasposizione più formanti) è formato da Slate MetaPitch, zplane élastique Pitch, Soundtoys Little AlterBoy, Waves Vocal Bender e Waves UltraPitch [hypothesis]. Tuner (Auto-Tune, Waves Tune Real-Time), motori di stretching (élastique, Rubber Band, SoundTouch, Radius) e strumenti offline (Melodyne, RX, Flex Pitch) servono per le lamentele o come tetto di qualità, non come metro diretto. I produttori documentano i comandi ma quasi mai latenza, algoritmo e stereo. Le latenze vanno dagli "zero" dichiarati da Vocal Bender (verified) ai 150 ms a 48 kHz di élastique Pitch (via snippet). Waves Tune Real-Time ha 0–4 ms ma dichiara 0 all'host (via snippet). Slate dichiara apertamente che la modalità Low Latency peggiora un po' la qualità (verified). La vera leva di qualità del settore è la divisione in modalità (élastique Soloist/Pro/Efficient, RX Solo/Radius/RT, Melodyne, Ableton, H949-1/-2): nessuno rivendica un algoritmo universale [hypothesis]. Le indicazioni dei produttori favoriscono l'inseguimento *parziale* dei formanti: iZotope suggerisce +2/+3 st di formanti per +4 st di pitch (via snippet), Antares chiede di accompagnare la trasposizione con Throat (via snippet). Nessun produttore o recensore pubblica misure oggettive, e questa è la lacuna da occupare.

## Algoritmi di pitch shifting

La phasiness del phase vocoder (PV) nasce dalla perdita di coerenza verticale fra canali. L'identity locking costa una moltiplicazione complessa per bin, mentre lo scaled locking con β = α rende meglio a overlap 75 %. Resta comunque phasiness udibile per α > 3 (Laroche & Dolson 1997, verified). Lo **shift diretto a picchi in frequenza** (Laroche & Dolson 1999, verified) ha costo indipendente dall'intervallo, ammette un rapporto diverso a ogni frame e rende esplicita la frequenza di ogni picco, quindi l'inviluppo si reimpone dopo lo shift. Con interpolazione lineare servono 75 % di overlap: le bande laterali nel caso peggiore scendono a −51 dB contro −21 dB al 50 %. Petkov & Kleijn 2007 (verified) aggiungono regioni attente ai lobi della finestra, lo scarto dei coefficienti fuori banda e il reset di fase sui salti d'energia; il loro test copre però solo ±3–4 st. PGHI/"Phase Vocoder Done Right" (verified) supera élastique PRO e Melodyne 4 nello stretching (CCR a α = 2: −1,5 e −1,4 rispetto al metodo) e pareggia IRCAM. Ha però un frame di look-ahead, usa fase casuale sotto soglia (quindi non è deterministico) e rende meno sulla voce parlata monofonica.

Nel dominio del tempo, TD-PSOLA preserva implicitamente i formanti a bassa latenza. Con ρ = 0,5 i grani però si toccano appena e producono "buzz", e con ρ = 0,25 restano buchi (calculated). Un delay a due testine produce modulazione al ritmo f_g = |1−ρ|·fs/W: con W = 30 ms vale 2 Hz a +1 st e 33 Hz a +12 st (calculated). La CQT trasforma lo shift in una traslazione, ma l'atomo a 50 Hz dura circa 336 ms (calculated). La latenza di un STFT vale N − 1 campioni: 42,7 ms con N = 2048 a 48 kHz (calculated). Applicare la stessa rotazione per bin a L e R conserva esattamente fase e livello inter-canale (calculated). La proposta è un'architettura a tre percorsi dentro modalità a latenza fissa [hypothesis]: **B**, shift a picchi come default (circa 43 ms); **L**, TD-PSOLA con delay giuntato per correlazione (10–35 ms); **Q**, PGHI deterministico ad alta qualità (circa 108 ms).

## Inviluppo spettrale e formanti

L'LPC va usato per i *parametri* di formante, non come inviluppo di preservazione. A F0 alta i poli si agganciano alle armoniche (Shadle et al. 2016, abstract-only). I tracker LPC sbagliano in media di circa 210 Hz, circa il doppio degli annotatori umani, e con impostazioni non adatte al sesso del parlante Praat sovrastima i formanti maschili di circa 120 Hz (Schiel & Zitzelsberger 2018, verified). Il **true envelope** si appoggia ai picchi armonici invece di stare a metà fra picchi e valli; il suo ordine è limitato da fs/(2·F0), cioè 240 a 100 Hz e 24 a 1 kHz a 48 kHz (calculated; Röbel & Rodet 2005, abstract-only). Il discrete cepstrum regolarizzato è un'alternativa chiusa e deterministica: il condizionamento scende da circa 10⁵ a circa 60, e la risintesi su asse Bark è indistinguibile dall'originale (Cappé et al. 1995, verified). Lo stesso guadagno ln G(f_o) = L_x(f_o/γ) − L_x(f_o/β) copre preservazione (γ = 1), formanti che seguono il pitch (γ = β) e shift dei soli formanti (β = 1) (calculated). Il controllo γ = β^m·2^(Φ/12) aggiunge l'inseguimento parziale [hypothesis]. Lo shift dei formanti è soprattutto uno scaling uniforme della frequenza (Turner & Patterson 2003, verified). Il tracking dei formanti (Viterbi alla Praat, verified) serve ai comandi per formante e alla visualizzazione, non alla preservazione.

## Analisi del pitch e della voce

YIN porta l'errore grossolano dal 10,0 % dell'autocorrelazione allo 0,50 %, con latenza Tmax + T e una confidenza gratuita data da d'(T) (verified). pYIN aggiunge soglie probabilistiche e un HMM: recall 0,977–0,984 contro meno di 0,951 per YIN; è però offline e la versione causale è da costruire (verified). Sul canto RAPT* e YIN* fanno meno errori grossolani (0,65 % e 0,91 %), Praat trova meglio il voicing e YIN ha l'errore fine minore; il riverbero alza il GPE del 3–6 % (Babacan et al., verified). Servono almeno 3 periodi per finestra per il pitch e 6 per l'HNR (Boersma 1993, verified). Una finestra di 46 ms toglie il 16 % della profondità di un vibrato a 7 Hz (calculated). A 1760 Hz un campione di errore sul lag vale 64,7 cents, quindi l'interpolazione sub-campione è obbligatoria (calculated). Onset (spectral flux, Dixon 2006, verified), polifonia (salienza di Klapuri, verified), respiri e sibilanti (abstract-only) possono condividere una sola STFT. Fry e whisper vanno riconosciuti e trattati senza inventare un F0. Il budget di analisi stimato va da circa 15 a 34 ms [hypothesis].

## Approcci neurali e validazione

I metodi neurali pubblicati risintetizzano parlato monofonico a 16–24 kHz: CLPCNet (verified) a 16 kHz, SiFiGAN (verified), HiFi-GAN (not re-checked). Nessuno ha battuto un buon DSP su canto full-band o polifonia. DDSP-VST è archiviato dal 2024 (verified), RAVE richiede convoluzioni con cache per lo streaming (verified) e il determinismo al bit non è garantito fra CPU diverse. Sul fronte della validazione, nessuna metrica oggettiva è validata per il pitch shifting, e quelle pubblicate predicono male perfino la qualità del TSM (Roberts & Paliwal, via snippet). PEAQ, ViSQOL, STOI e LSD valgono solo contro una verità sintetica, nei null test o nei confronti di feature [hypothesis]. La batteria proposta M1–M12 copre errore di F0 in cents, errore dei formanti, distanza d'inviluppo, energia non armonica, phasiness, transienti, click in automazione, identità, null test e stereo [hypothesis]. Il metodo d'ascolto è MUSHRA (ITU-R BS.1534-3, verified): ancore a 3,5 e 7 kHz, al massimo 12 segnali per prova, estratti di circa 10 s, post-screening e circa 20 valutatori, più ancore specifiche come "chipmunk" e PV senza phase locking. Per l'ABX servono almeno 12/16 risposte corrette (p ≈ 0,038, calculated). VCTK 0.92 e VocalSet 1.2 sono CC BY 4.0 (verified) e permettono di pubblicare estratti derivati. MUSDB18 e MedleyDB vanno usati solo internamente.

## Matrice dei problemi

Versione ridotta. La matrice completa, con 22 righe e le etichette di ogni causa, è nel [rapporto](research/reports/Pitch%20shifting%20e%20formanti.md). La colonna "Problema" viene dalle fonti; le cause portano la loro etichetta; soluzioni e test sono proposte progettuali [hypothesis].

| Problema | Causa possibile | Algoritmo coinvolto | Soluzione proposta | Test |
|---|---|---|---|---|
| Chipmunk in trasposizione | Inviluppo scalato del rapporto di pitch (established) | Ricampionamento, PV senza inviluppo | Stima e reimposizione dell'inviluppo; formanti indipendenti dal pitch | F1–F3 ingresso/uscita su ±12 st e 5 vocali; distanza log-spettrale |
| "Cartoon" ai valori estremi | Inviluppo oltre il range plausibile (hypothesis) | Warping lineare | Warp tipo lunghezza del tratto con limite morbido; estremi come effetto | Ascolto per passo; F1/F2 contro lo spazio vocalico |
| Tono innaturale a ±12 st | Inviluppo campionato rado, tilt invariato, rumore trasposto (hypothesis) | PV / PSOLA + inviluppo | Separazione armonico + rumore; compensazione del tilt | Confronto con una vera ottava cantata; MUSHRA |
| "Due cantanti diversi" | L'identità non sta solo in F1–F3 (hypothesis) | Tutti | "Formant follow %"; conservare jitter, shimmer, vibrato | Similarità di embedding; ABX |
| Glitch e comb negli splice | Discontinuità e testine sfasate (established) | Delay, granulare, (W)SOLA | Giunzione sincrona al periodo per correlazione | Rilevatore di click; sweep 0,5–2,0; notch su toni e rumore rosa |
| Eco dei transienti | Ripetizione di segmenti (WSOLA), spalmatura (PV) (established) | WSOLA, PV | Reset di fase agli onset; multi-risoluzione | Pre-eco e tempo d'attacco su batterie e occlusive |
| Phasiness / suono robotico | Coerenza verticale persa; finestra corta (established / hypothesis) | PV | Phase locking ai picchi; finestra adattiva a f0 | Coerenza di fase fra armoniche; A/B con Rubber Band R3 |
| Pop, click, ronzio in tempo reale | Underrun; detector che reagisce ai click (hypothesis) | Tuner e shifter | Codice real-time-safe; riaggancio lisciato | Buffer 32/64; contatore x-run; click detector |
| Latenza alta o dichiarata male | Finestre lunghe; ritardo variabile dichiarato 0 (established / review-based) | PV, pitch-sincroni | Modalità Live e HQ; latenza costante sempre dichiarata | Impulso misurato contro dichiarato; null test dry/wet |
| Fallimento su polifonia e riverbero | Ipotesi di un solo f0 (established); code aperiodiche (hypothesis) | PSOLA, splice | Modalità Poly/Mix; adattamento alla confidenza di periodicità | Accordi, mix, frasi con RT60 0,5/1,5/3 s |
| Click in automazione (nessuna fonte) | Salti di parametro per blocco (hypothesis) | Tutti | Rapporto lisciato per campione in log; inviluppo in dissolvenza | Rampe e gradini; rilevatore di discontinuità |
| Collasso stereo (nessuna fonte) | Decisioni L/R indipendenti (hypothesis) | Tutti | Analisi collegata; opzione M/S | Coerenza inter-canale; stabilità dell'immagine |

## Decisioni per ZYGOTE PITCH

**Fatti di implementazione già misurati.**

- Il true envelope usa un lifter half-Hamming adattivo a F0 che termina a 0,85·fs/f0. L'iterazione parte da un massimo mobile su una spaziatura armonica, con il log-spettro limitato a 90 dB sotto il massimo. Partendo dal log-spettro, dopo 6 iterazioni l'inviluppo restava 18–37 dB sotto i picchi armonici (misurato nel progetto, vedi [docs/DEVELOPMENT_LOG.md](DEVELOPMENT_LOG.md)).
- I formanti vengono da un LPC di ordine 10 sullo spettro di potenza del frame, dalle radici di A(z). Il TE-LPC suggerito dalla letteratura ha reso peggio nei test sintetici del progetto: errore peggiore del 45 % contro il 15 % a f0 110–230 Hz, e F3 perso a 350–400 Hz. Per questo non è stato adottato (misurato nel progetto, vedi [docs/DEVELOPMENT_LOG.md](DEVELOPMENT_LOG.md)).
- Nessuna rete neurale nel percorso audio della v1 (scelta di progetto: le note non trovano una metrica oggettiva validata per giustificarla, e la regola del progetto vieta l'IA senza un vantaggio misurabile).
- La preservazione dei formanti è continua (0–100 %), quindi è disponibile l'inseguimento parziale dei formanti raccomandato da iZotope (scelta di progetto; il comportamento a 100 % e a 0 % è misurato nei test, vedi [docs/DEVELOPMENT_LOG.md](DEVELOPMENT_LOG.md)).

**Da costruire** [hypothesis, dalle note]:

- Modalità davvero diverse e documentate: Voice HQ, Voice Live (con costo dichiarato), Poly/Mix, Character, Robot/Monotone con nota MIDI. Sotto stanno i percorsi B/L/Q, con un selettore che decide dentro la modalità senza cambiare la latenza dichiarata.
- Latenza costante per modalità, sempre dichiarata all'host e pubblicata per frequenza di campionamento.
- Guadagno d'inviluppo regolarizzato, con ripiego sull'inviluppo grossolano nei frame incerti (mai forzare G = 1). Shift dei formanti come warp uniforme; warp all-pass o a tratti da valutare all'ascolto per gli estremi.
- Stereo collegato per default (rotazione condivisa), con opzioni M/S e indipendente.
- Automazione sicura: rapporto lisciato per campione nel dominio logaritmico, cambi d'inviluppo in dissolvenza.
- Analisi YIN/pYIN a passo fisso, con confidenza, voicing, onset, polifonia, fry e un flag di armoniche rade, che guida un misuratore visibile del rischio di artefatto (Caso D: non fingere).

**Da misurare**:

- Latenza misurata contro dichiarata, errore di F0 (incluso il vibrato), errore d'inviluppo e di formanti su vocali sintetiche da 80 Hz a 1 kHz.
- Phasiness e transienti con gli stimoli degli articoli: chirp di Laroche e Dolson, caso del mezzo bin a −50 dB, stimolo PVDR.
- Click in automazione, integrità stereo, determinismo al bit fra dimensioni di blocco, CPU nel caso peggiore.
- Validazione delle metriche con MUSHRA BS.1534-3: solo le metriche correlate con l'ascolto bloccano le release.

**Da evitare**:

- Latenza variabile o dichiarata 0 quando non lo è.
- Inviluppi LPC full-band per la preservazione.
- La fase casuale della PGHI pubblicata e un heap senza limite di costo nel thread audio.
- L/R indipendenti come default.
- Tecniche note solo dall'abstract adottate senza misurarle.
- Codice di Rubber Band o SoundTouch nel prodotto: vanno usati solo come baseline A/B, dopo una verifica di licenza.
- Dataset non commerciali o di licenza ignota nel repository.
- Confondere le modalità Character e Robot con difetti delle modalità trasparenti.
