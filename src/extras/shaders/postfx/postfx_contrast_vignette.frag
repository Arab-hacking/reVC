#version 300 es
#define VSIN(index) layout(location = index) in
#define VSOUT out
#define FSIN in
#define pow2(a) ((a) * (a))
#define FRAGCOLOR(c) (fragColor = c)
uniform sampler2D tex0;
uniform mediump vec3 contrastMult;
uniform mediump vec3 contrastAdd;
uniform mediump vec3 vignetteParams;
uniform mediump vec4 vignetteColor;
FSIN mediump vec2 v_tex0;
out highp vec4 fragColor;
void main(void){
  mediump vec4 rast = texture(tex0, v_tex0);
  rast.a = 1.0;
  mediump float radius = sqrt(pow2(v_tex0.x - 0.5) * vignetteParams.x + pow2(v_tex0.y - 0.5));
  mediump float fade = clamp(radius * vignetteParams.y + vignetteParams.z, 0.0, 1.0);
  rast.rgb = mix(rast.rgb * contrastMult + contrastAdd, vignetteColor.rgb, fade * vignetteColor.a);
  FRAGCOLOR(rast);
}
