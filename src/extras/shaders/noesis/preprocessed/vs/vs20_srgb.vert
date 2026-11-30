#version 300 es
#define VSIN(index) layout(location = index) in
#define HAS_COLOR
#define HAS_UV0
#define HAS_RECT
#define HAS_IMAGE_POSITION
#define SRGB

VSIN(0) vec2 attr_pos;

    VSIN(1) lowp vec4 attr_color;
    flat out lowp vec4 color;

    VSIN(2) vec2 attr_uv0;
    out vec2 uv0;

    VSIN(5) vec4 attr_rect;
    flat out vec4 rect;

    VSIN(7) vec4 attr_imagePos;
    out vec4 imagePos;

uniform float cbuffer0_vs[16];
uniform float cbuffer1_vs[2];

float SRGBToLinear(float v)
{
    if (v <= 0.04045)
    {
      return v * (1.0 / 12.92);
    }
    else
    {
      return pow( v * (1.0 / 1.055) + 0.0521327, 2.4);
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////////
void main()
{
    gl_Position = vec4(attr_pos, 0, 1) * mat4
    (
        cbuffer0_vs[0], cbuffer0_vs[1], cbuffer0_vs[2], cbuffer0_vs[3],
        cbuffer0_vs[4], cbuffer0_vs[5], cbuffer0_vs[6], cbuffer0_vs[7],
        cbuffer0_vs[8], cbuffer0_vs[9], cbuffer0_vs[10], cbuffer0_vs[11],
        cbuffer0_vs[12], cbuffer0_vs[13], cbuffer0_vs[14], cbuffer0_vs[15]
    );

    color.r = SRGBToLinear(attr_color.r);
    color.g = SRGBToLinear(attr_color.g);
    color.b = SRGBToLinear(attr_color.b);
    color.a = attr_color.a;

        uv0 = attr_uv0;

    rect = attr_rect;

    imagePos = attr_imagePos;
}
