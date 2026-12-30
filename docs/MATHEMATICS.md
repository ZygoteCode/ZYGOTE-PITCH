# ZYGOTE PITCH — Matematica degli algoritmi

Questo documento descrive le formule effettivamente implementate in `Source/DSP` (libreria `zpitch_dsp`, C++20,
indipendente da JUCE). Le fonti sono indicate per ogni metodo. Dove una costante è una scelta del progetto è detto, e
dove è stata scelta con una misura il riferimento è `docs/DEVELOPMENT_LOG.md`. Notazione: `fs` frequenza di
campionamento, `N` lunghezza della FFT, `H` hop, `r = 2^(s/12)` rapporto di trasposizione per `s` semitoni,
`princarg(x)` riduzione della fase in `[-π, π)`.

## 1. Fondamenti

### 1.1 FFT reale

FFT complessa radix-4 (con un passo radix-2 quando `log2(N/2)` è dispari) di lunghezza N/2 sui campioni pari/dispari
interlacciati, seguita dal passo di separazione standard (`Source/DSP/Core/Fft.cpp`, istruzioni SSE2 su x64). Diretta
non scalata, inversa scalata 1/N. I test la confrontano con una DFT diretta (errore < 1e-9). Dalla 0.4.1 parte reale e parte
immaginaria stanno in due vettori separati: ogni istruzione SSE2 lavora su due farfalle, senza scambi all'interno del
registro. Operazioni e ordine sono gli stessi, quindi il risultato è identico al bit.

### 1.2 Finestre e overlap-add

Il prodotto tra finestra d'analisi e di sintesi è sempre `p = Hann²` (sezione 3.1), la cui somma `Σ_m p[n − mH]` è
costante con sovrapposizione almeno 3 (verificato nei test per 4, 8 e 16). L'uscita è divisa per la somma effettiva,
che vicino a un attacco non è costante perché i frame sono tagliati.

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
2b. **Decisione d'ottava (dalla 0.3.0).** Un candidato `τ` e quello a `2τ` sono spesso entrambi profondi: voce con periodi
   leggermente alternati, o voce le cui armoniche pari dominano. La loro massa comune viene divisa con
   `P(acuto) = 1 / (1 + e^{−z})`,

   `z = 6 ln[(d'(2τ) + 0.02) / (d'(τ) + 0.02)] − 4.4 ρ + 5 (|R − log2 g| − |R − log2 2g|)`, `g = fs / 2τ`,

   - `ρ = log2` del rapporto tra la media di `√|X|` alle armoniche dispari di `g` e a quelle pari, fino a 2 kHz
     (spettro del frame con finestra di Hann): se la lettura giusta è `2g`, alle dispari non c'è nulla;
   - `R` = registro corrente della voce (media di `log2 f0` dei frame con confidenza > 0.7, costante 2.5 s); finché non
     c'è un registro il terzo termine vale 0.3.

   Le proporzioni vengono da una regressione logistica su frame di dieci parlanti PTDB-TUG con riferimento
   laringografico; scala e valori finali dagli errori misurati su quei parlanti e sul canto di VocalSet.
4. **Uscita:** `P(vocalizzato)`; f0 del candidato più vicino alla cella vocalizzata più probabile; vocalizzato se
   `P > 0.5`; confidenza `P · (1 − d')`. Il candidato resta disponibile anche quando il frame non è vocalizzato (serve
   al mantenimento del periodo in PSOLA, 3.2).

Misure (Tests/Unit/AnalysisTests.cpp e VocalSet, docs/DEVELOPMENT_LOG.md):

- arpeggio sintetico con salti d'ottava 110–440 Hz: 0 errori su 140 frame lontani dai cambi di nota;
- voce contro rumore alternati: `P(vocalizzato)` medio 1.00 sulla voce, 0.0001 sul rumore;
- voce soffiata con fondamentale debole: errori d'ottava non superiori al classico (0 per entrambi a 98, 196, 330 Hz);
- lip trill su VocalSet: frame vocalizzati dall'82.6 % al 91.3 % (la tecnica è vocalizzata per tutta la durata);
- parlato con riferimento laringografico (PTDB-TUG, 4718 frasi): errori oltre 600 cents, 0.2.0 → 0.3.0, dall'1.41 allo
  0.80 % sui dieci parlanti di sviluppo e dal 3.16 al 2.63 % sui dieci mai usati (uomini 1.05 → 0.42, donne
  4.98 → 4.54); riconoscimento e falsi allarmi invariati (docs/VALIDATION.md).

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

### 3.1 Vocoder a sinusoidi e residuo (dalla 0.3.0)

`Source/DSP/Engines/SpectralShifter`. Discende dallo spostamento di regioni di Laroche & Dolson 1999 (0.1.0–0.2.0), con
i parziali modellati come sinusoidi (McAulay & Quatieri 1986; Serra & Smith 1990) e una lunghezza d'analisi libera. La
notazione: `c` istante di riferimento del frame, `Ls` durata di sintesi (*span*), `B` campioni guardati oltre `c`
(*reach*), `N` lunghezza d'analisi, `A = N − B`.

#### 3.1.1 Durata fissa, risoluzione libera

Con una finestra sola, la risoluzione in frequenza e la dispersione nel tempo sono legate: 2048 punti non separano i
parziali di un accordo, 8192 allungano ogni attacco e la latenza. Qui il **prodotto** tra finestra d'analisi `w_a` e di
sintesi `w_s` è lo stesso `p = Hann²(Ls)` attorno a `c` per ogni frame, qualunque sia `N`:

- `w_a` su `[c − A, c + B)`: due metà di coseno rialzato con il massimo in `c` se `N = 2B`, in `c − B/2` se `N > 2B`
  (finestra asimmetrica, più lunga nel passato);
- `w_s = p / w_a` per `|i| < Ls/2`.

La latenza è `B + Ls/2 − 1` e la dispersione di un frame è `Ls`; `N` può cambiare da un frame all'altro. I frame lunghi
guardano solo più indietro.

**Scelta di `N`** (modo generico): concentrazione dello spettro `C_N = Σ|X|⁴ / (Σ|X|²)²`, media di `log2 C_N` tra
60 Hz–1 kHz e 1–4 kHz. Raddoppiando `N` resta uguale per parziali stazionari, si dimezza per il rumore, sta in mezzo per
il vibrato. Si usa la `N` più lunga che perde meno di 0.4 per raddoppio, in media e nell'ultimo raddoppio (isteresi
±0.06), letta ogni quattro frame e levigata su circa 0.15 s, tra quelle che stanno dopo l'ultimo attacco.

#### 3.1.2 Modello di un frame

`W(ν) = Σ_i w_a[i] e^{−j2πνi/N}` in forma chiusa (tre somme geometriche per metà), tabulata a 1/64 di bin.

1. Picchi (massimi su ±2 bin, sopra −80 dB) e regioni d'influenza con i confini nei minimi tra i picchi.
2. Ampiezze complesse `A_p` dei parziali sopra −60 dB ai minimi quadrati, `X[k] ≈ Σ_p A_p W(k − ν_p)`: discesa per
   coordinate sul residuo, dal più forte, tre passate, ±16 bin. L'aggiornamento simultaneo di tutti i parziali
   divergeva; per coordinate ogni passo riduce l'energia del residuo.
