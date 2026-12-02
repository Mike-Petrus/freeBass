# Project Status (Phase 4B Complete)

## CMake Targets & Module Boundaries
- `music_core` (`STATIC` library) — Pure C++20 (`cxx_std_20`, extensions off). Zero dependencies on SDL3, `third_party/`, `renderer/`, `scene/`, or `math/`.
- `music_core_tests` (executable, registered with CTest) — Links only `music_core`. Uses Release-safe `CHECK(cond)` assertions (no `<cassert>`). Includes `TestGenreLibrary` verifying all 4 `GenrePack`s, 5 `SongSection`s per pack, 4 distinct `arpMotifs`, 2 `fills`, and genre-specific rhythmic/harmonic invariants.
- `audio_engine_tests` (executable, registered with CTest) — Links `music_core` and compiles `src/audio_engine/dsp_synth.cpp`. Tests `audio::SpscQueue`, `audio::TripleBuffer<AudioTelemetry>`, `audio::ClampIntensityLayer`, `audio::Fft256` sine-bin accuracy, `audio::DspSynth` Dark Techno output bounds & layer-0-vs-4 spectral brightness, continuous stereo `DroneVoice` attack/decay, sample-accurate 8-bar `Breakdown` state progression (`Tension -> Drop -> None`), `TestAllGenresRenderSections` (rendering 1s of `MainGroove`, `BreakdownTension`, and `BreakdownDrop` across all 4 genres within `[-1.0, 1.0]` with zero NaNs/Infs), and telemetry breakdown/genre/chord POD fields without SDL3/TSF dependencies.
- `game_tests` (executable, registered with CTest) — Tests twin-stick deadzone/normalization (`ApplyRadialDeadzone`, `NormalizeVec2`, `ComputeMouseAimWorld`), combo-to-layer progression (`ComboToIntensityLayer`, `ComboProgressInTier`), beat-sync windows (`IsOnBeatWindow`), BPM scroll scaling (`ComputeScrollSpeed`), outward CCW winding on `CreatePlayerCraftMesh` / `CreateOctahedronMesh`, `TrackProgressionState` (`1x -> 2x -> 4x -> 8x -> 20x` breakdown ladder, damage tier drop, post-breakdown `1x` reset), `kGatesForEvolution = 3` gate streak & section evolution, `0.85f` ship scale tuning, `PowerUpState` (`Overclock` 12s / `PulseMagnet` 10s timers, last-2s warning, refresh/extension, baseline starter gun stats), `ChordGateSequenceState` (3/4-step staggered chord progression tracking & miss guard), and `DetonatePulseMineBlast` radius hazard clearing.
- `freebass` (executable) — Links `music_core` and `SDL3::SDL3`, compiles `src/audio_engine/dsp_synth.cpp`, `src/audio_engine/audio_engine.cpp`, `third_party/tsf.h` via `src/audio_engine/tsf_impl.cpp`, and `src/game/` sources (`arena_game.cpp`, `demo_sandbox_scene.cpp`, `input_state.cpp`, `vfx_renderer.cpp`, `visualizer_scene.cpp`, `wing_visualizer.cpp`), defines `FREEBASS_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"`, and copies `SDL3.dll` alongside the binary on Windows.

## Public Headers & Entry Points
- **Phase 1 & 4A (`music_core`):**
  - [src/music_core/music_core.h](src/music_core/music_core.h) — Umbrella header
  - [src/music_core/pitch.h](src/music_core/pitch.h) — Pitch classes, 9 scale types, `ScalePitchClassMask`, `IsInScale`, `SnapToScale`, `DegreeToMidi`, `MidiToFreqHz`
  - [src/music_core/chords.h](src/music_core/chords.h) — Diatonic triads/7ths, inversions, spread voicings, stateful `Arpeggiator`
  - [src/music_core/rhythm.h](src/music_core/rhythm.h) — GM drum constants (`kDrumChannel = 9`), `StepPattern`, `GenerateEuclidean`, `DrumKitPattern`, 4 built-in `DrumPreset` patterns
  - [src/music_core/clock.h](src/music_core/clock.h) — Sample-accurate `BpmClock` and `QuantizeNext` grid quantizer
  - [src/music_core/genre_library.h](src/music_core/genre_library.h) / [src/music_core/genre_library.cpp](src/music_core/genre_library.cpp) — Zero-allocation POD multi-genre song library (`GenreId`: `DarkTechno`, `MelodicHouse`, `Dubstep`, `GrooveMetal`; 5 `SongSection`s per pack; `ChordProgression`, `NoteStep`, `MelodicPattern`, `SectionArrangement`, `GenreFillPattern`, `GenrePack`, `GetGenrePack()`, `GenreName()`, 4 selectable `arpMotifs`, and 2 1-bar `fills` per genre)
