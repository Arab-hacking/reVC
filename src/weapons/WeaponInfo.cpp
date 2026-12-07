#include "common.h"

#include <cctype>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "main.h"
#include "FileMgr.h"
#include "WeaponInfo.h"
#include "AnimManager.h"
#include "AnimBlendAssociation.h"
#include "Weapon.h"
#include "ModelInfo.h"
#include "ModelIndices.h"
#ifdef CUSTOM_MODELS
#include "CustomModels.h"
#endif

uint16 CWeaponInfo::ms_aReloadSampleTime[WEAPONTYPE_TOTALWEAPONS] =
{
	0,			// UNARMED
	0,
	0,
	0,
	0,
	0,
	0,
	0,
	0,
	0,
	0,
	0,
	0,			// GRENADE
	0,			// DETONATEGRENADE
	0,			// TEARGAS
	0,			// MOLOTOV
	0,			// ROCKET
	250,		// COLT45
	250,		// PYTHON
	150,		// SHOTGUN
	650,		// SPAS12 SHOTGUN
	650,		// STUBBY SHOTGUN
	400,		// TEC9
	400,		// UZIhec
	400,		// SILENCED_INGRAM
	400,		// MP5
	300,		// M16
	300,		// AK47
	423,		// SNIPERRIFLE
	423,		// LASERSCOPE
	400,		// ROCKETLAUNCHER
	0,			// FLAMETHROWER
	0,			// M60
	0,			// MINIGUN
	0,			// DETONATOR
	0,			// HELICANNON
	0			// CAMERA
};

// Yeah...
int32 CWeaponInfo::ms_aMaxAmmoForWeapon[WEAPONTYPE_TOTALWEAPONS] =
{
	-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
	-1, -1, -1, -1, -1, -1, -1, -1, -1
};

CWeaponInfo aWeaponInfo[WEAPONTYPE_TOTALWEAPONS];
// SA CWeaponInfo::ms_WeaponAimOffsets (0xC8A8A8). Zero-initialised here and
// filled from the '%' lines of weapon.dat by LoadWeaponData, exactly as SA does.
CWeaponInfo::tAnimAimOffsets CWeaponInfo::ms_WeaponAimOffsets[ANIM_GROUP_SPRAYCAN + 1 - ANIM_GROUP_PYTHON];

