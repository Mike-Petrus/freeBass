# Project Status (Phase 3A Complete)

## CMake Targets & Module Boundaries
- `music_core` (`STATIC` library) — Pure C++20 (`cxx_std_20`, extensions off). Zero dependencies on SDL3, `third_party/`, `renderer/`, `scene/`, or `math/`.
- `music_core_tests` (executable, registered with CTest) — Links only `music_core`. Uses Release-safe `CHECK(cond)` assertions (no `<cassert>`).
- `audio_engine_tests` (executable, registered with CTest) — Tests `audio::SpscQueue`, `audio::TripleBuffer<AudioTelemetry>`, `audio::ClampIntensityLayer`, and `AudioTelemetry::intensityLayer` without SDL3/TSF dependencies.
- `game_tests` (executable, registered with CTest) — Tests twin-stick deadzone/normalization (`ApplyRadialDeadzone`, `NormalizeVec2`, `ComputeMouseAimWorld`), combo-to-layer progression (`ComboToIntensityLayer`, `ComboProgressInTier`), beat-sync windows (`IsOnBeatWindow`), BPM scroll scaling (`ComputeScrollSpeed`), and outward CCW winding on `CreatePlayerCraftMesh` / `CreateOctahedronMesh`.
- `freebass` (executable) — Links `music_core` and `SDL3::SDL3`, compiles `third_party/tsf.h` via `src/audio_engine/tsf_impl.cpp`, defines `FREEBASS_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"`, and copies `SDL3.dll` alongside the binary on Windows.

## Public Headers & Entry Points
- **Phase 1 (`music_core`):**
  - [src/music_core/music_core.h](src/music_core/music_core.h) — Umbrella header
  - [src/music_core/pitch.h](src/music_core/pitch.h) — Pitch classes, 9 scale types, `ScalePitchClassMask`, `IsInScale`, `SnapToScale`, `DegreeToMidi`, `MidiToFreqHz`
  - [src/music_core/chords.h](src/music_core/chords.h) — Diatonic triads/7ths, inversions, spread voicings, stateful `Arpeggiator`
  - [src/music_core/rhythm.h](src/music_core/rhythm.h) — GM drum constants (`kDrumChannel = 9`), `StepPattern`, `GenerateEuclidean`, `DrumKitPattern`, 4 built-in `DrumPreset` patterns
  - [src/music_core/clock.h](src/music_core/clock.h) — Sample-accurate `BpmClock` and `QuantizeNext` grid quantizer
- **Phase 2 & 3A (`audio_engine`):**
  - [src/audio_engine/spsc_queue.h](src/audio_engine/spsc_queue.h) — Lock-free `SpscQueue<T, Capacity>`
  - [src/audio_engine/telemetry.h](src/audio_engine/telemetry.h) — `AudioTelemetry` (including `intensityLayer`), `ClampIntensityLayer`, and wait-free `TripleBuffer<T>`
  - [src/audio_engine/audio_engine.h](src/audio_engine/audio_engine.h) / [src/audio_engine/audio_engine.cpp](src/audio_engine/audio_engine.cpp) — Lock-free `SetIntensityLayer(0..4)` & `TriggerFailPulse()` driving 5-tier musical density (Layer 0 sparse kick/root pulse, Layer 1 full drums + bassline, Layer 2 octave bass + bar chord stabs, Layer 3 automatic melodic `autoArp_`, Layer 4 overdrive percussion + heightened harmonic stabs) and fail-state heartbeat pulse, while keeping all quantized note/chord/arp triggers working on top.
  - [src/audio_engine/tsf_impl.cpp](src/audio_engine/tsf_impl.cpp), [third_party/tsf.h](third_party/tsf.h)
- **Phase 3A (`game`):**
  - [src/game/scene_mode.h](src/game/scene_mode.h) — `game::ISceneMode` host/scene interface
  - [src/game/input_state.h](src/game/input_state.h) / [src/game/input_state.cpp](src/game/input_state.cpp) — Unified Keyboard+Mouse and `SDL_Gamepad` (DualSense/standard) twin-stick input with hot-plugging, `0.15f` radial deadzone, and automatic Mouse/Right-Stick aim switching
  - [src/game/game_meshes.h](src/game/game_meshes.h) — Solid Blinn-Phong `CreatePlayerCraftMesh()` & `CreateOctahedronMesh()`
  - [src/game/vfx_renderer.h](src/game/vfx_renderer.h) / [src/game/vfx_renderer.cpp](src/game/vfx_renderer.cpp) — Phosphor framebuffer decay pass (`DecayFramebuffer`), fixed 4096-particle additive pixel explosion pool (`ParticlePool`), overhead `ArenaCamera`, 3D wireframe projection helper, and non-grid backdrop (256-sample radial oscilloscope ring, BPM speed-streaks, beat/damage/dash-reactive perimeter border)
  - [src/game/arena_rules.h](src/game/arena_rules.h) — Combo-to-layer thresholds (`0, 5, 12, 22, 35`), beat-sync windowing, and BPM scroll speed rules
  - [src/game/arena_game.h](src/game/arena_game.h) / [src/game/arena_game.cpp](src/game/arena_game.cpp) — Vertical-scrolling arena simulation (Beat-Pulse Shots, Beat-Dash, Diegetic Beat Ring, Melodic Orbs, Rhythm Gates, Hazard Shards with graze halo, solid Blinn-Phong Harmonic Cores, 4-shield Fail/Game Over state, and minimal geometric HUD)
  - [src/game/visualizer_scene.h](src/game/visualizer_scene.h) / [src/game/visualizer_scene.cpp](src/game/visualizer_scene.cpp) — Wires `InputController`, `VfxRenderer`, and `ArenaGame` with preserved debug hotkeys
  - [src/game/demo_sandbox_scene.h](src/game/demo_sandbox_scene.h) / [src/game/demo_sandbox_scene.cpp](src/game/demo_sandbox_scene.cpp) — Isolated four-cube demo & orbit camera
- **Host Entry Point:** [src/main.cpp](src/main.cpp) — SDL3 `SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD` loop (`--visualizer` default, `--demo` flag, `F1` runtime toggle, `ESC` quit)
- **Unit Tests:** [tests/music_core_tests.cpp](tests/music_core_tests.cpp), [tests/audio_engine_tests.cpp](tests/audio_engine_tests.cpp), [tests/game_tests.cpp](tests/game_tests.cpp)
- **Untouched Renderer Core:** `external/`, `math/`, `renderer/`, and `scene/`

## Controls & Hotkeys
- **Gameplay (Keyboard + Mouse):**
  - `WASD`: Move craft
  - `Mouse Cursor`: Aim
  - `Left Mouse Button`: Fire Beat-Pulse Shots (on-beat shots deal double damage & glow brighter)
  - `Space` / `Right Mouse Button`: Beat-Dash (invincible burst; on-beat widens burst & triggers synth accent)
  - `Enter` / `R`: Restart when in Game Over state
- **Gameplay (DualSense / SDL Gamepad):**
  - `Left Stick`: Move craft
  - `Right Stick`: Aim (auto-switches cleanly between Mouse and Right Stick)
  - `R2` / `R1`: Fire Beat-Pulse Shots
  - `L2` / `L1` / `Cross (South)`: Beat-Dash
  - `Start` / `Cross (South)`: Restart when in Game Over state
- **Debug / Sandbox Hotkeys:**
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
- `freebass.exe` smoke-tested launching into the default Visualizer Arena mode with SoundFont audio and gamepad subsystem active.
