#ifdef USE_UBOS
layout(std140) uniform State
{
	vec2 u_alphaRef;
	vec4  u_fogData;
	vec4  u_fogColor;
};
#else
uniform vec4 u_alphaRef;

uniform vec4  u_fogData;
uniform vec4  u_fogColor;
#endif

#define u_fogStart (u_fogData.x)
#define u_fogEnd (u_fogData.y)
#define u_fogRange (u_fogData.z)
#define u_fogDisable (u_fogData.w)

// --- Shaders For BLAYZ RUSSIA PC: PBR + Sun Shadow + Sky SH + ACES ---
uniform vec4 u_surfProps;	// x: amb, y: spec, z: diff, w: +1 prelit, +2 unlit
uniform vec4 u_eye;		// xyz: camera world position
uniform vec4 u_sunDir;		// xyz: direction TO the sun
uniform vec4 u_sunMaterial;	// rgb: directional timecycle colour, a: shadow strength
uniform vec4 u_atmosphere;	// x: enabled, y: clouds, z: fogginess, w: dayNightBalance
uniform vec4 u_skyAmbient;	// rgb: sky ambient colour, a: ACES whitePoint
uniform vec4 u_localInvGamma;	// x: gamma exponent
uniform mat4 u_shadowMatrix;	// directional sun lightProj * lightView (legacy single-cascade)
uniform vec4 u_shadowParams;	// x: strength, y: 1/mapSize, z: normalBias, w: fadeRadius
uniform mat4 u_csmMatrices[3];	// per-cascade lightProj * lightView
uniform vec4 u_csmParams[3];	// x: region scale Y, y: region offset Y, z: normal offset (world m), w: depth-texel NDC
uniform vec4 u_csmSplits;	// x,y: cascade split distances (world), w: cascade count
uniform vec4 u_sceneLightPosRad[8]; // xyz: world pos, w: radius
uniform vec4 u_sceneLightColor[8];  // rgb: linear intensity
uniform vec4 u_sceneLightDir[8];    // xyz: cone dir, w: >0.5 for directional spotlight
uniform vec4 u_colorGrade[3];       // 3x4 RGB grading matrix from data/colorcycle.dat
uniform vec4 u_colorInterp;         // x: night factor [0..1]
uniform vec4 u_clipPlane;           // xyz: plane normal, w: plane offset (for RT water reflection)
uniform vec4 u_lightmapMulti;       // x: BR lightmap multiplier
uniform vec4 u_snowParams;          // x: tileMult, y: amount, z: enable
uniform vec4 u_snowColor;           // rgba: snow tint & alpha
uniform vec4 u_skyUnderColor;       // rgba: horizon-below colour
uniform vec4 u_emissiveColorAlpha;  // rgb: emissive color, a: 1 if emissionTex bound on tex2
uniform vec4 u_emissiveStrength;    // x: strength, y: 1 if lightMapTex bound on tex4, z: noSnow, w: smoothAlpha
uniform vec4 u_emissiveSaturation;  // x: emissive saturation
uniform vec4 u_envMapCoef;          // x: reflection coefficient
uniform vec4 u_postfxVignette;      // x: aspectSq, y: scaleY, z: biasZ, w: vigAlpha
uniform vec4 u_postfxContrast;      // rgb: vigColor, w: >0.5 to apply u_colorGrade inline
uniform sampler2D tex3;		// BR snow texture
uniform sampler2D tex5;		// directional sun shadow depth map

#define BR_PI 3.14159265
#define BR_INV_PI 0.318309886
#define BR_INV_MIN_IOR 50.0
#define BR_DEFAULT_REFLECTANCE 0.5
#define BR_REFLECTANCE_MAX_AMP 0.16
#define BR_MIN_PBR_ALBEDO 0.04

float br_pow2(float v) { return v * v; }
float br_pow4(float v) { float v2 = v * v; return v2 * v2; }
float br_pow5(float v) { float v2 = v * v; return v2 * v2 * v; }
float br_saturate(float v) { return clamp(v, 0.0, 1.0); }
vec3 br_saturate3(vec3 v) { return clamp(v, 0.0, 1.0); }
float br_luminance(vec3 col) { return dot(col, vec3(0.299, 0.587, 0.114)); }

// Mirror of header.vert: fragment paths (neoVehicle legacy branch) call this too,
// and a frag shader never sees the vertex header. Keep both bodies in sync.
vec3 HemisphereAmbientVS(vec3 N, vec3 amb)
{
	float h = clamp(N.z * 0.5 + 0.5, 0.0, 1.0);
	return amb * mix(0.62, 1.0, h);
}