- **Phase 2, 3A, 3B, 3C & 4A (`audio_engine`):**
  - [src/audio_engine/spsc_queue.h](src/audio_engine/spsc_queue.h) — Lock-free `SpscQueue<T, Capacity>`
  - [src/audio_engine/fft.h](src/audio_engine/fft.h) — Allocation-free iterative radix-2 `Fft256` with Hann windowing and 32-band log-spaced spectrum mapping
  - [src/audio_engine/telemetry.h](src/audio_engine/telemetry.h) — `AudioTelemetry` (including `midEnergy`, `highEnergy`, `kickPulse`, `breakdownPhase`, `breakdownProgress`, `trackSection`, `activeGenre`, `activeChordProgLength`, `activeChordIndex`, `spectrum[32]`, `intensityLayer`), `ClampIntensityLayer`, and wait-free `TripleBuffer<T>`
  - [src/audio_engine/dsp_synth.h](src/audio_engine/dsp_synth.h) / [src/audio_engine/dsp_synth.cpp](src/audio_engine/dsp_synth.cpp) — Pure-C++ stereo DSP synthesizer with `MakeGenreProfile` / `ApplyGenreProfile` (`DarkTechno`, `MelodicHouse`, `Dubstep`, `GrooveMetal`): zero-allocation Kick (with tight articulate double-bass kick mode), multi-tap Clap/Snare/Rimshot, metallic HP-filtered Hats, dedicated shimmering `CymbalVoice` (Crash/China/Ride), Acid/Melodic Sub Bass, **Dubstep Wobble Bass Voice** (tempo-synced `1/4`, `1/8`, `1/8T`, `1/16` LFO + dual detuned saw/FM + resonant SVF + waveshaper grit), **Groove-Metal Distorted Guitar Riff Voice** (power-chord oscillators + palm-mute/open dynamics + multi-stage asymmetric overdrive + 4x12 cabinet EQ), 12-voice detuned Supersaw/Pluck pool, **Continuous Stereo Drone Pad Voice**, and **Genre-Aware Breakdown State Machine** (electronic riser/roll vs. Groove-Metal half-time chug breakdown)
  - [src/audio_engine/audio_engine.h](src/audio_engine/audio_engine.h) / [src/audio_engine/audio_engine.cpp](src/audio_engine/audio_engine.cpp) — Genre-driven DSP sequencer reading active `GenrePack` sections/progressions/arp motifs/fills + optional TinySoundFont mix (`0.0f` default gain), lock-free `SetGenre()`, `SetArpMotif()`, `TriggerGenreFill()`, `SetIntensityLayer()`, `SetDroneState()`, `TriggerTrackEvolution()`, `TriggerBreakdown()`, `TriggerFailPulse()`, `TriggerDashWhoosh()`, and real-time FFT + genre/chord/breakdown telemetry publishing
  - [src/audio_engine/tsf_impl.cpp](src/audio_engine/tsf_impl.cpp), [third_party/tsf.h](third_party/tsf.h)
