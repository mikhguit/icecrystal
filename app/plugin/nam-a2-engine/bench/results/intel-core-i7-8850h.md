# Intel Core i7-8850H

MacBook Pro, macOS 12.5, Apple clang 13.1.6. 2026-12-09.

| ns/sample | A2-Lite, 16 | A2-Lite, 64 | A2-Full, 16 | A2-Full, 64 |
|---|---:|---:|---:|---:|
| NeuralAmpModelerCore a2_fast | 359.9 | 306.8 | 2687.8 | 2159.4 |
| simd, AVX2 + FMA | 81.4 | 58.8 | 381.8 | 335.7 |
| simd, AVX | 89.8 | 74.6 | 491.5 | 446.6 |
| simd, SSE2 | 151.3 | 139.7 | 1025.5 | 987.5 |
| simd, plain C | 240.0 | 218.4 | 1502.1 | 1461.1 |
