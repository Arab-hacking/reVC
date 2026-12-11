# Установка, настройка и запуск reVC

Пошаговое руководство: сборка из исходников, переменные окружения,
конфигурация, запуск и тесты.

> **Важно:** в репозитории **нет Dockerfile** и docker-compose — проект
> собирается только «нативно» (CMake, premake или Gradle). Инструкции ниже
> — для локальной установки.

---

## 1. Требования

### 1.1. Общее

| Компонент | Минимум / версия |
|---|---|
| ОС для сборки | Windows, Linux, macOS, FreeBSD (см. §5 для Android/Switch) |
| Компилятор | C++11: GCC ≥ 7, Clang ≥ 6, MSVC (VS 2019/2022), AppleClang |
| CMake | ≥ 3.14 |
| Git | нужен для submodules и версии (`GIT_SHA1`) |
| **Игровые файлы GTA: Vice City** | своя легальная копия PC-версии — **обязательно** для запуска |

### 1.2. Зависимости рендера и окна (Linux, GL3+GLFW — вариант по умолчанию)

```bash
# Debian/Ubuntu
sudo apt install build-essential cmake git \
    libgl1-mesa-dev libglu1-mesa-dev \
    libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev \
    libglfw3-dev libopenal-dev libmpg123-dev pkg-config

# Fedora
sudo dnf install gcc-c++ cmake git mesa-libGL-devel libX11-devel \
    glfw-devel openal-soft-devel mpg123-devel pkgconf-pkg-config

# Arch
sudo pacman -S --needed base-devel cmake git mesa glu xorg-xrandr \
    xorg-xinerama xorg-xcursor xorg-xi glfw openal mpg123 pkgconf
```

Для варианта **GL3+SDL2** вместо GLFW поставьте `libsdl2-dev`.
Для аудио **MSS** (только Windows) нужны DLL из оригинальной игры.

### 1.3. macOS (Homebrew)

```bash
brew install cmake glfw openal-soft mpg123
# для варианта SDL2: brew install sdl2
```

CMake сам находит Homebrew-префиксы (`/opt/homebrew`, `/usr/local`).

### 1.4. Conan (опционально, вариант CI)

CI-воркфлоу `build-cmake-conan.yml` использует **Conan 1.x**:

```bash
python -m pip install "conan<2"
conan config init
```

---

## 2. Получение исходников

```bash
git clone --recurse-submodules https://github.com/Arab-hacking/reVC.git
cd reVC
# если клонировали без submodules:
git submodule update --init --recursive
```

Подмодули (`vendor/ogg`, `vendor/opus`, `vendor/opusfile`) нужны только
для сборки с `REVC_WITH_OPUS=ON`; без Opus пустые каталоги не мешают.

---

## 3. Сборка (Linux / macOS / Windows)

### 3.1. Вариант A: CMake (рекомендуемый, кроссплатформенный)

```bash
cmake -S . -B build \
      -DCMAKE_BUILD_TYPE=Release \
      -DLIBRW_PLATFORM=GL3 \
      -DLIBRW_GL3_GFXLIB=GLFW \
      -DREVC_AUDIO=OAL

cmake --build build --parallel $(nproc)
```

Ключевые переменные CMake:

| Переменная | Значения по умолчанию | Назначение |
|---|---|---|
| `CMAKE_BUILD_TYPE` | `Release` | `Debug` / `Release` / `RelWithDebInfo` |
| `LIBRW_PLATFORM` | `GL3` | `GL3`, `D3D9` (Windows), `NULL` (headless) |
| `LIBRW_GL3_GFXLIB` | `GLFW` | `GLFW` или `SDL2` (только для GL3) |
| `REVC_AUDIO` | `OAL` | `OAL` (OpenAL) или `MSS` (Windows) |
| `REVC_VENDORED_LIBRW` | `ON` | `OFF` — искать librw через `find_package` |
| `REVC_WITH_OPUS` | `OFF` | поддержка Opus (нужны submodules ogg/opus/opusfile) |
| `REVC_WITH_LIBSNDFILE` | `OFF` | декодирование WAV через libsndfile |
| `REVC_INSTALL` | `OFF` | включить `install()` + CPack-пакет |
| `REVC_WITH_SANITIZERS` | `OFF` | UBSan (более читаемые краши) |
| `REVC_WITH_ASAN` | `OFF` | AddressSanitizer |
| `REVC_DISABLE_WARNINGS` | `ON` | подавить предупреждения компилятора |

