# Project Status (Phase 6C.2 Complete)

## CMake Targets & Module Boundaries
- `music_core` (`STATIC` library) — Pure C++20 (`cxx_std_20`, extensions off). Zero dependencies on SDL3, `third_party/`, `renderer/`, `scene/`, or `math/`.
- `music_core_tests` (executable, registered with CTest) — Links only `music_core`. Uses Release-safe `CHECK(cond)` assertions (no `<cassert>`). Includes `TestGenreLibrary` verifying all **5 `GenrePack`s** (`DarkTechno`, `MelodicHouse`, `Dubstep`, `GrooveMetal`, `SymphonicMetal`), 5 `SongSection`s per pack, 4 distinct `arpMotifs`, 3 distinct 1-bar `fills` / `bassFills` / `leadFills`, expanded **`kPoolSize = 10`** combinatorial pools (**10 `drumPool`**, **10 `bassPool`**, **10 `leadPool`**, **10 `progPool`**), **3 `breakdowns`** (with 32-step crushing half-time `GrooveMetal` / `SymphonicMetal` `BreakdownDrop` chugs & sparse octave/fifth accents), **4 2-bar `signatureBreaks`** (including dedicated **Unison Staccato Break** with zero melody), **6 `buildStages` (`0..5`)**, `ParseDrumTrack`/`ParseMelodicPattern` + mutation helpers, and `TestSongDirector` (state-driven **6-stage** initial `LockInBuild` `0 -> 5 -> FreeFlightGroove`, **3-step Seamless `EnterEvolutionBridge()`** keeping drums/bass pumping underneath, `CommitBuildGate` (`Straight`, `Complex`, `ChordShift`, `laneSwitched`), organic `FreeFlightGroove` breathing, non-repeating `TriggerSignatureBreak()`, dedicated `TriggerUnisonBreak()`, and `ShiftKey()` modulation).
- `audio_engine_tests` (executable, registered with CTest) — Links `music_core` and `SDL3::SDL3`, compiles `src/audio_engine/audio_engine.cpp`, `src/audio_engine/dsp_synth.cpp`, and `src/audio_engine/tsf_impl.cpp`. Tests `audio::SpscQueue`, `audio::TripleBuffer<AudioTelemetry>`, `audio::ClampIntensityLayer`, `audio::Fft256`, `DspSynth`, `TestAllGenresRenderSections` across all **5 genres**, telemetry POD fields (including `songMode`, `buildStage`, `evolutionBridgeActive`, `buildTargetSteps`, and `unisonHitCounter`), `TestAudioEngineBreakdownProtection`, `TestMetalLeadGuitarAndExpressiveHooks`, `TestSignatureBreaksAndGenreVoicedStaggeredGates`, bar-aligned `TestSpotlightMixMetalBassAndBreakdownExit`, **`TestProgressiveBuildStagesAndUnisonBreaks`**, **`TestMasterDjRailFilterSweepAndDubstepSubIsolation`**, **`TestPhase6BAudioMixUnisonAndDjFilter`**, and **`TestPhase6CMetalGuitarAndPowerAccentSanity`** (warm low-mid body shelf, soft-knee asymmetric `tanh` saturation, `~2.7–2.85 kHz` cabinet roll-off, Heavy Octave/Fifth Power Accent, and external TSF guitar bus sanity with drum mix untouched).
- `game_tests` (executable, registered with CTest) — Links `music_core` and `SDL3::SDL3`, compiles game simulation, **`enemy_system`**, palette, VFX, wing visualizer, audio engine, and untouched renderer/mesh sources. Tests twin-stick input, meshes, `TrackProgressionState`, `PowerUpState`, `ChordGateSequenceState`, `PhaseSweepBarrier`, `ColorPalette`, `BezierModRail`, `HeavyJuggernaut`, `SweepingSentinel`, `TestLockInBuildAndRelockRing`, `TestUnisonBreakSyncAndOnBeatWindow`, `TestPhase6CTransitionCleanup`, `TestPhase6CStrictComboDecayAndBreakdownLock`, `TestPhase6CEnemySystem`, `TestPhase6CFastRailPositionAndFairUnison`, **`TestPhase6C2Strict20xBreakdownCoreGate`**, **`TestPhase6C2BreakdownOrbTiers`**, and **`TestPhase6C2BezierRailHotkeyAndClearEffect`**.
- `freebass` (executable) — Links `music_core` and `SDL3::SDL3`, compiles `src/audio_engine/`, `src/game/` (including `enemy_system.cpp`), and untouched `renderer/` + `scene/` sources; defines `FREEBASS_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"` and copies `SDL3.dll` alongside the binary on Windows.

