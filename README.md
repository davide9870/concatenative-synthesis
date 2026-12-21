# Concatenative Synthesis

Plugin VST3 (JUCE, CMake) che reimplementa SKataRT 1.8.1 di IRCAM. Specifica in
[`docs/PROMPT-concatenative-synthesis.md`](docs/PROMPT-concatenative-synthesis.md), aspetto
dell'interfaccia in [`docs/design-spec.md`](docs/design-spec.md), regole di lavoro in [`CLAUDE.md`](CLAUDE.md).

## Struttura

| Cartella | Contenuto |
|---|---|
| `core/` | Libreria C++ senza JUCE: tabella dei parametri, layout degli altoparlanti, utilità DSP. Il motore (corpus, analisi, kNN, grani) crescerà qui. |
| `plugin/` | `AudioProcessor` JUCE, APVTS, stato, editor (per ora generico). |
| `cli/` | `cs-cli`: elenco dei parametri, layout, render offline di un WAV attraverso il processore, analisi del corpus ed esportazione dei descrittori. |
| `tests/` | Test Catch2 (parametri, stato, bus, audio, assenza di allocazioni nel thread audio). |

## Compilare sul Mac (Apple Silicon)

Serve Xcode (o i Command Line Tools) e CMake ≥ 3.22 (`brew install cmake ninja`).

```sh
cd ~/Developer/concatenative-synthesis
git pull
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Il primo `cmake` scarica JUCE 8.0.18 e Catch2 (qualche minuto). A fine build il plugin viene copiato in
`~/Library/Audio/Plug-Ins/VST3/Concatenative Synthesis.vst3` (disattivabile con `-DCS_COPY_PLUGIN_AFTER_BUILD=OFF`).
Per Xcode: `cmake -S . -B build-xcode -G Xcode`.

## Caricarlo in Reaper

1. Reaper → Settings → Plug-ins → VST: controlla che `~/Library/Audio/Plug-Ins/VST3` sia nei percorsi, poi **Re-scan**.
2. Su una traccia: FX → cerca "Concatenative Synthesis" (categoria Fx).
3. Verifiche della Milestone 1:
   - l'editor generico mostra tutti i parametri (148);
   - con **Direct** acceso e **Direct Gain** a 0 dB l'audio della traccia passa invariato, spento è silenzio;
   - automazione: i parametri compaiono nell'elenco dell'automazione (tranne Speaker Layout e Scatter Seed);
   - salva il progetto, chiudi e riapri: i valori cambiati restano.
   - Uscita multicanale: imposta i canali della traccia a 4 o 8 e prova il routing (pulsante I/O del plugin). Il plugin accetta uscite a 2, 4 e 8 canali.

## CLI

```sh
build/cli/cs_cli_artefacts/Release/cs-cli params --csv > params.csv
build/cli/cs_cli_artefacts/Release/cs-cli layouts
build/cli/cs_cli_artefacts/Release/cs-cli render --in in.wav --out out.wav --layout 1 --set OutputDirectEnable=On --set OutputDirect=-6

# Milestone 2: importa file o cartelle in una voce, segmenta e analizza, esporta i descrittori
build/cli/cs_cli_artefacts/Release/cs-cli analyze --in suoni/ --mode Onset \
    --frames frames.csv --segments segments.csv --json voce1.json
build/cli/cs_cli_artefacts/Release/cs-cli analyze --in a.wav --mode Chop --set ChopSegmentDuration=100 --sr 48000
build/cli/cs_cli_artefacts/Release/cs-cli analyze --read voce1.json --segments segments.csv   # rilegge un JSON di voce
```

`segments.csv` ha prima le 8 colonne del corpus di SKataRT (stesso ordine di `mubu.track`), poi tutti i 16 descrittori dei menu; `frames.csv` ha i descrittori per frame (hop 128, o 1024 per None).

Nessun codice o binario IRCAM è incluso in questo repository.
