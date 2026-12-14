"""Check the GLSL actually embedded in the GL3 build, not just the .vert/.frag files.

Set GLSLANG_VALIDATOR to glslangValidator (or glslang-standalone) to link the
same shader combinations as librw and CustomPipes. Source/embed parity is
checked even on machines without a GLSL compiler.
"""

import ast
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
VENDOR = ROOT / "vendor/librw/src/gl/shaders"
EXTRAS = ROOT / "src/extras/shaders"
VALIDATOR = (os.environ.get("GLSLANG_VALIDATOR") or
             shutil.which("glslangValidator") or shutil.which("glslang"))

VENDOR_INCLUDES = {
    "header.vert": "header_vs.inc", "header.frag": "header_fs.inc",
    "default.vert": "default_vs_gl.inc", "simple.frag": "simple_fs_gl.inc",
    "skin.vert": "skin_gl.inc", "matfx_env.vert": "matfx_gl.inc",
    "matfx_env.frag": "matfx_gl.inc", "im2d.vert": "im2d_gl.inc",
    "im3d.vert": "im3d_gl.inc",
}


def embedded_source(source):
    """Decode the C strings from the .inc used by the renderer at runtime."""
    if source.parent == VENDOR:
        inc = VENDOR / VENDOR_INCLUDES[source.name]
    else:
        inc = EXTRAS / "obj" / (source.stem + "_" + source.suffix[1:] + ".inc")
    symbol = source.stem + "_" + source.suffix[1:] + "_src"
    block = inc.read_text().split("const char *" + symbol + " =\n", 1)[1]
    block = block.split("\n;", 1)[0]
    return "".join(ast.literal_eval(line) for line in block.splitlines() if line.strip())


def shader_decl(version):
    cpp = (ROOT / "vendor/librw/src/gl/gl3device.cpp").read_text()
    block = cpp.split("const char *shaderDecl" + version + " =\n", 1)[1]
    block = block.split('";', 1)[0] + '"'
    return "".join(ast.literal_eval(token) for token in
                   re.findall(r'"(?:[^"\\]|\\.)*"', block))


# (name, VS, FS, VS defines, FS defines). The extras use their own simple.frag.
FULL_LIGHTS = "#define DIRECTIONALS\n#define POINTLIGHTS\n#define SPOTLIGHTS\n"
PROGRAMS = [
    ("default", VENDOR / "default.vert", VENDOR / "simple.frag", "", "#define BRMATERIAL\n"),
    ("default_full", VENDOR / "default.vert", VENDOR / "simple.frag", FULL_LIGHTS, "#define BRMATERIAL\n"),
    ("skin", VENDOR / "skin.vert", VENDOR / "simple.frag", "", "#define BRMATERIAL\n#define BRSKIN\n"),
    ("skin_full", VENDOR / "skin.vert", VENDOR / "simple.frag", FULL_LIGHTS, "#define BRMATERIAL\n#define BRSKIN\n"),
    ("matfx", VENDOR / "matfx_env.vert", VENDOR / "matfx_env.frag", "", ""),
    ("matfx_full", VENDOR / "matfx_env.vert", VENDOR / "matfx_env.frag", FULL_LIGHTS, ""),
    ("shadow_static", VENDOR / "default.vert", VENDOR / "simple.frag", "", "#define SHADOW_DEPTH_PASS\n"),
    ("shadow_skin", VENDOR / "skin.vert", VENDOR / "simple.frag", "", "#define SHADOW_DEPTH_PASS\n"),
    ("im2d", VENDOR / "im2d.vert", VENDOR / "simple.frag", "", ""),
    ("im3d", VENDOR / "im3d.vert", VENDOR / "simple.frag", "", ""),
    ("neo_vehicle", EXTRAS / "neoVehicle.vert", EXTRAS / "neoVehicle.frag", FULL_LIGHTS, ""),
    ("neo_gloss", EXTRAS / "neoGloss.vert", EXTRAS / "neoGloss.frag", "", ""),
    ("neo_world", EXTRAS / "default_UV2.vert", EXTRAS / "neoWorldVC.frag", FULL_LIGHTS, ""),
    ("neo_rim", EXTRAS / "neoRim.vert", EXTRAS / "simple.frag", FULL_LIGHTS, "#define BRMATERIAL\n"),
    ("neo_rim_skin", EXTRAS / "neoRimSkin.vert", EXTRAS / "simple.frag", FULL_LIGHTS, "#define BRMATERIAL\n#define BRSKIN\n"),
    ("postfx_colourfilter", EXTRAS / "im2d.vert", EXTRAS / "colourfilterVC.frag", "", ""),
    ("postfx_contrast", EXTRAS / "im2d.vert", EXTRAS / "contrast.frag", "", ""),
]


