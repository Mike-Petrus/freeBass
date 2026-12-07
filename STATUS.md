# Project Status (v2.0 Clean Reboot — Phase 4 Complete)

## v2.0 Clean Reboot Roadmap
- **Phase 1 (Complete):** Universal C++20 Music Theory Core (`timing_theory`, `harmony_theory`, `motif_composer`), decoupled **Ship-as-Mixer 4-Bus Contract** (`stage_blueprint`), **World 1 / Stage 1 Dark Techno** 64-bar macro blueprint (`dark_techno_stage`, 132 BPM, 4/4, `Intro -> GrooveBuild -> MidBoss -> BreakdownBonus/BreakdownFallback -> PeakDrop -> ApexBoss -> Outro`), and the drop-in `.wav` sample directory structure (`assets/samples/`, `FREEBASS_SAMPLES_DIR`).
- **Phase 2 (Complete):** Role-based `.wav` sample bank & single-cycle wavetable loader (`sample_bank`), dedicated allocation-free EDM synthesizer & studio FX core (`edm_synth` with Freeverb stereo reverb, dotted-8th ping-pong delay, kick sidechain ducking, warehouse kick rumble, anti-mud EQ, dynamic spotlight mixing, and resonant master DJ HPF), 4-Bus Ship-as-Mixer real-time engine with Overdrive Peak transitions & 4-bar Cool-Off (`dj_audio_engine`, `dj_telemetry`), and the interactive Dark Techno Audition Scene (`dj_audition_scene`, `--audition`).
- **Phase 3 (Complete):** Playable Ship-as-Mixer Dark Techno Stage (`dj_stage_rules`, `dj_stage_game`, `dj_stage_scene`, `--dj` default) — locked 1D horizontal rail inside the 3:4 corridor flanked by mirrored `WingVisualizer` wings, 4 ship forms with `0.16s` barrel-roll morphing, volume-linked glow & Overdrive sparks, 4 beat-synced auto-firing stem weapons, 3 untimed deck modifiers (`LiveFilter`, `Mutator`, `QuantizedFill`), 3-shield fail state with zero penalty for missed enemies, 3 channel-matched enemy archetypes, and Mid-Boss / Apex Boss encounters with non-punitive Breakdown Fallback.
- **Phase 4 (Complete):** 2-Bar `TensionRiser` (kick strip, stereo reverb bloom, riser sweep, accelerating 909 snare/clap roll + 1-beat breath) into 6-Bar `HeavyDrop` (`BreakdownBonus` half-time/industrial warehouse drop, plus Bars 38–39 `TensionRiser` in `BreakdownFallback`), zero-allocation full-screen `WingVisualizer` merge & unlocked 2D bonus flight with `GoldPrism` (`3x`) / `HyperStar` (`6x`) constellations, reworked Bus 0 traveling seismic shockwave arc (damaging Bosses & crushing incoming `OrbBolt` projectiles), shorter/rounder bright neon-green Bus 2 bass plasma orbs, clean high-glow solid 3D Blinn-Phong ship silhouettes with rail glow strips, and `~2.85x` rebalanced Boss durability (`132` / `204` HP).

## CMake Targets & Module Boundaries
- `music_core` (`STATIC` library) — Pure C++20 (`cxx_std_20`, extensions off). Zero dependencies on SDL3, `third_party/`, `renderer/`, `scene/`, or `math/`.
- `music_core_tests` (executable, registered with CTest) — Links only `music_core`. Uses Release-safe `CHECK(cond)` assertions (no `<cassert>`). Includes v1 theory/director suites plus v2.0 Phase 1 suites (`TestTimingTheoryAndMeters`, `TestHarmonyTheoryAndVoiceLeading`, `TestMotifComposer`, and `TestDarkTechnoStageBlueprint`).
- `audio_engine_tests` (executable, registered with CTest) — Links `music_core` and `SDL3::SDL3`, compiles v1 audio engine sources plus v2.0 Phase 2 sources (`sample_bank.cpp`, `edm_synth.cpp`, `dj_audio_engine.cpp`); defines `FREEBASS_SAMPLES_DIR="${CMAKE_SOURCE_DIR}/assets/samples"`. Includes `TestPhase2WavParserAndSampleBank` and `TestPhase2EdmSynthAndDjAudioEngine`.
- `game_tests` (executable, registered with CTest) — Links `music_core` and `SDL3::SDL3`, compiles v2 Phase 3 stage simulation (`dj_stage_game.cpp`, `dj_audio_engine.cpp`, `edm_synth.cpp`, `sample_bank.cpp`), v1 game simulation, `enemy_system`, `riff_builder`, `special_system`, palette, VFX, wing visualizer, v1 audio engine, and untouched renderer/mesh sources; defines `FREEBASS_SAMPLES_DIR="${CMAKE_SOURCE_DIR}/assets/samples"`.
- `freebass` (executable) — Links `music_core` and `SDL3::SDL3`, compiles v1 & v2 audio engines (`dj_audio_engine`, `edm_synth`, `sample_bank`), `dj_stage_game`, `dj_stage_scene`, `dj_audition_scene`, v1 `game/` scenes, and untouched `renderer/` + `scene/` sources; defines `FREEBASS_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"` and `FREEBASS_SAMPLES_DIR="${CMAKE_SOURCE_DIR}/assets/samples"`, and copies `SDL3.dll` alongside the binary on Windows.