3. Uscita: `Y[k] = Σ_p A_p e^{jθ_p} g_p W(k − r ν_p)` (posizione **esatta**, frazionaria) più il residuo, le cui regioni
   si spostano di un numero intero di bin `round((r − 1) ν_p)` e ruotano di `θ_p`. Anche l'immagine a frequenza negativa
   viene sommata (serve ai parziali più bassi).
4. Rotazione: `θ_p` accumula la differenza tra fase di sintesi e d'analisi, `Δθ_p = (r − 1) Δφ_p`, con `Δφ_p` l'avanzamento
   misurato tra due riferimenti.
5. Guadagno dei formanti `g` (sezione 4) alla frequenza d'arrivo di ogni parziale; bin per bin sul residuo, dove non
   supera il limite base. È rinnovato ogni 10.7 ms e agli attacchi: i frame sovrapposti condividono la stessa curva.

I canali collegati (Linked) hanno in comune frequenze, rotazioni e guadagni; il modello del riferimento è la media dei
modelli dei canali, perché la stima è lineare. Con `r = 1` e guadagno unitario il frame somma `x·p`: l'uscita è l'ingresso
ritardato (test: differenza sotto 1e-12).

#### 3.1.3 Modo generico: ogni parziale per conto suo

Accordi, più note, rumore, strumenti inarmonici. Ogni picco continua la traccia più vicina entro un bin + 3 Hz. La
frequenza della traccia è corretta con l'errore di avanzamento di fase misurato nel baricentro di `w_a²` (dove un errore
di frequenza non sposta la fase), con guadagno `max(1/(età + 1), 0.08)`, che sale fino a 1 per errori tra 0.05 e 0.5 bin:
le piccole oscillazioni dovute ai parziali vicini vengono mediate, vibrati e glissati seguiti subito. Un parziale nuovo
entro 0.2 s da un attacco parte con la fase che aveva all'attacco (3.1.5); più tardi eredita la rotazione della traccia
più vicina, di cui era parte.

#### 3.1.4 Modo armonico: una voce

Un segnale `Σ A_h cos(hΦ + δ_h)` conserva la forma d'onda se l'armonica `h` ruota di `h D`, con `ΔD = (r − 1) ΔΦ`
(invarianza di forma, Quatieri & McAulay 1992). I parziali sono fissati a `h f0`; il residuo segue l'armonica più vicina e,
scendendo di pitch, la fascia a metà tra due armoniche si muove come `(h + ½) f0`: spostata con la più vicina finirebbe
sull'armonica successiva dell'uscita. La `f0` viene dal tracker solo all'aggancio; poi il vocoder la segue da sé: l'avanzamento di fase di tutte le
armoniche, prima le basse (4, 12, 40: l'ambiguità cresce con `h`), pesato con `|A_h||A'_h| h`, dà la frequenza media tra due
frame; la pendenza (levigata su 12 ms) la porta all'istante di riferimento. Il tracker la sostituisce se i due differiscono
di oltre un semitono per 30 ms, confrontati nell'istante che la stima del tracker descrive.

**Due letture (0.5.0), quando le armoniche vengono ricostruite.** Mentre una vocale cambia in fretta la prima formante passa sulle
armoniche più forti e ne gira la fase fino a `π`: pesata con l'energia, la lettura si spostava fino a 30 cents per uno o due frame.
In uscita l'armonica `m` ne riceve `m (r − 1)` volte tanto: un'ottava sotto, a 3 kHz, i frame sovrapposti non erano più in fase e la
banda alta calava di 9–17 dB per 10–20 ms. Una seconda lettura pesa le armoniche con `(|A_h||A'_h|)^0.7 h`: quelle deboli e alte, che
risentono `h` volte meno di quella rotazione, contano di più. È creduta finché continua l'altezza che ci si aspettava: `w` è la sua
distanza da essa in cents (almeno la media sugli ultimi 50 ms), e il suo peso va da 1 a 0 per `w` tra 6 e 12. In una voce roca, le cui
armoniche alte hanno fasi proprie, salta di decine di cents da un frame all'altro, e resta la prima lettura.

- `N` è la più corta che lascia almeno 2.2 bin tra le armoniche.
- All'aggancio `D` è, tra 64 valori, quello che le rotazioni dei parziali già seguono meglio.
- **Una voce o più note?** Si lascia il modo armonico quando i parziali si scostano in media (energia, 0.15 s) di oltre
  5 cents da `h f0` per 0.15 s con l'altezza ferma (la terza temperata di un accordo dista 14 cents); quando tra le prime
  armoniche c'è un parziale sopra −14 dB per 30 ms (sottoarmoniche del fry, un'altra nota); quando mancano armoniche sotto
  quelle forti; durante i trilli labiali, salvo quando le armoniche vengono ricostruite (3.1.5). Non vi si entra se i
  parziali stabili da 0.1 s non stanno su una serie armonica.
- **Che cosa non è un'altra nota (0.5.0), per una voce ricostruita.** Uscire dal modo armonico un'ottava sotto costa caro: il modo
  generico deve fare i 3 kHz con i 6 kHz dell'ingresso, e la banda alta cala fino a 80 dB. Tre casi venivano presi per un accordo:
  - *armoniche deboli tra due formanti lontane* (/i/ a 220 Hz: 30–40 dB sotto la più forte tra 270 e 2290 Hz). Un'armonica sotto il
    3 % della più forte manca solo se non supera di 10 dB la potenza media del terzo centrale delle lacune ai suoi lati: nel posto
    di una nota che non c'è si trova lo stesso rumore che accanto;
  - *ciò che sta sotto la fondamentale:* il rombo del fiato sul microfono o della stanza e il ronzio di rete, sotto 160 Hz, non contano
    mai. Tra 160 e 350 Hz può risuonare il fiato sulla prima formante di una /i/ o /u/ acuta: non conta se tra le armoniche più in alto
    non c'è nulla (sotto −25 dB), perché un'altra nota e gli impulsi di un fry hanno parziali anche lì;
  - *un terzo dell'altezza:* sopra un rombo o un ronzio il tracker può leggere tre periodi come uno. La voce in corso non gli crede se tra
    le sue armoniche non c'era nulla. In un fry i parziali ai terzi ci sono, e il tracker ha ragione.
- **Trilli:** livello in dB (finestre di Hann di 21 ms, ogni 5.3 ms) filtrato a 15–40 Hz; sei semionde consecutive di 10–45 ms
  oltre 1.2 dB. Su VocalSet: 82 % dei lip trill, 0.2–0.6 % del canto normale, 3.5 % del parlato. La f0 oscilla con le
  labbra dentro il frame e il modo generico la segue meglio (errore di pitch 17 → 9.5 cents).

#### 3.1.5 Ricostruzione delle armoniche di una voce (dalla 0.4.0, riveduta nella 0.4.1)

Con le formanti ferme (preservazione sopra zero, uno spostamento delle formanti, un inviluppo modellato) l'armonica `m`
dell'uscita non viene più presa dall'armonica `m` dell'ingresso e corretta con un guadagno: viene costruita da ciò che
l'ingresso ha **alla stessa frequenza**. Un'ottava sotto, 3 kHz venivano dai 6 kHz dell'ingresso, 40–60 dB più deboli in
una voce: il guadagno arrivava al suo limite e l'errore sulle voci sintetiche era di 24–30 dB (3.1.8).

- **Dove:** `u = M(r m f0) / f0`, con `M` la mappa uscita → sorgente del processore delle formanti (spostamento,
  preservazione parziale, F1–F4). Il "tono" `T(f)` (intensità, guadagni F1–F4, tilt, brillantezza) si somma.
- **Livello:** `L_h = ln |A_h|` dalle ampiezze dei minimi quadrati, cubica di Catmull-Rom in `h`: `E(u)`, esatta a ogni
  armonica. Un'armonica in una valle conta al massimo 30 dB sotto le vicine e 90 dB sotto la più forte (la cubica non deve
  rimbalzare). Sotto la prima armonica `E(u) = L_1 + ln u`: la voce scende di 6 dB per ottava (radiazione dalle labbra), e
  un'ottava sotto la nuova fondamentale ha 6 dB meno della vecchia. Con VOICE PRINT tra le armoniche e sotto la prima parla il modello della voce (4.9).
