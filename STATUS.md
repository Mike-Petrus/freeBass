# Project Status (Phase 3B Complete)

## CMake Targets & Module Boundaries
- `music_core` (`STATIC` library) — Pure C++20 (`cxx_std_20`, extensions off). Zero dependencies on SDL3, `third_party/`, `renderer/`, `scene/`, or `math/`.
- `music_core_tests` (executable, registered with CTest) — Links only `music_core`. Uses Release-safe `CHECK(cond)` assertions (no `<cassert>`).
- `audio_engine_tests` (executable, registered with CTest) — Links `music_core` and compiles `src/audio_engine/dsp_synth.cpp`. Tests `audio::SpscQueue`, `audio::TripleBuffer<AudioTelemetry>`, `audio::ClampIntensityLayer`, `audio::Fft256` sine-bin accuracy, and `audio::DspSynth` Dark Techno output bounds & layer-0-vs-4 spectral brightness without SDL3/TSF dependencies.
- `game_tests` (executable, registered with CTest) — Tests twin-stick deadzone/normalization (`ApplyRadialDeadzone`, `NormalizeVec2`, `ComputeMouseAimWorld`), combo-to-layer progression (`ComboToIntensityLayer`, `ComboProgressInTier`), beat-sync windows (`IsOnBeatWindow`), BPM scroll scaling (`ComputeScrollSpeed`), and outward CCW winding on `CreatePlayerCraftMesh` / `CreateOctahedronMesh`.
- `freebass` (executable) — Links `music_core` and `SDL3::SDL3`, compiles `src/audio_engine/dsp_synth.cpp`, `src/audio_engine/audio_engine.cpp`, and `third_party/tsf.h` via `src/audio_engine/tsf_impl.cpp`, defines `FREEBASS_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"`, and copies `SDL3.dll` alongside the binary on Windows.

## Public Headers & Entry Points
- **Phase 1 (`music_core`):**
  - [src/music_core/music_core.h](src/music_core/music_core.h) — Umbrella header
  - [src/music_core/pitch.h](src/music_core/pitch.h) — Pitch classes, 9 scale types, `ScalePitchClassMask`, `IsInScale`, `SnapToScale`, `DegreeToMidi`, `MidiToFreqHz`
  - [src/music_core/chords.h](src/music_core/chords.h) — Diatonic triads/7ths, inversions, spread voicings, stateful `Arpeggiator`
  - [src/music_core/rhythm.h](src/music_core/rhythm.h) — GM drum constants (`kDrumChannel = 9`), `StepPattern`, `GenerateEuclidean`, `DrumKitPattern`, 4 built-in `DrumPreset` patterns
  - [src/music_core/clock.h](src/music_core/clock.h) — Sample-accurate `BpmClock` and `QuantizeNext` grid quantizer
- **Phase 2, 3A & 3B (`audio_engine`):**
  - [src/audio_engine/spsc_queue.h](src/audio_engine/spsc_queue.h) — Lock-free `SpscQueue<T, Capacity>`
  - [src/audio_engine/fft.h](src/audio_engine/fft.h) — Allocation-free iterative radix-2 `Fft256` with Hann windowing and 32-band log-spaced spectrum mapping
  - [src/audio_engine/telemetry.h](src/audio_engine/telemetry.h) — `AudioTelemetry` (including `midEnergy`, `highEnergy`, `kickPulse`, `spectrum[32]`, `intensityLayer`), `ClampIntensityLayer`, and wait-free `TripleBuffer<T>`
  - [src/audio_engine/dsp_synth.h](src/audio_engine/dsp_synth.h) / [src/audio_engine/dsp_synth.cpp](src/audio_engine/dsp_synth.cpp) — Pure-C++ stereo DSP synthesizer configured via `StyleSoundProfile` (Dark Techno default: `132.0` BPM, `D Phrygian`, `EuclideanTechno`): zero-allocation Kick (`165 -> 46 Hz` sweep + click + `tanh` drive), multi-tap Clap/Snare/Rimshot, metallic HP-filtered Closed/Open Hats, monophonic Acid/Sub Bass with glide & resonant TPT SVF, 12-voice detuned Supersaw/Pluck pool with shared layer-swept resonant TPT SVF (`600 Hz -> 9500 Hz`), kick-triggered sidechain ducking (`0.65` depth), dotted-8th stereo ping-pong delay, and master `tanh` glue / `-1 dB` ceiling
  - [src/audio_engine/audio_engine.h](src/audio_engine/audio_engine.h) / [src/audio_engine/audio_engine.cpp](src/audio_engine/audio_engine.cpp) — Primary Dark Techno DSP engine + optional TinySoundFont mix (`0.0f` default gain), lock-free `SetIntensityLayer(0..4)`, `TriggerFailPulse()`, `TriggerDashWhoosh(onBeat)`, and real-time 256-point FFT + energy telemetry publishing
  - [src/audio_engine/tsf_impl.cpp](src/audio_engine/tsf_impl.cpp), [third_party/tsf.h](third_party/tsf.h)
