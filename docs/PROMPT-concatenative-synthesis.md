# PROMPT — Concatenative Synthesis (reimplementazione di SKataRT come plugin VST3)

> Prompt per Claude Code. Lavora passo passo, spiegando cosa fai a ogni passaggio. Non procedere alla milestone successiva finché i test della milestone corrente non passano.

## 0. Obiettivo

Costruire un plugin audio **VST3** (macOS, Apple Silicon; host principale **Reaper**; decisione 2026-12-20: **niente AU**) chiamato **Concatenative Synthesis**, che reimplementa **SKataRT 1.8.1** (device Max for Live di IRCAM, derivato da CataRT-MuBu e MIMES) e **suona il più simile possibile all'originale**.

Vincoli:
- **Nessun codice, binario o libreria IRCAM** (MuBu, PiPo, spat5): solo codice scritto da zero. Il device originale serve **solo come riferimento di misura**.
- Framework: **JUCE** (CMake), C++17 o successivo. Niente dipendenze AGPL (quindi **niente Essentia nel plugin**; Essentia si può usare solo negli script di confronto).
- Per ora **attenersi alle funzioni di SKataRT**: nessuna funzione in più, salvo quelle elencate in §6 (adattamenti per VST/Reaper, descrittori aggiuntivi di CataRT, funzione Scatter e range degli assi X/Y).
- Motore DSP separato dall'interfaccia e testabile senza GUI (libreria `core/` + test unitari + un eseguibile CLI di rendering offline).

## 1. Materiale di riferimento

- `SKataRT.amxd` **versione 1.8.1** (Max 9.0.7, MuBu/PiPo 1.10.18, spat5 5.3.5), device congelato. È l'unica versione di riferimento: non usare la 1.7.1.
- Il device: patch principale + sottopatch `Skat.*`, `camu.*` già estratte in JSON. Da qui provengono tutti i parametri, gli intervalli, i default e i testi d'aiuto riportati sotto.
- `cataRT-app-1_7.mxf`: CataRT standalone, solo come riferimento secondario.
- Bozze dell'interfaccia (tela Design): artboard **A · Play — XY Control**, **A · Play — Live Audio**, **A · Analyze**, **A · Edit**, **A · Speaker Setup**. L'interfaccia va realizzata seguendo l'artboard A.
- Documentazione IRCAM: quickstart SKataRT (pannelli A–F, flusso XY e Live Audio, definizione dei 4 descrittori).

## 2. Architettura del motore

### 2.1 Corpus e voci
- Il corpus è diviso in **8 voci** (Voice 1–8). Ogni voce contiene uno o più file audio segmentati in **grani (unità)**.
- Per voce: nome (dal file), attivazione (pallino), **Solo (S)**, **VoiceGain** (dB), **VoiceTransp** (semitoni), **VoicePan** (C = centro). Il pulsante numerato **Select** sceglie la voce su cui operano le viste Analyze ed Edit (`CorpusVoiceSelection`, 0–7).
- **Clear** (Sound Corpus): svuota tutto il corpus. **R** (Voices): reset dei parametri delle voci.
- Salvataggio del corpus: lettura/scrittura di un file JSON per voce (**Read/Write**). Lo stato del plugin (parametri + riferimenti ai file + segmentazione + descrittori) va salvato nello stato del progetto dell'host.
- I file vengono ricampionati alla frequenza di lavoro (`@resamplefiles 1`).