- **Fase:** `φ_h = h Θ + h λ + ψ_min(h f0) + ε_h`. `Θ` è la fase della fondamentale avanzata con `f0`; `λ` il ritardo
  (passo medio di fase da un'armonica alla successiva, seguito con continuità tra i frame); `ψ_min` la fase minima
  dell'inviluppo (cepstrum piegato su 2^11 punti a 48 kHz); `ε_h` il resto, interpolato per la via più corta. In
  uscita `Φ_m = m (Θ + D) + u λ + ψ_min(u f0) + ε(u)`, con `D` come in 3.1.4. Gli errori di `f0` spostano `Θ` e `λ`
  in senso opposto e si elidono, e gli impulsi dell'uscita restano dove sono quelli dell'ingresso.
- **Quando la voce comincia** la rotazione comune parte dal valore che mette i primi impulsi d'uscita su quelli
  dell'ingresso (0.4.1). La fase minima `ψ_min` è rinnovata ogni 10.7 ms: l'inviluppo si muove piano, e ciò che le armoniche
  hanno in più (`ε_h`) è misurato in ogni frame, quindi alle armoniche la fase è la stessa.
- **Sovrapposizione.** Vocal e Monophonic in Balanced e High Quality usano otto frame per durata quando ricostruiscono una
  voce; tutto il resto (accordi, rumore, consonanti) resta sulla griglia di quattro, un hop sì e uno no, e dà gli stessi
  valori della 0.4.0. Con quattro frame l'inviluppo del canto registrato a +12 st misura 2.3 dB, con otto 1.9.
- **Dintorni:** l'armonica `m` porta con sé la modulazione dell'armonica d'ingresso più vicina a `u` (il residuo entro
  un quarto di spaziatura), spostata di un numero intero di bin e moltiplicata per `c_m = A_obiettivo / A_h`. La
  modulazione di quell'armonica ha la pendenza giusta: una frequenza vicina a quella d'uscita.
- **Lip trill** (0.4.1). Le bande laterali arrivano a metà strada e fingono altri parziali: la `f0` è quella del tracker (la
  lettura del vocoder sbagliava fino a due semitoni) e ogni armonica si sposta intera, con le sue bande laterali fino a metà
  spaziatura, ruotata con la fondamentale; dall'inviluppo prende solo il livello.
- **Rumore:** ogni bin d'uscita viene dal bin d'ingresso che gli corrisponde intorno alla stessa armonica; oltre un
  quarto di spaziatura solo rumore, al massimo due volte il fondo. Il fondo è la potenza media del terzo centrale di
  ogni lacuna, con un'apertura su tre lacune (un'armonica forte con vibrato invade le lacune ai suoi lati) e, dove il
  vibrato spazza un'armonica per più di un decimo della spaziatura, la quota del livello delle armoniche misurata più
  in basso. In un lip trill la pendenza della `f0` è tenuta a zero ma le armoniche spazzano lo stesso: la guardia conta
  almeno il 3 % di variazione per mezzo frame (0.4.1).
- **Lacune** (salendo di pitch): ricevono rumore riletto dal centro delle lacune d'ingresso, con fase nuova a ogni frame
  (uguale per tutti i canali) e il guadagno che rende la potenza di frame non coerenti, `Σ w_a w_s / √(Σ (w_a w_s)²)` per la
  sovrapposizione. Dalla 0.4.1 l'ampiezza è 1.25: il fondo è letto basso (terzo centrale, minimo su tre lacune, picchi
  tagliati), e con 1.25 il respiro delle voci sintetiche sta entro 0.6 dB dalla trasposizione ideale. Tre eccezioni:
  - **sotto 1.5 kHz** il centro della lacuna, dove stava una vecchia armonica, riceve metà ampiezza: tra armoniche forti il
    respiro lì si legge, e si sente, come il vecchio pitch. Si scende alla metà tra 0.6 e 0.8 vecchie spaziature dalla nuova
    armonica, del tutto sotto 500 Hz e per niente sopra 1.5 kHz. Vuoto del tutto, lo spettro a lungo termine un'ottava sopra
    si allontanava dall'ideale (6.6 dB contro 2.0);
  - **nei lip trill** vale tre quarti, perché il fondo tra le bande laterali è in parte fatto di bande laterali;
  - **in Low Latency** l'ampiezza è 1: i frame di 10.7 ms spargono già le fasi nuove sulle armoniche.
- **Fasi nuove in discesa** (0.4.1), solo con frame di almeno 20 ms:
  - *quota rumorosa di un'armonica.* Un'ottava sotto due armoniche d'uscita nascono dalla stessa armonica d'ingresso; se
    questa è in parte rumore (respiro nella banda alta, periodi irregolari) e viene ricostruita tutta con le fasi del
    tratto, ne escono impulsi nitidi che l'ingresso non ha: click. La quota coerente è `√(1 − q · 1.25² F / |A_h|²)`, come
    nella sottrazione spettrale, con `F` il fondo ai lati e `q` che va da 0 (−5 st) a 1 (−10 st); il resto riceve una fase
    nuova a ogni frame, a pari potenza;
  - *rumore tra le armoniche*, da 0 a −7.5 st: copiato con la rotazione dell'armonica più vicina non è coerente da un frame
    al successivo, e otto frame sovrapposti ne toglievano 1.7 dB. Più in basso no: con entrambe tornano i click.