Примеры:

```bash
# Windows + D3D9 + OpenAL
cmake -S . -B build -DLIBRW_PLATFORM=D3D9 -DREVC_AUDIO=OAL

# Головная сборка без графики (для отладки)
cmake -S . -B build -DLIBRW_PLATFORM=NULL
```

### 3.2. Вариант B: premake5 (используется в CI для Windows)

Windows (из корня репозитория):

```bat
premake-vs2022.cmd        :: premake5 vs2022 --with-librw
msbuild build\reVC.sln /m /p:Configuration=Release ^
        /p:Platform=win-amd64-librw_gl3_glfw-oal
```

Linux:

```bash
./premake5Linux --with-librw gmake2
cd build
make config=release_linux-amd64-librw_gl3_glfw-oal -j$(nproc)
```

Доступные платформы собираются из `premake5.lua`:
`win-x86/win-amd64` (`librw_d3d9`, `librw_gl3_glfw`, `RW34_d3d8`,
аудио `oal`/`mss`), `linux-*`, `bsd-*`, `macosx-*`.
Опции: `--with-librw`, `--with-asan`, `--with-opus`, `--with-lto`,
`--no-git-hash`, `--glfwdir64=<путь>`.

### 3.3. Вариант C: Conan + CMake (как в CI)

```bash
conan export vendor/librw librw/master@          # экспорт локального librw
conan install . reVC/master@ -if build \
      -o reVC:audio=openal \
      -o librw:platform=gl3 -o librw:gl3_gfxlib=glfw \
      --build missing -s reVC:build_type=RelWithDebInfo
conan build . -if build -bf build -pf package
```

### 3.4. Сборка тестов (отдельный проект)

```bash
cmake -S tests -B build-tests
cmake --build build-tests --parallel
ctest --test-dir build-tests --output-on-failure
```

Часть тестов поднимает `vendor/librw` в режиме `NULL` автоматически;
`gl3_shader_tests` требует Python 3, а для полной проверки шейдеров —
`glslangValidator` (переменная `GLSLANG_VALIDATOR`).

---

## 4. Переменные окружения (runtime)

Полный список переменных, которые читает игра и инструменты:

| Переменная | Где читается | Назначение | Пример |
|---|---|---|---|
| `STORAGE_ROOT` | `FileMgr.cpp`, `CdStream_posix.cpp`, `sdl2.cpp`, `AndroidMain.cpp` | **Корень игры** (каталог с `models/gta3.img` и `custom/`). На Android устанавливается лаунчером; на десктопе можно задать вручную или через аргумент `--dir <путь>` | `export STORAGE_ROOT=/games/GTA-Vice-City` |
| `REVC_CUSTOM_DIR` | `CustomModels.cpp` | Переопределяет папку пользовательских ресурсов (вместо `custom` относительно корня игры). Путь IMG-архива внутри ≤ 63 байт | `export REVC_CUSTOM_DIR=/mnt/mods/mycustom` |
| `REVC_SA_LOG` | `SavehDiag.h` | Если задана (непустая) — открывается доп. лог `sa_vehicle.log` для диагностики SA-транспорта | `export REVC_SA_LOG=1` |
| `SDL_GAMECONTROLLERCONFIG` | `glfw.cpp` | Строка маппинга геймпада SDL2 (формат SDL) | `03000000…,My Pad,a:b0,…` |
| `SDL_GAMECONTROLLERCONFIG_FILE` | `sdl2.cpp` | Путь к файлу маппингов вместо `gamecontrollerdb.txt` | `export SDL_GAMECONTROLLERCONFIG_FILE=~/pad.db` |
| `HOME` | `crossplatform.cpp` | На macOS — база для каталога пользовательских файлов (`~/Library/Application Support/…`) | задаётся системой |
| `HOMEBREW_PREFIX` | `CMakeLists.txt`, `premake5.lua` | **Только сборка**: префикс Homebrew для поиска openal/mpg123/glfw | `/opt/homebrew` |
| `LIBRW` | `premake5.lua` | **Только сборка**: путь к librw, если не используется `--with-librw` | `export LIBRW=/opt/librw` |
| `CONAN_SYSREQUIRES_MODE` | CI `build-cmake-conan.yml` | **Только CI/Conan**: разрешение установки системных пакетов Conan | `enabled` |
| `GLSLANG_VALIDATOR` | `tests/GL3ShaderTests.py` | **Только тесты**: путь к glslangValidator/glslang | `/usr/bin/glslangValidator` |

