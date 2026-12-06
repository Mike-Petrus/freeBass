# FreeBass - v1 Prototype

An interactive music-reactive visualizer and twin-stick geometric arcade game written in **C++20** using **SDL3**, a software framebuffer rasterizer, a real-time stereo DSP synthesizer, and optional SoundFont (`TinySoundFont`) playback.

---

## Key Features

- **Generative Multi-Genre Music Engine (`src/music_core/`):**
  - Pure C++20, zero-dependency, allocation-free theory and sequencing core (`music_core`).
  - **5 Genre Packs:** `Dark Techno`, `Melodic House`, `Dubstep`, `Groove Metal`, and `Symphonic Metal`, each with 5 song sections, combinatorial 10-slot pools (`drumPool`, `bassPool`, 4-bar Call-and-Response `leadPool`, `progPool`), 4 `arpMotifs`, 3 `fills`, 3 `bassFills`, 3 `leadFills`, 3 `BreakdownTemplate`s, 6 progressive `BuildStageProfile`s, and 4 2-bar `SignatureBreak`s (including `UnisonBreak`).
  - **Theory-Driven `TheoryComposer` & `SongDirector`:**
    - Key- and chord-locked `ComposeVariation()` with kick-locked bass, strong-beat chord tones, and genre-authentic `leadFlourish` + `turnaroundFillDrums`.
    - **Genre-Intelligent Build Gates (`GenerateBuildBar`):** Composes contrasting Left/Right `BuildBarPlan` lanes (`ChugCluster`, `TripletGallop`, `QuarterAnchor`, `HeavyChord`, `SyncopatedPulse`, `ArpCluster`, `WobbleBurst`, `LeadFlourish`) locked to the active key and chord progression.
    - **Expressive Phrased Solos (`GenerateSoloPhrase`):** Composes 8-bar solos with rapid 16th/triplet bursts, deliberate `1.75–2.5` beat breathing rests, chord-tone landings, and sustained bend/vibrato climax targets.
    - **Phrase-Locked `SongDirector`:** 12-bar `Verse -> PreHook -> Hook -> StripBack` arc, phrase-aligned transition queueing, `RecordedRiffPattern` playback (preserving exact improvised MIDI notes and palm-mute articulation), and sample-accurate quantization (`BpmClock`).

- **Real-Time Lock-Free Audio Engine (`src/audio_engine/`):**
  - Allocation-free SDL3 audio callback communicating with the main loop via a lock-free `SpscQueue` and wait-free `TripleBuffer<AudioTelemetry>` (32-band `Fft256` spectrum, kick/mid/high energy, phrase/build/special telemetry, and `activeSpotlightMode`).
  - **`GuitarAmp` + Embedded 64-Tap 4x12 Cab IR (`GuitarCabIR`):**
    - Pre-computed 64-tap Blackman-windowed 4x12 cabinet FIR impulse response (`140 Hz` cabinet thump, `2.1 kHz` bite, `3.6 kHz` speaker cone notch, and steep roll-off above `4.2 kHz`).
    - Hard-panned `~11 ms` L/R double-tracking with asymmetric tube saturation, `~8 ms` pick-scrape transients, `~122 Hz` palm-mute bridge resonance, `~110 Hz` rhythm high-pass filtering, dedicated centered lead preamp routing, and a dynamic `~2.0 kHz` mid-pocket carve triggered by snare, lead guitar, and orchestral strings.
  - **`DspSynth` + Hybrid `TinySoundFont` Playback:** Native stereo DSP voices (double-bass kick, crisp snare/tom/china percussion, `MetalBassVoice`, FM wobble bass, orchestral bus, stereo flanger/shimmer rail modulation, and `SpotlightMode` mix override) with optional `assets/GeneralUser-GS.sf2` hybrid SoundFont synthesis and clean offline fallback.
  - **Note-Accurate Build & Special Hooks:** Lock-free `TriggerBuildNote`, `TriggerSoloRibbonNote` (exact MIDI + sustained climax bends), `CommitRecordedRiff`, `TriggerLeadFlourishGate`, and `SetGenreSpecialActive`.

