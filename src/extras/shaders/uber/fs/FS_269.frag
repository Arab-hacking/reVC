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

uniform highp sampler2DShadow tex5;

FSIN mediump float clipDistance;

FSIN mediump float diffuse;

uniform mediump vec2 u_directionalLightOverride;

FSIN highp vec3 v_worldPosition;

FSIN highp vec3 v_worldNormal;

FSIN highp vec3 v_shadowProj;

FSIN float v_fog;

uniform sampler2D tex3;

uniform mediump float u_snowEnable;

uniform mediump float u_localInvGamma;

FSIN vec4 v_color;
FSIN vec2 v_tex0;

FSIN vec3 v_eyePos;
FSIN vec3 v_eyeNormal;

void main(void) {

  if ( clipDistance < 0.0 )
      discard;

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

  shadow = max(shadow, 0.3 * mix(1.0, u_directionalLightOverride.y, u_directionalLightOverride.x) * pow((1.0 - diffuse), 24.0));
  color *= v_color;

  vec4 snowColor = texture(tex3, v_tex0);

  color.rgb = mix(color.rgb, snowColor.rgb, snowColor.a * u_snowEnable);

  color.rgb = color.rgb * (1.0 - shadow);

    color.rgb = mix(color.rgb, u_fogColor.rgb, v_fog);

  color.rgb = pow(color.rgb, vec3(u_localInvGamma));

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
