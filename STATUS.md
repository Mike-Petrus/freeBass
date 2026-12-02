# Project Status (Phase 3C Complete)

## CMake Targets & Module Boundaries
- `music_core` (`STATIC` library) — Pure C++20 (`cxx_std_20`, extensions off). Zero dependencies on SDL3, `third_party/`, `renderer/`, `scene/`, or `math/`.
- `music_core_tests` (executable, registered with CTest) — Links only `music_core`. Uses Release-safe `CHECK(cond)` assertions (no `<cassert>`).
- `audio_engine_tests` (executable, registered with CTest) — Links `music_core` and compiles `src/audio_engine/dsp_synth.cpp`. Tests `audio::SpscQueue`, `audio::TripleBuffer<AudioTelemetry>`, `audio::ClampIntensityLayer`, `audio::Fft256` sine-bin accuracy, `audio::DspSynth` Dark Techno output bounds & layer-0-vs-4 spectral brightness, continuous stereo `DroneVoice` attack/decay, sample-accurate 8-bar `Breakdown` state progression (`Tension -> Drop -> None`), and telemetry breakdown/section POD fields without SDL3/TSF dependencies.
- `game_tests` (executable, registered with CTest) — Tests twin-stick deadzone/normalization (`ApplyRadialDeadzone`, `NormalizeVec2`, `ComputeMouseAimWorld`), combo-to-layer progression (`ComboToIntensityLayer`, `ComboProgressInTier`), beat-sync windows (`IsOnBeatWindow`), BPM scroll scaling (`ComputeScrollSpeed`), outward CCW winding on `CreatePlayerCraftMesh` / `CreateOctahedronMesh`, `TrackProgressionState` (`1x -> 2x -> 4x -> 8x -> 20x` breakdown ladder, damage tier drop, post-breakdown `1x` reset), `kGatesForEvolution = 3` gate streak & section evolution, and `0.85f` ship scale tuning.
- `freebass` (executable) — Links `music_core` and `SDL3::SDL3`, compiles `src/audio_engine/dsp_synth.cpp`, `src/audio_engine/audio_engine.cpp`, `third_party/tsf.h` via `src/audio_engine/tsf_impl.cpp`, and `src/game/` sources (`arena_game.cpp`, `demo_sandbox_scene.cpp`, `input_state.cpp`, `vfx_renderer.cpp`, `visualizer_scene.cpp`, `wing_visualizer.cpp`), defines `FREEBASS_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"`, and copies `SDL3.dll` alongside the binary on Windows.

## Public Headers & Entry Points
- **Phase 1 (`music_core`):**
  - [src/music_core/music_core.h](src/music_core/music_core.h) — Umbrella header
  - [src/music_core/pitch.h](src/music_core/pitch.h) — Pitch classes, 9 scale types, `ScalePitchClassMask`, `IsInScale`, `SnapToScale`, `DegreeToMidi`, `MidiToFreqHz`
  - [src/music_core/chords.h](src/music_core/chords.h) — Diatonic triads/7ths, inversions, spread voicings, stateful `Arpeggiator`
  - [src/music_core/rhythm.h](src/music_core/rhythm.h) — GM drum constants (`kDrumChannel = 9`), `StepPattern`, `GenerateEuclidean`, `DrumKitPattern`, 4 built-in `DrumPreset` patterns
  - [src/music_core/clock.h](src/music_core/clock.h) — Sample-accurate `BpmClock` and `QuantizeNext` grid quantizer
