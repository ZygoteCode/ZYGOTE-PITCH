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

### 2.1 Frequenza fondamentale (YIN)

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
6. **Phase locking a identità:** tutti i bin della regione ruotano di `θ = ψ − φ_k`, conservando le relazioni di fase
   attorno al picco.
7. **Guadagno di correzione** (sezione 4): letto al bin di destinazione e applicato a tutta la regione, così lobo
   principale e lobi laterali di una sinusoide sono scalati insieme.
8. **Transienti:** nei frame con flusso spettrale sopra soglia la fase riparte e una quota `b` dello spettro non
   trasposto viene mantenuta (`b` dipende da Transient Preserve e dalla modalità).

#### 3.1.1 Perché la fase va riferita al centro del frame

Spostare una regione di `d` bin interi lascia, dentro il frame, un errore di frequenza `δ = ŵ + d − rŵ` fino a
±1 bin. Con la fase riferita all'inizio del frame, al centro (dove la finestra pesa di più) diventa uno sfasamento
`πδ`. Per un parziale stazionario resta costante e si compensa. Sotto vibrato `δ` cambia da frame a frame, e i frame
sovrapposti si cancellano in parte: misurato −3,2…−6,5 dB con vibrato di 5 Hz a N = 4096, preservazione disattivata.
Con la fase al centro l'errore è nullo dove la finestra è massima: −0,4…−1,3 dB (docs/DEVELOPMENT_LOG.md).

Con `r = 1` e guadagno unitario il frame passa invariato. Il motore diventa allora un ritardo esatto di `N − 1`
campioni (test: identità bit a bit). In stereo Linked, picchi, regioni e rotazioni vengono dal segnale di
riferimento (somma dei canali) e sono identici per entrambi i canali, così l'immagine stereo è conservata.

### 3.2 TD-PSOLA

Moulines & Charpentier 1990, nella forma con marcatori sincroni al periodo:

- **Mark di analisi:** a passi di un periodo `T_a`, raffinati sul massimo di energia (costante 0.7 ms) entro
  ±0.25·T_a, pesato `1 − 0.3|k − k_pred|/search` verso la previsione. Un mark viene piazzato solo quando la stima di
  pitch che descrive la sua posizione è disponibile (anticipo `W + 1.5·hop`).
- **Frame non vocalizzati:** mark ogni 5 ms con `r = 1`, quindi le consonanti passano invariate.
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
- **Ingresso periodico** (confidenza > 0.6): `W = 2·round(W_nom / 2T)·T`, cioè un numero **pari** di periodi. Così le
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

- `|G| ≤ G_max`: 24 dB, 18–30 dB secondo la modalità, ridotto dalla strategia ZAIC "correction limit";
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
