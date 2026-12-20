# ZYGOTE PITCH — Matematica degli algoritmi

Questo documento descrive le formule effettivamente implementate in `Source/DSP` (libreria `zpitch_dsp`, C++20,
indipendente da JUCE). Le fonti sono indicate per ogni metodo. Dove una costante è una scelta del progetto è detto, e
dove è stata scelta con una misura il riferimento è `docs/DEVELOPMENT_LOG.md`. Notazione: `fs` frequenza di
campionamento, `N` lunghezza della FFT, `H` hop, `r = 2^(s/12)` rapporto di trasposizione per `s` semitoni,
`princarg(x)` riduzione della fase in `[-π, π)`.

## 1. Fondamenti

### 1.1 FFT reale

FFT radix-2 complessa di lunghezza N/2 sui campioni pari/dispari interlacciati, seguita dal passo di separazione
standard (`Source/DSP/Core/Fft.cpp`). Diretta non scalata, inversa scalata 1/N. I test la confrontano con una DFT
diretta (errore < 1e-9).

### 1.2 Finestre e overlap-add

Analisi e sintesi con finestra di Hann `w[n] = 0.5 − 0.5 cos(2πn/N)`. Con sovrapposizione `O = N/H ≥ 4`, il fattore di
normalizzazione dell'overlap-add è `1 / Σ_m w²[n − mH]`, costante per ogni `n` (verificato nei test per O = 4, 8, 16).

## 2. Source Characterization Engine (SCE)

### 2.1 Frequenza fondamentale (YIN e tracciamento probabilistico)

De Cheveigné & Kawahara 2002 (passi 1–5), funzione differenza calcolata con FFT:

- `d(τ) = Σ_{j=0}^{W−1} (x_j − x_{j+τ})²`, finestra `W = ⌈fs / 50 Hz⌉`, frame `2W`;
- normalizzazione cumulativa `d'(τ) = d(τ) · τ / Σ_{j=1}^{τ} d(j)`, `d'(0) = 1`;
- primo minimo locale con `d'(τ) < 0.15`, altrimenti il minimo globale;
- **verifica dei multipli** (aggiunta del progetto): se a un multiplo intero `kτ` (k = 2…4) c'è una valle con
  `d'(kτ) ≤ 0.5·d'(τ)` e almeno 0.04 più bassa, il periodo è `kτ`. Su VocalSet (voce belt, terza armonica rinforzata
  da F1 vicino a 1 kHz) le valli a T/3 e 2T/3 valevano 0.07–0.16, sotto soglia, contro 0.005–0.02 al periodo vero, e
  la regola del primo minimo restituiva 3·f0. Per un periodo vero `d'(2T) ≈ d'(T)`, quindi la verifica non sposta
  un'ottava sotto una stima corretta; il margine assoluto evita gli scatti dovuti al rumore numerico quando entrambe
  le valli sono prossime a 0;
- interpolazione parabolica sul minimo;
- frame vocalizzato se `d' < 0.3`, confidenza `1 − d'`;
- mediana di `log2 f0` sugli ultimi 3 frame vocalizzati, che scarta gli errori d'ottava isolati.

Questa è la **modalità classica**. Dalla 0.2.0 la modalità predefinita è **probabilistica**, sul modello di pYIN
(Mauch & Dixon 2014), resa causale:

1. **Candidati:** i primi 8 minimi locali di `d'` in ordine di ritardo più gli 8 più profondi tra gli altri,
   raffinati con la parabola; a ognuno si applica la verifica dei multipli. Tenere solo i più profondi perdeva il
   periodo vero di una voce acuta pulita, i cui 17 multipli hanno tutti `d' ≈ 0`.
2. **Probabilità dei candidati:** 100 soglie `s = 0.01…1.00` pesate con una Beta(2, 34/3) (media 0.15, la soglia
   classica). Per ogni soglia il primo candidato sotto `s` prende il peso della soglia; se nessuno è sotto, il minimo
   globale ne prende `p_a = 0.01` e il resto va a "non vocalizzato".
