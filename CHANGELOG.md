# Changelog

## v0.4.0 — 2026-12-17

Upstream integration: **tone-3000/tone3000-plugin 0.0.14** (197 commits since
the 86b0b03 base). Merged as a real 3-way merge, all IceCrystal freeze/MIDI/UI
work preserved.

### From upstream 0.0.14

- New **A2 engine** (`nam-a2-engine`, SIMD A2-Lite/A2-Full) and NAM core 0.7.0;
  A2 models now run on the new engine.
- **Gapless preset switching** (staged engines built off the audio path).
- **Branch/merge routing** for stereo chains; Spread PRE placement.
- **Pitch Shift Mix** parameter (and renumbered AU hints).
- Browser: **audition** from tone cards, **search by audio**, capture search,
  local folder artwork (`folder.png`), local tone identity, preset backup.
- **Accessibility** improvements, knob mouse-wheel, settings cleanup.
- Auth/security fixes: token only sent to the API origin, offline launch keeps
  the session, pre-release update check.
- **JUCE 9.0.7**; various DSP, timeline and build fixes; 381 DSP tests.

### IceCrystal changes

- Freeze AU parameter hints moved to **45–60** (upstream `pitchMix` took 44;
  the IDs and saved state are unchanged).
- Vendored dependencies updated: NeuralAmpModelerCore @ `a17870c` (0.7.0),
  AudioDSPTools @ `0827c6c`, new `nam-a2-engine` @ `69e58b7` (still vendored,
  no git submodules needed).
- Preset footswitch reset preserved in the refactored preset loader.
- Freeze panel still runs post-tone-stack on the full stereo image; Spectral /
  chunked capture / MIDI freeze targets unchanged.

## v0.3.0 — 2026-12-15

### Added

- **Spectral character** (`CHAR SPECTRAL`): 2048-point Hann STFT magnitude
  hold with hop N/4 and phase-vocoder bin advance. The frozen spectrum keeps
  the captured timbre without loop periodicity and works for chords and noisy
  material (no pitch needed). Up to 3 analysis frames averaged per capture;
  resynthesis runs one inverse FFT per 512 samples per voice.
- **Chunked long capture**: loops longer than 2 s are copied from the ring in
  262144-sample chunks across process blocks instead of one multi-megabyte
  memcpy. 60 s capture: trigger cost 0.45 ms, worst block 0.25 ms (was
  1.6 ms in a single `setFootswitch` call).
- **Ring sized by LOOP**: the capture ring grows/shrinks with the LOOP control
  (max 65 s, min 4 s) via `reserveLoopCapacity`; default memory drops from
  25 MB to ~1 MB.
- `scripts/release-macos.sh`: universal build, optional Developer ID signing
  and notarization, zip + dmg (dmg skipped if hdiutil is unavailable), optional
  `--publish`.
- `docs/ci-workflow.yml`: GitHub Actions workflow (FreezeDSP tests + benchmark,
  app tests and universal build, release on `v*` tags). It ships under `docs/`
  because the current PAT lacks the `workflow` scope; copy it to
  `.github/workflows/ci.yml` to activate (or push with a token that has the
  `workflow` scope).

### Changed

- `bench_freeze` reserves the capacity for the requested loop, so long-loop
  benchmarks exercise the real chunked path.

## v0.2.2 — 2026-12-07

### Added

- **Freeze MIDI targets** in Settings -> Plugin Settings -> MIDI Mapping:
  `Freeze (hold)` (virtual target with press/release semantics, so a
  momentary footswitch holds the freeze in Pico Moment), `Freeze (toggle)`,
  `Freeze Power`, `Freeze: Layer -`, and the continuous freeze knobs.
  `Freeze (hold)` is covered by `MidiMapperTest.FreezeHoldTracksPressAndRelease`.
- Preset switching already worked over MIDI (`Next/Previous Preset`, program
  change); the docs now describe a four-button M-Vave Chocolate Plus layout.

## v0.2.1 — 2026-11-07

### Fixed

- **Audio dropouts.** The freeze stage ran inside the per-lane chain
  processor. In stereo mode that stage is called once per lane with a
  mono buffer, so the engine advanced its shared loop state twice per block
  and read past the channel-pointer array. It now runs once per slice on the
  full stereo image (`processImageStage`), after the chain/tone stack and
  before the image matrix and output gain.
- **Allocations on the audio thread.** Captures allocated voice buffers and
  scratch vectors (`std::vector::assign`), which could block on the allocator
  while the UI thread held it. Voices now live in a fixed pool with buffers
  reserved from the message thread (`reserveLoopCapacity`), and pitch/onset/
  harmonic analysis uses preallocated scratch. A capture/resize handshake
  keeps a buffer from being reallocated while the audio thread reads it.
- **Analysis cost.** YIN now runs on 1024 samples (was 2048) and the harmonic
  bank on 8192 (was 16384): capture spikes dropped from ~1.5 ms to <0.7 ms.

### Added

- `bench_freeze` tool: per-block timing with p50/p99/p99.9/max and a dropout
  count against the 128-sample @ 48 kHz budget.
- Regression test `FreezeIntegration.StereoModeFreezesOncePerBlock`.

## v0.2.0 — 2026-11-07

Three freeze characters, selectable in the panel (`CHARACTER`).

### Added

- **Diffuse engine** (`CHAR DIFFUSE`): four Schroeder allpasses feeding a
  4-line Hadamard feedback delay network with LFO-modulated taps, plus a 25%
  direct loop to keep the level steady. Gives the "infinite reverb" smeared
  tail (Sosir / EHX Superego direction) instead of a repeating fragment.
- **Synth engine** (`CHAR SYNTH`): Goertzel harmonic analysis of the captured
  window (up to 24 partials) resynthesised with stable oscillators, slow
  per-partial drift and a right-channel phase offset. Chords and unpitched
  material fall back to the Note loop automatically.
- **`CHARACTER`** parameter (`freezeCharacter`, host-automatable, saved in
  presets).
- Engine tests for Diffuse, Synth and the chord fallback.

### Changed

- **Note Freeze**: the per-cycle fade is disabled when the loop is
  period-locked, so a frozen note no longer "breathes" once per loop.
- **Pitch detector**: YIN with an energy gate (silence no longer reports
  1200 Hz) and a local-minimum pick instead of the first threshold crossing.
- **AGC** range widened to 0.35..3.0 so quieter characters can be lifted.
- Panel shows `NOTE LOCK <Hz>` or `NOTE LOCK free` after each capture.

## v0.1.0 — 2026-11-07

First versioned build: Note Freeze as the primary algorithm.

### Added

- **YIN pitch detection** and **period-snapped loops**: the capture length is
  rounded to a whole number of periods and the seam crossfade is 1–3 periods,
  making the loop phase-coherent.
- **Transient auto-trim**: the capture starts after the most recent attack so
  a short note does not loop its own silence.
- **Slow wet AGC** (10 ms attack / 200 ms release) to flatten the periodic
  envelope of a looped phrase.
- **MOTION**: per-voice slow read-rate modulation (0.11–0.37 Hz, up to
  ±4 cents) so a frozen note is not static.
- **LOOP** length 20 ms .. 60 s (default 350 ms), logarithmic.
- **GLISS** works in Pico Latch, Moment and Auto, with varispeed portamento
  from a YIN pitch estimate.
- **Layers**: `LAYERS N` counter, `- LAYER` button and `Cmd+Backspace`.
- Universal macOS build (arm64 + x86_64).
