// flags = 1<<12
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

uniform highp mat4 u_projLight;
uniform highp mat4 u_viewLight;

uniform highp vec3 u_eye;

uniform highp vec3 u_sunDir;

VSOUT mediump vec4 v_color;

VSOUT highp vec2 v_tex0;

VSOUT highp vec3 v_shadowProj;

VSOUT highp vec3 v_eyePos;
VSOUT highp vec3 v_eyeNormal;

void main(void) {

  highp vec4 Vertex = vec4(0.0, 0.0, 0.0, 0.0);
  highp vec3 Normal = vec3(0.0, 0.0, 0.0);

  Vertex = u_world * vec4(in_pos, 1.0);

  Normal = mat3(u_world) * in_normal;

  vec4 ViewPos = u_view * Vertex;
  gl_Position = u_proj * ViewPos;

  vec4 shadowProj = u_projLight * u_viewLight * Vertex;

  mediump float bias = max(0.01 * pow(1.0 - dot(normalize(Normal), normalize(-u_sunDir)), 4.0), 0.0001);
  shadowProj.z -= bias;

  shadowProj /= shadowProj.w;
  v_shadowProj = shadowProj.xyz * 0.5 + 0.5;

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

uniform highp sampler2DShadow tex5;

FSIN highp vec3 v_shadowProj;

FSIN vec4 v_color;
FSIN vec2 v_tex0;

FSIN vec3 v_eyePos;
FSIN vec3 v_eyeNormal;

void main(void) {

  vec4 color = texture(tex0, v_tex0);

  float shadow = 0.0;
  vec2 poissonDisk[4] = vec2[](
  vec2( -0.94201624, -0.39906216 ),
  vec2( 0.94558609, -0.76890725 ),
  vec2( -0.094184101, -0.92938870 ),
  vec2( 0.34495938, 0.29387760 ));

  if(v_shadowProj.x > 1.0 || v_shadowProj.y > 1.0 || v_shadowProj.x < 0.0 || v_shadowProj.y < 0.0)
                    {
                    
                    }

  else {

  float visibility = 0.0;
  for (int i=0;i<4;i++)
  {
      visibility += 0.25 * texture(tex5, vec3(v_shadowProj.x + poissonDisk[i].x * 0.0005, v_shadowProj.y + poissonDisk[i].y * 0.0005, v_shadowProj.z));
  }

  shadow = 0.3 * (1.0 - visibility);

  }

  color *= v_color;

  color.rgb = color.rgb * (1.0 - shadow);

  if (u_debugColor.a > 2.5) color.rgb = vec3(0.25, 0.11, 0.08);
  else if (u_debugColor.a > 1.5) color.rgb = normalize(v_eyeNormal) * 0.5 + 0.5;
  else color.rgb = mix(color.rgb, u_debugColor.rgb, u_debugColor.a);

  FRAGCOLOR(color);
}
