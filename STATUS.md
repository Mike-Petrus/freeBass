# Project Status (Phase 6B Complete)

## CMake Targets & Module Boundaries
- `music_core` (`STATIC` library) — Pure C++20 (`cxx_std_20`, extensions off). Zero dependencies on SDL3, `third_party/`, `renderer/`, `scene/`, or `math/`.
- `music_core_tests` (executable, registered with CTest) — Links only `music_core`. Uses Release-safe `CHECK(cond)` assertions (no `<cassert>`). Includes `TestGenreLibrary` verifying all **5 `GenrePack`s** (`DarkTechno`, `MelodicHouse`, `Dubstep`, `GrooveMetal`, `SymphonicMetal`), 5 `SongSection`s per pack, 4 distinct `arpMotifs`, 3 distinct 1-bar `fills` / `bassFills` / `leadFills`, expanded **`kPoolSize = 10`** combinatorial pools (**10 `drumPool`**, **10 `bassPool`**, **10 `leadPool`**, **10 `progPool`**), **3 `breakdowns`**, **4 2-bar `signatureBreaks`** (including dedicated **Unison Staccato Break** with zero melody), **4 `buildStages` (`0..3`)**, `ParseDrumTrack`/`ParseMelodicPattern` + mutation helpers (`MutateOctaveLeap`, `MutateSyncopationShift`, `MutateDensity`, `MutateCallAndResponseInversion`, `MutateDrumSyncopation`), and `TestSongDirector` (state-driven progressive `LockInBuild` `0 -> 1 -> 2 -> 3 -> FreeFlightGroove` unlock via `CommitBuildGate` (`Straight`, `Complex`, `ChordShift`, `laneSwitched`), organic `FreeFlightGroove` breathing, non-repeating `TriggerSignatureBreak()`, dedicated `TriggerUnisonBreak()`, and `ShiftKey()` modulation).
- `audio_engine_tests` (executable, registered with CTest) — Links `music_core` and `SDL3::SDL3`, compiles `src/audio_engine/audio_engine.cpp`, `src/audio_engine/dsp_synth.cpp`, and `src/audio_engine/tsf_impl.cpp`. Tests `audio::SpscQueue`, `audio::TripleBuffer<AudioTelemetry>`, `audio::ClampIntensityLayer`, `audio::Fft256`, `DspSynth`, `TestAllGenresRenderSections` across all **5 genres**, telemetry POD fields (including `songMode`, `buildStage`, and `unisonHitCounter`), `TestAudioEngineBreakdownProtection`, `TestMetalLeadGuitarAndExpressiveHooks`, `TestSignatureBreaksAndGenreVoicedStaggeredGates`, bar-aligned `TestSpotlightMixMetalBassAndBreakdownExit` (Beat-3 / Beat-1 quantization), **`TestProgressiveBuildStagesAndUnisonBreaks`**, **`TestMasterDjRailFilterSweepAndDubstepSubIsolation`**, and **`TestPhase6BAudioMixUnisonAndDjFilter`** (`unisonHitCounter` staccato hit increments, integrated chord bloom without `ChordCut`, cascaded 2-pole DJ HPF attenuation, and rapid double-bass kick carve).
- `game_tests` (executable, registered with CTest) — Links `music_core` and `SDL3::SDL3`, compiles game simulation, palette, VFX, wing visualizer, audio engine, and untouched renderer/mesh sources. Tests twin-stick input, meshes, `TrackProgressionState`, `PowerUpState`, `ChordGateSequenceState`, `PhaseSweepBarrier`, `ColorPalette`, `BezierModRail` (short no-eject chained segments and launch exit chaining), `HeavyJuggernaut`, `SweepingSentinel`, **`TestLockInBuildAndRelockRing`**, and **`TestUnisonBreakSyncAndOnBeatWindow`**.
- `freebass` (executable) — Links `music_core` and `SDL3::SDL3`, compiles `src/audio_engine/`, `src/game/`, and untouched `renderer/` + `scene/` sources; defines `FREEBASS_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"` and copies `SDL3.dll` alongside the binary on Windows.

