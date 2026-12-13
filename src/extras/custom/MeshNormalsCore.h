// Angle-weighted smooth normals with crease-aware vertex splitting.
//
// Pure C++11 core with no RenderWare dependencies so it can be unit-tested
// standalone (tests/MeshNormalsTests.cpp). The rw::Geometry adapter lives in
// MeshNormals.cpp.
//
// Algorithm:
//  1. Per-face unit normals (degenerate faces are excluded from smoothing).
//  2. Edge/face adjacency: two faces sharing an edge are "smooth" when their
//     normals meet the crease threshold (dot >= creaseCos). Smooth edges are
//     unioned into patches with a union-find over faces.
//  3. Per vertex, incident faces are grouped by patch. Each (vertex, patch)
//     pair gets an angle-weighted normal  N = sum(faceNormal * cornerAngle).
//  4. A vertex shared by several patches is split: one output vertex per
//     patch, so sharp building edges stay crisp while fields and hills come
//     out perfectly smooth.

#ifndef REVC_MESH_NORMALS_CORE_H
#define REVC_MESH_NORMALS_CORE_H

#include <cstdint>
#include <cmath>
#include <vector>
#include <utility>
#include <algorithm>

namespace meshnormals {

struct SmoothNormalsResult
{
	std::vector<float> normals;	// 3 * outVertexCount
	std::vector<uint32_t> indices;	// 3 * triangleCount, remapped
	std::vector<uint32_t> srcVert;	// outVertex -> original vertex
	bool splitHappened;

