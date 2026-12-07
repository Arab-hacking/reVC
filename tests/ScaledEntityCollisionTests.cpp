// End-to-end tests linking real CCollision + CEntity + CMatrix + librw Clump/Atomic
// to verify non-uniform scale handling across bounding radii, line-of-sight,
// vertical ground queries, and entity-vs-entity contact depths/normals.

#include "common.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Collision.h"
#include "ColModel.h"
#include "Entity.h"
#include "ModelInfo.h"
#include "SimpleModelInfo.h"
#include "SurfaceTable.h"
#include "World.h"
#include "Zones.h"
#include "Game.h"
#include "WaterLevel.h"
#include "TempColModels.h"
#include "Streaming.h"
#include "Pad.h"
#include "Camera.h"
#include "DMAudio.h"
#include "FileLoader.h"
#include "Replay.h"
#include "Weather.h"
#include "VisibilityPlugins.h"
#include "Coronas.h"
#include "Shadows.h"
#include "PointLights.h"
#include "Timecycle.h"
#include "ColStore.h"
#include "Lines.h"
#include "References.h"
#include "General.h"
#include "Object.h"
#include "Pickups.h"
#include "TrafficLights.h"
#include "Glass.h"
#include "WindModifiers.h"
#include "SpecialFX.h"
#include "Lists.h"
#include "CutsceneShadow.h"

#ifdef main
#undef main
#endif

static bool Near(float a, float b, float tol = 1.0e-3f) {
	return std::fabs(a - b) <= tol;
}

// Minimal engine globals/stubs required by Collision.cpp + Entity.cpp
char gString[256];
bool CGame::bDemoMode;
bool CGame::nastyGame = true;
bool CGame::frenchGame;
bool CGame::germanGame;
bool CGame::noProstitutes;
bool CGame::playingIntro;
eLevelName CGame::currLevel = LEVEL_GENERIC;
int32 CGame::currArea = 0;

static CSimpleModelInfo gTestSimpleBox;
CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[MODELINFOSIZE];
CSimpleModelInfo *CModelInfo::AddSimpleModel(int id) {
	gTestSimpleBox.Init();
	ms_modelInfoPtrs[id] = &gTestSimpleBox;
	return &gTestSimpleBox;
}
CBaseModelInfo *CModelInfo::GetModelInfo(const char *, int *id) { if (id) *id = -1; return nil; }
bool CModelInfo::IsBoatModel(int32) { return false; }

CColModel CTempColModels::ms_colModelBBox;
CColModel CTempColModels::ms_colModelPed1;
CColModel CTempColModels::ms_colModelWeapon;
CStreamingInfo CStreaming::ms_aInfoForModel[NUMSTREAMINFO];
CCamera TheCamera;
cDMAudio DMAudio;
CPad Pads[MAX_PADS];
uint8 CReplay::Mode = MODE_RECORD;
uint32 CTimer::m_FrameCounter = 1;
uint32 CTimer::m_snTimeInMilliseconds = 0;
float CTimer::ms_fTimeStep = 1.0f;
bool CTimer::m_UserPause = false;
bool CTimer::m_CodePause = false;
CPlayerInfo CWorld::Players[NUMPLAYERS];
uint8 CWorld::PlayerInFocus = 0;
static CSector gDummySector;
CSector *CWorld::EnsureSector(int32, int32) { return &gDummySector; }
CSector *CWorld::GetSector(int32, int32) { return &gDummySector; }
float CWeather::Wind = 0.0f;
int32 CTimeCycle::m_CurrentStoredValue = 0;
int32 CTimeCycle::m_nCurrentShadowStrength = 0;
RwTexture *gpShadowExplosionTex = nil;
RwTexture *gpShadowPedTex = nil;
RwTexture *gpCoronaTexture[9];
float CObject::fDistToNearestTree = 1000.0f;
int32 myrand(void) { return 0; }

void re3_assert(const char *expr, const char *file, unsigned int line, const char *func) {
	std::fprintf(stderr, "re3_assert: %s (%s:%u %s)\n", expr, file, line, func);
	std::abort();
}
void re3_debug(const char *, ...) {}
void re3_log(const char *, const char *, unsigned int, const char *, const char *, ...) {}
void DebugLogPrintf(const char *, ...) {}

