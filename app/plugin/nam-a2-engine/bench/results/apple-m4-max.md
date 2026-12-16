# Apple M4 Max

macOS 27.2, Apple clang 17.0.0. 2026-12-09.

| ns/sample | A2-Lite, 16 | A2-Lite, 64 | A2-Full, 16 | A2-Full, 64 |
|---|---:|---:|---:|---:|
| NeuralAmpModelerCore a2_fast | 111.6 | 84.8 | 815.2 | 571.7 |
| simd, NEON | 50.7 | 47.2 | 264.6 | 251.5 |
| cortex-a76 | 58.0 | 50.4 | 261.0 | 247.6 |
| simd, plain C | 88.8 | 83.5 | 923.0 | 914.6 |

## WebAssembly

Emscripten 6.0.6 (`-O3 -msimd128`), run by Node 24.13 on the same machine.

| ns/sample | A2-Lite, 16 | A2-Lite, 64 | A2-Full, 16 | A2-Full, 64 |
|---|---:|---:|---:|---:|
| NeuralAmpModelerCore a2_fast | 266.7 | 247.9 | 2083.3 | 1725.0 |
| simd, simd128 | 87.5 | 83.3 | 608.3 | 595.8 |
| simd, plain C | 154.2 | 147.9 | 1489.6 | 1489.6 |
