# Patch Max di taratura (M3)

La patch ha due pulsanti: **Auto-test** controlla che tutto funzioni, **Taratura descrittori** fa le misure del §7.1. SKataRT e MuBu/PiPo servono solo per misurare e non sono inclusi.

## Preparazione (una volta sola)

1. Porta questa cartella sul Mac, dentro il repo:
   ```sh
   cd ~/Developer/concatenative-synthesis && git fetch && git switch claude/project-thread-xk9r90
   ```
   Se il ramo è già unito a `main`: `git switch main && git pull`.
2. Metti `SKataRT.amxd` (la 1.8.1) in `reference/calibration/max/`, accanto alla patch: è la posizione più sicura. Git lo ignora, quindi non finisce nel repo.

La patch lo cerca lì, poi nelle cartelle superiori e in `261221-skatart_clone` accanto al repo. Se è altrove, premi **Scegli SKataRT.amxd**. Il controllo 3 mostra il file usato e avvisa se la dimensione non è quella della 1.8.1 di riferimento.

3. Se hai installato il pacchetto **MuBu For Max** in una versione precedente alla 1.10.18, toglilo temporaneamente: insieme a SKataRT 1.8.1 fa chiudere Max (visto con la 1.10.11). Chiudi Max e sposta la cartella di MuBu da `~/Documents/Max 9/Packages` alla Scrivania. SKataRT contiene già i suoi oggetti MuBu. A taratura finita rimettila dov'era.

## Auto-test

1. Apri Max da solo (non dentro Live) e apri `reference/calibration/max/cs-taratura.maxpat`.
2. Premi **1. Auto-test** e aspetta fino a un minuto. Non esce alcun suono.
3. Leggi la riga in alto: **TUTTO OK** in verde, oppure quanti controlli non sono riusciti.
4. Chiudendo la patch, rispondi **Don't Save**: non c'è niente da salvare, nemmeno con la licenza.

| Controllo | Se dà ERRORE |
|---|---|
| 1. Scrittura dei dati | Max non scrive file: è il limite della demo, oppure manca il permesso o la cartella `risultati/`. |
| 2. Scrittura dell'audio | Se l'audio non si accende, scegli un driver in Options > Audio Status e riprova. |
| 3. SKataRT si carica | Leggi il percorso mostrato e copia la 1.8.1 accanto alla patch. |
| 4. SKataRT risponde ai comandi | Manda `risultati/autotest-esito.txt`: contiene le risposte del device. |
| 5. Analisi MuBu/PiPo | Manda `risultati/autotest-esito.txt`. Se il pacchetto non è installato, serve **MuBu For Max** 1.10.18 o successivo. |

L'esito completo è in `risultati/autotest-esito.txt`.

### Se Max si chiude da solo

Riapri la patch: in alto dice durante quale operazione si è interrotta (dettagli in `risultati/passi-crash.txt`). I pulsanti **Solo file**, **Solo SKataRT** e **Solo MuBu** provano una parte alla volta: riavvia Max fra l'una e l'altra.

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
