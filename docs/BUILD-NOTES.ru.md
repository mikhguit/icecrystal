# Build notes / проверка окружения

[English](BUILD-NOTES.md) · **Русский**

Обновлено: 2026-12-17 (исходные заметки — 2026-11-02). Машина: macOS 26.5.1, arm64, Xcode Command Line Tools, Homebrew есть, но `/opt/homebrew` не writable — ставили портативный CMake в `/tmp`.

## 1. IceCrystal app (форк TONE3000 plugin)

```bash
git clone https://github.com/mikhguit/icecrystal.git
cd icecrystal/app

# портативный CMake (не обязателен, если cmake уже есть)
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

Результат: `build/plugin/TONE3000_artefacts/Release/Standalone/IceCrystal.app`
(universal arm64 + x86_64, 40 МБ; version 0.4.0, product name IceCrystal,
bundle id `com.icecrystal.app`).
App data: `~/Library/Application Support/IceCrystal`.
Для universal binary: `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`.

T3K publishable key не нужен для локальных файлов; для каталога — `.env` с
`T3K_PUBLISHABLE_KEY=t3k_pub_...`.

Тесты (папка app-data должна быть writable; в sandbox — override):

```bash
ICECRYSTAL_DATA_DIR=/tmp/icecrystal-test-data \
  ./build/test/DspTests_artefacts/Release/DspTests --gtest_brief=1
```

Текущий результат: **381/381 passed** с `ICECRYSTAL_PRESET_DIR` (иначе 380 +
1 skip); `FreezeIntegration.*` — 3/3. Требуется JUCE **9.0.7**; вендоренные
зависимости: NeuralAmpModelerCore @ `a17870c` (core 0.7.0), AudioDSPTools @
`0827c6c`, `nam-a2-engine` @ `69e58b7`.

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

Результат `bench_a2_fast` (A2-Full, 48 кГц, block 64):

```
p50 = 48.96 µs/block, deadline = 1333 µs
RTF (p50) = 27.2x  →  ~3.7% одного ядра
```

## 3. Проверка A2-файла

`example_models/A2.nam` — 665 758 байт, `version 0.7.0`, `architecture SlimmableContainer`, 2 субмодели, `loudness -26.38`.

## 4. Ограничения upstream

- Локальные `.nam` в t3k/IceCrystal проходят только если это A2
  (`Only A2 NAM files are supported`).
- A1 legacy не грузится.
- Каталог Tone3000 требует OAuth/publishable key; для платного продукта — договор.

## 5. Полезные команды

```bash
# посмотреть формат A2
python3 - <<'PY'
import json
d=json.load(open('example_models/A2.nam'))
print(d['version'], d['architecture'], len(d['config']['submodels']))
PY

# конвертация .nam -> .namb (если собран nam-binary-loader)
./nam2namb model.nam model.namb
```
