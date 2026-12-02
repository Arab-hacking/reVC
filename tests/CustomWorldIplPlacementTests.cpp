// End-to-end tests linking real CCustomWorld + CFileLoader + CMatrix/CPlaceable
// to verify:
// 1. 23-char model names (MAX_MODEL_NAME == 24) on desktop & Android.
// 2. SA (10/11-col), VC (13-col), GTA3 (12-col), and binary bnry IPL loading.
// 3. SA interior flag bits (>127) accepted and masked cleanly into int8 m_area
//    while preserving full interior values in PlacementKey deduplication.
// 4. Direct quaternion-to-matrix placement in CFileLoader::LoadObjectInstance
//    (including w < 0, tilted buildings, and 180-degree flips where w == 0).
// 5. LinkLods order-independent 1-tier & 2-tier distance clamping (<= 300m),
//    m_drawLast reset, shared CColModel propagation, and selfFarProxy pruning.
// 6. CFileLoader::LoadScene handling UTF-8 BOM, #/;/// comments, and SA/VC/GTA3 rows.

#include "common.h"

#include <cassert>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "General.h"
#include "CustomModels.h"
#include "CustomWorld.h"
#include "FileLoader.h"
#include "FileMgr.h"
#include "ModelInfo.h"
#include "SimpleModelInfo.h"
#include "TimeModelInfo.h"
#include "PedModelInfo.h"
#include "VehicleModelInfo.h"
#include "WeaponModelInfo.h"
#include "TempColModels.h"
#include "ColStore.h"
#include "ColModel.h"
#include "Building.h"
#include "Treadable.h"
#include "DummyObject.h"
#include "PathFind.h"
#include "Pools.h"
#include "Streaming.h"
#include "TxdStore.h"
#include "World.h"
#include "Zones.h"
#include "Game.h"
#include "WaterLevel.h"
#include "MemoryHeap.h"
#include "AnimManager.h"
#include "CarCtrl.h"
#include "CarGen.h"
#include "Population.h"
#include "PedVoice.h"
#include "cHandlingDataMgr.h"
#include "Coronas.h"
#include "Shadows.h"
#include "VisibilityPlugins.h"
#include "Collision.h"
#include "ObjectData.h"

// Minimal global/platform stubs required by FileLoader.cpp + CustomWorld.cpp
char gString[256];
bool CGame::bDemoMode;
bool CGame::nastyGame = true;
bool CGame::frenchGame;
bool CGame::germanGame;
bool CGame::noProstitutes;
bool CGame::playingIntro;
eLevelName CGame::currLevel = LEVEL_GENERIC;
int32 CGame::currArea = 0;

void LoadingScreen(const char *, const char *, const char *) {}
void re3_assert(const char *expr, const char *file, unsigned int line, const char *func) {
	std::fprintf(stderr, "re3_assert: %s (%s:%u %s)\n", expr, file, line, func);
	std::abort();
}
void re3_debug(const char *, ...) {}
void re3_log(const char *, const char *, unsigned int, const char *, const char *, ...) {}
void DebugLogPrintf(const char *, ...) {}
void *RwMalloc(size_t sz) { return std::malloc(sz); }
void RwFree(void *p) { std::free(p); }

// Real RwMatrix operations backed by heap structs for FileLoader.cpp
static rw::Matrix *AllocMat() {
	rw::Matrix *m = (rw::Matrix *)std::calloc(1, sizeof(rw::Matrix));
	m->setIdentity();
	return m;
}
RwMatrix *RwMatrixCreate(void) { return AllocMat(); }
RwBool RwMatrixDestroy(RwMatrix *m) { std::free(m); return TRUE; }
void RwMatrixSetIdentity(RwMatrix *m) { m->setIdentity(); }
RwMatrix *RwMatrixUpdate(RwMatrix *m) { m->update(); return m; }
RwMatrix *RwMatrixRotate(RwMatrix *m, const RwV3d *axis, RwReal angle, RwOpCombineType op) {
	m->rotate(axis, angle, (rw::CombineOp)op);
	return m;
}
RwMatrix *RwMatrixTranslate(RwMatrix *m, const RwV3d *trans, RwOpCombineType op) {
	m->translate(trans, (rw::CombineOp)op);
	return m;
}
RwMatrix *RwMatrixTransform(RwMatrix *m, const RwMatrix *t, RwOpCombineType op) {
	m->transform(t, (rw::CombineOp)op);
	return m;
}
RwMatrix *RwMatrixInvert(RwMatrix *out, const RwMatrix *in) {
	rw::Matrix::invert(out, in);
	return out;
}
RwV3d *RwV3dTransformPoints(RwV3d *out, const RwV3d *in, RwInt32 n, const RwMatrix *m) {
	rw::V3d::transformPoints(out, in, n, m);
	return out;
}
RwV3d *RwMatrixGetRight(RwMatrix *m) { return &m->right; }
RwV3d *RwMatrixGetUp(RwMatrix *m) { return &m->up; }
RwV3d *RwMatrixGetAt(RwMatrix *m) { return &m->at; }
RwV3d *RwMatrixGetPos(RwMatrix *m) { return &m->pos; }

