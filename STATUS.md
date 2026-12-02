# Project Status (Phase 5C Complete)

## CMake Targets & Module Boundaries
- `music_core` (`STATIC` library) — Pure C++20 (`cxx_std_20`, extensions off). Zero dependencies on SDL3, `third_party/`, `renderer/`, `scene/`, or `math/`.
- `music_core_tests` (executable, registered with CTest) — Links only `music_core`. Uses Release-safe `CHECK(cond)` assertions (no `<cassert>`). Includes `TestGenreLibrary` verifying all **5 `GenrePack`s** (`DarkTechno`, `MelodicHouse`, `Dubstep`, `GrooveMetal`, `SymphonicMetal`), 5 `SongSection`s per pack, 4 distinct `arpMotifs`, **3 distinct 1-bar `fills`**, expanded **`kPoolSize = 6`** combinatorial pools (**6 `drumPool`**, **6 `bassPool`**, **6 4-bar 64-step Call-and-Response `leadPool`**, **6 `progPool`**, **3 `breakdowns`**, **3 2-bar 32-step `signatureBreaks`**), distinct `SymphonicMetal` vs `GrooveMetal` lead melodies, `PhrygianDominant` + `FormatKeyName`, and `TestSongDirector` (determinism, non-repeating `EvolveTrack()`, non-repeating `SelectNextBreakdown()`, 12-bar organic `ArrangementPhase` arc `Verse -> PreHook -> Hook -> StripBack` with varying `ArrangementMix`, non-repeating `TriggerSignatureBreak()` / `ConsumeSignatureBreak()`, 4/8-bar automatic `OnBarStart()`, and `ShiftKey()` modulation).
- `audio_engine_tests` (executable, registered with CTest) — Links `music_core` and `SDL3::SDL3`, compiles `src/audio_engine/audio_engine.cpp`, `src/audio_engine/dsp_synth.cpp`, and `src/audio_engine/tsf_impl.cpp`. Tests `audio::SpscQueue`, `audio::TripleBuffer<AudioTelemetry>`, `audio::ClampIntensityLayer`, `audio::Fft256` sine-bin accuracy, `audio::DspSynth` Dark Techno output bounds & layer-0-vs-4 spectral brightness, continuous stereo `DroneVoice` attack/decay, sample-accurate 8-bar `Breakdown` state progression (`Tension -> Drop -> None`), `TestAllGenresRenderSections` across all **5 genres**, telemetry breakdown/genre/chord/key/arrangement POD fields, `TestAudioEngineBreakdownProtection`, `TestMetalLeadGuitarAndExpressiveHooks`, and **`TestSignatureBreaksAndGenreVoicedStaggeredGates`** (2-bar `TriggerSignatureBreak` lifecycle across all 5 genres, genre-voiced `TriggerStaggeredGateStep` with alternating Key Shift + Hook Surge vs Signature Break completion payoffs, `SymphonicMetal` offline orchestral bus energy, and `DspSynth::Render` with external orchestral/guitar buffers + `SetArrangementMix`).
- `game_tests` (executable, registered with CTest) — Links `music_core` and `SDL3::SDL3`, compiles game simulation, palette, VFX, wing visualizer, audio engine, and untouched renderer/mesh sources. Tests twin-stick deadzone/normalization, combo-to-layer progression, beat-sync windows, BPM scroll scaling, outward CCW winding on `CreatePlayerCraftMesh` / `CreateOctahedronMesh`, `TrackProgressionState` (`1x -> 2x -> 4x -> 8x -> 20x` breakdown ladder, damage tier drop, post-breakdown `1x` reset), `kGatesForEvolution = 3` gate streak & section evolution, `0.85f` ship scale tuning, `PowerUpState`, `ChordGateSequenceState`, `DetonatePulseMineBlast`, `TestNaturalBreakdownTriggersAudio`, `TestPhaseSweepBarrierCollisionAndDash`, and `TestColorPalettesAndWingModes`.
- `freebass` (executable) — Links `music_core` and `SDL3::SDL3`, compiles `src/audio_engine/` (`audio_engine.cpp`, `dsp_synth.cpp`, `tsf_impl.cpp`), `src/game/` (`arena_game.cpp`, `color_palette.cpp`, `demo_sandbox_scene.cpp`, `input_state.cpp`, `vfx_renderer.cpp`, `visualizer_scene.cpp`, `wing_visualizer.cpp`), and untouched `renderer/` + `scene/` sources; defines `FREEBASS_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"` and copies `SDL3.dll` alongside the binary on Windows.

