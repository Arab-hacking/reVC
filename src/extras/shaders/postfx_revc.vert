#version 300 es
#define VSIN(index) layout(location = index) in
#define VSOUT out
#define FSIN in
#define pow2(a) ((a) * (a))
#define FRAGCOLOR(c) (fragColor = c)
#define ATTRIB_POS 0
#define ATTRIB_TEXCOORDS0 5

// reVC's Im2D vertices are supplied in screen-space coordinates. Keep librw's
// viewport transform while using the PostFX interface from the shader archive.
uniform vec4 u_xform;
VSIN(ATTRIB_POS) vec4 in_pos;
VSIN(ATTRIB_TEXCOORDS0) vec2 in_tex0;
VSOUT mediump vec2 v_tex0;

void main(void)
{
    gl_Position = in_pos;
    gl_Position.xy = gl_Position.xy * u_xform.xy + u_xform.zw;
    gl_Position.xyz *= gl_Position.w;
    v_tex0 = vec2(in_tex0.x, 1.0 - in_tex0.y);
}
