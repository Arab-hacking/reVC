# Архитектура reVC

Это подробный разбор того, как устроен движок: общая схема работы, слои,
взаимосвязи между модулями и ключевые потоки данных. Всё описано на основе
реального кода ветки.

---

## 1. Общая схема работы

reVC — это полностью обратно скомпилированный движок GTA: Vice City,
адаптированный под ресурсы клиента **Black Russia (BR)** и подготовленный к
мультинплееру (см. раздел «Особенности ветки»). Игра — обычный локальный
процесс: читает файлы с диска, симулирует мир, рендерит кадр, пишет
пользовательские настройки и лог.

```
                 ┌─────────────────────────────────────────────┐
                 │              Файлы на диске                  │
                 │  models/gta3.img + .dir (IMG v1 архивы)     │
                 │  DATA/*.DAT, TEXT/*.gxt, anim/*.ifp          │
                 │  custom/img/*.img, custom/anim/*.ifp,        │
                 │  custom/data/maps/**/*.{ide,ipl},            │
                 │  custom/common.zip, *.bpc (контейнеры BR)    │
                 └───────────────┬─────────────────────────────┘
                                 │ читает
        ┌────────────────────────┼───────────────────────────────┐
        │  Слой ввода/диска      ▼                               │
        │  CFileMgr ──► CdStream (потоковое чтение IMG,         │
        │               фоновые потоки-чтения, 5 каналов)        │
        │  CustomZip / BpcPipeline (ZIP и .bpc-контейнеры BR)    │
        └────────────────────────┬───────────────────────────────┘
                                 │ байты моделей/текстур/карт
        ┌────────────────────────▼───────────────────────────────┐
        │  Слой загрузки ресурсов (Streaming)                    │
        │  CStreaming — очередь запросов, приоритеты, выгрузка    │
        │  CFileLoader — парсеры IDE/IPL/COL/TXD/DFF             │
        │  CCustomModels — конвертация .mod/.btx/.cls «на лету»  │
        │  CCustomWorld — установка IDE/IPL/коллизий BR в мир    │
        │  CAnimManager — банки анимаций (.ifp / ANP2/ANP3)       │
        └────────────────────────┬───────────────────────────────┘
                                 │ готовые RwClump / RwTexDictionary / CColModel
        ┌────────────────────────▼───────────────────────────────┐
        │  Слой симуляции (Game logic)                           │
        │  CWorld — пулы сущностей (здания, объекты, педы, ТС)   │
        │  CPed + задачи (TaskManager) — ИИ пешеходов            │
        │  CVehicle (Automobile/Bike/Boat/...) — транспорт       │
        │  CTheScripts — тонкая обёртка (интерпретатор убран)    │
        │  CCarCtrl/CAutoPilot/CAI — трафик и водители           │
        │  CTheZones, CWeather, CClock, CPickups, CGarages...    │
        └────────────────────────┬───────────────────────────────┘
                                 │ состояние мира на текущий кадр
        ┌────────────────────────▼───────────────────────────────┐
        │  Слой кадра (Frame)                                    │
        │  Idle() в core/main.cpp:                               │
        │    CTimer → CGame::Process → DMAudio.Service           │
        │    → CRenderer::ConstructRenderList → RenderScene      │
        │    → эффекты, HUD, 2D, меню, фейд                      │
        └────────────────────────┬───────────────────────────────┘
                                 │ вызовы RenderWare API
        ┌────────────────────────▼───────────────────────────────┐
        │  Слой рендеринга (librw)                               │
        │  vendor/librw — платформы: GL3 (GLFW/SDL2), D3D9, NULL │
        │  src/extras/custompipes* — Neo-пайплайны, постэффекты   │
        │  src/extras/shaders — GLSL/HLSL шейдеры                │
        └────────────────────────────────────────────────────────┘

        Плоскость поперечных сервисов:
        ┌────────────────────────────────────────────────────────┐
        │  src/skel — платформа: окно, ввод, цикл событий        │
        │  (win / glfw / sdl2 / android) → RsEventHandler        │
        │  src/audio — DMAudio, OpenAL/MSS, музыка, радио        │
        │  Настройки: reVC.ini (mINI)  │  Лог: debug.log         │
        └────────────────────────────────────────────────────────┘
```

