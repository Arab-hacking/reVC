#version 300 es
#define VSIN(index) layout(location = index) in
#define EFFECT_OPACITY
#define PAINT_RADIAL

    #define HAS_UV0 1

    #define HAS_UV1 1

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

lowp vec4 main_brush(highp vec2 uv);
lowp vec4 main_effect();

////////////////////////////////////////////////////////////////////////////////////////////////////
void main()
{
    /////////////////////////////////////////////////////
    // Fetch paint color and opacity
    /////////////////////////////////////////////////////

        float dd = cbuffer0_ps[4] * uv0.x - cbuffer0_ps[5] * uv0.y;
        float u = cbuffer0_ps[0] * uv0.x + cbuffer0_ps[1] * uv0.y + cbuffer0_ps[2] * 
            sqrt(uv0.x * uv0.x + uv0.y * uv0.y - dd * dd);
        lowp vec4 paint = texture(ramps, vec2(u, cbuffer0_ps[6]));
        lowp float opacity_ = cbuffer0_ps[3];

    /////////////////////////////////////////////////////
    // Apply selected effect
    /////////////////////////////////////////////////////

        fragColor = texture(image, uv1) * (opacity_ * paint.a);

}
