"""Source-level contracts for the shadow rework (Stage3).

Guards the properties that are easy to regress silently: authored cascade
boundaries, per-cascade texel-scaled bias packing, the anisotropic strip
texel fix, cascade cross-fade in the shader, runtime atlas sizing with
FBO recreation, and the absence of the old compile-time map size.
"""

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SHADERS = ROOT / "vendor/librw/src/gl/shaders"
RWGL3 = ROOT / "vendor/librw/src/gl"
RENDERER = ROOT / "src/renderer"


def read(path):
    return path.read_text(encoding="utf-8", errors="replace")


class CascadeBoundaryContracts(unittest.TestCase):
    def test_authored_boundaries_in_math_header(self):
        src = read(RENDERER / "SunShadowMath.h")
        # GetCascadeBoundaries exists with the authored {16,55,180}/{20,180}.
        self.assertIn("GetCascadeBoundaries", src)
        fn = src.split("GetCascadeBoundaries", 1)[1]
        self.assertRegex(fn, r"outSplits\[0\]\s*=\s*16\.0f")
        self.assertRegex(fn, r"outSplits\[1\]\s*=\s*55\.0f")
        self.assertRegex(fn, r"outSplits\[0\]\s*=\s*20\.0f")
        # Far plane of the shadowed range.
        self.assertRegex(fn, r"outSplits\[2\]\s*=\s*180\.0f")

    def test_extent_floors_and_depth_margin(self):
        src = read(RENDERER / "SunShadowMath.h")
        self.assertRegex(src, r"\{14\.0f,\s*40\.0f,\s*90\.0f\}")
        # Near-slice depth reach widened48 ->96 for far casters.
        self.assertRegex(src, r"halfDepth = span \* 0\.9f \+ 96\.0f")

    def test_sun_shadow_map_uses_authored_boundaries(self):
        src = read(RENDERER / "SunShadowMap.cpp")
        self.assertIn("SunShadowMath::GetCascadeBoundaries(cascadeCount, csmSplits)", src)
        # The generic lambda splitter is no longer the runtime path.
        self.assertNotIn("ComputeCascadeSplits(1.0f", src)


class BiasPackingContracts(unittest.TestCase):
    def test_per_cascade_bias_packed_into_csm_params(self):
        src = read(RENDERER / "SunShadowMap.cpp")
        self.assertIn("CascadeNormalOffset(", src)
        self.assertIn("CascadeDepthTexelNdc(", src)
        # z = world normal offset, w = depth-texel NDC.
        self.assertRegex(src, r"csmParams\[ci\]\[2\]\s*=\s*SunShadowMath::CascadeNormalOffset")
        self.assertRegex(src, r"csmParams\[ci\]\[3\]\s*=\s*SunShadowMath::CascadeDepthTexelNdc")

    def test_shader_uses_texel_scaled_bias(self):
        src = read(SHADERS / "header.frag")
        # Depth bias is the per-cascade depth texel scaled by slope.
        self.assertIn("u_csmParams[cascade].w * (1.0 + 2.5 * slope)", src)
        # Normal offset comes from the per-cascade world value.
        self.assertIn("u_csmParams[cascade].z * (0.45 + 1.15 * slope)", src)
        # Old drift-prone constants are gone from the shadow path.
        shadow_fn = src.split("float SampleCascadePCF", 1)[1].split(
            "float SampleSunShadow", 1)[0]
        self.assertNotIn("0.0006", shadow_fn)
        self.assertNotIn("u_shadowParams.z *", shadow_fn)


class CascadeBlendAndPcfContracts(unittest.TestCase):
    def test_cross_cascade_blend_band(self):
        src = read(SHADERS / "header.frag")
        self.assertIn("SampleCascadePCF", src)
        # Blend over the last15% of the slice into the next cascade.
        self.assertIn("mix(splitLo, splitHi, 0.85)", src)
        self.assertIn("smoothstep(band, splitHi, camDist)", src)
        self.assertIn("float(cascade + 1) < u_csmSplits.w", src)

    def test_per_cascade_radius_and_isotropic_texels(self):
        src = read(SHADERS / "header.frag")
        self.assertIn("radiusTexels = cascade == 0 ? 1.25", src)
        self.assertIn("1.75", src)
        self.assertIn("2.5", src)
        # Strip texels are un-scaled on Y: the kernel must divide the strip
        # fraction back out, or the penumbra is under-blurred vertically.
        self.assertIn("u_shadowParams.y / max(u_csmParams[cascade].x", src)


class RuntimeAtlasSizeContracts(unittest.TestCase):
    def test_runtime_size_declaration(self):
        hdr = read(RWGL3 / "rwgl3.h")
        self.assertIn("extern int32 shadowMapSize", hdr)
        self.assertNotIn("SHADOW_MAP_SIZE", hdr)

    def test_tier_selects_atlas_size(self):
        src = read(RENDERER / "SunShadowMap.cpp")
        self.assertRegex(
            src,
            r"rw::gl3::shadowMapSize = shadowTier >= graphicspresets::QUALITY_HIGH \? 4096 : 2048")
        self.assertIn("const int mapSize = rw::gl3::shadowMapSize;", src)

    def test_fbo_recreated_on_size_change(self):
        src = read(RWGL3 / "gl3device.cpp")
        self.assertIn("int32 shadowMapSize", src)
        # One-shot init replaced by a size-aware guard + recreate path.
        self.assertIn("if(s_shadowInitTried && s_shadowTexSize == shadowMapSize)", src)
        self.assertIn("glDeleteTextures(1, &s_shadowDepthTex)", src)
        self.assertIn("glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24,\n\t             shadowMapSize, shadowMapSize", src)
        # The pass renders into the runtime-sized map.
        self.assertIn("glViewport(0, viewportY, shadowMapSize, viewportH)", src)
        self.assertIn("glScissor(0, viewportY, shadowMapSize, viewportH)", src)
        # Old compile-time constant fully removed.
        self.assertNotIn("SHADOW_MAP_SIZE", src)


if __name__ == "__main__":
    unittest.main()