## Public Headers & Entry Points
- **v2.0 Phase 1 (`music_core`):**
  - [src/music_core/timing_theory.h](src/music_core/timing_theory.h) / [src/music_core/timing_theory.cpp](src/music_core/timing_theory.cpp) — `TimeSignature` (`4/4`, `3/4`, `6/8`), `NoteDivision`, `RhythmModifier`, `DivisionDurationBeats`, `DivisionDurationSamples`, `ComputeSwingOffsetSamples`
  - [src/music_core/harmony_theory.h](src/music_core/harmony_theory.h) / [src/music_core/harmony_theory.cpp](src/music_core/harmony_theory.cpp) — `HarmonicFunction`, `CadenceType`, `ClassifyDegreeFunction`, `IsSmoothResolution`, `ChordVoiceDistance`, `VoiceLeadChord`, `RegisterLane`, `FitNoteToLane`, `FitChordToLane`
  - [src/music_core/motif_composer.h](src/music_core/motif_composer.h) / [src/music_core/motif_composer.cpp](src/music_core/motif_composer.cpp) — POD `ScoredNote`, `BarPattern`, `FourBarPhrase`, deterministic `ComposeCallAndResponsePhrase`
  - [src/music_core/stage_blueprint.h](src/music_core/stage_blueprint.h) / [src/music_core/stage_blueprint.cpp](src/music_core/stage_blueprint.cpp) — 4-Bus Mixer Contract (`MixerBusId`, `InstrumentId`, `FxCardId`, `WeaponArchetype`, `BusConfig`, `StageMixerConfig`), macro `StageSectionSpan`, and POD `StageBlueprint`
  - [src/music_core/dark_techno_stage.h](src/music_core/dark_techno_stage.h) / [src/music_core/dark_techno_stage.cpp](src/music_core/dark_techno_stage.cpp) — `ComposeDarkTechnoStage(seed)` World 1 / Stage 1 64-bar blueprint (`132.0 BPM`, `4/4`)
- **v2.0 Phase 2 (`audio_engine` & `game`):**
  - [assets/samples/README.md](assets/samples/README.md) — Role-based sample folders (`drums/kicks`, `drums/snares`, `drums/claps`, `drums/hats_closed`, `drums/hats_open`, `drums/perc`, `drums/cymbals`, `wavetables/sub`, `wavetables/bass`, `wavetables/lead`, `wavetables/pad`, `fx/risers`, `fx/impacts`) plus loose-file keyword auto-classification
  - [src/audio_engine/sample_bank.h](src/audio_engine/sample_bank.h) / [src/audio_engine/sample_bank.cpp](src/audio_engine/sample_bank.cpp) — Main-thread-only RIFF/WAVE parser (PCM 16/24/32, IEEE float 32, `0xFFFE`, metadata chunk skipping, resampling to 44.1 kHz for one-shots, native cycle length for wavetables) & `SampleBank` (up to 32 immutable `SampleView` entries per `SampleCategory`)
  - [src/audio_engine/edm_synth.h](src/audio_engine/edm_synth.h) / [src/audio_engine/edm_synth.cpp](src/audio_engine/edm_synth.cpp) — Allocation-free stereo EDM synthesizer (16-voice `OneShotVoice` pool + DSP fallbacks, warehouse kick rumble, mono Rolling Sub / Acid 303 SVF voice, 10-voice poly warehouse stabs / saw arp, 8-comb/4-allpass Freeverb stereo reverb, dotted-8th ping-pong delay, kick sidechain, anti-mud 120 Hz HPF, spotlight mix, resonant DJ HPF, soft-knee glue & `-0.5 dB` limiter)
  - [src/audio_engine/dj_telemetry.h](src/audio_engine/dj_telemetry.h) — POD `DjTelemetry` published via wait-free `TripleBuffer<DjTelemetry>`
  - [src/audio_engine/dj_audio_engine.h](src/audio_engine/dj_audio_engine.cpp) — 4-Bus `StageBlueprint` sequencer, lock-free `SpscQueue`, Overdrive Peak-Gauge -> phrase-locked transition -> 4-bar Cool-Off state machine, `BreakdownBonus` / `BreakdownFallback` kick strip-back, and live sample cycling
  - [src/game/dj_audition_scene.h](src/game/dj_audition_scene.h) / [src/game/dj_audition_scene.cpp](src/game/dj_audition_scene.cpp) — Interactive Dark Techno 4-bus mixer dashboard (`--audition`)
