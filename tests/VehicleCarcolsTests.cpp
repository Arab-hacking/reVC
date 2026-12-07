// Tests of carcols.dat (col / car / car4) application onto CVehicleModelInfo,
// 4-channel colour selection (ChooseVehicleColour), and 4-channel material
// recolouring (SetVehicleColour + FindEditableMaterialList) across native and
// custom BR model slots.
#include "common.h"
#include "rpmatfx.h"
#include "main.h"
#include "FileMgr.h"
#include "ModelInfo.h"
#include "VehicleModelInfo.h"
#include "VisibilityPlugins.h"
#include "AnimManager.h"
#include "Weather.h"
#include "cHandlingDataMgr.h"
#include "CustomCarPlateMgr.h"
#include "custompipes.h"
#include "General.h"
#include "World.h"
#include "Vehicle.h"
#ifdef CUSTOM_MODELS
#include "CustomModels.h"
#endif
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static void Check(bool ok, const char *why)
{
	if(!ok){
		std::fprintf(stderr, "VehicleCarcolsTests FAILED: %s\n", why);
		std::abort();
	}
}

void re3_log(const char *, const char *, unsigned int, const char *, const char *, ...) {}
void re3_assert(const char *, const char *, unsigned int, const char *) { std::abort(); }
void DebugLog(const char *, ...) {}

// Minimal CModelInfo / CBaseModelInfo / CClumpModelInfo stubs for standalone linkage.
CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[MODELINFOSIZE];

static CVehicleModelInfo *gPendingVehSlot = nil;
CVehicleModelInfo *CModelInfo::AddVehicleModel(int id)
{
	ms_modelInfoPtrs[id] = gPendingVehSlot;
	return gPendingVehSlot;
}

CBaseModelInfo::CBaseModelInfo(ModelInfoType type)
{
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
	m_bUsesVehDummy = false;
}
void CBaseModelInfo::Shutdown(void) {}
void CBaseModelInfo::DeleteRwObject(void) {}
RwObject *CBaseModelInfo::CreateInstance(void) { return nil; }
RwObject *CBaseModelInfo::CreateInstance(RwMatrix *) { return nil; }
RwObject *CBaseModelInfo::GetRwObject(void) { return nil; }
void CBaseModelInfo::SetTexDictionary(const char *) {}
void CBaseModelInfo::AddTexDictionaryRef(void) {}
void CBaseModelInfo::RemoveTexDictionaryRef(void) {}
void CBaseModelInfo::Init2dEffects(void) {}
void CBaseModelInfo::Add2dEffect(C2dEffect *) {}
C2dEffect *CBaseModelInfo::Get2dEffect(int) { return nil; }
void CBaseModelInfo::SetupVehicleUpgradeFlags(const char *) {}

void CClumpModelInfo::DeleteRwObject(void) {}
RwObject *CClumpModelInfo::CreateInstance(void) { return nil; }
RwObject *CClumpModelInfo::CreateInstance(RwMatrix *) { return nil; }
void CClumpModelInfo::SetClump(RpClump *) {}
void CClumpModelInfo::SetAnimFile(const char *) {}
void CClumpModelInfo::ConvertAnimFileIndex(void) {}
RwFrame *CClumpModelInfo::GetFrameFromId(RpClump *, int32) { return nil; }
void CClumpModelInfo::FillFrameArray(RpClump *, RwFrame **) {}
void CClumpModelInfo::SetFrameIds(RwObjectNameIdAssocation *) {}
RwFrame *CClumpModelInfo::FindFrameFromIdCB(RwFrame *f, void *) { return f; }
RwFrame *CClumpModelInfo::FindFrameFromNameWithoutIdCB(RwFrame *f, void *) { return f; }

