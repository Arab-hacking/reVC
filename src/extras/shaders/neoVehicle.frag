uniform sampler2D tex0;
uniform sampler2D tex1;
uniform samplerCube tex9;
uniform vec4 u_ambLight;
uniform vec4 u_reflProps;
uniform vec4 u_specDir[5];
uniform vec4 u_specColor[5];
uniform vec4 u_vehPaintProps;
uniform vec4 u_vehReflParams;

#define fresnel (u_reflProps.x)
#define lightStrength (u_reflProps.y)
#define shininess (u_reflProps.z)
#define specularity (u_reflProps.w)

FSIN vec4 v_color;
FSIN vec4 v_prelit;
FSIN vec4 v_lightFog;
FSIN vec3 v_pointSpot;
FSIN vec2 v_tex0;
FSIN vec3 v_worldPos;
FSIN vec3 v_worldNormal;
FSIN vec3 v_localPos;

float
DoDirLightSpec(vec3 N, vec3 V, vec3 L, float power)
{
	vec3 H = normalize(V + L);
	return pow(clamp(dot(N, H), 0.0, 1.0), power);
}

// ParaboloidEnvMap.glsl adapted to EnvMapCam (+Z zenith at center (0.5, 0.5)).
// EnvMapTex is an LDR tonemapped raster, so undo ACES 1.8x exposure_bias (0.68)
// before re-tonemapping in BR_ShadeMaterialHDR.
vec3
SampleVehicleParaboloidEnv(vec3 roughR, float linearRoughness, vec3 L, vec3 sunDirectColor, vec3 sunAmbientColor)
{
	vec3 r = roughR * inversesqrt(max(dot(roughR, roughR), 1.0e-6));
	vec3 rp = normalize(vec3(r.xy, abs(r.z) + 1.0e-5));
	vec2 envUV = (rp.xy / (1.0 + rp.z)) * 0.485 + 0.5;
	vec3 texEnvLin = BR_SRGBtoLINEAR(texture(tex1, vec2(envUV.x, 1.0 - envUV.y))).rgb * 0.68;

	float hemiMask = smoothstep(-0.28, 0.14, r.z);
	vec3 analyticSky = BR_EvalAnalyticalSkyEnv(r, L, sunDirectColor, sunAmbientColor);
	vec3 crispEnv = mix(analyticSky * 0.75, texEnvLin, hemiMask * 0.88);
	vec3 roughSky = BR_GetSkySHDiffuse(r, sunAmbientColor);
	return mix(crispEnv, roughSky, smoothstep(0.25, 0.85, linearRoughness));
}

// Full 360-degree dynamic cubemap sampling with GGX-roughness mip selection.
vec3
SampleVehicleCubemapEnv(vec3 R, float linearRoughness, vec3 sunAmbientColor)
{
	vec3 r = R * inversesqrt(max(dot(R, R), 1.0e-6));
	float mipLevel = clamp(linearRoughness, 0.0, 1.0) * 6.0;
#ifdef GL2
	vec3 cubeSample = textureCube(tex9, r).rgb;
#else
	vec3 cubeSample = textureLod(tex9, r, mipLevel).rgb;
#endif
	// Undo ACES 1.8x tonemap exposure bias on captured LDR cubemap so HDR clearcoat retains crisp sky/sun contrast.
	vec3 texEnvLin = BR_SRGBtoLINEAR(vec4(cubeSample, 1.0)).rgb * 0.72;
	vec3 roughSky = BR_GetSkySHDiffuse(r, sunAmbientColor);
	return mix(texEnvLin, roughSky, smoothstep(0.80, 0.95, linearRoughness) * 0.30);
}