---

## 2. Слои и взаимодействие

### 2.1. Платформенный скелет (`src/skel`)

Точка входа и цикл событий живут в одном из четырёх бэкендов:

| Бэкенд | Файл | Точка входа | Когда используется |
|---|---|---|---|
| Windows | `win/win.cpp` | `WinMain` | Сборки MSVC/premake |
| GLFW | `glfw/glfw.cpp` | `main` | Linux/macOS/BSD, GL3 |
| SDL2 | `sdl2/sdl2.cpp` | `main` (SDL_main) | Android, GL3+SDL2 |
| Android-обвязка | `android/AndroidMain.cpp` | `JNI_OnLoad`, `SDL_main` | APK-лаунчер |

Все они работают по одной схеме:

1. Разбирают аргументы командной строки, рассылают `rsPREINITCOMMANDLINE` /
   `rsCOMMANDLINE` через `RsEventHandler` (в `skeleton.cpp`).
2. Диспетчер `RsEventHandler` сначала даёт обработать событие приложению
   (`AppEventHandler` в `core/main.cpp`), а необработанное — разбирает сам
   (инициализация RW, размер камеры, пауза и т.д.).
3. Внутри главного цикла platform-слой периодически шлёт `rsIDLE` →
   `Idle()` — это и есть «кадр игры».

`RsGlobal` (`skeleton.h`) — структура состояния: флаг выхода, обработчики
клавиатуры/мыши/пада, параметры окна. Ввод с устройства уходит в
`RsKeyboardEventHandler` / `RsMouseEventHandler` / `RsPadEventHandler` и
далее в `CPad`.

### 2.2. Ядро (`src/core`)

| Класс / файл | Роль |
|---|---|
| `CGame` (`Game.cpp`) | Жизненный цикл: `InitialiseOnceBeforeRW` → `Initialise` → `Process` (каждый кадр) → `ShutDown` → `FinalShutdown` |
| `CWorld` (`World.cpp`) | Владелец пулов сущностей и пространственный индекс (секторы), видимость, `Add`/`Remove` entity |
| `CStreaming` (`Streaming.cpp`) | Очередь запросов моделей/текстур: приоритеты, лимиты памяти, фоновая подгрузка, выгрузка дальних объектов |
| `CFileLoader` (`FileLoader.cpp`) | Парсеры текстовых и бинарных форматов: IDE, IPL, COL, TXD, DFF, `handling`-подобные таблицы |
| `CFileMgr` (`FileMgr.cpp`) | Абстракция файловых дескрипторов, корень игры (`ms_rootDirName`), `SetDir`/`OpenFile`/`LoadFile`, папка `userfiles` |
| `CdStream` (`CdStream_posix/win.cpp`) | Потоковый доступ к IMG-архивам: до 256 слотов (`MAX_CDIMAGES`), отдельные потоки чтения на канал, семафоры |
| `CFrontendMenuManager` (`Frontend.cpp`) | Все экраны меню, настройки, старт игры |
| `CPad` (`Pad.cpp`) | Ввод: клавиатура, мышь, геймпад, чит-коды |
| `CCamera` / `Cam.cpp` | Камера игрока и внутриигровые режимы |
| `re3.cpp` | Загрузка/сохранение `reVC.ini`, пресеты графики, интеграция debug-меню |
| `main.cpp` | `AppEventHandler`, `Idle()` — сборка кадра, `InitialiseDebugLog` |
| `config.h` | Compile-time конфигурация: размеры пулов, набор фич, фиксы |

### 2.3. Игровые подсистемы

Симуляция разбита по классам сущностей и «службам»:

- **`src/entities`** — база иерархии: `CEntity` → `CPlaceable` → `CPhysical`
  (позиция, скорость, столкновения), сканеры (PedScanner, VehicleScanner).
- **`src/buildings` / `src/objects`** — статические здания (`CBuilding`,
  `CTreadable`), динамические объекты, снаряды (`CProjectile`).
- **`src/peds`** — пешеходы: `CPed` и наследники (`CCopPed`,
  `CCivilianPed`, `CEmergencyPed`, `CPlayerPed`), интеллект
  (`CPedIntelligence` + `CTaskManager` в `peds/tasks` — дерево задач
  `TaskComplex*`/`TaskSimple*`), события (`peds/events`), решения
  (`peds/decisions`), группы, привлечение аттракторами, IK.
