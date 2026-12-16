# IceCrystal v0.4.0 — NAM A2 + Freeze for macOS

**English** · [Русский](README.ru.md)

A standalone macOS app that loads NAM A2 models (`.nam`) and emulates the EHX
**Pico Deep Freeze** (2023) and **Classic Freeze** (2010).

**Status:** v0.4.0 — based on **tone3000-plugin 0.0.14** (new A2 engine,
gapless preset switching, branch/merge routing, browser audition/search,
JUCE 9.0.7). RT-safe chunked capture, ring sized by LOOP, universal
arm64 + x86_64. Four freeze characters: **NOTE** (period-locked loop),
**DIFFUSE** (FDN tail), **SYNTH** (additive resynthesis), **SPECTRAL**
(STFT magnitude hold).

**License:** IceCrystal as a whole is AGPLv3 (JUCE 9 is AGPL); `freeze-dsp` is
MIT; the upstream fork is MIT (see [`LICENSES.md`](LICENSES.md) and
[`COPYING`](COPYING)).

---

## What works

- NAM A2 (Full/Lite) through the `tone-3000/tone3000-plugin` fork (upstream
  0.0.14) with the new `nam-a2-engine` SIMD engine and NAM core 0.7.0,
  including local `.nam` models, folder artwork and IRs.
- Upstream 0.0.14 features: gapless preset switching, branch/merge routing for
  stereo chains, Pitch Shift Mix, browser audition and search by audio,
  preset backup, accessibility improvements.
- **Classic Freeze:** FAST / SLOW / LATCH, fade presets 200/400, 200/1000 and
  800/3200 ms, dry always unity, EFFECT controls the wet signal.
- **Pico Deep Freeze:** LATCH / MOMENT / AUTO, DRY/EFFECT, SPEED/LAYER, GLISS,
  layers, spectral-flux auto-trigger, bypass topologies.
- **SMOOTH** — attack control: 0 keeps the current sharp, repeating attack,
  1 smooths it into a sustained pad.
- **DIFFUSION** — allpass diffusion for the reverb-ish character.
- **`- LAYER`** — removes the newest layer and restores the previous mix; the
  panel shows `LAYERS N`.
- **LOOP** — capture length from **20 ms to 60 s** (default 350 ms). Short
  values freeze, long values turn the engine into a looper.
- **NOTE LOCK** — when the pitch is confident, the loop is rounded to a whole
  number of periods and the seam crossfade is 1–3 periods; removes beating and
  the "rewind" feel on sustained notes.
- **AGC** — slow wet leveler that flattens the periodic envelope of a looped
  phrase.
- **MOTION** — slow read-rate modulation (±4 cents) so a frozen note is not
  static.
- **GLISS** — crossfade plus varispeed portamento (Pico Latch/Moment/Auto).
- **CHARACTER** — `NOTE` (default), `DIFFUSE` (allpass + a modulated 4-line
  FDN: an infinite smeared tail), `SYNTH` (YIN + harmonics, additive
  resynthesis; chords fall back to NOTE automatically).
- **Space** in the standalone acts as the freeze footswitch; **⌘+Backspace**
  removes a layer (in a plugin, Space stays with the host transport).
