uniform sampler2D tex0;
uniform vec3 u_contrastAdd;
uniform vec3 u_contrastMult;

FSIN vec4 v_color;
FSIN vec2 v_tex0;
FSIN float v_fog;

void
main(void)
{
	vec4 dst = texture(tex0, vec2(v_tex0.x, 1.0-v_tex0.y));
	vec4 color;
	if(u_atmosphere.x > 0.5 && u_atmosphere.x < 1.5){
		vec3 effMult = mix(u_contrastMult, vec3(1.0) + (u_contrastMult - vec3(1.0)) * 0.28, step(vec3(1.0), u_contrastMult));
		vec3 effAdd = u_contrastAdd * 0.70;
		vec3 pos = max(dst.rgb * effMult + effAdd, vec3(0.0));
		vec3 over = max(pos - vec3(0.84), vec3(0.0));
		color.rgb = clamp(min(pos, vec3(0.84)) + over / (vec3(1.0) + over * 3.5), 0.0, 1.0);
	}else{
		color.rgb = clamp(dst.rgb*u_contrastMult + u_contrastAdd, 0.0, 1.0);
	}
	if(u_postfxVignette.w > 0.001){
		vec2 dv = v_tex0 - vec2(0.5);
		dv.x *= sqrt(max(u_postfxVignette.x, 0.01));
		float vigT = clamp(length(dv) * 2.0 * u_postfxVignette.y + u_postfxVignette.z, 0.0, 1.0);
		float vigFactor = vigT * vigT * (3.0 - 2.0 * vigT) * u_postfxVignette.w;
		color.rgb = mix(color.rgb, u_postfxContrast.rgb, vigFactor);
	}
	color.a = 1.0;

	FRAGCOLOR(color);
}