// Stubs for unrelated FileLoader/CustomWorld paths
RwTexDictionary *RwTexDictionaryCreate(void) { return nil; }
RwTexDictionary *RwTexDictionaryGtaStreamRead(RwStream *) { return nil; }
RwBool RwTexDictionaryDestroy(RwTexDictionary *) { return TRUE; }
const RwTexDictionary *RwTexDictionaryForAllTextures(const RwTexDictionary *d, RwTextureCallBack, void *) { return d; }
RwTexture *RwTexDictionaryAddTexture(RwTexDictionary *, RwTexture *t) { return t; }
RwTexture *RwTexDictionaryRemoveTexture(RwTexture *t) { return t; }
RwStream *RwStreamOpen(RwStreamType, RwStreamAccessType, const void *) { return nil; }
RwBool RwStreamClose(RwStream *, void *) { return TRUE; }
RwBool RwStreamFindChunk(RwStream *, RwUInt32, RwUInt32 *, RwUInt32 *) { return FALSE; }
RpAtomic *RpAtomicStreamRead(RwStream *) { return nil; }
RpClump *RpClumpStreamRead(RwStream *) { return nil; }
RpClump *RpClumpForAllAtomics(RpClump *c, RpAtomicCallBack, void *) { return c; }
RwFrame *RpClumpGetFrame(const RpClump *) { return nil; }
RpAtomic *RpAtomicSetFrame(RpAtomic *a, RwFrame *) { return a; }
RwFrame *RwFrameForAllChildren(RwFrame *f, RwFrameCallBack, void *) { return f; }
char *GetFrameNodeName(RwFrame *) { return (char *)""; }
void SetFrameNodeName(RwFrame *, const char *) {}

// CFileMgr minimal stdio file reader for CFileLoader::LoadScene
static std::map<int, FILE *> gOpenFiles;
static int gNextFd = 10;
int CFileMgr::OpenFile(const char *path, const char *mode) {
	FILE *f = std::fopen(path, mode);
	if (!f) return -1;
	int fd = gNextFd++;
	gOpenFiles[fd] = f;
	return fd;
}
int CFileMgr::CloseFile(int fd) {
	auto it = gOpenFiles.find(fd);
	if (it == gOpenFiles.end()) return 0;
	int rc = std::fclose(it->second);
	gOpenFiles.erase(it);
	return rc;
}
bool CFileMgr::ReadLine(int fd, char *buf, int maxLen) {
	auto it = gOpenFiles.find(fd);
	if (it == gOpenFiles.end()) return false;
	return std::fgets(buf, maxLen, it->second) != nullptr;
}

// World / Entity / ModelInfo capture
struct PlacedRecord {
	int modelIndex;
	int area;
	int level;
	bool isBigBuilding;
	bool usesCollision;
	CMatrix matrix;
};
static std::vector<PlacedRecord> gPlaced;

static CBuildingPool gBuildingPool(1024, "Buildings", 256);
static CCPtrNodePool gPtrNodePool(16384, "PtrNodes", 4096);
CBuildingPool *CPools::ms_pBuildingPool = &gBuildingPool;
CCPtrNodePool *CPools::ms_pPtrNodePool = &gPtrNodePool;

void *CBuilding::operator new(size_t sz) throw() { return ::operator new(sz); }
void CBuilding::operator delete(void *p, size_t) throw() { ::operator delete(p); }
void *CTreadable::operator new(size_t sz) throw() { return ::operator new(sz); }
void CTreadable::operator delete(void *p, size_t) throw() { ::operator delete(p); }
void *CDummy::operator new(size_t sz) throw() { return ::operator new(sz); }
void CDummy::operator delete(void *p, size_t) throw() { ::operator delete(p); }
void CEntryInfoNode::operator delete(void *p, size_t) { ::operator delete(p); }

void CEntity::UpdateRwFrame(void) {}
void CEntity::UpdateRpHAnim(void) {}
void CEntity::DeleteRwObject(void) {}
CEntity::CEntity(void) {
	std::memset(this, 0, sizeof(*this));
	m_type = ENTITY_TYPE_NOTHING;
	m_status = STATUS_ABANDONED;
	m_rwObject = nil;
	m_modelIndex = -1;
	m_level = LEVEL_GENERIC;
	m_area = 0;
}
CEntity::~CEntity(void) {}
CRect CEntity::GetBoundRect(void) { return CRect(0, 0, 0, 0); }
void CEntity::PreRender(void) {}
void CEntity::Render(void) {}
bool CEntity::SetupLighting(void) { return false; }
void CEntity::RemoveLighting(bool) {}
void CEntity::Add(void) {}
void CEntity::Remove(void) {}
void CEntity::SetModelIndex(uint32 id) { m_modelIndex = (int16)id; }
void CEntity::SetModelIndexNoCreate(uint32 id) { m_modelIndex = (int16)id; }
void CEntity::CreateRwObject(void) {}
void CEntity::AttachToRwObject(RwObject *) {}
void CEntity::DetachFromRwObject(void) {}
void CEntity::SetupBigBuilding(void) { bIsBIGBuilding = true; }
void CEntity::ModifyMatrixForTreeInWind(void) {}
void CEntity::ModifyMatrixForBannerInWind(void) {}
void CEntity::RegisterReference(CEntity **) {}
void CEntity::CleanUpOldReference(CEntity **) {}
void CEntity::ResolveReferences(void) {}
void CEntity::PruneReferences(void) {}
void CEntity::SetRwObjectAlpha(int32) {}