- **v2.0 Phase 3 & 4 (`game`):**
  - [src/game/dj_stage_rules.h](src/game/dj_stage_rules.h) — Pure Ship-as-Mixer constants, high-contrast bus visual themes, `ToVisualTelemetry(const audio::DjTelemetry&)` adapter, glow/damage/AoE math, unlocked bus cycling, `~2.85x` Boss HP constants (`132` / `204`), and boss vulnerability schedule
  - [src/game/dj_stage_game.h](src/game/dj_stage_game.h) / [src/game/dj_stage_game.cpp](src/game/dj_stage_game.cpp) — Fixed-pool Ship-as-Mixer simulation (1D rail + unlocked `BreakdownBonus` 2D bonus flight with `GoldPrism`/`HyperStar` constellations), 4 solid 3D Blinn-Phong ship meshes with radial neon aura, rail glow strip & `0.16s` barrel-roll flip, Bus 0 traveling seismic shockwave (hits Bosses & crushes enemy/boss projectiles), compact bright neon-green Bus 2 plasma orbs, 3 deck modifiers, 3-shield fail state, channel-matched waves, and Mid-Boss / Apex Boss encounters
  - [src/game/dj_stage_scene.h](src/game/dj_stage_scene.h) / [src/game/dj_stage_scene.cpp](src/game/dj_stage_scene.cpp) — Playable Dark Techno Stage scene (`--dj` default) with minimal diegetic HUD, breakdown sub-phase readout, compact 4-bus mixer meters, deck pills, and active `.wav` sample display
  - [src/game/wing_visualizer.h](src/game/wing_visualizer.h) / [src/game/wing_visualizer.cpp](src/game/wing_visualizer.cpp) — Pre-allocated quarter-res procedural visualizer supporting mirrored 3:4 wings and zero-allocation smooth full-screen merge (`mergeAmount01`) during `BreakdownBonus` `HeavyDrop`
- **v1 Legacy (`audio_engine` & `game`, preserved cleanly until post-Phase-4 cleanup):**
  - [src/audio_engine/spsc_queue.h](src/audio_engine/spsc_queue.h), [src/audio_engine/fft.h](src/audio_engine/fft.h), [src/audio_engine/telemetry.h](src/audio_engine/telemetry.h), [src/audio_engine/guitar_amp.h](src/audio_engine/guitar_amp.h), [src/audio_engine/dsp_synth.h](src/audio_engine/dsp_synth.h), [src/audio_engine/audio_engine.h](src/audio_engine/audio_engine.h)
  - [src/game/visualizer_scene.h](src/game/visualizer_scene.h), [src/game/arena_game.h](src/game/arena_game.h), [src/game/vfx_renderer.h](src/game/vfx_renderer.h), [src/game/demo_sandbox_scene.h](src/game/demo_sandbox_scene.h)
- **Host Entry Point:** [src/main.cpp](src/main.cpp) — SDL3 `SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD` loop (`--dj` default for `DjStageScene`, `--audition` for `DjAuditionScene`, `--v1` / `--visualizer` for v1 arena, `--demo` for cube sandbox, `F1` runtime mode cycle, `ESC` quit)
- **Unit Tests:** [tests/music_core_tests.cpp](tests/music_core_tests.cpp), [tests/audio_engine_tests.cpp](tests/audio_engine_tests.cpp), [tests/game_tests.cpp](tests/game_tests.cpp)
- **Untouched Core:** `external/`, `math/`, `renderer/`, `scene/`, `src/music_core/`

