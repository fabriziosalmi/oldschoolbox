# Changelog

All notable changes to OldSchoolBox are documented in this file.

## [1.0.0] - 2026-12-14

### Fixed
- **Sampler Units Hardening (Audit 4):** Fixed looping pad freeze/buzz when dragging `sliceStart` past `playPos` (forward) or `sliceEnd` below `playPos` (reverse); fixed `ChaosSampleBus::decodeFileOffThread` to allocate at most 2 zero-initialized channels, verify `reader->read()`, sanitize non-finite samples on both same-SR and resampled paths, zero-pad `< 64`-sample WAVs, and adapt offline Blackman-sinc half-taps (`12..64`, `cutoff = 0.92 * min(1, ratio)`) for 96/192 kHz WAVs; scheduled quantized pad launches (`QntBoundary`) sample-accurately inside `TransportSync::EventQueue` and cleared `queuedTrigger` on `STP`/`stopPad`/`stopAllPads`; unified 10-channel Solo isolation across Ch 1-8 and Sampler A/B; smoothed `CHAOS_VOL`/`CHAOS_B_VOL` (~10 ms) and pad mute ramps (~5 ms) without freezing playheads at `vol <= 0.001f`; released `audioReadingSlot` to `-1` on voice stop so retired WAV buffers are garbage-collected; added atomic UI-safe `isPlayingUi()`/`anyPadPlayingUi()`, complete `busFxHasTail()` checks, idle meter decay, single-decode `loadCustomAndPadAsync`, `ST`/`EN` trim bounds on compact and PRO waveforms, and `ProHudOverlay` pad card mouse-wheel gain/pitch control.
- **MIDI, WAV & Audio Import/Export Hardening (Audit 4):** Gated live MIDI Out on unified 10-channel Mute/Solo with immediate NoteOff on mute; added true 303 Slide legato overlap (`noteOn(new)` before `noteOff(old)`) and Drum (Ch 10) NoteOff on off-steps; eliminated fractional-BPM and negative-micro-timing `G = 64` wrap-around double-hits in 4-bar Master WAV and stem exports via `maxGlobalStepExclusive = 64`; clamped `exportMidi4Bars` strictly within `15360` ticks with `endOfTrack()`, swing-safe 303 slide chains, and same-pitch micro-timing NoteOff ordering; excluded MIDI Channel Mode Messages (CC 120-127) from `MidiLearnManager` so DAW Stop CC 123 never hijacks an armed knob; handled incoming CC 120/123 All Notes/Sound Off and 2-key legato release fallback in `MidiRouter`; blocked MIDI Thru when `MIDI_OUT` is OFF and flushed notes on DAW loop jumps; fixed `DragExportButton` stuck drag state / right-click trigger / spurious click, multi-file drag-and-drop non-audio skipping, unique temp export filenames, checked writes, Save dialog extensions, and Standalone MIDI menu ID collisions.
- **Audio Bus Quality, Phase & Performance (Audit 4):** Eliminated permanent `SlotOneShotFx::hasAudibleTail()` DC-blocker freeze and Latch idle wake-lock; added click-free HF `HalfBand2x` disengage ramps to `MasterDrive`, `MasterClipper`, and `SpiralFx`; replaced the 18-biquad `bypBandIsolator` bypass reference with an algebraically identical 4-biquad `AP2(250 Hz) + AP2(2500 Hz)` cascade (-78% bypass reference CPU); extended `HatsVoice` 18.5 kHz ultrasonic Butterworth guard (`> 48.5 kHz`) to cover both metallic 6-osc/XOR and noise paths; moved momentary `KILL SUB` into the phase-coherent `AP2(120 Hz)` stage (zero `-inf dB` 120 Hz cancellation notch during fades); hoisted `masterClipping` outside the sub-block split loop; fixed `Chaosillator::ModeGate` stopped free-run on split buffers; widened `KickVoice` low-drive blend (`0.00..0.12`), compensated `BassVoice` wavefolder resting DC offset exactly, and routed `FactoryPresets::applyLoudnessTrim()` positive boost through `MASTER_LIM_TRIM` (keeping all channel faders at `0.80` with `1.4 LU` spread across all 12 presets).
- **DSP & Musical Tuning (Audit 3):** Removed the outer `MasterDrive` raw-vs-2x crossfade (eliminating the static `fs/4` comb notch at drive `0.001..0.05` while keeping a click-free 5 ms bypass-exit ramp); called `MasterClipper::process()` unconditionally with a 1 ms engage ramp so `CLIP` activity decays cleanly to zero on bypass; added tail draining and panic reset to DAW Multi-Out `AuxDelayLine` buses 1-10; fixed `Chaosillator` `ModeGate` paused past beat 0 and added `dubContentHold` in `ModeDub`; drained `ChaosSampleBus` `busFx` tail cleanly, preserved fractional loop wrap, and capped short-slice end fade; replaced `OutputAnalyzer` Chamberlin SVFs with unconditionally stable Cytomic TPT SVFs (safe down to 8 kHz SR); fixed `SlotOneShotFx` `BeatRepeat` `-2 ms/repeat` drift, release-fade tail reporting, and consecutive step-lock clicks; fixed `SidechainDucker` mid-release curve switch continuity and `SC_SYNC` shaped-curve grid timing; smoothed `DJ_FILTER` center detent, `KickVoice` `RUMBLE` gain, and `SpiralFx`/`ChannelInsertFx` first-echo delay snap; removed RT `KickVoice::prepare()` allocation from `VoiceBank::panicSilence()`.
- **Processor, Concurrency, Transport & UI Safety (Audit 3):** Synchronized `sceneParams[]` / `SceneParamSnapshot` under `sceneDataLock`, drained headless quantized scene switches in `MidiFlushTimer`, made `lastApvtsXy*` atomic, fixed cross-block `1/32` Stutter Roll at standard DAW buffer sizes (`<= 1024`), decoupled `ChaosStep` from Kick micro-timing, stripped monitor `MASTER_DIM` / `MASTER_MONO_CHECK` from `exportMasterWav4Bars`, completed `requestPanic()` across all master filters/dynamics/aux buffers/MIDI NoteOffs, guarded `FILL` spinlock contention with retry, reset solo/mute/FX/LFO/sampler overrides on Factory Preset load, preserved `fxLockMask` on channel rotate/expand, parsed bare numbers on `SC_HOLD` as milliseconds, eliminated raw `Sequencer&` UAF in `EuclideanPopup`, restricted Spacebar play/stop to Standalone builds, unified `BYP`/`PNC`/`STP` pills and Momentary `HOLD`, and eliminated idle/occluded 60 Hz full-window repaints.
- **Scripts, Manuals & CI:** Auto-resolved `GH_REPO` and absolute `--from-dir` in `scripts/notarize_macos_release.sh`; added Windows `_aligned_malloc`, `thread_local gCounting`, full DSP coverage, and `midiOut=1` to `tests/perf_bench.cpp`; verified release tag matches `CMakeLists.txt` in `release.yml` and full push range in `ci.yml`; expanded `p0_quality_probe` to 75 automated assertions; refreshed `screenshot.png`, `docs/screenshot.png`, EN/IT manuals, `README.md`, `ROADMAP.md`, and `CITATION.cff` to `v1.0.0`.

