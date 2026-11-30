// flags = 1<<14
// ===== VERTEX =====
#version 300 es
#define VSIN(index) layout(location = index) in
#define VSOUT out
#define FSIN in
#define pow2(a) ((a) * (a))
#define FRAGCOLOR(c) (fragColor = c)

precision highp float;
precision highp int;

#define ATTRIB_POS    0
#define ATTRIB_NORMAL      1
#define ATTRIB_COLOR       2
#define ATTRIB_WEIGHTS     3
#define ATTRIB_INDICES     4
#define ATTRIB_TEXCOORDS0  5

VSIN(ATTRIB_POS)    vec3 in_pos;

VSIN(ATTRIB_NORMAL)       vec3 in_normal;
VSIN(ATTRIB_COLOR)         vec4 in_color;
VSIN(ATTRIB_WEIGHTS)       vec4 in_weights;
VSIN(ATTRIB_INDICES)       vec4 in_indices;
VSIN(ATTRIB_TEXCOORDS0)    vec2 in_tex0;

uniform highp mat4 u_proj;
uniform highp mat4 u_view;
uniform highp mat4 u_world;
uniform highp mat4 u_uvMatrix;
uniform mediump vec4 u_materialAmbient;
uniform mediump vec2 u_fogData;
uniform mediump vec4 u_surfProps;    // amb, spec, diff, extra
#define surfAmbient (u_surfProps.x)
#define surfSpecular (u_surfProps.y)
#define surfDiffuse (u_surfProps.z)

uniform highp vec3 u_eye;

VSOUT mediump vec4 v_color;

VSOUT highp vec4 v_ndc;

VSOUT highp vec2 v_tex0;

VSOUT highp vec2 v_textureCoords;

const float tiling = 0.25;

VSOUT highp vec3 v_worldPosition;

VSOUT highp vec3 v_eyePos;
VSOUT highp vec3 v_eyeNormal;

void main(void) {

  highp vec4 Vertex = vec4(0.0, 0.0, 0.0, 0.0);
  highp vec3 Normal = vec3(0.0, 0.0, 0.0);

  Vertex = u_world * vec4(in_pos, 1.0);

  Normal = mat3(u_world) * in_normal;

  vec4 ViewPos = u_view * Vertex;
  gl_Position = u_proj * ViewPos;

  v_worldPosition = Vertex.xyz;

  v_ndc = gl_Position;

  v_textureCoords = vec2(in_pos.x / 2.0 + 0.5, in_pos.y / 2.0 + 0.5) * tiling;

  v_tex0 = (u_uvMatrix * vec4(in_tex0, 0.0, 1.0)).xy;
  v_color = in_color;

  v_eyeNormal = mat3(u_view) * Normal;

  v_eyePos = (u_view * Vertex).xyz;

  v_color.rgb += u_materialAmbient.rgb;
  v_color.a *= u_materialAmbient.a;

  v_color = clamp(v_color, 0.0, 1.0);
}


// ===== FRAGMENT =====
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

uniform sampler2D tex8;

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

  vec4 color = texture(tex0, v_tex0);

  float shadow = 0.0;
  vec2 v_ndc_pxl = (v_ndc.xy/v_ndc.w) / 2.0 + 0.5;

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

  color = mix(color, vec4(0.0, 0.3, 0.5, 0.65), 0.3);

  color = mix(color, v_color, 0.4);

  color.a = max(1.0 - fresnelFactor, 0.4);

  color *= v_color;

  color.rgb = color.rgb * (1.0 - shadow);

  if (u_debugColor.a > 2.5) color.rgb = vec3(0.25, 0.11, 0.08);
  else if (u_debugColor.a > 1.5) color.rgb = normalize(v_eyeNormal) * 0.5 + 0.5;
  else color.rgb = mix(color.rgb, u_debugColor.rgb, u_debugColor.a);

  FRAGCOLOR(color);
}
