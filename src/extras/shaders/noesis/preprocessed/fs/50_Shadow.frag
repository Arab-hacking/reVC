#version 300 es
#define VSIN(index) layout(location = index) in
#define EFFECT_SHADOW
#define PAINT_SOLID

    #define HAS_COLOR 1

    #define HAS_UV1 1
    #define HAS_RECT 1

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

    flat in highp vec4 rect;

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

        lowp vec4 shadowColor = vec4(cbuffer1_ps[0], cbuffer1_ps[1], cbuffer1_ps[2], cbuffer1_ps[3]);
        vec2 offset = vec2(cbuffer1_ps[4], -cbuffer1_ps[5]);
        vec2 uv = clamp(uv1 - offset, rect.xy, rect.zw);
        lowp float alpha = mix(texture(image, uv).a, texture(shadow, uv).a, cbuffer1_ps[6]);
        lowp vec4 img = texture(image, clamp(uv1, rect.xy, rect.zw));
        fragColor = (img + (1.0 - img.a) * (shadowColor * alpha)) * (opacity_ * paint.a);

}