- **Phase 2, 3A, 3B & 3C (`audio_engine`):**
  - [src/audio_engine/spsc_queue.h](src/audio_engine/spsc_queue.h) — Lock-free `SpscQueue<T, Capacity>`
  - [src/audio_engine/fft.h](src/audio_engine/fft.h) — Allocation-free iterative radix-2 `Fft256` with Hann windowing and 32-band log-spaced spectrum mapping
  - [src/audio_engine/telemetry.h](src/audio_engine/telemetry.h) — `AudioTelemetry` (including `midEnergy`, `highEnergy`, `kickPulse`, `breakdownPhase`, `breakdownProgress`, `trackSection`, `spectrum[32]`, `intensityLayer`), `ClampIntensityLayer`, and wait-free `TripleBuffer<T>`
  - [src/audio_engine/dsp_synth.h](src/audio_engine/dsp_synth.h) / [src/audio_engine/dsp_synth.cpp](src/audio_engine/dsp_synth.cpp) — Pure-C++ stereo DSP synthesizer configured via `StyleSoundProfile` (Dark Techno default: `132.0` BPM, `D Phrygian`, `EuclideanTechno`): zero-allocation Kick, multi-tap Clap/Snare/Rimshot, metallic HP-filtered Hats, Acid/Sub Bass, 12-voice detuned Supersaw/Pluck pool, **Continuous Stereo Drone Pad Voice** (`SetDroneChord` / `SetDroneState` with detuned saw+triangle+sub, resonant stereo SVFs, LFO movement, ~180ms swell attack / ~350ms release, and sidechain breathing), and **Autonomous 8-Bar Breakdown State Machine** (`TriggerBreakdown`: 2-bar noise riser + accelerating 8th->16th->32nd snare/hat roll + SVF dip/rise -> 6-bar chaotic drop climax with wide filters and boosted drive -> clean settlement)
  - [src/audio_engine/audio_engine.h](src/audio_engine/audio_engine.h) / [src/audio_engine/audio_engine.cpp](src/audio_engine/audio_engine.cpp) — Primary Dark Techno DSP engine + optional TinySoundFont mix (`0.0f` default gain), lock-free `SetIntensityLayer(0..4)`, `SetDroneState`, `TriggerTrackEvolution(0..3)` (4 Dark Techno chord progression tables, 4 distinct bassline motifs, and 1-bar snare/percussion fill on next bar), `TriggerBreakdown()`, `TriggerFailPulse()`, `TriggerDashWhoosh(onBeat)`, and real-time FFT + breakdown/section telemetry publishing
  - [src/audio_engine/tsf_impl.cpp](src/audio_engine/tsf_impl.cpp), [third_party/tsf.h](third_party/tsf.h)
- **Phase 3A, 3B & 3C (`game`):**
  - [src/game/scene_mode.h](src/game/scene_mode.h) — `game::ISceneMode` host/scene interface
  - [src/game/input_state.h](src/game/input_state.h) / [src/game/input_state.cpp](src/game/input_state.cpp) — Unified Keyboard+Mouse and `SDL_Gamepad` twin-stick input with hot-plugging, `0.15f` radial deadzone, and automatic Mouse/Right-Stick aim switching
  - [src/game/game_meshes.h](src/game/game_meshes.h) — Solid Blinn-Phong `CreatePlayerCraftMesh()` & `CreateOctahedronMesh()`
  - [src/game/wing_visualizer.h](src/game/wing_visualizer.h) / [src/game/wing_visualizer.cpp](src/game/wing_visualizer.cpp) — Pre-allocated quarter-resolution (`4x4` block) symmetrically mirrored procedural wing renderer supporting 4 audio-reactive modes (`SpectrumBars`, `MetaballBlobs`, `PlasmaClouds`, `AudioFractals`) and `~0.8s` vertical/radial scan-flash wipe + crossfade transitions
  - [src/game/vfx_renderer.h](src/game/vfx_renderer.h) / [src/game/vfx_renderer.cpp](src/game/vfx_renderer.cpp) — Centered **3:4 playfield corridor** (`kArenaHalfW = 6.15f`, `kArenaHalfH = 8.2f`), `WingVisualizer` integration, section accent palette shifting, zero-dependency **5x7 bitmap pixel font** (`DrawPixelText` / `MeasurePixelTextWidth`), reactive interior depth pulses/chevrons, centered oscilloscope core, and phosphor trail pass
  - [src/game/arena_rules.h](src/game/arena_rules.h) — Combo-to-layer thresholds, beat-sync windowing, BPM scroll speed, 15% ship scale tuning (`kPlayerScaleFactor = 0.85f`), `kGatesForEvolution = 3`, and `TrackProgressionState` (`1x -> 2x -> 4x -> 8x -> 20x` breakdown ladder)
  - [src/game/arena_game.h](src/game/arena_game.h) / [src/game/arena_game.cpp](src/game/arena_game.cpp) — **Active Track Control** with staggered Choice Type A/B/C phrasing, **Chord Progression Gates**, elongated vertical **Drone Tunnel Gates** (with smooth drone swell, upward sparks, continuous score ticking, and 65% completion), **3-Gate Track Evolution**, **Multiplier Ladder (`1x -> 2x -> 4x -> 8x`)**, **Armored Breakdown Core**, **`20x` Breakdown Bonus Round** (2-bar tension + 6-bar chaotic bonus orb/hazard frenzy -> clean `1x` reset), and crisp 5x7 Pixel-HUD (score, multiplier, 3 streak chevrons, breakdown charge/progress bar, wing mode badge, fading event banners)
  - [src/game/visualizer_scene.h](src/game/visualizer_scene.h) / [src/game/visualizer_scene.cpp](src/game/visualizer_scene.cpp) — Wires `InputController`, `VfxRenderer`, and `ArenaGame` with Dark Techno defaults (`132.0` BPM, `D Phrygian`, `EuclideanTechno`) and `V` wing mode cycle hotkey
  - [src/game/demo_sandbox_scene.h](src/game/demo_sandbox_scene.h) / [src/game/demo_sandbox_scene.cpp](src/game/demo_sandbox_scene.cpp) — Isolated four-cube demo & orbit camera
