// Stage 2 tests: cascade shadow splits / region-fit matrix math (SunShadowMath.h)
// and the HDR/MSAA/cascade graphics configuration (GraphicsConfig.h).

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "SunShadowMath.h"
#include "GraphicsConfig.h"

using namespace SunShadowMath;

static int g_failures = 0;

#define CHECK(cond) \
	do { \
		if(!(cond)){ \
			std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
			g_failures++; \
		} \
	} while(0)

static bool
Near(float a, float b, float eps = 1e-3f)
{
	return std::fabs(a - b) <= eps;
}

// ---------------------------------------------------------------------------
// Cascade splits: monotonic, in-range, last == far, lambda blend correct.
// ---------------------------------------------------------------------------
static void
TestCascadeSplits(void)
{
	float splits[3];

	for(int count = 2; count <= 3; count++){
		ComputeCascadeSplits(1.0f, 300.0f, count, 0.85f, splits);
		CHECK(splits[count - 1] == 300.0f);	// last split is exactly far
		float prev = 1.0f;
		for(int i = 0; i < count; i++){
			CHECK(splits[i] > prev);		// strictly increasing
			CHECK(splits[i] <= 300.0f + 1e-4f);
			prev = splits[i];
		}
		// entries beyond count are parked at far
		for(int i = count; i < 3; i++)
			CHECK(splits[i] == 300.0f);
	}

	// lambda = 0 -> pure uniform partition
	ComputeCascadeSplits(1.0f, 300.0f, 2, 0.0f, splits);
	CHECK(Near(splits[0], 1.0f + 299.0f * 0.5f));
	CHECK(Near(splits[1], 300.0f));

	// lambda = 1 -> pure logarithmic partition
	ComputeCascadeSplits(1.0f, 300.0f, 2, 1.0f, splits);
	CHECK(Near(splits[0], 1.0f * std::sqrt(300.0f / 1.0f)));
	CHECK(Near(splits[1], 300.0f));

	// degenerate input stays safe
	ComputeCascadeSplits(0.0f, -5.0f, 3, 0.85f, splits);
	CHECK(splits[0] == -5.0f && splits[1] == -5.0f && splits[2] == -5.0f);
}

// ---------------------------------------------------------------------------
// Region-fit cascade setup: anisotropic extents, square texels, texel snap.
// ---------------------------------------------------------------------------
static void
TestCascadeRegionFit(void)
{
	Vec3 sun = MakeVec3(0.3f, 0.2f, 0.9f);
	Vec3 cam = MakeVec3(0.0f, 0.0f, 10.0f);
	Vec3 fwd = MakeVec3(1.0f, 0.0f, -0.1f);

	// 2-cascade layout on a 2048 map: strips of 1024 px (aspect 2:1).
	const int mapSize = 2048;
	const int regionH = 1024;
	ShadowSetup s = ComputeCascadeSunSetup(sun, cam, fwd, 1.0f, 60.0f,
	                                       48.0f, 220.0f,
	                                       mapSize, regionH, mapSize);
	CHECK(s.active);
	// region is twice as wide as tall -> world half-width doubles, so
	// texels stay square inside the strip.
	CHECK(Near(s.halfExtentX, s.halfExtentXY * 2.0f, 0.01f));
	// ortho projection matches the anisotropic extents
	CHECK(Near(s.lightProj[0] * s.halfExtentX, 1.0f, 1e-4f));
	CHECK(Near(s.lightProj[5] * s.halfExtentXY, 1.0f, 1e-4f));

	// texel snap: centers land on multiples of the (identical) texel step
	float texelStep = (2.0f * s.halfExtentXY) / (float)regionH;
	CHECK(texelStep > 0.0f);
	float relX = s.centerX / texelStep;
	float relY = s.centerY / texelStep;
	CHECK(Near(relX, std::floor(relX), 1e-3f));
	CHECK(Near(relY, std::floor(relY), 1e-3f));

	// inactive when the sun is below the horizon
	Vec3 downSun = MakeVec3(0.1f, 0.1f, -0.5f);
	ShadowSetup off = ComputeCascadeSunSetup(downSun, cam, fwd, 1.0f, 60.0f,
	                                         48.0f, 220.0f,
	                                         mapSize, regionH, mapSize);
	CHECK(!off.active);
}

