// End-to-end regression test for:
// 1. Weapon visibility in hands: CustomWorld::LoadIde stock VC fallback registration,
//    minimum weapon LOD distance, TXD fallback ("minigun" / "generic"), SA-vs-VC slot
//    non-collision (ID 259 ped vs weapon), custom BR override priority, and WeaponInfo binding.
// 2. Weapon animation availability: BR/SA .ani clip aliases (colt45_fire -> colt45_fire_2hands,
//    sawnoff_reload -> colt45_reload, 2guns_crouchfire -> colt45_crouchfire, *_fire_poor,
//    CSaw_* -> WEAPON_csaw*, Bat_3/4, knife_3/G, sword_3/4) and dynamic block load into
//    live CAnimBlendAssocGroup associations + BlendAnimation on a real librw Clump.

#include "common.h"

#include <cassert>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "AnimBlendAssociation.h"
#include "AnimBlendClumpData.h"
#include "AnimBlendHierarchy.h"
#include "AnimBlendSequence.h"
#include "AnimBlendStaticAssociation.h"
#include "AnimManager.h"
#include "CarCtrl.h"
#include "ColStore.h"
#include "CustomModels.h"
#include "CustomWorld.h"
#include "FileLoader.h"
#include "FileMgr.h"
#include "Game.h"
#include "General.h"
#include "KeyGen.h"
#include "MemoryMgr.h"
#include "ModelIndices.h"
#include "ModelInfo.h"
#include "NodeName.h"
#include "PedModelInfo.h"
#include "PedType.h"
#include "PedVoice.h"
#include "Placeable.h"
#include "Population.h"
#include "RpAnimBlend.h"
#include "RwHelper.h"
#include "SAStaticModel.h"
#include "SavehDiag.h"
#include "SimpleModelInfo.h"
#include "Streaming.h"
#include "TempColModels.h"
#include "TimeModelInfo.h"
#include "TxdStore.h"
#include "VehicleModelInfo.h"
#include "VisibilityPlugins.h"
#include "WaterLevel.h"
#include "WeaponInfo.h"
#include "WeaponModelInfo.h"
#include "World.h"
#include "cHandlingDataMgr.h"

static void
Check(bool ok, const char *what)
{
	if(!ok){
		std::fprintf(stderr, "WeaponVisibilityAndAnimLoadTests FAILED: %s\n", what);
		std::abort();
	}
}

void re3_assert(const char *expr, const char*, unsigned int, const char*)
{
	std::fprintf(stderr, "Assertion failed: %s\n", expr);
	std::abort();
}
void re3_log(const char*, const char*, unsigned int, const char*, const char*, ...) {}
void DebugLog(const char *, ...) {}
void DebugLogPrintf(const char *, ...) {}
char work_buff[55000];
void *MemoryMgrMalloc(size_t size) { return std::malloc(size); }
void MemoryMgrFree(void *ptr) { std::free(ptr); }
void MemoryMgrRealloc(void) {}
void *RwMallocAlign(RwUInt32 size, RwUInt32 align)
{
	void *p = nil;
	if(align < sizeof(void *)) align = sizeof(void *);
	if(posix_memalign(&p, align, size ? size : 1) != 0) return nil;
	return p;
}
void RwFreeAlign(void *ptr) { std::free(ptr); }
RpAtomic *GetFirstAtomic(RpClump *) { return nil; }
RpHAnimHierarchy *GetAnimHierarchyFromSkinClump(RpClump *) { return nil; }
const char *casepath(const char *s, bool) { return s; }

// ---- Fake FileMgr feeding VC WEAPON.DAT ----
static std::string gVcWeaponDat;
static std::string gSaWeaponDat;

void CFileMgr::SetDir(const char *) {}
int32 CFileMgr::OpenFile(const char *, const char *) { return 0; }
bool CFileMgr::ReadLine(int32, char *, int32) { return false; }
int32 CFileMgr::CloseFile(int32) { return 0; }
void CFileMgr::ChangeDir(const char *) {}
bool CFileMgr::ResolveBundledGameFile(const char *, char *, size_t) { return false; }
char *CFileLoader::LoadLine(int32) { return nil; }
ssize_t CFileMgr::LoadFile(const char *, uint8 *buf, int32 maxlen, const char *)
{
	if(gVcWeaponDat.empty()) return -1;
	ssize_t n = (ssize_t)gVcWeaponDat.size();
	if(n > maxlen) return -2;
	std::memcpy(buf, gVcWeaponDat.data(), (size_t)n);
	return n;
}

// ---- CCustomModels stubs ----
static std::set<std::string> gCustomModels;
static std::set<std::string> gNativeDffs;
static std::set<std::string> gNativeTxds;
static std::vector<std::pair<std::string, std::string> > gIdeFiles;
static std::map<std::string, std::vector<uint8> > gCommonAnimBanks;
static int32 (*gSrcResolver)(int32) = nil;
static int32 (*gWeapResolver)(int32) = nil;

static std::string LowerStr(const char *s)
{
	std::string r = s ? s : "";
	for(size_t i = 0; i < r.size(); i++)
		r[i] = (char)std::tolower((unsigned char)r[i]);
	return r;
}

bool CCustomModels::HasWorldFiles(void) { return !gIdeFiles.empty(); }
bool CCustomModels::ReplacesNativeWorldMap(void) { return true; }
bool CCustomModels::IsActive(void) { return true; }
bool CCustomModels::HasModelFile(const char *n) { return gCustomModels.count(LowerStr(n)) != 0; }
bool CCustomModels::HasNativeImgDff(const char *n) { return gNativeDffs.count(LowerStr(n)) != 0; }
bool CCustomModels::HasNativeImgTxd(const char *n) { return gNativeTxds.count(LowerStr(n)) != 0; }
bool CCustomModels::HasImageTxd(const char *) { return false; }
int32 CCustomModels::PairedImageTxd(const char *) { return -1; }
bool CCustomModels::LoadAnimFileFromCustom(const char *, std::vector<uint8> &) { return false; }
bool CCustomModels::ReadCommonDataFile(const char *rel, std::vector<uint8> &out)
{
	std::string k = LowerStr(rel);
	if(k == "data/weapon.dat" && !gSaWeaponDat.empty()){
		out.assign(gSaWeaponDat.begin(), gSaWeaponDat.end());
		return true;
	}
	std::map<std::string, std::vector<uint8> >::const_iterator it = gCommonAnimBanks.find(k);
	if(it == gCommonAnimBanks.end()) return false;
	out = it->second;
	return true;
}
bool CCustomModels::ReadDataFile(const char *, std::vector<uint8> &, bool *) { return false; }
void CCustomModels::ForEachWorldFile(bool ide, WorldFileCallback cb, void *user)
{
	if(!ide || !cb) return;
	for(size_t i = 0; i < gIdeFiles.size(); i++)
		cb(gIdeFiles[i].first.c_str(), (const unsigned char *)gIdeFiles[i].second.data(), gIdeFiles[i].second.size(), user);
}
void CCustomModels::ForEachBrCollision(CollisionCallback, void *) {}
void CCustomModels::ForEachGameCollision(CollisionCallback, void *, CollisionFilter) {}
void CCustomModels::SetSourceModelResolver(int32 (*fn)(int32)) { gSrcResolver = fn; }
void CCustomModels::SetWeaponSourceModelResolver(int32 (*fn)(int32)) { gWeapResolver = fn; }
int32 CCustomModels::ResolveSourceWeaponModelId(int32 srcId) { return gWeapResolver ? gWeapResolver(srcId) : -1; }
int32 CCustomModels::ResolveSourceModelId(int32 srcId) { return gSrcResolver ? gSrcResolver(srcId) : -1; }
bool CCustomModels::CanServe(int32) { return false; }
bool CCustomModels::IsAutoMountedImage(int32) { return false; }
bool CCustomModels::GetCurrentModelHasDeclaredTextures(bool &out) { out = true; return false; }

