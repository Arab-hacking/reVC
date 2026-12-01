uniform sampler2D tex0;
uniform sampler2D tex1;
uniform sampler2D tex2;
uniform sampler2D tex4;
uniform vec4 u_lightMap;
uniform float u_brLightmap;

#define u_lm (vec4(u_lightMap.rgb, 0.0))

FSIN vec4 v_color;
FSIN vec2 v_tex0;
FSIN vec2 v_tex1;
FSIN float v_fog;
FSIN vec3 v_worldPos;
FSIN vec3 v_worldNormal;

void
main(void)
{
	vec2 uv0 = vec2(v_tex0.x, 1.0-v_tex0.y);
	vec4 t0 = texture(tex0, uv0);
	vec4 t1 = texture(tex1, vec2(v_tex1.x, 1.0-v_tex1.y));
	BR_CheckClipPlane(v_worldPos);

	float visibility = AtmosphereVisibility(v_worldPos, v_fog);

	if(u_brLightmap > 0.5 && u_atmosphere.x > 0.5){
		float outAlpha = t0.a * v_color.a;
		DoAlphaTest(outAlpha);

		if(u_atmosphere.x >= 1.5){
			float mDayNight = max(clamp(u_atmosphere.w, 0.0, 1.0), clamp(u_colorInterp.x, 0.0, 1.0));
			float mLmMulti = u_lightmapMulti.x > 0.01 ? u_lightmapMulti.x : ((u_skyAmbient.a > 0.01 && u_skyAmbient.a < 2.0) ? u_skyAmbient.a : 0.65);
			float mLmFade = clamp(mDayNight * t1.a * step(0.04, dot(t1.rgb, vec3(0.3333))), 0.0, 1.0);
			vec3 mLit = BR_ShadeMobileWorldLinear(t0.rgb, v_color.rgb, v_worldPos, v_worldNormal, 0.0);
			vec3 mGlow = t1.rgb * max(t0.rgb, vec3(0.22)) * (3.0 * mLmMulti);
			vec3 mCombined = mix(mLit, max(mLit, mGlow), mLmFade);
			if(u_emissiveColorAlpha.a > 0.5){
				vec4 emSample = texture(tex2, uv0);
				if(u_emissiveStrength.x > 0.001){
					mCombined += BR_EvalEmissiveContribution(t0.rgb, emSample.rgb);
				}else if(u_emissiveSaturation.y > 0.5){
					mCombined += emSample.rgb * (emSample.a * clamp(u_emissiveSaturation.x, 0.0, 2.5) * BR_EvalEmissiveNightScale());
				}
			}else if(u_emissiveStrength.x > 0.001){
				mCombined += BR_EvalEmissiveContribution(t0.rgb, t0.rgb);
			}
			vec4 mColor;
			mColor.rgb = BR_ApplyMobileColorGrade(mix(u_fogColor.rgb, mCombined, visibility));
			mColor.a = outAlpha;
			FRAGCOLOR(mColor);
			return;
		}

		// Exact Building.fs + LightMapEmissive.glsl (Shaders For BLAYZ RUSSIA PC):
		// BR dual-UV night lightmap emits with emissionStrength = 2.0 at night.

		float dayNight = max(clamp(u_atmosphere.w, 0.0, 1.0), clamp(u_colorInterp.x, 0.0, 1.0));
		float hasVertNormal;
		vec3 N = ResolveWorldNormal(v_worldPos, v_worldNormal, hasVertNormal);
		vec3 snowBase = BR_ApplySnow(t0.rgb, v_worldPos, N, u_emissiveStrength.z);
		vec4 lmLin = BR_SRGBtoLINEAR(t1);
		float lightMapFade = dayNight * step(0.1, length(lmLin.rgb)) * lmLin.a;

		vec3 baseLin = BR_SRGBtoLINEAR(vec4(snowBase, 1.0)).rgb * max(v_color.rgb, vec3(0.0));
		vec3 albedoLin = mix(baseLin, lmLin.rgb, lightMapFade);

		float isFoliage = u_alphaRef.x > 0.01 ? 1.0 : 0.0;
		if(isFoliage > 0.5 && hasVertNormal < 0.5)
			N = normalize(mix(N, vec3(0.0, 0.0, 1.0), 0.70));

		vec3 hdr = BR_ShadeMaterialHDR(
			albedoLin, v_worldPos, N,
			0.20, 0.0, BR_DEFAULT_REFLECTANCE, 1.0,
			isFoliage, isFoliage * 0.42,
			2.0 * lightMapFade, lightMapFade,
			vec3(0.0), 0.0);

		float whitePoint = max(u_skyAmbient.a, 2.5);
		vec4 color;
		color.rgb = mix(u_fogColor.rgb, BR_TonemapAces(hdr, whitePoint, 2.2), visibility);
		if(u_emissiveColorAlpha.a > 0.5){
			vec4 emSample = texture(tex2, uv0);
			if(u_emissiveStrength.x > 0.001){
				color.rgb = clamp(color.rgb + BR_EvalEmissiveContribution(t0.rgb, emSample.rgb) * visibility, 0.0, 1.0);
			}else if(u_emissiveSaturation.y > 0.5){
				color.rgb = clamp(color.rgb + emSample.rgb * (emSample.a * clamp(u_emissiveSaturation.x, 0.0, 2.5) * BR_EvalEmissiveNightScale() * visibility), 0.0, 1.0);
			}
		}else if(u_emissiveStrength.x > 0.001){
			color.rgb = clamp(color.rgb + BR_EvalEmissiveContribution(t0.rgb, t0.rgb) * visibility, 0.0, 1.0);
		}
		color.a = outAlpha;
		FRAGCOLOR(color);
		return;
	}

	vec4 surface = mix(t0, t0*t1*(1.0 + u_lm), t0.a*u_lightMap.a);
	if(u_emissiveStrength.y > 0.5){
		vec4 lm4 = texture(tex4, uv0);
		float lmMul = u_lightmapMulti.x > 0.01 ? u_lightmapMulti.x : 1.0;
		surface.rgb = mix(surface.rgb, lm4.rgb * surface.rgb * (3.0 * lmMul), lm4.a * clamp(u_colorInterp.x, 0.0, 1.0));
	}
	surface.a = t0.a*v_color.a;
	DoAlphaTest(surface.a);

	vec4 color;
	color.rgb = ShadeWorldSurfaceEx(surface.rgb, v_color.rgb, v_worldPos, v_worldNormal, visibility, 0.0);
	if(u_emissiveColorAlpha.a > 0.5){
		vec4 emSample = texture(tex2, uv0);
		if(u_emissiveStrength.x > 0.001){
			color.rgb = clamp(color.rgb + BR_EvalEmissiveContribution(surface.rgb, emSample.rgb) * visibility, 0.0, 1.0);
		}else if(u_emissiveSaturation.y > 0.5){
			color.rgb = clamp(color.rgb + emSample.rgb * (emSample.a * clamp(u_emissiveSaturation.x, 0.0, 2.5) * BR_EvalEmissiveNightScale() * visibility), 0.0, 1.0);
		}
	}else if(u_emissiveStrength.x > 0.001){
		color.rgb = clamp(color.rgb + BR_EvalEmissiveContribution(surface.rgb, surface.rgb) * visibility, 0.0, 1.0);
	}
	color.a = surface.a;

	FRAGCOLOR(color);
}
