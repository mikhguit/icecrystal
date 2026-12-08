# NAM A2 + EHX Freeze: исследование, существующие наработки и план разработки

**Дата:** 2 ноября 2026  
**Статус:** research-фаза завершена, код ещё не писался  
**Задача:** standalone-приложение для macOS «типа Tone3000» — чтение NAM A2 («NAM2») файлов + встроенная эмуляция педали EHX Freeze последней версии. Эмулятор педали — приоритет.

---

## 0. TL;DR

1. **Готовое «яблоко» уже есть.** Официальный плагин TONE3000 — open source под MIT: `tone-3000/tone3000-plugin`. Это JUCE-приложение форматов Standalone / VST3 / AU / CLAP / LV2 (+ AUv3 для iPad), которое грузит A2-модели, ходит в каталог Tone3000 по API и умеет локальные `.nam`/IR без аккаунта. Это самая быстрая база для «приложения типа Tone3000».
2. **«NAM2» — это не отдельное расширение, а NAM Architecture 2 (A2).** Файлы по-прежнему `.nam` (JSON, version `0.7.0`), внутри — `SlimmableContainer`/`WaveNet`; один файл умеет A2-Full (8 каналов) и A2-Lite (3 канала). Бинарная альтернатива — `.namb`.
3. **Оригинальный Freeze (2010) устроен проще, чем принято думать:** одна ручка EFFECT LEVEL, трёхпозиционный переключатель FAST / SLOW / LATCH и педаль. Никакой ручки «Slow» нет; в SLOW-режиме скорость фейда выбирается из трёх фиксированных пресетов при включении питания (200/400 мс, 200/1000 мс, 800/3200 мс).
4. **Последняя версия — Pico Deep Freeze (сентябрь 2023).** Это гибрид Freeze и Superego: 3 режима (Latch / Moment / Auto), раздельные DRY и EFFECT, SPEED/LAYER, GLISS (морф между замороженными звуками), наложение слоёв, авто-триггер по атаке, три топологии bypass.
5. **Точной открытой эмуляции EHX Freeze нет.** Ближайшее по смыслу: Sostenahto (AGPL, JUCE, phase vocoder + autocorrelation), HISSTools_Freeze (BSD-3, спектральный freeze, AU/VST), Spectrice (GPL-3, STFT-freeze, CLI), Airwindows Infinity (MIT, но это feedback-sustain, не freeze). Коммерчески ближе всего Line 6 Helix/HX **Poly Sustain**.
6. **Алгоритм воспроизводим.** Основа — непрерывный ring buffer + «оконный» луп с crossfade; Pico добавляет слои, gliss и onset-детектор. Ориентировочная сложность DSP — 300–600 строк C++ без внешних зависимостей; CPU на порядки меньше, чем у NAM.
7. **Главный юридический риск — не EHX, а патент Gamechanger Audio** `US10643594B2` (адаптивный выбор лупа, корреляция, adaptive EQ, crossfade; приоритет 2016, действует до 2037). Простой фиксированный freeze-луп — prior art (EHX с 2010), но для коммерческого продукта нужен FTO-анализ.
8. **Лицензии:** NAM core — MIT; TONE3000 plugin — MIT; JUCE 9 — AGPLv3 **или** коммерческая лицензия; Tone3000 API — бесплатно для некоммерческих/OSS, для платного продукта нужен договор; «Freeze»/EHX — товарный знак, название продукта лучше сменить.
9. **Рекомендация:** форк `tone3000-plugin` + отдельная библиотека `FreezeDSP` без JUCE + педальный экран/панель. Если нужен закрытый код без AGPL — свой JUCE/iPlug2-апп или коммерческая лицензия JUCE. MVP реалистично сделать за 2–4 недели, доводку «под железо» — ещё 1–2 недели.
10. **Что нужно решить до кода:** целевая педаль (Pico Deep Freeze / оригинал / обе), база (форк vs свой апп), модель распространения (open source vs закрытый/платный), наличие железа или записей для A/B.

---

## 1. Терминология: что такое «NAM2»

| Термин | Что это | Комментарий |
|---|---|---|
| **NAM** | Neural Amp Modeler, open-source нейросетевое моделирование усилителей | Экосистема Steve Atkinson + Tone3000 |
| **A1** | Первое поколение архитектур (WaveNet, LSTM, ConvNet) | Legacy; на Tone3000 фильтр «A1 – Legacy» |
| **A2** | Architecture 2, 2026 | Один файл = A2-Full и A2-Lite; 48 кГц; 23 слоя |
| **`.nam`** | JSON-файл модели | `version` `0.5.0`–`0.7.0`, `architecture`, `config`, `weights`, `sample_rate`, `metadata` |
| **`.namb`** | Компактный бинарный формат | Magic `NAMB`, v1, CRC32, float32-веса; ~80% меньше JSON |
| **«NAM2»** | Разговорное обозначение A2 | Официального расширения `.nam2` нет |
| **SlimmableContainer** | A2-контейнер с субмоделями Full/Lite | `SetSlimmableSize()` выбирает tier |
| **Tone3000** | Библиотека NAM/IR-моделей (бывш. ToneHunt) + API | `tone3000.com`, OAuth 2.0 PKCE |
| **IR** | Impulse Response кабинета | `.wav`, грузится в IR-блок |
| **NAM core** | `NeuralAmpModelerCore` — C++ DSP-библиотека | MIT, Eigen |

**Важно:** в обиходе «NAM2-файл» чаще всего означает «модель A2, скачанная с Tone3000». Проверять формат нужно по JSON-полю `version`/`architecture`, а не по имени файла.

---

## 2. NAM A2: формат и рантайм

### 2.1. Формат `.nam`

Спецификация: <https://github.com/sdatkinson/neural-amp-modeler/blob/main/docs/source/model-file.rst>

Минимальный набор полей:

```json
{
  "version": "0.7.0",
  "architecture": "SlimmableContainer",
  "config": { "submodels": [ ... ] },
  "weights": [],
  "sample_rate": 48000,
  "metadata": { "name": "...", "gear_type": "amp", "loudness": -26.38 }
}
```

Что важно для плеера:

- **A2 — это не отдельный `architecture`.** A2-файл может быть:
  - `WaveNet` с A2-формой (23 слоя, channels 3 или 8, ядра 6/15, head kernel 16, LeakyReLU 0.01, без gating/FiLM);
  - `SlimmableContainer` с двумя субмоделями (Full/Lite);
  - `Sequential` (композиция моделей).
- **A2-Full = 8 каналов, A2-Lite = 3 канала.** Один файл содержит оба варианта; выбор — через `SlimmableModel::SetSlimmableSize()`.
- **Все A2 — 48 кГц.** Это зафиксировано в формате и в t3k-плагине; при другой частоте хост-апп делает ресемплинг.
- **Метаданные loudness/gain** нужны для нормализации громкости между моделями: `gain_dB = -18 - loudness` (по спецификации).
- **Веса — плоский массив float.** Для A2-контейнера веса лежат в субмоделях, верхний `weights` пустой.
- **`weights_hash`** — SHA-256 содержимого весов; полезен для дедупликации кэша моделей.

Пример из core: `example_models/A2.nam` — 665 758 байт, `SlimmableContainer` из 2 субмоделей, `loudness = -26.38`.

### 2.2. `.namb` — бинарный формат

Репозиторий: <https://github.com/tone-3000/nam-binary-loader> (MIT).

