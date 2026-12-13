// Unit tests for the angle-weighted smooth normals core (MeshNormalsCore.h).
// Plain C++11, no RenderWare: build via tests/CMakeLists.txt.

#include "MeshNormalsCore.h"

#include <cstdio>
#include <cmath>
#include <vector>

using namespace meshnormals;

static int failures = 0;

#define CHECK(cond) \
	do{ \
		if(!(cond)){ \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
			failures++; \
		} \
	}while(0)

static bool
Near(float a, float b, float eps = 1.0e-4f)
{
	return std::fabs(a - b) <= eps;
}

static bool
Near3(const float *a, float x, float y, float z, float eps = 1.0e-4f)
{
	return Near(a[0], x, eps) && Near(a[1], y, eps) && Near(a[2], z, eps);
}

static const float kCos60 = 0.5f;	// cos(60 degrees)

// 2x2 quad grid in the XY plane: everything is coplanar -> fully smooth,
// no splits, all normals point up.
static void
TestFlatGrid()
{
	const float pos[] = {
		0,0,0,  1,0,0,  2,0,0,
		0,1,0,  1,1,0,  2,1,0,
		0,2,0,  1,2,0,  2,2,0,
	};
	const uint32_t idx[] = {
		0,1,4,  0,4,3,
		1,2,5,  1,5,4,
		3,4,7,  3,7,6,
		4,5,8,  4,8,7,
	};
	SmoothNormalsResult res;
	CHECK(ComputeAngleWeightedSmoothNormals(pos, 9, idx, 8, kCos60, res));
	CHECK(!res.splitHappened);
	CHECK(res.srcVert.size() == 9);
	CHECK(res.indices.size() == 24);
	for(uint32_t i = 0; i < 9; i++){
		CHECK(res.srcVert[i] == i);
		CHECK(Near3(&res.normals[3 * i], 0.0f, 0.0f, 1.0f));
	}
	for(uint32_t t = 0; t < 8; t++)
		for(int c = 0; c < 3; c++)
			CHECK(res.indices[3 * t + c] == idx[3 * t + c]);
}

// Unit cube with 8 shared vertices: every edge is a 90-degree crease, so each
// vertex splits into three and every triangle gets its face-aligned normal.
static void
TestCubeCreaseSplit()
{
	const float pos[] = {
		0,0,0,  1,0,0,  1,1,0,  0,1,0,
		0,0,1,  1,0,1,  1,1,1,  0,1,1,
	};
	const uint32_t idx[] = {
		0,2,1,  0,3,2,	// bottom  (-Z)
		4,5,6,  4,6,7,	// top     (+Z)
		0,1,5,  0,5,4,	// front   (-Y)
		3,7,6,  3,6,2,	// back    (+Y)
		0,4,7,  0,7,3,	// left    (-X)
		1,2,6,  1,6,5,	// right   (+X)
	};
	const float faceN[12][3] = {
		{0,0,-1}, {0,0,-1}, {0,0,1}, {0,0,1},
		{0,-1,0}, {0,-1,0}, {0,1,0}, {0,1,0},
		{-1,0,0}, {-1,0,0}, {1,0,0}, {1,0,0},
	};
	SmoothNormalsResult res;
	CHECK(ComputeAngleWeightedSmoothNormals(pos, 8, idx, 12, kCos60, res));
	CHECK(res.splitHappened);
	CHECK(res.srcVert.size() == 24);	// 8 corners x 3 faces each
	for(uint32_t t = 0; t < 12; t++){
		for(int c = 0; c < 3; c++){
			uint32_t id = res.indices[3 * t + c];
			CHECK(id < res.srcVert.size());
			// every corner of the face carries the face normal
			CHECK(Near3(&res.normals[3 * id], faceN[t][0], faceN[t][1], faceN[t][2]));
			// split vertices still map back to their source corner
			CHECK(res.srcVert[id] == idx[3 * t + c]);
		}
	}
}

