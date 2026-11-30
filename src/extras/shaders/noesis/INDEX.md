# NoesisGUI: таблица шейдеров (EnsureProgram 0xc57564)

Программа = `преамбула 0x4024e7` + `defines` + `тело`. FS-тело 0x45f1e1, VS-тело 0x44c7f5 (multiview-вариант 0x409456 для VR — `GL_OVR_multiview`, выбирается флагом аргумента). VS-defines берутся из таблицы 0x1f52500 или, если у устройства включён sRGB (байт +0x54), из 0x1f525a8 (те же + `#define SRGB`). Индекс VS для эффекта — байт-таблица 0x4886c6, FS-defines — относительная таблица 0x488910.

| # | эффект | define (FS) | VS-вариант | VS defines |
|---|---|---|---|---|
| 0 | RGBA | `#define EFFECT_RGBA` | vs00 | `—` |
| 1 | Mask | `#define EFFECT_MASK` | vs00 | `—` |
| 2 | Clear | `#define EFFECT_CLEAR` | vs00 | `—` |
| 3 | Path_Solid | `#define EFFECT_PATH #define PAINT_SOLID` | vs01 | `#define HAS_COLOR` |
| 4 | Path_Linear | `#define EFFECT_PATH #define PAINT_LINEAR` | vs02 | `#define HAS_UV0` |
| 5 | Path_Radial | `#define EFFECT_PATH #define PAINT_RADIAL` | vs02 | `#define HAS_UV0` |
| 6 | Path_Pattern | `#define EFFECT_PATH #define PAINT_PATTERN` | vs02 | `#define HAS_UV0` |
| 7 | Path_Pattern_Clamp | `#define EFFECT_PATH #define PAINT_PATTERN #define CLAMP_PATTERN` | vs03 | `#define HAS_UV0 #define HAS_RECT` |
| 8 | Path_Pattern_Repeat | `#define EFFECT_PATH #define PAINT_PATTERN #define REPEAT_PATTERN` | vs04 | `#define HAS_UV0 #define HAS_RECT #define HAS_TILE` |
| 9 | Path_Pattern_MirrorU | `#define EFFECT_PATH #define PAINT_PATTERN #define MIRRORU_PATTERN` | vs04 | `#define HAS_UV0 #define HAS_RECT #define HAS_TILE` |
| 10 | Path_Pattern_MirrorV | `#define EFFECT_PATH #define PAINT_PATTERN #define MIRRORV_PATTERN` | vs04 | `#define HAS_UV0 #define HAS_RECT #define HAS_TILE` |
| 11 | Path_Pattern_Mirror | `#define EFFECT_PATH #define PAINT_PATTERN #define MIRROR_PATTERN` | vs04 | `#define HAS_UV0 #define HAS_RECT #define HAS_TILE` |
| 12 | PathAA_Solid | `#define EFFECT_PATH_AA #define PAINT_SOLID` | vs05 | `#define HAS_COLOR #define HAS_COVERAGE` |
| 13 | PathAA_Linear | `#define EFFECT_PATH_AA #define PAINT_LINEAR` | vs06 | `#define HAS_UV0 #define HAS_COVERAGE` |
| 14 | PathAA_Radial | `#define EFFECT_PATH_AA #define PAINT_RADIAL` | vs06 | `#define HAS_UV0 #define HAS_COVERAGE` |
| 15 | PathAA_Pattern | `#define EFFECT_PATH_AA #define PAINT_PATTERN` | vs06 | `#define HAS_UV0 #define HAS_COVERAGE` |
| 16 | PathAA_Pattern_Clamp | `#define EFFECT_PATH_AA #define PAINT_PATTERN #define CLAMP_PATTERN` | vs07 | `#define HAS_UV0 #define HAS_COVERAGE #define HAS_RECT` |
| 17 | PathAA_Pattern_Repeat | `#define EFFECT_PATH_AA #define PAINT_PATTERN #define REPEAT_PATTERN` | vs08 | `#define HAS_UV0 #define HAS_COVERAGE #define HAS_RECT #define HAS_TILE` |
| 18 | PathAA_Pattern_MirrorU | `#define EFFECT_PATH_AA #define PAINT_PATTERN #define MIRRORU_PATTERN` | vs08 | `#define HAS_UV0 #define HAS_COVERAGE #define HAS_RECT #define HAS_TILE` |
| 19 | PathAA_Pattern_MirrorV | `#define EFFECT_PATH_AA #define PAINT_PATTERN #define MIRRORV_PATTERN` | vs08 | `#define HAS_UV0 #define HAS_COVERAGE #define HAS_RECT #define HAS_TILE` |
| 20 | PathAA_Pattern_Mirror | `#define EFFECT_PATH_AA #define PAINT_PATTERN #define MIRROR_PATTERN` | vs08 | `#define HAS_UV0 #define HAS_COVERAGE #define HAS_RECT #define HAS_TILE` |
| 21 | SDF_Solid | `#define EFFECT_SDF #define PAINT_SOLID` | vs09 | `#define HAS_COLOR #define HAS_UV1 #define SDF` |
| 22 | SDF_Linear | `#define EFFECT_SDF #define PAINT_LINEAR` | vs10 | `#define HAS_UV0 #define HAS_UV1 #define SDF` |
| 23 | SDF_Radial | `#define EFFECT_SDF #define PAINT_RADIAL` | vs10 | `#define HAS_UV0 #define HAS_UV1 #define SDF` |
| 24 | SDF_Pattern | `#define EFFECT_SDF #define PAINT_PATTERN` | vs10 | `#define HAS_UV0 #define HAS_UV1 #define SDF` |
| 25 | SDF_Pattern_Clamp | `#define EFFECT_SDF #define PAINT_PATTERN #define CLAMP_PATTERN` | vs11 | `#define HAS_UV0 #define HAS_UV1 #define HAS_RECT #define SDF` |
| 26 | SDF_Pattern_Repeat | `#define EFFECT_SDF #define PAINT_PATTERN #define REPEAT_PATTERN` | vs12 | `#define HAS_UV0 #define HAS_UV1 #define HAS_RECT #define HAS_TILE #define SDF` |
| 27 | SDF_Pattern_MirrorU | `#define EFFECT_SDF #define PAINT_PATTERN #define MIRRORU_PATTERN` | vs12 | `#define HAS_UV0 #define HAS_UV1 #define HAS_RECT #define HAS_TILE #define SDF` |
| 28 | SDF_Pattern_MirrorV | `#define EFFECT_SDF #define PAINT_PATTERN #define MIRRORV_PATTERN` | vs12 | `#define HAS_UV0 #define HAS_UV1 #define HAS_RECT #define HAS_TILE #define SDF` |
| 29 | SDF_Pattern_Mirror | `#define EFFECT_SDF #define PAINT_PATTERN #define MIRROR_PATTERN` | vs12 | `#define HAS_UV0 #define HAS_UV1 #define HAS_RECT #define HAS_TILE #define SDF` |
| 30 | SDF_LCD_Solid | — (не поддерживается в этом бэкенде: «Invalid shader effect») | — | — |
| 31 | SDF_LCD_Linear | — (не поддерживается в этом бэкенде: «Invalid shader effect») | — | — |
| 32 | SDF_LCD_Radial | — (не поддерживается в этом бэкенде: «Invalid shader effect») | — | — |
| 33 | SDF_LCD_Pattern | — (не поддерживается в этом бэкенде: «Invalid shader effect») | — | — |
| 34 | SDF_LCD_Pattern_Clamp | — (не поддерживается в этом бэкенде: «Invalid shader effect») | — | — |
| 35 | SDF_LCD_Pattern_Repeat | — (не поддерживается в этом бэкенде: «Invalid shader effect») | — | — |
| 36 | SDF_LCD_Pattern_MirrorU | — (не поддерживается в этом бэкенде: «Invalid shader effect») | — | — |
| 37 | SDF_LCD_Pattern_MirrorV | — (не поддерживается в этом бэкенде: «Invalid shader effect») | — | — |
| 38 | SDF_LCD_Pattern_Mirror | — (не поддерживается в этом бэкенде: «Invalid shader effect») | — | — |
| 39 | Opacity_Solid | `#define EFFECT_OPACITY #define PAINT_SOLID` | vs13 | `#define HAS_COLOR #define HAS_UV1` |
| 40 | Opacity_Linear | `#define EFFECT_OPACITY #define PAINT_LINEAR` | vs14 | `#define HAS_UV0 #define HAS_UV1` |
| 41 | Opacity_Radial | `#define EFFECT_OPACITY #define PAINT_RADIAL` | vs14 | `#define HAS_UV0 #define HAS_UV1` |
| 42 | Opacity_Pattern | `#define EFFECT_OPACITY #define PAINT_PATTERN` | vs14 | `#define HAS_UV0 #define HAS_UV1` |
| 43 | Opacity_Pattern_Clamp | `#define EFFECT_OPACITY #define PAINT_PATTERN #define CLAMP_PATTERN` | vs15 | `#define HAS_UV0 #define HAS_UV1 #define HAS_RECT` |
| 44 | Opacity_Pattern_Repeat | `#define EFFECT_OPACITY #define PAINT_PATTERN #define REPEAT_PATTERN` | vs16 | `#define HAS_UV0 #define HAS_UV1 #define HAS_RECT #define HAS_TILE` |
| 45 | Opacity_Pattern_MirrorU | `#define EFFECT_OPACITY #define PAINT_PATTERN #define MIRRORU_PATTERN` | vs16 | `#define HAS_UV0 #define HAS_UV1 #define HAS_RECT #define HAS_TILE` |
| 46 | Opacity_Pattern_MirrorV | `#define EFFECT_OPACITY #define PAINT_PATTERN #define MIRRORV_PATTERN` | vs16 | `#define HAS_UV0 #define HAS_UV1 #define HAS_RECT #define HAS_TILE` |
| 47 | Opacity_Pattern_Mirror | `#define EFFECT_OPACITY #define PAINT_PATTERN #define MIRROR_PATTERN` | vs16 | `#define HAS_UV0 #define HAS_UV1 #define HAS_RECT #define HAS_TILE` |
| 48 | Upsample | `#define EFFECT_UPSAMPLE` | vs17 | `#define HAS_COLOR #define HAS_UV0 #define HAS_UV1` |
| 49 | Downsample | `#define EFFECT_DOWNSAMPLE` | vs18 | `#define HAS_UV0 #define HAS_UV1 #define DOWNSAMPLE` |
| 50 | Shadow | `#define EFFECT_SHADOW #define PAINT_SOLID` | vs19 | `#define HAS_COLOR #define HAS_UV1 #define HAS_RECT` |
| 51 | Blur | `#define EFFECT_BLUR #define PAINT_SOLID` | vs13 | `#define HAS_COLOR #define HAS_UV1` |
| 52 | Custom_Effect | — (не поддерживается в этом бэкенде: «Invalid shader effect») | — | — |