- **Host Entry Point:** [src/main.cpp](src/main.cpp) — SDL3 `SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD` loop (`--visualizer` default, `--demo` flag, `F1` runtime toggle, `ESC` quit)
- **Unit Tests:** [tests/music_core_tests.cpp](tests/music_core_tests.cpp), [tests/audio_engine_tests.cpp](tests/audio_engine_tests.cpp), [tests/game_tests.cpp](tests/game_tests.cpp)
- **Untouched Core & Pure Library:** `external/`, `math/`, `renderer/`, `scene/`, and `src/music_core/`

## Controls & Hotkeys
- **Gameplay (Keyboard + Mouse):**
  - `WASD`: Move craft
  - `Mouse Cursor`: Aim
  - `Left Mouse Button`: Fire Beat-Pulse Shots (silent on empty shot; on-beat shots deal double damage and trigger quantized synth plucks on core hits)
  - `Space` / `Right Mouse Button`: Beat-Dash (filtered noise whoosh; on-beat widens burst, shatters shards/cores, & triggers pad accent)
  - `Enter` / `R`: Restart when in Game Over state
- **Gameplay (DualSense / SDL Gamepad):**
  - `Left Stick`: Move craft
  - `Right Stick`: Aim (auto-switches cleanly between Mouse and Right Stick)
  - `R2` / `R1`: Fire Beat-Pulse Shots
  - `L2` / `L1` / `Cross (South)`: Beat-Dash
  - `Start` / `Cross (South)`: Restart when in Game Over state
- **Debug / Sandbox Hotkeys:**
  - `V`: Cycle procedural Wing Visualizer mode (`BARS`, `BLOBS`, `PLASMA`, `FRACTAL`)
  - `1`–`6`: Switch active chord degree (I–VI) and trigger quantized chord stab
  - `Tab`: Cycle drum presets (`FourOnTheFloor`, `SynthwaveDrive`, `Breakbeat`, `EuclideanTechno`)
  - `K`: Cycle scales (`NaturalMinor`, `Dorian`, `Phrygian`, `MinorPentatonic`, `HarmonicMinor`)
  - `Up` / `Down`: Adjust BPM by `±4`
  - `P`: Play / pause audio
  - `F1`: Toggle between Visualizer Arena and Demo Sandbox
  - `ESC`: Quit

## Build & Test Status
- Configured and clean-built in Release (`MSVC x64`, `/W4`, zero warnings) across `music_core`, `music_core_tests`, `audio_engine_tests`, `game_tests`, and `freebass`.
- `ctest --test-dir build -C Release --output-on-failure`: 3/3 test suites passing (`music_core_tests`, `audio_engine_tests`, `game_tests`).
- `freebass.exe` smoke-tested launching cleanly into Visualizer Arena mode with Active Track Control, Drone Tunnels, 20x Breakdown Round, and procedural Wing Visualizers.
