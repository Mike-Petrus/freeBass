# Project Status (Phase 5A Complete)

## CMake Targets & Module Boundaries
- `music_core` (`STATIC` library) — Pure C++20 (`cxx_std_20`, extensions off). Zero dependencies on SDL3, `third_party/`, `renderer/`, `scene/`, or `math/`.
- `music_core_tests` (executable, registered with CTest) — Links only `music_core`. Uses Release-safe `CHECK(cond)` assertions (no `<cassert>`). Includes `TestGenreLibrary` verifying all 4 `GenrePack`s, 5 `SongSection`s per pack, 4 distinct `arpMotifs`, 2 `fills`, and genre-specific rhythmic/harmonic invariants.
- `audio_engine_tests` (executable, registered with CTest) — Links `music_core` and `SDL3::SDL3`, compiles `src/audio_engine/audio_engine.cpp`, `src/audio_engine/dsp_synth.cpp`, and `src/audio_engine/tsf_impl.cpp`. Tests `audio::SpscQueue`, `audio::TripleBuffer<AudioTelemetry>`, `audio::ClampIntensityLayer`, `audio::Fft256` sine-bin accuracy, `audio::DspSynth` Dark Techno output bounds & layer-0-vs-4 spectral brightness, continuous stereo `DroneVoice` attack/decay, sample-accurate 8-bar `Breakdown` state progression (`Tension -> Drop -> None`), `TestAllGenresRenderSections`, telemetry breakdown/genre/chord POD fields, and `TestAudioEngineBreakdownProtection` (verifying `SetIntensityLayer`, `SetChordDegree`, `TriggerTrackEvolution`, `SetDroneState`, and `TriggerGenreFill` never cancel or overwrite an active Breakdown sequence).
- `game_tests` (executable, registered with CTest) — Links `music_core` and `SDL3::SDL3`, compiles game simulation, palette, VFX, wing visualizer, audio engine, and untouched renderer/mesh sources. Tests twin-stick deadzone/normalization, combo-to-layer progression, beat-sync windows, BPM scroll scaling, outward CCW winding on `CreatePlayerCraftMesh` / `CreateOctahedronMesh`, `TrackProgressionState` (`1x -> 2x -> 4x -> 8x -> 20x` breakdown ladder, damage tier drop, post-breakdown `1x` reset), `kGatesForEvolution = 3` gate streak & section evolution, `0.85f` ship scale tuning, `PowerUpState`, `ChordGateSequenceState`, `DetonatePulseMineBlast`, **`TestNaturalBreakdownTriggersAudio`** (8x meter fill & Armored Breakdown Core shatter both trigger `20x` AND `AudioEngine::TriggerBreakdown()`), **`TestPhaseSweepBarrierCollisionAndDash`** (non-dash damage vs. dash shatter + score bonus), and **`TestColorPalettesAndWingModes`** (8 curated palettes, clamped RGBA interpolation, 7 normal + 2 breakdown-exclusive wing modes).
- `freebass` (executable) — Links `music_core` and `SDL3::SDL3`, compiles `src/audio_engine/` (`audio_engine.cpp`, `dsp_synth.cpp`, `tsf_impl.cpp`), `src/game/` (`arena_game.cpp`, `color_palette.cpp`, `demo_sandbox_scene.cpp`, `input_state.cpp`, `vfx_renderer.cpp`, `visualizer_scene.cpp`, `wing_visualizer.cpp`), and untouched `renderer/` + `scene/` sources; defines `FREEBASS_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"` and copies `SDL3.dll` alongside the binary on Windows.

## Public Headers & Entry Points
- **Phase 1 & 4A (`music_core`):**
  - [src/music_core/music_core.h](src/music_core/music_core.h) — Umbrella header
  - [src/music_core/pitch.h](src/music_core/pitch.h) — Pitch classes, 9 scale types, `ScalePitchClassMask`, `IsInScale`, `SnapToScale`, `DegreeToMidi`, `MidiToFreqHz`
  - [src/music_core/chords.h](src/music_core/chords.h) — Diatonic triads/7ths, inversions, spread voicings, stateful `Arpeggiator`
  - [src/music_core/rhythm.h](src/music_core/rhythm.h) — GM drum constants (`kDrumChannel = 9`), `StepPattern`, `GenerateEuclidean`, `DrumKitPattern`, 4 built-in `DrumPreset` patterns
  - [src/music_core/clock.h](src/music_core/clock.h) — Sample-accurate `BpmClock` and `QuantizeNext` grid quantizer
  - [src/music_core/genre_library.h](src/music_core/genre_library.h) / [src/music_core/genre_library.cpp](src/music_core/genre_library.cpp) — Zero-allocation POD multi-genre song library (`GenreId`: `DarkTechno`, `MelodicHouse`, `Dubstep`, `GrooveMetal`; 5 `SongSection`s per pack; `ChordProgression`, `NoteStep`, `MelodicPattern`, `SectionArrangement`, `GenreFillPattern`, `GenrePack`, `GetGenrePack()`, `GenreName()`, 4 selectable `arpMotifs`, and 2 1-bar `fills` per genre)
