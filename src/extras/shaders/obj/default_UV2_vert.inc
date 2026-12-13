const char *default_UV2_vert_src =
"VSIN(ATTRIB_POS)	vec3 in_pos;\n"

"VSOUT vec4 v_color;\n"
"VSOUT vec2 v_tex0;\n"
"VSOUT vec2 v_tex1;\n"
"VSOUT float v_fog;\n"
"VSOUT vec3 v_worldPos;\n"
"VSOUT vec3 v_worldNormal;\n"

"void\n"
"main(void)\n"
"{\n"
"	vec4 Vertex = u_world * vec4(in_pos, 1.0);\n"
"	gl_Position = u_proj * u_view * Vertex;\n"
"	vec3 Normal = u_normalMat * in_normal;\n"

"	v_tex0 = (u_uvMatrix * vec4(in_tex0, 0.0, 1.0)).xy;\n"
"	v_tex1 = in_tex1;\n"

"	if(u_atmosphere.x > 0.5 || u_surfProps.w >= 1.5){\n"
"		vec4 brCol = mix(in_weights, in_color, clamp(u_colorInterp.x, 0.0, 1.0));\n"
"		v_color = BR_EvalBuildingVertexColor(brCol, u_matColor, Vertex.xyz, Normal);\n"
"	}else{\n"
"		v_color = in_color;\n"
"		v_color.rgb += HemisphereAmbientVS(Normal, u_ambLight.rgb*surfAmbient);\n"
"		v_color.rgb += DoDynamicLight(Vertex.xyz, Normal)*surfDiffuse;\n"
"		v_color = clamp(v_color, 0.0, 1.0);\n"
"		v_color *= u_matColor;\n"
"	}\n"

"	v_worldPos = Vertex.xyz;\n"
"	v_worldNormal = Normal;\n"
"	v_fog = DoFog(gl_Position.w);\n"
"}\n"
;