// ---------------------------------------------------------------------------
// Anisotropic overlap test: the strip box is twice as wide as tall.
// ---------------------------------------------------------------------------
static void
TestShadowVolumeOverlap(void)
{
	Vec3 sun = MakeVec3(0.0f, 0.0f, 1.0f);	// straight down
	Vec3 cam = MakeVec3(0.0f, 0.0f, 10.0f);
	Vec3 fwd = MakeVec3(1.0f, 0.0f, 0.0f);	// due east

	ShadowSetup s = ComputeCascadeSunSetup(sun, cam, fwd, 1.0f, 60.0f,
	                                       64.0f, 64.0f,
	                                       2048, 1024, 2048);
	CHECK(s.active);
	CHECK(Near(s.halfExtentX, 128.0f, 0.01f));	// 64 * (2048/1024)

	// A point inside the (wide) box but outside the old square footprint:
	// light-space X offset = 100 < halfExtentX(128) while > halfExtentXY(64).
	// With the sun straight down the box is centered on the camera.
	Vec3 inside = MakeVec3(cam.x + 100.0f, cam.y, cam.z);
	Vec3 farX = MakeVec3(cam.x + 200.0f, cam.y, cam.z);
	Vec3 farY = MakeVec3(cam.x, cam.y + 100.0f, cam.z);
	CHECK(DoesSphereOverlapShadowVolume(s, inside, 1.0f));
	CHECK(!DoesSphereOverlapShadowVolume(s, farX, 1.0f));	// beyond halfExtentX
	CHECK(!DoesSphereOverlapShadowVolume(s, farY, 1.0f));	// beyond halfExtentXY
}

// ---------------------------------------------------------------------------
// Strip UV mapping used by the world shader: uv.y = offset + proj.y * scale
// must land every projected point inside its cascade strip.
// ---------------------------------------------------------------------------
static void
TestStripMapping(void)
{
	const int mapSize = 2048;
	for(int count = 2; count <= 3; count++){
		for(int i = 0; i < count; i++){
			int regionY = (i * mapSize) / count;
			int regionH = ((i + 1) * mapSize) / count - regionY;
			float scale = (float)regionH / (float)mapSize;
			float offset = (float)regionY / (float)mapSize;

			// proj.y in [0,1] must map into [regionY, regionY+regionH]/map
			float lo = offset + 0.0f * scale;
			float hi = offset + 1.0f * scale;
			CHECK(Near(lo, (float)regionY / (float)mapSize));
			CHECK(Near(hi, (float)(regionY + regionH) / (float)mapSize));
			// strip center (proj.y = 0.5) is the strip's middle
			float mid = offset + 0.5f * scale;
			CHECK(Near(mid, (float)(regionY + regionH / 2) / (float)mapSize));
			// strips tile the map without gaps or overlap
			if(i > 0){
				int prevEnd = ((i) * mapSize) / count;
				CHECK(regionY == prevEnd);
			}
		}
	}
}

// ---------------------------------------------------------------------------
// Graphics configuration: first-run defaults + ini clamping.
// ---------------------------------------------------------------------------
static void
TestGraphicsConfig(void)
{
	// Defaults per the design plan (function-local statics, fresh process).
	CHECK(graphicsconfig::HdrEnabled() == 1);
	CHECK(graphicsconfig::MsaaSamples() == 4);
	CHECK(graphicsconfig::ShadowCascades() == 2);

	// HDR: boolean clamp
	graphicsconfig::HdrEnabled() = 7;
	graphicsconfig::ClampAll();
	CHECK(graphicsconfig::HdrEnabled() == 1);
	graphicsconfig::HdrEnabled() = 0;
	graphicsconfig::ClampAll();
	CHECK(graphicsconfig::HdrEnabled() == 0);
	graphicsconfig::HdrEnabled() = 1;	// restore

	// MSAA: allowed sample counts {0,1,2,4,8}, everything snaps
	const int msaaCases[][2] = {
		{ 3, 4 }, { 5, 4 }, { 6, 4 }, { 7, 4 },
		{ 9, 8 }, { 64, 8 }, { -3, 0 }, { 0, 0 },
		{ 1, 1 }, { 2, 2 }, { 4, 4 }, { 8, 8 },
	};
	for(size_t i = 0; i < sizeof(msaaCases) / sizeof(msaaCases[0]); i++){
		graphicsconfig::MsaaSamples() = msaaCases[i][0];
		graphicsconfig::ClampAll();
		CHECK(graphicsconfig::MsaaSamples() == msaaCases[i][1]);
	}

	// Cascades: clamped to the supported 2..3 range
	graphicsconfig::ShadowCascades() = 1;
	graphicsconfig::ClampAll();
	CHECK(graphicsconfig::ShadowCascades() == 2);
	graphicsconfig::ShadowCascades() = 16;
	graphicsconfig::ClampAll();
	CHECK(graphicsconfig::ShadowCascades() == 3);
	graphicsconfig::ShadowCascades() = 3;
	graphicsconfig::ClampAll();
	CHECK(graphicsconfig::ShadowCascades() == 3);
}

int
main(void)
{
	TestCascadeSplits();
	TestCascadeRegionFit();
	TestShadowVolumeOverlap();
	TestStripMapping();
	TestGraphicsConfig();

	if(g_failures){
		std::printf("%d check(s) FAILED\n", g_failures);
		return 1;
	}
	std::printf("csm_shadow_config_tests: all checks passed\n");
	return 0;
}
