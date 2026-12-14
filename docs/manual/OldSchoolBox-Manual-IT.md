---
title: "OldSchoolBox MKII"
subtitle: "Manuale di riferimento: groovebox procedurale Acid e Free Tekno a 8 canali"
version: "0.9.9"
author: "Fabrizio Salmi (fabrizio.salmi@gmail.com)"
date: "2026-12-14"
lang: it
toc_title: "Indice"
cover_image: "screenshot.png"
spec_strip: "8 voci | Doppio sampler A/B | 120 parametri automatizzabili | VST3 / AU (Osb0/Fblb) / Standalone | MIT"
---

# 1. Panoramica e flusso del segnale

## 1.1 Che cos'è OldSchoolBox MKII

OldSchoolBox MKII è una groovebox procedurale Acid e Free Tekno, multipiattaforma e in tempo reale, costruita su JUCE 8. Sei voci di batteria e due linee di basso 303 sono sintetizzate in tempo reale. Due bus sampler (`SAMPLER A` e `SAMPLER B`) aggiungono banchi interni e file WAV/AIFF personali. Un'unità `SpiralFx`, un pad X-Y `Chaosillator`, un banco di LFO sincronizzati al tempo e una catena master da sound system completano lo strumento.

Il manuale segue l'ordine in cui si incontra lo strumento: flusso del segnale (questo capitolo), primo avvio (capitolo 2), gli otto canali (capitolo 3), il sequencer (capitolo 4), i sampler (capitolo 5), il canale (capitolo 6), la catena master (capitolo 7), il MIDI (capitolo 8), preset ed export (capitolo 9), l'automazione host (capitolo 10) e le tabelle di riferimento (capitolo 11).

> Come leggere i numeri. Tabelle, intervalli dei parametri, formule ed etichette dei diagrammi sono generati dai sorgenti C++ da `scripts/generate_manuals.py`. Una formula riporta la costante esattamente come la usa il codice; l'ultima sezione del capitolo di riferimento elenca il file sorgente di ogni formula. Identificatori, etichette dell'interfaccia e id dei parametri sono in stile codice e non sono tradotti.

## 1.2 Specifiche tecniche

| Specifica | Valore |
|----|----------------|
| Versione | `v0.9.9 MKII` |
| Formati plugin | VST3, Audio Unit (`aumu Osb0 Fblb` su macOS), app Standalone |
| Architetture | macOS universal (`arm64` + `x86_64`), Windows (`x64` e `ARM64`, runtime MSVC statico), Linux (`x86_64` e `arm64`) |
| Bus di uscita | 1 bus stereo principale (`Main`) + 10 bus aux stereo opzionali (Kick, Snare, Hats, Tom, Perc1, Perc2, Bass1, Bass2, SamplerA, SamplerB) |
| Parametri | 120 parametri APVTS automatizzabili, smussati con costante di tempo di 10 ms |
| Sequencer | da 1 a 64 step per canale (poliritmi indipendenti); gli eventi sono divisi al campione esatto |
| Anti-click | rampe lineari di 5 ms su mute, solo, `TIGHT` e `MONO <120`; rampe di 10 ms sui kill dell'isolator e sul pad X-Y; costante di tempo di 12 ms su `KILL SUB` |
| Latenza | il lookahead del limiter di 1.5 ms più il ritardo di 33 campioni del suo rilevatore di true peak è comunicato all'host (99 campioni a 44.1 kHz, 105 a 48 kHz) |
| Tetto di uscita | configurabile da -3 a -0.3 dBTP (predefinito -0.3 dBTP) con input trim da -6 a +6 dB e bypass a latenza costante, vedi sezione 7.9 |
| Sicurezza real-time | nessuna allocazione heap dentro `processBlock`; atomici lock-free tra UI e audio |

## 1.3 Flusso del segnale

Il diagramma segue l'ordine del codice di elaborazione in `PluginProcessor.cpp`; il generatore verifica quell'ordine e si ferma se cambia. Ogni voce viene renderizzata, scalata da volume e pan, resa mono sotto il crossover, fatta passare nei due effetti insert e sommata al bus principale. Anche `PERC 1`, `PERC 2` e i due sampler alimentano il send di `SpiralFx`. Tutto ciò che segue la somma è la catena master, descritta nel capitolo 7.