3. **Modello di Markov nascosto** su celle di 20 cents tra `f_min` e `f_max`, ciascuna vocalizzata o no, filtrato in
   avanti (nessuno sguardo al futuro, quindi nessuna latenza in più):
   - il pitch si muove al più di 12 celle (2.4 semitoni) per hop con nucleo triangolare, più un termine uniforme
     dello 0.5 % per i salti (arpeggi d'ottava); pYIN usa 2.5 semitoni e nessun termine di salto;
   - la sonorità resta con probabilità 0.99 (come pYIN).
4. **Uscita:** `P(vocalizzato)`; f0 del candidato più vicino alla cella vocalizzata più probabile; vocalizzato se
   `P > 0.5`; confidenza `P · (1 − d')`. Il candidato resta disponibile anche quando il frame non è vocalizzato (serve
   al mantenimento del periodo in PSOLA, 3.2).

Misure (Tests/Unit/AnalysisTests.cpp e VocalSet, docs/DEVELOPMENT_LOG.md):

- arpeggio sintetico con salti d'ottava 110–440 Hz: 0 errori su 140 frame lontani dai cambi di nota;
- voce contro rumore alternati: `P(vocalizzato)` medio 1.00 sulla voce, 0.0001 sul rumore;
- voce soffiata con fondamentale debole: errori d'ottava non superiori al classico (0 per entrambi a 98, 196, 330 Hz);
- lip trill su VocalSet: frame vocalizzati dall'82.6 % al 91.3 % (la tecnica è vocalizzata per tutta la durata).

Le stime vengono calcolate ogni 256 campioni (a 48 kHz, scalati con fs). Ogni stima porta due tempi:
`computedAt` (ultimo campione usato) e `describes = computedAt − W − hop` (centro del frame, un hop prima per la
mediana). Le interrogazioni `query(when, now)` restituiscono la stima che descrive meglio `when` tra quelle con
`computedAt ≤ now`. L'uscita non dipende quindi dalla suddivisione in blocchi dell'host (test con blocchi casuali da 1
a 2000 campioni: differenza 0).

### 2.2 Descrittori della sorgente

- **Livello e rumore di fondo:** livello per hop; rumore di fondo come minimo dei livelli su 8 s (statistiche minime).
- **Livello di riferimento vocalizzato:** media mobile dei frame con confidenza > 0.7, usata per riconoscere i respiri.
- **Polifonia:** aperiodicità `d'` del frame.
- **Onset:** flusso spettrale con soglia adattiva (Dixon 2006).
- **Piattezza spettrale (200 Hz – 8 kHz):** media geometrica / media aritmetica della potenza; serve a riconoscere le
  consonanti non vocalizzate.

## 3. Pitch Transformation Engine (PTE)

### 3.1 Phase vocoder a picchi (Laroche & Dolson 1999)

Per ogni frame (analisi con Hann, N = 2^11…2^13 a 48 kHz secondo la qualità, sovrapposizione 4…16), con
**inquadratura a fase zero**: il frame finestrato è ruotato di N/2 prima della FFT, e ruotato indietro dopo la
IFFT, così ogni fase si riferisce al centro del frame (sezione 3.1.1):

1. **Picchi:** bin `k` con modulo maggiore dei vicini entro ±2 bin e sopra −80 dB rispetto al massimo del frame.
2. **Regioni d'influenza:** confine nel minimo spettrale tra due picchi consecutivi.
3. **Frequenza istantanea del picco** (in bin): `ŵ = k + princarg(φ_k − φ'_k − ω_k H) / (2πH/N)` con `ω_k = 2πk/N`,
   cioè `ω̂ = ω_k + princarg(φ − φ_prev − ω_k H) / H` in radianti per campione.
4. **Bin di destinazione:** `k' = round(r ŵ)`. Spostamento intero `d = k' − k` applicato a tutta la regione.
5. **Fase di sintesi del picco:** `ψ = ψ_prev + 2πH r ŵ / N`. `ψ_prev` è la fase del picco del frame precedente con
   destinazione entro ±1 bin; se non esiste, o il frame è un transiente, `ψ = φ_k` (ripartenza).
5b. **Phase locking armonico (forma invariata, dalla 0.2.0).** Un segnale armonico `Σ A_h cos(h θ + δ_h)` conserva
   la forma d'onda se ogni armonica riceve `ψ_h = φ_h + h D`, con `φ_h` la sua fase d'analisi e `D` la differenza
   accumulata tra fase di sintesi e fase d'analisi della fondamentale: `D ← D + 2πH (r − 1) ŵ_0 / N` a ogni hop
   (ridotto modulo 2π, perché `h` è intero; resta continuo anche se `r` cambia).
   - `ŵ_0` è la fondamentale ai minimi quadrati dei picchi armonici del frame, `Σ m h ŵ_h / Σ m h²` (`m` modulo;
     armoniche assegnate prima con la f0 del tracker fino a `h = 6`, poi con la stima). La prima versione legava le
     armoniche alla fase propagata del picco della fondamentale: il suo errore di frequenza tornava moltiplicato per
     `h` in ogni armonica (VocalSet, lip trill a −12 st: errori grossolani dall'8 al 48 %; 55 Hz in Balanced:
     39 cents).
   - Condizioni: armoniche risolte (spaziatura ≥ 4 bin, il lobo principale di Hann), almeno 3, residuo pesato del fit
     < 0.15 bin, confidenza > 0.8, `|d ln f0/dt| < 0.8` al secondo tra frame consecutivi.
   - Aggiornamento morbido: `ψ_h ← ψ_h + 0.5·princarg(φ_h + h D − ψ_h)`. All'aggancio `D` è scelto tra 64 valori come
     quello che le fasi correnti seguono già meglio (massimo di `Σ m cos(ψ_h − φ_h − h D)`), così agganciarsi non
     sposta le fasi. Senza questa scelta, con vibrato ±1 st, ogni riaggancio tirava le fasi e il livello a +5 st
     scendeva a −1.81 dB (senza locking −1.32 dB, ora −1.40 dB).
   Propagate ciascuna per conto suo, le fasi delle armoniche perdevano ogni relazione: 60–130° dalle relazioni
   dell'ingresso su una vocale sorgente-filtro (sezione 3.1.2).
6. **Phase locking a identità:** tutti i bin della regione ruotano di `θ = ψ − φ_k`, conservando le relazioni di fase
   attorno al picco.
7. **Guadagno di correzione** (sezione 4): letto al bin di destinazione e applicato a tutta la regione, così lobo
   principale e lobi laterali di una sinusoide sono scalati insieme. Le regioni il cui picco non è un'armonica della
   f0 del frame (entro `0.2 ŵ_0`) non superano il limite base della correzione (24 dB, sezione 4.6).
8. **Transienti:** nei frame con flusso spettrale sopra soglia la fase riparte e una quota `b` dello spettro non
   trasposto viene mantenuta (`b` dipende da Transient Preserve e dalla modalità). Il flusso è la salita media (dB)
   del modulo sopra 1 kHz sui bin entro 60 dB dal massimo **dell'intero frame** (almeno 4 bin). Fino alla 0.1.1 il
   riferimento era il massimo sopra 1 kHz: su un tono basso quei bin contengono solo dispersione della finestra, il
   cui livello oscilla di molti dB da un frame all'altro con la fase del parziale. Il 24 % dei frame di un tono
   stazionario a 220 Hz era preso per transiente e ripartiva di fase, spezzando il parziale trasposto in componenti a
   pochi hertz l'una dall'altra (energia fuori dai parziali −1.8 dB; ora −77 dB).

#### 3.1.1 Perché la fase va riferita al centro del frame

Spostare una regione di `d` bin interi lascia, dentro il frame, un errore di frequenza `δ = ŵ + d − rŵ` fino a
±1 bin. Con la fase riferita all'inizio del frame, al centro (dove la finestra pesa di più) diventa uno sfasamento
`πδ`. Per un parziale stazionario resta costante e si compensa. Sotto vibrato `δ` cambia da frame a frame, e i frame
sovrapposti si cancellano in parte: misurato −3,2…−6,5 dB con vibrato di 5 Hz a N = 4096, preservazione disattivata.
Con la fase al centro l'errore è nullo dove la finestra è massima: −0,4…−1,3 dB (docs/DEVELOPMENT_LOG.md).

#### 3.1.2 Phasiness e valutazione di PGHI

La "phasiness" è la perdita delle relazioni di fase tra i parziali (coerenza verticale): la forma del periodo cambia e
gli impulsi si spalmano. Misura (`Analysis/Python/pghi_eval.py`, vocale sorgente-filtro a fase naturale, f0 110 e
220 Hz, anche con vibrato ±50 cents):

- **errore di forma:** per finestre di 3 periodi, fasi armoniche ai minimi quadrati `θ_h`; `δ_h = θ_h − h θ_1` non
  dipende dall'origine dei tempi e fissa la forma d'onda; errore = media pesata con l'ampiezza di
  `|princarg(δ_h,uscita − δ_h,ingresso)|`. Il ricampionamento esatto dà 0.0°;
- **deriva:** deviazione standard circolare di `δ_h` nel tempo;
- **picco degli impulsi:** fattore di cresta per periodo nella banda 1.5–5 kHz, contro il ricampionamento esatto.

PGHI è stato provato nella forma pubblicata (Průša & Holighaus 2017, "Phase vocoder done right", con la versione in
tempo reale RTPGHI): modifica della durata di `r` con integrazione a heap del gradiente di fase, poi
ricampionamento di `1/r`. Due varianti per la derivata temporale della fase: dal modulo (relazioni della finestra
gaussiana, Hann con `γ = 0.25645 L²`) e dalla fase d'analisi (frequenza istantanea).

Esito, prima del phase locking armonico:

| Metodo | Errore di forma | Deriva (stazionario / vibrato) | Cresta impulsi vs ricampionamento |
|---|---|---|---|
| PV del plugin (Balanced, High) | 62–128° | 0° / 24–125° | −0.3…−6.1 dB |
| PGHI, gradiente temporale dal modulo | 68–100° | 95–150° / 25–93° | −0.2…−2.8 dB |
| PGHI, gradiente temporale dalla fase | 32–98° | 0–1° / 10–20° | −2.3…+1.7 dB |

PGHI ricostruisce la fase dal modulo: è coerente, ma non può recuperare le relazioni di fase della voce, perché il
modulo di armoniche risolte non le contiene. Per la voce la soluzione mirata è il phase locking armonico (punto 5b):
nel test unitario l'errore delle relazioni di fase passa da 75–132° a 0.0007–0.07°. PGHI non è stato adottato; i
valori dopo il locking sono in docs/DEVELOPMENT_LOG.md.

Con `r = 1` e guadagno unitario il frame passa invariato. Il motore diventa allora un ritardo esatto di `N − 1`
campioni (test: identità bit a bit). In stereo Linked, picchi, regioni e rotazioni vengono dal segnale di
riferimento (somma dei canali) e sono identici per entrambi i canali, così l'immagine stereo è conservata.

### 3.2 TD-PSOLA

Moulines & Charpentier 1990, nella forma con marcatori sincroni al periodo:

- **Mark di analisi:** a passi di un periodo `T_a`, raffinati sul massimo di energia (costante 0.7 ms) entro
  ±0.25·T_a, pesato `1 − 0.3|k − k_pred|/search` verso la previsione. Un mark viene piazzato solo quando la stima di
  pitch che descrive la sua posizione è disponibile (anticipo `W + 1.5·hop`).
- **Frame non vocalizzati:** mark ogni 5 ms con `r = 1`, quindi le consonanti passano invariate.
- **Mantenimento del periodo (dalla 0.2.0):** un frame che il tracker non chiama vocalizzato ma che è "simile a voce"
  (`d' < 0.5`, sopra −70 dBFS ed entro 30 dB dal livello dei frame vocalizzati: fry, lip trill, attacchi ruvidi)
  tiene l'ultimo periodo valido e segue il candidato del tracker finché resta entro un semitono; ogni candidato
  coerente rinnova il mantenimento, che senza candidati termina dopo 600 ms. Un tratto simile a voce senza frame
  vocalizzati prima parte dal suo candidato quando questo resta coerente per 15 ms di mark consecutivi. Così fry e lip
  trill vengono trasposti invece di passare al pitch originale.
- **Mark di sintesi:** avanzano di `T_s = T_a / r`; ognuno usa il mark di analisi più vicino.
- **Grani:** Hann di semilarghezza `h = min(max(T_a, T_s/2), T_max)`. Con il fattore di formante `α` il grano viene
  ricampionato: posizione d'ingresso `m + (o − s)·α`, semilarghezza d'uscita `h/α`, con `α ∈ [0.5, 2]`.
- **Uscita:** somma dei grani normalizzata con la somma delle finestre.
- **Latenza fissa:** `(0.25 + 1 + 2)·T_max` a 60 Hz più l'anticipo del pitch, cioè 3944 campioni a 48 kHz
  (docs/DEVELOPMENT_LOG.md).

### 3.3 Granulare a bassa latenza

- **Testine:** due su una linea di ritardo; ogni ritardo varia di `1 − r` per campione e resta in
  `[D_min, D_min + W]`, con `D_min = 1.5 ms` e `W_nom = 22 ms`.
- **Pesi:** `sin²(π (d − D_min)/W)`; le due testine distano `W/2`, quindi la somma dei pesi resta costante.
- **Ingresso periodico** (confidenza > 0.7, cioè `d' < 0.3`; 0.6 fino alla 0.1.1, ma il tracciamento probabilistico
  chiama vocalizzati anche frame più ruvidi, il cui periodo oscilla): `W = 2·round(W_nom / 2T)·T`, cioè un numero
  **pari** di periodi. Così le
  testine sono in fase; con un numero dispari erano in opposizione e la dissolvenza cancellava il segnale (misura in
  docs/DEVELOPMENT_LOG.md).
- **Rientro:** la testina che esce dall'intervallo (dove il suo peso è 0) rientra al bordo opposto, a `±W/2`
  dall'altra testina.
- **Latenza:** `D_min + W_nom/2` = 600 campioni a 48 kHz.

### 3.4 Ibrido

Peso PSOLA obiettivo: `w* = smoothstep(c; 0.55, 0.85) · [|s| ≤ 12] · [f0 ≥ 70 Hz]`, con `c` la confidenza YIN.

- Il peso viene levigato con una costante di 50 ms. La confidenza è quella dell'istante d'ingresso da cui proviene il
  campione d'uscita (`t − latenza`): letta all'istante d'ingresso più recente, anticipava il contenuto di circa
  57 ms.
- Il peso effettivo è moltiplicato per la **quota vocalizzata** di PSOLA in quel campione (la parte di grani presi da
  mark vocalizzati, quindi trasposti): `w_PSOLA,eff = w_PSOLA · v`, `w_PV = 1 − w_PSOLA,eff`. Dove PSOLA lascia
  passare grani non vocalizzati al pitch originale subentra subito il phase vocoder. Misura: componente non trasposta
  −15 dB prima, −28 dB dopo (docs/DEVELOPMENT_LOG.md).
- Le uscite dei motori sono allineate con linee di ritardo alla latenza comune, il massimo tra quelle attive.
- Solo l'integrità Adaptive usa l'ibrido quando il motore è Auto; Manual e Assisted risolvono Auto in modo statico.

## 4. Inviluppo spettrale e formanti (FPE, FTE)

### 4.1 True envelope

Imai & Abe 1979; Röbel & Rodet 2005. Con `L(k) = ln|X(k)|`:

- **Soglia:** `L` è limitato a 90 dB sotto il proprio massimo.
- **Avvio:** `A_0 = max_{|j−k| ≤ f0/2} L(j)`, il massimo mobile su una spaziatura armonica (1 kHz per l'inviluppo
  grossolano), calcolato in O(N) con van Herk / Gil-Werman.
- **Iterazione:** `V_i = IDFT{c · h}` con `c = DFT^{-1}{A_{i−1}}` e `h` half-Hamming che termina a
  `L_q = 0.85·fs/f0` quefrenze (0.85·fs/1000 per l'inviluppo grossolano); poi `A_i = max(A_{i−1}, V_i)`.
- **Arresto:** dopo al più 6 iterazioni, o quando `max(A − V) < 2 dB`.

Scelte misurate (docs/DEVELOPMENT_LOG.md):

- La lunghezza del lifter riduce l'errore alle armoniche da 1.8–4.0 dB a 0.8–2.2 dB, con ripple tra armoniche ≤ 0.6 dB.
- L'avvio dal massimo mobile porta l'inviluppo entro 0–1 dB dai picchi in 2 iterazioni. Partendo da L restava
  18–37 dB sotto dopo 6 iterazioni.

#### 4.1.1 Armoniche rade (voci acute, falsetto) e frame simili a voce (fry)

- **Inviluppo per i picchi armonici:** per ogni armonica `h f0` il massimo di `L` entro `±0.3 f0`, raffinato con la
  parabola; tra due armoniche interpolazione di Hermite cubica (Catmull-Rom, pendenze dai vicini), costante prima della
  prima e dopo l'ultima. Con segmenti lineari un picco formantico che cade tra due armoniche veniva tagliato dalla
  corda: il livello d'uscita di una vocale a 440 Hz trasposta di +5 st era 4.0 dB sotto l'ideale (con la cubica 3.2 dB;
  la cubica è più vicina all'ideale in 20 casi su 24 tra 262 e 587 Hz a ±5 e ±12 st). È esatto
  alle armoniche, dove il lifter `0.85 fs/f0` non riesce a seguire i cambi di livello da un'armonica all'altra quando
  le armoniche sono poche. Si usa nei frame con confidenza > 0.8, con peso `smoothstep(f0; 200, 300 Hz)` rispetto al
  true envelope.
  - Pavimento dello stimatore nella misura di preservazione (vocale /a/ sintetica): true envelope 2.6–13 dB a
    f0 220–784 Hz, inviluppo armonico 0.1–6 dB.
  - Errore di preservazione del plugin a 330–587 Hz: da 4.2–10.0 dB a 0.5–4.3 dB (test "high voices with sparse
    harmonics").
  - Solo su pitch stabile: il peso è moltiplicato per `1 − smoothstep(σ; 10, 25 cents)`, con `σ` la deviazione
    standard di `1200 log2 f0` su circa 300 ms (media e varianza esponenziali sui tick vocalizzati). Sotto vibrato le
    armoniche spalmate facevano muovere l'inviluppo con il vibrato: su VocalSet, scale con vibrato a −5 st, errore RMS
    di pitch da 7.7 a 8.8 cents; con la condizione 7.7.
- **Frame simili a voce non vocalizzati** (stessa definizione del mantenimento in PSOLA): lifter del candidato del
  tracker, con f0 di almeno 100 Hz (impulsi irregolari, struttura fine non armonica), invece dell'inviluppo grossolano
  a 1 kHz pensato per il rumore, che fondeva F1 e F2.

### 4.2 Formanti (LPC-10, radici)

- **Spettro:** la potenza del frame su 0–5.5 kHz, pre-enfatizzata con `|1 − 0.9 e^{−jπk/K}|²`, dà l'autocorrelazione
  `R(τ) = Σ_k P(k) cos(πkτ/K)`.
- **Modello:** finestra di lag gaussiana (60 Hz), correzione di rumore bianco (−40 dB), Levinson-Durbin di ordine 10.
- **Radici:** quelle di `A(z)`, con iterazione di Durand-Kerner che parte dalle radici del frame precedente.
- **Formanti:** per ogni radice `z = ρe^{jθ}` alla frequenza di banda `2f_c`:
  - `F = θ f_c / π`, `B = −ln(ρ) · 2f_c / π`;
  - tenute quelle con 90 Hz < F < f_c − 100 Hz e B < 800 Hz;
  - confidenza = `(1 − smoothstep(B; 200, 800)) · smoothstep(L − L_max; −45, −25)` dB.
- **Scelta misurata:** l'LPC adattato al true envelope (TE-LPC) era peggiore sulle vocali di test.

### 4.3 Traiettorie dei formanti

Ogni stima viene associata alla traccia più vicina in log-frequenza.

- **Levigatura:** costante di 15 ms alla frequenza dei frame.
- **Salti oltre 1/3 di ottava:** accettati solo dopo due frame coerenti.
- **Formante non vista:** la confidenza decade con costante di 150 ms.

### 4.4 Inviluppo obiettivo

Con `E` l'inviluppo della sorgente (log naturale, levigato nel tempo con costante fino a 40 ms tranne sui
transienti), `p` la preservazione, `α` lo spostamento di formante e `k_orig` il peso di "mantieni l'inviluppo
originale" (consonanti e respiri, sezione 5):

- `log2 α_f = (1 − k_orig) [log2 α + (1 − p) log2 r]`
- `E_t(f) = E(M(f))`. `M` è la mappa lineare a tratti con nodi `(α_f β_i F_i → F_i)` per le formanti spostate
  individualmente, dove `β_i = 2^{c_i s_i/12}`, `s_i` lo spostamento richiesto e `c_i` la confidenza; senza
  spostamenti individuali `M(f) = f/α_f`.

### 4.5 Modellazione dell'obiettivo

- **Intensità:** `E_t ← Ē_t + γ(E_t − Ē_t)`, con `Ē_t` versione più liscia (lifter a un quarto della lunghezza).
- **Guadagni per formante:** campane gaussiane in log-frequenza centrate in `α_f β_i F_i`, larghe `B_i/F_i` ottave
  (limitate a 0.08–0.5), di ampiezza `g_i · c_i`.
- **Tilt:** `+ τ · log2(f / 1 kHz)` dB.
- **Compensazione della brillantezza:** sottrae la variazione del bilancio (2–8 kHz contro 200 Hz – 1 kHz) tra obiettivo
  e sorgente, convertita in pendenza.

### 4.6 Correzione e regolarizzazione

`G(f) = E_t(f) − E(f/r)`. `E(f/r)` è l'inviluppo che lo spettro trasposto porta con sé, perché le parziali si muovono
di `r` con le loro ampiezze. Regolarizzazione:

- `|G| ≤ G_max`: 24 dB, 18–30 dB secondo la modalità, ridotto dalla strategia ZAIC "correction limit"; dalla 0.2.0
  moltiplicato per `clamp(d/8, 1, 2)`, con `d = 12·|log2 r − log2 α_f|` la distanza in semitoni tra l'inviluppo
  trasposto e quello obiettivo. Una caratteristica spostata di `d` semitoni richiede una correzione pari circa alla
  pendenza dell'inviluppo per `d`: la vocale di test chiede fino a 36.5 dB a 12 st (3 dB per semitono). Con 24 dB fissi
  la correzione si saturava e l'errore a ±12 st era 6.3–6.5 dB contro un pavimento dello stimatore di 1.7–2.3 dB;
  ora 2.2–2.3 dB. Fino a 8 st non cambia nulla. Oltre il limite base solo le regioni armoniche (punto 7 di 3.1): tra
  le armoniche, nel lip trill e nella voce soffiata a −12 st, c'è rumore, e alzarlo di oltre 24 dB toglieva
  periodicità all'uscita (frame periodici del lip trill da 378 a 245; con il limite solo armonico 338);
- `G` pesato con `smoothstep(E(f/r) − E_max; −72, −60)` dB, cioè nessuna correzione dove l'inviluppo della sorgente è
  sul suo fondo;
- con `p = 1`, `α = 1`, `r = 1` e impostazioni neutre `G = 0` esattamente.

## 5. Identity Preservation (IPE) e Temporal Continuity (TCE)

- **Consonanti e respiri:**
  - `u = (1 − c) · smoothstep(piattezza; 0.06, 0.25)` misura quanto il frame è non vocalizzato;
  - respiro `b = u · smoothstep(L_voc − L; 10, 20)` dB, consonante `u − b`;
  - `k_orig = preserve_consonants · consonante + preserve_breath · respiro`.
- **Transienti:** ripartenza della fase e quota non trasposta (3.1); in PSOLA i grani non vocalizzati passano con
  `r = 1`.
- **Continuità:**
  - tracce di fase dei picchi (3.1) e traiettorie dei formanti (4.3);
  - levigatura temporale dell'inviluppo;
  - parametri levigati a frequenza di controllo (256 campioni);
  - peso ibrido levigato in 50 ms;
  - bypass con dissolvenza di 20 ms.

## 6. Modalità

Ogni modalità fissa una strategia (motore preferito, uso di PSOLA, sensibilità e quota dei transienti, limite di
correzione, sovrapposizione extra) e un insieme di valori suggeriti (`Source/DSP/ZIPTA/ZiptaParameters.cpp`).

| Modalità | Motore preferito | PSOLA | Sens. transienti | Quota transienti | G_max | Overlap extra |
|---|---|---|---|---|---|---|
| Transparent | Phase Vocoder | no | 0.5 | 0 | 24 dB | ×2 |
| Vocal | Hybrid | sì | 0.6 | 0 | 24 dB | ×1 |
| Polyphonic | Phase Vocoder | no | 0.5 | 0 | 18 dB | ×1 |
| Monophonic | Hybrid | sì | 0.5 | 0 | 24 dB | ×1 |
| Transient Preserve | Phase Vocoder | no | 0.9 | 0.6 | 18 dB | ×1 |
| Creative | Granular | no | 0.3 | 0 | 30 dB | ×1 |
| Extreme | Phase Vocoder | no | 0.7 | 0 | 30 dB | ×2 |

"Low Latency" e "High Quality", elencate come modalità nella specifica, sono profili di qualità (sezione 7). Cambiano
risoluzione e latenza, non la strategia.

## 7. Profili di qualità e latenza

| Profilo | N (48 kHz) | Overlap | Latenza PV a 48 kHz |
|---|---|---|---|
| Eco | 2048 | 4 | 2047 campioni (42.6 ms) |
| Low Latency | 2048 | 4 | con motore Auto: granulare, 600 campioni (12.5 ms) |
| Balanced | 2048 | 8 | 2047 (42.6 ms) |
| High Quality | 4096 | 8 | 4095 (85.3 ms) |
| Ultra | 4096 | 16 | 4095 (85.3 ms) |
| Offline Master | 8192 | 16 | 8191 (170.6 ms) |

N scala con fs: un ordine in più da 96 kHz in su, uno in meno a 24 kHz. La latenza dichiarata è il massimo tra i motori
attivi: PSOLA e Hybrid 3944 campioni (82.2 ms), granulare 600. Il plugin la calcola dai parametri e la comunica
all'host.

## 8. Artifact Prediction (APE), Artifact Suppression (ASE), Reconstruction & Verification (RVE)

### 8.1 Stima del rischio (APE)

Sei fattori in [0, 1]:

| Fattore | Formula |
|---|---|
| Shift | `smoothstep(|s|; 2, 19)` |
| Confidenza | `1 − c` |
| Polifonia | `smoothstep(d'; 0.2, 0.45)` |
| Transienti | `smoothstep(onset/s; 1, 6)` |
| Moto dei formanti | `smoothstep(|α| + (1 − p)|s| + 0.25 Σ|s_i|; 2, 12)` |
| Rumore | `smoothstep(floor − livello; −35, −15)` |

Combinazione pesata per motore:

- PV: 0.35 shift + 0.25 transienti + 0.2 formanti + 0.1 rumore (+0.1 in Eco);
- PSOLA: 0.35 confidenza + 0.35 polifonia + 0.2 shift + 0.1 formanti;
- granulare: 0.5 shift + 0.3 polifonia + 0.2 transienti.

Il rischio totale è la media pesata con i pesi dei motori attivi. È una **previsione** della difficoltà, non una misura
dell'uscita.

### 8.2 Strategie (ASE, ZAIC)

Solo in modalità Adaptive:

| Strategia | Quando | Effetto |
|---|---|---|
| Transient boost | fattore transienti > 0.5 | +0.2 sensibilità e quota dei transienti |
| Formant smoothing | moto eccessivo dei formanti d'uscita | +0.3 levigatura |
| Correction limit | correzione spesso al limite | G_max ridotto |
| Consonant guard | frame non vocalizzati | inviluppo originale |
| PSOLA for voice / PV fallback | voce monofonica confidente / incertezza | scelta del motore ibrido |
| Low-latency path | profilo Low Latency | motore granulare |

In Assisted il motore raccomandato è quello col rischio minore, mostrato senza applicarlo.

### 8.3 Indicatori del monitor (RVE)

Ingresso allineato (ritardato della latenza) e uscita vengono rianalizzati con gli stessi stimatori (YIN, true
envelope, LPC) ogni 8 hop. Indicatori, ciascuno mappato con `smoothstep`:

| Indicatore | Misura | Soglie |
|---|---|---|
| Pitch | deviazione standard dell'errore f0 uscita/target | 5–40 cents |
| Formants | moto delle formanti d'uscita assente nell'ingresso | 0.01–0.12 ottave |
| Spectral | flusso spettrale d'uscita in eccesso | 0.5–4 dB |
| Transients | perdita di nitidezza degli onset | 0.15–0.6 |
| Phase | oscillazione d'ampiezza delle parziali forti | 0.5–4 dB |
| Grains | discontinuità alle giunzioni dei motori nel tempo, relativa all'RMS | 0.05–0.3 |
| Stereo | variazione della correlazione tra canali | 0.05–0.3 |

Errore d'inviluppo: RMS tra inviluppo obiettivo e d'uscita, 150 Hz – 6 kHz.

## Fonti

- A. de Cheveigné, H. Kawahara, "YIN, a fundamental frequency estimator for speech and music", JASA 111(4), 2002.
- J. Laroche, M. Dolson, "New phase-vocoder techniques for pitch-shifting, harmonizing and other exotic effects",
  IEEE WASPAA 1999.
- E. Moulines, F. Charpentier, "Pitch-synchronous waveform processing techniques for text-to-speech synthesis using
  diphones", Speech Communication 9, 1990.
- S. Imai, Y. Abe, "Spectral envelope extraction by improved cepstral method", Trans. IECE J62-A, 1979.
- A. Röbel, X. Rodet, "Efficient spectral envelope estimation and its application to pitch shifting and envelope
  preservation", DAFx 2005.
- S. Dixon, "Onset detection revisited", DAFx 2006.
- G. Fant, "Acoustic Theory of Speech Production", 1960 (modello sorgente-filtro dei segnali di test).
- M. van Herk 1992; J. Gil, M. Werman 1993 (massimo mobile in O(N)).

Le note di ricerca complete con link e livello di verifica sono in `docs/research/`.