// ColorCorrectionCommon.glsl: exact sRGB -> linear transfer
vec4 BR_SRGBtoLINEAR(vec4 srgbIn)
{
	vec3 c = max(srgbIn.xyz, vec3(0.0));
	vec3 bLess = step(vec3(0.04045), c);
	vec3 linOut = mix(c / vec3(12.92), pow((c + vec3(0.055)) / vec3(1.055), vec3(2.4)), bLess);
	return vec4(linOut, srgbIn.w);
}

vec3 BR_SRGBtoLINEAR(vec3 srgbIn)
{
	return BR_SRGBtoLINEAR(vec4(srgbIn, 1.0)).rgb;
}

// ColorCorrectionCommon.glsl: Stephen Hill RRT+ODT ACES with whitePoint normalization
vec3 BR_Aces(vec3 color, float whitePoint)
{
	const float exposure_bias = 1.8;
	const float A = 0.0245786;
	const float B = 0.000090537;
	const float C = 0.983729;
	const float D = 0.432951;
	const float E = 0.238081;

	vec3 c = max(color, vec3(0.0)) * exposure_bias;
	vec3 rrt = vec3(
		dot(c, vec3(0.59719, 0.35458, 0.04823)),
		dot(c, vec3(0.07600, 0.90834, 0.01566)),
		dot(c, vec3(0.02840, 0.13383, 0.83777)));
	vec3 ct = max((rrt * (rrt + A) - B) / (rrt * (C * rrt + D) + E), vec3(0.0));
	vec3 odt = vec3(
		dot(ct, vec3( 1.60475, -0.53108, -0.07367)),
		dot(ct, vec3(-0.10208,  1.10813, -0.00605)),
		dot(ct, vec3(-0.00327, -0.07276,  1.07602)));

	float wp = max(whitePoint, 1.0) * exposure_bias;
	float wt = max((wp * (wp + A) - B) / (wp * (C * wp + D) + E), 1.0e-4);
	return max(odt / wt, vec3(0.0));
}

vec3 BR_ApplyColorGradeMatrix(vec3 c)
{
	vec4 v = vec4(clamp(c, 0.0, 1.0), 1.0);
	vec3 graded = vec3(
		dot(u_colorGrade[0], v),
		dot(u_colorGrade[1], v),
		dot(u_colorGrade[2], v));
	if(u_atmosphere.x > 0.5 && u_atmosphere.x < 1.5){
		vec3 damped = mix(graded, c + (graded - c) * 0.28, step(c, graded));
		vec3 pos = max(damped, vec3(0.0));
		vec3 over = max(pos - vec3(0.84), vec3(0.0));
		return clamp(min(pos, vec3(0.84)) + over / (vec3(1.0) + over * 3.5), 0.0, 1.0);
	}
	return clamp(graded, 0.0, 1.0);
}

vec3 BR_TonemapAces(vec3 hdrLinear, float whitePoint, float gamma)
{
	vec3 mapped = BR_Aces(hdrLinear, whitePoint);
	vec3 ldr = pow(max(mapped, vec3(0.0)), vec3((1.0 / max(gamma, 0.1)) * u_localInvGamma.x));
	if(u_postfxContrast.w > 0.5)
		ldr = BR_ApplyColorGradeMatrix(ldr);
	return ldr;
}

void BR_CheckClipPlane(vec3 worldPos)
{
	if(dot(u_clipPlane.xyz, u_clipPlane.xyz) > 0.001){
		if(dot(vec4(worldPos, 1.0), u_clipPlane) < 0.0)
			discard;
	}
}

vec3 BR_ApplySnow(vec3 baseCol, vec3 worldPos, vec3 worldNormal, float noSnow)
{
	if(u_snowParams.z < 0.5 || noSnow > 0.5)
		return baseCol;
	float up = smoothstep(0.35, 0.85, worldNormal.z);
	float snowCov = clamp(u_snowParams.y, 0.0, 1.0) * up;
	if(snowCov <= 0.001)
		return baseCol;
	vec2 snowUV = worldPos.xy * (0.125 * max(u_snowParams.x, 0.1));
	vec3 snowTex = texture(tex3, snowUV).rgb;
	float lum = dot(snowTex, vec3(0.299, 0.587, 0.114));
	vec3 snowCol = mix(u_snowColor.rgb, snowTex * u_snowColor.rgb * 1.25, step(0.01, lum));
	return mix(baseCol, snowCol, snowCov * u_snowColor.a);
}

float BR_EvalEmissiveNightScale(void)
{
	if(u_emissiveStrength.z > 0.5)
		return 1.0;
	return max(clamp(u_atmosphere.w, 0.0, 1.0), clamp(u_colorInterp.x, 0.0, 1.0));
}