namespace {

struct ExtraAimOffsetEntry {
	AssocGroupId groupId;
	CWeaponInfo::tAnimAimOffsets offsets;
};

std::vector<ExtraAimOffsetEntry> s_extraAimOffsets;

bool StrIEquals(const char *a, const char *b)
{
	if (!a || !b) return false;
	while (*a && *b) {
		if (std::tolower((unsigned char)*a) != std::tolower((unsigned char)*b))
			return false;
		a++;
		b++;
	}
	return *a == '\0' && *b == '\0';
}

int ClampInt(int v, int lo, int hi)
{
	if (v < lo) return lo;
	if (v > hi) return hi;
	return v;
}

int MapSaWeaponSlot(int saSlot)
{
	switch (saSlot) {
	case 0: return WEAPONSLOT_UNARMED;
	case 1: return WEAPONSLOT_MELEE;
	case 2: return WEAPONSLOT_HANDGUN;
	case 3: return WEAPONSLOT_SHOTGUN;
	case 4: return WEAPONSLOT_SUBMACHINEGUN;
	case 5: return WEAPONSLOT_RIFLE;
	case 6: return WEAPONSLOT_SNIPER;
	case 7: return WEAPONSLOT_HEAVY;
	case 8: return WEAPONSLOT_PROJECTILE;
	case 9:
	case 11:
	case 12: return WEAPONSLOT_OTHER;
	case 10: return WEAPONSLOT_MELEE;
	default: return -1;
	}
}

uint32 TranslateSaFlags(int weaponType, eWeaponFire fireType, uint32 saFlags, uint32 existingVcFlags)
{
	uint32 vcFlags = 0;

	if (saFlags & 0x00001) vcFlags |= WEAPONFLAG_CANAIM;
	if (saFlags & 0x00002) vcFlags |= WEAPONFLAG_CANAIM_WITHARM;
	if (saFlags & 0x00004) vcFlags |= WEAPONFLAG_1ST_PERSON;
	if (saFlags & 0x00100) vcFlags |= WEAPONFLAG_THROW;
	if (saFlags & 0x00200) vcFlags |= WEAPONFLAG_HEAVY;
	if (saFlags & 0x01000) vcFlags |= WEAPONFLAG_RELOAD;
	if (saFlags & 0x02000) vcFlags |= WEAPONFLAG_CROUCHFIRE;
	if (saFlags & 0x04000) vcFlags |= WEAPONFLAG_RELOAD_LOOP2START;
	if (saFlags & 0x10000) vcFlags |= WEAPONFLAG_SLOWS_DOWN;
	if (saFlags & 0x20000) vcFlags |= WEAPONFLAG_RAND_SPEED;
	if (saFlags & 0x40000) vcFlags |= WEAPONFLAG_EXPANDS;

	// SA omits some VC-era projectile/detonator flags from weapon.dat bitfields.
	if (fireType == WEAPON_FIRE_PROJECTILE) {
		if (weaponType == WEAPONTYPE_GRENADE ||
		    weaponType == WEAPONTYPE_MOLOTOV ||
		    weaponType == WEAPONTYPE_DETONATOR_GRENADE)
			vcFlags |= WEAPONFLAG_USE_GRAVITY | WEAPONFLAG_EXPLODES;
		else if (weaponType == WEAPONTYPE_TEARGAS)
			vcFlags |= WEAPONFLAG_USE_GRAVITY | WEAPONFLAG_DISSIPATES;
		else if (weaponType == WEAPONTYPE_ROCKET)
			vcFlags |= WEAPONFLAG_EXPLODES;
	} else if (weaponType == WEAPONTYPE_ROCKETLAUNCHER) {
		vcFlags |= WEAPONFLAG_EXPLODES;
	} else if (weaponType == WEAPONTYPE_FLAMETHROWER) {
		vcFlags |= WEAPONFLAG_DISSIPATES;
	} else if (weaponType == WEAPONTYPE_DETONATOR) {
		vcFlags |= WEAPONFLAG_ANIMDETONATE;
	}

	const uint32 preservedVcAnimFlags =
		WEAPONFLAG_USE_2ND | WEAPONFLAG_GROUND_2ND |
		WEAPONFLAG_FINISH_3RD | WEAPONFLAG_COP3_RD |
		WEAPONFLAG_GROUND_3RD | WEAPONFLAG_PARTIALATTACK;
	vcFlags |= (existingVcFlags & preservedVcAnimFlags);
	return vcFlags;
}

AssocGroupId ResolveWeaponAnimGroup(const char *name, bool isMeleeCombo)
{
	if (!name || !name[0])
		return ANIM_GROUP_NONE;
	if (StrIEquals(name, "null"))
		return isMeleeCombo ? ANIM_GROUP_MELEE_1 : ANIM_GROUP_DEFAULT;

	AssocGroupId found = CAnimManager::FindAnimationGroupIdByName(name);
	if (found != ANIM_GROUP_NONE)
		return found;

	if (StrIEquals(name, "UNARMED") || StrIEquals(name, "MELEE")) return ANIM_GROUP_MELEE_1;
	if (StrIEquals(name, "BASEBALL") || StrIEquals(name, "BASEBALLBAT") ||
	    StrIEquals(name, "BBALLBAT") || StrIEquals(name, "BAT") || StrIEquals(name, "BBBAT"))
		return ANIM_GROUP_BBBAT_1;
	if (StrIEquals(name, "GOLFCLUB")) return ANIM_GROUP_GCLUB_1;
	if (StrIEquals(name, "KNIFE")) return ANIM_GROUP_KNIFE_1;
	if (StrIEquals(name, "SWORDS") || StrIEquals(name, "SWORD") || StrIEquals(name, "KATANA"))
		return ANIM_GROUP_SWORD_1;
	if (StrIEquals(name, "CHAINSAW") || StrIEquals(name, "CSAW")) return ANIM_GROUP_CSAW_1;
	if (StrIEquals(name, "DILDO")) return ANIM_GROUP_DILDO_1;
	if (StrIEquals(name, "FLOWERS")) return ANIM_GROUP_FLOWERS_1;
	if (StrIEquals(name, "KICK_STD")) return ANIM_GROUP_KICK_STD;
	if (StrIEquals(name, "PISTOL_WHIP") || StrIEquals(name, "PISTLWHP")) return ANIM_GROUP_PISTLWHP;
	if (StrIEquals(name, "PISTOL")) return ANIM_GROUP_COLT45;
	if (StrIEquals(name, "DESERT_EAGLE")) return ANIM_GROUP_PYTHON;
	if (StrIEquals(name, "AK47") || StrIEquals(name, "M4") || StrIEquals(name, "RUGER"))
		return ANIM_GROUP_RIFLE;
	if (StrIEquals(name, "TEC") || StrIEquals(name, "TEC9")) return ANIM_GROUP_UZI;
	if (StrIEquals(name, "SCREWDRV") || StrIEquals(name, "SCREWDRIVER")) return ANIM_GROUP_MELEE_1;
	if (StrIEquals(name, "ROCKETLA")) return ANIM_GROUP_ROCKET;
	return ANIM_GROUP_NONE;
}

int FindWeaponModelByTypeName(int weaponType, bool primaryModel)
{
	const char *candidates[4] = { nil, nil, nil, nil };
	if (primaryModel) {
		switch (weaponType) {
		case WEAPONTYPE_BRASSKNUCKLE:    candidates[0] = "brassknuckle"; candidates[1] = "knuckle"; break;
		case WEAPONTYPE_SCREWDRIVER:     candidates[0] = "screwdriver"; break;
		case WEAPONTYPE_GOLFCLUB:        candidates[0] = "golfclub"; break;
		case WEAPONTYPE_NIGHTSTICK:      candidates[0] = "nitestick"; candidates[1] = "nightstick"; break;
		case WEAPONTYPE_KNIFE:           candidates[0] = "knifecur"; candidates[1] = "knife"; break;
		case WEAPONTYPE_BASEBALLBAT:     candidates[0] = "bat"; candidates[1] = "baseballbat"; break;
		case WEAPONTYPE_HAMMER:          candidates[0] = "hammer"; break;
		case WEAPONTYPE_CLEAVER:         candidates[0] = "cleaver"; break;
		case WEAPONTYPE_MACHETE:         candidates[0] = "machete"; break;
		case WEAPONTYPE_KATANA:          candidates[0] = "katana"; break;
		case WEAPONTYPE_CHAINSAW:        candidates[0] = "chnsaw"; candidates[1] = "chainsaw"; break;
		case WEAPONTYPE_GRENADE:         candidates[0] = "grenade"; break;
		case WEAPONTYPE_DETONATOR_GRENADE: candidates[0] = "satchel"; candidates[1] = "bomb"; break;
		case WEAPONTYPE_TEARGAS:         candidates[0] = "teargas"; break;
		case WEAPONTYPE_MOLOTOV:         candidates[0] = "molotov"; break;
		case WEAPONTYPE_ROCKET:          candidates[0] = "missile"; break;
		case WEAPONTYPE_COLT45:          candidates[0] = "colt45"; candidates[1] = "pistol"; break;
		case WEAPONTYPE_PYTHON:          candidates[0] = "desert_eagle"; candidates[1] = "python"; break;
		case WEAPONTYPE_SHOTGUN:         candidates[0] = "chromegun"; candidates[1] = "shotgun"; break;
		case WEAPONTYPE_SPAS12_SHOTGUN:  candidates[0] = "shotgspa"; candidates[1] = "spas12"; break;
		case WEAPONTYPE_STUBBY_SHOTGUN:  candidates[0] = "sawnoff"; candidates[1] = "buddyshot"; break;
		case WEAPONTYPE_M4:              candidates[0] = "m4"; break;
		case WEAPONTYPE_TEC9:            candidates[0] = "tec9"; break;
		case WEAPONTYPE_UZI:             candidates[0] = "uzi"; candidates[1] = "micro_uzi"; break;
		case WEAPONTYPE_SILENCED_INGRAM: candidates[0] = "ingramsl"; candidates[1] = "silenced"; break;
		case WEAPONTYPE_MP5:             candidates[0] = "mp5lng"; candidates[1] = "mp5"; break;
		case WEAPONTYPE_RUGER:           candidates[0] = "ak47"; candidates[1] = "ruger"; break;
		case WEAPONTYPE_SNIPERRIFLE:     candidates[0] = "sniper"; break;
		case WEAPONTYPE_LASERSCOPE:      candidates[0] = "laser"; candidates[1] = "sniper"; break;
		case WEAPONTYPE_ROCKETLAUNCHER:  candidates[0] = "rocketla"; break;
		case WEAPONTYPE_FLAMETHROWER:    candidates[0] = "flame"; break;
		case WEAPONTYPE_M60:             candidates[0] = "m60"; break;
		case WEAPONTYPE_MINIGUN:         candidates[0] = "minigun"; break;
		case WEAPONTYPE_CAMERA:          candidates[0] = "camera"; break;
		default: break;
		}
	} else {
		if (weaponType == WEAPONTYPE_MINIGUN)
			candidates[0] = "minigun2";
	}

	for (int i = 0; i < 4 && candidates[i] != nil; i++) {
		int foundId = -1;
		CBaseModelInfo *mi = CModelInfo::GetModelInfo(candidates[i], &foundId);
		if (mi && foundId >= 0 && mi->GetModelType() == MITYPE_WEAPON)
			return foundId;
	}
	return -1;
}

int ResolveAndBindWeaponModel(int rawModelId, int weaponType, bool bindToModel, int existingValidId, int &missingWeaponModels, bool allowSourceRemap)
{
	if (bindToModel && (weaponType == WEAPONTYPE_DETONATOR || weaponType == WEAPONTYPE_HELICANNON))
		return -1;

	auto isWeaponSlot = [](int id) -> CWeaponModelInfo * {
		if (id < 0 || id >= MODELINFOSIZE)
			return nil;
		CBaseModelInfo *mi = CModelInfo::GetModelInfo(id);
		if (mi && mi->GetModelType() == MITYPE_WEAPON)
			return (CWeaponModelInfo *)mi;
		return nil;
	};

	int effectiveId = -1;
#ifdef CUSTOM_MODELS
	if (allowSourceRemap && rawModelId >= 0) {
		int32 mapped = CCustomModels::ResolveSourceWeaponModelId(rawModelId);
		if (isWeaponSlot(mapped) != nil)
			effectiveId = mapped;
	}
#else
	(void)allowSourceRemap;
#endif
	if (effectiveId < 0 && rawModelId >= 0 && isWeaponSlot(rawModelId) != nil)
		effectiveId = rawModelId;
	if (effectiveId < 0 && rawModelId >= 0)
		effectiveId = FindWeaponModelByTypeName(weaponType, bindToModel);

	if (CWeaponModelInfo *wmi = isWeaponSlot(effectiveId)) {
		if (bindToModel)
			wmi->SetWeaponInfo((eWeaponType)weaponType);
		return effectiveId;
	}

	if (bindToModel && weaponType == WEAPONTYPE_DETONATOR_GRENADE && MI_BOMB >= 0) {
		if (CWeaponModelInfo *bombMi = isWeaponSlot(MI_BOMB)) {
			bombMi->SetWeaponInfo((eWeaponType)weaponType);
			return MI_BOMB;
		}
	}

	if (isWeaponSlot(existingValidId) != nil)
		return existingValidId;

	if (bindToModel && rawModelId >= 0)
		missingWeaponModels++;

	// Never store a non-weapon model slot (such as a ped sharing the same raw ID)
	// or an unregistered model index in m_nModelId / m_nModel2Id.
	return -1;
}

void ApplyDefaultMeleeFallbacks(int weaponType, CWeaponInfo &wi)
{
	if (wi.m_nDamage == 0) {
		switch (weaponType) {
		case WEAPONTYPE_UNARMED: wi.m_nDamage = 8; break;
		case WEAPONTYPE_BRASSKNUCKLE: wi.m_nDamage = 12; break;
		case WEAPONTYPE_CHAINSAW: wi.m_nDamage = 50; break;
		case WEAPONTYPE_KATANA: wi.m_nDamage = 40; break;
		case WEAPONTYPE_KNIFE: wi.m_nDamage = 25; break;
		default: wi.m_nDamage = 20; break;
		}
	}
	if (wi.m_fRadius <= 0.0f) {
		switch (weaponType) {
		case WEAPONTYPE_UNARMED:
		case WEAPONTYPE_BRASSKNUCKLE: wi.m_fRadius = 0.5f; break;
		case WEAPONTYPE_KNIFE: wi.m_fRadius = 0.6f; break;
		case WEAPONTYPE_CHAINSAW: wi.m_fRadius = 1.0f; break;
		default: wi.m_fRadius = 0.7f; break;
		}
	}
	if (wi.m_fAnimLoopEnd <= 0.0f) {
		wi.m_fAnimLoopStart = 0.0f;
		wi.m_fAnimLoopEnd = (weaponType == WEAPONTYPE_CHAINSAW) ? (18.0f / 30.0f) : (16.0f / 30.0f);
		wi.m_fAnimFrameFire = 6.0f / 30.0f;
		wi.m_fAnimBreakout = 99.0f / 30.0f;
	}
	if (wi.m_fAnim2LoopEnd <= 0.0f) {
		wi.m_fAnim2LoopStart = wi.m_fAnimLoopStart;
		wi.m_fAnim2LoopEnd = wi.m_fAnimLoopEnd;
		wi.m_fAnim2FrameFire = wi.m_fAnimFrameFire;
	}
	if ((wi.m_Flags & (WEAPONFLAG_FIGHTMODE | WEAPONFLAG_PARTIALATTACK)) == 0) {
		wi.m_Flags = WEAPONFLAG_FIGHTMODE | WEAPONFLAG_PARTIALATTACK;
		if (weaponType != WEAPONTYPE_UNARMED && weaponType != WEAPONTYPE_BRASSKNUCKLE)
			wi.m_Flags |= WEAPONFLAG_GROUND_2ND;
		if (weaponType == WEAPONTYPE_KATANA || weaponType == WEAPONTYPE_KNIFE ||
		    weaponType == WEAPONTYPE_MACHETE || weaponType == WEAPONTYPE_CLEAVER ||
		    weaponType == WEAPONTYPE_BASEBALLBAT || weaponType == WEAPONTYPE_GOLFCLUB)
			wi.m_Flags |= WEAPONFLAG_USE_2ND | WEAPONFLAG_FINISH_3RD;
		if (weaponType == WEAPONTYPE_CHAINSAW)
			wi.m_Flags |= WEAPONFLAG_HEAVY;
	}
}

} // namespace