- **`src/vehicles`** — `CVehicle` + типы: `CAutomobile`, `CBike`, `CBmx`,
  `CBoat`, `CHeli`, `CPlane`, `CQuadBike`, `CMonsterTruck`, `CTrailer`,
  `CTrain`; урон (`CDamageManager`), двери, автопилот, краны, генераторы.
- **`src/control`** — «мозги» мира: трафик (`CarCtrl`, `CarAI`,
  `AutoPilot`), поиск пути (`PathFind`), скриптовая обвязка (`Script`),
  гаражи, пикапы, телефоны, светофоры, реплей.
- **`src/weapons`** — `CWeapon`, `CWeaponInfo`, пули/выстрелы
  (`BulletInfo`, `ShotInfo`), взрывы, снаряды.
- **`src/collision`** — геометрия столкновений (`CColModel`, `CColStore` —
  до 31 слота коллизий), точечные/лучевые тесты, `VuCollision` (ассемблерный
  оптимизированный путь для PS2-совместимости).
- **`src/animation`** — `CAnimManager`, блендинг (`AnimBlend*`),
  ассоциации скелетов (`RpAnimBlend`), чтение `.ifp`.
- **`src/modelinfo`** — реестр информации о моделях: `CSimpleModelInfo`,
  `CClumpModelInfo`, `CVehicleModelInfo`, `CPedModelInfo`,
  `CWeaponModelInfo`, `CMloModelInfo`; маппинг «имя → слот».
- **`src/renderer`** — построение кадра: `CRenderer` (список рендера,
  LOD, видимость), HUD, шрифты, частицы, погода, вода, тени, короны,
  таймцикл (`CTimecycle`), небо, освещение.
- **`src/audio`** — фасад `cDMAudio`, логика (`AudioLogic`), музыка
  (`MusicManager`), бэкенды выбора: `sampman_oal.cpp` (OpenAL) /
  `sampman_miles.cpp` (MSS) / `sampman_null.cpp`, потоки `audio/oal/*`.
- **`src/text`** — локализация (`CText` читает GXT), сообщения, пейджер.
- **`src/rw`** — обёртки над RenderWare: пул текстур, TXD-хранилище
  (`CTxdStore`), матрицы, свет, `VisibilityPlugins`.
- **`src/fakerw`** — заглушки RW-заголовков для тестов/сборок без RW.
- **`src/math`** — `CVector`, `CMatrix`, `CQuaternion`, `CRect`.

### 2.4. Слой расширений (`src/extras`)

Собственный код ветки (не из оригинальной игры):

- **`custom/`** — подсистема пользовательских ресурсов и ресурсов BR:
  - `CustomModels.cpp` — сканирование папки `custom/`, монтирование
    IMG-пар, чтение `common.zip`, индексация `.bpc`-архивов, подмена
    моделей/текстур «на лету» (ключевой класс всей системы кастомов);
  - `CustomWorld.cpp` — установка BR-IDE/IPL/коллизий в пулы VC,
    резолвинг ID (`ResolveSourceModelId`), спавн игрока на карте BR
    (`ResolveSpawnPosition`), ленмарки карты;
  - `CustomZip.cpp` — минимальный читатель ZIP (deflate/store) без
    сторонних библиотек;
  - `BpcPipeline.h` — контейнеры `.bpc`/`.tmb` (пакеты текстур/мешей
    Black Russia), пайплайн декомпрессии ASTC/DXT/PVRTC;
  - `br/` — конвертеры форматов BR: `brformats.h` (.mod→.dff с
    TEA-дешифровкой, .cls→.col), `braudio.h` (индексы аудиопаков),
    `brtex.h` (текстуры), `third_party/` (astc_decomp, stb_dxt);
  - `CustomTimecycle.cpp`, `CustomSky.cpp`, `CustomZones.cpp`,
    `CommonWater.h`, `CommonCarcols.h` — вода/цвета/погода из архивов BR;
  - `MobileTouchControls`, `MobileTouchMath` — сенсорное управление.
