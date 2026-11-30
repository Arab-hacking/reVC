# Reverse-engineering shader tools

`gen_shaders.py` is synchronized with `GRAPHICS.txt` and emulates the ARM64
shader builder for named flag combinations. The companion `emu_shader.py`,
`emu.py`, and `elfidx.py` operate on the target Black Russia Android library;
this repository does not distribute that binary.

Requirements: Python 3, `numpy`, `unicorn`, and `capstone` (the latter is used
for bit inspection / source validation). Set `BR_LIB` to the matching
`libblackrussia-client.so` before running the tools. Example:

```sh
BR_LIB=/path/to/libblackrussia-client.so \
  python3 tools/re/gen_shaders.py src/extras/shaders/generated
```

The generator writes its named combos and bit probes into the output directory.
It is an analysis/regeneration tool, not reVC's runtime shader dispatcher.

The checked-in shader corpus and reVC's runtime shader/header concatenations can
be revalidated with Khronos `glslangValidator`:

```sh
GLSLANG=glslangValidator python3 tools/re/validate_shaders.py
```

The validator compiles and links the full Uber table, PostFX, combos, Noesis,
the reVC GLES PostFX adapter, and the current world/vehicle shader pairs with
the librw headers.
