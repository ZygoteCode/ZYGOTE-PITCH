# ZYGOTE PITCH — Roadmap

Stato per area di lavoro della specifica. "Fatto" significa implementato e coperto da test o misure nel repository.

| Area | Contenuto | Stato v0.4.0 |
|---|---|---|
| Ricerca | Prodotti, letteratura, matrice delle lamentele | Fatto (`docs/RESEARCH.md`, rapporto completo e note) |
| Infrastruttura | CMake, JUCE, test, build | Fatto |
| Analisi della sorgente (SCE) | YIN, livelli, onset, polifonia | Fatto; tracciamento probabilistico in stile pYIN, causale (v0.2.0); decisione d'ottava da armoniche e registro, misurata contro un laringografo (v0.3.0) |
| Phase vocoder (PTE) | | Fatto; riscritto nella v0.3.0: sinusoidi e residuo, lunghezza d'analisi libera a durata fissa, una voce o più note, attacchi separati. Vibrato, accordi e attacchi risolti; PGHI valutato e non adottato (v0.2.0). Armoniche di una voce ricostruite dall'inviluppo, ottava delle voci roche, Auto sul vocoder a 42.6 ms (v0.4.0) |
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
| Preset (250+) con descrizioni | | Fatto (257) |
| Validazione | matrice di accuratezza, benchmark, voce reale | Fatto su segnali sintetici (`docs/VALIDATION.md`), su VocalSet (`docs/VALIDATION_VOCALSET.md`) e su voci con ideale noto, voci roche e parlato roco (`voice_eval.py`, v0.4.0), con confronto automatico contro la versione precedente (`Analysis/Python/compare_runs.py`); test d'ascolto da fare |
| Documentazione e rilascio | | Fatto (v0.4.0) |

## Prossimi passi

1. **Test d'ascolto** MUSHRA su materiale reale con licenza permissiva (VocalSet, già usato per le misure),
   confrontando i motori e baseline esterne usate solo per A/B.
2. **Un'ottava sopra:** PSOLA tiene ancora meglio l'inviluppo del canto registrato (1.5 contro 2.3 dB) e il respiro tra le
   armoniche resta più basso (−8.5 contro −6.0 dB). Con otto frame sovrapposti l'inviluppo scende a 1.9 dB, ma il respiro
   cala ancora: serve un riempimento che non riporti il pitch vecchio.
3. **Fry e trilli:** più frame giusti ma anche più frame all'ottava sbagliata (fry a +12 st 2.6 → 4.4 %). Uno stimatore del
   ritmo degli impulsi, indipendente dall'NCCF, direbbe quali sono errori veri.
4. **Formati:** AU e CLAP, build macOS.
5. **Test nei DAW** e con pluginval (da scaricare con approvazione esplicita).