## Public Headers & Entry Points
- **Phase 1, 4A, 5B–5D & 6A (`music_core`):**
  - [src/music_core/music_core.h](src/music_core/music_core.h) — Umbrella header
  - [src/music_core/pitch.h](src/music_core/pitch.h) / [src/music_core/pitch.cpp](src/music_core/pitch.cpp) — Pitch classes, 10 scale types (including `PhrygianDominant`), `ScalePitchClassMask`, `IsInScale`, `SnapToScale`, `DegreeToMidi`, `MidiToFreqHz`, `PitchClassName`, `ScaleShortName`, `FormatKeyName`
  - [src/music_core/chords.h](src/music_core/chords.h) — Diatonic triads/7ths, inversions, spread voicings, stateful `Arpeggiator`
  - [src/music_core/rhythm.h](src/music_core/rhythm.h) — GM drum constants (`kDrumChannel = 9`, `kLowTom`, `kMidTom`, `kHighTom`, `kChina`), `StepPattern`, `GenerateEuclidean`, `DrumKitPattern`, 4 built-in `DrumPreset` patterns
  - [src/music_core/clock.h](src/music_core/clock.h) — Sample-accurate `BpmClock` and `QuantizeNext` grid quantizer
  - [src/music_core/genre_library.h](src/music_core/genre_library.h) / [src/music_core/genre_library.cpp](src/music_core/genre_library.cpp) — Zero-allocation POD multi-genre library (`DarkTechno`, `MelodicHouse`, `Dubstep`, `GrooveMetal`, `SymphonicMetal`): **`kPoolSize = 10`** pools, **`kBuildStageCount = 4`** genre-authentic `BuildStageProfile`s (`buildStages[0..3]`), **`kSignatureBreakCount = 4`** (`UnisonBreak()` at index 3), plus `ParseDrumTrack`, `ParseMelodicPattern`, and deterministic mutation helpers
  - [src/music_core/song_director.h](src/music_core/song_director.h) / [src/music_core/song_director.cpp](src/music_core/song_director.cpp) — State-driven `SongDirector` (`SongMode`: `LockInBuild`, `FreeFlightGroove`, `Breakdown`; `BuildLaneStyle`: `Straight`, `Complex`, `ChordShift`; `EnterLockInBuild`, `CommitBuildGate`, `TriggerUnisonBreak`, `ConsumeBuildDropImpact`, organic non-rigid `FreeFlightGroove` breathing)
- **Phase 2–6B (`audio_engine`):**
  - [src/audio_engine/spsc_queue.h](src/audio_engine/spsc_queue.h) — Lock-free `SpscQueue<T, Capacity>`
  - [src/audio_engine/fft.h](src/audio_engine/fft.h) — Allocation-free iterative radix-2 `Fft256` with Hann windowing and 32-band log-spaced spectrum mapping
  - [src/audio_engine/telemetry.h](src/audio_engine/telemetry.h) — `AudioTelemetry` (including `songMode`, `buildStage`, `arrangementPhase`, `signatureBreakActive`, `signatureBreakIndex`, `unisonHitCounter`, `activeSpotlightMode`, `spectrum[32]`, `intensityLayer`), `ClampIntensityLayer`, and `TripleBuffer<T>`
  - [src/audio_engine/dsp_synth.h](src/audio_engine/dsp_synth.h) / [src/audio_engine/dsp_synth.cpp](src/audio_engine/dsp_synth.cpp) — Allocation-free stereo DSP synthesizer: Monitor-Audible Bass/Double-Bass Drums (`165–220 Hz` chest punch + `2.8–4.5 kHz` beater click transient ahead of saturation, `30 ms` `~0.55x` full-band kick carve, `200 Hz` snare body + `2.2 kHz` snap + 35 ms snare duck, 8-osc `6–11 kHz` cymbal shimmer), Split Dubstep Clean Sine Sub (`42–85 Hz`) + dual-formant 2-op FM Vowel Growl (`130 Hz` HPF), Cascaded 2-pole (`12 dB/oct`) Master DJ Resonant High-Pass Rail Sweep (`55 Hz -> 3400 Hz`, echo wash, grid-quantized bass-drop slam + crash release), `SetRailModulationHold`, `ChokeLeadAndPadForUnison`, and `SpotlightMode`
  - [src/audio_engine/audio_engine.h](src/audio_engine/audio_engine.h) / [src/audio_engine/audio_engine.cpp](src/audio_engine/audio_engine.cpp) — `SongDirector`-driven sequencer with lock-free `EnterLockInBuild`, `CommitBuildGate`, `TriggerUnisonBreak`, sample-locked `unisonHitCounter` publishing, integrated chord gate transitions with harmonic bloom (replacing hard `ChordCut`), bar-aligned Beat-3 / Beat-1 spotlight fills (`QueueBarAlignedSpotlightFill`), and Beat-1 unlock drops
  - [src/audio_engine/tsf_impl.cpp](src/audio_engine/tsf_impl.cpp), [third_party/tsf.h](third_party/tsf.h)
