# Project Status (Phase 7A Complete)

## CMake Targets & Module Boundaries
- `music_core` (`STATIC` library) — Pure C++20 (`cxx_std_20`, extensions off). Zero dependencies on SDL3, `third_party/`, `renderer/`, `scene/`, or `math/`.
- `music_core_tests` (executable, registered with CTest) — Links only `music_core`. Uses Release-safe `CHECK(cond)` assertions (no `<cassert>`). Includes `TestGenreLibrary` (all **5 `GenrePack`s**, 5 `SongSection`s, `kPoolSize = 10`, `kBuildStageCount = 6`, `kSignatureBreakCount = 4`), `TestSongDirector`, and **`TestTheoryComposerAndPhraseTransitions`** (verifying `GenreTheoryRules` across all 5 genres, kick-locked bass, chord-tone-anchored strong-beat leads via `TheoryComposer::ComposeVariation()`, distinct `RecordedRiffPattern` outputs, and phrase-locked `SongDirector` transitions).
- `audio_engine_tests` (executable, registered with CTest) — Links `music_core` and `SDL3::SDL3`, compiles `src/audio_engine/audio_engine.cpp`, `src/audio_engine/dsp_synth.cpp`, and `src/audio_engine/tsf_impl.cpp`. Tests lock-free queues/triple buffers, FFT, DSP synth, all 5 genres, spotlight/breakdown/build/rail/metal-guitar suites, and **`TestPhase7APhraseBoundaryTransitionsAndCustomRiff`** (verifying mid-bar transitions queue cleanly to `stepInBar == 0`, `CommitRecordedRiff` telemetry lock, and `LeadFlourish` gate rendering across all 5 genres).
- `game_tests` (executable, registered with CTest) — Links `music_core` and `SDL3::SDL3`, compiles game simulation, **`enemy_system`**, **`riff_builder`**, palette, VFX, wing visualizer, audio engine, and untouched renderer/mesh sources. Tests input, meshes, progression/breakdown/orb-tier rules, enemies, `BezierModRail`, `LockInBuild`, `UnisonBreak`, and **`TestPhase7ARiffBuilderAndRailAim`** (verifying cross-genre `RiffBuilder` sparse-early -> driving-mid -> `LeadFlourish` final-bar progression, `CUSTOM RIFF LOCKED!` capture on unlock, tightened `CanMagneticChainCapture` cone/radius rejection of mis-aimed exit dashes, and aimed dash chaining).
- `freebass` (executable) — Links `music_core` and `SDL3::SDL3`, compiles `src/audio_engine/`, `src/game/` (including `enemy_system.cpp` and `riff_builder.cpp`), and untouched `renderer/` + `scene/` sources; defines `FREEBASS_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"` and copies `SDL3.dll` alongside the binary on Windows.

## Public Headers & Entry Points
- **Phase 1, 4A, 5B–5D, 6A–6C & 7A (`music_core`):**
  - [src/music_core/music_core.h](src/music_core/music_core.h) — Umbrella header
  - [src/music_core/pitch.h](src/music_core/pitch.h) / [src/music_core/pitch.cpp](src/music_core/pitch.cpp) — Pitch classes, 10 scale types (including `PhrygianDominant`), `ScalePitchClassMask`, `IsInScale`, `SnapToScale`, `DegreeToMidi`, `MidiToFreqHz`, `PitchClassName`, `ScaleShortName`, `FormatKeyName`
  - [src/music_core/chords.h](src/music_core/chords.h) — Diatonic triads/7ths, inversions, spread voicings, stateful `Arpeggiator`
  - [src/music_core/rhythm.h](src/music_core/rhythm.h) — GM drum constants (`kDrumChannel = 9`, `kLowTom`, `kMidTom`, `kHighTom`, `kChina`), `StepPattern`, `GenerateEuclidean`, `DrumKitPattern`, 4 built-in `DrumPreset` patterns
  - [src/music_core/clock.h](src/music_core/clock.h) — Sample-accurate `BpmClock` and `QuantizeNext` grid quantizer
  - [src/music_core/genre_library.h](src/music_core/genre_library.h) / [src/music_core/genre_library.cpp](src/music_core/genre_library.cpp) — Zero-allocation POD multi-genre library (`DarkTechno`, `MelodicHouse`, `Dubstep`, `GrooveMetal`, `SymphonicMetal`): `kPoolSize = 10` pools, `kBuildStageCount = 6`, 32-step Breakdown templates, `kSignatureBreakCount = 4` (`UnisonBreak()` at index 3), and mutation helpers
  - [src/music_core/theory_composer.h](src/music_core/theory_composer.h) / [src/music_core/theory_composer.cpp](src/music_core/theory_composer.cpp) — Deterministic, zero-allocation **Genre Theory Composer**: `GenreTheoryRules` for all 5 genres, `SectionRoleRules`, POD `RecordedRiffPattern`, `ComposedArrangement`, kick-to-bass lock, chord-tone-anchored strong beats (`0, 4, 8, 12`), and genre-authentic `leadFlourish` + `turnaroundFillDrums`
  - [src/music_core/song_director.h](src/music_core/song_director.h) / [src/music_core/song_director.cpp](src/music_core/song_director.cpp) — State-driven `SongDirector` with phrase-locked `PendingTransitionType` queue (`barInPhrase`, `phraseLengthBars`, `QueueTransition`, `ExtendUnlockPickupIfLate`), `SetRecordedRiff` / `RecomposeVariation` blending `TheoryComposer` variations with `GenrePack` templates, and `BuildLaneStyle::LeadFlourish`
