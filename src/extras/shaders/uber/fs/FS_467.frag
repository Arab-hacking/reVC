#version 300 es
#define VSIN(index) layout(location = index) in
#define VSOUT out
#define FSIN in
#define pow2(a) ((a) * (a))
#define FRAGCOLOR(c) (fragColor = c)

precision mediump float;
precision mediump int;

uniform sampler2D tex0;

uniform sampler2D tex1; 

uniform mediump float u_emissiveSaturation; 

uniform mediump vec4 u_pbrModelEmissionColorAlpha; 

uniform mediump float u_pbrModelEmissionStrength; 

uniform mediump float u_lightmapMulti; 

uniform mediump vec4 u_fogColor;
out vec4 fragColor;

uniform mediump vec4 u_debugColor;

uniform highp vec3 u_eye;

uniform highp vec3 u_sunPos;

uniform highp vec3 u_sunDir;

uniform highp sampler2DShadow tex5;

FSIN mediump float clipDistance;

FSIN mediump float diffuse;

uniform mediump vec2 u_directionalLightOverride;

FSIN highp vec3 v_worldNormal;

FSIN highp vec3 v_shadowProj;

FSIN float v_fog;

uniform sampler2D tex3;

FSIN highp vec2 v_snowTileUv;

uniform mediump float u_snowCoverAmount;

uniform mediump vec4 u_snowCoverColor;

FSIN vec4 v_color;
FSIN vec2 v_tex0;

FSIN vec3 v_eyePos;
FSIN vec3 v_eyeNormal;

void main(void) {

  if ( clipDistance < 0.0 )
      discard;

  vec4 color = texture(tex0, v_tex0);

float snowStrength = step(u_snowCoverAmount, v_worldNormal.z);
vec4 snowTex = texture(tex3, v_snowTileUv);
color.rgb = mix(color.rgb, snowTex.rgb * u_snowCoverColor.rgb, snowStrength * snowTex.a * u_snowCoverColor.a);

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

  color.rgb = color.rgb * (1.0 - shadow);

    color.rgb = mix(color.rgb, u_fogColor.rgb, v_fog);

if (u_pbrModelEmissionStrength <= 0.0)
{
   vec4 emissiveColor = texture(tex1, v_tex0);
   color.rgb += emissiveColor.rgb * emissiveColor.a * u_emissiveSaturation;
}
else
{
   float emissionStrength = texture(tex1, v_tex0).r * u_pbrModelEmissionStrength;
   vec3 emissionColor = emissionStrength * u_pbrModelEmissionColorAlpha.rgb * mix(vec3(1.0), color.rgb, u_pbrModelEmissionColorAlpha.a);
   color.rgb += emissionColor.rgb * u_emissiveSaturation;
}

  if (u_debugColor.a > 2.5) color.rgb = vec3(0.25, 0.11, 0.08);
  else if (u_debugColor.a > 1.5) color.rgb = normalize(v_eyeNormal) * 0.5 + 0.5;
  else color.rgb = mix(color.rgb, u_debugColor.rgb, u_debugColor.a);

  FRAGCOLOR(color);
}