void CDummy::Add(void) {}
void CDummy::Remove(void) {}

void CWorld::Add(CEntity *ent) {
	PlacedRecord rec;
	rec.modelIndex = ent->GetModelIndex();
	rec.area = ent->m_area;
	rec.level = ent->m_level;
	rec.isBigBuilding = ent->bIsBIGBuilding;
	rec.usesCollision = ent->bUsesCollision;
	rec.matrix = ent->GetMatrix();
	gPlaced.push_back(rec);
}
void CWorld::Remove(CEntity *) {}

CPathFind ThePaths;
static CPathInfoForObject gPathTileCars[PATHNODESIZE * 12];
static CPathInfoForObject gPathTilePeds[PATHNODESIZE * 12];
CPathInfoForObject *InfoForTileCars = gPathTileCars;
CPathInfoForObject *InfoForTilePeds = gPathTilePeds;
void CPathFind::RegisterMapObject(CTreadable *) {}
eLevelName CTheZones::GetLevelFromPosition(CVector const *) { return LEVEL_GENERIC; }
static CRect gColStoreBBox[NUM_LEVELS];
CRect &CColStore::GetBoundingBox(int32 level) { return gColStoreBBox[level]; }
CColModel CTempColModels::ms_colModelBBox;
CColModel CTempColModels::ms_colModelPed1;
CColModel CTempColModels::ms_colModelWeapon;
void CCollision::RemoveTrianglePlanes(CColModel *) {}
bool CStreaming::IsObjectInCdImage(int32) { return true; }
CStreamingInfo CStreaming::ms_aInfoForModel[NUMSTREAMINFO];
void CStreaming::RequestModel(int32, int32) {}

// ModelInfo stores & minimal methods
CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[MODELINFOSIZE];
extern "C" {
__attribute__((used)) alignas(16) unsigned char gSimpleStore[sizeof(CModelInfoStore<CSimpleModelInfo, SIMPLEMODELSIZE>)] __asm__("_ZN10CModelInfo19ms_simpleModelStoreE");
__attribute__((used)) alignas(16) unsigned char gTimeStore[sizeof(CModelInfoStore<CTimeModelInfo, TIMEMODELSIZE>)] __asm__("_ZN10CModelInfo17ms_timeModelStoreE");
__attribute__((used)) alignas(16) unsigned char gPedStore[sizeof(CModelInfoStore<CPedModelInfo, PEDMODELSIZE>)] __asm__("_ZN10CModelInfo16ms_pedModelStoreE");
__attribute__((used)) alignas(16) unsigned char gVehStore[sizeof(CModelInfoStore<CVehicleModelInfo, VEHICLEMODELSIZE>)] __asm__("_ZN10CModelInfo20ms_vehicleModelStoreE");
__attribute__((used)) alignas(16) unsigned char gWeapStore[sizeof(CModelInfoStore<CWeaponModelInfo, WEAPONMODELSIZE>)] __asm__("_ZN10CModelInfo19ms_weaponModelStoreE");
__attribute__((used)) alignas(cHandlingDataMgr) unsigned char gHandlingStorage[sizeof(cHandlingDataMgr)] __asm__("mod_HandlingManager");
}
int32 CPedModelInfo::ms_lastPedSlot = 0;

CBaseModelInfo::CBaseModelInfo(ModelInfoType type) {
	std::memset(this, 0, sizeof(*this));
	m_type = type;
	m_2dEffectsID = -1;
	m_objectId = -1;
	m_txdSlot = -1;
	m_nVehicleMod = VEHICLE_MOD_NONE;
}
void CBaseModelInfo::Shutdown(void) { DeleteCollisionModel(); DeleteRwObject(); }
void CBaseModelInfo::DeleteCollisionModel(void) {
	if (m_colModel && m_bOwnsColModel) { delete m_colModel; m_colModel = nil; }
}
void CBaseModelInfo::AddRef(void) { m_refCount++; }
void CBaseModelInfo::RemoveRef(void) { m_refCount--; }
void CBaseModelInfo::AddTexDictionaryRef(void) {}
void CBaseModelInfo::RemoveTexDictionaryRef(void) {}
void CBaseModelInfo::SetTexDictionary(const char *txd) { m_txdSlot = CTxdStore::AddTxdSlot(txd); }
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
float CSimpleModelInfo::GetLargestLodDistance(void) {
	return std::max(m_lodDistances[0], std::max(m_lodDistances[1], m_lodDistances[2]));
}