- Заголовок 32 байта: magic `0x4E414D42` («NAMB»), version 1, flags, total size, weights offset, weight count, model block size, CRC32.
- Метаданные 48 байт, затем блок модели (architecture ID + config), затем float32-веса.
- Поддержаны Linear, ConvNet, LSTM, WaveNet (включая condition DSP).
- Цель — embedded (Daisy/STM32), но для настольного приложения тоже полезен: быстрее загрузка, меньше файл, не нужен nlohmann/json в лоадере.
- Конвертер: `nam2namb model.nam model.namb`; загрузка: `nam::get_dsp_namb(path)`.

Для нашего приложения `.namb` — приятный бонус (импорт/кэш), но не обязательство: пользователи приносят `.nam`.

### 2.3. `NeuralAmpModelerCore`

Репозиторий: <https://github.com/sdatkinson/NeuralAmpModelerCore> (MIT, ~990★, обновлялся 2026-10-01).  
Версия в форке t3k: `0.6.0` (commit `1f42f88`, 2026-06-23).

Ключевое:

- C++20, Eigen, `NAM_SAMPLE = double`.
- `nam::get_dsp(path)` / `get_dsp(json)` — единая точка загрузки; поддерживает версии файла `0.5.0`–`0.7.0`.
- `NAM_ENABLE_A2_FAST` включает специализированный `A2FastModel<Channels>`: 23 слоя, k=6/15, head k=16, pow2-ring buffer, быстрее generic WaveNet примерно на 16%.
- `SlimmableModel` / `SlimmableContainer` — выбор Full/Lite.
- `Sequential` — композиция моделей.
- Инструменты: `benchmodel`, `bench_a2_fast`, `loadmodel`, `render`, `run_tests`.

**Замер на этой машине** (Apple Silicon, macOS 26.5, Release, 48 кГц, block 64):

```
A2-Full (Channels=8):
  p50 = 48.96 µs/block, deadline = 1333 µs
  RTF (p50) = 27.2x  →  ~3.7% одного ядра
  p99 = 152 µs, max = 8.3 ms (единичный выброс)
```

То есть A2-Full на M-серии — примерно 3–4% ядра на модель; A2-Lite ожидаемо заметно дешевле (не измеряли отдельно). Для гитарного плеера это очень комфортно: можно позволить 2–4 модели в цепочке.

### 2.4. Готовые приложения и плагины

