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

FSIN mediump float clipDistance;

FSIN mediump float diffuse;

uniform mediump vec2 u_directionalLightOverride;

FSIN highp vec3 v_worldPosition;

FSIN highp vec3 v_shadowProj;

uniform mediump vec3 u_skySunDir;

uniform mediump vec3 u_skyColor;

uniform mediump vec3 u_skyTopColor;

uniform mediump vec3 u_skyUnderColor;

uniform mediump vec3 u_sunColor;

uniform mediump vec4 u_cloudsColor;

uniform mediump vec4 u_cloudsTopColor;

uniform sampler2D tex1;

FSIN float v_fog;

FSIN vec4 v_color;
FSIN vec2 v_tex0;

FSIN vec3 v_eyePos;
FSIN vec3 v_eyeNormal;

void main(void) {

mediump vec3 eyeToVertex = normalize(u_eye - v_worldPosition);

mediump vec3 normals = texture(tex1, v_tex0).rgb;

normals = normalize(normals * 2.0 - 1.0);

mediump float cloudDensity = texture(tex0, v_tex0).g;

mediump float cloudLighting = max(dot(u_skySunDir, normals), 0.0);

mediump float blendSkyBottomTop = dot(eyeToVertex, vec3(0.0, 0.0, 1.0));

mediump vec3 color = mix(u_skyColor, u_skyTopColor, abs(blendSkyBottomTop));

color = mix(color, u_skyUnderColor, (clamp(blendSkyBottomTop, 0.0, 0.2) * 5.0));

highp float coef = max(dot(u_skySunDir, eyeToVertex), 0.0);

coef = max(coef - 0.995, 0.0) * 200.0;

mediump vec3 cloudColor = mix(u_cloudsColor.rgb, u_cloudsTopColor.rgb, cloudLighting);

color = mix(cloudColor, color, cloudDensity);

color = mix(color, u_sunColor, coef * cloudDensity);

FRAGCOLOR(vec4(color, 1.0));

}

