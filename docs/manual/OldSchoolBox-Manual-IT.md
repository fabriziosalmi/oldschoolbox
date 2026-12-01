---
title: "OldSchoolBox MKII"
subtitle: "Groovebox Procedurale Acid & Free Tekno a 8 Canali - Manuale di Riferimento"
version: "0.8.7"
author: "Fabrizio Salmi (fabrizio.salmi@gmail.com)"
date: "2026-12-01"
lang: it
toc_title: "Indice"
cover_image: "screenshot.png"
spec_strip: "8 Voci · Dual Sampler A/B · 91 Parametri APVTS · VST3 / AU (Osb0/Fblb) / Standalone · MIT"
---

# 1. Panoramica di Sistema e Architettura Audio

OldSchoolBox MKII e una groovebox procedurale Acid e Free Tekno multipiattaforma costruita su JUCE 8. Tutte le 6 voci percussive ed entrambi i bassi 303 sono sintetizzati in tempo reale da zero, affiancati da due bus sampler underground indipendenti (`SAMPLER A` e `SAMPLER B`), un'unita dub dedicata `SpiralFx`, un pad performance X-Y `Chaosillator`, un banco di 8 LFO beat-synced e una catena master da sound system.

## 1.1 Specifiche Tecniche

| Specifica | Valore |
|-----------|--------|
| Versione | `v0.8.7 MKII` |
| Formati Plugin | VST3, Audio Unit (`aumu Osb0 Fblb` su macOS), App Standalone |
| Architetture Supportate | macOS Universal (`arm64` + `x86_64`), Windows (`x64` e `ARM64`, runtime MSVC statico), Linux (`x86_64` e `arm64`) |
| Layout Bus di Uscita | 1 Bus Stereo Principale (`Main`) + 8 Bus Aux Stereo Opzionali (`Kick, Snare, Hats, Tom, Perc1, Perc2, Bass1, Bass2`) |
| Parametri Automabili | 91 parametri APVTS (smoothing per-sample 10 ms, zero zipper noise) |
| Risoluzione Sequencer | 1..64 step per canale (poliritmi indipendenti), sub-block splitting accurato al singolo campione |
| Protezione Anti-Click | Rampe lineari 5 ms su Mute/Solo/`TIGHT`/`MONO <120`, 10 ms su Isolatore e Pad X-Y, 12 ms su `KILL SUB` |
| Sicurezza Real-Time | Zero allocazioni heap (`operator new`) in `processBlock`, atomici lock-free tra UI e audio |
| Ceiling di Uscita | `-0.3 dBTP` (`0.966` lineare) True-Peak soft limiter 2x |

## 1.2 Flusso del Segnale

```text
[8 Voci Sintetizzate: Kick, Snare, Hats, Tom, Perc1, Perc2, Bass1, Bass2]
  -> Volume per voce & Pan Equal-Power (-3 dB) + rampa anti-click 5 ms Mute/Solo
  -> Crossover Mono per voce (< 300 Hz, oppure < 150 Hz in modalita TIGHT)
  -> Uscite Aux Stereo Opzionali (Bus 1..8) + Somma sul Bus Stereo Main
  -> Master Drive ("Mackie 1202 Redline", saturazione asimmetrica 2x oversampled)
  -> Dual Sampler A & B (8 banchi Tekno DNA + WAV/AIFF custom <= 8 s, ducking da Kick)
  -> SpiralFx (Jet Flanger + dub delay 3/16 gated + drive da Perc1/Perc2/Sampler)
  -> Master Delay (tape delay cubico Hermite 4 punti, libero o sync BPM, HPF 300 Hz, LP 6 kHz, DUB THROW)
  -> Master Reverb (Freeverb plate, HPF ingresso 160 Hz, HPF wet 250 Hz, ducking da Kick)
  -> DC Blocker Master 8 Hz -> Glue Compressor (SC HPF 65 Hz, detector RMS+Peak)
  -> M/S Mono-Maker LR4 24 dB/oct (Side HPF @ 120 Hz) + TIGHT low-cut 40 Hz
  -> Chaosillator X-Y Pad (su MASTER oppure routing esclusivo su DRUMS / BASS / CHAOS / singolo canale)
  -> Isolatore DJ 3 Bande LR4 (LOW <250 Hz / MID 250..2500 Hz / HIGH >2500 Hz)
  -> Filtro DJ WASH Bipolare (SVF LP <-> Bypass <-> HP) + KILL SUB momentaneo (HPF 24 dB/oct @ 120 Hz)
  -> Fader Uscita Master (OUT, 0..1.25) -> True-Peak Limiter (-0.3 dBTP)
  -> Output Analyzer (meter L/R Peak+RMS, meter GR, oscilloscopio CRT phase-locked, spettro 8 bande)
```

---

# 2. Installazione e Primo Avvio

## 2.1 macOS (Universal: Apple Silicon & Intel)