void *CPtrNode::operator new(size_t sz) { return std::malloc(sz); }
void CPtrNode::operator delete(void *p, size_t) { std::free(p); }
bool IsClumpSkinned(RpClump *) { return false; }

CCamera::CCamera(void) {}
void CCam::Init(void) {}
CCamPathSplines::CCamPathSplines(void) : m_arr_PathData(nil) {}
CPad *CPad::GetPad(int) { return &Pads[0]; }
void CPad::StartShake(int16, uint8) {}
void cDMAudio::PlayOneShot(int32, uint16, float) {}
void CWorld::Add(CEntity *) {}
void CWorld::Remove(CEntity *) {}
int32 CVisibilityPlugins::GetAtomicId(RpAtomic *) { return 0; }
bool CVisibilityPlugins::DefaultVisibilityCB(RpClump *) { return true; }
void CCoronas::RegisterCorona(uint32, uint8, uint8, uint8, uint8, CVector const &, float, float, uint8, int8, uint8, uint8, uint8, float, bool, float) {}
void CCoronas::RegisterCorona(uint32, uint8, uint8, uint8, uint8, CVector const &, float, float, RwTexture *, int8, uint8, uint8, uint8, float, bool, float) {}
bool CShadows::StoreStaticShadow(uint32, uint8, RwTexture *, const CVector *, float, float, float, float, int16, uint8, uint8, uint8, float, float, float, bool, float) { return false; }
void CShadows::StoreShadowToBeRendered(uint8, RwTexture *, CVector *, float, float, float, float, int16, uint8, uint8, uint8, float, bool, float, CCutsceneShadow *, bool) {}
void CShadows::StoreShadowForPole(CEntity *, float, float, float, float, float, uint32) {}
void CPointLights::AddLight(uint8, CVector, CVector, float, float, float, float, uint8, bool) {}
bool CColStore::HasCollisionLoaded(CVector2D const &) { return true; }
void CColStore::RequestCollision(CVector2D const &) {}
void CColStore::EnsureCollisionIsInMemory(CVector2D const &) {}
void CColStore::LoadCollision(CVector2D const &) {}
void CColStore::Initialise(void) {}
void CColStore::Shutdown(void) {}
void CColStore::RemoveAllCollision(void) {}
void CLines::RenderLineWithClipping(float, float, float, float, float, float, uint32, uint32) {}
bool CWindModifiers::FindWindModifier(CVector, float *, float *) { return false; }
void CMotionBlurStreaks::RegisterStreak(uintptr, uint8, uint8, uint8, CVector, CVector) {}
void CPickups::DoCollectableEffects(CEntity *) {}
void CPickups::DoMineEffects(CEntity *) {}
void CPickups::DoMoneyEffects(CEntity *) {}
void CPickups::DoPickUpEffects(CEntity *) {}
void CTrafficLights::DisplayActualLight(CEntity *) {}
void CGlass::AskForObjectToBeRenderedInGlass(CEntity *) {}
void CEntity::ResolveReferences(void) {}
void CEntity::ProcessLightsForEntity(void) {}
bool CEntity::SetupLighting(void) { return false; }
void CEntity::RemoveLighting(bool) {}

class TestEntity : public CEntity {
public:
	TestEntity(int16 modelIdx) {
		m_type = ENTITY_TYPE_BUILDING;
		SetStatus(STATUS_ABANDONED);
		m_modelIndex = modelIdx;
	}
};

CBaseModelInfo::CBaseModelInfo(ModelInfoType type) {
	m_name[0] = '\0';
	m_nKey = 0;
	m_type = type;
	m_num2dEffects = 0;
	m_bOwnsColModel = false;
	m_colModel = nil;
	m_2dEffectsID = -1;
	m_objectId = -1;
	m_refCount = 0;
	m_txdSlot = -1;
	m_nVehicleMod = VEHICLE_MOD_NONE;
}
void CBaseModelInfo::Shutdown(void) {}
void CBaseModelInfo::DeleteCollisionModel(void) {}
void CBaseModelInfo::AddRef(void) { m_refCount++; }
void CBaseModelInfo::RemoveRef(void) { m_refCount--; }
void CBaseModelInfo::AddTexDictionaryRef(void) {}
void CBaseModelInfo::RemoveTexDictionaryRef(void) {}
void CBaseModelInfo::SetTexDictionary(const char *) {}
void CBaseModelInfo::Add2dEffect(C2dEffect *) {}
C2dEffect *CBaseModelInfo::Get2dEffect(int) { return nil; }