- **Phase 3A–6B (`game`):**
  - [src/game/visualizer_scene.h](src/game/visualizer_scene.h) / [src/game/visualizer_scene.cpp](src/game/visualizer_scene.cpp) — Wires `InputController`, `VfxRenderer`, and `ArenaGame` with genre cycling (`G`), breakdown (`B`), signature break (`N`), progressive Lock-In build stepping (`L`), Unison Staccato Break (`U`), wing mode (`V`), and palette cycling (`C`)
  - [src/game/arena_game.h](src/game/arena_game.h) / [src/game/arena_game.cpp](src/game/arena_game.cpp) — Alternating **Lock-In Rhythm-Build** (`BUILD 1/4..4/4` with `SAFE` / `COMPLEX` / `CHORD` lanes, `SWITCH BONUS`, `UNLOCK DROP!`) and **Free-Flight** (`ReLockEvolutionRing`, `ON BEAT!` timing bonus, `UnisonBreakCore` + staccato-synced `UnisonLaser`/`UnisonMissile` barrages, and fast 2–3 segment no-eject Chained `BezierModRail`s)
  - [src/game/vfx_renderer.h](src/game/vfx_renderer.h) / [src/game/vfx_renderer.cpp](src/game/vfx_renderer.cpp) — Raw framebuffer VFX pipeline, procedural wings, HUD renderer, and `RenderBeatMetronome` (converging bottom beat bar, central Beat Diamond, and side rail ticks)
  - [src/game/arena_rules.h](src/game/arena_rules.h) — Mode enums, `EvaluateBuildWallCrossing`, `IsOnBeatWindow`, `ComputeRailChainProgress`, and gameplay rule helpers
  - [src/game/scene_mode.h](src/game/scene_mode.h), [src/game/input_state.h](src/game/input_state.h), [src/game/game_meshes.h](src/game/game_meshes.h), [src/game/color_palette.h](src/game/color_palette.h), [src/game/wing_visualizer.h](src/game/wing_visualizer.h), [src/game/demo_sandbox_scene.h](src/game/demo_sandbox_scene.h)
- **Host Entry Point:** [src/main.cpp](src/main.cpp) — SDL3 `SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD` loop (`--visualizer` default, `--demo` flag, `F1` runtime toggle, `ESC` quit)
- **Unit Tests:** [tests/music_core_tests.cpp](tests/music_core_tests.cpp), [tests/audio_engine_tests.cpp](tests/audio_engine_tests.cpp), [tests/game_tests.cpp](tests/game_tests.cpp)
- **Untouched Core:** `external/`, `math/`, `renderer/`, `scene/`

## Controls & Hotkeys
- **Gameplay (Keyboard + Mouse):**
  - `WASD`: Move craft (constrained to the horizontal rail in `LockInBuild`; full 2D arena in `FreeFlight`)
  - `Mouse Cursor`: Aim
  - `Left Mouse Button`: Fire Beat-Pulse Shots (disabled during `LockInBuild`; on-beat shots deal double damage)
  - `Space` / `Right Mouse Button`: Beat-Dash (`1.05s` cooldown; lateral dash in `LockInBuild`; mid-rail eject disabled on `BezierModRail`, dash at exit launch zone `t >= 0.80` chains directly into the next rail segment)
  - `Enter` / `R`: Restart when in Game Over state
- **Gameplay (DualSense / SDL Gamepad):**
  - `Left Stick`: Move craft
  - `Right Stick`: Aim (auto-switches cleanly between Mouse and Right Stick)
  - `R2` / `R1`: Fire Beat-Pulse Shots
  - `L2` / `L1` / `Cross (South)`: Beat-Dash
  - `Start` / `Cross (South)`: Restart when in Game Over state
- **Debug / Sandbox Hotkeys:**
  - `G`: Cycle genre packs live (`DARK TECHNO` -> `MELODIC HOUSE` -> `DUBSTEP` -> `GROOVE METAL` -> `SYMPHONIC METAL`)
  - `L`: Enter `LockInBuild` at Stage 0 (`BUILD 1/4`), or step repeatedly through `Stage 0 -> 1 -> 2 -> 3 -> FreeFlightGroove Drop Unlock`
  - `U`: Queue a bar-aligned 2-bar **Unison Staccato Break** (melody drops to `0.0x` while drums, bass, and guitars/synths slam unison staccato hits)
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