### Changed
- **RT Audio Performance:** Cached all hot-path APVTS parameter pointers in `OldSchoolBoxProcessor` and `VoiceBank`, added block-rate fast-skip on idle `ChannelInsertFx`/`SlotOneShotFx`/`ChaosSampleBus` and centered per-voice mono crossover, folded symmetric 96-tap `FirDecimator` to 48 FMAs, precomputed `BassVoice` `invDenom`/`zeroBias`, hoisted `MasterDrive` `tanh(bias*drive)` out of the 2x loop, throttled `GlueCompressor` coefficient updates and `DJ_FILTER` updates, removed per-sample `log10`/`pow` above the `MasterLimiter` soft knee, and replaced `SidechainDucker` S-Curve `std::cos` with `fastSin` (measured `perf_bench`: **4.60% RT CPU** @ 44.1 kHz / 512 samples, **4.64% RT CPU** @ 44.1 kHz / 32 samples with 3.5x lower max block jitter, **0 allocations / 0 mallocs**).

## [0.9.8] - 2026-12-14

### Added
- **10-Channel Assignable & One-Shot Per-Slot FX (`SlotOneShotFx`):** 8 assignable effects (`Off`, `BeatRepeat`, `TapeStop`, `DubThrow`, `TransientPunch`, `CombResonator`, `AcidChorus`, `FormantCarve`) across all 8 synth/drum channels (`[1S]` header button) and Sampler A/B (`[FX]` button), with 3 trigger modes (`Step-Lock`, `Momentary`, `Latch`), 64-step per-channel `fxLockMask` (right-click any step in `SEQ`), Wet Mix and FX Intensity submenus, 5 ms click-free live hot-swap, and full XML state + Scene persistence.
- **Sidechain Pro Engine (`SC` menu & APVTS params):** 0.3 ms click-free attack, Peak Hold (0 to 80 ms), 4 release curves (`EXP`, `LIN`, `S-CURVE`, `CONVEX`), BPM-synced release (`FREE`, `1/16`, `1/8`, `1/8d`, `1/4`, `1/2`), Ghost Kick toggle (`SC_GHOST`), independent Low-Band vs Full-Band selection for `BASS` and `ACID` with configurable shelf frequency (80 to 320 Hz in `double` precision), plus dedicated kick-ducking depth for Master FX wet returns, Samplers A/B, and Tom/Percs.
- **Master Unit Upgrades (`MasterClipper`, Header Controls & Log Metering):** 2x oversampled ADAA pre-limiter transient clipper (`CLP`), latency-preserving `LIM` bypass with right-click Ceiling (-3.0 to -0.3 dBTP) and Input Trim (-6.0 to +6.0 dB), `PRE`/`PST` Master Drive routing, Glue Compressor `NY` parallel mix, Master header controls (`BYP | LIM | MONO | DIM | PNC | FX B`), true logarithmic dB L/R metering (-48 to 0 dB), dedicated Limiter GR bar, clickable latched `CLIP` LED, clickable `LUFS-S / LUFS-M / LUFS-I / dBTP` readout, kick-synced 32 ms oscilloscope, and `<120 Hz` low-end phase correlation.
- **Sampler A/B Pro Controls & Aux 9/10:** Full-range `CLN` bypass (400 Hz HPF + megaphone BP), per-deck `DCK`, `WAV`, `STP`, `M`/`S`, per-pad End Trim (`Shift+Click` on waveform), AD attack/decay, Choke Groups (`OFF`/`A`/`B`), `Clear Custom WAV`, 13-tap Blackman-sinc anti-aliased pitch-up resampling (suppressing +12 st 15 kHz foldover by ~36 dB), DAW Aux Buses 9 and 10 (`SamplerA` and `SamplerB`, latency-aligned with Main Out), and full Sampler A/B capture/recall across Scenes `A..D` and `REVERT`.
- **Chaosillator APVTS Automation & UI Parity:** DAW-automatable `XY_X`, `XY_Y`, `XY_MIX`, `XY_MODE`, `XY_TARGET`, `XY_HOLD` parameters, split `SMPL A` / `SMPL B` routing targets, `MIX` and `CTR` buttons on the XY screen, 5 ms target-switch fade, and right-click MIDI Learn on all 11 vertical volume faders (Ch 1-8, Sampler A/B, Master).
- **Audio Chain Quality Gate (`p0_quality_probe`):** 63 automated DSP, phase, aliasing, latency-alignment, export-parity, sidechain, sampler, one-shot FX, concurrency, and regression assertions added to CI and release workflows.

