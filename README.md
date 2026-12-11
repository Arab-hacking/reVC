<p align="center">
  <img src="res/images/logo_1024.png" alt="reVC logo" width="200">
</p>

# reVC — исходники движка GTA: Vice City (ветка Arab-hacking)

**reVC** — полностью обратно скомпилированный (reversed) исходный код
игры *Grand Theft Auto: Vice City*, собранный в самостоятельный
кроссплатформенный проект и адаптированный в этой ветке под ресурсы
клиента **Black Russia (BR)**, поддержку моделей из *GTA: San Andreas*
и подготовку к мультинплееру.

Проект решает задачу **запуска классического движка VC на современных
платформах** (Windows, Linux, macOS, FreeBSD, Android, Nintendo Switch)
с возможностью загружать пользовательские и архивные ресурсы BR, не
переписывая движок вручную: кастомные модели, текстуры, коллизии,
анимации и целые карты подключаются обычными файлами в папке `custom/`.

> Игра требует **собственной копии GTA: Vice City (PC)** — ассеты в
> репозиторий не включены. Лицензия — MIT с условием Proof-of-Usage
> ([LICENSE.md](LICENSE.md)).

---

## Содержание

1. [Обзор проекта](#1-обзор-проекта)
2. [Архитектура и взаимосвязи](#2-архитектура-и-взаимосвязи)
3. [Структура репозитория](#3-структура-репозитория)
4. [Ключевые модули и компоненты](#4-ключевые-модули-и-компоненты)
5. [Установка, настройка и запуск](#5-установка-настройка-и-запуск)

Подробные разборы: [docs/architecture.md](docs/architecture.md) ·
[docs/structure.md](docs/structure.md) ·
[docs/modules.md](docs/modules.md) ·
[docs/build-and-run.md](docs/build-and-run.md)

---

## 1. Обзор проекта

### Название и цель

| | |
|---|---|
| **Название** | reVC («reversed Vice City») |
| **Ветка** | `Arab-hacking/reVC` (форк gtamodding/reVC) |
| **Проблема** | Оригинальный движок VC — 32-битный Windows-закрытый код: не запускается на современных ОС/архитектурах, не умеет HD-ресурсы, моды и ресурсы BR |
| **Решение** | Полностью reversed-исходники на C++11, собираемые в 6+ ОС, с системой пользовательских ресурсов (`custom/`), конвертером форматов BR и заменой скриптового интерпретатора сетевым слоем |

### Что делает эта ветка особенной

- **Мир из архивов BR** — нативные списки уровней VC (`GTA_VC.DAT`,
  `DEFAULT.DAT`, `WATER.DAT`) больше не читаются; IDE/IPL/вода/освещение
  приходят из `custom/` и `.bpc`-пакетов Black Russia.
- **Конвертеры форматов BR** (`.mod→.dff` с TEA-дешифровкой,
  `.cls→.col`, `.btx→TXD`, аудиопаки) — прямо в рантайме,
  `src/extras/custom/br/`.
- **Модели транспорта GTA: SA** загружаются корректно
  (`SA_VEHICLE_MODELS`).
- **Интерпретатор скриптов убран** — ветка готовится к мультиплееру,
  где логика миссий живёт на сервере (`src/control/Script.cpp`).
- **Пулы расширены** под ~27k определений IDE BR (слоты моделей/TXD —
  32768, `NUMPTRNODES` — 300000 и т.д., `src/core/config.h`).

### Технологический стек

| Категория | Технология | Версия / заметки |
|---|---|---|
| Язык | **C++** (и C11) | стандарт **C++11** (`CXX_STANDARD 11`) |
| Рендеринг | **librw** (рекомплемент RenderWare) | vendored в `vendor/librw`; платформы **GL3** (OpenGL ≥ 3.3, GLFW или SDL2), **D3D9**, **NULL** (headless) |
| Окно/ввод | **GLFW** / **SDL2** | GLFW 3.3.x (системный/Homebrew); **SDL2 2.32.8** (vendored, Android) |
| Аудио | **OpenAL** (openal-soft) | по умолчанию (`REVC_AUDIO=OAL`); альтернатива — **Miles Sound System** (`MSS`, только Windows) |
| Декодеры звука | **mpg123** | API 45 / пакет `mpg123/1.26.4` (MP3-радио) |
| Опционально | **Opus** (opusfile 0.12 + ogg/opus-submodules), **libsndfile** 1.0.30 | `REVC_WITH_OPUS`, `REVC_WITH_LIBSNDFILE` |
| Система сборки | **CMake** ≥ 3.14; **premake5**; **Conan 1.x** (CI) | Android: **Gradle 8.11.1** + AGP 8.10.1 + NDK 27.2 |
| Тесты | **CTest** + Google-подобные самописные тесты | 65 исполняемых целей в `tests/` |
| Платформы-цели | Windows (x86/amd64), Linux, macOS (x64/arm64), FreeBSD, Android (armeabi-v7a, arm64-v8a), Nintendo Switch | CI: GitHub Actions (5 воркфлоу) |
| Базы данных / брокеры сообщений | **не используются** | движок — локальный клиент; конфигурация в INI-файлах |
| Локализация | GXT-таблицы (`gamefiles/TEXT/`, 6 языков, вкл. русский) | сборка через `utils/gxt/` |

---

## 2. Архитектура и взаимосвязи

### Общая схема работы

```
Файлы на диске (gta3.img, DATA/*.DAT, custom/, *.bpc)
        │  CFileMgr · CdStream (фоновое чтение IMG) · CustomZip/BpcPipeline
        ▼
Слой загрузки: CStreaming (очередь, приоритеты) + CFileLoader (парсеры
               IDE/IPL/COL/DFF/TXD) + CCustomModels/CCustomWorld (BR)
        ▼
Слой симуляции: CWorld (пулы сущностей) · CPed+задачи · CVehicle ·
               CCarCtrl (трафик) · CTheScripts (обёртка) · Zones/Weather
        ▼
Кадр: Idle() → CGame::Process → DMAudio.Service → ConstructRenderList
      → RenderScene → HUD/2D → меню → SwapBuffers (librw GL3/D3D9)
```

### Слои и их обязанности

| Слой | Папка | Отвечает за |
|---|---|---|
| **Платформа** | `src/skel/` (win, glfw, sdl2, android) | Точка входа, окно, ввод, цикл событий `RsEventHandler` |
| **Ядро** | `src/core/` | Жизненный цикл (`CGame`), мир (`CWorld`), стриминг (`CStreaming`, `CdStream`), файлы (`CFileMgr`, `CFileLoader`), меню, настройки (`re3.cpp` → `reVC.ini`), compile-time конфиг (`config.h`) |
| **Симуляция** | `src/{entities,peds,vehicles,control,weapons,objects,buildings,collision,animation}` | ИИ, физика, трафик, оружие, столкновения, анимации |
| **Презентация** | `src/renderer/`, `src/rw/`, `src/text/` | Список рендеринга, HUD, погода, вода, таймцикл, локализация |
| **Звук** | `src/audio/` | `DMAudio` → OpenAL/MSS-бэкенды, музыка, рефлексии |
| **Расширения ветки** | `src/extras/` | Кастомные ресурсы и BR (`custom/`), Neo-пайплайны, шейдеры, touch-управление |
| **Рендер-библиотека** | `vendor/librw` | Замена RenderWare: DFF/TXD/рендер, платформы GL3/D3D9/NULL |

### Взаимодействие слоёв (Controller → Service → Repository — аналогия)

- **Платформа → Ядро**: только через события (`rsINITIALIZE`,
  `rsIDLE`, `rsCAMERASIZE`…) — `AppEventHandler` в `src/core/main.cpp`.
- **Ядро → Подсистемы**: `CGame::Process()` координирует вызовы
  подсистем в фиксированном порядке (см.
  [docs/architecture.md §3.3](docs/architecture.md)).
- **Подсистемы → Репозиторий данных**: всё чтение идёт через
  `CFileMgr` (файлы) → `CdStream` (IMG) → `CStreaming` (кэш моделей);
  кастомные источники подключаются хуками `CUSTOM_MODELS` в
  `FileLoader`/`Streaming`/`Game`.

### Ключевой поток данных (Data Flow)

1. **Старт**: `main()` → `rsINITIALIZE` → `debug.log` →
   `CGame::InitialiseOnceBeforeRW` → инициализация RW →
   `CGame::Initialise` (монтирование IMG, загрузка IDE/IPL/коллизий BR,
   трафик, анимации, спавн игрока).
2. **Каждый кадр**: `Idle()` → время (`CTimer`) → `CGame::Process`
   (ввод → стриминг → часы/погода → мир → камера) → звук → построение
   списка рендера → сцена → эффекты → HUD → меню.
3. **Запрос модели**: `CStreaming::RequestModel` → либо фоновая
   конвертация кастома (`BackgroundAssetQueue`: `.mod→DFF`, `.btx→TXD`),
   либо чтение секторов IMG → десериализация DFF/TXD → выдача в кэш.
4. **Выход**: `rsTERMINATE` → `CGame::FinalShutdown` → закрытие
   `debug.log`.

Бизнес-логика простым языком: игрок ходит по миру, собранному из
архивов; движок сам догружает нужные модели/текстуры/коллизии по
дальности, ИИ педов и трафика работают на задачах/маршрутах, звук
позиционируется в 3D, а все пользовательские моды подключаются без
перекомпиляции — просто файлами в `custom/`.

---

## 3. Структура репозитория

Полное дерево с пояснениями — [docs/structure.md](docs/structure.md).
Краткая карта:

```
reVC/
├── CMakeLists.txt / conanfile.py / premake5.lua   # три системы сборки
├── README.md, LICENSE.md, CODING_STYLE.md, PROOF_OF_USAGE.md
├── docs/                 # ← документация (этот набор файлов)
│   ├── architecture.md   #    архитектура, слои, потоки данных
│   ├── structure.md      #    подробное дерево репозитория
│   ├── modules.md        #    разбор ключевых модулей
│   └── build-and-run.md  #    установка, env, запуск, тесты
├── src/                  # ★ весь код движка (954 файла, ~333k строк)
│   ├── core/             #    ядро: CGame, CWorld, CStreaming, config.h
│   ├── skel/             #    платформа: win/glfw/sdl2/android
│   ├── peds/             #    пешеходы + tasks/ (176 файлов задач)
│   ├── vehicles/         #    транспорт (Auto/Bike/Boat/Heli/Train…)
│   ├── control/          #    ИИ мира, трафик, PathFind, Script
│   ├── renderer/         #    кадр, HUD, погода, вода, таймцикл
│   ├── audio/            #    DMAudio, OpenAL/MSS, музыка
│   ├── collision/, animation/, modelinfo/, weapons/, objects/,
│   │   buildings/, entities/, rw/, fakerw/, text/, math/
│   └── extras/           #    код ветки: custom/ (BR-ресурсы),
│                         #    custompipes, шейдеры, debug-меню
├── tests/                # ★ отдельный CMake-проект: 65 тестов + CTest
├── gamefiles/            # файлы, накладываемые поверх папки GTA VC
│   ├── TEXT/             #    локализации GXT (6 языков)
│   ├── models/, neo/     #    TXD интерфейса/шрифтов, таблицы Neo
│   ├── custom/           #    каркас папки модов (anim, data/maps, img)
│   └── gamecontrollerdb.txt
├── android/launcher/     # ★ Gradle-проект APK (нативная игра + SDL)
├── vendor/               # зависимости: librw, sdl2, mpg123,
│                         #   openal-soft, milessdk, libsndfile,
│                         #   ogg/opus/opusfile (submodules)
├── cmake/                # Find-модули + android/nx-хелперы
├── brso/                 # реконструированные шейдеры клиента BR
├── tools/                # imgtool.py, check_apk.py, стенды проверки
├── utils/gxt/            # сборка .gxt-локализаций
├── res/, autoconf/, codewarrior/, .github/, .vscode/
```

---

## 4. Ключевые модули и компоненты

Подробный разбор классов и зависимостей —
[docs/modules.md](docs/modules.md). Главное:

### Ядро (`src/core`)

| Модуль | Роль |
|---|---|
| `CGame` (`Game.cpp`) | Жизненный цикл: `Initialise` → `Process` (каждый кадр) → `ShutDown`; порядок загрузки мира |
| `CWorld` | Пулы сущностей (педы 999, ТС 2000, здания 50 000+) и пространственный индекс |
| `CStreaming` | Очередь загрузки моделей/TXD: приоритеты, бюджет памяти, выгрузка дальних |
| `CFileLoader` | Парсеры IDE, IPL, COL, DFF, TXD (текстовые и бинарные форматы игры) |
| `CdStream` | Потоковое чтение IMG-архивов: до 256 архивов, 5 фоновых каналов |
| `config.h` | Compile-time контракт: размеры пулов, фиче-флаги (`CUSTOM_MODELS`, `FIX_BUGS`…) |
| `re3.cpp` | Чтение/запись `reVC.ini`, пресеты графики, привязки клавиш |

### Кастомные ресурсы и BR (`src/extras/custom`)

| Модуль | Роль |
|---|---|
| `CustomModels` | Сканирование `custom/`, монтирование IMG, выдача моделей/текстур «на лету» |
| `CustomWorld` | Установка IDE/IPL/коллизий BR в пулы VC, спавн игрока на карте BR |
| `CustomZip` | Самописный читатель ZIP (deflate) для `common.zip` |
| `BpcPipeline` | Контейнеры `.bpc/.tmb` — пакеты текстур/мешей Black Russia |
| `br/brformats` | `.mod→.dff` (TEA-дешифровка), `.cls→.col` — конвертеры форматов BR |
| `BackgroundAssetQueue` | Фоновые потоки декодирования ассетов |

### Игровые подсистемы

- **Пешеходы** (`src/peds`): `CPed` + дерево задач
  (`peds/tasks`, 176 файлов: `TaskComplexEnterCar`, `TaskSimpleSwim`…),
  интеллект, группы, спавн (`CPopulation`).
- **Транспорт** (`src/vehicles`): `CAutomobile/Bike/Boat/Heli/Plane/
  Train…`, урон, автопилот; трафик — `control/CarCtrl+CarAI+PathFind`.
- **Скрипты** (`control/Script.cpp`): интерпретатор убран — осталась
  обёртка и спавн игрока без `main.scm` (подготовка к мультиплееру).
- **Звук** (`src/audio`): `cDMAudio` → OpenAL/MSS, MP3-радио (mpg123),
  рефлексии/реверб, 43 канала.
- **Рендер** (`src/renderer` + `src/extras`): `CRenderer` (видимость,
  LOD), таймцикл, погода, Neo-пайплайны, GLSL/HLSL-шейдеры.

### Инфраструктура

| Компонент | Что делает |
|---|---|
| `tests/` | 65 тестовых целей: кастом-архивы, BR-контейнеры, мир, SA-транспорт, педы, шейдеры |
| `tools/imgtool.py` | Сборка/просмотр/распаковка IMG v1 |
| `tools/android/check_apk.py` | CI-проверка APK (нативные libs + ассеты) |
| `.github/workflows/` | CI: CMake+Conan (3 ОС), premake+MSBuild ×2, Android, Switch |

---

## 5. Установка, настройка и запуск

> Полная инструкция со всеми опциями —
> [docs/build-and-run.md](docs/build-and-run.md).

### 5.1. Быстрый старт (Linux, GL3+GLFW)

> **Про Docker:** в репозитории нет Dockerfile — проект собирается
> только нативно (CMake/premake/Gradle). Инструкция ниже — для
> локальной установки; при необходимости контейнер можно свернуть
> вокруг неё самостоятельно (образ с зависимостями из §1
> [docs/build-and-run.md](docs/build-and-run.md) + эта команда сборки).

```bash
# 1. Зависимости
sudo apt install build-essential cmake git \
    libgl1-mesa-dev libglfw3-dev libopenal-dev libmpg123-dev \
    libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev

# 2. Исходники (с submodules)
git clone --recurse-submodules https://github.com/Arab-hacking/reVC.git
cd reVC

# 3. Сборка
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
      -DLIBRW_PLATFORM=GL3 -DLIBRW_GL3_GFXLIB=GLFW -DREVC_AUDIO=OAL
cmake --build build --parallel

# 4. Игровые файлы: своя копия GTA VC + файлы проекта поверх неё
cp -r gamefiles/. /path/to/GTA-Vice-City/

# 5. Запуск из папки игры
cd /path/to/GTA-Vice-City
/path/to/reVC/build/reVC
```

Windows: `premake-vs2022.cmd` → `msbuild build\reVC.sln
/p:Platform=win-amd64-librw_gl3_glfw-oal` (или CMake-вариант), затем
скопировать `gamefiles/` в папку игры и запустить `reVC.exe`.

Android: артефакт `revc-release` из воркфлоу `reVC Android`, либо
`cd android/launcher && ./gradlew assembleRelease` (JDK 17, SDK 35,
NDK 27.2); далее — импорт папки игры из меню приложения.

### 5.2. Переменные окружения (`.env`-аналог)

Файлов `.env` в проекте нет — конфигурация задаётся **переменными
окружения** и INI-файлами. Полная таблица:

| Переменная | Назначение | Пример |
|---|---|---|
| `STORAGE_ROOT` | Корень игры (папка с `models/gta3.img`) | `export STORAGE_ROOT=/games/GTA-Vice-City` |
| `REVC_CUSTOM_DIR` | Папка пользовательских ресурсов вместо `custom/` | `export REVC_CUSTOM_DIR=/mnt/mods/mycustom` |
| `REVC_SA_LOG=1` | Включить доп. лог `sa_vehicle.log` (диагностика SA-транспорта) | `export REVC_SA_LOG=1` |
| `SDL_GAMECONTROLLERCONFIG` | Строка маппинга геймпада SDL2 | `03000000…,My Pad,a:b0,…` |
| `SDL_GAMECONTROLLERCONFIG_FILE` | Файл маппингов вместо `gamecontrollerdb.txt` | `export SDL_GAMECONTROLLERCONFIG_FILE=~/pad.db` |
| `HOME` | (macOS) база каталога пользовательских файлов | системная |
| `HOMEBREW_PREFIX` | *сборка*: префикс Homebrew для glfw/openal/mpg123 | `/opt/homebrew` |
| `LIBRW` | *сборка (premake)*: путь к librw вне `vendor/` | `export LIBRW=/opt/librw` |
| `GLSLANG_VALIDATOR` | *тесты*: путь к glslangValidator | `/usr/bin/glslangValidator` |

Ключевые **аргументы запуска**: `--dir <путь>` (аналог `STORAGE_ROOT`),
`-vms` (не менять видео-режим по умолчанию), `-animviewer` (просмотрщик
анимаций, debug-сборки).

Также игра читает/пишет конфигурационные файлы (подробнее —
[docs/build-and-run.md §6](docs/build-and-run.md)):

- **`reVC.ini`** — все настройки (разрешение, звук, графика,
  привязки, Neo-параметры);
- **`gta3.ini`** — два множителя плотности (пешеходы/машины, 0.5–3.0);
- **`debug.log`** — главный лог диагностики (корень игры).

### 5.3. Миграции

СУБД и систем миграций в проекте **нет** (движок работает с
файловыми ассетами). «Миграция» данных — это обновление файлов в папке
игры: положить свежие `gamefiles/` поверх старых и при необходимости
переложить содержимое `custom/` (правила совместимости —
[docs/build-and-run.md §6.3](docs/build-and-run.md)).

### 5.4. Тесты

```bash
# сборка и прогон всех 65 тестов
cmake -S tests -B build-tests
cmake --build build-tests --parallel
ctest --test-dir build-tests --output-on-failure

# дополнительные проверки
python3 tests/GL3ShaderTests.py                                  # шейдеры
cd tools/custom-folder-verification && ./build.sh                # custom-стенд
python3 tools/sa-vehicle-verification/check_includes.py          # полнота include
```

---

## Лицензия

MIT с дополнительным условием Proof-of-Usage для автоматизированных
систем — см. [LICENSE.md](LICENSE.md) и [PROOF_OF_USAGE.md](PROOF_OF_USAGE.md).
Стиль кода — [CODING_STYLE.md](CODING_STYLE.md).
