# IceCrystal status

**English** · [Русский](STATUS.ru.md)

Updated: 2026-12-17. Version: 0.4.0.

## Decisions

- Fork of `tone-3000/tone3000-plugin` (MIT); base `86b0b03`, merged with
  upstream **v0.0.14** (197 commits) on 2026-12-17.
- Free / open source (AGPLv3 because of JUCE). A2-only. Target pedal: Pico Deep
  Freeze + Classic.
- Working name: **IceCrystal**. No hardware for A/B yet.

## Done

- Research: `docs/RESEARCH.md` (NAM A2, TONE3000, Freeze 2010/Pico 2023, open
  source, patents, licenses).
- `freeze-dsp`: dependency-free C++17 engine.
  - v0.1 **Note Freeze**: YIN pitch estimate; loop snapped to whole periods;
    seam crossfade 1–3 periods; slow wet AGC; MOTION (±4 cents); transient
    auto-trim.
  - v0.2.1: **RT-safe capture** (fixed voice pool + preallocated scratch,
    capture/resize handshake); freeze runs **once per stereo image** (it used
    to run per lane); `bench_freeze` timing tool.
  - v0.2.2: **MIDI freeze targets** (`freezeHold`, `freezeFootswitch`,
    `freezePopLayer`, knobs).
  - v0.2 characters: `NOTE` (loop), `DIFFUSE` (4 allpass + 4-line Hadamard FDN
    with modulated taps and a 25% direct loop), `SYNTH` (Goertzel harmonic
    analysis + additive resynthesis, chord fallback to NOTE).
  - v0.3: `SPECTRAL` character (2048-point Hann STFT magnitude hold, up to 3
    analysis frames, phase-vocoder bin advance, OLA hop 512); chunked long
    capture (262144 samples/channel per block, voices silent until copied);
    ring sized by LOOP (4–65 s, default ~1 MB instead of 25 MB).
  - v0.4: merged upstream 0.0.14 — `nam-a2-engine` SIMD A2 engine, NAM core
    0.7.0, JUCE 9.0.7, gapless preset switching, branch/merge routing,
    Pitch Shift Mix, browser audition / search by audio, local folder artwork,
    preset backup, accessibility, auth fixes. Freeze AU hints 45–60
    (`pitchMix` took 44).
  - Classic Fast/Slow/Latch, fade presets 200/400, 200/1000, 800/3200.
  - Pico Latch/Moment/Auto, Dry/Effect, Speed/Layer, Gliss (varispeed
    portamento), layers, spectral-flux onset.
  - LOOP 20 ms…60 s (default 350 ms); long values turn it into a looper.
  - Layer counter and `- LAYER` / ⌘+Backspace.
  - `SMOOTH`/attack: 0 = sharp repeating attack, 1 = smoothed pad.
  - `DIFFUSION`: 3 allpass stages (7/13/23 ms), magnitude-preserving.
  - `popLayer()` restores the previous layer mix.
  - 65 s ring buffer, capture `L+X` with 20 ms preRoll, seam crossfade,
    soft limiter.
  - All unit tests pass; CLI WAV renderer; demos in `freeze-dsp/demos/`.
- `app`: FreezeDSP in CMake; `freeze*` parameters (hints 44–59); processing
  after the tone stack, on the full stereo image; presets store
  mode/Dry/Effect/Speed/Gliss/Smooth/Diffusion/LOOP/MOTION/CHARACTER;
  footswitch/pop reset on restore.
- UI: `FreezeView` with 8 knobs, modes, POWER, AUTO ATTACK, `FREEZE`,
  `- LAYER`, `LAYERS N`, `NOTE LOCK`; snowflake button in the header;
  ICECRYSTAL branding.
- **Space** = freeze footswitch in the standalone (30 Hz watcher, not in the
  plugin, not in text fields). The snowflake and the FREEZE button light blue
  while a freeze sounds; the button shows ACTIVE.
- **MIDI**: Next/Previous Preset, program change, `Freeze (hold)`/`Freeze
  (toggle)`, layer removal, continuous freeze knobs.
- Branding: `IceCrystal.app`, `com.icecrystal.app`, app data
  `~/Library/Application Support/IceCrystal`, ICECRYSTAL wordmark.
- AGPLv3 `COPYING`, MIT `freeze-dsp/LICENSE`, `LICENSES.md`.

## Preset migration from TONE3000

Reason: the app-data folder was renamed to `IceCrystal`, so older presets in
`~/Library/Application Support/TONE3000` are not picked up automatically.

- Copied **12 user** `.t3kpreset` files into
  `~/Library/Application Support/IceCrystal/Presets`.
- Copied **8 factory** presets into `.../IceCrystal/Presets/Factory` (so no
  sudo install into `/Library` is needed).
- The original TONE3000 folder is untouched.
- Script for a repeat run or another machine:
  [`scripts/migrate-tone3000-presets.sh`](../scripts/migrate-tone3000-presets.sh).
- The app was restarted after the copy; presets appear in the Preset Bar
  (user + factory).

## Checks (2026-12-08)

- `freeze-dsp`: `All FreezeDSP tests passed` (attack, diffusion, pop, layers,
  diffuse, synth, chord fallback, long loops).
- `FreezeIntegration.*`: **3/3 passed**, including the stereo regression test
  (`StereoModeFreezesOncePerBlock`).
- Full `DspTests`: **381/381 passed** with
  `ICECRYSTAL_DATA_DIR=/tmp/icecrystal-test-data` and
  `ICECRYSTAL_PRESET_DIR="$HOME/Library/Application Support/IceCrystal/Presets"`
  (otherwise 380 + 1 optional skip).
- `IceCrystal.app` v0.4.0 builds and runs (universal arm64 + x86_64).
- v0.3 benchmark: 60 s capture trigger 0.45 ms, worst block 0.25 ms; spectral
  p99 0.09 ms per block, capture max ~0.5 ms.
- `bench_freeze` (v0.2.1+): p50 0.005 ms, p99.9 0.05 ms, max 0.18 ms on
  capture; 0 blocks above the 2.67 ms budget (128 samples @ 48 kHz).

### Build

```bash
cd icecrystal/app
cmake -B build -S . -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_AAX=OFF -DBUILD_LV2=OFF -DBUILD_CLAP=OFF
cmake --build build --target TONE3000_Standalone -j 8
open build/plugin/TONE3000_artefacts/Release/Standalone/IceCrystal.app
```

A path containing spaces requires the fixed `-Wl,-force_load` handling — done
in `plugin/CMakeLists.txt`. JUCE/GoogleTest live in `app/libs/` (not
committed; CPM fetches them on a fresh clone).

## Next

1. Developer ID signing + notarization (needs an Apple certificate; the release
   script and CI workflow are ready).
2. Hardware A/B or wet-only references; tune L/X/diffusion/Auto.
3. UI polish (layer visualization, hints, safe states, AGC/auto-trim toggles).
4. Formant-preserving GLISS and GLISS on SYNTH voices.

## Known limitations

- GLISS is a varispeed portamento (formants shift), not a formant-preserving
  pitch shifter.
- No diffusion calibration against hardware; the values are hypotheses.
- The auto onset detector is tuned on synthetic chords.
- Signing and notarization are not done.
- The online TONE3000 catalog needs your own publishable key; local A2 models
  work.
