---
title: "OldSchoolBox MKII - Manuale Utente"
subtitle: "Groovebox Procedurale Acid & Free Tekno a 8 Canali (v0.8.5)"
author: "Fabrizio Salmi <fabrizio.salmi@gmail.com>"
date: "2026-12-01"
lang: it
---

# OldSchoolBox MKII - Manuale Utente

**Versione:** 0.8.5 MKII  
**Formati:** VST3, Audio Unit (AU, macOS), App Standalone  
**Piattaforme:** macOS Universal (arm64 + x86_64), Windows (x64 & ARM64, runtime statico), Linux (x86_64 & arm64)  
**Licenza:** MIT  
**Autore:** Fabrizio Salmi (fabrizio.salmi@gmail.com)  
**Codice & Release:** https://github.com/fabriziosalmi/oldschoolbox

---

## 1. Panoramica e Architettura del Segnale

OldSchoolBox MKII e una groovebox procedurale Acid e Free Tekno a 8 canali con doppio bus sampler underground (`SAMPLER A` / `SAMPLER B`), unita dub dedicata `SpiralFx`, pad X-Y `Chaosillator`, banco LFO beat-synced per canale e catena master da sound system. Tutte le 8 voci (batteria e bassi 303) sono sintetizzate in tempo reale da zero.

### Routing Multi-Output

- **Bus 0 (Main):** Uscita stereo master completa di tutta la catena Master FX.
- **Bus 1..8 (Aux Stereo Opzionali):** Uscite stereo individuali pre-master per `Kick`, `Snare`, `Hats`, `Tom`, `Perc1`, `Perc2`, `Bass1` e `Bass2`, per il mix separato nella DAW.

### Catena del Segnale

```text
8 Voci Sintetizzate (Kick, Snare, Hats, Tom, Perc1, Perc2, Bass1, Bass2)
  -> Pan equal-power (-3 dB) + Crossover mono (< 300 Hz, o < 150 Hz in TIGHT)
  -> Bus aux stereo opzionali (1..8) + Somma sul bus stereo Main
  -> Master Drive ("Mackie 1202 Redline", saturazione 2x oversampled)
  -> Dual Sampler A & B (8 banchi Tekno DNA + WAV/AIFF custom, ducking da Kick)
  -> SpiralFx (Jet Flanger + dub delay 3/16 gated + drive da Perc1/Perc2/Sampler)
  -> Master Delay (stereo Hermite 4 punti, sync BPM o libero, HPF 300 Hz, LP 6 kHz, DUB THROW)
  -> Master Reverb (Freeverb plate, HPF wet 250 Hz, ducking da Kick)
  -> DC Blocker Master 8 Hz -> Glue Compressor (SC HPF 65 Hz)
  -> M/S Mono-Maker LR4 (Side HPF < 120 Hz) + TIGHT low-cut 40 Hz
  -> Chaosillator X-Y FX (su MASTER, oppure routing esclusivo per gruppo/canale)
  -> Isolatore DJ 3 Bande LR4 (LOW / MID / HIGH) + WASH bipolare (LP/HP) + KILL SUB
  -> Fader Master (OUT) -> True-Peak Limiter (ceiling -0.3 dBTP)
  -> Output Analyzer (meter L/R Peak + RMS, oscilloscopio CRT, spettro 8 bande)
```

---

## 2. Installazione

### macOS (Universal: Apple Silicon & Intel)

1. Apri `OldSchoolBox-v0.8.5-macOS-universal.dmg` (oppure estrai lo `.zip`).
2. Trascina `OldSchoolBox.app` dentro `/Applications` per l'uso Standalone.
3. Copia `Plugins/OldSchoolBox.vst3` in `~/Library/Audio/Plug-Ins/VST3/`.
4. Copia `Plugins/OldSchoolBox.component` in `~/Library/Audio/Plug-Ins/Components/`.
5. Riesegui la scansione plugin nella DAW. (Se Gatekeeper segnala la firma ad-hoc, apri con click destro oppure esegui `xattr -cr` sul bundle installato.)

### Windows (x64 & ARM64)

