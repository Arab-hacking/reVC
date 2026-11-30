# Преамбулы (первая строка исходника)

| строка | указатель | где/когда |
|---|---|---|
| 0x4370b8 | 0x21596e8 | убершейдер и PostFX (через 0x34d4810), GLES (Android) — 0x156e324 |
| 0x418f8d | 0x21596f0 | убершейдер и PostFX, desktop GL 3.3 — 0x156e324 |
| 0x450bb0 | 0x21587c0 | librw-заголовок 0x34d3160, GLES — 0x155adc8 (прямых читателей по adrp-парам не найдено; шейдеров с ней в .so нет) |
| 0x4061ab | 0x21587b8 | librw-заголовок, desktop GL > 2.9 |
| 0x4690a8 | 0x21587b0 | librw-заголовок, GL 2.1 (#version 120) |
| 0x4024e7 | код | NoesisGUI (EnsureProgram 0xc57564), всегда |

## 0x4370b8
```glsl
#version 300 es
#define VSIN(index) layout(location = index) in
#define VSOUT out
#define FSIN in
#define pow2(a) ((a) * (a))
#define FRAGCOLOR(c) (fragColor = c)
```

## 0x418f8d
```glsl
#version 330
#define VSIN(index) layout(location = index) in
#define VSOUT out
#define FSIN in
#define pow2(a) ((a) * (a))
#define FRAGCOLOR(c) (fragColor = c)
```

## 0x450bb0
```glsl
#version 300 es
#define VSIN(index) layout(location = index) in
#define VSOUT out
#define FSIN in
#define FRAGCOLOR(c) (fragColor = c)
precision highp float;
precision highp int;
```

## 0x4061ab
```glsl
#version 330
#define VSIN(index) layout(location = index) in
#define VSOUT out
#define FSIN in
#define FRAGCOLOR(c) (fragColor = c)
```

## 0x4690a8
```glsl
#version 120
#define GL2
#define texture texture2D
#define VSIN(index) attribute
#define VSOUT varying
#define FSIN varying
#define FRAGCOLOR(c) (gl_FragColor = c)
```

## 0x4024e7
```glsl
#version 300 es
#define VSIN(index) layout(location = index) in
```