Лог-файл `debug.log` создаётся в корне игры (на Android — в
`STORAGE_ROOT`, на macOS — в папке пользовательских файлов) и содержит
хронологию старта, стриминга, custom-ассетов и крашей.

### Аргументы командной строки

| Аргумент | Эффект |
|---|---|
| `--dir <путь>` | задаёт `STORAGE_ROOT` (используется Android-лаунчером) |
| `-vms` | не использовать видео-режим по умолчанию |
| `-animviewer` | запуск в режиме просмотрщика анимаций (только debug-сборки) |

---

## 5. Подготовка игровых файлов и запуск

### 5.1. Десктоп (Windows / Linux / macOS)

1. Возьмите **полную папку оригинальной GTA: Vice City (PC)**.
   В её корне обязательно должен быть `models/gta3.img` — по нему игра
   определяет корень игры.
2. Скопируйте в эту папку **содержимое `gamefiles/`** из репозитория
   (локализации, интерфейс, `gamecontrollerdb.txt`, каркас `custom/`):
   ```bash
   cp -r gamefiles/. /games/GTA-Vice-City/
   ```
3. Запустите бинарь из этой папки (или задайте `STORAGE_ROOT`):
   ```bash
   cd /games/GTA-Vice-City
   /path/to/reVC            # Linux/macOS
   reVC.exe                 # Windows
   ```

Сборка с `REVC_INSTALL=ON` + `cmake --install` раскладывает файлы сама
(`install(DIRECTORY gamefiles/ …)` + бинарь).

### 5.2. Android (APK)

Способ 1 — CI-артефакт:
1. Откройте вкладку Actions → `reVC Android` → успешный запуск вашей
   ветки/PR.
2. Скачайте артефакт `revc-release` (внутри `app-release.apk`).
3. Установите APK (Android 7.0+, потребуется разрешение на установку).

Способ 2 — сборка из исходников:

```bash
cd android/launcher
# нужно: JDK 17, SDK 35, NDK 27.2.12479018, CMake 3.22.1
./gradlew assembleDebug      # или assembleRelease
# APK: app/build/outputs/apk/<variant>/app-<variant>.apk
```

Подготовка на телефоне:
1. Откройте reVC → «Выбрать и импортировать папку игры» → укажите папку
   PC-версии VC (в корне: `models/gta3.img` и остальные папки).
2. Импорт идёт в закрытую папку приложения
   (`/sdcard/Android/data/com.revc.game/files/`); файлы `gamefiles/`
   копируются автоматически.
3. Нажмите «Запустить игру».

### 5.3. Nintendo Switch (опционально)

CI-воркфлоу `build-switch.yml` (контейнер `devkitpro/devkita64`):