### Changed
- **Pre-Fader Mono Insert Saturation/EQ:** `KICK FX1/FX2`, `SNARE FX2`, `TOM FX2`, and `BASS`/`ACID FX1/FX2` run pre-fader on mono audio before channel `VOL`/`PAN` (halving 2x OS CPU and keeping drive threshold independent of fader level, mirrored 1:1 in `LoopExporter::exportStems4Bars`).
- **Master Reverb Parallel Send & 18 ms Pre-Delay:** `PlateReverb` now runs as a true parallel send with 18 ms pre-delay and 4-point Hermite modulation, preserving dry transient punch.
- **Bass Velocity Linearity & Preset Trim:** Removed redundant `vel^2` attenuation on `BASS1`/`BASS2` (matching `BassVoice::tick()` linear velocity) and recalibrated `Teknival Dub Wall` trim (+1.2 to +0.2 dB) so all 12 factory presets hold -14 LUFS target and <= -0.85 dBTP ceiling.
- **Channel Headers & ProHud Parity:** Replaced redundant `SELECT` with `RND`/`C` on Ch 1-8 headers, unified header divider lines on Ch 4-7, enabled mouse-wheel +/-1 step on `LEN` buttons, unified `ProHudOverlay` `SAMPLER PRO` `TRIG`/`BANK`/pad menus with compact `SMPL`, and added `Shift+Click` guard on the top-right randomize easter egg.

### Fixed
- **P0 Signal-Chain Defects (`e4c2363`):** Fixed `fastSin` sign/range accuracy (`maxErr 0.0011`), C1-smooth `BassVoice` wavefolder and `FirDecimator` stopband (`fc = 19.2 kHz`, -32.8 dB at 22.5 kHz, -78.3 dB at 25 kHz), `HalfBand2x` oversampling across all 6 drum voices + native 2x `HatsVoice` oscillators + click-free `HatsVoice::choke()`, mono-safe `SNARE` room & `HATS` phaser, DC blockers and tail drains across inserts, C1 soft-clip + lock-free stereo WAV resampler in `ChaosSampleBus` (-79.8 dB alias rejection, 0-semitone neutral `0.35` pitch default), zero-notch LR4 `BandIsolator` (-0.01 dB dip during kill ramp), true `GlueCompressor` ratio (3.47:1 with 70 Hz 2-pole SC HPF), phase-coherent `AP2+LR4` `Mono-Maker <120 Hz` (0.000 deg phase error), latency-compensated DAW Aux buses 1-10 and `exportMasterWav4Bars`, and MIDI export root octave (MIDI 48).
- **Audit 2 Full-Spectrum Hardening (DSP, Concurrency, UI, Manuals & CI):** Fixed `SlotOneShotFx` BeatRepeat/TapeStop release clicks, CombResonator DC drift, and 3/16 DubThrow `0.75`-beat timing; fixed `ChannelInsertFx` DubDelay tail drain, Bass2 chorus stereo isolation, `HatsVoice` low-SR Nyquist clamping, `BandIsolator` NaN recovery, `MasterDrive` bypass-to-active engage ramp (zero HF comb notches), `GlueCompressor` NY-scaled GR meter, `MASTER_FX_BYPASS` phase/DC-aligned reference path (`0.00000` relative difference), `SidechainDucker` softer-retrigger continuity and idle curve switching, `SpinLock`-protected scene/quickSlot concurrency and RT `applySceneParamsAudioThread`, `LoopExporter` MIDI `PERC1`/`PERC2`/probability and `SlotOneShotFx` stem rendering, UI `SafePointer` async callbacks, `MouseListener` cleanup, Master Bay/Scope overlap and `[1S]`/`[FX]` Latch UX, manual formulas, and SHA-pinned Pages/Release CI gates (`perf_bench`: 4.45% RT CPU, 0 allocations / 0 mallocs).

## [0.9.7] - 2026-12-08

### Changed
- **macOS Release Is Signed with a Developer ID and Notarized:** The release workflow creates the GitHub release as a draft. `scripts/notarize_macos_release.sh` then signs the app, the VST3 and the AU with a Developer ID and the hardened runtime, notarizes and staples them, rebuilds the zip and the DMG, notarizes and staples the DMG, checks everything with `codesign`, `stapler` and `spctl`, and replaces the two files and their checksums in the draft before it is published. The signing certificate and the notarization credentials stay in the maintainer's keychain. Up to v0.9.6 Gatekeeper rejected the app, the AU and the DMG ("no usable signature"), and the VST3 signature no longer matched its resources.

