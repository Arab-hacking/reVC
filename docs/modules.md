# Ключевые модули и компоненты reVC

Детальный разбор основных классов, их зависимостей и того, как они
взаимодействуют. Соответствие слоям см. в [architecture.md](architecture.md).

---

## 1. Зависимости между модулями (обзор)

```
skel (платформа)
  └── вызывает core/main.cpp::AppEventHandler / Idle
core (CGame, CWorld, CStreaming, CFileLoader, CFileMgr, CdStream)
  ├── зависит от: rw (обёртки RW), modelinfo (реестр моделей), math
  ├── координирует: entities, buildings, objects, peds, vehicles,
  │                 control, weapons, collision, animation, renderer,
  │                 audio, text
  └── extras/custom подключается хуками в FileLoader/Streaming/Game
peds ──► entities, collision, animation, vehicles (садится в авто),
         control (PathFind), modelinfo
vehicles ──► entities, collision, animation (анимации частей ТС),
             control (AutoPilot/CarAI), weapons (стрельба из авто)
control ──► peds, vehicles, weapons, core (Zones, Script-обёртка)
renderer ──► rw, modelinfo, collision (видимость), core (Camera, Timecycle)
audio ──► rw (3D-звук через позиции), core (Entities как слушатели)
extras/custom ──► core (Streaming, FileLoader, ModelInfo, World),
                 collision (COL/CLS), animation (IFP/ANP)
vendor/librw ── ничего не знает об игре; только рендер и файловые форматы
```

Зависимости в основном «сверху вниз»: платформа не знает об игре, игра
знает о librw через тонкие обёртки (`src/rw`, `src/fakerw`).

---

## 2. Ядро (`src/core`)

### CGame (`Game.h/cpp`)
Менеджер жизненного цикла. Важные методы:

- `InitialiseOnceBeforeRW()` — ранняя инициализация: `CFileMgr`
  (корень игры), TXD-пул, шрифты, HUD, звук (`DMAudio.Initialise`),
  таймцикл, `CIniFile` (густота трафика).
- `Initialise()` — полная загрузка мира (см. architecture.md, §3.1).
- `Process()` — ежекадровая логика (вызывается из `Idle`).
- `ShutDown()` / `FinalShutdown()` — корректное освобождение.
- `InitialiseWhenRestarting()` — рестарт «New Game» без перезапуска
  процесса (пересоздание мира, сброс BR-маппинга `CCustomWorld`).

Зависимости: почти все игровые подсистемы, т.к. это верхний оркестратор.

### CWorld (`World.h/cpp`)
Владелец игрового мира:

- Пулы сущностей через `CPools` (`Pools.cpp`): `NUMPEDS=999`,
  `NUMVEHICLES=2000`, `NUMBUILDINGS=50000+` (растёт под BR-IPL),
  `NUMOBJECTS=999`… (все размеры — `config.h`).
- Пространственный индекс по секторам (`WorldSectorMath.h`) — для
  видимости и «что рядом».
- `Add`/`Remove` entity, `Process` (вызов `CPed::Process` и т.д.),
  поиск земли (`FindGroundZForCoord`), сканеры.

### CStreaming (`Streaming.h/cpp`)
Сервис асинхронной загрузки ассетов:

- `ms_aInfoForModel[MODELINFOSIZE]` — по одной записи на каждый слот
  модели/TXD/анимации (32768 слотов).
- Очередь запросов с приоритетами (`RequestModel(id, flags)`),
  `LoadAllRequestedModels` — отработка с бюджетом кадра.
- Работа с IMG: `LoadCdDirectory` индексирует `.dir` каждой смонтированной
  картинки; `LoadInitialVehicles/Peds` — стартовая префетч-стратегия.
- Хуки `CUSTOM_MODELS`: приоритет кастомных моделей (`CanServe`),
  пере-биндинг TXD↔модель из авто-монтируемых IMG.

### CFileLoader (`FileLoader.cpp`, ~2500 строк)
Парсеры форматов:

| Метод | Формат |
|---|---|
| `LoadObjectTypes` | IDE (таблицы определений объектов: simple/clump/vehicle/ped/weapon/2deffect) |
| `LoadScene` / `LoadObjectInstance` | IPL (расстановка объектов, CARGEN, генераторы) |
| `LoadCollisionFile` | COL/CLS коллизии |
| `LoadTexDictionary` | TXD |
| `LoadClumpFile` / `LoadAtomicFile` | DFF |
| `LoadSAVehicleColModel` | коллизия внутри SA-DFF (`SA_VEHICLE_MODELS`) |
| `InitialiseWorld` | ручная сборка порядка загрузки мира (вместо level DAT) |

