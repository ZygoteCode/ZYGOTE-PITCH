# ZYGOTE PITCH — Roadmap

Stato per area di lavoro della specifica. "Fatto" significa implementato e coperto da test o misure nel repository.

| Area | Contenuto | Stato v0.2.0 |
|---|---|---|
| Ricerca | Prodotti, letteratura, matrice delle lamentele | Fatto (`docs/RESEARCH.md`, rapporto completo e note) |
| Infrastruttura | CMake, JUCE, test, build | Fatto |
| Analisi della sorgente (SCE) | YIN, livelli, onset, polifonia | Fatto; tracciamento probabilistico in stile pYIN, causale (v0.2.0) |
| Phase vocoder con frequenza istantanea e phase locking (PTE) | | Fatto; phase locking armonico a forma invariata, PGHI valutato e non adottato (v0.2.0) |
| Inviluppo spettrale e preservazione dei formanti (FPE) | | Fatto (true envelope; inviluppo sui picchi armonici per voci acute; limite di correzione proporzionale allo spostamento, v0.2.0) |
| Trasformazione dei formanti, F1–F4 con confidenza (FTE) | | Fatto |
| PSOLA, granulare, ibrido | | Fatto (correzioni di temporizzazione PSOLA e fase del granulare) |
| Preservazione dell'identità | consonanti, respiro, transienti (IPE) | Fatto per consonanti, respiri e transienti; fry e lip trill: mantenimento del periodo in PSOLA e inviluppo dedicato; falsetto: inviluppo sui picchi armonici (v0.2.0) |
| Previsione e soppressione degli artefatti, ZAIC (APE, ASE) | | Fatto (rischio a 6 fattori, strategie Adaptive, raccomandazione Assisted) |
| Continuità temporale (TCE) | | Fatto |
| Verifica e monitor (RVE) | | Fatto (7 indicatori, errore d'inviluppo, errore di pitch) |
| Interfaccia nello stile di ZYGOTE COMP | | Fatto |
| Preset (250+) con descrizioni | | Fatto (257) |
| Validazione | matrice di accuratezza, benchmark, voce reale | Fatto su segnali sintetici (`docs/VALIDATION.md`) e su VocalSet (`docs/VALIDATION_VOCALSET.md`), con confronto automatico contro la versione precedente (`Analysis/Python/compare_runs.py`); test d'ascolto da fare |
| Documentazione e rilascio | | Fatto per v0.2.0 |

## Prossimi passi

1. **Test d'ascolto** MUSHRA su materiale reale con licenza permissiva (VocalSet, già usato per le misure),
   confrontando i motori e baseline esterne usate solo per A/B.
2. **Misura del fry:** l'NCCF di riferimento salta tra impulsi, anelli dei formanti e sottoarmoniche; serve uno
   stimatore del ritmo degli impulsi per giudicare la trasposizione dei tratti creaky.
3. **Phase locking armonico sotto vibrato ampio:** con ±50 cents di vibrato l'errore di forma resta 14–39° (0° sui
   suoni stazionari): l'errore di frequenza dentro il frame dovuto allo spostamento per bin interi varia da frame a
   frame.
4. **Formati:** AU e CLAP, build macOS.
5. **Test nei DAW** e con pluginval (da scaricare con approvazione esplicita).