1. Estrai `OldSchoolBox-v0.8.5-Windows-x64.zip` (o `ARM64.zip`). Non serve installare Visual C++ Redistributable (runtime MSVC linkato staticamente).
2. Avvia `OldSchoolBox.exe` per l'uso Standalone.
3. Copia `OldSchoolBox.vst3` in `C:\Program Files\Common Files\VST3\`.

### Linux (x86_64 & arm64)

1. Estrai `OldSchoolBox-v0.8.5-Linux-x86_64.tar.gz` (o `arm64.tar.gz`).
2. Avvia `./OldSchoolBox` per l'uso Standalone.
3. Copia `OldSchoolBox.vst3` in `~/.vst3/`.

---

## 3. Stato Iniziale e Interfaccia

OldSchoolBox si avvia a **160 BPM con il Kick in Solo**, pronto per il soundcheck immediato.

- **Barra Superiore:** `PLAY/STOP`, BPM, Quantizzazione (`QNT: 1B / 1/4 / OFF`), Scene `A / B / C / D`, `REVERT`, `FILL`, `UNDO`, `INIT` (Preset Factory e Preset Utente `.osb`), drag-and-drop diretto verso DAW (`WAV>` / `MID>`), `MIDI` Out e preset controller, `PRO` HUD, `THEME` (13 skin hardware), `VIZ` (`OFF / SUB / RAVE`) e Guida (`?`).
- **Colonne Sinistra e Destra (8 Channel Strip):** Canali 1-4 a sinistra (`KICK`, `SNARE`, `HATS`, `TOM`), Canali 5-8 a destra (`PERC1`, `PERC2`, `BASS1`, `BASS2`). Ogni strip include fader volume verticale, meter ottico con peak-hold, `M` (Mute), `S` (Solo), `VAR` (Auto-Variation), `H` (Humanize), `LFO`, `FLIP` (Faccia A parametri synth / Faccia B Pan e parametri secondari), 4 slot rapidi (`1 | 2 | 3 | 4`) e 4 potenziometri principali.
- **Core Centrale (Status 1U + Schermo 3U):** Commutabile tra `SEQ`, `MATRIX`, `MIX`, `LFO`, `SMPL` (Sampler A/B), `CHAOS` (pad X-Y) e `SCOPE`.
- **Barra Inferiore (3 Bay Simmetriche):** `SAMPLER A` (sinistra), sezione `MASTER` + fader `OUT` + meter GR e L/R (centro), `SAMPLER B` (destra).
- **PRO HUD Overlay (`Tab` o `PRO`):** Cockpit a tutto schermo in 3 tab (`SEQ PRO` a 64 step con lane Velocity / Probability / Micro-Timing / Acid; `SAMPLER PRO` con waveform estesa e gate euclideo; `CHAOS X-Y`).

### Ergonomia Potenziometri e Controlli

| Gesto | Azione |
|-------|--------|
| Trascinamento | Regolazione standard |
| `Shift + Drag` | Precisione fine |
| `Alt + Drag` | Spring-Back (torna al valore iniziale al rilascio) |
| Doppio click | Reset al valore musicale di default |
| Rotella mouse | Micro-regolazione |
| `Click Destro` su knob | MIDI CC Learn in 1 click (`Shift + Click Destro` cancella) |
| `Shift + Click` su `THEME` | Menu diretto con tutti i 13 temi hardware |

---

## 4. Le 8 Voci Sintetizzate

| Ch | Voce | Parametri Principali | Caratteristiche |
|----|------|----------------------|-----------------|
| 1 | **KICK** | `TUNE`, `DECAY`, `PUNCH`, `PITCHENV`, `DRIVE`, `SUB` | Pitch envelope a 2 stadi, sub a 34 Hz, drive 2x oversampled, pilota il sidechain di bassi ed FX. |
| 2 | **SNARE** | `TUNE`, `DECAY`, `SNAP`, `NOISE` | Corpo intonato + snap high-pass da 14 ms, rotazione deterministica del noise, de-click 1.8 ms su retrigger. |
| 3 | **HATS** | `DECAY`, `TONE`, `BODY` | 6 onde quadre inarmoniche stile TR-808 band-limited sotto Nyquist + HPF 12 dB/oct legato a TONE. |
| 4 | **TOM** | `TUNE`, `DECAY`, `PITCHENV`, `ATTACK` | Sweep pitch a 2 stadi con transiente punch e corpo LP analogico. |
| 5 | **PERC1** | `TUNE`, `DECAY`, `DETUNE`, `DRIVE` | Percussione metallica FM/ring-mod con drive 2x oversampled. Inviata a SpiralFx. |
| 6 | **PERC2** | `TUNE`, `DECAY`, `NOISE`, `PITCH` | Percussione mista tonale + noise filtrato. Inviata a SpiralFx. |
| 7 | **BASS1** | `CUTOFF`, `RESO`, `ENVMOD`, `DECAY`, `ACCENT` | Basso 303 diode ladder (4x oversampled) con sub e sidechain dal kick (`SC_BASS1`). |
| 8 | **BASS2** | `CUTOFF`, `RESO`, `ENVMOD`, `DECAY`, `ACCENT` | Acid 303 diode ladder (4x oversampled + HPF 2 poli 135 Hz, accumulo condensatore, slide asimmetrico, sidechain `SC_BASS2`). |

---

## 5. Sequencer, Poliritmi, Scene e Beat LFO

- **Lunghezza per Canale (`1..64` step):** Usa `1B..4B` oppure rotella / `Shift+Click` / `Alt+Click` su `LEN` per poliritmi dispari (es. `11S`, `13S`, `15S`).
- **Swipe-to-Paint:** Trascina col tasto sinistro per disegnare step ON/OFF, col destro per cancellare, `Shift + Drag` verticale per disegnare la velocity (`1..127`).
- **Attributi 303 (Bass1 e Bass2):** Per ogni step: `SLD` (Slide), `ACC` (Accent), `OCT+` (`Shift+Click` su ACC), `OCT-` (`Cmd/Ctrl+Click` su ACC) e offset in semitoni (`-24..+24`).
- **Acid Scale Lock (`PHR23`, `DMIN`, `HYP2`, `DIM`):** Vincola i randomizzatori `RND` e `ACID` a scale underground.
- **Quick-Jam Slot (`1 | 2 | 3 | 4`):** Click richiama il groove del canale, `Shift+Click` salva il pattern corrente nello slot (salvato nello stato DAW e nei `.osb`), `Alt+Click` genera una variazione.
- **Scene (`A / B / C / D`) e `REVERT`:** `Shift+Click` salva sia i pattern sia le posizioni di tutti i potenziometri synth/FX. Il click accoda il cambio quantizzato (`QNT: 1B / 1/4 / OFF`). `REVERT` (`V` o `Alt+Scene`) ripristina pattern e knob al successivo confine quantizzato.
- **Auto-Variation (`VAR`) e Modo `AUTO`:** `VAR` alterna variazioni e fill su frasi da 64 battute; `AUTO` evolve i pattern attorno all'ancora catturata (`MUTATION`, `DRIFT`).
- **Banco LFO Beat-Synced (`LFO`):** 8 LFO indipendenti agganciati al clock PPQ (`1/2B`..`32B`, forme `SIN / TRI / UP / DN`, escursione limitata al 50% per restare musicale, 2 target per canale).

---

## 6. Dual Sampler A/B, SpiralFx, Chaosillator e Master Chain

- **Dual Sampler A & B:** Ogni deck integra 8 one-shot procedurali Tekno DNA (`WHISTLE_98`, `SIREN_23`, `RADIO_VOX`, `ACID_GLITCH`, `IND_CLANG`, `LASER_8B`, `TRAIN_HRN`, `METAL_SCRP`) piu caricamento lock-free di WAV/AIFF custom (fino a 8 s con `DROP WAV` o drag-and-drop sulla finestra). Include gate euclideo, grit/riduzione sample rate stile Akai S950, click-to-slice, reverse, stutter 1/16 e ducking da kick.
- **SpiralFx (`SPIRAL` + `DRV`):** Jet Flanger + dub delay 3/16 gated + distorsione alimentato esclusivamente da `PERC1`, `PERC2`, `SAMPLER A` e `SAMPLER B`. Click: throw di 2 beat; `Shift+Click`: latch.
- **Chaosillator X-Y (`CHAOS`):** 4 modalita (`FILT`, `DUB`, `CRUSH`, `GATE`) con routing esclusivo (`MASTER`, `DRUMS`, `BASS`, `CHAOS` o singolo canale `KICK..BASS2`), rampe anti-click 10 ms e `HOLD`.
- **Controlli Master:** `DRIVE` (Mackie 1202 2x oversampled), `DELAY` (libero o sync `1/4`..`1/32` + `DUB` throw momentaneo), `REVERB` (plate), `COMP` (glue bus con SC HPF 65 Hz), `MONO <120` (Side HPF LR4), `TIGHT` (mono fold 150 Hz + HPF 40 Hz + decay percussioni piu corti), Isolatore DJ 3 bande LR4 (`LOW / MID / HIGH`), filtro bipolare `WASH`, `KILL SUB` momentaneo, fader `OUT` e True-Peak Limiter `-0.3 dBTP`.

---

## 7. Mappatura MIDI e Controllo Live

### Note MIDI in Ingresso

| Destinazione | Canale MIDI | Note |
|--------------|-------------|------|
| Batteria (`Kick`, `Snare`, `Hats`, `Tom`, `Perc1`, `Perc2`) | Qualsiasi canale tranne 1, 2, 16 | `36`, `38`, `42`, `45`, `48`, `50` |
| `Bass1` (Offbeat 303) | Canale 1 | Qualsiasi nota (`0..127`) |
| `Bass2` (Acid 303) | Canale 2 | Qualsiasi nota (`0..127`) |

### Controllo Performance su Canale MIDI 16

| Nota MIDI Ch 16 | Azione |
|-----------------|--------|
| `36..43` | Toggle Mute canali `1..8` |
| `44..51` | Toggle Solo canali `1..8` |
| `52..55` | Accoda Scene `A..D` |
| `56` | Toggle Fill 1 battuta (salva il pattern corrente e parte alla battuta successiva) |
| `57` | Toggle Play/Stop interno |

### MIDI CC Learn e Preset Controller

- Click destro su qualsiasi potenziometro per associare un CC hardware; le mappature vengono salvate nello stato DAW e nei preset `.osb` e aggiornate a 60 Hz anche a finestra chiusa.
- Click destro sul tasto **`MIDI`** in alto per preset pronti in 1 click: `Standard / Generic 16-Knob`, `Novation LaunchControl XL`, `Akai MidiMix` e `Live 303 + Master`.
- I template per Ableton Live (`UserConfiguration.txt`) e le mappe generiche CSV/JSON sono nella cartella `daw-templates/`.

---

## 8. Export, Preset e Preferenze Globali

- **Drag & Drop diretto verso DAW (`WAV>` / `MID>`):**
  - Trascina **`WAV>`** (tasto sinistro) per esportare un loop WAV stereo 24-bit da 4 battute renderizzato 1:1 attraverso tutta la catena Master FX, Sampler A/B, SpiralFx e BeatLFO.
  - Click destro su **`WAV>`** per esportare gli stem stereo 24-bit separati (`01_KICK..08_BASS2`, piu `09_SAMPLER_A` e `10_SAMPLER_B` quando attivi).
  - Trascina **`MID>`** per esportare un file MIDI da 4 battute (Batteria su Ch 10, Bass1 su Ch 1, Bass2 su Ch 2) comprensivo di swing, micro-timing e attributi 303 (slide/accent/ottava).
- **Preset Utente (`.osb`):** Dal menu **`INIT`** puoi salvare e caricare preset completi `.osb`. I file salvati in `~/Documents/OldSchoolBox/Presets/` compaiono direttamente nel menu `INIT` per il richiamo in 1 click (piu `Open Presets Folder`).
- **Preferenze Utente Globali:** **Theme**, **VIZ** e **Zoom finestra** vengono salvati automaticamente in `OldSchoolBox/OldSchoolBox.settings` e mantenuti su ogni nuova istanza e sessione DAW.

---

## 9. Scorciatoie da Tastiera (QWERTY)

| Tasto | Azione |
|-------|--------|
| `Space` | Play / Stop interno |
| `1` .. `8` | Mute quantizzato canali 1..8 |
| `Q / W / E / R` | Accoda Scene A / B / C / D |
| `F` | Arma Fill di 1 battuta |
| `V` | `REVERT` quantizzato |
| `C` | Attiva / disattiva Sampler A (`CHAOS`) |
| `K` | Toggle `KILL SUB` |
| `T` | Tap Tempo (in Standalone o a DAW ferma) |
| `Su / Giu` | Volume canale selezionato +/-2% (`Shift`: +/-8%) |
| `Tab` / `Esc` | Apri / chiudi `PRO HUD` |
| `Cmd/Ctrl + Z` | Undo sequencer (`Shift + Cmd/Ctrl + Z`: Redo) |