- **Phase 3A & 3B (`game`):**
  - [src/game/scene_mode.h](src/game/scene_mode.h) — `game::ISceneMode` host/scene interface
  - [src/game/input_state.h](src/game/input_state.h) / [src/game/input_state.cpp](src/game/input_state.cpp) — Unified Keyboard+Mouse and `SDL_Gamepad` (DualSense/standard) twin-stick input with hot-plugging, `0.15f` radial deadzone, and automatic Mouse/Right-Stick aim switching
  - [src/game/game_meshes.h](src/game/game_meshes.h) — Solid Blinn-Phong `CreatePlayerCraftMesh()` & `CreateOctahedronMesh()`
  - [src/game/vfx_renderer.h](src/game/vfx_renderer.h) / [src/game/vfx_renderer.cpp](src/game/vfx_renderer.cpp) — Centered **3:4 playfield corridor** (`kArenaHalfW = 6.15f`, `kArenaHalfH = 8.2f`) bordered by kick-bowing/event-flashing side energy rails, **left & right full-height visualizer wings** (mirrored 32-band FFT spectrum bars with peak-hold caps + vertical stereo waveform ribbons), reactive interior depth pulses/chevrons, centered intensity-scaled oscilloscope core, and smooth 5-layer neon palette interpolation (`SampleLayerPalette`)
  - [src/game/arena_rules.h](src/game/arena_rules.h) — Combo-to-layer thresholds (`0, 5, 12, 22, 35`), beat-sync windowing, and BPM scroll speed rules
  - [src/game/arena_game.h](src/game/arena_game.h) / [src/game/arena_game.cpp](src/game/arena_game.cpp) — Structured 4-bar musical phrasing with breathing room & entity caps, unmistakable 4-role silhouettes (cyan Melodic Orbs, magenta/gold Chord Gates, crimson Hazard Shards with graze spark/hi-hat, solid 3D Harmonic Cores with wireframe lock/health ring + shockwave shatter), **hit-only weapon audio** (silent empty shots; quantized synth plucks on core impacts and 8-step arp bursts on shatter; filtered noise dash whoosh), and corridor-framed minimal geometric HUD
  - [src/game/visualizer_scene.h](src/game/visualizer_scene.h) / [src/game/visualizer_scene.cpp](src/game/visualizer_scene.cpp) — Wires `InputController`, `VfxRenderer`, and `ArenaGame` with Dark Techno defaults (`132.0` BPM, `D Phrygian`, `EuclideanTechno`) and preserved debug hotkeys
  - [src/game/demo_sandbox_scene.h](src/game/demo_sandbox_scene.h) / [src/game/demo_sandbox_scene.cpp](src/game/demo_sandbox_scene.cpp) — Isolated four-cube demo & orbit camera
- **Host Entry Point:** [src/main.cpp](src/main.cpp) — SDL3 `SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD` loop (`--visualizer` default, `--demo` flag, `F1` runtime toggle, `ESC` quit)
- **Unit Tests:** [tests/music_core_tests.cpp](tests/music_core_tests.cpp), [tests/audio_engine_tests.cpp](tests/audio_engine_tests.cpp), [tests/game_tests.cpp](tests/game_tests.cpp)
- **Untouched Renderer Core:** `external/`, `math/`, `renderer/`, and `scene/`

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
- `freebass.exe` smoke-tested launching cleanly into Visualizer Arena mode with the native Dark Techno DSP synth engine and 3:4 corridor / FFT visualizer wings.