## Public Headers & Entry Points
- **Phase 1, 4A, 5B–5D & 6A–6C (`music_core`):**
  - [src/music_core/music_core.h](src/music_core/music_core.h) — Umbrella header
  - [src/music_core/pitch.h](src/music_core/pitch.h) / [src/music_core/pitch.cpp](src/music_core/pitch.cpp) — Pitch classes, 10 scale types (including `PhrygianDominant`), `ScalePitchClassMask`, `IsInScale`, `SnapToScale`, `DegreeToMidi`, `MidiToFreqHz`, `PitchClassName`, `ScaleShortName`, `FormatKeyName`
  - [src/music_core/chords.h](src/music_core/chords.h) — Diatonic triads/7ths, inversions, spread voicings, stateful `Arpeggiator`
  - [src/music_core/rhythm.h](src/music_core/rhythm.h) — GM drum constants (`kDrumChannel = 9`, `kLowTom`, `kMidTom`, `kHighTom`, `kChina`), `StepPattern`, `GenerateEuclidean`, `DrumKitPattern`, 4 built-in `DrumPreset` patterns
  - [src/music_core/clock.h](src/music_core/clock.h) — Sample-accurate `BpmClock` and `QuantizeNext` grid quantizer
  - [src/music_core/genre_library.h](src/music_core/genre_library.h) / [src/music_core/genre_library.cpp](src/music_core/genre_library.cpp) — Zero-allocation POD multi-genre library (`DarkTechno`, `MelodicHouse`, `Dubstep`, `GrooveMetal`, `SymphonicMetal`): **`kPoolSize = 10`** pools, **`kBuildStageCount = 6`** genre-authentic `BuildStageProfile`s (`buildStages[0..5]`), crushing 32-step half-time `GrooveMetal` & `SymphonicMetal` `BreakdownDrop` chugs, **`kSignatureBreakCount = 4`** (`UnisonBreak()` at index 3), plus `ParseDrumTrack`, `ParseMelodicPattern`, and deterministic mutation helpers
  - [src/music_core/song_director.h](src/music_core/song_director.h) / [src/music_core/song_director.cpp](src/music_core/song_director.cpp) — State-driven `SongDirector` (`SongMode`: `LockInBuild`, `FreeFlightGroove`, `Breakdown`; `BuildLaneStyle`: `Straight`, `Complex`, `ChordShift`; 6-step `EnterLockInBuild`, 3-step `EnterEvolutionBridge` with steady drums/bass underneath, `CommitBuildGate`, `TriggerUnisonBreak`, `ConsumeBuildDropImpact`, organic non-rigid `FreeFlightGroove` breathing)
- **Phase 2–6C (`audio_engine`):**
  - [src/audio_engine/spsc_queue.h](src/audio_engine/spsc_queue.h) — Lock-free `SpscQueue<T, Capacity>`
  - [src/audio_engine/fft.h](src/audio_engine/fft.h) — Allocation-free iterative radix-2 `Fft256` with Hann windowing and 32-band log-spaced spectrum mapping
  - [src/audio_engine/telemetry.h](src/audio_engine/telemetry.h) — `AudioTelemetry` (including `songMode`, `buildStage`, `evolutionBridgeActive`, `buildTargetSteps`, `arrangementPhase`, `signatureBreakActive`, `signatureBreakIndex`, `unisonHitCounter`, `activeSpotlightMode`, `spectrum[32]`, `intensityLayer`), `ClampIntensityLayer`, and `TripleBuffer<T>`
  - [src/audio_engine/dsp_synth.h](src/audio_engine/dsp_synth.h) / [src/audio_engine/dsp_synth.cpp](src/audio_engine/dsp_synth.cpp) — Allocation-free stereo DSP synthesizer: frozen Monitor-Audible Bass/Double-Bass Drums, Split Dubstep Clean Sine Sub + FM Vowel Growl, Cascaded 2-pole Master DJ Resonant High-Pass Rail Sweep, warm low-mid body + soft-knee asymmetric `tanh` + `~2.7–2.85 kHz` cabinet LPF on Metal rhythm/lead/external TSF guitar, **Heavy Octave / Fifth Power Accent** (`TriggerPinchHarmonic` / `RenderPinchHarmonic` replacing shrill siren squeals), `SetRailModulationHold`, `ChokeLeadAndPadForUnison`, and `SpotlightMode`
  - [src/audio_engine/audio_engine.h](src/audio_engine/audio_engine.h) / [src/audio_engine/audio_engine.cpp](src/audio_engine/audio_engine.cpp) — `SongDirector`-driven sequencer with lock-free `EnterLockInBuild`, `EnterEvolutionBridge`, `CommitBuildGate`, `TriggerBuildRhythmHit`, `TriggerUnisonBreak`, sample-locked `unisonHitCounter` publishing, integrated chord gate transitions, 32-step breakdown drum indexing (`patStep`) with metal dead-space chokes + clean high-register TSF Distortion Guitar / Heavy Octave-Fifth accents, bar-aligned Beat-3 / Beat-1 spotlight fills, and Beat-1 unlock drops
