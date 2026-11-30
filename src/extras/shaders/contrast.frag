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
	color.rgb = clamp(dst.rgb*u_contrastMult + u_contrastAdd, 0.0, 1.0);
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