### Fixed
- **Saturating Inserts Alias 9 to 17 dB Less:** `KICK` FX1 over-clip, `TOM` FX2 tape drive and `BASS` / `ACID` FX1 RAT run 2x oversampled through the half-band pair of the master drive (the RAT and the tape also with first-order ADAA) instead of averaging the shaper over the sample and the midpoint with the previous one. On band-limited saws at 110 and 219 Hz the inharmonic content goes from -39.5 to -45.0 dB down to -50.7 to -61.8 dB. A 2-tap filter keeps the former small-signal response (-1.7 dB at 10 kHz) within 0.07 dB from 0.1 to 16 kHz. Each active RAT or tape insert costs 0.10% more of a core; the over-clip costs less. `aa_probe` gates the aliasing and the response of each insert.
- **TOM Tape Drive Ends in Silence:** The `TOM` FX2 tape drive put out a constant 0.10 (-20 dBFS) on silence, the resting value of its biased curve. When a voice ends the processor stops the channel strip, so that constant stepped to zero, and back up at the next hit: in the 40 ms after the voice ended the output still reached -21.5 dBFS. The resting value is now subtracted, as in the RAT: -87.2 dBFS, with the same curve and small-signal response; the content below 20 Hz drops from -23.9 to -35.4 dB re the total. `toggle_click_probe` checks the end of a hit through every insert.
- **Glue Meter Shows What the Signal Loses:** The meter next to `GLUE` showed the gain computer before the makeup, which gives back 45% of the reduction at amount 0.5 and 90% at amount 1: it read 6.1 dB while the signal lost 0.7 dB. It now shows the gain change after the makeup; `master_output_probe` checks it against the measured level change.
- **HATS Phaser Sounds the Same at 48 and 96 kHz:** The `HATS` FX2 phaser feedback went through one sample, 22.7 us at 44.1 kHz but 10.4 us at 96 kHz, so at 96 kHz the insert came out 1.54 LU louder than at 44.1 kHz (the bare voice: 0.95 LU). The feedback delay is now 22.7 us at every rate (4-point Lagrange on past samples): 0.98 LU at 96 kHz, and the response stays within 0.30 dB rms of 44.1 kHz at 48 kHz (was 0.50) and 1.04 dB at 96 kHz (was 2.45); the rest is the warping of the two allpass stages. At 44.1 kHz the output is bit-identical. `hats_probe` gates both, and `quality_audit_probe` no longer lists the phaser as a known issue.
- **Manual:** The Italian manual gave the glue threshold at amount 1 as -3.5 dB instead of -15.5 dB. The `SNARE` FX2 crunch quantises to steps of 1/24, about 6 bits, not 10. The manual explains the glue makeup and what the meter shows.
- **macOS Release Packaging Retries the DMG:** `hdiutil create` fails now and then on GitHub macOS runners with "Resource busy" (it stopped the first v0.9.6 release run). The release job retries it up to 5 times with a pause of 10 to 40 s and verifies the image only after a successful create.

## [0.9.6] - 2026-12-08

### Added
- **Manual Rewrite (EN/IT):** The manual follows the order in which a user meets the instrument (11 chapters, from signal flow and first launch to reference tables), with 7 generated block diagrams per language and 29 display formulas whose constants are read from the source. The generator stops (`SourceDrift`) when the code a formula or diagram describes changes, and appendix 11.3 names the file and function behind each formula. Values the old manual had wrong now come from the code, among them the glue compressor sidechain high-pass (90 Hz), the limiter releases (35 / 140 ms) and the beat-synced LFO periods (2 to 128 beats).
- **303 and Kick Gates:** `acid303_probe` checks that a plain note starts at its pitch while a slid one glides, that a slide does not reopen the filter, and the accent sweep time constant at 44.1 and 96 kHz; `kick_probe` checks the kick pitch drop; `aa_probe` checks the 303 square aliasing. Each gate has a break test.
- **True-Peak, Loudness and Ducking Gates:** `master_output_probe` checks the true-peak detector against a 16x reference (sines from 0.5 to 20 kHz and noise), the limiter output on the EBU Tech 3341 true-peak signals, sines and white noise driven to +6 dBTP at 44.1, 48 and 96 kHz, the meter on EBU cases 1, 2, 9, 11 and 15 to 23 at the same rates, and the low-band bass duck. `quality_audit_probe` gates the output true peak of every factory preset, stock and with every level at the top. Each gate has a break test.

