# IceCrystal — fork notes

This is the IceCrystal fork of [`tone-3000/tone3000-plugin`](https://github.com/tone-3000/tone3000-plugin)
(upstream `86b0b03`, MIT). It keeps the upstream NAM A2 player, TONE3000 browser,
IR chain and plugin formats, and adds a built-in freeze/sustain pedal.

## What was added

- `../freeze-dsp/` — dependency-free C++17 `FreezeEngine` (Classic Freeze
  2010 + Pico Deep Freeze 2023; see its README).
- `plugin/src/Processor.cpp` / `plugin/include/Processor.h` — freeze parameters
  (`freeze*`, AU hints 44–56), `freezeEngine` prepared with the processor and
  run after the tone stack, before output gain.
- `plugin/ui/views/FreezeView.{h,cpp}` — modal panel: mode, Dry, Effect,
  Speed/Layer, Gliss, Smooth, Diffusion, power, Auto attack, classic fade,
  bypass mode, `FREEZE` stomp and `- LAYER`.
- Header snowflake button opens the panel (next to the tuner button); the
  header wordmark is now ICECRYSTAL.
- **Space** acts as the freeze footswitch in the **standalone** (not in a
  hosted plugin, where Space stays the host transport key). Press/release
  follows the selected mode, exactly like the pedal.
- `- LAYER` (or **⌘+Backspace**) removes the newest frozen layer and restores
  the previous layer mix; the panel shows `LAYERS N`.
- **LOOP** sets the capture length from 20 ms to 60 s (default 350 ms).
  Short = freeze, seconds = looper territory.
- **GLISS** now works in Pico Latch/Moment/Auto and includes a varispeed
  portamento (autocorrelation pitch estimate; chords fall back to a fade).
- Presets carry the freeze tone parameters; footswitch and pop-layer are
  performance state and are forced off on preset/state restore.

## Build

```bash
cmake -B build -S . -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_AAX=OFF -DBUILD_LV2=OFF -DBUILD_CLAP=OFF
cmake --build build --target TONE3000_Standalone -j 8
open build/plugin/TONE3000_artefacts/Release/Standalone/IceCrystal.app
```

Product/bundle metadata: `IceCrystal`, `com.icecrystal.app`, plugin code
`ICE1`, manufacturer `ICEC`. App data lives in
`~/Library/Application Support/IceCrystal`.

## How to use the freeze

1. Launch the standalone, choose the audio device.
2. Click the snowflake in the header.
3. Pick a mode (`PICO LATCH` by default), turn `POWER` on (the stomp does it
   automatically), set `DRY`/`EFFECT`.
4. Play, then press/hold `FREEZE` or **Space**. In Latch it stays; in Moment
   it stops on release; in Auto it freezes each new attack while engaged.
5. `SMOOTH` goes from the current sharp, repeating attack (0) to a smoothed
   pad (1). `DIFFUSION` adds the reverb-ish allpass character. `MOTION` adds
   slow read-rate drift (±4 cents). `- LAYER` removes the newest layer.
   `NOTE LOCK` (automatic) snaps the loop to whole pitch periods for a
   phase-coherent freeze; AGC levels the wet loop.
6. `CHARACTER` picks the engine: `NOTE` (period-locked loop), `DIFFUSE`
   (allpass diffusion + modulated 4-line FDN, an infinite smeared tail),
   `SYNTH` (Goertzel harmonic analysis resynthesised with stable oscillators;
   chords fall back to `NOTE`), or `SPECTRAL` (STFT magnitude hold for chords
   and noise). While a freeze is sounding, the header snowflake
   and the `FREEZE` stomp light blue (the stomp also says ACTIVE).

## MIDI footswitch (M-Vave Chocolate Plus and friends)

The MIDI mapper accepts CC, note and program-change sources. Freeze targets
live in the `Freeze` group of **Settings -> Plugin Settings -> MIDI Mapping**:

- `Freeze (hold)` — virtual target: CC >= 64 presses the freeze footswitch,
  CC < 64 releases it (note-on/note-off do the same). Use this for momentary
  switches; Pico Moment needs a real hold.
- `Freeze (toggle)` — the `freezeFootswitch` parameter with toggle behaviour
  for latching switches.
- `Freeze Power`, `Freeze: Layer -`, and the continuous freeze knobs.
- `Next Preset` / `Previous Preset` walk the preset list; a program change
  loads the nth preset in list order (standalone and AU; VST3 strips PC).

A practical four-button layout:

| Button | Message | Target |
| --- | --- | --- |
| 1 | CC 20, 127 | Next Preset |
| 2 | CC 21, 127 | Previous Preset |
| 3 | CC 22, momentary | Freeze (hold) |
| 4 | CC 23, 127 | Freeze: Layer - |

Enable the pedal under **Settings -> System Settings -> MIDI Inputs**, then
arm Learn on each target and press the button. The map is saved with the
application state.

## Tests

- `freeze-dsp`: all unit tests pass.
- `FreezeIntegration.*`: 2/2 pass inside the real processor.
- Full DSP suite: **247/247 pass** when the app-data folder is writable. In
  this sandbox the default folder is outside the writable area, so
  `ICECRYSTAL_DATA_DIR=/tmp/icecrystal-test-data` and
  `ICECRYSTAL_PRESET_DIR="$HOME/Library/Application Support/IceCrystal/Presets"`
  are used for the run (otherwise the preset smoke test skips):
  `ICECRYSTAL_DATA_DIR=... ./build/test/DspTests_artefacts/Release/DspTests`.

## Known gaps

- Gliss is a crossfade morph, not a pitch portamento.
- No hardware A/B yet; loop length/crossfade/diffusion are hypotheses.
- The build here is arm64-only; universal/notarized release is pending.
- The TONE3000 browser still uses the upstream service branding; the product
  and app data are IceCrystal.

## Licensing

Upstream code is MIT; `freeze-dsp` is MIT. IceCrystal as a whole is
**AGPLv3** because JUCE 9 is used under AGPL (see `COPYING`). The Tone3000 API
is free for non-commercial/OSS integrations and requires an agreement for paid
products. See `../LICENSES.md`.