- **Ottava:** la griglia sale di un'ottava quando le armoniche dispari mancano (media sotto −30 dB rispetto alle vicine,
  meno del 15 % presenti); scende quando a metà strada ci sono parziali (sopra −24 dB rispetto alla vicina più forte,
  in sette posti su dieci) e il segnale si ripete meglio dopo due periodi che dopo uno: metà della differenza tra le
  due distanze normalizzate, `(d(T) − d(2T)) / 2`, è la quota d'energia che cambia segno da un periodo all'altro (sopra
  0.3 %; dove l'analisi non separa le due serie, sopra 1.5 % da sola). Risale quando i periodi smettono di alternare: per
  20 ms la quota calcolata su mezzo periodo della griglia resta sotto −0.5 % e le dispari stanno almeno 6 dB sotto le pari.
  Vale anche quando la griglia è bassa perché il tracker ha letto il doppio periodo di un fry. Mai oltre un'ottava dal
  tracker, e l'ottava scelta non conta più nel confronto con lui.
- **Periodi alternati (voce roca):** le dispari stanno tutte sotto le pari di un tanto simile (t di Student oltre
  2.5–4.5 su almeno cinque dispari, dispersione sotto 8 dB; sempre, se la griglia è scesa da sé). Livello e fase
  dell'alternanza, per armonica (media su sette dispari), escono dall'interpolazione e tornano in uscita per indice:
  l'alternanza appartiene alla sorgente e si sposta con l'altezza. Un accordo su un periodo comune (do-mi-sol, 4:5:6) ha
  alcune dispari piene e le altre assenti: non passa, e resta al modo generico.
- **Alternanza che compare di colpo** (0.4.1). Evidenza e profondità sono levigate da un frame all'altro, ma non quando la
  griglia ha appena cambiato ottava, quando le dispari stanno 6–12 dB sotto o quando la profondità cambia di 3–9 dB: nei due o
  tre frame della levigatura le nuove dispari uscivano a livello pieno, cioè al vecchio pitch. La profondità è una media: a
  una dispari quasi assente resta una valle propria, limitata a 6 dB. Senza limite, ciò che nasceva da quell'armonica era
  alzato all'inviluppo con tutti i dintorni, respiro compreso, fino a 26 dB.

Così il risultato non dipende più dall'ottava in cui il tracker legge l'altezza: una voce roca resta roca, con lo
stesso rapporto tra le due serie.

#### 3.1.6 Attacchi

Attacco: energia del segnale preenfatizzato in blocchi di 1.3 ms oltre `10^{0.1(9 − 6s)}` volte il massimo dei 24 blocchi
precedenti (`s` sensibilità), istante `t0` rifinito al campione. I frame con `c < t0` vedono e scrivono solo prima, quelli
con `c ≥ t0` solo dopo (dissolvenza di 1 ms), e l'uscita è divisa per la somma delle finestre rimaste. I parziali nati
all'attacco partono con `θ = (r − 1) 2πf (c − t0)`: in `t0` le fasi coincidono con quelle dell'ingresso, quindi l'attacco
resta un attacco. Nelle modalità che ne conservano una quota, i primi 6 ms non trasposti si dissolvono in 8 ms.

#### 3.1.7 Misure (0.3.0)

Vecchio vocoder (0.2.0) contro nuovo, stessi segnali e stessi criteri (`Analysis/Python/material_eval.py`):

| Misura | 0.2.0 | 0.3.0 |
|---|---|---|
| Accordi, energia fuori dai parziali (10 cents), Balanced / High | −9.8 / −28.9 dB | −44.0 / −49.8 dB |
| Accordi nella modalità predefinita (Vocal, Balanced, Auto) | −5.4 dB | −42.7 dB |
| Relazioni di fase tra armoniche, canto registrato, Balanced / High | 41 / 75° | 3.2 / 3.1° |
| Lo stesso, vocale sintetica con vibrato ±50 cents (tutti i casi) | 0–53° | 0–4.3° |
| Attacco (ingresso 2 ms), Polyphonic Balanced / High | 6.3 / 9.9 ms | 3 / 3 ms |
| Pre-eco | −29 / −23 dB | −85 / −97 dB |

La proposta iniziale, finestre lunghe sui bassi e corte sugli acuti, è stata provata e scartata: una sola lunghezza
adattiva per tutto lo spettro dà lo stesso risultato sugli accordi e uno migliore sugli arpeggi (distanza
log-spettrale 2.3 contro 3.2 dB).

#### 3.1.8 Misure (0.4.0)

`Analysis/Python/voice_eval.py` (`docs/MEASUREMENT_PROTOCOL.md`, 7), mediane a −12 / −5 / +5 / +12 st.

| Misura | Vocoder 0.3.0, High | Vocoder 0.4.0, High | Predefinita 0.4.0 | PSOLA |
|---|---|---|---|---|
| Voci sintetiche, livelli delle armoniche contro il tratto vero | 29.8 / 6.9 / 2.3 / 3.2 dB | 1.9 / 1.6 / 2.0 / 0.3 dB | 1.9 / 1.6 / 2.1 / 0.4 dB | 4.0 / 3.1 / 2.7 / 0.3 dB |
| Voci sintetiche, fase contro l'ideale | 44 / 40 / 28 / 25° | 8 / 9 / 4 / 1° | 8 / 9 / 4 / 1° | 20 / 14 / 6 / 1° |
| Canto registrato, livelli frame per frame | 8.1 / 6.8 / 5.5 / 6.0 dB | 2.6 / 2.5 / 2.1 / 1.8 dB | 3.2 / 2.9 / 2.6 / 2.3 dB | 4.4 / 3.9 / 3.2 / 1.5 dB |
| Voci roche sintetiche, errore della seconda serie | 0.8 / 0.9 / 2.0 / 1.5 dB | 0.6 / 0.9 / 1.0 / 1.1 dB | 0.6 / 0.9 / 1.1 / 1.1 dB | 7.1 / 7.1 / 6.2 / 9.1 dB |

"High" è Transparent / High Quality (otto frame sovrapposti); la predefinita è Vocal / Balanced con Auto (quattro). Con
otto frame il canto registrato a +12 st misura 1.9 dB anche in Vocal, ma tra le armoniche resta 1.5 dB di respiro in meno.

**0.4.1**, stesse misure (la predefinita usa ora otto frame per una voce):

| Misura, predefinita | 0.4.0 | 0.4.1 |
|---|---|---|
| Voci sintetiche, livelli delle armoniche contro il tratto vero | 1.9 / 1.6 / 2.0 / 0.4 dB | 1.9 / 1.6 / 2.0 / 0.3 dB |
| Voci sintetiche, respiro contro l'ideale | −0.2 / −2.0 / −3.1 / −9.6 dB | −0.1 / −1.5 / +0.2 / +0.3 dB |
| Canto registrato, livelli frame per frame | 3.2 / 2.9 / 2.6 / 2.3 dB | 2.6 / 2.5 / 2.2 / 1.9 dB |
| Canto registrato, respiro contro l'ingresso | +3.9 / −0.4 / −3.2 / −8.5 dB | +3.4 / −0.5 / −1.2 / −0.7 dB |
| Voci roche sintetiche, errore della seconda serie | 0.5 / 0.9 / 1.1 / 1.1 dB | 0.5 / 0.9 / 1.0 / 1.1 dB |

#### 3.1.9 Phasiness e valutazione di PGHI (0.2.0)

La "phasiness" è la perdita delle relazioni di fase tra i parziali (coerenza verticale): la forma del periodo cambia e
gli impulsi si spalmano. Misura (`Analysis/Python/pghi_eval.py`, vocale sorgente-filtro a fase naturale, f0 110 e
220 Hz, anche con vibrato ±50 cents):

- **errore di forma:** per finestre di 3 periodi, fasi armoniche ai minimi quadrati `θ_h`; `δ_h = θ_h − h θ_1` non
  dipende dall'origine dei tempi e fissa la forma d'onda; errore = media pesata con l'ampiezza di
  `|princarg(δ_h,uscita − δ_h,ingresso)|`. Il ricampionamento esatto dà 0.0°;
- **deriva:** deviazione standard circolare di `δ_h` nel tempo;
- **picco degli impulsi:** fattore di cresta per periodo nella banda 1.5–5 kHz, contro il ricampionamento esatto.

PGHI (Průša & Holighaus 2017, "Phase vocoder done right", con la versione in tempo reale RTPGHI) è stato provato nella
forma pubblicata: modifica della durata di `r` con integrazione a heap del gradiente di fase, poi ricampionamento di
`1/r`. Errore di forma 68–100° con il gradiente temporale dal modulo e 32–98° dalla fase, come il vocoder della 0.1.1
(62–128°): ricostruisce la fase dal modulo, e il modulo di armoniche risolte non contiene le relazioni di fase della
voce. Non è stato adottato.

#### 3.1.10 Respiro a tempo, BREATH PULSE (0.6.0)

Il respiro di una voce è rumore che si gonfia a ogni periodo (Mehta e Quatieri 2005, 2006); un rumore fermo l'orecchio lo prende per una sorgente
separata (Hermes 1991). Il rumore riletto nelle lacune con fasi nuove (3.1.5) è fermo.

**Quanto si gonfia.** Rumore con potenza `1 + 2 Re(c e^{jφ(t)})`, `φ` la fase degli impulsi: `c` è l'indice, tra 0 e 1. Un rumore così è
correlato con sé stesso una fondamentale più in là:

`E[R(k + f0) R*(k)] = c e^{jφ} W₂(δ) E|R|²`,

con `W₂` la trasformata di `w_a²` e `δ` lo scarto tra la fondamentale e un numero intero di bin. I centri di due lacune vicine distano proprio una
fondamentale e contengono solo respiro: da lì si legge `c`, in quattro bande (0.3–1.5, 1.5–3, 3–6, 6–10 kHz), media su 0.25 s, ogni coppia pesata
con le armoniche accanto, solo dove il vibrato non spazza le lacune. `φ` è riferita agli impulsi **della stessa banda**: il passo medio di fase da
un'armonica alla successiva, tolti il giro della fondamentale, il ritardo e la fase minima del tratto. Con il solo ritardo delle armoniche gravi si
perdeva metà dell'effetto sulle registrazioni.

**In uscita** ogni bin di rumore tiene il modulo che ha e prende una fase nuova con la correlazione giusta: se `N(k)` sono fasi a caso,

`T(k) = [N(k) + b N(k − r f0) + b* N(k + r f0)] / √(1 + 2|b|²)`,  `c = 2b / (1 + 2|b|²)`,

moltiplicato per la fase dei nuovi impulsi, `(k / r f0)·(Θ + D) + ψ_min + u λ`, che avanza con continuità da un'armonica alla successiva. Una fase costante
per armonica saltava proprio a metà lacuna, dove il respiro si sente, e lì annullava tutto. `c` è moltiplicato per 1.6: i moduli a caso ne tolgono
`π/4`, una fondamentale che non è un numero intero di bin 1.09, la lettura 1.15 (voci sintetiche di indice noto). Con due canali il rumore tiene
la differenza di fase e di livello che ciascuno ha rispetto alla somma.

**Dove non serve.** Il rumore copiato con la rotazione della sua armonica si gonfia già: un'ottava sotto, e in Low Latency scendendo, l'uscita ha
l'indice di una voce vera. BREATH PULSE lavora dunque da −7.5 semitoni in su (in Low Latency solo salendo), mai nei frame attraversati da un
attacco né nei lip trill. La quantità è una dissolvenza a potenza costante tra il rumore di prima e questo.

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

Peso PSOLA obiettivo: `w* = u · smoothstep(c; 0.55, 0.85) · [|s| ≤ 12] · [f0 ≥ 70 Hz]`, con `c` la confidenza del tracker
e `u = 0` dove il vocoder trova più note (3.1.4): un accordo ha spesso un periodo comune che il tracker segue con
confidenza alta, e PSOLA lo trasporrebbe come una voce.

- Il peso viene levigato con una costante di 50 ms. La confidenza è quella dell'istante d'ingresso da cui proviene il
  campione d'uscita (`t − latenza`): letta all'istante d'ingresso più recente, anticipava il contenuto di circa
  57 ms.
- Il peso effettivo è moltiplicato per la **quota vocalizzata** di PSOLA in quel campione (la parte di grani presi da
  mark vocalizzati, quindi trasposti): `w_PSOLA,eff = w_PSOLA · v`, `w_PV = 1 − w_PSOLA,eff`. Dove PSOLA lascia
  passare grani non vocalizzati al pitch originale subentra subito il phase vocoder. Misura: componente non trasposta
  −15 dB prima, −28 dB dopo (docs/DEVELOPMENT_LOG.md).
- Le uscite dei motori sono allineate con linee di ritardo alla latenza comune, il massimo tra quelle attive.
- Dalla 0.4.0 nessuna modalità risolve Auto nell'ibrido: lo si sceglie esplicitamente. Prima, con l'integrità Adaptive,
  era il motore Auto di Vocal e Monophonic; PSOLA però riceveva solo lo spostamento globale delle formanti, quindi F1–F4,
  tilt e intensità non agivano sulla voce nella modalità predefinita.

### 3.5 Nota fissa e glide (0.5.0)

**Rapporto.** Una voce di altezza `f0` tenuta sulla nota `f_n` con quantità `a` esce con

`r = r_0^{1−a} (f_n / f0)^a`,

con `r_0` la trasposizione normale (PITCH, FINE, bend, LFO) e `f_n` la nota scelta, o il tasto MIDI premuto, spostata della stessa
trasposizione. Con `a = 1` l'altezza d'uscita non dipende da quella d'ingresso; con `a` tra 0 e 1 vibrato e intonazione restano in
proporzione `1 − a`. L'interruttore e la quantità sono levigati in 20 ms; finita la dissolvenza i motori tornano al percorso senza
nota, identico campione per campione.

**Vocoder.** `f0` è quella del vocoder stesso (3.1.4), letta al centro del frame, non quella del tracker.

- *Fase.* La fondamentale d'uscita avanza della fase della nota (la media geometrica delle note ai due istanti di riferimento),
  non di `r` volte l'avanzamento misurato: gli errori di lettura dell'altezza d'ingresso non la muovono.
- *Livelli e fasi delle armoniche.* Un'armonica tenuta sta ferma mentre quelle della voce le passano sopra, e l'inviluppo è noto
  solo alle armoniche: ciò che si legge oscilla con loro. Livello e fase di ogni armonica d'uscita sono mediati su 40 ms, meno
  mentre la nota scivola. Le armoniche nuove partono dal valore letto.
- *Energia dispersa dal vibrato.* Entro il frame il vibrato sparge un'armonica nei bin vicini, tanto più quanto è alta (−7 dB sopra
  3 kHz con ±110 cents). Una voce trasposta porta con sé quella modulazione; una tenuta non deve muoversi, quindi l'energia trovata
  attorno all'armonica (oltre il rumore) torna nella sua riga, al massimo 13 dB.