int
CWeaponInfo::FindWeaponTypeStrict(const char *name)
{
	if (!name || !name[0])
		return -1;
	for (int i = 0; i < WEAPONTYPE_TOTALWEAPONS; i++) {
		if (StrIEquals(CWeaponInfo::ms_aWeaponNames[i], name))
			return i;
	}
	// Map San Andreas / BR weapon.dat identifiers to their VC eWeaponType slots.
	if (StrIEquals(name, "BAT")) return WEAPONTYPE_BASEBALLBAT;
	if (StrIEquals(name, "NITESTICK")) return WEAPONTYPE_NIGHTSTICK;
	if (StrIEquals(name, "KNIFECUR")) return WEAPONTYPE_KNIFE;
	if (StrIEquals(name, "PISTOL")) return WEAPONTYPE_COLT45;
	if (StrIEquals(name, "PISTOL_SILENCED") || StrIEquals(name, "SILENCED")) return WEAPONTYPE_SILENCED_INGRAM;
	if (StrIEquals(name, "DESERT_EAGLE")) return WEAPONTYPE_PYTHON;
	if (StrIEquals(name, "SAWNOFF")) return WEAPONTYPE_STUBBY_SHOTGUN;
	if (StrIEquals(name, "SPAS12")) return WEAPONTYPE_SPAS12_SHOTGUN;
	if (StrIEquals(name, "MICRO_UZI") || StrIEquals(name, "MICROUZI")) return WEAPONTYPE_UZI;
	if (StrIEquals(name, "MP5LNG")) return WEAPONTYPE_MP5;
	if (StrIEquals(name, "AK47")) return WEAPONTYPE_RUGER;
	if (StrIEquals(name, "SNIPER") || StrIEquals(name, "COUNTRYRIFLE") || StrIEquals(name, "RIFLE")) return WEAPONTYPE_SNIPERRIFLE;
	if (StrIEquals(name, "RLAUNCHER") || StrIEquals(name, "RLAUNCHER_HS") || StrIEquals(name, "HEATSEEK")) return WEAPONTYPE_ROCKETLAUNCHER;
	if (StrIEquals(name, "ROCKET_HS")) return WEAPONTYPE_ROCKET;
	if (StrIEquals(name, "FLAME") || StrIEquals(name, "FTHROWER")) return WEAPONTYPE_FLAMETHROWER;
	if (StrIEquals(name, "SATCHEL")) return WEAPONTYPE_DETONATOR_GRENADE;
	return -1;
}

