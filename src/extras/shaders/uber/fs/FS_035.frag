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

uniform sampler2D tex8;

uniform sampler2D tex4;

FSIN highp vec4 v_ndc;

uniform sampler2D tex6;

FSIN highp vec2 v_textureCoords;

const float waveStrength = 0.015;

FSIN highp vec3 v_worldPosition;

FSIN vec4 v_color;
FSIN vec2 v_tex0;

FSIN vec3 v_eyePos;
FSIN vec3 v_eyeNormal;

void main(void) {

  float shadow = 0.0;
  vec2 v_ndc_pxl = (v_ndc.xy/v_ndc.w) / 2.0 + 0.5;

  vec2 v_waterTexCoords = v_tex0;

  v_waterTexCoords.x += u_moveFactor;

  v_waterTexCoords.y += u_moveFactor;

  vec4 color = texture(tex0, v_waterTexCoords);

  float moveFactorDist = u_moveFactor * 3.0f;

  vec2 distortion1 = (texture(tex6, vec2(v_textureCoords.x + moveFactorDist, v_textureCoords.y)).rg * 2.0 - 1.0) * waveStrength;

  vec2 distortion2 = (texture(tex6, vec2(-v_textureCoords.x + moveFactorDist, v_textureCoords.y + moveFactorDist)).rg * 2.0 - 1.0) * waveStrength;

  vec2 totalDistortion = distortion1 + distortion2;

  vec2 v_reflectTexCoords = vec2(v_ndc_pxl.x, 1.0 - v_ndc_pxl.y);

  v_reflectTexCoords += totalDistortion;

  v_reflectTexCoords = clamp(v_reflectTexCoords, 0.001, 0.999);

  vec4 reflectColour = texture(tex8, v_reflectTexCoords);

  color = mix(color, reflectColour, 0.8);

  vec3 viewVec = normalize(u_eye - v_worldPosition);

  mediump float fresnelFactor = abs(dot(viewVec, vec3(0.0, 0.0, 1.0)));

  fresnelFactor = pow(fresnelFactor, 0.5);

  vec2 v_refractTexCoords = vec2(v_ndc_pxl.x, v_ndc_pxl.y);

  v_refractTexCoords += totalDistortion;

  v_refractTexCoords = clamp(v_refractTexCoords, 0.001, 0.999);

  vec4 refractColour = texture(tex4, v_refractTexCoords);

  color = mix(color, refractColour, fresnelFactor);

  color = mix(color, vec4(0.0, 0.3, 0.5, 1.0), 0.15);

  color = mix(color, v_color, 0.3);

  FRAGCOLOR(color);
}
