# ZYGOTE PITCH — Validazione su voce reale (VocalSet)

Generato il 2026-12-20 19:17 da `Analysis/Python/vocalset_eval.py` e `vocalset_report.py`; durata del run 900 s.

**Dataset.** VocalSet 1.1 (J. Wilkins, P. Seetharaman, A. Wahl, B. Pardo, "VocalSet: A Singing Voice Dataset", ISMIR 2018), licenza CC BY 4.0. Il dataset non è incluso nel repository: i file sono stati solo letti da una copia locale.

**Selezione.** 20 cantanti (9 voci femminili, 11 maschili) × 10 tecniche, un file per cantante e tecnica (vocale /a/ quando disponibile), primi 6 s: 200 file, 44,1 kHz.
Tecniche: Arpeggio belt, Arpeggio breathy, Arpeggio lip trill, Arpeggio vocal fry, Excerpt spoken, Excerpt vibrato, Long tone messa di voce, Scale fast forte, Scale straight, Scale vibrato.

**Configurazioni.** Vocal / Balanced / Auto (default del plugin), Transparent / High / Phase Vocoder, Vocal / Balanced / PSOLA, Creative / Balanced / Granular. Trasposizioni ±5 semitoni per tutte, ±12 per il default e per il phase vocoder; preservazione dei formanti al 100 % (il granulare non preserva i formanti).

## Metodo

La voce reale non ha una verità esatta, quindi si misurano proprietà verificabili, con stimatori diversi da quelli interni del plugin:

- **Pitch.**
  - f0 di ingresso e uscita (allineata con la latenza) frame per frame (10 ms, finestra 40 ms) con correlazione incrociata normalizzata (NCCF);
  - frame validi: NCCF > 0,85 sia in ingresso sia in uscita;
  - errore: uscita contro ingresso × rapporto;
  - si riportano la mediana dell'errore RMS fine (|e| ≤ 50 cents) e la quota di errori grossolani (|e| > 50 cents).
- **Pavimento di misura.**
  - L'ingresso viene ricampionato esattamente di r (pitch esatto, formanti spostate, durata / r) e misurato con la stessa pipeline.
  - Gli errori che compaiono anche qui vengono dallo stimatore e dal materiale (attacchi, trilli, parlato), non dal plugin.
- **Inviluppo.**
  - Spettro medio a lungo termine in bande di terzo d'ottava 200 Hz – 5 kHz sui frame vocalizzati;
  - distanza RMS in dB tra uscita e ingresso, tolto il livello medio;
  - con preservazione deve essere minore che senza.
- **Click e buchi:** bande di 1 ms di energia sopra 4 kHz oltre 25 dB sopra la mediana locale (50 ms), assenti nell'ingresso.
- **Livello:** differenza di potenza media uscita/ingresso. Con preservazione un salto verso l'alto riduce il livello anche idealmente, perché le parziali campionano l'inviluppo dove è più basso: su una vocale sintetica a +5 st il valore teorico è −3,3 dB.

## Risultati per configurazione

| Configurazione | Shift | File | Errore RMS (mediana) | Errori grossolani | Distanza inviluppo (mediana) | Click (totale) | Livello (mediana) |
|---|---|---|---|---|---|---|---|
| Reference: resampling | -12 st | 200 | 12.1 ct | 3.8 % | – | – | – |
| Reference: resampling | -5 st | 200 | 6.9 ct | 1.3 % | – | – | – |
| Reference: resampling | +5 st | 200 | 7.2 ct | 0.9 % | – | – | – |
| Reference: resampling | +12 st | 200 | 13.9 ct | 4.5 % | – | – | – |
| Vocal / Balanced / Auto | -12 st | 200 | 4.9 ct | 4.0 % | 3.5 dB | 11 | -2.5 dB |
| Vocal / Balanced / Auto | -5 st | 200 | 5.6 ct | 1.0 % | 5.2 dB (senza preservazione 10.7 dB) | 3 | -0.9 dB |
| Vocal / Balanced / Auto | +5 st | 200 | 6.7 ct | 1.0 % | 6.3 dB (senza preservazione 11.1 dB) | 5 | -2.8 dB |
| Vocal / Balanced / Auto | +12 st | 200 | 7.2 ct | 2.2 % | 6.7 dB | 4 | -3.7 dB |
| Transparent / High / PV | -12 st | 200 | 5.6 ct | 2.8 % | 7.3 dB | 0 | -0.1 dB |
| Transparent / High / PV | -5 st | 200 | 5.1 ct | 0.8 % | 6.4 dB | 0 | -0.8 dB |
| Transparent / High / PV | +5 st | 200 | 5.0 ct | 0.7 % | 8.7 dB | 0 | -3.5 dB |
| Transparent / High / PV | +12 st | 200 | 5.8 ct | 2.2 % | 12.0 dB | 0 | -6.4 dB |
| Vocal / Balanced / PSOLA | -5 st | 200 | 5.8 ct | 1.2 % | 5.1 dB | 13 | -0.8 dB |
| Vocal / Balanced / PSOLA | +5 st | 200 | 6.6 ct | 1.0 % | 6.2 dB | 17 | -2.4 dB |
| Creative / Balanced / Granular | -5 st | 200 | 7.9 ct | 1.3 % | 10.9 dB | 16 | -0.9 dB |
| Creative / Balanced / Granular | +5 st | 200 | 5.4 ct | 0.4 % | 11.8 dB | 8 | -0.7 dB |

