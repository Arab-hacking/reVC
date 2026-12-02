// Regression tests for BR / SA Ped subsystem compatibility:
// 1. customworld::ParsePed (Hex flags, radio2 optional, feetOffset, pedVoiceType/voiceMin/voiceMax, >14 cols)
// 2. CPedType / CPedStats (EMERGENCY -> MEDIC+FIREMAN sync without clobbering, PedType.h bounds checks, 9-col pedstats)
// 3. CPedFight::LoadFightData (ssize_t buflen negative-return safety, truncated lines, ENDWEAPONDATA)
// 4. CPopulation::LoadPedGroups (fd==0 safety, long >24-char model name truncation, empty/0xA0 lines, group cap)
// 5. CFileLoader::LoadPedObject & CPedModelInfo::GetModelFeetOffset()
// 6. CCustomWorld::LoadIde ped field installation, reused native slot, conditional cop/medic/fireman pinning, FEET_OFFSET skip.

#include "common.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "CustomWorld.h"
#include "CustomWorldFormat.h"
#include "CustomModels.h"
#include "FileLoader.h"
#include "FileMgr.h"
#include "ModelInfo.h"
#include "ModelIndices.h"
#include "PedModelInfo.h"
#include "PedType.h"
#include "Ped.h"
#include "PedVoice.h"
#include "Population.h"
#include "AnimManager.h"
#include "Streaming.h"
#include "TxdStore.h"
#include "ColModel.h"
#include "TempColModels.h"
#include "cHandlingDataMgr.h"
#include "PathFind.h"
#include "Script.h"
#include "General.h"
#include "World.h"
#include "CarCtrl.h"
#include "VisibilityPlugins.h"
#include "custompipes.h"
#include "SAStaticModel.h"
#include "NodeName.h"

// ---- Stubs & controllable fake filesystem / model store ----
extern "C" {
alignas(CPathFind) unsigned char gThePathsStorage[sizeof(CPathFind)] __asm__("ThePaths");
alignas(cHandlingDataMgr) unsigned char gHandlingStorage[sizeof(cHandlingDataMgr)] __asm__("mod_HandlingManager");
alignas(16) unsigned char gSimpleStore[sizeof(CModelInfoStore<CSimpleModelInfo, SIMPLEMODELSIZE>)] __asm__("_ZN10CModelInfo19ms_simpleModelStoreE");
alignas(16) unsigned char gTimeStore[sizeof(CModelInfoStore<CTimeModelInfo, TIMEMODELSIZE>)] __asm__("_ZN10CModelInfo17ms_timeModelStoreE");
alignas(16) unsigned char gPedStore[sizeof(CModelInfoStore<CPedModelInfo, PEDMODELSIZE>)] __asm__("_ZN10CModelInfo16ms_pedModelStoreE");
alignas(16) unsigned char gVehStore[sizeof(CModelInfoStore<CVehicleModelInfo, VEHICLEMODELSIZE>)] __asm__("_ZN10CModelInfo20ms_vehicleModelStoreE");
alignas(16) unsigned char gWeapStore[sizeof(CModelInfoStore<CWeaponModelInfo, WEAPONMODELSIZE>)] __asm__("_ZN10CModelInfo19ms_weaponModelStoreE");
}
uint8 work_buff[55000];

static std::map<std::string, std::string> gCommonFiles;
static std::map<std::string, std::string> gLooseFiles;
static std::vector<std::pair<std::string, std::string> > gWorldIdeFiles;
static int gLastOpenFd = 0;
static std::string gCurrentDir;

void re3_assert(const char *expr, const char *filename, unsigned int lineno, const char *func) {
	std::fprintf(stderr, "ASSERT FAILED: %s at %s:%u (%s)\n", expr, filename, lineno, func);
	std::abort();
}
void re3_log(const char *, const char *, unsigned int, const char *, const char *, ...) {}
void DebugLogPrintf(const char *, ...) {}

