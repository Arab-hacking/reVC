// flags = 1<<6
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

VSOUT highp vec2 v_tex0;

VSOUT highp vec3 v_worldPosition;

VSOUT highp vec3 v_worldNormal;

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

  v_worldNormal = normalize(Normal);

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

uniform sampler2D tex2;

uniform float u_envMapCoef;

FSIN highp vec3 v_worldPosition;

FSIN highp vec3 v_worldNormal;

FSIN vec4 v_color;
FSIN vec2 v_tex0;

FSIN vec3 v_eyePos;
FSIN vec3 v_eyeNormal;

void main(void) {

  vec4 color = texture(tex0, v_tex0);

  float shadow = 0.0;
  color *= v_color;

  color.rgb = color.rgb * (1.0 - shadow);

  highp vec3 viewVec = normalize(v_worldPosition - u_eye);

  highp vec3 Out_Refl = reflect(viewVec, v_worldNormal);

vec2 ReflPos = normalize(Out_Refl.xy) * (Out_Refl.z * 0.5 + 0.5);

ReflPos = (ReflPos * vec2(0.5,0.5)) + vec2(0.5,0.5);

  vec3 envmap = texture(tex2, vec2(ReflPos.x, ReflPos.y)).rgb;

highp vec3 lightDir   = normalize(u_sunPos - v_worldPosition);
highp vec3 viewDir    = normalize(u_eye - v_worldPosition);
highp vec3 halfwayDir = normalize(lightDir + viewDir);

vec3 u_sunLightingColor = vec3(0.2, 0.2, 0.2);

float spec = pow(max(dot(normalize(v_worldNormal), halfwayDir), 0.0), 50.0);
vec3 specular = u_sunLightingColor * spec * 0.4;

highp float diffuseCoef = max(dot(normalize(v_worldNormal), lightDir), 0.0);

vec3 diffuseVec = diffuseCoef * diffuse * u_sunLightingColor;

  highp float fresnelFactor = 1.0 - abs(dot(-viewVec, v_worldNormal));

  fresnelFactor = pow(fresnelFactor, 3.5);

  fresnelFactor = clamp(fresnelFactor, 0.15, 0.7);

envmap.rgb = pow(envmap.rgb, vec3(0.8));

envmap.rgb = envmap.rgb * fresnelFactor * u_envMapCoef;

color.rgb += (diffuseVec + specular + envmap.rgb);

  if (u_debugColor.a > 2.5) color.rgb = vec3(0.25, 0.11, 0.08);
  else if (u_debugColor.a > 1.5) color.rgb = normalize(v_eyeNormal) * 0.5 + 0.5;
  else color.rgb = mix(color.rgb, u_debugColor.rgb, u_debugColor.a);

  FRAGCOLOR(color);
}
