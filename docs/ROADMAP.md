# ZYGOTE PITCH — Roadmap

Stato per area di lavoro della specifica. "Fatto" significa implementato e coperto da test o misure nel repository.

| Area | Contenuto | Stato v0.6.0 |
|---|---|---|
| Ricerca | Prodotti, letteratura, matrice delle lamentele | Fatto (`docs/RESEARCH.md`, rapporto completo e note) |
| Infrastruttura | CMake, JUCE, test, build | Fatto |
| Analisi della sorgente (SCE) | YIN, livelli, onset, polifonia | Fatto; tracciamento probabilistico in stile pYIN, causale (v0.2.0); decisione d'ottava da armoniche e registro, misurata contro un laringografo (v0.3.0) |
| Phase vocoder (PTE) | | Fatto; riscritto nella v0.3.0: sinusoidi e residuo, lunghezza d'analisi libera a durata fissa, una voce o più note, attacchi separati. Vibrato, accordi e attacchi risolti; PGHI valutato e non adottato (v0.2.0). Armoniche di una voce ricostruite dall'inviluppo, ottava delle voci roche, Auto sul vocoder a 42.6 ms (v0.4.0); tolte le regressioni della 0.4.0: click, respiro, trilli, fry, volume, CPU (v0.4.1); la banda alta cade molto meno mentre le vocali cambiano e quasi mai sopra un rombo (v0.5.0) |
| Nota fissa (effetto robot) e glide | | Fatto: pagina NOTE, tutti i motori, tasti MIDI, legato (v0.5.0) |
| Pagina VOICE: impronta della voce, respiro a tempo, gusto | | Fatto (v0.6.0), spenti all'inizio; test d'ascolto da fare |
| Latenza bassa con formanti | | Fatto: 10.6 ms (v0.3.0) |
| Compensazione del volume | | Fatto: AUTO LEVEL (v0.3.0) |
| Inviluppo spettrale e preservazione dei formanti (FPE) | | Fatto (true envelope; inviluppo sui picchi armonici per voci acute; limite di correzione proporzionale allo spostamento, v0.2.0); nel vocoder le armoniche prendono il livello dell'inviluppo alla loro frequenza (v0.4.0) |
| Trasformazione dei formanti, F1–F4 con confidenza (FTE) | | Fatto; tracce associate una a una alle stime (v0.3.0): prima F3 e F4 finivano spesso sulla stessa formante |
| PSOLA, granulare, ibrido | | Fatto (correzioni di temporizzazione PSOLA e fase del granulare) |
| Preservazione dell'identità | consonanti, respiro, transienti (IPE) | Fatto per consonanti, respiri e transienti; fry e lip trill: mantenimento del periodo in PSOLA e inviluppo dedicato; falsetto: inviluppo sui picchi armonici (v0.2.0) |
| Previsione e soppressione degli artefatti, ZAIC (APE, ASE) | | Fatto (rischio a 6 fattori, strategie Adaptive, raccomandazione Assisted) |
| Continuità temporale (TCE) | | Fatto |
| Verifica e monitor (RVE) | | Fatto (7 indicatori, errore d'inviluppo, errore di pitch) |
| Interfaccia nello stile di ZYGOTE COMP | | Fatto |
| Preset (250+) con descrizioni | | Fatto (273) |
| Validazione | matrice di accuratezza, benchmark, voce reale | Fatto su segnali sintetici (`docs/VALIDATION.md`), su VocalSet (`docs/VALIDATION_VOCALSET.md`) e su voci con ideale noto, voci roche e parlato roco (`voice_eval.py`, v0.4.0), con confronto automatico contro le versioni precedenti (`Analysis/Python/compare_runs.py`) e prova contro la trasposizione ideale di ciò che il confronto segnala (`artefacts.py`, v0.4.1), vocali che cambiano, rombo e nota fissa (`vowel_eval.py`, v0.5.0); test d'ascolto da fare |
| Documentazione e rilascio | | Fatto (v0.6.0) |

## Prossimi passi

0. **Dallo studio sull'intelligenza artificiale** ([`NEURAL_STUDY.md`](NEURAL_STUDY.md)): Impronta, Respiro a tempo e Gusto sono nella 0.6.0. Restano Orecchio (una rete piccola al posto delle soglie: prima i
   tetti T1 e T2), Anticipo (T5) e Rifinitore Studio (T4, ascolto).
   - Dopo l'ascolto: decidere se VOICE PRINT con la voce generale e BREATH PULSE possono stare accesi all'inizio.
1. **Test d'ascolto** MUSHRA su materiale reale con licenza permissiva (VocalSet, già usato per le misure),
   confrontando i motori e baseline esterne usate solo per A/B.
2. **Confronto con i concorrenti** sulle stesse misure (segnali con ideale noto, canto registrato, latenza, CPU): dice dove
   ZYGOTE PITCH è già avanti e che cosa manca.
3. **Latenza:** Low Latency è a 10.6 ms. Sotto, i periodi delle voci gravi non entrano più nel frame: da studiare un percorso
   nel dominio del tempo per il monitoraggio dal vivo.
4. **Un lettore di altezza a impulsi** per fry e trilli, indipendente dall'NCCF: con l'NCCF la trasposizione esatta di un fry
   sbaglia già il 5.1 % dei frame, e sotto quel valore non si può più misurare un miglioramento.
5. **Rilevatore d'altezza sopra un rombo forte.** Con un disturbo grave forte quasi quanto la voce il rilevatore perde il periodo: un
   filtro passa-alto davanti all'analisi, da provare su voci gravi e fry prima di adottarlo.
6. **Formati:** AU e CLAP, build macOS.
7. **Test nei DAW** e con pluginval (da scaricare con approvazione esplicita).