```bash
/opt/devkitpro/portlibs/switch/bin/aarch64-none-elf-cmake -S. -Bbuild \
    -DREVC_AUDIO=OAL -DLIBRW_PLATFORM=GL3 -DLIBRW_GL3_GFXLIB=GLFW \
    -DREVC_WITH_OPUS=False -DREVC_VENDORED_LIBRW=True -DREVC_INSTALL=True
cmake --build build --parallel        # результат: reVC.nro
```

---

## 6. Конфигурация игры

### 6.1. `reVC.ini` (создаётся автоматически, корень игры / userfiles)

Секции и типичные ключи (полный набор формируется в `src/core/re3.cpp`):

| Секция | Ключи (примеры) |
|---|---|
| `General` | `Language`, `SkinFile`, `DrawVersionText`, `NoMovies` (+ `GamePath` на macOS) |
| `VideoMode` | `Width`, `Height`, `Depth`, `Subsystem` |
| `Graphics` | `AspectRatio`, `FrameLimiter`, `VSync`, `Trails`, `Quality`, `ShadowQuality`, `ReflectionQuality`, `WaterQuality`, `ParticleQuality`, `ColourFilter`, `VehiclePipeline`, `NeoRimLight`, `NeoLightMaps`, `NeoRoadGloss`, `MaxFPS` |
| `Display` | `Brightness`, `DrawDistance`, `LightDistance`, `Subtitles`, `ShowHud`, `RadarMode`, `ShowLegends` |
| `Audio` | `SfxVolume`, `MusicVolume`, `MP3BoostVolume`, `Radio`, `SpeakerType`, `Provider`, `DynamicAcoustics` |
| `Controller` | `Method`, `HeadBob1stPerson`, `HorizantalMouseSens`, `InvertMouseVertically`, `DisableMouseSteering`, `Vibration`, `JoystickName`, `PadButtonsInited` |
| `Bindings` | по строке на действие (клавиши/мышь/пад через запятую) |
| `Rendering` | `NewRenderer`, `GL3Atmosphere`, `BackfaceCulling`, `AlphaTestEmu`, `ScreenDroplets`, `CustomSkyMode`, `MatFXEnv*` |
| `Draw` | `ProperScaling`, `FixRadar`, `FixSprites` |
| `CustomPipesValues` | `PostFXIntensity`, `NeoVehicleShininess`, `PaintClearcoat`, `PaintMetallic`, `EnvReflectionMult`, `RimlightMult`, `LightmapMult`, `GlossMult` |

Меню игры сохраняет эти значения само (меню «Options/Display/Audio»).

### 6.2. `gta3.ini` (корень игры, необязательный)

Две строки-множителя (диапазон 0.5–3.0), читает `CIniFile`:

```ini
1.0     ; множитель плотности пешеходов (PedNumberMultiplier)
1.0     ; множитель плотности машин (CarNumberMultiplier)
```

### 6.3. Пользовательские ресурсы (`custom/`)

Структура (подкорни `STORAGE_ROOT`/`REVC_CUSTOM_DIR`):

```
custom/
├── anim/*.ifp              # банки анимаций ANP2/ANP3 (SA/BR)
├── img/*.img + *.dir       # пары IMG v1: DFF, TXD, COL, CLS
├── data/maps/**/*.ide      # определения объектов мира
├── data/maps/**/*.ipl      # расстановка объектов
├── data/maps/active_ipl.txt# необязательный белый список IPL
├── data/timecyc.json       # необязательное освещение (приоритет над ZIP)
└── common.zip              # необязательный архив: data/maps/…,
                            #   data/config.dat, data/timecyc.json,
                            #   data/water.dat, data/carcols.dat…
```

Правила (кратко, полные — в `CustomModels.cpp` / `CustomWorld.cpp`):

- Подпапки внутри папок ассетов (`anim/`, `img/`, `data/maps/`)
  ищутся **до 8 уровней вложенности**.
