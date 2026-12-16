# Статус IceCrystal

[English](STATUS.md) · **Русский**

Обновлено: 2026-12-17. Версия: 0.4.0.

## Решения

- Форк `tone-3000/tone3000-plugin` (MIT), upstream `86b0b03`.
- Free / open source (AGPLv3 из-за JUCE). A2-only. Целевая педаль: Pico Deep
  Freeze + Classic.
- Рабочее имя: **IceCrystal**. Железа для A/B пока нет.

## Сделано

- Research: `docs/RESEARCH.md` (NAM A2, TONE3000, Freeze 2010/Pico 2023,
  open source, патенты, лицензии).
- `freeze-dsp` v0.1: dependency-free C++17 engine, Note Freeze primary.
  - YIN pitch estimate; loop snapped to whole periods; seam crossfade 1–3
    periods; slow wet AGC; MOTION (±4 cents); transient auto-trim.
  - v0.2.1: RT-safe capture (fixed voice pool + preallocated scratch,
    capture/resize handshake), freeze runs once per stereo image (was per
    lane), `bench_freeze` tool.
  - v0.2.2: MIDI-цели для фриза (`freezeHold`, `freezeFootswitch`,
    `freezePopLayer`, ручки).
  - v0.2 characters: `NOTE` (loop), `DIFFUSE` (4 allpass + 4-line Hadamard
    FDN with modulated taps and a 25% direct loop), `SYNTH` (Goertzel harmonic
    analysis + additive resynthesis, chord fallback to NOTE).
  - v0.3: `SPECTRAL` (STFT magnitude hold 2048, до 3 кадров, phase-vocoder,
    OLA hop 512); чанковый захват (262144 сэмпла/канал за блок, голос молчит
    до окончания копии); ring по LOOP (4–65 с, ~1 МБ вместо 25 МБ).
  - v0.4: влит upstream 0.0.14 — SIMD-движок `nam-a2-engine`, NAM core 0.7.0,
    JUCE 9.0.7, бесшовное переключение пресетов, branch/merge, Pitch Shift Mix,
    прослушивание и поиск по аудио, обложки папок, бэкап пресетов, доступность,
    фиксы авторизации. Freeze AU hints перенумерованы в 45–60 (`pitchMix` занял
    44).
  - Classic Fast/Slow/Latch, fade-пресеты 200/400, 200/1000, 800/3200.
  - Pico Latch/Moment/Auto, Dry/Effect, Speed/Layer, Gliss (varispeed
    portamento), слои, spectral-flux onset.
  - LOOP 20 мс…60 с (default 350 мс); длинные значения — looper-режим.
  - Счётчик слоёв и снятие верхнего слоя (`- LAYER`, ⌘+Backspace).
  - `SMOOTH`/attack: 0 = резкая повторяющаяся атака, 1 = сглаженный пад.
  - `DIFFUSION`: 3 allpass (7/13/23 мс), magnitude-preserving.
  - `popLayer()`: удаление верхнего слоя с восстановлением предыдущего микса.
  - Ring buffer 8 s, capture `L+X` с preRoll 20 мс, seam crossfade, limiter.
  - Все unit-тесты проходят; CLI-рендер WAV; демо в `freeze-dsp/demos/`.
- `app`: FreezeDSP в CMake; параметры `freeze*` (hints 44–59), вызов после
  tone stack на полном стерео-образе; пресеты сохраняют
  режим/Dry/Effect/Speed/Gliss/Smooth/Diffusion/LOOP/MOTION/CHARACTER;
  footswitch/pop сбрасываются при restore.
- UI: `FreezeView` с 8 ручками, режимами, POWER, AUTO ATTACK, `FREEZE`,
  `- LAYER`, `LAYERS N`, `NOTE LOCK`; кнопка-снежинка в header; брендинг
  ICECRYSTAL.
