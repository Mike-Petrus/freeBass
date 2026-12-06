# Project Rules: Music-Reactive Visualizer Game

## Architecture & Module Boundaries
- Language & Build: C++20, CMake, SDL3.
- Keep three strictly separated modules:
  1. `src/music_core/` — Pure C++20 music theory & timing library (scales, keys, BPM clock, quantization, chords, arpeggios, drum patterns). ZERO dependencies on SDL3, rendering, or TinySoundFont.
  2. `src/audio_engine/` — SDL3 audio stream + TinySoundFont (`third_party/tsf.h`). Bridges gameplay and real-time audio via a lock-free SPSC ring buffer.
  3. `src/game/` — Forked software renderer, visualizer VFX (framebuffer fade trails, pixel particles, beat-reactive 3D meshes), and arcade gameplay loop.

## Hard Constraints
- Real-Time Audio Safety: NEVER allocate heap memory, acquire mutexes, perform file I/O, or log inside the SDL3 audio callback.
- Preserve Existing Renderer Core: Keep the existing matrix math, rasterizer, and depth buffer intact; build new visual effects on top of the framebuffer rather than rewriting the pipeline.
- Incremental Verification: After every milestone, build the project via CMake and run all unit tests before marking the task complete.
- Keep commits/changes focused: Only modify files directly required by the current prompt.

## Design Aesthetic & v2.0 Ship-as-Mixer Direction
- Interactive electronic music visualizer meets geometric arcade game (endless faller / Geometry Wars feel).
- Visuals rely on raw framebuffer manipulation: phosphor fade trails, additive 1x1–2x2 pixel explosions, wireframe/flat-shaded 3D shapes pulsing to kick/RMS energy.
- **v2.0 Reboot Architecture:**
  - **Ship-as-Mixer (4-Bus Contract):** 4 stage-unlocked instrument buses (`Bus0..Bus3`) map directly to ship weapon archetypes (`AoEPulseRing`, `RapidPinpointStream`, `PiercingBassBeam`, `WaveformZigZag`) plus a 3-slot live FX deck (`LiveFilter`, `ArpMutator`, `QuantizedFill`, etc.).
  - **Fail State & Boss Rules:** 3-shield player durability fail state. Defeating the Mid-Boss unlocks a Breakdown Bonus (`unlocksVisualizerMerge = true`, kick dropped); if the Mid-Boss escapes, `BreakdownFallback` still strips the kick cleanly on the locked rail before the Peak Drop.
  - **Drop-In `.wav` Samples (`assets/samples/`):** CC0 `.wav` drum one-shots (`drums/909/`, `drums/808/`), wavetables (`wavetables/`), and FX (`fx/`) placed in `FREEBASS_SAMPLES_DIR` are auto-loaded at startup in Phase 2, with automatic fallback to native DSP synthesis when absent.

## Build & Test Commands (Verified MSVC x64)
```powershell
# Configure (uses SDL3_DIR from environment, e.g. C:\Dev\SDL3\cmake)
cmake -S . -B build -G "Visual Studio 17 2022" -A x64

# Build all targets (Release)
cmake --build build --config Release

# Run unit tests
ctest --test-dir build -C Release --output-on-failure

# Run main executable (--demo is default; F1 toggles between Demo Sandbox and Visualizer)
.\build\Release\freebass.exe
.\build\Release\freebass.exe --visualizer
```