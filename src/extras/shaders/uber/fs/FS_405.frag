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

void DoThresholdAlphaTest(float a, float threshold)
{
    if(a < threshold)
        discard;
}

void DoAlphaTest(float a)
{
    DoThresholdAlphaTest(a, 0.5);
}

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

FSIN vec2 v_tex1;

FSIN vec3 v_eyePos;
FSIN vec3 v_eyeNormal;

void main(void) {

  if ( clipDistance < 0.0 )
      discard;

  mediump vec4 color = texture(tex0, v_tex0);

  color *= v_color;

  DoAlphaTest(color.a);

  FRAGCOLOR(color);

}