vec3 BR_EvalEmissiveContribution(vec3 baseTexSrgb, vec3 emTexSample)
{
	if(u_emissiveStrength.x <= 0.001)
		return vec3(0.0);
	float nightScale = BR_EvalEmissiveNightScale();
	if(nightScale <= 0.001)
		return vec3(0.0);
	vec3 src = u_emissiveColorAlpha.a > 0.5 ? emTexSample : baseTexSrgb;
	float lum = br_luminance(src);
	vec3 sat = mix(vec3(lum), src, clamp(u_emissiveSaturation.x, 0.0, 2.5));
	return sat * u_emissiveColorAlpha.rgb * (u_emissiveStrength.x * nightScale);
}

float AtmosphereVisibility(vec3 worldPos, float oldVisibility)
{
	if(u_atmosphere.x < 0.5 || u_fogDisable > 0.5 || u_fogEnd <= u_fogStart)
		return oldVisibility;
	float d = length(worldPos - u_eye.xyz);
	float span = max(u_fogEnd - u_fogStart, 1.0);
	float t = clamp((d - u_fogStart) / span, 0.0, 1.0);
	float weather = clamp(0.7*clamp(u_atmosphere.y, 0.0, 1.0) +
	                      0.6*clamp(u_atmosphere.z, 0.0, 1.0), 0.0, 1.0);
	float density = 1.0 + 1.2*weather;
	float curved = (1.0 - exp(-density*t)) / (1.0 - exp(-density));
	float aboveEye = clamp((worldPos.z - u_eye.z) / span, 0.0, 1.0);
	float weight = 0.6*(1.0 - 0.35*aboveEye);
	return 1.0 - mix(t, curved, weight);
}

vec3 ResolveWorldNormal(vec3 worldPos, vec3 worldNormal, out float hasVertNormal)
{
	float normalLength2 = dot(worldNormal, worldNormal);
	if(normalLength2 > 1.0e-6){
		hasVertNormal = 1.0;
		return worldNormal * inversesqrt(normalLength2);
	}
	hasVertNormal = 0.0;
#ifndef GL2
	vec3 dx = dFdx(worldPos);
	vec3 dy = dFdy(worldPos);
	vec3 ng = cross(dx, dy);
	float ng2 = dot(ng, ng);
	if(ng2 > 1.0e-12){
		vec3 N = ng * inversesqrt(ng2);
		if(dot(N, u_eye.xyz - worldPos) < 0.0)
			N = -N;
		return N;
	}
#endif
	return vec3(0.0, 0.0, 1.0);
}

// Cascade-aware sun shadows: the cascade is picked by camera distance, each
// cascade owns a horizontal strip of the shared map, PCF is a 16-tap
// golden-angle (Poisson-style) disc with per-pixel rotation, and the depth
// bias is slope-scaled. Neighbouring cascades cross-fade over the last15%
// of each slice so the resolution/bias change at a split is never a seam.
//
// One cascade's PCF lookup. Returns raw visibility [0..1]; edgeFade is the
// cascade-box border fade (0 at the very edge,1 well inside).
float SampleCascadePCF(int cascade, vec3 worldPos, vec3 N, vec3 L, float slope,
                       out float edgeFade)
{
	// Analytic bias: normal offset (world metres, k texels per cascade —
	// tightest on cascade0 so contact shadows start exactly at the contact
	// point) plus a light-aligned term for grazing surfaces (hoods, curbs).
	vec3 biasedPos = worldPos + N * (u_csmParams[cascade].z * (0.45 + 1.15 * slope))
	                          + L * (u_csmParams[cascade].z * 0.35);
	vec4 sc = u_csmMatrices[cascade] * vec4(biasedPos, 1.0);
	vec3 proj = (sc.xyz / max(sc.w, 1.0e-5)) * 0.5 + 0.5;
	vec2 edge = abs(proj.xy * 2.0 - 1.0);
	float maxEdge = max(edge.x, edge.y);
	if(maxEdge >= 0.995 || proj.z <= 0.0005 || proj.z >= 0.9995){
		edgeFade = 0.0;
		return 1.0;
	}
	edgeFade = smoothstep(0.995, 0.80, maxEdge);

	// Map the cascade's NDC into its strip of the shared shadow map.
	vec2 uv = vec2(proj.x, u_csmParams[cascade].y + proj.y * u_csmParams[cascade].x);

	// Depth bias in NDC = this cascade's depth-texel size scaled by slope:
	// constant for flat ground, grows on grazing surfaces where acne lives.
	float depthBias = u_csmParams[cascade].w * (1.0 + 2.5 * slope);
	float zRef = proj.z - depthBias;

	float ang = 6.2831853 * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
	float cs = cos(ang);
	float sn = sin(ang);
	mat2 rot = mat2(cs, sn, -sn, cs);

	// Per-cascade PCF radius in texels: tight silhouette near the player,
	// progressively softer with distance.
	float radiusTexels = cascade == 0 ? 1.25 : (cascade == 1 ? 1.75 : 2.5);
	// Strip texels are square in the world but not in full-map UV: X spans
	// the whole map width, Y only this cascade's strip -> un-scale Y so the
	// kernel stays isotropic (was Y-under-blurred before).
	vec2 texelUv = vec2(u_shadowParams.y,
	                    u_shadowParams.y / max(u_csmParams[cascade].x, 1.0e-6));
	vec2 rad2 = max(texelUv * radiusTexels, vec2(0.0005));

	// 16-tap golden-angle disc (Poisson-style distribution), rotated per pixel.
	float vis = 0.0;
	for(int t = 0; t < 16; t++){
		float ft = float(t) + 0.5;
		float r = sqrt(ft * (1.0 / 16.0));
		float a = ft * 2.39996323;
		vec2 off = rot * vec2(cos(a), sin(a)) * r;
		vis += (zRef <= texture(tex5, uv + off * rad2).r) ? 1.0 : 0.0;
	}
	return vis * (1.0 / 16.0);
}

