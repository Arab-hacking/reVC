#include "common.h"
#include "main.h"
#include "FileMgr.h"
#include "ModelInfo.h"
#include "Timer.h"
#include "cTransmission.h"
#include "VehicleTuningHelpers.h"
#include "WeaponCatalogHelpers.h"
#include "WeaponInfo.h"
#include "AnimManager.h"
#include "AnimBlendHierarchy.h"
#include "VisibilityPlugins.h"
#ifdef CUSTOM_MODELS
#include "CustomModels.h"
#endif
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

uint8 work_buff[55000];
float CTimer::ms_fTimeStep = 1.0f;

void re3_log(const char *, const char *, unsigned int, const char *, const char *, ...) {}
void DebugLog(const char *, ...) {}
void CFileMgr::SetDir(const char *) {}
int CFileMgr::OpenFile(const char *, const char *) { return -1; }
bool CFileMgr::ReadLine(int, char *, int) { return false; }
int CFileMgr::CloseFile(int) { return 0; }
void CFileMgr::ChangeDir(const char *) {}
ssize_t CFileMgr::LoadFile(const char *, uint8 *, int, const char *) { return -1; }

CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[MODELINFOSIZE];
CWeaponModelInfo *CModelInfo::AddWeaponModel(int) { return nil; }
CBaseModelInfo *CModelInfo::GetModelInfo(const char *, int *) { return nil; }
CBaseModelInfo::CBaseModelInfo(ModelInfoType type)
{
	m_name[0] = '\0'; m_nKey = 0; m_type = type; m_num2dEffects = 0;
	m_bOwnsColModel = false; m_colModel = nil; m_2dEffectsID = -1;
	m_objectId = -1; m_refCount = 0; m_txdSlot = -1;
	m_nVehicleMod = VEHICLE_MOD_NONE; m_bUsesVehDummy = false;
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
void CSimpleModelInfo::Init(void) {}
void CSimpleModelInfo::DeleteRwObject(void) {}
RwObject *CSimpleModelInfo::CreateInstance(void) { return nil; }
RwObject *CSimpleModelInfo::CreateInstance(RwMatrix *) { return nil; }
void CSimpleModelInfo::SetAtomic(int, RpAtomic *) {}
void CVisibilityPlugins::SetAtomicRenderCallback(RpAtomic *, RpAtomicCallBackRender) {}
RpAtomic *CVisibilityPlugins::RenderWeaponCB(RpAtomic *a) { return a; }
CAnimBlendHierarchy::CAnimBlendHierarchy()
	: m_hashKey(0), m_pSequences(nil), m_nSeqCount(0), m_bIsCompressed(false),
	  m_bKeepCompressed(false), m_nAnimBlockId(-1), m_fTotalTime(0.0f), m_Link(nil) {}
CAnimBlendHierarchy::~CAnimBlendHierarchy() {}
void CAnimBlendAssocGroup::DestroyAssociations(void) {}
CAnimBlendAssociation *CAnimBlendAssocGroup::CopyAnimation(const char *) { return nil; }
void CAnimBlendAssocGroup::CreateAssociations(const char *, const char *, const char *, uint32) {}
CAnimBlendAssociation *RpAnimBlendClumpGetFirstAssociation(RpClump *) { return nil; }
CAnimBlendAssociation *RpAnimBlendClumpGetFirstAssociation(RpClump *, uint32) { return nil; }
CAnimBlendAssociation *RpAnimBlendClumpGetAssociation(RpClump *, uint32) { return nil; }
CAnimBlendAssociation *RpAnimBlendGetNextAssociation(CAnimBlendAssociation *) { return nil; }
void RpAnimBlendClumpUpdateAnimations(RpClump *, float, bool) {}
#ifdef CUSTOM_MODELS
bool CCustomModels::ReadCommonDataFile(const char *, std::vector<uint8> &) { return false; }
int32 CCustomModels::ResolveSourceModelId(int32) { return -1; }
int32 CCustomModels::ResolveSourceWeaponModelId(int32) { return -1; }
#endif

static void Check(bool cond, const char *msg)
{
	if(!cond){
		std::fprintf(stderr, "VehicleTuningAndWeaponsTests FAILED: %s\n", msg);
		std::abort();
	}
}

static void CheckNear(float got, float want, const char *msg)
{
	if(!(std::fabs(got - want) < 1e-5f)){
		std::fprintf(stderr, "VehicleTuningAndWeaponsTests FAILED: %s (got %.6f, want %.6f)\n", msg, got, want);
		std::abort();
	}
}

static void TestNitroPhysicsAndGasFallback(void)
{
	Check(ComputeAutomobileTransmissionCheat(false, false) == CHEAT_HANDLING_NONE, "no nitro, no grip");
	Check(ComputeAutomobileTransmissionCheat(false, true) == CHEAT_HANDLING_PERFECT, "grip cheat without nitro");
	Check(ComputeAutomobileTransmissionCheat(true, false) == CHEAT_HANDLING_NITROS, "nitro enables CHEAT_HANDLING_NITROS");
	Check(ComputeAutomobileTransmissionCheat(true, true) == CHEAT_HANDLING_NITROS, "nitro overrides grip cheat");

	CheckNear(ComputeNitroDriveGasPedal(true, 0.0f, 0.0f), 1.0f, "nitro delivers full forward throttle from idle");
	CheckNear(ComputeNitroDriveGasPedal(true, 0.4f, 0.0f), 1.0f, "nitro boosts partial throttle to full");
	CheckNear(ComputeNitroDriveGasPedal(true, 0.0f, 0.5f), 0.0f, "braking cancels forward nitro gas override");
	CheckNear(ComputeNitroDriveGasPedal(true, -0.8f, 0.0f), -0.8f, "reverse throttle stays negative");
	CheckNear(ComputeNitroDriveGasPedal(false, 0.25f, 0.0f), 0.25f, "inactive nitro preserves throttle");

	cTransmission t;
	std::memset(&t, 0, sizeof(t));
	t.m_nNumberOfGears = 5;
	t.m_nDriveType = 'R';
	t.m_nEngineType = 'P';
	t.m_fEngineAcceleration = 0.02f;
	t.m_fEngineInertia = 10.0f;
	t.m_fMaxVelocity = 1.0f;
	t.m_fMaxReverseVelocity = -0.2f;
	t.InitGearRatios();

	uint8 gear = 1;
	float count = 0.0f;
	float normalAccel = t.CalculateDriveAcceleration(
		ComputeNitroDriveGasPedal(false, 1.0f, 0.0f), gear, count, 0.0f,
		nil, nil, true, ComputeAutomobileTransmissionCheat(false, false));

	gear = 1;
	float nitroIdleAccel = t.CalculateDriveAcceleration(
		ComputeNitroDriveGasPedal(true, 0.0f, 0.0f), gear, count, 0.0f,
		nil, nil, true, ComputeAutomobileTransmissionCheat(true, false));

	CheckNear(normalAccel, 0.032f, "baseline first gear acceleration");
	CheckNear(nitroIdleAccel, 0.064f, "nitro doubles drive acceleration even without gas key held");
}

static void TestHydraulicsFlagsAndTiltInput(void)
{
	const int32 voodoo = 142;
	const int32 infernus = 141;

	Check(HasVehicleHydraulicsActive(voodoo, voodoo, false), "Voodoo has hydraulics natively");
	Check(!HasVehicleHydraulicsActive(infernus, voodoo, false), "Infernus without hydraulics");
	Check(HasVehicleHydraulicsActive(infernus, voodoo, true), "Infernus with installed hydraulics");

	Check(ShouldPlayPlainVehicleHorn(infernus, voodoo, false, false, false), "stock non-hydraulic car plays horn");
	Check(!ShouldPlayPlainVehicleHorn(voodoo, voodoo, false, false, false), "Voodoo skips plain horn");
	Check(!ShouldPlayPlainVehicleHorn(infernus, voodoo, true, false, false), "installed hydraulics suppress plain horn");
	Check(!ShouldPlayPlainVehicleHorn(infernus, voodoo, false, true, false), "cheat3 suppresses plain horn");
	Check(!ShouldPlayPlainVehicleHorn(infernus, voodoo, false, false, true), "carHasNitro suppresses plain horn");

	float rear = 0.0f, right = 0.0f;
	CombineHydraulicTiltAxes(128, -128, false, true, false, true, rear, right);
	CheckNear(rear, 1.0f, "turret stick Y takes priority over fallback keys");
	CheckNear(right, -1.0f, "turret stick X takes priority over fallback keys");

	CombineHydraulicTiltAxes(0, 0, true, false, false, true, rear, right);
	CheckNear(rear, 1.0f, "PC fallback I raises rear / tilts up");
	CheckNear(right, 1.0f, "PC fallback L tilts right");

	CombineHydraulicTiltAxes(0, 0, false, true, true, false, rear, right);
	CheckNear(rear, -1.0f, "PC fallback K tilts down");
	CheckNear(right, -1.0f, "PC fallback J tilts left");

	CombineHydraulicTiltAxes(0, 0, true, true, true, true, rear, right);
	CheckNear(rear, 0.0f, "opposing vertical keys cancel cleanly");
	CheckNear(right, 0.0f, "opposing horizontal keys cancel cleanly");
}

static void TestTuningCatalogBuilder(void)
{
	int16 modelUpgrades[8] = { 1001, 1002, 1001, 1050, 9999, -1, 1008, -1 };
	std::vector<int32> brExtra = { 1002, 1088, 1025 };
	int16 installed[18];
	for(int i = 0; i < 18; i++)
		installed[i] = -1;
	installed[2] = 1002;  // second spoiler already fitted
	installed[13] = 1099; // externally fitted exhaust not listed in modelUpgrades

	auto resolve = [](int32 partId, int32 &outSlot, std::string &outName) -> bool {
		switch(partId){
		case 1001: outSlot = 2; outName = "spl_a"; return true;
		case 1002: outSlot = 2; outName = "spl_b"; return true;
		case 1050: outSlot = 7; outName = "rf_a"; return true;
		case 1008: outSlot = 8; outName = "nto_b_s"; return true;
		case 1088: outSlot = 14; outName = "fbmp_a"; return true;
		case 1025: outSlot = 12; outName = "wheel_or1"; return true;
		case 1099: outSlot = 13; outName = "exh_ext"; return true;
		default: return false; // 9999 incompatible
		}
	};

	std::vector<VehicleTuningSlotCatalog> catalog = BuildVehicleTuningCatalog(
		modelUpgrades, 8, brExtra, installed, 18, resolve);

	Check(catalog.size() == 6, "catalog collects 6 distinct populated slots");
	Check(catalog[0].slot == 2 && catalog[0].slotName == "Spoiler", "slot 2 Spoiler");
	Check(catalog[0].parts.size() == 2, "spoiler duplicates removed");
	Check(catalog[0].selectedOption == 2, "active installed part in slot 2 selected");

	// Slot 13 (exhaust) had only externally fitted part 1099
	bool foundExternalExhaust = false;
	for(size_t i = 0; i < catalog.size(); i++){
		if(catalog[i].slot == 13){
			foundExternalExhaust = true;
			Check(catalog[i].parts.size() == 1 && catalog[i].parts[0].modelId == 1099, "external installed part preserved");
			Check(catalog[i].selectedOption == 1, "external part marked active");
		}
	}
	Check(foundExternalExhaust, "externally installed slot included");

	std::vector<int32> installAll = CollectFirstPartPerSlotForInstallAll(catalog);
	Check(installAll.size() == catalog.size(), "install-all emits one part per populated slot");
	Check(installAll[0] == 1001, "install-all picks first option for Spoiler");
}

static void TestWeaponCatalogAndStreamingPlan(void)
{
	Check(!IsSelectablePlayerWeapon(WEAPONTYPE_UNARMED), "Unarmed excluded");
	Check(!IsSelectablePlayerWeapon(WEAPONTYPE_ROCKET), "Projectile Rocket excluded");
	Check(!IsSelectablePlayerWeapon(WEAPONTYPE_HELICANNON), "HeliCannon excluded");
	Check(!IsSelectablePlayerWeapon((eWeaponType)-1), "negative weapon excluded");
	Check(!IsSelectablePlayerWeapon(WEAPONTYPE_TOTALWEAPONS), "out-of-range weapon excluded");
	Check(IsSelectablePlayerWeapon(WEAPONTYPE_COLT45), "Colt45 selectable");
	Check(IsSelectablePlayerWeapon(WEAPONTYPE_MINIGUN), "Minigun selectable");
	Check(IsSelectablePlayerWeapon(WEAPONTYPE_CAMERA), "Camera selectable");

	std::vector<eWeaponType> allWeapons = GetSelectablePlayerWeaponTypes();
	Check(allWeapons.size() == 34, "34 selectable handheld weapons in VC");

	Check(ResolveRequestedWeaponAmmo(WEAPONSLOT_MELEE, 0) == 1, "melee ammo clamps >= 1");
	Check(ResolveRequestedWeaponAmmo(WEAPONSLOT_RIFLE, -5) == 1, "negative ammo clamps to 1");
	Check(ResolveRequestedWeaponAmmo(WEAPONSLOT_RIFLE, 250000) == 99999, "ammo caps at 99999");

	Check(ShouldEquipWeaponNow(WEAPONSLOT_RIFLE, false), "rifle equipped immediately on foot");
	Check(!ShouldEquipWeaponNow(WEAPONSLOT_RIFLE, true), "rifle not forced equipped in vehicle");
	Check(ShouldEquipWeaponNow(WEAPONSLOT_SUBMACHINEGUN, true), "SMG equipped in vehicle for drive-by");

	std::vector<int32> models;
	CollectWeaponModelsToPreload(289, 290, WEAPONTYPE_MINIGUN, 291, models);
	Check(models.size() == 2 && models[0] == 289 && models[1] == 290, "minigun preloads primary and barrel model");

	CollectWeaponModelsToPreload(270, -1, WEAPONTYPE_DETONATOR_GRENADE, 291, models);
	Check(models.size() == 2 && models[0] == 270 && models[1] == 291, "detonator grenade also preloads MI_BOMB");

	CollectWeaponModelsToPreload(270, 270, WEAPONTYPE_COLT45, 291, models);
	Check(models.size() == 1 && models[0] == 270, "duplicate weapon model ids deduplicated");

	std::vector<eWeaponType> arsenal = GetBestArsenalPerSlot();
	Check(arsenal.size() == 8, "best arsenal gives 8 slot weapons");
	for(size_t i = 0; i < arsenal.size(); i++)
		Check(IsSelectablePlayerWeapon(arsenal[i]), "arsenal entry selectable");

	CWeaponInfo::Initialise();
	Check(std::strcmp(CWeaponInfo::GetWeaponName(WEAPONTYPE_COLT45), "Colt45") == 0, "GetWeaponName Colt45");
	Check(std::strcmp(CWeaponInfo::GetWeaponName(WEAPONTYPE_MINIGUN), "Minigun") == 0, "GetWeaponName Minigun");
	Check(std::strcmp(CWeaponInfo::GetWeaponName((eWeaponType)999), "Unknown") == 0, "GetWeaponName out of bounds");
	CWeaponInfo::Shutdown();
}

#include "CustomWorldFormat.h"

static void TestParseWeaponIdeFormats(void)
{
	const char *ide =
		"weap\n"
		"331, brassknuckle, 50.0\n"
		"346, colt45, colt45_txd, colt45, 1, 60.0\n"
		"end\n";
	std::vector<customworld::Model> models;
	customworld::Stats stats = customworld::ParseIde(
		(const unsigned char *)ide, std::strlen(ide),
		[&](const customworld::Model &m) { models.push_back(m); });
	Check(stats.rejected == 0 && models.size() == 2, "both 3-col and 6-col weapon IDE lines parsed");
	Check(models[0].id == 331 && models[0].name == "brassknuckle" && models[0].txd == "brassknuckle",
		"3-col BR weapon IDE parsed");
	Check(models[1].id == 346 && models[1].name == "colt45" && models[1].txd == "colt45_txd" &&
	      models[1].anim == "colt45" && std::fabs(models[1].distance - 60.0f) < 1e-3f,
		"6-col SA weapon IDE parsed");
}

static void TestExtraBpcWeaponCatalogInference(void)
{
	std::set<int32> boundModelIds;
	boundModelIds.insert(274); // colt45 already bound
	boundModelIds.insert(280); // m4 already bound

	std::set<std::string> existingNames;
	existingNames.insert("colt45");
	existingNames.insert("m4");

	std::vector<ExtraWeaponModelDesc> extras;
	extras.push_back({ 274, "colt45", "colt45" });          // duplicate bound modelId -> skipped
	extras.push_back({ 273, "missile", "rocketla" });       // internal helper -> skipped
	extras.push_back({ 294, "minigun2", "minigun" });       // internal helper -> skipped
	extras.push_back({ 291, "bomb", "bomb" });              // internal helper -> skipped
	extras.push_back({ 4901, "shovel", "ped" });
	extras.push_back({ 4902, "poolcue", "ped" });
	extras.push_back({ 4903, "cuntgun", "rifle" });
	extras.push_back({ 4904, "spraycan", "spraycan" });
	extras.push_back({ 4905, "fire_ex", "flame" });
	extras.push_back({ 4906, "heatseek", "rocket" });
	extras.push_back({ 4907, "ak74", "rifle" });
	extras.push_back({ 4908, "glock17", "colt45" });

	std::vector<WeaponCatalogEntry> catalog;
	AppendExtraWeaponCatalogEntries(boundModelIds, existingNames, extras, catalog);
	Check(catalog.size() == 8, "all 8 extra common.bpc weap models appended without duplicates or helpers");

	auto findByName = [&](const char *nm) -> const WeaponCatalogEntry* {
		for(size_t i = 0; i < catalog.size(); i++)
			if(catalog[i].name == nm) return &catalog[i];
		return nil;
	};
	Check(findByName("ak74") && findByName("ak74")->weaponType == WEAPONTYPE_RUGER, "ak74 inferred as rifle");
	Check(findByName("cuntgun") && findByName("cuntgun")->weaponType == WEAPONTYPE_RUGER, "cuntgun inferred as rifle");
	Check(findByName("glock17") && findByName("glock17")->weaponType == WEAPONTYPE_COLT45, "glock17 inferred as handgun");
	Check(findByName("heatseek") && findByName("heatseek")->weaponType == WEAPONTYPE_ROCKETLAUNCHER, "heatseek inferred as rocketlauncher");
	Check(findByName("spraycan") && findByName("spraycan")->weaponType == WEAPONTYPE_FLAMETHROWER, "spraycan inferred as area effect");
	Check(findByName("fire_ex") && findByName("fire_ex")->weaponType == WEAPONTYPE_FLAMETHROWER, "fire_ex inferred as area effect");
	Check(findByName("shovel") && findByName("shovel")->weaponType == WEAPONTYPE_BASEBALLBAT, "shovel inferred as melee");
	Check(findByName("poolcue") && findByName("poolcue")->weaponType == WEAPONTYPE_BASEBALLBAT, "poolcue inferred as melee");
}

int main(void)
{
	TestNitroPhysicsAndGasFallback();
	TestHydraulicsFlagsAndTiltInput();
	TestTuningCatalogBuilder();
	TestWeaponCatalogAndStreamingPlan();
	TestParseWeaponIdeFormats();
	TestExtraBpcWeaponCatalogInference();
	std::printf("VehicleTuningAndWeaponsTests: ALL PASSED\n");
	return 0;
}
