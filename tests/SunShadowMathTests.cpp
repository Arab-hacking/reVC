// Shadow rework tests: tuned cascade boundaries, extent clamps, texel
// snapping invariance, square texels in world space, and the per-cascade
// bias helpers of SunShadowMath.h.

#include <cassert>
#include <cmath>
#include <cstdio>

#include "SunShadowMath.h"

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
// Tuned cascade boundaries: {16,55,180} for3 cascades, {20,180} for2.
// ---------------------------------------------------------------------------
static void
TestCascadeBoundaries(void)
{
	float s[3];

	GetCascadeBoundaries(3, s);
	CHECK(Near(s[0],16.0f));
	CHECK(Near(s[1],55.0f));
	CHECK(Near(s[2],180.0f));
	CHECK(s[0] < s[1] && s[1] < s[2]);	// strictly increasing

	GetCascadeBoundaries(2, s);
	CHECK(Near(s[0],20.0f));
	CHECK(Near(s[1],180.0f));
	CHECK(s[0] < s[1]);

	// Degenerate counts keep a sane far plane everywhere.
	GetCascadeBoundaries(1, s);
	CHECK(Near(s[0],180.0f) && Near(s[1],180.0f) && Near(s[2],180.0f));
	GetCascadeBoundaries(4, s);
	CHECK(Near(s[0],180.0f) && Near(s[1],180.0f) && Near(s[2],180.0f));
	GetCascadeBoundaries(-1, s);
	CHECK(Near(s[0],180.0f) && Near(s[1],180.0f) && Near(s[2],180.0f));
}

// ---------------------------------------------------------------------------
// Extent clamps: min {14,40,90} per cascade, span-based middle,220 max.
// ---------------------------------------------------------------------------
static void
TestExtentClamps(void)
{
	// Ascending floors: the near cascade never zooms past its floor.
	CHECK(Near(CascadeMinExtent(0),14.0f));
	CHECK(Near(CascadeMinExtent(1),40.0f));
	CHECK(Near(CascadeMinExtent(2),90.0f));
	CHECK(CascadeMinExtent(0) < CascadeMinExtent(1));
	CHECK(CascadeMinExtent(1) < CascadeMinExtent(2));
	// Out-of-range indices fall back to the near floor.
	CHECK(Near(CascadeMinExtent(-1),14.0f));
	CHECK(Near(CascadeMinExtent(3),14.0f));

	Vec3 sun = MakeVec3(0.3f,0.4f,0.87f);
	Vec3 cam = MakeVec3(100.0f,0.0f,0.0f);
	Vec3 fwd = MakeVec3(1.0f,0.0f,0.0f);

	// Short slice: span*0.75 =12 < min14 -> clamped up to the floor.
	ShadowSetup s0 = ComputeCascadeSunSetup(sun, cam, fwd,
		1.0f,17.0f, CascadeMinExtent(0),220.0f,4096,1365,4096);
	CHECK(s0.active);
	CHECK(Near(s0.halfExtentXY,14.0f,1e-4f));

	// Mid slice: span125*0.75 =93.75, inside [14,220] -> span governs.
	ShadowSetup s1 = ComputeCascadeSunSetup(sun, cam, fwd,
		55.0f,180.0f, CascadeMinExtent(1),220.0f,4096,682,4096);
	CHECK(s1.active);
	CHECK(Near(s1.halfExtentXY,125.0f *0.75f,1e-3f));

	// Huge slice: clamped down to the220 m ceiling.
	ShadowSetup s2 = ComputeCascadeSunSetup(sun, cam, fwd,
		1.0f,1000.0f, CascadeMinExtent(2),220.0f,4096,455,4096);
	CHECK(s2.active);
	CHECK(Near(s2.halfExtentXY,220.0f,1e-4f));
}

