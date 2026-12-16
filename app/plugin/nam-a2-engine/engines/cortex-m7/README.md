# Cortex-M7 engines

A2-Lite and A2-Full for the Cortex-M7, with register-tiled Thumb-2/FPv5
assembly kernels. The API is in the [top-level README](../../README.md#api);
[`example/m7_integration.c`](../../example/m7_integration.c) loads a capture
of either model from memory-mapped flash, runs it from an audio callback and
switches captures.

```
a2lite/       A2-Lite, tuned for 48-frame blocks
a2lite-b16/   A2-Lite, tuned for 16-frame blocks
a2full/       A2-Full
```

All three take any block size and give the same output. For 16-frame
callbacks, build `a2lite-b16` with `-DNAM_A2LITE_MAX_BUFFER_SIZE=16`.

## Building

GCC; tested with Arm GNU Toolchain 10.3.

```
-mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard -O2 -ffast-math
```

The assembly kernels are used when the target is ARMv7E-M with FMA and
Thumb-2. They need `VMAXNM`, which the Cortex-M4F lacks: for an M4F, or any
core without FPv5, add `-DNAM_M7_ASM=0` for C kernels with the same output.
`fpv5-sp-d16` also works, since the engine is single precision.

## Memory

| What | A2-Lite | A2-Full | Where |
|---|---:|---:|---|
| `nam_a2*_weights_t` + `nam_a2*_t` | 9.2 KB | 50.6 KB | DTCM, e.g. `static nam_a2lite_t inst __attribute__((section(".dtcmram_bss")));` |
| `nam_a2*_state_t` | 100 KB | 267 KB | AXI SRAM with the D-cache on, or DTCM if it fits |
| Code | 12.4 KB | 22.2 KB | ITCM, or flash with the I-cache on. The weight loader (4.3 KB / 5.4 KB) runs only at load time and can stay in flash. |
| The `.namb` file | 7.8 KB | 47.9 KB | anywhere readable; read only by `load_weights` |

Sizes are for a largest block of 48. At the default of 64 the state is
109 KB / 290 KB. `example/a2_engine.c` overlays the two models, so a product
with both needs the A2-Full sizes once.
`bench/cortex-m7/daisy_seed/itcm_section.lds` shows the ITCM section.

Placement matters more than anything else outside the kernels. So does the
FPU: enable flush-to-zero and default-NaN in FPSCR and FPDSCR before audio
starts, as `m7_integration.c` does, because decaying signals produce
denormals and the M7 FPU is slow on them. Enable both caches.

## Performance

Daisy Seed: STM32H750 at 480 MHz, GCC 10.3, `-O2 -ffast-math`, code in ITCM,
instance and capture in DTCM, state in AXI SRAM. Cycles per sample from
`DWT->CYCCNT`; at 48 kHz the budget is 10,000.

| Model, block | Warm | Cold | Load (warm) |
|---|---:|---:|---:|
| A2-Lite, 48 | 4,059 | 4,109 | 41% |
| A2-Lite, 16 (`a2lite-b16`) | 4,403 | 4,634 | 44% |
| A2-Full, 48 | 18,972 | 19,014 | 190% |
| A2-Full, 16 | 19,399 | 19,521 | 194% |

Warm is with the caches as an audio loop leaves them; cold is with them
flushed before every block. For A2-Lite the p99 block is 2.4% above the mean
at 48 frames and 7.6% at 16.

A2-Full needs 11,768 multiply-accumulates per sample and the M7 FPU issues
one per cycle, so it does not run in real time on one 480 MHz Cortex-M7.

### Measuring

`bench/cortex-m7/m7_bench.c` is board-agnostic. A port implements five hooks
(`DWT->CYCCNT`, interrupts off and on, cache flush, print), calls
`m7_bench_load(namb, size)` once and `m7_bench_run(cpu_hz, cold)` per run. A
run times 1 s of audio, reports min, p50, p99 and max cycles per block, and
checks the output against expected values for the captures in `weights/`.

`bench/cortex-m7/daisy_seed` is a port for the Electrosmith Daisy Seed, using
libDaisy:

```sh
cd bench/cortex-m7/daisy_seed
make MODEL=a2lite LIBDAISY_DIR=/path/to/libDaisy GCC_PATH=/path/to/arm/bin   # BLOCK=16 for 16-frame blocks
make program-dfu                  # with the bootloader waiting for DFU
screen /dev/cu.usbmodem* 115200   # W: warm, C: cold
```

`NAMB=` selects another capture. `make -C bench/cortex-m7 && ./host_m7_bench
../../weights/a2full.namb` runs the benchmark's output check on a host.

## Testing

`make -C test/accuracy check TARGET=cortex-m7` runs the C kernels on a host.
`make -C test/m7emu check` builds the engines for the M7 and runs the
assembly in Unicorn against NeuralAmpModelerCore's output, for every tuning.
It needs `arm-none-eabi-gcc` with newlib, and `pip install unicorn
pyelftools`.
