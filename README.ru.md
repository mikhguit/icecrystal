# IceCrystal v0.4.0 — NAM A2 + Freeze для macOS

[English](README.md) · **Русский**

Standalone-приложение для macOS: загрузка NAM A2-моделей (`.nam`) и встроенная
эмуляция EHX **Pico Deep Freeze** (2023) + **Classic Freeze** (2010).

**Статус:** v0.4.0 — на базе **tone3000-plugin 0.0.14** (новый A2-движок,
бесшовное переключение пресетов, branch/merge-маршрутизация, прослушивание и
поиск в браузере, JUCE 9.0.7). RT-safe чанковый захват, ring по LOOP,
universal arm64+x86_64. Четыре характера звука: **NOTE** (луп по периодам),
**DIFFUSE** (FDN-хвост), **SYNTH** (аддитивный ресинтез), **SPECTRAL**
(STFT magnitude hold).
**Лицензия:** IceCrystal как целое — AGPLv3 (JUCE 9 AGPL); `freeze-dsp` — MIT;
upstream-форк — MIT (см. [`LICENSES.md`](LICENSES.md) и [`COPYING`](COPYING)).

---

## Что уже работает

- NAM A2 (Full/Lite) через форк `tone-3000/tone3000-plugin` (upstream 0.0.14)
  с новым SIMD-движком `nam-a2-engine` и NAM core 0.7.0, включая локальные
  `.nam`, обложки папок и IR.
- Возможности upstream 0.0.14: бесшовное переключение пресетов, branch/merge
  для стерео-цепей, Pitch Shift Mix, прослушивание тонов и поиск по аудио в
  браузере, бэкап пресетов, улучшения доступности.
- **Classic Freeze:** FAST / SLOW / LATCH, fade-пресеты 200/400, 200/1000,
  800/3200 мс, dry всегда unity, EFFECT — wet.
- **Pico Deep Freeze:** LATCH / MOMENT / AUTO, DRY/EFFECT, SPEED/LAYER, GLISS,
  слои, spectral-flux авто-триггер, bypass-топологии.
- **SMOOTH** — регулировка атаки: 0 = как сейчас (резкая атака повторяется),
  1 = сглаженный «настоящий» пад.
- **DIFFUSION** — allpass-диффузия для reverb-ish характера.
- **`- LAYER`** — удалить верхний слой и вернуть предыдущий микс; рядом
  показывается `LAYERS N`.
- **LOOP** — длина захвата от **20 мс до 60 с** (по умолчанию 350 мс).
  Короткие значения — фриз, длинные — уже лупер.
- **NOTE LOCK** — автоматически (при уверенном питче) округляет луп до
  целого числа периодов и ставит кроссфейд 1–3 периода; убирает биения и
  «перемотку» на нотах.
- **AGC** — медленная автоматика wet-уровня, сглаживает периодическую
  огибающую лупа.
- **MOTION** — медленная модуляция скорости чтения (±4 цента), чтобы
  застывшая нота не звучала статично.
- **GLISS** — кроссфейд + varispeed-портamento (Pico Latch/Moment/Auto).
- **CHARACTER** — `NOTE` (по умолчанию), `DIFFUSE` (allpass + 4-линейный FDN
  с модуляцией: «бесконечный» смазанный хвост), `SYNTH` (YIN + гармоники,
  аддитивный ресинтез; на аккордах автоматически откат в NOTE).
- **Space** в standalone — freeze-футсвитч; **⌘+Backspace** — снять слой
  (в плагине Space остаётся транспортом хоста).
