# ZYGOTE PITCH — Studio sull'intelligenza artificiale

26 dicembre 2026. Solo studio: nessuna riga di codice, nessuna rete, nessun training. Domanda: dove una rete neurale, anche piccola, o un
assistente che ascolta una breve registrazione alzano davvero la qualità del plugin, e dove sarebbero decorazione.

> **Aggiornamento del 30 dicembre 2026.** Impronta (4.2), Gusto (4.3) e Respiro a tempo (4.4) sono nella 0.6.0. Il tetto T3 è stato misurato: su cantanti mai sentiti l'impronta toglie 1.0–1.3 dB da 420 Hz in su, 0.4 tra 300 e 420, quasi
> nulla sotto; la nuova fondamentale un'ottava sotto migliora di più. Che cosa è cambiato rispetto a queste pagine: `docs/DEVELOPMENT_LOG.md`, release 0.6.0. T1, T2, T4 e T5 restano da misurare.

## 1. In breve

| Proposta | Quando | Che cosa fa | Serve una rete? | Senso | Che cosa lo decide |
|---|---|---|---|---|---|
| **Orecchio** (4.1) | tempo reale | decide altezza, ottava, una voce o più note, voce roca, rumore | sì, piccola: circa 17 mila pesi | **alto** su registrazioni sporche, quasi nullo su quelle pulite | tetti T1 e T2 |
| **Impronta della voce** (4.2) | registrazione breve | in dieci secondi il plugin impara il tratto vocale di chi canta e lo usa per ricostruire ciò che le armoniche non mostrano | no: matematica in forma chiusa; una rete solo se il tetto lo chiede | **alto** per voci acute e ottava sotto | tetto T3 |
| **Gusto** (4.3) | registrazione breve | sei-otto confronti A/B sulla propria voce, poi le manopole vanno dove piace | no | **medio-alto**: è l'unico modo onesto di "consigliare l'impostazione migliore" | si prova e basta |
| **Respiro a tempo** (4.4) | tempo reale | il fiato pulsa con i nuovi periodi invece di essere un fruscio fermo | no | **medio**, costa poco | ascolto |
| **Anticipo** (4.5) | tempo reale | latenza dal vivo da 10.6 verso 5 ms prevedendo pochi millisecondi | forse, solo per dire quando non fidarsi | **medio** | tetto T5 |
| **Rifinitore Studio** (4.6) | qualità massima | una rete corregge l'uscita sui salti grandi | sì, 0.5–1 milione di pesi | **da decidere**: può essere il salto più grande o tempo buttato | tetto T4, ascolto |
| Scelta automatica del motore, giudice neurale, vocoder neurale da zero, modello del timbro (5) | | | | **basso** | già misurato o pubblicato |

La regola che separa le due metà della tabella viene dai plugin fratelli, che le reti le hanno già addestrate: **una rete serve dove l'informazione nel
segnale non c'è, o dove bisogna decidere.** Dove il bersaglio si può calcolare vince la matematica, senza training.

## 2. Che cosa manca oggi

| | Misura (0.5.0) | Legge |
|---|---|---|
| Altezza su parlato pulito mai sentito | 2.63 % dei frame all'ottava sbagliata | buono; il resto sta nelle voci roche |
| Registrazioni sporche: riverbero, rumore, base che rientra, seconda voce | **mai misurato**, tranne rombo e ronzio | è lì che si usa il plugin a casa |
| Una voce o più note | sul canto pulito il modo giusto nel 99.8 % dei frame (misura di sviluppo) | quattro difetti seri della 0.4 e della 0.5 (vocali prese per accordi, rombo, altezza triplicata, ottava di un fry) vengono da decisioni così, fatte con soglie a mano |
| Inviluppo, voci sintetiche | un'ottava sotto 1.4 dB; voci acute (330–587 Hz, ±5 e ±12) fino a 3.6 dB | metà delle nuove armoniche cade dove quelle vecchie non dicono nulla |
| Low Latency un'ottava sotto | 2 dB di rumore più dell'ideale, 10.6 ms | |
| Naturalezza all'orecchio | **mai misurata** | le misure dicono quanto siamo vicini a un ideale di carta, non a una persona |