- **Phase 3A–6C.2 (`game`):**
  - [src/game/visualizer_scene.h](src/game/visualizer_scene.h) / [src/game/visualizer_scene.cpp](src/game/visualizer_scene.cpp) — Wires `InputController`, `VfxRenderer`, and `ArenaGame` with genre cycling (`G`), breakdown (`B`), signature break (`N`), progressive Lock-In / Evolution Bridge stepping (`L`), Unison Staccato Break (`U`), immediate red Bezier rail spawn (`J`), wing mode (`V`), and palette cycling (`C`)
  - [src/game/enemy_system.h](src/game/enemy_system.h) / [src/game/enemy_system.cpp](src/game/enemy_system.cpp) — Self-contained Free-Flight arcade enemy simulation (`SwarmDrone` V/flank-arc homing formations, `FlankSkimmer` beat-telegraphed cross-corridor raiders, `BeatTurret` solid 3D Blinn-Phong cores firing beat-synced plasma bolts and detonating nearby bolts on death)
  - [src/game/arena_game.h](src/game/arena_game.h) / [src/game/arena_game.cpp](src/game/arena_game.cpp) — Deterministic `ClearPhaseScopedEntities` transition cleanup across `LockInBuild` / `EvolutionBridge` / `FreeFlight` / `Breakdown`, strict intro `1x` lock, `EvolutionBridge` decay pause, `2.5s` Free-Flight inactivity decay, strict `20x`-only `ArmoredBreakdownCore` gate with core dissolution below `20x` & `20X READY! SHATTER CORE` HUD prompt, `20x` Breakdown lock through non-lethal damage, multi-tier `BreakdownDrop` bonus orbs (`Standard`, `GoldPrism` `3x`, `HyperStar` `6x` with `+HYPER!` callout), frequent `10–14` bar high-visibility glowing crimson-red `BezierModRail` chains with `J` playtest spawn & explosive `ClearingRailEffect` molten-gold/white-cyan segment clears, fair 2-beat `UnisonBreak` pillar telegraphs & 1-beat top-rail missile lock-on reticles, and `EnemySystem` wave integration
  - [src/game/vfx_renderer.h](src/game/vfx_renderer.h) / [src/game/vfx_renderer.cpp](src/game/vfx_renderer.cpp) — Raw framebuffer VFX pipeline, `HyperStarWire`, `DroneChevronWire` & `FlankSkimmerWire` meshes, procedural wings, HUD renderer, **Peripheral Horizontal Beat Pulse**, and `RenderBeatMetronome`
  - [src/game/arena_rules.h](src/game/arena_rules.h) — Mode enums, `OrbTier` (`Standard`, `GoldPrism`, `HyperStar`) + `ComputeOrbBasePoints`, rebalanced 6-tier `TrackProgressionState` (`1x -> 2x -> 4x -> 8x -> 12x -> 20x`, `CanSpawnBreakdownCore()`, `UpdateInactivityDecay`, `OnShieldDamage`, locked `20x` Breakdown), `EvaluateBuildWallCrossing`, `EvaluatePartialSubGateCrossing`, `CanMagneticChainCapture`, `ComputeUnisonMissileCount`, `ComputeUnisonPillarCount`, `IsOnBeatWindow`, `ComputeRailChainProgress`, and `kBezierLockedScrollScale`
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