- Монтируются только **IMG v1** с внешним `.dir` (SA IMG v2 — нет);
  путь архива ≤ 63 байт, суммарно ≤ 256 IMG-слотов. DFF-имена в `.dir`
  должны совпадать с именами моделей из IDE.
- Одноимённый `model.txd` ищется среди **всех** смонтированных
  `custom/img/`, даже если `model.dff` лежит в другом архиве; если
  совпадения нет — остаётся TXD из нативной IDE.
- COL/CLS индексируются по **внутреннему имени модели** (можно держать
  в отдельном collision-only архиве вида `br_collision.img`+`.dir`);
  loose-папка `custom/collision/` не читается.
- Loose-файлы перекрывают записи ZIP того же пути.
- `active_ipl.txt` (по одному пути на строку, от `custom/`) важнее
  `data/config.dat` внутри `common.zip`; без обоих читаются все IPL.
  IDE не фильтруются никогда.
- Читается **только** `custom/common.zip` (маппинг, `config.dat`,
  `timecyc.json`, `water.dat`, `carcols.dat` и т.п. по whitelist);
  прочие `custom/*.zip`, `zip/*.zip`, `gamefiles/img/`,
  `gamefiles/zip/`, `custom/collision/`, loose `.mod/.btx/.ani` —
  **не читаются**; `.btx` отражений/светокарт в ZIP тоже отключены.
- Контейнеры BR (`.bpc`, `common.bpc`, `data/texdb.dat`) ищутся и в
  корне игры, и в `custom/`.
- Всё сканирование и отклонения пишутся в `debug.log`.

---

## 7. Запуск и диагностика

```bash
cd /games/GTA-Vice-City
STORAGE_ROOT=. /path/to/reVC 2>&1 | tee -a debug.log
```

Что смотреть при проблемах:

1. **`debug.log`** в корне игры — первый источник: корень найден?
   IMG смонтированы? custom-ассеты приняты/отклонены (и почему)?
2. Нет `models/gta3.img` → «корень игры» не определён (macOS вообще
   завершится), игра не стартует.
3. Вылет на Android → приложите `debug.log` + `adb logcat` вокруг
   момента вылета.
4. Версия сборки — в логе при старте (`Git revision: …`, если сборка
   с `USE_OUR_VERSIONING`).

---

## 8. Тесты и статика

```bash
# 1. Модульные тесты (65 целей)
cmake -S tests -B build-tests && cmake --build build-tests -j
ctest --test-dir build-tests --output-on-failure

# 2. Проверка шейдеров (паритет .vert/.frag ↔ .inc, нужен Python 3)
python3 tests/GL3ShaderTests.py

# 3. Стенд custom-архивов (без игры)
cd tools/custom-folder-verification
./build.sh
./test_custom archive.zip [reference.dff]

# 4. Полнота #include-ов
python3 tools/sa-vehicle-verification/check_includes.py

# 5. Сборка локализаций (Windows-утилита gxt.exe)
cd utils/gxt && build.bat      # → gamefiles/TEXT/*.gxt
```

CI (`.github/workflows/`) прогоняет сборки на push/PR:
`build-cmake-conan` (Win/Ubuntu/macOS), `reVC_msvc_x86`,
`reVC_msvc_amd64`, `build-android` (+ `check_apk.py`),
`build-switch`.

---

## 9. Чек-лист быстрого старта

```bash
git clone --recurse-submodules <repo> && cd reVC
sudo apt install build-essential cmake libgl1-mesa-dev libglfw3-dev \
                 libopenal-dev libmpg123-dev libx11-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
cp -r gamefiles/. /path/to/GTA-Vice-City/
cd /path/to/GTA-Vice-City && /path/to/reVC/build/reVC
# тесты:
cmake -S tests -B bt && cmake --build bt -j && ctest --test-dir bt
```

---

## Связанные документы

- [architecture.md](architecture.md) — как всё устроено
- [modules.md](modules.md) — ключевые модули
- [structure.md](structure.md) — дерево репозитория