// ---- CModelInfo + TXD stubs ----
static std::vector<std::string> gTxdSlots;
int32 CTxdStore::FindTxdSlot(const char *name)
{
	std::string k = LowerStr(name);
	for(size_t i = 0; i < gTxdSlots.size(); i++)
		if(gTxdSlots[i] == k) return (int32)i;
	return -1;
}
int32 CTxdStore::AddTxdSlot(const char *name)
{
	int32 idx = FindTxdSlot(name);
	if(idx >= 0) return idx;
	gTxdSlots.push_back(LowerStr(name));
	return (int32)gTxdSlots.size() - 1;
}
bool CTxdStore::HasFreeSlot(void) { return gTxdSlots.size() + 1 < TXDSTORESIZE; }
bool CTxdStore::HasFreeCustomSlot(void) { return HasFreeSlot(); }
int32 CTxdStore::GetParentTxdSlot(int32) { return -1; }
void CTxdStore::SetTxdParent(int32, int32) {}
void CTxdStore::AddRef(int32) {}
void CTxdStore::RemoveRef(int32) {}

CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[MODELINFOSIZE];
static CWeaponModelInfo gWeaponPool[128];
static int gNextWeaponPool = 0;
static CPedModelInfo gPedPool[32];
static int gNextPedPool = 0;
int32 CPedModelInfo::ms_lastPedSlot = 0;

void CModelInfo::ShutDown(void)
{
	std::memset(ms_modelInfoPtrs, 0, sizeof(ms_modelInfoPtrs));
	for(int i = 0; i < 128; i++){
		gWeaponPool[i].~CWeaponModelInfo();
		new (&gWeaponPool[i]) CWeaponModelInfo();
	}
	for(int i = 0; i < 32; i++){
		gPedPool[i].~CPedModelInfo();
		new (&gPedPool[i]) CPedModelInfo();
	}
	gNextWeaponPool = 0;
	gNextPedPool = 0;
	CPedModelInfo::ms_lastPedSlot = 0;
}

CSimpleModelInfo *CModelInfo::AddSimpleModel(int) { return nil; }
CTimeModelInfo *CModelInfo::AddTimeModel(int) { return nil; }
CVehicleModelInfo *CModelInfo::AddVehicleModel(int) { return nil; }
CPedModelInfo *CModelInfo::AddPedModel(int id)
{
	if(gNextPedPool >= 32) return nil;
	CPedModelInfo *mi = &gPedPool[gNextPedPool++];
	mi->~CPedModelInfo();
	new (mi) CPedModelInfo();
	ms_modelInfoPtrs[id] = mi;
	CPedModelInfo::NoteSlot(id);
	return mi;
}
CWeaponModelInfo *CModelInfo::AddWeaponModel(int id)
{
	if(gNextWeaponPool >= 128) return nil;
	CWeaponModelInfo *mi = &gWeaponPool[gNextWeaponPool++];
	mi->Init();
	ms_modelInfoPtrs[id] = mi;
	return mi;
}
CBaseModelInfo *CModelInfo::GetModelInfo(const char *name, int *idx)
{
	std::string k = LowerStr(name);
	for(int i = 0; i < MODELINFOSIZE; i++){
		if(ms_modelInfoPtrs[i] && LowerStr(ms_modelInfoPtrs[i]->GetModelName()) == k){
			if(idx) *idx = i;
			return ms_modelInfoPtrs[i];
		}
	}
	return nil;
}
CBaseModelInfo *CModelInfo::GetModelInfoFromHashKey(uint32 hash, int *idx)
{
	for(int i = 0; i < MODELINFOSIZE; i++){
		if(ms_modelInfoPtrs[i] && CKeyGen::GetUppercaseKey(ms_modelInfoPtrs[i]->GetModelName()) == hash){
			if(idx) *idx = i;
			return ms_modelInfoPtrs[i];
		}
	}
	return nil;
}

extern "C" {
__attribute__((used)) alignas(16) unsigned char gSimpleStore[sizeof(CModelInfoStore<CSimpleModelInfo, SIMPLEMODELSIZE>)] __asm__("_ZN10CModelInfo19ms_simpleModelStoreE");
__attribute__((used)) alignas(16) unsigned char gTimeStore[sizeof(CModelInfoStore<CTimeModelInfo, TIMEMODELSIZE>)] __asm__("_ZN10CModelInfo17ms_timeModelStoreE");
__attribute__((used)) alignas(16) unsigned char gPedStore[sizeof(CModelInfoStore<CPedModelInfo, PEDMODELSIZE>)] __asm__("_ZN10CModelInfo16ms_pedModelStoreE");
__attribute__((used)) alignas(16) unsigned char gVehStore[sizeof(CModelInfoStore<CVehicleModelInfo, VEHICLEMODELSIZE>)] __asm__("_ZN10CModelInfo20ms_vehicleModelStoreE");
__attribute__((used)) alignas(16) unsigned char gWeapStore[sizeof(CModelInfoStore<CWeaponModelInfo, WEAPONMODELSIZE>)] __asm__("_ZN10CModelInfo19ms_weaponModelStoreE");
__attribute__((used)) alignas(cHandlingDataMgr) unsigned char gHandlingStorage[sizeof(cHandlingDataMgr)] __asm__("mod_HandlingManager");
}