Uscite con valori non finiti: 0 su 3200 render.

## Errori grossolani per tecnica (±5 semitoni)

Quota di frame con |errore| > 50 cents. La colonna del ricampionamento è il pavimento della misura.

| Tecnica | resampling | Vocal / Balanced / Auto | Transparent / High / PV | Vocal / Balanced / PSOLA | Creative / Balanced / Granular |
|---|---|---|---|---|---|
| Arpeggio belt | 0.3 % | 0.2 % | 0.2 % | 0.1 % | 0.1 % |
| Arpeggio breathy | 0.4 % | 0.4 % | 0.6 % | 0.6 % | 0.4 % |
| Arpeggio lip trill | 2.2 % | 2.0 % | 2.0 % | 2.4 % | 3.2 % |
| Arpeggio vocal fry | 3.5 % | 2.1 % | 2.2 % | 2.7 % | 1.6 % |
| Excerpt spoken | 1.8 % | 1.2 % | 1.1 % | 1.5 % | 1.7 % |
| Excerpt vibrato | 0.6 % | 0.9 % | 0.3 % | 1.0 % | 0.4 % |
| Long tone messa di voce | 0.5 % | 0.4 % | 0.5 % | 0.6 % | 0.5 % |
| Scale fast forte | 0.8 % | 0.7 % | 0.5 % | 0.6 % | 0.3 % |
| Scale straight | 0.2 % | 0.7 % | 0.3 % | 0.7 % | 0.1 % |
| Scale vibrato | 0.7 % | 1.1 % | 0.2 % | 1.1 % | 0.2 % |

## Inviluppo per tecnica (default, ±5 semitoni)

| Tecnica | Distanza con preservazione | Senza preservazione | Click | Livello |
|---|---|---|---|---|
| Arpeggio belt | 4.8 dB | 10.6 dB | 0 | -1.5 dB |
| Arpeggio breathy | 5.5 dB | 10.1 dB | 0 | -1.3 dB |
| Arpeggio lip trill | 5.5 dB | 8.9 dB | 6 | -2.7 dB |
| Arpeggio vocal fry | 3.3 dB | 9.6 dB | 0 | -2.2 dB |
| Excerpt spoken | 5.1 dB | 8.1 dB | 0 | -1.7 dB |
| Excerpt vibrato | 8.9 dB | 12.0 dB | 1 | -1.7 dB |
| Long tone messa di voce | 12.2 dB | 17.0 dB | 0 | -1.3 dB |
| Scale fast forte | 4.8 dB | 11.2 dB | 1 | -1.7 dB |
| Scale straight | 6.3 dB | 11.7 dB | 0 | -1.2 dB |
| Scale vibrato | 5.4 dB | 12.1 dB | 0 | -1.8 dB |

## Lettura

- **Pitch.** A ±5 semitoni gli errori grossolani di tutti i motori (0.4–1.3 %) sono allo stesso livello del pavimento della misura (0.9–1.3 %): ciò che resta viene dallo stimatore e dal materiale (lip trill, vocal fry, parlato), non dalla trasposizione. A ±12 semitoni il pavimento sale a 3.8–4.5 % e i motori restano sotto o vicino a esso.
- **Inviluppo.** Con la preservazione la distanza dello spettro medio a lungo termine si dimezza circa rispetto alla trasposizione senza preservazione. Sui toni lunghi (messa di voce) la distanza è più alta per tutti: con poche altezze le bande di terzo d'ottava basse contengono una o due armoniche, e spostarle cambia l'energia di banda anche se l'inviluppo è conservato.
- **Click.** Nessuno nel phase vocoder; pochi in PSOLA, nel granulare e in Auto (al massimo circa uno ogni 70 s di audio). Gli eventi ispezionati sono attacchi dopo il silenzio (pre-eco di metà grano o di metà frame, tipico dell'overlap-add) e impulsi irregolari di lip trill e vocal fry nel granulare.
- **Livello.** Con la preservazione una trasposizione verso l'alto abbassa il livello: le parziali spostate in alto campionano l'inviluppo dove è più basso. L'entità dipende dall'inviluppo della voce.

## Correzioni nate da queste prove

Dettagli e misure prima/dopo in `docs/DEVELOPMENT_LOG.md`:

1. **Phase vocoder.** Inquadratura a fase zero. Con vibrato i frame si cancellavano in parte: il PV High perdeva −3,2 / −6,3 dB a −5 / +5 semitoni, ora −0,7 / −3,3 dB, cioè il valore atteso.
2. **YIN.** Verifica dei multipli del periodo. Sulla voce belt la terza armonica dominante faceva restituire 3·f0, e PSOLA sbagliava di ottave e quinte.
3. **Ibrido.**
   - Il peso PSOLA ora riguarda l'istante del contenuto: prima anticipava di circa 57 ms.
   - Il peso è moltiplicato per la quota di grani PSOLA vocalizzati, con dissolvenza di 4 ms: niente più componente non trasposta quando la confidenza cala (−15 dB prima, −28 dB dopo, su segnale di prova).

## Limiti

- Un file per cantante e tecnica, primi 6 s.
- Stimatore NCCF con i suoi errori, quantificati dal pavimento del ricampionamento.
- Nessun test d'ascolto: le misure non escludono artefatti udibili come phasiness o attacchi ammorbiditi.
- PSOLA forzato lascia non trasposti i frame a bassa confidenza (lip trill, fry, breathy), per scelta di progetto come per le consonanti; Auto e Hybrid li affidano al phase vocoder.