- *Dintorni.* Il residuo accanto a un'armonica conta come rumore e non supera due volte il fondo. Prende il guadagno
  dell'inviluppo, non quello della riga: quando l'altezza è letta male per un istante la riga è quasi vuota e il suo guadagno
  enorme, mentre l'energia sta attorno.
- *Fondo.* Il vibrato riempie di armoniche le lacune alte e le fa sembrare rumore. Nei punti in cui si inverte, almeno dieci volte al
  secondo, la voce sta ferma: il fondo di ogni lacuna, in rapporto alle armoniche ai lati, è il minimo recente (può risalire di un
  fattore `e` in 0.2 s), come nelle statistiche di minimo di Martin 2001.
- *Guadagno e decisione.* Il rapporto salta con l'altezza letta, e torna a `r_0` dove non c'è una voce sola. Quindi si decide **prima**
  se c'è una voce o più note, e la curva dei guadagni si rinnova a ogni salto oltre il 6 %. Con la curva fatta per un altro
  rapporto i passaggi tra due note uscivano da 3 a 8 volte più forti dell'ingresso.
- *Livello.* Con le formanti ferme la potenza va con `1/r`: il frame è moltiplicato per `(r / r_0)^{p/2}`, con `p` la preservazione, e
  segue l'ingresso anche quando la voce si allontana di ottave dalla nota.
