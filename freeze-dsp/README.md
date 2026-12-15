# IceCrystal FreezeDSP

Dependency-free C++17 freeze/sustain engine used by IceCrystal. It models two
pedals:

- **Classic Freeze (EHX, 2010):** `FAST`, `SLOW`, `LATCH`; dry always at unity;
  `EFFECT` is the wet level; three fixed SLOW fade presets (200/400,
  200/1000, 800/3200 ms).
- **Pico Deep Freeze (EHX, 2023):** `LATCH`, `MOMENT`, `AUTO`; separate `DRY`
  and `EFFECT`; `SPEED/LAYER`; `GLISS`; layers; spectral-flux onset detector
  for Auto.

No JUCE, no FFT dependency, no allocations on the audio path after
`prepare()`.

## Build

```bash
cmake -B build -S .
cmake --build build -j 8
./build/freeze_tests
./build/freeze_render --mode pico-latch --out demo.wav \
  --freeze 1.8 --release 7.0 --attack 1.0 --diffusion 0.35
```

`freeze_render` generates an 8 s test chord, freezes at `--freeze`, releases
at `--release`, and writes a 16-bit stereo WAV. Modes: `classic-fast`,
`classic-slow`, `classic-latch`, `pico-latch`, `pico-moment`, `pico-auto`.
Other options: `--speed`, `--gliss`, `--attack`, `--diffusion`, `--loop`,
`--dry`, `--effect`.

## API

```cpp
#include "freeze/FreezeEngine.h"

icecrystal::FreezeEngine freeze;
freeze.prepare(48000.0, 512, 2);

icecrystal::FreezeParams p;
p.dry = 1.0f;
p.effect = 0.8f;
p.speedLayer = 0.6f;
p.gliss = 0.2f;
p.attack = 0.5f;    // SMOOTH
p.diffusion = 0.3f; // DIFFUSION
freeze.setParams(p);
freeze.setMode(icecrystal::Mode::PicoLatch);

// Audio thread, in place:
freeze.setFootswitch(down);       // edge-triggered; latch/double-tap handled
freeze.process(channels, frames); // float* const* channels
freeze.popLayer();                // remove the newest layer, restore previous gains
```

Parameters are plain values; call setters from the audio thread or while the
audio thread is stopped (the JUCE integration updates them once per block).

## Algorithm

```
IN -> 8 s ring buffer -> capture [now - preRoll - (L+X), now - preRoll)
                         |
                         v
                 loop voice(s): L samples, read head starts at L-X
                         |
                 seam crossfade over X + optional per-loop SMOOTH fade
                         |
                 optional layer gain / Auto decay / Gliss fade
                         |
                 optional allpass diffusion -> limiter -> EFFECT -> OUT
IN --------------------------------------------------------------> DRY -> OUT
```

- **Note Freeze (primary)**: YIN pitch estimate on the captured window. When
  confidence > 0.45, the loop length is rounded to a whole number of periods
  and the seam crossfade is 1–3 periods, so the loop is phase-coherent and
  does not beat against itself.
- **Capture** copies a window from the ring, so the freeze is immediate (no
  L-second record-through delay). `preRoll` (20 ms) keeps the trigger sample
  out of the loop.
- **AGC**: a slow (10 ms attack / 200 ms release) wet leveller normalises the
  loop to ~0.18 RMS (±6 dB), reducing the periodic amplitude of a looped
  phrase. `FreezeParams::agc` can disable it for measurement.
- **Spectral (v0.3)**: `Character::Spectral` averages the magnitude spectrum
  of up to 3 Hann-windowed 2048-point frames, keeps the first frame's phases
  and resynthesises with inverse FFT + overlap-add (hop 512, sum w^2 = 1.5)
  while bin phases advance at the bin centre. No pitch needed, so chords and
  noise freeze as a steady spectrum.
- **Chunked capture (v0.3)**: captures longer than 2 s copy 262144 samples per
  channel per `process()` block from the ring; the voice stays silent until
  the copy completes, then starts its fade-in. `reserveLoopCapacity()` sizes
  the ring (LOOP + 1.5 s, 4–65 s) and the voice buffers on the message thread
  with a capture/process handshake.