### Changed
- **303 Slides Keep the Filter Sweep:** A slid note leaves the filter envelope running instead of adding 0.85 of a full sweep, as on the TB-303, where a slide holds the gate.
- **303 Accent Sweep Follows Resonance:** The accent filter sweep time constant is 15 ms x (1 + 2 x reso), 24 ms at reso 0.3 and 37.5 ms at 0.75, instead of a fixed 160 ms.
- **Kick Pitch Drop ("Sigh"):** The kick body starts 8% sharp at full level and relaxes to the set tune as it decays; the sub follows at half the frequency.
- **Meter Reads EBU Short-Term Loudness, True Peak and PSR:** Short-term loudness is the K-weighted power over a sliding rectangular 3 s window (EBU Tech 3341), within 0.04 LU on cases 1, 2, 9 and 11; the one-pole average it replaces read case 9 between -25.5 and -21.5 LUFS instead of -23.0. The readouts show `LUFS`, `dBTP` (highest true peak of the last 3 s) and `PSR` in place of the sample peak and the crest factor.
- **Kick Ducks BASS Below About 120 Hz Only:** The `BASS` sidechain is a low shelf at 150 Hz whose depth follows the kick envelope (-5.9 dB at 60 Hz, -4.2 dB at 120 Hz, -0.4 dB at 300 Hz with `SC` at 0.5), so the upper harmonics of the bass keep their level under the kick. `ACID`, whose 135 Hz high-pass leaves almost nothing below 120 Hz, keeps the full-band duck.
- **Limiter Latency:** 99 samples at 44.1 kHz (was 66), reported to the host: the true-peak detector adds 33 samples.

### Fixed
- **Plain 303 Notes Start at Their Pitch:** Every note used to glide from the previous one while it was still releasing (with a 50% gate, always): a plain C3 to C4 step averaged 168 Hz over its first 5-25 ms instead of 261.6 Hz. Only slid notes glide now.
- **303 Square Aliasing:** The square shaper is antialiased (first-order ADAA). Inharmonic content of the square path drops by 11.1, 11.8 and 12.2 dB at MIDI notes 48, 60 and 72, with the same waveform and tone.
- **Manual PDF Build:** The release builds the PDF manuals with pandoc 3.14 and typst 0.13.1, both pinned by sha256, and with Liberation Sans installed, so the release PDFs have the layout of a local build: pandoc 3.1.3 from the Ubuntu archive sized table columns to their content and stopped at block quotes. The template builds with pandoc 3.1 (block quotes) and 3.2 and later (thematic breaks), checked with typst 0.13.1 and 0.15.1. CI builds the PDFs with the same script on every pull request.
- **Limiter Holds -0.3 dBTP on Inter-Sample Peaks:** The Catmull-Rom peak estimate under-read high-frequency peaks by up to 1.3 dB, so with the input at +6 dBTP the output reached +0.39 dBTP on EBU case 22 and +3.35 dBTP on white noise. A 4x windowed-sinc true-peak detector (the ITU-R BS.1770 Annex 2 method) keeps the worst case at -0.84 dBTP; the factory presets pushed into the limiter peak at -0.88 dBTP (was -0.13).
- **Quality Audit Ignores Latency:** The envelope frames of `quality_audit_probe` follow the signal, so a pure delay moves no metric; before, a 17-sample delay moved the snare band measurement by 0.9 dB, and the new limiter latency turned two unchanged renders red.

## [0.9.5] - 2026-12-08

### Added
- **Voice End Gate (`quality_audit_probe`):** Every voice is checked directly at 44.1 and 96 kHz: the loudest sample in the last 1 ms before it stops must be 70 dB below its peak.

### Changed
- **303 Oversampling Follows the Host Rate:** The inner loop runs at 176-192 kHz at every host rate (4x up to 48 kHz, 2x at 88.2 / 96 kHz, 1x from 176.4 kHz). At 96 kHz the 303 now matches its 44.1 kHz voicing within 0.1 dB per band below 18 kHz (was up to 1.0 dB, and -2.6 dB at 18 kHz) and uses about 30% less CPU per voice. 44.1 and 48 kHz output is unchanged.

### Fixed
- **Voice Ends:** Kick and tom fade their last 25 ms instead of stepping to zero (the step was 32-35 dB below peak, audible on the last hit before a break), and a bass note held without a note-off finishes with its release at the 2.5 s cap instead of clicking off.

## [0.9.4] - 2026-12-08

### Added
- **Host Parameter Units:** All 78 float parameters show their real unit in the DAW (Hz with note name, ms / s, dB, `L` / `C` / `R` pan, `LP` / `HP` cutoff, percent) and accept typed values such as `0,3 s`, `A1`, `1.2k`, `-6`, `-inf`, `L 30` and `HP 2k`. The editor knobs and HUD use the same formatter, so the plug-in window and the host always show the same number.
- **Audio Quality CI Gate (`quality_audit_probe`):** Renders every voice, sampler pad, insert FX and master FX at 44.1 and 96 kHz and fails on loudness differences above 1 LU, tone shifts above 10%, peaks, DC offset, missing echoes and click-like tail cuts. It also measures the loudness of every factory preset.
- **Engine-Rendered Site Demo:** 16 bars at 170 BPM rendered offline by the engine itself (`tools/render_demo.cpp`), with no post-production, playable on the project page.

### Changed
- **Factory Preset Loudness:** Presets are trimmed toward -14 LUFS through the master fader, so switching presets live no longer jumps by up to 12 dB (spread across the 12 presets: 11.9 LU before, 3.6 LU after).
- **Editor Readouts Match the DSP:** Decays show the time the voices use (Kick Decay 0.45 s used to read `309 ms`), a 20 Hz cutoff no longer reads `8.00 kHz`, drive dB follows the real pre-shaper gain, and volumes show dB of the applied gain (the default channel level reads `-1.9 dB`).