// ---- CBaseModelInfo / CSimpleModelInfo / CPedModelInfo / CClumpModelInfo minimal ----
CBaseModelInfo::CBaseModelInfo(ModelInfoType type)
{
	m_name[0] = '\0';
	m_nKey = 0;
	m_type = (uint8)type;
	m_num2dEffects = 0;
	m_bOwnsColModel = false;
	m_colModel = nil;
	m_2dEffectsID = -1;
	m_objectId = -1;
	m_refCount = 0;
	m_txdSlot = -1;
	m_nVehicleMod = VEHICLE_MOD_NONE;
	m_bUsesVehDummy = false;
}
void CBaseModelInfo::Shutdown(void) {}
void CBaseModelInfo::DeleteCollisionModel(void) {}
void CBaseModelInfo::AddRef(void) { m_refCount++; }
void CBaseModelInfo::RemoveRef(void) { m_refCount--; }
void CBaseModelInfo::AddTexDictionaryRef(void) {}
void CBaseModelInfo::RemoveTexDictionaryRef(void) {}
void CBaseModelInfo::SetTexDictionary(const char *txd) { m_txdSlot = CTxdStore::AddTxdSlot(txd); }
void CBaseModelInfo::Init2dEffects(void) {}
void CBaseModelInfo::Add2dEffect(C2dEffect *) {}
C2dEffect *CBaseModelInfo::Get2dEffect(int) { return nil; }
void CBaseModelInfo::DeleteRwObject(void) {}
RwObject *CBaseModelInfo::CreateInstance(void) { return nil; }
RwObject *CBaseModelInfo::CreateInstance(RwMatrix *) { return nil; }
RwObject *CBaseModelInfo::GetRwObject(void) { return nil; }

void CSimpleModelInfo::Init(void)
{
	std::memset(m_atomics, 0, sizeof(m_atomics));
	std::memset(m_lodDistances, 0, sizeof(m_lodDistances));
	m_numAtomics = 0;
	m_firstDamaged = 0;
	m_alpha = 255;
}
void CSimpleModelInfo::DeleteRwObject(void) {}
RwObject *CSimpleModelInfo::CreateInstance(void) { return nil; }
RwObject *CSimpleModelInfo::CreateInstance(RwMatrix *) { return nil; }
void CSimpleModelInfo::SetAtomic(int n, RpAtomic *a) { m_atomics[n] = a; }
void CSimpleModelInfo::SetLodDistances(float *d) { m_lodDistances[0] = d[0]; m_lodDistances[1] = d[1]; m_lodDistances[2] = d[2]; }
float CSimpleModelInfo::GetLargestLodDistance(void) { return m_lodDistances[0]; }

void CClumpModelInfo::DeleteRwObject(void) { m_clump = nil; }
static RpClump *gPlayerTestClump = nil;
RwObject *CClumpModelInfo::CreateInstance(void) { return m_clump ? (RwObject *)RpClumpClone(m_clump) : nil; }
RwObject *CClumpModelInfo::CreateInstance(RwMatrix *) { return CreateInstance(); }
void CClumpModelInfo::SetClump(RpClump *c) { m_clump = c; }
void CClumpModelInfo::SetFrameIds(RwObjectNameIdAssocation *) {}
RpAtomic *CClumpModelInfo::SetAtomicRendererCB(RpAtomic *a, void *) { return a; }
void CClumpModelInfo::SetAnimFile(const char *) {}
void CClumpModelInfo::ConvertAnimFileIndex(void) {}

void CPedModelInfo::DeleteRwObject(void) { CClumpModelInfo::DeleteRwObject(); }
void CPedModelInfo::SetClump(RpClump *c) { CClumpModelInfo::SetClump(c); }

// ---- Misc engine stubs ----
CColModel CTempColModels::ms_colModelBBox, CTempColModels::ms_colModelPed1, CTempColModels::ms_colModelWeapon;
void *CColModel::operator new(size_t sz) throw() { return std::malloc(sz); }
void CColModel::operator delete(void *p, size_t) throw() { std::free(p); }
CColModel::CColModel(void) { std::memset(this, 0, sizeof(*this)); }
CColModel::~CColModel(void) {}
void CCollision::RemoveTrianglePlanes(CColModel *) {}
CStreamingInfo CStreaming::ms_aInfoForModel[NUMSTREAMINFO];
bool CStreaming::IsObjectInCdImage(int32) { return true; }
void CStreaming::RequestModel(int32, int32) {}
void CStreaming::RemoveModel(int32) {}
void CVisibilityPlugins::SetAtomicRenderCallback(RpAtomic *, RpAtomicCallBackRender) {}
RpAtomic *CVisibilityPlugins::RenderWeaponCB(RpAtomic *a) { return a; }
void CFileLoader::LoadCollisionModel(uint8 *, size_t, CColModel &, char *) {}
void CCarCtrl::AddToCarArray(int32, int32) {}
void CPopulation::UpdatePedCount(ePedType, bool) {}
ePedRace CPopulation::FindPedRaceFromName(const char *) { return (ePedRace)0; }
ePedType CPedType::FindPedType(const char *) { return PEDTYPE_CIVMALE; }
ePedStats CPedStats::GetPedStatType(const char *) { return (ePedStats)0; }
eAudioPedType CPedVoice::GetAudioPedType(const char *) { return PED_TYPE_UNK; }
int16 CPedVoice::GetVoice(const char *, eAudioPedType) { return VOICE_UNK; }
int32 cHandlingDataMgr::GetHandlingId(const char *) { return 0; }
tHandlingData *cHandlingDataMgr::GetVehiclePointer(uint32) { return nil; }
bool IsClumpSkinned(RpClump *) { return false; }
RpAtomic *AtomicRemoveAnimFromSkinCB(RpAtomic *a, void *) { return a; }
eLevelName CGame::currLevel = LEVEL_GENERIC;
namespace SAStaticModel { float EffectiveStaticDrawDistance(const char *, float d, bool) { return d; } }
namespace brcollision { bool ReadAndValidate(const unsigned char *, size_t, CColModel &) { return false; } }
int CColStore::AddColSlot(const char *) { return -1; }
int32 CColStore::FindColSlot(const char *) { return -1; }