void CSimpleModelInfo::Init(void) {
	m_atomics[0] = m_atomics[1] = m_atomics[2] = nil;
	m_lodDistances[0] = m_lodDistances[1] = m_lodDistances[2] = 0.0f;
	m_numAtomics = 0;
	m_alpha = 255;
	m_isBigBuilding = 0;
	m_drawLast = 0;
	m_isSubway = 0;
	m_isArtistGlass = 0;
}
void CSimpleModelInfo::DeleteRwObject(void) {}
RwObject *CSimpleModelInfo::CreateInstance(void) { return nil; }
RwObject *CSimpleModelInfo::CreateInstance(RwMatrix *) { return nil; }
void CSimpleModelInfo::SetAtomic(int n, RpAtomic *a) { m_atomics[n] = a; }
void CSimpleModelInfo::SetLodDistances(float *d) {
	m_lodDistances[0] = d[0];
	m_lodDistances[1] = d[1];
	m_lodDistances[2] = d[2];
}
float CSimpleModelInfo::GetLargestLodDistance(void) { return m_lodDistances[0]; }

static void ScaleAndPositionMatrix(CMatrix &mat, float angleRad,
                                   float sx, float sy, float sz,
                                   const CVector &pos) {
	mat.SetRotateZOnly(angleRad);
	mat.GetRight() *= sx;
	mat.GetForward() *= sy;
	mat.GetUp() *= sz;
	mat.GetPosition() = pos;
}