## Public Headers & Entry Points
- **Phase 1, 4A, 5B & 5C (`music_core`):**
  - [src/music_core/music_core.h](src/music_core/music_core.h) — Umbrella header
  - [src/music_core/pitch.h](src/music_core/pitch.h) / [src/music_core/pitch.cpp](src/music_core/pitch.cpp) — Pitch classes, 10 scale types (including `PhrygianDominant`), `ScalePitchClassMask`, `IsInScale`, `SnapToScale`, `DegreeToMidi`, `MidiToFreqHz`, `PitchClassName`, `ScaleShortName`, `FormatKeyName`
  - [src/music_core/chords.h](src/music_core/chords.h) — Diatonic triads/7ths, inversions, spread voicings, stateful `Arpeggiator`
  - [src/music_core/rhythm.h](src/music_core/rhythm.h) — GM drum constants (`kDrumChannel = 9`), `StepPattern`, `GenerateEuclidean`, `DrumKitPattern`, 4 built-in `DrumPreset` patterns
  - [src/music_core/clock.h](src/music_core/clock.h) — Sample-accurate `BpmClock` and `QuantizeNext` grid quantizer
  - [src/music_core/genre_library.h](src/music_core/genre_library.h) / [src/music_core/genre_library.cpp](src/music_core/genre_library.cpp) — Zero-allocation POD multi-genre song library (`GenreId`: `DarkTechno`, `MelodicHouse`, `Dubstep`, `GrooveMetal`, `SymphonicMetal`; 5 `SongSection`s, **`kPoolSize = 6`** `drumPool`, `bassPool`, 4-bar 64-step Call-and-Response `leadPool` with distinct `SymphonicMetal` operatic themes, `progPool`, 4 `arpMotifs`, 3 `fills`, 3 `BreakdownTemplate`s, and **3 2-bar `SignatureBreak`s** per genre)
  - [src/music_core/song_director.h](src/music_core/song_director.h) / [src/music_core/song_director.cpp](src/music_core/song_director.cpp) — Zero-allocation deterministic `SongDirector` with seedable PRNG, **12-bar organic `ArrangementPhase` arc** (`Verse -> PreHook -> Hook -> StripBack`) outputting `ArrangementMix`, automatic 4-bar/8-bar breathing variations, non-repeating `EvolveTrack()` mutations, non-repeating `SelectNextBreakdown()`, non-repeating `TriggerSignatureBreak()` / `ConsumeSignatureBreak()`, `ForceHookSurge()`, and `ShiftKey()` / `PivotRelativeMode()` modulation
- **Phase 2–5C (`audio_engine`):**
  - [src/audio_engine/spsc_queue.h](src/audio_engine/spsc_queue.h) — Lock-free `SpscQueue<T, Capacity>`
  - [src/audio_engine/fft.h](src/audio_engine/fft.h) — Allocation-free iterative radix-2 `Fft256` with Hann windowing and 32-band log-spaced spectrum mapping
  - [src/audio_engine/telemetry.h](src/audio_engine/telemetry.h) — `AudioTelemetry` (including `midEnergy`, `highEnergy`, `kickPulse`, `breakdownPhase`, `breakdownProgress`, `trackSection`, `activeGenre`, `activeChordProgLength`, `activeChordIndex`, `activeKeyRoot`, `activeKeyScale`, `arrangementPhase`, `signatureBreakActive`, `signatureBreakIndex`, `spectrum[32]`, `intensityLayer`), `ClampIntensityLayer`, and wait-free `TripleBuffer<T>`
  - [src/audio_engine/dsp_synth.h](src/audio_engine/dsp_synth.h) / [src/audio_engine/dsp_synth.cpp](src/audio_engine/dsp_synth.cpp) — Pure-C++ stereo DSP synthesizer with `MakeGenreProfile` / `ApplyGenreProfile`, `SetArrangementMix`, `ChokeSustainForStopTime`, **Loud Hybrid Orchestral Bus** (`95 Hz` HPF, `2.4 kHz` presence, stereo width, light sidechain ducking `<= 0.18f`), **Sampled-Through-DSP Electric Guitar Chain** (`1.4 kHz` bite pre-emphasis -> cascaded tube overdrive -> `140 Hz`–`3.8 kHz` cabinet EQ -> stereo ping-pong delay), `MetalLeadVoice` offline fallback, **Genre-Voiced Foreground Stabs** (`NoteOnForegroundStab`), Stereo Flanger/Shimmer Rail Modulation, Barrier Dash/Weave FX, and Genre-Aware Breakdown State Machine
  - [src/audio_engine/audio_engine.h](src/audio_engine/audio_engine.h) / [src/audio_engine/audio_engine.cpp](src/audio_engine/audio_engine.cpp) — `SongDirector`-driven sequencer with 4-bar phrase indexing, `0.0 dB` TinySoundFont headroom, dual TSF instances (`synth_` orchestral channels `3..7, 11, 12` + `guitarSynth_` channels `8` Overdriven Guitar & `10` Distortion Guitar with real-time `tsf_channel_set_pitchwheel` bend+vibrato), graceful offline DSP fallback, breakdown-protected `ProcessCommands()`, 2-bar `SignatureBreak` playback with stop-time silence chokes, genre-voiced `TriggerStaggeredGateStep` payoffs, and `TriggerSignatureBreak()`
  - [src/audio_engine/tsf_impl.cpp](src/audio_engine/tsf_impl.cpp), [third_party/tsf.h](third_party/tsf.h)
