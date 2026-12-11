# Структура репозитория reVC

Полное дерево проекта с пояснением назначения каждой папки и значимого
файла. Числа — фактическое количество файлов в текущем дереве.

```
reVC/
├── CMakeLists.txt            # Корневой CMake-скрипт: цель reVC, выбор
│                             #   аудио-бэкенда (OAL/MSS), librw, опции
│                             #   (REVC_WITH_OPUS, REVC_WITH_LIBSNDFILE…),
│                             #   macOS-зависимости (Homebrew), CPack
├── conanfile.py              # Рецепт Conan: librw, mpg123/1.26.4,
│                             #   openal/1.21.0, miles-sdk, libsndfile,
│                             #   opusfile; сборка через CMake-обёртку
├── premake5.lua              # Альтернативная система сборки (premake5):
│                             #   workspace reVC, платформы
│                             #   win-x86/amd64, linux, bsd, macosx,
│                             #   варианты RW34_d3d8 / librw_d3d9 /
│                             #   librw_gl3_glfw + oal/mss
├── premake5.exe              # Premake5 для Windows
├── premake5Linux             # Premake5 для Linux
├── premake-vs2015..2022.cmd  # Шаблоны генерации проектов VS
├── printHash.bat / .sh       # Генерация GIT_SHA1-заголовка версии
├── .clang-format             # Правила форматирования кода
├── .gitattributes            # linguist-vendored + правила пробелов
│                             #   для vendor/ и brso/
├── .gitmodules               # Подмодули: vendor/ogg, opus, opusfile
├── .gitignore
│
├── LICENSE.md                # Лицензия MIT-PoU (+ условие Proof-of-Usage)
├── PROOF_OF_USAGE.md         # Журнал использования репозитория (по LICENSE)
├── CODING_STYLE.md           # Стиль кода (Plan 9 style, компромиссный)
│
├── README.md                 # Главный документ проекта (на русском)
├── docs/                     # Подробная документация (на русском)
│   ├── architecture.md       #   архитектура, слои, потоки данных
│   ├── structure.md          #   это дерево
│   ├── modules.md            #   разбор ключевых модулей
│   └── build-and-run.md      #   установка, настройка, запуск, тесты
│
├── src/                      # ★ Весь исходный код движка (954 файла,
│   │                         #   ~333 тыс. строк C/C++)
│   ├── CMakeLists.txt        #   сборка цели reVC: glob всех .cpp/.h,
│   │                         #   линковка librw/OpenAL/mpg123, санитайзеры
│   ├── core/        (104)    #   ЯДРО: CGame, CWorld, CStreaming,
│   │                         #   CFileLoader, CFileMgr, CdStream, Pad,
│   │                         #   Camera, Frontend, Radar, Zones, config.h,
│   │                         #   main.cpp (AppEventHandler, Idle),
│   │                         #   re3.cpp (reVC.ini, пресеты графики)
│   ├── skel/         (24)    #   Платформенный скелет: win/, glfw/,
│   │                         #   sdl2/, android/ (точки входа, окно,
│   │                         #   ввод, события Rs*)
│   ├── entities/     (13)    #   Базовые сущности: Entity, Physical,
│   │                         #   сканеры Ped/Vehicle/Entity
│   ├── buildings/     (5)    #   CBuilding, CTreadable (статика мира)
│   ├── objects/      (12)    #   CObject, CProjectile, CStinger…
│   ├── peds/        (286)    #   Пешеходы: CPed, PlayerPed, CopPed,
│   │   ├── tasks/   (176)    #   интеллект; tasks/ — дерево задач
│   │   ├── events/   (42)    #   (TaskComplex*/TaskSimple*), events/ —
│   │   └── decisions/ (7)    #   события ИИ, decisions/ — реакции
│   ├── vehicles/     (65)    #   CVehicle + Automobile/Bike/Boat/Heli/
│   │                         #   Plane/Train/Trailer…, DamageManager,
│   │                         #   CarGen, Cranes, CarEnterExit
│   ├── control/      (53)    #   ИИ мира: CarCtrl, CarAI, AutoPilot,
│   │                         #   PathFind, Script (обёртка), Garages,
│   │                         #   Pickups, Phones, TrafficLights, Replay
│   ├── weapons/      (17)    #   CWeapon, BulletInfo, Explosions…
│   ├── collision/    (26)    #   CColModel/CColStore, тесты столкновений
│   ├── animation/    (29)    #   CAnimManager, AnimBlend*, RpAnimBlend
│   ├── modelinfo/    (22)    #   Реестры моделей: Simple/Clump/Vehicle/
│   │                         #   Ped/Weapon/Mlo ModelInfo, ModelIndices
│   ├── renderer/     (78)    #   CRenderer, HUD, Font, Particle, Weather,
│   │                         #   WaterLevel, Timecycle, Shadows, Corona…
│   ├── audio/        (34)    #   DMAudio, AudioLogic, MusicManager,
│   │                         #   sampman_oal/miles/null, audio/oal/*,
│   │                         #   audio/eax/* (рефлексии/реверб)
│   ├── rw/           (20)    #   Обёртки RenderWare: TxdStore, MemoryMgr,
│   │                         #   Lights, VisibilityPlugins…
│   ├── fakerw/       (12)    #   Заглушки RW для тестов/головных сборок
│   ├── text/          (6)    #   CText (GXT-локализация), Messages, Pager
│   ├── math/         (12)    #   Vector, Matrix, Quaternion, Rect
│   └── extras/      (135)    #   ★ Код ветки (не оригинал R*):
│       ├── custom/    (48)   #   Подсистема кастомных ресурсов и BR:
│       │   ├── CustomModels.*  #  сканирование custom/, монтирование
│       │   │                   #  IMG, .bpc, common.zip; подмена моделей
│       │   ├── CustomWorld.*   #  установка BR IDE/IPL/коллизий, спавн
│       │   ├── CustomZip.*     #  самописный читатель ZIP (deflate)
│       │   ├── BpcPipeline.h   #  контейнеры .bpc/.tmb (пакеты BR)
│       │   ├── CustomTimecycle/Sky/Zones, CommonWater/Carcols…
│       │   ├── br/             #  конвертеры форматов Black Russia:
│       │   │   ├── brformats.h #    .mod→.dff (TEA), .cls→.col
│       │   │   ├── braudio.h   #    индексы аудиопаков (PakFiles.dat)
│       │   │   ├── brtex.h     #    текстурные контейнеры
│       │   │   └── third_party/#    astc_decomp, stb_dxt
│       │   ├── BackgroundAssetQueue.* # фоновый воркер декодирования
│       │   └── MobileTouch*    #  сенсорное управление (Android)
│       ├── custompipes*.cpp    #  Neo-пайплайны, экранные эффекты
│       ├── postfx.cpp          #  постобработка
│       ├── screendroplets.cpp  #  капли на экране
│       ├── debugmenu.cpp       #  отладочное меню (debug-сборки)
│       ├── frontendoption.*    #  механизм кастомных пунктов меню (CFO)
│       ├── ini.h               #  парсер mINI для reVC.ini
│       ├── GitSHA1.*           #  версия из git-хеша
│       └── shaders/  (33)      #  GLSL (.vert/.frag) и HLSL (.hlsl)
│                               #  Neo-материалы, цветофильтр, скрипты
│                               #  сборки make_glsl.sh / make_hlsl.cmd
│
├── tests/            (70)     # ★ Автономный CMake-проект тестов
│   ├── CMakeLists.txt         #   65 исполняемых тестов + CTest
│   ├── *Tests.cpp             #   юнит/интеграционные тесты: кастомные
│   │                          #   архивы, IPL/IDE, коллизии SA-транспорта,
│   │                          #   задачи педов, пул-расширения, GLSL…
│   ├── GL3ShaderTests.py      #   проверка валидности GLSL (glslang)
│   └── android_shim/          #   шимы для Android-специфичных тестов
│
├── gamefiles/        (24)     # ★ Файлы, которые накладываются поверх
│   │                         #   папки оригинальной GTA: VC
│   ├── TEXT/                  #   локализации GXT (вкл. russian.gxt)
│   ├── data/                  #   freeroam_miami.scm (скрипт-заглушка)
│   ├── models/                #   шрифты, интерфейс, generic/particle TXD
│   ├── neo/                   #   neo.txd + tweaking-таблицы Neo-рендера
│   ├── custom/                #   каркас папки модов (анимации, карты,
│   │   ├── anim/              #   IMG-архивы) — см. docs/build-and-run.md
│   │   ├── data/maps/         #   сюда кладутся .ide/.ipl
│   │   └── img/               #   сюда — пары .img+.dir
│   ├── img/                   #   (пусто; старый путь больше не читается)
│   ├── zip/                   #   (пусто; ZIP-импорт отсюда отключён)
│   └── gamecontrollerdb.txt   #   маппинги геймпадов SDL2
│
├── android/          (47)     # ★ Android-лаунчер (APK)
│   └── launcher/
│       ├── build.gradle, settings.gradle, gradle/   # Gradle 8.11.1,
│       │                                            # AGP 8.10.1
│       └── app/
│           ├── build.gradle   #   compileSdk 35, minSdk 24, NDK
│           │                  #   27.2.12479018, ABIs armeabi-v7a/arm64
│           ├── CMakeLists.txt #   собирает librevc.so из корня reVC
│           │                  #   + prebuilt SDL2/mpg123/OpenAL
│           └── src/main/      #   MainActivity (импорт папки игры),
│                              #   SDLActivity (org.libsdl.app), ресурсы
│
├── vendor/          (383)     # ★ Зависимости, поставляемые с репо
│   ├── librw/                 #   рендер-библиотека (полный исходник,
│   │                          #   платформы GL3/D3D9/NULL, своя CMake)
│   ├── sdl2/                  #   заголовки + prebuilt libSDL2.so
│   │                          #   (Android), Win DLL-дистрибутивы
│   ├── mpg123/                #   заголовки + lib/dll (Win, Android)
│   ├── openal-soft/           #   заголовки AL/ + OpenAL32.dll (Win)
│   ├── milessdk/              #   mss.h + mss32.lib (MSS-аудио, Win32)
│   ├── libsndfile/            #   заголовки + lib (Win) — опция
│   ├── ogg/ opus/ opusfile/   #   git-подмодули (нужен submodule update)
│
├── cmake/            (8)     # CMake-модули: FindMilesSDK, Findmpg123,
│   │                         # FindSndFile, Findopusfile,
│   │                         # GetGitRevisionDescription,
│   │                         # android/AndroidConfig.cmake,
│   │                         # nx/NXFunctions.cmake (Nintendo Switch)
│
├── autoconf/         (6)     # Модуль premake для автонастройки
│                             # компилятора (gcc/clang/msc)
│
├── brso/             (3)     # Реконструированные шейдеры клиента BR:
│   ├── shaders_reconstructed/#   world.vert/worldfrag из
│   │                         #   libblackrussia-client.so
│   └── world_shader_pieces.txt # дамп кусков шейдера (сырьё реконструкции)
│
├── tools/           (22)     # Утилиты разработки и проверки:
│   ├── imgtool.py             #   сборка/просмотр/распаковка IMG v1
│   ├── android/check_apk.py   #   проверка APK (нативная libs + ассеты)
│   ├── custom-folder-         #   автономный стенд проверки custom/:
│   │   verification/          #   build.sh + test_*.cpp + makezip.py
│   └── sa-vehicle-verification/ # проверка порта SA-транспорта:
│                               #   check_includes.py, geodump,
│                               #   sacol3_test, sawheels_math…
│
├── utils/            (7)     # Сборка локализаций:
│   └── gxt/                   #   gxt.exe + build.bat + исходники .txt
│                             #   → gamefiles/TEXT/*.gxt
│
├── res/              (6)     # Ресурсы упаковки:
│   ├── images/                #   логотип, иконка .icns
│   └── macos/                 #   Info.plist, ThirdPartyNotices.txt
│
├── codewarrior/      (3)     # Старые проекты CodeWarrior (mcp.xml)
│
├── .github/                 # CI и шаблоны GitHub
│   ├── pull_request_template.md  # правила приёма PR (reversed-код)
│   └── workflows/
│       ├── build-cmake-conan.yml # Win/Ubuntu/macOS × gl3/d3d9 + cpack
│       ├── reVC_msvc_x86.yml     # premake + MSBuild, x86
│       ├── reVC_msvc_amd64.yml   # premake + MSBuild, amd64
│       ├── build-android.yml     # APK debug/release + check_apk.py
│       └── build-switch.yml      # Nintendo Switch (devkitPro, .nro)
│
└── .vscode/                  # Задачи/отладка: premake, make, лаунчер
```

## Ключевые точки входа

| Что искать | Где |
|---|---|
| Точка входа десктоп/мобайл | `src/skel/{win,glfw,sdl2}/…`, `src/skel/android/AndroidMain.cpp` |
| Обработчик событий движка | `src/core/main.cpp` → `AppEventHandler`, `Idle` |
| Жизненный цикл игры | `src/core/Game.cpp` → `CGame::Initialise/Process` |
| Конфигурация compile-time | `src/core/config.h` |
| Пользовательские настройки | `src/core/re3.cpp` (`reVC.ini`), `src/core/IniFile.cpp` (`gta3.ini`) |
| Загрузка кастомов/BR | `src/extras/custom/CustomModels.cpp`, `CustomWorld.cpp` |
| Тесты | `tests/CMakeLists.txt` (отдельный проект, `ctest`) |

## Цифры проекта

- Исходники `src/`: **954 файла**, ~333 000 строк C/C++ (C++11).
- Тесты: **65 исполняемых** целей + Python-проверка шейдеров.
- Пользовательские подсистемы `src/extras/custom/`: 48 файлов.
- Задачи педов: 176 файлов в `src/peds/tasks/`.