- **Phase 3A, 3B, 3C, 4A & 4B (`game`):**
  - [src/game/scene_mode.h](src/game/scene_mode.h) — `game::ISceneMode` host/scene interface
  - [src/game/input_state.h](src/game/input_state.h) / [src/game/input_state.cpp](src/game/input_state.cpp) — Unified Keyboard+Mouse and `SDL_Gamepad` twin-stick input with hot-plugging, `0.15f` radial deadzone, and automatic Mouse/Right-Stick aim switching
  - [src/game/game_meshes.h](src/game/game_meshes.h) — Solid Blinn-Phong `CreatePlayerCraftMesh()` & `CreateOctahedronMesh()`
  - [src/game/wing_visualizer.h](src/game/wing_visualizer.h) / [src/game/wing_visualizer.cpp](src/game/wing_visualizer.cpp) — Pre-allocated quarter-resolution (`4x4` block) symmetrically mirrored procedural wing renderer supporting 4 audio-reactive modes (`SpectrumBars`, `MetaballBlobs`, `PlasmaClouds`, `AudioFractals`), `~0.8s` vertical/radial scan-flash wipe + crossfade transitions, `BreakdownTension` inward wing compression + rail-adjacent electric charge glow, and strobe-safe `BreakdownDrop` overdrive palette cycling
  - [src/game/vfx_renderer.h](src/game/vfx_renderer.h) / [src/game/vfx_renderer.cpp](src/game/vfx_renderer.cpp) — Centered **3:4 playfield corridor** (`kArenaHalfW = 6.15f`, `kArenaHalfH = 8.2f`), `WingVisualizer` integration, section accent palette shifting, zero-dependency **5x7 bitmap pixel font** (`DrawPixelText` / `MeasurePixelTextWidth`), `DrawArc2D`, spiked octahedron wireframe, converging tension warp rings, rising rail electric charge fill, full-screen drop impact radial neon flash wave & exhale shockwave, double-layered overdrive rails, hyperspace tempo streaks, and kick/snare shockwaves
  - [src/game/arena_rules.h](src/game/arena_rules.h) — Combo-to-layer thresholds, beat-sync windowing, BPM scroll speed, 15% ship scale tuning (`kPlayerScaleFactor = 0.85f`), `kGatesForEvolution = 3`, `TrackProgressionState` (`1x -> 2x -> 4x -> 8x -> 20x` breakdown ladder), `ChordGateSequenceState`, `PowerUpState` (`Overclock`, `PulseMagnet`, `ShieldCell`) + `WeaponStats`, and `DetonatePulseMineBlast`
  - [src/game/arena_game.h](src/game/arena_game.h) / [src/game/arena_game.cpp](src/game/arena_game.cpp) — **Active Track Control** with snappy `~0.85`-bar Drone Tunnels, **Staggered 3/4-Gate Chord-Progression Runs** (reading active genre/section progressions with step pips and connecting sightline pulses), tuned starter gun (`5.0` shots/sec) + timed collectible **`Overclock`**, **`PulseMagnet`**, and **`ShieldCell`** pickups with diegetic craft timer arcs & HUD bars, shootable **`ArpPrism`**, **`RiffFillNode`**, and **`PulseMine`** EMP targets, **3-Gate Track Evolution**, **Multiplier Ladder (`1x -> 2x -> 4x -> 8x`)**, **Armored Breakdown Core**, **`20x` Breakdown Bonus Round** choreography + top-of-lane countdown bar, and 5x7 Pixel-HUD
  - [src/game/visualizer_scene.h](src/game/visualizer_scene.h) / [src/game/visualizer_scene.cpp](src/game/visualizer_scene.cpp) — Wires `InputController`, `VfxRenderer`, and `ArenaGame` with live genre cycling (`G`), test breakdown trigger (`B`), and `V` wing mode cycle hotkey
  - [src/game/demo_sandbox_scene.h](src/game/demo_sandbox_scene.h) / [src/game/demo_sandbox_scene.cpp](src/game/demo_sandbox_scene.cpp) — Isolated four-cube demo & orbit camera
- **Host Entry Point:** [src/main.cpp](src/main.cpp) — SDL3 `SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD` loop (`--visualizer` default, `--demo` flag, `F1` runtime toggle, `ESC` quit)
- **Unit Tests:** [tests/music_core_tests.cpp](tests/music_core_tests.cpp), [tests/audio_engine_tests.cpp](tests/audio_engine_tests.cpp), [tests/game_tests.cpp](tests/game_tests.cpp)
- **Untouched Core:** `external/`, `math/`, `renderer/`, `scene/`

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
  - `G`: Cycle genre packs live (`DARK TECHNO` -> `MELODIC HOUSE` -> `DUBSTEP` -> `GROOVE METAL`)
  - `B`: Trigger the active genre's Breakdown sequence (`BreakdownTension -> BreakdownDrop`)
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
- `freebass.exe` smoke-tested launching cleanly into Visualizer Arena mode with staggered chord-progression gates, snappy Drone Tunnels, tuned starter gun + timed collectible power-ups, shootable musical/tactical triggers, and full-screen Breakdown visual choreography.
