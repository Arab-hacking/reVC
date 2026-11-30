#version 300 es
#define VSIN(index) layout(location = index) in
#define EFFECT_DOWNSAMPLE

    #define HAS_UV0 1
    #define HAS_UV1 1
    #define HAS_UV2 1
    #define HAS_UV3 1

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

    in highp vec2 uv2;

    in highp vec2 uv3;

lowp vec4 main_brush(highp vec2 uv);
lowp vec4 main_effect();

////////////////////////////////////////////////////////////////////////////////////////////////////
void main()
{
    /////////////////////////////////////////////////////
    // Fetch paint color and opacity
    /////////////////////////////////////////////////////

    /////////////////////////////////////////////////////
    // Apply selected effect
    /////////////////////////////////////////////////////

        fragColor = (texture(pattern, uv0) + texture(pattern, uv1) + texture(pattern, uv2) + texture(pattern, uv3)) * 0.25;

}
