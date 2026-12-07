// Tests of SA/BR data/weapon.dat parsing, '%' aim-offset loading
// (ms_WeaponAimOffsets / m_nAimOffsetIndex / extra AssocGroupId lookup),
// '$' skill priority & SA->VC slot/flag/name mapping, '£' melee parsing
// (Latin-1 & UTF-8), and source model ID remapping via CCustomModels.
#include "common.h"
#include "main.h"
#include "FileMgr.h"
#include "ModelInfo.h"
#include "ModelIndices.h"
#include "WeaponInfo.h"
#include "AnimManager.h"
#include "AnimBlendHierarchy.h"
#include "VisibilityPlugins.h"
#ifdef CUSTOM_MODELS
#include "CustomModels.h"
#endif
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

uint8 work_buff[55000];

static void Check(bool ok, const char *why)
{
	if (!ok) {
		std::fprintf(stderr, "WeaponDataTests FAILED: %s\n", why);
		std::abort();
	}
}

static bool Approx(float a, float b, float eps = 1e-4f)
{
	return std::fabs(a - b) <= eps;
}

void re3_log(const char *, const char *, unsigned int, const char *, const char *, ...) {}
void DebugLog(const char *, ...) {}

// Minimal engine stubs for linking WeaponInfo.cpp + WeaponModelInfo.cpp + AnimManager.cpp.
static std::string gVcWeaponDat;
static std::string gArchiveWeaponDat;

void CFileMgr::SetDir(const char *) {}
int CFileMgr::OpenFile(const char *, const char *) { return -1; }
bool CFileMgr::ReadLine(int, char *, int) { return false; }
int CFileMgr::CloseFile(int) { return 0; }
void CFileMgr::ChangeDir(const char *) {}
ssize_t CFileMgr::LoadFile(const char *, uint8 *buf, int maxlen, const char *)
{
	if (gVcWeaponDat.empty())
		return -1;
	ssize_t n = (ssize_t)gVcWeaponDat.size();
	if (n > maxlen)
		return -2;
	std::memcpy(buf, gVcWeaponDat.data(), (size_t)n);
	return n;
}

CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[MODELINFOSIZE];