// FileMgr stubs
static std::string NormLooseKey(const char *name) {
	std::string s = gCurrentDir + "/" + (name ? name : "");
	std::string out;
	for (size_t i = 0; i < s.size(); i++) {
		char c = s[i];
		if (c == '\\') out.push_back('/');
		else out.push_back((char)tolower((unsigned char)c));
	}
	return out;
}
void CFileMgr::ChangeDir(const char *dir) {
	if (!dir || dir[0] == '\0' || strcmp(dir, "\\") == 0) gCurrentDir.clear();
	else gCurrentDir = dir;
}
void CFileMgr::SetDir(const char *dir) { ChangeDir(dir); }
static std::vector<std::string> gOpenFileLines;
static size_t gOpenFileLineIdx = 0;
int CFileMgr::OpenFile(const char *file, const char *) {
	std::string k = NormLooseKey(file);
	auto it = gLooseFiles.find(k);
	if (it == gLooseFiles.end()) return 0; // matches real CFileMgr::OpenFile failure contract
	gOpenFileLines.clear();
	gOpenFileLineIdx = 0;
	const std::string &content = it->second;
	size_t pos = 0;
	while (pos < content.size()) {
		size_t nl = content.find('\n', pos);
		if (nl == std::string::npos) nl = content.size();
		std::string ln = content.substr(pos, nl - pos);
		if (!ln.empty() && ln.back() == '\r') ln.pop_back();
		gOpenFileLines.push_back(ln);
		pos = nl + 1;
	}
	gLastOpenFd = 1;
	return gLastOpenFd;
}
int CFileMgr::CloseFile(int) { gLastOpenFd = 0; return 0; }
bool CFileMgr::ReadLine(int fd, char *buf, int maxLen) {
	if (fd <= 0 || gOpenFileLineIdx >= gOpenFileLines.size()) return false;
	std::snprintf(buf, maxLen, "%s", gOpenFileLines[gOpenFileLineIdx++].c_str());
	return true;
}
ssize_t CFileMgr::LoadFile(const char *file, uint8 *buf, int maxLen, const char *) {
	std::string k = NormLooseKey(file);
	auto it = gLooseFiles.find(k);
	if (it == gLooseFiles.end()) return -1; // real contract!
	int n = (int)std::min(it->second.size(), (size_t)maxLen);
	std::memcpy(buf, it->second.data(), n);
	return (ssize_t)n;
}

// CustomModels stubs
bool CCustomModels::ReadCommonDataFile(const char *path, std::vector<uint8> &out) {
	out.clear();
	if (!path) return false;
	auto it = gCommonFiles.find(path);
	if (it == gCommonFiles.end()) return false;
	out.assign(it->second.begin(), it->second.end());
	return true;
}
bool CCustomModels::ReadDataFile(const char *, std::vector<uint8> &, bool *) { return false; }
bool CCustomModels::HasWorldFiles(void) { return !gWorldIdeFiles.empty(); }
bool CCustomModels::HasModelFile(const char *) { return true; }
bool CCustomModels::HasImageTxd(const char *) { return false; }
bool CCustomModels::HasNativeImgDff(const char *) { return false; }
bool CCustomModels::HasNativeImgTxd(const char *) { return false; }
int CCustomModels::PairedImageTxd(const char *) { return -1; }
void CCustomModels::ForEachWorldFile(bool ide, WorldFileCallback cb, void *ctx) {
	if (!ide || !cb) return;
	for (size_t i = 0; i < gWorldIdeFiles.size(); i++) {
		cb(gWorldIdeFiles[i].first.c_str(),
		   (const unsigned char *)gWorldIdeFiles[i].second.data(),
		   gWorldIdeFiles[i].second.size(), ctx);
	}
}
void CCustomModels::ForEachBrCollision(CollisionCallback, void *) {}
void CCustomModels::ForEachGameCollision(CollisionCallback, void *, CollisionFilter) {}
bool CCustomModels::ReplacesNativeWorldMap(void) { return false; }
void CCustomModels::SetSourceModelResolver(int (*)(int)) {}
void CCustomModels::SetWeaponSourceModelResolver(int (*)(int)) {}
bool CCustomModels::CanServe(int32) { return false; }
bool CCustomModels::IsAutoMountedImage(int) { return false; }
bool CCustomModels::GetCurrentModelHasDeclaredTextures(bool &out) { out = true; return false; }

// ModelInfo / Streaming / Animation / Audio stubs
CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[MODELINFOSIZE];
static CPedModelInfo gTestPedSlots[64];
static int gNextTestPedSlot = 0;

static std::vector<char *> gAllocAnimFiles;
void CModelInfo::ShutDown(void) {
	for (size_t i = 0; i < gAllocAnimFiles.size(); i++)
		delete[] gAllocAnimFiles[i];
	gAllocAnimFiles.clear();
	std::memset(ms_modelInfoPtrs, 0, sizeof(ms_modelInfoPtrs));
	for (int i = 0; i < 64; i++) {
		gTestPedSlots[i].~CPedModelInfo();
		new (&gTestPedSlots[i]) CPedModelInfo();
	}
	gNextTestPedSlot = 0;
	CPedModelInfo::ms_lastPedSlot = 0;
}

