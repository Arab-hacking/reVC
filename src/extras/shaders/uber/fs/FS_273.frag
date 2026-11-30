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

}

