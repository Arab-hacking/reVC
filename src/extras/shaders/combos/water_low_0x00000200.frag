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

uniform float u_moveFactor;

FSIN vec4 v_color;
FSIN vec2 v_tex0;

FSIN vec3 v_eyePos;
FSIN vec3 v_eyeNormal;

void main(void) {

  float shadow = 0.0;
  vec2 v_waterTexCoords = v_tex0;

  v_waterTexCoords.x += u_moveFactor;

  v_waterTexCoords.y += u_moveFactor;

  vec4 color = texture(tex0, v_waterTexCoords);

  color = mix(color, vec4(0.2, 0.4, 0.6, 0.75), 0.7);

  color = mix(color, v_color, 0.5);

  FRAGCOLOR(color);
}