class GL3ShaderTests(unittest.TestCase):
    def test_embedded_sources_match(self):
        for directory in (VENDOR, EXTRAS):
            for source in list(directory.glob("*.vert")) + list(directory.glob("*.frag")):
                with self.subTest(source=source.relative_to(ROOT)):
                    # The .inc generators omit empty lines, but not whitespace-only lines.
                    original = "".join(line for line in source.read_text().splitlines(keepends=True)
                                       if line not in ("\n", "\r\n"))
                    self.assertEqual(original, embedded_source(source))

    @unittest.skipUnless(VALIDATOR, "install glslangValidator to link GL3 shaders")
    def test_runtime_shader_programs_link(self):
        # These are the shader declarations selected by librw/gl3device.cpp (including ES 3.0).
        for version in ("330", "120", "310es", "300es", "100es"):
            decl = shader_decl(version)
            with tempfile.TemporaryDirectory(prefix="revc-gl3-shaders-") as folder:
                vs_path = Path(folder) / "program.vert"
                fs_path = Path(folder) / "program.frag"
                for name, vs, fs, vs_defines, fs_defines in PROGRAMS:
                    alpha_variants = (False, True) if name.startswith(("default", "skin", "matfx", "shadow_")) else (False,)
                    for no_alpha_test in alpha_variants:
                        with self.subTest(version=version, program=name, no_alpha_test=no_alpha_test):
                            vs_path.write_text(decl + vs_defines + embedded_source(VENDOR / "header.vert") + embedded_source(vs))
                            fs_path.write_text(decl + fs_defines + ("#define NO_ALPHATEST\n" if no_alpha_test else "") +
                                               embedded_source(VENDOR / "header.frag") + embedded_source(fs))
                            result = subprocess.run([VALIDATOR, "-l", str(vs_path), str(fs_path)],
                                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
                            self.assertEqual(result.returncode, 0, result.stdout)

    @unittest.skipUnless(VALIDATOR, "install glslangValidator to link GL3 shaders")
    def test_custom_skydome_shader_links(self):
        sky_cpp = (ROOT / "src/extras/custom/CustomSky.cpp").read_text()
        def extract_cstr(var):
            blk = sky_cpp.split("static const char *" + var + " =\n", 1)[1].split(";\n", 1)[0]
            return "".join(ast.literal_eval(t) for t in re.findall(r'"(?:[^"\\]|\\.)*"', blk))
        vs_body = extract_cstr("s_skyDomeVertSrc")
        fs_body = extract_cstr("s_skyDomeFragSrc")
        for version in ("330", "120", "310es", "300es", "100es"):
            decl = shader_decl(version)
            with tempfile.TemporaryDirectory(prefix="revc-gl3-skydome-") as folder:
                vs_path = Path(folder) / "skydome.vert"
                fs_path = Path(folder) / "skydome.frag"
                with self.subTest(version=version):
                    vs_path.write_text(decl + embedded_source(VENDOR / "header.vert") + vs_body)
                    fs_path.write_text(decl + embedded_source(VENDOR / "header.frag") + fs_body)
                    result = subprocess.run([VALIDATOR, "-l", str(vs_path), str(fs_path)],
                                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
                    self.assertEqual(result.returncode, 0, result.stdout)

    @unittest.skipUnless(VALIDATOR, "install glslangValidator to link GL3 shaders")
    def test_mobile_terrain_and_water_shaders_link(self):
        pipes_cpp = (ROOT / "src/extras/custompipes_gl.cpp").read_text()
        water_cpp = (ROOT / "src/renderer/WaterLevel.cpp").read_text()
        def extract_cstr(text, var):
            blk = text.split("static const char *" + var + " =\n", 1)[1].split(";\n", 1)[0]
            return "".join(ast.literal_eval(t) for t in re.findall(r'"(?:[^"\\]|\\.)*"', blk))
        ter_vs = extract_cstr(pipes_cpp, "neoTerrain_vert_src")
        ter_fs = extract_cstr(pipes_cpp, "neoTerrain_frag_src")
        wat_vs = extract_cstr(water_cpp, "s_mobileWaterVS")
        wat_fs = extract_cstr(water_cpp, "s_mobileWaterFS")
        for version in ("330", "120", "310es", "300es", "100es"):
            decl = shader_decl(version)
            with tempfile.TemporaryDirectory(prefix="revc-gl3-mobile-") as folder:
                vs_path = Path(folder) / "mob.vert"
                fs_path = Path(folder) / "mob.frag"
                with self.subTest(version=version, program="neoTerrain"):
                    vs_path.write_text(decl + FULL_LIGHTS + embedded_source(VENDOR / "header.vert") + ter_vs)
                    fs_path.write_text(decl + embedded_source(VENDOR / "header.frag") + ter_fs)
                    result = subprocess.run([VALIDATOR, "-l", str(vs_path), str(fs_path)],
                                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
                    self.assertEqual(result.returncode, 0, result.stdout)
                with self.subTest(version=version, program="mobileWater"):
                    vs_path.write_text(decl + embedded_source(VENDOR / "header.vert") + wat_vs)
                    fs_path.write_text(decl + embedded_source(VENDOR / "header.frag") + wat_fs)
                    result = subprocess.run([VALIDATOR, "-l", str(vs_path), str(fs_path)],
                                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
                    self.assertEqual(result.returncode, 0, result.stdout)

    def test_view_matrix_eye_and_env_uniform_sync(self):
        gl3_cpp = (ROOT / "vendor/librw/src/gl/gl3device.cpp").read_text()
        # Column-major view inverse translation: E = -R^T * t (columns 0,1,2 dotted with col 3)
        self.assertIn("eye[0] = -(mat[0]*mat[12] + mat[1]*mat[13] + mat[2]*mat[14]);", gl3_cpp)
        self.assertIn("eye[1] = -(mat[4]*mat[12] + mat[5]*mat[13] + mat[6]*mat[14]);", gl3_cpp)
        self.assertIn("eye[2] = -(mat[8]*mat[12] + mat[9]*mat[13] + mat[10]*mat[14]);", gl3_cpp)
        self.assertIn("syncEnvironmentUniforms()", gl3_cpp)
        engine_cpp = (ROOT / "vendor/librw/src/engine.cpp").read_text()
        self.assertGreaterEqual(engine_cpp.count("gl3::syncEnvironmentUniforms();"), 4)

    def test_blayz_pbr_sky_and_postfx_contracts(self):
        h_vs = embedded_source(VENDOR / "header.vert")
        h_fs = embedded_source(VENDOR / "header.frag")
        skin_vs = embedded_source(VENDOR / "skin.vert")
        rim_skin_vs = embedded_source(EXTRAS / "neoRimSkin.vert")
        veh_fs = embedded_source(EXTRAS / "neoVehicle.frag")
        world_fs = embedded_source(EXTRAS / "neoWorldVC.frag")
        post_fs = embedded_source(EXTRAS / "colourfilterVC.frag")
        sky_cpp = (ROOT / "src/extras/custom/CustomSky.cpp").read_text()
        skin_cpp = (ROOT / "vendor/librw/src/gl/gl3skin.cpp").read_text()

        # Both skin pipelines register u_boneMatrices as UNIFORM_MAT4[64]
        self.assertIn('registerUniform("u_boneMatrices", UNIFORM_MAT4, 64)', skin_cpp)
        self.assertIn("uniform mat4 u_boneMatrices[64];", skin_vs)
        self.assertIn("uniform mat4 u_boneMatrices[64];", rim_skin_vs)
        self.assertNotIn("u_boneMatrices[64*3]", rim_skin_vs)

        for sym in ("BR_EvalBuildingVertexColor", "BR_EvalDynamicVertexColor", "DoPointSpotLight"):
            self.assertIn(sym, h_vs)
        for sym in ("BR_SRGBtoLINEAR", "BR_TonemapAces", "BR_StandardBRDF",
                    "BR_GetEnvBRDFApprox", "BR_GetSkySHDiffuse", "BR_ShadeMaterialHDR",
                    "SampleSunShadow", "BR_INV_PI", "u_colorGrade",
                    "u_csmMatrices[3]", "u_csmParams[3]", "u_csmSplits"):
            self.assertIn(sym, h_fs)
        # Stage 2: the mobile (u_atmosphere.x >= 1.5) shading look is gone;
        # desktop cascade shadows replaced it.
        for gone in ("BR_ApplyMobileColorGrade", "BR_ShadeMobileWorldLinear",
                     "u_atmosphere.x >= 1.5"):
            self.assertNotIn(gone, h_fs)
        self.assertIn("SampleVehicleParaboloidEnv", veh_fs)
        self.assertIn("u_brLightmap > 0.5", world_fs)
        self.assertIn("SampleBackbufferFXAA", post_fs)
        self.assertIn("br_sky_fbm", sky_cpp)
        self.assertIn("nightMix", sky_cpp)
        self.assertIn("HasValidRaster", sky_cpp)
        self.assertIn("flags |= rpGEOMETRYLIGHT | rpGEOMETRYMODULATEMATERIALCOLOR;", sky_cpp)
        self.assertIn("openBottom", sky_cpp)
        self.assertIn("#define BRSKIN", skin_cpp)
        for vs_file in (VENDOR / "default.vert", VENDOR / "skin.vert", VENDOR / "matfx_env.vert",
                        EXTRAS / "default_UV2.vert", EXTRAS / "neoRim.vert", EXTRAS / "neoRimSkin.vert"):
            self.assertIn("u_surfProps.w >= 1.5", embedded_source(vs_file))

    def test_inline_mobile_shader_sampler_and_varying_contracts(self):
        h_fs = embedded_source(VENDOR / "header.frag")
        pipes_cpp = (ROOT / "src/extras/custompipes_gl.cpp").read_text()
        water_cpp = (ROOT / "src/renderer/WaterLevel.cpp").read_text()
        sky_cpp = (ROOT / "src/extras/custom/CustomSky.cpp").read_text()

        def extract_cstr(text, var):
            blk = text.split("static const char *" + var + " =\n", 1)[1].split(";\n", 1)[0]
            return "".join(ast.literal_eval(t) for t in re.findall(r'"(?:[^"\\]|\\.)*"', blk))

        pairs = [
            ("skyDome", extract_cstr(sky_cpp, "s_skyDomeVertSrc"), extract_cstr(sky_cpp, "s_skyDomeFragSrc")),
            ("neoTerrain", extract_cstr(pipes_cpp, "neoTerrain_vert_src"), extract_cstr(pipes_cpp, "neoTerrain_frag_src")),
            ("mobileWater", extract_cstr(water_cpp, "s_mobileWaterVS"), extract_cstr(water_cpp, "s_mobileWaterFS")),
        ]
        for label, vs_body, fs_body in pairs:
            combined_fs = h_fs + "\n" + fs_body
            for sampler in set(re.findall(r"\btexture\s*\(\s*(tex\d+)\b", fs_body)):
                self.assertRegex(
                    combined_fs,
                    rf"uniform\s+sampler2D(?:Shadow)?\s+{re.escape(sampler)}\s*;",
                    f"{label} uses undeclared sampler {sampler}",
                )
            vs_outs = set(re.findall(r"VSOUT\s+(\w+\s+\w+)\s*;", vs_body))
            fs_ins = set(re.findall(r"FSIN\s+(\w+\s+\w+)\s*;", fs_body))
            self.assertEqual(fs_ins, vs_outs, f"{label} VSOUT/FSIN mismatch")

        self.assertNotIn("registerUniform(", sky_cpp)
        self.assertIn("s_mobileWaterShaderTried", water_cpp)

    def test_mobile_matfx_vehicle_and_sky_contracts(self):
        h_fs = embedded_source(VENDOR / "header.frag")
        matfx_fs = embedded_source(VENDOR / "matfx_env.frag")
        veh_fs = embedded_source(EXTRAS / "neoVehicle.frag")
        world_fs = embedded_source(EXTRAS / "neoWorldVC.frag")
        sky_cpp = (ROOT / "src/extras/custom/CustomSky.cpp").read_text()
        renderer_cpp = (ROOT / "src/renderer/Renderer.cpp").read_text()
        postfx_cpp = (ROOT / "src/extras/postfx.cpp").read_text()

        # Stage 2: mobile world/shadow parity paths were removed; cascade
        # shadows + the desktop ACES pipeline are the only paths now.
        self.assertNotIn("0.55 * (1.0 - mVis)", h_fs)
        self.assertNotIn("u_atmosphere.x >= 1.5", h_fs)
        self.assertNotIn("over / (vec3(1.0) + over * 4.0)", h_fs)
        self.assertIn("0.65f", renderer_cpp)	# Android lightmapMulti feed kept
        self.assertIn("int CPostFX::EffectSwitch = POSTFX_OFF;", postfx_cpp)

        # matfx_env keeps the desktop Fresnel [0.15, 0.70] legacy path; the
        # mobile shading branch (u_atmosphere.x >= 1.5) is gone.
        self.assertNotIn("if(u_atmosphere.x >= 1.5)", matfx_fs)
        self.assertIn("0.15, 0.70", matfx_fs)
        self.assertNotIn("BR_ShadeMobileWorldLinear(", matfx_fs)
        self.assertNotIn("BR_ApplyMobileColorGrade(", matfx_fs)

        # Desktop neoVehicle: analytic env energy, glass via isGlass,
        # vertex-baked point/spot lights, shared GGX smoothness ramp.
        self.assertIn("0.15, 0.85", veh_fs)
        self.assertIn("* 0.72", veh_fs)
        self.assertIn("v_pointSpot", veh_fs)
        self.assertIn("else if(isGlass > 0.5)", veh_fs)
        self.assertIn("mix(0.30, 0.78", veh_fs)

        # Procedural SkyDome restores prevAtmos and gates mobile stars strictly to hours 0..4 and 23
        self.assertIn("uniform vec4 u_skyTopColor;", sky_cpp)
        self.assertIn("rw::setAtmosphereParams(prevAtmos);", sky_cpp)
        self.assertIn("starVis", sky_cpp)
        self.assertIn("(curHour <= 4 || curHour > 22) ? 1.0f : 0.0f", sky_cpp)

        for name, src in (("header.frag", h_fs), ("matfx_env.frag", matfx_fs),
                          ("neoVehicle.frag", veh_fs), ("neoWorldVC.frag", world_fs)):
            self.assertEqual(src.count("{"), src.count("}"), f"{name} unbalanced braces")
            self.assertEqual(src.count("("), src.count(")"), f"{name} unbalanced parens")

    def test_all_glsl_variants_preprocessor_and_contracts(self):
        """Static GLSL preprocessor + syntax/signature validator across all 5 GLSL versions."""
        def strip_comments(src):
            src = re.sub(r'/\*.*?\*/', '', src, flags=re.S)
            return re.sub(r'//.*', '', src)

        def eval_expr(expr, defs):
            expr = expr.strip()
            expr = re.sub(r'\bdefined\s*\(\s*(\w+)\s*\)', lambda m: "1" if m.group(1) in defs else "0", expr)
            expr = re.sub(r'\bdefined\s+(\w+)\b', lambda m: "1" if m.group(1) in defs else "0", expr)
            expr = expr.replace("&&", " and ").replace("||", " or ").replace("!", " not ")
            def repl_id(m):
                w = m.group(0)
                if w in ("and", "or", "not"):
                    return w
                val = defs.get(w, "0")
                return str(val) if val not in ("", None) else "1"
            expr = re.sub(r'\b[A-Za-z_]\w*\b', repl_id, expr)
            try:
                return bool(eval(expr, {"__builtins__": {}}, {}))
            except Exception:
                return True

        def preprocess(src):
            defs = {}
            out = []
            stack = []
            for line in src.splitlines():
                s = line.strip()
                if s.startswith("#"):
                    m = re.match(r'#\s*(\w+)(.*)', s)
                    if m:
                        kw, rest = m.group(1), m.group(2).strip()
                        pa = all(x[2] for x in stack)
                        if kw == "ifdef":
                            c = pa and (rest.split()[0] in defs)
                            stack.append([pa, c, c]); continue
                        elif kw == "ifndef":
                            c = pa and (rest.split()[0] not in defs)
                            stack.append([pa, c, c]); continue
                        elif kw == "if":
                            c = pa and eval_expr(rest, defs)
                            stack.append([pa, c, c]); continue
                        elif kw == "elif":
                            if stack:
                                p_a, bt, _ = stack[-1]
                                c = p_a and (not bt) and eval_expr(rest, defs)
                                stack[-1] = [p_a, bt or c, c]
                            continue
                        elif kw == "else":
                            if stack:
                                p_a, bt, _ = stack[-1]
                                stack[-1] = [p_a, True, p_a and (not bt)]
                            continue
                        elif kw == "endif":
                            if stack:
                                stack.pop()
                            continue
                        elif kw == "define" and pa:
                            dm = re.match(r'(\w+)(?:\s+(.*))?$', rest)
                            if dm:
                                defs[dm.group(1)] = (dm.group(2) or "1").strip()
                        elif kw == "undef" and pa:
                            defs.pop(rest.split()[0], None)
                if all(x[2] for x in stack):
                    out.append(line)
            return "\n".join(out), defs

        def split_args(arg_str):
            if not arg_str.strip():
                return []
            args, depth, cur = [], 0, []
            for ch in arg_str:
                if ch in "([{": depth += 1
                elif ch in ")]}": depth -= 1
                if ch == "," and depth == 0:
                    args.append("".join(cur).strip()); cur = []
                else:
                    cur.append(ch)
            if cur:
                args.append("".join(cur).strip())
            return args

        def extract_cstr(text, var):
            blk = text.split("static const char *" + var + " =\n", 1)[1].split(";\n", 1)[0]
            return "".join(ast.literal_eval(t) for t in re.findall(r'"(?:[^"\\]|\\.)*"', blk))

        pipes_cpp = (ROOT / "src/extras/custompipes_gl.cpp").read_text()
        water_cpp = (ROOT / "src/renderer/WaterLevel.cpp").read_text()
        sky_cpp = (ROOT / "src/extras/custom/CustomSky.cpp").read_text()
        inline_pairs = [
            ("skyDome", extract_cstr(sky_cpp, "s_skyDomeVertSrc"), extract_cstr(sky_cpp, "s_skyDomeFragSrc"), "", ""),
            ("neoTerrain", extract_cstr(pipes_cpp, "neoTerrain_vert_src"), extract_cstr(pipes_cpp, "neoTerrain_frag_src"), FULL_LIGHTS, ""),
            ("mobileWater", extract_cstr(water_cpp, "s_mobileWaterVS"), extract_cstr(water_cpp, "s_mobileWaterFS"), "", ""),
        ]

        h_vs = embedded_source(VENDOR / "header.vert")
        h_fs = embedded_source(VENDOR / "header.frag")
        for version in ("330", "120", "310es", "300es", "100es"):
            decl = shader_decl(version)
            combos = []
            for name, vs, fs, vs_def, fs_def in PROGRAMS:
                alpha_variants = (False, True) if name.startswith(("default", "skin", "matfx", "shadow_")) else (False,)
                for no_alpha in alpha_variants:
                    combos.append((
                        f"{name}:noalpha={no_alpha}",
                        decl + vs_def + h_vs + embedded_source(vs),
                        decl + fs_def + ("#define NO_ALPHATEST\n" if no_alpha else "") + h_fs + embedded_source(fs),
                    ))
            for name, vs_b, fs_b, vs_def, fs_def in inline_pairs:
                combos.append((name, decl + vs_def + h_vs + vs_b, decl + fs_def + h_fs + fs_b))

            for label, vs_raw, fs_raw in combos:
                with self.subTest(version=version, program=label):
                    vs_pp, vs_defs = preprocess(strip_comments(vs_raw))
                    fs_pp, fs_defs = preprocess(strip_comments(fs_raw))
                    self.assertEqual(vs_pp.count("{"), vs_pp.count("}"))
                    self.assertEqual(vs_pp.count("("), vs_pp.count(")"))
                    self.assertEqual(fs_pp.count("{"), fs_pp.count("}"))
                    self.assertEqual(fs_pp.count("("), fs_pp.count(")"))

                    vs_outs = {re.sub(r'\s+', ' ', x.strip())
                               for x in re.findall(r'\bVSOUT\s+((?:flat\s+|smooth\s+)?\w+\s+\w+(?:\[\d+\])?)\s*;', vs_pp)}
                    fs_ins = {re.sub(r'\s+', ' ', x.strip())
                              for x in re.findall(r'\bFSIN\s+((?:flat\s+|smooth\s+)?\w+\s+\w+(?:\[\d+\])?)\s*;', fs_pp)}
                    self.assertEqual(fs_ins, vs_outs)

                    decls_sampler = set(re.findall(r'\buniform\s+sampler\w+\s+(tex\d+)\s*;', fs_pp))
                    used_sampler = set(re.findall(r'\btexture(?:2D|Lod|2DLod|Proj|2DProj)?\s*\(\s*(tex\d+)\b', fs_pp))
                    self.assertEqual(used_sampler - decls_sampler, set())

                    if version in ("120", "100es"):
                        for code in (vs_pp, fs_pp):
                            self.assertNotIn("layout(", code)
                            self.assertIsNone(re.search(r'\bswitch\s*\(', code))
                        if version == "100es":
                            for code in (vs_pp, fs_pp):
                                self.assertIsNone(re.search(r'\btextureLod\s*\(', code))

                    for code, defs in ((vs_pp, vs_defs), (fs_pp, fs_defs)):
                        fn_sigs = {}
                        for m in re.finditer(r'(?:^|\n)\s*(?:void|float|vec[234]|mat[234]|int|bool)\s+([A-Za-z_]\w*)\s*\(([^)]*)\)\s*(?:\{|;)', code):
                            fname = m.group(1)
                            pr = m.group(2).strip()
                            fn_sigs.setdefault(fname, set()).add(0 if pr in ("", "void") else len(split_args(pr)))
                        for m in re.finditer(r'\b([A-Za-z_]\w*)\s*\(', code):
                            fname = m.group(1)
                            if fname not in fn_sigs:
                                continue
                            if re.search(r'(?:void|float|vec[234]|mat[234]|int|bool)\s+$', code[max(0, m.start()-20):m.start()]):
                                continue
                            idx = m.end(); depth = 1; start = idx
                            while idx < len(code) and depth > 0:
                                if code[idx] == "(": depth += 1
                                elif code[idx] == ")": depth -= 1
                                idx += 1
                            if depth == 0:
                                self.assertIn(len(split_args(code[start:idx-1])), fn_sigs[fname],
                                              f"{fname}() wrong arity")
                        self.assertEqual(re.findall(r'(?<![A-Za-z0-9_])\d+\.\d*[fF]\b', code), [])
                        code_no_pp = "\n".join(l for l in code.splitlines() if not l.strip().startswith("#"))
                        declared_u = set(re.findall(r'\buniform\s+\w+\s+(\w+)(?:\[\w+\])?\s*;', code_no_pp)) | set(defs.keys())
                        used_u = set(re.findall(r'\b(u_[A-Za-z0-9_]+)\b', code_no_pp))
                        self.assertEqual(used_u - declared_u, set())

    def test_br_stage1_to_3_shader_and_pipeline_contracts(self):
        h_vs = embedded_source(VENDOR / "header.vert")
        h_fs = embedded_source(VENDOR / "header.frag")
        def_vs = embedded_source(VENDOR / "default.vert")
        mat_vs = embedded_source(VENDOR / "matfx_env.vert")
        uv2_vs = embedded_source(EXTRAS / "default_UV2.vert")
        simple_fs = embedded_source(VENDOR / "simple.frag")
        mat_fs = embedded_source(VENDOR / "matfx_env.frag")
        world_fs = embedded_source(EXTRAS / "neoWorldVC.frag")
        veh_fs = embedded_source(EXTRAS / "neoVehicle.frag")
        cf_fs = embedded_source(EXTRAS / "colourfilterVC.frag")
        ct_fs = embedded_source(EXTRAS / "contrast.frag")

        gl3dev_cpp = (ROOT / "vendor/librw/src/gl/gl3device.cpp").read_text()
        gl3render_cpp = (ROOT / "vendor/librw/src/gl/gl3render.cpp").read_text()
        gl3matfx_cpp = (ROOT / "vendor/librw/src/gl/gl3matfx.cpp").read_text()
        gl3skin_cpp = (ROOT / "vendor/librw/src/gl/gl3skin.cpp").read_text()
        pipes_cpp = (ROOT / "src/extras/custompipes_gl.cpp").read_text()
        water_cpp = (ROOT / "src/renderer/WaterLevel.cpp").read_text()
        sky_cpp = (ROOT / "src/extras/custom/CustomSky.cpp").read_text()
        postfx_cpp = (ROOT / "src/extras/postfx.cpp").read_text()
        main_cpp = (ROOT / "src/core/main.cpp").read_text()

        # Global BR Stage 1-3 uniforms declared & registered
        for u in ("u_colorInterp", "u_clipPlane", "u_snowParams", "u_snowColor",
                  "u_skyUnderColor", "u_emissiveColorAlpha", "u_emissiveStrength",
                  "u_emissiveSaturation", "u_postfxVignette", "u_postfxContrast"):
            self.assertIn(u, h_fs)
            self.assertIn(f'registerUniform("{u}"', gl3dev_cpp)
        self.assertIn("u_colorInterp", h_vs)
        for s in ("uniform sampler2D tex3;", "uniform sampler2D tex5;"):
            self.assertIn(s, h_fs)

        # Day/night ExtraVertColors interpolation in all 4 world/building vertex shaders
        for src in (def_vs, mat_vs, uv2_vs, pipes_cpp):
            self.assertIn("u_colorInterp.x", src)

        # BR helper functions in header.frag & usage across pipelines
        for fn in ("BR_CheckClipPlane", "BR_ApplyColorGradeMatrix", "BR_ApplySnow",
                   "BR_EvalEmissiveNightScale", "BR_EvalEmissiveContribution"):
            self.assertIn(fn, h_fs)
        for src in (simple_fs, mat_fs, world_fs, veh_fs, pipes_cpp):
            self.assertIn("BR_CheckClipPlane(", src)
        for src in (simple_fs, world_fs):
            self.assertIn("BR_EvalEmissiveContribution(", src)
            self.assertIn("BR_EvalEmissiveNightScale(", src)
        for src in (cf_fs, ct_fs):
            self.assertIn("u_postfxVignette", src)
            self.assertIn("u_postfxContrast", src)

        # 2-pass smooth alpha + snow stage 3 + BR material bind/finish
        self.assertIn("setupBrMaterialForMesh", gl3dev_cpp)
        self.assertIn("finishBrMaterialForMesh", gl3dev_cpp)
        self.assertIn("bindSnowTextureStage", gl3dev_cpp)
        self.assertNotIn("setUniform(u_emissiveColorAlpha, one4)", gl3dev_cpp)
        self.assertNotIn("setUniform(u_emissiveStrength, one4)", gl3dev_cpp)
        self.assertNotIn("setUniform(u_emissiveSaturation, one4)", gl3dev_cpp)
        self.assertNotIn("setUniform(u_envMapCoef, one4)", gl3dev_cpp)
        # Building emissive materials must not pulse with getEmissiveBlink(), only BR_MATF_VEHICLE
        setup_blk = gl3dev_cpp.split("setupBrMaterialForMesh(", 1)[1].split("\nvoid\nfinishBrMaterialForMesh", 1)[0]
        self.assertIn("getEmissiveBlink()", setup_blk)
        self.assertNotRegex(setup_blk, r'emissionPulse\s*>\s*0\.01f\)')
        # Shadow pass must save/reset/restore ALPHATESTFUNC/ALPHATESTREF and respect cutout/terrain/texture-alpha flags
        shadow_blk = gl3dev_cpp.split("beginShadowPass(", 1)[1]
        self.assertIn("ALPHATESTFUNC", shadow_blk)
        self.assertIn("ALPHATESTREF", shadow_blk)
        self.assertIn("BR_MATF_OPACITY_CUTOUT", shadow_blk)
        self.assertIn("BR_MATF_TERRAIN", shadow_blk)
        self.assertIn("hasTexAlpha", shadow_blk)
        # Unlit static geometry (u_surfProps.w >= 1.5) must still receive sun shadows when u_atmosphere.x >= 0.5
        shade_blk = h_fs.split("ShadeWorldSurfaceEx(", 1)[1].split("\nvec4\n", 1)[0]
        self.assertIn("SampleSunShadow(", shade_blk.split("u_surfProps.w >= 1.5", 1)[1])
        self.assertIn("drawBrInstWithSmoothAlpha", gl3render_cpp)
        self.assertIn("242", gl3render_cpp)
        for src in (gl3render_cpp, gl3matfx_cpp, gl3skin_cpp, pipes_cpp):
            self.assertIn("setupBrMaterialForMesh", src)
            self.assertIn("finishBrMaterialForMesh", src)
            self.assertIn("drawBrInstWithSmoothAlpha", src)
        for fn_hdr in ("rimSkinRenderCB(", "rimRenderCB(", "AtomicFirstPass(", "RenderBlendPass("):
            blk = pipes_cpp.split(fn_hdr, 1)[1].split("\n}\n", 1)[0]
            self.assertIn("setupBrMaterialForMesh(", blk, fn_hdr)
            self.assertIn("finishBrMaterialForMesh(", blk, fn_hdr)
            self.assertIn("drawBrInstWithSmoothAlpha(", blk, fn_hdr)
        rim_fs = embedded_source(EXTRAS / "simple.frag")
        self.assertIn("BR_CheckClipPlane(", rim_fs)
        self.assertIn("BR_EvalEmissiveContribution(", rim_fs)
        self.assertIn("BR_EvalEmissiveNightScale(", rim_fs)

        # Sun shadow coverage, caster streaming, clump spheres & collision relinking contracts
        sun_shadow_cpp = (ROOT / "src/renderer/SunShadowMap.cpp").read_text()
        file_loader_cpp = (ROOT / "src/core/FileLoader.cpp").read_text()
        custom_world_cpp = (ROOT / "src/extras/custom/CustomWorld.cpp").read_text()
        streaming_cpp = (ROOT / "src/core/Streaming.cpp").read_text()
        renderer_cpp = (ROOT / "src/renderer/Renderer.cpp").read_text()
        custompipes_cpp = (ROOT / "src/extras/custompipes.cpp").read_text()
        self.assertIn("GetBigBuildingList", sun_shadow_cpp)
        self.assertIn("ms_aVisibleEntityPtrs", sun_shadow_cpp)
        self.assertIn("TryGetRwAtomicWorldSphere", sun_shadow_cpp)
        self.assertIn("rpCLUMP", sun_shadow_cpp)
        self.assertIn("RequestPendingCasters", sun_shadow_cpp)
        self.assertIn("RequestPendingCasters", streaming_cpp)
        self.assertIn("ms_colModelBBox", sun_shadow_cpp)
        self.assertNotIn("smi->m_noShadows", sun_shadow_cpp)
        self.assertIn("ForEachAllocatedSector", file_loader_cpp)
        relink_blk = file_loader_cpp.split("ForEachAllocatedSector", 1)[1]
        self.assertLess(relink_blk.index("CWorld::Remove(relink[ri])"),
                        relink_blk.index("mi->SetColModel(col, true)"))
        self.assertNotIn("m.flags & 0x20", custom_world_cpp)
        self.assertIn("TOINT(poly[a1].x) > xend", renderer_cpp)
        gloss_clump_blk = custompipes_cpp.split("AttachGlossPipe(rw::Clump *clump)", 1)[1].split("\n}\n", 1)[0]
        self.assertIn("AttachGlossPipe(rw::Atomic::fromClump", gloss_clump_blk)
        self.assertIn("isStreetLamp ? true", file_loader_cpp)
        self.assertIn("LIGHT_ON_NIGHT", file_loader_cpp.split("CFileLoader::Load2dEffect", 1)[1].split("case EFFECT_PARTICLE", 1)[0])

        # Terrain texture stages {1, 2, 4, 6} + mask on stage 7 without clobbering 3 & 5
        self.assertIn("{ 1, 2, 4, 6 }", pipes_cpp)
        self.assertIn("setTexture(7,", pipes_cpp)
        self.assertIn("uniform sampler2D tex6;", pipes_cpp)
        self.assertIn("uniform sampler2D tex7;", pipes_cpp)
        self.assertIn("u_terrainMaskFlipV", pipes_cpp)
        self.assertIn("u_terrainAlphaFade", pipes_cpp)
        self.assertIn('registerUniform("u_terrainMaskFlipV"', pipes_cpp)
        self.assertIn('registerUniform("u_terrainAlphaFade"', pipes_cpp)
        self.assertIn("IsGpuTerrainSplatMaterial", pipes_cpp.split("AtomicFirstPass(", 1)[1].split("\n}\n", 1)[0])
        self.assertIn("TryRenderTerrainMesh(", pipes_cpp.split("RenderBlendPass(", 1)[1].split("\n}\n", 1)[0])

        def extract_pipe_cstr(var):
            blk = pipes_cpp.split("static const char *" + var + " =\n", 1)[1].split(";\n", 1)[0]
            return "".join(ast.literal_eval(t) for t in re.findall(r'"(?:[^"\\]|\\.)*"', blk))

        ter_vs = extract_pipe_cstr("neoTerrain_vert_src")
        ter_fs = extract_pipe_cstr("neoTerrain_frag_src")
        ter_try = pipes_cpp.split("TryRenderTerrainMesh(", 1)[1].split("\n}\n", 1)[0]
        # Mask UV must come straight from in_tex0 (not stage 0's u_uvMatrix), and mask tex must not force CLAMP.
        self.assertNotIn("u_uvMatrix", ter_vs)
        self.assertIn("v_tex0 = in_tex0;", ter_vs)
        self.assertNotIn("m->texture->setAddressU(Texture::CLAMP)", ter_try)
        self.assertNotIn("m->texture->setAddressV(Texture::CLAMP)", ter_try)
        self.assertEqual(re.findall(r'(?<![A-Za-z0-9_])\d+\.\d*[fF]\b', ter_vs + ter_fs), [])
        ter_declared_u = (set(re.findall(r'\buniform\s+\w+\s+(\w+)(?:\[\w+\])?\s*;', h_vs + h_fs + ter_vs + ter_fs)))
        ter_used_u = set(re.findall(r'\b(u_[A-Za-z0-9_]+)\b', ter_vs + ter_fs))
        self.assertEqual(ter_used_u - ter_declared_u, set())

        # Water RT planar reflection + pass wrappers + SkyUnderColor
        self.assertIn("u_waterReflVP", water_cpp)
        self.assertIn("uniform sampler2D tex8;", water_cpp)
        self.assertIn("BeginWaterShaderPass", water_cpp)
        self.assertIn("EndWaterShaderPass", water_cpp)
        self.assertIn("RenderReflection", water_cpp)
        self.assertIn("CWaterLevel::RenderReflection()", main_cpp)
        self.assertIn("u_skyUnderColor", sky_cpp)
        self.assertIn("ResetVignette()", postfx_cpp)

    def test_sky_render_path_contracts(self):
        main_cpp = (ROOT / "src/core/main.cpp").read_text()
        pipes_cpp = (ROOT / "src/extras/custompipes.cpp").read_text()
        water_cpp = (ROOT / "src/renderer/WaterLevel.cpp").read_text()
        sky_cpp = (ROOT / "src/extras/custom/CustomSky.cpp").read_text()

        # Stage C: the vanilla CClouds sprite path is mutually exclusive with
        # the custom sky - both render sites are guarded, so sprite clouds
        # can never draw over the rendered dome.
        self.assertEqual(
            main_cpp.count("if(!CCustomSky::Render(TheCamera.GetPosition(), false)){"), 2)
        self.assertEqual(main_cpp.count("CClouds::Render();"), 2)

        # Stage C: planar water reflections + env probes draw the same custom
        # sky (dome or procedural sphere) through the forEnvMap entry point.
        self.assertEqual(pipes_cpp.count("CCustomSky::Render("), 2)
        self.assertIn("CCustomSky::Render(probePos, true)", pipes_cpp)
        self.assertIn(
            "CCustomSky::Render(CVector(dstM->pos.x, dstM->pos.y, dstM->pos.z), true)",
            water_cpp)

        # Stage C: procedural sphere fallback keeps AUTO on the shader dome
        # even when the BR_SkyDome assets are absent.
        self.assertIn("PrepareProceduralSkyDome", sky_cpp)
        self.assertIn("RpGeometryCreate", sky_cpp)
        self.assertIn("RpAtomicSetGeometry", sky_cpp)
        self.assertIn("s_hasSkyDome = true;", sky_cpp)


if __name__ == "__main__":
    unittest.main()