## Controls & Hotkeys
- **v2.0 Phase 3 & 4 Ship-as-Mixer Dark Techno Stage (`--dj`, default):**
  - `A` / `D`, `Left` / `Right` (or Gamepad Left Stick X / D-Pad): Move along 1D horizontal rail (and across full screen during unlocked `BreakdownBonus` 2D flight)
  - `Q` / `E` (or `L1` / `R1`): Cycle unlocked mixer bus & trigger `0.16s` 3D barrel-roll ship flip
  - `W` / `S`, `Up` / `Down` (or `R2` / `L2`): Raise / lower active bus volume (`0% -> 100%`; `>= 75%` enters Drive Zone); during unlocked `BreakdownBonus` `HeavyDrop` 2D flight, `W`/`S`, `Up`/`Down`, and Left Stick Y move freely up/down (`R2`/`L2` remain available for volume)
  - `1` (Hold) or Gamepad `West` (`Square`): Live Master DJ High-Pass Filter sweep + inward lane warp + release pulse
  - `2` (Tap) or Gamepad `North` (`Triangle`): Toggle untimed Pattern / Arp Mutator on active bus
  - `3` (Tap) or Gamepad `East` (`Circle`): Arm quantized Bar-4 Fill (executes corridor-clearing wave on Bar 4)
  - `R`: Restart current stage seed; `N`: New seeded stage; `U`: Unlock all 4 buses immediately; `P`: Play / pause
  - `[` / `]`: Cycle loaded `.wav` sample for active bus; `Tab`: Cycle sample category; `V`: Cycle wing visualizer; `C`: Cycle palette
  - `F1`: Cycle modes (`Ship-as-Mixer Stage` -> `Dark Techno Audition` -> `v1 Visualizer Arena` -> `Demo Sandbox`)
- **v2.0 Phase 2 Dark Techno Audition (`--audition`):**
  - `Q` / `E` (or `L1` / `R1`): Cycle active mixer bus (`0..3`)
  - `W` / `S` or `Up` / `Down` (or `R2` / `L2`): Raise / lower active bus fader volume (`0% -> 100%`; `>= 75%` enters Drive Zone)
  - `1` (Hold) or Gamepad `South`: Live Master DJ High-Pass Filter sweep (`~36 Hz -> 2.6 kHz`, sub-impact punch on release)
  - `2` (Tap) or Gamepad `West`: Toggle untimed Pattern/Arp Mutator on active bus (`Rolling Sub <-> Acid 303`, `Stabs <-> 16th Saw Arp`, `909 Hats <-> Ind Perc`, `909 Kick <-> Rumble Sub+`)
  - `3` (Tap) or Gamepad `North`: Arm quantized Bar-4 Drum Fill + Riser
  - `B`: Simulate Mid-Boss Defeated (arms `BreakdownBonus` visualizer merge for Bars 32–39)
  - `U`: Unlock all 4 buses immediately for instant auditioning
  - `N`: Seed and start a fresh Dark Techno stage (`seed + 1`)
  - `[` / `]`: Cycle loaded `.wav` sample variants for active bus's selected category
  - `Tab`: Cycle sample category on active bus (`Kick`/`Riser`/`Impact`, `Snare`/`Clap`/`HatClosed`/`HatOpen`/`Perc`/`Cymbal`, `SubWavetable`/`BassWavetable`, `PadWavetable`/`LeadWavetable`)
  - `P`: Play / pause audio
  - `F1`: Cycle modes (`v2.0 Dark Techno Mixer Audition` -> `v1 Visualizer Arena` -> `Demo Sandbox`)
  - `ESC`: Quit

## Build & Test Status
- Configured and clean-built in Release (`MSVC x64`, `/W4`, zero warnings) across `music_core`, `music_core_tests`, `audio_engine_tests`, `game_tests`, and `freebass`.
- `ctest --test-dir build -C Release --output-on-failure`: 3/3 test suites passing (`music_core_tests`, `audio_engine_tests`, `game_tests` including Phase 3 & Phase 4 suites).
- `freebass.exe` (default `--dj` stage) and `freebass.exe --audition` smoke-tested launching cleanly.