// Helper to construct mobile ANP3 banks matching br_anim.bpc layouts
static void NameBuf(std::vector<uint8> &v, const char *s, size_t n)
{
	size_t off = v.size();
	v.resize(off + n, 0);
	std::strncpy((char *)&v[off], s, n - 1);
}
static void PushU32(std::vector<uint8> &v, uint32 val)
{
	uint8 b[4];
	std::memcpy(b, &val, 4);
	v.insert(v.end(), b, b + 4);
}
static void PushFloat(std::vector<uint8> &v, float f)
{
	uint8 b[4];
	std::memcpy(b, &f, 4);
	v.insert(v.end(), b, b + 4);
}
static std::vector<uint8> BuildAnp3Bank(const char *blockName, const std::vector<const char *> &clips)
{
	std::vector<uint8> v;
	v.insert(v.end(), "ANP3", "ANP3" + 4);
	NameBuf(v, blockName, 24);
	PushU32(v, (uint32)clips.size());
	PushU32(v, 25); // ignored BR group field
	for(size_t i = 0; i < clips.size(); i++){
		NameBuf(v, clips[i], 24);
		PushU32(v, 1);  // 1 sequence
		PushU32(v, 64); // frame bytes
		PushU32(v, 0);  // flags (uncompressed floats)
		NameBuf(v, "Root", 24);
		PushU32(v, 2);  // KeyFrameTrans
		PushU32(v, 2);  // 2 frames
		PushU32(v, 0);  // BONE_ROOT = 0
		for(int k = 0; k < 2; k++){
			PushFloat(v, 0.0f); PushFloat(v, 0.0f); PushFloat(v, 0.0f); PushFloat(v, 1.0f);
			PushFloat(v, (float)k * 0.5f);
			PushFloat(v, (float)k * 0.1f); PushFloat(v, 0.0f); PushFloat(v, 0.0f);
		}
	}
	return v;
}

static void CreateTestPlayerClump(void)
{
	RpClump *clump = RpClumpCreate();
	RwFrame *root = RwFrameCreate();
	SetFrameNodeName(root, "Root");
	RpClumpSetFrame(clump, root);
	RwFrame *hand = RwFrameCreate();
	SetFrameNodeName(hand, "R Hand");
	RwFrameAddChild(root, hand);
	RpAnimBlendClumpInit(clump);
	gPlayerTestClump = clump;
	CPedModelInfo *player = CModelInfo::AddPedModel(MI_PLAYER);
	player->SetModelName("player");
	player->SetClump(clump);
}