float SampleSunShadow(vec3 worldPos, vec3 N)
{
	float sunLen2 = dot(u_sunDir.xyz, u_sunDir.xyz);
	vec3 L = sunLen2 > 1.0e-6 ? u_sunDir.xyz * inversesqrt(sunLen2) : vec3(0.0, 0.0, 1.0);
	float ndotl = clamp(dot(N, L), 0.0, 1.0);
	float slope = 1.0 - ndotl;

	if(u_shadowParams.x <= 0.001 || u_csmSplits.w < 0.5)
		return 1.0;

	float camDist = length(worldPos - u_eye.xyz);
	int cascade = camDist < u_csmSplits.x ? 0 : (camDist < u_csmSplits.y ? 1 : 2);
	if(float(cascade) >= u_csmSplits.w)
		return 1.0;

	float strength = clamp(u_shadowParams.x, 0.0, 1.0);
	float edgeFadeP;
	float visP = SampleCascadePCF(cascade, worldPos, N, L, slope, edgeFadeP);
	float outVis = mix(1.0, visP, strength * edgeFadeP);

	// Cross-fade into the next cascade over the last15% of this slice.
	float splitLo = cascade == 0 ? 1.0 : (cascade == 1 ? u_csmSplits.x : u_csmSplits.y);
	float splitHi = cascade == 0 ? u_csmSplits.x : (cascade == 1 ? u_csmSplits.y : u_csmSplits.z);
	if(float(cascade + 1) < u_csmSplits.w){
		float band = mix(splitLo, splitHi, 0.85);
		float blend = smoothstep(band, splitHi, camDist);
		if(blend > 0.0){
			float edgeFadeN;
			float visN = SampleCascadePCF(cascade + 1, worldPos, N, L, slope, edgeFadeN);
			float outN = mix(1.0, visN, strength * edgeFadeN);
			outVis = mix(outVis, outN, blend);
		}
	}
	return outVis;
}

// --- pbr/ModelsBRDF.glsl & pbr/RoughMip.glsl & pbr/LightMaterialGBufFS.glsl ---

// ModelsBRDF.glsl: PI division is included in sunDirectColor / sunAmbientColor (BR_INV_PI).
vec3 BR_DiffuseBurleyFixed(vec3 diffuseColor, float linearRoughness, float NoV, float NoL, float VoH)
{
	float energyFactor = (0.45 * linearRoughness - 0.475) * linearRoughness + 1.0;
	float FD90 = 2.0 * VoH * VoH * linearRoughness + 0.5;
	float FD90Inv = FD90 - 1.0;
	float FdV = 1.0 + FD90Inv * br_pow5(1.0 - NoV);
	float FdL = 1.0 + FD90Inv * br_pow5(1.0 - NoL);
	return diffuseColor * (FdV * FdL * energyFactor);
}

float BR_DistributionGGX(float ggxAlpha, float NoH)
{
	float alpha2 = ggxAlpha * ggxAlpha;
	float d = (NoH * alpha2 - NoH) * NoH + 1.0;
	return alpha2 / max(1.0e-7, d * d);
}

float BR_GeometrySmithCorrelated(float ggxAlpha, float NoV, float NoL)
{
	float a2 = br_pow2(ggxAlpha);
	float gv = NoL * sqrt(NoV * (NoV - NoV * a2) + a2);
	float gl = NoV * sqrt(NoL * (NoL - NoL * a2) + a2);
	return 0.5 / max(1.0e-6, gv + gl);
}