- **`custompipes*.cpp`** — кастомные render-пайплайны (Neo-материалы,
  экранные эффекты), `postfx.cpp` — постобработка, `screendroplets.cpp`
  — капли на экране.
- **`shaders/`** — исходники GLSL (`.vert`/`.frag`) и HLSL (`.hlsl`),
  собираются в `.inc` скриптами `make_glsl.sh` / `make_hlsl.cmd`.
- **`debugmenu.cpp`, `frontendoption.cpp`, `ini.h`** — отладочное меню
  (только в debug-сборках), механизм кастомных пунктов меню (CFO),
  минимальный INI-парсер mINI.

---

## 3. Ключевые потоки данных (Data Flow)

### 3.1. Запуск и инициализация

```
main()/WinMain (skel)
  └─ rsPREINITCOMMANDLINE / rsCOMMANDLINE      — разбор аргументов
  └─ RsEventHandler(rsINITIALIZE)
       ├─ InitialiseDebugLog()                  — открыть debug.log
       ├─ DebugLogInit()                        — краш-хендлеры (custom)
       ├─ CGame::InitialiseOnceBeforeRW()       — CFileMgr, TXD-пул,
       │                                          чек корня игры
       └─ RsInitialize()                        — инициализация платформы
  └─ RsEventHandler(rsRWINITIALIZE) → Initialise3D()   — окно + librw
  └─ RsEventHandler(rsPLUGINATTACH)             — RW-плагины
  └─ [цикл] RsEventHandler(rsIDLE) → Idle()
       └─ первый раз: CGame::Initialise()       — полная загрузка мира
```

`CGame::Initialise` (упрощённо, по `Game.cpp`):

1. `CPools::Initialise` — пулы (педы: 999, ТС: 2000, здания: 50000+…).
2. `CdStreamAddImage("MODELS\\GTA3.IMG")` — монтируется обязательный
   архив (по нему определяется и «корень игры»).
3. `CFileLoader::InitialiseWorld`:
   - `CCustomModels::MountImages()` — монтирование `custom/img/*.img`;
   - `CCustomWorld::LoadIde()` — BR-IDE в слоты моделей;
   - `CStreaming::Init`, загрузка всех коллизий, BR-коллизии (.cls);
   - `CCustomModels::RegisterAnimBlocks()` — банки анимаций.
4. `CCustomWorld::LoadIpl()` — расстановка объектов мира BR.
5. Данные: транспортные цвета, апгрейды (`LoadVehicleUpgrades`), пути
   (`ThePaths.PreparePathData`), вода, `CCustomModels::Initialise`
   (само сканирование `custom/`, `.bpc`, `common.zip`).
6. `CStreaming::LoadInitialVehicles/Peds` → анимации → оружие →
   `CTheScripts::Init` + `SpawnInitialPlayer` — спавн игрока
   (см. ниже).

Важно: **нативная карта VC больше не читается** — `GTA_VC.DAT` /
`DEFAULT.DAT` убраны, источника мира теперь два: штатные ресурсы архивов
и BR-маппинг из `custom/`.

### 3.2. Запрос и загрузка модели (Streaming)

```
Игре нужна модель (например, при рендере или спавне)
  └─ CStreaming::RequestModel(id, flags)
       ├─ уже загружена? → вернуть сразу
       ├─ есть в custom-каталоге CCustomModels? → CanServe/поставить
       │    в очередь BackgroundAssetQueue (фоновый воркер декодирует
       │    .mod/.btx в DFF/TXD, затем отдаёт готовый ассет)
       └─ иначе → обычный путь: запись в очередь запросов,
            CdStream читает сектора IMG (5 фоновых каналов),
            CFileLoader десериализует DFF/TXD в RwClump/RwTexDictionary
  └─ LoadRequestedModels() — отработать очередь с бюджетом по памяти
  └─ RemoveModel / выгрузка — когда слот не нужен (дальность, приоритет)
```

Особенности ветки:

- IMG-слоты: штатные архивы + авто-монтируемые `custom/img` (лимит 256
  слотов суммарно, путь архива ≤ 63 байт).
- COL/CLS из пользовательских IMG **не** попадают в обычный стример — они
  индексируются отдельно и конвертируются в формат VC COLL
  (`IndexImageCollisions`).
