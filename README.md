# FreeBass

An interactive music-reactive visualizer and twin-stick geometric arcade game written in **C++20** using **SDL3**, a software framebuffer rasterizer, a real-time stereo DSP synthesizer, and optional SoundFont (`TinySoundFont`) playback.

---

## Key Features

- **Generative Multi-Genre Music Engine (`src/music_core/`):**
  - Pure C++20, zero-dependency, allocation-free theory and sequencing core (`music_core`).
  - **5 Genre Packs:** `Dark Techno`, `Melodic House`, `Dubstep`, `Groove Metal`, and `Symphonic Metal`, each with 5 song sections, 6 combinatorial pools (`drumPool`, `bassPool`, 4-bar Call-and-Response `leadPool`, `progPool`), 4 `arpMotifs`, 3 `fills`, 3 dedicated 1-bar `bassFills`, 3 dedicated 1-bar `leadFills`, 3 `BreakdownTemplate`s, and 3 2-bar `SignatureBreak`s.
  - **Deterministic `SongDirector`:** 12-bar `Verse -> PreHook -> Hook -> StripBack` arrangement arc, 4/8-bar automatic breathing variations, non-repeating `EvolveTrack()` mutations, key/mode modulation (`Phrygian`, `PhrygianDominant`, `HarmonicMinor`, etc.), and sample-accurate quantization (`BpmClock`).

- **Real-Time Lock-Free Audio Engine (`src/audio_engine/`):**
  - Allocation-free SDL3 audio callback communicating with the main loop via a lock-free `SpscQueue` and wait-free `TripleBuffer<AudioTelemetry>` (32-band `Fft256` spectrum, kick/mid/high energy, arrangement/breakdown telemetry, and `activeSpotlightMode`).
  - **`DspSynth` + Hybrid `TinySoundFont` Playback:** Native stereo DSP voices (punchy upper-bass & transient beater-click double-bass kick, crisp snare/tom/china percussion, `MetalBassVoice`, cabinet-filtered electric guitar chains, orchestral bus, stereo flanger/shimmer rail modulation, and ~1.5s breakdown exit resolution ramps) with optional `assets/GeneralUser-GS.sf2` hybrid SoundFont synthesis and clean offline fallback.
  - **`SpotlightMode` Mix Override Controller:** Smooth per-bus mix ducking/boosting (`ChordCut`, `DrumFill`, `BassFill`, `GuitarLeadFill`) so player-triggered chord gates and fills cleanly cut through the arrangement.

- **Twin-Stick Arcade Arena & CPU Software Visualizer (`src/game/`):**
  - Centered **3:4 arcade playfield** rendered on top of the project's software framebuffer, depth buffer, and Blinn-Phong / wireframe 3D pipeline with phosphor trails and pixel bursts.
  - **`WingVisualizer` & 8 Color Palettes:** Quarter-resolution symmetrically mirrored procedural backdrop with 7 normal modes (`Bars`, `Blobs`, `Plasma`, `Fractal`, `Vortex`, `Moire`, `Aurora`) and 2 breakdown-exclusive modes (`Supernova`, `Hyperstorm`) plus smooth ~1.5s palette transitions.
  - **Musical Gameplay Mechanics:**
    - **Beat-Synced Fire & Beat-Dash** (`Space` / `RMB` / gamepad `L1`/`L2`/`Cross`) with afterimages and damage immunity windows.
    - **Staggered Chord-Progression Slalom Gates** & **Drone Tunnels** driving real-time harmonic responses and `SpotlightMode::ChordCut`.
    - **Gapped `PhaseSweepBarrier`s:** Cleanly weave through the open cyan portal (`CLEAN WEAVE`) or Beat-Dash directly through the solid beam (`PHASE BREAK`) for high risk/reward.
    - **`BezierModRail` Lock-On Curves:** Glide along scrolling cubic Bezier splines driving real-time stereo flanger/shimmer modulation (`SetRailModulation`) while freely aiming/shooting hazards ahead or emergency-ejecting with Dash.
    - **Spotlight Fill Targets & Hazards:** Shatter `HeavyJuggernaut` (`Drum` fill), `RiffFillNode` (`Bass` fill), `ArpPrism` (`GuitarLead` fill), `SweepingSentinel`, and `PulseMine` blast chains across the `1X -> 2X -> 4X -> 8X -> 20X BREAKDOWN` ladder.