vec3 BR_FresnelSchlick(vec3 specularColor, float VoH)
{
	float Fc = br_pow5(1.0 - VoH);
	return vec3(br_saturate(BR_INV_MIN_IOR * specularColor.g) * Fc) + (1.0 - Fc) * specularColor;
}

float BR_FoliageBRDFSSS(float NoL, vec3 view, vec3 lightDir)
{
	float LdotNBack = -NoL;
	float diffuseWrap = 0.6;
	float backDiff = br_saturate(LdotNBack * (diffuseWrap * diffuseWrap) + (1.0 - diffuseWrap) * diffuseWrap);
	float EdotL = br_saturate(dot(view, -lightDir));
	float PowEdotL = br_pow4(EdotL) * (9.0 / (2.0 * BR_PI));
	return mix(backDiff, PowEdotL, 0.5);
}

vec3 BR_StandardBRDF(
	float NoV, float NoL, vec3 baseDiffuseColor, float ggxAlpha, float linearRoughness,
	vec3 specularColor, float specularStrength, vec3 lightDir, vec3 view, vec3 normal)
{
	vec3 halfSum = view + lightDir;
	vec3 H = halfSum * inversesqrt(max(dot(halfSum, halfSum), 1.0e-6));
	float NoH = br_saturate(dot(normal, H));
	float VoH = br_saturate(dot(view, H));
	vec3 diffuse = BR_DiffuseBurleyFixed(baseDiffuseColor, linearRoughness, NoV, NoL, VoH);
	float specDG = BR_DistributionGGX(ggxAlpha, NoH) * BR_GeometrySmithCorrelated(ggxAlpha, NoV, NoL) * specularStrength;
	vec3 F = BR_FresnelSchlick(specularColor, VoH);
	return (diffuse + F * specDG) * NoL;
}

vec3 BR_GetEnvBRDFApprox(vec3 specularColor, float linearRoughness, float NoV)
{
	vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
	vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
	vec4 r = linearRoughness * c0 + c1;
	float a004 = min(r.x * r.x, exp2(-9.28 * NoV)) * r.x + r.y;
	vec2 AB = vec2(-1.04, 1.04) * a004 + r.zw;
	return specularColor * AB.x + vec3(AB.y * br_saturate(BR_INV_MIN_IOR * specularColor.g));
}

float BR_ComputeSpecOcclusion(float saturatedNdotV, float AO, float ggxAlpha)
{
	return br_saturate(pow(max(saturatedNdotV + AO, 1.0e-4), exp2(-16.0 * ggxAlpha - 1.0)) - 1.0 + AO);
}

vec3 BR_GetRoughReflectionVec(vec3 R, vec3 normal, float ggxAlpha)
{
	float k = max(1.0 - ggxAlpha, 0.0);
	return mix(normal, R, k * (sqrt(k) + ggxAlpha));
}

float BR_DecodeAlbedoAO(vec3 albedo)
{
	return br_saturate(br_luminance(albedo) * (1.0 / BR_MIN_PBR_ALBEDO)) * 0.9 + 0.1;
}

// Daytime prelit balance: keep the authored hue but roll off over-bright
// vertex colours so roads and fields stop burning out under the modern sun
// model. strength 0.7 on the desktop world path (see ShadeWorldSurfaceEx).
vec3 BR_ApplyPrelitTint(vec3 prelit, float strength)
{
	float lum = br_luminance(prelit);
	vec3 tint = prelit / max(lum, 0.05);
	tint = min(tint, vec3(1.5));
	float lumGain = mix(1.0, clamp(lum / 0.85, 0.25, 1.10), strength);
	return clamp(tint * lumGain, 0.0, 1.5);
}

vec3 BR_GetSkySHDiffuse(vec3 normal, vec3 sunAmbientColor)
{
	float h = clamp(normal.z * 0.5 + 0.5, 0.0, 1.0);
	float normBlend = max(normal.z, 0.0) * 0.5 + 0.5;
	float peak = max(sunAmbientColor.x, max(sunAmbientColor.y, sunAmbientColor.z));
	vec3 sunSkyColor = mix(vec3(peak), sunAmbientColor, normBlend);
	// sky term unchanged; downward-facing normals gain a warm ground bounce
	vec3 sky = sunSkyColor * normBlend;
	vec3 groundBounce = sunAmbientColor * vec3(0.42, 0.40, 0.36) * (1.0 - h);
	return sky + groundBounce;
}

vec3 BR_DecodeSpecularColor(float reflectance, float metalness, vec3 albedo)
{
	float R0Dielectric = BR_REFLECTANCE_MAX_AMP * br_pow2(reflectance);
	return mix(vec3(R0Dielectric), albedo * br_saturate(reflectance * 50.0), metalness);
}