- **Twin-Stick Arcade Arena & CPU Software Visualizer (`src/game/`):**
  - Centered **3:4 arcade playfield** rendered on top of the software framebuffer, depth buffer, and Blinn-Phong / wireframe 3D pipeline with phosphor trails and pixel bursts.
  - **`WingVisualizer` & 8 Color Palettes:** Quarter-resolution symmetrically mirrored procedural backdrop with 7 normal modes (`Bars`, `Blobs`, `Plasma`, `Fractal`, `Vortex`, `Moire`, `Aurora`) and 2 breakdown-exclusive modes (`Supernova`, `Hyperstorm`) plus smooth palette transitions.
  - **Musical Gameplay Mechanics:**
    - **Lock-In Rhythm-Build & Evolution Bridge (`RiffBuilder`):** Ride the Lock-In rail through role-labeled theory-composed gates (`CHUG`, `TRIPLET`, `ANCHOR`, `CHORD`, `PULSE`, `ARP`, `WOBBLE`, `FLOURISH`) that trigger note-accurate genre audio and record your improvised riff for Free-Flight.
    - **Held Genre Specials (`SpecialSystem`):** Collect `SpecialCore` pickups to charge `0% -> 100%` and trigger signature 8-bar Free-Flight modes (`VELVET BRIDGE`, `SHRED SOLO`, `VIRTUOSO CADENZA`, `ACID HYPNOSIS`, `RIDDIM OVERLOAD`), including `SoloPhrase`-driven non-uniform solo note ribbons with breathing rests and glowing gold/white starburst climax orbs.
    - **Beat-Synced Fire & Beat-Dash** (`Space` / `RMB` / gamepad `L1`/`L2`/`Cross`) with afterimages, `PhaseSweepBarrier` weaves/breaks, and damage immunity windows.
    - **Chained `BezierModRail` Lock-On Curves:** Ride centered cubic Bezier rails driving real-time stereo flanger/shimmer modulation (`SetRailModulation`) and chain across open space via exit launches (`PERFECT CHAIN!`).
    - **Arcade Combat & Progression:** `EnemySystem` (`SwarmDrone`, `FlankSkimmer`, `BeatTurret`), Unison Staccato Breaks, staggered Chord-Progression Slalom Gates, Drone Tunnels, Spotlight targets (`HeavyJuggernaut`, `RiffFillNode`, `ArpPrism`), `SweepingSentinel`, and `PulseMine` chains across the `1X -> 2X -> 4X -> 8X -> 12X -> 20X BREAKDOWN` ladder.

---

## Controls & Hotkeys

### Gameplay (Keyboard + Mouse)
- `WASD`: Move craft (lateral rail in `LockInBuild`; full 2D arena in `FreeFlight`)
- `Mouse Cursor`: Aim
- `Left Mouse Button`: Fire Beat-Pulse Shots (Free-Flight; on-beat shots deal bonus damage)
- `Space` / `Right Mouse Button`: Beat-Dash (`1.05s` cooldown; shatters `PhaseSweepBarrier` & cores, or launches from `BezierModRail` exit zones `t >= 0.72` into chained rails)
- `E` / `Middle Mouse Button`: Activate Genre Special when `100%` charged (Free-Flight only)
- `Enter` / `R`: Restart when in Game Over state

### Gameplay (SDL Gamepad / DualSense)
- `Left Stick`: Move craft
- `Right Stick`: Aim (auto-switches cleanly between Mouse and Right Stick)
- `R2` / `R1`: Fire Beat-Pulse Shots
- `L2` / `L1` / `Cross (South)`: Beat-Dash
- `Triangle (North)`: Activate Genre Special when `100%` charged (Free-Flight only)
- `Start` / `Cross (South)`: Restart when in Game Over state

### Sandbox & Synth Hotkeys
- `G`: Cycle genres (`DARK TECHNO` -> `MELODIC HOUSE` -> `DUBSTEP` -> `GROOVE METAL` -> `SYMPHONIC METAL`)
- `H`: Instantly charge Genre Special to `100%` in Free-Flight (playtest hotkey)
- `L`: Enter Seamless Evolution Bridge (`BRIDGE 1/3..3/3`) or step through `LockInBuild` walls
- `U`: Queue a bar-aligned 2-bar Unison Staccato Break
- `J`: Spawn a chained `BezierModRail` ahead of the player in Free-Flight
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
    ├── music_core/            # Pure C++20 music theory, genres, clock, TheoryComposer, & SongDirector
    ├── audio_engine/          # SDL3 stream, SPSC/TripleBuffer, GuitarAmp + Cab IR, DspSynth, & TSF
    └── game/                  # ArenaGame, RiffBuilder, SpecialSystem, EnemySystem, VFX, & Twin-Stick input
tests/
    ├── music_core_tests.cpp   # Theory, BuildBarPlan, SoloPhrase, genre packs, & SongDirector tests
    ├── audio_engine_tests.cpp # SPSC/TripleBuffer, FFT, GuitarAmp/CabIR, DspSynth, & Special/Build note tests
    └── game_tests.cpp         # Progression, RiffBuilder, SpecialSystem, Bezier rail, enemies, & VFX tests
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
