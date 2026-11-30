#version 300 es
#define VSIN(index) layout(location = index) in
#define EFFECT_PATH_AA
#define PAINT_PATTERN
#define MIRRORV_PATTERN

    #define HAS_UV0 1

    #define HAS_RECT 1
    #define HAS_TILE 1

    #define HAS_COVERAGE 1

precision mediump float;

uniform float cbuffer0_ps[8];
uniform float cbuffer1_ps[128];

uniform sampler2D pattern;
uniform sampler2D ramps;
uniform sampler2D image;
uniform sampler2D glyphs;
uniform sampler2D shadow;

out lowp vec4 fragColor;

    in highp vec2 uv0;

    flat in highp vec4 rect;

    flat in highp vec4 tile;

    in lowp float coverage;

lowp vec4 main_brush(highp vec2 uv);
lowp vec4 main_effect();

////////////////////////////////////////////////////////////////////////////////////////////////////
void main()
{
    /////////////////////////////////////////////////////
    // Fetch paint color and opacity
    /////////////////////////////////////////////////////

            highp vec2 uv = (uv0 - tile.xy) / tile.zw;
                uv.x = fract(uv.x);
                uv.y = abs(uv.y - 2.0 * floor((uv.y - 1.0) / 2.0) - 2.0);
            uv = uv * tile.zw + tile.xy;
            lowp float inside = float(uv == clamp(uv, rect.xy, rect.zw));
            lowp vec4 paint = inside * textureGrad(pattern, uv, dFdx(uv0), dFdy(uv0));
        lowp float opacity_ = cbuffer0_ps[0];

    /////////////////////////////////////////////////////
    // Apply selected effect
    /////////////////////////////////////////////////////

        fragColor = (opacity_ * coverage) * paint;

}