// Scene sun direct & sky SH colours with 1/PI pre-baked as required by ModelsBRDF.glsl
void BR_GetSceneLightColors(vec3 L, out vec3 sunDirectColor, out vec3 sunAmbientColor, out float dayFactor)
{
	dayFactor = smoothstep(-0.04, 0.20, L.z);
	float highSun = smoothstep(0.02, 0.55, L.z);
	float cloud = clamp(u_atmosphere.y, 0.0, 1.0);
	float clearSun = dayFactor * (1.0 - 0.50 * cloud);

	// Golden warm sunrise/sunset transitioning to crisp neutral-warm noon sun, divided by PI
	vec3 goldenSun = vec3(2.55, 1.88, 1.26) * BR_INV_PI;
	vec3 noonSun   = vec3(2.62, 2.48, 2.26) * BR_INV_PI;
	vec3 physSun   = mix(goldenSun, noonSun, highSun);
	vec3 tcSunLin  = mix(vec3(1.0), clamp(u_sunMaterial.rgb, vec3(0.35), vec3(1.15)), 0.25);
	sunDirectColor = physSun * tcSunLin * clearSun;

	// Hemispherical Sky SH irradiance divided by PI (readable cool moonlight at night)
	vec3 duskAmb  = vec3(0.62, 0.68, 0.88) * BR_INV_PI;
	vec3 noonAmb  = vec3(0.86, 0.98, 1.20) * BR_INV_PI;
	vec3 nightAmb = vec3(0.46, 0.55, 0.78) * BR_INV_PI;
	vec3 dayAmb   = mix(duskAmb, noonAmb, highSun);
	sunAmbientColor = mix(nightAmb, dayAmb, dayFactor) * (1.0 - 0.18 * cloud);
}

vec3 BR_EvalAnalyticalSkyEnv(vec3 roughR, vec3 L, vec3 sunDirectColor, vec3 sunAmbientColor)
{
	vec3 r = roughR * inversesqrt(max(dot(roughR, roughR), 1.0e-6));
	float h = clamp(r.z * 0.5 + 0.5, 0.0, 1.0);
	vec3 groundCol = sunAmbientColor * vec3(0.45, 0.44, 0.42);
	vec3 horizonCol = sunAmbientColor * vec3(1.65, 1.72, 1.85);
	vec3 zenithCol = sunAmbientColor * vec3(0.95, 1.20, 1.68);
	vec3 env = mix(groundCol, mix(horizonCol, zenithCol, smoothstep(0.48, 0.95, h)), smoothstep(0.35, 0.58, h));
	float sunGlow = pow(max(dot(r, L), 0.0), 28.0) * smoothstep(-0.05, 0.20, r.z);
	env += sunDirectColor * (0.22 * sunGlow);
	return env;
}