- `MAXVEHICLESLOADED` поднят с 50 до 150 (70 на Android) — под сотни
  моделей ТС в BR-архивах.

### 3.3. Кадр игры (`Idle` в `core/main.cpp`)

```
Idle(arg)
  ├─ CTimer::Update()                    — время кадра
  ├─ CGame::Process()
  │    ├─ CPad::UpdatePads / чит-коды
  │    ├─ CStreaming::Update()           — дотянуть очередь загрузки
  │    ├─ CClock::Update, CWeather::Update
  │    ├─ CTheScripts::Process()         — (обёртка: машина-застряла и т.п.)
  │    ├─ CCollision::Update, CTrain::UpdateTrains
  │    ├─ обработка мира: CWorld::Process (педы, ТС, объекты, физика)
  │    └─ камера: TheCamera.Process
  ├─ DMAudio.Service()                   — микширование звука
  └─ рендер (если arg != NULL):
       ├─ CRenderer::ConstructRenderList() — видимость, LOD, сортировка
       ├─ CRenderer::PreRender + CSunShadowMap::Render
       ├─ дальний план: небо, вода, туман (far clip из таймцикла)
       ├─ RenderScene()                   — геометрия мира
       ├─ эффекты: RenderEffects, капли, motion blur
       ├─ Render2dStuff()                 — HUD, шрифты, спрайты
       ├─ RenderMenus(), DoFade()
       └─ DoRWStuffEndOfFrame()           — SwapBuffers
```

### 3.4. Настройки и пользовательские данные

| Файл | Кто пишет/читает | Назначение |
|---|---|---|
| `reVC.ini` | `re3.cpp` (mINI) | Разрешение, звук, привязки, графика, Neo-параметры; на macOS — в `~/Library/Application Support/...` |
| `gta3.ini` | `CIniFile` | Два числа: множитель плотности пешеходов и машин (0.5–3.0) |
| `userfiles/` | `CFileMgr::SetDirMyDocuments` | Прогресс/сохранения (каталог создаётся автоматически) |
| `debug.log` | `DebugLog` + `REVC_LOG_*` | Главный лог: старт, стриминг, custom-ассеты, краши |

### 3.5. Аудиопуть

```
Игровые события → cDMAudio (фасад) → AudioLogic (3D-позиционирование,
  рефлексии, реверб) → sample manager:
      REVC_AUDIO=OAL → sampman_oal + audio/oal/* (OpenAL, потоки MP3
                       через mpg123, опционально Opus/libsndfile)
      REVC_AUDIO=MSS → sampman_miles (оригинальный Miles Sound System,
                       DLL из оригинальной игры; только Windows)
```

---

## 4. Особенности ветки (важно понимать)

1. **Интерпретатор скриптов убран.** Около 18000 строк обработчиков
   opcode (`main.scm`) удалены — ветка готовится к мультиплееру, где
   логика миссий живёт на сервере. `CTheScripts` остался тонкой
   обёрткой: спавн игрока (`SpawnInitialPlayer`), сброс застрявших машин,
   «погодные» opcode-заглушки. Подробнее — `src/control/Script.cpp`.
2. **Мир — из архивов BR.** Нативные списки уровней VP (`DEFAULT.DAT`,
   `GTA_VC.DAT`, `WATER.DAT`) больше не читаются; IDE/IPL/вода/освещение
   приходят из `custom/` и `.bpc`-пакетов.
3. **SA-транспорт.** Модели авто из San Andreas (RW 3.6.0.3) загружаются
   корректно: конвенции имён мешей, колёса в DFF, коллизия внутри DFF
   (`SA_VEHICLE_MODELS`, `CFileLoader::LoadSAVehicleColModel`).
4. **Пулы расширены** под объёмы BR (~27k IDE-определений): слоты моделей
   и TXD подняты до 32768, `NUMPTRNODES` = 300000, и т.д. (`config.h`).
5. **Фоновые воркеры.** Декодирование кастомных ассетов идут в
   `BackgroundAssetQueue`, аудиопотоки — в `MULTITHREADED_AUDIO`.

---

## Связанные документы

- [structure.md](structure.md) — дерево репозитория
- [modules.md](modules.md) — детальный разбор ключевых модулей
- [build-and-run.md](build-and-run.md) — сборка, переменные окружения, запуск