static void TestWeaponVisibilityModelFallback(void)
{
	CCustomWorld::Shutdown();
	CModelInfo::ShutDown();
	gTxdSlots.clear();
	gCustomModels.clear();
	gNativeDffs.clear();
	gNativeTxds.clear();
	gIdeFiles.clear();

	CTxdStore::AddTxdSlot("generic");

	// Scenario 1: BR IDE only lists missile (345) with tiny drawDist=10.0f;
	// all 36 VC stock weapon DFFs exist in native GTA3.IMG, while minigun2 has no
	// standalone TXD and cleaver has neither own TXD nor parent TXD.
	static const char *const kStockNames[] = {
		"brassknuckle", "screwdriver", "golfclub", "nitestick", "knifecur",
		"bat", "hammer", "cleaver", "machete", "katana", "chnsaw",
		"grenade", "teargas", "molotov", "missile", "colt45", "python", "ruger",
		"shotgun", "spas12", "buddyshot", "m4", "tec9", "uzi", "ingramsl",
		"mp5lng", "sniper", "laser", "rocketla", "flame", "m60", "minigun",
		"bomb", "camera", "fingers", "minigun2"
	};
	for(size_t i = 0; i < ARRAY_SIZE(kStockNames); i++){
		gNativeDffs.insert(kStockNames[i]);
		if(std::strcmp(kStockNames[i], "minigun2") != 0 &&
		   std::strcmp(kStockNames[i], "cleaver") != 0){
			gNativeTxds.insert(kStockNames[i]);
		}
	}
	gCustomModels.insert("missile");

	gIdeFiles.push_back(std::make_pair(std::string("data/weapons.ide"), std::string(
		"weap\n"
		"345, missile, missile, rocketla, 1, 10.0\n"
		"end\n")));

	CCustomWorld::LoadIde();

	// Every stock VC weapon model is installed in its expected native MI_* slot.
	Check(CModelInfo::GetModelInfo(MI_COLT45) != nil && CModelInfo::GetModelInfo(MI_COLT45)->GetModelType() == MITYPE_WEAPON, "MI_COLT45 installed");
	Check(CModelInfo::GetModelInfo(MI_SHOTGUN) != nil && CModelInfo::GetModelInfo(MI_SHOTGUN)->GetModelType() == MITYPE_WEAPON, "MI_SHOTGUN installed");
	Check(CModelInfo::GetModelInfo(MI_NIGHTSTICK) != nil && CModelInfo::GetModelInfo(MI_NIGHTSTICK)->GetModelType() == MITYPE_WEAPON, "MI_NIGHTSTICK installed");
	Check(CModelInfo::GetModelInfo(MI_PYTHON) != nil && CModelInfo::GetModelInfo(MI_PYTHON)->GetModelType() == MITYPE_WEAPON, "MI_PYTHON installed");
	Check(CModelInfo::GetModelInfo(MI_MINIGUN2) != nil && CModelInfo::GetModelInfo(MI_MINIGUN2)->GetModelType() == MITYPE_WEAPON, "MI_MINIGUN2 installed");
	Check(CModelInfo::GetModelInfo(MI_MISSILE) != nil && CModelInfo::GetModelInfo(MI_MISSILE)->GetModelType() == MITYPE_WEAPON, "MI_MISSILE pinned");

	// Minimum LOD draw distance >= 50.0f so RenderWeaponCB never culls held weapons.
	Check(((CSimpleModelInfo *)CModelInfo::GetModelInfo(MI_MISSILE))->m_lodDistances[0] >= 50.0f, "MI_MISSILE LOD dist clamped >= 50");
	Check(((CSimpleModelInfo *)CModelInfo::GetModelInfo(MI_COLT45))->m_lodDistances[0] >= 50.0f, "MI_COLT45 LOD dist >= 50");

	// TXD fallbacks: minigun2 -> "minigun", cleaver -> "generic".
	Check(CModelInfo::GetModelInfo(MI_MINIGUN2)->GetTxdSlot() == CTxdStore::FindTxdSlot("minigun"), "minigun2 uses minigun TXD");
	Check(CModelInfo::GetModelInfo(MI_MEAT_CLEAVER)->GetTxdSlot() == CTxdStore::FindTxdSlot("generic"), "cleaver falls back to generic TXD");

	for(int slot = MI_BRASS_KNUCKLES; slot <= MI_MINIGUN2; slot++){
		CBaseModelInfo *w = CModelInfo::GetModelInfo(slot);
		Check(w != nil && w->GetModelType() == MITYPE_WEAPON, "every stock MI_BRASS_KNUCKLES..MI_MINIGUN2 populated");
		Check(((CSimpleModelInfo *)w)->m_lodDistances[0] >= 50.0f, "every stock weapon LOD dist >= 50");
	}
	Check(CCustomWorld::OwnsModelSlot(MI_MISSILE), "custom missile slot owned by BR");
	Check(!CCustomWorld::OwnsModelSlot(MI_COLT45), "native fallback colt45 slot not marked BR");

	// Remap safety: SA ped ID 259 must NOT remap to weapon, SA 346/349/334 remap cleanly.
	Check(CCustomModels::ResolveSourceWeaponModelId(259) == -1, "SA ped id 259 does not map to weapon");
	Check(CCustomModels::ResolveSourceWeaponModelId(346) == MI_COLT45, "SA 346 maps to MI_COLT45");
	Check(CCustomModels::ResolveSourceWeaponModelId(349) == MI_SHOTGUN, "SA 349 maps to MI_SHOTGUN");
	Check(CCustomModels::ResolveSourceWeaponModelId(334) == MI_NIGHTSTICK, "SA 334 maps to MI_NIGHTSTICK");

	// Verify WeaponInfo::LoadWeaponData binds both VC and SA weapon.dat cleanly.
	gVcWeaponDat =
		"Colt45 INSTANT_HIT 35.0 160 17 17 25 1.0 0.0 0.0 0.0 0.25 0.0 0.05 colt45 0.0 0.5 0.1 0.0 0.5 0.1 99.0 274 -1 1 3\n"
		"Minigun INSTANT_HIT 75.0 20 500 500 140 1.0 0.0 0.0 0.0 0.4 0.0 0.0 flame 0.0 0.5 0.1 0.0 0.5 0.1 99.0 290 294 100 8\n";
	gSaWeaponDat =
		"\xC2\xA3 BAT MELEE 10.0 1.6 336 -1 1 BASEBALLBAT 1 0\n"
		"\xC2\xA3 NITESTICK MELEE 10.0 1.6 334 -1 1 UNARMED 1 0\n"
		"$ PISTOL INSTANT_HIT 35.0 35.0 346 -1 2 colt45 17 25 0.25 0.05 0.09 1 0 1.0 1.0 6 17 6 6 16 6 99 0001\n"
		"$ SHOTGUN INSTANT_HIT 40.0 40.0 349 -1 3 shotgun 1 10 0.4 0.0 0.05 1 0 1.0 1.0 6 20 6 6 20 6 99 2001\n"
		"$ SNIPER INSTANT_HIT 100.0 100.0 358 -1 6 rifle 1 125 0.4 0.0 0.05 1 0 1.0 1.0 6 20 6 6 20 6 99 0001\n"
		"$ RLAUNCHER_HS PROJECTILE 65.0 65.0 359 -1 7 rocket 1 75 0.4 0.0 0.05 1 0 1.0 1.0 6 20 6 6 20 6 99 0001\n"
		"$ FTHROWER AREA_EFFECT 12.0 12.0 362 -1 7 flame 100 20 0.4 0.0 0.05 1 0 1.0 1.0 6 20 6 6 20 6 99 0001\n";

	CWeaponInfo::Initialise();
	CWeaponInfo::LoadWeaponData();

	Check(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_COLT45)->m_nModelId == MI_COLT45, "Colt45 bound to MI_COLT45");
	Check(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_SHOTGUN)->m_nModelId == MI_SHOTGUN, "Shotgun bound to MI_SHOTGUN");
	Check(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_MINIGUN)->m_nModelId == MI_MINIGUN &&
	      CWeaponInfo::GetWeaponInfo(WEAPONTYPE_MINIGUN)->m_nModel2Id == MI_MINIGUN2, "Minigun bound to MI_MINIGUN + MI_MINIGUN2");
	Check(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_BASEBALLBAT)->m_nModelId == MI_BASEBALL_BAT, "BAT alias bound");
	Check(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_NIGHTSTICK)->m_nModelId == MI_NIGHTSTICK, "NITESTICK alias bound");
	Check(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_SNIPERRIFLE)->m_nModelId == MI_SNIPERRIFLE, "SNIPER alias bound");
	Check(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_ROCKETLAUNCHER)->m_nModelId == MI_ROCKETLAUNCHER, "RLAUNCHER_HS alias bound");
	Check(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_FLAMETHROWER)->m_nModelId == MI_FLAMETHROWER, "FTHROWER alias bound");
	Check(((CWeaponModelInfo *)CModelInfo::GetModelInfo(MI_COLT45))->GetWeaponInfo() == WEAPONTYPE_COLT45, "MI_COLT45 reverse weapon type bound");

	// Scenario 2: Custom BR model overrides SA ID 349 while MI_SHOTGUN stays intact.
	CCustomWorld::Shutdown();
	CModelInfo::ShutDown();
	gTxdSlots.clear();
	CTxdStore::AddTxdSlot("generic");
	gCustomModels.insert("chromegun");
	gIdeFiles.clear();
	gIdeFiles.push_back(std::make_pair(std::string("data/weapons.ide"), std::string(
		"weap\n"
		"349, chromegun, chromegun, shotgun, 1, 70.0\n"
		"end\n")));
	CCustomWorld::LoadIde();
	int chromeSlot = -1;
	Check(CModelInfo::GetModelInfo("chromegun", &chromeSlot) != nil, "custom chromegun installed");
	Check(CCustomModels::ResolveSourceWeaponModelId(349) == chromeSlot, "custom chromegun owns SA id 349 priority");
	Check(CModelInfo::GetModelInfo(MI_SHOTGUN) != nil, "stock MI_SHOTGUN fallback still available");

	// Scenario 3: When neither custom DFF nor native GTA3.IMG weapon DFF exists, no phantom models are installed.
	CCustomWorld::Shutdown();
	CModelInfo::ShutDown();
	gTxdSlots.clear();
	gCustomModels.clear();
	gNativeDffs.clear();
	gNativeTxds.clear();
	CTxdStore::AddTxdSlot("generic");
	gIdeFiles.clear();
	gIdeFiles.push_back(std::make_pair(std::string("data/weapons.ide"), std::string("weap\nend\n")));
	CCustomWorld::LoadIde();
	Check(CModelInfo::GetModelInfo(MI_COLT45) == nil, "no phantom MI_COLT45 when absent from IMG and custom");
	Check(CModelInfo::GetModelInfo(MI_SHOTGUN) == nil, "no phantom MI_SHOTGUN when absent from IMG and custom");

	// Scenario 4: VC GTA3.IMG uses "chromegun" instead of "shotgun" (and VC/loose weapon.dat uses
	// VC anim group names baseball/golfclub/knife/sword/chainsaw/unarmed). Verify MI_SHOTGUN binds
	// to chromegun and every melee weapon resolves its SA weapon anim group instead of melee_1.
	CCustomWorld::Shutdown();
	CModelInfo::ShutDown();
	gTxdSlots.clear();
	gCustomModels.clear();
	gNativeDffs.clear();
	gNativeTxds.clear();
	CTxdStore::AddTxdSlot("generic");
	gNativeDffs.insert("chromegun");
	gNativeTxds.insert("chromegun");
	gNativeDffs.insert("katana");
	gNativeTxds.insert("katana");
	gIdeFiles.clear();
	gIdeFiles.push_back(std::make_pair(std::string("data/weapons.ide"), std::string(
		"weap\n"
		"339, katana, katana, sword, 1, 50.0\n"
		"end\n")));
	CCustomWorld::LoadIde();
	Check(CModelInfo::GetModelInfo(MI_SHOTGUN) != nil &&
	      std::strcmp(CModelInfo::GetModelInfo(MI_SHOTGUN)->GetModelName(), "chromegun") == 0,
	      "MI_SHOTGUN resolves via chromegun fallback when shotgun.dff is absent");
	Check(CModelInfo::GetModelInfo(MI_SHOTGUN)->GetTxdSlot() == CTxdStore::FindTxdSlot("chromegun"),
	      "MI_SHOTGUN fallback uses chromegun TXD");
	Check(CCustomModels::ResolveSourceWeaponModelId(349) == MI_SHOTGUN,
	      "SA shotgun id 349 remaps to MI_SHOTGUN chromegun");

	gVcWeaponDat =
		"Shotgun INSTANT_HIT 40.0 1200 1 1 25 0.0 0.0 0.0 0.05 0.3 0.0 0.1 shotgun 6 20 6 6 20 6 99 277 -1 2001 4\n"
		"GolfClub MELEE 1.8 100 100 1 20 0.0 0.7 0.0 0.0 0.0 0.0 0.0 golfclub 0 16 6 0 16 6 99 261 -1 112000 1\n"
		"Knife MELEE 1.6 100 100 1 25 0.0 0.6 0.0 0.0 0.0 0.0 0.0 knife 0 16 6 0 16 6 99 263 -1 112000 1\n"
		"BaseballBat MELEE 1.8 100 100 1 20 0.0 0.7 0.0 0.0 0.0 0.0 0.0 baseball 0 16 6 0 16 6 99 264 -1 112000 1\n"
		"Katana MELEE 2.0 100 100 1 40 0.0 0.8 0.0 0.0 0.0 0.0 0.0 sword 0 16 6 0 16 6 99 268 -1 112000 1\n"
		"Chainsaw MELEE 1.8 100 100 1 50 0.0 1.0 0.0 0.0 0.0 0.0 0.0 chainsaw 0 18 6 0 18 6 99 269 -1 110200 1\n";
	gSaWeaponDat.clear();
	CWeaponInfo::Initialise();
	CWeaponInfo::LoadWeaponData();
	Check(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_SHOTGUN)->m_nModelId == MI_SHOTGUN, "Shotgun binds MI_SHOTGUN chromegun");
	Check(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_GOLFCLUB)->m_AnimToPlay == ANIM_GROUP_GCLUB_1, "GolfClub VC anim -> gclub_1");
	Check(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_KNIFE)->m_AnimToPlay == ANIM_GROUP_KNIFE_1, "Knife VC anim -> knife_1");
	Check(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_BASEBALLBAT)->m_AnimToPlay == ANIM_GROUP_BBBAT_1, "BaseballBat VC anim -> bbbat_1");
	// Scenario 5: Custom BR model under altName ("ak47") in weapons.ide must pin MI_RUGER
	// over native VC gta3.img ("ruger.dff") when no custom "ruger" model exists.
	CCustomWorld::Shutdown();
	CModelInfo::ShutDown();
	gTxdSlots.clear();
	gCustomModels.clear();
	gNativeDffs.clear();
	gNativeTxds.clear();
	CTxdStore::AddTxdSlot("generic");
	gNativeDffs.insert("ruger");
	gNativeTxds.insert("ruger");
	gCustomModels.insert("ak47");
	gIdeFiles.clear();
	gIdeFiles.push_back(std::make_pair(std::string("data/weapons.ide"), std::string(
		"weap\n"
		"355, ak47, ak47, rifle, 1, 70.0\n"
		"end\n")));
	CCustomWorld::LoadIde();
	Check(CModelInfo::GetModelInfo(MI_RUGER) != nil &&
	      std::strcmp(CModelInfo::GetModelInfo(MI_RUGER)->GetModelName(), "ak47") == 0,
	      "custom BR ak47 overrides native VC ruger at MI_RUGER");
	Check(CCustomModels::ResolveSourceWeaponModelId(355) == MI_RUGER,
	      "SA 355 resolves to MI_RUGER holding custom ak47");
}