char CWeaponInfo::ms_aWeaponNames[WEAPONTYPE_TOTALWEAPONS][32] =
{
	"Unarmed",
	"BrassKnuckle",
	"ScrewDriver",
	"GolfClub",
	"NightStick",
	"Knife",
	"BaseballBat",
	"Hammer",
	"Cleaver",
	"Machete",
	"Katana",
	"Chainsaw",
	"Grenade",
	"DetonateGrenade",
	"TearGas",
	"Molotov",
	"Rocket",
	"Colt45",
	"Python",
	"Shotgun",
	"Spas12Shotgun",
	"StubbyShotgun",
	"Tec9",
	"Uzi",
	"SilencedIngram",
	"Mp5",
	"m4",
	"Ruger",
	"SniperRifle",
	"LaserScope",
	"RocketLauncher",
	"FlameThrower",
	"M60",
	"Minigun",
	"Detonator",
	"HeliCannon",
	"Camera",
};

const CWeaponInfo::tAnimAimOffsets &
CWeaponInfo::GetAimingOffset(void) const
{
	static const tAnimAimOffsets kZeroAimOffsets = { 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0, 0 };
	if (m_AnimToPlay >= ANIM_GROUP_PYTHON && m_AnimToPlay <= ANIM_GROUP_SPRAYCAN) {
		uint16 idx = m_nAimOffsetIndex;
		if (idx >= ARRAY_SIZE(ms_WeaponAimOffsets))
			idx = (uint16)(m_AnimToPlay - ANIM_GROUP_PYTHON);
		return ms_WeaponAimOffsets[idx];
	}
	for (size_t i = 0; i < s_extraAimOffsets.size(); i++) {
		if (s_extraAimOffsets[i].groupId == m_AnimToPlay)
			return s_extraAimOffsets[i].offsets;
	}
	return kZeroAimOffsets;
}

CWeaponInfo*
CWeaponInfo::GetWeaponInfo(eWeaponType weaponType)
{
	if (weaponType < 0 || weaponType >= WEAPONTYPE_TOTALWEAPONS)
		return &aWeaponInfo[WEAPONTYPE_UNARMED];
	return &aWeaponInfo[weaponType];
}