// ---------------------------------------------------------------------------
// Texel snapping: the box centre lands on whole texels of the cascade strip,
// and moving the camera by whole texels keeps a static point's quantised
// atlas coordinate invariant (no shimmer).
// ---------------------------------------------------------------------------
static void
TestTexelSnapping(void)
{
	Vec3 sun = MakeVec3(0.0f,0.2f,0.98f);
	Vec3 fwd = MakeVec3(1.0f,0.0f,0.0f);
	const int regionW =4096, regionH =1365;

	ShadowSetup base = ComputeCascadeSunSetup(sun,
		MakeVec3(0.0f,0.0f,0.0f), fwd,
		1.0f,16.0f, CascadeMinExtent(0),220.0f, regionW, regionH,4096);
	CHECK(base.active);

	float stepX =2.0f * base.halfExtentX / (float)regionW;
	float stepY =2.0f * base.halfExtentXY / (float)regionH;
	CHECK(stepX >0.0f && stepY >0.0f);

	// Centre is a whole number of texels along both axes for arbitrary
	// camera positions (floor snapping).
	for(int k =0; k <5; k++){
		float ox =0.37f +13.1f * (float)k;
		float oy =-8.9f +7.7f * (float)k;
		ShadowSetup s = ComputeCascadeSunSetup(sun,
			MakeVec3(ox,oy,0.0f), fwd,
			1.0f,16.0f, CascadeMinExtent(0),220.0f, regionW, regionH,4096);
		float texelsX = s.centerX / stepX;
		float texelsY = s.centerY / stepY;
		CHECK(Near(texelsX, std::floor(texelsX +0.5f),1e-2f));
		CHECK(Near(texelsY, std::floor(texelsY +0.5f),1e-2f));
	}

	// Moving the camera by exactly one texel shifts the centre by one texel:
	// the world->atlas quantisation of a static point only ever moves in
	// whole-texel jumps.
	ShadowSetup a = ComputeCascadeSunSetup(sun,
		MakeVec3(0.0f,0.0f,0.0f), fwd,
		1.0f,16.0f, CascadeMinExtent(0),220.0f, regionW, regionH,4096);
	ShadowSetup b = ComputeCascadeSunSetup(sun,
		MakeVec3(stepX *3.0f,0.0f,0.0f), fwd,
		1.0f,16.0f, CascadeMinExtent(0),220.0f, regionW, regionH,4096);
	float deltaTexels = (b.centerX - a.centerX) / stepX;
	CHECK(Near(deltaTexels, std::floor(deltaTexels +0.5f),1e-2f));
}

// ---------------------------------------------------------------------------
// Square texels: the X and Y world-space texel sizes of a strip are equal
// even though the strip is a horizontal band of a square atlas (aspect
// correction must keep texels square).
// ---------------------------------------------------------------------------
static void
TestSquareTexels(void)
{
	Vec3 sun = MakeVec3(0.5f,0.1f,0.86f);
	Vec3 cam = MakeVec3(0.0f,0.0f,0.0f);
	Vec3 fwd = MakeVec3(1.0f,0.0f,0.0f);

	//3-cascade layout at4096: cascade0 strip =4096x1365.
	ShadowSetup s = ComputeCascadeSunSetup(sun, cam, fwd,
		1.0f,16.0f,14.0f,220.0f,4096,1365,4096);
	float texelX =2.0f * s.halfExtentX /4096.0f;
	float texelY =2.0f * s.halfExtentXY /1365.0f;
	CHECK(Near(texelX, texelY,1e-5f));

	//2-cascade layout at2048: strip =2048x1024.
	ShadowSetup s2 = ComputeCascadeSunSetup(sun, cam, fwd,
		1.0f,20.0f,14.0f,220.0f,2048,1024,2048);
	float texelX2 =2.0f * s2.halfExtentX /2048.0f;
	float texelY2 =2.0f * s2.halfExtentXY /1024.0f;
	CHECK(Near(texelX2, texelY2,1e-5f));
}

// ---------------------------------------------------------------------------
// Bias helpers: normal offset = k texels (tightest on cascade0), depth bias
// = one depth texel in NDC.
// ---------------------------------------------------------------------------
static void
TestBiasHelpers(void)
{
	const float half =14.0f;
	const int regionH =1365;

	float texel = CascadeTexelWorld(half, regionH);
	CHECK(Near(texel,2.0f * half / (float)regionH,1e-6f));
	CHECK(texel >0.0f);

	// Cascade0 gets the smallest normal offset (contact shadows start at the
	// contact point); deeper cascades add acne headroom.
	float off0 = CascadeNormalOffset(half, regionH,0);
	float off1 = CascadeNormalOffset(half, regionH,1);
	float off2 = CascadeNormalOffset(half, regionH,2);
	CHECK(off0 < off1 && off1 < off2);
	CHECK(Near(off0,1.25f * texel,1e-6f));
	CHECK(Near(off1,1.75f * texel,1e-6f));
	CHECK(Near(off2,2.00f * texel,1e-6f));

	// Depth bias = texelWorld / halfDepth in NDC; shrinks as the box grows
	// deeper (the old fixed constants drifted with halfDepth instead).
	float ndc = CascadeDepthTexelNdc(half,110.0f, regionH);
	CHECK(Near(ndc, texel /110.0f,1e-7f));
	CHECK(CascadeDepthTexelNdc(half,220.0f, regionH) < ndc);
	// Degenerate depth is guarded.
	CHECK(CascadeDepthTexelNdc(half,0.0f, regionH) ==0.0f);
	CHECK(CascadeTexelWorld(half,0) ==0.0f);
}

int
main(void)
{
	TestCascadeBoundaries();
	TestExtentClamps();
	TestTexelSnapping();
	TestSquareTexels();
	TestBiasHelpers();

	if(g_failures !=0){
		std::printf("sun_shadow_math_tests: %d failure(s)\n", g_failures);
		return 1;
	}
	std::printf("sun_shadow_math_tests: all checks passed\n");
	return 0;
}
