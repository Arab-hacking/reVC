#version 300 es
#define VSIN(index) layout(location = index) in
#define VSOUT out
#define FSIN in
#define pow2(a) ((a) * (a))
#define FRAGCOLOR(c) (fragColor = c)
uniform sampler2D tex0;
uniform mediump vec3 contrastMult;
uniform mediump vec3 contrastAdd;
FSIN mediump vec2 v_tex0;
out highp vec4 fragColor;
void main(void){
   mediump vec4 rast = texture(tex0, v_tex0);
   rast.a = 1.0;
  rast.rgb = rast.rgb * contrastMult + contrastAdd;
   FRAGCOLOR(rast);
}
