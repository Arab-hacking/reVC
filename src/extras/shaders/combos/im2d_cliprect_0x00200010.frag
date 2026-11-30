#version 300 es
#define VSIN(index) layout(location = index) in
#define VSOUT out
#define FSIN in
#define pow2(a) ((a) * (a))
#define FRAGCOLOR(c) (fragColor = c)

precision mediump float;
precision mediump int;

uniform sampler2D tex0;

uniform mediump vec4 u_fogColor;
out vec4 fragColor;

uniform mediump vec4 u_debugColor;

uniform highp vec3 u_eye;

uniform highp vec3 u_sunPos;

uniform highp vec3 u_sunDir;

FSIN highp vec4 v_ndc;

uniform mediump vec4 u_clipRectangleInner;

uniform mediump vec4 u_clipRectangleOuter;

FSIN vec4 v_color;
FSIN vec2 v_tex0;

FSIN vec3 v_eyePos;
FSIN vec3 v_eyeNormal;

void main(void) {

  vec4 color = texture(tex0, v_tex0);

  float shadow = 0.0;
  vec2 v_ndc_pxl = (v_ndc.xy/v_ndc.w) / 2.0 + 0.5;

  color *= v_color;

  color.rgb = color.rgb * (1.0 - shadow);

if (u_clipRectangleOuter.x < u_clipRectangleInner.x)
  color.a *= smoothstep(u_clipRectangleOuter.x, u_clipRectangleInner.x, v_ndc_pxl.x);
if (u_clipRectangleInner.z < u_clipRectangleOuter.z)
  color.a *= (1.0 - smoothstep(u_clipRectangleInner.z, u_clipRectangleOuter.z, v_ndc_pxl.x));
if (u_clipRectangleOuter.y < u_clipRectangleInner.y)
  color.a *= smoothstep(u_clipRectangleOuter.y, u_clipRectangleInner.y, v_ndc_pxl.y);
if (u_clipRectangleInner.w < u_clipRectangleOuter.w)
  color.a *= (1.0 - smoothstep(u_clipRectangleInner.w, u_clipRectangleOuter.w, v_ndc_pxl.y));

  FRAGCOLOR(color);
}
