#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace customveh {

struct SmoothVec3 {
	float x, y, z;
};

struct SmoothTri {
	uint16_t v[3];
};

namespace detail {

inline SmoothVec3 NormalizeOrFallback(float x, float y, float z, SmoothVec3 fallback)
{
	float lenSq = x * x + y * y + z * z;
	if(lenSq > 1.0e-12f){
		float invLen = 1.0f / std::sqrt(lenSq);
		return { x * invLen, y * invLen, z * invLen };
	}
	return fallback;
}

inline float ClampDot(float d)
{
	if(d < -1.0f) return -1.0f;
	if(d > 1.0f) return 1.0f;
	return d;
}

} // namespace detail

// Recompute smooth vertex normals grouped by coincident world/object-space
// vertex position while preserving hard creases sharper than creaseAngleDeg.
// This eliminates faceted polygon / staircase reflection breaks across UV seams
// and split vertices on car hoods, fenders, doors, roofs, and tuning parts,
// without pilling across sharp 90-degree panel edges or cancelling double-sided
// overlapping polygons.
inline bool SmoothMeshNormals(
	const SmoothVec3 *positions,
	int32_t numVerts,
	const SmoothTri *tris,
	int32_t numTris,
	const SmoothVec3 *existingNormals,
	SmoothVec3 *outNormals,
	float creaseAngleDeg = 58.0f,
	float weldEps = 1.0e-4f)
{
	if(!positions || numVerts <= 0 || !outNormals)
		return false;

	const SmoothVec3 fallbackUp = { 0.0f, 0.0f, 1.0f };
	if(!tris || numTris <= 0){
		for(int32_t v = 0; v < numVerts; v++){
			if(existingNormals)
				outNormals[v] = detail::NormalizeOrFallback(
					existingNormals[v].x, existingNormals[v].y, existingNormals[v].z, fallbackUp);
			else
				outNormals[v] = fallbackUp;
		}
		return true;
	}

	const float clampedDeg = creaseAngleDeg < 0.0f ? 0.0f : (creaseAngleDeg > 180.0f ? 180.0f : creaseAngleDeg);
	const float cosCrease = std::cos(clampedDeg * (3.14159265358979323846f / 180.0f));
	const float epsSq = weldEps * weldEps;

	// 1. Precompute per-triangle unit face normals and tip corner angles.
	std::vector<SmoothVec3> faceNormals((size_t)numTris, { 0.0f, 0.0f, 0.0f });
	std::vector<float> triCornerAngles((size_t)numTris * 3, 0.0f);
	std::vector<uint8_t> triValid((size_t)numTris, 0);

	for(int32_t t = 0; t < numTris; t++){
		uint16_t i0 = tris[t].v[0];
		uint16_t i1 = tris[t].v[1];
		uint16_t i2 = tris[t].v[2];
		if(i0 >= numVerts || i1 >= numVerts || i2 >= numVerts)
			continue;
		if(i0 == i1 || i1 == i2 || i0 == i2)
			continue;

		const SmoothVec3 &p0 = positions[i0];
		const SmoothVec3 &p1 = positions[i1];
		const SmoothVec3 &p2 = positions[i2];

		float e01x = p1.x - p0.x, e01y = p1.y - p0.y, e01z = p1.z - p0.z;
		float e02x = p2.x - p0.x, e02y = p2.y - p0.y, e02z = p2.z - p0.z;
		float e12x = p2.x - p1.x, e12y = p2.y - p1.y, e12z = p2.z - p1.z;

		float nx = e01y * e02z - e01z * e02y;
		float ny = e01z * e02x - e01x * e02z;
		float nz = e01x * e02y - e01y * e02x;
		float area2Sq = nx * nx + ny * ny + nz * nz;
		if(area2Sq <= 1.0e-14f)
			continue;

		float l01Sq = e01x * e01x + e01y * e01y + e01z * e01z;
		float l02Sq = e02x * e02x + e02y * e02y + e02z * e02z;
		float l12Sq = e12x * e12x + e12y * e12y + e12z * e12z;
		if(l01Sq <= 1.0e-14f || l02Sq <= 1.0e-14f || l12Sq <= 1.0e-14f)
			continue;

		float invArea2 = 1.0f / std::sqrt(area2Sq);
		faceNormals[t] = { nx * invArea2, ny * invArea2, nz * invArea2 };

		float invL01 = 1.0f / std::sqrt(l01Sq);
		float invL02 = 1.0f / std::sqrt(l02Sq);
		float invL12 = 1.0f / std::sqrt(l12Sq);

		// Tip angle at corner 0: angle between (p1-p0) and (p2-p0)
		float d0 = (e01x * e02x + e01y * e02y + e01z * e02z) * invL01 * invL02;
		// Tip angle at corner 1: angle between (p0-p1) and (p2-p1)
		float d1 = ((-e01x) * e12x + (-e01y) * e12y + (-e01z) * e12z) * invL01 * invL12;
		// Tip angle at corner 2: angle between (p0-p2) and (p1-p2)
		float d2 = ((-e02x) * (-e12x) + (-e02y) * (-e12y) + (-e02z) * (-e12z)) * invL02 * invL12;

		triCornerAngles[(size_t)t * 3 + 0] = std::acos(detail::ClampDot(d0));
		triCornerAngles[(size_t)t * 3 + 1] = std::acos(detail::ClampDot(d1));
		triCornerAngles[(size_t)t * 3 + 2] = std::acos(detail::ClampDot(d2));
		triValid[t] = 1;
	}

	// 2. Spatial grouping by 1D sweep-and-prune on X (zero grid boundary misses).
	std::vector<int32_t> order((size_t)numVerts);
	for(int32_t v = 0; v < numVerts; v++)
		order[v] = v;
	std::sort(order.begin(), order.end(), [positions](int32_t a, int32_t b) {
		if(positions[a].x != positions[b].x)
			return positions[a].x < positions[b].x;
		if(positions[a].y != positions[b].y)
			return positions[a].y < positions[b].y;
		return positions[a].z < positions[b].z;
	});

	std::vector<int32_t> posGroup((size_t)numVerts, -1);
	int32_t numGroups = 0;
	for(int32_t i = 0; i < numVerts; i++){
		int32_t u = order[i];
		if(posGroup[u] >= 0)
			continue;
		int32_t g = numGroups++;
		posGroup[u] = g;
		const SmoothVec3 &pu = positions[u];
		for(int32_t j = i + 1; j < numVerts; j++){
			int32_t v = order[j];
			float dx = positions[v].x - pu.x;
			if(dx > weldEps)
				break;
			if(posGroup[v] >= 0)
				continue;
			float dy = positions[v].y - pu.y;
			float dz = positions[v].z - pu.z;
			if(dx * dx + dy * dy + dz * dz <= epsSq)
				posGroup[v] = g;
		}
	}

	// 3. Reference normal per vertex from triangles directly using its index,
	//    plus CSR incidence lists per spatial group.
	std::vector<SmoothVec3> vertRefAccum((size_t)numVerts, { 0.0f, 0.0f, 0.0f });
	std::vector<int32_t> groupCounts((size_t)numGroups, 0);

	for(int32_t t = 0; t < numTris; t++){
		if(!triValid[t])
			continue;
		const SmoothVec3 &fn = faceNormals[t];
		for(int32_t c = 0; c < 3; c++){
			uint16_t v = tris[t].v[c];
			float w = triCornerAngles[(size_t)t * 3 + c];
			vertRefAccum[v].x += fn.x * w;
			vertRefAccum[v].y += fn.y * w;
			vertRefAccum[v].z += fn.z * w;
			groupCounts[posGroup[v]]++;
		}
	}

	std::vector<int32_t> groupOffsets((size_t)numGroups + 1, 0);
	for(int32_t g = 0; g < numGroups; g++)
		groupOffsets[g + 1] = groupOffsets[g] + groupCounts[g];

	struct GroupTriRef {
		int32_t triIdx;
		uint8_t cornerIdx;
	};
	std::vector<GroupTriRef> groupTris((size_t)groupOffsets[numGroups]);
	std::vector<int32_t> cursor = groupOffsets;
	for(int32_t t = 0; t < numTris; t++){
		if(!triValid[t])
			continue;
		for(int32_t c = 0; c < 3; c++){
			int32_t g = posGroup[tris[t].v[c]];
			groupTris[cursor[g]++] = { t, (uint8_t)c };
		}
	}

	// 4. Accumulate all smooth-group triangles at the vertex's spatial position
	//    whose face normal lies within creaseAngleDeg of the vertex's reference normal.
	for(int32_t v = 0; v < numVerts; v++){
		SmoothVec3 fallback = fallbackUp;
		if(existingNormals)
			fallback = detail::NormalizeOrFallback(
				existingNormals[v].x, existingNormals[v].y, existingNormals[v].z, fallbackUp);

		const SmoothVec3 &ra = vertRefAccum[v];
		float refLenSq = ra.x * ra.x + ra.y * ra.y + ra.z * ra.z;
		if(refLenSq <= 1.0e-14f){
			outNormals[v] = fallback;
			continue;
		}
		float invRefLen = 1.0f / std::sqrt(refLenSq);
		SmoothVec3 refN = { ra.x * invRefLen, ra.y * invRefLen, ra.z * invRefLen };

		int32_t g = posGroup[v];
		int32_t beg = groupOffsets[g];
		int32_t end = groupOffsets[g + 1];
		float sx = 0.0f, sy = 0.0f, sz = 0.0f;
		for(int32_t k = beg; k < end; k++){
			int32_t t = groupTris[k].triIdx;
			uint8_t c = groupTris[k].cornerIdx;
			const SmoothVec3 &fn = faceNormals[t];
			float d = fn.x * refN.x + fn.y * refN.y + fn.z * refN.z;
			if(d >= cosCrease - 1.0e-4f){
				float w = triCornerAngles[(size_t)t * 3 + c];
				sx += fn.x * w;
				sy += fn.y * w;
				sz += fn.z * w;
			}
		}
		outNormals[v] = detail::NormalizeOrFallback(sx, sy, sz, refN);
	}

	return true;
}

} // namespace customveh