---

## Controls & Hotkeys

### Gameplay (Keyboard + Mouse)
- `WASD`: Move craft
- `Mouse Cursor`: Aim
- `Left Mouse Button`: Fire Beat-Pulse Shots (on-beat shots deal bonus damage)
- `Space` / `Right Mouse Button`: Beat-Dash (`1.05s` cooldown; shatters `PhaseSweepBarrier`, shards, & cores, or ejects from `BezierModRail`)
- `Enter` / `R`: Restart when in Game Over state

### Gameplay (SDL Gamepad / DualSense)
- `Left Stick`: Move craft
- `Right Stick`: Aim (auto-switches cleanly between Mouse and Right Stick)
- `R2` / `R1`: Fire Beat-Pulse Shots
- `L2` / `L1` / `Cross (South)`: Beat-Dash
- `Start` / `Cross (South)`: Restart when in Game Over state

### Sandbox & Synth Hotkeys
- `G`: Cycle genres (`DARK TECHNO` -> `MELODIC HOUSE` -> `DUBSTEP` -> `GROOVE METAL` -> `SYMPHONIC METAL`)
- `B`: Trigger the active genre's 8-bar Breakdown sequence (`Tension -> Drop`)
- `N`: Queue a 2-bar Genre Signature Break
- `V`: Cycle procedural Wing Visualizer mode
- `C`: Cycle curated Color Palettes
- `1`–`6`: Switch active chord degree (I–VI) & trigger quantized chord stab
- `Tab`: Cycle drum presets
- `K`: Cycle musical scales
- `Up` / `Down`: Adjust BPM (`±4`)
- `P`: Play / pause audio
- `F1`: Toggle between **Visualizer Arena** (default) and **Demo Sandbox**
- `ESC`: Quit

---

## Architecture & Project Structure

Three core runtime modules remain strictly decoupled under `src/`, layered over the foundational math, rasterizer, and scene types:

```text
CMakeLists.txt
STATUS.md
third_party/
    └── tsf.h                  # TinySoundFont single-header synthesizer
assets/                        # Optional GeneralUser-GS.sf2 SoundFont (ignored in git)
src/
    ├── main.cpp               # SDL3 window, audio callback bridge, & scene loop
    ├── music_core/            # Pure C++20 music theory, genres, patterns, clock, & SongDirector
    ├── audio_engine/          # SDL3 stream, lock-free SPSC/TripleBuffer telemetry, DspSynth, & TSF
    └── game/                  # Arena gameplay, VFX, WingVisualizer, ColorPalette, & Twin-Stick input
tests/
    ├── music_core_tests.cpp   # Theory, fills, genre packs, & SongDirector determinism tests
    ├── audio_engine_tests.cpp # SPSC/TripleBuffer, FFT, DSP synth, Metal Bass, & Spotlight mix tests
    └── game_tests.cpp         # Progression, Bezier rail, gapped barriers, hazards, & wing VFX tests
external/                      # linalg.h
math/                          # Vec/Mat, color helpers, transforms, projections
renderer/                      # Software Framebuffer, Depthbuffer, line/triangle rasterizer
scene/                         # Camera, Mesh, Material, Light
```

---

## Build, Test & Run

### Prerequisites
- C++20 compiler (**MSVC** on Windows, **GCC/Clang** on Linux)
- **CMake** `>= 3.20`
- **SDL3** (`SDL3_DIR` pointing to SDL3's CMake config directory on Windows, or system SDL3 dev package on Linux)
- *(Optional)* Place `GeneralUser-GS.sf2` inside `assets/` for SoundFont orchestral/guitar/bass layers (runs with built-in DSP synthesis if omitted)

### Windows (MSVC x64)

```powershell
# Configure (uses SDL3_DIR from environment, or pass -DSDL3_DIR="C:/Dev/SDL3/cmake")
cmake -S . -B build -G "Visual Studio 17 2022" -A x64

# Build all targets (Release is strongly recommended for real-time software rendering)
cmake --build build --config Release

# Run all unit tests
ctest --test-dir build -C Release --output-on-failure

# Run FreeBass (--visualizer is default; --demo launches the 4-cube orbit sandbox; F1 toggles live)
.\build\Release\freebass.exe
.\build\Release\freebass.exe --demo
```

### Linux / Single-Config Generators

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/freebass
```

---

## License

Licensed under the [MIT License](LICENSE).