// Two quads sharing an edge at a 30-degree dihedral: below the 60-degree
// crease threshold -> smooth, no split, shared vertices get averaged normals.
static void
TestShallowDihedralStaysSmooth()
{
	const float c30 = 0.8660254f, s30 = 0.5f;
	const float pos[] = {
		0,0,0,  1,0,0,  1,1,0,  0,1,0,		// quad A (XY plane)
		1 + c30, 0, s30,  1 + c30, 1, s30,	// quad B, rotated 30 deg
	};
	const uint32_t idx[] = {
		0,1,2,  0,2,3,		// A
		1,4,5,  1,5,2,		// B shares verts 1,2
	};
	SmoothNormalsResult res;
	CHECK(ComputeAngleWeightedSmoothNormals(pos, 6, idx, 4, kCos60, res));
	CHECK(!res.splitHappened);
	CHECK(res.srcVert.size() == 6);
	// shared vertices: normal is a blend, not the raw +Z of quad A
	const float *n1 = &res.normals[3 * 1];
	CHECK(n1[2] > 0.5f && n1[2] < 0.999f);
	// outer vertex of A keeps the pure plane normal
	CHECK(Near3(&res.normals[3 * 0], 0.0f, 0.0f, 1.0f));
	// outer vertex of B keeps the pure B normal
	const float *n4 = &res.normals[3 * 4];
	CHECK(Near3(n4, -s30, 0.0f, c30, 1.0e-3f));
}

// Same layout with a 90-degree dihedral: the shared edge is sharp, both
// shared vertices split and keep their own face normals.
static void
TestRightAngleSplits()
{
	const float pos[] = {
		0,0,0,  1,0,0,  1,1,0,  0,1,0,		// quad A (XY plane)
		1,1,1,  1,0,1,				// quad B: perpendicular (YZ plane at x=1)
	};
	const uint32_t idx[] = {
		0,1,2,  0,2,3,		// A, normal +Z
		1,2,4,  1,4,5,		// B shares verts 1,2; normal +X
	};
	SmoothNormalsResult res;
	CHECK(ComputeAngleWeightedSmoothNormals(pos, 6, idx, 4, kCos60, res));
	CHECK(res.splitHappened);
	CHECK(res.srcVert.size() == 8);	// verts 1 and 2 each split in two
	// every triangle keeps a face-aligned normal
	const float aN[3] = {0.0f, 0.0f, 1.0f};
	const float bN[3] = {1.0f, 0.0f, 0.0f};
	for(uint32_t t = 0; t < 4; t++){
		const float *expect = t < 2 ? aN : bN;
		for(int c = 0; c < 3; c++){
			uint32_t id = res.indices[3 * t + c];
			CHECK(id < res.srcVert.size());
			CHECK(Near3(&res.normals[3 * id], expect[0], expect[1], expect[2], 1.0e-3f));
		}
	}
}

// Degenerate triangles must not poison the result.
static void
TestDegenerateFaces()
{
	const float pos[] = {
		0,0,0,  1,0,0,  1,1,0,  0,1,0,
	};
	const uint32_t idx[] = {
		0,1,2,  0,2,3,
		0,1,1,		// repeated index: degenerate
	};
	SmoothNormalsResult res;
	CHECK(ComputeAngleWeightedSmoothNormals(pos, 4, idx, 3, kCos60, res));
	CHECK(!res.splitHappened);
	CHECK(res.srcVert.size() == 4);
	for(uint32_t i = 0; i < 4; i++)
		CHECK(Near3(&res.normals[3 * i], 0.0f, 0.0f, 1.0f));
	CHECK(res.indices[6] == 0 && res.indices[7] == 1 && res.indices[8] == 1);
}

int
main()
{
	TestFlatGrid();
	TestCubeCreaseSplit();
	TestShallowDihedralStaysSmooth();
	TestRightAngleSplits();
	TestDegenerateFaces();
	if(failures){
		printf("mesh_normals_tests: %d check(s) FAILED\n", failures);
		return 1;
	}
	printf("mesh_normals_tests: all checks passed\n");
	return 0;
}
