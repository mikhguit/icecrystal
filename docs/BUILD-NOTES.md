# Build notes / environment check

**English** · [Русский](BUILD-NOTES.ru.md)

Updated: 2026-12-17. Machine: macOS 26.5.1, arm64, Xcode Command Line Tools.
Homebrew is present but `/opt/homebrew` is not writable, so a portable CMake was
unpacked into `/tmp`.

## 1. IceCrystal app (TONE3000 plugin fork)

```bash
git clone https://github.com/mikhguit/icecrystal.git
cd icecrystal/app

# Portable CMake (skip if cmake is already installed)
curl -L -o /tmp/cmake.tar.gz \
  https://github.com/Kitware/CMake/releases/download/v3.31.6/cmake-3.31.6-macos-universal.tar.gz
tar -C /tmp -xzf /tmp/cmake.tar.gz
export PATH=/tmp/cmake-3.31.6-macos-universal/CMake.app/Contents/bin:$PATH

cmake -B build -S . -G "Unix Makefiles" \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_AAX=OFF -DBUILD_LV2=OFF -DBUILD_CLAP=OFF \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --target TONE3000_Standalone -j 8
```

Result: `build/plugin/TONE3000_artefacts/Release/Standalone/IceCrystal.app`
(universal arm64 + x86_64, 40 MB; version 0.4.0, product name IceCrystal,
bundle id `com.icecrystal.app`). App data:
`~/Library/Application Support/IceCrystal`.

`app/libs/` (JUCE, GoogleTest) is not committed; on a fresh clone CPM downloads
them during the first configure. JUCE **9.0.7** is required (the configure
applies its idempotent source patches). A path containing spaces needs the
fixed `-Wl,-force_load` handling — already in `plugin/CMakeLists.txt`.

Vendored dependencies (no git submodules; plain directories in the repo):
NeuralAmpModelerCore @ `a17870c` (core 0.7.0), AudioDSPTools @ `0827c6c`,
`nam-a2-engine` @ `69e58b7` (new A2 SIMD engine).

A T3K publishable key is not needed for local files; the online catalog needs
`.env` with `T3K_PUBLISHABLE_KEY=t3k_pub_...`.

Tests (the app-data folder must be writable; in a sandbox use the override):

```bash
ICECRYSTAL_DATA_DIR=/tmp/icecrystal-test-data \
ICECRYSTAL_PRESET_DIR="$HOME/Library/Application Support/IceCrystal/Presets" \
  ./build/test/DspTests_artefacts/Release/DspTests --gtest_brief=1
```

Current result: **381/381 passed** (without `ICECRYSTAL_PRESET_DIR` it is 380
plus one optional skip); `FreezeIntegration.*` — 3/3.

Freeze DSP alone:

```bash
cd ../freeze-dsp
cmake -B build -S . && cmake --build build -j 8
./build/freeze_tests
./build/bench_freeze --mode pico-latch --character note --loop 0.35 --auto --seconds 20
```

## 2. NeuralAmpModelerCore + A2 benchmark

```bash
git clone --depth 1 https://github.com/sdatkinson/NeuralAmpModelerCore core
cd core
git submodule update --init --recursive --depth 1

cmake -B build-tools -S . -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_FLAGS="-DNAM_ENABLE_A2_FAST"
cmake --build build-tools --target bench_a2_fast benchmodel -j 8

./build-tools/tools/bench_a2_fast example_models/A2.nam
./build-tools/tools/benchmodel example_models/A2.nam
```

`bench_a2_fast` result (A2-Full, 48 kHz, block 64):

```
p50 = 48.96 µs/block, deadline = 1333 µs
RTF (p50) = 27.2x  →  ~3.7% of one core
```

## 3. A2 file check

`example_models/A2.nam` — 665,758 bytes, `version 0.7.0`, architecture
`SlimmableContainer`, 2 submodels, `loudness -26.38`.

## 4. Upstream limitations

- Local `.nam` files in t3k/IceCrystal load only if they are A2
  (`Only A2 NAM files are supported`).
- Legacy A1 does not load.
- The Tone3000 catalog requires OAuth/publishable key; commercial use needs an
  agreement.

## 5. Useful commands

```bash
# inspect the A2 format
python3 - <<'PY'
import json
d=json.load(open('example_models/A2.nam'))
print(d['version'], d['architecture'], len(d['config']['submodels']))
PY

# .nam -> .namb conversion (with nam-binary-loader built)
./nam2namb model.nam model.namb
```
