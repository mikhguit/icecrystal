# Cortex-A76 engines

A2-Lite and A2-Full for the Cortex-A76: C99 with AArch64 NEON tap loops in
GCC/Clang inline assembly. The API is in the
[top-level README](../../README.md#api).

## Building

```sh
gcc -O3 -ffast-math -mcpu=cortex-a76 -DNAM_A2FULL_BLOCK_HINT=48 \
    -DNAM_A2FULL_MAX_BUFFER_SIZE=48 -c nam_a2full.c
```

| Setting | Effect |
|---|---|
| `NAM_A2*_BLOCK_HINT` | The usual callback size; default 48. Selects the tile shapes that are compiled. Any block size still works, with the same output. |
| `NAM_A64_ASM=0` | Use NEON intrinsics for the tap loops: the same output, somewhat slower. |

The engines run on any ARMv8-A core; the tile shapes and instruction
schedule are tuned for the A76. On other hosts they build as portable C.
Where a system has several kinds of core, pin the audio thread to an A76: on
an RK3588 those are cores 4 to 7.

## Memory

| Struct | A2-Lite | A2-Full |
|---|---:|---:|
| `nam_a2*_weights_t` | 7.3 KB | 47.5 KB |
| `nam_a2*_t` | 1.0 KB | 2.2 KB |
| `nam_a2*_state_t` | 100 KB | 267 KB |

For a largest block of 48.

## Performance

Orange Pi 5: RK3588S, Cortex-A76 at 2.3 GHz, Linux, GCC 13, `-O3 -ffast-math
-mcpu=cortex-a76`, pinned to an A76 core, block hint and largest block equal
to the block size. User-space cycles per sample from `perf_event_open`, best
of 7 runs over 10 s of audio; runs vary by about 1%.

| Model, block | NeuralAmpModelerCore A2 fast path | Engine | Share of one core at 48 kHz |
|---|---:|---:|---:|
| A2-Lite, 48 | 1,293 | 447 | 0.9% |
| A2-Lite, 16 | | 519 | 1.1% |
| A2-Full, 48 | 6,308 | 1,981 | 4.1% |
| A2-Full, 16 | | 2,157 | 4.5% |

To measure on a board, with `perf_event_paranoid` at 2 or less:

```sh
cd bench/cortex-a76
./run.sh                    # both models, pinned to core 4, block 48
CORE=0 BLOCK=16 ./run.sh
```

Without the cycle counters it reports wall-clock time only.
[`bench/results`](../../bench/results/README.md) has these engines beside
`simd` on other AArch64 machines.

## Testing

`make -C test/accuracy check TARGET=cortex-a76`. On AArch64 the assembly tap
loops give output bit-identical to the intrinsics path.