- **Phase 3A–5C (`game`):**
  - [src/game/scene_mode.h](src/game/scene_mode.h) — `game::ISceneMode` host/scene interface
  - [src/game/input_state.h](src/game/input_state.h) / [src/game/input_state.cpp](src/game/input_state.cpp) — Unified Keyboard+Mouse and `SDL_Gamepad` twin-stick input with hot-plugging, `0.15f` radial deadzone, and automatic Mouse/Right-Stick aim switching
  - [src/game/game_meshes.h](src/game/game_meshes.h) — Solid Blinn-Phong `CreatePlayerCraftMesh()` & `CreateOctahedronMesh()`
  - [src/game/color_palette.h](src/game/color_palette.h) / [src/game/color_palette.cpp](src/game/color_palette.cpp) — 8 curated neon/cinematic palettes (`CyberNeon`, `MoltenObsidian`, `AcidEmerald`, `AstralUltraviolet`, `BloodMoonMetal`, `GlacialGold`, `SynthwaveSunset`, `SymphonicCrimson`), `PaletteController` (~`1.5s` smoothstep `lerp` on Track Evolutions, genre switches, and `C` cycling), clamped `[0, 255]` channel interpolation, and `ApplyBreakdownOverdrive`
  - [src/game/wing_visualizer.h](src/game/wing_visualizer.h) / [src/game/wing_visualizer.cpp](src/game/wing_visualizer.cpp) — Zero-allocation quarter-resolution symmetrically mirrored procedural wing renderer supporting **7 normal modes** + **2 breakdown-exclusive modes**, non-repeating normal shuffles, automatic breakdown mode transitions, `~0.8s` wipe+crossfade transitions, `BreakdownTension` rail compression + electric charge glow, and strobe-safe `BreakdownDrop` overdrive
  - [src/game/vfx_renderer.h](src/game/vfx_renderer.h) / [src/game/vfx_renderer.cpp](src/game/vfx_renderer.cpp) — Centered **3:4 playfield corridor** (`kArenaHalfW = 6.15f`, `kArenaHalfH = 8.2f`), `WingVisualizer` + `PaletteController` integration, zero-dependency 5x7 pixel font, `DrawArc2D`, spiked octahedron wireframe, converging tension warp rings, rising rail electric charge fill, drop impact radial flash waves & exhale shockwave, overdrive rails, and kick/snare shockwaves
  - [src/game/arena_rules.h](src/game/arena_rules.h) — Combo-to-layer thresholds, beat-sync windowing, BPM scroll speed, `kPlayerScaleFactor = 0.85f`, `kDashCooldownSec = 1.05f`, `kGatesForEvolution = 3`, `TrackProgressionState` (`1x -> 2x -> 4x -> 8x -> 20x`), `ChordGateSequenceState`, `PowerUpState`, `DetonatePulseMineBlast`, and swept `EvaluatePhaseBarrierCollision`
  - [src/game/arena_game.h](src/game/arena_game.h) / [src/game/arena_game.cpp](src/game/arena_game.cpp) — Natural `20x` breakdown audio triggering, calm beat-spaced lane pacing, staggered chord-progression gates wired to genre-voiced `TriggerStaggeredGateStep` payoffs, isolated power-up windows, dash-essential `PhaseSweepBarrier`, `RiffFillNode`, `TriggerSignatureBreak`, and HUD displaying `N:BREAK | <ARRANGEMENT / BREAK>` + `<GENRE> | <KEY>` + `1X -> 2X -> 4X -> 8X -> BD% / SHATTER CORE -> 20X BREAKDOWN`
  - [src/game/visualizer_scene.h](src/game/visualizer_scene.h) / [src/game/visualizer_scene.cpp](src/game/visualizer_scene.cpp) — Wires `InputController`, `VfxRenderer`, and `ArenaGame` with live genre cycling (`G`), test breakdown trigger (`B`), signature break trigger (`N`), wing mode cycle (`V`), and color palette cycle (`C`)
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
  - `G`: Cycle genre packs live (`DARK TECHNO` -> `MELODIC HOUSE` -> `DUBSTEP` -> `GROOVE METAL` -> `SYMPHONIC METAL`)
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
