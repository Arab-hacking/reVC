#ifdef LIBRW
#include "SAStaticModel.h"
#include "MeshNormals.h"
#include <rw.h>
#include <cctype>
#include <cmath>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace SAStaticModel {
namespace {

enum {
    ID_SA_2DFX = 0x0253F2F8,
    SA_2DFX_EFFECT_LIGHT = 0
};

struct Geo2dfxHolder {
    std::vector<LightEffect> lights;
};

static rw::int32 s_geo2dfxOffset = -1;

static void *CreateGeo2dfx(void *object, rw::int32 offset, rw::int32)
{
    *PLUGINOFFSET(Geo2dfxHolder*, object, offset) = nil;
    return object;
}

static void *DestroyGeo2dfx(void *object, rw::int32 offset, rw::int32)
{
    Geo2dfxHolder **slot = PLUGINOFFSET(Geo2dfxHolder*, object, offset);
    delete *slot;
    *slot = nil;
    return object;
}

static void *CopyGeo2dfx(void *dst, void *src, rw::int32 offset, rw::int32)
{
    Geo2dfxHolder *srcHolder = *PLUGINOFFSET(Geo2dfxHolder*, src, offset);
    *PLUGINOFFSET(Geo2dfxHolder*, dst, offset) = srcHolder ? new Geo2dfxHolder(*srcHolder) : nil;
    return dst;
}

static float ReadF32LE(const rw::uint8 *p)
{
    float v = 0.0f;
    std::memcpy(&v, p, 4);
    return v;
}

static rw::uint32 ReadU32LE(const rw::uint8 *p)
{
    return (rw::uint32)p[0] |
           ((rw::uint32)p[1] << 8) |
           ((rw::uint32)p[2] << 16) |
           ((rw::uint32)p[3] << 24);
}

static rw::Stream *ReadGeo2dfxStream(rw::Stream *stream, rw::int32 length, void *object, rw::int32 offset, rw::int32)
{
    if(length <= 0)
        return stream;
    if(length < 4 || length > 256 * 1024){
        stream->seek(length);
        return stream;
    }

    std::vector<rw::uint8> buf((size_t)length);
    if(stream->read8(buf.data(), (rw::uint32)length) != (rw::uint32)length)
        return nil;

    rw::uint32 count = ReadU32LE(buf.data());
    if(count == 0 || count > 128)
        return stream;

    size_t cursor = 4;
    std::vector<LightEffect> parsed;
    for(rw::uint32 i = 0; i < count; i++){
        if(cursor + 20 > buf.size())
            break;
        float px = ReadF32LE(buf.data() + cursor + 0);
        float py = ReadF32LE(buf.data() + cursor + 4);
        float pz = ReadF32LE(buf.data() + cursor + 8);
        rw::uint32 effectType = ReadU32LE(buf.data() + cursor + 12);
        rw::uint32 entrySize = ReadU32LE(buf.data() + cursor + 16);
        cursor += 20;
        if(entrySize > buf.size() - cursor)
            break;

        if(effectType == SA_2DFX_EFFECT_LIGHT && (entrySize == 76 || entrySize == 80) &&
           std::isfinite(px) && std::isfinite(py) && std::isfinite(pz)){
            const rw::uint8 *d = buf.data() + cursor;
            LightEffect fx;
            std::memset(&fx, 0, sizeof(fx));
            fx.pos[0] = px;
            fx.pos[1] = py;
            fx.pos[2] = pz;
            fx.r = d[0];
            fx.g = d[1];
            fx.b = d[2];
            fx.a = d[3];
            fx.coronaDist = ReadF32LE(d + 4);
            fx.pointlightRange = ReadF32LE(d + 8);
            fx.coronaSize = ReadF32LE(d + 12);
            fx.shadowSize = ReadF32LE(d + 16);
            fx.flashType = d[20];
            fx.reflection = d[21];
            fx.flareType = d[22];
            fx.shadowIntensity = d[23];
            fx.flags1 = d[24];
            std::memcpy(fx.coronaName, d + 25, 24);
            fx.coronaName[23] = '\0';
            std::memcpy(fx.shadowName, d + 49, 24);
            fx.shadowName[23] = '\0';
            fx.flags2 = d[74];

            if(std::isfinite(fx.coronaDist) && std::isfinite(fx.pointlightRange) &&
               std::isfinite(fx.coronaSize) && std::isfinite(fx.shadowSize))
                parsed.push_back(fx);
        }
        cursor += entrySize;
    }

    if(!parsed.empty()){
        Geo2dfxHolder **slot = PLUGINOFFSET(Geo2dfxHolder*, object, offset);
        delete *slot;
        *slot = new Geo2dfxHolder();
        (*slot)->lights.swap(parsed);
    }
    return stream;
}

bool Finite(const rw::V3d &v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool Finite(const rw::Matrix &m)
{
    return Finite(m.right) && Finite(m.up) && Finite(m.at) && Finite(m.pos);
}

// Compare the actual matrix, not the IDENTITY flag: imported DFF frames need
// not have had their flags optimized. Even a single translated child must be
// baked before CSimpleModelInfo::CreateInstance replaces its frame.
bool Identity(const rw::Matrix &m)
{
    return m.right.x == 1 && m.right.y == 0 && m.right.z == 0 &&
           m.up.x == 0 && m.up.y == 1 && m.up.z == 0 &&
           m.at.x == 0 && m.at.y == 0 && m.at.z == 1 &&
           m.pos.x == 0 && m.pos.y == 0 && m.pos.z == 0;
}

// Static models placed via .ipl discard the DFF clump root frame in native
// SetRelatedModelInfoCB (RpAtomicSetFrame(atomic, RwFrameCreate())), and their
// .col/.cls collisions are never shifted by FrameList. Keep only sub-part
// transforms strictly beneath clump->getFrame() for multi-atomic clumps.
static rw::Matrix ClumpRelativeLTM(const rw::Clump *clump, const rw::Frame *frame)
{
    rw::Matrix out;
    out.setIdentity();
    if(frame == nil)
        return out;
    const rw::Frame *root = clump ? clump->getFrame() : nil;
    std::vector<const rw::Frame*> chain;
    for(const rw::Frame *cur = frame; cur != nil && cur != root && chain.size() < 64; cur = cur->getParent())
        chain.push_back(cur);
    for(size_t i = chain.size(); i > 0; i--){
        rw::Matrix tmp = out;
        rw::Matrix::mult(&out, &chain[i - 1]->matrix, &tmp);
    }
    return out;
}

struct Part {
    rw::Atomic *atomic;
    rw::Matrix matrix;
    int triangles;
    bool meshOnly;
};

rw::Atomic *Fail(const char **error, const char *message)
{
    if(error) *error = message;
    return nil;
}

bool BadMesh(const char **error, const char *message)
{
    if(error) *error = message;
    return false;
}

bool Degenerate(const rw::uint16 *indices)
{
    return indices[0] == indices[1] || indices[0] == indices[2] ||
           indices[1] == indices[2];
}

// Some valid DFFs (including BR terrain) contain no legacy triangle array:
// their *renderable* triangles live only in the BinMesh extension. librw reads
// that extension into meshHeader; both GL3 and D3D9 draw from its indices.
// Validate before taking the zero-copy path, and count triangles so a moved
// frame or multi-atomic clump can be baked without touching the source data.
bool CountBinMeshTriangles(const rw::Geometry *g, int *triangles, const char **error)
{
    *triangles = 0;
    rw::MeshHeader *header = g->meshHeader;
    if(header == nil) return true; // genuinely empty render dummy
    if(header->flags != 0 && header->flags != rw::MeshHeader::TRISTRIP)
        return BadMesh(error, "unsupported BinMesh primitive type");
    if((g->flags & rw::Geometry::NATIVE) && header->totalIndices)
        return BadMesh(error, "native mesh-only geometry cannot be inspected");

    rw::uint32 remaining = header->totalIndices;
    const rw::Mesh *meshes = header->getMeshes();
    for(int i = 0; i < header->numMeshes; i++){
        const rw::Mesh &mesh = meshes[i];
        if(mesh.numIndices > remaining)
            return BadMesh(error, "BinMesh indices exceed header count");
        remaining -= mesh.numIndices;
        // A zero-index split cannot be instanced by the GL3 renderer.
        if(mesh.numIndices == 0 && header->totalIndices)
            return BadMesh(error, "BinMesh contains an empty split");
        if(mesh.numIndices == 0) continue;
        if(mesh.indices == nil || g->matList.materials == nil)
            return BadMesh(error, "BinMesh has no indices or materials");
        bool materialFound = false;
        for(int j = 0; j < g->matList.numMaterials; j++)
            if(g->matList.materials[j] == mesh.material && mesh.material != nil)
                materialFound = true;
        if(!materialFound)
            return BadMesh(error, "BinMesh references a missing material");
        for(rw::uint32 j = 0; j < mesh.numIndices; j++)
            if(mesh.indices[j] >= g->numVertices)
                return BadMesh(error, "BinMesh index exceeds vertex count");
        if(header->flags == rw::MeshHeader::TRISTRIP){
            for(rw::uint32 j = 0; j+2 < mesh.numIndices; j++)
                if(!Degenerate(mesh.indices+j)){
                    if(*triangles == 200000)
                        return BadMesh(error, "BinMesh exceeds 200k triangles");
                    (*triangles)++;
                }
        }else{
            if(mesh.numIndices % 3)
                return BadMesh(error, "BinMesh triangle list has incomplete indices");
            if(mesh.numIndices / 3 > (rw::uint32)(200000 - *triangles))
                return BadMesh(error, "BinMesh exceeds 200k triangles");
            *triangles += mesh.numIndices / 3;
        }
    }
    if(remaining)
        return BadMesh(error, "BinMesh header count does not match its splits");
    return true;
}

static bool ContainsTokenCI(const std::string &lower, const char *needle)
{
    return lower.find(needle) != std::string::npos;
}

static LightEffect MakeStreetLampLight(float x, float y, float z)
{
    LightEffect fx;
    std::memset(&fx, 0, sizeof(fx));
    fx.pos[0] = x;
    fx.pos[1] = y;
    fx.pos[2] = z;
    fx.r = 255;
    fx.g = 216;
    fx.b = 158;
    fx.a = 215;
    fx.coronaDist = 295.0f;
    fx.pointlightRange = 24.0f;
    fx.coronaSize = 1.10f;
    fx.shadowSize = 9.5f;
    fx.flashType = 0;
    fx.reflection = 1;
    fx.flareType = 0;
    fx.shadowIntensity = 58;
    fx.flags1 = 0x40; // bAtNight
    fx.flags2 = 0;
    std::strncpy(fx.coronaName, "coronastar", sizeof(fx.coronaName) - 1);
    std::strncpy(fx.shadowName, "shad_exp", sizeof(fx.shadowName) - 1);
    return fx;
}

} // namespace

void RegisterPlugins(void)
{
    if(s_geo2dfxOffset > 0)
        return;
    s_geo2dfxOffset = rw::Geometry::registerPlugin(
        sizeof(Geo2dfxHolder*), ID_SA_2DFX,
        CreateGeo2dfx, DestroyGeo2dfx, CopyGeo2dfx);
    if(s_geo2dfxOffset > 0)
        rw::Geometry::registerPluginStream(ID_SA_2DFX, ReadGeo2dfxStream, nil, nil);
}

void ExtractClumpLights(rw::Clump *clump, std::vector<LightEffect> &out)
{
    out.clear();
    if(clump == nil || s_geo2dfxOffset <= 0)
        return;

    int renderableCount = 0;
    FORLIST(lnk, clump->atomics){
        rw::Atomic *a = rw::Atomic::fromClump(lnk);
        if(a == nil || !(a->object.object.flags & rw::Atomic::RENDER) || a->geometry == nil)
            continue;
        rw::Geometry *g = a->geometry;
        if(g->numTriangles > 0 || (g->meshHeader && g->meshHeader->totalIndices > 0))
            renderableCount++;
    }

    FORLIST(lnk, clump->atomics){
        rw::Atomic *a = rw::Atomic::fromClump(lnk);
        if(a == nil || a->geometry == nil)
            continue;
        Geo2dfxHolder *holder = *PLUGINOFFSET(Geo2dfxHolder*, a->geometry, s_geo2dfxOffset);
        if(holder == nil || holder->lights.empty())
            continue;

        bool hasLtm = false;
        rw::Matrix ltm;
        if(renderableCount > 1 && a->getFrame() != nil){
            ltm = ClumpRelativeLTM(clump, a->getFrame());
            hasLtm = Finite(ltm) && !Identity(ltm);
        }

        for(size_t i = 0; i < holder->lights.size(); i++){
            LightEffect fx = holder->lights[i];
            if(hasLtm){
                rw::V3d pt = { fx.pos[0], fx.pos[1], fx.pos[2] };
                rw::V3d::transformPoints(&pt, &pt, 1, &ltm);
                if(!Finite(pt))
                    continue;
                fx.pos[0] = pt.x;
                fx.pos[1] = pt.y;
                fx.pos[2] = pt.z;
            }
            out.push_back(fx);
            if(out.size() >= 64)
                return;
        }
    }
}

bool IsOutdoorStreetLampName(const char *modelName)
{
    if(modelName == nil || modelName[0] == '\0')
        return false;
    std::string lower;
    for(const char *p = modelName; *p; ++p)
        lower.push_back((char)std::tolower((unsigned char)*p));

    // Never attach lights to LOD shells, power transmission towers, signs, bollards, fences, or indoor furniture.
    if(lower.rfind("l2_", 0) == 0 || lower.rfind("l3_", 0) == 0 ||
       lower.rfind("lod", 0) == 0 || ContainsTokenCI(lower, "_lod") ||
       ContainsTokenCI(lower, "lep") || ContainsTokenCI(lower, "podstation") ||
       ContainsTokenCI(lower, "sign") || ContainsTokenCI(lower, "cone") ||
       ContainsTokenCI(lower, "wreck") || ContainsTokenCI(lower, "traffic") ||
       ContainsTokenCI(lower, "stolbik") || ContainsTokenCI(lower, "zabor") ||
       ContainsTokenCI(lower, "fence") || ContainsTokenCI(lower, "gate") ||
       ContainsTokenCI(lower, "table") || ContainsTokenCI(lower, "desk") ||
       ContainsTokenCI(lower, "ceil") || ContainsTokenCI(lower, "indoor"))
        return false;

    static const char *const kTokens[] = {
        "lamplight", "lamppost", "lampost", "lmppst", "streetlamp", "street_light",
        "streetlight", "strlamp", "strtlmp", "voenlamp", "fonar", "fnr",
        "stolb", "bollardlight", "lighter", "svetof",
        "grl_lamp", "rub_lamp", "bys_lamp", "event_lamp",
        "fish_lamp", "lb_lamp", "lamphub", "light1_a889", "chinalamp"
    };
    for(size_t i = 0; i < sizeof(kTokens)/sizeof(kTokens[0]); i++)
        if(ContainsTokenCI(lower, kTokens[i]))
            return true;
    return false;
}

float EffectiveStaticDrawDistance(const char *modelName, float ideDist, bool hasLight2dfx)
{
    if(!std::isfinite(ideDist) || ideDist <= 0.0f)
        return ideDist;
    // Keep landmarks / BigBuildings (>= 299m) and tiny indoor props (<= 15m) untouched.
    if(ideDist >= 299.0f)
        return ideDist;
    if(IsOutdoorStreetLampName(modelName)){
        return ideDist < 298.0f ? 298.0f : ideDist;
    }
    if(hasLight2dfx && ideDist > 15.0f){
        return ideDist < 285.0f ? 285.0f : ideDist;
    }
    return ideDist;
}

void EstimateStreetLampLights(rw::Atomic *bakedAtomic, std::vector<LightEffect> &out)
{
    out.clear();
    if(bakedAtomic == nil || bakedAtomic->geometry == nil)
        return;
    const rw::Geometry *g = bakedAtomic->geometry;
    if((g->flags & rw::Geometry::NATIVE) || g->numMorphTargets < 1 ||
       g->morphTargets == nil || g->morphTargets[0].vertices == nil || g->numVertices < 8)
        return;

    const rw::V3d *verts = g->morphTargets[0].vertices;
    const int n = g->numVertices;
    rw::V3d lo = verts[0], hi = verts[0];
    for(int i = 1; i < n; i++){
        if(verts[i].x < lo.x) lo.x = verts[i].x;
        if(verts[i].y < lo.y) lo.y = verts[i].y;
        if(verts[i].z < lo.z) lo.z = verts[i].z;
        if(verts[i].x > hi.x) hi.x = verts[i].x;
        if(verts[i].y > hi.y) hi.y = verts[i].y;
        if(verts[i].z > hi.z) hi.z = verts[i].z;
    }

    const float height = hi.z - lo.z;
    const float spanX = hi.x - lo.x;
    const float spanY = hi.y - lo.y;
    if(!std::isfinite(height) || height < 2.6f || height > 28.0f ||
       spanX > 16.0f || spanY > 16.0f)
        return;

    const float baseTopZ = lo.z + 0.22f * height;
    double sumBaseX = 0.0, sumBaseY = 0.0;
    int baseCount = 0;
    for(int i = 0; i < n; i++){
        if(verts[i].z <= baseTopZ){
            sumBaseX += verts[i].x;
            sumBaseY += verts[i].y;
            baseCount++;
        }
    }
    const float trunkX = baseCount > 0 ? (float)(sumBaseX / baseCount) : 0.5f * (lo.x + hi.x);
    const float trunkY = baseCount > 0 ? (float)(sumBaseY / baseCount) : 0.5f * (lo.y + hi.y);

    const float headMinZ = hi.z - 0.24f * height;
    float bestReachSq = -1.0f;
    rw::V3d bestV = { trunkX, trunkY, hi.z };
    double sumTopX = 0.0, sumTopY = 0.0;
    int topCount = 0;
    for(int i = 0; i < n; i++){
        if(verts[i].z < headMinZ)
            continue;
        sumTopX += verts[i].x;
        sumTopY += verts[i].y;
        topCount++;
        const float dx = verts[i].x - trunkX;
        const float dy = verts[i].y - trunkY;
        const float d2 = dx * dx + dy * dy;
        if(d2 > bestReachSq){
            bestReachSq = d2;
            bestV = verts[i];
        }
    }

    const float bestReach = bestReachSq > 0.0f ? std::sqrt(bestReachSq) : 0.0f;
    if(bestReach > 0.35f){
        const float arm1X = bestV.x - trunkX;
        const float arm1Y = bestV.y - trunkY;
        out.push_back(MakeStreetLampLight(
            trunkX + 0.88f * arm1X,
            trunkY + 0.88f * arm1Y,
            bestV.z - 0.12f));

        // Check for an opposite second luminaire arm (highway median T-poles).
        if(bestReach > 0.55f){
            float oppReachSq = -1.0f;
            rw::V3d oppV = bestV;
            for(int i = 0; i < n; i++){
                if(verts[i].z < headMinZ)
                    continue;
                const float dx = verts[i].x - trunkX;
                const float dy = verts[i].y - trunkY;
                const float d2 = dx * dx + dy * dy;
                if(d2 < (0.65f * bestReach) * (0.65f * bestReach))
                    continue;
                const float dot = dx * arm1X + dy * arm1Y;
                if(dot < -0.5f * bestReach * std::sqrt(d2) && d2 > oppReachSq){
                    oppReachSq = d2;
                    oppV = verts[i];
                }
            }
            if(oppReachSq > 0.0f){
                out.push_back(MakeStreetLampLight(
                    trunkX + 0.88f * (oppV.x - trunkX),
                    trunkY + 0.88f * (oppV.y - trunkY),
                    oppV.z - 0.12f));
            }
        }
    }else{
        const float topX = topCount > 0 ? (float)(sumTopX / topCount) : trunkX;
        const float topY = topCount > 0 ? (float)(sumTopY / topCount) : trunkY;
        out.push_back(MakeStreetLampLight(topX, topY, hi.z - 0.18f));
    }
}

void EnsureValidAtomicBoundingSphere(rw::Atomic *a)
{
    if(a == nil || a->geometry == nil)
        return;
    rw::Geometry *g = a->geometry;
    if((g->flags & rw::Geometry::NATIVE) || g->numMorphTargets < 1 ||
       g->morphTargets == nil || g->morphTargets[0].vertices == nil || g->numVertices <= 0)
        return;

    const rw::V3d *verts = g->morphTargets[0].vertices;
    rw::Sphere &ms = g->morphTargets[0].boundingSphere;
    bool curValid = Finite(ms.center) && std::isfinite(ms.radius) && ms.radius > 0.05f;
    rw::V3d lo = { 1.0e30f, 1.0e30f, 1.0e30f };
    rw::V3d hi = { -1.0e30f, -1.0e30f, -1.0e30f };
    bool haveVerts = false;
    bool enclosesAll = curValid;
    const double curLimitSq = curValid ? ((double)ms.radius + 0.5) * ((double)ms.radius + 0.5) : 0.0;

    for(int i = 0; i < g->numVertices; i++){
        const rw::V3d &v = verts[i];
        if(!Finite(v))
            continue;
        if(v.x < lo.x) lo.x = v.x;
        if(v.y < lo.y) lo.y = v.y;
        if(v.z < lo.z) lo.z = v.z;
        if(v.x > hi.x) hi.x = v.x;
        if(v.y > hi.y) hi.y = v.y;
        if(v.z > hi.z) hi.z = v.z;
        haveVerts = true;
        if(enclosesAll){
            const double dx = (double)v.x - ms.center.x;
            const double dy = (double)v.y - ms.center.y;
            const double dz = (double)v.z - ms.center.z;
            if(dx * dx + dy * dy + dz * dz > curLimitSq)
                enclosesAll = false;
        }
    }
    if(haveVerts && (!curValid || !enclosesAll)){
        rw::V3d center = rw::scale(rw::add(lo, hi), 0.5f);
        double maxRadiusSq = 0.0;
        for(int i = 0; i < g->numVertices; i++){
            const rw::V3d &v = verts[i];
            if(!Finite(v))
                continue;
            const double dx = (double)v.x - center.x;
            const double dy = (double)v.y - center.y;
            const double dz = (double)v.z - center.z;
            const double rSq = dx * dx + dy * dy + dz * dz;
            if(rSq > maxRadiusSq)
                maxRadiusSq = rSq;
        }
        const double radius = std::sqrt(maxRadiusSq);
        if(Finite(center) && std::isfinite(radius) && radius <= 1.0e30){
            ms.center = center;
            ms.radius = (float)radius;
        }
    }
    if(!Finite(a->boundingSphere.center) || !std::isfinite(a->boundingSphere.radius) ||
       a->boundingSphere.radius <= 0.05f || !enclosesAll)
        a->boundingSphere = ms;
}

rw::Atomic *TakeAtomic(rw::Clump *clump, const char **error)
{
    if(error) *error = nil;
    if(clump == nil) return Fail(error, "missing clump");

    std::vector<Part> parts;
    FORLIST(lnk, clump->atomics){
        rw::Atomic *a = rw::Atomic::fromClump(lnk);
        if(!(a->object.object.flags & rw::Atomic::RENDER)) continue;
        rw::Geometry *g = a->geometry;
        if(g == nil || a->getFrame() == nil || g->numMorphTargets < 1 ||
           g->morphTargets == nil || g->numVertices < 0 || g->numTriangles < 0)
            return Fail(error, "renderable atomic has no geometry or frame");
        int triangles = g->numTriangles;
        bool meshOnly = triangles == 0;
        if(meshOnly && !CountBinMeshTriangles(g, &triangles, error)) return nil;
        if(triangles == 0) continue; // neither legacy triangles nor BinMesh faces
        if(g->numVertices == 0 || (!(g->flags & rw::Geometry::NATIVE) &&
           (g->morphTargets[0].vertices == nil || (!meshOnly && g->triangles == nil))))
            return Fail(error, "renderable atomic has no triangles/vertices");
        if(rw::skinGlobals.geoOffset > 0 && rw::Skin::get(g))
            return Fail(error, "skinned geometry is not a static object");
        rw::Matrix matrix = ClumpRelativeLTM(clump, a->getFrame());
        if(!Finite(matrix)) return Fail(error, "non-finite frame transform");
        parts.push_back({ a, matrix, triangles, meshOnly });
    }
    if(parts.empty()) return Fail(error, "clump has no visible geometry");

    if(parts.size() == 1){
        // Single-atomic static models discard FrameList in native VC/SA/BR
        // (SetRelatedModelInfoCB -> RpAtomicSetFrame(atomic, RwFrameCreate())),
        // and their .col/.cls collisions stay in unshifted geometry space.
        // InitClump must first uninstance foreign native geometry so the
        // current renderer can draw the detached atomic without a CPU copy.
        rw::Geometry *g = parts[0].atomic->geometry;
        if((g->flags & rw::Geometry::NATIVE) &&
           (g->instData == nil || g->instData->platform != rw::platform))
            return Fail(error, "cannot render foreign native geometry");
        // Material->texture still points into the IDE-selected current TXD.
        rw::Frame *frame = rw::Frame::create();
        if(frame == nil) return Fail(error, "cannot allocate atomic frame");
        rw::Atomic *a = parts[0].atomic;
        clump->removeAtomic(a);
        a->setFrame(frame);
        EnsureValidAtomicBoundingSphere(a);
        return a;
    }

    // reVC renders a simple model as an RpAtomic, not a clump. Multiple SA
    // atomics and non-identity child frames therefore need one CPU geometry.
    // InitClump has already converted foreign native data to portable data.
    // The same-platform D3D8/9 case still needs explicit uninstancing before
    // we can access vertices/triangles. Don't call GL3's unsupported native
    // uninstancer (or a pipeline for another platform).
    int totalVertices = 0, totalTriangles = 0, uvSets = 0;
    bool hasExtraColors = false;
    bool needsSmoothNormals = false;
    rw::uint32 flags = rw::Geometry::POSITIONS;
    for(size_t p = 0; p < parts.size(); p++){
        rw::Atomic *a = parts[p].atomic;
        rw::Geometry *g = a->geometry;
        if(g->flags & rw::Geometry::NATIVE){
            if(g->instData == nil || g->instData->platform != rw::platform ||
               (rw::platform != rw::PLATFORM_D3D8 && rw::platform != rw::PLATFORM_D3D9))
                return Fail(error, "cannot flatten native geometry on this renderer");
            a->uninstance();
        }
        if(g->flags & rw::Geometry::NATIVE || g->numMorphTargets != 1 ||
           g->numVertices <= 0 || parts[p].triangles <= 0 ||
           g->numTexCoordSets < 0 || g->numTexCoordSets > 8 ||
           g->morphTargets == nil || g->morphTargets[0].vertices == nil ||
           (!parts[p].meshOnly && (g->numTriangles <= 0 || g->triangles == nil)) ||
           g->matList.numMaterials <= 0 || g->matList.materials == nil)
            return Fail(error, "static geometry has no portable triangles/vertices/materials");
        // Triangle indices and mesh indices are 16-bit; avoid wrapping and
        // bound worst-case allocations from malformed or huge DFFs.
        if(g->numVertices > 65535 - totalVertices ||
           parts[p].triangles > 200000 - totalTriangles)
            return Fail(error, "flattened geometry exceeds 16-bit vertices or 200k triangles");
        for(int t = 0; t < g->numTriangles; t++){
            const rw::Triangle &tri = g->triangles[t];
            if(tri.v[0] >= g->numVertices || tri.v[1] >= g->numVertices ||
               tri.v[2] >= g->numVertices || tri.matId >= g->matList.numMaterials ||
               g->matList.materials[tri.matId] == nil)
                return Fail(error, "invalid triangle or material index");
        }
        for(int uv = 0; uv < g->numTexCoordSets; uv++)
            if(g->texCoords[uv] == nil)
                return Fail(error, "missing texture coordinates");
        if((g->flags & rw::Geometry::PRELIT) && g->colors == nil)
            return Fail(error, "missing prelight colors");
        if(rw::getExtraVertColors(g) != nil)
            hasExtraColors = true;
        if(meshnormals::NeedsSmoothNormals(g))
            needsSmoothNormals = true;
        totalVertices += g->numVertices;
        totalTriangles += parts[p].triangles;
        if(uvSets < g->numTexCoordSets) uvSets = g->numTexCoordSets;
        flags |= g->flags & (rw::Geometry::PRELIT | rw::Geometry::NORMALS |
                             rw::Geometry::LIGHT | rw::Geometry::MODULATE);
    }
    if(uvSets) flags |= rw::Geometry::TEXTURED;
    if(uvSets > 1) flags |= rw::Geometry::TEXTURED2;
    flags |= (rw::uint32)uvSets << 16;
    // No TRISTRIP or NATIVE flag: buildMeshes constructs a triangle list.
    rw::Geometry *merged = rw::Geometry::create(totalVertices, totalTriangles, flags);
    if(merged == nil) return Fail(error, "cannot allocate static geometry");
    rw::RGBA *mergedExtra = (hasExtraColors && (flags & rw::Geometry::PRELIT)) ? rw::allocExtraVertColors(merged) : nil;

    std::unordered_map<rw::Material*, int> materials;
    int vbase = 0, tbase = 0;
    for(size_t p = 0; p < parts.size(); p++){
        const rw::Geometry *g = parts[p].atomic->geometry;
        const rw::Matrix &m = parts[p].matrix;
        const rw::V3d &r = m.right, &u = m.up, &a = m.at;
        const float det = rw::dot(r, rw::cross(u, a));
        if(!std::isfinite(det) || std::fabs(det) < 1.0e-10f){
            merged->destroy();
            return Fail(error, "singular frame transform");
        }
        // The columns of inverse-transpose transform normals, even for
        // nonuniform scaling. A reflection also reverses triangle winding.
        const rw::V3d nr = rw::scale(rw::cross(u, a), 1.0f/det);
        const rw::V3d nu = rw::scale(rw::cross(a, r), 1.0f/det);
        const rw::V3d na = rw::scale(rw::cross(r, u), 1.0f/det);
        for(int i = 0; i < g->numVertices; i++){
            rw::V3d &dst = merged->morphTargets[0].vertices[vbase+i];
            rw::V3d::transformPoints(&dst, &g->morphTargets[0].vertices[i], 1, &m);
            if(!Finite(dst)){
                merged->destroy();
                return Fail(error, "non-finite transformed vertex");
            }
            if(flags & rw::Geometry::NORMALS){
                rw::V3d normal = g->morphTargets[0].normals ?
                    g->morphTargets[0].normals[i] : rw::makeV3d(0, 0, 1);
                normal = rw::add(rw::add(rw::scale(nr, normal.x),
                                          rw::scale(nu, normal.y)), rw::scale(na, normal.z));
                const float length = rw::length(normal);
                merged->morphTargets[0].normals[vbase+i] =
                    std::isfinite(length) && length > 1.0e-10f ?
                    rw::scale(normal, 1.0f/length) : rw::makeV3d(0, 0, 1);
            }
        }
        if(flags & rw::Geometry::PRELIT){
            if(g->colors)
                std::memcpy(merged->colors+vbase, g->colors,
                            g->numVertices*sizeof(rw::RGBA));
            else
                for(int i = 0; i < g->numVertices; i++)
                    merged->colors[vbase+i] = { 255, 255, 255, 255 };
            if(mergedExtra){
                const rw::RGBA *srcExtra = rw::getExtraVertColors(g);
                if(srcExtra)
                    std::memcpy(mergedExtra+vbase, srcExtra,
                                g->numVertices*sizeof(rw::RGBA));
                else if(g->colors)
                    std::memcpy(mergedExtra+vbase, g->colors,
                                g->numVertices*sizeof(rw::RGBA));
                else
                    for(int i = 0; i < g->numVertices; i++)
                        mergedExtra[vbase+i] = { 255, 255, 255, 255 };
            }
        }
        for(int uv = 0; uv < uvSets; uv++){
            if(uv < g->numTexCoordSets)
                std::memcpy(merged->texCoords[uv]+vbase, g->texCoords[uv],
                            g->numVertices*sizeof(rw::TexCoords));
            else
                std::memset(merged->texCoords[uv]+vbase, 0,
                            g->numVertices*sizeof(rw::TexCoords));
        }
        const int startTriangle = tbase;
        auto appendTriangle = [&](rw::uint16 i0, rw::uint16 i1, rw::uint16 i2,
                                  rw::Material *mat) -> bool {
            std::unordered_map<rw::Material*, int>::iterator found = materials.find(mat);
            int id;
            if(found == materials.end()){
                if(merged->matList.numMaterials >= 65535 ||
                   (id = merged->matList.appendMaterial(mat)) < 0)
                    return false;
                materials[mat] = id; // appendMaterial keeps its own reference
            }else id = found->second;
            if(tbase >= totalTriangles) return false;
            rw::Triangle &dst = merged->triangles[tbase++];
            dst.v[0] = (rw::uint16)(i0 + vbase);
            dst.v[1] = (rw::uint16)((det < 0 ? i2 : i1) + vbase);
            dst.v[2] = (rw::uint16)((det < 0 ? i1 : i2) + vbase);
            dst.matId = (rw::uint16)id;
            return true;
        };
        if(parts[p].meshOnly){
            // A BinMesh-only DFF has no g->triangles array. Use its validated
            // splits when a frame transform requires flattening the clump.
            rw::MeshHeader *header = g->meshHeader;
            const rw::Mesh *meshes = header->getMeshes();
            for(int i = 0; i < header->numMeshes; i++){
                const rw::Mesh &mesh = meshes[i];
                if(header->flags == rw::MeshHeader::TRISTRIP){
                    for(rw::uint32 j = 0; j+2 < mesh.numIndices; j++){
                        const rw::uint16 *indices = mesh.indices+j;
                        if(!Degenerate(indices) &&
                           !appendTriangle(indices[0], indices[1+(j&1)],
                                           indices[2-(j&1)], mesh.material)){
                            merged->destroy();
                            return Fail(error, "cannot flatten BinMesh triangles");
                        }
                    }
                }else{
                    for(rw::uint32 j = 0; j+2 < mesh.numIndices; j += 3)
                        if(!appendTriangle(mesh.indices[j], mesh.indices[j+1],
                                           mesh.indices[j+2], mesh.material)){
                            merged->destroy();
                            return Fail(error, "cannot flatten BinMesh triangles");
                        }
                }
            }
        }else{
            for(int t = 0; t < g->numTriangles; t++){
                const rw::Triangle &src = g->triangles[t];
                if(!appendTriangle(src.v[0], src.v[1], src.v[2],
                                   g->matList.materials[src.matId])){
                    merged->destroy();
                    return Fail(error, "cannot flatten static triangles");
                }
            }
        }
        if(tbase - startTriangle != parts[p].triangles){
            merged->destroy();
            return Fail(error, "BinMesh triangle count changed while flattening");
        }
        vbase += g->numVertices;
    }
    // Any part without real normals: rebuild the flattened mesh with
    // angle-weighted smooth normals and crease-aware vertex splits
    // (fields/hills come out smooth, building edges stay sharp).
    if(needsSmoothNormals){
        rw::Geometry *smoothed = meshnormals::BuildSmoothNormalsGeometry(merged);
        if(smoothed){
            merged->destroy();
            merged = smoothed;
        }
    }
    // Calculate bounds from the *baked* vertices. librw's generic helper
    // initializes extrema to +/-1e6, which can give wrong bounds for an
    // unusually large frame offset (and thus prematurely cull the object).
    const rw::V3d *verts = merged->morphTargets[0].vertices;
    rw::V3d lo = verts[0], hi = verts[0];
    for(int i = 1; i < merged->numVertices; i++){
        if(verts[i].x < lo.x) lo.x = verts[i].x;
        if(verts[i].y < lo.y) lo.y = verts[i].y;
        if(verts[i].z < lo.z) lo.z = verts[i].z;
        if(verts[i].x > hi.x) hi.x = verts[i].x;
        if(verts[i].y > hi.y) hi.y = verts[i].y;
        if(verts[i].z > hi.z) hi.z = verts[i].z;
    }
    rw::V3d center = rw::scale(rw::add(lo, hi), 0.5f);
    double maxRadiusSq = 0;
    for(int i = 0; i < merged->numVertices; i++){
        const double x = (double)verts[i].x - center.x;
        const double y = (double)verts[i].y - center.y;
        const double z = (double)verts[i].z - center.z;
        const double radiusSq = x*x + y*y + z*z;
        if(radiusSq > maxRadiusSq) maxRadiusSq = radiusSq;
    }
    const double radius = std::sqrt(maxRadiusSq);
    if(!Finite(center) || !std::isfinite(radius) || radius > 1.0e30){
        merged->destroy();
        return Fail(error, "invalid flattened bounding sphere");
    }
    merged->morphTargets[0].boundingSphere.center = center;
    merged->morphTargets[0].boundingSphere.radius = (float)radius;
    merged->unlock(); // create a mesh for each material before rendering
    rw::Atomic *atomic = rw::Atomic::create();
    rw::Frame *frame = rw::Frame::create();
    if(atomic == nil || frame == nil){
        if(atomic) atomic->destroy();
        if(frame) frame->destroy();
        merged->destroy();
        return Fail(error, "cannot allocate static atomic/frame");
    }
    atomic->setGeometry(merged, 0);
    merged->destroy(); // the atomic holds the geometry (and its TXD materials)
    atomic->setFrame(frame);
    return atomic;
}

} // namespace SAStaticModel
#endif // LIBRW