void
CWeaponInfo::Initialise(void)
{
	debug("Initialising CWeaponInfo...\n");
	for (int i = 0; i < WEAPONTYPE_TOTALWEAPONS; i++) {
		aWeaponInfo[i].m_eWeaponFire = WEAPON_FIRE_INSTANT_HIT;
		aWeaponInfo[i].m_fRange = 0.0f;
		aWeaponInfo[i].m_nFiringRate = 0;
		aWeaponInfo[i].m_nReload = 0;
		aWeaponInfo[i].m_nAmountofAmmunition = 0;
		aWeaponInfo[i].m_nDamage = 0;
		aWeaponInfo[i].m_fSpeed = 0.0f;
		aWeaponInfo[i].m_fRadius = 0.0f;
		aWeaponInfo[i].m_fLifespan = 0.0f;
		aWeaponInfo[i].m_fSpread = 0.0f;
		aWeaponInfo[i].m_vecFireOffset = CVector(0.0f, 0.0f, 0.0f);
		aWeaponInfo[i].m_AnimToPlay = ANIM_GROUP_MELEE_1;
		aWeaponInfo[i].m_fAnimLoopStart = 0.0f;
		aWeaponInfo[i].m_fAnimLoopEnd = 0.0f;
		aWeaponInfo[i].m_fAnimFrameFire = 0.0f;
		aWeaponInfo[i].m_fAnim2LoopStart = 0.0f;
		aWeaponInfo[i].m_fAnim2LoopEnd = 0.0f;
		aWeaponInfo[i].m_fAnim2FrameFire = 0.0f;
		aWeaponInfo[i].m_fAnimBreakout = 0.0f;
		aWeaponInfo[i].m_nModelId = -1;
		aWeaponInfo[i].m_nModel2Id = -1;
		aWeaponInfo[i].m_Flags = WEAPONFLAG_USE_GRAVITY | WEAPONFLAG_SLOWS_DOWN | WEAPONFLAG_RAND_SPEED | WEAPONFLAG_EXPANDS | WEAPONFLAG_EXPLODES;
		aWeaponInfo[i].m_nWeaponSlot = WEAPONSLOT_UNARMED;
		aWeaponInfo[i].m_nAimOffsetIndex = 0;
	}

	// SA zeroes the whole aim-offset table in CWeaponInfo::Initialise before
	// weapon.dat is read, so a weapon that never gets a '%' row aims from the
	// ped's origin rather than from garbage.
	for (size_t i = 0; i < ARRAY_SIZE(ms_WeaponAimOffsets); i++) {
		ms_WeaponAimOffsets[i].AimX = 0.0f;
		ms_WeaponAimOffsets[i].AimZ = 0.0f;
		ms_WeaponAimOffsets[i].DuckX = 0.0f;
		ms_WeaponAimOffsets[i].DuckZ = 0.0f;
		ms_WeaponAimOffsets[i].RLoadA = 0;
		ms_WeaponAimOffsets[i].RLoadB = 0;
		ms_WeaponAimOffsets[i].CrouchRLoadA = 0;
		ms_WeaponAimOffsets[i].CrouchRLoadB = 0;
	}
	s_extraAimOffsets.clear();

	debug("Loading weapon data...\n");
	LoadWeaponData();
	debug("CWeaponInfo ready\n");
}

