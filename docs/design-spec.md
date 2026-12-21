# Design spec — Concatenative Synthesis

Valori esatti delle bozze (artboard A). Le immagini in `design/` mostrano il risultato; questo file dà i numeri.

## Finestra
- Dimensione del plugin: **1520 × 652 px** (scala 1×), ridimensionabile in proporzione (100 %, 125 %, 150 %).
- Barra del device: altezza 26 px, sfondo `#3a4a52`, pallino di accensione arancione 12 px, titolo "Concatenative Synthesis" 11 px bold, tre icone circolari a destra (16 px).
- Padding esterno 8 px, fra i pannelli 4 px.

## Colori
| Ruolo | Valore |
|---|---|
| Sfondo finestra | `#1b1b1b` |
| Corpo del device | `#2c2c2c` |
| Pannello di sezione | `#262626`, bordo 1 px `#000`, raggio 3 px |
| Testo | `#dcdcdc` |
| Testo secondario | `#a8a8a8` |
| Accento (knob, toggle attivi, selezioni) | `#ffa82e` |
| Accento blu (Duration, Width, Spread, Chance, fader dei pesi, riquadro gain delle voci) | `#62b6e8` |
| Pulsante a riposo | `#383838` |
| Campo numerico e menu | `#1b1b1b`, bordo `#000` |
| Traccia del knob | `#555555` |
| Meter | verde `#3fd06b` su `#1b1b1b` |
| Viste Analyze ed Edit (Corpus Editor) | sfondo `#120c0a`, bordo e testi attivi `#ffa82e`, etichette `#5fd4e0` |
| Sfondo della vista Play | `#120c0a` |
| Pannello disattivato (Live Audio in XY Control) | opacità 45 % |

## Tipografia
- Font: **Inter** (al posto di Ableton Sans), 10 px per etichette e valori, 10–11 px bold per i titoli di sezione, cifre tabulari per tutti i valori numerici.

## Controlli
- **Knob**: diametro 30 px, arco di 270° che parte da 225°, spessore 3 px; etichetta sopra, valore sotto, eventuale riquadro di variazione (±%) sotto il valore. Larghezza della cella 50–66 px.
- **Pulsanti piccoli circolari** R / Q / L: 16 px.
- **Toggle on/off con titolo** (Env Follow, Filter, Descriptor Analysis, Calibrate): cerchio 12 px + titolo bold.
- **Tab** (Trigger Mode, Control Mode, L/R/LR, Play/Analyze/Edit): griglia di pulsanti con separatori neri da 1 px; quello attivo è arancione con testo `#111`.
- **Fader verticali** (pesi Live Audio, Direct, Out): binario 4 px, cursore a triangolo bianco.
- **Menu**: freccia ▼ a destra, sfondo `#1b1b1b`.
- **Smooth**: pulsante 54 × 32 px, centrato fra Direct e Pan.

## Layout (da sinistra a destra)
1. **Colonna sinistra, 250 px**: Sound Corpus (Clear) · Voices (8 righe: due meter, nome, attivazione, S, gain dB, transp st, pan, pulsante di selezione 34 × 36 px) · Navigation (knob X e Y, Radius, Neighb., Quantize).
2. **Centro**: tab View (Play / Analyze / Edit); riga dei menu X, Y, Size, Color e R; **vista quadrata 526 × 526 px**, uguale in XY Control e in Live Audio.
3. **Colonna destra** (il resto della larghezza), cinque fasce:
   1. Control Mode | Env Follow (una riga) | Trigger Mode + Period + Chance;
   2. Live Audio: Audio Type, 4 pesi | Descriptor Analysis (display nero che si allarga) + Window/Hop/Periodicity Thresh. + Calibrate;
   3. Reverse, Duration, Attack, Release, curve exp. | visualizzatore Envelope (si allarga);
   4. Filter (6 icone) | Transp e Gain (centrati);
   5. Output: Speakers + Setup… + R | Direct | Smooth | Pan, Width, Spread, VarRate equidistanti | Distance, Scatter, Uniform/Gauss | un meter per canale con il numero sotto.
- **Speaker Setup**: finestra modale di 1100 × 640 px con layout, varianti 8.0, tabella e vista dall'alto 430 × 430 px.

## Riferimento visivo
Le immagini PNG in `design/` (esportate dalla tela) valgono come riferimento di aspetto; i numeri di questo file prevalgono in caso di dubbio. I controlli Distance, Scatter e Uniform/Gauss non sono ancora disegnati nelle bozze: seguire lo stile dei knob di Output (posizione scelta in M7: fra VarRate e i meter, vedi §3.5 del prompt).

## Implementazione (Milestone 7)
Le coordinate dei pannelli e dei controlli sono in `plugin/src/ui/Sections.cpp`, misurate sulle bozze a scala 1×. Le immagini di controllo si generano con `CS_UI_SNAPSHOT_DIR=<cartella> cs_tests "[snapshot]"` (PNG a 2×).
