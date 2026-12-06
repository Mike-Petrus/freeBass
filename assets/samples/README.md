# Drop-In `.wav` Sample Directory

Drop CC0 `.wav` sample packs, single-cycle wavetables (e.g. Adventure Kid Waveforms / AKWF), and FX stingers into the folders below **without renaming any files**.

Original filenames are preserved, loaded at startup on the main thread from `./assets/samples`, `SDL_GetBasePath()/assets/samples`, or `FREEBASS_SAMPLES_DIR`, sorted alphabetically per role (up to `32` per category), and selectable live in-engine (`[` / `]`). If any category has `0` `.wav` files, `EdmSynth` falls back seamlessly to built-in DSP synthesis.

## Role-Based Folder Layout

### Drums
- `drums/kicks/` — Kick one-shots
- `drums/snares/` — Snare one-shots
- `drums/claps/` — Clap one-shots
- `drums/hats_closed/` — Closed hi-hat one-shots
- `drums/hats_open/` — Open hi-hat one-shots
- `drums/perc/` — Percussion, rims, toms, and misc drum hits
- `drums/cymbals/` — Crash, ride, and cymbal one-shots

### Single-Cycle Wavetables
- `wavetables/sub/` — Pure sine, triangle, and sub cycles
- `wavetables/bass/` — Acid, square, bsaw, and bass cycles
- `wavetables/lead/` — Saw, bright, and lead cycles
- `wavetables/pad/` — Granular, organ, vocal, and pad cycles

### FX
- `fx/risers/` — Transition risers and sweeps
- `fx/impacts/` — Drop impacts, hits, and downlifters

## Loose-File Auto-Classification
You can also drop `.wav` files directly into `drums/`, `drums/909/`, `drums/808/`, `wavetables/`, or `fx/` without moving them into subfolders. They are automatically classified by case-insensitive filename keywords:
- **Drums:** `kick`/`bd` -> `Kick`; `clap`/`cp` -> `Clap`; `sdr`/`snare`/`sd` -> `Snare`; `hcr`/`ch`/`hat_closed`/`closed` -> `HatClosed`; `hor`/`oh`/`hat_open`/`open` -> `HatOpen`; `crash`/`ride`/`cym` -> `Cymbal`; everything else -> `Perc`
- **Wavetables:** `sin`/`tri`/`sub` -> `SubWavetable`; `bsaw`/`squ`/`acid`/`bass` -> `BassWavetable`; `saw`/`lead` -> `LeadWavetable`; `granular`/`pad`/`organ`/`voice` -> `PadWavetable`
- **FX:** `riser`/`rise`/`sweep`/`up` -> `Riser`; `impact`/`hit`/`down`/`drop` -> `Impact`

## Supported `.wav` Specifications
- **Format:** Uncompressed PCM `16-bit`, `24-bit`, `32-bit` integer, `32-bit` IEEE float, and `WAVE_FORMAT_EXTENSIBLE` (`0xFFFE`)
- **Chunks:** Arbitrary metadata chunks (`JUNK`, `LIST`, `INFO`, `smpl`, `bext`, `cue `, `PEAK`, `acid`, `id3 `, etc.) are safely skipped
- **Channels:** Mono or Stereo
- **Sample Rate:** Any standard rate (`44.1 kHz`, `48 kHz`, `96 kHz`, etc.) — one-shots are automatically resampled to `44.1 kHz` float, trailing silence trimmed, and peak-normalized (`~0.92`); single-cycle wavetables preserve their native cycle length (`e.g. 600 samples` for AKWF) for exact chromatic pitch tracking without tuning drift