- **MIDI**: переключение пресетов (`Next/Previous Preset`, Program Change) и
  управление фризом (`Freeze (hold)` / `Freeze (toggle)`, слои) — см.
  [`app/ICECRYSTAL.md`](app/ICECRYSTAL.md#midi-footswitch-m-vave-chocolate-plus-and-friends).
- Пресеты сохраняют режим/Dry/Effect/Speed/Gliss/Smooth/Diffusion; footswitch
  и pop-layer — performance state, сбрасываются при restore.

## Скачать

Готовые сборки лежат в [GitHub Releases](https://github.com/mikhguit/icecrystal/releases).
Локальная сборка подписана ad-hoc (Developer ID пока нет): при первом запуске
правый клик → «Открыть», либо `xattr -dr com.apple.quarantine IceCrystal.app`.

## Быстрый старт

Нужны macOS, Xcode Command Line Tools и CMake 3.22+. Первый configure сам
скачивает JUCE и GoogleTest через CPM (нужна сеть); `app/libs/` в репозиторий
не входит.

```bash
git clone https://github.com/mikhguit/icecrystal.git
cd icecrystal/app
cmake -B build -S . -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_AAX=OFF -DBUILD_LV2=OFF -DBUILD_CLAP=OFF \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --target TONE3000_Standalone -j 8
open build/plugin/TONE3000_artefacts/Release/Standalone/IceCrystal.app
```

Снежинка в header → `POWER` → играть и нажимать/держать `FREEZE` (или Space).
`SMOOTH`/`DIFFUSION`/`- LAYER` — в той же панели. Пока freeze звучит,
снежинка и кнопка `FREEZE` подсвечиваются синим.

![IceCrystal v0.2 freeze panel](docs/images/freeze-panel-v02.png)

### Тесты

```bash
cd freeze-dsp && cmake -B build -S . && cmake --build build -j 8 && ./build/freeze_tests
cd ../app
ICECRYSTAL_DATA_DIR=/tmp/icecrystal-test-data \
ICECRYSTAL_PRESET_DIR="$HOME/Library/Application Support/IceCrystal/Presets" \
  ./build/test/DspTests_artefacts/Release/DspTests --gtest_brief=1
```

Текущий результат: FreezeDSP — все тесты (22 функции); полный DSP-suite —
**381/381**.

---

## Пресеты из TONE3000

После переименования app-data папки старые пресеты лежат отдельно. Скрипт
[`scripts/migrate-tone3000-presets.sh`](scripts/migrate-tone3000-presets.sh)
копирует 12 пользовательских и 8 factory-пресетов в
`~/Library/Application Support/IceCrystal/Presets` (исходная папка TONE3000 не
изменяется). После этого перезапустите приложение.

## Документация

- [RESEARCH.md](docs/RESEARCH.md) — полный research: NAM A2, TONE3000, Freeze
  2010/Pico 2023, open source, патенты, лицензии, DSP-спека.
- [STATUS.md](docs/STATUS.md) — текущий статус, проверки, следующие шаги
  ([English](docs/STATUS.md), [Русский](docs/STATUS.ru.md)).
- [BUILD-NOTES.md](docs/BUILD-NOTES.md) — сборка/бенчмарки
  ([English](docs/BUILD-NOTES.md), [Русский](docs/BUILD-NOTES.ru.md)).
- [FreezeDSP README](freeze-dsp/README.md) — API, алгоритм, ограничения.
- [ICECRYSTAL.md](app/ICECRYSTAL.md) — что добавлено в форк.

## Структура

```
icecrystal/
├── README.md               # английская (основная)
├── README.ru.md            # эта версия
├── COPYING                 # AGPLv3 для IceCrystal как целого
├── LICENSES.md
├── docs/
│   ├── RESEARCH.md
│   ├── STATUS.md
│   └── BUILD-NOTES.md
├── freeze-dsp/             # C++17 FreezeEngine + тесты + CLI + демо
├── app/                    # форк tone3000-plugin (IceCrystal)
└── scripts/                # (план) сборка/подпись/notarization
```

## Демо

WAV-примеры в `freeze-dsp/demos/`:
`classic-latch`, `classic-slow`, `pico-latch`, `pico-moment`, `pico-auto`,
`pico-latch-attack0` vs `pico-latch-smooth`, характеры v0.2
`v02-note`, `v02-diffuse`, `v02-synth` и `v03-spectral`.

## Известные ограничения

- GLISS — varispeed-портamento (ленточного типа, форманты плывут), а не питч-шифтер с сохранением формант.
- Нет A/B с железом; L/X/diffusion/Auto — гипотезы.
- Сборка подписана ad-hoc; для Developer ID-подписи и нотаризации нужен
  сертификат Apple (`scripts/release-macos.sh` поддерживает оба).
- Онлайн-каталог Tone3000 требует свой publishable key; локальные A2 работают.
- TONE3000 browser сохраняет upstream-брендинг; продукт и app data —
  IceCrystal.
