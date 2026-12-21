# Test di stress DSP

`tests/StressTests.cpp` (tag `[stress]`) porta il plugin al carico massimo e verifica che resti real-time.
Gira in CI (1 s di audio per scenario) e sul Mac con durate più lunghe.

```sh
cmake --build build --target cs_tests
CS_STRESS_SECONDS=10 CS_STRESS_CSV=reference/stress/mac.csv \
  ./build/tests/cs_tests_artefacts/Release/cs_tests "[stress]"
```

## Scenari

- **processor**: processore completo (motore dei grani + Spatializer), 44.1/48/96 kHz × blocchi 16…4096 ×
  uscita 2 canali (Stereo) e 8 canali (8.0 Front Pair Circular). Beat a 5 ms, grani di 5 s (16 posti di
  polifonia sempre pieni), filtro Bell Q 10 +12 dB con variazioni, Transp +12 st con variazione, Reverse 50%,
  Direct con rumore in ingresso, Pan/Width/Spread con variazioni a VarRate 30 ms, Scatter 100% gaussiano.
  A ogni blocco 8 parametri automatizzabili cambiano a caso (restano fissi solo quelli che abbasserebbero il
  carico); ogni 0.5 s di audio un secondo thread pubblica un corpus nuovo (anche vuoto o di un grano);
  nell'ultimo quinto Chance va a 0 e i grani si spengono (coda dei filtri).
- **proc-fix**: come sopra a 48 kHz, 8 canali, senza il thread del corpus (tempi senza un secondo thread attivo).
- **live-eng**: motore + Spatializer con un target Live Audio nuovo a ogni blocco in Bow (un kNN e un trigger
  per blocco: caso peggiore, l'analisi vera produce un frame ogni hop di 20 ms) e guadagno dell'envelope
  follower. L'analisi live (PR 4) non è ancora collegata al processore di questo ramo: quando lo sarà, lo
  scenario processor la includerà con ControlMode = Live Audio.

## Verifiche (il test fallisce)

| Verifica | Soglia |
|---|---|
| Allocazioni dentro processBlock | 0 |
| Lock (pthread mutex/rwlock) dentro processBlock | 0 (solo Linux; su macOS non si possono intercettare) |
| NaN / Inf in uscita | 0 |
| Denormali in uscita | 0 |
| Picco | < 1000 (+60 dBFS: oltre è un guasto) |
| Polifonia raggiunta | 16 grani |
| Carico medio (tempo di processBlock / durata del blocco) | < 80% (solo Release; `CS_STRESS_MAX_MEAN_LOAD`) |

## Misure (stampate e nel CSV)

Tempo per blocco in percentuale della scadenza: media, p50, p99, p99.9, massimo; blocchi oltre la scadenza;
grani attivi; picco e campioni oltre 0 dBFS; allocazioni nel cambio dei parametri (codice JUCE, fuori da
processBlock).

Il massimo e i blocchi oltre la scadenza dipendono anche dal sistema operativo (il test non gira su un thread
audio a priorità real-time): servono a vedere i picchi, non fanno fallire il test.