int main() {
	rw::Engine::init();
	rw::EngineOpenParams openParams = {};
	assert(rw::Engine::open(&openParams));
	assert(rw::Engine::start());
	CCollision::Init();

	// 1. Test CEntity::GetBoundRadius() with non-uniform scale
	CColModel boxCol;
	boxCol.ownsCollisionVolumes = false;
	boxCol.boundingSphere.center = CVector(0.0f, 0.0f, 0.0f);
	boxCol.boundingSphere.radius = 2.0f;
	boxCol.boundingBox.min = CVector(-1.0f, -1.0f, -1.0f);
	boxCol.boundingBox.max = CVector(1.0f, 1.0f, 1.0f);
	boxCol.numBoxes = 1;
	CColBox colBox;
	colBox.Set(CVector(-1.0f, -1.0f, -1.0f), CVector(1.0f, 1.0f, 1.0f), 1, 0);
	boxCol.boxes = &colBox;

	CSimpleModelInfo *miBox = CModelInfo::AddSimpleModel(100);
	miBox->SetColModel(&boxCol, false);

	TestEntity entBox(100);
	ScaleAndPositionMatrix(entBox.GetMatrix(), 0.78539816f, 0.5f, 2.0f, 3.0f, CVector(100.0f, 200.0f, 10.0f));
	assert(Near(entBox.GetBoundRadius(), 6.0f)); // 3.0 * 2.0

	// 2. Test rw::Atomic::getWorldBoundingSphere() with non-uniform scale
	rw::Geometry *geom = rw::Geometry::create(3, 1, rw::Geometry::POSITIONS);
	geom->morphTargets[0].boundingSphere.center = rw::makeV3d(1.0f, 0.0f, 0.0f);
	geom->morphTargets[0].boundingSphere.radius = 2.0f;
	rw::Atomic *atomic = rw::Atomic::create();
	atomic->setGeometry(geom, 0);
	geom->destroy();
	rw::Frame *frame = rw::Frame::create();
	frame->matrix.setIdentity();
	frame->matrix.right.x = 0.5f;
	frame->matrix.up.y = 4.0f;
	frame->matrix.at.z = 2.0f;
	frame->matrix.pos = rw::makeV3d(50.0f, 60.0f, 70.0f);
	frame->updateObjects();
	atomic->setFrame(frame);
	rw::Sphere *ws = atomic->getWorldBoundingSphere();
	assert(ws != nil);
	assert(Near(ws->center.x, 50.5f) && Near(ws->center.y, 60.0f) && Near(ws->center.z, 70.0f));
	assert(Near(ws->radius, 8.0f)); // 4.0 * 2.0
	atomic->setFrame(nil);
	frame->destroy();
	atomic->destroy();

	// 3. Test CCollision::ProcessLineOfSight on scaled + rotated box
	{
		CColLine ray(CVector(100.0f, 200.0f, 20.0f), CVector(100.0f, 200.0f, 0.0f));
		CColPoint hit;
		float mindist = 1.0f;
		// Local box top is z=+1, scaled by sz=3 -> world z = 10 + 3 = 13.0 -> t = (20-13)/20 = 0.35
		bool hitOk = CCollision::ProcessLineOfSight(ray, entBox.GetMatrix(), boxCol, hit, mindist, false, false);
		assert(hitOk);
		assert(Near(mindist, 0.35f) && Near(hit.point.z, 13.0f));
		assert(Near(hit.normal.x, 0.0f) && Near(hit.normal.y, 0.0f) && Near(hit.normal.z, 1.0f));
		assert(Near(hit.normal.Magnitude(), 1.0f));
	}

	// 4. Test CCollision::ProcessLineOfSight, ProcessVerticalLine, and ProcessColModels
	//    on a non-uniformly scaled sloped triangle mesh:
	//    Local vertices: 0=(0,0,0), 1=(2,0,0), 2=(0,2,2).
	//    CColTrianglePlane::Set computes Cross(vc-va, vb-va), so (0, 2, 1) yields
	//    upward local normal (0, -1/sqrt(2), +1/sqrt(2)).
	//    Non-uniform scale (2.0, 1.0, 3.0), pos (10,20,5):
	//    World vertices: (10,20,5), (10,22,11), (14,20,5).
	//    World normal = normalize(cross((4,0,0), (0,2,6))) = (0, -3/sqrt(10), +1/sqrt(10)).
	CColModel triCol;
	triCol.ownsCollisionVolumes = false;
	triCol.boundingSphere.center = CVector(1.0f, 1.0f, 1.0f);
	triCol.boundingSphere.radius = 4.0f;
	triCol.boundingBox.min = CVector(0.0f, 0.0f, 0.0f);
	triCol.boundingBox.max = CVector(2.0f, 2.0f, 2.0f);
	CompressedVector triVerts[3];
	triVerts[0].Set(0.0f, 0.0f, 0.0f);
	triVerts[1].Set(2.0f, 0.0f, 0.0f);
	triVerts[2].Set(0.0f, 2.0f, 2.0f);
	CColTriangle tri;
	tri.Set(0, 2, 1, 1, 0);
	triCol.numVertices = 3;
	triCol.vertices = triVerts;
	triCol.numTriangles = 1;
	triCol.triangles = &tri;

	CMatrix triMat;
	ScaleAndPositionMatrix(triMat, 0.0f, 2.0f, 1.0f, 3.0f, CVector(10.0f, 20.0f, 5.0f));

	const float invSqrt10 = 1.0f / std::sqrt(10.0f);
	const float expNy = -3.0f * invSqrt10;
	const float expNz = 1.0f * invSqrt10;

	// Local (0.5, 0.5, 0.5) -> world (11.0, 20.5, 6.5)
	{
		CColLine losRay(CVector(11.0f, 20.5f, 10.0f), CVector(11.0f, 20.5f, 0.0f));
		CColPoint hit;
		float mindist = 1.0f;
		assert(CCollision::ProcessLineOfSight(losRay, triMat, triCol, hit, mindist, false, false));
		assert(Near(hit.point.x, 11.0f) && Near(hit.point.y, 20.5f) && Near(hit.point.z, 6.5f));
		assert(Near(mindist, 0.35f));
		assert(Near(hit.normal.Magnitude(), 1.0f));
		assert(Near(hit.normal.x, 0.0f) && Near(hit.normal.y, expNy) && Near(hit.normal.z, expNz));
	}
	{
		CColLine vRay(CVector(11.0f, 20.5f, 10.0f), CVector(11.0f, 20.5f, 0.0f));
		CColPoint hit;
		float mindist = 1.0f;
		CStoredCollPoly poly;
		poly.valid = false;
		assert(CCollision::ProcessVerticalLine(vRay, triMat, triCol, hit, mindist, false, false, &poly));
		assert(Near(hit.point.z, 6.5f));
		assert(Near(hit.normal.Magnitude(), 1.0f));
		assert(Near(hit.normal.x, 0.0f) && Near(hit.normal.y, expNy) && Near(hit.normal.z, expNz));
		assert(poly.valid);
	}

	// ProcessColModels: unit sphere (r=1.0) vs scaled slope (both uniform 3x and non-uniform 2x1x3).
	// On uniform 3x slope at (11.5, 21.5, 6.5 + 0.4), orthogonal distance to 45deg plane is 0.4/sqrt(2),
	// so penetration depth must equal 1.0 - 0.4/sqrt(2) (scaled by depthScale = 3.0 from 1/3 local sphere).
	{
		CColModel sphCol;
		sphCol.ownsCollisionVolumes = false;
		sphCol.boundingSphere.center = CVector(0.0f, 0.0f, 0.0f);
		sphCol.boundingSphere.radius = 1.0f;
		sphCol.boundingBox.min = CVector(-1.0f, -1.0f, -1.0f);
		sphCol.boundingBox.max = CVector(1.0f, 1.0f, 1.0f);
		CColSphere sph;
		sph.Set(1.0f, CVector(0.0f, 0.0f, 0.0f), 1, 0);
		sphCol.numSpheres = 1;
		sphCol.spheres = &sph;

		CMatrix uniMat;
		ScaleAndPositionMatrix(uniMat, 0.0f, 3.0f, 3.0f, 3.0f, CVector(10.0f, 20.0f, 5.0f));
		CMatrix sphMat;
		sphMat.SetUnity();
		sphMat.GetPosition() = CVector(11.5f, 21.5f, 6.9f); // local (0.5, 0.5, 0.5 + 0.4/3)

		CColPoint pts[8];
		int32 nHits = CCollision::ProcessColModels(sphMat, sphCol, uniMat, triCol, pts, nil, nil);
		assert(nHits == 1);
		const float invSqrt2 = 1.0f / std::sqrt(2.0f);
		assert(Near(pts[0].normal.Magnitude(), 1.0f));
		assert(Near(pts[0].normal.x, 0.0f) && Near(pts[0].normal.y, -invSqrt2) && Near(pts[0].normal.z, invSqrt2));
		assert(Near(pts[0].depth, 1.0f - 0.4f * invSqrt2, 2.0e-3f));

		// Non-uniform 2x1x3 slope with sphere at (11.0, 20.5, 7.2) -> normal (0, expNy, expNz), world depth > 0
		sphMat.GetPosition() = CVector(11.0f, 20.5f, 7.2f);
		nHits = CCollision::ProcessColModels(sphMat, sphCol, triMat, triCol, pts, nil, nil);
		assert(nHits == 1);
		assert(Near(pts[0].normal.Magnitude(), 1.0f));
		assert(Near(pts[0].normal.x, 0.0f) && Near(pts[0].normal.y, expNy) && Near(pts[0].normal.z, expNz));
		const float expectedDepth = (3.0f / std::sqrt(5.0f)) - 0.7f * invSqrt10;
		assert(Near(pts[0].depth, expectedDepth, 2.0e-3f));
		sphCol.spheres = nil;
		sphCol.numSpheres = 0;
	}

	CCollision::RemoveTrianglePlanes(&triCol);
	boxCol.boxes = nil; boxCol.numBoxes = 0;
	triCol.vertices = nil; triCol.numVertices = 0;
	triCol.triangles = nil; triCol.numTriangles = 0;

	CCollision::Shutdown();
	rw::Engine::stop();
	rw::Engine::close();
	rw::Engine::term();
	std::puts("ScaledEntityCollisionTests: ALL PASSED");
	return 0;
}