	SmoothNormalsResult() : splitHappened(false) {}
};

namespace detail {

inline void
FaceNormal(const float *a, const float *b, const float *c, float *out)
{
	float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
	float vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
	float nx = uy * vz - uz * vy;
	float ny = uz * vx - ux * vz;
	float nz = ux * vy - uy * vx;
	float len = std::sqrt(nx * nx + ny * ny + nz * nz);
	if(len > 1.0e-12f){
		out[0] = nx / len;
		out[1] = ny / len;
		out[2] = nz / len;
	}else{
		out[0] = out[1] = out[2] = 0.0f;
	}
}

// Corner angle at v0 of the (v0, v1, v2) triangle; 0 for degenerate corners.
inline float
CornerAngle(const float *v0, const float *v1, const float *v2)
{
	float ax = v1[0] - v0[0], ay = v1[1] - v0[1], az = v1[2] - v0[2];
	float bx = v2[0] - v0[0], by = v2[1] - v0[1], bz = v2[2] - v0[2];
	float la = std::sqrt(ax * ax + ay * ay + az * az);
	float lb = std::sqrt(bx * bx + by * by + bz * bz);
	if(la < 1.0e-12f || lb < 1.0e-12f)
		return 0.0f;
	float d = (ax * bx + ay * by + az * bz) / (la * lb);
	if(d > 1.0f) d = 1.0f;
	if(d < -1.0f) d = -1.0f;
	return std::acos(d);
}

struct UnionFind
{
	std::vector<uint32_t> parent;
	explicit UnionFind(uint32_t n) : parent(n)
	{
		for(uint32_t i = 0; i < n; i++)
			parent[i] = i;
	}
	uint32_t find(uint32_t x)
	{
		while(parent[x] != x){
			parent[x] = parent[parent[x]];
			x = parent[x];
		}
		return x;
	}
	void unite(uint32_t a, uint32_t b)
	{
		a = find(a);
		b = find(b);
		if(a != b)
			parent[b] = a;
	}
};

} // namespace detail

// positions: 3 floats per vertex; indices: 3 vertex ids per triangle.
// creaseCos = cos(creaseAngleDeg): adjacent faces whose normal dot product is
// below the threshold form a sharp edge and force a vertex split.
inline bool
ComputeAngleWeightedSmoothNormals(const float *positions, uint32_t vertexCount,
                                  const uint32_t *indices, uint32_t triangleCount,
                                  float creaseCos, SmoothNormalsResult &out)
{
	using namespace detail;

	out.normals.clear();
	out.indices.clear();
	out.srcVert.clear();
	out.splitHappened = false;

	if(positions == 0 || indices == 0 || vertexCount == 0 || triangleCount == 0)
		return false;

	std::vector<float> fn(triangleCount * 3, 0.0f);
	std::vector<float> angle(triangleCount * 3, 0.0f);
	std::vector<char> usable(triangleCount, 0);

	for(uint32_t t = 0; t < triangleCount; t++){
		uint32_t i0 = indices[3 * t + 0];
		uint32_t i1 = indices[3 * t + 1];
		uint32_t i2 = indices[3 * t + 2];
		if(i0 >= vertexCount || i1 >= vertexCount || i2 >= vertexCount)
			continue;
		if(i0 == i1 || i1 == i2 || i0 == i2)
			continue;	// repeated index: degenerate
		const float *p0 = positions + 3 * i0;
		const float *p1 = positions + 3 * i1;
		const float *p2 = positions + 3 * i2;
		FaceNormal(p0, p1, p2, &fn[3 * t]);
		if(fn[3 * t] == 0.0f && fn[3 * t + 1] == 0.0f && fn[3 * t + 2] == 0.0f)
			continue;	// zero area: excluded from smoothing
		angle[3 * t + 0] = CornerAngle(p0, p1, p2);
		angle[3 * t + 1] = CornerAngle(p1, p2, p0);
		angle[3 * t + 2] = CornerAngle(p2, p0, p1);
		usable[t] = 1;
	}

	// Smooth-edge union-find: sort edge -> face pairs, unite face pairs whose
	// normals satisfy the crease threshold.
	{
		std::vector<std::pair<uint64_t, uint32_t> > edgeFaces;
		edgeFaces.reserve((size_t)triangleCount * 3);
		for(uint32_t t = 0; t < triangleCount; t++){
			if(!usable[t])
				continue;
			for(int e = 0; e < 3; e++){
				uint32_t a = indices[3 * t + e];
				uint32_t b = indices[3 * t + (e + 1) % 3];
				if(a == b)
					continue;
				uint32_t lo = a < b ? a : b;
				uint32_t hi = a < b ? b : a;
				edgeFaces.push_back(std::make_pair(((uint64_t)lo << 32) | (uint64_t)hi, t));
			}
		}
		std::sort(edgeFaces.begin(), edgeFaces.end());

		detail::UnionFind uf(triangleCount);
		size_t i = 0;
		while(i < edgeFaces.size()){
			size_t j = i;
			while(j < edgeFaces.size() && edgeFaces[j].first == edgeFaces[i].first)
				j++;
			// faces sharing this edge: pairwise unite when smooth
			for(size_t a = i; a + 1 < j; a++){
				for(size_t b = a + 1; b < j; b++){
					uint32_t f0 = edgeFaces[a].second;
					uint32_t f1 = edgeFaces[b].second;
					float d = fn[3 * f0] * fn[3 * f1] + fn[3 * f0 + 1] * fn[3 * f1 + 1]
					        + fn[3 * f0 + 2] * fn[3 * f1 + 2];
					if(d >= creaseCos)
						uf.unite(f0, f1);
				}
			}
			i = j;
		}

		// Per-vertex incident faces (CSR).
		std::vector<uint32_t> vertCount(vertexCount + 1, 0);
		for(uint32_t t = 0; t < triangleCount; t++){
			if(!usable[t])
				continue;
			vertCount[indices[3 * t + 0] + 1]++;
			vertCount[indices[3 * t + 1] + 1]++;
			vertCount[indices[3 * t + 2] + 1]++;
		}
		for(uint32_t v = 0; v < vertexCount; v++)
			vertCount[v + 1] += vertCount[v];
		std::vector<uint32_t> vertFaces(vertCount[vertexCount]);
		{
			std::vector<uint32_t> cursor(vertCount.begin(), vertCount.end() - 1);
			for(uint32_t t = 0; t < triangleCount; t++){
				if(!usable[t])
					continue;
				for(int c = 0; c < 3; c++)
					vertFaces[cursor[indices[3 * t + c]]++] = t;
			}
		}

		// Per-vertex patch groups: (root, accumulated angle-weighted normal).
		struct Group { uint32_t root; float n[3]; };
		std::vector<std::vector<Group> > groups(vertexCount);
		std::vector<uint32_t> cornerOf(vertexCount);	// scratch, reused

		for(uint32_t v = 0; v < vertexCount; v++){
			for(uint32_t k = vertCount[v]; k < vertCount[v + 1]; k++){
				uint32_t f = vertFaces[k];
				if(!usable[f])
					continue;
				// corner index of v inside face f
				int c = -1;
				for(int ci = 0; ci < 3; ci++)
					if(indices[3 * f + ci] == v)
						c = ci;
				if(c < 0)
					continue;
				uint32_t root = uf.find(f);
				float w = angle[3 * f + c];
				if(w <= 0.0f)
					continue;
				std::vector<Group> &gs = groups[v];
				size_t gi;
				for(gi = 0; gi < gs.size(); gi++)
					if(gs[gi].root == root)
						break;
				if(gi == gs.size()){
					Group g;
					g.root = root;
					g.n[0] = g.n[1] = g.n[2] = 0.0f;
					gs.push_back(g);
				}
				gs[gi].n[0] += fn[3 * f + 0] * w;
				gs[gi].n[1] += fn[3 * f + 1] * w;
				gs[gi].n[2] += fn[3 * f + 2] * w;
			}
		}
		(void)cornerOf;

		// Assign output vertex ids: first group of a vertex keeps its id.
		uint32_t nextId = vertexCount;
		bool anySplit = false;
		// outGroup[v][g] -> output id
		std::vector<std::vector<uint32_t> > outGroup(vertexCount);
		for(uint32_t v = 0; v < vertexCount; v++){
			outGroup[v].resize(groups[v].size());
			for(size_t g = 0; g < groups[v].size(); g++){
				if(g == 0)
					outGroup[v][g] = v;
				else{
					outGroup[v][g] = nextId++;
					anySplit = true;
				}
			}
		}

		out.splitHappened = anySplit;
		out.srcVert.resize(nextId);
		out.normals.assign((size_t)nextId * 3, 0.0f);
		for(uint32_t v = 0; v < vertexCount; v++){
			out.srcVert[v] = v;
			for(size_t g = 0; g < groups[v].size(); g++){
				uint32_t id = outGroup[v][g];
				out.srcVert[id] = v;
				const float *n = groups[v][g].n;
				float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
				float *dst = &out.normals[(size_t)id * 3];
				if(len > 1.0e-10f){
					dst[0] = n[0] / len;
					dst[1] = n[1] / len;
					dst[2] = n[2] / len;
				}else{
					dst[0] = 0.0f;
					dst[1] = 0.0f;
					dst[2] = 1.0f;
				}
			}
			if(groups[v].empty()){
				// isolated/degenerate vertex: keep a sane up normal
				out.normals[(size_t)v * 3 + 0] = 0.0f;
				out.normals[(size_t)v * 3 + 1] = 0.0f;
				out.normals[(size_t)v * 3 + 2] = 1.0f;
			}
		}

		// Remap triangle indices through (vertex, patch) groups.
		out.indices.resize((size_t)triangleCount * 3);
		for(uint32_t t = 0; t < triangleCount; t++){
			for(int c = 0; c < 3; c++){
				uint32_t v = indices[3 * t + c];
				uint32_t id = v;
				if(v < vertexCount && usable[t]){
					uint32_t root = uf.find(t);
					const std::vector<Group> &gs = groups[v];
					for(size_t g = 0; g < gs.size(); g++)
						if(gs[g].root == root){
							id = outGroup[v][g];
							break;
						}
				}else if(v < vertexCount && !groups[v].empty()){
					id = outGroup[v][0];
				}
				out.indices[(size_t)t * 3 + c] = id;
			}
		}
	}
	return true;
}

} // namespace meshnormals

#endif // REVC_MESH_NORMALS_CORE_H