| Проект | Лицензия | Что даёт | Пригодность |
|---|---|---|---|
| [`tone-3000/tone3000-plugin`](https://github.com/tone-3000/tone3000-plugin) | MIT | Standalone + VST3/AU/CLAP/LV2/AAX, A2, браузер Tone3000, IR, пресеты, oversampling, multi-core | **Лучшая база** |
| [`sdatkinson/NeuralAmpModelerPlugin`](https://github.com/sdatkinson/NeuralAmpModelerPlugin) | MIT | Референсный NAM-плагин на iPlug2, Standalone/VST3/AU | База, если не JUCE |
| [`tone-3000/neural-amp-modeler-wasm`](https://github.com/tone-3000/neural-amp-modeler-wasm) | MIT | NAM DSP в AudioWorklet | Web-вариант |
| [`tone-3000/api`](https://github.com/tone-3000/api) | MIT | Примеры интеграции API: web/Electron/iOS/Android/React Native/JUCE + native preview engine | Готовый OAuth/превью |
| [`tone-3000/nam-binary-loader`](https://github.com/tone-3000/nam-binary-loader) | MIT | `.namb` формат и лоадер | Импорт/кэш |
| [`mikeoliphant/neural-amp-modeler-lv2`](https://github.com/mikeoliphant/neural-amp-modeler-lv2) | GPL-3.0 | LV2-плагин | Только для GPL-проектов |

Коммерческие конкуренты: IK ToneX, Neural DSP (Quad Cortex/Nano), HeadRush, Fractal Axe-Fx III (NAM A2), Line 6 Helix/HX, Zoom (NEURIG), Blackstar. Для нас важно, что **бесплатный официальный TONE3000-плагин уже закрывает 90% «плеера»**, поэтому дифференциация (differentiator) должна быть именно в Freeze-педали и удобстве standalone-работы.

### 2.5. TONE3000 API: что можно и что нельзя

Документация: <https://www.tone3000.com/api>  
Примеры: <https://github.com/tone-3000/api>

- OAuth 2.0 + PKCE; publishable key `t3k_pub_...` — это `client_id`, его можно шипить; secret `t3k_cs_...` — нельзя.
- Loopback redirect (`http://127.0.0.1:<port>/callback`) можно не регистрировать.
- Поиск/каталог: `architecture=2` нужно передавать явно, иначе вернётся legacy A1 + Custom.
- Скачивание модели по `model_url` требует `Authorization: Bearer <token>`.
- Лимит по умолчанию — **100 запросов/мин**, поиск лимитирован сильнее.
- **Commercial terms:**
  - бесплатно — некоммерческие продукты, OSS, DIY, research; только OAuth prompt flows и ограниченные list-endpoints (`created`, `favorited`, `downloaded`, `trending`, `latest`);
  - платный продукт или продукт «при платном продукте» — только по договору, full API, ревью до запуска.
- Design requirements: атрибуция, вид tone detail, использование логотипа.

**Вывод:** offline-режим (локальные файлы) не требует API и договора. Онлайн-каталог — только если приложение бесплатное/OSS, либо после договора с Tone3000. Форк официального плагина с их ключом — не наш случай: нужен свой publishable key.

### 2.6. Что это значит для архитектуры

- 48 кГц — «якорная» частота; при 44.1/96 кГц нужен качественный ресемплер (в t3k уже есть `AudioDSPTools`/Lanczos).
- A2-Full грузится и работает быстро; A2-Lite — для экономии CPU/памяти.
- Локальная загрузка `.nam` в t3k **пропускает только A2** (`Only A2 NAM files are supported`). Если нужна совместимость с A1 — надо либо ослабить gate, либо сделать отдельный A1-путь (core поддерживает A1, но ломаются предположения об 48 кГц/phase-interleaving).
- `.namb` можно добавить как «импорт» и как внутренний кэш.

---

## 3. EHX Freeze: железо, версии и алгоритм

### 3.1. Оригинальный Freeze (2010)

Официальная страница: <https://shop.ehx.com/item/freeze/guitar-effects-pedals-super-specials//>  
Мануал: <https://www.ehx.com/wp-content/uploads/2021/01/freeze-manual.pdf> (зеркало: <https://web.archive.org/web/2024id_/https://www.ehx.com/wp-content/uploads/2021/01/freeze-manual.pdf>)

**Дата выхода:** 15 июня 2010. **MSRP:** $200.30, MAP $150.60.

**Органы управления (по мануалу):**

- **EFFECT LEVEL** — громкость замороженного звука. Dry всегда проходит в выход на исходной громкости.
- **MODE SWITCH** — три положения: **FAST**, **SLOW**, **LATCH**.
- **STATUS LED** — горит, пока эффект звучит или затухает.
- **Footswitch** — моментный.
- Вход 2.2 МОм, выход 470 Ом, питание 9 В DC 140 мА.

**Режимы:**

| Режим | Поведение |
|---|---|
| **FAST** | Нажал — мгновенно замораживает текущий вход; отпустил — мгновенно выключает. Моментный режим. |
| **SLOW** | Нажал — плавно вводит эффект (fade-in); отпустил — плавно выводит (fade-out). Скорости фиксированные, выбираются при инициализации. |
| **LATCH** | Нажал/отпустил — звук остаётся; следующее нажатие заменяет замороженный звук новым; двойной тап — тишина (bypass). |

**Таблица fade-пресетов SLOW** (выбирается положением переключателя при включении питания с зажатой педалью):

| Положение | Fade-in | Fade-out |
|---|---|---|
| Up (default) | 200 мс | 400 мс |
| Middle | 200 мс | 1.0 с |
| Down | 800 мс | 3.2 с |

**Дефолт — Up (200/400 мс)**; это подтверждает сотрудник EHX в теме форума: <https://www.ehx.com/topic/default-freeze-fade-in-out-speed/>.

Это важное уточнение: **у оригинала нет ручки «Slow»**; «Slow» — это режим, а скорость фейда — один из трёх фиксированных пресетов. В интернете часто путают, называя ручку/режим.

**Прочее по железу:** моно, без MIDI, без стерео, **буферный bypass** (не «hard bypass»), питание 9 В DC 140 мА, батарейки нет. Обзор Sound On Sound (Paul White, дек. 2010): <https://www.soundonsound.com/reviews/electro-harmonix-freeze> — «single knob, a three-way toggle switch and a footswitch», «no giveaway end-of-loop glitches».

**Teardown:** <http://falseelectronics.blogspot.com/2017/06/electro-harmonix-freeze.html>

- DSP: **NXP DSP56374** (24-bit Symphony DSP, 56k-серия).
- Кодек: **TI PCM3052A**.
- Serial EEPROM с кодом DSP, LM317, TLC2272, аналоговый switch NC7SZ66.
- **Нет микроконтроллера** — всем управляет DSP.
- Автор ремонта: «по сути очень короткий looper с windowing, чтобы скрыть "прыжки"»; «магия — в длине задержки и фильтрации, чтобы не было щелчков/попов».
- Один экземпляр не проходил сигнал из-за сдохшего opamp — не алгоритм.
- **Публичного дампа прошивки/дизассемблера не найдено** (проверены GitHub и веб; помечено как «не найдено», а не «не существует»).

### 3.1.1. Две гипотезы устройства (важно для fidelity)

**H1. Короткий windowed looper.** Подтверждается teardown'ом и маркетингом «real time sample capture with perfect looping». Тогда звук — это повтор короткого фрагмента с кроссфейдом; на быстром SLOW/FAST слышен период лупа.

**H2. «Бесконечный реверб» / feedback delay network.** Sound On Sound в обзоре Superego пишет, что Freeze «was itself derived from one of their "infinite reverb" algorithms», и что при freeze «whatever is in the reverb when you hit freeze is looped within a modified reverb algorithm… none of the sharp/granular artifacts of conventional looping» (<https://www.soundonsound.com/reviews/electro-harmonix-superego>). Пользователи Loopers-Delight описывают звук как «1 second sample forward and reverse», «different harmonics looping at different time intervals», «a tad murkier, as if there's a bit of reverb» (<https://loopers-delight.com/cgi-bin/wilma_hiliter/LDarchive/201103/msg00382.html>).

**Наиболее вероятно — H1+H2:** короткий луп находится внутри диффузной сети (allpass/короткие задержки), поэтому стык лупа размыт, а разные гармоники «живут» с разными периодами. Это объясняет, почему простой одноголовый луп звучит более «looper-но», чем педаль.

**Практический вывод:** делать движок не как «один луп», а как **луп + лёгкую диффузию** (2–4 allpass + короткая модулированная задержка) и предусмотреть режим FDN/spectral. Точную пропорцию определить A/B с железом.

**Что это значит для эмуляции:**

- Это **time-domain freeze**, а не spectral freeze; но с возможной реверб-диффузией.
- «Идеальное зацикливание» — маркетинг; на стыке лупа есть скачок, который прячется окном/кроссфейдом/диффузией.
- Loop length и форма окна официально не опубликованы. Их нужно либо измерить по записям, либо подобрать на слух.
- Dry всегда на полной громкости; EFFECT LEVEL — это wet gain, а не dry/wet.

### 3.2. Pico Deep Freeze (2023) — последняя версия

Официальная страница: <https://shop.ehx.com/item/pico%20freeze/guitar-effects-pedals-all-pedals/>  
Мануал: <https://www.ehx.com/wp-content/uploads/2023/09/DeepFreeze_manual_web_v1.pdf> (зеркало: <https://web.archive.org/web/2024id_/https://www.ehx.com/wp-content/uploads/2023/09/DeepFreeze_manual_web_v1.pdf>)  
Обзор Sound On Sound: <https://www.soundonsound.com/reviews/electro-harmonix-pico-deep-freeze>

**Дата выхода:** сентябрь 2023. **MAP:** $193.10. Pico-корпус, питание 9 В 100 мА.

**Органы управления:**

- **MODE** — кнопка выбора режима; цвет LED: зелёный = LATCH, оранжевый = MOMENT, красный = AUTO.
- **DRY** — уровень сухого сигнала.
- **EFFECT** — уровень замороженного сигнала.
- **SPEED/LAYER** — зависит от режима (см. ниже).
- **GLISS** — время морфа между замороженными звуками.
- **Footswitch** — основное действие; двойной тап — bypass (в Latch/Auto).
- **Status LED**.

**Режимы (по мануалу):**

| Режим | Как включается | SPEED/LAYER | Выход |
|---|---|---|---|
| **LATCH** (зелёный) | Нажать и отпустить — эффект остаётся. Каждое нажатие замораживает текущий вход. Двойной тап — закончить и уйти в bypass. | Громкость **предыдущих слоёв** в момент нажатия: min = отключить слои, max = оставить на полной громкости. | Слои накапливаются |
| **MOMENT** (оранжевый) | Держать — эффект звучит; отпустить — bypass. | Скорость fade-in и fade-out одновременно. | Один слой |
| **AUTO** (красный) | Нажать — эффект включён; каждое новое note/chord замораживается автоматически. Двойной тап — bypass. | По умолчанию — время затухания (decay) замороженных звуков; max = не затухают. Можно переключить на attack: зажать MODE на 2 с, LED быстро переливается, отпустить. | Слои/затухание |

**AUTO, дополнительные правила:**

- «Press and hold the footswitch to stop accepting new notes and sustain the freeze indefinitely» — удержание педали перестаёт принимать новые ноты и держит текущий freeze.
- В Auto часть атаки может попадать в луп, из-за чего возникает «reverb-like» эффект; особенно заметно на коротком decay (обзор SOS).
- Attack-режим SPEED: чем выше, тем медленнее атака.

**GLISS:**

- «Morphs one frozen note or chord into the next; similar to the portamento function found on many synthesizers.»
- 0 (полностью против часовой) = gliss выключен.
- На больших значениях даёт «endearingly weird results» (SOS).
- Точный алгоритм не опубликован.

**Bypass topologies** (выбираются power-up последовательностью):

| Режим | LED | Поведение |
|---|---|---|
| Digital | зелёный | Весь сигнал через DSP, включая bypass; самые плавные переходы |
| Analog | оранжевый | Bypass — аналоговый буфер; «чистейший» звук |
| Hybrid | красный | Сначала digital bypass, затем при паузе в игре — аналоговый |

**Прочее:** моно (не стерео), без MIDI, вход 2.2 МОм / +1.5 dBu, выход 680 Ом / +2.1 dBu, 100 мА @ 9 В, размеры 93×51×51 мм.

**Спорный пункт:** на странице магазина упомянут «Tap Tempo with 3 tap division modes», но **в мануале tap tempo нет**, и в обзоре SOS он не упоминается. Скорее всего, это ошибка карточки товара (или функция другой педали). Помечаю как **не подтверждено**; в MVP не делать.

**Чего не хватает:** teardown Pico Deep Freeze и дампа прошивки в открытом доступе не найдено. Внутри, вероятно, более новый DSP (линейка «NYC DSP»), но это не меняет алгоритмическую реконструкцию.

### 3.3. Реконструкция алгоритма

#### Классический Freeze (2010)

Минимальная модель:

```
                 ┌─────────────────────────────────────┐
in ──┬──────────►│ ring buffer L (0.5–2 c)             │
     │           │  write pointer ─────────────────┐   │
     │           │  capture: last L seconds         │   │
     │           │  loop read + seam crossfade W    │   │
     │           └───────────────┬─────────────────┘   │
     │                           │ wet gain (EFFECT)   │
     └──────────► dry gain ──────┴──────────────► out  │
```

- **Ring buffer** непрерывно пишет вход.
- По нажатию **захватывается последний участок** длиной L (включая атаку, если она была в этом окне) и зацикливается.
- На стыке лупа — **crossfade** длиной W, чтобы скрыть скачок.
- **FAST:** W мало (декларация «immediate»), wet on/off мгновенно, но с anti-click ~1–5 мс.
- **SLOW:** W и fade in/out — один из трёх пресетов (200/400, 200/1000, 800/3200 мс).
- **LATCH:** W мало, wet остаётся; новое нажатие заменяет луп; двойной тап — fade-out/bypass.
- **Dry:** всегда 1.0; **EFFECT LEVEL:** 0..1 wet gain.

**Неизвестные параметры:** L (вероятно 0.8–1.6 с), форма окна (raised cosine?), один или два читающих указателя, фильтрация/диффузия. Всё это измеряется по записям и A/B с железом.

**Рабочая гипотеза для реализации:**

- Ring buffer **8 с** (настраиваемо 2–10 с), захват окна `[now − preRoll − (L+X), now − preRoll)`.
- `preRoll = 15–30 мс` — чтобы не вклеить атаку щипка; мануал прямо советует играть «после атаки», а Loopers-Delight описывает короткий «cough» на нажатии — это следствие отсутствия pre-roll.
- `L = 1.0–1.5 с` (перцептивно «около секунды»; точная L у EHX не подтверждена).
- **Вклеенный кроссфейд**: берём сегмент `L+X`, последние `X` сэмплов кроссфейдим с первыми `X`, играем первые `L` по кругу. Один читающий head, нулевая стоимость кроссфейда в реальном времени, статичный контент — нет дрейфа. Это и есть «windowing» из teardown.
- `X` = 20 мс для FAST/LATCH; 100–250 мс для SLOW-пресетов; 5–500 мс для Pico Moment.
- **Диффузия** после лупа: 2–4 allpass (5–30 мс) + короткая модулированная задержка (15–40 мс) → «reverb-ish»/«murkier» характер и размытие периодичности. Дёшево (+0.3% CPU), сильно улучшает аккорды.
- **`LATCH`**: новый захват — кроссфейд ~10 мс от старого лупа к новому; double-tap окно ~350 мс.
- **`FAST`**: wet on/off с anti-click 5/10 мс.
- **`SLOW`**: fade-in/out по пресетам; default Up (200/400).
- **Dry**: unity; **EFFECT LEVEL**: wet gain 0..1.
- **Spectral-режим (опция)**: STFT 2048/hop 512, sqrt-Hann, freeze магнитуд + фазовое продвижение/рандомизация, peak-locking — для «идеально бесшовного» дрона и будущего GLISS-морфа.

#### Pico Deep Freeze (2023)

Добавляет поверх классики:

1. **Слои (layers).** Каждый freeze создаёт новый loop voice. При нажатии старые голоса умножаются на `layer` (0..1), новый добавляется с gain 1. При `layer=0` старые удаляются. Максимум голосов — 4–8 (нужно ограничить, иначе память/CPU).
2. **Gliss.** При замене/добавлении замороженного звука — морф между старым и новым в течение G. Простейшая реализация: equal-power crossfade старый→новый + (опционально) varispeed-глисс старого голоса к высоте нового. Для аккордов истинный portamento сложен; EHX, вероятно, использует crossfade/varispeed (или рампирование длин задержек в FDN), а не фазовый вокодер. **Помечено как гипотеза.**
3. **Auto.** Onset-детектор на сухом входе; каждое новое событие — новый freeze. SPEED — decay (или attack) новых слоёв; max = бесконечно. Удержание педали — «заморозить текущее состояние и игнорировать новые ноты».
4. **Moment.** Один голос; SPEED — fade-in/out.
5. **Latch.** Слои; SPEED/LAYER — громкость предыдущих слоёв; double-tap — bypass.
6. **Dry/Effect** — независимые gain.
7. **Bypass topologies** — в софте эмулируются как «tails on/off» и длина crossfade; «analog bypass» = dry-only без хвоста.

#### Альтернативный движок: FDN / «infinite reverb»

Если A/B покажет, что педаль ближе к H2 (реверб), нужен второй движок:

- 4–8 линий задержки (простые числа мс, 20–120 мс), матрица обратной связи, allpass-диффузия на входе.
- Freeze = вход 0, feedback ≈ 1 (с потерей на фильтрах), выход — диффузный хвост.
- Gliss = плавное изменение длин задержек (Doppler/pitch glide) — очень похоже на «portamento» и объясняет «weird» на больших значениях.
- Плюс: естественное размытие, разные гармоники с разными периодами.
- Минус: сложнее управлять «loop length» и предсказуемостью; CPU выше, но всё равно копейки.

**Стратегия:** сначала `LoopEngine` + диффузия (проще, управляемее), затем при необходимости `FDNEngine` как режим и сравнение.

#### Предлагаемая архитектура `FreezeDSP`

```
FreezeEngine
├── InputRingBuffer (std::vector<float>, 2–8 s, per channel)
├── OnsetDetector (envelope + spectral flux / HPF, threshold, refractory)
├── ModeStateMachine (Fast/Slow/Latch/Moment/Auto)
├── Capture (последние L+X секунд, окно, нормализация)
├── Voice[] (до 8)
│   ├── loop buffer (L samples)
│   ├── read phase + equal-power crossfade X
│   ├── gain envelope (attack/decay/crossfade)
│   ├── playback rate (для gliss)
│   └── active/age
├── Diffusion (2–4 allpass + modulated delay, optional)
├── LayerMixer (gain = product of layer amounts)
└── DryWetMixer (dry, effect, bypass crossfade)
```

**Параметры (Pico-режим):**

| Параметр | Диапазон | Маппинг |
|---|---|---|
| mode | Latch/Moment/Auto | дискретный |
| dry | 0..1 | линейный/дБ |
| effect | 0..1 | линейный/дБ |
| speedLayer | 0..1 | зависит от mode: layer gain / attack-decay 5 мс..2 с / decay 50 мс..∞ |
| gliss | 0..1 | 0..2 с (лог) |
| autoAttack | bool | attack vs decay |
| bypass | digital/analog/hybrid | поведение хвоста |
| loopLength | 0.8..1.6 с (скрытый/пресет) | константа |

**Классический режим:** отдельный preset `Classic 2010` с mode = Fast/Slow/Latch, effect level, fade preset (3 варианта, default Up), без слоёв/gliss/auto.

**Кроссфейд:**

- Для стыка лупа — **equal-power** (`sqrt`) или raised-cosine; на correlated-сигнале equal-gain может дать горб, equal-power — провал; подобрать на слух. Начать с equal-power.
- Для слоёв/gliss — equal-power.
- Длина X: classic — 2–5 мс для FAST/LATCH, 200–3200 мс для SLOW; Pico Moment — 5 мс..2 с.
- Ре-триггер в LATCH — 5–10 мс, чтобы не было щелчка.

**Anti-click / denormals:**

- Всегда короткий (1–5 мс) fade при старте/стопе голоса.
- `juce::ScopedNoDenormals` или `std::fenv`/добавление DC offset.
- Не делать `pow`/`exp` на каждый сэмпл без необходимости; использовать рекуррентные envelope.
- Все времена — в миллисекундах, пересчёт в сэмплы от `sampleRate`; поддержка 44.1/48/96 кГц.

**Производительность:**

- 8 голосов × 2 канала × 48 кГц × 4 байта × 2 с = ~6 МБ; чтение/микс — копейки по сравнению с NAM.
- CPU ориентировочно 0.2–1% ядра; можно не оптимизировать до конца.

**Методика проверки:**

1. **Click-тест:** максимум `|y[n]-y[n-1]|` на переключениях режимов; не должно быть выбросов выше, чем у исходного сигнала.
2. **Loop-тест:** подать синус/аккорд, измерить период автокорреляции и амплитудную модуляцию; сравнить с записью педали.
3. **Envelope-тест:** fade-in/out 200/400, 200/1000, 800/3200 мс — по −60 дБ точке.
4. **Спектр:** сравнить LTAS/third-octave старой и новой записи; проверить, что диффузия не «съедает» верх.
5. **A/B:** re-amp одинаковый DI в педаль и в приложение, выровнять уровень/задержку, слепой тест.
6. **Stress:** 8 слоёв, максимальный gliss, переключение режимов на ходу, 96 кГц, reset.



### 3.4. Патенты и товарные знаки

- **Gamechanger Audio, US10643594B2** «Effects device for a musical instrument and a method for producing the effects»: <https://patents.google.com/patent/US10643594B2/en>
  - Приоритет 2016-07-31, действует до 2037.
  - Формула: запись входа, выбор участка, **перекрытие начала и конца**, выбор перекрытия по **correlation/similarity**, crossfade, **adaptive parametric EQ** для выравнивания гармоник, компрессия, затухание/фильтрация.
  - Это не EHX Freeze, а Gamechanger Plus/Sostenuto. Простой фиксированный луп с crossfade (EHX, 2010) — prior art и, вероятно, вне формулы. Но **адаптивный выбор лупа по корреляции** и adaptive EQ лучше не реализовывать без FTO-анализа.
- **EHX Freeze patent:** в открытых базах не найден. «Freeze» — вероятно, товарный знак EHX; название продукта лучше не использовать.
- **Дизайн/мануал:** текст мануала и внешний вид педали — авторское право/ trade dress; не копировать дословно и не делать «клон внешности».
- **Tone3000:** торговая марка и design requirements для API; форк нельзя называть TONE3000.

### 3.5. Открытый код: что есть

| Проект | Лицензия | Язык/формат | Алгоритм | Пригодность |
|---|---|---|---|---|
| [Sostenahto](https://github.com/andre-tm-hui/Sostenahto) | AGPL-3.0 | C++/JUCE VST | Transient detection + autocorrelation + phase vocoder, «infinite piano-like sustain» | Ближайший по идее; AGPL; Windows-only; можно взять идеи, не код |
| [HISSTools_Freeze](https://github.com/AlexHarker/HISSTools_Freeze) | **BSD-3-Clause** | C++/iPlug2, AU/VST2/VST3 | Спектральный freeze/morph на FrameLib | **Лучший кандидат для порта/заимствования**; но spectral, не time-domain |
| [libpaulstretch](https://github.com/delthas/libpaulstretch) | **MIT** | C11, FFTW3 | Paulstretch-движок | Можно брать для spectral/pad-режима |
| [paulstretch_cpp](https://github.com/paulnasca/paulstretch_cpp) | GPL-2.0 | C++ | Экстремальный time-stretch | Только для GPL-проектов |
| [Spectrice](https://github.com/Aikku93/spectrice) | GPL-3.0 | C CLI | STFT-freeze, FFT 8192, hops, окна | Алгоритм STFT, не плагин |
| [fft-freezer](https://github.com/Ziforge/fft-freezer) | **не указана** | JUCE | Фазовая рандомизация → бесшовный луп | Идея; лицензия неясна — нельзя в закрытый продукт |
| [timefreezer-reloaded](https://github.com/muccio/timefreezer-reloaded) | **не указана** | JUCE 8 | Phase vocoder 1024–8192, 87.5% overlap, Laroche-Dolson | Хороший reference; лицензия неясна |
| [hairball](https://github.com/SpeakingColors/hairball) | AGPL-3.0 | C++ | Spectral freeze | Только AGPL |
| [Airwindows Infinity](https://github.com/airwindows/airwindows/tree/master/plugins/LinuxVST/src/Infinity) | MIT | C++ VST | Feedback-сеть «infinite sustain» | Не freeze-лупер; идея бесконечного хвоста |
| [Mutable Instruments Clouds](https://pichenettes.github.io/mutable-instruments-documentation/modules/clouds/secrets/) | MIT | C++ embedded | Freeze в «Looping delay» (луп буфера) и «Spectral madness» (FFT) | Идеи гранулярного/спектрального hold |
| [SuperCollider PV_MagFreeze](https://doc.sccode.org/Classes/PV_MagFreeze.html) | GPL | SuperCollider | Заморозка магнитуд FFT | Идея spectral freeze |

**Вывод:** готового open-source клона EHX Freeze (тем более Pico Deep Freeze) нет. Sostenahto — единственный известный VST с похожей задачей, но он AGPL, Windows-only и использует фазовый вокодер, а не короткий луп. HISSTools_Freeze — spectral, звучит иначе. **Для закрытого продукта пригодны только BSD-3/MIT** (HISSTools, libpaulstretch, Airwindows, Clouds); GPL/AGPL — нельзя. Значит, time-domain DSP нужно писать самим; это реально.

**Железные ограничения (для понимания, не для реализации):** FV-1 — 32.768 кГц, ~1 с памяти, полоса ~15 кГц, freeze возможен только с лупом ~1 с; Daisy Seed — 480 МГц Cortex-M7, 96 кГц/24 бит, 64 МБ RAM. Это объясняет, почему EHX в 2010 использовал DSP56374, а в 2023 — более новый DSP.

### 3.6. Коммерческие альтернативы и ожидания пользователей

| Продукт | Близость к Freeze | Комментарий |
|---|---|---|
| **EHX Superego / Superego+** | ★★★★★ | Тот же алгоритм-предок; 3 режима, Speed/Layer, Gliss, Dry/Effect, insert loop. SOS: «spin-off from their Freeze pedal». |
| **Pico Deep Freeze** | ★★★★★ (это уже другой прибор) | Наследует Freeze, добавляет Auto/Layer/Gliss. |
| **Line 6 Helix/HX Poly Sustain** | ★★★☆ | Короткий захват, есть RandDepth/RandSpeed для маскировки периодичности; на сложных аккордах «неестественно». |
| **Gamechanger Plus Pedal** | ★★★☆ | Пианистическая логика sustain, другой «feel». |
| **NUSofting Sosir** | ★★★☆ (по механизму ★★★★) | Бесплатный AU/VST3; delay line с feedback + modulation + freeze; «infinite reverb», а не луп. |
| **United Plugins Cryostasis** | ★★☆ | Spectral/progressive freeze, «freeze designer»; не EHX-луп. |
| **AudioThing Frostbite 2** | ★★☆ | Spectral freeze. |
| **TimeFreezer** | ★★☆ | Spectral freeze (free/paid — уточнить). |
| **TC Electronic Infinite** | ★★★☆ | Sustain-педаль, другой алгоритм. |

**Практический вывод из Helix Poly Sustain:** «The longer the sample, the worse the effect, as more samples means more amplitude variations, hence more audible and ugly patterns» (<https://line6.com/support/topic/62632-poly-sustain-sample-length/>). Длинный луп не всегда лучше; качество определяется однородностью захваченного фрагмента, а периодичность маскируется рандомизацией/модуляцией/диффузией.

Форумные ожидания (AudioSEX, KVR, Reddit, TGP):
- «Clean, endless freeze like the pedal» — главный запрос.
- Многие spectral-freeze плагины дают «smear», а не «hold» с атакой; для гитаристов важен именно повтор атаки/лупа.
- Helix Poly Sustain хвалят за «тот самый» звук; значит, time-domain подход ближе, чем STFT.

### 3.7. Что именно эмулировать

**Приоритет 1 — Pico Deep Freeze (2023):**
- 3 режима, Dry/Effect, Speed/Layer, Gliss, слои, Auto, bypass topologies.
- Это «последняя версия», и она покрывает оригинал функционально (через Classic preset).
- **Важно:** у Pico нет MIDI, стерео, tap tempo; это моно-педаль. Если добавляем MIDI/стерео — это уже наше расширение, а не эмуляция.

**Приоритет 2 — Classic 2010:**
- Fast/Slow/Latch, Effect Level, фиксированные fade-пресеты (default Up 200/400).
- Нужен для фанатов оригинала и для A/B.

**Не делать в MVP:**
- Tap tempo (не подтверждён; в мануале Pico его нет).
- Точный «analog bypass» (в софте это tails on/off).
- Полный portamento-вокодер для аккордов (сначала crossfade + varispeed).

---

### 3.8. Что говорят на форумах

| Форум / сообщество | Тема | Ключевой вывод |
|---|---|---|
| **AudioSEX** | [Any plugin similar to EHX Freeze?](https://audiosex.pro/threads/any-plugin-similar-to-electro-harmonics-freeze.77664/) | Пользователи советуют Helix Poly Sustain, Cryostasis, Frostbite 2, TimeFreezer, FKFX; «clean, endless freeze» — главный запрос. |
| **KVR** | [Freezing audio of acoustic instruments](https://www.kvraudio.com/forum/viewtopic.php?t=615038) | Spectral freeze даёт «smear», а не hold; для гитары нужен time-domain. |
| **Line 6** | [Poly Sustain sample length](https://line6.com/support/topic/62632-poly-sustain-sample-length/) | «The longer the sample, the worse the effect»; короткий захват + рандомизация (RandDepth/RandSpeed) маскируют периодичность. |
| **Loopers-Delight** | [EHX Freeze review](https://loopers-delight.com/cgi-bin/wilma_hiliter/LDarchive/201103/msg00382.html) | «Different harmonics looping at different time intervals», «a tad murkier, as if there's a bit of reverb» — намёк на диффузную сеть. |
| **EHX forum** | [Default fade speed](https://www.ehx.com/topic/default-freeze-fade-in-out-speed/) | Дефолт — Up 200/400 мс (ответ EHX staff). |
| **EHX forum** | [Freeze switch mod](https://www.ehx.com/topic/freeze-switch-mod/) | Пользователи модифицируют педаль, чтобы получить FX-only выход — прямой запрос на отдельный dry/wet, который есть в Pico. |
| **Fractal forum** | [Tone3000 plugin](https://forum.fractalaudio.com/threads/tone3000-plugin.222437/) | Интерес к A2/ Tone3000; плагин хвалят, но Freeze в нём нет. |
| **Gearspace** | [NAM thread](https://gearspace.com/threads/nam-neural-amp-modeler.1401607/) | NAM воспринимается как стандарт; standalone-плееры обсуждают, но без Freeze. |
| **Reddit r/NAM_NeuralAmpModeler** | [VST2 NAM loader](https://eddrit.com/r/NAM_NeuralAmpModeler/comments/1v78del/is_there_a_vst2_nam_loader/) | Спрос на простые локальные плееры; часть пользователей не хочет браузер/аккаунт. |
| **Kemper forum** | [NAM2 vs Kemper](https://forum.kemper-amps.com/forum/thread/68232-nam2-vs-kemper-jazz-guitar-tone-using-tonejunkies-64-vibr/) | «NAM2» в обиходе = A2; термин закрепился. |

**Вывод:** на форумах есть спрос на (а) простой локальный NAM-плеер без обязательного аккаунта, (б) «настоящий» freeze, а не spectral smear, (в) отдельный dry/wet и FX-only выход. Ни один open-source проект не закрывает комбинацию «NAM A2 + Freeze» — это ниша.

---

## 4. Архитектура приложения

### 4.1. Вариант A: форк `tone-3000/tone3000-plugin` (рекомендуется для скорости)

**Что уже есть:**

- Standalone + VST3 + AU + CLAP + LV2 (+ AUv3), macOS/Windows/Linux/iPad.
- A2-загрузка, локальные `.nam`/IR drag&drop, каталог Tone3000, OAuth, пресеты, undo, stereo/dual mono, oversampling 2/4/8x, multi-core, gate, pitch shift, tuner, MIDI map, CPU meter.
- MIT-лицензия, активный upstream (v0.0.12, 305★, коммиты каждый день).
- Сборка проверена: arm64 standalone 19 МБ, конфигурация ~7 мин (с скачиванием JUCE), сборка ~4 мин на этой машине.

**Куда встраивать Freeze:**

- Глобальный модуль **после** `processToneStack(buffer)` и **до** `outputGain` в `TONE3000Processor::processBlock` — тогда Freeze видит полный тракт (NAM + IR + EQ), а dry/wet и output gain остаются после него.
- Параметры — в `AudioProcessorValueTreeState` (APVTS): `freezeEnabled`, `freezeMode`, `freezeDry`, `freezeEffect`, `freezeSpeedLayer`, `freezeGliss`, `freezeBypass`.
- MIDI — через существующий `MidiMapper` (CC/note → параметр).
- UI — отдельный `FreezeView` (оверлей, как `TunerView`) с педалью, ручками и LED; либо `FreezeGroup` в faceplate (но там всего 108 px и уже 5 групп — тесно).
- Состояние — APVTS + пресеты; ничего вручную сохранять не нужно.
- Тесты — новый `freeze_tests.cpp` в `test/src`, плюс UI self-tests.

**Плюсы:** 90% продукта бесплатно, MIT, быстрый старт, готовые форматы и экосистема.  
**Минусы:** большой C++-код (64 МБ репо, ~4k строк Processor), JUCE 9 AGPL/commercial, A2-only gate, бренд Tone3000 нельзя использовать, UI-интеграция нетривиальна.

### 4.2. Вариант B: свой JUCE-апп на NAM core + API example

**Состав:**

- `NeuralAmpModelerCore` (MIT) + `tone-3000/api/juce` (MIT) как основа OAuth/превью.
- Свой UI (JUCE или нативный), свой бренд, возможность A1+A2, закрытый код (при покупке JUCE или использовании iPlug2).
- Форматы: Standalone + AU/VST3 (JUCE), либо iPlug2 (MIT) — Standalone/VST3/AU.

**Плюсы:** контроль, бренд, лицензирование, можно сделать проще и легче.  
**Минусы:** нужно заново собрать каталог/пресеты/IR/oversampling/тесты; 4–8 недель.

### 4.3. Вариант C: SwiftUI + AVAudioEngine + C++ core

**Плюсы:** нативный macOS/App Store, нет JUCE-лицензии, красивый UI, AUv3.  
**Минусы:** нет VST3; больше работы с AUv3/параметрами/хостами; 6–10 недель; NAM core всё равно C++ (мост ObjC++).

### 4.4. Сравнение

| Критерий | A: форк t3k | B: свой JUCE | C: SwiftUI |
|---|---|---|---|
| Время до MVP | **2–4 нед** | 4–8 нед | 6–10 нед |
| Готовый каталог Tone3000 | ✅ | нужно интеграция | нужно интеграция |
| A2 | ✅ | ✅ | ✅ |
| A1 legacy | ❌ (gate) | ✅ | ✅ |
| VST3/AU | ✅ | ✅ | AUv3 only |
| Закрытый код | ❌ (AGPL) / 💰 JUCE | ✅ (iPlug2/💰) | ✅ |
| Свой бренд/UI | средне | **полный** | **полный** |
| App Store | сложно | сложно | **да** |
| Риск | средний | низкий | высокий |

**Рекомендация:** A — если цель быстро получить рабочий продукт и не против AGPL/открытого кода. B — если продукт коммерческий/закрытый и нужен свой бренд. C — только если обязателен App Store.

### 4.5. `FreezeDSP` как отдельная библиотека

Даже при форке t3k Freeze лучше писать **без JUCE**:

- C++17/20, только `<vector>`, `<cmath>`, `<cstdint>`.
- API: `prepare(sampleRate, maxBlock, channels)`, `reset()`, `setMode()`, `setParam()`, `process(float* const* io, int n)`, `trigger(bool)`, `noteOn()`.
- CLI-рендерер WAV для тестов и A/B.
- Юнит-тесты без JUCE (GoogleTest или Catch2).
- Потом интегрируется в t3k, в свой JUCE-апп, в iPlug2 или в Swift-апп через C-обёртку.

Это снижает риск: сначала проверяем звук, потом UI.

### 4.6. UI/UX

- Отдельный экран **FREEZE** (как Tuner): большая педаль, 4 ручки, MODE-кнопка, LED, footswitch.
- Горячие клавиши: Space — freeze (momentary/latch), 1/2/3 — режимы, Tab — bypass.
- MIDI: CC/Note на footswitch, mode, dry, effect, speed, gliss; MIDI Learn через существующий MidiMapper.
- Пресеты: «Classic 2010», «Pico Deep Freeze», «Ambient Pad», «Gliss Lead».
- Индикация: уровень wet, активные слои, режим, gliss-прогресс.
- Стерео: параметры линкуются, обработка L/R независимая; dry/wet — после.
- Метроном/тап-темп — только если подтвердится.

### 4.7. Место в сигнальной цепи

```
IN → input gain → gate → pitch → NAM → IR → EQ → FREEZE → output gain → OUT
```

- По умолчанию Freeze **после** усилителя/кабинета — как в FX loop.
- Опция «Pre» (перед NAM) — если нужен «замороженный DI», который потом окрашивается усилителем.
- Dry/wet: dry всегда проходит; Effect — wet gain (как у EHX).
- Bypass: digital (crossfade 10 мс), analog (dry only), hybrid (digital → analog после паузы).

---

## 5. План работ

### Phase 1 — Research (выполнено)

- Собраны NAM/A2, t3k, API, Freeze classic/Pico, open source, патенты, лицензии.
- Проверена сборка t3k standalone и бенчмарк A2.

### Phase 2 — `FreezeDSP` prototype (1–2 недели)

- Ring buffer, loop capture, seam crossfade.
- Classic: Fast/Slow/Latch + 3 fade-пресета.
- Pico: Latch/Moment/Auto, Dry/Effect, Speed/Layer, Gliss, слои, onset.
- CLI-рендер и юнит-тесты; аудио-примеры (dry/wet, аккорд, соло, пад).
- Критерий: нет щелчков, режимы переключаются без артефактов, CPU <1%.

### Phase 3 — App MVP (2–4 недели)

- Форк t3k или свой JUCE.
- Экран Freeze, параметры, MIDI, пресеты.
- Загрузка A2 `.nam` (и, опционально, `.namb`), IR, audio device, standalone.
- Критерий: standalone запускается, грузит A2, Freeze работает, настройки сохраняются.

### Phase 4 — Fidelity tuning (1–2 недели)

- Записи железа (Pico Deep Freeze + оригинал) через re-amp.
- Подбор loop length, окна, фильтров, gliss, onset.
- Сравнение спектров/огибающих, слепой тест.
- Критерий: на слух неотличимо на 3–4 типовых сценариях.

### Phase 5 — Productization (1–2 недели)

- Universal binary (arm64+x86_64), macOS 11/12+, подпись, notarization, DMG/PKG.
- AU/VST3 validation (auval/pluginval), если плагин.
- Лицензии/атрибуция, README, privacy policy.
- Критерий: установка на чистую машину, Gatekeeper, без падений.

---

## 6. Риски и mitigation

| Риск | Вероятность | Влияние | Mitigation |
|---|---|---|---|
| Нет железа для A/B | высокая | среднее | Купить/арендовать Pico Deep Freeze; записи с YouTube как грубый reference; слепые тесты |
| Gliss-алгоритм неясен | высокая | среднее | 2–3 варианта (crossfade, varispeed, granular), сравнение на слух |
| Патент Gamechanger | средняя | высокое | Не делать adaptive loop/EQ; FTO-анализ перед коммерцией |
| JUCE AGPL | высокая | высокое | OSS под AGPL или коммерческая лицензия; iPlug2 как альтернатива |
| Tone3000 API terms | средняя | высокое | Offline-first; договор для платного; свой key |
| A2-only gate | средняя | низкое | Ослабить gate для A1 или принять A2-only |
| A1/A2 48k/phase assumptions | средняя | среднее | Отдельный A1-путь с ресемплингом |
| Trademark EHX/Tone3000 | средняя | высокое | Своё имя, nominative use, дисклеймер |
| Scope creep | высокая | высокое | Freeze first; каталог/IR — после |

---

## 7. Что нужно от заказчика

1. **Целевая педаль:** Pico Deep Freeze (2023) как основная + Classic 2010 как режим? Или только оригинал?
2. **База:** форк TONE3000 plugin (быстро, MIT, но JUCE AGPL) или свой апп (дольше, свой бренд, можно закрытый)?
3. **Модель распространения:** бесплатно/OSS или платно/закрыто? От этого зависят JUCE, Tone3000 API и патентная стратегия.
4. **NAM2 = A2?** Нужна ли поддержка A1 legacy?
5. **Железо/записи:** есть ли Pico Deep Freeze или оригинал для A/B? Если нет — готовы ли купить/записать?
6. **Бренд/название:** как называть приложение (не «EHX Freeze» и не «TONE3000»)?
7. **Сроки/приоритет:** сначала звук Freeze или сначала рабочий standalone с NAM?

---

## 8. Источники

### NAM / A2

- NeuralAmpModelerCore — <https://github.com/sdatkinson/NeuralAmpModelerCore>
- NeuralAmpModelerPlugin — <https://github.com/sdatkinson/NeuralAmpModelerPlugin>
- Спецификация `.nam` — <https://github.com/sdatkinson/neural-amp-modeler/blob/main/docs/source/model-file.rst>
- TONE3000 plugin — <https://github.com/tone-3000/tone3000-plugin>
- TONE3000 plugin guide — <https://www.tone3000.com/guides/tone3000-plugin>
- TONE3000 API — <https://www.tone3000.com/api>
- TONE3000 API examples — <https://github.com/tone-3000/api>
- NAM A2 announcement — <https://www.tone3000.com/blog/introducing-neural-amp-modeler-nam-architecture-2-a2>
- NAM A2 complete guide — <https://www.tone3000.com/guides/nam-a2-the-complete-guide>
- `.namb` — <https://github.com/tone-3000/nam-binary-loader>
- NAM WASM — <https://github.com/tone-3000/neural-amp-modeler-wasm>
- LV2 — <https://github.com/mikeoliphant/neural-amp-modeler-lv2>

### EHX Freeze

- Оригинал, магазин — <https://shop.ehx.com/item/freeze/guitar-effects-pedals-super-specials//>
- Оригинал, мануал — <https://www.ehx.com/wp-content/uploads/2021/01/freeze-manual.pdf>
- Оригинал, мануал (Wayback) — <https://web.archive.org/web/2024id_/https://www.ehx.com/wp-content/uploads/2021/01/freeze-manual.pdf>
- Оригинал, обзор SOS (2010) — <https://www.soundonsound.com/reviews/electro-harmonix-freeze>
- Дефолт fade 200/400 (EHX staff) — <https://www.ehx.com/topic/default-freeze-fade-in-out-speed/>
- Teardown — <http://falseelectronics.blogspot.com/2017/06/electro-harmonix-freeze.html>
- Loopers-Delight, перцептивный обзор — <https://loopers-delight.com/cgi-bin/wilma_hiliter/LDarchive/201103/msg00382.html>
- SOS Superego («infinite reverb» гипотеза) — <https://www.soundonsound.com/reviews/electro-harmonix-superego>
- Pico Deep Freeze, магазин — <https://shop.ehx.com/item/pico%20freeze/guitar-effects-pedals-all-pedals/>
- Pico Deep Freeze, мануал — <https://www.ehx.com/wp-content/uploads/2023/09/DeepFreeze_manual_web_v1.pdf>
- Pico Deep Freeze, мануал (Wayback) — <https://web.archive.org/web/2024id_/https://www.ehx.com/wp-content/uploads/2023/09/DeepFreeze_manual_web_v1.pdf>
- Sound On Sound review — <https://www.soundonsound.com/reviews/electro-harmonix-pico-deep-freeze>
- Thomann — <https://www.thomann.de/intl/electro_harmonix_pico_deep_freeze.htm>
- Gamechanger patent — <https://patents.google.com/patent/US10643594B2/en>
- Helix Poly Sustain thread — <https://line6.com/support/topic/62632-poly-sustain-sample-length/>
- Sosir / CDM — <https://cdm.link/free-sosir-plugin/>

### Open source / аналоги

- Sostenahto — <https://github.com/andre-tm-hui/Sostenahto>
- HISSTools_Freeze — <https://github.com/AlexHarker/HISSTools_Freeze>
- libpaulstretch — <https://github.com/delthas/libpaulstretch>
- paulstretch_cpp — <https://github.com/paulnasca/paulstretch_cpp>
- Spectrice — <https://github.com/Aikku93/spectrice>
- fft-freezer — <https://github.com/Ziforge/fft-freezer>
- timefreezer-reloaded — <https://github.com/muccio/timefreezer-reloaded>
- hairball — <https://github.com/SpeakingColors/hairball>
- Airwindows Infinity — <https://github.com/airwindows/airwindows/tree/master/plugins/LinuxVST/src/Infinity>
- Mutable Clouds — <https://pichenettes.github.io/mutable-instruments-documentation/modules/clouds/secrets/>
- SuperCollider PV_MagFreeze — <https://doc.sccode.org/Classes/PV_MagFreeze.html>
- AudioSEX thread — <https://audiosex.pro/threads/any-plugin-similar-to-electro-harmonics-freeze.77664/>
- KVR freeze thread — <https://www.kvraudio.com/forum/viewtopic.php?t=615038>

---

## 9. Приложение: результаты локальной проверки

- `tone3000-plugin` v0.0.12 (commit `86b0b03`, 2026-11-01) собран из исходников на macOS 26.5 / arm64:
  - configure ~7 мин (включая скачивание JUCE 9.0.3 и GoogleTest),
  - build `TONE3000_Standalone` ~4 мин,
  - артефакт: `TONE3000.app` 19 МБ, arm64.
- `NeuralAmpModelerCore` 0.6.0 (commit `1f42f88`, 2026-06-23), `bench_a2_fast` на `example_models/A2.nam`:
  - A2-Full, 48 кГц, block 64: p50 48.96 µs, RTF 27.2x, ~3.7% ядра.
- Локальная загрузка `.nam` в t3k требует A2 (`Only A2 NAM files are supported`); A1 не грузится.
- Для сборки нужен CMake ≥3.22 и submodules (`NeuralAmpModelerCore`, `AudioDSPTools`, Eigen). T3K publishable key не нужен для локальных файлов; для каталога — нужен.

---

## 10. Итоговая рекомендация

1. **Сначала — `FreezeDSP` как отдельная библиотека** (Classic + Pico), с CLI-рендером и тестами. Это приоритетная функция и главный риск; её нужно проверить звуком до UI.
2. **База — time-domain windowed loop + диффузия.** Ring buffer 8 с, захват `L+X` с preRoll 20 мс, вклеенный raised-cosine/equal-power crossfade, один read head, `L = 1.0–1.5 с`. Диффузия (2–4 allpass + modulated delay) — для «reverb-ish» характера. Spectral-режим — опция, не MVP.
3. **Параллельно — форк `tone3000-plugin`** как standalone-база: он уже даёт NAM A2, аудио-устройства, пресеты, AU/VST3. Встроить Freeze глобальным модулем после tone stack и отдельным экраном.
4. **Если нужен закрытый коммерческий продукт** — свой JUCE-апп на NAM core + iPlug2/коммерческая JUCE-лицензия; это дольше, но снимает AGPL и даёт свой бренд.
5. **Для fidelity** — купить/арендовать Pico Deep Freeze и оригинал, записать re-amp-сравнения. Ключевой приём: после захвата **заглушить струны/вход**, тогда в записи останется только wet (у оригинала dry всегда unity); на нашем плагине — DRY=0. Без этого точность будет «по мотивам», а не «эмуляция».
6. **До коммерции** — FTO по патенту Gamechanger, товарным знакам EHX/Tone3000 и договор с Tone3000 (если онлайн-каталог).
7. **Не гнаться за реверс-инжинирингом DSP56374.** Публичного дампа нет; инструменты (IDA 56k, OpenOCD, dsp56300) существуют, но для продукта это не нужно. Звук воспроизводится моделью «windowed loop + диффузия», а Pico-функциональность (Auto/Layer/Gliss) добавляется поверх.
8. **Pico — моно, без MIDI/стерео/tap tempo.** Если добавляем MIDI/стерео — это наши расширения; их нужно явно отделить в UI/документации от «эмуляции». 
