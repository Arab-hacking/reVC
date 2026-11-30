#version 300 es
#define VSIN(index) layout(location = index) in
#define EFFECT_SDF
#define PAINT_PATTERN
#define MIRRORU_PATTERN

    #define HAS_UV0 1

    #define HAS_RECT 1
    #define HAS_TILE 1

    #define HAS_UV1 1
    #define HAS_ST1 1
    #define SDF_SCALE 7.96875
    #define SDF_BIAS 0.50196078431
    #define SDF_AA_FACTOR 0.65
    #define SDF_BASE_MIN 0.125
    #define SDF_BASE_MAX 0.25
    #define SDF_BASE_DEV -0.65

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

    in highp vec2 uv1;

    in highp vec2 st1;

    flat in highp vec4 rect;

    flat in highp vec4 tile;

lowp vec4 main_brush(highp vec2 uv);
lowp vec4 main_effect();

////////////////////////////////////////////////////////////////////////////////////////////////////
void main()
{
    /////////////////////////////////////////////////////
    // Fetch paint color and opacity
    /////////////////////////////////////////////////////

            highp vec2 uv = (uv0 - tile.xy) / tile.zw;
                uv.x = abs(uv.x - 2.0 * floor((uv.x - 1.0) / 2.0) - 2.0);
                uv.y = fract(uv.y);
            uv = uv * tile.zw + tile.xy;
            lowp float inside = float(uv == clamp(uv, rect.xy, rect.zw));
            lowp vec4 paint = inside * textureGrad(pattern, uv, dFdx(uv0), dFdy(uv0));
        lowp float opacity_ = cbuffer0_ps[0];

    /////////////////////////////////////////////////////
    // Apply selected effect
    /////////////////////////////////////////////////////

        float distance = SDF_SCALE * (texture(glyphs, uv1).r - SDF_BIAS);
        float gradLen = length(dFdx(st1));
        float scale = 1.0 / gradLen;
        float base = SDF_BASE_DEV * (1.0 - (clamp(scale, SDF_BASE_MIN, SDF_BASE_MAX) - SDF_BASE_MIN) / (SDF_BASE_MAX - SDF_BASE_MIN));
        float range = SDF_AA_FACTOR * gradLen;
        lowp float alpha = smoothstep(base - range, base + range, distance);
        fragColor = (alpha * opacity_) * paint;

}
