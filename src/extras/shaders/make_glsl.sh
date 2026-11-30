#!/bin/sh
set -eu

for i in *.vert *.frag; do
    [ -f "$i" ] || continue
    echo "$i"
    sh ./makeinc_glsl.sh "$i"
done

# Standalone GLSL ES 3.00 assets retain their archived preambles. They are
# compiled as complete shader strings (not concatenated with librw headers).
sh ./makeinc_glsl.sh postfx/postfx.vert postfx obj/postfx_vert.inc
sh ./makeinc_glsl.sh postfx/postfx_contrast.frag postfx_contrast obj/postfx_contrast_frag.inc
sh ./makeinc_glsl.sh postfx/postfx_contrast_outline.frag postfx_contrast_outline obj/postfx_contrast_outline_frag.inc
sh ./makeinc_glsl.sh postfx/postfx_contrast_vignette.frag postfx_contrast_vignette obj/postfx_contrast_vignette_frag.inc
sh ./makeinc_glsl.sh postfx/postfx_gauss_blur5x5.frag postfx_gauss_blur5x5 obj/postfx_gauss_blur5x5_frag.inc
sh ./makeinc_glsl.sh postfx_revc.vert postfx_revc obj/postfx_revc_vert.inc
