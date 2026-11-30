const char *contrast_frag_src =
"uniform sampler2D tex0;\n"
"uniform vec3 u_contrastAdd;\n"
"uniform vec3 u_contrastMult;\n"

"FSIN vec4 v_color;\n"
"FSIN vec2 v_tex0;\n"
"FSIN float v_fog;\n"

"void\n"
"main(void)\n"
"{\n"
"	vec4 dst = texture(tex0, vec2(v_tex0.x, 1.0-v_tex0.y));\n"
"	vec4 color;\n"
"	color.rgb = clamp(dst.rgb*u_contrastMult + u_contrastAdd, 0.0, 1.0);\n"
"	if(u_postfxVignette.w > 0.001){\n"
"		vec2 dv = v_tex0 - vec2(0.5);\n"
"		dv.x *= sqrt(max(u_postfxVignette.x, 0.01));\n"
"		float vigT = clamp(length(dv) * 2.0 * u_postfxVignette.y + u_postfxVignette.z, 0.0, 1.0);\n"
"		float vigFactor = vigT * vigT * (3.0 - 2.0 * vigT) * u_postfxVignette.w;\n"
"		color.rgb = mix(color.rgb, u_postfxContrast.rgb, vigFactor);\n"
"	}\n"
"	color.a = 1.0;\n"

"	FRAGCOLOR(color);\n"
"}\n"

;