- **Phase 2, 3A, 3B, 3C, 4A & 5A (`audio_engine`):**
  - [src/audio_engine/spsc_queue.h](src/audio_engine/spsc_queue.h) — Lock-free `SpscQueue<T, Capacity>`
  - [src/audio_engine/fft.h](src/audio_engine/fft.h) — Allocation-free iterative radix-2 `Fft256` with Hann windowing and 32-band log-spaced spectrum mapping
  - [src/audio_engine/telemetry.h](src/audio_engine/telemetry.h) — `AudioTelemetry` (including `midEnergy`, `highEnergy`, `kickPulse`, `breakdownPhase`, `breakdownProgress`, `trackSection`, `activeGenre`, `activeChordProgLength`, `activeChordIndex`, `spectrum[32]`, `intensityLayer`), `ClampIntensityLayer`, and wait-free `TripleBuffer<T>`
  - [src/audio_engine/dsp_synth.h](src/audio_engine/dsp_synth.h) / [src/audio_engine/dsp_synth.cpp](src/audio_engine/dsp_synth.cpp) — Pure-C++ stereo DSP synthesizer with `MakeGenreProfile` / `ApplyGenreProfile` (`DarkTechno`, `MelodicHouse`, `Dubstep`, `GrooveMetal`): zero-allocation Kick (with double-bass mode), Clap/Snare/Rimshot, Hats, `CymbalVoice`, Acid/Melodic Sub Bass, Dubstep Wobble Bass, Groove-Metal Distorted Guitar Riff, 12-voice detuned Supersaw/Pluck pool, Stereo Drone Pad Voice, and Genre-Aware Breakdown State Machine
  - [src/audio_engine/audio_engine.h](src/audio_engine/audio_engine.h) / [src/audio_engine/audio_engine.cpp](src/audio_engine/audio_engine.cpp) — Genre-driven DSP sequencer + optional TinySoundFont mix (`0.0f` default gain), deterministic `InitOffline()` for testing, and breakdown-protected `ProcessCommands()` so `SetIntensityLayer`, `SetChordDegree`, `TriggerTrackEvolution`, `SetDroneState`, and `TriggerGenreFill` never cancel or swallow an active Breakdown sequence
  - [src/audio_engine/tsf_impl.cpp](src/audio_engine/tsf_impl.cpp), [third_party/tsf.h](third_party/tsf.h)
