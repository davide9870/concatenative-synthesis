# Regole di lavoro

- Fonti, in ordine di priorità: `docs/PROMPT-concatenative-synthesis.md` (Appendice A per nomi, intervalli e default dei parametri), `docs/design-spec.md` e gli artboard, questo file.
- Si procede per milestone (§9 del prompt): all'inizio piano e conferma di Davide, alla fine test e riassunto.
- Ogni decisione che cambia la specifica va scritta nel prompt (§3.1 e seguenti) e segnalata.
- Le incoerenze aperte (§8) non si decidono da soli: si misurano in SKataRT o si chiede.
- Nessun codice, binario o libreria IRCAM (MuBu, PiPo, spat5) e niente dipendenze AGPL nel plugin.
- Solo VST3 (niente AU).

## Codice

- C++20, JUCE 8 via FetchContent (versione fissata in `CMakeLists.txt`).
- `core/` non dipende da JUCE: il DSP si testa senza GUI e senza host.
- Thread audio: niente allocazioni, lock, I/O o log. I test lo verificano con `ScopedAllocationCheck` (`tests/AllocationCounter.h`).
- I parametri si aggiungono solo in `core/src/Parameters.cpp`; plugin, CLI e test li leggono da lì.
- ID dei parametri stabili: non rinominarli (rompono i progetti salvati e l'automazione).
- Commit piccoli; test prima di ogni push.

## Build e test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```