CPedModelInfo *CModelInfo::AddPedModel(int id) {
	assert(id >= 0 && id < MODELINFOSIZE && gNextTestPedSlot < 64);
	CPedModelInfo *mi = &gTestPedSlots[gNextTestPedSlot++];
	ms_modelInfoPtrs[id] = mi;
	CPedModelInfo::NoteSlot(id);
	return mi;
}
CSimpleModelInfo *CModelInfo::AddSimpleModel(int) { return nil; }
CTimeModelInfo *CModelInfo::AddTimeModel(int) { return nil; }
CVehicleModelInfo *CModelInfo::AddVehicleModel(int) { return nil; }
static CWeaponModelInfo gTestWeaponSlots[64];
static int gNextTestWeaponSlot = 0;
CWeaponModelInfo *CModelInfo::AddWeaponModel(int id) {
	assert(id >= 0 && id < MODELINFOSIZE);
	if (gNextTestWeaponSlot >= 64) return nil;
	CWeaponModelInfo *mi = &gTestWeaponSlots[gNextTestWeaponSlot++];
	mi->Init();
	ms_modelInfoPtrs[id] = mi;
	return mi;
}
CBaseModelInfo *CModelInfo::GetModelInfo(const char *name, int *idx) {
	if (!name) return nil;
	for (int i = 0; i < MODELINFOSIZE; i++) {
		if (ms_modelInfoPtrs[i] &&
		    CGeneral::faststrcmp(ms_modelInfoPtrs[i]->GetModelName(), name) == 0) {
			if (idx) *idx = i;
			return ms_modelInfoPtrs[i];
		}
	}
	return nil;
}
CBaseModelInfo::CBaseModelInfo(ModelInfoType type) {
	std::memset(this, 0, sizeof(*this));
	m_type = type;
	m_2dEffectsID = -1;
	m_objectId = -1;
	m_txdSlot = -1;
	m_nVehicleMod = VEHICLE_MOD_NONE;
}
void CBaseModelInfo::DeleteCollisionModel(void) {}
void CBaseModelInfo::SetTexDictionary(const char *txd) { m_txdSlot = CTxdStore::AddTxdSlot(txd); }
void CBaseModelInfo::Shutdown(void) { DeleteCollisionModel(); DeleteRwObject(); }
void CBaseModelInfo::AddRef(void) { m_refCount++; }
void CBaseModelInfo::RemoveRef(void) { m_refCount--; }
void CBaseModelInfo::AddTexDictionaryRef(void) {}
void CBaseModelInfo::RemoveTexDictionaryRef(void) {}
void CSimpleModelInfo::Init(void) { m_atomics[0] = m_atomics[1] = m_atomics[2] = nil; m_numAtomics = 0; m_firstDamaged = 0; }
void CSimpleModelInfo::DeleteRwObject(void) {}
RwObject *CSimpleModelInfo::CreateInstance(void) { return nil; }
RwObject *CSimpleModelInfo::CreateInstance(RwMatrix *) { return nil; }
void CSimpleModelInfo::SetAtomic(int n, RpAtomic *a) { m_atomics[n] = a; }
void CSimpleModelInfo::SetLodDistances(float *) {}
void CWeaponModelInfo::Init(void) { CSimpleModelInfo::Init(); m_animFileIndex = -1; }
void CWeaponModelInfo::SetAnimFile(const char *) {}
void CWeaponModelInfo::ConvertAnimFileIndex(void) {}
void CWeaponModelInfo::SetAtomic(int n, RpAtomic *a) { CSimpleModelInfo::SetAtomic(n, a); }
void CClumpModelInfo::DeleteRwObject(void) { m_clump = nil; }
RwObject *CClumpModelInfo::CreateInstance(void) { return nil; }
RwObject *CClumpModelInfo::CreateInstance(RwMatrix *) { return nil; }
void CClumpModelInfo::SetClump(RpClump *) {}
void CClumpModelInfo::SetFrameIds(RwObjectNameIdAssocation *) {}
RpAtomic *CClumpModelInfo::SetAtomicRendererCB(RpAtomic *a, void *) { return a; }
void CClumpModelInfo::SetAnimFile(const char *file) {
	if (!file) return;
	size_t len = std::strlen(file) + 1;
	char *copy = new char[len];
	std::memcpy(copy, file, len);
	gAllocAnimFiles.push_back(copy);
	m_animFileName = copy;
}
void CClumpModelInfo::ConvertAnimFileIndex(void) {}