- **Phase 3A–5A (`game`):**
  - [src/game/scene_mode.h](src/game/scene_mode.h) — `game::ISceneMode` host/scene interface
  - [src/game/input_state.h](src/game/input_state.h) / [src/game/input_state.cpp](src/game/input_state.cpp) — Unified Keyboard+Mouse and `SDL_Gamepad` twin-stick input with hot-plugging, `0.15f` radial deadzone, and automatic Mouse/Right-Stick aim switching
  - [src/game/game_meshes.h](src/game/game_meshes.h) — Solid Blinn-Phong `CreatePlayerCraftMesh()` & `CreateOctahedronMesh()`
  - [src/game/color_palette.h](src/game/color_palette.h) / [src/game/color_palette.cpp](src/game/color_palette.cpp) — 8 curated neon/cinematic palettes (`CyberNeon`, `MoltenObsidian`, `AcidEmerald`, `AstralUltraviolet`, `BloodMoonMetal`, `GlacialGold`, `SynthwaveSunset`, `SymphonicCrimson`), `PaletteController` (~`1.5s` smoothstep `lerp` on Track Evolutions, genre switches, and `C` cycling), clamped `[0, 255]` channel interpolation, and `ApplyBreakdownOverdrive`
  - [src/game/wing_visualizer.h](src/game/wing_visualizer.h) / [src/game/wing_visualizer.cpp](src/game/wing_visualizer.cpp) — Zero-allocation quarter-resolution symmetrically mirrored procedural wing renderer supporting **7 normal modes** (`SpectrumBars`, `MetaballBlobs`, `PlasmaClouds`, `AudioFractals`, `HypnoticVortex`, `HarmonicInterference`, `AuroraRibbons`) + **2 breakdown-exclusive modes** (`SupernovaKaleidoscope`, `HyperStormGrid`), non-repeating normal shuffles, automatic breakdown mode transitions, `~0.8s` wipe+crossfade transitions, `BreakdownTension` rail compression + electric charge glow, and strobe-safe `BreakdownDrop` overdrive
  - [src/game/vfx_renderer.h](src/game/vfx_renderer.h) / [src/game/vfx_renderer.cpp](src/game/vfx_renderer.cpp) — Centered **3:4 playfield corridor** (`kArenaHalfW = 6.15f`, `kArenaHalfH = 8.2f`), `WingVisualizer` + `PaletteController` integration, zero-dependency 5x7 pixel font, `DrawArc2D`, spiked octahedron wireframe, converging tension warp rings, rising rail electric charge fill, drop impact radial flash waves & exhale shockwave, overdrive rails, and kick/snare shockwaves
  - [src/game/arena_rules.h](src/game/arena_rules.h) — Combo-to-layer thresholds, beat-sync windowing, BPM scroll speed, `kPlayerScaleFactor = 0.85f`, `kDashCooldownSec = 1.05f`, `kGatesForEvolution = 3`, `TrackProgressionState` (`1x -> 2x -> 4x -> 8x -> 20x`), `ChordGateSequenceState`, `PowerUpState`, `DetonatePulseMineBlast`, and swept `EvaluatePhaseBarrierCollision`
  - [src/game/arena_game.h](src/game/arena_game.h) / [src/game/arena_game.cpp](src/game/arena_game.cpp) — Fixed natural `20x` breakdown audio triggering (`breakdownRoundActive_` separation), calm/deliberate beat-spaced lane pacing (~2–3 beats clear breathing room + stricter on-screen caps), smooth staggered chord-progression gates (`<= 20%` horizontal step, `2.25`-beat vertical spacing), isolated pulsing-halo power-up windows (`Overclock`, `PulseMagnet`, `ShieldCell`), dash-essential full-lane **`PhaseSweepBarrier`** (`1`-beat telegraph, Beat-Dash shatter curtain + `PHASE DASH` callout + quantized synth/clap accent), and clarified `1X -> 2X -> 4X -> 8X -> BD% / SHATTER CORE -> 20X BREAKDOWN` HUD
  - [src/game/visualizer_scene.h](src/game/visualizer_scene.h) / [src/game/visualizer_scene.cpp](src/game/visualizer_scene.cpp) — Wires `InputController`, `VfxRenderer`, and `ArenaGame` with live genre cycling (`G`), test breakdown trigger (`B`), wing mode cycle (`V`), and color palette cycle (`C`)
  - [src/game/demo_sandbox_scene.h](src/game/demo_sandbox_scene.h) / [src/game/demo_sandbox_scene.cpp](src/game/demo_sandbox_scene.cpp) — Isolated four-cube demo & orbit camera
- **Host Entry Point:** [src/main.cpp](src/main.cpp) — SDL3 `SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD` loop (`--visualizer` default, `--demo` flag, `F1` runtime toggle, `ESC` quit)
- **Unit Tests:** [tests/music_core_tests.cpp](tests/music_core_tests.cpp), [tests/audio_engine_tests.cpp](tests/audio_engine_tests.cpp), [tests/game_tests.cpp](tests/game_tests.cpp)
- **Untouched Core:** `external/`, `math/`, `renderer/`, `scene/`

## Controls & Hotkeys
- **Gameplay (Keyboard + Mouse):**
  - `WASD`: Move craft
  - `Mouse Cursor`: Aim
  - `Left Mouse Button`: Fire Beat-Pulse Shots (silent on empty shot; on-beat shots deal double damage)
  - `Space` / `Right Mouse Button`: Beat-Dash (`1.05s` cooldown; shatters `PhaseSweepBarrier`, shards, & cores cleanly)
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
  - `V`: Cycle procedural Wing Visualizer mode (`BARS`, `BLOBS`, `PLASMA`, `FRACTAL`, `VORTEX`, `MOIRE`, `AURORA`, `SUPERNOVA`, `HYPERSTORM`)
  - `C`: Cycle curated Color Palettes live (`CYBER NEON`, `MOLTEN OBSIDIAN`, `ACID EMERALD`, `ASTRAL UV`, `BLOOD MOON`, `GLACIAL GOLD`, `SYNTHWAVE`, `SYMPHONIC`)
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
- `freebass.exe --visualizer` smoke-tested launching cleanly.