### CFileMgr (`FileMgr.cpp`)
Файловый слой поверх stdio:

- `ms_rootDirName` — корень игры: Android ← `STORAGE_ROOT`,
  macOS ← поиск `models/gta3.img` рядом с бинарём/в `reVC.ini`,
  остальные платформы ← текущий каталог.
- `SetDir/OpenFile/LoadFile` — как в оригинале (пути с `\`),
  `fcaseopen`/`casepath` — терпимость к регистру на Linux/macOS.
- `SetDirMyDocuments` → `userfiles/` (сохранения).

### CdStream (`CdStream_posix.cpp` / `CdStream_win.cpp`)
Потоковый доступ к IMG:

- До 256 архивов (`MAX_CDIMAGES`), до 5 одновременных чтений
  (`MAX_CDCHANNELS`), каждый канал — отдельный поток + семафоры.
- `CdStreamAddImage(path)` — монтирование; `CdStreamRead` — чтение
  секторов по 2048 байт по смещению из `.dir`.
- Позиция модели в IMG кодируется одним `uint32`
  (`(индекс_картинки << 24) | смещение`).

### re3.cpp — конфигурация и фронтенд-интеграция
- Чтение/запись `reVC.ini` (mINI): секции `General`, `VideoMode`,
  `Graphics`, `Display`, `Audio`, `Controller`, `Bindings`, `Rendering`,
  `Draw`, `CustomPipesValues`.
- Пресеты качества (`ApplyGraphicsQualityPreset`), привязки клавиш,
  определение joystick-имени.
- Хуки: `LoadINISettings/SaveINISettings` вызываются из меню.

### config.h — compile-time контракт
527 строк `enum Config` и `#define`:

- Размеры пулов и лимиты (все числа из §2 выше).
- Выбор платформы: `GTA_PC`, `GTA_MOBILE`, `VANILLA_DEFINES` (сборка
  «как оригинал», только win-x86).
- Фиче-флаги: `FIX_BUGS`, `CUSTOM_MODELS`, `SA_VEHICLE_MODELS`,
  `NEW_RENDERER`, `EXTENDED_PIPELINES`, `DEBUGMENU`, `LOAD_INI_SETTINGS`,
  `MULTITHREADED_AUDIO`…

---

## 3. Пользовательские ресурсы и BR (`src/extras/custom`)

### CustomModels — центр всей системы кастомов
Единый вход для: `custom/img/*.img`, `custom/anim/*.ifp`,
`custom/data/maps/**/*.{ide,ipl}`, `custom/common.zip`, `.bpc`-архивы
(пакеты BR), файлы из корня игры (`common.bpc`, `data/texdb.dat`).

Ключевые статические методы:

- `Initialise()` — однократное сканирование всех источников; строит
  каталоги: `customMods` (.mod), `customDff`, `customBtx`, `customTxdFiles`,
  `customAnims`, `customIdeFiles`, `customIplFiles`, `commonZipDataFiles`.
- `MountImages()` — валидация и монтирование IMG-пар из `custom/img`
  (только IMG v1 + внешний `.dir`; IMG v2 отклоняется с записью в
  `debug.log`).
- `CanServe(id)` / путь выдачи модели через `BackgroundAssetQueue` —
  конвертация `.mod→DFF` и `.btx→TXD` в фоновом потоке.
- `ReadCommonDataFile(path)` — доступ к whitelist-файлам из
  `common.zip` (`data/water.dat`, `data/carcols.dat`, `data/pedstats.dat`…).

Зависимости: `CustomZip` (чтение ZIP), `br/brformats` (дешифровка),
`BpcPipeline` (текстурные пакеты), `CStreaming`/`CModelInfo` (установка).

### CustomWorld — мир BR в пулах VC
- `LoadIde()` — парсит BR-IDE, назначает слоты начиная с
  `FIRST_BR_SLOT=4900`, переиспользует штатные слоты с тем же именем,
  откатывается на нативные модели, если DFF нет.
- `LoadIpl()` — расставляет `CBuilding`-инстансы, линкует LOD, считает
  статистику в `debug.log`.
- `LoadCollisions()` — `.cls`/`.col` из архивов в `CColStore`.
- `ResolveSpawnPosition/ResolveRestartPosition` — точки спавна на
  карте BR (с проверкой земли/воды, ленмарки вроде «Arzamas Station»).

### br/ — конвертеры форматов Black Russia
- `brformats.h`: `.mod` — TEA-подобный шифр (магия `0xAB921033`,
  ключи из `libblackrussia-client.so`), дешифровка → нормализация
  RW-потока к SA DFF 3.6.0.3; `.cls` (CLST) → COL3; `.ani`-shim → IFP.
- `braudio.h`: `PakFiles.dat` (52-байтовые записи), `*.bpcmeta`
  (семплы `Bank_XXX/sound_XXX.mp3` внутри `.bpc`), `BanksNum.dat`.
- `brtex.h`: текстурные контейнеры (BTX/BTXL → TXD).
- `third_party/`: `astc_decomp` (ASTC→RGBA), `stb_dxt` (DXT-блоки).

### BpcPipeline — пакеты BR
Читает `common.bpc`, `mesh/*.bpc`, `textures/*.astc.bpc` по манифесту
`data/texdb.dat` / `data/config.dat` (CDIMAGE-записи). Список текстур
определяется по компаньону `.tmb`; поддержка форматов ASTC/DXT
определяется по возможностям GPU (GL3 caps).

### Прочее в custom/
- `CustomTimecycle` — `data/timecyc.json`/`colorcycle.dat` из архивов
  (освещение, цвета неба при `GL3Atmosphere`).
- `CustomSky`, `CustomZones` — небо BR, «зоны архива» (закрепление
  погоды/часов внутри зоны).
- `CommonWater.h` — вода формата SA «processed quads» вместо VC.
- `MobileTouchControls/Math` — сенсорный HUD, статусы кнопок.

---

## 4. Игровые подсистемы (кратко, с зависимостями)

### Пешеходы (`src/peds`)
- **`CPed`** (наследует `CPhysical`) — состояние, здоровье, оружие,
  сидение в ТС. Наследники: `CCivilianPed`, `CCopPed`, `CEmergencyPed`,
  `CPlayerPed`.
- **`CPedIntelligence`** — держит `CTaskManager`, `CEventManager`,
  `CDecisionMaker`. Задачи (`peds/tasks`, 176 файлов) — дерево
  `CTaskComplex*` (например, `TaskComplexEnterCar`) поверх
  `CTaskSimple*` (`TaskSimpleSwim`, `TaskSimpleClimb`).
- **`CPopulation`** (`Population.cpp`) — спавн/деспавн, лимиты
  (`MaxNumberOfPedsInUse` × множитель из `gta3.ini`).
- **`PedGroup/Intelligence`** — группы, `Gangs` — банды.
- Зависимости: `collision` (геометрия прохода), `animation` (анимации),
  `vehicles` (посадка), `modelinfo` (модели/скелеты SA).

### Транспорт (`src/vehicles`)
- **`CVehicle`** — база; **`CAutomobile`** (машина: подвеска, двери,
  `CDamageManager`, колёса), `CBike`, `CBoat`, `CHeli`, `CPlane`,
  `CTrain`, `CTrailer`…
- **`CarCtrl/CarAI/AutoPilot`** (`src/control`) — трафик: выбор пути
  (`PathFind`), объезды, парковка.
- **`CVehicleModelInfo`** — цвета (`carcols.dat`), апгрейды
  (`carmods.dat`), колёса, номера (`CustomCarPlateMgr`).
- Зависимости: `weapons` (торпеды/пули), `audio` (звук мотора через
  `AudioEntity`).

### Скрипты (`src/control/Script.cpp`)
Интерпретатор opcode **удалён** (подготовка к мультиплееру). Осталось:

- `CTheScripts::SpawnInitialPlayer()` — создание игрока без `main.scm`:
  выбор SA-модели актёра (`LookUpPlayerModel`), спавн на позиции из
  `CCustomWorld::ResolveSpawnPosition` (или Ocean Beach).
- `CRunningScript::ProcessOneCommand()` — только «погодные» команды
  для будущего мультиплеерного слоя; прочие opcode → ошибка в лог и
  остановка потока.
- `IsPlayerOnAMission()` всегда `false`, чистка миссий — заглушка.

### Оружие (`src/weapons`)
`CWeapon` (состояние, боезапас), `CWeaponInfo` (таблицы из
`weapon.dat`), `CBulletInfo/CShotInfo` (трассеры), `CExplosion`,
`CProjectileInfo` (гранаты, ракеты).

### Столкновения (`src/collision`)
- `CColModel` (бокс/сфера/треугольники), `CColStore` — 31 слот
  динамических коллизий (постраничная подгрузка по позиции).
- `CCollision` — intersection-тесты (линия↔мир, сфера↔мир).
- `VuCollision` — оптимизированные ядра (PS2 VU0, ассемблер).

### Анимация (`src/animation`)
- `CAnimManager` — банки (блоки анимаций), ассоциации, именованные
  группы; чтение `.ifp`, ANP2/ANP3 (SA/BR) через `AnimFileHeader.h`.
- `AnimBlend*` — блендинг кадров на каждый кадр, `RpAnimBlend` —
  привязка к `RpClump`.

---

## 5. Рендеринг (`src/renderer` + `src/extras`)

- **`CRenderer`** — построение списка рендера: видимость (секторы +
  окклюдеры `Occlusion`), LOD-цепочки, `ConstructRenderList` →
  `PreRender` → `RenderScene`.
- **`CTimecycle`** — почасовые данные погоды (`TIMECYC.DAT` + опционально
  `timecyc.json` из архивов): цвета неба, туман, far clip.
- **`CWeather`, `CClouds`, `CWaterLevel`, `CShadows`, `CCoronas`,
  `CParticle/ParticleMgr`, `CMBlur/CPostFX`** — атмосферные подсистемы.
- **`CHud`, `CFont`, `CSprite2d`** — 2D-слой.
- **Пайплайны** (`src/extras/custompipes*.cpp`): Neo-материалы
  (`neo.txd`, tweaking-таблицы), экранные эффекты; шейдеры лежат в
  `src/extras/shaders/` (GLSL + HLSL, `.inc` генерируются скриптами).
- **Бэкенды librw**: `GL3` (OpenGL ≥3.3, GLFW или SDL2), `D3D9`,
  `NULL` (головной, для тестов). Выбор — `LIBRW_PLATFORM` в CMake.

---

## 6. Аудио (`src/audio`)

- **`cDMAudio`** (`DMAudio.h/cpp`) — фасад для всей игры: entity-хэндлы,
  one-shot, громкости, музыкальные режимы.
- **`AudioLogic`** — 3D-логика: рефлексии (`AUDIO_REFLECTIONS`),
  реверб (`AUDIO_REVERB`), приоритеты каналов (`MORE_AUDIO_CHANNELS` —
  43 канала вместо 28).
- **`MusicManager`** — радиостанции, MP3-потоки (`AUDIO_OAL_USE_MPG123`),
  опционально Opus (`AUDIO_OPUS`).
- **Бэкенды**: `sampman_oal.cpp` (OpenAL + `audio/oal/*` — источники,
  потоки, EAX-заглушки `audio/eax/*`), `sampman_miles.cpp` (MSS,
  только Windows), `sampman_null.cpp`.
- Мультипоточность стриминга: `MULTITHREADED_AUDIO`.

---

## 7. Тесты (`tests/`)

Отдельный CMake-проект (не входит в корневую сборку):

| Группа тестов | Примеры |
|---|---|
| Кастомные архивы | `custom_archive_integration_tests`, `custom_img_collision_tests`, `custom_ifp_tests`, `common_zip_ped_anim_tests` |
| BR-контейнеры | `bpc_pipeline_tests`, `desktop_bpc_textures_tests`, `android_bpc_archive_integration_tests`, `graphics_btx_tests` |
| Мир/карта | `custom_world_format_tests`, `custom_world_ipl_placement_tests`, `custom_world_rotation_tests`, `world_sector_math_tests`, `world_recovery_tests` |
| Транспорт SA | `sa_static_dff_tests`, `sa_vehicle_collision_load_tests`, `vehicle_normal_smooth_tests`, `vehicle_node_atomic_tests`, `br_vehicle_resources_tests` |
| Педы/задачи | `task_manager_tests`, `intelligence_tests`, `ped_spawn_fallback_tests`, `duck_movement_tests` |
| Движок | `expandable_pool_tests`, `directory_growth_tests`, `col_model_lifetime_tests`, `frame_render_list_tests`, `debug_log_tests` |
| Графика | `gl3_atmosphere_tests`, `sun_shadow_lighting_tests`, `graphics_presets_tests`, `gl3_shader_tests` (Python + glslangValidator) |

Часть тестов линкует `vendor/librw` в режиме `LIBRW_PLATFORM=NULL`
(головной рендер), часть — самодостаточна.

---

## 8. Инструменты (`tools/`)

| Инструмент | Назначение |
|---|---|
| `imgtool.py` | pack/list/unpack/verify IMG v1 (32-байтовые `.dir`, секторы 2048) |
| `android/check_apk.py` | CI-проверка APK: `librevc.so`, SDL_main, системные vs bundled `.so` |
| `custom-folder-verification/` | стенд: собрать `test_custom*` и прогнать архив как игра (`build.sh`) |
| `sa-vehicle-verification/` | проверка порта SA-транспорта: `check_includes.py`, геометрия COL3, математика колёс |

---

## Связанные документы

- [architecture.md](architecture.md) — слои и потоки данных
- [structure.md](structure.md) — дерево репозитория
- [build-and-run.md](build-and-run.md) — сборка и запуск
