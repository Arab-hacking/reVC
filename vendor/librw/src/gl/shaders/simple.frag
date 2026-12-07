uniform sampler2D tex0;
#ifdef BRMATERIAL
uniform sampler2D tex2;
uniform sampler2D tex4;
#endif

FSIN vec4 v_color;
FSIN vec2 v_tex0;
FSIN float v_fog;
#if defined(BRMATERIAL) || defined(SHADOW_DEPTH_PASS)
FSIN vec3 v_worldPos;
FSIN vec3 v_worldNormal;
#endif

void
main(void)
{
#ifdef SHADOW_DEPTH_PASS
#ifndef NO_ALPHATEST
	float a = v_color.a * texture(tex0, vec2(v_tex0.x, 1.0-v_tex0.y)).a;
	DoAlphaTest(a);
#endif
	FRAGCOLOR(vec4(1.0));
#else
	vec2 uv0 = vec2(v_tex0.x, 1.0-v_tex0.y);
	vec4 texCol = texture(tex0, uv0);
	vec4 color = vec4(texCol.rgb * v_color.rgb, texCol.a * v_color.a);
	DoAlphaTest(color.a);
#ifdef BRMATERIAL
	BR_CheckClipPlane(v_worldPos);
	vec3 baseSrgb = texCol.rgb;
	if(u_emissiveStrength.y > 0.5){
		vec4 lm4 = texture(tex4, uv0);
		float lmMul = u_lightmapMulti.x > 0.01 ? u_lightmapMulti.x : 1.0;
		baseSrgb = mix(baseSrgb, lm4.rgb * baseSrgb * (3.0 * lmMul), lm4.a * clamp(u_colorInterp.x, 0.0, 1.0));
	}
	float visibility = AtmosphereVisibility(v_worldPos, v_fog);
#ifdef BRSKIN
	color.rgb = ShadeWorldSurfaceEx(baseSrgb, v_color.rgb, v_worldPos, v_worldNormal, visibility, 1.0);
#else
	color.rgb = ShadeWorldSurfaceEx(baseSrgb, v_color.rgb, v_worldPos, v_worldNormal, visibility, 0.0);
#endif
	if(u_emissiveColorAlpha.a > 0.5){
		vec4 emSample = texture(tex2, uv0);
		if(u_emissiveStrength.x > 0.001){
			vec3 emAdd = BR_EvalEmissiveContribution(baseSrgb, emSample.rgb);
			color.rgb = clamp(color.rgb + emAdd * visibility, 0.0, 1.0);
		}else if(u_emissiveSaturation.y > 0.5){
			float nightScale = BR_EvalEmissiveNightScale();
			color.rgb = clamp(color.rgb + emSample.rgb * (emSample.a * clamp(u_emissiveSaturation.x, 0.0, 2.5) * nightScale * visibility), 0.0, 1.0);
		}
	}else if(u_emissiveStrength.x > 0.001){
		vec3 emAdd = BR_EvalEmissiveContribution(baseSrgb, baseSrgb);
		color.rgb = clamp(color.rgb + emAdd * visibility, 0.0, 1.0);
	}
#else
	color.rgb = mix(u_fogColor.rgb, color.rgb, v_fog);
#endif
	FRAGCOLOR(color);
#endif
}