// Stubs referenced by other VehicleModelInfo.cpp functions / vtables.
int16 CWeather::OldWeatherType = 0;
int16 CWeather::NewWeatherType = 0;
int myrand(void) { return 0; }
int32 CAnimManager::GetAnimationBlockIndex(const char *) { return -1; }
CVehicle *FindPlayerVehicle(void) { return nil; }
CBaseModelInfo *CModelInfo::GetModelInfo(const char *name, int *idOut)
{
	if(!name) return nil;
	for(int i = 0; i < MODELINFOSIZE; i++){
		if(ms_modelInfoPtrs[i] && std::strcmp(ms_modelInfoPtrs[i]->GetModelName(), name) == 0){
			if(idOut) *idOut = i;
			return ms_modelInfoPtrs[i];
		}
	}
	return nil;
}
cHandlingDataMgr mod_HandlingManager;
cHandlingDataMgr::cHandlingDataMgr() {}
tHandlingData *cHandlingDataMgr::GetVehiclePointer(uint32) { static tHandlingData dummy = {}; return &dummy; }
bool CCustomCarPlateMgr::GeneratePlateText(char *, uint32) { return false; }
RpMaterial *CCustomCarPlateMgr::SetupClump(RpClump *, const char *, uint8) { return nil; }
namespace CustomPipes {
	rw::int32 CustomMatOffset = 0;
	void AttachVehiclePipe(rw::Atomic *) {}
	void AttachVehiclePipe(rw::Clump *) {}
	void SmoothVehicleAtomicNormals(rw::Atomic *, float) {}
	void SmoothVehicleClumpNormals(rw::Clump *, float) {}
}

static std::string gTestCarmodsLegacy;
static std::string gTestLooseCarmods;
static size_t gTestLooseReadPos = 0;

int CFileMgr::OpenFile(const char *path, const char *)
{
	if(path && std::strcmp(path, "CARMODS.DAT") == 0 && !gTestLooseCarmods.empty()){
		gTestLooseReadPos = 0;
		return 1;
	}
	return -1;
}
size_t CFileMgr::Read(int fd, char *buf, ssize_t maxLen)
{
	if(fd != 1 || gTestLooseReadPos >= gTestLooseCarmods.size() || maxLen <= 0)
		return 0;
	size_t avail = gTestLooseCarmods.size() - gTestLooseReadPos;
	size_t take = avail < (size_t)maxLen ? avail : (size_t)maxLen;
	std::memcpy(buf, gTestLooseCarmods.data() + gTestLooseReadPos, take);
	gTestLooseReadPos += take;
	return take;
}
bool CFileMgr::ReadLine(int, char *, int) { return false; }
int CFileMgr::CloseFile(int) { return 0; }
void CFileMgr::ChangeDir(const char *) {}

#ifdef CUSTOM_MODELS
bool CCustomModels::ReadDataFile(const char *, std::vector<uint8> &, bool *) { return false; }
bool CCustomModels::ReadCommonDataFile(const char *path, std::vector<uint8> &out)
{
	if(path && std::strcmp(path, "data/carmods-legacy.dat") == 0 && !gTestCarmodsLegacy.empty()){
		out.assign(gTestCarmodsLegacy.begin(), gTestCarmodsLegacy.end());
		return true;
	}
	return false;
}
#endif

// RW material colour tracking stubs.
struct FakeMaterial {
	RwRGBA color;
	RwTexture *texture;
};

static FakeMaterial gMatSlot1 = { { 60, 255, 0, 255 }, nil };
static FakeMaterial gMatSlot2 = { { 255, 0, 175, 255 }, nil };
static FakeMaterial gMatSlot3 = { { 0, 255, 255, 255 }, nil };
static FakeMaterial gMatSlot4 = { { 255, 0, 255, 255 }, nil };