bool
CWeaponInfo::ParseWeaponData(const char *data, size_t size)
{
	if (!data || size == 0)
		return false;

	bool hasStdSkill[WEAPONTYPE_TOTALWEAPONS] = {};
	int missingWeaponModels = 0;
	bool firstLine = true;

	for (size_t bp = 0; bp < size;) {
		size_t end = bp;
		while (end < size && data[end] != '\n')
			end++;
		std::string line(data + bp, end - bp);
		bp = end + (end < size ? 1 : 0);

		if (firstLine) {
			firstLine = false;
			if (line.size() >= 3 &&
			    (uint8)line[0] == 0xEF && (uint8)line[1] == 0xBB && (uint8)line[2] == 0xBF)
				line.erase(0, 3);
		}

		// Strip comments (#, ;, //) and trailing whitespace/CR.
		size_t comment = line.find('#');
		size_t semi = line.find(';');
		if (semi != std::string::npos && (comment == std::string::npos || semi < comment))
			comment = semi;
		size_t slash = line.find("//");
		if (slash != std::string::npos && (comment == std::string::npos || slash < comment))
			comment = slash;
		if (comment != std::string::npos)
			line.resize(comment);

		size_t lp = 0;
		while (lp < line.size() &&
		       (line[lp] == ' ' || line[lp] == '\t' || line[lp] == '\r'))
			lp++;
		if (lp >= line.size())
			continue;

		const char *p = line.c_str() + lp;
		if (strncmp(p, "ENDWEAPONDATA", 13) == 0)
			break;

		// 1. '%' aim-offset line:
		// % <animGroup> <AimX> <AimZ> <DuckX> <DuckZ> <RLoadA> <RLoadB> <CrouchRLoadA> <CrouchRLoadB>
		if ((uint8)p[0] == '%') {
			const char *q = p + 1;
			while (*q == ' ' || *q == '\t') q++;
			char groupName[32] = {};
			float aimX = 0.0f, aimZ = 0.0f, duckX = 0.0f, duckZ = 0.0f;
			int rLoadA = 0, rLoadB = 0, crouchRLoadA = 0, crouchRLoadB = 0;
			int parsed = sscanf(q, "%31s %f %f %f %f %d %d %d %d",
				groupName, &aimX, &aimZ, &duckX, &duckZ,
				&rLoadA, &rLoadB, &crouchRLoadA, &crouchRLoadB);
			if (parsed >= 5) {
				AssocGroupId grp = CAnimManager::FindAnimationGroupIdByName(groupName);
				tAnimAimOffsets off;
				off.AimX = aimX;
				off.AimZ = aimZ;
				off.DuckX = duckX;
				off.DuckZ = duckZ;
				off.RLoadA = (uint16)ClampInt(rLoadA, 0, 65535);
				off.RLoadB = (uint16)ClampInt(rLoadB, 0, 65535);
				off.CrouchRLoadA = (uint16)ClampInt(crouchRLoadA, 0, 65535);
				off.CrouchRLoadB = (uint16)ClampInt(crouchRLoadB, 0, 65535);
				if (grp >= ANIM_GROUP_PYTHON && grp <= ANIM_GROUP_SPRAYCAN) {
					ms_WeaponAimOffsets[grp - ANIM_GROUP_PYTHON] = off;
				} else if (grp != ANIM_GROUP_NONE) {
					bool updated = false;
					for (size_t i = 0; i < s_extraAimOffsets.size(); i++) {
						if (s_extraAimOffsets[i].groupId == grp) {
							s_extraAimOffsets[i].offsets = off;
							updated = true;
							break;
						}
					}
					if (!updated) {
						ExtraAimOffsetEntry entry;
						entry.groupId = grp;
						entry.offsets = off;
						s_extraAimOffsets.push_back(entry);
					}
				} else {
					REVC_LOG_INFO("LoadWeaponData: unknown anim group '%s' in aim offset line", groupName);
				}
			}
			continue;
		}

		// 2. '$' SA/BR firearm/projectile/special line:
		if ((uint8)p[0] == '$') {
			const char *q = p + 1;
			while (*q == ' ' || *q == '\t') q++;
			char weaponName[32] = {}, fireType[32] = {}, animToPlay[32] = {};
			float targetRange = 0.0f, weaponRange = 0.0f;
			int modelId = -1, modelId2 = -1, saSlot = -1;
			int ammoAmount = 0, damage = 0;
			float fireOffsetX = 0.0f, fireOffsetY = 0.0f, fireOffsetZ = 0.0f;
			int skillLevel = 1, reqStatLevel = 0;
			float accuracy = 1.0f, moveSpeed = 1.0f;
			float animLoopStart = 0.0f, animLoopEnd = 0.0f, delayBetweenAnimAndFire = 0.0f;
			float anim2LoopStart = 0.0f, anim2LoopEnd = 0.0f, delayBetweenAnim2AndFire = 0.0f;
			float animBreakout = 0.0f;
			unsigned int saFlags = 0;
			float speed = -1.0f, radius = -1.0f, lifeSpan = -1.0f, spread = -1.0f;

			int parsed = sscanf(
				q,
				"%31s %31s %f %f %d %d %d %31s %d %d %f %f %f %d %d %f %f %f %f %f %f %f %f %f %x %f %f %f %f",
				weaponName, fireType,
				&targetRange, &weaponRange,
				&modelId, &modelId2, &saSlot, animToPlay,
				&ammoAmount, &damage,
				&fireOffsetX, &fireOffsetY, &fireOffsetZ,
				&skillLevel, &reqStatLevel, &accuracy, &moveSpeed,
				&animLoopStart, &animLoopEnd, &delayBetweenAnimAndFire,
				&anim2LoopStart, &anim2LoopEnd, &delayBetweenAnim2AndFire,
				&animBreakout, &saFlags,
				&speed, &radius, &lifeSpan, &spread);
			if (parsed < 25)
				continue;

			int weaponType = FindWeaponTypeStrict(weaponName);
			if (weaponType < 0)
				continue;

			// Prefer skill level 1 (STD); allow non-STD only as fallback if STD was not seen yet.
			if (hasStdSkill[weaponType] && skillLevel != 1)
				continue;
			if (skillLevel == 1)
				hasStdSkill[weaponType] = true;

			int vcSlot = MapSaWeaponSlot(saSlot);
			if (vcSlot < 0 || vcSlot >= TOTAL_WEAPON_SLOTS)
				continue;

			eWeaponFire wf = FindWeaponFireType(fireType);
			CWeaponInfo &wi = aWeaponInfo[weaponType];

			wi.m_eWeaponFire = wf;
			wi.m_fRange = (weaponRange > 0.0f) ? weaponRange : targetRange;
			wi.m_nAmountofAmmunition = ammoAmount;
			wi.m_nDamage = (uint32)(damage > 0 ? damage : 0);
			wi.m_vecFireOffset = CVector(fireOffsetX, fireOffsetY, fireOffsetZ);
			wi.m_fAnimLoopStart = animLoopStart / 30.0f;
			wi.m_fAnimLoopEnd = animLoopEnd / 30.0f;
			wi.m_fAnimFrameFire = delayBetweenAnimAndFire / 30.0f;
			wi.m_fAnim2LoopStart = anim2LoopStart / 30.0f;
			wi.m_fAnim2LoopEnd = anim2LoopEnd / 30.0f;
			wi.m_fAnim2FrameFire = delayBetweenAnim2AndFire / 30.0f;
			wi.m_fAnimBreakout = animBreakout / 30.0f;
			wi.m_Flags = TranslateSaFlags(weaponType, wf, saFlags, wi.m_Flags);
			wi.m_nWeaponSlot = (uint32)vcSlot;

			if (parsed >= 26 && speed >= 0.0f) wi.m_fSpeed = speed;
			if (parsed >= 27 && radius >= 0.0f) wi.m_fRadius = radius;
			if (parsed >= 28 && lifeSpan >= 0.0f) wi.m_fLifespan = lifeSpan;
			if (parsed >= 29 && spread >= 0.0f) wi.m_fSpread = spread;
			if (CWeapon::IsShotgun(weaponType) && wi.m_fSpread == 0.0f)
				wi.m_fSpread = (weaponType == WEAPONTYPE_STUBBY_SHOTGUN) ? 0.1f : 0.05f;
			if (wi.m_fRadius <= 0.0f && (wf == WEAPON_FIRE_PROJECTILE || wf == WEAPON_FIRE_AREA_EFFECT))
				wi.m_fRadius = 0.5f;

			if (animLoopEnd < 98.0f && animLoopEnd > animLoopStart &&
			    weaponType != WEAPONTYPE_FLAMETHROWER && !CWeapon::IsShotgun(weaponType)) {
				wi.m_nFiringRate = (uint32)((wi.m_fAnimLoopEnd - wi.m_fAnimLoopStart) * 900.0f);
			} else if (wi.m_nFiringRate == 0) {
				if (weaponType == WEAPONTYPE_FLAMETHROWER) wi.m_nFiringRate = 30;
				else if (weaponType == WEAPONTYPE_SPAS12_SHOTGUN) wi.m_nFiringRate = 400;
				else if (weaponType == WEAPONTYPE_SHOTGUN) wi.m_nFiringRate = 1250;
				else if (weaponType == WEAPONTYPE_STUBBY_SHOTGUN) wi.m_nFiringRate = 1100;
				else if (weaponType == WEAPONTYPE_ROCKETLAUNCHER) wi.m_nFiringRate = 1200;
				else if (weaponType == WEAPONTYPE_MINIGUN) wi.m_nFiringRate = 20;
				else if (wf == WEAPON_FIRE_PROJECTILE) wi.m_nFiringRate = 500;
			}
			if (wi.m_nReload == 0) {
				if (wi.IsFlagSet(WEAPONFLAG_RELOAD)) {
					if (weaponType == WEAPONTYPE_ROCKETLAUNCHER) wi.m_nReload = 1200;
					else if (weaponType == WEAPONTYPE_SHOTGUN || weaponType == WEAPONTYPE_STUBBY_SHOTGUN) wi.m_nReload = 1100;
					else wi.m_nReload = 1000;
				} else if (wf == WEAPON_FIRE_PROJECTILE) {
					wi.m_nReload = 500;
				}
			}

			AssocGroupId grp = ResolveWeaponAnimGroup(animToPlay, false);
			if (grp != ANIM_GROUP_NONE)
				wi.m_AnimToPlay = grp;
			wi.m_nAimOffsetIndex = (wi.m_AnimToPlay >= ANIM_GROUP_PYTHON && wi.m_AnimToPlay <= ANIM_GROUP_SPRAYCAN)
				? (uint16)(wi.m_AnimToPlay - ANIM_GROUP_PYTHON)
				: 0;

			wi.m_nModelId = ResolveAndBindWeaponModel(modelId, weaponType, true, wi.m_nModelId, missingWeaponModels, true);
			wi.m_nModel2Id = ResolveAndBindWeaponModel(modelId2, weaponType, false, wi.m_nModel2Id, missingWeaponModels, true);
			continue;
		}

		// 3. '£' SA/BR melee line (Windows-1252 0xA3 or UTF-8 0xC2 0xA3):
		if ((uint8)p[0] == 0xA3 || ((uint8)p[0] == 0xC2 && (uint8)p[1] == 0xA3)) {
			const char *q = p + ((uint8)p[0] == 0xC2 ? 2 : 1);
			while (*q == ' ' || *q == '\t') q++;
			char weaponName[32] = {}, fireType[32] = {}, baseCombo[32] = {}, stealthGroup[32] = {};
			float targetRange = 0.0f, weaponRange = 0.0f;
			int modelId = -1, modelId2 = -1, saSlot = -1, numCombos = 1;
			unsigned int saFlags = 0;

			int parsed = sscanf(
				q,
				"%31s %31s %f %f %d %d %d %31s %d %x %31s",
				weaponName, fireType,
				&targetRange, &weaponRange,
				&modelId, &modelId2, &saSlot,
				baseCombo, &numCombos, &saFlags, stealthGroup);
			if (parsed < 9)
				continue;

			int weaponType = FindWeaponTypeStrict(weaponName);
			if (weaponType < 0)
				continue;
			int vcSlot = MapSaWeaponSlot(saSlot);
			if (vcSlot < 0 || vcSlot >= TOTAL_WEAPON_SLOTS)
				continue;

			CWeaponInfo &wi = aWeaponInfo[weaponType];
			wi.m_eWeaponFire = WEAPON_FIRE_MELEE;
			wi.m_fRange = (weaponRange > 0.0f) ? weaponRange : targetRange;
			wi.m_nWeaponSlot = (uint32)vcSlot;

			AssocGroupId grp = ResolveWeaponAnimGroup(baseCombo, true);
			if (grp != ANIM_GROUP_NONE)
				wi.m_AnimToPlay = grp;
			wi.m_nAimOffsetIndex = 0;
			ApplyDefaultMeleeFallbacks(weaponType, wi);

			wi.m_nModelId = ResolveAndBindWeaponModel(modelId, weaponType, true, wi.m_nModelId, missingWeaponModels, true);
			wi.m_nModel2Id = ResolveAndBindWeaponModel(modelId2, weaponType, false, wi.m_nModel2Id, missingWeaponModels, true);
			continue;
		}

		// 4. Native Vice City flat 26-column line:
		float spread = 0.0f, speed = 0.0f, lifeSpan = 0.0f, radius = 0.0f;
		float range = 0.0f, fireOffsetX = 0.0f, fireOffsetY = 0.0f, fireOffsetZ = 0.0f;
		float anim2LoopStart = 0.0f, anim2LoopEnd = 0.0f, delayBetweenAnim2AndFire = 0.0f, animBreakout = 0.0f;
		float delayBetweenAnimAndFire = 0.0f, animLoopStart = 0.0f, animLoopEnd = 0.0f;
		int flags = 0, ammoAmount = 0, damage = 0, reload = 0;
		int firingRate = 0, modelId = -1, modelId2 = -1, weaponSlot = -1;
		char weaponName[32] = {}, fireType[32] = {}, animToPlay[32] = {};

		int parsed = sscanf(
			p,
			"%31s %31s %f %d %d %d %d %f %f %f %f %f %f %f %31s %f %f %f %f %f %f %f %d %d %x %d",
			weaponName,
			fireType,
			&range,
			&firingRate,
			&reload,
			&ammoAmount,
			&damage,
			&speed,
			&radius,
			&lifeSpan,
			&spread,
			&fireOffsetX,
			&fireOffsetY,
			&fireOffsetZ,
			animToPlay,
			&animLoopStart,
			&animLoopEnd,
			&delayBetweenAnimAndFire,
			&anim2LoopStart,
			&anim2LoopEnd,
			&delayBetweenAnim2AndFire,
			&animBreakout,
			&modelId,
			&modelId2,
			&flags,
			&weaponSlot);

		if (strncmp(weaponName, "ENDWEAPONDATA", 13) == 0)
			break;
		if (parsed < 26)
			continue;

		int weaponType = FindWeaponTypeStrict(weaponName);
		if (weaponType < 0)
			continue;
		if (weaponSlot < 0 || weaponSlot >= TOTAL_WEAPON_SLOTS)
			continue;

		CWeaponInfo &wi = aWeaponInfo[weaponType];
		wi.m_eWeaponFire = FindWeaponFireType(fireType);
		wi.m_fRange = range;
		wi.m_nFiringRate = firingRate;
		wi.m_nReload = reload;
		wi.m_nAmountofAmmunition = ammoAmount;
		wi.m_nDamage = damage;
		wi.m_fSpeed = speed;
		wi.m_fRadius = radius;
		wi.m_fLifespan = lifeSpan;
		wi.m_fSpread = spread;
		wi.m_vecFireOffset = CVector(fireOffsetX, fireOffsetY, fireOffsetZ);
		wi.m_fAnimLoopStart = animLoopStart / 30.0f;
		wi.m_fAnimLoopEnd = animLoopEnd / 30.0f;
		wi.m_fAnim2LoopStart = anim2LoopStart / 30.0f;
		wi.m_fAnim2LoopEnd = anim2LoopEnd / 30.0f;
		wi.m_fAnimFrameFire = delayBetweenAnimAndFire / 30.0f;
		wi.m_fAnim2FrameFire = delayBetweenAnim2AndFire / 30.0f;
		wi.m_fAnimBreakout = animBreakout / 30.0f;
		wi.m_Flags = (uint32)flags;
		wi.m_nWeaponSlot = (uint32)weaponSlot;

		if (animLoopEnd < 98.0f && weaponType != WEAPONTYPE_FLAMETHROWER && !CWeapon::IsShotgun(weaponType))
			wi.m_nFiringRate = (uint32)((wi.m_fAnimLoopEnd - wi.m_fAnimLoopStart) * 900.0f);

		wi.m_nModelId = ResolveAndBindWeaponModel(modelId, weaponType, true, wi.m_nModelId, missingWeaponModels, false);
		wi.m_nModel2Id = ResolveAndBindWeaponModel(modelId2, weaponType, false, wi.m_nModel2Id, missingWeaponModels, false);

		AssocGroupId grp = ResolveWeaponAnimGroup(animToPlay, false);
		if (grp != ANIM_GROUP_NONE)
			wi.m_AnimToPlay = grp;
		wi.m_nAimOffsetIndex = (wi.m_AnimToPlay >= ANIM_GROUP_PYTHON && wi.m_AnimToPlay <= ANIM_GROUP_SPRAYCAN)
			? (uint16)(wi.m_AnimToPlay - ANIM_GROUP_PYTHON)
			: 0;
	}

	if (missingWeaponModels)
		REVC_LOG_INFO("LoadWeaponData: %d weapon model id(s) have no model info", missingWeaponModels);
	return true;
}

