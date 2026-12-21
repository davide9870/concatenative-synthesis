# Patch Max di taratura (M3)

La patch ha due pulsanti: **Auto-test** controlla che tutto funzioni, **Taratura descrittori** fa le misure del §7.1. SKataRT e MuBu/PiPo servono solo per misurare e non sono inclusi.

## Preparazione (una volta sola)

1. Porta questa cartella sul Mac, dentro il repo:
   ```sh
   cd ~/Developer/concatenative-synthesis && git fetch && git switch claude/project-thread-xk9r90
   ```
   Se il ramo è già unito a `main`: `git switch main && git pull`.
2. Copia `SKataRT.amxd` (la 1.8.1) in `reference/calibration/max/`. Git lo ignora, quindi non finisce nel repo. In alternativa, nella patch premi **Scegli SKataRT.amxd** e indicalo dove si trova.

## Auto-test

1. Apri Max da solo (non dentro Live) e apri `reference/calibration/max/cs-taratura.maxpat`.
2. Premi **1. Auto-test** e aspetta fino a un minuto. Non esce alcun suono.
3. Leggi la riga in alto: **TUTTO OK** in verde, oppure quanti controlli non sono riusciti.
4. Chiudendo la patch, rispondi **Don't Save**: non c'è niente da salvare, nemmeno con la licenza.

| Controllo | Se dà ERRORE |
|---|---|
| 1. Scrittura dei dati | Max non scrive file: è il limite della demo, oppure manca il permesso o la cartella `risultati/`. |
| 2. Scrittura dell'audio | Se l'audio non si accende, scegli un driver in Options > Audio Status e riprova. |
| 3. SKataRT si carica | Controlla che `SKataRT.amxd` sia accanto alla patch, oppure usa **Scegli SKataRT.amxd**. |
| 4. SKataRT risponde ai comandi | Manda `risultati/autotest-esito.txt`: contiene le risposte del device. |
| 5. Analisi MuBu/PiPo | Installa **MuBu For Max** da File > Show Package Manager, riavvia Max e riprova. |

L'esito completo è in `risultati/autotest-esito.txt`.

## Taratura descrittori

Da premere solo dopo un auto-test riuscito. Analizza ogni suono di `suoni/` con None, Chop, Gate e Onset (valori di default di SKataRT) e per singolo frame, poi legge i valori dei tre `OnsetPreset`. In `risultati/` scrive:

- `<suono>__none|chop|gate|onset.csv`: una riga per segmento, con inizio in ms e le 8 colonne di SKataRT;
- `<suono>__frame.csv`: una riga per frame, con le 7 colonne di `pipo descr`;
- `onset-preset.csv`: gli 8 parametri Onset per ogni preset. Se in tutte le righe `OnsetOnsetThreshold` è 7 e `OnsetMedianFilterSize` è 9, il menu non ha effetto;
- `taratura-log.txt`: messaggi ed errori.

Per misurare anche suoni reali, mettili in `suoni/` (WAV o AIFF).

L'analisi usa gli oggetti MuBu/PiPo con le impostazioni di SKataRT, non la finestra Analyze del device. Se sono quelli del pacchetto e non quelli del device, la versione può essere diversa dalla 1.10.18.

## Modificare la patch

Le patch e i suoni si generano con `tools/calibration/make_patch.py` e `make_sounds.py`. `node tools/calibration/test_patch.js` prova la logica dello script con un Max simulato.