- **Phase 2–7A (`audio_engine`):**
  - [src/audio_engine/spsc_queue.h](src/audio_engine/spsc_queue.h) — Lock-free `SpscQueue<T, Capacity>`
  - [src/audio_engine/fft.h](src/audio_engine/fft.h) — Allocation-free iterative radix-2 `Fft256` with Hann windowing and 32-band log-spaced spectrum mapping
  - [src/audio_engine/telemetry.h](src/audio_engine/telemetry.h) — `AudioTelemetry` (including `barInPhrase`, `pendingTransition`, `customRiffActive`, `leadFlourishActive`, `songMode`, `buildStage`, `evolutionBridgeActive`, `buildTargetSteps`, `unisonHitCounter`, `activeSpotlightMode`, `spectrum[32]`, `intensityLayer`), `ClampIntensityLayer`, and `TripleBuffer<T>`
  - [src/audio_engine/dsp_synth.h](src/audio_engine/dsp_synth.h) / [src/audio_engine/dsp_synth.cpp](src/audio_engine/dsp_synth.cpp) — Allocation-free stereo DSP synthesizer (untouched in Phase 7A)
  - [src/audio_engine/audio_engine.h](src/audio_engine/audio_engine.h) / [src/audio_engine/audio_engine.cpp](src/audio_engine/audio_engine.cpp) — `SongDirector`-driven sequencer with phrase-locked transitions (no mid-bar cuts on `TrackEvolution`, `SignatureBreak`, `UnisonBreak`, `EvolutionBridge`, or `Breakdown` start/exit), automatic Bar-4 pickup cue (filter lift, noise/cymbal swell, tom/snare roll, final-subdivision harmonic pull-back -> Beat-1 Crash/Kick impact), lock-free `CommitRecordedRiff` & `TriggerLeadFlourishGate`, and genre-voiced `LeadFlourish` gate solos
- **Phase 3A–7A (`game`):**
  - [src/game/visualizer_scene.h](src/game/visualizer_scene.h) / [src/game/visualizer_scene.cpp](src/game/visualizer_scene.cpp) — Wires `InputController`, `VfxRenderer`, and `ArenaGame`
  - [src/game/riff_builder.h](src/game/riff_builder.h) / [src/game/riff_builder.cpp](src/game/riff_builder.cpp) — Cross-genre Lock-In / Evolution Bridge `RiffBuilder` planner & live `RecordedRiffPattern` recorder (sparse early bars -> driving mid bars -> glowing gold/violet `LeadFlourish` final-bar gate)
  - [src/game/enemy_system.h](src/game/enemy_system.h) / [src/game/enemy_system.cpp](src/game/enemy_system.cpp) — Self-contained Free-Flight arcade enemy simulation (`SwarmDrone`, `FlankSkimmer`, `BeatTurret`)
  - [src/game/arena_game.h](src/game/arena_game.h) / [src/game/arena_game.cpp](src/game/arena_game.cpp) — Integrated `RiffBuilder` with `LeadFlourish` gates & `CUSTOM RIFF LOCKED!` unlock banner, slimmed ~45–50% thinner glowing crimson `BezierModRail` lines, ~1.7x wider chained segment spacing, and active exit Beat-Dash aiming into `CanMagneticChainCapture`
  - [src/game/vfx_renderer.h](src/game/vfx_renderer.h) / [src/game/vfx_renderer.cpp](src/game/vfx_renderer.cpp) — Raw framebuffer VFX pipeline, procedural wings, HUD renderer, **Peripheral Horizontal Beat Pulse**, and `RenderBeatMetronome`
  - [src/game/arena_rules.h](src/game/arena_rules.h) — Mode enums (including `BuildWallKind::PartialLeadFlourishSub` and `BuildGateLaneKind::LeadFlourish`), `OrbTier`, `TrackProgressionState`, `PowerUpState`, `ChordGateSequenceState`, `PhaseSweepBarrier`, and tightened `CanMagneticChainCapture` (`kBezierChainCaptureRadius = 3.15f`, `kBezierChainCaptureConeDot = 0.62f`)
  - [src/game/scene_mode.h](src/game/scene_mode.h), [src/game/input_state.h](src/game/input_state.h), [src/game/game_meshes.h](src/game/game_meshes.h), [src/game/color_palette.h](src/game/color_palette.h), [src/game/wing_visualizer.h](src/game/wing_visualizer.h), [src/game/demo_sandbox_scene.h](src/game/demo_sandbox_scene.h)
