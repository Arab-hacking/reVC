// SA car light dummies: the four lamp positions must be parsed out of the
// model hierarchy by CVehicleModelInfo::PreprocessSACarHierarchy, must sit
// where the model put them, and a slot whose frame is missing must stay zero
// - a zero slot is exactly what CVehicle::DoLightEffect's IsZero guard turns
// into "no corona", while an unparsed-but-drawn slot would put a light in the
// middle of the car body (local 0,0,0).
#include "common.h"
#include "rwcore.h"
#include "rpworld.h"
#include "VehicleModelInfo.h"
#include "ModelInfo.h"
#include "VisibilityPlugins.h"
#include "NodeName.h"
#include "RwHelper.h"
#include "AnimManager.h"
#include "TxdStore.h"
#include "CustomCarPlateMgr.h"
#include "RpAnimBlend.h"
#include "Weather.h"
#include "custompipes.h"
#include "Pools.h"
#include "Collision.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

static void Check(bool ok, const char *why)
{
	if(!ok){
		std::fprintf(stderr, "VehicleLightDummyTests: %s\n", why);
		std::abort();
	}
}

// The fakerw build carries no frame plugins, so names and hierarchy ids live
// in side tables. Both behave like the real plugins: a frame nobody named has
// an empty name, a frame nobody gave an id reads id 0 (which is what
// FindFrameFromNameWithoutIdCB requires).
static std::map<RwFrame*, std::string> g_names;
static std::map<RwFrame*, intptr> g_ids;

char *GetFrameNodeName(RwFrame *frame)
{
	std::map<RwFrame*, std::string>::iterator it = g_names.find(frame);
	return const_cast<char*>(it == g_names.end() ? "" : it->second.c_str());
}

void SetFrameNodeName(RwFrame *frame, const char *name)
{
	g_names[frame] = name;
}

void CVisibilityPlugins::SetFrameHierarchyId(RwFrame *frame, intptr id)
{
	g_ids[frame] = id;
}

intptr CVisibilityPlugins::GetFrameHierarchyId(RwFrame *frame)
{
	std::map<RwFrame*, intptr>::iterator it = g_ids.find(frame);
	return it == g_ids.end() ? 0 : it->second;
}

void CVisibilityPlugins::SetAtomicFlag(RpAtomic*, int) {}
void CVisibilityPlugins::SetAtomicRenderCallback(RpAtomic *, RpAtomicCallBackRender) {}
RpAtomic *CVisibilityPlugins::RenderSAWheelAtomicCB(RpAtomic *atomic) { return atomic; }

// Not reached with a populated clump in this test (no wheel dummies), but the
// symbol is referenced by the wheel-mesh search.
RwObject *GetFirstObject(RwFrame *) { return nil; }

CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[MODELINFOSIZE];

// ---- Link stubs -------------------------------------------------------
// CVehicleModelInfo's vtable keeps SetClump and its whole call tree alive
// even though this test never calls it, so the linker sees every symbol that
// tree mentions. None of them run here; they only have to resolve.

void re3_log(const char *, const char *, unsigned int, const char *, const char *, ...) {}
void re3_assert(const char *, const char *, unsigned int, const char *) { std::abort(); }
int myrand(void) { return 4; }

int16 CWeather::NewWeatherType = 0;
int16 CWeather::OldWeatherType = 0;

