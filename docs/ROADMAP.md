# ZYGOTE PITCH — Roadmap

Stato per area di lavoro della specifica. "Fatto" significa implementato e coperto da test o misure nel repository.

| Area | Contenuto | Stato v0.1.0 |
|---|---|---|
| Ricerca | Prodotti, letteratura, matrice delle lamentele | Fatto (`docs/RESEARCH.md`, rapporto completo e note) |
| Infrastruttura | CMake, JUCE, test, build | Fatto |
| Analisi della sorgente (SCE) | YIN, livelli, onset, polifonia | Fatto |
| Phase vocoder con frequenza istantanea e phase locking (PTE) | | Fatto |
| Inviluppo spettrale e preservazione dei formanti (FPE) | | Fatto (true envelope, misure contro verità nota) |
| Trasformazione dei formanti, F1–F4 con confidenza (FTE) | | Fatto |
| PSOLA, granulare, ibrido | | Fatto (correzioni di temporizzazione PSOLA e fase del granulare) |
| Preservazione dell'identità | consonanti, respiro, transienti (IPE) | Fatto per consonanti, respiri e transienti; fry e falsetto non hanno un trattamento dedicato |
| Previsione e soppressione degli artefatti, ZAIC (APE, ASE) | | Fatto (rischio a 6 fattori, strategie Adaptive, raccomandazione Assisted) |
| Continuità temporale (TCE) | | Fatto |
| Verifica e monitor (RVE) | | Fatto (7 indicatori, errore d'inviluppo, errore di pitch) |
| Interfaccia nello stile di ZYGOTE COMP | | Fatto |
| Preset (250+) con descrizioni | | Fatto (257) |
| Validazione | matrice di accuratezza, benchmark, voce reale | Fatto su segnali sintetici (`docs/VALIDATION.md`) e su VocalSet (`docs/VALIDATION_VOCALSET.md`, v0.1.1); test d'ascolto da fare |
| Documentazione e rilascio | | Fatto per v0.1.0 |

## Prossimi passi

1. **Test d'ascolto** MUSHRA su materiale reale con licenza permissiva (VocalSet, già usato per le misure in v0.1.1),
   confrontando i motori e baseline esterne usate solo per A/B.
2. **Pitch tracking:** HMM online a ritardo fisso sopra YIN, ispirato a pYIN, per ridurre gli errori d'ottava e dare
   una confidenza calibrata (progetto nelle note di ricerca).
3. **Voce non modale:** rilevatori di creaky voice (fry) e falsetto, ora solo descritti come ipotesi nelle note, con
   un trattamento dedicato (per esempio mantenere il rapporto nei tratti creaky).
4. **Phase vocoder ad alta qualità:** valutare PGHI (phase gradient heuristic integration) in variante
   deterministica per ridurre la phasiness su trasposizioni grandi.
5. **Inviluppo a ±12 semitoni:** migliorare la risoluzione dell'inviluppo per vocali con F1 e F2 vicine; l'errore
   misurato a ±12 st è 6–7 dB.
6. **Bassi profondi:** con frame da 2048 punti (Eco, Low Latency, Balanced) le fondamentali sotto ~60 Hz non sono
   risolte (`docs/VALIDATION.md`). Il controllo d'integrità dovrebbe raccomandare High Quality quando il materiale
   resta sotto 70 Hz.
7. **Formati:** AU e CLAP, build macOS.
8. **Test nei DAW** e con pluginval (da scaricare con approvazione esplicita).
