#include <rw.h>

#include "MeshNormals.h"
#include "MeshNormalsCore.h"

#include <vector>
#include <cmath>

namespace meshnormals {

bool
NeedsSmoothNormals(const rw::Geometry *g)
{
	if(g == nil || (g->flags & rw::Geometry::NATIVE))
		return false;
	if((g->flags & rw::Geometry::NORMALS) == 0)
		return true;
	if(g->morphTargets == nil || g->numMorphTargets < 1 ||
	   g->morphTargets[0].normals == nil)
		return true;
	return false;
}

// Collects a flat triangle list (with material ids) from either the triangles
// array or a BinMesh-only geometry.
static bool
GatherTriangles(rw::Geometry *g, std::vector<uint32_t> &idx, std::vector<uint16_t> &matOf)
{
	idx.clear();
	matOf.clear();
	if(g->triangles && g->numTriangles > 0){
		idx.reserve((size_t)g->numTriangles * 3);
		matOf.reserve((size_t)g->numTriangles);
		for(int32_t t = 0; t < g->numTriangles; t++){
			const rw::Triangle &tri = g->triangles[t];
			if(tri.v[0] >= g->numVertices || tri.v[1] >= g->numVertices ||
			   tri.v[2] >= g->numVertices)
				return false;
			idx.push_back(tri.v[0]);
			idx.push_back(tri.v[1]);
			idx.push_back(tri.v[2]);
			matOf.push_back(tri.matId);
		}
		return !matOf.empty();
	}
	if(g->meshHeader){
		rw::MeshHeader *header = g->meshHeader;
		const rw::Mesh *meshes = header->getMeshes();
		for(int32_t i = 0; i < header->numMeshes; i++){
			const rw::Mesh &mesh = meshes[i];
			uint16_t matId = 0;
			if(g->matList.materials && mesh.material)
				for(int32_t m = 0; m < g->matList.numMaterials; m++)
					if(g->matList.materials[m] == mesh.material){
						matId = (uint16_t)m;
						break;
					}
			if(header->flags == rw::MeshHeader::TRISTRIP){
				for(rw::uint32 j = 0; j + 2 < mesh.numIndices; j++){
					const rw::uint16 *ind = mesh.indices + j;
					if(ind[0] == ind[1] || ind[1] == ind[2] || ind[0] == ind[2])
						continue;
					idx.push_back(ind[0]);
					idx.push_back(ind[1 + (j & 1)]);
					idx.push_back(ind[2 - (j & 1)]);
					matOf.push_back(matId);
				}
			}else{
				for(rw::uint32 j = 0; j + 2 < mesh.numIndices; j += 3){
					const rw::uint16 *ind = mesh.indices + j;
					if(ind[0] == ind[1] || ind[1] == ind[2] || ind[0] == ind[2])
						continue;
					idx.push_back(ind[0]);
					idx.push_back(ind[1]);
					idx.push_back(ind[2]);
					matOf.push_back(matId);
				}
			}
		}
		return !matOf.empty();
	}
	return false;
}

rw::Geometry *
BuildSmoothNormalsGeometry(rw::Geometry *src, float creaseAngleDeg)
{
	if(src == nil || (src->flags & rw::Geometry::NATIVE) ||
	   src->numMorphTargets != 1 || src->morphTargets == nil ||
	   src->morphTargets[0].vertices == nil || src->numVertices <= 0)
		return nil;

	std::vector<uint32_t> idx;
	std::vector<uint16_t> matOf;
	if(!GatherTriangles(src, idx, matOf))
		return nil;
	uint32_t triangleCount = (uint32_t)matOf.size();

	std::vector<float> pos((size_t)src->numVertices * 3);
	const rw::V3d *sv = src->morphTargets[0].vertices;
	for(int32_t i = 0; i < src->numVertices; i++){
		pos[3 * i + 0] = sv[i].x;
		pos[3 * i + 1] = sv[i].y;
		pos[3 * i + 2] = sv[i].z;
	}

	float creaseCos = std::cos(creaseAngleDeg * 3.14159265f / 180.0f);
	SmoothNormalsResult res;
	if(!ComputeAngleWeightedSmoothNormals(pos.data(), (uint32_t)src->numVertices,
	                                      idx.data(), triangleCount, creaseCos, res))
		return nil;

	uint32_t nOut = (uint32_t)res.srcVert.size();
	if(nOut == 0 || nOut > 65535)
		return nil;

	// Keep every semantic flag; force normals on, force triangle list.
	uint32_t flags = (src->flags | rw::Geometry::NORMALS) & ~rw::Geometry::TRISTRIP;
	rw::Geometry *dst = rw::Geometry::create((int32_t)nOut, (int32_t)triangleCount, flags);
	if(dst == nil)
		return nil;

	// vertices + fresh normals; bounds stay valid (positions are duplicated,
	// never moved) so the original bounding sphere is copied as-is.
	for(uint32_t i = 0; i < nOut; i++){
		uint32_t s = res.srcVert[i];
		dst->morphTargets[0].vertices[i] = sv[s];
		dst->morphTargets[0].normals[i].x = res.normals[3 * i + 0];
		dst->morphTargets[0].normals[i].y = res.normals[3 * i + 1];
		dst->morphTargets[0].normals[i].z = res.normals[3 * i + 2];
	}
	dst->morphTargets[0].boundingSphere = src->morphTargets[0].boundingSphere;

	// Plugin data (extra vertex colours, geo2dfx lights, ...). Extra vertex
	// colours need the vertex remap, so they are rewritten right after.
	rw::Geometry::s_plglist.copy(dst, src);
	if((dst->flags & rw::Geometry::PRELIT) && dst->colors && src->colors){
		for(uint32_t i = 0; i < nOut; i++)
			dst->colors[i] = src->colors[res.srcVert[i]];
	}
	if(rw::getExtraVertColors(src) != nil){
		rw::RGBA *dstExtra = rw::allocExtraVertColors(dst);
		if(dstExtra){
			const rw::RGBA *srcExtra = rw::getExtraVertColors(src);
			for(uint32_t i = 0; i < nOut; i++)
				dstExtra[i] = srcExtra[res.srcVert[i]];
		}
	}

	for(int32_t uv = 0; uv < dst->numTexCoordSets; uv++){
		if(uv >= src->numTexCoordSets || src->texCoords[uv] == nil)
			continue;
		for(uint32_t i = 0; i < nOut; i++)
			dst->texCoords[uv][i] = src->texCoords[uv][res.srcVert[i]];
	}

	// Materials: appendMaterial takes its own reference (same pattern as the
	// SAStaticModel merge).
	std::vector<int32_t> matMap(src->matList.numMaterials, -1);
	for(int32_t m = 0; m < src->matList.numMaterials; m++){
		if(src->matList.materials[m] == nil)
			continue;
		matMap[m] = dst->matList.appendMaterial(src->matList.materials[m]);
		if(matMap[m] < 0){
			dst->destroy();
			return nil;
		}
	}
	for(uint32_t t = 0; t < triangleCount; t++){
		rw::Triangle &tri = dst->triangles[t];
		tri.v[0] = (rw::uint16)res.indices[3 * t + 0];
		tri.v[1] = (rw::uint16)res.indices[3 * t + 1];
		tri.v[2] = (rw::uint16)res.indices[3 * t + 2];
		uint16_t srcMat = matOf[t];
		int32_t mapped = (srcMat < src->matList.numMaterials) ? matMap[srcMat] : -1;
		tri.matId = (rw::uint16)(mapped >= 0 ? mapped : 0);
	}

	// Match the source's unlocked state (builds the mesh header).
	dst->unlock();
	return dst;
}

} // namespace meshnormals