void
CWeaponInfo::LoadWeaponData(void)
{
	CFileMgr::SetDir("DATA");
	ssize_t buflen = CFileMgr::LoadFile("WEAPON.DAT", work_buff, sizeof(work_buff), "r");
	CFileMgr::SetDir("");
	if (buflen > 0)
		ParseWeaponData((const char *)work_buff, (size_t)buflen);

#ifdef CUSTOM_MODELS
	std::vector<uint8> archived;
	if (CCustomModels::ReadCommonDataFile("data/weapon.dat", archived) && !archived.empty())
		ParseWeaponData((const char *)archived.data(), archived.size());
#endif
}

eWeaponType
CWeaponInfo::FindWeaponType(char *name)
{
	int wt = FindWeaponTypeStrict(name);
	return wt >= 0 ? static_cast<eWeaponType>(wt) : WEAPONTYPE_UNARMED;
}

const char *
CWeaponInfo::GetWeaponName(eWeaponType weaponType)
{
	if (weaponType < 0 || weaponType >= WEAPONTYPE_TOTALWEAPONS)
		return "Unknown";
	return ms_aWeaponNames[weaponType];
}

eWeaponFire
CWeaponInfo::FindWeaponFireType(char *name)
{
	if (StrIEquals(name, "MELEE")) return WEAPON_FIRE_MELEE;
	if (StrIEquals(name, "INSTANT_HIT")) return WEAPON_FIRE_INSTANT_HIT;
	if (StrIEquals(name, "PROJECTILE")) return WEAPON_FIRE_PROJECTILE;
	if (StrIEquals(name, "AREA_EFFECT")) return WEAPON_FIRE_AREA_EFFECT;
	if (StrIEquals(name, "CAMERA")) return WEAPON_FIRE_CAMERA;
	if (StrIEquals(name, "USE")) return WEAPON_FIRE_INSTANT_HIT;
	REVC_LOG_INFO("Unknown weapon fire type '%s' in weapon.dat; defaulting to INSTANT_HIT", name ? name : "");
	return WEAPON_FIRE_INSTANT_HIT;
}

void
CWeaponInfo::Shutdown(void)
{
	debug("Shutting down CWeaponInfo...\n");
	s_extraAimOffsets.clear();
	debug("CWeaponInfo shut down\n");
}