- *Altezza incerta.* Per al più 60 ms, e solo se il frame non è rumore (`d' < 0.75`), vale l'ultima altezza sicura. Le consonanti non
  hanno altezza da tenere e passano con `r_0`. Più note insieme non si tengono: prendono `r_0`.

**PSOLA.** Il rapporto si calcola a ogni marca dal suo periodo, `r = r_0^{1−a} (f_n T_a)^a`, e il passo di sintesi resta `T_a / r`: con
`a = 1` è il periodo della nota. **Granulare.** Ogni testina legge un istante diverso della voce, quindi ha il rapporto di quell'istante:
l'altezza del tracker portata avanti con la sua pendenza. L'analisi segue comunque il vibrato con ritardo, e la nota oscilla di circa
20 cents (30 su una voce grave).

**Glide.** Quando la nota cambia di `Δ` semitoni resta uno scarto `−Δ` che si annulla in linea retta nel tempo scelto; una nuova nota a
metà strada riparte da dove si è arrivati. Vale per la nota della manopola e per i tasti MIDI, anche senza nota fissa (la
trasposizione scivola). LEGATO ONLY scivola solo se il tasto precedente è ancora premuto.

## 4. Inviluppo spettrale e formanti (FPE, FTE)

### 4.1 True envelope

Imai & Abe 1979; Röbel & Rodet 2005. Con `L(k) = ln|X(k)|`:

- **Soglia:** `L` è limitato a 90 dB sotto il proprio massimo.
- **Avvio:** `A_0 = max_{|j−k| ≤ f0/2} L(j)`, il massimo mobile su una spaziatura armonica (1 kHz per l'inviluppo
  grossolano), calcolato in O(N) con van Herk / Gil-Werman.