### 2.2 Segmentazione (vista Analyze)
Modalità (`AnalyzeSelection`, default **Chop**):
- **None**: il file intero è un unico grano.
- **Chop**: segmenti di durata fissa. `ChopSegmentDuration` 0–5000 ms (default **250**), `ChopOffsetThreshold` (inizio del primo segmento) 0–1000 ms (default 0), `ChopQuantize` {1/128 … 1/1} (default **1/8**) per quantizzare la durata al tempo dell'host.
- **Gate**: segmenti separati da silenzio. `GateOnsetThreshold` −70…+30 dB (default **−20**), `GateOffsetThreshold` −70…+30 dB (default **−40**), `GateDurationThreshold` (durata minima) 0–5000 ms (default 0), `GateMinimumOnsetInterval` 0–5000 ms (default **50**), `GateMaximumSegmentDuration` 0–10000 ms (default 0 = nessun limite). Opera sulla colonna Loudness.
- **Onset**: segmenti agli attacchi. `OnsetOnsetThreshold` −70…+30 dB **relativi alla mediana** degli ultimi *Filter Size* frame (default **5**), `OnsetMedianFilterSize` (default **5**), `OnsetOffsetThreshold` dB assoluti (default **−70**), `OnsetDurationThreshold` (default 0), `OnsetMinimumOnsetInterval` (default **50 ms**), `OnsetMaximumSegmentDuration` (default **10000 ms**), `OnsetMarkStartOfBuffer` (forza un segmento all'inizio del file, default **on**). Opera sulla colonna Loudness.
  - `OnsetDetectionCalculationMode` {**Mean**, Square, RMS} (default Mean) → attributo `onseg.odfmode`: come la funzione di rilevamento degli onset combina le colonne su cui lavora (qui una sola, la Loudness) prima del confronto con la mediana: media semplice, quadrato oppure valore RMS. **In SKataRT il menu è nascosto** (resta sempre su Mean). Implementa le tre modalità ma lascia Mean come default; nell'interfaccia può restare nascosto o andare in un menu avanzato.
  - `OnsetPreset` {**Melodic**, Harmonic, Rhythmic} (default Melodic): menu visibile nella finestra Onset. Collegato a un oggetto `preset` che imposta in un colpo solo gli otto parametri Onset (soglia, soglia di fine, filtro mediano, intervallo minimo, durata minima e massima, inizio forzato, modalità ODF). **Nel device salvato il preset è vuoto**: i valori dei tre preset non si possono leggere dal file. **Va verificato** in Max: apri la vista Analyze in modalità Onset, scegli i tre preset uno alla volta e annota i valori di tutti i parametri (oppure scopri che il menu non ha effetto). Se il menu non ha effetto, implementalo comunque con valori proposti e chiedi conferma.
- Comandi: **Analyze** (segmenta e analizza tutto), **Abort**, barra di avanzamento, **R** per tornare ai default. **Add/Replace** (`AnalyzeImportSampleMode`): i nuovi file si aggiungono o sostituiscono. **Sample**, **Folder** e drag & drop per importare.

### 2.3 Analisi dei descrittori (corpus)
Replicare la catena `pipo descr` con le stesse impostazioni:
- finestra **2048** campioni, hop **128** (per Chop con dimensione 0: hop 1024), `minfreq 0`, **moments 2** (media e deviazione standard); per ogni segmento si salva la **media**.
- Colonne per grano, in quest'ordine: **Duration, FrequencyMean, EnergyMean, PeriodicityMean, AC1Mean, LoudnessMean, CentroidMean, SpreadMean**.
- Definizioni da implementare e poi tarare (§7): Energy (RMS/energia del frame), Loudness (in dB), Frequency e Periodicity con **YIN** (come `PiPoYin`, con downsampling e soglia), AC1 (primo coefficiente di autocorrelazione normalizzato), Centroid e Spread (momenti spettrali, Spread = radice della varianza), Duration (ms).
- **Decisione: la Periodicity si calcola con YIN**, sia nel corpus sia nell'analisi live: periodicità = 1 − il minimo della funzione differenza cumulativa normalizzata (CMNDF) di YIN, limitata fra 0 e 1. La soglia `LivePeriodicityThresh` (0.68) decide quando il pitch è considerato valido. Il quickstart IRCAM, che parla di zero-crossing rate, non va seguito.
- **Descrittori aggiuntivi di CataRT** (decisione: si aggiungono), calcolati con la stessa finestra e lo stesso hop e mediati per segmento:
  - `NoteNumber`: nota MIDI dal pitch, 69 + 12·log2(f/440);
  - `SpectralFlatness`: come in CataRT (`compute_desc.maxpat`): media geometrica / **somma** delle ampiezze |X_k| fra i bin **35 e 200** (FFT 2048, finestra di Hamming), quindi al massimo 1/166 (vedi §3.2);
  - `HighFrequencyEnergy`, `MidFrequencyEnergy`: energia in banda alta e media, letta nella patch di CataRT (`compute_desc.maxpat`, preset 2): **HFE 5000–10000 Hz, MFE 50–1000 Hz**, bin = ⌈nfft·f/sr⌉, energia = winsize · Σ|X_k|² / nfft (assoluta, non relativa: vedi §3.2);
  - `HighFrequencyContent`: come in CataRT, Σ k·|X_k| sulle **ampiezze** (k = 0 … nfft/2 − 1), non sulle potenze di Masri (vedi §3.2);
  - posizione: `StartTime` (inizio del segmento nel file, ms), `Voice` (voce del corpus), `UnitID`.

  `CarrierFrequency`, `ModulationFrequency`, `ModulationAmplitude` e `FrequencyRatio` di CataRT sono parametri di corpora sintetici, non analisi audio: non vanno inclusi. I descrittori CataRT si tarano contro CataRT, non contro SKataRT.
- **Tutti i descrittori sono selezionabili nell'interfaccia** (menu X, Y, Size e Color della vista Play), raggruppati in: SKataRT (Pitch, Periodicity, Loudness, Brightness, Duration); SKataRT calcolati ma prima nascosti (Energy, AC1, Spread); CataRT; Posizione. Size e Color hanno anche l'opzione *off*. Il kNN usa i due descrittori degli assi in XY Control, e i 4 descrittori live (Pitch, Periodicity, Loudness, Brightness) in Live Audio.

### 2.4 Selezione dei grani (kNN)
- Ricerca dei vicini nello spazio dei descrittori **normalizzati** (`scaling minmax`, oppure off) con **pesi** per descrittore.
- `NavigationRadius` 0–100 % (default **0**): raggio entro cui scegliere a caso un grano. **Se zero**, si usano i `NavigationNeighbors` più vicini.
- `NavigationNeighbors` 0–100 (default **0**): numero di vicini fra cui scegliere a caso. **Se zero**, tutti quelli nel raggio.
- Scelta fra i candidati come `camu.random` (modalità first / random / urn; verificare quale usa SKataRT, presumibilmente urn o random).
- `NavigationQuantize` {Off, 1/128 … 1/1} (default **Off**): quantizza al tempo il ritmo dei trigger in navigazione.
- **R** (Navigation): reset ai default.

### 2.5 Modalità di controllo (`ControlMode`, default **XY Control**)
- **XY Control**: il target è il punto `NavigationX`, `NavigationY` (−1…+1, default 0) nella vista Play; si muove col mouse nella mappa o via automazione/MIDI. Gli assi scelgono il descrittore: `NavigationDescrX` (default **Pitch**), `NavigationDescrY` (default **Loudness**), `NavigationDescrSize` (default **Periodicity**), `NavigationDescrColor` (default **Brightness**): elenco completo dei descrittori in §2.3; Size e Color aggiungono *off*. Tooltip corretti: X sceglie la posizione X, Size la dimensione dei punti (i testi originali sono sbagliati, §8.1). Il cerchio arancione mostra il raggio.
- **Live Audio**: il target sono i descrittori dell'audio in ingresso (grani scelti per somiglianza).
  - `InputGain` −70…+30 dB (default 0); `InputMode` {L, R, LR} (default **L**); meter d'ingresso.
  - Analisi live: `LiveWinSize` 5–1000 ms (default **40**), `LiveHopSize` 5–1000 ms (default **20**), `LivePeriodicityThresh` 0–1 (default **0.68**), mediana a 3 frame (nella patch solo per il display, vedi §3.4).
  - `LiveDownsampling` {None, 2x, **4x**, 8x} (default 4x) → messaggio `descr.downsampling` (esponente 0–3) a `pipo~ descr`: il segnale viene sottocampionato di 2, 4 o 8 volte **prima del calcolo YIN** del pitch e della periodicità. Serve a ridurre il carico della CPU, ma abbassa la frequenza massima rilevabile (a 48 kHz con 4x il limite teorico è 6 kHz, ampiamente sopra la fascia utile del pitch) e la risoluzione. **In SKataRT non è visibile nell'interfaccia.** Implementalo identico (filtro anti-aliasing + decimazione prima di YIN), default 4x, nascosto o in un menu avanzato. Verifica anche quale downsampling usa l'analisi del **corpus**, dove l'attributo non è impostato esplicitamente e vale il default di `pipo descr`: i due valori devono coincidere con l'originale, altrimenti pitch e periodicità del corpus e dell'ingresso live non sono confrontabili. **Descriptor Analysis** (`LiveAnalysisActive`, default on) attiva la mappatura. Il display mostra in tempo reale Pitch (nota), Periodicity, Loudness (dB), Brightness (Hz).
  - Pesi `LivePitchWeight`, `LivePeriodicityWeight`, `LiveLoudnessWeight`, `LiveBrightnessWeight` 0–1 (default 0.5). **Audio Type** (`LiveAudioType`, default **Harmonic**) è un preset dei pesi: **Melodic 1/1/0/0, Harmonic 0.5/0.5/0.5/0.5, Rhythmic 0/0/1/1** (ordine Pitch/Periodicity/Loudness/Brightness).
  - **Calibrate** (`LiveCalibrate`): registra qualche secondo di input rappresentativo (buffer ~10 s, 50 Hz, 7 colonne) per adattare la mappatura alla gamma dei suoni in ingresso; si attiva, si aspetta, si disattiva. **R** accanto rimuove la calibrazione.

### 2.6 Trigger (`TrigMode`, default **Fence**)
Dai testi d'aiuto:
- **Fence**: suona un grano ogni volta che ne viene selezionato uno diverso.
- **Bow**: suona il grano corrente a ogni nuovo dato XY o audio in ingresso.
- **Beat**: suona grani regolarmente, alla velocità di *Period* o *Sync*.
- **BeatMove**: regolarmente, ma solo quando il grano cambia.
- **Loop**: ripete in loop il grano corrente.
- **LoopMove**: loop che cambia quando cambia il grano.

Parametri:
- `TrigBeatPeriod` 5–5000 ms (default **125**) e `TrigBeatPeriodVar` 0–100 % (variazione casuale). **Q** (`TrigBeatQuantize`) quantizza il periodo al tempo dell'host.
- `PeriodMode` {Period, Sync}: in Beat/BeatMove sceglie fra periodo assoluto in ms e valore ritmico sincronizzato al trasporto; `SyncPeriod` {128n … 1nd} (default **16n**). **Period, Sync e Var sono attivi solo in Beat e BeatMove**: negli altri modi vanno mostrati disattivati.
- **Chance** (`TriggerProbability`) 0–100 % (default 100): probabilità che il grano venga effettivamente suonato. In 1.8.1 è implementata **per voce e per trigger** (sottopatch `trigger-chance` di `Skat.ConcatVoice~`): a ogni trigger si estrae un intero casuale fra 0 e 10000; se è ≥ Chance × 100 la voce viene messa in mute per quel grano. Il trigger avviene comunque, quindi il ritmo e l'avanzamento non cambiano: il grano semplicemente non si sente. Il mute risultante è l'OR fra questo e il mute della voce nel Corpus Editor.

### 2.7 Grano: inviluppo e riproduzione
- `ReverseProbability` 0–100 % (default 0): probabilità di suonare il grano al contrario.
- **Duration**: `EnvDuration` 5–5000 ms (default **250**) in modalità **Abs**, oppure `EnvDurationRelative` 1–200 % della segmentazione in modalità **Rel** (`EnvDurationMode`). `EnvDurationVar` 0–100 %.
- `EnvAttack` 1–5000 ms (default **50**), `EnvRelease` 1–5000 ms (default **500**). **L** (`EnvLink`) collega attack e release.
- Curve `EnvAttackCurve` e `EnvReleaseCurve` −1…+1 (default **1**; −1 lenta, 0 lineare, 1 veloce), usate dalla forma esponenziale.
- **Q** (`EnvQuantize`) quantizza attack e release al tempo dell'host. **R** (`EnvReset`) per il reset.
- **Regola quando Attack + Release superano la durata del grano** (con i default di SKataRT succede: 50 + 500 ms contro 250 ms): attack e release si riducono **in proporzione** fino a riempire esattamente la durata, senza sustain, mantenendo il loro rapporto; la durata non cambia mai. Prima di fissare la regola, verifica in SKataRT (render di un grano con questi valori, misura dell'inviluppo) e, se l'originale si comporta diversamente, segui l'originale e segnalalo.
- `EnvShape` (default **trapezoid**), dal più morbido al più secco: **sine** (Hann positivo), **cosine** (equal-loudness per segnali non correlati), **trapezoid** (ampiezza lineare), **exponential** (curva regolabile). Il visualizzatore mostra il primo secondo dell'inviluppo reale.
- Motore: polifonia come `mubu.concat~` (16), con `positionvar 3` e microtiming off. Verificare il significato esatto di `@varmetro` e `@positionvar`.

### 2.8 Effetti per grano
- **Filter** (`FiltActive`, default off). **Sei tipi** (`FiltType`) {Lowcut, Lowshelf, **Bell**, Notch, Highshelf, Highcut} (default Bell), implementati come biquad: passa-alto, shelving basso, peaking, notch, shelving alto, passa-basso. Misura la risposta di ciascun tipo in SKataRT (rumore bianco, grano fisso) per tarare pendenze e Q. `FiltFreq` 20–20000 Hz (default **1000**), `FiltQ` 0.1–10 (default **1**), `FGain` (`FiltGain`) −12…+12 dB, variazioni `FiltFreqVar` e `FiltQVar` 0–100 % per grano. **R** per il reset.
- **Transp** −24…+24 semitoni, **quantizzata a 1/8 di semitono** (con Shift o frecce per la regolazione fine), `TranspVar` 0–100 %.
- **Gain** −70…+30 dB (default 0), `GainVar` 0–100 %.
- **R** (`TranspGainReset`) resetta Transp e Gain.

### 2.9 Uscita e spazializzazione
- **Direct** (`OutputDirectEnable` + `OutputDirect` −70…+30 dB): fa passare il suono d'ingresso all'uscita.
- **Pan** (`OutputPan` −1…+1): azimut di ciascuna delle 8 voci del corpus. **Width** (`OutputWidth` 0–100, default **90**; in Live l'unità è "°"): larghezza dell'immagine stereo di ogni voce. **Da misurare** (§7.4): a quale azimut corrisponde Pan = ±1 (±90°? ±180°?) e se Width è in gradi (0–100°) o in percentuale di un angolo massimo. Una volta misurato, l'interfaccia mostra i valori in **gradi**. **Spread** (`OutputSpread` 0–100 %, default 0): dispersione del pan di ogni voce. Ognuno ha la sua variazione (`OutputPanVar`, `OutputWidthVar`, `OutputSpreadVar`).
- **VarRate** (`OutputVarRate` 30–5000 ms, default **125**): velocità delle variazioni di Pan, Width e Spread; `OutputVarRateVar`; **Q** cerca il valore ritmico più vicino (1/4, 1/8, 1/16…).
- **Smooth** (`OutputSmooth`): leviga le variazioni di Pan, Width e Spread.
- **Mode (`OutputMode`) è rimosso** (decisione): in SKataRT sceglieva l'ordine dei canali (Pairwise per coppie stereo, Circular in cerchio), ma ora posizioni e ordine dei canali vengono dalla variante di layout scelta nello Speaker Setup.
- **Panning (decisione: VBAP 2D con spread omni)**, l'equivalente più vicino a `spat5.pan~`:
  - ogni voce stereo genera due sorgenti, a Pan − Width e Pan + Width (Width come semi-apertura; mappatura letta nella patch, §3.5);
  - ogni sorgente è panoramizzata con **VBAP 2D** fra le due casse adiacenti del layout, con guadagni a potenza costante;
  - **Spread** miscela una parte del segnale della sorgente in modo uniforme su tutte le casse (come `/source/i/spread/omni`), mantenendo costante la potenza totale; Spread = 0 è una sorgente puntiforme, Spread = 100 % è completamente omni;
  - in Stereo il VBAP si riduce a un pan a potenza costante fra le due casse a ±30°.

  La mappatura di Pan e Width verso gli angoli va misurata (§7.4).
- **Scatter: posizione pseudo-casuale per grano** (funzione nuova, non presente in SKataRT). All'avvio di ogni grano si estrae una posizione nel piano intorno a un punto centrale; il grano la mantiene per tutta la sua durata.
  - Punto centrale: direzione = **Pan**, distanza dal centro della sala = **Distance** (0–100 %: 0 = centro, 100 % = sul cerchio delle casse).
  - **Scatter** (0–100 % del raggio del cerchio delle casse): raggio dell'area intorno al punto centrale in cui cadono i grani. 0 = tutti i grani nel punto centrale (comportamento di SKataRT).
  - **Distribuzione**: *uniforme* (i grani riempiono il cerchio) o *gaussiana* (si addensano verso il centro, con Scatter come deviazione standard ×2).
  - Conversione per il panner: l'angolo della posizione dà l'azimut VBAP; la distanza dal centro della sala d determina lo spread omni del grano, aggiunto allo Spread globale: spread_grano = max(Spread, 1 − d). In questo modo un grano vicino al centro si sente da tutte le casse.
  - Il generatore casuale è seminabile (**Seed**, con opzione *fisso* per avere sequenze ripetibili nei render).
  - Scatter si somma alle variazioni lente di SKataRT (PanVar, WidthVar, SpreadVar a VarRate), che restano invariate. Con Scatter = 0 e Distance = 100 % il plugin si comporta esattamente come SKataRT.
  - Interfaccia: nella sezione Output, dopo VarRate, tre controlli: knob **Distance**, knob **Scatter**, menu **Uniform/Gauss**. In Speaker Setup, nella vista dall'alto, mostra in trasparenza il punto centrale e il cerchio di Scatter.
- **R** (`OutputReset`).

### 2.10 Envelope follower (indipendente dalla modalità di controllo)
`EnvelopeFollow` on/off applica all'uscita il livello dell'audio in ingresso. `EnvFollowSharpness` −1…+1 (valori bassi comprimono la curva di guadagno, valori alti rendono più rapidi attack e release), `EnvFollowGate` −99…0 dB, `EnvFollowAttack` 0.5–5000 ms (default **1**), `EnvFollowRelease` 5–5000 ms (default **50**), meter **Out**.

## 3. Parametri dell'host

Tutti i parametri sopra diventano parametri automatizzabili (`AudioProcessorValueTreeState`) con gli stessi intervalli, unità e default. Mantieni gli stessi nomi (es. `TrigMode`, `EnvDuration`) per mappare facilmente gli snapshot di SKataRT. Per le curve non lineari usa lo stesso esponente dei parametri Live (`parameter_exponent`: 3.333 per i tempi 5–5000 ms, 3.0 per Attack e Release, 4.333 per FiltFreq, 3.45 per FiltQ). Il controllo XY va esposto come parametri `NavigationX` e `NavigationY`, utilizzabili anche via MIDI learn.

### 3.1 Decisioni della Milestone 1 (2026-12-20)
- ID dei parametri = nomi Live dell'Appendice A; elenco completo in `core/src/Parameters.cpp` (`cs-cli params --csv` lo esporta).
- Dove l'Appendice A riporta intervalli illeggibili ("One / Two / Three…") valgono i valori del §2: `InputGain` −70…+30 dB (0), `FiltFreq` 20–20000 Hz (1000), `FiltQ` 0.1–10 (**default 1**, non "Two"), `FiltGain` −12…+12 dB (0), `Gain` −70…+30 dB (0), `GainVar` 0–100 % (0), `Transp` −24…+24 st (0), `TranspVar` 0–100 % (0).
- Parametri per voce: `VoiceGain0..7` −70…+30 dB, `VoiceTransp0..7` −24…+24 st, `VoicePan0..7` −1…+1 (C = 0), più `VoiceActive0..7` e `VoiceSolo0..7`. Intervalli **provvisori**, da misurare nel device.
- `OnsetMedianFilterSize`: massimo provvisorio 100 (il device non lo indica).
- I pulsanti Arm/Trigger e i reset (Clear, Analyze, Abort, R, Q, Store, Zoom, Select Last, Read/Write…) sono comandi dell'interfaccia, non parametri automatizzabili. Esclusi dall'APVTS anche `CorpusWindow`, `OpenEditor`, `OutputRouting`, `OutputMode`, `OutputChannels` (§6), il meter `EnvFollowerOutenv` e i dati `Voice*Dict` / calibrazione, che vanno nello stato.
- Parametri nuovi: `SpeakerLayout` (Stereo, 4.0, 8.0 centro frontale, 8.0 coppia frontale a coppie, 8.0 coppia frontale circolare, 7.0 + Cb; non automatizzabile), `OutputDistance` 0–100 % (100), `OutputScatter` 0–100 % (0), `OutputScatterDistribution` {Uniform, Gauss}, `ScatterSeed` 0–65535 (non automatizzabile), `ScatterSeedFixed`.
- Menu dei descrittori: Pitch, Periodicity, Loudness, Brightness, Duration (ordine di SKataRT), poi Energy, AC1, Spread, poi i descrittori CataRT e di posizione; Size e Color aggiungono *off* in fondo.
- Angoli proposti per 7.0 + Cb (da confermare): L/R ±30°, C 0°, Lss/Rss ±90°, Lrs/Rrs ±150°, Cb 180°. L'ottagono con coppia frontale in ordine circolare parte da −22.5° e gira in senso orario.

### 3.2 Decisioni e letture della Milestone 2 (2026-12-20)
Lette nelle patch estratte da `SKataRT.amxd` (1.8.1) e `cataRT-app-1.7.mxf`:
- **Chop**: `ChopQuantize` non agisce durante l'analisi: quando cambia, imposta `ChopSegmentDuration` alla durata della nota in ms al tempo corrente (`translate notevalues ms`). `ChopOffsetThreshold` → `chop.offset` (inizio del primo segmento). `ChopSegmentDuration` = 0 → un solo segmento dall'offset alla fine.
- **None**: `chop.size 0` con hop **1024** (un segmento per file).
- **Gate**: `@descr.unit samples`, `@gate.numcols 1`, colonna 4 (Loudness). Isteresi: si apre sopra `GateOnsetThreshold`, si richiude sotto `GateOffsetThreshold`.
- **Onset**: `@prepad 0`, `@onseg.numcols 1`, colonna 4; nel patch `onseg.offthresh` vale −100 ma il parametro Live (−70) lo sovrascrive all'avvio. `OnsetDetectionCalculationMode` → `onseg.odfmode`. `OnsetPreset` è collegato a un oggetto `preset` **vuoto** (confermato): i valori vanno misurati in M3.
- **Media per segmento** (`@<seg>.mean 1 @<seg>.stddev 0 @<seg>.duration 1`) su tutte le colonne; le colonne del corpus restano `Duration FrequencyMean EnergyMean PeriodicityMean AC1Mean LoudnessMean CentroidMean SpreadMean`.
- **JSON per voce** (`Skat.MubuToDict.js`): chiavi `"<buffer da 1>"` con `filepath`, `filename` e `"<segmento da 0>": [active, level, transp, …dati della riga del track descr]`. Il plugin scrive lo stesso schema (dati = `startMs` + le 8 colonne) più un blocco `"cs"` con fine dei segmenti, impostazioni di segmentazione e i 16 descrittori. Legge anche un dict senza blocco `"cs"` (ricalcola i descrittori).
- **CataRT** (`compute_desc.maxpat`, "Descriptor calculations by Julien Bloit"): FFT 2048 con finestra di Hamming; HFE 5000–10000 Hz e MFE 50–1000 Hz come energie assolute; HFC e Flatness sulle ampiezze |X_k|; Flatness fra i bin 35 e 200; Energy = Σx²/N; Loudness CataRT = max(−200, 10·log10 Energy); NoteNumber dal pitch YIN (formula di `ftom`). Il prompt chiedeva "energia relativa", HFC sulle potenze e flatness 0–1: **si segue CataRT**, perché questi descrittori si tarano contro CataRT.

Impostazioni FFT dell'analisi modificabili (richiesta di Davide, 2026-12-21; estensione rispetto a SKataRT, dove finestra e hop sono fissi):
- Nuovi parametri non automatizzabili nel gruppo Analyze: `AnalyzeWinSize` {512, 1024, **2048**, 4096, 8192}, `AnalyzeHopSize` {32, 64, **128**, 256, 512, 1024}, `AnalyzeHopSizeNone` {128 … 2048, default **1024**}, `AnalyzeFftSize` {**Auto** (= finestra), 512 … 16384}. I default sono quelli di SKataRT: per suonare come l'originale vanno lasciati così. Valgono dalla prima analisi successiva; le impostazioni usate si salvano nel JSON di ogni voce (`cs.analysis`) e una rianalisi le riusa.
- Nell'API (`AnalysisSettings`) e nella CLI (`--win --hop --hop-none --fft --minfreq --downsampling --yin-threshold --mfe --hfe --flatness`, oppure `--set AnalyzeWinSize=1024`) sono modificabili anche YIN (downsampling, soglia, frequenza minima) e le bande dei descrittori CataRT.
- `frameTimeAtCentre` (CLI `--frame-time start|centre`): **default start**, invariato fino alla taratura (M3). Misura sul WAV di prova (8 note, Onset): con frame datati all'inizio della finestra gli onset anticipano di ~46 ms, con frame datati al centro di ~23 ms; l'anticipo non sparisce, perché l'onset scatta appena la finestra tocca l'attacco. La convenzione giusta (e un'eventuale compensazione) si decidono misurando SKataRT.

Estensioni della segmentazione e delle medie (richieste di Davide, 2026-12-21; letteratura: Böck & Widmer 2013 per la funzione di rilevamento a finestra corta, Auger & Flandrin 1995 per l'affinamento temporale). Per Onset e Gate, **attive di default** per decisione di Davide ("usiamo 1 e 2 per la segmentazione"); per tornare a SKataRT: `OnsetDetectionWindow`/`GateDetectionWindow` = Standard, `OnsetRefinement`/`GateRefinement` = Off, `SegmentPreRoll` = 0, `UnitDescriptorStat` = Mean.
1. **Finestra di rilevamento corta**: `OnsetDetectionWindow`, `GateDetectionWindow` {Standard, 256, **512**, 1024}. Gli onset si cercano su una Loudness separata a finestra corta (hop = finestra/8; la memoria della mediana resta la stessa in ms), mentre i descrittori restano a 2048/128. Anticipo: da ~46 ms a ~11 ms. La funzione resta la Loudness con soglie in dB, per non cambiare il significato dei parametri di SKataRT; spectral flux/SuperFlux non è stato implementato per lo stesso motivo.
2. **Affinamento nel dominio del tempo**: `OnsetRefinement`, `GateRefinement` (default **On**). Dentro la finestra l'istante diventa il primo punto in cui l'inviluppo d'energia (finestra 64, passo 16 campioni) supera di `OnsetOnsetThreshold` dB (Gate: 6 dB) il 10° percentile dell'inviluppo in [t − finestra, t + finestra]. Al posto della riassegnazione di fase di Auger-Flandrin, che richiederebbe una STFT con derivata della fase e non è stabile sugli attacchi rumorosi.
3. **Pre-roll** `SegmentPreRoll` 0–20 ms (default **3**): anticipo sull'istante affinato, perché l'attacco non venga tagliato; vale solo con l'affinamento attivo.
Misura sul WAV sintetico (8 note, errore = istante rilevato − attacco vero, media su 8 note): attacco secco SKataRT −45,2 ms, finestra corta −11,1 ms, affinamento −1,3 ms, entrambe −1,3 ms; attacchi morbidi di 10/30/80 ms: −42,7/−41,2/−40,5 ms con SKataRT, −1,1/−1,1/−1,0 ms con entrambe (con il pre-roll di 3 ms l'errore è circa −4 ms). Gli attacchi reali (strumenti, voce) e la scelta dei default vanno confermati in M3 sul corpus di prova.
4. **Media per grano robusta** `UnitDescriptorStat` {Mean, **Robust**} (**default Robust** per decisione di Davide, 2026-12-21; Mean = `chop.mean` di SKataRT, media semplice di tutti i frame, compresi silenzio e code rumorose). Robust: scarta i frame a più di 30 dB sotto il massimo del grano; Pitch = mediana dei frame periodici (periodicità ≥ soglia YIN), NoteNumber da quel valore; Loudness = energia media del grano in dB; Periodicity = media dei frame tenuti; Centroid, Spread, AC1 e descrittori CataRT = medie pesate con l'energia dei frame. Misura (8 note decrescenti senza silenzio fra l'una e l'altra): errore di pitch medio 0,88 st (max 2,1) con media semplice e segmentazione SKataRT, **1,36 st (max 3,0) con media semplice e la nuova segmentazione** (i grani contengono più coda rumorosa), 0,02 st (max 0,05) con Robust in entrambi i casi. Per tornare a SKataRT: `UnitDescriptorStat` = Mean.

Scelte di Claude (provvisorie, da misurare in M3 contro `mubu.process`):
- Ingresso dell'analisi: **mix mono** (media dei canali).
- Frame: uno ogni hop a partire da 0, finestra di 2048 campioni con zeri oltre la fine del file; **istante del frame = inizio della finestra**. Con questa convenzione gli onset cadono fino a una finestra (46 ms) prima dell'attacco: in M3 si verifica se `pipo` data i frame all'inizio o al centro.
- Un frame appartiene al segmento se il suo istante cade in [inizio, fine); segmento più corto di un hop → il frame che contiene l'inizio.
- Energy = Σx²/N; Loudness = 10·log10(Energy) dB con minimo −120 dB.
- YIN: downsampling per media (come `gbr.resample downmean` di CataRT) di **4×** nel corpus, soglia di periodicità **0.68** (CMNDF < 0.32), primo minimo sotto soglia altrimenti minimo globale, interpolazione parabolica; per i frame senza pitch valido la frequenza resta la stima migliore (non 0). In SKataRT il corpus non imposta `descr.downsampling` né `descr.threshold`: valgono i default di `pipo descr`, da misurare.
- Centroid e Spread sullo spettro d'ampiezza (finestra di Hann, FFT 2048), in Hz. AC1 = r(1)/r(0) sul frame senza finestra.
- Gate e Onset: decisioni frame per frame su Loudness; Onset confronta l'ODF con la mediana dei `OnsetMedianFilterSize` frame **precedenti**; `OnsetMaximumSegmentDuration` e `GateMaximumSegmentDuration` chiudono il segmento e ne aprono subito uno nuovo; la durata minima scarta i segmenti più corti. ODF con una sola colonna: Mean = valore, Square = quadrato, RMS = valore assoluto.
- Ricampionamento: sinc con finestra di Kaiser (32 attraversamenti, β = 9), alla frequenza dell'host; al cambio di frequenza i file si ricaricano conservando segmenti e descrittori.
- Stato dell'host: per ogni voce il JSON della voce nel nodo `Corpus`; all'apertura del progetto i file si ricaricano dai percorsi (se un file manca la voce resta vuota e l'errore si segnala).

Da verificare in Max (M3): valori dei tre `OnsetPreset`; frequenza a cui `@resamplefiles 1` ricampiona i file (quella di Max/Live?); default di `descr.downsampling` e `descr.threshold`; istante dei frame; numero di frame a fine file; gestione dei file stereo; contenuto esatto della riga di `track 2 dump` scritta nel JSON.
### 3.3 Milestone 4: letture delle patch e scelte provvisorie (2026-12-21)
Le patch di SKataRT 1.8.1 sono incorporate come JSON in `SKataRT.amxd` (13 blob: patch principale, `camu.select`, `camu.random`, `camu.random.filter`, `camu.triggermode`, `camu.target`, `camu.cont`…). Lette solo per misurare; nessun codice IRCAM nel plugin.

Letto nelle patch (implementato così):
- **kNN**: in XY Control i pesi sono 1 sulle due colonne degli assi e 0 altrove; il target X/Y (−1…+1) è riportato fra minimo e massimo della colonna (`scale -1. 1. min max`). `NavigationRadius` 0–100 % diventa `radius` 0–4 (`scale 0. 100. 0. 4.`); il cerchio in vista Play è disegnato come radius × deviazione standard di ciascun asse, quindi la distanza è euclidea sulle colonne **normalizzate per deviazione standard**. `scaling minmax` riguarda solo il target in Live Audio dopo la calibrazione (Milestone 5).
- Menu → colonne del corpus: `zl lookup 1 3 5 6 0` (Pitch→FrequencyMean, Periodicity, Loudness, Brightness→CentroidMean, Duration).
- **camu.random**: strategia **urn** (`loadmess 2` sul menu first/random/urn). Nei modi periodici ogni tick fa una nuova scelta fra i candidati.
- **Trigger** (`camu.triggermode` + filtro di movimento di `camu.random.filter`): Bow = ripetizioni ammesse, un grano per ogni nuovo target; Fence = niente ripetizioni dello stesso grano e muto se il più vicino non è cambiato; Beat = metro con periodo assoluto; BeatMove = metro, niente ripetizioni, muto se non è arrivato un nuovo target dall'ultimo grano; Loop = periodo = durata del grano (`period 0 1`); LoopMove = come Loop con le regole di BeatMove. Il mute non ferma il periodo.
- **Chance**: `random 10001` ≥ Chance × 100 → grano muto (a 100 % resta 1 probabilità su 10001 di mute, come nell'originale). Mute finale = Chance OR movimento OR mute/solo della voce.
- **NavigationQuantize** è uno `speedlim` sul flusso del target (al massimo un nuovo target per valore ritmico), non una quantizzazione dei tick di Beat: Period/Sync e Navigation Quantize sono indipendenti. Questo risponde a §8.7 dalla patch; il render di conferma in SKataRT resta da fare.
- **Variazioni**: `TranspVar` → `resamplingvar` = Var % × 0.24 (100 % = ±24 st, non "% della trasposizione"); `GainVar` → `levelvar` = Var % × 0.3 (100 % = ±30 dB); `FiltFreqVar`, `FiltQVar`, `EnvDurationVar`, `TrigBeatPeriodVar` sono variazioni relative (0…1).
- `FiltType` → `filtermode` di mubu.concat~ con `zl lookup 0 2 8 3 6 9 1` (off, Lowcut, Lowshelf, Bell, Notch, Highshelf, Highcut).
- `EnvLink` collega i valori di Attack e Release nell'interfaccia (non è DSP): va nella Milestone 7.

Scelte provvisorie di Claude, da tarare (§7.2–7.3):
- Radius = Neighbors = 0 → un solo candidato, il più vicino (ipotesi di §8.6). Radius > 0 senza grani nel raggio → nessun trigger.
- Pesi applicati come Σ w·Δ² (in XY i pesi valgono 1, la differenza conta solo in Live Audio).
- Variazioni casuali uniformi in ±Var.
- `@positionvar 3`: inizio del grano spostato a caso di ±3 ms.
- Curva esponenziale (1 − e^(−k·x)) / (1 − e^(−k)) con k = 5 × curva; rilascio specchiato.
- Biquad del cookbook di R. Bristow-Johnson per i sei tipi; shelving con Q.
- Polifonia 16: se tutte le voci suonano si ruba la più vecchia, senza dissolvenza.
- Reverse: il grano legge all'indietro lo stesso tratto di sorgente che leggerebbe in avanti.
- **Da misurare con priorità**: `Transp` va a `resampling` senza conversione, mentre `maxresampling 2400` fa pensare a centesimi. Il plugin usa semitoni (come dice l'interfaccia); verificare in SKataRT che +12 suoni davvero un'ottava sopra.
- Uscita del motore: un bus stereo per voce del corpus; finché non c'è il VBAP (Milestone 6) il plugin li somma sui canali 1–2.

### 3.4 Letture e decisioni della Milestone 5 (2026-12-21)
Lette nelle sottopatch `LiveAudioWindow`, `p LiveAudioInput~`, `p EnvFollower`, `p calibrate`, `p scale` e `p Mode` di `SKataRT.amxd` (1.8.1):
- **Ingresso**: `InputGain` → `dbtoa` → `line~` con rampa di **50 ms**, applicato a L e R; `InputMode` L → L, R → R, **LR → (L + R) · 0.707107**. Il meter d'ingresso (`live.meter~`) è dopo guadagno e modo. Lo stesso segnale mono alimenta l'analisi live e l'envelope follower.
- **Analisi**: `pipo~ descr` è attivo solo se `ControlMode` = Live Audio **e** `LiveAnalysisActive` = on. `LiveWinSize` e `LiveHopSize` passano per `mstosamps~`; `LiveDownsampling` → `descr.downsampling` (indice 0–3); `LivePeriodicityThresh` → `descr.threshold`. Le 7 colonne sono Frequency, Energy, Periodicity, AC1, Loudness, Centroid, Spread.
- **`zl change`**: un frame identico al precedente non produce un nuovo target (conta per Bow: "nuovo dato audio").
- **Mediana a 3 frame: solo per il display.** Nella patch `pipo median @median.size 3` alimenta solo i numeri e il multislider (Pitch in nota MIDI, Periodicity, Loudness in dB, Brightness in Hz). Il target che va a `mubu.knn` è il frame **non filtrato**. Il §2.5 la elencava nell'analisi: si segue la patch.
- **Target e pesi verso il kNN**: target `0 f 0 p 0 l c 0` e `weights 0 wPitch 0 wPeriodicity 0 wLoudness wBrightness 0` sulle 8 colonne del corpus (Frequency in Hz, non in nota). Senza calibrazione la patch manda `scaling off` e il target in unità grezze; con la calibrazione `scaling minmax` e il target (x − min) / (max − min + 0.000001), senza limitarlo a 0–1. Quando Descriptor Analysis si spegne manda `scaling off` e `UpdateXYDescriptors`.
- **Audio Type**: umenu con `1 1 0 0`, `0.5 0.5 0.5 0.5`, `0 0 1 1` (confermati i valori del §2.5). `LiveWeightsReset` riporta i 4 pesi a 0.5; `LiveAnalysisReset` riporta finestra, hop, downsampling e soglia ai default.
- **Calibrate**: `mubu.record` dei frame **grezzi** (prima di `zl change`) in un track da 7 colonne `@samplerate 50 @maxsize 10s @ringtail 1` = buffer circolare degli ultimi **500 frame**; allo spegnimento `getmax, getmin` → min e max di Frequency, Periodicity, Loudness, Centroid nel dict `LiveAnalysisCalibration`, `LiveAnalysisIsCalibrated` = 1. **R**: Calibrate a 0 senza uscita, IsCalibrated 0, `scaling off`.
- **Envelope follower** (`p EnvFollower`): ingresso = live mono se `EnvelopeFollow` on, altrimenti 1 (`selector~`); `average~ 64 absolute`; gate `thresh~` con isteresi (si apre a `EnvFollowGate` dB, si chiude a Gate − 12 dB), levigato con `rampsmooth~` (salita 1 campione, discesa max(Release, 15 ms)); env = (media · gate^0.211)^e con e = 1 + 3·Sharpness per Sharpness > 0 e 1 / (1 − 3·Sharpness) per Sharpness ≤ 0 (`pow~` di Max: base nell'ingresso destro); uscita levigata con `rampsmooth~` (Attack in salita, Release in discesa). Il guadagno moltiplica l'**uscita del corpus** (`mc.*~` prima di OutputWindow), **non** il segnale Direct. Il meter Out è `snapshot~ 40` → `atodb` → arrotondato a 0.1 dB.

Scelte di Claude (provvisorie, da verificare in Max):
- YIN live con lo stesso downsampling per media del corpus (§3.2), così corpus e ingresso restano confrontabili; finestra e hop in campioni arrotondati (minimo 64 campioni); frame ogni hop sugli ultimi `LiveWinSize` ms, con finestra vuota a ogni attivazione.
- `rampsmooth~` replicato come rampa lineare ricalcolata a ogni nuovo valore d'ingresso.
- Calibrazione senza frame registrati (es. Calibrate in XY Control): la calibrazione precedente resta com'è; la patch probabilmente segna comunque "calibrato". Ogni Calibrate on riparte da un buffer vuoto.
- Audio Type applica i pesi solo quando cambia; all'apertura di un progetto valgono i pesi salvati.
- Il target live passa al motore dei grani con `GrainEngine::setLiveTarget` (thread M4); il guadagno dell'envelope follower con `applyEnvelopeFollower` sul bus del corpus (da collegare quando M4 e M6 sono uniti).

Da verificare in Max: se `mubu.record` con `record 1` svuota il track; comportamento di Calibrate senza frame; arrotondamento di `mstosamps~` per `descr.winsize`; valore di Loudness nel silenzio di `pipo descr` (la calibrazione salvata nel device mostra −240 dB, il plugin usa −120 dB come nel corpus); scaling di `mubu.knn` in XY Control dopo l'uscita da Live Audio.

### 3.5 Milestone 6: letture delle patch e scelte provvisorie (2026-12-21)
Lette in `SKataRT.amxd` (OutputWindow, `poly~ Skat.PanningVoice 9`, `p Metro`, `p Quantize`, `Skat.ConcatPan~`, `M4L.cross1~`). Implementate così in `core/spatial`:
- **Pan e Width (§8.3, dalla patch)**: azimut = Pan × 180° (±1 = dietro; il dial è "infinito", da +1 si passa a −1); le due sorgenti di ogni voce stanno a azimut − Width × 0.9° e azimut + Width × 0.9° (Width è la semi-apertura: default 90 → ±81°). Con 2 canali gli azimut sono limitati a ±90° (`p Clip`). Questo sostituisce "Pan ± Width/2" di §2.9. Resta da confermare con la misura §7.4.
- **Variazioni a VarRate**: un solo metro per tutte le voci; a ogni tick il periodo successivo è VarRate × (1 + v/2) se v ≤ 0 e VarRate × (1 + v) se v > 0, con v = r · VarRateVar · segno (fra metà e il doppio). Ogni voce estrae: offset di Pan = r · PanVar · 180° · segno (fold ±360°), offset di Width = r · WidthVar · 90° solo positivo (fold 0…90°), offset di Spread = r · SpreadVar · segno (fold ±180, poi limitato a 0…100). r = `random 1000` × 0.001, segno = `decide`. Var = 0 azzera subito l'offset.
- **Smooth**: l'offset raggiunge il nuovo valore con una rampa lunga quanto il periodo (`line` con tempo periodo × Smooth); senza Smooth salta.
- **Q di VarRate**: valore ritmico più vicino fra 128n…1n al tempo dell'host (`PanModulator::quantizeVarRateMs`, comando UI della M7).
- **Direct** passa per `spat5.pan~` come nona voce (18 ingressi = 8 voci stereo + Direct), con le stesse Pan/Width/Spread e variazioni proprie; guadagno con rampa di 50 ms.
- **VoicePan** (Corpus Editor) è `M4L.cross1~` prima del panner: L × cos φ, R × sin φ, φ = (VoicePan + 1)/2 · 90°, cioè −3 dB per canale al centro. Nella patch l'intervallo è −50…50 (stile Live); il parametro −1…+1 vi corrisponde ×50.
- **Layout di SKataRT** (`coll ---PairwiseSpeakers` / `---CircularSpeakers`): con 2 canali ±63° (Pairwise, default) o ±90° (Circular); 4 canali ±45°, ±135°; 8 canali ±22.5°… in ordine a coppie, oppure circolare da +22.5° in senso orario. Proposta in attesa di Davide: Stereo a ±63° e ottagono circolare da +22.5° come nell'originale (implementata in via provvisoria; la specifica diceva ±30° e −22.5°).
- Ignorati perché specifici di Live: `p TrackMixer~` (volume e solo della traccia di Live) e Output Routing.

Scelte provvisorie di Claude, da tarare su `spat5.pan~` (§7.4):
- VBAP 2D a potenza costante; spread omni miscelato in potenza, g_i = sqrt((1 − s)·g_i² + s/N), con s = Spread / 100.
- Arco fra casse adiacenti ≥ 180° (il retro dello Stereo): la sorgente va alla cassa più vicina. Con i default (casse ±63°, sorgenti ±81°) lo Stereo resta un passaggio pulito.
- Ogni grano è panoramizzato da solo (serve a Scatter). I guadagni si aggiornano a ogni blocco interno (≤ dimensione del blocco dell'host) con interpolazione lineare; SKataRT aggiorna `spat5.pan~` ogni 30 ms (`speedlim 30`).
- Scatter: lo spostamento del grano è estratto all'avvio e resta fisso; il punto centrale segue Pan (con le variazioni), così con Scatter 0 e Distance 100 % il grano segue la voce come in SKataRT. Distance e Scatter non toccano Direct. Seed fisso: il generatore riparte da Seed quando si attiva l'opzione, quando cambia Seed e a ogni avvio del trasporto.
- Bus: il plugin dichiara 8 canali discreti in uscita; il layout scelto scrive i primi 2, 4 o 8 e lascia muti gli altri (VST3 non permette al plugin di cambiare da solo il numero di canali). Da verificare in Reaper.
- Meter: picco per canale dall'ultima lettura della GUI.

Da misurare in SKataRT (§7.4): guadagni per cassa in Stereo, 4.0 e 8 canali al variare di Pan, Width, Spread (tipo di panning di `spat5.pan~`, comportamento fuori dall'arco delle casse, unità di spread/omni), conferma di Pan × 180° e Width × 0.9°.

### 3.5 Milestone 7: interfaccia, scelte provvisorie (2026-12-21)
Codice in `plugin/src/ui/` (LookAndFeel, controlli collegati all'APVTS, pannelli con le coordinate dell'artboard A) e `plugin/src/PluginEditor.*`. Prima parte (PR 7): finestra completa con vista Play e Speaker Setup. Seconda parte (PR 10): viste Analyze ed Edit, display Descriptor Analysis (§3.7).
- **Finestra**: contenuto fisso a 1520 × 652 con trasformazione di scala; menu "%" nella barra per 100/125/150 % e angolo trascinabile fino a 150 %. Scala e tooltip salvati nello stato (`uiScale`, `uiTooltips`, non sono parametri).
- **Font**: Inter 4.1 (SIL OFL) con le cifre tabulari applicate al font (`tnum` congelato, sottoinsieme latino), rinominato "Inter Tab", in `plugin/resources/fonts/`.
- **Barra del device**: il pallino arancione è solo un indicatore (il bypass è quello dell'host). Le tre icone sono: scala, aiuto (tooltip con i testi d'aiuto, corretti come in §8.1) e menu con "Reset all parameters" (lo Speaker Setup resta com'è).
- **Testo dei valori**: stile Live, tre cifre significative ("926 ms", "73.7 ms", "1.00 kHz", "1.25 s"), dB con un decimale, st con due, pan delle voci C/L/R. Doppio clic per scrivere il valore (accetta "1.2k", "1.5 s", "R50").
- **R**: riportano ai default i valori della sezione ma non gli interruttori on/off (Filter, Direct, Descriptor Analysis) né lo Speaker Setup. R dell'inviluppo comprende Reverse, che sta nello stesso pannello.
- **Q** (Period, Attack/Release, VarRate): valore ritmico più vicino al tempo dell'host, con la stessa regola di `PanModulator::quantizeVarRateMs`.
- **L** (`EnvLink`): solo interfaccia (§3.3); muovere Attack porta Release allo stesso valore e viceversa.
- **Vista Play**: posizione = colonna riportata fra minimo e massimo (inversa di `scale -1. 1. min max`); raggio del cerchio = Radius × 0.04 × deviazione standard di ciascun asse; Size da 2.5 a 14 px; Color con una scala blu → viola → verde → rosso presa dalla bozza (la colormap di `mubu.view` va confrontata in M8). Il trascinamento muove `NavigationX/Y` solo in XY Control; un anello bianco segna l'ultimo grano suonato.
- **Uscita**: Distance, Scatter e Uniform/Gauss (non disegnati nelle bozze) stanno fra VarRate e i meter, con la stessa cella dei knob di Output; Pan, Width, Spread e VarRate restano equidistanti. Il menu Speakers usa nomi brevi (Stereo, 4.0, 8.0 C, 8.0 L/R, 8.0 circ., 7.0+Cb).
- **Meter**: per canale dal panner; per voce (due barre L/R accanto al nome) dal picco dei grani di ciascuna voce; ingresso secondo L/R/LR. Scala −60…0 dB, caduta 20 dB/s.
- **Senza controllo** (come in SKataRT): `LiveDownsampling`, `ScatterSeed`, `ScatterSeedFixed`.

### 3.7 Milestone 7, parte 2: viste Analyze ed Edit (2026-12-21)
- **Analyze**: Sample, Folder e drag & drop importano nella voce selezionata (`AnalyzeImportSampleMode` Add/Replace) e la segmentano e analizzano subito con i parametri correnti ("Load & segment samples"). **Analyze** segmenta e analizza **tutto il corpus**, come dice il tooltip di SKataRT (`ChopAnalyze`: "all sounds in the corpus"). Read/Write usano il JSON della voce (§3.2).
- Layout: parametri di SKataRT nella colonna sinistra del riquadro, estensioni §3.2 (finestra di rilevamento, rifinitura, pre-roll, finestra/hop/FFT, statistica dei grani) nella colonna destra sotto "Extensions". R di Chop/Gate/Onset riporta ai default solo i parametri di SKataRT.
- `ChopQuantize`: cambiandolo, `ChopSegmentDuration` diventa la durata della nota al tempo dell'host (1/1 = 4 movimenti), come letto nella patch (§3.2).
- `OnsetPreset`: il menu c'è ma non cambia i parametri, perché il preset di SKataRT è vuoto e i valori vanno misurati (resta aperto, §8).
- **Edit**: la tabella mostra i grani della voce selezionata (ID = voce-indice). La selezione carica `EditBeg/End/Gain/Transp/Active`; **Store** li scrive nel grano (`Corpus::editUnit`): i confini sono limitati al file (almeno un campione) e, se cambiano, i descrittori del grano si ricalcolano. **Snap** (`EditSnapToZero`) sposta i confini al passaggio per lo zero più vicino entro 5 ms, al momento dello Store (scelta provvisoria: finestra di ricerca da confrontare con SKataRT).
- **Ascolto** (Play, Auto, Loop, Monitor): `synth::MonitorPlayer` suona la regione Begin…End con Gain e Transp della selezione più `EditMonitorGain`, sulle uscite 1-2 dopo il panner (fuori dalla spazializzazione), con rampe di 2 ms; Loop e Monitor valgono subito. `EditPlay` si spegne da solo a fine grano. L'ascolto parte dall'editor: senza editor aperto `EditPlay` non suona.
- **Select › Last grain** seleziona l'ultimo grano suonato dal motore e passa alla sua voce.
- **Live**: display Descriptor Analysis con nota (da Pitch), Periodicity, Loudness e Brightness, barre Pitch 50 Hz–2 kHz log, Loudness −60…0 dB, Brightness 0–8 kHz; meter Out dell'envelope follower −60…0 dB; R della calibrazione attivo.

### 3.6 Range degli assi X e Y (richiesta di Davide, 2026-12-21)
Funzione in più rispetto a SKataRT, chiesta da Davide per togliere a mano gli outlier.
- Di base gli assi si scalano da soli fra minimo e massimo del descrittore nel corpus analizzato (come `scale -1. 1. min max` di SKataRT), nella vista e nel kNN.
- Parametri nuovi `NavigationXRangeMin`, `NavigationXRangeMax`, `NavigationYRangeMin`, `NavigationYRangeMax`: 0–100 % del range del corpus del descrittore scelto, default 0 e 100. Sono in fondo alla tabella per non spostare l'ordine dei parametri esistenti.
- La vista Play mostra solo [min, max], che riempie il quadrato: grafico, cerchio del raggio e target si ridimensionano insieme.
- **Decisione di Davide**: i grani fuori range sono esclusi anche dal suono. Il kNN non li sceglie, in XY Control e in Live Audio, e il target X/Y −1…+1 copre solo il range scelto.
- Interfaccia: due barre lungo il bordo inferiore (X) e sinistro (Y) della vista Play. Si trascinano le maniglie o il tratto in mezzo, con il doppio clic si torna al range intero. Il pulsante R accanto a Color riporta anche i range ai default.

## 4. Interfaccia (seguire l'artboard A)

Finestra unica di circa 1520 × 652 px, stile Ableton Live scuro: barra del device con pallino di accensione, pannelli con bordo nero, knob ad arco arancione (blu per Duration, Width, Spread, Chance), riquadri di variazione sotto i knob, pulsanti piccoli circolari **R**, **Q**, **L**.

- **Colonna sinistra (Corpus Editor integrato)**: Sound Corpus con Clear; le 8 voci; Navigation (knob X e Y, Radius, Neighb., Quantize).
- **Centro**: tab **Play / Analyze / Edit** e vista **quadrata**, identica in XY e in Live Audio.
  - Play: menu X, Y, Size, Color; i punti hanno posizione, dimensione e colore dati dai descrittori scelti.
  - Analyze: voce selezionata, Clear, Sample File/Folder (Add o Replace), Corpus File (Read/Write), Segmentation Mode, parametri della modalità scelta, Analyze/Abort, Progress.
  - Edit: tabella dei grani della voce (ID, Sample, Active, Beg, End, Gain, Transp); Selection Store, Play, Auto, Loop, Snap (taglio sullo zero più vicino), Monitor dB; Begin, End, Gain, Transp del grano selezionato; forma d'onda con zoom reset; **Select Last grain** (seleziona l'ultimo grano suonato).
- **Colonna destra**, dall'alto:
  1. Control Mode, Env Follow, Trigger Mode;
  2. Live Audio (sempre visibile, attenuato in XY Control);
  3. Reverse, Duration, Attack, Release, curve exp., con il visualizzatore Envelope;
  4. Filter, Transp e Gain;
  5. Output: Speakers + **Setup…**, R; Direct; **Smooth a sinistra di Pan**; Pan, Width, Spread e VarRate equidistanti; Distance, Scatter e Uniform/Gauss; un meter per canale con il numero sotto.
- **Speaker Setup** (finestra modale, come in Panoramix):
  - layout **Stereo** (±30°), **4.0** (±45°, ±135°, ordine L R Ls Rs);
  - **8.0** con varianti: ottagono con centro frontale (0°, 45° … −45°, ordine circolare); ottagono con coppia frontale (±22.5°, ±67.5°, ±112.5°, ±157.5°), con ordine a coppie L/R oppure circolare; 7.0 più centro posteriore (L R C Lss Rss Lrs Rrs Cb);
  - tabella con x, y, z, azimut, elevazione, distanza e canale, più la vista dall'alto. Azimut 0° = fronte, valori positivi verso destra.

  Il numero di canali di uscita del plugin segue il layout scelto.

## 5. Bus e formato del plugin
- Plugin di tipo **effetto con ingresso audio** (stereo in) e uscita multicanale (2, 4 o 8 secondo il layout), più ingresso MIDI per l'automazione e il controllo XY. Verificare con Reaper che il routing multicanale funzioni (in Reaper l'instradamento si fa con la matrice di routing, quindi niente Audio To Track).
- Thread audio senza allocazioni né lock; analisi offline e caricamento file su thread di lavoro.

## 6. Adattamenti rispetto a SKataRT (gli unici ammessi)
- Rimossi: **Output Routing / Audio To Track** (specifici di Live; in Reaper c'è la matrice) e **Float** (la finestra del Corpus Editor è integrata).
- Il riferimento al tempo e al trasporto di Live diventa il tempo e il trasporto dell'host (`AudioPlayHead`).
- `OutputChannels` (2–16, anche dispari) è sostituito dai layout Stereo, 4.0 e 8.0 dello Speaker Setup, e **Mode** (Pairwise/Circular) è rimosso (l'ordine dei canali è nella variante di layout).
- Aggiunti i **descrittori di CataRT** (§2.3), la funzione **Scatter** (§2.9) e il **range degli assi X/Y** della vista Play (§3.6).

## 7. Taratura contro l'originale

Claude prende il controllo del Mac (computer use) per far girare Max e SKataRT e generare i riferimenti.

1. **Descrittori**: una patch Max fa passare la cartella di suoni di test per `mubu.process` con le stesse impostazioni ed esporta, per frame e per segmento, le 8 colonne e i marker. Il plugin, con la CLI, esporta gli stessi dati. Metriche per colonna: correlazione di Spearman, errore residuo dopo una regressione lineare, errore sulle medie per segmento. I segmenti devono coincidere (onset entro ±1 hop).
2. **Selezione**: stesse sequenze di target e stessi pesi → percentuale di indici scelti identici, con radius/neighbors fissi e scelta deterministica.
3. **Sintesi**: render con tutte le variazioni a 0, probabilità al 100 %, un grano fisso → null test e confronto spettrale per ciascuna forma d'inviluppo, filtro e trasposizione.
4. **Panning**: misura dei guadagni per altoparlante in funzione di Pan, Width e Spread.

Produci un report (CSV + grafici) a ogni iterazione. Le tolleranze si decidono insieme dopo la prima misura.

## 8. Incoerenze: decisioni e verifiche
1. **Testi d'aiuto errati** (`NavigationDescrX` dice "Y position", `NavigationDescrSize` dice "color"): il comportamento reale è corretto, sono sbagliati solo i testi. Nel plugin i tooltip vanno scritti giusti.
2. **Filtri**: sono **sei** (vedi §2.8); il testo d'aiuto originale, che ne elenca cinque, è incompleto.
3. **Unità di Pan e Width**: da misurare (§7.4), poi in interfaccia si mostrano in gradi.
4. **Periodicity**: si usa **YIN** (§2.3).
5. **Descrittori**: si calcolano ed espongono tutti, più quelli di CataRT (§2.3).
6. **Radius = 0 e Neighbors = 0** (entrambi default; ciascuno, a zero, rimanda all'altro). **Va verificato** così:
   - In Max, apri SKataRT in XY Control con un corpus di test noto (es. 3 file, Chop 250 ms) e attiva il `print knn-OUT` che esiste già in `camu.select` (oppure aggiungi un `print` all'uscita di `mubu.knn`).
   - Con il target fisso, prova le quattro combinazioni: (Radius 0, Neighbors 0), (0, 5), (10 %, 0), (10 %, 5). Per ciascuna registra quanti candidati restituisce `mubu.knn` e quale grano viene scelto, su 50 trigger.
   - Ipotesi da confermare: con (0, 0) viene restituito **un solo candidato, il più vicino** (k = 1). Se è così, implementa questo comportamento; altrimenti replica quello misurato.
   - Aggiungi un test unitario che fissi il comportamento delle quattro combinazioni.
7. **Più "quantize"**: si trovano in Navigation › Quantize; Trigger Mode › Q accanto a Period; Trigger Mode › Period/Sync con il menu dei valori ritmici; Envelope › Q accanto alle curve exp.; Output › Q accanto a VarRate; Analyze › Chop › Quantize. Verifica in SKataRT (Beat con Period 125 ms e Navigation Quantize 1/8 attivi insieme, render e misura degli istanti di trigger) quale valore prevale fra Navigation Quantize e Period/Sync, e implementa la stessa precedenza.
8. **Inviluppo più lungo del grano**: regola in §2.7.
9. **Mode (Pairwise/Circular)**: **rimosso**. L'ordine dei canali è definito dalla variante di layout nello Speaker Setup (§2.9).
10. **Width e Spread su più altoparlanti**: **VBAP 2D con spread omni** (§2.9). Va comunque tarato su `spat5.pan~` (§7.4) misurando i guadagni per cassa in Stereo, 4.0 e 8.0 al variare di Pan, Width e Spread.

## 9. Milestone
1. Scheletro JUCE (VST3), parametri, stato, build e caricamento in Reaper.
2. Corpus, importazione, segmentazione (None, Chop, Gate, Onset) e analisi dei descrittori + CLI di esportazione.
3. Taratura dei descrittori (§7.1).
4. kNN, navigazione e modalità XY; motore dei grani con trigger, inviluppi, filtro, transp e gain; taratura (§7.2–7.3).
5. Live Audio (analisi, pesi, preset, calibrazione) ed envelope follower.
6. Uscita multicanale (VBAP), Speaker Setup, meter e Scatter; taratura del panning (§7.4).
7. Interfaccia completa (artboard A) e viste Play, Analyze, Edit.
8. Test finali in Reaper, profilazione della CPU e report di confronto.

## Appendice A — Report delle funzionalità estratte da SKataRT 1.8.1

Nota: i parametri (nomi, intervalli, default, testi d'aiuto) sono identici fra la 1.7.1 e la 1.8.1; le differenze della 1.8.1 sono la Chance per voce (§2.6), il mute instradato alle singole voci e due correzioni nel Corpus Editor (informazioni sui file per indice di buffer, cursore del raggio in unità dei dati).

Generato automaticamente dal device (`SKataRT.amxd`, patch principale): nome del parametro Live, intervallo, unità, default e testo d'aiuto originale (in inglese, come nell'Info View di Live). È il riferimento per nomi, intervalli e default del plugin. Dove il testo d'aiuto è sbagliato è segnalato in §8.

### Corpus e voci

| Parametro | Intervallo / opzioni | Default | Funzione (testo d'aiuto) |
|---|---|---|---|
| `CorpusClear` | Arm / Trigger | Arm | Click to clear all sounds from corpus. |
| `CorpusView` | Play / Analyze / Edit | Play | Choose corpus views: -> /Play for XY view -> /Analyse for adding, segmenting, and analyzing sounds -> /Edit for segment editing |
| `CorpusVoiceSelection` | 1 / 2 / 3 / 4 / 5 / 6 / 7 / 8 | 1 | Choose which voice is selected for Analyze and Edit modes. |
| `CorpusVoicesReset` | Off / On | Off | Reset parameters to default values. |
| `CorpusWindow` | Off / On | On | Activate to switch to enable floating window mode (always on top). |
| `OpenEditor` | Arm / Trigger | Arm | Click here to open corpus browsing and editing window. In this window you can import and segment sound files into grains, and view and play grains with the mouse. |
| `Voice1Dict` | 0 … |  | — |
| `Voice2Dict` | 0 … |  | — |
| `Voice3Dict` | 0 … |  | — |
| `Voice4Dict` | 0 … |  | — |
| `Voice5Dict` | 0 … |  | — |
| `Voice6Dict` | 0 … |  | — |
| `Voice7Dict` | 0 … |  | — |
| `Voice8Dict` | 0 … |  | — |

### Analyze (importazione e segmentazione)

| Parametro | Intervallo / opzioni | Default | Funzione (testo d'aiuto) |
|---|---|---|---|
| `AnalyzeImportSampleMode` | Add / Replace | Add | Click to choose add mode: -> Add: next files or folders are added to the corpus, -> Replace next files or folders replace existing files. |
| `AnalyzeLoadFolder` | Arm / Trigger | Arm | Click to choose a folder to be added to the corpus. After adding, choose the segmentation mode and click on "Analyze" for timbral analysis. |
| `AnalyzeLoadSample` | Arm / Trigger | Arm | Click to choose an audio file to be added to the corpus. After adding, choose the segmentation mode and click on "Analyze" for timbral analysis. |
| `AnalyzeSelection` | None / Chop / Gate / Onset | Chop | Click to choose segmentation mode: *None:* import the sound file as a whole. *Chop:* cut sound file into equal-sized segments every given ms. *Gate:* cut sound file into segments separated by silence. *Onset:* cut sound file by onsets. |
| `AnalyzeVoiceClear` | Arm / Trigger | Arm | Cick to clear selected voice. |
| `AnalyzeVoiceReadWrite` | Read / Write | Read | -> Read: load a JSon corpus file into the selected voice. -> Write: write selected voice to JSon corpus file. |
| `ChopAbort` | Arm / Trigger | Arm | Press to abort analysis. |
| `ChopAnalyze` | Arm / Trigger | Arm | Press to segment and analyze all sounds in the corpus. |
| `ChopOffsetThreshold` | 0 … 1000 ms | 0 | Drag up/down to change start time of first segment. |
| `ChopQuantize` | 1/128 / 1/64 / 1/32 / 1/16 / 1/8 / 1/4 / 1/2 / 1/1 | 1/8 | Click to choose subdivision to quantize segment duration to current Live tempo. |
| `ChopReset` | Arm / Trigger | Arm | Reset parameters to defaults. |
| `ChopSegmentDuration` | 0 … 5000 ms | 250 | Drag up/down to change duration of segments for analysis. |
| `GateAbort` | Arm / Trigger | Arm | Press to abort analysis. |
| `GateAnalyze` | Arm / Trigger | Arm | Press to segment and analyze all sounds in the corpus. |
| `GateDurationThreshold` | 0 … 5000 ms | 0 | Drag up/down to change the minimum segment duration. Only segments longer than this threshold are kept. |
| `GateMaximumSegmentDuration` | 0 … 10000 ms | 0 | Drag up/down to change the maxmum size of a segment. The current segment will be ended at this time, and a new segment started. |
| `GateMinimumOnsetInterval` | 0 … 5000 ms | 50 | Drag up/down to change the minimum time necessary between two segment onsets. |
| `GateOffsetThreshold` | -70 … 30 dB | -40 | Drag up/down to change the level threshold to detect the end of a segment. |
| `GateOnsetThreshold` | -70 … 30 dB | -20 | Drag up/down to change the level threshold to detect the start of a segment. |
| `GateReset` | Arm / Trigger | Arm | Reset parameters to defaults. |
| `NoneAbort` | Arm / Trigger | Arm | Press to abort analysis. |
| `NoneAnalyze` | Arm / Trigger | Arm | Press to segment and analyze all sounds in the corpus. |
| `OnsetAbort` | Arm / Trigger | Arm | Press to abort analysis. |
| `OnsetAnalyze` | Arm / Trigger | Arm | Press to segment and analyze all sounds in the corpus. |
| `OnsetDetectionCalculationMode` | Mean / Square / RMS | Mean | — |
| `OnsetDurationThreshold` | 0 … 5000 ms | 0 | Drag up/down to change the minimum segment duration. Only segments longer than this threshold are kept. |
| `OnsetMarkStartOfBuffer` | Off / On | On | Activate to force a segment start at the beginning of the sound file. |
| `OnsetMaximumSegmentDuration` | 0 … 10000 ms | 10000 | Drag up/down to change the maxmum size of a segment. The current segment will be ended at this time, and a new segment started. |
| `OnsetMedianFilterSize` | 0 …  int | 5 | Drag up/down to change the number of frames to calculate the running median level for the Onset Threshold. |
| `OnsetMinimumOnsetInterval` | 0 … 5000 ms | 50 | Drag up/down to change the minimum time necessary between two segment onsets. |
| `OnsetOffsetThreshold` | -70 … 30 dB | -70 | Drag up/down to change the level threshold for detecting the end of a segment in dB (absolute). |
| `OnsetOnsetThreshold` | -70 … 30 dB | 5 | Drag up/down to change the level threshold for detecting an onset in dB relative to the median level of the last Filter Size frames. |
| `OnsetPreset` | Melodic / Harmonic / Rhythmic | Melodic | — |
| `OnsetReset` | Arm / Trigger | Arm | Reset parameters to defaults. |

### Edit

| Parametro | Intervallo / opzioni | Default | Funzione (testo d'aiuto) |
|---|---|---|---|
| `EditActive` | Off / On | On | Selects wether the selected sample is active in the corpus or not. When unactivated, the sample won't be searched by the audio browsing system. |
| `EditAutoPlay` | Off / On | On | Enables/disables the auto-playing of the sample being selected. |
| `EditBeg` | 0 … 1e+06 ms | 0 | Sets the start-position of the sample selection. |
| `EditEnd` | 0 … 1e+06 ms | 0 | Sets the end-position of the sample selection. |
| `EditGain` | -70 … 30 dB | 0 | Sets the gain (in deciBels) of the selected sample. |
| `EditLoop` | Off / On | Off | Enables/disables the playing of the selected sample as a loop. |
| `EditMonitorGain` | -70 … 30 dB | 0 | Sets the level (in decibels) of the monitoring of the selected sample. |
| `EditPlay` | Off / On | Off | Plays/stops the selected sample. |
| `EditSelectLast` | Arm / Trigger | Arm | Selects the last grain that was played so far. |
| `EditSnapToZero` | Off / On | Off | Forces selection to nearest 0-amplitude positions. |
| `EditStore` | Arm / Trigger | Arm | Stores changes of editing parameters's values. |
| `EditTransp` | -24 … 24 st | 0 | Sets the transposition (in semi-tones) of the selected sample. |
| `EditZoom` | Arm / Trigger | Arm | Resets the waveform zooming. |

### Navigation / vista Play

| Parametro | Intervallo / opzioni | Default | Funzione (testo d'aiuto) |
|---|---|---|---|
| `NavigationDescrColor` | Pitch / Periodicity / Loudness / Brightness / Duration / off | Brightness | Choose which timbral characteristic (audio descriptor) determines the displayed color of the sound grains. |
| `NavigationDescrReset` | Off / On | Off | Reset parameters to default values. |
| `NavigationDescrSize` | Pitch / Periodicity / Loudness / Brightness / Duration / off | Periodicity | Choose which timbral characteristic (audio descriptor) determines the displayed color of the sound grains. |
| `NavigationDescrX` | Pitch / Periodicity / Loudness / Brightness / Duration | Pitch | Choose which timbral characteristic (audio descriptor) determines the Y position of the sound grains. |
| `NavigationDescrY` | Pitch / Periodicity / Loudness / Brightness / Duration | Loudness | Choose which timbral characteristic (audio descriptor) determines the Y position of the sound grains. |
| `NavigationNeighbors` | 0 … 100 int | 0 | Drag up/down to set the number of nearest grains from which one will be randomly chosen. If zero, output all in radius. |
| `NavigationQuantize` | Off / 1/128 / 1/64 / 1/32 / 1/16 / 1/8 / 1/4 / 1/2 / 1/1 | Off | Choose rhythmic value to quantize the trigger rate of grains to. |
| `NavigationRadius` | 0 … 100 % | 0 | Drag up/down to set the radius for selection of nearest grains from which one will be randomly chosen. If zero, output the number of grains given by the Neighbours parameter. |
| `NavigationReset` | Off / On | Off | Reset parameters to default values. |
| `NavigationX` | -1 … 1 float | 0 | Drag up/down to change target X position in the corpus play window for selecting closest grains. |
| `NavigationY` | -1 … 1 float | 0 | Drag up/down to change target Y position in the corpus play window for selecting closest grains. |

### Control Mode e ingresso

| Parametro | Intervallo / opzioni | Default | Funzione (testo d'aiuto) |
|---|---|---|---|
| `ControlMode` | XY Control / Live Audio | XY Control | Choose between the two control modes XY Control and Live Audio: -> XY Control: grains are selected and triggered via MIDI messages or moving the mouse in the Corpus Editor window. -> Live Audio: grains are selected by similarity to incoming audio. |
| `InputGain` | One / Two / Three / Four / Five | One | Input level for /Live Audio/ control mode. |
| `InputMode` | L / R / LR | L | Select input channel for /Live Audio/ control mode. |

### Live Audio

| Parametro | Intervallo / opzioni | Default | Funzione (testo d'aiuto) |
|---|---|---|---|
| `LiveAnalysisActive` | Off / On | On | Switch mapping from live input audio to corpus on. |
| `LiveAnalysisCalibration` | 0 … |  | — |
| `LiveAnalysisCalibrationReset` | Arm / Trigger | Arm | Reset (remove) calibration. |
| `LiveAnalysisIsCalibrated` | off / on | off | — |
| `LiveAnalysisReset` | Arm / Trigger | Arm | Reset all parameters to default values. |
| `LiveAudioType` | Melodic / Harmonic / Rhythmic | Harmonic | Choose preset for descriptor weights. |
| `LiveBrightnessWeight` | 0 … 1 float | 0.5 | Importance of brightness in mapping from live input audio to corpus. |
| `LiveCalibrate` | Off / On | Off | Record a short duration of representative input audio to adapt the live audio control mapping to its range of sounds. |
| `LiveDownsampling` | None / 2x / 4x / 8x | 4x | — |
| `LiveHopSize` | 5 … 1000 int | 20 | Analysis window rate in milliseconds. |
| `LiveLoudnessWeight` | 0 … 1 float | 0.5 | Importance of loudness in mapping from live input audio to corpus. |
| `LivePeriodicityThresh` | 0 … 1 float | 0.68 | Threshold for periodicity between 0 and 1. |
| `LivePeriodicityWeight` | 0 … 1 float | 0.5 | Importance of periodicity in mapping from live input audio to corpus. |
| `LivePitchWeight` | 0 … 1 float | 0.5 | Importance of pitch in mapping from live input audio to corpus. |
| `LiveWeightsReset` | Arm / Trigger | Arm | Reset all parameters to default values. |
| `LiveWinSize` | 5 … 1000 int | 40 | Analysis window size in milliseconds. |

### Env Follow

| Parametro | Intervallo / opzioni | Default | Funzione (testo d'aiuto) |
|---|---|---|---|
| `EnvFollowAttack` | 0.5 … 5000 ms (esp. 3.33333) | 1 | Envelope follower attack time. |
| `EnvFollowGate` | -99 … 0 dB | -99 | Envelope follower gate level. |
| `EnvFollowRelease` | 5 … 5000 ms (esp. 3.33333) | 50 | Envelope follower release time. |
| `EnvFollowSharpness` | -1 … 1 float | 0 | Envelope follower curve sharpness. Lower values will compress the gain curve and create less amplitude modulation, higher values will make attack/release faster. |
| `EnvFollowerOutenv` | -99 … 12 dB |  | Envelope follower level display. |
| `EnvelopeFollow` | Off / On | Off | Switch on/off the envelope follower that applies the level from live input audio to the output audio, independent of the control mode. |

### Trigger

| Parametro | Intervallo / opzioni | Default | Funzione (testo d'aiuto) |
|---|---|---|---|
| `PeriodMode` | Period / Sync | Period | In Beat or BeatMove modes, switch between absolute trigger period in ms or trigger with a time value synchronous to Live's transport. |
| `ReverseProbability` | 0 … 100 % | 0 | Probability to play grain in reverse 0 – 100% |
| `SyncPeriod` | 128n / 64n / 32nt / 64nd / 32n / 16nt / 32nd / 16n / 8nt / 16nd / 8n / 4nt / 8nd / 4n / 2nt / 4nd / 2n / 1nt / 2nd / 1n / 1nd | 16n | Choose rhythmic value for the trigger rate of grains. |
| `TrigBeatPeriod` | 5 … 5000 ms (esp. 3.33333) | 125 | Trigger period for *Beat* or *BeatMove* modes. |
| `TrigBeatPeriodVar` | 0 … 100 % | 0 | Random variation of trigger period for *Beat* or *BeatMove* modes in percentage of period. |
| `TrigBeatQuantize` | Arm / Trigger | Arm | Quantize period to Live's current tempo. |
| `TrigMode` | Bow / Fence / Beat / BeatMove / Loop / LoopMove | Fence | The trigger mode determines how and when the currently selected grain is played: *Fence* plays a grain whenever a different one is selected. *Bow* triggers the current grain each time XY or audio input is received. *Beat* triggers grains regularly with a rate given by the /Period/ or /Sync/ parameter. *Beat Move* triggers regularly when the grain changes. *Loop* mode loops the current grain. *Loop Move* loops when the grain changes. |
| `TriggerProbability` | 0 … 100 % | 100 | Probability that grain is actually triggered 0 – 100% |

### Inviluppo del grano

| Parametro | Intervallo / opzioni | Default | Funzione (testo d'aiuto) |
|---|---|---|---|
| `EnvAttack` | 1 … 5000 ms (esp. 3) | 50 | Envelope attack time. |
| `EnvAttackCurve` | -1 … 1 float | 1 | Exponential envelope attack curve (-1 is slow, 0 is linear, 1 is fast). |
| `EnvDuration` | 5 … 5000 ms (esp. 3.33333) | 250 | Duration of played grain, either absolute in ms or relative in percent to the segmentation. |
| `EnvDurationMode` | Abs / Rel | Abs | Switch between absolute or relative (in percent of the segmentation) duration of played grain. |
| `EnvDurationRelative` | 1 … 200 % | 100 | Duration of played grain, either absolute in ms or relative in percent to the segmentation. |
| `EnvDurationVar` | 0 … 100 % | 0 | Random variation of duration of played grain, in percent of duration. |
| `EnvLink` | Off / On | Off | Link envelope attack and release time. |
| `EnvQuantize` | Arm / Trigger | Arm | Quantize envelope attack and release time to current Live tempo. |
| `EnvRelease` | 1 … 5000 ms (esp. 3) | 500 | Envelope release time. |
| `EnvReleaseCurve` | -1 … 1 float | 1 | Exponential envelope release curve (-1 is slow, 0 is linear, 1 is fast). |
| `EnvReset` | Arm / Trigger | Arm | Reset all parameters to default values. |
| `EnvShape` | sine / cosine / trapezoid / exponential | trapezoid | Envelope shape, from smooth to snappy: positive sine (hanning window), cosine shape (equal loudness for non-correlated signals), trapezoid (linear amplitude), exponential (with adjustable curve) |

### Filtro

| Parametro | Intervallo / opzioni | Default | Funzione (testo d'aiuto) |
|---|---|---|---|
| `FiltActive` | Off / On | Off | Per-grain filter on/off. |
| `FiltFreq` | One / Two / Three / Four / Five | 1000 | Per-grain filter frequency. |
| `FiltFreqVar` | 0 … 100 % | 0 | Per-grain filter frequency random variation in percent of frequency. |
| `FiltGain` | One / Two / Three / Four / Five | One | Per-grain filter gain. |
| `FiltQ` | One / Two / Three / Four / Five | Two | Per-grain filter resonance. |
| `FiltQVar` | 0 … 100 % | 0 | Per-grain filter resonance random variation in percent of resonance. |
| `FiltReset` | Arm / Trigger | Arm | Reset all parameters to default values. |
| `FiltType` | Lowcut / Lowshelf / Bell / Notch / Highshelf / Highcut | Bell | Per-grain filter type: -> highpass -> highshelf -> resonant -> bandstop -> lowpass |

### Transp e Gain

| Parametro | Intervallo / opzioni | Default | Funzione (testo d'aiuto) |
|---|---|---|---|
| `Gain` | One / Two / Three / Four / Five | One | Change the playback gain of grains. |
| `GainVar` | One / Two / Three / Four / Five | One | Grain gain random variation in percent of gain. |
| `Transp` | One / Two / Three / Four / Five | One | Grain transposition in semi-tones, quantized in eighth-halftone-steps (use Shift or cursor up/down for fine tuning). |
| `TranspGainReset` | Arm / Trigger | Arm | Reset all parameters to default values. |
| `TranspVar` | One / Two / Three / Four / Five | One | Grain transposition random variation in percent of transposition. |

### Output

| Parametro | Intervallo / opzioni | Default | Funzione (testo d'aiuto) |
|---|---|---|---|
| `OutputChannels` | 2 / 3 / 4 / 5 / 6 / 7 / 8 / 9 / 10 / 11 / 12 / 13 / 14 / 15 / 16 | 2 | Sets the number of output channels through which to play the audio synthesis. |
| `OutputDirect` | -70 … 30 dB | 0 | Sets the gain of the direct (input) sound when Direct switch is enabled. |
| `OutputDirectEnable` | Off / On | Off | When engaged, lets the input sound pass to the output of the device. |
| `OutputMode` | Pairwise / Circular | Pairwise | Toggles the panning mode. In Circular mode, speakers (i.e. outputs) are ordered so that they form a circle. In Pairwise mode, speakers are ordered by stereo pairs. Pairwise mode is generally more convenient within Live, as all output routings are handled by Live as stereo pairs. |
| `OutputPan` | -1 … 1 ° | 0 | Sets the azimuth (in degrees) of each of the 8 Corpus voices. |
| `OutputPanVar` | 0 … 100 % | 0 | Sets the amount of variation of the pan parameter. |
| `OutputReset` | Arm / Trigger | Arm | Reset all parameters to default values. |
| `OutputRouting` | Display / Hide | Display | Displays the Output Routing pane. Output Routing lets you route the multichannel audio output of the device as stereo pairs to any available stereo audio track and/or hardware dac. |
| `OutputSmooth` | Off / On | Off | Enables/disables smoothing of variations of Pan, Width & Spread parameters. |
| `OutputSpread` | 0 … 100 ° | 0 | Sets the amount of pan-spreading of each of the 8 corpus voices. |
| `OutputSpreadVar` | 0 … 100 % | 0 | Sets the amount of variation of the Spread parameter. |
| `OutputVarRate` | 30 … 5000 ms (esp. 3.33333) | 125 | Sets the rate (in milliseconds) of the variations of the Pan, Width & Spread parameters. |
| `OutputVarRateQuantize` | Arm / Trigger | Arm | Looks for the closest tempo-relative time value for VarRate (4th, 8th, 16th...). |
| `OutputVarRateVar` | 0 … 100 % | 0 | Sets the variation of the VarRate parameter. |
| `OutputWidth` | 0 … 100 ° | 90 | Sets the width (in degrees) of the stereo image of each of the 8 stereo Corpus voices. |
| `OutputWidthVar` | 0 … 100 % | 0 | Sets the amount of variation of the Width parameter. |

### Parametri per voce (Corpus Editor)

`VoiceGain`, `VoicePan`, `VoiceTransp` con indici da `[0]` a `[7]` (una terna per ciascuna delle 8 voci), presenti negli snapshot. Intervalli da misurare nel device: nelle finestre del Corpus Editor appaiono come guadagno in dB, trasposizione in semitoni e pan (C = centro).

### Catena interna (dalle patch)

- Analisi del corpus: `mubu.process … descr:<chop|gate|onseg>` con `@descr.winsize 2048 @descr.hopsize 128 @descr.minfreq 0 @descr.moments 2`; Onset: `@onseg.colindex 4 @onseg.threshold 5 @onseg.filtersize 5`; Gate: `@gate.colindex 4 @gate.threshold -20 @gate.offthresh -40`; Chop: `@chop.size 250` (oppure 0 con hop 1024 = file intero).
- Colonne del corpus: `Duration FrequencyMean EnergyMean PeriodicityMean AC1Mean LoudnessMean CentroidMean SpreadMean`.
- Selezione: `mubu.knn` con `scaling minmax|off` e `weights`; `camu.random` con strategie first, random, urn.
- Sintesi: `mubu.concat~ 16 … @positionvar 3 @varmetro 1 @autotrigger 1 @duplicatechannels 1 @microtiming 0`.
- Analisi live: `pipo~ descr @descr.moments 2` → `pipo median @median.size 3`; calibrazione in un buffer di 10 s a 50 Hz, 7 colonne.
- Spazializzazione: `spat5.pan~ @inputs 18 @outputs N @mc 1`; per sorgente `/source/i/az` e `/source/i/spread/omni`; azimut degli altoparlanti `/speakers/az` ricalcolati in base a Channels e Mode.
