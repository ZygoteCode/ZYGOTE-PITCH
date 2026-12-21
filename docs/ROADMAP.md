# ZYGOTE PITCH — Roadmap

Stato per area di lavoro della specifica. "Fatto" significa implementato e coperto da test o misure nel repository.

| Area | Contenuto | Stato v0.3.0 |
|---|---|---|
| Ricerca | Prodotti, letteratura, matrice delle lamentele | Fatto (`docs/RESEARCH.md`, rapporto completo e note) |
| Infrastruttura | CMake, JUCE, test, build | Fatto |
| Analisi della sorgente (SCE) | YIN, livelli, onset, polifonia | Fatto; tracciamento probabilistico in stile pYIN, causale (v0.2.0); decisione d'ottava da armoniche e registro, misurata contro un laringografo (v0.3.0) |
| Phase vocoder (PTE) | | Fatto; riscritto nella v0.3.0: sinusoidi e residuo, lunghezza d'analisi libera a durata fissa, una voce o più note, attacchi separati. Vibrato, accordi e attacchi risolti; PGHI valutato e non adottato (v0.2.0) |
| Latenza bassa con formanti | | Fatto: 10.6 ms (v0.3.0) |
| Compensazione del volume | | Fatto: AUTO LEVEL (v0.3.0) |
| Inviluppo spettrale e preservazione dei formanti (FPE) | | Fatto (true envelope; inviluppo sui picchi armonici per voci acute; limite di correzione proporzionale allo spostamento, v0.2.0) |
| Trasformazione dei formanti, F1–F4 con confidenza (FTE) | | Fatto; tracce associate una a una alle stime (v0.3.0): prima F3 e F4 finivano spesso sulla stessa formante |
| PSOLA, granulare, ibrido | | Fatto (correzioni di temporizzazione PSOLA e fase del granulare) |
| Preservazione dell'identità | consonanti, respiro, transienti (IPE) | Fatto per consonanti, respiri e transienti; fry e lip trill: mantenimento del periodo in PSOLA e inviluppo dedicato; falsetto: inviluppo sui picchi armonici (v0.2.0) |
| Previsione e soppressione degli artefatti, ZAIC (APE, ASE) | | Fatto (rischio a 6 fattori, strategie Adaptive, raccomandazione Assisted) |
| Continuità temporale (TCE) | | Fatto |
| Verifica e monitor (RVE) | | Fatto (7 indicatori, errore d'inviluppo, errore di pitch) |
| Interfaccia nello stile di ZYGOTE COMP | | Fatto |
| Preset (250+) con descrizioni | | Fatto (257) |
| Validazione | matrice di accuratezza, benchmark, voce reale | Fatto su segnali sintetici (`docs/VALIDATION.md`) e su VocalSet (`docs/VALIDATION_VOCALSET.md`), con confronto automatico contro la versione precedente (`Analysis/Python/compare_runs.py`); test d'ascolto da fare |
| Documentazione e rilascio | | Fatto (v0.3.0) |

## Prossimi passi

1. **Test d'ascolto** MUSHRA su materiale reale con licenza permissiva (VocalSet, già usato per le misure),
   confrontando i motori e baseline esterne usate solo per A/B.
2. **Misura del fry:** l'NCCF di riferimento salta tra impulsi, anelli dei formanti e sottoarmoniche; serve uno
   stimatore del ritmo degli impulsi per giudicare la trasposizione dei tratti creaky.
3. **Formanti del phase vocoder su voce vera:** l'inviluppo misurato sui picchi armonici di VocalSet si scosta di circa
   3 dB dall'ingresso, con PSOLA di 1.2. Migliorarlo renderebbe possibile usare il vocoder, che ha metà latenza
   (42.6 ms contro 82.2), anche come motore predefinito della modalità Vocal.
4. **Formati:** AU e CLAP, build macOS.
5. **Test nei DAW** e con pluginval (da scaricare con approvazione esplicita).