RpAtomic *CVisibilityPlugins::RenderWheelAtomicCB(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleHiDetailCB(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleHiDetailAlphaCB(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleHiDetailCB_BigVehicle(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleHiDetailAlphaCB_BigVehicle(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleHiDetailCB_Boat(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleHiDetailAlphaCB_Boat(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleLoDetailCB_Boat(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleLowDetailCB_BigVehicle(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleLowDetailAlphaCB_BigVehicle(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleReallyLowDetailCB(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleReallyLowDetailCB_BigVehicle(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderTrainHiDetailCB(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderTrainHiDetailAlphaCB(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleRotorAlphaCB(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleTailRotorAlphaCB(RpAtomic *a) { return a; }
int CVisibilityPlugins::GetAtomicId(RpAtomic *) { return 0; }
void CVisibilityPlugins::SetClumpModelInfo(RpClump *, CClumpModelInfo *) {}

bool IsClumpSkinned(RpClump *) { return false; }
RpHAnimHierarchy *GetAnimHierarchyFromClump(RpClump *) { return nil; }
RpHAnimAnimation *RpAnimBlendCreateAnimationForHierarchy(RpHAnimHierarchy *) { return nil; }

int32 CAnimManager::GetAnimationBlockIndex(const char *) { return -1; }
void CAnimManager::AddAnimBlockRef(int32) {}
void CAnimManager::RemoveAnimBlockRef(int32) {}

void CTxdStore::AddRef(int) {}
void CTxdStore::RemoveRef(int) {}

bool CCustomCarPlateMgr::GeneratePlateText(char *, uint32) { return true; }
RpMaterial *CCustomCarPlateMgr::SetupClump(RpClump *, const char *, uint8) { return nil; }

namespace CustomPipes {
rw::int32 CustomMatOffset = -1;
void AttachVehiclePipe(rw::Atomic *) {}
void AttachVehiclePipe(rw::Clump *) {}
void SmoothVehicleAtomicNormals(rw::Atomic *, float) {}
void SmoothVehicleClumpNormals(rw::Clump *, float) {}
}

CColModelPool *CPools::ms_pColModelPool = nullptr;
void CCollision::RemoveTrianglePlanes(CColModel *) {}

static RwFrame *
AddFrame(RwFrame *parent, const char *name, float x, float y, float z)
{
	RwFrame *f = RwFrameCreate();
	Check(f != nil, "frame create");
	RwMatrix *m = RwFrameGetMatrix(f);
	m->right.x = 1.0f; m->right.y = 0.0f; m->right.z = 0.0f;
	m->up.x = 0.0f;    m->up.y = 1.0f;    m->up.z = 0.0f;
	m->at.x = 0.0f;    m->at.y = 0.0f;    m->at.z = 1.0f;
	m->pos.x = x; m->pos.y = y; m->pos.z = z;
	SetFrameNodeName(f, name);
	RwFrameAddChild(parent, f);
	RwFrameUpdateObjects(f);
	return f;
}

static RpClump *
MakeClump(void)
{
	RwFrame *root = RwFrameCreate();
	Check(root != nil, "root frame");
	RpClump *clump = RpClumpCreate();
	Check(clump != nil, "clump");
	RpClumpSetFrame(clump, root);
	return clump;
}

// What the real streaming path does for a car: hand the clump to the model
// info and let SetClump's two heavy lifting steps run on it.
static void
LoadCar(CVehicleModelInfo &mi, RpClump *clump)
{
	mi.m_nVehicleType = VEHICLE_TYPE_AUTOMOBILE;
	mi.m_clump = clump;
	mi.SetFrameIds(CVehicleModelInfo::GetVehicleDesc(VEHICLE_TYPE_AUTOMOBILE));
	mi.PreprocessSACarHierarchy();
}

static bool
IsZero(const CVector &v)
{
	return v.x == 0.0f && v.y == 0.0f && v.z == 0.0f;
}

static bool
Near(const CVector &v, float x, float y, float z)
{
	return std::fabs(v.x - x) < 1e-4f && std::fabs(v.y - y) < 1e-4f &&
	       std::fabs(v.z - z) < 1e-4f;
}

// The four lamp anchors the light code reads; the count of active ones is the
// number of light sources DoLightEffect can register from this model.
static int
ActiveLightAnchors(const CVehicleModelInfo &mi)
{
	int n = 0;
	if(mi.m_vehicleStruct.IsDummyActive(DUMMY_LIGHT_FRONT_MAIN)) n++;
	if(mi.m_vehicleStruct.IsDummyActive(DUMMY_LIGHT_FRONT_SECONDARY)) n++;
	if(mi.m_vehicleStruct.IsDummyActive(DUMMY_LIGHT_REAR_MAIN)) n++;
	if(mi.m_vehicleStruct.IsDummyActive(DUMMY_LIGHT_REAR_SECONDARY)) n++;
	return n;
}

int main()
{
	rw::Engine::init();
	rw::EngineOpenParams openParams = {};
	Check(rw::Engine::open(&openParams), "engine open");
	Check(rw::Engine::start(), "engine start");

	// 1. A full SA car: both lamp pairs plus the second quads. Every slot must
	//    hold the model's own coordinates - nothing at the body centre, and a
	//    non-zero x on both pairs so the left lamp (mirrored as x -> -x) lands
	//    on the other side of the car instead of collapsing onto the right.
	{
		CVehicleModelInfo mi;
		RpClump *clump = MakeClump();
		RwFrame *root = RpClumpGetFrame(clump);
		AddFrame(root, "headlights",   0.65f,  1.90f, 0.45f);
		AddFrame(root, "taillights",   0.60f, -2.00f, 0.55f);
		AddFrame(root, "headlights2",  0.70f,  1.75f, 0.35f);
		AddFrame(root, "taillights2",  0.65f, -1.85f, 0.45f);
		LoadCar(mi, clump);

		Check(Near(mi.m_vehicleStruct.m_avDummyPos[DUMMY_LIGHT_FRONT_MAIN],
		           0.65f, 1.90f, 0.45f), "front main parsed at model position");
		Check(Near(mi.m_vehicleStruct.m_avDummyPos[DUMMY_LIGHT_REAR_MAIN],
		           0.60f, -2.00f, 0.55f), "rear main parsed at model position");
		Check(Near(mi.m_vehicleStruct.m_avDummyPos[DUMMY_LIGHT_FRONT_SECONDARY],
		           0.70f, 1.75f, 0.35f), "front second quad parsed (headlights2)");
		Check(Near(mi.m_vehicleStruct.m_avDummyPos[DUMMY_LIGHT_REAR_SECONDARY],
		           0.65f, -1.85f, 0.45f), "rear second quad parsed (taillights2)");

		Check(Near(mi.m_positions[CAR_POS_HEADLIGHTS], 0.65f, 1.90f, 0.45f),
		      "headlights also feeds the VC position slot");
		Check(Near(mi.m_positions[CAR_POS_TAILLIGHTS], 0.60f, -2.00f, 0.55f),
		      "taillights also feeds the VC position slot");

		const int lights[] = { DUMMY_LIGHT_FRONT_MAIN, DUMMY_LIGHT_REAR_MAIN,
		                       DUMMY_LIGHT_FRONT_SECONDARY, DUMMY_LIGHT_REAR_SECONDARY };
		for(int i = 0; i < 4; i++){
			const CVector &v = mi.m_vehicleStruct.m_avDummyPos[lights[i]];
			Check(!IsZero(v), "no lamp dummy may sit at the body centre (0,0,0)");
			Check(v.x != 0.0f, "lamp dummy off the centre line so the mirror gives a distinct left lamp");
		}
		Check(ActiveLightAnchors(mi) == 4,
		      "a full SA car registers four light anchors (2 front + 2 rear)");
		RpClumpDestroy(clump);
	}

	// 2. A single-quad car (no headlights2/taillights2 frames): the second
	//    pair must read zero - DoLightEffect's guard then draws nothing for
	//    it instead of a corona at the origin - while the main pair still
	//    parses. Two active anchors: exactly the front pair and the rear pair.
	{
		CVehicleModelInfo mi;
		RpClump *clump = MakeClump();
		RwFrame *root = RpClumpGetFrame(clump);
		AddFrame(root, "headlights", 0.62f, 1.85f, 0.50f);
		AddFrame(root, "taillights", 0.58f, -1.95f, 0.60f);
		LoadCar(mi, clump);

		Check(Near(mi.m_vehicleStruct.m_avDummyPos[DUMMY_LIGHT_FRONT_MAIN],
		           0.62f, 1.85f, 0.50f), "front main parsed");
		Check(Near(mi.m_vehicleStruct.m_avDummyPos[DUMMY_LIGHT_REAR_MAIN],
		           0.58f, -1.95f, 0.60f), "rear main parsed");
		Check(IsZero(mi.m_vehicleStruct.m_avDummyPos[DUMMY_LIGHT_FRONT_SECONDARY]),
		      "absent headlights2 stays zero (guard: no centre corona)");
		Check(IsZero(mi.m_vehicleStruct.m_avDummyPos[DUMMY_LIGHT_REAR_SECONDARY]),
		      "absent taillights2 stays zero (guard: no centre corona)");
		Check(ActiveLightAnchors(mi) == 2,
		      "a single-quad car registers exactly two light anchors");
		RpClumpDestroy(clump);
	}

	// 3. A converted model whose "headlights" frame was lost: the front anchor
	//    must read as inactive (zero) rather than as a position, which is what
	//    keeps DoLightEffect from drawing the phantom pair at local 0,0,0; the
	//    rear pair is unaffected.
	{
		CVehicleModelInfo mi;
		RpClump *clump = MakeClump();
		RwFrame *root = RpClumpGetFrame(clump);
		AddFrame(root, "taillights", 0.60f, -2.00f, 0.55f);
		LoadCar(mi, clump);

		Check(IsZero(mi.m_vehicleStruct.m_avDummyPos[DUMMY_LIGHT_FRONT_MAIN]),
		      "missing headlights frame leaves the front anchor zero/inactive");
		Check(Near(mi.m_vehicleStruct.m_avDummyPos[DUMMY_LIGHT_REAR_MAIN],
		           0.60f, -2.00f, 0.55f), "rear pair still parses");
		Check(ActiveLightAnchors(mi) == 1,
		      "only the real rear lamp registers; no front source at the centre");
		RpClumpDestroy(clump);
	}

	rw::Engine::stop();
	rw::Engine::close();
	rw::Engine::term();

	std::printf("VehicleLightDummyTests: ALL PASSED\n");
	return 0;
}