static CSimpleModelInfo gSimplePool[512];
static int gNextSimple = 0;
static CTimeModelInfo gTimePool[64];
static int gNextTime = 0;

CSimpleModelInfo *CModelInfo::AddSimpleModel(int id) {
	CSimpleModelInfo *mi = &gSimplePool[gNextSimple++];
	mi->Init();
	ms_modelInfoPtrs[id] = mi;
	return mi;
}
CTimeModelInfo *CModelInfo::AddTimeModel(int id) {
	CTimeModelInfo *mi = &gTimePool[gNextTime++];
	mi->Init();
	ms_modelInfoPtrs[id] = mi;
	return mi;
}
CPedModelInfo *CModelInfo::AddPedModel(int) { return nil; }
CVehicleModelInfo *CModelInfo::AddVehicleModel(int) { return nil; }
CWeaponModelInfo *CModelInfo::AddWeaponModel(int) { return nil; }
CBaseModelInfo *CModelInfo::GetModelInfo(const char *name, int *idx) {
	for (int i = 0; i < MODELINFOSIZE; i++) {
		if (ms_modelInfoPtrs[i] &&
		    !CGeneral::faststrcmp(ms_modelInfoPtrs[i]->GetModelName(), name)) {
			if (idx) *idx = i;
			return ms_modelInfoPtrs[i];
		}
	}
	return nil;
}
CBaseModelInfo *CModelInfo::GetModelInfoFromHashKey(uint32, int32 *) { return nil; }

void CModelInfo::ShutDown(void) {
	std::memset(ms_modelInfoPtrs, 0, sizeof(ms_modelInfoPtrs));
	gNextSimple = 0;
	gNextTime = 0;
}

static std::vector<std::string> gTxds;
int32 CTxdStore::FindTxdSlot(const char *n) {
	for (size_t i = 0; i < gTxds.size(); i++)
		if (gTxds[i] == n) return (int32)i;
	return -1;
}
int32 CTxdStore::AddTxdSlot(const char *n) {
	int s = FindTxdSlot(n);
	if (s >= 0) return s;
	gTxds.push_back(n ? n : "");
	return (int32)gTxds.size() - 1;
}
void CTxdStore::SetTxdParent(int32, int32) {}
int32 CTxdStore::GetParentTxdSlot(int32) { return -1; }
bool CTxdStore::HasFreeCustomSlot(void) { return true; }
bool CTxdStore::HasFreeSlot(void) { return true; }

CColModel::CColModel(void) { std::memset(this, 0, sizeof(*this)); }
CColModel::~CColModel(void) {}
void *CColModel::operator new(size_t sz) throw() { return ::operator new(sz); }
void CColModel::operator delete(void *p, size_t) throw() { ::operator delete(p); }

// Remaining unrelated FileLoader/CustomWorld stubs
int32 cHandlingDataMgr::GetHandlingId(const char *) { return 0; }
tHandlingData *cHandlingDataMgr::GetVehiclePointer(uint32) { return nil; }
void CCarCtrl::AddToCarArray(int32, int32) {}
int32 CTheCarGenerators::CreateCarGenerator(CVector, float, int32, int16, int16, uint8, uint8, uint8, uint16, uint16, uint8, bool) { return -1; }
CCarGenerator gDummyCarGen;
CCarGenerator *CTheCarGenerators::Get(uint16) { return &gDummyCarGen; }
void CCarGenerator::SwitchOn(void) {}
CAnimBlendAssocGroup *CAnimManager::ms_aAnimAssocGroups = nil;
const char *CAnimManager::GetAnimGroupName(AssocGroupId) { return "man"; }
int32 CAnimManager::GetAnimationBlockIndex(const char *) { return -1; }
CAnimBlendStaticAssociation *CAnimManager::GetAnimAssociation(AssocGroupId, const char *) { return nil; }
ePedStats CPedStats::GetPedStatType(const char *) { return (ePedStats)0; }
ePedType CPedType::FindPedType(const char *) { return PEDTYPE_CIVMALE; }
eAudioPedType CPedVoice::GetAudioPedType(const char *) { return PED_TYPE_UNK; }
int16 CPedVoice::GetVoice(const char *, eAudioPedType) { return VOICE_UNK; }
ePedRace CPopulation::FindPedRaceFromName(const char *) { return (ePedRace)0; }
void CClumpModelInfo::SetAnimFile(const char *) {}
void CClumpModelInfo::SetFrameIds(RwObjectNameIdAssocation *) {}
void CClumpModelInfo::DeleteRwObject(void) {}
RwObject *CClumpModelInfo::CreateInstance(void) { return nil; }
RwObject *CClumpModelInfo::CreateInstance(RwMatrix *) { return nil; }
void CClumpModelInfo::SetClump(RpClump *) {}
RpAtomic *CClumpModelInfo::SetAtomicRendererCB(RpAtomic *a, void *) { return a; }
void CClumpModelInfo::ConvertAnimFileIndex(void) {}
int32 CVehicleModelInfo::GetMaximumNumberOfPassengersFromNumberOfDoors(int) { return 4; }
namespace SAStaticModel {
float EffectiveStaticDrawDistance(const char *, float d, bool) { return d; }
}