Il motore perfetto scelto registrazione per registrazione (dalle righe congelate della 0.5.0, senza nuovi calcoli) guadagnerebbe 0.27 / 0.16 / 0.12 /
0.22 dB di inviluppo a −12 / −5 / +5 / +12 semitoni, e porterebbe i frame giusti a ±5 dal 91.1 al 94.1 %. Quello di serie è già entro 0.3 dB dal migliore nel
64–91 % delle registrazioni.

## 3. Che cosa dice la letteratura

Note complete, con ogni fonte marcata come letta o non ricontrollata, in `docs/research/research_notes/Reti neurali/`.

- **Un'ottava sotto le reti vincono, ma quelle grandi.** Canto a 44.1 kHz, 15 ascoltatori, voti fino a 100 (voce vera 93): a −12 il miglior sistema neurale 73, i metodi
  classici 42; a +12 le due reti migliori 62 e 66, i classici 55 e 58. È costato 580 ore di canto e un milione di passi su otto schede da centro di calcolo
  ([Neurodyne](https://arxiv.org/pdf/2505.15368)). Il nostro motore non è nel confronto: dove cadrebbe non si sa.
- **Nessuna prova** che una rete sotto il milione di pesi migliori un buon pitch shifter DSP. È un'ipotesi, non un fatto.
- **Per l'altezza le reti piccole funzionano.** Misure DSP più una rete da 69 mila pesi arrivano a CREPE (92.0 contro 92.3 %) con cinquemila volte meno calcoli e 10 ms di
  ritardo; il metodo classico accanto si ferma all'83.4 % ([studio](https://arxiv.org/html/2309.14507)). Con rumore, stanza e microfono insieme: rete 0.63, metodi classici 0.34–0.42 (F1,
  [banco](https://raw.githubusercontent.com/lars76/pitch-benchmark/main/BENCHMARK.md), tenuto dall'autore della rete). Con sottoarmoniche forti sbagliano tutti: 64 % giusti al massimo
  ([studio](https://arxiv.org/html/2501.04789v1)).
- **Gli assistenti in commercio misurano e propongono.** L'intenzione la chiedono all'utente. Per l'altezza il manuale di uno dei più diffusi elenca solo il registro della voce
  ([manuale](https://s3.amazonaws.com/izotopedownloads/docs/nectar300/en/vocal-assistant/index.html)).
- **I giudici automatici non sanno ordinare le impostazioni:** sul canto la correlazione con chi ascolta è 0.33–0.53, e il migliore crolla a 0.09 su una parte dei dati
  ([SingMOS-Pro](https://arxiv.org/html/2510.01812v4)).
- **Poche scelte A/B bastano:** undici parametri di un apparecchio acustico trovati in 11–24 confronti, senza reti ([studio](https://arxiv.org/pdf/2103.13192), piccolo).
- **Il timbro che cambia con l'altezza:** la prima formante sale con la fondamentale nelle donne (circa +30 % per ottava, ricavato da uno studio sul parlato di 18 persone) e quasi per
  niente negli uomini ([studio](https://www.fon.hum.uva.nl/paul/papers/IS090423.PDF)). All'ascolto correggerla vale poco per tutti (61.4 contro 60.0 su 100), di più per orecchie esperte in cuffia (65.2 contro 54.7;
  23 ascoltatori, [studio](https://www.mdpi.com/2076-3417/6/11/368)).

## 4. Le proposte

### 4.1 Orecchio: una rete piccola al posto delle soglie

**Perché.** Vocali prese per accordi, rombo preso per una nota, altezza triplicata, ottava di un fry: tutti errori di *decisione*, nati da una ventina di soglie scritte a
mano che si contraddicono fuori dai casi per cui sono nate. È esattamente il lavoro in cui una rete batte le regole.

**Formulazione.** Il DSP resta a misurare, la rete pesa le prove, la decisione è un calcolo.

1. *Ipotesi.* A ogni frame i candidati del rilevatore e i loro multipli (un terzo, metà, uno, due, tre): al più 24 altezze `f`.
2. *Prove.* Per ogni `f` lo stesso vettore di 32 misure `φ(f)`, tutte rapporti, quindi indifferenti al volume: livelli delle prime otto armoniche; che cosa c'è ai terzi e alle
   metà tra le armoniche; quanto spiccano sulle lacune; somiglianza a uno, due e tre periodi; accordo delle fasi. Una memoria piccola (GRU da 48) riassume il contesto in
   frequenze assolute, dove stanno rombo, ronzio e formanti: `c`.
3. *Peso.* `e(f, m) = g_θ(φ(f), c)`, con `m` tra voce, voce a periodi alternati, più note, rumore. **La stessa rete guarda ogni ipotesi:** a parità di
   contesto, spostare l'altezza sposta la risposta e nient'altro. La simmetria sta nella struttura, e la rete non deve impararla.
4. *Tempo.* Ricorsione in avanti di un modello di Markov: `α_t(s) ∝ e_t(s) Σ_s' T(s|s') α_{t−1}(s')`. È derivabile, quindi la rete si addestra *attraverso* la ricorsione con
   `−log P(verità)`. Lo stesso training dà la risposta senza attesa, con due e con otto frame di attesa: una rete sola per tutte le latenze.
5. *Decisione.* `d* = argmin_d Σ_s P(s) K(d, s; r)`, dove `K` è quanti decibel perde il motore se fa `d` quando la verità è `s`, misurati una volta sul motore stesso. **La soglia
   cambia da sola con la trasposizione:** un'ottava sotto uscire per sbaglio dal modo voce costa la banda alta, a +2 semitoni quasi niente. Oggi la soglia è la stessa.
   Questo punto vale anche **senza rete**, con probabilità ricavate dalle misure di oggi.

**Misura.** Circa 17 mila pesi, 24 milioni di moltiplicazioni al secondo a 48 kHz (conto sulla carta). Se la rete è incerta, `P` è piatta e decidono le regole di oggi. Spenta, uscita identica.

**Guadagno atteso.** Su materiale pulito quasi zero, e va detto. Su registrazioni di casa può dimezzare gli errori, ma nessuno l'ha misurato con il nostro rilevatore: prima T1 e T2.

### 4.2 Impronta della voce: la registrazione breve che serve davvero

**Perché.** Un'ottava sotto, metà delle nuove armoniche cade a metà strada tra due vecchie. A 400 Hz tra l'una e l'altra ci sono 400 Hz, e una formante è larga 60–120: lì il segnale non dice
niente, e la curva di oggi tira a indovinare. L'informazione però esiste: la stessa bocca, un attimo prima o un attimo dopo, ha cantato altre note.

**La registrazione.** "Canta A, E, I, O, U scivolando di un'ottava", dieci-quindici secondi. Mentre la fondamentale va da `f` a `2f`, l'armonica `h` spazza da `hf` a `2hf`, e
l'unione di questi tratti copre **tutte** le frequenze da `f` in su, se la bocca resta più o meno ferma. È lo stesso principio con cui si misura una stanza con uno sweep: qui lo sweep è la voce e la stanza è la bocca. Gli
assistenti in commercio usano la registrazione per muovere manopole; qui dà al motore un'informazione che dal vivo non può avere.

**Formulazione.** Livelli delle armoniche `y_h` alle frequenze `h f0`, in decibel:

`y = g + μ_k + B_k z + ε`, con `z ~ N(0, I)` di circa dieci numeri (la forma della bocca), `k` una di circa 24 famiglie di vocali, `ε` il respiro.

- *Forma della bocca,* esatta: `V = (I + BᵀR⁻¹B)⁻¹`, `m = V BᵀR⁻¹ (y − g − μ)`. Da un frame al successivo è un filtro di Kalman: vibrato e melodia aggiungono punti, `V` si stringe.
- *Curva:* `Ê(f) = M(f) + cubica[y_h − M(h f0)]`, con `M` la previsione. Alle armoniche è esatta; con `M = 0` **è la curva di oggi**.
- *Prudenza:* `Ê` pesa la previsione con `v_oggi / (v_oggi + v_modello)`, le due varianze attese. Se il modello non sa, resta la curva di oggi: per costruzione non dovrebbe
  peggiorare, e il tetto T3 lo verifica.
- *Impronta:* la registrazione aggiorna `μ` e `B` in forma chiusa. Senza registrazione valgono quelli generali.

I valori generali si ricavano da voci gravi, le cui armoniche fitte mostrano la curva quasi intera, con l'algoritmo EM: **niente discesa del gradiente, niente ore di scheda video**.

**Che cosa è già noto.** Unire frame con la stessa bocca e altezze diverse è di Shiga e King ([2003](https://www.isca-archive.org/eurospeech_2003/shiga03_eurospeech.html)); l'analisi fattoriale delle armoniche nel tempo
di Toda e Tokuda ([2008](https://www.talks.cam.ac.uk/talk/index/12260/)), a posteriori sull'intera frase. Di nuovo ci sarebbero l'uso dal vivo, il ritorno garantito alla curva di oggi e il glissato
come misura.

**Attenzione.** Un nostro conto per la 0.5.0, unire più frame *senza* conoscenze sulla voce, guadagnava solo 0.08 dB in media e perdeva sulle voci gravi. Il guadagno, se c'è, sta
nelle voci acute.

**La stessa registrazione** misura anche estensione e registro (meno errori d'ottava dal primo istante), rombo e ronzio da ignorare, quantità di fiato, riverbero. E può dire cose utili
senza inventare: "c'è un ronzio a 50 Hz, metti un taglio dei bassi", "stai suonando accordi, usa High Quality".

### 4.3 Gusto: consigliare l'impostazione migliore senza fingere di saperla

Nessuna misura e nessun giudice automatico sa quanto devono seguire le formanti perché *quella* voce piaccia: la letteratura non dà una percentuale nemmeno per ±3, ±5, ±12 semitoni. Lo sa chi
ascolta, e bastano poche domande.

- Il plugin prende gli ultimi 6 secondi, li rende in due modi a pari volume, chiede "A, B o uguali?".
- L'utilità `u(θ)` di PRESERVE, FORMANT, tilt e intensità è un processo gaussiano con media sulle impostazioni di serie;
  `P(A meglio di B) = Φ((u_A − u_B) / √2 s)` ([Chu e Ghahramani 2005](https://mlg.eng.cam.ac.uk/zoubin/papers/icml05chuwei-pl.pdf)).
- La coppia successiva è quella la cui risposta toglie più incertezza su dove sta il massimo. Con quattro parametri ci si aspettano sei-otto domande.

Tutto resta nel computer. Usato dal proprietario su dieci voci dà anche impostazioni di serie migliori, decise da un orecchio e non da un numero.

### 4.4 Respiro a tempo (solo DSP)

Oggi buona parte del fiato tra le nuove armoniche ha fasi nuove a ogni frame: è un fruscio fermo. In una voce vera pulsa a ogni periodo, e un rumore fermo si sente come una sorgente separata dalla voce
([Hermes 1991](https://research.tue.nl/nl/publications/f8136044-8160-4fed-ae1d-4a08cdd83f94)). Basta aggiungere a ogni bin di rumore due copie spostate di una fondamentale, con la fase
degli impulsi: `N'(f) = N(f) + (d/2)(e^{jφ} N(f − f_out) + e^{−jφ} N(f + f_out))`, con `d` la profondità misurata nell'ingresso, per banda. Poche operazioni per bin. Va giudicato a orecchio.

### 4.5 Anticipo: meno di 10.6 ms

Metà dei 10.6 ms è sguardo in avanti. Una voce tenuta si prevede bene per 5 ms: altezza con la sua pendenza, fasi che avanzano, bocca che si muove piano (lo stesso filtro di 4.2, un passo avanti). Non si prevedono
attacchi e consonanti: lì l'Orecchio dice quando non fidarsi. Obiettivo circa 5 ms. Prima la matematica, poi si vede quanto resta da imparare.

### 4.6 Rifinitore Studio: l'unica proposta "grande"

Una rete da 0.5–1 milione di pesi che non genera la voce ma corregge, nel dominio del nostro motore, livello e coerenza di ogni armonica e il rumore per banda. Solo per il profilo Studio, facoltativa.

- *Esempi perfetti gratis: andata e ritorno.* Una registrazione vera `x`, spostata di `+s` e riportata di `−s` dal nostro motore, torna all'altezza di partenza con i nostri difetti: coppie allineate
  al campione da qualunque registrazione, senza ideali sintetici.
- *Il rischio.* I difetti di due passaggi non sono quelli di uno. E i plugin fratelli hanno già pagato la lezione: un motore che filtra può avere ottimi numeri e suonare finto.
- *Quando.* Solo se T4 dice che all'orecchio manca molto. Costerebbe ore, non minuti.

## 5. Che cosa non ha senso

| Idea | Prova |
|---|---|
| L'AI sceglie motore e qualità | anche una scelta perfetta dà 0.1–0.3 dB e 3 punti di frame (sezione 2) |
| Un giudice neurale dà il voto e il plugin tiene il migliore | correlazione 0.33–0.53 con chi ascolta, e sentono solo fino a 8 kHz |
| L'AI decide quanto trasporre o spostare le formanti | è l'intenzione dell'utente |
| Una rete che prevede il timbro alla nuova altezza | misurato in ZYGOTE TUNE su 26 834 coppie di note di 20 cantanti: 0–4 %. Per orecchie esperte può valere una formula, `F1' = F1 + 0.89 Δf0`: si prova a orecchio, senza rete |
| Un vocoder neurale nostro da zero | 580 ore e otto schede per il migliore; un modello da 11 milioni di pesi a 24 kHz usa già il 74 % di un core |
| Una grande rete al posto del rilevatore | la migliore tra le piccole guarda 176 ms avanti: troppo anche per Studio |

## 6. Prima di qualunque rete: cinque tetti

Quanto darebbe una soluzione perfetta. Le regole sono scritte adesso, prima dei risultati. **Nulla è ancora stato misurato:** il computer era occupato. Le durate sono stime a
computer libero.

| | Che cosa | Come | Durata | Regola |
|---|---|---|---|---|
| T1 | altezza su voci sporche | parlato con laringografo più rumore, rombo, stanza, seconda voce, base a due livelli | 5 min | Orecchio solo se gli errori almeno triplicano rispetto al pulito |
| T2 | una voce o più note, sporco | canto registrato negli stessi casi, un'ottava sotto: frame nel modo giusto, banda alta persa | 5 min | Orecchio solo se il modo giusto scende sotto il 97 % |
| T3 | impronta | curva nota di voci gravi, letta come se cantassero a 200–650 Hz; oggi, modello generale, modello più glissato | 10 min | si fa se toglie almeno 0.7 dB sopra 300 Hz e non peggiora sotto |
| T4 | naturalezza | sedici frammenti alla cieca, quattro veri nascosti, voto da 1 a 5 | 10 min di ascolto del proprietario | Rifinitore solo se a ±12 mancano almeno 1.5 punti ai veri |
| T5 | anticipo | il motore vede solo il passato, 5 ms prima | 10 min, con una prova di codice | si fa se l'inviluppo peggiora meno di 0.3 dB |

## 7. Se si addestra: il piano per l'Orecchio

- **Dati.** Un generatore con verità esatta fa quasi tutto: sorgente glottale con irregolarità, periodi doppi e tripli, fry, vibrato, scivolate, vocali e consonanti, fiato; accordi, doppie voci, basi che
  rientrano; rombo, ronzio, colpi, stanze, microfoni. Poi voci vere con laringografo (soli parlanti di sviluppo) e canto dove metodi diversi concordano.
- **Velocità.** Suoni generati a tensori sulla scheda, niente disco; ricorsione esatta invece di sequenze da imparare; simmetrie nella struttura invece che nei dati; 17 mila pesi. Stima, da provare con un
  minuto di prova generale: due pilota da circa 4 minuti, training vero 20–30. Dagli ottimizzatori nuovi ci si aspetta 1.1–1.4 volte ([confronto](https://arxiv.org/abs/2509.02046)) e dalla media dei
  pesi circa 1.2 ([studio](https://arxiv.org/html/2502.06761v3)), non dieci: la velocità vera viene da dati e struttura.
- **Esame**, mai visto prima: i dieci parlanti tenuti da parte, quattro cantanti, stanze e rumori di altra provenienza; poi tutto il confronto della 0.5.0, registrazione per registrazione. Promosso se dimezza gli
  errori sullo sporco e non ne aggiunge **nessuno** sul pulito.

**Cancelli, in ordine.** Quasi tutti nascono da un errore scoperto troppo tardi in un plugin fratello.

1. Tetto con risposte perfette: se il motore non migliora, ci si ferma.
2. Il metro si misura: originale, risposta perfetta, uscita di oggi, uscita rovinata e silenzio devono prendere voti in quest'ordine.
3. Separazione per persona e per registrazione, con caccia ai doppioni.
4. L'ingresso non contiene la risposta, e il futuro non cambia il passato, bit per bit.
5. Etichette controllate a mano su cento casi, così come arrivano alla perdita.
6. Un solo gruppo di esempi imparato a memoria al 99 %.
7. Scene lunghe con memoria che continua, non spezzoni di pochi secondi.
8. 44.1, 48 e 96 kHz: stesso risultato. Silenzio digitale, volume basso, un canale vuoto, 16 bit.
9. La rete non addestrata gira già nel plugin, uguale al laboratorio entro 0.00003, e il suo costo è noto.
10. Regole di scelta tra i pilota scritte prima di vederli; tre corse uguali per sapere quanto pesa il caso.
11. Confronto anche con la sola matematica (punto 5 di 4.1), non solo con il plugin di oggi.
12. Ascolto del proprietario prima della decisione finale.

## 8. Da decidere (proprietario)

1. Quando il computer è libero: misurare i tetti T1–T3 e preparare T4?
2. Da dove partire. Consiglio: **Impronta** e la decisione a costi di 4.1 (punto 5), perché non chiedono training; poi l'Orecchio, se i tetti lo promuovono.
3. Dati: i rumori, le stanze e le voci con licenza libera già scaricati per i plugin fratelli si possono usare anche qui?
4. Tutto facoltativo nel plugin, spento di serie finché l'orecchio non dice il contrario?

## Fonti

Le cinque note di ricerca (`pitch_and_voicing_networks`, `neural_pitch_shifting`, `voice_against_pitch`, `assistants_and_judges`, `fast_training`) hanno tutti gli indirizzi e dicono quali pagine sono state lette. Le quattro fonti di 4.2–4.4
(Shiga e King, Toda e Tokuda, Hermes, Chu e Ghahramani) sono state controllate sul riassunto, non sul testo intero.
