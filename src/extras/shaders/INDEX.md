# Все шейдеры libblackrussia-client.so

В клиенте **один** вызов `glShaderSource` — `0x156dd20` (рендер-поток, из `0x156d744` ← `RenderQueue_Execute 0x1562330`).
Все программы создаются через одну функцию `CreateProgram 0xc57f78`. У неё **три** вызывающих — это
три семейства шейдеров, и других нет. Проверено: в .so нет SPIR-V, `glProgramBinary` и внешних
`.glsl/.vert/.frag`; в `gui.bpc` лежат только XAML-эффекты Noesis, которые используют эти же шейдеры.

| семейство | кто создаёт | что рисует | файлов |
|---|---|---|---|
| **Убершейдер librw-gl3** | `gl3_UseUberShader 0x15711e0` → VS-генератор `0x156e358`, FS-генератор `0x156f304` | весь 3D-мир, небо, вода, машины, педы, HUD (im2d/im3d), ImGui | `uber/`, `combos/`, `bits/` |
| **PostFX** | `PostFX_Ctor 0x155756c` | цветокоррекция, обводка, гауссов blur, виньетка | `postfx/` |
| **NoesisGUI** | `EnsureProgram 0xc57564` (BRClient/src/gui/backend) | весь интерфейс (XAML из `gui.bpc`): векторные пути, текст SDF, картинки, тени, размытие | `noesis/` |

## Папки
```
PREAMBLES.md          6 строк-преамбул (#version …) и условия их выбора
extract_report.txt    итог извлечения;  validate_report.txt — компиляция и линковка glslang
uber/
  vs/VS_NNN.vert      649 уникальных вершинных шейдеров убершейдера
  fs/FS_NNN.frag      598 уникальных фрагментных шейдеров
  programs.tsv        1596 программ: flags → VS, FS, kind, места в коде, расшифровка битов
  fragments_VS.glsl.txt / fragments_FS.glsl.txt   все 235 строк-кусков генераторов дословно, с адресами
combos/               29 именованных «типичных» программ (небо, здания, вода, машины…), см. combos/INDEX.md
bits/                 30 программ «один бит флага» (как влияет каждый бит)
postfx/               postfx.vert + 4 .frag (contrast, contrast_outline, gauss_blur5x5, contrast_vignette)
noesis/
  src/                исходники как в .so: noesis_vs.glsl, noesis_vs_multiview.glsl (VR), noesis_fs.glsl
  programs/fs         43 FS ровно в том виде, в котором они уходят в glShaderSource (преамбула + defines + тело)
  programs/vs         21 VS-вариант × {linear, sRGB} × {обычный, multiview} = 84
  preprocessed/       то же без неактивных #ifdef-веток (для чтения)
  INDEX.md            таблица эффектов Noesis (индекс → defines → VS)
```

## Убершейдер: как получен полный набор
Тексты не «восстановлены», а **сгенерированы самим кодом клиента**: генераторы `0x156e358`/`0x156f304`
исполняются в эмуляторе ARM64 (unicorn), см. `tools/re/extract_all_shaders.py`. Флаг = **база** из места записи
`FLAGS (0x34d4408)` в коде | **рантайм-биты** из render state'ов:

* `gl3_ApplyRenderStateShaderFlags 0x155d628`: 0x400 туман, 0x100 env-map, 0x800 карта теней, 0x1000 тени,
  0x2000 clip plane, 0x10000 солнце;
* скин-пайплайн `0x15725a8` (свой вариант): 0x2 alpha test, 0x8 отладочные нормали, 0x800, 0x2000, 0x10000.
  **Тумана и приёма теней у скинned-мешей нет.**

Перебраны все подмножества рантайм-битов для каждого места записи. Поле `kind` в `programs.tsv`:
* `game` (799): программы, которые игра может запросить. Проходы env-map / карта теней / отражение воды не смешиваются;
* `theory` (776): формально достижимы, но совмещают несколько взаимоисключающих проходов;
* `dead` (21): ветки генератора, которые игра не запрашивает. Instancing `0x80` нигде не ставится;
  обводка скинned-мешей `0x2000004`; `notex 0x4000000` включается только при байте `0x21596f8 == 0`, а в `.data` там 1.
  Они извлечены для полноты, чтобы покрыть **все 235** строк-фрагментов генераторов (проверка в `extract_report.txt`: 0 непокрытых).

Места записи (база → программ `game`): default `0x0` → 32, sky `0x100000` → 32, ped_skin `0x08000004` → 24,
CustomBuilding (`0x0`, `0x2`, `0x40000`, `0x40002`, `0x440000`, `0x440002`, `0x840002`, `0x1000000`, `0x1040000`;
каждая ± снег `0x10000000`) → по 64, LandMesh `0x20040000/0x20040002` (± снег) → по 64, vehicle `0x08090000`
(± env `0x40`) → 32, вода `0x200 / 0x4200 / 0xC200` → 3 (тумана у воды нет), outline `0x2000000`,
im2d `0x10`, UI clip-rect `0x200010`, im3d `0x20`.

Бит → смысл: см. `../src/UberShader.h` и `../../Анализ/08_Шейдеры.md`.

## Проверка
`validate_report.txt` (Khronos glslang 16.6.0, GLSL ES 3.00):
каждая стадия компилируется — uber 649 VS + 598 FS, combos 58, PostFX 5, Noesis 84 VS + 43 FS + 85 preprocessed;
**линкуются все пары** — 1596 программ убершейдера, 29 combos, 4 PostFX, 86 Noesis (обычный + sRGB VS). **0 ошибок.**

Повторить: `make shaders` (извлечение, нужен unicorn) и `make validate-shaders GLSLANG=/путь/к/glslang`.
