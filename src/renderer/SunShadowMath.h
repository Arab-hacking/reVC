#ifndef __GTA_SUNSHADOWMATH_H__
#define __GTA_SUNSHADOWMATH_H__

#include <cmath>
#include <cstring>

namespace SunShadowMath
{

struct Vec3
{
	float x, y, z;
};

struct ShadowSetup
{
	bool active;
	Vec3 lightDir;       // Effective unit vector toward sun (z >= minSunZ)
	Vec3 rayDir;         // Unit light propagation direction (-lightDir)
	Vec3 right;          // Light-space X axis
	Vec3 up;             // Light-space Y axis
	Vec3 focusWorld;     // World-space center of ortho volume
	float centerX;       // Texel-snapped light-space X center
	float centerY;       // Texel-snapped light-space Y center
	float centerZ;       // Light-space Z center
	float halfExtentXY;  // Ortho half-width/height in world units
	float halfExtentX;   // Ortho half-width for non-square map regions (CSM strips)
	float halfDepthZ;    // Ortho half-depth in world units
	float invMapSize;    // 1.0f / mapSize
	float fadeStrength;  // Smooth fade near sunrise/sunset [0..1]
	float lightView[16]; // Column-major 4x4
	float lightProj[16]; // Column-major 4x4
	float shadowMatrix[16]; // Column-major lightProj * lightView
};

inline Vec3 MakeVec3(float x, float y, float z)
{
	Vec3 v = { x, y, z };
	return v;
}

inline float Dot3(const Vec3 &a, const Vec3 &b)
{
	return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline Vec3 Cross3(const Vec3 &a, const Vec3 &b)
{
	return MakeVec3(
		a.y * b.z - a.z * b.y,
		a.z * b.x - a.x * b.z,
		a.x * b.y - a.y * b.x);
}

inline bool IsFiniteVec3(const Vec3 &v)
{
	return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

inline void MultiplyColMajor4x4(float out[16], const float a[16], const float b[16])
{
	float res[16];
	for(int col = 0; col < 4; col++){
		for(int row = 0; row < 4; row++){
			res[col * 4 + row] =
				a[0 * 4 + row] * b[col * 4 + 0] +
				a[1 * 4 + row] * b[col * 4 + 1] +
				a[2 * 4 + row] * b[col * 4 + 2] +
				a[3 * 4 + row] * b[col * 4 + 3];
		}
	}
	std::memcpy(out, res, sizeof(res));
}

// Recover camera world position E = -R^T * t from a column-major rigid/orthonormal
// view matrix (matches vendor/librw/src/gl/gl3device.cpp setViewMatrix).
inline void ExtractEyeFromColMajorView(const float mat[16], float eye[4])
{
	eye[0] = -(mat[0] * mat[12] + mat[1] * mat[13] + mat[2]  * mat[14]);
	eye[1] = -(mat[4] * mat[12] + mat[5] * mat[13] + mat[6]  * mat[14]);
	eye[2] = -(mat[8] * mat[12] + mat[9] * mat[13] + mat[10] * mat[14]);
	eye[3] = 0.0f;
}

// regionWidth/regionHeight describe the sub-rectangle of the shared shadow
// map this setup renders into (CSM strips); 0 = full square map.
inline ShadowSetup ComputeSunShadowSetup(
	const Vec3 &sunToSky,
	const Vec3 &camPos,
	const Vec3 &camForward,
	float halfExtentXY = 112.0f,
	float halfDepthZ = 200.0f,
	int mapSize = 2048,
	int regionWidth = 0,
	int regionHeight = 0)
{
	ShadowSetup out;
	std::memset(&out, 0, sizeof(out));
	if(regionWidth <= 0) regionWidth = mapSize;
	if(regionHeight <= 0) regionHeight = mapSize;
	// World half-width so texels stay square inside a non-square region.
	const float regionAspect = (float)regionWidth / (float)regionHeight;
	const float halfExtentX = halfExtentXY * regionAspect;
	out.lightView[0] = out.lightView[5] = out.lightView[10] = out.lightView[15] = 1.0f;
	out.lightProj[0] = out.lightProj[5] = out.lightProj[10] = out.lightProj[15] = 1.0f;
	out.shadowMatrix[0] = out.shadowMatrix[5] = out.shadowMatrix[10] = out.shadowMatrix[15] = 1.0f;

	if(!IsFiniteVec3(sunToSky) || !IsFiniteVec3(camPos) || !IsFiniteVec3(camForward) ||
	   !(halfExtentXY > 1.0f) || !(halfDepthZ > 1.0f) || mapSize < 16)
		return out;

	float sunLenSq = Dot3(sunToSky, sunToSky);
	if(!(sunLenSq > 1.0e-8f))
		return out;

	float invSunLen = 1.0f / std::sqrt(sunLenSq);
	Vec3 L = MakeVec3(sunToSky.x * invSunLen, sunToSky.y * invSunLen, sunToSky.z * invSunLen);
	if(L.z <= 0.03f)
		return out;

	// Smoothly fade shadow strength in/out near the horizon
	float horizonFade = (L.z - 0.03f) / (0.16f - 0.03f);
	if(horizonFade < 0.0f) horizonFade = 0.0f;
	if(horizonFade > 1.0f) horizonFade = 1.0f;
	out.fadeStrength = horizonFade * horizonFade * (3.0f - 2.0f * horizonFade);

	// Clamp grazing sun elevation to keep ortho texel density crisp at sunrise/sunset
	const float minElevZ = 0.25f;
	if(L.z < minElevZ){
		float horizLen = std::sqrt(L.x * L.x + L.y * L.y);
		if(horizLen > 1.0e-5f){
			float targetHoriz = std::sqrt(1.0f - minElevZ * minElevZ) / horizLen;
			L.x *= targetHoriz;
			L.y *= targetHoriz;
			L.z = minElevZ;
		}else{
			L = MakeVec3(0.0f, 0.0f, 1.0f);
		}
	}

	Vec3 F = MakeVec3(-L.x, -L.y, -L.z);
	Vec3 ref = (std::fabs(F.z) < 0.95f) ? MakeVec3(0.0f, 0.0f, 1.0f) : MakeVec3(0.0f, 1.0f, 0.0f);
	Vec3 R = Cross3(F, ref);
	float rLen = std::sqrt(Dot3(R, R));
	if(!(rLen > 1.0e-6f))
		return out;
	R = MakeVec3(R.x / rLen, R.y / rLen, R.z / rLen);
	Vec3 U = Cross3(R, F);

	// Shift focus along the 3D camera ray (lowering Z when pitching down, keeping
	// street-level Z when pitching up) so elevated/rotated views keep the ground
	// centered inside the orthographic shadow box in every compass direction.
	float fwdLen = std::sqrt(Dot3(camForward, camForward));
	Vec3 cf = (fwdLen > 1.0e-4f)
		? MakeVec3(camForward.x / fwdLen, camForward.y / fwdLen, camForward.z / fwdLen)
		: MakeVec3(0.0f, 0.0f, 0.0f);
	float pitchDown = (cf.z < 0.0f) ? -cf.z : 0.0f;
	float leadDist = (fwdLen > 1.0e-4f) ? (halfExtentXY * (0.34f + 0.20f * pitchDown)) : 0.0f;
	float focusOffsetZ = (cf.z < 0.0f) ? (cf.z * leadDist) : 0.0f;
	Vec3 focus = MakeVec3(
		camPos.x + cf.x * leadDist,
		camPos.y + cf.y * leadDist,
		camPos.z + focusOffsetZ);

	float cx = Dot3(focus, R);
	float cy = Dot3(focus, U);
	float cz = Dot3(focus, F);

	// Snap light-space XY origin to shadow-map texel increments to eliminate
	// shimmering. Step is identical on both axes (square texels by design).
	float texelStep = (2.0f * halfExtentXY) / (float)regionHeight;
	if(texelStep > 1.0e-5f){
		cx = std::floor(cx / texelStep) * texelStep;
		cy = std::floor(cy / texelStep) * texelStep;
	}

	out.active = true;
	out.lightDir = L;
	out.rayDir = F;
	out.right = R;
	out.up = U;
	out.focusWorld = focus;
	out.centerX = cx;
	out.centerY = cy;
	out.centerZ = cz;
	out.halfExtentXY = halfExtentXY;
	out.halfExtentX = halfExtentX;
	out.halfDepthZ = halfDepthZ;
	out.invMapSize = 1.0f / (float)mapSize;

	// Column-major lightView
	out.lightView[0]  = R.x;  out.lightView[1]  = U.x;  out.lightView[2]  = F.x;  out.lightView[3]  = 0.0f;
	out.lightView[4]  = R.y;  out.lightView[5]  = U.y;  out.lightView[6]  = F.y;  out.lightView[7]  = 0.0f;
	out.lightView[8]  = R.z;  out.lightView[9]  = U.z;  out.lightView[10] = F.z;  out.lightView[11] = 0.0f;
	out.lightView[12] = -cx;  out.lightView[13] = -cy;  out.lightView[14] = -cz;  out.lightView[15] = 1.0f;

	// Column-major orthographic lightProj (OpenGL NDC [-1..+1] on X, Y, Z)
	std::memset(out.lightProj, 0, sizeof(out.lightProj));
	out.lightProj[0]  = 1.0f / halfExtentX;
	out.lightProj[5]  = 1.0f / halfExtentXY;
	out.lightProj[10] = 1.0f / halfDepthZ;
	out.lightProj[15] = 1.0f;

	MultiplyColMajor4x4(out.shadowMatrix, out.lightProj, out.lightView);
	return out;
}

inline Vec3 ProjectPointToShadowUVDepth(const float shadowMatrix[16], const Vec3 &worldPos)
{
	float cx = shadowMatrix[0] * worldPos.x + shadowMatrix[4] * worldPos.y + shadowMatrix[8]  * worldPos.z + shadowMatrix[12];
	float cy = shadowMatrix[1] * worldPos.x + shadowMatrix[5] * worldPos.y + shadowMatrix[9]  * worldPos.z + shadowMatrix[13];
	float cz = shadowMatrix[2] * worldPos.x + shadowMatrix[6] * worldPos.y + shadowMatrix[10] * worldPos.z + shadowMatrix[14];
	float cw = shadowMatrix[3] * worldPos.x + shadowMatrix[7] * worldPos.y + shadowMatrix[11] * worldPos.z + shadowMatrix[15];
	float invW = (std::fabs(cw) > 1.0e-6f) ? (1.0f / cw) : 1.0f;
	return MakeVec3(
		(cx * invW) * 0.5f + 0.5f,
		(cy * invW) * 0.5f + 0.5f,
		(cz * invW) * 0.5f + 0.5f);
}

inline float GetShadowCasterScanExtent(float halfExtentXY, float casterMargin)
{
	// Shadow volume is square in light-space; its world-axis-aligned projection can
	// reach sqrt(2) times its half extent at diagonal sun angles.
	return halfExtentXY * 1.41421356237f + casterMargin;
}

// ---------------------------------------------------------------------------
// Tuned cascade boundaries (world metres). Unlike ComputeCascadeSplits these
// are authored numbers: cascade0 hugs the player (16 m) for contact-shadow
// fidelity, cascade1 covers the street (55 m), cascade2 the skyline (180 m).
// ComputeCascadeSplits stays the generic lambda-blend splitter (own tests).
// ---------------------------------------------------------------------------
inline void GetCascadeBoundaries(int count, float outSplits[3])
{
	// Far plane of the shadowed range:180 m for every cascade layout.
	outSplits[0] = outSplits[1] = outSplits[2] =180.0f;
	if(count ==2){
		outSplits[0] =20.0f;       // [1] stays180
	}else if(count ==3){
		outSplits[0] =16.0f;
		outSplits[1] =55.0f;       // [2] stays180
	}
}

// Minimum half-extent per cascade (world metres): the near cascade refuses to
// zoom past its floor even on a clear street (texel density guarantee), far
// cascades clamp harder because distant detail is already soft.
inline float CascadeMinExtent(int cascade)
{
	static const float kMin[3] = {14.0f,40.0f,90.0f};
	return (cascade >=0 && cascade <3) ? kMin[cascade] : kMin[0];
}

// World size of one shadow texel for a cascade fitted to halfExtentXY with a
// `regionHeight`-texel-tall atlas strip.
inline float CascadeTexelWorld(float halfExtentXY, int regionHeight)
{
	return regionHeight >0 ? (2.0f * halfExtentXY) / (float)regionHeight :0.0f;
}

// Normal-offset bias in world metres: k[cascade] texels along the surface
// normal. Cascade0 uses the tightest k so contact shadows start exactly at
// the wheel/sole contact point (zero peter-panning); deeper cascades buy
// acne headroom with a larger k.
inline float CascadeNormalOffset(float halfExtentXY, int regionHeight, int cascade)
{
	static const float kNormalOffsetTexels[3] = {1.25f,1.75f,2.0f};
	float k = (cascade >=0 && cascade <3) ? kNormalOffsetTexels[cascade] :2.0f;
	return k * CascadeTexelWorld(halfExtentXY, regionHeight);
}

// Depth bias in NDC units equal to one depth-texel of this cascade
// (texelWorld / halfDepth): the shader scales it by (1 + k*slope), so the
// bias tracks the cascade's real resolution instead of drifting like the old
// fixed0.0006 +0.0035*slope constants did with halfDepth.
inline float CascadeDepthTexelNdc(float halfExtentXY, float halfDepthZ, int regionHeight)
{
	if(halfDepthZ <=0.0f)
		return 0.0f;
	return CascadeTexelWorld(halfExtentXY, regionHeight) / halfDepthZ;
}

// Practical-split cascade distances (GPU Gems 1 style): blend of logarithmic
// and uniform partitions. outSplits holds count-1 boundary distances with
// outSplits[count-1] == farDist; entries beyond count are set to farDist.
inline void ComputeCascadeSplits(float nearDist, float farDist, int count,
                                 float lambda, float outSplits[3])
{
	outSplits[0] = outSplits[1] = outSplits[2] = farDist;
	if(count < 2) count = 2;
	if(count > 3) count = 3;
	if(!(nearDist > 0.0f) || !(farDist > nearDist))
		return;
	if(lambda < 0.0f) lambda = 0.0f;
	if(lambda > 1.0f) lambda = 1.0f;
	for(int i = 1; i <= count; i++){
		float p = (float)i / (float)count;
		float uni = nearDist + (farDist - nearDist) * p;
		float logarithmic = nearDist * std::pow(farDist / nearDist, p);
		outSplits[i - 1] = lambda * logarithmic + (1.0f - lambda) * uni;
	}
	outSplits[count - 1] = farDist;
}

// Per-cascade shadow volume: a box covering camera depths [sliceNear, sliceFar]
// with texel-snapped fitting, rendered into the cascade's horizontal strip of
// the shared shadow map (regionWidth x regionHeight pixels).
inline ShadowSetup ComputeCascadeSunSetup(
	const Vec3 &sunToSky,
	const Vec3 &camPos,
	const Vec3 &camForward,
	float sliceNear,
	float sliceFar,
	float minExtent,
	float maxExtent,
	int regionWidth,
	int regionHeight,
	int mapSize)
{
	float span = sliceFar - sliceNear;
	if(!(span > 1.0f))
		span = 1.0f;
	// Box half-size: generous margin around the slice (the frustum slice's
	// light-space footprint grows with distance; the focus lead scales with
	// the extent and pulls the box ahead of the camera automatically).
	float half = span * 0.75f;
	if(half < minExtent) half = minExtent;
	if(half > maxExtent) half = maxExtent;
	// Depth reach: keeps ~96 m of caster along the light ray so buildings can
	// still shadow the near slice (a100 m-away roof projects onto the street
	// ~68 m along the light); was48 m, too short for the tighter16 m cascade0.
	float halfDepth = span * 0.9f + 96.0f;
	return ComputeSunShadowSetup(sunToSky, camPos, camForward,
	                             half, halfDepth, mapSize,
	                             regionWidth, regionHeight);
}

inline bool DoesSphereOverlapShadowVolume(const ShadowSetup &setup, const Vec3 &center, float radius)
{
	if(!setup.active)
		return false;
	float r = radius > 0.0f ? radius : 0.0f;
	float lx = Dot3(center, setup.right) - setup.centerX;
	if(std::fabs(lx) > setup.halfExtentX + r)
		return false;
	float ly = Dot3(center, setup.up) - setup.centerY;
	if(std::fabs(ly) > setup.halfExtentXY + r)
		return false;
	float lz = Dot3(center, setup.rayDir) - setup.centerZ;
	if(std::fabs(lz) > setup.halfDepthZ + r)
		return false;
	return true;
}

} // namespace SunShadowMath

#endif // __GTA_SUNSHADOWMATH_H__