![Figura 1. Flusso del segnale dalle voci all'uscita principale.](diagrams/signal-flow-it.svg)

*Figura 1. Flusso del segnale dalle voci all'uscita principale.*

- Le **uscite aux** sono prelevate dopo gli effetti insert e prima della somma: un DAW può registrare ogni voce con volume, pan e insert ma senza catena master.
- **Routing del Chaosillator.** Con target `MASTER` il pad X-Y sta dopo `TIGHT` come disegnato. Con qualunque altro target, il canale o gruppo scelto passa prima dal pad e rientra nel bus principale prima di `MASTER DRIVE`.
- **Ducking del kick.** Ogni colpo di kick attiva anche un inviluppo che abbassa il segnale wet di delay, riverbero e sampler (sezione 3.4).

---

# 2. Per iniziare

## 2.1 Installazione

### macOS (Apple Silicon and Intel)

1. Scarica `OldSchoolBox-v0.9.9-macOS-universal.dmg` (o `.zip`) da GitHub Releases.
2. Apri il DMG e trascina `OldSchoolBox.app` in `/Applications`.
3. Copia `Plugins/OldSchoolBox.vst3` in `~/Library/Audio/Plug-Ins/VST3/`.
4. Copia `Plugins/OldSchoolBox.component` in `~/Library/Audio/Plug-Ins/Components/`.
5. Riesegui la scansione dei plugin nel DAW. Per verificare l'Audio Unit da Terminale: `auval -v aumu Osb0 Fblb`.

Dalla v0.9.7 l'app, il VST3, l'AU e il DMG sono firmati con un Developer ID e notarizzati da Apple, con il ticket allegato, quindi Gatekeeper li apre senza bisogno di un controllo online.

### Windows (x64 and ARM64)

1. Estrai `OldSchoolBox-v0.9.9-Windows-x64.zip` (o lo zip `ARM64`). Il runtime MSVC è collegato staticamente: non serve alcun redistributable.
2. Avvia `OldSchoolBox.exe` per l'uso Standalone.
3. Copia `OldSchoolBox.vst3` in `C:\Program Files\Common Files\VST3\`.

### Linux (x86_64 and arm64)

1. Estrai `OldSchoolBox-v0.9.9-Linux-x86_64.tar.gz` (o l'archivio `arm64`).
2. Avvia `./OldSchoolBox` per l'uso Standalone.
3. Copia `OldSchoolBox.vst3` in `~/.vst3/`.

## 2.2 Primo avvio

OldSchoolBox si apre a 160 BPM con il Kick in solo, pronto per un soundcheck. Dentro un DAW tempo e trasporto seguono l'host (`AudioPlayHead`). Con host fermo, o in Standalone, usa `PLAY` (`Space`) e il tap tempo (`T`). Il tempo è limitato tra 40 e 240 BPM; con l'host fermo il controllo nudge può spostarlo fino a 6 %.

Un primo groove in cinque passi:

1. Apri `PRESET` nella barra superiore e scegli un preset di fabbrica (sezione 9.1).
2. Premi `Space` per avviare il trasporto.
3. Premi da `1` a `8` per attivare o disattivare il mute dei canali da 1 a 8; i cambi di mute seguono l'impostazione `QNT` (sezione 4.6).
4. Gira le quattro manopole principali di un canale; premi `FLIP` per pan e parametri secondari.
5. Trascina `EXPORT>` nel DAW per ottenere un loop WAV di 4 battute (sezione 9.3).

## 2.3 Struttura dell'interfaccia

| Zona | Contenuto |
|----|--------------------|
| Barra superiore | `OLDSCHOOLBOX` con badge versione cliccabile, `PRESET` (preset di fabbrica e utente `.osb`), undo e redo, una barra di telemetria e suggerimenti, `EXPORT>`, `AUTO` (`MUT` e `DRF` compaiono solo se attivo), l'ingranaggio delle impostazioni (temi, stili manopola, effetti visivi, zoom, MIDI) e l'aiuto (`?`). |
| Otto canali | Colonna sinistra `KICK`, `SNARE`, `HATS`, `TOM`; colonna destra `PERC 1`, `PERC 2`, `BASS`, `ACID`. Ogni canale ha un fader di volume verticale, un meter con peak-hold, `M` (mute), `S` (solo), due toggle per gli effetti insert (`FX1`, `FX2`), `LFO`, `FLIP` (faccia A manopole di sintesi, faccia B pan e parametri secondari), quattro slot quick-jam e quattro manopole principali. |
| Centro | Trasporto (`PLAY/STOP`, BPM, `QNT`, scene da `A` a `D`, `REVERT`, `FILL`), `PAT LEN` e schermate: `SEQ`, `MATRIX`, `MIX`, `LFO`, `SMPL`, `CHAOS` e `SCOPE`. |
| Barra inferiore | `SAMPLER A` (sinistra), effetti `MASTER` con fader `OUT` e meter di gain reduction e L/R (centro), `SAMPLER B` (destra). |
| PRO HUD | Overlay ridimensionabile aperto con `Tab` o dal menu dell'ingranaggio: `SEQ PRO` (editor a corsie da 64 step), `SAMPLER PRO` (forma d'onda a tutta larghezza e gate euclideo) e `CHAOS X-Y`. |

## 2.4 Gesti su manopole, fader e mouse

| Gesto | Comportamento |
|--------|----------------|
| Drag | Modifica continua |
| `Shift + Drag` | Precisione fine |
| `Alt + Drag` | Spring-back: il valore torna a quello di partenza al rilascio del mouse |
| Doppio clic | Ripristina il valore predefinito |
| Rotella del mouse | Regolazione fine del valore sotto il cursore |
| `Clic destro` su una manopola | MIDI CC learn (`Shift + clic destro` cancella l'assegnazione) |
| `Shift + Clic` su `M` | Mute immediato, ignora il limite `QNT` |
| `Clic destro` sull'intestazione del canale | Apre il generatore euclideo per quel canale (sezione 4.5) |
| Icona ingranaggio | Temi, stili manopola, effetti visivi, zoom, preset MIDI, uscita MIDI, `PRO HUD` |

---

# 3. Gli otto canali e le loro voci

## 3.1 Mappa dei canali

| Can. | Nome UI | Bus | Classe voce | Trigger MIDI | Volume, pan |
|----|--------|--------|------------|------------------------|------------|
| 1 | **KICK** | `Kick` | `KickVoice` | nota 36, qualsiasi canale tranne 1, 2, 16 | `vol_0`, `pan_0` |
| 2 | **SNARE** | `Snare` | `SnareVoice` | nota 38, qualsiasi canale tranne 1, 2, 16 | `vol_1`, `pan_1` |
| 3 | **HATS** | `Hats` | `HatsVoice` | nota 42, qualsiasi canale tranne 1, 2, 16 | `vol_2`, `pan_2` |
| 4 | **TOM** | `Tom` | `TomVoice` | nota 45, qualsiasi canale tranne 1, 2, 16 | `vol_3`, `pan_3` |
| 5 | **PERC 1** | `Perc1` | `Perc1Voice` | nota 48, qualsiasi canale tranne 1, 2, 16 | `vol_4`, `pan_4` |
| 6 | **PERC 2** | `Perc2` | `Perc2Voice` | nota 50, qualsiasi canale tranne 1, 2, 16 | `vol_5`, `pan_5` |
| 7 | **BASS** | `Bass1` | `BassVoice` | qualsiasi nota, canale MIDI 1 | `vol_6`, `pan_6` |
| 8 | **ACID** | `Bass2` | `BassVoice` | qualsiasi nota, canale MIDI 2 | `vol_7`, `pan_7` |

## 3.2 Voci di batteria

Il kick è descritto in dettaglio perché ha l'elaborazione più ricca. Le altre cinque voci di batteria sono riassunte con le costanti presenti nei loro file sorgente; gli intervalli delle manopole sono nelle tabelle di riferimento (capitolo 11).

### KICK (`KickVoice`)

![Figura 2. Schema a blocchi della voce Kick.](diagrams/kick-voice-it.svg)

*Figura 2. Schema a blocchi della voce Kick.*

Un inviluppo di intonazione veloce e uno lento sono miscelati e modulano la frequenza dell'oscillatore; il sub gira a metà di quella frequenza con un minimo, così segue il glide senza scendere sotto la gamma da sound system.

$$
\begin{aligned} f(t) &= \mathrm{clamp}\!\Big(T + T\,P\,(3 + 3.6\,P)\,\big(0.7\,e_f(t) + 0.3\,e_s(t)\big),\ 25,\ 1300\Big)\,\big(1 + 0.08\,b(t)\big) \\ f_{sub}(t) &= \max\!\big(34,\ \tfrac{f(t)}{2}\big) \end{aligned}
$$

$T$ è `kick_tune` in Hz, $P$ è `kick_pitchenv`, ed $e_f$, $e_s$ sono inviluppi esponenziali che partono da 1: $e_f$ ha costante di tempo $10 + 16\,(1 - P)$ ms ed $e_s$ ha $60 + 45\,D$ ms, con $D$ = `kick_decay` in secondi. $b(t)$ è l'inviluppo del corpo (1 al colpo, costante di tempo $\tau_{body}$ qui sotto): il corpo parte 8% più acuto e scende all'intonazione impostata mentre decade, il calo di intonazione dipendente dal livello di una cassa analogica.

$$
\tau_{body} = 0.3\,D\ \mathrm{s} \qquad \tau_{sub} = 1.35\,D\ \mathrm{s} \qquad y = (0.52\,\mathrm{body} + 0.41\,\mathrm{sub})\,v_{body} + 0.17\,\mathrm{click} + 0.24\,\mathrm{beater}
$$

Corpo e sub sono scalati da $v_{body} = 0.55 + 0.45\,v$, con $v$ la velocity del colpo. Il drive agisce solo sopra 85 Hz: la banda bassa riceve una `tanh` leggera, quella alta due saturatori in cascata con guadagno $1 + 11\,\mathrm{drive}$ (valvola A) e $1 + 2.8\,\mathrm{drive}$ (valvola B). Il peso del sub sopravvive al drive massimo. Il layer rumble è una rete di feedback a quattro tap (tap a 19.1, 29.3, 43.7, 91.0 ms) con passa-basso a 190 Hz, abbassata al note on. Dopo il mix chiudono la voce un blocco DC a 20 Hz, un passa-basso a 14.5 kHz e un soft ceiling `tanh` con guadagno $1.1 + 0.28\,\mathrm{drive}$.

Il note on del kick attiva anche i due ducker sidechain dei bassi e l'inviluppo di ducking degli effetti master (sezione 3.4).

### Le altre voci di batteria

| Voce | Costanti nel sorgente |
|----|--------------------------------|
| **SNARE** | Corpo intonato con parziali a 1.47x e 2.13x della frequenza con glide; profondità del glide 1.5x con costante di 5 ms; transiente snap 14 ms; rumore filtrato passa-alto a 2000 Hz e passa-basso a 10000 Hz; passa-basso di uscita 14000 Hz; durata 3.5 x decay |
| **HATS** | Sei parziali quadri limitati in banda con rapporti 1.0x, 1.483x, 1.932x, 2.546x, 2.985x, 3.732x di $2800 + 2600\,\mathrm{tone}$ Hz; strato di rumore filtrato passa-alto a 6000 Hz e passa-basso a 16000 Hz; passa-alto inseguito dal tono $2600 + 4400\,\mathrm{tone}$ Hz; durata 4 x decay |
| **TOM** | Glide di intonazione a due stadi (15 ms e 60 ms); click filtrato passa-alto a 1500 Hz; corpo passa-basso a 8000 Hz; durata 3 x decay |
| **PERC 1** | Due sinusoidi inarmoniche con rapporto $1 + 1.45\,\mathrm{detune}$; profondità del glide 0.8 con costante di 8 ms; passa-banda 800 Hz - 12 kHz; guadagno di drive $1 + 5\,\mathrm{drive}$; passa-basso di uscita 13.5 kHz; durata 3 x decay. Alimenta il send di `SpiralFx` |
| **PERC 2** | Tono e rumore: glide a due stadi (8 ms e 40 ms), fattore di intonazione $1 + 2.5\,\mathrm{pitch}\cdot\mathrm{sweep}$, secondo parziale a 1.482x; banda del rumore 1000 Hz - 8 kHz; passa-basso del corpo 10 kHz; passa-basso di uscita 13.5 kHz; durata 3.5 x decay. Alimenta il send di `SpiralFx` |

La durata è il tempo dopo il quale la voce smette di essere renderizzata; `decay` è in secondi.

## 3.3 Le due voci 303

`BASS` e `ACID` usano la stessa classe `BassVoice` con impostazioni diverse: `BASS` aggiunge un oscillatore sub (livello 0.25) e non ha passa-alto in uscita; `ACID` privilegia l'onda quadra modellata (mix d'onda 0.65) e ha un passa-alto di uscita a 2 poli a 135 Hz, così non compete con il sub di `BASS`. Ogni colpo porta i flag slide, accent e ottava dello step (sezione 4.3).

![Figura 3. Schema a blocchi della voce 303.](diagrams/acid-voice-it.svg)

*Figura 3. Schema a blocchi della voce 303.*

$$
f_c = \mathrm{clamp}\!\Big(\mathrm{clamp}(f_{knob},\,24,\,18000)\cdot 2^{\,4.6\,m\,e + 2.1\,r\,e},\ 18,\ 16500\Big)
$$

$m$ è `bassN_envmod`, $e$ l'inviluppo del filtro (1 al colpo, poi in decadimento) ed $r$ l'inviluppo di risonanza dell'accent scalato dalla profondità dell'accent: l'inviluppo apre il filtro fino a 4.6 ottave e un accent ne aggiunge fino a 2.1. La manopola cutoff è logaritmica: $f_{knob} = 20 \cdot 1000^{x}$ Hz per la posizione normalizzata $x$ (da 20 Hz a 20 kHz).

$$
R = 1 - (1 - \mathrm{reso})^{1.65} \qquad k = 5.2\,R + 1.6\,r \qquad \tau_{amp} = \max(0.045\ \mathrm{s},\ 1.35\,D) \qquad \tau_{r} = 0.015\,(1 + 2\,\mathrm{reso})\ \mathrm{s}
$$

Il guadagno di feedback $k$ del ladder arriva all'auto-oscillazione con risonanza alta. Lo sweep dell'accent $r$ decade con $\tau_r$: con risonanza alta l'accent suona più a lungo, senza risonanza è più secco; gli accent legati in fila si sommano. Solo una nota con slide glissa: una nota normale parte già alla sua intonazione e riparte con l'inviluppo del filtro, mentre una nota con slide mantiene l'inviluppo del filtro in corso e sale con costante di 45 ms e scende con 65 ms. Oscillatore e ladder girano sovracampionati: 4x sotto 80 kHz di sample rate, 2x sotto 160 kHz, 1x sopra, con un decimatore FIR a 96 tap. Un accent alza la velocity dello step di 0.35 (sezione 4.4).

## 3.4 Sidechain e ducking degli effetti

Due inviluppi seguono ogni colpo di kick. Il sidechain dei bassi abbassa `BASS` e `ACID` della quantità impostata in `sc_bass1` e `sc_bass2`; il ducking degli effetti abbassa il segnale wet di delay, riverbero e sampler. Su `BASS` il duck agisce solo sul basso, dove sta il kick: un low shelf a 150 Hz il cui guadagno segue l'inviluppo, così le armoniche alte del basso mantengono il loro livello. Con `sc_bass1` a 0.5 lo shelf toglie -5.9 dB a 60 Hz, -4.2 dB a 120 Hz, -1.5 dB a 200 Hz e -0.4 dB a 300 Hz; a riposo lascia passare il basso intatto. `ACID` è abbassato su tutta la banda: il suo passa-alto a 135 Hz lascia quasi nulla sotto 120 Hz.

$$
\begin{aligned} g_{bass} = 1 - e(t)\ (\texttt{BASS}:\ \text{low-shelf gain at}\ 150\ \mathrm{Hz},\ S = 1),\quad e \to \min(A,\,0.98)\ \text{in}\ 0.3\ \mathrm{ms},\quad \tau_{rel} = \max(10\ \mathrm{ms},\,\mathrm{sc\_release}) \\ g_{fx} = 1 - e_{fx}(t),\quad e_{fx} \to 0.45\,v\ \text{sharing}\ \tau_{rel}\ (\mathrm{sc\_release}/\mathrm{sc\_sync}) \end{aligned}
$$

$A$ è `sc_bass1` o `sc_bass2` e $v$ la velocity del kick. A velocity massima il segnale wet degli effetti scende di 5.2 dB al picco del duck. Il menu `SC` nella sezione Master espone i controlli Sidechain Pro: peak hold (da 0 a 80 ms), quattro curve di rilascio (`EXP`, `LIN`, `S-CURVE`, `CONVEX`), rilascio sincronizzato al BPM (`FREE`, `1/16`, `1/8`, `1/8d`, `1/4`, `1/2`), ghost kick (duck anche con `KICK` in mute), frequenza del low-band shelf selezionabile (`sc_shelf_hz`, da 80 a 320 Hz) e profondità indipendenti per effetti master (`sc_fx_depth`), sampler (`sc_sampler_depth`) e bus tom/percussioni (`sc_tom_depth`).

---

# 4. Sequencer

## 4.1 Modello dei pattern e clock

Ogni canale possiede un pattern da 1 a 64 step. Il trasporto conta step di sedicesimi dalla posizione dell'host (o dal clock interno); il canale $c$ suona lo step $G \bmod L_c$ del suo pattern, dove $G$ è lo step globale ed $L_c$ la sua lunghezza. Lunghezze diverse quindi scorrono l'una contro l'altra e si riallineano dopo il minimo comune multiplo delle lunghezze.

![Figura 4. Struttura di sequencer e pattern.](diagrams/sequencer-it.svg)

*Figura 4. Struttura di sequencer e pattern.*

## 4.2 Lunghezze e poliritmi

- Clicca `LEN` per `1B`, `2B`, `3B`, `4B`, oppure usa rotella, `Shift+Clic` o `Alt+Clic` per lunghezze dispari come `11S`, `13S` o `15S`.
- `PAT LEN` nell'intestazione imposta la lunghezza globale in battute (da `1B` a `4B`) e mostra il numero di step.

![Figura 5. Un pattern da 16 step e uno da 12 step si riallineano dopo 48 step.](diagrams/polyrhythm-it.svg)

*Figura 5. Un pattern da 16 step e uno da 12 step si riallineano dopo 48 step.*

## 4.3 Modifica degli step e corsie

- **Swipe-to-paint:** il clic sinistro attiva o disattiva uno step e il trascinamento nella corsia velocity disegna la velocity (da 1 a 127); `Clic destro` o `Alt+Clic` su una colonna velocity in `SEQ` attiva o disattiva il `1S FX` Step-Lock dello step.
- **Corsie per step** (in `SEQ` e `SEQ PRO`): velocity (da 1 a 127), probabilità (da 0 a 100 %), micro-timing (da -50 a +50 % di uno step di sedicesimo) e, sui canali 303, `SLD` (slide), `ACC` (accent), `OCT+`, `OCT-` e un offset in semitoni (da -24 a +24).
- **Slot quick-jam** (`1 | 2 | 3 | 4`): preset di pattern per canale salvati col progetto e nei file `.osb`. Il clic carica uno slot, `Shift+Clic` vi salva il pattern corrente, `Alt+Clic` genera una variazione.

## 4.4 Swing, micro-timing, probabilità e velocity

Gli step sono a coppie. Lo step pari di una coppia cade sempre sulla griglia; quello dispari è spostato da `swing`. Il micro-timing sposta poi ogni step di una frazione di sedicesimo.

$$
t_{even} = 0.5\,j \qquad t_{odd} = 0.5\,j + (0.5 + 0.25\,s)\cdot 0.5 \qquad t' = t + \frac{\mu}{100}\cdot 0.25\ \ \text{(beats)}
$$

$j$ è l'indice della coppia, $s$ il parametro `swing` (da 0 a 1) e $\mu$ il micro-timing dello step in percentuale (da -50 a +50, cioè fino a 0.125 beat in ciascun verso). Con $s = 0$ lo step dispari cade 0.25 beat dopo il pari; con $s = 1$ cade a 0.375 beat.

$$
\begin{aligned} \text{fire if } (r \bmod 100) < p\ \ (p < 100) \qquad v' = \mathrm{clamp}\!\big(v\,(1 + \tfrac{\delta}{100}),\ 0.05,\ 1\big),\ \ \delta \in \{-15,\dots,15\} \\ n_{303} = 48 + o \pm 12 \qquad v'_{acc} = \min(1,\ v + 0.35) \end{aligned}
$$

$p$ è la probabilità dello step in percentuale, $r$ il numero casuale del thread audio, $\delta$ l'offset di humanize (solo sui canali con humanize attivo), $o$ l'offset in semitoni dello step e $n_{303}$ il numero di nota MIDI inviato alla voce 303; la nota radice 48 è C3 con la convenzione in cui 60 è C4.

## 4.5 Generatore euclideo e blocco scala acid

Il `clic destro` sull'intestazione del canale apre il generatore euclideo. Per $H$ colpi su $N$ step, il colpo $i$ cade sullo step

$$
\mathrm{pos}_i = \left\lfloor \frac{i\,N + \lfloor H/2 \rfloor}{H} \right\rfloor,\quad i = 0,\dots,H-1
$$

Il blocco scala vincola i randomizer `RND` e `ACID`. Il generatore sceglie a caso una delle otto voci della tabella, quindi i valori ripetuti sono proporzionalmente più probabili; gli offset sono semitoni dalla nota radice.

| Scala | Voci della tabella (semitoni) | Offset distinti |
|----|------------|------------|
| `PHR23` | 0, 1, 3, 5, 7, 8, 10, 12 | 0, 1, 3, 5, 7, 8, 10, 12 |
| `DMIN` | 0, 0, 2, 3, 5, 7, 10, 12 | 0, 2, 3, 5, 7, 10, 12 |
| `HYP2` | 0, 0, 0, 1, 0, 12, 1, 0 | 0, 1, 12 |
| `DIM` | 0, 3, 6, 9, 12, 0, 3, 6 | 0, 3, 6, 9, 12 |

## 4.6 Quantizzazione, scene, REVERT, FILL e AUTO

- **Quantizzazione (`QNT`):** `1B` (battuta), `1/2B`, `1/4` (movimento) oppure `OFF` (immediata). Vale per i toggle di mute, i cambi di scena e `REVERT`.
- **Scene da `A` a `D`:** `Shift+Clic` memorizza tutte le otto tracce del sequencer e tutte le posizioni delle manopole. Un clic mette in coda un cambio quantizzato.
- **`REVERT` (`V`, oppure `Alt` + scena):** ripristina pattern e manopole della scena attiva al prossimo limite.
- **`FILL` (`F`, oppure nota 56 sul canale MIDI 16):** suona un fill di una battuta alla battuta successiva, poi ripristina il pattern originale.
- **Gruppi di mute (da `Shift+1` a `Shift+4`):** preset quantizzati degli otto mute.

| Tasto | Gruppo | Canali in mute |
|----|--------|----------------|
| `Shift+1` | `ALL ON` | nessuno |
| `Shift+2` | `NO KICK` | 1 |
| `Shift+3` | `DRUMS ONLY` | 7, 8 |
| `Shift+4` | `ACID ONLY` | 1, 2, 3, 4, 5, 6 |

`AUTO` fa evolvere i pattern battuta dopo battuta; `auto_mutation` imposta quanto cambia e `auto_drift` quanto il risultato si allontana. `MUT` e `DRF` compaiono nella barra superiore mentre `AUTO` è attivo.

## 4.7 Banco di LFO sincronizzati al tempo

Ogni canale ha un LFO agganciato alla posizione musicale (PPQ) che modula uno di due target. La forma d'onda è bipolare e la profondità è limitata, così la modulazione non esce mai dall'intervallo utile.

$$
\varphi = \frac{(\mathrm{ppq} \bmod P)}{P} \qquad \Delta = w(\varphi)\cdot d,\ \ w \in [-0.5,\,0.5] \qquad x' = \mathrm{clamp}(x + \Delta,\ 0,\ 1)
$$

$P$ è il periodo in beat, $d$ la profondità (da 0 a 0.5, predefinita 0.35) e $x$ il valore normalizzato del parametro target: l'escursione picco-picco è quindi $d$ dell'intervallo del parametro, al massimo 50 %.

| Rate | `1/2B` | `1B` | `2B` | `4B` | `8B` | `16B` | `32B` |
|----|----|----|----|----|----|----|----|
| Periodo (beat) | 2 | 4 | 8 | 16 | 32 | 64 | 128 |

Forme d'onda: `SIN`, `TRI`, `UP`, `DN` (`UP` sale e `DN` scende, entrambe come rampe a dente di sega).

| Can. | Canale | Target primario | Target secondario |
|----|--------|------------|------------|
| 1 | **KICK** | `TUNE` | `DECAY` |
| 2 | **SNARE** | `TUNE` | `SNAP` |
| 3 | **HATS** | `DECAY` | `TONE` |
| 4 | **TOM** | `TUNE` | `DECAY` |
| 5 | **PERC 1** | `TUNE` | `DRIVE` |
| 6 | **PERC 2** | `TUNE` | `PITCH` |
| 7 | **BASS** | `CUTOFF` | `RES` |
| 8 | **ACID** | `CUTOFF` | `RES` |

---

# 5. Sampler A e B

## 5.1 Pad, banchi e modalità di loop

`SAMPLER A` e `SAMPLER B` (`ChaosSampleBus`) sono due deck indipendenti da quattro pad (da `P1` a `P4`) che suonano su una griglia 4x16 sincronizzata al clock master, per otto corsie di campioni. Seleziona il deck con `[A | B]` in `SMPL` e `SAMPLER PRO`. Lo swipe-to-paint attiva gli step; il menu del clic destro sul pad offre Load WAV/AIFF, Trim/Slice, Reverse, Loop Mode e Clear. I pattern sono salvati nello stato del DAW e nei preset `.osb`.

| Indice | Banco |
|----|----------------|
| 0 | `WHISTLE_98` |
| 1 | `SIREN_23` |
| 2 | `RADIO_VOX` |
| 3 | `ACID_GLITCH` |
| 4 | `IND_CLANG` |
| 5 | `LASER_8B` |
| 6 | `TRAIN_HRN` |
| 7 | `METAL_SCRP` |
| 8 | `CUSTOM_WAV` |

| Modalità loop | Lunghezza del loop (step) |
|--------|------------|
| `LOOP` | campione intero |
| `LOOP 1/4` | 4 |
| `LOOP 1/2` | 8 |
| `LOOP 1B` | 16 |
| `LOOP 2B` | 32 |

Campioni personali: carica qualsiasi WAV/AIFF fino a 8 s dal menu del pad o trascinandolo sulla finestra del plugin. Il file è decodificato fuori dal thread audio e sostituito senza lock; i percorsi sono salvati nello stato del DAW e nei preset `.osb`.

## 5.2 Elaborazione e intonazione

- La riproduzione usa interpolazione Hermite a 4 punti sotto o a velocità unitaria e ricampionamento sinc finestrato adattivo a banda limitata nel pitch-up oltre 1.02x (impedendo l'aliasing), con fade-in anti-click di 1.8 ms.
- Pan stereo per pad, end-trim (`Shift+Clic` sulla forma d'onda), mute e choke group (`OFF`, `Group A`, `Group B`), controlli di deck `M` / `S` / `STP` / `WAV` / `FX`, interruttore `CLN` full-range (bypassa l'HPF a 400 Hz e il BP megafono per sub e voci puliti) e toggle `DCK` per il ducking dal kick; stato del deck e dei pad vengono salvati e richiamati nelle Scene da `A` a `D`.
- `GRIT` comanda anche un riduttore di sample rate e un saturatore `tanh`, poi un passa-basso a 13.5 kHz.
- Un `GATE` euclideo, uno `STUT` a 1/16 e il ducking del kick (sezione 3.4) modellano l'uscita.

$$
\text{rate} = \min\!\big(1,\ 0.12^{\,g}\big) \qquad \text{hold blend} = 0.65\,g \qquad y = \tanh\!\big((1 + 4.5\,g)\,x\big)\,/\,(1 + 0.55\,g)
$$

$g$ è `chaos_grit` (o `chaos_b_grit`) e il rate è relativo a 44.1 kHz. La manopola `PTCH` traspone il deck in tempo reale quando `AUTO` è disattivato:

$$
\text{rate}_{pitch} = 2^{\,(18\,(p - 0.35))/12}
$$

$p$ è `chaos_pitch` (da 0 a 1): l'intervallo va da -6.3 a +11.7 semitoni e $p = 0.35$ significa nessuna trasposizione.

---

# 6. Canale ed effetti insert

## 6.1 Volume, pan, mute e solo

Ogni canale scala la propria voce con `vol_N` e la posiziona con una legge di pan a potenza costante. Volume e pan sono smussati con costante di 10 ms; mute e solo cambiano un guadagno con una rampa lineare di 5 ms, e una voce in mute continua a essere renderizzata, così i suoi inviluppi restano a tempo.

$$
g_L = \sin\!\Big((1 - p)\,\frac{\pi}{2}\Big) \qquad g_R = \sin\!\Big(p\,\frac{\pi}{2}\Big) \qquad L_{dB} = 20\log_{10} v
$$

Al centro ($p = 0.5$) ogni lato vale -3.01 dB. Il volume predefinito 0.8 appare come -1.9 dB nell'host, il fondo scala 1.0 come 0.0 dB; un valore di 0.0001 o inferiore appare come `-inf dB`.

## 6.2 Mono delle basse frequenze

Dopo il pan, ogni voce è divisa con un passa-basso a un polo a 300 Hz: la parte bassa è sommata in mono e quella alta mantiene l'immagine stereo. `TIGHT` sposta la divisione a 150 Hz.

$$
y_{L,R} = \tfrac{1}{2}\,(\mathrm{lp}_L + \mathrm{lp}_R) + (x_{L,R} - \mathrm{lp}_{L,R})
$$

## 6.3 Uscite aux

In un host plugin si possono abilitare tutti i dieci bus aux stereo (da `Kick` a `Bass2`, più `SamplerA` e `SamplerB`). Ogni bus è compensato in latenza rispetto al limiter master e porta la propria voce o deck sampler dopo volume, pan, mono dei bassi, effetti insert e `1S FX` assegnabile, prima della catena master.

## 6.4 Effetti insert (8 x 2) e 1S FX assegnabile (10 slot)

L'intestazione di ogni canale ha due toggle a icona, `FX1` e `FX2`, più un pulsante `[1S]` prima di `LFO`. Gli insert non lineari di saturazione (`KICK` FX1/FX2, `SNARE` FX2, `TOM` FX2, `BASS`/`ACID` FX1/FX2) girano pre-fader in mono così muovere il fader `VOL` non cambia la distorsione; gli insert stereo/temporali girano post-fader. Tutti gli effetti entrano con una rampa di 5 ms e le code di delay e riverbero si spengono naturalmente dopo il bypass.

| Can. | Canale | FX 1 | FX 2 |
|----|--------|--------------------|--------------------|
| 1 | **KICK** | Hard Tekno Over-Clip (2x OS >85 Hz, sub intact) | Build-Up HPF 180 Hz (instant low-cut) |
| 2 | **SNARE** | Short Dub Plate / Room (0.55 s) | SP-1200 Crunch (6-bit / grit) |
| 3 | **HATS** | Stereo Beat Auto-Pan (L/R motion) | Metallic Phaser Sweep (2-bar) |
| 4 | **TOM** | Tribal Dub Delay 3/16 (BPM synced) | Analog Tape Drive (warm saturation) |
| 5 | **PERC 1** | Jet Flanger (beat-synced Hermite) | Dub Delay 2/3 Beat (BPM synced) |
| 6 | **PERC 2** | Jet Flanger (beat-synced Hermite) | Dub Delay 2/3 Beat (BPM synced) |
| 7 | **BASS** | RAT Acid Overdrive (2x OS diode clip) | Bass Filter HPF 135 Hz (kick clearance) |
| 8 | **ACID** | RAT Acid Overdrive (2x OS diode clip) | Bass Filter HPF 135 Hz (kick clearance) |

Inoltre tutti gli otto canali (`[1S]`) ed entrambi i sampler (`[FX]`) offrono un motore `SlotOneShotFx` indipendente con cambio algoritmo a caldo anti-click da 5 ms. Fai clic destro su `[1S]` / `[FX]` per scegliere algoritmo (`OFF`, `REPEAT`, `TAPE STOP`, `DUB THROW`, `PUNCH`, `ACID COMB`, `CHORUS`, `FORMANT`), mix wet, intensità e modalità (`STEP-LOCK`, `HOLD`, `LATCH`). In modalità `STEP-LOCK`, fai clic destro o `Alt+Clic` su una colonna step in `SEQ` per agganciare l'effetto one-shot a quello step.

---

# 7. Catena master

La catena master gira nell'ordine del diagramma del flusso del segnale (sezione 1.3). Le sezioni da 7.1 a 7.9 seguono quell'ordine.

## 7.1 Drive master

`master_drive` è un saturatore in stile console ('Mackie 1202 Redline'): una `tanh` con anti-aliasing ADAA del primo ordine, sovracampionata 2x, con bias asimmetrico, un percorso parallelo 'bite' e un blocco DC a 14 Hz. Sotto 0.05 della manopola l'effetto entra in modo graduale, così inserirlo da zero non provoca salti.

$$
G = 1 + 7.5\,a \qquad s = \tanh\!\big(G\,(x + 0.055\,a\,x^2 + 0.065\,a)\big) - \tanh(0.065\,a\,G) \qquad w = (0.2 + 0.68\,a)\,\min(1,\,20\,a)
$$

$$
y = \frac{x\,(1 - 0.5\,w) + 0.78\,w\,s + 0.14\,a\,\tanh\!\big((s - x)(1.4 + 3.2\,a)\big)}{1 + 0.42\,a}
$$

$a$ è `master_drive` (da 0 a 1). Il selettore `PRE` / `PST` (`master_drive_post`) posiziona il Master Drive prima o dopo i send di delay e riverbero. Il guadagno prima del saturatore, $G$, è ciò che mostra l'host: +18.6 dB a fondo scala. I drive di kick e `PERC 1` usano la stessa legge di visualizzazione con pendenze diverse (figura seguente).

![Figura 6. Guadagno pre-shaper delle tre leggi di drive.](diagrams/drive-laws-it.svg)

*Figura 6. Guadagno pre-shaper delle tre leggi di drive.*

## 7.2 SpiralFx

`SpiralFx` è un jet flanger sincronizzato al tempo più un dub delay con gate e decadimento, con overdrive proprio. Il suo ingresso è un send alimentato solo da `PERC 1`, `PERC 2`, `SAMPLER A` e `SAMPLER B`; il suo ritorno subisce il ducking del kick. Clicca `SPIRAL` per un throw di 2 beat, `Shift+Clic` per il latch. `spiral_drive` imposta l'overdrive sul send.

$$
\mathrm{delay} = 2\ \text{beats} \qquad G_{drv} = 1 + 7.5\,a \qquad \text{feedback} = 0.8\ (\text{latch}),\ 0.76\ (\text{otherwise})
$$

Il dub delay è filtrato passa-alto a 300 Hz e passa-basso a 5800 Hz; il ritardo del flanger si muove tra 0.6 ms e 6.2 ms.

## 7.3 Delay master

Un delay in stile nastro con interpolazione Hermite a 4 punti. Con `delay_sync` a 0 il tempo è `delay_time` (secondi); altrimenti è una suddivisione del beat del tempo corrente (prima del nudge).

$$
t_{delay} = \frac{60}{\max(20,\ \mathrm{BPM})}\cdot m_{sync}
$$

| `delay_sync` | Divisione | Moltiplicatore m (beat) | Tempo a 120 BPM |
|----|--------|--------|--------|
| 0 | libero (`delay_time`) | - | - |
| 1 | `1/4` | 1 | 500 ms |
| 2 | `1/8` | 0.5 | 250 ms |
| 3 | `1/8d` | 0.75 | 375 ms |
| 4 | `1/16` | 0.25 | 125 ms |
| 5 | `1/16d` | 0.375 | 187.5 ms |
| 6 | `1/32` | 0.125 | 62.5 ms |

$$
y_{fb} = \tanh(0.72\,\mathrm{lp}(\mathrm{hp}(x + f\,d)))\cdot 1.38 \qquad \mathrm{wet} = \tfrac{1}{2}(d_L + d_R) + 0.3\cdot\tfrac{1}{2}(d_L - d_R)\ \text{(mid + side)}
$$

Il loop è filtrato passa-alto a 300 Hz (due sezioni a un polo) e passa-basso a 6000 Hz. Il ritorno wet è moltiplicato per `delay_mix`, per il ducking del kick e per 0.85. Il tempo di delay scorre con costante di 55 ms e il tempo massimo è 2 s. `TIGHT` scala il feedback di 0.75.

**Dub throw** (`dub_throw`, o il throw di `AUTO`): finché è tenuto il send si apre in 5 ms, il feedback sale ad almeno 0.78 e il mix ad almeno 0.58. Dopo il rilascio il send si chiude ma gli echi esistenti continuano a decadere a tempo.

## 7.4 Riverbero plate

Un tank plate in stile Dattorro con pre-delay di 18 ms, passa-alto d'ingresso a 160 Hz e banda d'ingresso di 8.5 kHz. Il riverbero lavora come send parallelo (`send = clamp(reverb_mix, 0, 1)`) così il segnale dry mantiene il 100% di punch; il ritorno wet è filtrato passa-alto a 250 Hz, scalato per 0.85 e sottoposto al ducking del kick.

$$
\mathrm{decay} = 0.35 + 0.57\,z \qquad f_{damp} = 12000\,\big(\tfrac{1400}{12000}\big)^{0.3} \qquad y = x_{dry} + 0.85\,e_{fx}\,\mathrm{HP}_{250}\!\big(\mathrm{plate}(m\,x_{dry})\big)
$$

$z$ è `reverb_size`, $m$ è `reverb_mix` ed $e_{fx}$ il guadagno del ducking del kick. L'argomento di smorzamento è fisso a 0.3, che dà un passa-basso di smorzamento vicino a 6.3 kHz. Con `TIGHT` attivo la dimensione è scalata di 0.72 prima di entrare nel tank.

## 7.5 Blocco DC master e compressore glue

Un blocco DC a 8 Hz precede il compressore. `comp_amount` ($a$, da 0 a 1) è un unico controllo che sposta insieme tutte le impostazioni del compressore. Sia il detector RMS sia quello di picco ricevono il sidechain filtrato passa-alto a 70 Hz (Butterworth 12 dB/oct), miscelati al 0.5 ciascuno; il link stereo prende il canale più forte. Sotto 0.001 il compressore è escluso.

$$
\mathrm{thr} = -6 - 9.5\,a\ \mathrm{dB} \quad R = 1.3 + 3.3\,a \quad W = 5 + 5\,a\ \mathrm{dB} \quad \mathrm{makeup} = 0\ \mathrm{dB}
$$

$$
o = E_{dB} - \mathrm{thr} \qquad \mathrm{GR} = \begin{cases} o\,(1 - 1/R) & o > W/2 \\ \dfrac{(o + W/2)^2}{2W}\,(1 - 1/R) & |o| \le W/2 \\ 0 & \text{otherwise} \end{cases} \qquad g = 10^{\,(\mathrm{makeup} - \mathrm{GR})/20}
$$

Anche i tempi seguono $a$: attacco $10 - 5\,a$ ms, rilascio $160 - 50\,a$ ms, finestra RMS $26 - 10\,a$ ms. $E_{dB}$ è il livello del detector in dB e $W$ l'ampiezza del knee. Con $a = 1$ la soglia è -15.5 dB con rapporto 4.6:1. Il meter accanto a `GLUE` mostra la riduzione di guadagno effettivamente applicata (incluso il mix parallelo `NY` `master_comp_mix`).

## 7.6 Mono-maker e TIGHT

`mono_sub` (`MONO <120`) elimina il contenuto stereo laterale sotto 120 Hz: il segnale side è filtrato passa-alto con un filtro Linkwitz-Riley a 24 dB/oct (due biquad Butterworth in cascata), mentre sia il Mid sia il riferimento Side dry attraversano un all-pass del 2° ordine allineato in fase (`AP2` a 120 Hz), mantenendo Mid e Side coerenti in fase al crossover senza notch di cancellazione. `tight` miscela un taglio dei bassi a un polo a 40 Hz con 85 % di wet e stringe il crossover per voce, il feedback del delay e la dimensione del riverbero come indicato nelle rispettive sezioni.

$$
M' = \mathrm{AP}_2(M),\ S_a = \mathrm{AP}_2(S) \qquad S' = S_a + \sigma\,\big(\mathrm{HP}_{LR4}(S) - S_a\big) \qquad L' = M' + S',\ R' = M' - S'
$$

$\sigma$ sale da 0 a 1 quando `mono_sub` viene attivato.

## 7.7 Pad X-Y Chaosillator

Il pad ha quattro modalità. X e Y hanno significati diversi in ciascuna. Il pad lavora su `MASTER` o su un target esclusivo; si può toccare (momentaneo) o bloccare con `HOLD`, con rampe di 10 ms.

| Modalità | X | Y |
|----|----|----|
| `FILT` | `CUTOFF` | `RESO` |
| `DUB` | `TIME` | `FDBK` |
| `CRUSH` | `CRUSH` | `LPF` |
| `GATE` | `RATE` | `DRIVE` |

Target esclusivi: `MASTER`, `DRUMS`, `303 GRP`, `SMPL A`, `SMPL B`, `KICK`, `SNARE`, `HATS`, `TOM`, `PERC1`, `PERC2`, `BASS`, `ACID`.

$$
\text{FILT: } f_{LP} = 60\cdot 300^{\,\min(1,\,2x)},\ \ f_{HP} = 35\cdot 300^{\,\mathrm{clamp}(2x - 1)},\ \ \text{damping } k = \max(0.22,\ 1.38 - 1.12\,y)
$$

$$
\begin{aligned} \text{DUB: } t = 0.125\cdot 4^{\,x}\ \text{beats},\ \ f = 0.18 + 0.68\,y,\ \ \text{return } 0.68 \\ \text{CRUSH: } \mathrm{rate} = 0.035^{\,x},\ \ \mathrm{bits} = 16 - 12.2\,x \\ \text{GATE: open } 0.52\ \text{of the cycle},\ G = 1 + 5.5\,y \end{aligned}
$$

$x$ e $y$ sono la posizione sul pad (da 0 a 1) dopo lo smussamento. `FILT` è un passa-basso nella metà sinistra del pad e un passa-alto in quella destra con un breve crossfade al centro; `DUB` è un delay con feedback; `CRUSH` è un riduttore di sample rate e di profondità di bit seguito da un passa-basso; `GATE` è un gate ritmico con saturazione.

## 7.8 Isolator, DJ wash e kill sub

L'isolator a tre bande divide il segnale a 250 Hz e 2500 Hz (Linkwitz-Riley); `iso_kill_low`, `iso_kill_mid` e `iso_kill_high` silenziano una banda con una rampa di 10 ms.

`dj_filter` è un filtro bipolare sul master: i valori negativi spazzolano un passa-basso verso il basso, quelli positivi un passa-alto verso l'alto, e il centro è un bypass. Il filtro è uno state-variable a 2 poli con una leggera risonanza che diminuisce man mano che lo sweep si apre.

$$
f_{LP} = 18000\,\Big(\tfrac{160}{18000}\Big)^{|w|}\ \ (w < 0) \qquad f_{HP} = 35\cdot 215^{\,w}\ \ (w > 0) \qquad \mathrm{damping} = 1.15 - 0.55\,|w| \qquad \mathrm{mix} = \min(1,\ 13\,|w|)
$$

![Figura 7. Taglio del DJ wash in funzione della posizione.](diagrams/dj-wash-it.svg)

*Figura 7. Taglio del DJ wash in funzione della posizione.*

$w$ è `dj_filter` (da -1 a +1). L'host mostra `BYPASS` per $|w| \le 0.006$; il passa-alto arriva al massimo a 7525 Hz. Il segnale wet entra nel primo 7.7 % della corsa, così lasciare il centro non produce click.

`KILL SUB` (tasto `K`, momentaneo) fa un crossfade verso un passa-alto Linkwitz-Riley (`LR4`, due biquad Butterworth in cascata) a 24 dB/oct a 120 Hz, con costante di tempo di 12 ms.

## 7.9 Fader di uscita, clipper, limiter, controlli master e meter

La barra superiore del Master offre cinque utilità live: `BYP` (`master_fx_bypass`, bypass A/B a latenza allineata della catena FX master), `LIM` (`master_lim_on`, bypass del limiter a latenza costante; clic destro per tetto e trim), `MONO` (`master_mono_check`, controllo mono a banda intera), `DIM` (`master_dim`, attenuazione monitor -18 dB) e `PNC` (Panic: azzera tutte le code di riverbero, delay, Spiral, Chaosillator, isolator e sampler). Il fader `OUT` (`master_vol`, da 0 a 1.25) scala il segnale verso un soft-clipper di transienti sovracampionato 2x pre-limiter (`CLP` / `master_clip`, trasparente a 0) e poi nel limiter true-peak. Il limiter ha un lookahead di 1.5 ms e legge i picchi inter-campione con un rilevatore true-peak sovracampionato 4x (ITU-R BS.1770 Allegato 2: filtro polifase sinc finestrato con 64 coefficienti per fase, finestra di Kaiser beta 6, più affinamento parabolico). Combina un headroom nominale di -1.5 dB con un input trim configurabile (`master_lim_trim`, da -6 a +6 dB), un tetto configurabile (`master_lim_ceil`, da -3 a -0.3 dBTP, predefinito -0.3 dBTP), una soglia di -0.92 dB e un rilascio a due stadi (veloce 35 ms per i transienti, lento 140 ms per i bassi sostenuti; vince l'inviluppo maggiore). `master_output_probe` spinge i segnali true-peak EBU Tech 3341, seni e rumore bianco a +6 dBTP a 44.1, 48 e 96 kHz e verifica che l'uscita resti a -0.30 dBTP o sotto.

$$
o = E_{dB} - \mathrm{thr} \qquad \mathrm{GR} = \begin{cases} o & o > 1.5 \\ \dfrac{(o + 1.5)^2}{2\cdot 3} & |o| \le 1.5 \\ 0 & \text{otherwise} \end{cases} \qquad \text{ceiling} \in [-3,\,-0.3]\ \mathrm{dBTP}
$$

L'analizzatore alimenta meter L/R logaritmici (-48..0 dB) con hold di 500 ms, meter GR dedicati per Glue e Limiter, una lettura loudness cliccabile che cicla tra `LUFS-S`, `LUFS-M`, `LUFS-I` e `dBTP max` (clic destro azzera), un LED `CLIP` con latch, correlazione di fase full-band e sub (`<120 Hz`), uno spettro a 8 bande e un oscilloscopio agganciato al kick. La loudness a breve termine (`LUFS-S`) è la potenza pesata K su 3 s (300 sotto-blocchi da 10 ms, senza gating); la momentanea (`LUFS-M`) usa 400 ms; l'integrata (`LUFS-I`) accumula dall'avvio o dal reset manuale. `master_output_probe` verifica i casi EBU Tech 3341 1, 2, 9 e 11 (entro 0.1 LU) e da 15 a 23 (entro +0.2/-0.4 dB) a 44.1, 48 e 96 kHz.

$$
\mathrm{LUFS}_{S} = \mathrm{clamp}\Big(-0.691 + 10\log_{10} \frac{1}{N M}\sum_{j=1}^{N} P_j,\ -60,\ +6\Big)\qquad N = 300,\ M = 10\ \mathrm{ms}\cdot f_s
$$

---

# 8. MIDI e controller

## 8.1 Mappa delle note in ingresso

| Target | Canale MIDI | Note |
|----------------|------------|------------|
| Batteria (`Kick`, `Snare`, `Hats`, `Tom`, `Perc1`, `Perc2`) | qualsiasi canale tranne 1, 2, 16 | 36, 38, 42, 45, 48, 50 |
| `Bass1` (offbeat 303) | 1 | 0 .. 127 |
| `Bass2` (acid 303) | 2 | 0 .. 127 |

## 8.2 Controllo performance sul canale 16

| Nota sul canale 16 | Azione |
|--------|------------------------|
| 36 .. 43 | Mute dei canali da 1 a 8 (da `Kick` a `Bass2`) |
| 44 .. 51 | Solo dei canali da 1 a 8 |
| 52 .. 55 | Mette in coda la scena da `A` a `D` |
| 56 | Attiva o disattiva il fill di una battuta |
| 57 | Play e stop interni |

| CC sul canale 16 | Azione (quantizzata) |
|--------|------------------------|
| `CC 110` | Maschera di mute, canali da 1 a 4 (bit da 0 a 3, 1 = in mute) |
| `CC 111` | Maschera di mute, canali da 5 a 8 (bit da 4 a 7, 1 = in mute) |
| `CC 112` | Divisione di quantizzazione: 0 = `OFF`, 1 = `1/4B`, 2 = `1B`, 3 = `1/2B` |

## 8.3 CC learn e preset di controller

Il `clic destro` su una manopola impara il prossimo CC in arrivo (`Shift + clic destro` lo cancella). Apri il menu dell'ingranaggio e scegli **MIDI Controller CC Presets** per caricare una mappa pronta per uno di 11 controller: `Standard / Generic 16-Knob`, `Novation LaunchControl XL`, `Akai MidiMix`, `Live 303 + Master (Compact 16)`, `Korg nanoKONTROL2`, `Akai APC40 MKII`, `Behringer BCR2000 (32-Rot Tekno)`, `Allen & Heath Xone:K2`, `Arturia BeatStep (16 Encoders)`, `Faderfox EC4 / PC12`, `MidiCam DJ (Webcam Air Controller)`. Gli elenchi completi dei CC sono nella sezione 11.2. Le mappature restano nello stato del DAW e sono applicate a 60 Hz anche con l'editor chiuso. Mappe pronte per Ableton Live (`UserConfiguration.txt`) e CSV/JSON generici sono in `daw-templates/`.

## 8.4 Ingressi MIDI Standalone e LED di attività

- **MIDI Input Devices:** sotto **MIDI & HARDWARE** nel menu dell'ingranaggio, l'elenco delle porte MIDI d'ingresso del sistema; clicca una porta per attivarla o disattivarla. La scelta è persistente.
- **Auto-Connect New MIDI Inputs** (attivo di default, salvato in `OldSchoolBox.settings`): interroga ogni 500 ms così i controller collegati a caldo si connettono senza sovrascrivere le porte disattivate. Quando si connette una porta `OldSchoolBox Webcam` o `MidiCam` e nessuna mappatura CC è attiva, viene caricato il preset `MidiCam DJ`.
- **Audio / MIDI Settings...:** apre il selettore nativo dei dispositivi.
- **LED di attività MIDI IN:** un indicatore verde sull'icona dell'ingranaggio pulsa quando arriva MIDI.

Nelle build AU e VST3 il MIDI in ingresso arriva dall'host e il menu mostra `MIDI In: Routed from DAW Host`.

## 8.5 Uscita MIDI

Con `midi_out` attivo il sequencer invia le sue note all'host: batteria sul canale MIDI 10, `BASS` sul canale 1 e `ACID` sul canale 2. Il timing delle note include swing e micro-timing.

---

# 9. Preset, temi ed export

## 9.1 Preset di fabbrica e utente

Apri `PRESET` nella barra superiore per caricare un preset di fabbrica o per salvare e caricare snapshot `.osb` completi: parametri, sequencer a otto tracce, effetti insert 8x2, sequenze dei sampler 4x16, le quattro scene con le loro manopole, gli otto LFO, gli slot quick-jam, le mappature MIDI CC, lo stato del Chaosillator e i percorsi dei WAV personali dei sampler. I file salvati in `~/Documents/OldSchoolBox/Presets/` compaiono nel menu per il richiamo con un clic.

I 12 preset di fabbrica sono livellati alla stessa loudness, -14 LUFS (misurata su un mix completo di 8 battute al tempo del preset con `AUTO` disattivato), così cambiare preset dal vivo non produce salti di diversi dB. Ogni preset memorizza la correzione in dB:

| Preset | Correzione di loudness (dB) | Fattore di guadagno |
|----------------|------------|------------|
| `SP23 Tribe 170` | -3.0 | 0.708 |
| `Mental Tekno 175` | -2.5 | 0.750 |
| `Acidcore 180` | -2.4 | 0.759 |
| `Hardtek 185` | -1.6 | 0.832 |
| `Tribecore 190` | -2.0 | 0.794 |
| `Jungletek / Raggatek` | -0.3 | 0.966 |
| `Teknival Dub Wall` | +0.2 | 1.023 |
| `Detroit Techno` | +4.7 | 1.718 |
| `Acid House` | +0.6 | 1.072 |
| `UK Garage` | +5.5 | 1.884 |
| `Industrial` | -1.9 | 0.804 |
| `Minimal` | +7.4 | 2.344 |

$$
g = 10^{\,\Delta/20} \qquad \text{cut } (g \le 1):\ M' = g\,M \qquad \text{boost } (g > 1):\ M' = \min(g\,M,\ 1.25)
$$

$\Delta$ è la correzione del preset in dB ed $M$ il fader master. La correzione è ignorata quando $|\Delta| < 0.05$ dB. Un boost alza prima il fader master fino al massimo (1.25); il resto è distribuito come un fattore comune su tutti i volumi dei canali e sul volume del sampler A, così il bilanciamento del mix non cambia. L'eventuale boost oltre il margine disponibile viene scartato invece di alterare il sound design.

## 9.2 Temi, stili di manopola ed effetti visivi

Temi integrati (18): `OBSIDIAN`, `TR-909`, `ACID 303`, `CRT-98`, `SPIRAL`, `PIANO LED`, `PORCELAIN`, `GAMEBOY`, `MIAMI 84`, `AMBER 82`, `TOXIC BIO`, `SAKURA`, `GOLD MK2`, `TEKNIVAL 23`, `ELECTRIBE EMX`, `MACKIE 1202`, `ACID PHOSPHOR`, `RUST BUNKER`. I temi JSON personalizzati (`.osbtheme`) si importano ed esportano dal menu dell'ingranaggio o si mettono in `~/Documents/OldSchoolBox/Themes/`. Ogni istanza del plugin memorizza tema e stile delle manopole e li salva nel progetto del DAW e nei preset `.osb`.

- **Stili delle manopole** (3, indipendenti dal tema): `CLASSIC (NOTCH)`, `METALLIC (DOT)`, `VINTAGE (FLUTED)`.
- **Effetti visivi** (`VIZ`, 5 modalità, disegnati sul thread UI senza costo audio): `0. OFF`, `1. SUBTLE`, `2. RAVE`, `3. STROBE`, `4. NEGATIVE KICK [CTRL]`. Prima di uscire da `OFF` per la prima volta compare una conferma di fotosensibilità con una casella di consenso esplicita.
- **Zoom della finestra:** da 65 % a 200 %. Tema, stile manopole, VIZ e zoom predefiniti per le nuove istanze sono salvati in `OldSchoolBox/OldSchoolBox.settings`.

## 9.3 Export

- **Trascinamento sinistro di `EXPORT>`:** renderizza un WAV stereo a 24 bit, 4 battute, senza giunture e in 2 passate, attraverso tutta la catena master, gli effetti insert, entrambi i sampler, `SpiralFx` e gli LFO, e lo rilascia nel DAW.
- **Clic su `EXPORT>`:** menu con il loop WAV di 4 battute, uno Standard MIDI File di 4 battute (batteria sul canale 10, `BASS` sul 1, `ACID` sul 2, con swing, micro-timing e slide, accent e ottava della 303) e tutti gli stem stereo a 24 bit (da `01_KICK` a `08_BASS2`, più `09_SAMPLER_A` e `10_SAMPLER_B` quando attivi).

## 9.4 Scorciatoie da tastiera

| Tasto | Azione |
|--------|------------------------|
| `Space` | Play / stop interno |
| `1` .. `8` | Mute quantizzato dei canali da 1 a 8 |
| `Shift+1` .. `Shift+4` | Gruppi di mute quantizzati (sezione 4.6) |
| `Q` `W` `E` `R` | Mette in coda la scena `A` `B` `C` `D` |
| `F` | Arma il fill di una battuta alla battuta successiva |
| `V` | `REVERT` quantizzato |
| `C` | Attiva o disattiva il sampler A (`CHAOS`) |
| `K` | `KILL SUB` (momentaneo) |
| `T` | Tap tempo (media mobile su 4 tap, Standalone o host fermo) |
| `[` / `]` | Ruota il pattern del canale selezionato a sinistra o a destra di uno step |
| `Up` / `Down` | Volume del canale selezionato +/-2 % (`Shift`: +/-8 %) |
| `Tab` / `Esc` | Apre / chiude `PRO HUD` |
| `Cmd/Ctrl + Z` | Annulla una modifica del sequencer (`Shift + Cmd/Ctrl + Z`: ripeti) |

---

# 10. Automazione host e unità dei parametri

Tutti i 120 parametri sono esposti all'host come lane di automazione normalizzate. Il testo che l'host mostra accanto a una lane viene da `ParamText.h` e dipende dal tipo di parametro. Il valore memorizzato (raw) è quello delle tabelle di riferimento: Hz per intonazioni e cutoff, secondi per i decadimenti, e da 0 a 1 (o da -1 a +1 per `dj_filter`) per guadagni, pan, drive e quantità.

## 10.1 Tipi di visualizzazione

| Tipo | Mostra | Esempio | Parametri |
|--------|----------------|------------|--------------------|
| `Hz` | frequenza con il nome della nota più vicina | 60.0 Hz (B1) | `kick_tune`, `snare_tune`, `tom_tune`, `perc1_tune`, `perc2_tune`, `sc_shelf_hz` |
| `Cutoff` | frequenza, Hz sotto 1 kHz e kHz sopra | 450 Hz, 8.00 kHz | `bass1_cutoff`, `bass2_cutoff` |
| `Seconds` | tempo, ms sotto 1 s e s sopra | 450 ms, 2.00 s | `sc_hold`, `kick_decay`, `snare_decay`, `hats_decay`, `tom_decay`, `perc1_decay`, `perc2_decay`, `bass1_decay`, `bass2_decay`, `sc_release`, `delay_time` |
| `Gain` | guadagno lineare in dB, `-inf dB` a 0.0001 o meno | -1.9 dB, +1.9 dB | `chaos_vol`, `chaos_b_vol`, `master_vol`, `vol_0..7` |
| `Db` | valore diretto in decibel (tetto e trim del limiter) | -0.3 dB, +3.0 dB | `master_lim_ceil`, `master_lim_trim` |
| `Pan` | sinistra, centro, destra in percentuale | L 60%, C | `pan_0..7` |
| `DjFilter` | `BYPASS`, oppure LP / HP con il taglio | BYPASS, LP 160 Hz, HP 513 Hz | `dj_filter` |
| `Drive` (pendenza 5) | guadagno pre-shaper in dB, `Off` sotto 0.005 | +15.6 dB, Off | `perc1_drive` |
| `Drive` (pendenza 7.5) | guadagno pre-shaper in dB, `Off` sotto 0.005 | +18.6 dB, Off | `master_drive` |
| `Drive` (pendenza 11) | guadagno pre-shaper in dB, `Off` sotto 0.005 | +21.6 dB, Off | `kick_drive` |
| `Percent` | valore in percentuale dell'intervallo | 50% | ogni altro parametro float |
| `Int`, `Bool` | indice intero; `Off` / `On` | `3`, `On` | `sc_curve`, `sc_sync`, `delay_sync`, `chaos_bank`, `chaos_b_bank`, `xy_mode`, `xy_target`; interruttori |

## 10.2 Conversioni

$$
L_{dB} = 20\log_{10} v \qquad D_{dB} = 20\log_{10}(1 + s\,a) \qquad f_{wash}(w) = \begin{cases} 18000\,(160/18000)^{|w|} & w < 0 \\ 35\cdot 215^{\,w} & w > 0 \end{cases}
$$

$v$ è un guadagno, $a$ una quantità di drive ed $s$ la pendenza della sua legge: `perc1_drive` 5, `master_drive` 7.5, `kick_drive` 11. I valori in Hz mostrano un nome di nota dal numero MIDI $\mathrm{round}(69 + 12\log_2(f / 440))$, per esempio 60 Hz appare come `60.0 Hz (B1)`. L'host accetta anche testo digitato e lo riconverte.

> Verifica: il generatore replica in Python le regole di visualizzazione e confronta le stringhe di esempio con quelle verificate in `tests/state_probe.cpp` (`testParamTextRoundTrip`); si ferma se differiscono.

---

# 11. Tabelle di riferimento

## 11.1 Parametri APVTS

Intervallo e valore predefinito sono mostrati come li visualizza l'host (sezione 10.1); il valore raw è quello memorizzato. Il tipo è `Float`, `Log Hz` (cutoff logaritmico, da 20 Hz a 20 kHz), `Int` o `Bool`.

### Mixer (canali 1-8)

| Parametro | ID | Tipo | Intervallo | Predefinito | Unità |
|------------|------------|--------|--------------------|------------|--------|
| Kick Volume | `vol_0` | Float | -inf dB .. 0.0 dB | `-1.9 dB` | dB |
| Snare Volume | `vol_1` | Float | -inf dB .. 0.0 dB | `-1.9 dB` | dB |
| Hats Volume | `vol_2` | Float | -inf dB .. 0.0 dB | `-1.9 dB` | dB |
| Tom Volume | `vol_3` | Float | -inf dB .. 0.0 dB | `-1.9 dB` | dB |
| Perc1 Volume | `vol_4` | Float | -inf dB .. 0.0 dB | `-1.9 dB` | dB |
| Perc2 Volume | `vol_5` | Float | -inf dB .. 0.0 dB | `-1.9 dB` | dB |
| Bass1 Volume | `vol_6` | Float | -inf dB .. 0.0 dB | `-1.9 dB` | dB |
| Bass2 Volume | `vol_7` | Float | -inf dB .. 0.0 dB | `-1.9 dB` | dB |
| Kick Pan | `pan_0` | Float | L 100% .. R 100% | `C` | L / C / R |
| Snare Pan | `pan_1` | Float | L 100% .. R 100% | `C` | L / C / R |
| Hats Pan | `pan_2` | Float | L 100% .. R 100% | `C` | L / C / R |
| Tom Pan | `pan_3` | Float | L 100% .. R 100% | `C` | L / C / R |
| Perc1 Pan | `pan_4` | Float | L 100% .. R 100% | `C` | L / C / R |
| Perc2 Pan | `pan_5` | Float | L 100% .. R 100% | `C` | L / C / R |
| Bass1 Pan | `pan_6` | Float | L 100% .. R 100% | `C` | L / C / R |
| Bass2 Pan | `pan_7` | Float | L 100% .. R 100% | `C` | L / C / R |

### Kick (canale 1)

| Parametro | ID | Tipo | Intervallo | Predefinito | Unità |
|------------|------------|--------|--------------------|------------|--------|
| Kick Tune | `kick_tune` | Float | 40.0 Hz (D#1) .. 120.0 Hz (B2) | `60.0 Hz (B1)` | Hz (nota) |
| Kick Decay | `kick_decay` | Float | 50 ms .. 800 ms | `450 ms` | s / ms |
| Kick Punch | `kick_punch` | Float | 0% .. 100% | `40%` | % |
| Kick PitchEnv | `kick_pitchenv` | Float | 0% .. 100% | `80%` | % |
| Kick Drive | `kick_drive` | Float | Off .. +21.6 dB | `+12.7 dB` | dB |
| Kick Sub | `kick_sub` | Float | 0% .. 100% | `50%` | % |
| Kick Rumble | `kick_rumble` | Float | 0% .. 100% | `0%` | % |

### Snare (canale 2)

| Parametro | ID | Tipo | Intervallo | Predefinito | Unità |
|------------|------------|--------|--------------------|------------|--------|
| Snare Tune | `snare_tune` | Float | 100 Hz (G2) .. 400 Hz (G4) | `185 Hz (F#3)` | Hz (nota) |
| Snare Decay | `snare_decay` | Float | 40 ms .. 400 ms | `180 ms` | s / ms |
| Snare Snap | `snare_snap` | Float | 0% .. 100% | `50%` | % |
| Snare Noise | `snare_noise` | Float | 0% .. 100% | `60%` | % |

### Hats (canale 3)

| Parametro | ID | Tipo | Intervallo | Predefinito | Unità |
|------------|------------|--------|--------------------|------------|--------|
| Hats Decay | `hats_decay` | Float | 10 ms .. 500 ms | `80 ms` | s / ms |
| Hats Tone | `hats_tone` | Float | 0% .. 100% | `50%` | % |
| Hats Body | `hats_body` | Float | 0% .. 100% | `30%` | % |

### Tom (canale 4)

| Parametro | ID | Tipo | Intervallo | Predefinito | Unità |
|------------|------------|--------|--------------------|------------|--------|
| Tom Tune | `tom_tune` | Float | 50 Hz (G1) .. 200 Hz (G3) | `90 Hz (F#2)` | Hz (nota) |
| Tom Decay | `tom_decay` | Float | 80 ms .. 600 ms | `300 ms` | s / ms |
| Tom PitchEnv | `tom_pitchenv` | Float | 0% .. 100% | `65%` | % |
| Tom Attack | `tom_attack` | Float | 0% .. 100% | `20%` | % |

### Perc 1 (canale 5)

| Parametro | ID | Tipo | Intervallo | Predefinito | Unità |
|------------|------------|--------|--------------------|------------|--------|
| Perc1 Tune | `perc1_tune` | Float | 200 Hz (G3) .. 2000 Hz (B6) | `600 Hz (D5)` | Hz (nota) |
| Perc1 Decay | `perc1_decay` | Float | 20 ms .. 300 ms | `100 ms` | s / ms |
| Perc1 Detune | `perc1_detune` | Float | 0% .. 100% | `40%` | % |
| Perc1 Drive | `perc1_drive` | Float | Off .. +15.6 dB | `+8.0 dB` | dB |

### Perc 2 (canale 6)

| Parametro | ID | Tipo | Intervallo | Predefinito | Unità |
|------------|------------|--------|--------------------|------------|--------|
| Perc2 Tune | `perc2_tune` | Float | 100 Hz (G2) .. 800 Hz (G5) | `350 Hz (F4)` | Hz (nota) |
| Perc2 Decay | `perc2_decay` | Float | 20 ms .. 350 ms | `120 ms` | s / ms |
| Perc2 Noise | `perc2_noise` | Float | 0% .. 100% | `50%` | % |
| Perc2 Pitch | `perc2_pitch` | Float | 0% .. 100% | `40%` | % |

### Bass, 303 offbeat (canale 7)

| Parametro | ID | Tipo | Intervallo | Predefinito | Unità |
|------------|------------|--------|--------------------|------------|--------|
| Bass1 Cutoff | `bass1_cutoff` | Log Hz | 20.0 Hz .. 20.00 kHz | `450 Hz` | Hz, log |
| Bass1 Reso | `bass1_reso` | Float | 0% .. 100% | `55%` | % |
| Bass1 EnvMod | `bass1_envmod` | Float | 0% .. 100% | `45%` | % |
| Bass1 Decay | `bass1_decay` | Float | 10 ms .. 1.00 s | `220 ms` | s / ms |
| Bass1 Accent | `bass1_accent` | Float | 0% .. 100% | `35%` | % |

### Acid, 303 (canale 8)

| Parametro | ID | Tipo | Intervallo | Predefinito | Unità |
|------------|------------|--------|--------------------|------------|--------|
| Bass2 Cutoff | `bass2_cutoff` | Log Hz | 20.0 Hz .. 20.00 kHz | `400 Hz` | Hz, log |
| Bass2 Reso | `bass2_reso` | Float | 0% .. 100% | `65%` | % |
| Bass2 EnvMod | `bass2_envmod` | Float | 0% .. 100% | `55%` | % |
| Bass2 Decay | `bass2_decay` | Float | 10 ms .. 1.00 s | `200 ms` | s / ms |
| Bass2 Accent | `bass2_accent` | Float | 0% .. 100% | `50%` | % |

### Sidechain (da kick a basso)

| Parametro | ID | Tipo | Intervallo | Predefinito | Unità |
|------------|------------|--------|--------------------|------------|--------|
| SC Bass1 Amt | `sc_bass1` | Float | 0% .. 100% | `50%` | % |
| SC Bass2 Amt | `sc_bass2` | Float | 0% .. 100% | `30%` | % |
| SC Release | `sc_release` | Float | 10 ms .. 500 ms | `150 ms` | s / ms |
| SC Hold | `sc_hold` | Float | 0 ms .. 80 ms | `0 ms` | s / ms |
| SC Curve | `sc_curve` | Int | 0 .. 3 | `0` | indice |
| SC Sync | `sc_sync` | Int | 0 .. 5 | `0` | indice |
| SC Ghost Kick | `sc_ghost` | Bool | Off / On | `On` | Off / On |
| SC Bass1 Low-Band | `sc_bass1_lowband` | Bool | Off / On | `On` | Off / On |
| SC Bass2 Low-Band | `sc_bass2_lowband` | Bool | Off / On | `Off` | Off / On |
| SC Shelf Hz | `sc_shelf_hz` | Float | 80 Hz (D#2) .. 320 Hz (D#4) | `150 Hz (D3)` | Hz (nota) |
| SC FX Depth | `sc_fx_depth` | Float | 0% .. 100% | `45%` | % |
| SC Sampler Depth | `sc_sampler_depth` | Float | 0% .. 100% | `45%` | % |
| SC Tom/Perc Depth | `sc_tom_depth` | Float | 0% .. 100% | `0%` | % |

### Globali e timing

| Parametro | ID | Tipo | Intervallo | Predefinito | Unità |
|------------|------------|--------|--------------------|------------|--------|
| Swing | `swing` | Float | 0% .. 100% | `0%` | % |
| MIDI Out | `midi_out` | Bool | Off / On | `Off` | Off / On |

### Catena master ed effetti sound-system

| Parametro | ID | Tipo | Intervallo | Predefinito | Unità |
|------------|------------|--------|--------------------|------------|--------|
| Drive | `master_drive` | Float | Off .. +18.6 dB | `Off` | dB |
| Delay Time | `delay_time` | Float | 10 ms .. 2.00 s | `375 ms` | s / ms |
| Delay Feedback | `delay_fb` | Float | 0% .. 90% | `40%` | % |
| Delay Mix | `delay_mix` | Float | 0% .. 100% | `0%` | % |
| Delay Sync | `delay_sync` | Int | 0 .. 6 | `0` | indice |
| Reverb Size | `reverb_size` | Float | 0% .. 100% | `55%` | % |
| Reverb Mix | `reverb_mix` | Float | 0% .. 100% | `0%` | % |
| Comp Amount | `comp_amount` | Float | 0% .. 100% | `0%` | % |
| Tight Bass | `tight` | Bool | Off / On | `Off` | Off / On |
| Dub Throw | `dub_throw` | Bool | Off / On | `Off` | Off / On |
| Spiral Drive | `spiral_drive` | Float | 0% .. 100% | `35%` | % |
| Mono <120Hz | `mono_sub` | Bool | Off / On | `On` | Off / On |
| DJ Wash Filter | `dj_filter` | Float | LP 160 Hz .. HP 7.53 kHz | `BYPASS` | LP / HP, Hz |
| Kill Low | `iso_kill_low` | Bool | Off / On | `Off` | Off / On |
| Kill Mid | `iso_kill_mid` | Bool | Off / On | `Off` | Off / On |
| Kill High | `iso_kill_high` | Bool | Off / On | `Off` | Off / On |
| Master Volume | `master_vol` | Float | -inf dB .. +1.9 dB | `0.0 dB` | dB |
| Master Pre-Clip | `master_clip` | Float | 0% .. 100% | `0%` | % |
| Master Limiter | `master_lim_on` | Bool | Off / On | `On` | Off / On |
| Master Ceiling | `master_lim_ceil` | Float | -3.0 dB .. -0.3 dB | `-0.3 dB` | dB |
| Master Lim Trim | `master_lim_trim` | Float | -6.0 dB .. +6.0 dB | `0.0 dB` | dB |
| Glue NY Mix | `master_comp_mix` | Float | 0% .. 100% | `100%` | % |
| Drive Post-FX | `master_drive_post` | Bool | Off / On | `Off` | Off / On |
| Master FX Bypass | `master_fx_bypass` | Bool | Off / On | `Off` | Off / On |
| Master Mono Check | `master_mono_check` | Bool | Off / On | `Off` | Off / On |
| Master Dim -18dB | `master_dim` | Bool | Off / On | `Off` | Off / On |

`delay_sync` è un indice nelle suddivisioni della sezione 7.3: `0` = libero, `1` = `1/4`, `2` = `1/8`, `3` = `1/8d`, `4` = `1/16`, `5` = `1/16d`, `6` = `1/32`.

### Modalità AUTO

| Parametro | ID | Tipo | Intervallo | Predefinito | Unità |
|------------|------------|--------|--------------------|------------|--------|
| Auto Mode | `auto_enable` | Bool | Off / On | `Off` | Off / On |
| Auto Mutation | `auto_mutation` | Float | 0% .. 100% | `40%` | % |
| Auto Drift | `auto_drift` | Float | 0% .. 100% | `35%` | % |

### Sampler A

| Parametro | ID | Tipo | Intervallo | Predefinito | Unità |
|------------|------------|--------|--------------------|------------|--------|
| Chaos Bus | `chaos_enable` | Bool | Off / On | `Off` | Off / On |
| Chaos Bank | `chaos_bank` | Int | 0 .. 8 | `0` | indice |
| Chaos Density | `chaos_density` | Float | 0% .. 100% | `45%` | % |
| Chaos Gate | `chaos_gate` | Float | 0% .. 100% | `50%` | % |
| Chaos Grit | `chaos_grit` | Float | 0% .. 100% | `45%` | % |
| Chaos Pitch | `chaos_pitch` | Float | 0% .. 100% | `35%` | % |
| Chaos Volume | `chaos_vol` | Float | -inf dB .. 0.0 dB | `-3.7 dB` | dB |
| Sampler A Clean | `chaos_clean` | Bool | Off / On | `Off` | Off / On |
| Sampler A Duck | `chaos_duck` | Bool | Off / On | `On` | Off / On |

Indice del banco: `0` = `WHISTLE_98`, `1` = `SIREN_23`, `2` = `RADIO_VOX`, `3` = `ACID_GLITCH`, `4` = `IND_CLANG`, `5` = `LASER_8B`, `6` = `TRAIN_HRN`, `7` = `METAL_SCRP`, `8` = `CUSTOM_WAV`.

### Sampler B

| Parametro | ID | Tipo | Intervallo | Predefinito | Unità |
|------------|------------|--------|--------------------|------------|--------|
| Sampler B Bus | `chaos_b_enable` | Bool | Off / On | `Off` | Off / On |
| Sampler B Bank | `chaos_b_bank` | Int | 0 .. 8 | `1` | indice |
| Sampler B Density | `chaos_b_density` | Float | 0% .. 100% | `40%` | % |
| Sampler B Gate | `chaos_b_gate` | Float | 0% .. 100% | `50%` | % |
| Sampler B Grit | `chaos_b_grit` | Float | 0% .. 100% | `35%` | % |
| Sampler B Pitch | `chaos_b_pitch` | Float | 0% .. 100% | `35%` | % |
| Sampler B Volume | `chaos_b_vol` | Float | -inf dB .. 0.0 dB | `-3.7 dB` | dB |
| Sampler B Clean | `chaos_b_clean` | Bool | Off / On | `Off` | Off / On |
| Sampler B Duck | `chaos_b_duck` | Bool | Off / On | `On` | Off / On |

Indice del banco: `0` = `WHISTLE_98`, `1` = `SIREN_23`, `2` = `RADIO_VOX`, `3` = `ACID_GLITCH`, `4` = `IND_CLANG`, `5` = `LASER_8B`, `6` = `TRAIN_HRN`, `7` = `METAL_SCRP`, `8` = `CUSTOM_WAV`.

### Pad XY Chaosillator

| Parametro | ID | Tipo | Intervallo | Predefinito | Unità |
|------------|------------|--------|--------------------|------------|--------|
| XY Pad X | `xy_x` | Float | 0% .. 100% | `50%` | % |
| XY Pad Y | `xy_y` | Float | 0% .. 100% | `50%` | % |
| XY Pad Mix | `xy_mix` | Float | 0% .. 100% | `100%` | % |
| XY Mode | `xy_mode` | Int | 0 .. 3 | `0` | indice |
| XY Target | `xy_target` | Int | 0 .. 12 | `0` | indice |
| XY Hold | `xy_hold` | Bool | Off / On | `Off` | Off / On |

## 11.2 Preset CC dei controller MIDI

Ogni tabella elenca il numero di CC e l'id del parametro che controlla.

### Standard / Generic 16-Knob

| CC | ID parametro | CC | ID parametro |
|----|------------|----|------------|
| CC 14 | `kick_tune` | CC 31 | `bass2_accent` |
| CC 15 | `kick_decay` | CC 40 | `master_drive` |
| CC 16 | `kick_punch` | CC 41 | `comp_amount` |
| CC 17 | `kick_drive` | CC 42 | `dj_filter` |
| CC 18 | `kick_pitchenv` | CC 43 | `delay_mix` |
| CC 19 | `kick_sub` | CC 44 | `delay_fb` |
| CC 20 | `snare_tune` | CC 45 | `reverb_mix` |
| CC 21 | `snare_snap` | CC 46 | `reverb_size` |
| CC 22 | `bass1_cutoff` | CC 47 | `master_vol` |
| CC 23 | `bass1_reso` | CC 102 | `vol_0` |
| CC 24 | `bass1_envmod` | CC 103 | `vol_1` |
| CC 25 | `bass1_decay` | CC 104 | `vol_2` |
| CC 26 | `bass1_accent` | CC 105 | `vol_3` |
| CC 27 | `bass2_cutoff` | CC 106 | `vol_4` |
| CC 28 | `bass2_reso` | CC 107 | `vol_5` |
| CC 29 | `bass2_envmod` | CC 108 | `vol_6` |
| CC 30 | `bass2_decay` | CC 109 | `vol_7` |

### Novation LaunchControl XL

| CC | ID parametro | CC | ID parametro |
|----|------------|----|------------|
| CC 13 | `kick_tune` | CC 49 | `master_drive` |
| CC 14 | `kick_decay` | CC 50 | `comp_amount` |
| CC 15 | `kick_punch` | CC 51 | `dj_filter` |
| CC 16 | `kick_drive` | CC 52 | `delay_mix` |
| CC 17 | `snare_tune` | CC 53 | `delay_fb` |
| CC 18 | `snare_snap` | CC 54 | `reverb_mix` |
| CC 19 | `hats_decay` | CC 55 | `chaos_grit` |
| CC 20 | `hats_tone` | CC 56 | `master_vol` |
| CC 29 | `bass1_cutoff` | CC 77 | `vol_0` |
| CC 30 | `bass1_reso` | CC 78 | `vol_1` |
| CC 31 | `bass1_envmod` | CC 79 | `vol_2` |
| CC 32 | `bass1_decay` | CC 80 | `vol_3` |
| CC 33 | `bass2_cutoff` | CC 81 | `vol_4` |
| CC 34 | `bass2_reso` | CC 82 | `vol_5` |
| CC 35 | `bass2_envmod` | CC 83 | `vol_6` |
| CC 36 | `bass2_decay` | CC 84 | `vol_7` |

### Akai MidiMix

| CC | ID parametro | CC | ID parametro |
|----|------------|----|------------|
| CC 16 | `kick_tune` | CC 47 | `bass1_envmod` |
| CC 17 | `kick_punch` | CC 48 | `delay_fb` |
| CC 18 | `master_drive` | CC 49 | `vol_4` |
| CC 19 | `vol_0` | CC 50 | `bass1_reso` |
| CC 20 | `kick_decay` | CC 51 | `bass1_decay` |
| CC 21 | `kick_sub` | CC 52 | `reverb_mix` |
| CC 22 | `comp_amount` | CC 53 | `vol_5` |
| CC 23 | `vol_1` | CC 54 | `bass2_cutoff` |
| CC 24 | `kick_drive` | CC 55 | `bass2_envmod` |
| CC 25 | `hats_decay` | CC 56 | `chaos_vol` |
| CC 26 | `dj_filter` | CC 57 | `vol_6` |
| CC 27 | `vol_2` | CC 58 | `bass2_reso` |
| CC 28 | `snare_snap` | CC 59 | `bass2_decay` |
| CC 29 | `hats_tone` | CC 60 | `chaos_b_vol` |
| CC 30 | `delay_mix` | CC 61 | `vol_7` |
| CC 31 | `vol_3` | CC 62 | `master_vol` |
| CC 46 | `bass1_cutoff` |  |  |

### Live 303 + Master (Compact 16)

| CC | ID parametro | CC | ID parametro |
|----|------------|----|------------|
| CC 70 | `bass1_cutoff` | CC 78 | `kick_tune` |
| CC 71 | `bass1_reso` | CC 79 | `kick_drive` |
| CC 72 | `bass1_envmod` | CC 80 | `master_drive` |
| CC 73 | `bass1_decay` | CC 81 | `comp_amount` |
| CC 74 | `bass2_cutoff` | CC 82 | `dj_filter` |
| CC 75 | `bass2_reso` | CC 83 | `delay_mix` |
| CC 76 | `bass2_envmod` | CC 84 | `reverb_mix` |
| CC 77 | `bass2_decay` | CC 85 | `master_vol` |

### Korg nanoKONTROL2

| CC | ID parametro | CC | ID parametro |
|----|------------|----|------------|
| CC 0 | `vol_0` | CC 16 | `kick_drive` |
| CC 1 | `vol_1` | CC 17 | `kick_rumble` |
| CC 2 | `vol_2` | CC 18 | `bass1_cutoff` |
| CC 3 | `vol_3` | CC 19 | `bass1_reso` |
| CC 4 | `vol_4` | CC 20 | `bass2_cutoff` |
| CC 5 | `vol_5` | CC 21 | `bass2_reso` |
| CC 6 | `vol_6` | CC 22 | `master_drive` |
| CC 7 | `vol_7` | CC 23 | `dj_filter` |

### Akai APC40 MKII

| CC | ID parametro | CC | ID parametro |
|----|------------|----|------------|
| CC 14 | `master_vol` | CC 23 | `bass2_decay` |
| CC 15 | `delay_fb` | CC 48 | `kick_tune` |
| CC 16 | `bass1_cutoff` | CC 49 | `kick_drive` |
| CC 17 | `bass1_reso` | CC 50 | `kick_rumble` |
| CC 18 | `bass1_envmod` | CC 51 | `master_drive` |
| CC 19 | `bass1_decay` | CC 52 | `comp_amount` |
| CC 20 | `bass2_cutoff` | CC 53 | `dj_filter` |
| CC 21 | `bass2_reso` | CC 54 | `delay_mix` |
| CC 22 | `bass2_envmod` | CC 55 | `reverb_mix` |

### Behringer BCR2000 (32-Rot Tekno)

| CC | ID parametro | CC | ID parametro |
|----|------------|----|------------|
| CC 81 | `vol_0` | CC 97 | `bass1_cutoff` |
| CC 82 | `vol_1` | CC 98 | `bass1_reso` |
| CC 83 | `vol_2` | CC 99 | `bass1_envmod` |
| CC 84 | `vol_3` | CC 100 | `bass1_decay` |
| CC 85 | `vol_4` | CC 101 | `bass2_cutoff` |
| CC 86 | `vol_5` | CC 102 | `bass2_reso` |
| CC 87 | `vol_6` | CC 103 | `bass2_envmod` |
| CC 88 | `vol_7` | CC 104 | `bass2_decay` |
| CC 89 | `kick_tune` | CC 105 | `master_drive` |
| CC 90 | `kick_decay` | CC 106 | `comp_amount` |
| CC 91 | `kick_punch` | CC 107 | `dj_filter` |
| CC 92 | `kick_drive` | CC 108 | `delay_mix` |
| CC 93 | `kick_rumble` | CC 109 | `delay_fb` |
| CC 94 | `snare_snap` | CC 110 | `reverb_mix` |
| CC 95 | `hats_decay` | CC 111 | `chaos_vol` |
| CC 96 | `perc1_drive` | CC 112 | `master_vol` |

### Allen & Heath Xone:K2

| CC | ID parametro | CC | ID parametro |
|----|------------|----|------------|
| CC 4 | `kick_drive` | CC 12 | `delay_mix` |
| CC 5 | `kick_rumble` | CC 13 | `delay_fb` |
| CC 6 | `master_drive` | CC 14 | `reverb_mix` |
| CC 7 | `dj_filter` | CC 15 | `master_vol` |
| CC 8 | `bass1_cutoff` | CC 16 | `vol_0` |
| CC 9 | `bass1_reso` | CC 17 | `vol_1` |
| CC 10 | `bass2_cutoff` | CC 18 | `vol_6` |
| CC 11 | `bass2_reso` | CC 19 | `vol_7` |

### Arturia BeatStep (16 Encoders)

| CC | ID parametro | CC | ID parametro |
|----|------------|----|------------|
| CC 10 | `kick_tune` | CC 74 | `kick_drive` |
| CC 16 | `bass2_envmod` | CC 75 | `bass1_reso` |
| CC 17 | `master_drive` | CC 76 | `snare_snap` |
| CC 18 | `bass2_cutoff` | CC 77 | `hats_decay` |
| CC 19 | `bass2_reso` | CC 79 | `delay_mix` |
| CC 71 | `kick_rumble` | CC 91 | `dj_filter` |
| CC 72 | `reverb_mix` | CC 93 | `perc1_drive` |
| CC 73 | `bass1_cutoff` | CC 114 | `bass1_envmod` |

### Faderfox EC4 / PC12

| CC | ID parametro | CC | ID parametro |
|----|------------|----|------------|
| CC 0 | `kick_tune` | CC 8 | `bass2_cutoff` |
| CC 1 | `kick_decay` | CC 9 | `bass2_reso` |
| CC 2 | `kick_drive` | CC 10 | `bass2_envmod` |
| CC 3 | `kick_rumble` | CC 11 | `bass2_decay` |
| CC 4 | `bass1_cutoff` | CC 12 | `master_drive` |
| CC 5 | `bass1_reso` | CC 13 | `dj_filter` |
| CC 6 | `bass1_envmod` | CC 14 | `delay_mix` |
| CC 7 | `bass1_decay` | CC 15 | `reverb_mix` |

### MidiCam DJ (Webcam Air Controller)

| CC | ID parametro | CC | ID parametro |
|----|------------|----|------------|
| CC 14 | `kick_tune` | CC 44 | `delay_fb` |
| CC 15 | `kick_decay` | CC 45 | `reverb_mix` |
| CC 16 | `kick_punch` | CC 46 | `reverb_size` |
| CC 17 | `kick_drive` | CC 47 | `master_vol` |
| CC 18 | `kick_pitchenv` | CC 48 | `dub_throw` |
| CC 19 | `kick_rumble` | CC 49 | `iso_kill_low` |
| CC 22 | `bass1_cutoff` | CC 50 | `iso_kill_mid` |
| CC 23 | `bass1_reso` | CC 51 | `iso_kill_high` |
| CC 24 | `bass1_envmod` | CC 56 | `chaos_vol` |
| CC 25 | `bass1_decay` | CC 57 | `chaos_grit` |
| CC 26 | `bass1_accent` | CC 58 | `chaos_b_vol` |
| CC 27 | `bass2_cutoff` | CC 102 | `vol_0` |
| CC 28 | `bass2_reso` | CC 103 | `vol_1` |
| CC 29 | `bass2_envmod` | CC 104 | `vol_2` |
| CC 30 | `bass2_decay` | CC 105 | `vol_3` |
| CC 31 | `bass2_accent` | CC 106 | `vol_4` |
| CC 40 | `master_drive` | CC 107 | `vol_5` |
| CC 41 | `comp_amount` | CC 108 | `vol_6` |
| CC 42 | `dj_filter` | CC 109 | `vol_7` |
| CC 43 | `delay_mix` |  |  |

## 11.3 Da dove viene ogni formula

File e simbolo del sorgente C++ per ogni formula di questo manuale. In fase di generazione il generatore legge i numeri da questi file e si rifiuta di proseguire se il codice citato è cambiato.

| N | Formula | Sorgente |
|----|--------------------|--------------------------------|
| 1 | Intonazione e frequenza del sub del kick | `src/voices/KickVoice.h, KickVoice::tick (extraPitch, pitchSweep, bodyEnv, subFreq)` |
| 2 | Inviluppi e mix del kick | `src/voices/KickVoice.h, KickVoice::noteOn (bodyDecayCoeff, subDecayCoeff) and tick (core dry mix)` |
| 3 | Frequenza di taglio del filtro 303 | `src/voices/BassVoice.h, BassVoice::tick (envOct, accentOct, baseCutoff, modCutoff)` |
| 4 | Risonanza, guadagno di feedback e inviluppi 303 | `src/voices/BassVoice.h, BassVoice::tick (cachedBaseReso), computeLadderCoeffs (k), updateEnvelopeCoeffs, accentSweepTau` |
| 5 | Sidechain del kick e ducking degli effetti | `src/core/VoiceBank.h (sidechain ducker), src/core/DuckShelf.h, src/core/VoiceBank.cpp (fxDuck.trigger, fxDuck.prepare)` |
| 6 | Swing e micro-timing | `src/core/TransportSync.h, TransportSync::process (swingFactor, ppqPerPair, nominalPpq, scheduledPpq)` |
| 7 | Probabilità, humanize e nota 303 | `src/core/TransportSync.h, TransportSync::process (probability gate, humanise, bass note and accent)` |
| 8 | Posizioni dei colpi euclidei | `src/core/Euclidean.h (position of hit i)` |
| 9 | Modulazione LFO | `src/core/BeatLfo.h (update, evalWave), src/core/VoiceBank.cpp (modulated parameter value)` |
| 10 | GRIT del sampler | `src/core/ChaosSampleBus.h, ChaosSampleBus::process (srStep, sample-and-hold blend, drive)` |
| 11 | Trasposizione del deck | `src/core/ChaosSampleBus.h, ChaosSampleBus::process (deckPitchMul)` |
| 12 | Legge di pan e volume in dB | `src/PluginProcessor.cpp, processBlock (cL, cR); src/core/ParamText.h (Gain text)` |
| 13 | Mono dei bassi | `src/PluginProcessor.cpp, processBlock (per-voice mono crossover)` |
| 14 | Drive master | `src/core/MasterDrive.h, saturateMackie (driveGain, pre, shaped, wet, engage)` |
| 15 | Mix di uscita del drive master | `src/core/MasterDrive.h, saturateMackie (bite, final mix, compensation)` |
| 16 | Parametri di SpiralFx | `src/core/SpiralFx.h, SpiralFx::process (delay time, driveGain, fbAmt)` |
| 17 | Tempo del delay sincronizzato | `src/PluginProcessor.cpp, processBlock (delayTimeSec, divMul)` |
| 18 | Saturazione del feedback e ritorno wet del delay | `src/PluginProcessor.cpp, processBlock (delay feedback write, wet return)` |
| 19 | Decadimento, smorzamento e send parallelo del riverbero | `src/core/PlateReverb.h, prepare/setParams; src/PluginProcessor.cpp, processBlock (sendAmt, wetGain)` |
| 20 | Impostazioni del compressore glue | `src/core/GlueCompressor.h, updateCoeffs (thresholdDb, ratio, kneeDb, makeupDb)` |
| 21 | Calcolo del guadagno del compressore glue | `src/core/GlueCompressor.h, GlueCompressor::process (soft knee, gain)` |
| 22 | Mono-maker (AP2/LR4 allineato in fase) | `src/PluginProcessor.cpp, processBlock (M/S mono-maker, midAligned, sideAligned, sideOut)` |
| 23 | Chaosillator, modalità FILT | `src/core/Chaosillator.h, processBlock (FILT mode: lpFc, hpFc, k)` |
| 24 | Chaosillator, modalità DUB, CRUSH e GATE | `src/core/Chaosillator.h, processBlock (DUB, CRUSH, GATE modes)` |
| 25 | Taglio, smorzamento e mix del DJ wash | `src/PluginProcessor.cpp, processBlock (cachedDjK, cachedDjMix, fc); src/core/ParamText.h (djCutoffHz)` |
| 26 | Gain reduction e tetto del limiter | `src/core/MasterLimiter.h, process (soft knee, softCeil); src/PluginProcessor.cpp (setCeilingDb, setHeadroomDb)` |
| 27 | Lettura della loudness a breve termine | `src/core/OutputAnalyzer.h, closeSubBlock (P_j: sum of the K-weighted L^2 + R^2 of sub-block j)` |
| 28 | Correzione di loudness dei preset | `src/core/FactoryPresets.h, applyLoudnessTrim` |
| 29 | Conversioni del testo host | `src/core/ParamText.h (Gain, Drive, djCutoffHz)` |