1. Scarica `OldSchoolBox-v0.8.7-macOS-universal.dmg` (o `.zip`) da GitHub Releases.
2. Apri il DMG e trascina `OldSchoolBox.app` dentro `/Applications`.
3. Copia `Plugins/OldSchoolBox.vst3` in `~/Library/Audio/Plug-Ins/VST3/`.
4. Copia `Plugins/OldSchoolBox.component` in `~/Library/Audio/Plug-Ins/Components/`.
5. Riesegui la scansione plugin nella DAW. Puoi verificare l'Audio Unit da Terminale con `auval -v aumu Osb0 Fblb`.

## 2.2 Windows (x64 & ARM64)

1. Estrai `OldSchoolBox-v0.8.7-Windows-x64.zip` (o `ARM64.zip`). Il runtime MSVC e linkato staticamente (non serve alcun redistributable).
2. Avvia `OldSchoolBox.exe` per l'uso Standalone.
3. Copia `OldSchoolBox.vst3` in `C:\Program Files\Common Files\VST3\`.

## 2.3 Linux (x86_64 & arm64)

1. Estrai `OldSchoolBox-v0.8.7-Linux-x86_64.tar.gz` (o `arm64.tar.gz`).
2. Avvia `./OldSchoolBox` per l'uso Standalone.
3. Copia `OldSchoolBox.vst3` in `~/.vst3/`.

## 2.4 Stato Iniziale

All'apertura OldSchoolBox parte a **160 BPM con il Kick in Solo**, pronto per il soundcheck immediato. In DAW segue tempo e trasporto via `AudioPlayHead`; a DAW ferma o in Standalone usa `PLAY` (`Space`) e Tap Tempo (`T`).

---

# 3. Interfaccia Hardware ed Ergonomia

## 3.1 Zone dell'Interfaccia

- **Barra Superiore:** `PLAY/STOP`, BPM, Quantizzazione (`QNT: 1B / 1/4 / OFF`), Scene `A / B / C / D`, `REVERT`, `FILL`, `UNDO`, `INIT` (Factory e Preset Utente `.osb`), drag-and-drop `WAV>` / `MID>`, `MIDI` Out e preset controller, overlay `PRO` HUD, `THEME`, `VIZ` e Guida (`?`).
- **8 Channel Strip (4 Sinistra + 4 Destra):** A sinistra `KICK`, `SNARE`, `HATS`, `TOM`; a destra `PERC1`, `PERC2`, `BASS1`, `BASS2`. Ogni strip integra fader Volume verticale, meter ottico Peak-Hold, `M` (Mute), `S` (Solo), `VAR`, `H`, `LFO`, `FLIP` (Faccia A synth / Faccia B Pan e parametri secondari), 4 slot Quick-Jam (`1 | 2 | 3 | 4`) e 4 potenziometri principali.
- **Core Centrale (Status 1U + Schermo 3U):** Schermate `SEQ`, `MATRIX`, `MIX`, `LFO`, `SMPL` (Sampler A/B), `CHAOS` (pad X-Y) e `SCOPE`.
- **Barra Inferiore (3 Bay Simmetriche 416 px):** `SAMPLER A` (sinistra), `MASTER` FX + fader `OUT` + meter GR/L/R (centro), `SAMPLER B` (destra).
- **PRO HUD Overlay (`Tab` / `PRO`):** Cockpit ridimensionabile a 3 tab (`SEQ PRO` 64 step, `SAMPLER PRO` waveform estesa e gate euclideo, `CHAOS X-Y`).

## 3.2 Gesti su Potenziometri, Fader e Controlli

| Gesto | Comportamento |
|-------|---------------|
| Trascinamento | Regolazione continua standard |
| `Shift + Drag` | Precisione fine |
| `Alt + Drag` | Spring-Back (torna al valore di partenza al rilascio del mouse) |
| Doppio click | Reset al valore musicale di default |
| Rotella mouse | Micro-regolazione diretta sotto il cursore |
| `Click Destro` su knob | MIDI CC Learn in 1 click (`Shift + Click Destro` rimuove il binding) |
| `Shift + Click` su `M` | Mute istantaneo (ignora il confine `QNT`) |
| `Click Destro` su Header Strip | Apre il generatore di ritmi Euclidei per il canale |
| `Shift + Click` su `THEME` | Menu con tutti i 13 temi hardware |

## 3.3 Temi Hardware (13 Skin) ed Effetti Visivi

Temi disponibili: `OBSIDIAN`, `TR-909`, `ACID 303`, `CRT-98`, `SPIRAL`, `PIANO LED`, `PORCELAIN`, `GAMEBOY`, `MIAMI 84`, `AMBER 82`, `TOXIC BIO`, `SAKURA`, `GOLD MK2`.

Gli effetti visivi (`VIZ`) girano al 100% sul thread UI a 60 FPS senza alcun costo sul thread audio (`VIZ OFF`, `VIZ SUB`, `VIZ RAVE`). **Theme**, **VIZ** e **Zoom finestra** (`65%..200%`) vengono salvati globalmente in `OldSchoolBox/OldSchoolBox.settings` e ripristinati automaticamente ad ogni nuova istanza.

---

# 4. Motore Sonoro (8 Voci Sintetizzate)

1. **KICK (`KickVoice`):** Pitch envelope a 2 stadi (5 ms snap + 60 ms body), sub-oscillatore a mezza frequenza (`34 Hz` floor), corpo 2x oversampled + drive asimmetrico `fastTanh`, transiente click HP 3 kHz, LP uscita 12 kHz. Pilota i due sidechain sui bassi (`SC_BASS1`, `SC_BASS2`) e il ducking Master FX.
2. **SNARE (`SnareVoice`):** Corpo intonato con pitch sweep, transiente snap HP da 14 ms, noise band-pass 2-10 kHz con rotazione deterministica del seed, de-click 1.8 ms su retrigger, saturazione `fastTanh`, LP 14 kHz.
3. **HATS (`HatsVoice`):** 6 onde quadre inarmoniche stile TR-808 band-limited (polyBLEP + guardia Nyquist, rapporti `1.0, 1.4471, 1.6818, 1.9265, 2.5028, 3.7594`), doppio inviluppo ring/body, strato noise 6-16 kHz, HPF risonante 12 dB/oct legato a TONE.
4. **TOM (`TomVoice`):** Pitch sweep a 2 stadi (15 ms + 60 ms), click HP 1.5 kHz + transiente punch di seconda armonica, corpo LP 8 kHz, saturazione `fastTanh`.
5. **PERC 1 (`Perc1Voice`):** Doppio oscillatore sinusoidale inarmonico FM/ring-mod con sweep pitch 8 ms, bandpass 800 Hz-12 kHz, drive `fastTanh` 2x oversampled. Inviata a `SpiralFx`.
6. **PERC 2 (`Perc2Voice`):** Pitch sweep a 2 stadi (8 ms + 40 ms), noise band-pass 1-8 kHz con inviluppo piu rapido, corpo tonale LP 10 kHz. Inviata a `SpiralFx`.
7. **BASS 1 (`BassVoice` - Offbeat 303):** Diode ladder ZDF 18 dB/oct 4x oversampled con decimatore FIR windowed-sinc a 96 tap, mix saw+sub, compensazione sub-bass sulla risonanza, inviluppo risonanza accent, sidechain da kick (`SC_BASS1`).
8. **BASS 2 (`BassVoice` - Acid 303):** Diode ladder ZDF 4x oversampled con HPF 2 poli 135 Hz per tagli acid taglienti, shaper quadra asimmetrico, accumulo condensatore su legato, slide asimmetrico, seed fisso di tolleranza componenti per render bit-identici, sidechain da kick (`SC_BASS2`).

---

# 5. Sequencer, Poliritmi, Scene e Modulazione

## 5.1 Step Sequencer e Poliritmi

- **Lunghezze (`1..64` step):** Indipendenti per canale. Click su `LEN` per `1B / 2B / 3B / 4B`, oppure rotella / `Shift+Click` / `Alt+Click` per poliritmi dispari (`11S`, `13S`, `15S`, ecc.).
- **Swipe-to-Paint:** Trascina col sinistro per accendere/spegnere step, col destro per cancellare, `Shift + Drag` verticale per disegnare la velocity (`1..127`).
- **Lane per Step (`SEQ` / `SEQ PRO`):** Velocity (`1..127`), Probability (`0..100%`), Micro-Timing (`-50..+50%` di un sedicesimo) e attributi 303 (`SLD`, `ACC`, `OCT+`, `OCT-`, offset semitoni `-24..+24`).
- **Quick-Jam Slot (`1 | 2 | 3 | 4`):** Preset di pattern per canale gestiti nel processor (sopravvivono a chiusura/riapertura editor, reload DAW e file `.osb`). Click carica lo slot; `Shift+Click` salva il pattern corrente come custom; `Alt+Click` genera una variazione.

## 5.2 Acid Scale Lock

Vincola i randomizzatori `RND` e `ACID` dei bassi a intervalli underground (semitoni dalla tonica):

| Scala | Intervalli in Semitoni |
|-------|------------------------|
| `PHR23` | `0, 1, 3, 5, 7, 8, 10, 12` |
| `DMIN` | `0, 2, 3, 5, 7, 10, 12` |
| `HYP2` | `0, 1, 12` |
| `DIM` | `0, 3, 6, 9, 12` |

## 5.3 Scene (`A..D`), Quantizzazione, `REVERT`, `FILL` e `AUTO`

- **Quantize (`QNT`):** `1B` (inizio battuta), `1/4` (quarto) o `OFF` (immediato). Si applica a Mute, cambio Scene e `REVERT`.
- **Scene (`A / B / C / D`):** `Shift+Click` cattura sia gli 8 pattern del sequencer sia tutti i parametri APVTS (`sceneParams`). Il click accoda il cambio quantizzato.
- **Snap-Back (`REVERT` / `V` / `Alt+Scene`):** Ripristina pattern e knob salvati della scena attiva al successivo confine quantizzato.
- **Fill di 1 Battuta (`FILL` / `F` / MIDI Ch16 Nota 56):** Cattura `preFillSnapshot`, esegue 1 battuta di fill alla battuta successiva e ripristina il pattern originale subito dopo.
- **Factory Presets (5):** `Detroit Techno`, `Acid House`, `UK Garage`, `Industrial`, `Minimal`.

## 5.4 Banco LFO Beat-Synced (`BeatLfoBank`)

8 LFO indipendenti per canale agganciati al clock PPQ (`1/2B`..`32B`), con escursione limitata al `50%` del range per restare sempre musicali.

- **Rate:** `1/2B`, `1B`, `2B`, `4B`, `8B`, `16B`, `32B`
- **Forme d'Onda:** `SIN`, `TRI`, `UP`, `DN`

| Ch | Canale | Target Primario | Target Secondario |
|----|--------|-----------------|-------------------|
| 1 | **Kick** | `TUNE` | `DECAY` |
| 2 | **Snare** | `TUNE` | `SNAP` |
| 3 | **Hats** | `DECAY` | `TONE` |
| 4 | **Tom** | `TUNE` | `DECAY` |
| 5 | **Perc1** | `TUNE` | `DRIVE` |
| 6 | **Perc2** | `TUNE` | `PITCH` |
| 7 | **Bass1** | `CUTOFF` | `RES` |
| 8 | **Bass2** | `CUTOFF` | `RES` |

---

# 6. Dual Sampler A/B, SpiralFx, Chaosillator e Master Chain

- **Dual Sampler A & B (`ChaosSampleBus`):** Due bus sampler indipendenti selezionabili con `[A | B]` in `SMPL` e `SAMPLER PRO`.
  - **Banchi:** `WHISTLE_98`, `SIREN_23`, `RADIO_VOX`, `ACID_GLITCH`, `IND_CLANG`, `LASER_8B`, `TRAIN_HRN`, `METAL_SCRP`, `CUSTOM_WAV`
  - **Modalita Loop:** `LOOP`, `LOOP 1/4`, `LOOP 1/2`, `LOOP 1B`, `LOOP 2B`
  - **Sample Custom:** Carica WAV/AIFF (fino a 8 s) tramite `DROP WAV` o drag-and-drop sulla finestra. Decodifica off-thread e swap lock-free; i percorsi file vengono salvati nello stato DAW e nei preset `.osb`.
  - **Catena DSP:** HPF 24 dB/oct 400 Hz + bandpass megafono, grit/riduzione sample rate Akai S950 + LP analogico 13.5 kHz, gate euclideo 1/16, click-to-slice, reverse, stutter 1/16 momentaneo e ducking da kick.
- **SpiralFx (`SPIRAL` + `DRV`):** Jet Flanger beat-synced + dub delay 3/16 gated + overdrive alimentato esclusivamente da `PERC1`, `PERC2`, `SAMPLER A` e `SAMPLER B`. Click = throw 2 beat; `Shift+Click` = latch.
- **Chaosillator X-Y Pad:**
  - **Modalita:** `FILT`, `DUB`, `CRUSH`, `GATE`
  - **Target Esclusivi:** `MASTER`, `DRUMS`, `BASS`, `CHAOS`, `KICK`, `SNARE`, `HATS`, `TOM`, `PERC1`, `PERC2`, `BASS1`, `BASS2`
  - Supporta tocco momentaneo o `HOLD` con rampe anti-click da 10 ms.

---

# 7. Implementazione MIDI e Preset Controller Hardware

## 7.1 Mappa Note in Ingresso

| Destinazione | Canale MIDI | Numeri Nota |
|--------------|-------------|-------------|
| Batteria (`Kick`, `Snare`, `Hats`, `Tom`, `Perc1`, `Perc2`) | Qualsiasi canale tranne `1`, `2`, `16` | `36`, `38`, `42`, `45`, `48`, `50` |
| `Bass1` (Offbeat 303) | Canale `1` | `0..127` |
| `Bass2` (Acid 303) | Canale `2` | `0..127` |

## 7.2 Controllo Live su Canale MIDI 16

| Nota MIDI Ch 16 | Azione |
|-----------------|--------|
| `36..43` | Toggle Mute per Canali `1..8` (`Kick..Bass2`) |
| `44..51` | Toggle Solo per Canali `1..8` (`Kick..Bass2`) |
| `52..55` | Accoda Scene `A..D` |
| `56` | Toggle Fill 1 battuta (cattura `preFillSnapshot` e parte su `currentBar + 1`) |
| `57` | Toggle Play / Stop Interno |

## 7.3 Preset MIDI CC Integrati

Click destro su **`MIDI`** nella barra superiore per caricare un preset controller in 1 click (le mappature persistono nello stato DAW e si aggiornano a 60 Hz anche a finestra chiusa). Template Ableton Live (`UserConfiguration.txt`) e mappe CSV/JSON generiche sono in `daw-templates/`.

### Standard / Generic 16-Knob

| CC | ID Parametro | CC | ID Parametro |
|----|--------------|----|--------------|
| CC 102 | `vol_0` | CC 23 | `bass1_reso` |
| CC 103 | `vol_1` | CC 24 | `bass1_envmod` |
| CC 104 | `vol_2` | CC 25 | `bass1_decay` |
| CC 105 | `vol_3` | CC 26 | `bass1_accent` |
| CC 106 | `vol_4` | CC 27 | `bass2_cutoff` |
| CC 107 | `vol_5` | CC 28 | `bass2_reso` |
| CC 108 | `vol_6` | CC 29 | `bass2_envmod` |
| CC 109 | `vol_7` | CC 30 | `bass2_decay` |
| CC 14 | `kick_tune` | CC 31 | `bass2_accent` |
| CC 15 | `kick_decay` | CC 40 | `master_drive` |
| CC 16 | `kick_punch` | CC 41 | `comp_amount` |
| CC 17 | `kick_drive` | CC 42 | `dj_filter` |
| CC 18 | `kick_pitchenv` | CC 43 | `delay_mix` |
| CC 19 | `kick_sub` | CC 44 | `delay_fb` |
| CC 20 | `snare_tune` | CC 45 | `reverb_mix` |
| CC 21 | `snare_snap` | CC 46 | `reverb_size` |
| CC 22 | `bass1_cutoff` | CC 47 | `master_vol` |

### Novation LaunchControl XL

| CC | ID Parametro | CC | ID Parametro |
|----|--------------|----|--------------|
| CC 77 | `vol_0` | CC 29 | `bass1_cutoff` |
| CC 78 | `vol_1` | CC 30 | `bass1_reso` |
| CC 79 | `vol_2` | CC 31 | `bass1_envmod` |
| CC 80 | `vol_3` | CC 32 | `bass1_decay` |
| CC 81 | `vol_4` | CC 33 | `bass2_cutoff` |
| CC 82 | `vol_5` | CC 34 | `bass2_reso` |
| CC 83 | `vol_6` | CC 35 | `bass2_envmod` |
| CC 84 | `vol_7` | CC 36 | `bass2_decay` |
| CC 13 | `kick_tune` | CC 49 | `master_drive` |
| CC 14 | `kick_decay` | CC 50 | `comp_amount` |
| CC 15 | `kick_punch` | CC 51 | `dj_filter` |
| CC 16 | `kick_drive` | CC 52 | `delay_mix` |
| CC 17 | `snare_tune` | CC 53 | `delay_fb` |
| CC 18 | `snare_snap` | CC 54 | `reverb_mix` |
| CC 19 | `hats_decay` | CC 55 | `chaos_grit` |
| CC 20 | `hats_tone` | CC 56 | `master_vol` |

### Akai MidiMix

| CC | ID Parametro | CC | ID Parametro |
|----|--------------|----|--------------|
| CC 19 | `vol_0` | CC 17 | `kick_punch` |
| CC 23 | `vol_1` | CC 21 | `kick_sub` |
| CC 27 | `vol_2` | CC 25 | `hats_decay` |
| CC 31 | `vol_3` | CC 29 | `hats_tone` |
| CC 49 | `vol_4` | CC 47 | `bass1_envmod` |
| CC 53 | `vol_5` | CC 51 | `bass1_decay` |
| CC 57 | `vol_6` | CC 55 | `bass2_envmod` |
| CC 61 | `vol_7` | CC 59 | `bass2_decay` |
| CC 62 | `master_vol` | CC 18 | `master_drive` |
| CC 16 | `kick_tune` | CC 22 | `comp_amount` |
| CC 20 | `kick_decay` | CC 26 | `dj_filter` |
| CC 24 | `kick_drive` | CC 30 | `delay_mix` |
| CC 28 | `snare_snap` | CC 48 | `delay_fb` |
| CC 46 | `bass1_cutoff` | CC 52 | `reverb_mix` |
| CC 50 | `bass1_reso` | CC 56 | `chaos_vol` |
| CC 54 | `bass2_cutoff` | CC 60 | `chaos_b_vol` |
| CC 58 | `bass2_reso` | | |

### Live 303 + Master

| CC | ID Parametro | CC | ID Parametro |
|----|--------------|----|--------------|
| CC 70 | `bass1_cutoff` | CC 78 | `kick_tune` |
| CC 71 | `bass1_reso` | CC 79 | `kick_drive` |
| CC 72 | `bass1_envmod` | CC 80 | `master_drive` |
| CC 73 | `bass1_decay` | CC 81 | `comp_amount` |
| CC 74 | `bass2_cutoff` | CC 82 | `dj_filter` |
| CC 75 | `bass2_reso` | CC 83 | `delay_mix` |
| CC 76 | `bass2_envmod` | CC 84 | `reverb_mix` |
| CC 77 | `bass2_decay` | CC 85 | `master_vol` |


---

# 8. Export, Preset Utente e Scorciatoie Tastiera

## 8.1 Drag & Drop diretto verso DAW ed Export Stems

- **Trascina `WAV>` (sinistro):** Renderizza in 2 passaggi seamless un loop WAV stereo 24-bit da 4 battute **1:1 attraverso tutta la catena Master FX, Dual Sampler A/B, SpiralFx e BeatLFO**.
- **Click destro `WAV>`:** Esporta stem stereo 24-bit da 4 battute nella cartella scelta: `01_KICK..08_BASS2` piu `09_SAMPLER_A` e `10_SAMPLER_B` quando attivi.
- **Trascina `MID>` (sinistro):** Esporta un file MIDI Standard da 4 battute (Batteria Ch 10, Bass1 Ch 1, Bass2 Ch 2) con `SWING` globale, micro-timing per step e attributi 303 (slide/accent/ottava).

## 8.2 Preset Utente (`.osb`)

Apri **`INIT`** per salvare/caricare snapshot completi `.osb` (parametri APVTS, sequencer 8 tracce, 4 scene + knob scene, 8 BeatLFO, Quick-Jam custom, mappature MIDI CC, stato Chaosillator e percorsi WAV custom Sampler). I file in `~/Documents/OldSchoolBox/Presets/` compaiono direttamente nel menu `INIT` in 1 click.

## 8.3 Scorciatoie Tastiera (QWERTY)

| Tasto | Azione |
|-------|--------|
| `Space` | Play / Stop interno |
| `1` .. `8` | Mute quantizzato Canali 1..8 |
| `Q / W / E / R` | Accoda Scene `A / B / C / D` |
| `F` | Arma Fill 1 battuta alla battuta successiva |
| `V` | `REVERT` quantizzato |
| `C` | Attiva / disattiva Sampler A (`CHAOS`) |
| `K` | Toggle `KILL SUB` |
| `T` | Tap Tempo (media mobile 4 tap, Standalone / host fermo) |
| `[` / `]` | Ruota il pattern del canale selezionato a Sinistra / Destra di 1 step |
| `Su / Giu` | Volume canale selezionato +/-2% (`Shift`: +/-8%) |
| `Tab` / `Esc` | Apri / chiudi overlay `PRO HUD` |
| `Cmd/Ctrl + Z` | Undo sequencer (`Shift + Cmd/Ctrl + Z`: Redo) |

---

# 9. Riferimento Completo Parametri APVTS (91 Parametri)

### Mixer (Channels 1-8)

| Parametro | ID APVTS | Tipo | Range | Default |
|-----------|----------|------|-------|---------|
| Kick Volume | `vol_0` | Float | 0.0 .. 1.0 | `0.8` |
| Snare Volume | `vol_1` | Float | 0.0 .. 1.0 | `0.8` |
| Hats Volume | `vol_2` | Float | 0.0 .. 1.0 | `0.8` |
| Tom Volume | `vol_3` | Float | 0.0 .. 1.0 | `0.8` |
| Perc1 Volume | `vol_4` | Float | 0.0 .. 1.0 | `0.8` |
| Perc2 Volume | `vol_5` | Float | 0.0 .. 1.0 | `0.8` |
| Bass1 Volume | `vol_6` | Float | 0.0 .. 1.0 | `0.8` |
| Bass2 Volume | `vol_7` | Float | 0.0 .. 1.0 | `0.8` |
| Kick Pan | `pan_0` | Float | 0.0 (L) .. 0.5 (C) .. 1.0 (R) | `0.5` |
| Snare Pan | `pan_1` | Float | 0.0 (L) .. 0.5 (C) .. 1.0 (R) | `0.5` |
| Hats Pan | `pan_2` | Float | 0.0 (L) .. 0.5 (C) .. 1.0 (R) | `0.5` |
| Tom Pan | `pan_3` | Float | 0.0 (L) .. 0.5 (C) .. 1.0 (R) | `0.5` |
| Perc1 Pan | `pan_4` | Float | 0.0 (L) .. 0.5 (C) .. 1.0 (R) | `0.5` |
| Perc2 Pan | `pan_5` | Float | 0.0 (L) .. 0.5 (C) .. 1.0 (R) | `0.5` |
| Bass1 Pan | `pan_6` | Float | 0.0 (L) .. 0.5 (C) .. 1.0 (R) | `0.5` |
| Bass2 Pan | `pan_7` | Float | 0.0 (L) .. 0.5 (C) .. 1.0 (R) | `0.5` |

### Voice 1: Kick

| Parametro | ID APVTS | Tipo | Range | Default |
|-----------|----------|------|-------|---------|
| Kick Tune | `kick_tune` | Float | 40.0 .. 120.0 (step 0.1) | `60.0` |
| Kick Decay | `kick_decay` | Float | 0.05 .. 0.80 (step 0.001) | `0.45` |
| Kick Punch | `kick_punch` | Float | 0.0 .. 1.0 (step 0.01) | `0.40` |
| Kick PitchEnv | `kick_pitchenv` | Float | 0.0 .. 1.0 (step 0.01) | `0.80` |
| Kick Drive | `kick_drive` | Float | 0.0 .. 1.0 (step 0.01) | `0.30` |
| Kick Sub | `kick_sub` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |
| Kick Rumble | `kick_rumble` | Float | 0.0 .. 1.0 (step 0.01) | `0.00` |

### Voice 2: Snare

| Parametro | ID APVTS | Tipo | Range | Default |
|-----------|----------|------|-------|---------|
| Snare Tune | `snare_tune` | Float | 100.0 .. 400.0 (step 1.0) | `185.0` |
| Snare Decay | `snare_decay` | Float | 0.04 .. 0.40 (step 0.001) | `0.18` |
| Snare Snap | `snare_snap` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |
| Snare Noise | `snare_noise` | Float | 0.0 .. 1.0 (step 0.01) | `0.60` |

### Voice 3: Hats

| Parametro | ID APVTS | Tipo | Range | Default |
|-----------|----------|------|-------|---------|
| Hats Decay | `hats_decay` | Float | 0.01 .. 0.50 (step 0.001) | `0.08` |
| Hats Tone | `hats_tone` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |
| Hats Body | `hats_body` | Float | 0.0 .. 1.0 (step 0.01) | `0.30` |

### Voice 4: Tom

| Parametro | ID APVTS | Tipo | Range | Default |
|-----------|----------|------|-------|---------|
| Tom Tune | `tom_tune` | Float | 50.0 .. 200.0 (step 1.0) | `90.0` |
| Tom Decay | `tom_decay` | Float | 0.08 .. 0.60 (step 0.001) | `0.30` |
| Tom PitchEnv | `tom_pitchenv` | Float | 0.0 .. 1.0 (step 0.01) | `0.65` |
| Tom Attack | `tom_attack` | Float | 0.0 .. 1.0 (step 0.01) | `0.20` |

### Voice 5: Perc 1 (Metallic FM)

| Parametro | ID APVTS | Tipo | Range | Default |
|-----------|----------|------|-------|---------|
| Perc1 Tune | `perc1_tune` | Float | 200.0 .. 2000.0 (step 1.0) | `600.0` |
| Perc1 Decay | `perc1_decay` | Float | 0.02 .. 0.30 (step 0.001) | `0.10` |
| Perc1 Detune | `perc1_detune` | Float | 0.0 .. 1.0 (step 0.01) | `0.40` |
| Perc1 Drive | `perc1_drive` | Float | 0.0 .. 1.0 (step 0.01) | `0.30` |

### Voice 6: Perc 2 (Noise/Tone)

| Parametro | ID APVTS | Tipo | Range | Default |
|-----------|----------|------|-------|---------|
| Perc2 Tune | `perc2_tune` | Float | 100.0 .. 800.0 (step 1.0) | `350.0` |
| Perc2 Decay | `perc2_decay` | Float | 0.02 .. 0.35 (step 0.001) | `0.12` |
| Perc2 Noise | `perc2_noise` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |
| Perc2 Pitch | `perc2_pitch` | Float | 0.0 .. 1.0 (step 0.01) | `0.40` |

### Voice 7: Bass 1 (303 Offbeat)

| Parametro | ID APVTS | Tipo | Range | Default |
|-----------|----------|------|-------|---------|
| Bass1 Cutoff | `bass1_cutoff` | Log Hz | 20.0 .. 20000.0 Hz (log) | `450.0 Hz` |
| Bass1 Reso | `bass1_reso` | Float | 0.0 .. 1.0 (step 0.01) | `0.55` |
| Bass1 EnvMod | `bass1_envmod` | Float | 0.0 .. 1.0 (step 0.01) | `0.45` |
| Bass1 Decay | `bass1_decay` | Float | 0.01 .. 1.0 (step 0.001) | `0.22` |
| Bass1 Accent | `bass1_accent` | Float | 0.0 .. 1.0 (step 0.01) | `0.35` |

### Voice 8: Bass 2 (303 Acid)

| Parametro | ID APVTS | Tipo | Range | Default |
|-----------|----------|------|-------|---------|
| Bass2 Cutoff | `bass2_cutoff` | Log Hz | 20.0 .. 20000.0 Hz (log) | `400.0 Hz` |
| Bass2 Reso | `bass2_reso` | Float | 0.0 .. 1.0 (step 0.01) | `0.65` |
| Bass2 EnvMod | `bass2_envmod` | Float | 0.0 .. 1.0 (step 0.01) | `0.55` |
| Bass2 Decay | `bass2_decay` | Float | 0.01 .. 1.0 (step 0.001) | `0.20` |
| Bass2 Accent | `bass2_accent` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |

### Sidechain (Kick -> Bass)

| Parametro | ID APVTS | Tipo | Range | Default |
|-----------|----------|------|-------|---------|
| SC Bass1 Amt | `sc_bass1` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |
| SC Bass2 Amt | `sc_bass2` | Float | 0.0 .. 1.0 (step 0.01) | `0.30` |
| SC Release | `sc_release` | Float | 0.01 .. 0.5 (step 0.001) | `0.15` |

### Global & Timing

| Parametro | ID APVTS | Tipo | Range | Default |
|-----------|----------|------|-------|---------|
| Swing | `swing` | Float | 0.0 .. 1.0 (step 0.01) | `0.0` |
| MIDI Out | `midi_out` | Bool | Off / On | `Off` |

### Master Chain & Sound System FX

| Parametro | ID APVTS | Tipo | Range | Default |
|-----------|----------|------|-------|---------|
| Drive | `master_drive` | Float | 0.0 .. 1.0 (step 0.01) | `0.0` |
| Delay Time | `delay_time` | Float | 0.01 .. 2.0 (step 0.001) | `0.375` |
| Delay Feedback | `delay_fb` | Float | 0.0 .. 0.90 (step 0.01) | `0.40` |
| Delay Mix | `delay_mix` | Float | 0.0 .. 1.0 (step 0.01) | `0.0` |
| Delay Sync | `delay_sync` | Int | 0 .. 6 | `0` |
| Reverb Size | `reverb_size` | Float | 0.0 .. 1.0 (step 0.01) | `0.55` |
| Reverb Mix | `reverb_mix` | Float | 0.0 .. 1.0 (step 0.01) | `0.00` |
| Comp Amount | `comp_amount` | Float | 0.0 .. 1.0 (step 0.01) | `0.00` |
| Tight Bass | `tight` | Bool | Off / On | `Off` |
| Dub Throw | `dub_throw` | Bool | Off / On | `Off` |
| Spiral Drive | `spiral_drive` | Float | 0.0 .. 1.0 (step 0.01) | `0.35` |
| Mono <120Hz | `mono_sub` | Bool | Off / On | `On` |
| DJ Wash Filter | `dj_filter` | Float | -1.0 .. 1.0 (step 0.005) | `0.0` |
| Kill Low | `iso_kill_low` | Bool | Off / On | `Off` |
| Kill Mid | `iso_kill_mid` | Bool | Off / On | `Off` |
| Kill High | `iso_kill_high` | Bool | Off / On | `Off` |
| Master Volume | `master_vol` | Float | 0.0 .. 1.25 (step 0.005) | `1.0` |

### AUTO Mode (Heuristic Evolution)

| Parametro | ID APVTS | Tipo | Range | Default |
|-----------|----------|------|-------|---------|
| Auto Mode | `auto_enable` | Bool | Off / On | `Off` |
| Auto Mutation | `auto_mutation` | Float | 0.0 .. 1.0 (step 0.01) | `0.40` |
| Auto Drift | `auto_drift` | Float | 0.0 .. 1.0 (step 0.01) | `0.35` |

### Sampler A (Underground Sample Bus A)

| Parametro | ID APVTS | Tipo | Range | Default |
|-----------|----------|------|-------|---------|
| Chaos Bus | `chaos_enable` | Bool | Off / On | `Off` |
| Chaos Bank | `chaos_bank` | Int | 0 .. 8 | `0` |
| Chaos Density | `chaos_density` | Float | 0.0 .. 1.0 (step 0.01) | `0.45` |
| Chaos Gate | `chaos_gate` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |
| Chaos Grit | `chaos_grit` | Float | 0.0 .. 1.0 (step 0.01) | `0.45` |
| Chaos Pitch | `chaos_pitch` | Float | 0.0 .. 1.0 (step 0.01) | `0.40` |
| Chaos Volume | `chaos_vol` | Float | 0.0 .. 1.0 (step 0.01) | `0.65` |

### Sampler B (Underground Sample Bus B)

| Parametro | ID APVTS | Tipo | Range | Default |
|-----------|----------|------|-------|---------|
| Sampler B Bus | `chaos_b_enable` | Bool | Off / On | `Off` |
| Sampler B Bank | `chaos_b_bank` | Int | 0 .. 8 | `1` |
| Sampler B Density | `chaos_b_density` | Float | 0.0 .. 1.0 (step 0.01) | `0.40` |
| Sampler B Gate | `chaos_b_gate` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |
| Sampler B Grit | `chaos_b_grit` | Float | 0.0 .. 1.0 (step 0.01) | `0.35` |
| Sampler B Pitch | `chaos_b_pitch` | Float | 0.0 .. 1.0 (step 0.01) | `0.45` |
| Sampler B Volume | `chaos_b_vol` | Float | 0.0 .. 1.0 (step 0.01) | `0.65` |