static CWeaponModelInfo *gPendingWeaponSlot = nil;
CWeaponModelInfo *CModelInfo::AddWeaponModel(int id)
{
	ms_modelInfoPtrs[id] = gPendingWeaponSlot;
	return gPendingWeaponSlot;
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

// Stubs referenced by unreached AnimManager.cpp translation unit functions.
CBaseModelInfo *CModelInfo::GetModelInfo(const char *name, int *idOut)
{
	if (!name) return nil;
	for (int i = 0; i < MODELINFOSIZE; i++) {
		if (ms_modelInfoPtrs[i] &&
		    std::strcmp(ms_modelInfoPtrs[i]->GetModelName(), name) == 0) {
			if (idOut) *idOut = i;
			return ms_modelInfoPtrs[i];
		}
	}
	return nil;
}
void CAnimBlendAssocGroup::DestroyAssociations(void) {}
CAnimBlendAssociation *CAnimBlendAssocGroup::CopyAnimation(const char *) { return nil; }
void CAnimBlendAssocGroup::CreateAssociations(const char *, const char *, const char *, uint32) {}
CAnimBlendAssociation *RpAnimBlendClumpGetFirstAssociation(RpClump *) { return nil; }
CAnimBlendAssociation *RpAnimBlendClumpGetFirstAssociation(RpClump *, uint32) { return nil; }
CAnimBlendAssociation *RpAnimBlendClumpGetAssociation(RpClump *, uint32) { return nil; }
CAnimBlendAssociation *RpAnimBlendGetNextAssociation(CAnimBlendAssociation *) { return nil; }
void RpAnimBlendClumpUpdateAnimations(RpClump *, float, bool) {}
#ifdef CUSTOM_MODELS
bool CCustomModels::ReadCommonDataFile(const char *path, std::vector<uint8> &out)
{
	if (std::strcmp(path, "data/weapon.dat") == 0 && !gArchiveWeaponDat.empty()) {
		out.assign(gArchiveWeaponDat.begin(), gArchiveWeaponDat.end());
		return true;
	}
	return false;
}
int32 CCustomModels::ResolveSourceModelId(int32 sourceId)
{
	if (sourceId == 259) return 5155; // colliding ped slot (HECK2)
	if (sourceId == 346) return 4950;
	if (sourceId == 355) return 4951;
	return -1;
}
int32 CCustomModels::ResolveSourceWeaponModelId(int32 sourceId)
{
	if (sourceId == 346) return 4950;
	if (sourceId == 355) return 4951;
	return -1;
}
#endif

int main(void)
{
	// Register custom BR weapon model slots for resolved source IDs 346 -> 4950 and 355 -> 4951,
	// plus a colliding ped slot 5155 at raw source ID 259 (HECK2 vs VC BrassKnuckle).
	CWeaponModelInfo pistolModel;
	pistolModel.Init();
	pistolModel.SetModelName("colt45");
	CWeaponModelInfo akModel;
	akModel.Init();
	akModel.SetModelName("ak47");
	CWeaponModelInfo nightstickModel;
	nightstickModel.Init();
	nightstickModel.SetModelName("nitestick");
	struct TestModelInfo : public CBaseModelInfo {
		TestModelInfo(ModelInfoType t) : CBaseModelInfo(t) {}
		void DeleteRwObject(void) override {}
		RwObject *CreateInstance(void) override { return nil; }
		RwObject *CreateInstance(RwMatrix *) override { return nil; }
		RwObject *GetRwObject(void) override { return nil; }
	};
	TestModelInfo collidingPedModel(MITYPE_PED);
	collidingPedModel.SetModelName("heck2");
	gPendingWeaponSlot = reinterpret_cast<CWeaponModelInfo *>(&collidingPedModel);
	CModelInfo::AddWeaponModel(5155);
	gPendingWeaponSlot = &pistolModel; CModelInfo::AddWeaponModel(4950);
	gPendingWeaponSlot = &akModel; CModelInfo::AddWeaponModel(4951);
	gPendingWeaponSlot = &nightstickModel; CModelInfo::AddWeaponModel(4952);

	// VC baseline table provides VC-only weapons (M60), BrassKnuckle (259 -> collides with ped 5155),
	// and NightStick (262 -> resolved by name to nitestick at 4952).
	gVcWeaponDat =
		"BrassKnuckle MELEE 1.6 100 100 1 12 0.0 0.5 0.0 0.0 0.0 0.0 0.0 unarmed 0 16 6 0 16 6 99 259 -1 100 1\n"
		"NightStick MELEE 1.6 100 100 1 20 0.0 0.7 0.0 0.0 0.0 0.0 0.0 baseballbat 0 16 6 0 16 6 99 262 -1 100 1\n"
		"Colt45 INSTANT_HIT 30.0 200 1000 17 25 0.0 0.0 0.0 0.0 0.2 0.0 0.1 colt45 6 17 7 6 17 7 99 274 -1 1c0c0 3\n"
		"M60 INSTANT_HIT 80.0 130 1200 100 130 0.0 0.0 0.0 0.0 0.5 0.1 0.2 rifle 11 19 12 11 19 12 99 290 -1 40 7\n"
		"ENDWEAPONDATA\n";

	// SA/BR archive table with BOM, comments, '$', '%', Latin-1 0xA3 & UTF-8 melee, and ENDWEAPONDATA.
	gArchiveWeaponDat = "\xEF\xBB\xBF";
	gArchiveWeaponDat += "# SA/BR weapon table fixture\r\n";
	gArchiveWeaponDat += "; semicolon comment\r\n";
	// PISTOL with STD (skill=1), POOR (skill=0), PRO (skill=2), COP (skill=3): STD must win!
	gArchiveWeaponDat += "$ PISTOL INSTANT_HIT 25.0 35.0 346 -1 2 colt45 17 28 0.25 0.05 0.09 1 40 1.0 1.0 6 17 7 6 17 7 99 3033\r\n";
	gArchiveWeaponDat += "$ PISTOL INSTANT_HIT 25.0 30.0 346 -1 2 colt45pro 34 25 0.25 0.05 0.09 2 999 1.25 1.0 6 17 7 6 17 7 99 3833\r\n";
	gArchiveWeaponDat += "$ PISTOL INSTANT_HIT 25.0 35.0 346 -1 2 colt_cop 17 25 0.25 0.05 0.09 3 0 1.0 1.0 6 17 7 6 17 7 99 3033\r\n";
	// AK47 -> WEAPONTYPE_RUGER, SA slot 5 -> VC WEAPONSLOT_RIFLE (6), model 355 -> 4951.
	gArchiveWeaponDat += "$ AK47 INSTANT_HIT 45.0 70.0 355 -1 5 rifle 30 32 0.78 0.0 0.13 1 40 0.6 1.0 11 19 12 11 19 12 99 3011\r\n";
	// GRENADE -> WEAPONTYPE_GRENADE, SA slot 8 -> VC WEAPONSLOT_PROJECTILE (2), optional speed/radius/lifespan/spread.
	gArchiveWeaponDat += "$ GRENADE PROJECTILE 30.0 40.0 342 -1 8 grenade 1 75 0.0 0.0 0.0 1 0 1.0 1.0 0 15 6 0 15 6 99 100 0.25 -1.0 80.0 1.0\r\n";
	// DETONATOR with SA fireType "USE" and SA slot 12 -> VC WEAPONSLOT_OTHER (9).
	gArchiveWeaponDat += "$ DETONATOR USE 25.0 25.0 364 -1 12 null 1 0 0.0 0.0 0.0 1 0 1.0 1.0 0 10 5 0 10 5 99 0\r\n";
	// Unknown SA-only weapon must NOT overwrite WEAPONTYPE_UNARMED.
	gArchiveWeaponDat += "$ PARACHUTE USE 10.0 10.0 371 -1 11 default 1 0 0.0 0.0 0.0 1 0 1.0 1.0 0 10 5 0 10 5 99 0\r\n";
	// Melee lines: Latin-1 0xA3 for UNARMED, UTF-8 0xC2 0xA3 for KATANA.
	gArchiveWeaponDat += "\xA3 UNARMED MELEE 10.0 1.6 -1 -1 0 UNARMED 4 1 null\r\n";
	gArchiveWeaponDat += "\xC2\xA3 KATANA MELEE 10.0 1.8 339 -1 1 SWORDS 1 1 null\r\n";
	// Aim offsets: '%' for standard PYTHON..SPRAYCAN and extra group 'goggles'.
	gArchiveWeaponDat += "% python 0.18 0.24 0.14 -0.10 10 20 11 21\r\n";
	gArchiveWeaponDat += "% colt45 0.25 0.12 0.20 0.05 12 27 12 27\r\n";
	gArchiveWeaponDat += "% rifle 0.28 0.18 0.22 0.08 15 35 16 36\r\n";
	gArchiveWeaponDat += "% goggles 0.05 0.40 0.02 0.10 0 0 0 0\r\n";
	gArchiveWeaponDat += "% unknown_group 1.0 1.0 1.0 1.0 1 1 1 1\r\n";
	gArchiveWeaponDat += "ENDWEAPONDATA\r\n";
	// Trailing line after ENDWEAPONDATA must be ignored.
	gArchiveWeaponDat += "$ PISTOL INSTANT_HIT 1.0 1.0 -1 -1 2 colt45 1 1 0 0 0 1 0 1 1 1 2 1 1 2 1 9 0\r\n";

	CWeaponInfo::Initialise();

	// 1. Check PISTOL -> WEAPONTYPE_COLT45 (STD skill=1 won over PRO/COP, ENDWEAPONDATA respected).
	const CWeaponInfo *colt = CWeaponInfo::GetWeaponInfo(WEAPONTYPE_COLT45);
	Check(colt->m_eWeaponFire == WEAPON_FIRE_INSTANT_HIT, "PISTOL fire type");
	Check(Approx(colt->m_fRange, 35.0f), "PISTOL weaponRange applied");
	Check(colt->m_nAmountofAmmunition == 17, "PISTOL STD ammo=17 not overwritten by PRO=34");
	Check(colt->m_nDamage == 28, "PISTOL STD damage=28 not overwritten by trailing line");
	Check(colt->m_nWeaponSlot == WEAPONSLOT_HANDGUN, "SA slot 2 mapped to VC WEAPONSLOT_HANDGUN (3)");
	Check(colt->m_AnimToPlay == ANIM_GROUP_COLT45, "colt45 anim group resolved");
	Check(colt->m_nAimOffsetIndex == (uint16)(ANIM_GROUP_COLT45 - ANIM_GROUP_PYTHON),
		"PISTOL m_nAimOffsetIndex matches colt45");
	Check(Approx(colt->GetAimingOffset().AimX, 0.25f) &&
	      Approx(colt->GetAimingOffset().AimZ, 0.12f) &&
	      Approx(colt->GetAimingOffset().DuckX, 0.20f) &&
	      Approx(colt->GetAimingOffset().DuckZ, 0.05f) &&
	      colt->GetAimingOffset().RLoadA == 12 &&
	      colt->GetAimingOffset().CrouchRLoadB == 27,
		"PISTOL GetAimingOffset() matches '%' colt45 row");
	Check(colt->IsFlagSet(WEAPONFLAG_CANAIM) &&
	      colt->IsFlagSet(WEAPONFLAG_CANAIM_WITHARM) &&
	      colt->IsFlagSet(WEAPONFLAG_RELOAD) &&
	      colt->IsFlagSet(WEAPONFLAG_CROUCHFIRE) &&
	      !colt->IsFlagSet(WEAPONFLAG_USE_GRAVITY),
		"SA flags 0x3033 translated to VC WEAPONFLAG_*");
	Check(colt->m_nModelId == 4950 && pistolModel.GetWeaponInfo() == WEAPONTYPE_COLT45,
		"PISTOL source model 346 resolved to 4950 and bound via SetWeaponInfo");

	// 2. Check AK47 -> WEAPONTYPE_RUGER.
	const CWeaponInfo *ak = CWeaponInfo::GetWeaponInfo(WEAPONTYPE_RUGER);
	Check(ak->m_nWeaponSlot == WEAPONSLOT_RIFLE, "SA slot 5 mapped to VC WEAPONSLOT_RIFLE (6)");
	Check(ak->m_AnimToPlay == ANIM_GROUP_RIFLE &&
	      ak->m_nAimOffsetIndex == (uint16)(ANIM_GROUP_RIFLE - ANIM_GROUP_PYTHON),
		"AK47 anim group & aim offset index");
	Check(Approx(ak->GetAimingOffset().AimX, 0.28f) && ak->GetAimingOffset().RLoadB == 35,
		"AK47 GetAimingOffset() matches '%' rifle row");
	Check(ak->m_nModelId == 4951 && akModel.GetWeaponInfo() == WEAPONTYPE_RUGER,
		"AK47 source model 355 resolved to 4951 and bound via SetWeaponInfo");

	// 3. Check GRENADE optional projectile columns and -1 sentinel handling.
	const CWeaponInfo *gren = CWeaponInfo::GetWeaponInfo(WEAPONTYPE_GRENADE);
	Check(gren->m_eWeaponFire == WEAPON_FIRE_PROJECTILE &&
	      gren->m_nWeaponSlot == WEAPONSLOT_PROJECTILE,
		"GRENADE SA slot 8 mapped to VC WEAPONSLOT_PROJECTILE (2)");
	Check(Approx(gren->m_fSpeed, 0.25f) && gren->m_fRadius >= 0.0f &&
	      Approx(gren->m_fLifespan, 80.0f) && Approx(gren->m_fSpread, 1.0f),
		"GRENADE optional projectile fields applied without writing negative radius sentinel");
	Check(gren->IsFlagSet(WEAPONFLAG_THROW) &&
	      gren->IsFlagSet(WEAPONFLAG_USE_GRAVITY) &&
	      gren->IsFlagSet(WEAPONFLAG_EXPLODES),
		"GRENADE flags include THROW, USE_GRAVITY, EXPLODES");

	// 4. Check DETONATOR ("USE" fireType & SA slot 12).
	const CWeaponInfo *det = CWeaponInfo::GetWeaponInfo(WEAPONTYPE_DETONATOR);
	Check(det->m_eWeaponFire == WEAPON_FIRE_INSTANT_HIT &&
	      det->m_nWeaponSlot == WEAPONSLOT_OTHER &&
	      det->IsFlagSet(WEAPONFLAG_ANIMDETONATE),
		"DETONATOR USE fire type and slot 12 mapped cleanly");

	// 5. Check melee lines & unknown SA weapon isolation.
	const CWeaponInfo *unarmed = CWeaponInfo::GetWeaponInfo(WEAPONTYPE_UNARMED);
	Check(unarmed->m_eWeaponFire == WEAPON_FIRE_MELEE &&
	      unarmed->m_nWeaponSlot == WEAPONSLOT_UNARMED &&
	      unarmed->m_AnimToPlay == ANIM_GROUP_MELEE_1 &&
	      unarmed->m_nDamage > 0 && unarmed->m_fRadius > 0.0f,
		"UNARMED Latin-1 melee line parsed and untouched by PARACHUTE");
	// Melee weapon must NOT leak python's ms_WeaponAimOffsets[0]!
	Check(Approx(unarmed->GetAimingOffset().AimX, 0.0f) &&
	      Approx(unarmed->GetAimingOffset().AimZ, 0.0f),
		"UNARMED GetAimingOffset() returns zero instead of python row 0");

	const CWeaponInfo *katana = CWeaponInfo::GetWeaponInfo(WEAPONTYPE_KATANA);
	Check(katana->m_eWeaponFire == WEAPON_FIRE_MELEE &&
	      katana->m_nWeaponSlot == WEAPONSLOT_MELEE &&
	      katana->m_AnimToPlay == ANIM_GROUP_SWORD_1 &&
	      Approx(katana->m_fRange, 1.8f) &&
	      katana->m_nDamage == 40,
		"KATANA UTF-8 melee line parsed with SWORDS -> ANIM_GROUP_SWORD_1");

	// 6. Check extra '%' group outside PYTHON..SPRAYCAN ('goggles' = 32).
	CWeaponInfo extraGoggles = *CWeaponInfo::GetWeaponInfo(WEAPONTYPE_CAMERA);
	extraGoggles.m_AnimToPlay = ANIM_GROUP_GOGGLES;
	Check(Approx(extraGoggles.GetAimingOffset().AimX, 0.05f) &&
	      Approx(extraGoggles.GetAimingOffset().AimZ, 0.40f),
		"extra '%' group outside PYTHON..SPRAYCAN resolved via GetAimingOffset()");

	// 7. Check VC-only weapon from DATA/WEAPON.DAT preserved, non-weapon slot 259 rejected (-1),
	//    and VC ID 262 resolved by model name ("nitestick" -> 4952).
	const CWeaponInfo *m60 = CWeaponInfo::GetWeaponInfo(WEAPONTYPE_M60);
	Check(m60->m_nDamage == 130 && m60->m_nWeaponSlot == WEAPONSLOT_HEAVY && m60->m_nModelId == -1,
		"VC-only M60 baseline retained and missing model resolves to -1");
	const CWeaponInfo *brass = CWeaponInfo::GetWeaponInfo(WEAPONTYPE_BRASSKNUCKLE);
	Check(brass->m_nModelId == -1,
		"BrassKnuckle raw ID 259 must NEVER resolve to colliding ped slot 5155");
	const CWeaponInfo *stick = CWeaponInfo::GetWeaponInfo(WEAPONTYPE_NIGHTSTICK);
	Check(stick->m_nModelId == 4952 && nightstickModel.GetWeaponInfo() == WEAPONTYPE_NIGHTSTICK,
		"NightStick VC ID 262 matched registered nitestick weapon model slot 4952 by name");

	// 8. Check non-asserting lookup on unknown anim group.
	Check(CAnimManager::FindAnimationGroupIdByName("nonexistent_group") == ANIM_GROUP_NONE,
		"FindAnimationGroupIdByName returns ANIM_GROUP_NONE without asserting");

	// 9. Out-of-range GetWeaponInfo must fall back to WEAPONTYPE_UNARMED safely.
	const CWeaponInfo *unarmedFallback = CWeaponInfo::GetWeaponInfo(WEAPONTYPE_UNARMED);
	Check(CWeaponInfo::GetWeaponInfo((eWeaponType)-1) == unarmedFallback &&
	      CWeaponInfo::GetWeaponInfo(WEAPONTYPE_TOTALWEAPONS) == unarmedFallback &&
	      CWeaponInfo::GetWeaponInfo(WEAPONTYPE_UNIDENTIFIED) == unarmedFallback &&
	      CWeaponInfo::GetWeaponInfo((eWeaponType)999) == unarmedFallback,
		"GetWeaponInfo safely clamps out-of-range weapon types to WEAPONTYPE_UNARMED");

	// 10. Check VC 26-col melee animation group aliases (baseball, golfclub, knife, sword, chainsaw)
	//     plus SA '£' melee combo fallbacks (anim2 window + combo flags).
	gVcWeaponDat =
		"GolfClub MELEE 1.8 100 100 1 20 0.0 0.7 0.0 0.0 0.0 0.0 0.0 golfclub 0 16 6 0 16 6 99 261 -1 112000 1\n"
		"Knife MELEE 1.6 100 100 1 25 0.0 0.6 0.0 0.0 0.0 0.0 0.0 knife 0 16 6 0 16 6 99 263 -1 112000 1\n"
		"BaseballBat MELEE 1.8 100 100 1 20 0.0 0.7 0.0 0.0 0.0 0.0 0.0 baseball 0 16 6 0 16 6 99 264 -1 112000 1\n"
		"Katana MELEE 2.0 100 100 1 40 0.0 0.8 0.0 0.0 0.0 0.0 0.0 sword 0 16 6 0 16 6 99 268 -1 112000 1\n"
		"Chainsaw MELEE 1.8 100 100 1 50 0.0 1.0 0.0 0.0 0.0 0.0 0.0 chainsaw 0 18 6 0 18 6 99 269 -1 110200 1\n"
		"ENDWEAPONDATA\n";
	gArchiveWeaponDat = "\xC2\xA3 KATANA MELEE 10.0 1.8 339 -1 1 SWORDS 3 1 null\r\n";
	CWeaponInfo::Initialise();
	Check(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_GOLFCLUB)->m_AnimToPlay == ANIM_GROUP_GCLUB_1,
		"VC golfclub resolves to ANIM_GROUP_GCLUB_1");
	Check(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_KNIFE)->m_AnimToPlay == ANIM_GROUP_KNIFE_1,
		"VC knife resolves to ANIM_GROUP_KNIFE_1");
	Check(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_BASEBALLBAT)->m_AnimToPlay == ANIM_GROUP_BBBAT_1,
		"VC baseball resolves to ANIM_GROUP_BBBAT_1");
	Check(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_CHAINSAW)->m_AnimToPlay == ANIM_GROUP_CSAW_1,
		"VC chainsaw resolves to ANIM_GROUP_CSAW_1");
	const CWeaponInfo *kat2 = CWeaponInfo::GetWeaponInfo(WEAPONTYPE_KATANA);
	Check(kat2->m_AnimToPlay == ANIM_GROUP_SWORD_1 &&
	      kat2->m_fAnim2LoopEnd > 0.0f &&
	      kat2->IsFlagSet(WEAPONFLAG_FIGHTMODE | WEAPONFLAG_USE_2ND | WEAPONFLAG_FINISH_3RD),
		"SA KATANA melee retains combo window and melee flags");

	std::puts("WeaponDataTests: ALL PASSED");
	return 0;
}