- **MIDI:** preset switching (`Next/Previous Preset`, program change) and
  freeze control (`Freeze (hold)` / `Freeze (toggle)`, layers) — see
  [`app/ICECRYSTAL.md`](app/ICECRYSTAL.md#midi-footswitch-m-vave-chocolate-plus-and-friends).
- Presets store mode/Dry/Effect/Speed/Gliss/Smooth/Diffusion; the footswitch
  and pop-layer are performance state and reset on restore.

## Download

Prebuilt artifacts are attached to [GitHub Releases](https://github.com/mikhguit/icecrystal/releases).
The local build is ad-hoc signed (no Apple Developer ID yet): on first launch
use right-click → Open, or `xattr -dr com.apple.quarantine IceCrystal.app`.

## Quick start

You need macOS, Xcode Command Line Tools and CMake 3.22+. The first configure
downloads JUCE and GoogleTest through CPM (network required); `app/libs/` is not
part of the repository.

```bash
git clone https://github.com/mikhguit/icecrystal.git
cd icecrystal/app
cmake -B build -S . -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_AAX=OFF -DBUILD_LV2=OFF -DBUILD_CLAP=OFF \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --target TONE3000_Standalone -j 8
open build/plugin/TONE3000_artefacts/Release/Standalone/IceCrystal.app
```

Open the snowflake in the header, enable `POWER`, then play and press/hold
`FREEZE` (or Space). `SMOOTH`, `DIFFUSION` and `- LAYER` live in the same
panel. While a freeze is sounding, the snowflake and the `FREEZE` button light
up blue.

![IceCrystal v0.2 freeze panel](docs/images/freeze-panel-v02.png)

### Tests

```bash
cd freeze-dsp && cmake -B build -S . && cmake --build build -j 8 && ./build/freeze_tests
cd ../app
ICECRYSTAL_DATA_DIR=/tmp/icecrystal-test-data \
ICECRYSTAL_PRESET_DIR="$HOME/Library/Application Support/IceCrystal/Presets" \
  ./build/test/DspTests_artefacts/Release/DspTests --gtest_brief=1
```

Current result: FreezeDSP passes all tests (22 test functions); the full DSP
suite passes **381/381**.

---

## TONE3000 presets

After the app-data folder was renamed, older presets live elsewhere. The
[`scripts/migrate-tone3000-presets.sh`](scripts/migrate-tone3000-presets.sh)
script copies 12 user and 8 factory presets into
`~/Library/Application Support/IceCrystal/Presets` (the original TONE3000
folder is left untouched). Restart the app afterwards.

## Documentation

- [RESEARCH.md](docs/RESEARCH.md) — full research: NAM A2, TONE3000, Freeze
  2010/Pico 2023, open source, patents, licenses, DSP spec (Russian).
- [STATUS.md](docs/STATUS.md) — current status, checks, next steps
  ([Русский](docs/STATUS.ru.md)).
- [BUILD-NOTES.md](docs/BUILD-NOTES.md) — build commands and benchmarks
  ([Русский](docs/BUILD-NOTES.ru.md)).
- [FreezeDSP README](freeze-dsp/README.md) — API, algorithm, limitations.
- [ICECRYSTAL.md](app/ICECRYSTAL.md) — what the fork adds.

## Layout

```
icecrystal/
├── README.md               # this file (English)
├── README.ru.md            # Russian
├── COPYING                 # AGPLv3 for IceCrystal as a whole
├── LICENSES.md
├── docs/
│   ├── RESEARCH.md
│   ├── STATUS.md
│   └── BUILD-NOTES.md
├── freeze-dsp/             # C++17 FreezeEngine + tests + CLI + demos
├── app/                    # tone3000-plugin fork (IceCrystal)
└── scripts/                # preset migration, build/signing helpers
```

## Demos

WAV examples in `freeze-dsp/demos/`:
`classic-latch`, `classic-slow`, `pico-latch`, `pico-moment`, `pico-auto`,
`pico-latch-attack0` vs `pico-latch-smooth`, the v0.2 characters
`v02-note`, `v02-diffuse`, `v02-synth`, and `v03-spectral`.

## Known limitations

- GLISS is a varispeed portamento (tape-style, formants shift), not a
  formant-preserving pitch shifter.
- No hardware A/B; L/X/diffusion/Auto settings remain hypotheses.
- The app is ad-hoc signed; Developer ID signing and notarization need an
  Apple certificate (`scripts/release-macos.sh` supports both).
- The online TONE3000 catalog needs your own publishable key; local A2 models
  work without it.
- The TONE3000 browser keeps upstream branding; the product and app data are
  IceCrystal.
