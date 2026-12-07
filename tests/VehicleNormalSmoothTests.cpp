#include "rw.h"
#include "VehicleNormalSmooth.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

static void TestGeometryEnsureNormals(void)
{
	rw::Geometry *geo = rw::Geometry::create(4, 2, rw::Geometry::POSITIONS | rw::Geometry::TEXTURED);
	assert(geo != nullptr);
	rw::Material *mat = rw::Material::create();
	assert(mat != nullptr);
	geo->matList.appendMaterial(mat);
	assert((geo->flags & rw::Geometry::NORMALS) == 0);
	assert(geo->morphTargets[0].normals == nullptr);

	geo->morphTargets[0].vertices[0] = { 0.0f, 0.0f, 0.0f };
	geo->morphTargets[0].vertices[1] = { 1.0f, 0.0f, 0.0f };
	geo->morphTargets[0].vertices[2] = { 1.0f, 1.0f, 0.0f };
	geo->morphTargets[0].vertices[3] = { 0.0f, 1.0f, 0.0f };
	geo->triangles[0].v[0] = 0; geo->triangles[0].v[1] = 1; geo->triangles[0].v[2] = 2; geo->triangles[0].matId = 0;
	geo->triangles[1].v[0] = 0; geo->triangles[1].v[1] = 2; geo->triangles[1].v[2] = 3; geo->triangles[1].matId = 0;
	geo->buildMeshes();
	assert(geo->meshHeader != nullptr);
	rw::uint32 prevSerial = geo->meshHeader->serialNum;

	assert(geo->ensureNormals());
	assert((geo->flags & rw::Geometry::NORMALS) != 0);
	assert(geo->morphTargets[0].normals != nullptr);
	assert(geo->meshHeader->serialNum == prevSerial + 1);
	assert((geo->lockedSinceInst & rw::Geometry::LOCKNORMALS) != 0);
	assert(std::fabs(geo->morphTargets[0].vertices[2].x - 1.0f) < 1e-6f);
	assert(std::fabs(geo->morphTargets[0].vertices[2].y - 1.0f) < 1e-6f);

	// Idempotent second call must not needlessly bump mesh serialNum.
	assert(geo->ensureNormals());
	assert(geo->meshHeader->serialNum == prevSerial + 1);

	geo->destroy();
	mat->destroy();
}

static void TestSmoothAcrossUvSeamAndSharpCrease(void)
{
	// Two curved panels meeting along x=0 with split (duplicate) vertices at x=0,
	// tilted 15 deg each (30 deg total angle < 58 deg crease): normals along seam must blend!
	const float zSide = std::tan(15.0f * 3.14159265f / 180.0f);
	const customveh::SmoothVec3 seamPos[6] = {
		{ -1.0f, 0.0f, -zSide }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, // left quad split vertices
		{  0.0f, 0.0f,  0.0f },  { 1.0f, 0.0f, -zSide }, { 0.0f, 1.0f, 0.0f } // right quad duplicate vertices at x=0
	};
	const customveh::SmoothTri seamTris[2] = {
		{ { 0, 1, 2 } },
		{ { 3, 4, 5 } }
	};
	customveh::SmoothVec3 seamOut[6];
	assert(customveh::SmoothMeshNormals(seamPos, 6, seamTris, 2, nullptr, seamOut, 58.0f));
	// Split seam vertices 1 & 3 (at x=0,y=0) must match and average symmetrically to (0, 0, 1)
	assert(std::fabs(seamOut[1].x) < 1e-5f && std::fabs(seamOut[1].y) < 1e-5f && seamOut[1].z > 0.999f);
	assert(std::fabs(seamOut[3].x) < 1e-5f && std::fabs(seamOut[3].y) < 1e-5f && seamOut[3].z > 0.999f);

	// Two orthogonal faces meeting at 90 deg along x=0 (> 58 deg crease): sharp crease must be preserved!
	const customveh::SmoothVec3 sharpPos[6] = {
		{ -1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, // horizontal face (n = +Z)
		{  0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 0.0f, 1.0f, 0.0f } // vertical face (n = +X)
	};
	const customveh::SmoothTri sharpTris[2] = {
		{ { 0, 1, 2 } },
		{ { 3, 4, 5 } }
	};
	customveh::SmoothVec3 sharpOut[6];
	assert(customveh::SmoothMeshNormals(sharpPos, 6, sharpTris, 2, nullptr, sharpOut, 58.0f));
	assert(sharpOut[1].z > 0.999f && std::fabs(sharpOut[1].x) < 1e-5f);
	assert(sharpOut[3].x > 0.999f && std::fabs(sharpOut[3].z) < 1e-5f);

	// Degenerate / empty triangles preserve normalized fallback normals
	const customveh::SmoothVec3 degPos[3] = {
		{ 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }
	};
	const customveh::SmoothVec3 existing[3] = {
		{ 0.0f, 2.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 3.0f, 0.0f, 0.0f }
	};
	customveh::SmoothVec3 degOut[3];
	assert(customveh::SmoothMeshNormals(degPos, 3, nullptr, 0, existing, degOut));
	assert(std::fabs(degOut[0].y - 1.0f) < 1e-5f);
	assert(std::fabs(degOut[1].z - 1.0f) < 1e-5f);
	assert(std::fabs(degOut[2].x - 1.0f) < 1e-5f);
}

int main(void)
{
	assert(rw::Engine::init());
	assert(rw::Engine::open(nullptr));
	assert(rw::Engine::start());

	TestGeometryEnsureNormals();
	TestSmoothAcrossUvSeamAndSharpCrease();

	rw::Engine::stop();
	rw::Engine::close();
	rw::Engine::term();
	std::puts("VehicleNormalSmoothTests: ALL PASSED");
	return 0;
}
