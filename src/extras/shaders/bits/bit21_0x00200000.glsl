// flags = 1<<21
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

VSOUT highp vec3 v_eyePos;
VSOUT highp vec3 v_eyeNormal;

void main(void) {

  highp vec4 Vertex = vec4(0.0, 0.0, 0.0, 0.0);
  highp vec3 Normal = vec3(0.0, 0.0, 0.0);

  Vertex = u_world * vec4(in_pos, 1.0);

  Normal = mat3(u_world) * in_normal;

  vec4 ViewPos = u_view * Vertex;
  gl_Position = u_proj * ViewPos;

  v_ndc = gl_Position;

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

  if (u_debugColor.a > 2.5) color.rgb = vec3(0.25, 0.11, 0.08);
  else if (u_debugColor.a > 1.5) color.rgb = normalize(v_eyeNormal) * 0.5 + 0.5;
  else color.rgb = mix(color.rgb, u_debugColor.rgb, u_debugColor.a);

  FRAGCOLOR(color);
}