// CustomModels virtual archive feed for this test
static std::string gIdeText;
static std::vector<std::pair<std::string, std::vector<unsigned char>>> gIplFiles;
static bool gReplacesMap = true;
void CCustomModels::ForEachWorldFile(bool ide, WorldFileCallback cb, void *ctx) {
	if (!cb) return;
	if (ide) {
		cb("data/maps/test.ide", (const unsigned char *)gIdeText.data(), gIdeText.size(), ctx);
	} else {
		for (size_t i = 0; i < gIplFiles.size(); i++)
			cb(gIplFiles[i].first.c_str(), gIplFiles[i].second.data(), gIplFiles[i].second.size(), ctx);
	}
}
void CCustomModels::ForEachBrCollision(CollisionCallback, void *) {}
void CCustomModels::ForEachGameCollision(CollisionCallback, void *, CollisionFilter) {}
bool CCustomModels::HasWorldFiles(void) { return !gIdeText.empty(); }
bool CCustomModels::HasModelFile(const char *) { return true; }
bool CCustomModels::HasImageTxd(const char *) { return true; }
bool CCustomModels::HasNativeImgDff(const char *) { return false; }
bool CCustomModels::HasNativeImgTxd(const char *) { return false; }
int CCustomModels::PairedImageTxd(const char *) { return -1; }
bool CCustomModels::ReadDataFile(const char *, std::vector<uint8> &, bool *) { return false; }
bool CCustomModels::ReplacesNativeWorldMap(void) { return gReplacesMap; }
void CCustomModels::SetSourceModelResolver(int (*)(int)) {}
void CCustomModels::SetWeaponSourceModelResolver(int (*)(int)) {}
bool CCustomModels::CanServe(int32) { return false; }
bool CCustomModels::IsAutoMountedImage(int) { return false; }
bool CCustomModels::GetCurrentModelHasDeclaredTextures(bool &out) { out = true; return false; }

static bool Near(float a, float b, float tol = 0.0005f) { return std::fabs(a - b) < tol; }

static void AssertMatrixMatchesScaledSaQuat(const CMatrix &mat, const float q[4],
                                             float sx, float sy, float sz) {
	assert(Near(mat.GetRight().Magnitude(), std::fabs(sx)));
	assert(Near(mat.GetForward().Magnitude(), std::fabs(sy)));
	assert(Near(mat.GetUp().Magnitude(), std::fabs(sz)));
	double norm = std::sqrt((double)q[0]*q[0] + (double)q[1]*q[1] + (double)q[2]*q[2] + (double)q[3]*q[3]);
	const rw::Quat conj = rw::makeQuat((float)(q[3] / norm), -(float)(q[0] / norm),
	                                   -(float)(q[1] / norm), -(float)(q[2] / norm));
	rw::Matrix expected;
	expected.rotate(conj, rw::COMBINEREPLACE);
	assert(Near(mat.GetRight().x / sx, expected.right.x));
	assert(Near(mat.GetRight().y / sx, expected.right.y));
	assert(Near(mat.GetRight().z / sx, expected.right.z));
	assert(Near(mat.GetForward().x / sy, expected.up.x));
	assert(Near(mat.GetForward().y / sy, expected.up.y));
	assert(Near(mat.GetForward().z / sy, expected.up.z));
	assert(Near(mat.GetUp().x / sz, expected.at.x));
	assert(Near(mat.GetUp().y / sz, expected.at.y));
	assert(Near(mat.GetUp().z / sz, expected.at.z));
}

static void AssertMatrixMatchesSaQuat(const CMatrix &mat, const float q[4]) {
	AssertMatrixMatchesScaledSaQuat(mat, q, 1.0f, 1.0f, 1.0f);
}