static void TestWeaponAnimFallbackAndLazyLoad(void)
{
	CCustomWorld::Shutdown();
	CModelInfo::ShutDown();
	CreateTestPlayerClump();

	gCommonAnimBanks.clear();
	std::vector<const char *> pedClips;
	pedClips.push_back("idle_stance");
	pedClips.push_back("walk_civi");
	pedClips.push_back("run_civi");
	pedClips.push_back("sprint_panic");
	gCommonAnimBanks["anim/ped.ani"] = BuildAnp3Bank("ped", pedClips);

	// Exact clip subsets present in BR br_anim.bpc (PED/Анализ/animgroups_dump.txt)
	std::vector<const char *> coltClips;
	coltClips.push_back("colt45_fire_2hands");
	coltClips.push_back("colt45_crouchfire");
	coltClips.push_back("colt45_reload");
	coltClips.push_back("colt45_crouchreload");
	gCommonAnimBanks["anim/colt45.ani"] = BuildAnp3Bank("colt45", coltClips);

	std::vector<const char *> shotgunClips;
	shotgunClips.push_back("shotgun_fire");
	shotgunClips.push_back("shotgun_crouchfire");
	gCommonAnimBanks["anim/shotgun.ani"] = BuildAnp3Bank("shotgun", shotgunClips);

	std::vector<const char *> csawClips;
	csawClips.push_back("WEAPON_csaw");
	csawClips.push_back("WEAPON_csawlo");
	csawClips.push_back("csaw_part");
	gCommonAnimBanks["anim/chainsaw.ani"] = BuildAnp3Bank("chainsaw", csawClips);

	std::vector<const char *> batClips;
	batClips.push_back("Bat_1");
	batClips.push_back("Bat_2");
	batClips.push_back("BAT_PART");
	batClips.push_back("Bat_IDLE");
	gCommonAnimBanks["anim/baseball.ani"] = BuildAnp3Bank("baseball", batClips);

	std::vector<const char *> knifeClips;
	knifeClips.push_back("knife_1");
	knifeClips.push_back("knife_2");
	knifeClips.push_back("knife_part");
	knifeClips.push_back("WEAPON_knifeidle");
	gCommonAnimBanks["anim/knife.ani"] = BuildAnp3Bank("knife", knifeClips);

	std::vector<const char *> swordClips;
	swordClips.push_back("sword_1");
	swordClips.push_back("sword_2");
	swordClips.push_back("sword_part");
	swordClips.push_back("sword_IDLE");
	gCommonAnimBanks["anim/sword.ani"] = BuildAnp3Bank("sword", swordClips);

	std::vector<const char *> flowerClips;
	flowerClips.push_back("Flower_attack");
	flowerClips.push_back("Flower_attack_M");
	gCommonAnimBanks["anim/flowers.ani"] = BuildAnp3Bank("flowers", flowerClips);

	CAnimManager::Initialise();
	int32 coltIdx = CAnimManager::RegisterAnimBlock("colt45");
	int32 shotgunIdx = CAnimManager::RegisterAnimBlock("shotgun");
	int32 csawIdx = CAnimManager::RegisterAnimBlock("chainsaw");
	int32 batIdx = CAnimManager::RegisterAnimBlock("baseball");
	int32 knifeIdx = CAnimManager::RegisterAnimBlock("knife");
	int32 swordIdx = CAnimManager::RegisterAnimBlock("sword");
	int32 flowerIdx = CAnimManager::RegisterAnimBlock("flowers");
	CAnimManager::LoadAnimFiles();

	// Before on-demand load, weapon groups have no associations yet.
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_COLT45, ANIM_ID_FIRE) == nil, "colt45 unloaded initially");

	// Load on demand (same code path CStreaming::RequestAnim / EnsureAnimGroupLoaded uses).
	Check(CAnimManager::TryLoadAnimBlockFromCustom(coltIdx), "load custom colt45.ani");
	Check(CAnimManager::TryLoadAnimBlockFromCustom(shotgunIdx), "load custom shotgun.ani");
	Check(CAnimManager::TryLoadAnimBlockFromCustom(csawIdx), "load custom chainsaw.ani");
	Check(CAnimManager::TryLoadAnimBlockFromCustom(batIdx), "load custom baseball.ani");
	Check(CAnimManager::TryLoadAnimBlockFromCustom(knifeIdx), "load custom knife.ani");
	Check(CAnimManager::TryLoadAnimBlockFromCustom(swordIdx), "load custom sword.ani");
	Check(CAnimManager::TryLoadAnimBlockFromCustom(flowerIdx), "load custom flowers.ani");

	// Verify colt45 family clip alias fallbacks.
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_COLT45, ANIM_ID_FIRE) != nil &&
	      CAnimManager::GetAnimAssociation(ANIM_GROUP_COLT45, ANIM_ID_FIRE)->m_BlendHier != nil,
	      "colt45 ANIM_ID_FIRE resolved to colt45_fire_2hands");
	Check((CAnimManager::GetAnimAssociation(ANIM_GROUP_COLT45, ANIM_ID_FIRE)->m_Flags & ANIMATION_DONT_ADD_TO_PARTIAL_BLEND) == 0,
	      "colt45 ANIM_ID_FIRE attenuates idle on animated upper-body bones (no 50/50 droop)");
	Check((CAnimManager::GetAnimAssociation(ANIM_GROUP_RIFLE, ANIM_ID_FIRE) == nil) ||
	      (CAnimManager::GetAnimAssociation(ANIM_GROUP_RIFLE, ANIM_ID_FIRE)->m_Flags & ANIMATION_DONT_ADD_TO_PARTIAL_BLEND) == 0,
	      "rifle ANIM_ID_FIRE does not carry DONT_ADD_TO_PARTIAL_BLEND");
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_COLT45PRO, ANIM_ID_FIRE) != nil &&
	      CAnimManager::GetAnimAssociation(ANIM_GROUP_COLT45PRO, ANIM_ID_FIRE)->m_BlendHier != nil,
	      "colt45pro ANIM_ID_FIRE resolved");
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_COLT45PRO, ANIM_ID_CROUCHFIRE) != nil &&
	      CAnimManager::GetAnimAssociation(ANIM_GROUP_COLT45PRO, ANIM_ID_CROUCHFIRE)->m_BlendHier != nil,
	      "colt45pro ANIM_ID_CROUCHFIRE resolved from 2guns_crouchfire");
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_SAWNOFF, ANIM_ID_RELOAD) != nil &&
	      CAnimManager::GetAnimAssociation(ANIM_GROUP_SAWNOFF, ANIM_ID_RELOAD)->m_BlendHier != nil,
	      "sawnoff ANIM_ID_RELOAD resolved from sawnoff_reload");

	// Verify *bad groups fall back to *_fire and shotgun has nil reload cleanly.
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_SHOTGUNBAD, ANIM_ID_FIRE) != nil &&
	      CAnimManager::GetAnimAssociation(ANIM_GROUP_SHOTGUNBAD, ANIM_ID_FIRE)->m_BlendHier != nil,
	      "shotgunbad ANIM_ID_FIRE resolved from shotgun_fire_poor");
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_SHOTGUN, ANIM_ID_RELOAD) == nil,
	      "shotgun reload clip absent and safely nil");

	// Verify melee fallback clips (chainsaw, baseball, knife, sword, flowers).
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_CSAW_1, ANIM_ID_FIGHT_1)->m_BlendHier != nil, "csaw FIGHT_1");
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_CSAW_1, ANIM_ID_FIGHT_2)->m_BlendHier != nil, "csaw FIGHT_2");
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_CSAW_1, ANIM_ID_FIGHT_3)->m_BlendHier != nil, "csaw FIGHT_3");
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_CSAW_1, ANIM_ID_FIGHT_G)->m_BlendHier != nil, "csaw FIGHT_G");
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_CSAW_1, ANIM_ID_FIGHT_M)->m_BlendHier != nil, "csaw FIGHT_M");
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_CSAW_1, ANIM_ID_FIGHT_IDLE)->m_BlendHier != nil, "csaw FIGHT_IDLE");
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_BBBAT_1, ANIM_ID_FIGHT_3)->m_BlendHier != nil, "bbbat FIGHT_3");
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_BBBAT_1, ANIM_ID_FIGHT_IDLE)->m_BlendHier != nil, "bbbat FIGHT_IDLE");
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_KNIFE_1, ANIM_ID_FIGHT_3)->m_BlendHier != nil, "knife FIGHT_3");
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_KNIFE_1, ANIM_ID_FIGHT_G)->m_BlendHier != nil, "knife FIGHT_G");
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_SWORD_1, ANIM_ID_FIGHT_3)->m_BlendHier != nil, "sword FIGHT_3");
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_SWORD_1, ANIM_ID_FIGHT_IDLE)->m_BlendHier != nil, "sword FIGHT_IDLE");
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_FLOWERS_1, ANIM_ID_FIGHT_HIT_1)->m_BlendHier != nil, "flowers FIGHT_HIT_1");

	// Verify BlendAnimation creates an actual live CAnimBlendAssociation on the clump.
	CAnimBlendAssociation *fireAssoc = CAnimManager::BlendAnimation(gPlayerTestClump, ANIM_GROUP_COLT45, ANIM_ID_FIRE, 8.0f);
	Check(fireAssoc != nil && fireAssoc->m_BlendHier != nil, "BlendAnimation created live colt45 fire assoc");
	Check((fireAssoc->m_Flags & ANIMATION_DONT_ADD_TO_PARTIAL_BLEND) == 0,
		"live colt45 fire assoc suppresses base idle rotation on matching bones");
	delete fireAssoc;

	// Verify RpAnimBlendClumpUpdateAnimations gives 100% of partial fire rotation when idle + fire both play.
	{
		CAnimBlendClumpData *bd = RpAnimBlendClumpGetData(gPlayerTestClump);
		AnimBlendFrameData *rootFd = &bd->m_FrameDatas[0];
		RwMatrixSetIdentity(RwFrameGetMatrix(rootFd->Frame));
		CAnimBlendAssociation *idle = CAnimManager::AddAnimation(gPlayerTestClump, ANIM_GROUP_MAN, ANIM_ID_IDLE);
		CAnimBlendAssociation *fire = CAnimManager::AddAnimation(gPlayerTestClump, ANIM_GROUP_COLT45, ANIM_ID_FIRE);
		Check(idle != nil && fire != nil, "both idle and colt45 fire associations attached");
		idle->m_BlendAmount = 1.0f;
		fire->m_BlendAmount = 1.0f;
		// Rotate idle's Root keyframe 90 deg around X while fire's Root keyframe is identity (0,0,0,1).
		KeyFrameTrans *idleKf = idle->m_BlendHier->m_pSequences[0].GetUKeyFrame(0);
		KeyFrameTrans *fireKf = fire->m_BlendHier->m_pSequences[0].GetUKeyFrame(0);
		CQuaternion savedIdleRot = idleKf->Rot;
		idleKf->Rot = CQuaternion(0.70710678f, 0.0f, 0.0f, 0.70710678f);
		fireKf->Rot = CQuaternion(0.0f, 0.0f, 0.0f, 1.0f);
		RpAnimBlendClumpUpdateAnimations(gPlayerTestClump, 0.0f, true);
		RwMatrix *rootMat = RwFrameGetMatrix(rootFd->Frame);
		// With DONT_ADD_TO_PARTIAL_BLEND cleared, fire (identity) owns 100% of the node -> up.y ~= 1.0 (not 0.707)!
		Check(std::fabs(rootMat->up.y - 1.0f) < 0.05f && std::fabs(rootMat->up.z) < 0.05f,
			"partial weapon aim/fire pose is not dragged 50/50 toward idle_stance");
		idleKf->Rot = savedIdleRot;
		delete fire;
		delete idle;
	}

	CAnimBlendAssociation *swordAssoc = CAnimManager::BlendAnimation(gPlayerTestClump, ANIM_GROUP_SWORD_1, ANIM_ID_FIGHT_1, 8.0f);
	Check(swordAssoc != nil && swordAssoc->m_BlendHier != nil, "BlendAnimation created live sword_1 FIGHT_1 assoc");
	delete swordAssoc;

	CAnimManager::Shutdown();

	// Also verify VC colt45.ifp fallback (colt45_fire present, colt45_fire_2hands absent):
	// colt_cop ANIM_ID_FIRE must resolve cleanly via colt45_fire instead of 3/4 clips bound!
	gCommonAnimBanks.clear();
	gCommonAnimBanks["anim/ped.ani"] = BuildAnp3Bank("ped", pedClips);
	std::vector<const char *> vcColtClips;
	vcColtClips.push_back("colt45_fire");
	vcColtClips.push_back("colt45_crouchfire");
	vcColtClips.push_back("colt45_reload");
	vcColtClips.push_back("colt45_crouchreload");
	gCommonAnimBanks["anim/colt45.ani"] = BuildAnp3Bank("colt45", vcColtClips);
	CAnimManager::Initialise();
	int32 vcColtIdx = CAnimManager::RegisterAnimBlock("colt45");
	CAnimManager::LoadAnimFiles();
	Check(CAnimManager::TryLoadAnimBlockFromCustom(vcColtIdx), "load VC-style colt45 clips");
	Check(CAnimManager::GetAnimAssociation(ANIM_GROUP_COLT_COP, ANIM_ID_FIRE) != nil &&
	      CAnimManager::GetAnimAssociation(ANIM_GROUP_COLT_COP, ANIM_ID_FIRE)->m_BlendHier != nil,
	      "colt_cop ANIM_ID_FIRE resolves to colt45_fire when colt45_fire_2hands is absent");

	CAnimManager::Shutdown();
	if(gPlayerTestClump){
		RpClumpDestroy(gPlayerTestClump);
		gPlayerTestClump = nil;
	}
}

int main(void)
{
	rw::Engine::init();
	rw::EngineOpenParams params = {};
	Check(rw::Engine::open(&params), "rw::Engine::open");
	NodeNamePluginAttach();
	RpAnimBlendPluginAttach();
	Check(rw::Engine::start(), "rw::Engine::start");

	TestWeaponVisibilityModelFallback();
	TestWeaponAnimFallbackAndLazyLoad();

	CModelInfo::ShutDown();
	rw::Engine::stop();
	rw::Engine::term();
	std::printf("WeaponVisibilityAndAnimLoadTests: ALL PASSED\n");
	return 0;
}