- **Iterazione:** `V_i = IDFT{c · h}` con `c = DFT^{-1}{A_{i−1}}` e `h` half-Hamming che termina a
  `L_q = 0.85·fs/f0` quefrenze (0.85·fs/1000 per l'inviluppo grossolano); poi `A_i = max(A_{i−1}, V_i)`.
- **Arresto:** dopo al più 6 iterazioni, o quando `max(A − V) < 2 dB`.
- **Calcolo (dalla 0.4.1):** `A` e il cepstrum sono reali e pari, quindi ogni passaggio è una trasformata coseno
  `F[k] = x_0/2 + (−1)^k x_M/2 + Σ_{j=1}^{M−1} x_j cos(πjk/M)`, `M = N/2`, ottenuta da una FFT reale di `M` punti
  (Press et al., *Numerical Recipes*, 12.4.2): con `y_j = (x_j + x_{M−j})/2 − sin(πj/M)(x_j − x_{M−j})` e `Y` la sua
  trasformata, `F[2k] = Re Y[k]` e `F[2k+1] = F[2k−1] − Im Y[k]`. Metà del lavoro; scarto dalla definizione 7e-14 (test).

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

Le stime vengono associate alle tracce una a una, dalla coppia più vicina in log-frequenza in poi. Una stima serve una sola
traccia: fino alla 0.2.0 ogni traccia cercava la propria, e una formante mancata per due frame portava la sua traccia su
quella vicina, dove le due restavano unite.

- **Levigatura:** costante di 15 ms alla frequenza dei frame.
- **Salti oltre 1/3 di ottava:** accettati solo dopo due frame coerenti.
- **Formante non vista:** la confidenza decade con costante di 150 ms.
- **Stima che nessuna traccia segue:** apre una traccia libera, o ne sostituisce una con confidenza sotto il 5 %.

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

### 4.7 Accordi

Sui parziali stabili di più note l'inviluppo è mediato su 0.2 s: i parziali vicini battono, l'inviluppo di ogni frame li
seguirebbe e la correzione modulerebbe i parziali fermi. La f0 comune trovata dal tracker non viene usata.

### 4.8 Livello automatico (AUTO LEVEL)

Con le formanti ferme, salire di pitch lascia meno armoniche sotto ogni risonanza e il suono perde volume. Ingresso
ritardato e segnale trasposto passano per la ponderazione K di ITU-R BS.1770 e per lo stesso integratore (0.5 s;
0.2 s mentre il vocoder ricostruisce una voce, dalla 0.4.1); il guadagno è `√(E_in / E_out)`, entro ±12 dB, levigato in 30 ms
(`Source/DSP/ZIPTA/LoudnessMatcher.h`).

- Perché due tempi: dopo una trasposizione con le formanti ferme il volume di una voce cambia con la dinamica (un soprano in
  messa di voce, un'ottava sopra: −11 dB nel piano, −4 nel forte, perché sotto la nuova fondamentale non c'è più nulla), e
  con 0.5 s il guadagno restava indietro fino a 0.8 LU. Su un accordo un guadagno più rapido ne seguirebbe i battimenti
  (triade minore: +1.2…2.3 dB di energia fuori dai parziali): lì restano 0.5 s.

- Gli integratori avanzano solo quando l'ingresso è entro 20 dB dal suo livello recente: nelle pause il guadagno resta.
- All'inizio parte da 0 dB e raggiunge la misura in circa 0.2 s di segnale.
- Ingresso e uscita uguali danno esattamente 0 dB.

Con tutto a zero (pitch, formanti, LFO) l'uscita è l'ingresso ritardato in ogni modalità e motore. Fino alla 0.2.0 PSOLA, e
con essa la modalità predefinita, restituiva la stessa forma d'onda spostata di una frazione di periodo.

### 4.9 Che cosa c'è tra le armoniche: modello della voce e VOICE PRINT (0.6.0)

Una voce trasposta chiede l'inviluppo a frequenze in cui la nota cantata non ha armoniche. Un'ottava sotto, metà delle armoniche nuove cade a metà strada
tra due vecchie: a 440 Hz l'una dista 220 Hz dalla più vicina, e una formante è larga 60–150. La cubica di 3.1.5 lì tira a indovinare: su voci acute di cui la verità è
nota sbaglia di 4–7 dB, e la nuova fondamentale (regola dei 6 dB per ottava) di 7–13.

**Modello.** Livelli `y_h` delle armoniche `h f0`, in dB, su una griglia mel di 96 nodi tra 80 Hz e 9 kHz:

`y_h = g + μ_k(h f0) + L_k(h f0) z + e`,  `z ~ N(0, I₆)`,  `e ~ N(0, ψ_k(h f0))`,  `k` una di 25 forme.

È una mistura di analizzatori fattoriali (Ghahramani e Hinton 1996). Ciò che sta tra le armoniche è un dato mancante: i passi EM restano in forma chiusa, e
bastano voci di ogni altezza, perché melodia e vibrato portano le armoniche ovunque. Il guadagno `g` è ignoto (100 dB). Media e fattori hanno un prior
gaussiano liscio in frequenza: dove una forma non è mai stata sentita torna alla curva comune. Dati: VocalSet, 16 cantanti, vocali e canzoni, letti dal motore
stesso (`zpitch_harmonics`); quattro cantanti restano fuori ed esaminano il modello. 38 400 letture, 20 passi, meno di tre minuti di processore: nessuna discesa del
gradiente (`Analysis/Python/voice_model.py`, tabelle in `VoiceModelData.inc`).

**Lettura, in ogni frame.** Per ogni forma, con `A` le righe `[1, L_k]` alle armoniche e `P = diag(1/ψ_k)`: `V = (A'PA + diag(10⁻⁴, 1…1))⁻¹`, `ẑ = V A'P(y − μ_k)`, e la
verosimiglianza esatta. La vocale del frame prima probabilmente continua (memoria di 0.2 s sulle quote). Attesa: `M(f) = Σ_k p_k [μ_k(f) + L_k(f) ẑ_k]`, mediata su
60 ms. Sono 25 sistemi 7 × 7.

**Curva.** Con `C[·]` la cubica attraverso le armoniche, a `u = f / f0`:

`E(u) = C[y](u) + q · { M(u f0) − C[M](u) − 0.3 b(u)² · (C[y](u) − C[M](u) − ḡ) }`,  `b = 4x(1 − x)`, `x` la parte frazionaria di `u`.

- Alle armoniche è esatta: ciò che la voce mostra non si tocca. Con `q = 0` è la curva di 3.1.5, le stesse operazioni.
- L'ultimo termine toglie, a metà strada, il 30 % dello scarto delle singole armoniche dal modello: stanza e fiato le spostano di 4–5 dB a caso, e quel caso non
  va steso tra l'una e l'altra.
- Sotto la prima armonica `E(u) = y_1 + M(u f0) − M(f0)`: quanto è forte la fondamentale di una voce a quell'altezza.
- `q` = VOICE PRINT × fiducia × `smoothstep(f0; 130, 230 Hz)`. In basso le armoniche sono più fitte delle formanti e dicono tutto loro. La fiducia cade da 1 a 0 quando lo scarto
  quadratico medio, in unità di quello atteso, va da 3 a 6: voci registrate 0.95–1, un'onda quadra 0. La correzione non passa 15.6 dB.

**Impronta.** Dieci secondi di A, E, I, O, U scivolando di un'ottava: le armoniche spazzano tutte le frequenze. Le medie si spostano di una parte comune a tutte le forme e di una
propria a ciascuna, `μ_k + δ + δ_k`, con prior gaussiani lisci (6 dB e 4 nodi, 5 dB e 3 nodi). Date le quote e gli `ẑ` la soluzione è in forma chiusa,
`δ = K (I + N K)⁻¹ r`; sei giri. Frame vicini di una vocale tenuta dicono la stessa cosa e contano per la metà. Sotto la nota più bassa cantata lo scarto resta quello di
quella nota: il prior da solo lo riporterebbe a zero, e la nuova fondamentale uscirebbe sbagliata di quella differenza. L'impronta è fatta di 2400 numeri, non contiene
suono e si salva con la sessione.

## 5. Identity Preservation (IPE) e Temporal Continuity (TCE)

- **Consonanti e respiri:**
  - `u = (1 − c) · smoothstep(piattezza; 0.06, 0.25)` misura quanto il frame è non vocalizzato;
  - respiro `b = u · smoothstep(L_voc − L; 10, 20)` dB, consonante `u − b`;
  - `k_orig = preserve_consonants · consonante + preserve_breath · respiro`.
- **Transienti:** frame separati prima e dopo l'attacco, quota non trasposta (3.1.5); in PSOLA i grani non vocalizzati passano con
  `r = 1`.
- **Continuità:**
  - tracce dei parziali (3.1.3, 3.1.4) e traiettorie dei formanti (4.3);
  - levigatura temporale dell'inviluppo;
  - pitch e formanti levigati con costante di 20 ms (12 ms in Low Latency). Ogni frame li legge 21 ms dopo il suo
    riferimento, qualunque sia lo sguardo in avanti, per compensare la levigatura: l'automazione incontra il contenuto
    entro 7 ms (0.2.0: 28 ms d'anticipo in High Quality, 71 in Offline Master);
  - peso ibrido levigato in 50 ms;
  - bypass con dissolvenza di 20 ms.

## 6. Modalità

Ogni modalità fissa una strategia (motore preferito, uso di PSOLA, sensibilità e quota dei transienti, limite di
correzione, sovrapposizione extra) e un insieme di valori suggeriti (`Source/DSP/ZIPTA/ZiptaParameters.cpp`).

| Modalità | Motore preferito | PSOLA | Sens. transienti | Quota transienti | G_max | Overlap extra |
|---|---|---|---|---|---|---|
| Transparent | Phase Vocoder | no | 0.5 | 0 | 24 dB | ×2 |
| Vocal | Phase Vocoder (Hybrid fino alla 0.3.0) | no | 0.6 | 0 | 24 dB | ×1 |
| Polyphonic | Phase Vocoder | no | 0.5 | 0 | 18 dB | ×1 |
| Monophonic | Phase Vocoder (Hybrid fino alla 0.3.0) | no | 0.5 | 0 | 24 dB | ×1 |
| Transient Preserve | Phase Vocoder | no | 0.9 | 0.6 | 18 dB | ×1 |
| Creative | Granular | no | 0.3 | 0 | 30 dB | ×1 |
| Extreme | Phase Vocoder | no | 0.7 | 0 | 30 dB | ×2 |

"Low Latency" e "High Quality", elencate come modalità nella specifica, sono profili di qualità (sezione 7). Cambiano
risoluzione e latenza, non la strategia.

## 7. Profili di qualità e latenza

Vocoder a 48 kHz (`layoutFor` in `ZiptaProcessor.cpp`):

| Profilo | Span | Reach | Overlap | N (formanti) | N (analisi) | Latenza |
|---|---|---|---|---|---|---|
| Eco | 2048 | 1024 | 4 | 2048 | 2048–4096 | 2047 campioni (42.6 ms) |
| Low Latency | 512 | 256 | 4 | 2048 | 1024–8192 | 511 (10.6 ms) |
| Balanced | 2048 | 1024 | 4 | 2048 | 2048–16384 | 2047 (42.6 ms) |
| High Quality | 2048 | 3072 | 4 | 4096 | 2048–16384 | 4095 (85.3 ms) |
| Ultra | 2048 | 3072 | 8 | 4096 | 2048–16384 | 4095 (85.3 ms) |
| Offline Master | 3072 | 6656 | 8 | 8192 | 4096–16384 | 8191 (170.6 ms) |

Le lunghezze raddoppiano a 88.2/96 kHz e quadruplicano a 176.4/192. La latenza dichiarata è il massimo tra i motori attivi:
PSOLA e Hybrid 3944 campioni (82.2 ms), granulare 600 (12.5 ms). Low Latency con motore Auto usa il vocoder; solo la
modalità Creative resta sul granulare. Il plugin calcola la latenza dai parametri e la comunica all'host.

**Suggerimento di High Quality:** Eco e Low Latency non separano i parziali vicini. Se il 60 % degli ultimi 2 s di suono
contiene più note (parziali stabili fuori dal modo armonico e non periodici, o fuori dalla serie armonica del periodo
trovato), l'interfaccia propone High Quality. Su 100 registrazioni di VocalSet compare in 4 (fry e lip trill), per lo
0.5 % del tempo.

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
| Low-latency path | motore granulare attivo | percorso a due testine |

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

Errore d'inviluppo: RMS tra inviluppo obiettivo e d'uscita, 150 Hz – 6 kHz, tolto il guadagno di AUTO LEVEL.

L'indicatore Formants non serve solo al display: in modalità Adaptive, sopra 0.05 ottave la costante di tempo
dell'inviluppo cresce di 12 ms (`smoothness` +0.3; con il valore predefinito da 12 a 24 ms).

## 9. Gusto, TASTE TEST (0.6.0)

Nessuna misura sa quanto devono seguire le formanti perché *quella* voce piaccia. Lo sa chi ascolta: otto confronti A/B sulla propria frase.

**Che cosa si sceglie.** A una trasposizione di `S` semitoni le formanti stanno a `FORMANT + (1 − PRESERVE) S` semitoni da dove le ha la voce: due manopole, una cosa sola. I gusti
sono quindi tre: il posto delle formanti, il tilt, il contrasto (INTENSITY). Alla fine un posto tra quello della voce e quello trasposto diventa PRESERVE, che resta giusto se la
trasposizione cambia; ciò che sta oltre diventa FORMANT. Con LINK o con la nota fissa lo scarto non è un numero solo: si muove FORMANT e basta.

**Modello** (punto ideale, Coombs 1964; confronto a coppie, Thurstone 1927). Chi ascolta ha una regolazione preferita `t`; tra due piace di più la più vicina:

`z = κ (|b − t| − |a − t|) / √2 + n`,  `n ~ N(0, 1)`,

con le distanze in passi appena udibili (1.6 semitoni, 1 dB/ottava, 25 %) e `κ` l'acutezza di chi ascolta. `z` cade in una di cinque risposte (molto meglio, meglio, nessuna
differenza…; soglie 0.5 e 1.6); una risposta su 25 può essere una svista. A priori `t` sta intorno a come erano le manopole. Su una griglia di 1683 punti per 3 acutezze ogni passo è esatto.

**La coppia successiva** è quella la cui risposta dice di più: massima informazione mutua tra risposta e `(t, κ)` tra coppie a cavallo della stima, in nove direzioni e quattro
distanze. **Il risultato** è la media a posteriori: risposte contraddittorie lasciano tutto com'era.

Le due versioni sono fatte dal motore vero sulla frase vera (sei secondi, mezzo di rincorsa) e portate al volume della frase (BS.1770): più forte sembra sempre meglio.

## Fonti

- A. de Cheveigné, H. Kawahara, "YIN, a fundamental frequency estimator for speech and music", JASA 111(4), 2002.
- M. Mauch, S. Dixon, "pYIN: a fundamental frequency estimator using probabilistic threshold distributions", ICASSP
  2014.
- R. J. McAulay, T. F. Quatieri, "Speech analysis/synthesis based on a sinusoidal representation", IEEE Trans. ASSP 34(4),
  1986.
- X. Serra, J. O. Smith, "Spectral modeling synthesis: a sound analysis/synthesis system based on a deterministic plus
  stochastic decomposition", Computer Music Journal 14(4), 1990.
- T. F. Quatieri, R. J. McAulay, "Shape invariant time-scale and pitch modification of speech", IEEE Trans. Signal
  Processing 40(3), 1992.
- G. Pirker, M. Wohlmayr, S. Petrik, F. Pernkopf, "A pitch tracking corpus with evaluation on multipitch tracking
  scenario", Interspeech 2011 (PTDB-TUG, ODbL 1.0).
- ITU-R BS.1770, "Algorithms to measure audio programme loudness and true-peak audio level".
- J. Laroche, M. Dolson, "New phase-vocoder techniques for pitch-shifting, harmonizing and other exotic effects",
  IEEE WASPAA 1999.
- E. Moulines, F. Charpentier, "Pitch-synchronous waveform processing techniques for text-to-speech synthesis using
  diphones", Speech Communication 9, 1990.
- S. Imai, Y. Abe, "Spectral envelope extraction by improved cepstral method", Trans. IECE J62-A, 1979.
- A. Röbel, X. Rodet, "Efficient spectral envelope estimation and its application to pitch shifting and envelope
  preservation", DAFx 2005.
- S. Dixon, "Onset detection revisited", DAFx 2006.
- R. Martin, "Noise power spectral density estimation based on optimal smoothing and minimum statistics", IEEE Trans. Speech and
  Audio Processing 9(5), 2001.
- G. Fant, "Acoustic Theory of Speech Production", 1960 (modello sorgente-filtro dei segnali di test).
- M. van Herk 1992; J. Gil, M. Werman 1993 (massimo mobile in O(N)).
- D. Mehta, T. F. Quatieri, "Synthesis, analysis, and pitch modification of the breathy vowel", IEEE WASPAA 2005, e "Pitch-scale modification using the
  modulated aspiration noise source", Interspeech 2006.
- D. J. Hermes, "Synthesis of breathy vowels: some research methods", Speech Communication 10, 1991.
- J. Wilkins, P. Seetharaman, A. Wahl, B. Pardo, "VocalSet: a singing voice dataset", ISMIR 2018 (CC BY 4.0).
- Z. Ghahramani, G. E. Hinton, "The EM algorithm for mixtures of factor analyzers", Università di Toronto, 1996.
- L. L. Thurstone, "A law of comparative judgment", 1927; C. H. Coombs, "A theory of data", 1964 (punto ideale).

Le note di ricerca complete con link e livello di verifica sono in `docs/research/`.