- **MIDI**: Next/Previous Preset, program change, `Freeze (hold)`/`Freeze
  (toggle)`, снятие слоя, непрерывные ручки фриза.
- **Space** = freeze footswitch в standalone (30 Гц watcher, не в плагине, не
  в текстовых полях). Снежинка и кнопка FREEZE горят синим, пока freeze
  звучит; кнопка показывает ACTIVE.
- Брендинг: `IceCrystal.app`, `com.icecrystal.app`, app data
  `~/Library/Application Support/IceCrystal`, wordmark ICECRYSTAL.
- AGPLv3 `COPYING`, MIT `freeze-dsp/LICENSE`, `LICENSES.md`.

## Миграция пресетов из TONE3000

Причина: app-data папка переименована в `IceCrystal`, поэтому старые пресеты
из `~/Library/Application Support/TONE3000` не видны автоматически.

- Скопировано **12 пользовательских** `.t3kpreset` в
  `~/Library/Application Support/IceCrystal/Presets`.
- Скопировано **8 factory** пресетов в `.../IceCrystal/Presets/Factory`
  (чтобы не требовать sudo-установки в `/Library`).
- Оригинальная папка TONE3000 не тронута.
- Скрипт для повтора/другой машины:
  [`scripts/migrate-tone3000-presets.sh`](../scripts/migrate-tone3000-presets.sh).
- После копирования приложение перезапущено; пресеты должны быть в списке
  Preset Bar (user + factory).

## Проверки (2026-12-08)

- `freeze-dsp`: `All FreezeDSP tests passed` (attack, diffusion, pop, слои,
  diffuse, synth, откат на аккорде, длинные лупы).
- `FreezeIntegration.*`: **3/3 passed**, включая регрессионный тест
  `StereoModeFreezesOncePerBlock`.
- Полный `DspTests`: **381/381 passed** с
  `ICECRYSTAL_DATA_DIR=/tmp/icecrystal-test-data` и
  `ICECRYSTAL_PRESET_DIR="$HOME/Library/Application Support/IceCrystal/Presets"`
  (иначе 380 + 1 optional skip).
- `IceCrystal.app` v0.4.0 собран и запускается (universal arm64+x86_64).
- Бенчмарк v0.3: захват 60 с — 0.45 мс на нажатие, худший блок 0.25 мс;
  spectral p99 0.09 мс на блок, максимум захвата ~0.5 мс.
- `bench_freeze` (v0.2.1): p50 0.005 мс, p99.9 0.05 мс, max 0.18 мс на захвате;
  0 блоков дольше бюджета 2.67 мс (128 сэмплов @ 48 кГц).

### Сборка

```bash
cd icecrystal/app
cmake -B build -S . -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_AAX=OFF -DBUILD_LV2=OFF -DBUILD_CLAP=OFF
cmake --build build --target TONE3000_Standalone -j 8
open build/plugin/TONE3000_artefacts/Release/Standalone/IceCrystal.app
```

Путь с пробелом (`DM soft`) требует исправленного `-Wl,-force_load` — уже
поправлено в `plugin/CMakeLists.txt`. JUCE/GoogleTest лежат в `app/libs/`
(не коммитятся).

## Следующее

1. Developer ID-подпись + нотаризация (нужен сертификат Apple; скрипт релиза и
   CI готовы).
2. A/B с железом или wet-only референсами; подстройка L/X/diffusion/Auto.
3. UI-полировка (визуализация слоёв, подсказки, тумблеры AGC/auto-trim).
4. GLISS с сохранением формант и для SYNTH-голосов.

## Известные ограничения

- GLISS — varispeed-портamento (форманты плывут), не питч-шифтер с
  сохранением формант.
- Нет diffusion-калибровки по железу; значения — гипотезы.
- Auto-детектор настроен на синтетические аккорды.
- Подпись и нотаризация не сделаны.
- Онлайн-каталог Tone3000 требует свой publishable key; локальные A2 работают.