// Unified LightMaterialGBufFS shading (exact match to pbr/LightMaterialGBufFS.glsl + ParaboloidEnvMap.glsl)
vec3 BR_ShadeMaterialHDR(
	vec3 albedoLin,
	vec3 worldPos,
	vec3 N,
	float smoothness,
	float metalness,
	float reflectance,
	float ao,
	float isFoliage,
	float translucency,
	float emissionStrength,
	float emissionPart,
	vec3 customEnvLin,
	float useCustomEnv)
{
	float sunLen2 = dot(u_sunDir.xyz, u_sunDir.xyz);
	vec3 L = sunLen2 > 1.0e-6 ? u_sunDir.xyz * inversesqrt(sunLen2) : vec3(0.0, 0.0, 1.0);

	vec3 sunDirectColor;
	vec3 sunAmbientColor;
	float dayFactor;
	BR_GetSceneLightColors(L, sunDirectColor, sunAmbientColor, dayFactor);

	float shadowTerm = dayFactor > 0.001 ? SampleSunShadow(worldPos, N) : 1.0;

	vec3 pointToEye = u_eye.xyz - worldPos;
	float distSq = max(dot(pointToEye, pointToEye), 1.0e-6);
	vec3 view = pointToEye * inversesqrt(distSq);

	float NdotV = dot(N, view);
	float NoV = abs(NdotV) + 1.0e-5;
	float linearRoughness = clamp(1.0 - smoothness, 0.04, 1.0);
	float ggxAlpha = max(1.0e-4, linearRoughness * linearRoughness);

	float extractedAlbedoAO = BR_DecodeAlbedoAO(albedoLin);
	vec3 diffuseColor = albedoLin * (1.0 - metalness);
	vec3 specularColor = BR_DecodeSpecularColor(reflectance, metalness, albedoLin);
	float enviAOForSpecular = min(ao, extractedAlbedoAO * 0.5 + 0.5);
	specularColor *= BR_ComputeSpecOcclusion(NoV, enviAOForSpecular, ggxAlpha);

	vec3 result = vec3(0.0);
	float NoL = dot(N, L);
	if(shadowTerm > 0.001 && NoL > 0.0){
		result = BR_StandardBRDF(
			NoV, NoL, diffuseColor, ggxAlpha, linearRoughness,
			specularColor, extractedAlbedoAO, L, view, N) * shadowTerm * sunDirectColor;
	}

	// Subtle cool moonlight directional key at night so facades & vehicles retain 3D depth
	float nightFactor = 1.0 - dayFactor;
	if(nightFactor > 0.01){
		vec3 moonL = vec3(-0.30, -0.26, 0.918);
		float NoMoon = max(dot(N, moonL), 0.0);
		if(NoMoon > 0.0){
			vec3 moonColor = vec3(0.28, 0.34, 0.50) * BR_INV_PI * nightFactor;
			result += (diffuseColor * NoMoon + specularColor * (0.08 * pow(max(dot(N, normalize(moonL + view)), 0.0), 24.0))) * moonColor;
		}
	}

	// Dynamic per-pixel streetlamps, traffic lights & vehicle headlights from CPointLights::aLights
	for(int li = 0; li < 8; li++){
		float rad = u_sceneLightPosRad[li].w;
		if(rad <= 0.01)
			break;
		vec3 toLight = u_sceneLightPosRad[li].xyz - worldPos;
		float d2 = dot(toLight, toLight);
		float r2 = rad * rad;
		if(d2 >= r2)
			continue;
		float invD = inversesqrt(max(d2, 1.0e-4));
		vec3 Lp = toLight * invD;
		float x2 = d2 / r2;
		float atten = br_pow2(max(1.0 - x2, 0.0)) / (1.0 + 3.2 * x2);
		if(u_sceneLightDir[li].w > 0.5){
			float cosCone = dot(-Lp, u_sceneLightDir[li].xyz);
			atten *= smoothstep(0.30, 0.78, cosCone);
		}
		if(atten <= 0.0005)
			continue;
		float wrapDiff = max(dot(N, Lp) * 0.78 + 0.22, 0.0);
		vec3 Hp = Lp + view;
		Hp *= inversesqrt(max(dot(Hp, Hp), 1.0e-6));
		float specLobe = pow(max(dot(N, Hp), 0.0), mix(12.0, 88.0, smoothness)) * mix(0.06, 0.42, smoothness);
		vec3 lCol = u_sceneLightColor[li].rgb * (2.65 * BR_INV_PI);
		result += (diffuseColor * wrapDiff + specularColor * specLobe) * lCol * atten;
	}

	vec3 skyAmbient = BR_GetSkySHDiffuse(N, sunAmbientColor) * diffuseColor * ao;
	if(isFoliage > 0.5){
		vec3 transCol = diffuseColor * translucency * vec3(1.0, 0.8, 0.5);
		if(shadowTerm > 0.001){
			float backShading = BR_FoliageBRDFSSS(NoL, view, L);
			result += (backShading * ao * shadowTerm) * sunDirectColor * transCol;
		}
		skyAmbient += ao * BR_GetSkySHDiffuse(-N, sunAmbientColor) * transCol;
	}

	// ParaboloidEnvMap.glsl: INTERVAL_PARABOLOIDENVMAP is 0 for Building/Skin/Terrain/GL3Shader,
	// and active only when useCustomEnv > 0 (Vehicle.fs & MatFX reflective surfaces).
	vec3 enviBRDF = BR_GetEnvBRDFApprox(specularColor, linearRoughness, NoV);
	vec3 envReflection = customEnvLin * useCustomEnv * mix(0.60, 1.0, shadowTerm) * enviBRDF;

	result += skyAmbient + ao * envReflection;

	vec3 emissionColor = emissionStrength * albedoLin;
	result = result * (1.0 - emissionPart) + emissionColor;
	return max(result, vec3(0.0));
}