// RW / RenderWare stubs referenced by PedModelInfo.cpp virtual methods
bool IsClumpSkinned(RpClump *) { return false; }
RpHAnimHierarchy *GetAnimHierarchyFromSkinClump(RpClump *) { return nil; }
RwInt32 RpHAnimIDGetIndex(RpHAnimHierarchy *, RwInt32) { return -1; }
RwMatrix *RpHAnimHierarchyGetMatrixArray(RpHAnimHierarchy *) { return nil; }
RwFrame *RpClumpGetFrame(const RpClump *) { return nil; }
RpClump *RpClumpForAllAtomics(RpClump *c, RpAtomicCallBack, void *) { return c; }
char *GetFrameNodeName(RwFrame *) { return nil; }
RwFrame *RwFrameForAllChildren(RwFrame *f, RwFrameCallBack, void *) { return f; }
RwMatrix *RwFrameGetMatrix(RwFrame *) { return nil; }
RwMatrix *RwMatrixCreate(void) { return nil; }
RwBool RwMatrixDestroy(RwMatrix *) { return TRUE; }
RwMatrix *RwMatrixInvert(RwMatrix *o, const RwMatrix *) { return o; }
RwMatrix *RwMatrixTransform(RwMatrix *o, const RwMatrix *, RwOpCombineType) { return o; }
RwV3d *RwV3dTransformPoints(RwV3d *p, const RwV3d *, RwInt32, const RwMatrix *) { return p; }
void *RwMalloc(size_t sz) { return std::malloc(sz); }
RpAtomic *CVisibilityPlugins::RenderPedCB(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderPlayerCB(RpAtomic *a) { return a; }
void CustomPipes::AttachRimPipe(RpClump *) {}

CStreamingInfo CStreaming::ms_aInfoForModel[NUMSTREAMINFO];
void CStreaming::RequestModel(int32, int32) {}
bool CStreaming::EnsureAnimGroupLoaded(AssocGroupId, bool) { return false; }
CColModel CTempColModels::ms_colModelBBox;
CColModel CTempColModels::ms_colModelPed1;
CColModel CTempColModels::ms_colModelWeapon;
void *CColModel::operator new(size_t sz) throw() { return ::operator new(sz); }
void CColModel::operator delete(void *p, size_t) throw() { ::operator delete(p); }
CColModel::CColModel(void) { std::memset(this, 0, sizeof(*this)); }
CColModel::~CColModel(void) {}

static std::vector<std::string> gTxdSlots;
int32 CTxdStore::FindTxdSlot(const char *name) {
	for (size_t i = 0; i < gTxdSlots.size(); i++)
		if (gTxdSlots[i] == name) return (int32)i;
	return -1;
}
int32 CTxdStore::AddTxdSlot(const char *name) {
	int32 s = FindTxdSlot(name);
	if (s >= 0) return s;
	gTxdSlots.push_back(name ? name : "");
	return (int32)gTxdSlots.size() - 1;
}
int32 CTxdStore::GetParentTxdSlot(int32) { return -1; }
bool CTxdStore::HasFreeCustomSlot(void) { return true; }
bool CTxdStore::HasFreeSlot(void) { return true; }
void CTxdStore::SetTxdParent(int32, int32) {}

int32 CAnimManager::GetAnimationBlockIndex(const char *) { return -1; }
CAnimBlendStaticAssociation *CAnimManager::GetAnimAssociation(AssocGroupId, const char *) { return nil; }
const char *CAnimManager::GetAnimGroupName(AssocGroupId id) {
	if (id == (AssocGroupId)1) return "woman";
	return "man";
}

eAudioPedType CPedVoice::GetAudioPedType(const char *name) {
	if (name && std::strcmp(name, "PED_TYPE_EMG") == 0) return PED_TYPE_EMG;
	if (name && std::strcmp(name, "PED_TYPE_GEN") == 0) return PED_TYPE_GEN;
	return PED_TYPE_UNK;
}
int16 CPedVoice::GetVoice(const char *name, eAudioPedType) {
	if (name && std::strcmp(name, "VOICE_EMG_LAPD1") == 0) return 101;
	if (name && std::strcmp(name, "VOICE_EMG_LAPD8") == 0) return 108;
	if (name && std::strcmp(name, "VOICE_GEN_MALE01") == 0) return 201;
	return VOICE_UNK;
}
int32 cHandlingDataMgr::GetHandlingId(const char *) { return 0; }
tHandlingData *cHandlingDataMgr::GetVehiclePointer(uint32) { return nil; }
void CCarCtrl::AddToCarArray(int32, int32) {}
namespace SAStaticModel {
float EffectiveStaticDrawDistance(const char *, float d, bool) { return d; }
}
float CWorld::FindGroundZFor3DCoord(float, float, float, bool *f) { if (f) *f = false; return 0.0f; }

// ---- Tests ----
static void TestParsePedFormats(void) {
	std::vector<customworld::Model> models;
	const char *ide =
		"peds\n"
		// 1) Classic 11-column VC row
		"1, cop, cop, COP, STAT_COP, man, 1FFF, 0, ped, 1, 2\n"
		// 2) BR 12-column row (no radio2, Hex flags, EMERGENCY pedtype)
		"274, laemt1, laemt1, EMERGENCY, STAT_MEDIC, man, 1FFF, 0, ped, 0, PED_TYPE_EMG, VOICE_EMG_LAPD1\n"
		// 3) 15-column SA row with radio2 + pedVoiceType + voiceMin + voiceMax + feetOffset (previously rejected!)
		"4900, br_ped, br_ped, CIVMALE, STAT_SENSIBLE_GUY, man, 001F, 1A, ped, 3, 7, PED_TYPE_GEN, VOICE_GEN_MALE01, VOICE_GEN_MALE01, 0.92\n"
		// 4) BR 11-col with trailing feetOffset directly after radio1 (no PED_TYPE_*)
		"4901, br_kid, br_kid, CIVMALE, STAT_SENSIBLE_GUY, man, 0, 0, ped, 0, 0.85\n"
		// 5) Truncated row (< 10 columns) rejected
		"4902, short, short, CIVMALE, STAT_SENSIBLE_GUY, man, 0, 0, ped\n"
		"end\n";
	customworld::Stats st = customworld::ParseIde((const unsigned char *)ide, std::strlen(ide),
		[&models](const customworld::Model &m) { models.push_back(m); });
	assert(st.records == 4 && st.rejected == 1 && models.size() == 4);

	// 1)
	assert(models[0].id == 1 && models[0].name == "cop" && models[0].subtype == "COP");
	assert(models[0].driveMask == 0x1FFF && models[0].flags == 0 && models[0].anim == "ped");
	assert(models[0].radio1 == 1 && models[0].radio2 == 2 && !models[0].hasPedFeetOffset);

	// 2)
	assert(models[1].id == 274 && models[1].subtype == "EMERGENCY");
	assert(models[1].driveMask == 0x1FFF && models[1].flags == 0 && models[1].anim == "ped");
	assert(models[1].radio1 == 0 && models[1].radio2 == -1);
	assert(models[1].pedVoiceType == "PED_TYPE_EMG" && models[1].voiceMin == "VOICE_EMG_LAPD1");

	// 3)
	assert(models[2].id == 4900 && models[2].driveMask == 0x001F && models[2].flags == 0x1A);
	assert(models[2].anim == "ped" && models[2].radio1 == 3 && models[2].radio2 == 7);
	assert(models[2].pedVoiceType == "PED_TYPE_GEN" && models[2].voiceMin == "VOICE_GEN_MALE01" && models[2].voiceMax == "VOICE_GEN_MALE01");
	assert(models[2].hasPedFeetOffset && std::fabs(models[2].pedFeetOffset - 0.92f) < 0.001f);

	// 4)
	assert(models[3].id == 4901 && models[3].radio1 == 0 && models[3].radio2 == -1);
	assert(models[3].hasPedFeetOffset && std::fabs(models[3].pedFeetOffset - 0.85f) < 0.001f);
}

static void TestPedTypeAndStats(void) {
	gCommonFiles.clear();
	gLooseFiles.clear();

	// Bounds checks on inline getters in PedType.h must not crash or read OOB.
	CPedType::Initialise();
	assert(CPedType::GetFlag((ePedType)-1) == 0);
	assert(CPedType::GetFlag(NUM_PEDTYPES) == 0);
	assert(!CPedType::IsThreat((ePedType)-1, PED_FLAG_COP));
	assert(CPedType::GetAvoid(NUM_PEDTYPES) == 0);
	assert(CPedType::GetThreats((ePedType)999) == 0);
	assert(CPedType::GetAvoid((ePedType)-5) == 0);

	assert(CPedType::FindPedType("EMERGENCY") == PEDTYPE_MEDIC);
	assert(CPedType::FindPedFlag("EMERGENCY") == (PED_FLAG_MEDIC | PED_FLAG_FIREMAN));

	// Case 1: ped.dat defines EMERGENCY without MEDIC or FIREMAN -> syncs both!
	gCommonFiles["data/ped.dat"] =
		"# comment\n"
		"EMERGENCY 2.0 4.0 6.0 1.0 0.5\n"
		"Threat PLAYER1\n"
		"Avoid COP GANG1\n"
		"CIVMALE 1.0 2.0 3.0 0.5 0.25\n"
		"Avoid EMERGENCY\n";
	CPedType::LoadPedData();
	assert(CPedType::GetFlag(PEDTYPE_MEDIC) == PED_FLAG_MEDIC);
	assert(CPedType::GetFlag(PEDTYPE_FIREMAN) == PED_FLAG_FIREMAN);
	assert(CPedType::IsThreat(PEDTYPE_MEDIC, PED_FLAG_PLAYER1));
	assert(CPedType::IsThreat(PEDTYPE_FIREMAN, PED_FLAG_PLAYER1));
	assert((CPedType::GetAvoid(PEDTYPE_MEDIC) & (PED_FLAG_COP | PED_FLAG_GANG1)) == (PED_FLAG_COP | PED_FLAG_GANG1));
	assert((CPedType::GetAvoid(PEDTYPE_FIREMAN) & (PED_FLAG_COP | PED_FLAG_GANG1)) == (PED_FLAG_COP | PED_FLAG_GANG1));
	assert((CPedType::GetAvoid(PEDTYPE_CIVMALE) & (PED_FLAG_MEDIC | PED_FLAG_FIREMAN)) == (PED_FLAG_MEDIC | PED_FLAG_FIREMAN));

	// Case 2: explicit MEDIC before EMERGENCY must not be overwritten, while FIREMAN still syncs;
	// explicit FIREMAN after EMERGENCY overrides cleanly without keeping stale EMERGENCY bits.
	gCommonFiles["data/ped.dat"] =
		"MEDIC 1.0 1.0 1.0 0.2 0.3\n"
		"Avoid PLAYER1\n"
		"EMERGENCY 5.0 5.0 5.0 1.0 1.0\n"
		"Avoid GANG1\n"
		"FIREMAN 2.0 2.0 2.0 0.4 0.5\n"
		"Avoid COP\n";
	CPedType::LoadPedData();
	assert((CPedType::GetAvoid(PEDTYPE_MEDIC) & PED_FLAG_PLAYER1) != 0);
	assert((CPedType::GetAvoid(PEDTYPE_MEDIC) & PED_FLAG_GANG1) == 0);
	assert((CPedType::GetAvoid(PEDTYPE_FIREMAN) & PED_FLAG_COP) != 0);
	assert((CPedType::GetAvoid(PEDTYPE_FIREMAN) & PED_FLAG_GANG1) == 0);

	// PedStats: 9-col BR format + 10-col VC format + invalid <9-col skipped cleanly
	gCommonFiles["data/pedstats.dat"] =
		"PLAYER 10.0 2.0 50 50 50 50 50 1.0 1.0\n"
		"COP 25.0 3.0 60 70 80 30 75 1.2 1.1 1\n"
		"BROKEN_SHORT 10.0 2.0\n";
	CPedStats::Initialise();
	assert(std::fabs(CPedStats::ms_apPedStats[PEDSTAT_PLAYER]->m_fFleeDistance - 10.0f) < 0.001f);
	assert(std::fabs(CPedStats::ms_apPedStats[PEDSTAT_COP]->m_fFleeDistance - 25.0f) < 0.001f);
	assert(CPedStats::ms_apPedStats[PEDSTAT_COP]->m_nTemper == 70);
}

static void TestPedFightAndPedGroups(void) {
	gCommonFiles.clear();
	gLooseFiles.clear();

	// 1) Missing MELEE.DAT (LoadFile returns -1) must not unsigned-wrap buflen or OOB read work_buff!
	CPed::LoadFightData();

	// 2) Valid melee.dat with truncated row, CRLF, high-bit whitespace 0xA0, Attack1..3 default, and ENDWEAPONDATA
	extern FightMove tFightMoves[NUM_FIGHTMOVES];
	gCommonFiles["data/melee.dat"] =
		"# header\r\n"
		"TRUNCATED_ONLY_TWO_COLS punch\r\n"
		"PUNCH_R 0.1 0.4 0.5 0.6 1.0 H 12 3\r\n"
		"Attack1 0.0 0.0 0.0 0.0 0.8 H default 0 1 8.5 20.0\r\n"
		"Attack2 0.0 0.0 0.0 0.0 0.8 H default 0 1 8.5 20.0\r\n"
		"Attack3 0.0 0.0 0.0 0.0 0.8 M default 0 1 8.5 20.0\r\n"
		"ENDWEAPONDATA\r\n"
		"AFTER_END 0.1 0.4 0.5 0.6 1.0 H 99 9\r\n";
	CPed::LoadFightData();
	assert(tFightMoves[FIGHTMOVE_MELEE1].animId == ANIM_ID_FIGHT_1 &&
	       tFightMoves[FIGHTMOVE_MELEE1].strikeRadius > 0.0f &&
	       tFightMoves[FIGHTMOVE_MELEE1].damage > 0);
	assert(tFightMoves[FIGHTMOVE_MELEE2].animId == ANIM_ID_FIGHT_2 &&
	       tFightMoves[FIGHTMOVE_MELEE2].strikeRadius > 0.0f);
	assert(tFightMoves[FIGHTMOVE_MELEE3].animId == ANIM_ID_FIGHT_3 &&
	       tFightMoves[FIGHTMOVE_MELEE3].hitLevel == HITLEVEL_MEDIUM);

	// 3) Population::LoadPedGroups when PEDGRP.DAT is missing (fd == 0) must not crash or read garbage
	CModelInfo::ShutDown();
	CPopulation::LoadPedGroups();
	for (int g = 0; g < NUMPEDGROUPS; g++)
		for (int s = 0; s < NUMMODELSPERPEDGROUP; s++)
			assert(CPopulation::ms_pPedGroups[g].models[s] == -1);

	// 4) LoadPedGroups with empty/0xA0 lines, long model names (> 24 chars), unknown names, and > NUMPEDGROUPS clamping
	CPedModelInfo *maleMi = CModelInfo::AddPedModel(4900);
	maleMi->SetModelName("male01");
	std::string pedgrp =
		"# comment\n"
		"   \t \r\n"
		"   # indented comment\n"
		"male01, verylongmodelname_exceeding_24_chars, bad\xA0name\n";
	for (int i = 0; i < NUMPEDGROUPS + 5; i++)
		pedgrp += "male01\n";
	gCommonFiles["data/pedgrp.dat"] = pedgrp;
	CPopulation::LoadPedGroups();
	assert(CPopulation::ms_pPedGroups[0].models[0] == 4900);
	assert(CPopulation::ms_pPedGroups[0].models[1] == -1);
	assert(CPopulation::ms_pPedGroups[0].models[2] == -1);
	assert(CPopulation::ms_pPedGroups[NUMPEDGROUPS - 1].models[0] == 4900);
}

static void TestFileLoaderAndCustomWorldPedInstall(void) {
	CModelInfo::ShutDown();
	CPedModelInfo::SetFeetOffset(1.04f);

	// 1) CFileLoader::LoadPedObject (LoadScene pre-normalizes commas to spaces):
	//    BR 11-col (missing radio2) + 12-col feetOffset + EMERGENCY
	CFileLoader::LoadPedObject(
		"274 laemt1 laemt1 EMERGENCY STAT_MEDIC man 1FFF 0 ped 0 0.93");
	CPedModelInfo *mi1 = (CPedModelInfo *)CModelInfo::GetModelInfo(274);
	assert(mi1 && mi1->m_pedType == PEDTYPE_MEDIC && std::fabs(mi1->GetModelFeetOffset() - 0.93f) < 0.001f);

	CFileLoader::LoadPedObject(
		"275 weirdo weirdo UNKNOWN_TYPE STAT_SENSIBLE_GUY man 001F 0 ped 1 2");
	CPedModelInfo *mi2 = (CPedModelInfo *)CModelInfo::GetModelInfo(275);
	assert(mi2 && mi2->m_pedType == PEDTYPE_CIVMALE && std::fabs(mi2->GetModelFeetOffset() - 1.04f) < 0.001f);

	CFileLoader::LoadPedObject(
		"276 br15 br15 CIVFEMALE STAT_SENSIBLE_GUY woman 001F 1A ped 3 7 PED_TYPE_GEN VOICE_GEN_MALE01 VOICE_GEN_MALE01 0.88");
	CPedModelInfo *mi3 = (CPedModelInfo *)CModelInfo::GetModelInfo(276);
	assert(mi3 && mi3->m_pedType == PEDTYPE_CIVFEMALE && mi3->m_nPedFlags == 0x1A && std::fabs(mi3->GetModelFeetOffset() - 0.88f) < 0.001f);

	// 2) CCustomWorld::LoadIde:
	//    - FEET_OFFSET skip without eating next ped row
	//    - lapd1 pins to MI_COP (1) when MI_COP is free
	//    - laemt1 pins to MI_MEDIC (5) when MI_MEDIC is free
	//    - lafd1 pins to MI_FIREMAN (6) when MI_FIREMAN is free
	//    - custom ped 4910 applies Hex flags, pedVoiceType/voiceMin/voiceMax, animFile, feetOffset
	//    - pre-existing native ped slot 50 (reusedNative with GetAnimFileIndex() == -1) updates flags + SetAnimFile
	CModelInfo::ShutDown();
	CPedModelInfo *pre50 = CModelInfo::AddPedModel(50);
	pre50->SetModelName("reused_ped");
	pre50->m_animFileIndex = -1;

	gWorldIdeFiles.clear();
	gWorldIdeFiles.push_back(std::make_pair(std::string("data/peds.ide"), std::string(
		"peds\n"
		"FEET_OFFSET 0.05 -0.02\n"
		"280, lapd1, lapd1, COP, STAT_COP, man, 1FFF, 0, ped, 0, PED_TYPE_EMG, VOICE_EMG_LAPD1, VOICE_EMG_LAPD8\n"
		"274, laemt1, laemt1, EMERGENCY, STAT_MEDIC, man, 1FFF, 0, ped, 0, PED_TYPE_EMG, VOICE_EMG_LAPD1, VOICE_EMG_LAPD8\n"
		"277, lafd1, lafd1, EMERGENCY, STAT_FIREMAN, man, 1FFF, 0, ped, 0, PED_TYPE_EMG, VOICE_EMG_LAPD1, VOICE_EMG_LAPD8\n"
		"50, reused_ped, reused_ped, CIVMALE, STAT_SENSIBLE_GUY, woman, 00FF, 2C, ped, 1, 2\n"
		"4910, br_special, br_special, CIVFEMALE, STAT_SENSIBLE_GUY, woman, 001F, 1A, ped, 3, 7, PED_TYPE_GEN, VOICE_GEN_MALE01, VOICE_GEN_MALE01, 0.89\n"
		"end\n")));

	CCustomWorld::LoadIde();

	// Pinned slots populated
	CPedModelInfo *copMi = (CPedModelInfo *)CModelInfo::GetModelInfo(MI_COP);
	CPedModelInfo *medMi = (CPedModelInfo *)CModelInfo::GetModelInfo(MI_MEDIC);
	CPedModelInfo *fireMi = (CPedModelInfo *)CModelInfo::GetModelInfo(MI_FIREMAN);
	assert(copMi && std::strcmp(copMi->GetModelName(), "lapd1") == 0);
	assert(medMi && std::strcmp(medMi->GetModelName(), "laemt1") == 0 && medMi->m_pedType == PEDTYPE_MEDIC);
	assert(fireMi && std::strcmp(fireMi->GetModelName(), "lafd1") == 0 && fireMi->m_pedType == PEDTYPE_MEDIC);

	// Reused native slot updated cleanly
	CPedModelInfo *reusedMi = (CPedModelInfo *)CModelInfo::GetModelInfo(50);
	assert(reusedMi && reusedMi->m_nPedFlags == 0x2C);
	assert(reusedMi->GetAnimFileIndex() != -1);

	// New custom ped slot populated with voice + feetOffset + hex flags (allocated at FIRST_BR_SLOT = 4900)
	int brSlot = -1;
	CPedModelInfo *brMi = (CPedModelInfo *)CModelInfo::GetModelInfo("br_special", &brSlot);
	assert(brMi && brSlot == 4900 && CCustomWorld::ResolveSourceModelId(4910) == brSlot);
	assert(brMi->m_pedType == PEDTYPE_CIVFEMALE);
	assert(brMi->m_carsCanDrive == 0 && brMi->m_nPedFlags == 0x1A);
	assert(brMi->m_nPedAudioType == PED_TYPE_GEN && brMi->m_nVoiceMin == 201 && brMi->m_nVoiceMax == 201);
	assert(std::fabs(brMi->GetModelFeetOffset() - 0.89f) < 0.001f);

	// Verify pinning does NOT overwrite an already-registered primary VC MI_COP!
	CCustomWorld::Shutdown();
	CModelInfo::ShutDown();
	CPedModelInfo *nativeCop = CModelInfo::AddPedModel(MI_COP);
	nativeCop->SetModelName("cop");
	gWorldIdeFiles.clear();
	gWorldIdeFiles.push_back(std::make_pair(std::string("data/peds.ide"), std::string(
		"peds\n280, lapd1, lapd1, COP, STAT_COP, man, 1FFF, 0, ped, 0\nend\n")));
	CCustomWorld::LoadIde();
	assert(std::strcmp(CModelInfo::GetModelInfo(MI_COP)->GetModelName(), "cop") == 0);
	int lapdIdx = -1;
	assert(CModelInfo::GetModelInfo("lapd1", &lapdIdx) != nil && lapdIdx != MI_COP);

	// Verify ID collision: peds.ide 259 (HECK2) must NEVER resolve as a weapon model ID!
	CCustomWorld::Shutdown();
	CModelInfo::ShutDown();
	for (int i = 0; i < 64; i++) {
		gTestWeaponSlots[i].~CWeaponModelInfo();
		new (&gTestWeaponSlots[i]) CWeaponModelInfo();
	}
	gNextTestWeaponSlot = 0;
	gWorldIdeFiles.clear();
	gWorldIdeFiles.push_back(std::make_pair(std::string("data/peds.ide"), std::string(
		"peds\n259, heck2, heck2, CIVMALE, STAT_SENSIBLE_GUY, man, 0, 1, null, 7, 0\nend\n")));
	gWorldIdeFiles.push_back(std::make_pair(std::string("data/weapons.ide"), std::string(
		"weap\n346, colt45, colt45, colt45, 1, 50.0\n331, brassknuckle, 50.0\nend\n")));
	CCustomWorld::LoadIde();
	int heckSlot = -1, coltSlot = -1, brassSlot = -1;
	assert(CModelInfo::GetModelInfo("heck2", &heckSlot) != nil &&
	       CModelInfo::GetModelInfo(heckSlot)->GetModelType() == MITYPE_PED);
	assert(CModelInfo::GetModelInfo("colt45", &coltSlot) != nil &&
	       CModelInfo::GetModelInfo(coltSlot)->GetModelType() == MITYPE_WEAPON);
	assert(CModelInfo::GetModelInfo("brassknuckle", &brassSlot) != nil &&
	       CModelInfo::GetModelInfo(brassSlot)->GetModelType() == MITYPE_WEAPON);
	assert(CCustomWorld::ResolveSourceModelId(259) == heckSlot);
	assert(CCustomWorld::ResolveWeaponSourceModelId(259) == -1);
	assert(CCustomWorld::ResolveWeaponSourceModelId(346) == coltSlot);
	assert(CCustomWorld::ResolveWeaponSourceModelId(331) == brassSlot);
}

int main(void) {
	TestParsePedFormats();
	TestPedTypeAndStats();
	TestPedFightAndPedGroups();
	TestFileLoaderAndCustomWorldPedInstall();
	CModelInfo::ShutDown();
	std::printf("PedSubsystemCompatTests: ALL PASSED\n");
	return 0;
}