const RwRGBA *RpMaterialGetColor(const RpMaterial *m)
{
	return &reinterpret_cast<const FakeMaterial *>(m)->color;
}
RpMaterial *RpMaterialSetColor(RpMaterial *m, const RwRGBA *c)
{
	reinterpret_cast<FakeMaterial *>(m)->color = *c;
	return m;
}
RwTexture *RpMaterialGetTexture(const RpMaterial *m)
{
	return reinterpret_cast<const FakeMaterial *>(m)->texture;
}
RpMaterial *RpMaterialSetTexture(RpMaterial *m, RwTexture *t)
{
	reinterpret_cast<FakeMaterial *>(m)->texture = t;
	return m;
}
char *GetFrameNodeName(RwFrame *) { return const_cast<char *>("chassis"); }
RwFrame *RpAtomicGetFrame(const RpAtomic *) { return nil; }
RpAtomic *RpAtomicSetFrame(RpAtomic *a, RwFrame *) { return a; }
RpAtomic *RpAtomicClone(RpAtomic *a) { return a; }
RwBool RpAtomicDestroy(RpAtomic *) { return true; }
RpAtomicCallBackRender RpAtomicGetRenderCallBack(const RpAtomic *) { return nil; }
void RpAtomicSetRenderCallBack(RpAtomic *, RpAtomicCallBackRender) {}
RpGeometry *RpAtomicGetGeometry(const RpAtomic *) { return nil; }
RpGeometry *RpGeometryForAllMaterials(RpGeometry *g, RpMaterialCallBack, void *) { return g; }
RpAtomic *RpAtomicSetFlags(RpAtomic *a, RwUInt32) { return a; }
RpClump *RpClumpForAllAtomics(RpClump *c, RpAtomicCallBack, void *) { return c; }
RwFrame *RpClumpGetFrame(const RpClump *) { return nil; }
RpClump *RpClumpAddAtomic(RpClump *c, RpAtomic *) { return c; }
RpClump *RpClumpRemoveAtomic(RpClump *c, RpAtomic *) { return c; }
RwFrame *RwFrameCreate(void) { return nil; }
RwBool RwFrameDestroy(RwFrame *) { return true; }
RwFrame *RwFrameGetParent(const RwFrame *) { return nil; }
RwFrame *RwFrameAddChild(RwFrame *p, RwFrame *) { return p; }
RwFrame *RwFrameRemoveChild(RwFrame *c) { return c; }
RwFrame *RwFrameForAllObjects(RwFrame *f, RwObjectCallBack, void *) { return f; }
RwFrame *RwFrameForAllChildren(RwFrame *f, RwFrameCallBack, void *) { return f; }
RwFrame *RwFrameUpdateObjects(RwFrame *f) { return f; }
RwFrame *RwFrameScale(RwFrame *f, const RwV3d *, RwOpCombineType) { return f; }
RwMatrix *RwFrameGetMatrix(RwFrame *) { return nil; }
RwMatrix *RwFrameGetLTM(RwFrame *) { return nil; }
RwFrame *RwFrameTransform(RwFrame *f, const RwMatrix *, RwOpCombineType) { return f; }
RwMatrix *RwMatrixInvert(RwMatrix *dst, const RwMatrix *) { return dst; }
RwMatrix *RwMatrixRotate(RwMatrix *m, const RwV3d *, RwReal, RwOpCombineType) { return m; }
namespace rw {
	Matrix *Matrix::transform(const Matrix *, CombineOp) { return this; }
}
RwUInt8 RwObjectGetType(const RwObject *) { return 0; }
RwObject *GetFirstObject(RwFrame *) { return nil; }
RwV3d *RwMatrixGetPos(RwMatrix *m) { return reinterpret_cast<RwV3d *>(m); }
RwV3d *RwV3dTransformPoints(RwV3d *p, const RwV3d *, RwInt32, const RwMatrix *) { return p; }
RpMatFXMaterialFlags RpMatFXMaterialGetEffects(const RpMaterial *) { return rpMATFXEFFECTNULL; }
RpMaterial *RpMatFXMaterialSetEffects(RpMaterial *m, RpMatFXMaterialFlags) { return m; }
RpMaterial *RpMatFXMaterialSetupEnvMap(RpMaterial *m, RwTexture *, RwFrame *, RwBool, RwReal) { return m; }
RpMaterial *RpMatFXMaterialSetEnvMapFrame(RpMaterial *m, RwFrame *) { return m; }
RpMaterial *RpMatFXMaterialSetEnvMapTexture(RpMaterial *m, RwTexture *) { return m; }
RwTexture *RpMatFXMaterialGetEnvMapTexture(const RpMaterial *) { return nil; }
RwReal RpMatFXMaterialGetEnvMapCoefficient(const RpMaterial *) { return 0.0f; }
RpAtomic *RpMatFXAtomicEnableEffects(RpAtomic *a) { return a; }
RwImage *RwImageCreate(RwInt32, RwInt32, RwInt32) { return nil; }
RwImage *RwImageAllocatePixels(RwImage *) { return nil; }
RwUInt8 *RwImageGetPixels(const RwImage *) { return nil; }
RwRaster *RwRasterCreate(RwInt32, RwInt32, RwInt32, RwInt32) { return nil; }
RwRaster *RwRasterSetFromImage(RwRaster *r, RwImage *) { return r; }
RwBool RwImageDestroy(RwImage *) { return true; }
RwTexture *RwTextureCreate(RwRaster *) { return nil; }
RwBool RwTextureDestroy(RwTexture *) { return true; }
RwChar *RwTextureGetName(RwTexture *) { static char buf[8] = "@"; return buf; }
RpMaterial *RpMaterialSetSurfaceProperties(RpMaterial *m, RwSurfaceProperties *) { return m; }
const RwSurfaceProperties *RpMaterialGetSurfaceProperties(const RpMaterial *) { return nil; }
void CVisibilityPlugins::SetAtomicRenderCallback(RpAtomic *, RpAtomicCallBackRender) {}
void CVisibilityPlugins::SetAtomicFlag(RpAtomic *, int) {}
int32 CVisibilityPlugins::GetAtomicId(RpAtomic *) { return 0; }
intptr CVisibilityPlugins::GetFrameHierarchyId(RwFrame *) { return 0; }
RpAtomic *CVisibilityPlugins::RenderWheelAtomicCB(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleHiDetailCB(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleHiDetailAlphaCB(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleReallyLowDetailCB(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleHiDetailCB_BigVehicle(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleHiDetailAlphaCB_BigVehicle(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleLowDetailCB_BigVehicle(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleLowDetailAlphaCB_BigVehicle(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleReallyLowDetailCB_BigVehicle(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderTrainHiDetailCB(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderTrainHiDetailAlphaCB(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleHiDetailCB_Boat(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleHiDetailAlphaCB_Boat(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleLoDetailCB_Boat(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleRotorAlphaCB(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderVehicleTailRotorAlphaCB(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderSAWheelAtomicCB(RpAtomic *a) { return a; }

int main(void)
{
	// Native slot (< 4900) and custom BR slots (>= 4900).
	CVehicleModelInfo twoColCar;
	twoColCar.SetModelName("BR_Sedan");
	twoColCar.m_numColours = 1;
	twoColCar.m_colours1[0] = 0;

	CVehicleModelInfo fourColCar;
	fourColCar.SetModelName("Camper_BR");

	CVehicleModelInfo unlistedCar;
	unlistedCar.SetModelName("Unlisted_BR");
	unlistedCar.m_numColours = 1;
	unlistedCar.m_colours1[0] = 1;
	unlistedCar.m_colours2[0] = 2;
	unlistedCar.m_colours3[0] = 1;
	unlistedCar.m_colours4[0] = 2;

	gPendingVehSlot = &twoColCar; CModelInfo::AddVehicleModel(130);
	gPendingVehSlot = &fourColCar; CModelInfo::AddVehicleModel(4910);
	gPendingVehSlot = &unlistedCar; CModelInfo::AddVehicleModel(4911);

	// Build a carcols.dat with col + car (>8 combos) + car4.
	const std::string carcols =
		"\xEF\xBB\xBF"
		"# test palette\n"
		"col\n"
		"10, 20, 30\n"
		"40, 50, 60\n"
		"70, 80, 90\n"
		"100, 110, 120\n"
		"130, 140, 150\n"
		"end\n"
		"car\n"
		"br_sedan, 0,1, 1,2, 2,3, 3,4, 4,0, 0,2, 1,3, 2,4, 3,0, 4,1\n"
		"missing_car, 0, 1\n"
		"end\n"
		"car4\n"
		"CAMPER_BR, 0,1,2,3, 4,3,2,1\n"
		"end\n";

	Check(CVehicleModelInfo::LoadVehicleColoursFromMemory(
		reinterpret_cast<const uint8 *>(carcols.data()), carcols.size()),
		"LoadVehicleColoursFromMemory must accept col + car + car4");

	// Palette check (including alpha = 0xFF).
	Check(CVehicleModelInfo::ms_vehicleColourTable[0].red == 10 &&
	      CVehicleModelInfo::ms_vehicleColourTable[0].alpha == 0xFF, "palette[0] applied");
	Check(CVehicleModelInfo::ms_vehicleColourTable[4].red == 130 &&
	      CVehicleModelInfo::ms_vehicleColourTable[4].blue == 150 &&
	      CVehicleModelInfo::ms_vehicleColourTable[4].alpha == 0xFF, "palette[4] applied");
	Check(CVehicleModelInfo::ms_vehicleColourTable[200].alpha == 0xFF, "unused table slots keep opaque alpha");

	// 2-colour car with 10 combinations (> old limit of 8).
	Check(twoColCar.m_numColours == 10 && !twoColCar.m_hasFourColours,
		"2-colour car received all 10 combos and m_hasFourColours=false");
	Check(twoColCar.m_colours1[9] == 4 && twoColCar.m_colours2[9] == 1,
		"10th combo preserved past old 8-entry limit");

	// 4-colour car4 on custom BR slot 4910.
	Check(fourColCar.m_numColours == 2 && fourColCar.m_hasFourColours,
		"car4 entry applied case-insensitively to custom slot >= 4900");
	Check(fourColCar.m_colours1[0] == 0 && fourColCar.m_colours2[0] == 1 &&
	      fourColCar.m_colours3[0] == 2 && fourColCar.m_colours4[0] == 3,
		"car4 variation 0 has all 4 distinct channels");
	Check(fourColCar.m_colours1[1] == 4 && fourColCar.m_colours2[1] == 3 &&
	      fourColCar.m_colours3[1] == 2 && fourColCar.m_colours4[1] == 1,
		"car4 variation 1 has all 4 distinct channels");

	// Unlisted vehicle kept its IDE/CustomWorld defaults.
	Check(unlistedCar.m_numColours == 1 && unlistedCar.m_colours1[0] == 1 && unlistedCar.m_colours2[0] == 2,
		"unlisted car keeps prior defaults");

	// ChooseVehicleColour(4 args) for car4 returns exact 4-channel tuples.
	uint8 c1 = 0, c2 = 0, c3 = 0, c4 = 0;
	fourColCar.ChooseVehicleColour(c1, c2, c3, c4, 1);
	Check(c1 == 4 && c2 == 3 && c3 == 2 && c4 == 1, "car4 variation shift=1 picks entry 1");
	fourColCar.ChooseVehicleColour(c1, c2, c3, c4, 1);
	Check(c1 == 0 && c2 == 1 && c3 == 2 && c4 == 3, "car4 wraps around to entry 0");

	// ChooseVehicleColour(4 args) for 2-colour car uses next-pair fallback.
	twoColCar.ChooseVehicleColour(c1, c2, c3, c4, 1);
	Check(c1 == 1 && c2 == 2 && c3 == 2 && c4 == 3, "2-colour car uses pair[1] and pair[2]");

	// SetVehicleColour(c1, c2, c3, c4) paints all 4 material lists and updates ms_currentCol.
	fourColCar.m_materials1[0] = reinterpret_cast<RpMaterial *>(&gMatSlot1);
	fourColCar.m_materials1[1] = nil;
	fourColCar.m_materials2[0] = reinterpret_cast<RpMaterial *>(&gMatSlot2);
	fourColCar.m_materials2[1] = nil;
	fourColCar.m_materials3[0] = reinterpret_cast<RpMaterial *>(&gMatSlot3);
	fourColCar.m_materials3[1] = nil;
	fourColCar.m_materials4[0] = reinterpret_cast<RpMaterial *>(&gMatSlot4);
	fourColCar.m_materials4[1] = nil;

	fourColCar.SetVehicleColour(0, 1, 2, 3);
	Check(gMatSlot1.color.red == 10 && gMatSlot2.color.red == 40 &&
	      gMatSlot3.color.red == 70 && gMatSlot4.color.red == 100,
		"4-channel SetVehicleColour paints all 4 material lists");
	Check(fourColCar.m_currentColour1 == 0 && fourColCar.m_currentColour2 == 1 &&
	      fourColCar.m_currentColour3 == 2 && fourColCar.m_currentColour4 == 3,
		"m_currentColour1..4 updated");
	Check(CVehicleModelInfo::ms_currentCol[0] == 0 && CVehicleModelInfo::ms_currentCol[1] == 1 &&
	      CVehicleModelInfo::ms_currentCol[2] == 2 && CVehicleModelInfo::ms_currentCol[3] == 3,
		"ms_currentCol[0..3] updated");

	// Calling again with same colours skips unnecessary writes; changing c3/c4 updates them.
	gMatSlot3.color.red = 1; // sentinel to verify dirty check skips if c3 unchanged
	fourColCar.SetVehicleColour(0, 1, 2, 3);
	Check(gMatSlot3.color.red == 1, "unchanged c3 skips redundant material loop");
	fourColCar.SetVehicleColour(0, 1, 4, 3);
	Check(gMatSlot3.color.red == 130 && fourColCar.m_currentColour3 == 4,
		"changed c3 updates m_materials3 and m_currentColour3");

	// FindEditableMaterialList resets all 4 m_currentColour1..4 to -1 (255).
	fourColCar.FindEditableMaterialList();
	Check(fourColCar.m_currentColour1 == (uint8)-1 && fourColCar.m_currentColour2 == (uint8)-1 &&
	      fourColCar.m_currentColour3 == (uint8)-1 && fourColCar.m_currentColour4 == (uint8)-1,
		"FindEditableMaterialList resets all 4 current colour slots");

	// Regression: NUM_WHEELS >= 10 supports all BR wheel sets 0..9 and merges
	// data/carmods-legacy.dat + DATA/CARMODS.DAT without dropping or clobbering.
	Check(NUM_WHEELS >= 10, "NUM_WHEELS must accommodate SA/BR wheel sets 0..9");
	struct TestModelInfo : public CBaseModelInfo {
		TestModelInfo(ModelInfoType t) : CBaseModelInfo(t) {}
		void DeleteRwObject(void) override {}
		RwObject *CreateInstance(void) override { return nil; }
		RwObject *CreateInstance(RwMatrix *) override { return nil; }
		RwObject *GetRwObject(void) override { return nil; }
	};
	TestModelInfo partHyd(MITYPE_SIMPLE); partHyd.SetModelName("hydralics");
	TestModelInfo partStereo(MITYPE_SIMPLE); partStereo.SetModelName("stereo");
	TestModelInfo partSpoilerA(MITYPE_SIMPLE); partSpoilerA.SetModelName("spl_a_b_b");
	TestModelInfo partNitro(MITYPE_SIMPLE); partNitro.SetModelName("nto_b_l");
	TestModelInfo wheelSet4(MITYPE_SIMPLE); wheelSet4.SetModelName("wheel_sr1");
	TestModelInfo wheelSet9(MITYPE_SIMPLE); wheelSet9.SetModelName("wheel_gn5");
	gPendingVehSlot = reinterpret_cast<CVehicleModelInfo *>(&partHyd); CModelInfo::AddVehicleModel(6000);
	gPendingVehSlot = reinterpret_cast<CVehicleModelInfo *>(&partStereo); CModelInfo::AddVehicleModel(6001);
	gPendingVehSlot = reinterpret_cast<CVehicleModelInfo *>(&partSpoilerA); CModelInfo::AddVehicleModel(6002);
	gPendingVehSlot = reinterpret_cast<CVehicleModelInfo *>(&partNitro); CModelInfo::AddVehicleModel(6003);
	gPendingVehSlot = reinterpret_cast<CVehicleModelInfo *>(&wheelSet4); CModelInfo::AddVehicleModel(6611);
	gPendingVehSlot = reinterpret_cast<CVehicleModelInfo *>(&wheelSet9); CModelInfo::AddVehicleModel(7844);

	for(int k = 0; k < NUM_MODEL_UPGRADES; k++){
		twoColCar.m_anUpgrades[k] = -1;
		fourColCar.m_anUpgrades[k] = -1;
	}
	gTestCarmodsLegacy =
		"mods\n"
		"BR_Sedan, spl_a_b_b\n"
		"end\n"
		"wheel\n"
		"4, wheel_sr1\n"
		"9, wheel_gn5\n"
		"end\n";
	gTestLooseCarmods =
		"mods\n"
		"BR_Sedan, nto_b_l\n"
		"Camper_BR, spl_a_b_b, nto_b_l\n"
		"end\n"
		"wheel\n"
		"9, wheel_gn5\n"
		"end\n";

	CVehicleModelInfo::LoadVehicleUpgrades();
	Check(CVehicleModelInfo::GetNumWheelUpgrades(4) == 1 &&
	      CVehicleModelInfo::GetWheelUpgrade(4, 0) == 6611,
		"wheel set 4 registered");
	Check(CVehicleModelInfo::GetNumWheelUpgrades(9) == 1 &&
	      CVehicleModelInfo::GetWheelUpgrade(9, 0) == 7844,
		"wheel set 9 registered without duplicate from loose carmods.dat");
	Check(twoColCar.m_anUpgrades[0] == 6002 && twoColCar.m_anUpgrades[1] == 6003,
		"LoadVehicleUpgrades merges legacy and loose carmods.dat without overwriting");
	Check(twoColCar.m_anUpgrades[NUM_VEHICLE_UPGRADE_SLOTS] == 6000 &&
	      twoColCar.m_anUpgrades[NUM_VEHICLE_UPGRADE_SLOTS + 1] == 6001,
		"hydralics and stereo slots populated");
	Check(fourColCar.m_anUpgrades[0] == 6002 && fourColCar.m_anUpgrades[1] == 6003,
		"loose CARMODS.DAT also loaded for vehicles absent from carmods-legacy.dat");

	std::puts("VehicleCarcolsTests: ALL PASSED");
	return 0;
}
