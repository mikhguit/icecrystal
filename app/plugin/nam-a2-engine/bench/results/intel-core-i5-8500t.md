# Intel Core i5-8500T

Windows 11. 2026-12-09. The GCC and Clang builds run in a Linux container
(Docker) on the same machine.

## MSVC 19.44

| ns/sample | A2-Lite, 16 | A2-Lite, 64 | A2-Full, 16 | A2-Full, 64 |
|---|---:|---:|---:|---:|
| NeuralAmpModelerCore a2_fast | 744.8 | 707.7 | 3289.7 | 2615.3 |
| simd, AVX2 + FMA | 91.6 | 70.9 | 445.9 | 398.9 |
| simd, AVX | 113.2 | 91.9 | 595.6 | 552.5 |
| simd, SSE2 | 239.8 | 225.9 | 1440.5 | 1390.6 |
| simd, plain C | 896.2 | 877.2 | 5866.9 | 5781.9 |

## GCC 13.3

| ns/sample | A2-Lite, 16 | A2-Lite, 64 | A2-Full, 16 | A2-Full, 64 |
|---|---:|---:|---:|---:|
| NeuralAmpModelerCore a2_fast | 509.5 | 434.8 | 2790.0 | 2186.3 |
| simd, AVX2 + FMA | 98.3 | 69.5 | 453.6 | 392.6 |
| simd, AVX | 118.3 | 96.8 | 667.9 | 606.1 |
| simd, SSE2 | 206.9 | 188.0 | 1418.4 | 1377.1 |
| simd, plain C | 644.1 | 623.2 | 1724.3 | 1678.4 |

## Clang 18.1

| ns/sample | A2-Lite, 16 | A2-Lite, 64 | A2-Full, 16 | A2-Full, 64 |
|---|---:|---:|---:|---:|
| NeuralAmpModelerCore a2_fast | 461.1 | 408.9 | 2992.9 | 2408.8 |
| simd, AVX2 + FMA | 94.6 | 68.9 | 505.8 | 459.7 |
| simd, AVX | 105.2 | 89.2 | 606.2 | 546.1 |
| simd, SSE2 | 182.5 | 168.6 | 1227.6 | 1188.8 |
| simd, plain C | 294.7 | 270.4 | 2837.9 | 2778.3 |