int main() {
	// Ensure MAX_MODEL_NAME == 24 on both desktop (CUSTOM_MODELS) and Android
	assert(MAX_MODEL_NAME == 24);

	CTempColModels::ms_colModelBBox.boundingBox.min = CVector(-1.0f, -1.0f, -1.0f);
	CTempColModels::ms_colModelBBox.boundingBox.max = CVector(1.0f, 1.0f, 1.0f);
	CTempColModels::ms_colModelBBox.numBoxes = 1;

	gIdeText =
		"objs\n"
		"5001, very_long_model_name_23, txd_a, 450, 0\n"
		"5002, lod1_reverse_order, txd_a, 320, 0\n"
		"5003, lod2_reverse_order, txd_a, 900, 0\n"
		"5004, tilted_br_prop, txd_a, 200, 32\n"
		"end\n"
		"tobj\n"
		"5005, night_lit_sign, txd_a, 180, 0, 19, 6\n"
		"end\n";
	CCustomWorld::LoadIde();

	// Give 5001 a dedicated non-bbox collision model so LinkLods col sharing is observable
	int nearSlot = -1, lod1Slot = -1, lod2Slot = -1, propSlot = -1, nightSlot = -1;
	assert(CModelInfo::GetModelInfo("very_long_model_name_23", &nearSlot) != nil);
	assert(CModelInfo::GetModelInfo("lod1_reverse_order", &lod1Slot) != nil);
	assert(CModelInfo::GetModelInfo("lod2_reverse_order", &lod2Slot) != nil);
	assert(CModelInfo::GetModelInfo("tilted_br_prop", &propSlot) != nil);
	assert(CModelInfo::GetModelInfo("night_lit_sign", &nightSlot) != nil);
	assert(std::strcmp(CModelInfo::GetModelInfo(nearSlot)->GetModelName(), "very_long_model_name_23") == 0);
	assert(((CSimpleModelInfo *)CModelInfo::GetModelInfo(propSlot))->m_ignoreLight == 0);
	assert(((CSimpleModelInfo *)CModelInfo::GetModelInfo(nightSlot))->m_ignoreLight == 1);

	CColModel *realNearCol = new CColModel();
	realNearCol->boundingBox.min = CVector(-12.0f, -12.0f, -5.0f);
	realNearCol->boundingBox.max = CVector(12.0f, 12.0f, 20.0f);
	realNearCol->numBoxes = 1;
	CModelInfo::GetModelInfo(nearSlot)->SetColModel(realNearCol, true);
	((CSimpleModelInfo *)CModelInfo::GetModelInfo(lod1Slot))->m_drawLast = true;

	// Text IPL with:
	// - line 0: lod1 -> lod2 (APPEARS BEFORE near -> lod1!)
	// - line 1: lod2 (tail)
	// - line 2: near (23-char name, interior=256 flag bit, dist=450) -> lod1 (index 0)
	// - line 3: same 23-char near at same coords with interior=0 (must NOT deduplicate against 256!)
	// - line 4: VC 13-col record (tilted_br_prop)
	// - line 5: GTA3 12-col record (tilted_br_prop)
	// - line 6: tilted SA record with w < 0
	const std::string textIpl =
		"inst\n"
		"5002, lod1_reverse_order, 0, 50.0, 60.0, 10.0, 0.0, 0.0, 0.0, 1.0, 1\n"
		"5003, lod2_reverse_order, 0, 50.0, 60.0, 10.0, 0.0, 0.0, 0.0, 1.0, -1\n"
		"5001, very_long_model_name_23, 256, 50.0, 60.0, 10.0, 0.0, 0.0, 1.0, 0.0, 0\n"
		"5001, very_long_model_name_23, 0, 50.0, 60.0, 10.0, 0.0, 0.0, 1.0, 0.0, 0\n"
		"5004, tilted_br_prop, 257, 100.0, 200.0, 15.0, 1.0, 1.0, 1.0, 0.0, 0.0, 0.70710678, 0.70710678\n"
		"5004, tilted_br_prop, 110.0, 220.0, 25.0, 1.0, 1.0, 1.0, 0.0, 0.0, -0.70710678, 0.70710678\n"
		"5004, tilted_br_prop, 0, 1.215883, 57.610687, 254.685196, 0.502064, -0.497927, 0.502064, -0.497927, -1\n"
		"end\n";

	// Binary bnry IPL referencing source ID 5004 (empty inst.name) at a distinct position
	std::vector<unsigned char> bnry(76 + 40, 0);
	std::memcpy(bnry.data(), "bnry", 4);
	uint32_t numInst = 1, instOff = 76;
	std::memcpy(bnry.data() + 4, &numInst, 4);
	std::memcpy(bnry.data() + 28, &instOff, 4);
	float bx = 333.0f, by = -444.0f, bz = 12.5f;
	float bq[4] = { 0.502064f, -0.497927f, 0.502064f, -0.497927f };
	int32_t bid = 5004, barea = 258, blod = -1;
	std::memcpy(bnry.data() + 76 + 0, &bx, 4);
	std::memcpy(bnry.data() + 76 + 4, &by, 4);
	std::memcpy(bnry.data() + 76 + 8, &bz, 4);
	std::memcpy(bnry.data() + 76 + 12, bq, 16);
	std::memcpy(bnry.data() + 76 + 28, &bid, 4);
	std::memcpy(bnry.data() + 76 + 32, &barea, 4);
	std::memcpy(bnry.data() + 76 + 36, &blod, 4);

	gIplFiles.clear();
	gIplFiles.push_back(std::make_pair(std::string("data/maps/text.ipl"),
		std::vector<unsigned char>(textIpl.begin(), textIpl.end())));
	gIplFiles.push_back(std::make_pair(std::string("data/maps/bin_stream0.ipl"), bnry));

	gPlaced.clear();
	CCustomWorld::LoadIpl();

	// 7 text records + 1 bnry record = 8 entities (with nearSlot NOT doubled by selfFarProxy)
	assert(gPlaced.size() == 8);

	CSimpleModelInfo *nearMi = (CSimpleModelInfo *)CModelInfo::GetModelInfo(nearSlot);
	CSimpleModelInfo *lod1Mi = (CSimpleModelInfo *)CModelInfo::GetModelInfo(lod1Slot);
	CSimpleModelInfo *lod2Mi = (CSimpleModelInfo *)CModelInfo::GetModelInfo(lod2Slot);
	assert(lod1Mi->m_isBigBuilding == 1);
	assert(lod1Mi->m_drawLast == 0);
	assert(lod1Mi->GetRelatedModel() == nearMi);
	assert(Near(lod1Mi->m_lodDistances[2], 300.0f));
	assert(lod1Mi->m_lodDistances[0] >= 350.0f);
	assert(lod1Mi->GetColModel() == realNearCol && !lod1Mi->DoesOwnColModel());
	assert(lod2Mi->m_isBigBuilding == 1);
	assert(lod2Mi->GetRelatedModel() == lod1Mi);
	assert(Near(lod2Mi->m_lodDistances[2], lod1Mi->m_lodDistances[0]));

	// Verify 180-deg flip (record 2, w == 0) & interior masks
	assert(gPlaced[2].modelIndex == nearSlot && gPlaced[2].area == 0); // 256 & 0xFF == 0
	assert(gPlaced[3].modelIndex == nearSlot && gPlaced[3].area == 0);
	float flipQ[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
	AssertMatrixMatchesSaQuat(gPlaced[2].matrix, flipQ);

	// Verify VC 13-col (area 257 & 0xFF == 1) & GTA3 12-col (area 0)
	assert(gPlaced[4].modelIndex == propSlot && gPlaced[4].area == 1);
	float q90[4] = { 0.0f, 0.0f, 0.70710678f, 0.70710678f };
	AssertMatrixMatchesSaQuat(gPlaced[4].matrix, q90);
	assert(gPlaced[5].modelIndex == propSlot && gPlaced[5].area == 0);
	float qn90[4] = { 0.0f, 0.0f, -0.70710678f, 0.70710678f };
	AssertMatrixMatchesSaQuat(gPlaced[5].matrix, qn90);

	// Verify tilted w < 0 SA record AND bnry binary record both match SA conjugated quat
	assert(gPlaced[6].modelIndex == propSlot);
	AssertMatrixMatchesSaQuat(gPlaced[6].matrix, bq);
	assert(gPlaced[7].modelIndex == propSlot && gPlaced[7].area == 2); // 258 & 0xFF == 2
	assert(Near(gPlaced[7].matrix.GetPosition().x, 333.0f) &&
	       Near(gPlaced[7].matrix.GetPosition().y, -444.0f) &&
	       Near(gPlaced[7].matrix.GetPosition().z, 12.5f));
	AssertMatrixMatchesSaQuat(gPlaced[7].matrix, bq);

	// Verify CFileLoader::LoadScene directly with BOM + comments + VC/GTA3/SA lines
	const char *tmpIplPath = "/tmp/revc_loadscene_test.ipl";
	FILE *f = std::fopen(tmpIplPath, "wb");
	assert(f != nullptr);
	const char *sceneBody =
		"\xef\xbb\xbf# header comment\n"
		"; semicolon comment\n"
		"inst // inline comment\n"
		"5004, tilted_br_prop, 1, 10, 20, 30, 1, 1, 1, 0, 0, 0.70710678, 0.70710678 ; vc\n"
		"5004, tilted_br_prop, 11, 21, 31, 1, 1, 1, 0, 0, -0.70710678, 0.70710678 # gta3\n"
		"5004, tilted_br_prop, 259, 12, 22, 32, 0.502064, -0.497927, 0.502064, -0.497927, -1 // sa\n"
		"end\n";
	std::fwrite(sceneBody, 1, std::strlen(sceneBody), f);
	std::fclose(f);

	// Register direct slot 5004 in CModelInfo for CFileLoader::LoadScene test
	CSimpleModelInfo *directProp = CModelInfo::AddSimpleModel(5004);
	directProp->SetModelName("tilted_br_prop");
	directProp->SetColModel(realNearCol, false);
	float dist5004[3] = { 200.0f, 0.0f, 0.0f };
	directProp->SetLodDistances(dist5004);
	gPlaced.clear();
	CFileLoader::LoadScene(tmpIplPath);
	std::remove(tmpIplPath);
	assert(gPlaced.size() == 3);
	assert(gPlaced[0].area == 1 && Near(gPlaced[0].matrix.GetPosition().x, 10.0f));
	AssertMatrixMatchesSaQuat(gPlaced[0].matrix, q90);
	assert(gPlaced[1].area == 0 && Near(gPlaced[1].matrix.GetPosition().y, 21.0f));
	AssertMatrixMatchesSaQuat(gPlaced[1].matrix, qn90);
	assert(gPlaced[2].area == 3 && Near(gPlaced[2].matrix.GetPosition().z, 32.0f));
	AssertMatrixMatchesSaQuat(gPlaced[2].matrix, bq);

	// Verify non-uniform scale (sx, sy, sz) in BOTH CFileLoader::LoadObjectInstance and
	// CCustomWorld::LoadIpl (VC 13-col & GTA3 12-col with integer x), plus PlacementKey
	// scale distinction and scale-safe CMatrix::Invert / MultiplyInverse.
	const char *scaledScenePath = "/tmp/revc_scaled_scene_test.ipl";
	FILE *sf = std::fopen(scaledScenePath, "wb");
	assert(sf != nullptr);
	const char *scaledBody =
		"inst\n"
		"5004, tilted_br_prop, 2, 10, 20, 30, 2.0, 0.5, 3.0, 0, 0, 0.70710678, 0.70710678\n"
		"5004, tilted_br_prop, 11, 21, 31, 0.75, 1.5, 2.5, 0, 0, -0.70710678, 0.70710678\n"
		"end\n";
	std::fwrite(scaledBody, 1, std::strlen(scaledBody), sf);
	std::fclose(sf);
	gPlaced.clear();
	CFileLoader::LoadScene(scaledScenePath);
	std::remove(scaledScenePath);
	assert(gPlaced.size() == 2);
	assert(gPlaced[0].area == 2 && Near(gPlaced[0].matrix.GetPosition().x, 10.0f));
	AssertMatrixMatchesScaledSaQuat(gPlaced[0].matrix, q90, 2.0f, 0.5f, 3.0f);
	assert(gPlaced[1].area == 0 && Near(gPlaced[1].matrix.GetPosition().x, 11.0f));
	AssertMatrixMatchesScaledSaQuat(gPlaced[1].matrix, qn90, 0.75f, 1.5f, 2.5f);

	// Check scale-safe Invert (out-of-place & self-aliased) and MultiplyInverse
	const CMatrix &smat = gPlaced[0].matrix;
	CMatrix invOut = Invert(smat);
	CMatrix invSelf(smat);
	invSelf = Invert(invSelf);
	const CVector localPt(1.5f, -2.25f, 0.75f);
	const CVector worldPt = smat * localPt;
	const CVector backOut = invOut * worldPt;
	const CVector backSelf = invSelf * worldPt;
	const CVector backMulInv = MultiplyInverse(smat, worldPt);
	assert(Near(backOut.x, localPt.x) && Near(backOut.y, localPt.y) && Near(backOut.z, localPt.z));
	assert(Near(backSelf.x, localPt.x) && Near(backSelf.y, localPt.y) && Near(backSelf.z, localPt.z));
	assert(Near(backMulInv.x, localPt.x) && Near(backMulInv.y, localPt.y) && Near(backMulInv.z, localPt.z));

	// Verify CCustomWorld::LoadIpl preserves scale & distinguishes PlacementKey by scale
	const std::string scaledWorldIpl =
		"inst\n"
		"5004, tilted_br_prop, 0, 77.0, 88.0, 99.0, 1.25, 2.5, 0.5, 0.0, 0.0, 0.70710678, 0.70710678\n"
		"5004, tilted_br_prop, 0, 77.0, 88.0, 99.0, 2.0,  2.5, 0.5, 0.0, 0.0, 0.70710678, 0.70710678\n"
		"5004, tilted_br_prop, 50, 60, 10, 1.5, 0.75, 2.25, 0.0, 0.0, -0.70710678, 0.70710678\n"
		"end\n";
	gIplFiles.clear();
	gIplFiles.push_back(std::make_pair(std::string("data/maps/scaled.ipl"),
		std::vector<unsigned char>(scaledWorldIpl.begin(), scaledWorldIpl.end())));
	gPlaced.clear();
	CCustomWorld::LoadIpl();
	assert(gPlaced.size() == 3);
	AssertMatrixMatchesScaledSaQuat(gPlaced[0].matrix, q90, 1.25f, 2.5f, 0.5f);
	AssertMatrixMatchesScaledSaQuat(gPlaced[1].matrix, q90, 2.0f, 2.5f, 0.5f);
	AssertMatrixMatchesScaledSaQuat(gPlaced[2].matrix, qn90, 1.5f, 0.75f, 2.25f);

	CCustomWorld::Shutdown();
	CModelInfo::ShutDown();
	delete realNearCol;
	std::puts("CustomWorldIplPlacementTests: ALL PASSED");
	return 0;
}
