# reVC — notes for agents

reVC is a reversed GTA: Vice City engine reimplementation. It is not playable by itself: you must own GTA Vice City and provide its game assets (they are not in the repo). `gamefiles/` contains only reVC-specific assets (`data/freeroam_miami.scm`, button TXDs, `custom/`, `zip/` BR assets). This tree is a snapshot with no `.git`.

## Build

Pick one build system:

**premake** (VS IDE or make)
- Windows: run a `premake-vsXXXX.cmd` (2015/2017/2019/2022), open `build/reVC.sln` in Visual Studio, build there.
- CI exact: `premake5 vs2019 --with-librw --no-full-paths --glfwdir64=<glfw dir>`, then `msbuild build/reVC.sln /property:Configuration=Release`.
- Linux/macOS/FreeBSD: `premake5Linux` or `premake5 gmake2`, then `make -C build config=<name>` (e.g. `linux-amd64-librw_gl3_glfw-oal`, `macosx-amd64-librw_gl3_glfw-oal`; `.vscode/tasks.json` uses `debug_linux-amd64-librw_gl3_glfw-oal`).
- Output: `bin/<platform>-<audio>/<Debug|Release>/reVC.exe` (`.app` on macOS).
- Flags: `--with-librw`, `--with-lto`, `--with-asan`, `--no-git-hash`, `--no-full-paths`, `--glfwdir64`, `--glfwdir32`.

**CMake + Conan** (Linux/macOS/Windows)
```
conan export vendor/librw librw/master@
conan install .. reVC/miami@ -if build -o reVC:audio=openal -o librw:platform=gl3 -o librw:gl3_gfxlib=glfw --build missing -s reVC:build_type=RelWithDebInfo
conan build .. -if build -bf build -pf package
```

**Android:** `cd android/launcher && ./gradlew assembleDebug|Release -PrevcVersionCode=N -PrevcVersionName=...` (JDK 17). CI additionally verifies the APK with `tools/android/check_apk.py`.

**CodeWarrior** (`codewarrior/reVC.mcp`): legacy reference build only, unstable; needs original RW34 libraries and DX8 SDK.

**Runtime:** set `GTA_VC_RE_DIR` to the GTA VC root (premake post-build copies the exe there). The game reads assets from and writes `debug.log`/user files to its working directory.

## Source layout

- `src/core` — engine core (`Game.cpp`/`main.cpp` entrypoint, `config.h`, streaming, pools, save/load)
- `src/{animation,audio,buildings,collision,control,entities,modelinfo,objects,peds,renderer,rw,skel,text,vehicles,weapons}` — game subsystems
- `src/extras` — reVC additions (custom models/zip/BPC, debug menu, neo renderer, postfx)
- `src/fakerw` — RenderWare stubs for original-RW (D3D8) builds
- `src/skel/{android,glfw,sdl2,win}` — platform skeleton; Android entry: `src/skel/android/AndroidMain.cpp`
- `tests/` — standalone C++ tests + `GL3ShaderTests.py`, driven by CTest
- `tools/` — `imgtool.py`, `android/check_apk.py`, `custom-folder-verification/`, `sa-vehicle-verification/`
- `vendor/` — `librw` plus SDL2/OpenAL/mpg123/opus/milessdk/libsndfile binaries; `LIBRW` env var overrides the `librw` path

## Configuration

`src/core/config.h` — central switchboard (`GTA_VERSION=GTAVC_PC_11`, `FIX_BUGS`, `DEBUGMENU`, `CUSTOM_MODELS`, `SA_VEHICLE_MODELS`, audio defines). CMake options: `reVC_AUDIO` (`OAL` default; `MSS` Windows-only, requires Miles SDK), `reVC_VENDORED_LIBRW` (ON), `LIBRW_PLATFORM` (`GL3`/`D3D9`/`NULL`).

## Tests

`tests/CMakeLists.txt` → CTest. No game assets needed; fixtures are synthetic. Several suites are Linux+GCC/Clang-only (they link vendored `librw`).

- All: `cmake -S tests -B build/tests && cmake --build build/tests && ctest --test-dir build/tests`
- Single test: `ctest --test-dir build/tests -R <name>`, or run the test executable directly
- Standalone (no CMake), per README:
  `g++ -std=c++11 -pthread -I src/core tests/DebugLogTests.cpp src/core/DebugLog.cpp -o /tmp/debug_log_tests && /tmp/debug_log_tests`
  `g++ -std=c++11 tests/CustomIfpTests.cpp -o /tmp/custom_ifp_tests && /tmp/custom_ifp_tests`
- `GL3ShaderTests.py` needs Python3 and validates compiled `.inc` GLSL strings.

## Code conventions

- `CODING_STYLE.md`: Plan 9-derived; tabs (indent width 8); opening brace on the same line as control statements, next line after function/struct definitions; `else` on the same line as braces; no braces around single statements; return type on its own line; `int *ptr`; use project typedefs (`int16`, `uint8`, `bool`, …), never win32 types outside win32 code; Hungarian prefixes (`m_`, `ms_`, `f`, `i`, `n`, `b`).
- `.clang-format`: ColumnLimit 160, TabWidth/IndentWidth 8, `UseTab: ForIndentation`, `BreakBeforeBraces: Linux`.
- **No C++11 or later in game code** (tests are compiled as C++11). New/non-platform code must be wrapped in preprocessor conditions. PRs are accepted only for: features present in some GTA, `FIX_BUGS`-guarded bug fixes, unreversed platform code, accuracy improvements, cross-platform skeleton work, translation fixes, maintainability. See README "Contributing".

## CI

`.github/workflows/{reVC_msvc_x86,reVC_msvc_amd64,build-cmake-conan,build-android,build-switch}.yml` — run on push and pull requests.
