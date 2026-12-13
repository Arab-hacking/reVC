// RenderWare adapter for meshnormals (see MeshNormalsCore.h).
//
// Builds a NEW rw::Geometry that always carries Geometry::NORMALS with
// angle-weighted smooth normals; vertices on creases are split so sharp
// edges stay sharp. The source geometry is never modified or destroyed.

#ifndef REVC_MESH_NORMALS_H
#define REVC_MESH_NORMALS_H

// Deliberately no <rw.h> here: vendor's rw.h has no include guard and pulls
// the guardless rwbase.h, so including it twice in one TU is a redefinition
// error. Callers must already have RenderWare available (as every game TU
// does); we only need an incomplete rw::Geometry for the signatures.
namespace rw { struct Geometry; }

namespace meshnormals {

// True when the geometry has no usable vertex normals (flag missing or the
// normals pointer is nil). Callers use this to skip meshes that are fine.
bool NeedsSmoothNormals(const rw::Geometry *g);

// Returns a fresh geometry (refCount 1, meshHeader built) or nil on failure.
// `src` must be non-native; native/instanced geometry is rejected (nil).
// Default crease angle: 60 degrees.
rw::Geometry *BuildSmoothNormalsGeometry(rw::Geometry *src, float creaseAngleDeg = 60.0f);

} // namespace meshnormals

#endif // REVC_MESH_NORMALS_H
