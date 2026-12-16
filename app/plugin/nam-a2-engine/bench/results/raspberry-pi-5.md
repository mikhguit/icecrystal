# Raspberry Pi 5

Cortex-A76 at 2.4 GHz, Raspberry Pi OS (Linux 6.18, 64-bit), GCC 14.2.
2026-12-09.

| ns/sample | A2-Lite, 16 | A2-Lite, 64 | A2-Full, 16 | A2-Full, 64 |
|---|---:|---:|---:|---:|
| NeuralAmpModelerCore a2_fast | 743.9 | 678.5 | 3296.3 | 2491.7 |
| simd, NEON | 217.9 | 189.9 | 1120.7 | 1058.9 |
| cortex-a76 | 221.1 | 193.4 | 1012.9 | 945.6 |
| simd, plain C | 623.8 | 599.3 | 3863.8 | 3833.9 |

## 32-bit ARMv7

The simd engine built for ARMv7 (`arm-linux-gnueabihf-gcc` 12.2, `-O3
-march=armv7-a -mfpu=neon-vfpv4 -mfloat-abi=hard`, static), run on the same
board.

| ns/sample | A2-Lite, 16 | A2-Lite, 64 | A2-Full, 16 | A2-Full, 64 |
|---|---:|---:|---:|---:|
| simd, NEON | 414.2 | 374.9 | 2145.3 | 2161.3 |
| simd, plain C | | 749.2 | | 4192.1 |