### Fixed
- **Sample-Rate Invariance:** Snare, hats, perc noise, sampler grit and XY crush keep the same loudness and tone at 44.1 and 96 kHz (noise density and high-pass voicing are rebuilt at the host rate; these voices are bit-identical to v0.9.3 at 44.1 kHz).
- **Insert FX Tails:** Dub delays and the snare room ring out after the hit instead of being cut when the voice ends.
- **Sampler One-Shot Ends:** A 15 ms raised-cosine release replaces the 64-sample linear fade that clicked.
- **Site Download Links:** Download and manual links always resolve to the latest release.

## [0.9.3] - 2026-12-07

### Added
- **Standalone MIDI Input Selector & Activity LED:** Live OS MIDI input port list with active count under Settings Gear (`[⚙]`), lock-free `midiInCount` green activity LED, persisted `autoConnectMidiIn` preference in `OldSchoolBox.settings`, and explicit `OldSchoolBox Webcam` / `MidiCam` auto-load with HUD notification.
- **11th MIDI Controller Preset (`MidiCam DJ`):** 39-CC superset adding `kick_rumble`, `dub_throw`, 3-band DJ Isolator kills, and Dual Sampler A/B levels.
- **MIDI Ch 16 Gridlock Quantized Control & `1/2B` QNT:** `CC 110` / `CC 111` absolute 8-channel mute mask nibbles and `CC 112` quantize division (`0=OFF`, `1=1/4B`, `2=1B`, `3=1/2B`) wired end-to-end across audio thread, XML persistence, `qntButton` live sync, and `StepGrid` countdown telemetry.
- **3U HUD Header `PAT LEN` (#33):** Moved `1B..4B` bar-length pills and step count into the right side of the `CORE` header, reclaiming +20 px of vertical OLED height across all 7 tabs.

### Fixed
- **Sub-Bar Quantize Boundaries (`TransportSync`):** Replaced `lastSteps[0]` boundary heuristic with half-open `[ppqStart, ppqEnd)` interval crossing so `1/4` and `1/2B` quantized triggers never miss mid-block boundaries.
- **MIDI Learn Ch 16 Isolation:** Prevented `MidiLearn` from capturing or colliding with Ch 16 Gridlock `CC 110..112`.
- **Visual FX Post-Overlays on `SMPL` / `CHAOS` / `SCOPE`:** Removed early return in `paintOverChildren` so Strobe and Negative Kick modes render consistently across all 7 screens.
- **RT Zero-Malloc CI Gate:** Made `libmalloc_count.dylib` thread-local, registered it in `CMakeLists.txt`, and enforced `0` `operator new` and `0` `malloc/calloc/realloc` inside `processBlock` in macOS CI.

## [0.9.2] - 2026-12-02

### Added
- **8x2 Per-Channel Header Insert FX (`ChannelInsertFx`):** Two icon-only toggleable RT-safe Insert FX before `LFO` on every channel strip (`KICK`: Over-Clip / 180 Hz HPF; `SNARE`: Dub Room / SP-1200 Crunch; `HATS`: Beat Auto-Pan / Metallic Phaser; `TOM`: 3/16 Dub Delay / Tape Drive; `PERC 1` & `PERC 2`: Jet Flanger / 2/3-Beat Dub Delay; `BASS` & `ACID`: RAT Acid Overdrive / 135 Hz Bass HPF), with 5 ms anti-click ramps, natural delay/reverb tails, and XML persistence (`chFx1`, `chFx2`).
- **Dual 4x16 Pad-Sequenced Sampler A & B (`SMPL`):** Redesigned sampler cockpit with swipe-to-paint 4x16 pad sequencer lanes (`P1..P4`) synced to the master clock, compact 48 px waveform preview, right-click pad menu, and `sq0..sq3` XML persistence.
- **12 Factory Presets (7 Free Tekno / Teknival + 5 Classic):** Added `SP23 Tribe 170`, `Mental Tekno 175`, `Acidcore 180`, `Hardtek 185`, `Tribecore 190`, `Jungletek / Raggatek`, and `Teknival Dub Wall`.
- **Theme System (#30, #31, #32) & 18 Hardware Skins:** Added 5 underground themes (`TEKNIVAL 23`, `ELECTRIBE EMX`, `MACKIE 1202`, `ACID PHOSPHOR`, `RUST BUNKER`), completed semantic `ThemePalette` tokens with zero index special-casing, per-instance DAW/preset XML theme persistence, and custom JSON user themes (`.osbtheme`) with import, export, and `~/Documents/OldSchoolBox/Themes/` discovery.
- **3 Independent Knob Styles:** `CLASSIC (NOTCH)`, `METALLIC (DOT)`, and `VINTAGE (FLUTED)` selectable independently of the active theme and persisted per instance.
- **5 Visual FX Modes with Photosensitivity Safety Gate:** `0. OFF` (default), `1. SUBTLE`, `2. RAVE`, `3. STROBE`, and `4. NEGATIVE KICK [CTRL]` (full-console photographic negative inversion on kick hits), gated behind a mandatory photosensitivity & visual comfort confirmation dialog with explicit consent checkbox.
- **10 Hardware MIDI Controller CC Presets:** Added `Korg nanoKONTROL2`, `Akai APC40 MKII`, `Behringer BCR2000`, `Allen & Heath Xone:K2`, `Arturia BeatStep`, and `Faderfox EC4 / PC12`.

### Fixed
- **Live Sampler & Kick Controls:** Wired `STUT`, `GATE`, and `PTCH` on Sampler A/B to respond live even when `AUTO` is OFF, and refreshed `KICK` parameters (`DRIVE`, `SUB`, `RUMBLE`) per-buffer for continuous tweaking.
- **Channel Naming & Website i18n:** Renamed channel labels to `KICK`, `BASS`, and `ACID`; updated `docs/index.html` to show only the auto-detected / active language's manual links in the footer while preserving the `EN | IT` selector.

## [0.8.6] - 2026-12-01

### Added
- **Kick SOTA (`KickVoice`):** Split-Band Dual-Stage Drive at 85 Hz (clean monolithic sub below 85 Hz, Valve A asymmetric tube tanh + Valve B hard-shoulder punch clipper above 85 Hz), phase-locked sub oscillator, deterministic per-hit click seed rotation, and Berghain/Tekno `RUMBLE` (`kick_rumble`, exposed as `RMBL` on Kick Face B) with kick-ducked sidechain.
- **Short-Term LUFS Metering (ITU-R BS.1770):** K-weighted biquad cascade in `OutputAnalyzer` with color-coded `LU` readout under the Master L/R meter.
- **Live Pattern Ops:** Pattern Rotate (`[` / `]`) preserving all per-step lanes and 303 attributes, plus Elektron-style Duplicate-on-Expand (`16->32`, `32->48/64`).
- **Procedural EN/IT Reference Manuals & Site i18n:** `scripts/generate_manuals.py` + hardware-styled Typst PDF template generating 91-parameter EN/IT manuals automatically on every release; automatic EN/IT language detection on `docs/index.html`.
- **CI Zero-Drift Gates:** automated `perf_bench` RT allocation check (`0` allocations in `processBlock`) and procedural manual sync verification.

### Fixed
- Set `COMPANY_NAME "Fabrizio Salmi"` and explicit `BUNDLE_ID "com.fabriziosalmi.oldschoolbox"`, moving user preferences to `OldSchoolBox/OldSchoolBox.settings`.

## [0.8.5] - 2026-12-01

### Added
- **1:1 Master WAV Export & Sampler Stems:** `WAV>` drag-and-drop now renders offline through the full Master FX + Sampler A/B + SpiralFx + BeatLFO chain (`exportMasterWav4Bars`); stem export (`Right-Click WAV>`) includes `09_SAMPLER_A` and `10_SAMPLER_B` whenever active.
- **Global User Preferences (`OldSchoolBox.settings`):** remembers Theme, VIZ mode, and Window Zoom across instances and DAW sessions (`UserPrefs`).
- **Inline `.osb` User Preset Browser:** `INIT` menu lists saved `.osb` presets from `~/Documents/OldSchoolBox/Presets/` for 1-click loading alongside `Open Presets Folder`.
- **Standalone Tap Tempo (`T`):** 4-tap rolling average sets internal BPM (snapped to 0.5 BPM) when DAW host transport is not playing.
- **macOS `auval` Gate & `perf_bench` Target:** added `auval -v aumu Osb0 Fblb` validation to CI/Release workflows and registered `perf_bench` in `CMakeLists.txt`.

### Fixed
- **Full DAW & `.osb` State Persistence:** `getStateInformation`/`setStateInformation` now persist all 8 `BeatLfoBank` channels, `sceneParams[0..3]` (Snap-Back / `REVERT` knob snapshots), custom Quick-Jam slots (`1|2|3|4`, moved from `StepGrid` into `OldSchoolBoxProcessor`), Sampler A/B custom WAV file paths, `acidScale`, `quantizeMode`, `currentBpm`, and `Chaosillator` X-Y routing/hold state.
- **Polyrhythm Scene Recall:** fixed scene deserialization clamping pattern lengths `< 16` (`1..15`) up to `16`.
- **MIDI Ch16 Fill (`Note 56`):** schedules `currentBar + 1` and captures `preFillSnapshot` before triggering, fixing silent no-op after bar 0 and pattern wipe on restore.
- **Async Custom WAV Lifetime Safety:** guarded `ChaosSampleBus::loadCustomFileAsync` and `OldSchoolBoxView` callbacks against editor/processor destruction while decoding.
- **Offline Loop Export Accuracy:** `LoopExporter::exportMidi4Bars` now applies global swing and per-step micro-timing; `exportWav4Bars` and `exportStems4Bars` keep bass sidechain envelopes ticking when channels are muted.
- **CI / Probe Hygiene:** removed duplicate `live_timing_probe` invocation in Linux release workflow and made `ref303_probe` no-op cleanly (exit 0) when optional local `references/` WAVs are absent.

## [0.8.4] - 2026-11-29

### Fixed
- Aligned inline LFO card on right-column channel strips (`PluginEditor` / `StepGrid`).

## [0.8.3] - 2026-11-29

### Added
- **MIDI Ch16 Performance Control:** notes `36..43` Mute, `44..51` Solo, `52..55` Queue Scene A-D, `56` Fill, `57` Play/Stop.
- **User Presets (`.osb`)** in the `INIT` menu and **8-Bus WAV Stems Export** via Right-Click on `WAV>`.
- **Persistent MIDI CC Mappings & Controller Presets:** 60 Hz headless CC flush, 1-click controller presets (Generic, LaunchControl XL, Akai MidiMix, Live 303 + Master), and DAW templates in `daw-templates/`.
- **Channel-by-Channel DSP Upgrades:** 2x oversampled Kick/Perc1 drive, Snare time-based snap + retrigger de-click, Nyquist-safe Hats partials, 1 ms anti-click sidechain, Sampler one-shot end fade-out.
- **Default 160 BPM + Kick Solo** startup state and unified 1U+3U center HUD headers.

## [0.8.2] - 2026-11-29

### Added
- **Dual Sampler A & B** with symmetric 3x416px bottom bar, unified 26px strip headers, centered Master FLIP, and `[A | B]` deck selector in `SMPL` HUD and `SAMPLER PRO`.
- Procedural theme surface tokens and 4px `UiLayout` geometry.

## [0.8.1] - 2026-11-29

### Changed
- Release packaging and landing page polish.

## [0.7.5] - 2026-11-29

### Added
- **PRO HUD Overlay (`Tab` / `[PRO]`):** resizable 3-tab cockpit view (`SEQ PRO` with 64 steps + Velocity / Probability / Micro-Timing / Acid lanes; `SAMPLER PRO` with full-width CRT waveform & Euclidean gate; `CHAOS X-Y` Kaoss-style FX pad with exclusive `MASTER` / `DRUMS` / `BASS` / `CHAOS` / per-channel routing and `HOLD`).
- **3-Band DJ Isolator (`HI` / `MID` / `LOW`):** Linkwitz-Riley LR4 (24 dB/oct) crossover @ 250 Hz / 2.5 kHz with 10 ms click-free kill ramps.
- **Dedicated Chaos Sampler Bay:** moved `PAT LEN` under the central HUD to free the bottom-left bay for always-on Chaos Sampler knobs (`DENS`, `GATE`, `GRIT`, `PTCH`, `VOL`) and left-aligned meter.
- **Top-Bar Update Badge:** checks the latest GitHub release once per session (macOS/Windows) and links directly to the current architecture asset.
- **Keyboard Fader Control:** `Up`/`Down` adjusts the selected channel volume (±2%, or ±8% with `Shift`).

### Fixed
- **Live-Playing Timing:** incoming MIDI notes and Chaos Sample Bus slices now fire at exact `sampleOffset` instead of buffer start (`live_timing_probe`).
- **Click-Free Toggles:** 5 ms ramps and always-warm filter states on channel mute/solo, `TIGHT`, and `MONO <120` (`toggle_click_probe`).
- **DSP Performance & RT-Safety:** zero-allocation pre-allocated MIDI out buffer, hoisted 303 ladder coefficients, SIMD-friendly FIR decimator, and memoized FX coefficients (~20% lower median CPU, ~45% lower p99).
- **Reproducible 303 Tolerance:** fixed per-voice component-tolerance seed for bit-identical loads and exports.

## [0.7.4] - 2026-11-29

### Fixed
- Windows binaries link the MSVC runtime statically and start on machines without the Visual C++ Redistributable.

### Added
- Windows ARM64 release build.
- Release CI gate that fails if Windows binaries import the dynamic MSVC runtime.

## [0.6.1] - 2026-11-26

### Added
- Repository hygiene and governance baseline (`SECURITY.md`, `CONTRIBUTING.md`, `CHANGELOG.md`, GitHub Actions macOS CI).
- Clean single-commit public history release.

## [0.6.0] - 2026-11-26

### Added
- **303 Diode Ladder (18 dB/oct)**: asymmetric square shaper, sub-bass resonance compensation, non-slid attack phase reset, and BASS1/BASS2 role split.
- **Underground Chaos Sample Bus**: 8 procedural Tekno DNA one-shots, lock-free custom WAV/AIFF loader (max 8s, drag & drop), 400 Hz 24 dB/oct HPF + megaphone bandpass, Akai S950 SR reducer/grit, bar-aware triggering, rising-pitch FILL stutter, 1/16 Euclidean auto-gate, kick ducking, auto-panning, and momentary DUB THROW.
- **Master Sound System Chain**: 2x oversampled Mackie 1202 Drive, M/S Mono-Maker (< 120 Hz), FX wet HPF @ 250 Hz + kick ducking, Bipolar DJ Isolator (WASH), Momentary KILL SUB (< 150 Hz), per-sample smoothing, and -0.3 dBTP True-Peak Limiter.
- **DJ & Live Performance**: Quantized Scenes & Mutes (`QNT: 1B / 1/4 / OFF`), Elektron-style Snap-Back `REVERT`, `Alt+Drag` Spring-Back Tweaking, 1-Click MIDI CC Learn, Swipe-to-Paint sequencer, true polyrhythms (`1..64` steps), Acid Scale Lock (`PHR23`/`DMIN`/`HYP2`/`DIM`), Full-QWERTY live control, and zero-dialog 4-bar DAW Drag & Drop (`WAV>` / `MID>`).
- **MKII Hardware UI (60 FPS)**: Recessed CRT bezels, 4-family 23 Underground palette with `RAVE`/`CRT`/`AMB` live theme switcher, Ghost Dots, Live Modulation Rings, real Engineering Units HUD, optical LED persistence, ambient light bleed, hover spotlight, phase-locked CRT oscilloscope, 350 ms CRT power-on sequence, and 70%-200% scaling.
- **Standalone macOS App** + Multi-out routing (1 Main + 8 per-voice aux stereo buses) + sample-accurate MIDI Out + Undo/Redo.