- **Characters (v0.2)**: `Character::Note` is the period-locked loop;
  `Diffuse` runs the wet bus through four Schroeder allpasses and a 4-line
  Hadamard feedback delay network with modulated taps (plus 25% direct loop
  to keep the level steady); `Synth` analyses harmonic amplitudes with a
  Goertzel bank and resynthesises them with stable oscillators, falling back
  to the loop when the capture has no clear fundamental.
- **MOTION**: per-voice slow read-rate modulation (0.11–0.37 Hz, up to ±4
  cents) decorrelates repeated passes.
- **Seam crossfade**: the read head starts at `L-X` (the most recent part of
  the captured window), crossfades the tail into the head, then plays the body
  from `X` to `L-X`. The audible period is `L-X`. `X` is 20 ms for
  FAST/LATCH, 100/150/250 ms for the three SLOW presets, 30 ms for
  Pico Moment/Auto; the SLOW fade envelope (200/400 etc.) is separate.
- **SMOOTH (`attack`)**: 0..1. Adds up to 300 ms to the seam crossfade and up
  to 150 ms to both the engage fade and a **per-loop fade-in**. At 0 a sharp
  pick attack repeats; at 1 the attack is faded into the pad while the sustain
  remains. This is the "real Freeze" smoothing control.
- **DIFFUSION**: 0..1, three series Schroeder allpasses (7/13/23 ms) with
  `g = 0.30 + 0.40*diffusion`. Magnitude-preserving, so it adds the
  reverb-ish phase character without a level dip. It is skipped at 0.
- **LOOP length**: 20 ms .. 60 s (default 350 ms). Short values keep the
  freeze character; multi-second values become a looper. The engine keeps a
  65 s ring (about 25 MB stereo) and copies the captured window with two
  memcpys per channel; very long captures allocate a large voice buffer on
  the audio thread, so treat multi-second lengths as a deliberate looper.
- **Layers**: each capture adds a voice; Pico Latch sets existing voices to
  the `SPEED/LAYER` value (0 = replace, 1 = keep full). Auto adds a voice per
  onset and decays old voices over `SPEED` (max = infinite).
- **`popLayer()`**: removes the newest layer (20 ms fade) and restores the
  remaining voices to the gain they had before that layer was added.
- **Gliss**: new voice fades in over `GLISS` (0..2 s) while old voices ramp to
  their layer target. A YIN pitch estimate sets the new voice's read rate to
  `oldPitch/newPitch`, ramping to 1 over the gliss time; this gives a
  varispeed portamento. A simple autocorrelation pitch estimate sets the new
  voice's read rate to `oldPitch/newPitch`, ramping to 1 over the gliss time;
  this gives a varispeed portamento (tape-style, formants shift). Chords or
  noise with an uncertain pitch fall back to a pure crossfade. Connected in
  Pico Latch, Moment and Auto.
- **Auto onset**: 512-point FFT, 256 hop, Hann window; positive spectral flux
  compared to a slow flux average. Refractory 250 ms.
- **Safety limiter**: wet sum is linear below 0.8 and soft-knees above, so
  stacked Auto layers cannot clip the host.

## Tests

`tests/test_freeze.cpp` covers Classic hold/replace/double-tap, Fast release,
Slow fades, Pico layers, Moment, Auto onset, sustain with input removed,
attack smoothing, diffusion, pop-layer, bypass, 44.1/48/96 kHz, silence/reset.
All tests pass. `freeze-dsp/demos/` contains reference WAVs, including
`pico-latch-attack0.wav` vs `pico-latch-smooth.wav`.

## Known limitations

1. **Gliss is a fade, not a portamento.** A varispeed or pitch-shifter stage is
   the next fidelity step.
2. **No hardware A/B yet.** Loop length, exact crossfade shape, diffusion and
   Auto thresholds are hypotheses.
3. **Stereo is dual-mono.** Parameters are shared; no width control.
4. **Auto detection** is tuned on synthetic chords; real guitar/pedal material
   needs validation.

## License

MIT (see `LICENSE`).
