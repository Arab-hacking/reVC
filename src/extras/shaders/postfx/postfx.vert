#version 300 es
#define VSIN(index) layout(location = index) in
#define VSOUT out
#define FSIN in
#define pow2(a) ((a) * (a))
#define FRAGCOLOR(c) (fragColor = c)
#define ATTRIB_POS    0
#define ATTRIB_COLOR    2
#define ATTRIB_TEXCOORDS0    5
VSIN(ATTRIB_COLOR)    vec3 in_color;
VSIN(ATTRIB_TEXCOORDS0)    vec2 in_tex0;
VSIN(ATTRIB_POS)    vec4 in_pos;
VSOUT mediump vec2 v_tex0;
void main(void){
   gl_Position = vec4(in_pos.x, in_pos.y, 0.0, 1.0);
   v_tex0 = in_tex0;
}