- **Host Entry Point:** [src/main.cpp](src/main.cpp) — SDL3 `SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD` loop (`--visualizer` default, `--demo` flag, `F1` runtime toggle, `ESC` quit)
- **Unit Tests:** [tests/music_core_tests.cpp](tests/music_core_tests.cpp), [tests/audio_engine_tests.cpp](tests/audio_engine_tests.cpp), [tests/game_tests.cpp](tests/game_tests.cpp)
- **Untouched Core:** `external/`, `math/`, `renderer/`, `scene/`

## Controls & Hotkeys
- **Gameplay (Keyboard + Mouse):**
  - `WASD`: Move craft (constrained to the horizontal rail in `LockInBuild`; full 2D arena in `FreeFlight`)
  - `Mouse Cursor`: Aim
  - `Left Mouse Button`: Fire Beat-Pulse Shots (disabled during `LockInBuild`; on-beat shots deal double damage)
  - `Space` / `Right Mouse Button`: Beat-Dash (`1.05s` cooldown; lateral dash in `LockInBuild`; mid-rail eject disabled on `BezierModRail`, dash at exit launch zone `t >= 0.72` or natural exit flight chains magnetically into the next rail segment with `PERFECT CHAIN!` `+50%` on-beat bonus)
  - `Enter` / `R`: Restart when in Game Over state
- **Gameplay (DualSense / SDL Gamepad):**
  - `Left Stick`: Move craft
  - `Right Stick`: Aim (auto-switches cleanly between Mouse and Right Stick)
  - `R2` / `R1`: Fire Beat-Pulse Shots
  - `L2` / `L1` / `Cross (South)`: Beat-Dash
  - `Start` / `Cross (South)`: Restart when in Game Over state
- **Debug / Sandbox Hotkeys:**
  - `G`: Cycle genre packs live (`DARK TECHNO` -> `MELODIC HOUSE` -> `DUBSTEP` -> `GROOVE METAL` -> `SYMPHONIC METAL`)
  - `L`: Enter Seamless Evolution Bridge (`BRIDGE 1/3..3/3`) from Free-Flight, or step through `LockInBuild` / `Bridge` walls (`Stage 0..5 -> FreeFlightGroove Drop Unlock`)
  - `U`: Queue a bar-aligned 2-bar **Unison Staccato Break** (melody drops to `0.0x` while drums, bass, and guitars/synths slam unison staccato hits)
  - `J`: Spawn a fresh high-visibility glowing red chained `BezierModRail` ahead of the player during Free-Flight
  - `B`: Trigger the active genre's Breakdown sequence (`BreakdownTension -> BreakdownDrop`)
  - `N`: Queue a 2-bar Genre Signature Break on the next bar boundary
  - `V`: Cycle procedural Wing Visualizer mode (`BARS`, `BLOBS`, `PLASMA`, `FRACTAL`, `VORTEX`, `MOIRE`, `AURORA`, `SUPERNOVA`, `HYPERSTORM`)
  - `C`: Cycle curated Color Palettes live (`CYBER NEON`, `MOLTEN OBSIDIAN`, `ACID EMERALD`, `ASTRAL UV`, `BLOOD MOON`, `GLACIAL GOLD`, `SYNTHWAVE`, `SYMPHONIC`)
  - `1`–`6`: Switch active chord degree (I–VI) and trigger quantized chord stab
  - `Tab`: Cycle drum presets (`FourOnTheFloor`, `SynthwaveDrive`, `Breakbeat`, `EuclideanTechno`)
  - `K`: Cycle scales (`NaturalMinor`, `Dorian`, `Phrygian`, `MinorPentatonic`, `HarmonicMinor`, `PhrygianDominant`)
  - `Up` / `Down`: Adjust BPM by `±4`
  - `P`: Play / pause audio
  - `F1`: Toggle between Visualizer Arena and Demo Sandbox
  - `ESC`: Quit

## Build & Test Status
- Configured and clean-built in Release (`MSVC x64`, `/W4`, zero warnings) across `music_core`, `music_core_tests`, `audio_engine_tests`, `game_tests`, and `freebass`.
- `ctest --test-dir build -C Release --output-on-failure`: 3/3 test suites passing (`music_core_tests`, `audio_engine_tests`, `game_tests`).
- `freebass.exe --visualizer` smoke-tested launching cleanly.