void
main(void)
{
	vec4 texSample = texture(tex0, vec2(v_tex0.x, 1.0-v_tex0.y));
	float alpha = clamp(v_color.a * texSample.a, 0.0, 1.0);
	DoAlphaTest(alpha);
	BR_CheckClipPlane(v_worldPos);

	float hasVertNormal;
	vec3 N = ResolveWorldNormal(v_worldPos, v_worldNormal, hasVertNormal);
	vec3 toEye = u_eye.xyz - v_worldPos;
	vec3 V = toEye * inversesqrt(max(dot(toEye, toEye), 1.0e-6));
	float visibility = AtmosphereVisibility(v_worldPos, v_lightFog.w);

	float matRole = u_vehPaintProps.x;
	float isRolePaint  = 1.0 - step(0.5, abs(matRole - 1.0));
	float isRoleChrome = 1.0 - step(0.5, abs(matRole - 2.0));
	float isRoleGlass  = 1.0 - step(0.5, abs(matRole - 3.0));
	float isRoleTire   = 1.0 - step(0.5, abs(matRole - 4.0));
	float isRoleLamp   = 1.0 - step(0.5, abs(matRole - 5.0));

	// Per-material F0 for physical Schlick Fresnel:
	//   paint ~0.04, chrome ~0.92, glass ~0.08, tire ~0.02, default ~0.04
	float f0Paint = 0.04;
	float f0Chrome = 0.92;
	float f0Glass = 0.08;
	float f0Tire = 0.02;
	float f0Default = 0.04;
	float materialF0 = f0Default;
	materialF0 = mix(materialF0, f0Paint, isRolePaint);
	materialF0 = mix(materialF0, f0Chrome, isRoleChrome);
	materialF0 = mix(materialF0, f0Glass, isRoleGlass);
	materialF0 = mix(materialF0, f0Tire, isRoleTire);

	// Legacy fallback when GL3Atmosphere=0
	if(u_atmosphere.x < 0.5){
		vec3 legacyVert = clamp(v_prelit.rgb + u_ambLight.rgb * u_surfProps.x + v_lightFog.rgb, 0.0, 1.4);
		vec3 pass1 = legacyVert * v_color.rgb * texSample.rgb;
		float ndotv0 = clamp(abs(dot(V, N)), 0.0, 1.0);
		vec3 R0 = reflect(-V, N);
		vec3 env0;
		if(u_vehReflParams.w > 0.5){
#ifdef GL2
			env0 = textureCube(tex9, R0).rgb;
#else
			env0 = textureLod(tex9, R0, 0.0).rgb;
#endif
		}else{
			vec3 Rp0 = normalize(vec3(R0.xy, abs(R0.z) + 1.0e-5));
			vec2 envUV0 = (Rp0.xy / (1.0 + Rp0.z)) * 0.485 + 0.5;
			env0 = texture(tex1, vec2(envUV0.x, 1.0 - envUV0.y)).rgb;
		}
		// Schlick Fresnel: F0 + (1-F0) * (1 - NoV)^5
		float schlick0 = materialF0 + (1.0 - materialF0) * pow(1.0 - ndotv0, 5.0);
		float reflFactor0 = schlick0 * shininess;
		vec3 pass2 = env0 * reflFactor0 * lightStrength;
		for(int i = 0; i < 5; i++)
			pass2 += DoDirLightSpec(N, V, -u_specDir[i].xyz, u_specDir[i].w) * u_specColor[i].rgb * specularity;
		vec4 legacyOut;
		legacyOut.rgb = mix(u_fogColor.rgb, pass1, visibility) * alpha + pass2 * visibility;
		legacyOut.a = alpha;
		legacyOut.rgb = pow(max(legacyOut.rgb, vec3(0.0)), vec3(u_localInvGamma.x));
		FRAGCOLOR(legacyOut);
		return;
	}

	float isUnlit = step(1.5, u_surfProps.w);
	float hasTex = step(0.5, u_surfProps.w - 2.0 * isUnlit);
	// GetLightsSurfaceProperties sets ambient=1.0, specular=0.0 on lit headlights/taillights.
	float isLitLamp = max(isUnlit, isRoleLamp * step(0.99, u_surfProps.x) * (1.0 - step(0.01, u_surfProps.y)));
	float texLum = br_luminance(texSample.rgb);
	float isOpaque = step(0.95, alpha);

	float rawEnv = clamp(max(u_surfProps.y / 0.72, u_envMapCoef.x), 0.0, 1.0);
	float rubberKill = mix(1.0, smoothstep(0.04, 0.18, texLum), hasTex * isOpaque);
	float envMapCoef = rawEnv * rubberKill * (1.0 - isRoleTire);

	if(u_atmosphere.x >= 1.5){
		vec3 mBase = BR_ApplySnow(v_color.rgb * texSample.rgb, v_worldPos, N, max(1.0 - isOpaque, u_emissiveStrength.z));
		if(isLitLamp > 0.5){
			vec4 lampOut;
			lampOut.rgb = BR_ApplyMobileColorGrade(mix(u_fogColor.rgb, clamp(mBase * 1.35, 0.0, 1.0), visibility));
			lampOut.a = alpha;
			FRAGCOLOR(lampOut);
			return;
		}
		float mSunLen2 = dot(u_sunDir.xyz, u_sunDir.xyz);
		vec3 mL = mSunLen2 > 1.0e-6 ? u_sunDir.xyz * inversesqrt(mSunLen2) : vec3(0.0, 0.0, 1.0);
		float mDay = smoothstep(-0.04, 0.20, mL.z);
		float mHighSun = smoothstep(0.02, 0.55, mL.z);
		float mCloud = clamp(u_atmosphere.y, 0.0, 1.0);
		float mShadow = mDay > 0.001 ? SampleSunShadow(v_worldPos, N) : 1.0;

		float mHemi = clamp(N.z * 0.5 + 0.5, 0.0, 1.0);
		vec3 mDayAmb = mix(vec3(0.84, 0.85, 0.88), vec3(0.92, 0.94, 0.98), mHighSun);
		vec3 mSkyTint = mix(mDayAmb, clamp(u_skyAmbient.rgb * 1.35, vec3(0.55), vec3(1.04)), 0.30);
		vec3 mAmb = mix(vec3(0.36, 0.41, 0.54), mSkyTint, mDay) * mix(0.84, 1.04, mHemi) * (1.0 - 0.12 * mCloud);

		float mNdotL = max(dot(N, mL), 0.0);
		vec3 mSunLightCol = mix(vec3(0.24, 0.19, 0.14), vec3(0.20, 0.20, 0.20), mHighSun);
		mSunLightCol = mix(mSunLightCol, mSunLightCol * clamp(u_sunMaterial.rgb, vec3(0.55), vec3(1.15)), 0.30);
		vec3 mDiffVec = mNdotL * mBase * mSunLightCol * (mDay * (1.0 - 0.35 * mCloud));

		vec3 mH = mL + V;
		mH *= inversesqrt(max(dot(mH, mH), 1.0e-6));
		float isGlassM = 1.0 - smoothstep(0.72, 0.96, alpha);
		float mEffEnv = max(envMapCoef, isGlassM * 0.85);
		float mSpecAmt = pow(max(dot(N, mH), 0.0), 50.0) * 0.40 * mDay * (0.35 + 0.65 * mEffEnv) * (1.0 - 0.45 * mCloud);
		vec3 mSpecVec = mSunLightCol * (mSpecAmt * 2.5);

		// Mobile ParaboloidEnvMap + Schlick Fresnel, pow(env, 0.8), additive composition
		float mNoV = clamp(abs(dot(V, N)), 0.0, 1.0);
		float mFresnel = materialF0 + (1.0 - materialF0) * pow(1.0 - mNoV, 5.0);
		vec3 mR = reflect(-V, N);
		mR *= inversesqrt(max(dot(mR, mR), 1.0e-6));
		float mRxy2 = dot(mR.xy, mR.xy);
		vec2 mDirXY = mRxy2 > 1.0e-6 ? (mR.xy * inversesqrt(mRxy2)) : vec2(0.0, 0.0);
		vec2 mEnvUV = mDirXY * ((1.0 - abs(mR.z)) * 0.485) + vec2(0.5);
		vec3 mTexRefl = pow(max(texture(tex1, vec2(mEnvUV.x, 1.0 - mEnvUV.y)).rgb, vec3(0.0)), vec3(0.8));
		mTexRefl *= mix(0.48, 1.0, smoothstep(-0.42, 0.06, mR.z));
		vec3 mEnvAdd = mTexRefl * (mFresnel * mEffEnv);

		vec3 mDynDiff = v_pointSpot * 0.55;
		vec3 mDynSpec = vec3(0.0);
		for(int li = 0; li < 2; li++){
			float rad = u_sceneLightPosRad[li].w;
			if(rad <= 0.01)
				break;
			vec3 toLight = u_sceneLightPosRad[li].xyz - v_worldPos;
			float d2 = dot(toLight, toLight);
			float r2 = rad * rad;
			if(d2 >= r2)
				continue;
			vec3 Lp = toLight * inversesqrt(max(d2, 1.0e-4));
			float x2 = d2 / r2;
			float atten = br_pow2(max(1.0 - x2, 0.0)) / (1.0 + 2.6 * x2);
			if(u_sceneLightDir[li].w > 0.5)
				atten *= smoothstep(0.30, 0.78, dot(-Lp, u_sceneLightDir[li].xyz));
			float wrapDiff = max(dot(N, Lp) * 0.78 + 0.22, 0.0);
			vec3 Hp = normalize(Lp + V);
			float lSpec = pow(max(dot(N, Hp), 0.0), 50.0) * 0.40 * (0.25 + 0.75 * mEffEnv);
			vec3 lCol = u_sceneLightColor[li].rgb * atten;
			mDynDiff += lCol * (wrapDiff * 0.85);
			mDynSpec += lCol * lSpec;
		}

		vec3 mDiffuseLit = (mBase * mAmb + mDiffVec) * mShadow + mBase * mDynDiff;
		vec3 mGlossAdd = mSpecVec * mShadow + mDynSpec + mEnvAdd;
		vec3 mCar = mDiffuseLit + mGlossAdd;
		if(isGlassM > 0.05){
			vec4 glassOut;
			vec3 gBase = BR_ApplyMobileColorGrade(mix(u_fogColor.rgb, mDiffuseLit, visibility));
			vec3 gSpec = BR_ApplyMobileColorGrade(mGlossAdd * visibility);
			glassOut.rgb = clamp(gBase * alpha + gSpec, 0.0, 1.0);
			glassOut.a = clamp(max(alpha, mFresnel * 0.48), 0.0, 1.0);
			FRAGCOLOR(glassOut);
			return;
		}
		vec4 mobOut;
		mobOut.rgb = BR_ApplyMobileColorGrade(mix(u_fogColor.rgb, mCar, visibility));
		mobOut.a = alpha;
		FRAGCOLOR(mobOut);
		return;
	}

	// --- Desktop GL3 PBR + Dual-Lobe GTA V Car Paint + 6-Face Cubemap ---
	float isGlass = max(isRoleGlass, 1.0 - smoothstep(0.72, 0.96, alpha));
	float isChrome = max(isRoleChrome, smoothstep(0.86, 0.96, u_surfProps.y) * mix(1.0, smoothstep(0.18, 0.52, texLum), hasTex) * (1.0 - isRolePaint)) * isOpaque;
	float isBodyPaint = isRolePaint * isOpaque * (1.0 - isGlass);

	float ndotv = clamp(abs(dot(V, N)), 0.0, 1.0);
	float sunLen2 = dot(u_sunDir.xyz, u_sunDir.xyz);
	vec3 L = sunLen2 > 1.0e-6 ? u_sunDir.xyz * inversesqrt(sunLen2) : vec3(0.0, 0.0, 1.0);
	vec3 sunDirectColor;
	vec3 sunAmbientColor;
	float dayFactor;
	BR_GetSceneLightColors(L, sunDirectColor, sunAmbientColor, dayFactor);
	float ccShadow = dayFactor > 0.001 ? SampleSunShadow(v_worldPos, N) : 1.0;

	vec3 baseSrgb = BR_ApplySnow(v_color.rgb * texSample.rgb, v_worldPos, N, max(1.0 - isOpaque, u_emissiveStrength.z));
	vec3 albedoLin = BR_SRGBtoLINEAR(vec4(baseSrgb, 1.0)).rgb * (vec3(1.0) + v_pointSpot);

	// Procedural micro-flakes & grazing pearlescent shift on body paint
	float clearcoatWeight = clamp(u_vehPaintProps.y, 0.0, 2.0) * isBodyPaint;
	float ccRoughness = clamp(u_vehReflParams.x, 0.025, 0.45);
	float metallicAmt = clamp(u_vehPaintProps.z, 0.0, 1.0);
	float pearlAmt = clamp(u_vehPaintProps.w, 0.0, 1.0);
	float flakeAmt = clamp(u_vehReflParams.y, 0.0, 1.0);
	float envMult = clamp(u_vehReflParams.z, 0.0, 3.0);

	float flakeSparkle = 0.0;
	if(isBodyPaint > 0.5){
		vec3 flakeCell = floor(v_localPos * 145.0);
		float flakeHash = fract(sin(dot(flakeCell, vec3(12.9898, 78.233, 37.719))) * 43758.5453);
		flakeSparkle = smoothstep(0.62, 0.99, flakeHash) * flakeAmt * metallicAmt;

		vec3 pearlHighlight = mix(albedoLin * 1.45 + vec3(0.05, 0.07, 0.13), vec3(0.70, 0.78, 0.94), 0.22);
		float pearlMask = pow(1.0 - ndotv, 2.6) * pearlAmt * 0.40;
		albedoLin = mix(albedoLin, pearlHighlight, pearlMask);
	}

	float smoothness = mix(0.30, 0.94, max(envMapCoef, max(isChrome, isGlass)));
	float metalness = mix(mix(0.0, 0.10, envMapCoef), 0.94, isChrome) * isOpaque;
	float reflectance = mix(BR_DEFAULT_REFLECTANCE, 0.85, max(envMapCoef, isGlass));

	if(isRoleTire > 0.5){
		smoothness = 0.14;
		metalness = 0.0;
		reflectance = 0.22;
	}else if(isBodyPaint > 0.5){
		smoothness = clamp(0.76 - ccRoughness * 0.45 + flakeSparkle * 0.12, 0.25, 0.92);
		metalness = clamp(metallicAmt * (0.62 + 0.38 * flakeSparkle), 0.0, 0.88);
		reflectance = mix(0.52, 0.80, metallicAmt);
	}else if(isChrome > 0.5){
		smoothness = 0.96;
		metalness = 0.95;
		reflectance = 0.92;
	}else if(isGlass > 0.5){
		smoothness = 0.96;
		metalness = 0.0;
		reflectance = 0.86;
	}

	float linRough = clamp(1.0 - smoothness, 0.04, 1.0);
	float ggxAlpha = max(1.0e-4, linRough * linRough);
	vec3 R = reflect(-V, N);
	vec3 roughR = BR_GetRoughReflectionVec(R, N, ggxAlpha);
	float useCube = u_vehReflParams.w;

	vec3 baseEnvLin = useCube > 0.5
		? SampleVehicleCubemapEnv(roughR, linRough, sunAmbientColor)
		: SampleVehicleParaboloidEnv(roughR, linRough, L, sunDirectColor, sunAmbientColor);
	baseEnvLin *= envMult;

	// Specular occlusion: darken reflections at grazing angles and on rougher surfaces
	float specOcclusion = 1.0 - 0.5 * (1.0 - ndotv) * (1.0 - smoothness);
	baseEnvLin *= specOcclusion;

	float useEnvMask = (isRoleTire > 0.5) ? 0.0 : 1.0;
	float whitePoint = max(u_skyAmbient.a, 2.5);
	vec4 color;

	if(isOpaque > 0.5){
		vec3 hdr = BR_ShadeMaterialHDR(
			albedoLin, v_worldPos, N,
			smoothness, metalness, reflectance, 1.0,
			0.0, 0.0, 1.85 * isLitLamp, 0.85 * isLitLamp,
			baseEnvLin, useEnvMask);

		// Clearcoat wet-lacquer second lobe on body paint (Schlick F0=0.045)
		if(clearcoatWeight > 0.001 && isLitLamp < 0.5){
			vec3 ccEnvLin = (useCube > 0.5
				? SampleVehicleCubemapEnv(R, ccRoughness, sunAmbientColor)
				: SampleVehicleParaboloidEnv(R, ccRoughness, L, sunDirectColor, sunAmbientColor)) * envMult;
			float ccFres = 0.045 + 0.955 * br_pow5(1.0 - ndotv);
			float ccAlpha = max(1.0e-4, ccRoughness * ccRoughness);
			float ccNoL = max(dot(N, L), 0.0);
			vec3 ccHalf = L + V;
			ccHalf *= inversesqrt(max(dot(ccHalf, ccHalf), 1.0e-6));
			float ccNoH = clamp(dot(N, ccHalf), 0.0, 1.0);
			float ccVoH = clamp(dot(V, ccHalf), 0.0, 1.0);
			float ccDirect = BR_DistributionGGX(ccAlpha, ccNoH) * BR_GeometrySmithCorrelated(ccAlpha, ndotv + 1.0e-4, ccNoL + 1.0e-4)
				* (0.045 + 0.955 * br_pow5(1.0 - ccVoH)) * ccNoL;
			float flakeSun = flakeSparkle * pow(ccNoH, 24.0) * ccNoL * 0.45;
			vec3 ccAdd = ccEnvLin * ccFres * mix(0.65, 1.0, ccShadow)
				+ sunDirectColor * (ccDirect + flakeSun) * ccShadow;
			hdr = hdr * (1.0 - ccFres * 0.42 * min(clearcoatWeight, 1.0)) + ccAdd * clearcoatWeight;
		}

		color.rgb = mix(u_fogColor.rgb, BR_TonemapAces(hdr, whitePoint, 2.2), visibility);
		color.a = 1.0;
	}else{
		// Premultiplied-alpha composite for vehicle windshields (SRCBLEND=ONE, DESTBLEND=INVSRCALPHA)
		vec3 baseHdr = BR_ShadeMaterialHDR(
			albedoLin, v_worldPos, N,
			0.22, 0.0, 0.25, 1.0,
			0.0, 0.0, 1.85 * isLitLamp, 0.85 * isLitLamp,
			vec3(0.0), 0.0);
		vec3 fullHdr = BR_ShadeMaterialHDR(
			albedoLin, v_worldPos, N,
			smoothness, 0.0, reflectance, 1.0,
			0.0, 0.0, 1.85 * isLitLamp, 0.85 * isLitLamp,
			baseEnvLin, 1.0);
		vec3 specHdr = max(fullHdr - baseHdr, vec3(0.0));
		vec3 baseLdr = BR_TonemapAces(baseHdr, whitePoint, 2.2);
		vec3 specLdr = BR_TonemapAces(specHdr, whitePoint, 2.2);
		float glassFres = 0.08 + 0.68 * br_pow5(1.0 - ndotv);
		color.rgb = clamp(mix(u_fogColor.rgb, baseLdr, visibility) * alpha + specLdr * visibility, 0.0, 1.0);
		color.a = clamp(max(alpha, glassFres * 0.58), 0.0, 1.0);
	}

	FRAGCOLOR(color);
}
