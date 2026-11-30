#version 300 es
#define VSIN(index) layout(location = index) in
#define EFFECT_BLUR
#define PAINT_SOLID

    #define HAS_COLOR 1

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

    flat in lowp vec4 color;

    in highp vec2 uv1;

lowp vec4 main_brush(highp vec2 uv);
lowp vec4 main_effect();

////////////////////////////////////////////////////////////////////////////////////////////////////
void main()
{
    /////////////////////////////////////////////////////
    // Fetch paint color and opacity
    /////////////////////////////////////////////////////
        lowp vec4 paint = color;
        lowp float opacity_ = 1.0;

    /////////////////////////////////////////////////////
    // Apply selected effect
    /////////////////////////////////////////////////////

        fragColor = mix(texture(image, uv1), texture(shadow, uv1), cbuffer1_ps[0]) * (opacity_ * paint.a);

}
