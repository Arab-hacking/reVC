# GLSL preamble ownership

librw's `header.vert` and `header.frag` are shader **bodies**, not complete
standalone shaders. `gl3device.cpp` prepends the selected `shaderDecl` before
them when creating each program. Keep the `#version` and platform macros in
that runtime prefix; putting a second `#version` in either header breaks GL
shader compilation.

The extracted reference preambles are documented in
`src/extras/shaders/PREAMBLES.md`. Relevant mappings are:

| Runtime prefix | Target | reVC/librw source |
|---|---|---|
| `0x450bb0` | GLES 3.0 | `shaderDecl300es` |
| `0x4061ab` | Desktop GL 3.3+ | `shaderDecl330` |
| `0x4690a8` | GL 2.1 | `shaderDecl120` |

The PostFX/Uber preambles at `0x4370b8` (GLES 3.0) and `0x418f8d` (Desktop
3.3), plus NoesisGUI's `0x4024e7`, belong to the extracted client shader
families. Their standalone sources are kept in the separate reference corpus;
they must not be concatenated with librw's runtime prefix.