// Legacy helper kept for GL3Atmosphere=0 fallback compatibility.
vec3 SunMaterialLighting(vec3 worldPos, vec3 worldNormal, out float selfShade)
{
	float normalLength2 = dot(worldNormal, worldNormal);
	if(normalLength2 < 1.0e-6){
		selfShade = 0.0;
		return vec3(0.0);
	}
	vec3 N = worldNormal * inversesqrt(normalLength2);
	vec3 L = normalize(u_sunDir.xyz);
	float day = smoothstep(-0.05, 0.15, u_sunDir.z);
	float diffuse = max(dot(N, L), 0.0);
	float cloud = u_atmosphere.x > 0.5 ? clamp(u_atmosphere.y, 0.0, 1.0) : 0.0;
	float facing = smoothstep(0.0, mix(0.25, 0.40, cloud), diffuse);
	selfShade = mix(0.30, 0.18, cloud) * u_sunMaterial.a * day * (1.0 - facing);

	vec3 toEye = u_eye.xyz - worldPos;
	vec3 V = toEye * inversesqrt(max(dot(toEye, toEye), 1.0e-6));
	vec3 halfDir = L + V;
	vec3 H = halfDir * inversesqrt(max(dot(halfDir, halfDir), 1.0e-6));
	float specular = pow(max(dot(N, H), 0.0), 50.0) * facing;
	return 0.2 * u_sunMaterial.rgb * day * (diffuse + mix(0.4, 0.12, cloud)*specular);
}

// Building.fs (smoothness=0.20) & Skin.fs / GL3Shader.fs (smoothness=0.40)
vec3 ShadeWorldSurfaceEx(
	vec3 texSrgb, vec3 vertColor, vec3 worldPos, vec3 worldNormal, float visibility, float isSkinDynamic)
{
	if(u_surfProps.w >= 1.5){
		vec3 unlit = clamp(texSrgb * vertColor, 0.0, 1.0);
		if(u_atmosphere.x < 0.5)
			return pow(unlit, vec3(u_localInvGamma.x));
		float hasVertNrm;
		vec3 unlitN = ResolveWorldNormal(worldPos, worldNormal, hasVertNrm);
		float unlitSunLen2 = dot(u_sunDir.xyz, u_sunDir.xyz);
		vec3 unlitL = unlitSunLen2 > 1.0e-6 ? u_sunDir.xyz * inversesqrt(unlitSunLen2) : vec3(0.0, 0.0, 1.0);
		float unlitDay = smoothstep(-0.04, 0.20, unlitL.z);
		float unlitShadow = unlitDay > 0.001 ? SampleSunShadow(worldPos, unlitN) : 1.0;
		vec3 emissiveHdr = BR_SRGBtoLINEAR(vec4(unlit, 1.0)).rgb * 1.45 * mix(0.45, 1.0, unlitShadow);
		float wpUnlit = max(u_skyAmbient.a, 2.5);
		return mix(u_fogColor.rgb, BR_TonemapAces(emissiveHdr, wpUnlit, 2.2), visibility);
	}

	if(u_atmosphere.x < 0.5){
		float selfShade;
		vec3 legacy = (texSrgb * vertColor) + SunMaterialLighting(worldPos, worldNormal, selfShade);
		legacy *= 1.0 - selfShade;
		legacy = mix(u_fogColor.rgb, legacy, visibility);
		return pow(max(legacy, vec3(0.0)), vec3(u_localInvGamma.x));
	}

	float hasVertNormal;
	vec3 N = ResolveWorldNormal(worldPos, worldNormal, hasVertNormal);
	vec3 snowAlbedoSrgb = BR_ApplySnow(texSrgb, worldPos, N, max(isSkinDynamic, u_emissiveStrength.z));
	vec3 albedoLin = BR_SRGBtoLINEAR(vec4(snowAlbedoSrgb, 1.0)).rgb * BR_ApplyPrelitTint(vertColor, 0.7);

	float isFoliage = (isSkinDynamic < 0.5 && u_alphaRef.x > 0.01) ? 1.0 : 0.0;
	if(isFoliage > 0.5 && hasVertNormal < 0.5){
		// Smooth hemispherical crown normal so crossed billboard tree cards have no X-seam
		N = normalize(mix(N, vec3(0.0, 0.0, 1.0), 0.70));
	}

	// Building.fs / Terrain.fs: smoothness = 0.20; Skin.fs / GL3Shader.fs:
	// 0.34 (was 0.40 — slightly rougher to match the GGX/ACES balance)
	float smoothness = isSkinDynamic > 0.5 ? 0.34 : 0.20;

	vec3 hdr = BR_ShadeMaterialHDR(
		albedoLin, worldPos, N,
		smoothness, 0.0, BR_DEFAULT_REFLECTANCE, 1.0,
		isFoliage, isFoliage * 0.42,
		0.0, 0.0,
		vec3(0.0), 0.0);

	float whitePoint = max(u_skyAmbient.a, 2.5);
	vec3 ldr = BR_TonemapAces(hdr, whitePoint, 2.2);
	return mix(u_fogColor.rgb, ldr, visibility);
}

#ifndef GL2
out vec4 fragColor;
#endif

void DoAlphaTest(float a)
{
#ifndef NO_ALPHATEST
	if(a < u_alphaRef.x || a >= u_alphaRef.y)
		discard;
#endif
}
