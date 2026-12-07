#include "common.h"

#include "RwHelper.h"
#include "PlayerPed.h"
#include "PedIntelligence.h"
#include "TaskManager.h"
#include "DuckMovement.h"
#include "Wanted.h"
#include "Fire.h"
#include "DMAudio.h"
#include "Pad.h"
#include "Camera.h"
#include "WeaponEffects.h"
#include "ModelIndices.h"
#include "World.h"
#include "RpAnimBlend.h"
#include "AnimBlendAssociation.h"
#include "AnimBlendStaticAssociation.h"
#include "AnimManager.h"
#include "VehicleAnimGroupData.h"
#include "General.h"
#include "Pools.h"
#include "Darkel.h"
#include "CarCtrl.h"
#include "MBlur.h"
#include "Streaming.h"
#include "Population.h"
#include "Stats.h"
#include "Script.h"
#include "Replay.h"
#include "PedPlacement.h"
#include "VarConsole.h"

#define PAD_MOVE_TO_GAME_WORLD_MOVE 60.0f

bool CPlayerPed::bDontAllowWeaponChange;
#ifndef MASTER
bool CPlayerPed::bDebugPlayerInfo;
#endif


int32 idleAnimBlockIndex;

CPad*
GetPadFromPlayer(CPlayerPed*)
{
	return CPad::GetPad(0);
}

CPlayerPed::~CPlayerPed()
{
}

// SA CPlayerPed::CPlayerPed binds m_pPlayerData to the player's own block; the
// reference members are bound to the fields of that block, so every existing
// spelling of Wanted(), MoveSpeed(), TimeCanRun() and ArrestingCop() keeps
// resolving - now to the single owner instead of to a private copy.
void
CPlayerPed::BindPlayerData(CPlayerPedData *data)
{
	m_pPlayerData = data;
	if(data){
		data->m_bHaveTargetSelected = false;
		data->m_bCanBeDamaged = true;
		data->m_bAdrenaline = false;
	}
}

CPlayerPed::CPlayerPed(void) : CPed(PEDTYPE_PLAYER1)
{
	// Before anything else: nothing may touch the aliases until they are bound.
	BindPlayerData(&CWorld::Players[CWorld::PlayerInFocus].m_PlayerData);
	// SA initialises the sprint button pressure to the top of its range, so the
	// player can sprint the moment the game starts rather than having to hold
	// the button for half a second to build it up. CPlayerPedData::Load
	// overrides this when a save carries a value.
	m_fButtonSprintSpeed = 10.0f;
	ResetPlayerBreath();
	MoveSpeed() = 0.0f;
	// Slot 0 (MI_PLAYER) is only filled when the installation supplies a
	// player.dff; the archive does not. Fall back to a registered SA actor so
	// the ped is never built against an empty slot - SetModelIndex would have
	// no clump to attach and the ped would be posable but invisible.
	int32 model = MI_PLAYER;
	if (CModelInfo::GetModelInfo(model) == nil) {
		// Any registered ped will do. Whether it has an SA skeleton cannot be
		// known before its clump is resident, so it is not checked here;
		// SetModelIndex loads the body and swaps a VC skeleton afterwards.
		for (int32 id = 0; id < CPedModelInfo::ms_lastPedSlot; id++) {
			CPedModelInfo *mi = (CPedModelInfo *)CModelInfo::GetModelInfo(id);
			if (mi && mi->GetModelType() == MITYPE_PED) {
				model = id;
				break;
			}
		}
	}
	SetModelIndex(model);
	SetInitialState();

	Wanted() = new CWanted();
	Wanted()->Initialise();
	ArrestingCop() = nil;
	m_currentWeapon = WEAPONTYPE_UNARMED;
	m_nSelectedWepSlot = WEAPONSLOT_UNARMED;
	m_nSpeedTimer = 0;
	m_bSpeedTimerFlag = false;
	SetWeaponLockOnTarget(nil);
	SetPedState(PED_IDLE);
	// SA CPlayerPed::CPlayerPed stores GetFatAndMuscleModifier(STAT_MOD_TIME_CAN_RUN)
	// into TimeCanRun(); ResetSprintEnergy does the same at the start of a life.
	ResetSprintEnergy();
	m_nEvadeAmount = 0;
	m_pEvadingFrom = nil;
	HitAnimDelayTimer() = 0;
	AttackButtonCounter() = 0.0f;
	m_pPlayerData->m_bHaveTargetSelected = false;
	m_bHasLockOnTarget = false;
	m_pPlayerData->m_bCanBeDamaged = true;
	m_bNoPosForMeleeAttack = false;
	m_fWalkAngle = 0.0f;
	FPSMoveHeading() = 0.0f;
	m_pMinigunTopAtomic = nil;
	GunSpinSpeed() = 0.0;
	GunSpinAngle() = 0.0;
	PadDownPressedInMilliseconds() = 0;
	m_nTargettableObjects[0] = m_nTargettableObjects[1] = m_nTargettableObjects[2] = m_nTargettableObjects[3] = -1;
	unk1 = false;
	for (int i = 0; i < 6; i++) {
		m_vecSafePos[i] = CVector(0.0f, 0.0f, 0.0f);
		m_pPedAtSafePos[i] = nil;
		m_pMeleeList[i] = nil;
	}
	m_nAttackDirToCheck = 0;
	m_nLastBusFareCollected = 0;
	idleAnimBlockIndex = CAnimManager::GetAnimationBlockIndex("playidles");
#ifdef FREE_CAM
	m_bFreeAimActive = false;
#endif
}

void
CPlayerPed::ClearWeaponTarget()
{
	if (m_nPedType == PEDTYPE_PLAYER1) {
		SetWeaponLockOnTarget(nil);
		TheCamera.ClearPlayerWeaponMode();
		CWeaponEffects::ClearCrossHair();
	}
 	ClearPointGunAt();
}

void
CPlayerPed::SetWantedLevel(int32 level)
{
	Wanted()->SetWantedLevel(level);
}

void
CPlayerPed::SetWantedLevelNoDrop(int32 level)
{
	Wanted()->SetWantedLevelNoDrop(level);
}

void
CPlayerPed::MakeObjectTargettable(int32 handle)
{
	for (int i = 0; i < ARRAY_SIZE(m_nTargettableObjects); i++) {
		if (CPools::GetObjectPool()->GetAt(m_nTargettableObjects[i]) == nil) {
			m_nTargettableObjects[i] = handle;
			return;
		}
	}
}

// I don't know the actual purpose of parameter
void
CPlayerPed::AnnoyPlayerPed(bool annoyedByPassingEntity)
{
	if (m_pedStats->m_nTemper < 52) {
		m_pedStats->m_nTemper++;
	} else if (annoyedByPassingEntity && m_pedStats->m_nTemper < 55) {
		m_pedStats->m_nTemper++;
	} else if (annoyedByPassingEntity) {
		m_pedStats->m_nTemper = 46;
	}
}

void
CPlayerPed::ClearAdrenaline(void)
{
	if (AdrenalineActive() && AdrenalineEndTime() != 0) {
		AdrenalineEndTime() = 0;
		CTimer::SetTimeScale(1.0f);
	}
}

CPlayerInfo *
CPlayerPed::GetPlayerInfoForThisPlayerPed()
{
	if (CWorld::Players[0].m_pPed == this)
		return &CWorld::Players[0];

	return nil;
}

void
CPlayerPed::SetupPlayerPed(int32 index)
{
	REVC_LOG_INFO("[spawn] constructing CPlayerPed");
	CPlayerPed *player = new CPlayerPed();
	REVC_LOG_INFO("[spawn] CPlayerPed constructed");
	CWorld::Players[index].m_pPed = player;
#ifdef FIX_BUGS
	player->RegisterReference((CEntity**)&CWorld::Players[index].m_pPed);
#endif

	player->SetOrientation(0.0f, 0.0f, 0.0f);

	REVC_LOG_INFO("[spawn] CWorld::Add(player)");
	CWorld::Add(player);
	REVC_LOG_INFO("[spawn] CWorld::Add done");
	player->m_wepAccuracy = 100;

#ifndef MASTER
	VarConsole.Add("Debug PlayerPed", &CPlayerPed::bDebugPlayerInfo, true);
	VarConsole.Add("Tweak Vehicle Handling", &CVehicle::m_bDisplayHandlingInfo, true);
#endif
}

void
CPlayerPed::DeactivatePlayerPed(int32 index)
{
	CWorld::Remove(CWorld::Players[index].m_pPed);
}

void
CPlayerPed::ReactivatePlayerPed(int32 index)
{
	CWorld::Add(CWorld::Players[index].m_pPed);
}

// SA CPlayerPed::ResetSprintEnergy (0x60A530): the budget is whatever the
// player's stamina stat is worth right now, recomputed rather than carried.
void
CPlayerPed::ResetSprintEnergy(void)
{
	TimeCanRun() = CStats::GetFatAndMuscleModifier(CStats::STAT_MOD_TIME_CAN_RUN);
}

// SA CPlayerPed::HandleSprintEnergy (0x60A550).
//
// sprinting costs adrenalineConsumedPerTimeStep per frame down to -150, the
// point at which the player cannot start another sprint; not sprinting
// recovers at half that rate. The recumbent caller passes a multiplier below 1
// while walking, which is why the parameter exists at all.
//
// The two early-out cases are SA's: a player who does not get tired (the
// mission flag) and an adrenaline pickup both let the sprint continue without
// touching the budget.
bool
CPlayerPed::HandleSprintEnergy(bool sprint, float adrenalineConsumedPerTimeStep)
{
	if (sprint) {
		if (CWorld::Players[CWorld::PlayerInFocus].m_bInfiniteSprint)
			return true;
		if (AdrenalineActive() || adrenalineConsumedPerTimeStep == 0.0f)
			return true;

		if (TimeCanRun() > -150.0f) {
			TimeCanRun() = Max(-150.0f, TimeCanRun() - CTimer::GetTimeStep() * adrenalineConsumedPerTimeStep);
			return true;
		}
	} else {
		if (CStats::GetFatAndMuscleModifier(CStats::STAT_MOD_TIME_CAN_RUN) > TimeCanRun())
			TimeCanRun() += CTimer::GetTimeStep() * adrenalineConsumedPerTimeStep / 2.0f;
	}
	return false;
}

// SA CPlayerPed::ResetPlayerBreath (0x60A8B0): a full lung is whatever the
// lung-capacity stat is worth, not a constant. Training stamina therefore
// lengthens every dive retroactively only from this call onwards, which is
// why SA calls it whenever the stat changes.
void
CPlayerPed::ResetPlayerBreath(void)
{
	Breath() = CStats::GetFatAndMuscleModifier(CStats::STAT_MOD_AIR_IN_LUNG);
}

// SA PLAYER_SPRINT_SET (0x8D2460), one row per eSprintType:
//   press boost, held decay, released decay, threshold, max, base cost,
//   boosted cost, result curve.
//
// The numbers are the ones the SA executable carries; they are what makes a
// sprint taper off instead of switching, and what makes the swim stroke speed
// in water and underwater differ. The captured iOS build has the identical
// table at 0x100651264, which is where the values below were read from.
namespace {
struct tPlayerSprintSet {
	float pressBoost;
	float heldDecay;
	float releasedDecay;
	float threshold;
	float max;
	float baseCost;
	float boostedCost;
	float resultCurve;
};

const tPlayerSprintSet PlayerSprintSet[NUM_SPRINT_TYPES] = {
	{ 4.0f, 0.7f, 0.2f, 5.0f, 10.0f, 1.0f, 0.5f, 0.3f }, // SPRINT_GROUND
	{ 4.0f, 0.7f, 0.2f, 5.0f, 10.0f, 0.0f, 0.4f, 1.0f }, // SPRINT_BMX
	{ 4.0f, 0.7f, 0.2f, 5.0f, 10.0f, 1.0f, 0.3f, 0.3f }, // SPRINT_WATER
	{ 4.0f, 0.7f, 0.2f, 5.0f, 10.0f, 0.0f, 0.0f, 1.0f }, // SPRINT_UNDERWATER
};
} // namespace

// SA CPlayerPed::ControlButtonSprint (0x60A610).
//
// The button pressure is a value of its own, not a bool: holding the button
// adds 4 per press up to 10, holding it decays at 0.7/s and letting go at
// 0.2/s. The ped's speed then reads off that pressure, and a sprint that runs
// out of energy zeroes the pressure rather than the speed - which is why the
// player coasts to a stop instead of snapping to a walk.
float
CPlayerPed::ControlButtonSprint(eSprintType sprintType)
{
	const tPlayerSprintSet &set = PlayerSprintSet[sprintType];
	CPad *pad = CPad::GetPad(0);
	if(pad == nil)
		return 0.0f;

	bool sprintDisabled = GetPlayerData()->m_bPlayerSprintDisabled;
	bool processButtons = (!sprintDisabled && m_fButtonSprintSpeed > 0.0f) || TimeCanRun() > 0.0f;

	if(processButtons && pad->GetSprint() && !pad->SprintJustDown()) {
		// Held.
		m_fButtonSprintSpeed = Max(1.0f, m_fButtonSprintSpeed - set.heldDecay * CTimer::GetTimeStep());
	} else if(processButtons && pad->SprintJustDown()) {
		m_fButtonSprintSpeed = Min(set.max, m_fButtonSprintSpeed + set.pressBoost);
	} else if(m_fButtonSprintSpeed > 0.0f) {
		m_fButtonSprintSpeed = Max(0.0f, m_fButtonSprintSpeed - set.releasedDecay * CTimer::GetTimeStep());
	}

	float ratio = 0.0f;
	float cost = 1.0f;
	if(m_fButtonSprintSpeed > set.threshold){
		ratio = m_fButtonSprintSpeed / set.threshold;
		cost = set.boostedCost;
	}else if(m_fButtonSprintSpeed > 0.0f && processButtons){
		ratio = 1.0f;
		cost = set.baseCost;
	}

	if(!(bInVehicle || MoveSpeed() > 0.0f) || ratio <= 0.0f)
		return 0.0f;

	if(!HandleSprintEnergy(true, cost)){
		m_fButtonSprintSpeed = 0.0f;
		return 0.0f;
	}

	return 1.0f + Max(0.0f, ratio - 1.0f) * set.resultCurve;
}

// SA CPlayerPed::GetButtonSprintResults (0x60A820).
float
CPlayerPed::GetButtonSprintResults(eSprintType sprintType)
{
	if(MoveSpeed() <= PLAYER_SPRINT_THRESHOLD)
		return MoveSpeed() <= 0.0f ? 0.0f : 1.0f;

	float progress = Max(0.0f, MoveSpeed() / PLAYER_SPRINT_THRESHOLD - 1.0f);
	return PlayerSprintSet[sprintType].resultCurve * progress + 1.0f;
}

// The old single-argument form: the player spends a full multiplier per frame.
void
CPlayerPed::UseSprintEnergy(void)
{
	HandleSprintEnergy(true, 1.0f);
}

void
CPlayerPed::MakeChangesForNewWeapon(eWeaponType weapon)
{
	if (m_nPedState == PED_SNIPER_MODE) {
		RestorePreviousState();
		TheCamera.ClearPlayerWeaponMode();
	}
	SetCurrentWeapon(weapon);
	m_nSelectedWepSlot = m_currentWeapon;

	GetWeapon()->m_nAmmoInClip = Min(GetWeapon()->m_nAmmoTotal, CWeaponInfo::GetWeaponInfo(GetWeapon()->m_eWeaponType)->m_nAmountofAmmunition);

	if (CWeaponInfo::GetWeaponInfo(GetWeapon()->m_eWeaponType)->IsFlagSet(WEAPONFLAG_CANAIM))
		ClearWeaponTarget();

	// WEAPONTYPE_SNIPERRIFLE? Wut?
	CAnimBlendAssociation* weaponAnim = RpAnimBlendClumpGetAssociation(GetClump(), GetPrimaryFireAnim(CWeaponInfo::GetWeaponInfo(WEAPONTYPE_SNIPERRIFLE)));
	if (weaponAnim) {
		weaponAnim->m_Flags |= ANIMATION_IS_PLAYING | ANIMATION_IS_FINISH_AUTO_REMOVE;
	}
	TheCamera.ClearPlayerWeaponMode();
}

void
CPlayerPed::MakeChangesForNewWeapon(int32 slot)
{
	if(slot >= 0 && slot < TOTAL_WEAPON_SLOTS)
		MakeChangesForNewWeapon(m_weapons[slot].m_eWeaponType);
}

// 0x609650
void
CPlayerPed::ReApplyMoveAnims(void)
{
	static const AnimationId moveAnims[] = {
		ANIM_ID_WALK,
		ANIM_ID_RUN,
		ANIM_ID_SPRINT,
		ANIM_ID_IDLE,
		ANIM_ID_WALK_START
	};
	for(int i = 0; i < ARRAY_SIZE(moveAnims); i++) {
		AnimationId id = moveAnims[i];
		if (CAnimBlendAssociation *anim = RpAnimBlendClumpGetAssociation(GetClump(), id)) {
			CAnimBlendStaticAssociation *staticAssoc = CAnimManager::GetAnimAssociation(m_animGroup, id);
			if (staticAssoc && anim->GetHashKey() != staticAssoc->GetHashKey()) {
				CAnimBlendAssociation *addedAnim = CAnimManager::AddAnimation(GetClump(), m_animGroup, id);
				if (!addedAnim)
					continue;
				addedAnim->m_BlendDelta = anim->m_BlendDelta;
				addedAnim->m_BlendAmount = anim->m_BlendAmount;

				anim->m_Flags |= ANIMATION_IS_BLEND_AUTO_REMOVE;
				anim->m_BlendDelta = -1000.0f;
			}
		}
	}
}

void
CPlayerPed::SetInitialState(void)
{
	Drunkenness() = 0;
	FadeDrunkenness() = 0;
	CMBlur::ClearDrunkBlur();
	m_nDrunkCountdown = 0;
	AdrenalineActive() = false;
	AdrenalineEndTime() = 0;
	CTimer::SetTimeScale(1.0f);
	m_pSeekTarget = nil;
	m_vecSeekPos = CVector(0.0f, 0.0f, 0.0f);
	m_fleeFromPos = CVector2D(0.0f, 0.0f);
	m_fleeFrom = nil;
	m_fleeTimer = 0;
	m_objective = OBJECTIVE_NONE;
	m_prevObjective = OBJECTIVE_NONE;
	bUsesCollision = true;
	ClearAimFlag();
	ClearLookFlag();
	bIsPointingGunAt = false;
	bRenderPedInCar = true;
	if (m_pFire)
		m_pFire->Extinguish();

	RpAnimBlendClumpRemoveAllAssociations(GetClump());
	SetPedState(PED_IDLE);
	SetMoveState(PEDMOVE_STILL);
	m_nLastPedState = PED_NONE;
	m_animGroup = ANIM_GROUP_PLAYER;
	MoveSpeed() = 0.0f;
	m_pPlayerData->m_vecFightMovement = CVector2D(0.0f, 0.0f);
	m_nSelectedWepSlot = WEAPONSLOT_UNARMED;
	m_nEvadeAmount = 0;
	m_pEvadingFrom = nil;
	bIsPedDieAnimPlaying = false;
	SetRealMoveAnim();
	m_pPlayerData->m_bCanBeDamaged = true;
	// pedstats.dat is not part of the archive, so no stat entries may exist and
	// the constructor is left with nil. Writing through it would fault while the
	// player is still being built, before anything can report a missing table.
	if (m_pedStats)
		m_pedStats->m_nTemper = 50;
	m_fWalkAngle = 0.0f;
	if (m_attachedTo && !bUsesCollision)
		bUsesCollision = true;

	m_attachedTo = nil;
	m_attachWepAmmo = 0;
}

static bool
HasCoreMoveAnims(AssocGroupId group)
{
	CAnimBlendStaticAssociation *walk = CAnimManager::GetAnimAssociation(group, ANIM_ID_WALK);
	CAnimBlendStaticAssociation *run = CAnimManager::GetAnimAssociation(group, ANIM_ID_RUN);
	CAnimBlendStaticAssociation *idle = CAnimManager::GetAnimAssociation(group, ANIM_ID_IDLE);
	return walk && walk->IsValid() && run && run->IsValid() && idle && idle->IsValid();
}

// SA CPlayerPed::SetPlayerMoveBlendRatio: a task that walks the player
// somewhere (going to a car door above all) drives him through this, not
// through the pad. SA keeps the resulting speed in m_fMoveBlendRatio;
// here the field SetRealMoveAnim actually reads is m_fMoveSpeed (the
// pad writes the same field in PlayerControlZelda), so both are set -
// the blend ratio for SA-shaped readers, the move speed for the anims.
void
CPlayerPed::SetPlayerMoveBlendRatio(const CVector *point)
{
	float ratio;
	if (point) {
		ratio = Min(2.0f, (*point - GetPosition()).Magnitude2D() * 2.0f);
	} else {
		switch (m_nMoveState) {
		case PEDMOVE_WALK:   ratio = 1.0f; break;
		case PEDMOVE_RUN:    ratio = 1.8f; break;
		case PEDMOVE_SPRINT: ratio = 2.5f; break;
		default:             ratio = 0.0f; break;
		}
	}
	MoveBlendRatio() = ratio;
	MoveSpeed() = ratio;
	SetRealMoveAnim();
}

void
CPlayerPed::SetRealMoveAnim(void)
{
	if (bIsDucking && bCrouchWhenShooting)
		return;

	// A custom style can omit movement clips. Fall back to the *same*
	// skeleton's standard group, never to the other skeleton's dictionary.
	// (The condition used to be negated per-term, which made a complete
	// group fail the check and a missing one pass it.)
	AssocGroupId moveGroup = m_animGroup;
	if(!HasCoreMoveAnims(moveGroup))
		moveGroup = ANIM_GROUP_DEFAULT;
	if(!HasCoreMoveAnims(moveGroup)){
		static int lastMissingModel = -1;
		static int lastMissingGroup = -1;
		if(lastMissingModel != GetModelIndex() || lastMissingGroup != moveGroup){
			REVC_LOG_WARNING("Player movement: missing core animations in this skeleton's bank (model=%d, group=%d)",
				GetModelIndex(), moveGroup);
			lastMissingModel = GetModelIndex();
			lastMissingGroup = moveGroup;
		}
		return;
	}
	if(m_nMoveState == PEDMOVE_SPRINT &&
	   !(CAnimManager::GetAnimAssociation(moveGroup, ANIM_ID_SPRINT) && CAnimManager::GetAnimAssociation(moveGroup, ANIM_ID_SPRINT)->IsValid()))
		m_nMoveState = PEDMOVE_RUN;

	CAnimBlendAssociation *curWalkAssoc = RpAnimBlendClumpGetAssociation(GetClump(), ANIM_ID_WALK);
	CAnimBlendAssociation *curRunAssoc = RpAnimBlendClumpGetAssociation(GetClump(), ANIM_ID_RUN);
	CAnimBlendAssociation *curSprintAssoc = RpAnimBlendClumpGetAssociation(GetClump(), ANIM_ID_SPRINT);
	CAnimBlendAssociation *curWalkStartAssoc = RpAnimBlendClumpGetAssociation(GetClump(), ANIM_ID_WALK_START);
	CAnimBlendAssociation *curIdleAssoc = RpAnimBlendClumpGetAssociation(GetClump(), ANIM_ID_IDLE);
	CAnimBlendAssociation *curRunStopAssoc = RpAnimBlendClumpGetAssociation(GetClump(), ANIM_ID_RUN_STOP);
	CAnimBlendAssociation *curRunStopRAssoc = RpAnimBlendClumpGetAssociation(GetClump(), ANIM_ID_RUN_STOPR);
	if (bResetWalkAnims) {
		if (curWalkAssoc)
			curWalkAssoc->SetCurrentTime(0.0f);
		if (curRunAssoc)
			curRunAssoc->SetCurrentTime(0.0f);
		if (curSprintAssoc)
			curSprintAssoc->SetCurrentTime(0.0f);
		bResetWalkAnims = false;
	}

	if (!curIdleAssoc)
		curIdleAssoc = RpAnimBlendClumpGetAssociation(GetClump(), ANIM_ID_IDLE_TIRED);
	if (!curIdleAssoc)
		curIdleAssoc = RpAnimBlendClumpGetAssociation(GetClump(), ANIM_ID_FIGHT_IDLE);
	if (!curIdleAssoc)
		curIdleAssoc = RpAnimBlendClumpGetAssociation(GetClump(), ANIM_ID_FIGHT_IDLE);

	if (!((curRunStopAssoc && curRunStopAssoc->IsPlaying()) || (curRunStopRAssoc && curRunStopRAssoc->IsPlaying()))) {

		if (curRunStopAssoc && curRunStopAssoc->m_BlendDelta >= 0.0f || curRunStopRAssoc && curRunStopRAssoc->m_BlendDelta >= 0.0f) {
			if (curRunStopAssoc) {
				curRunStopAssoc->m_Flags |= ANIMATION_IS_BLEND_AUTO_REMOVE;
				curRunStopAssoc->m_BlendAmount = 1.0f;
				curRunStopAssoc->m_BlendDelta = -8.0f;
			} else if (curRunStopRAssoc) {
				curRunStopRAssoc->m_Flags |= ANIMATION_IS_BLEND_AUTO_REMOVE;
				curRunStopRAssoc->m_BlendAmount = 1.0f;
				curRunStopRAssoc->m_BlendDelta = -8.0f;
			}
			
			RestoreHeadingRate();
			if (!curIdleAssoc) {
				if (TimeCanRun() < 0.0f && !bIsAimingGun && !CWorld::TestSphereAgainstWorld(GetPosition(), 0.5f,
						nil, true, false, false, false, false, false)) {
					curIdleAssoc = CAnimManager::BlendAnimation(GetClump(), ANIM_GROUP_DEFAULT, ANIM_ID_IDLE_TIRED, 8.0f);

				} else {
					curIdleAssoc = CAnimManager::BlendAnimation(GetClump(), moveGroup, ANIM_ID_IDLE, 8.0f);
				}
				if(!curIdleAssoc)
					curIdleAssoc = CAnimManager::BlendAnimation(GetClump(), moveGroup, ANIM_ID_IDLE, 8.0f);
				if(!curIdleAssoc)
					return;
				m_nWaitTimer = CTimer::GetTimeInMilliseconds() + CGeneral::GetRandomNumberInRange(2500, 4000);
			}
			curIdleAssoc->m_BlendAmount = 0.0f;
			curIdleAssoc->m_BlendDelta = 8.0f;

		} else if (MoveSpeed() == 0.0f && !curSprintAssoc) {
			if (!curIdleAssoc) {
				if (TimeCanRun() < 0.0f && !bIsAimingGun && !CWorld::TestSphereAgainstWorld(GetPosition(), 0.5f,
						nil, true, false, false, false, false, false)) {
					curIdleAssoc = CAnimManager::BlendAnimation(GetClump(), ANIM_GROUP_DEFAULT, ANIM_ID_IDLE_TIRED, 4.0f);
					
				} else {
					curIdleAssoc = CAnimManager::BlendAnimation(GetClump(), moveGroup, ANIM_ID_IDLE, 4.0f);
				}
				if(!curIdleAssoc)
					curIdleAssoc = CAnimManager::BlendAnimation(GetClump(), moveGroup, ANIM_ID_IDLE, 4.0f);
				if(!curIdleAssoc)
					return;

				m_nWaitTimer = CTimer::GetTimeInMilliseconds() + CGeneral::GetRandomNumberInRange(2500, 4000);
			}

			if ((TimeCanRun() > 0.0f || bIsAimingGun) && curIdleAssoc->m_AnimId == ANIM_ID_IDLE_TIRED) {
				CAnimManager::BlendAnimation(GetClump(), moveGroup, ANIM_ID_IDLE, 4.0f);

			} else if (m_nPedState != PED_FIGHT) {
				if (TimeCanRun() < 0.0f && !bIsAimingGun && curIdleAssoc->m_AnimId != ANIM_ID_IDLE_TIRED
					&& !CWorld::TestSphereAgainstWorld(GetPosition(), 0.5f, nil, true, false, false, false, false, false)) {
					CAnimManager::BlendAnimation(GetClump(), ANIM_GROUP_DEFAULT, ANIM_ID_IDLE_TIRED, 4.0f);

				} else if (curIdleAssoc->m_AnimId != ANIM_ID_IDLE) {
					CAnimManager::BlendAnimation(GetClump(), moveGroup, ANIM_ID_IDLE, 4.0f);
				}
			}
			m_nMoveState = PEDMOVE_STILL;

		} else {
			if (curIdleAssoc) {
				if (curWalkStartAssoc) {
					curWalkStartAssoc->m_BlendAmount = 1.0f;
					curWalkStartAssoc->m_BlendDelta = 0.0f;
				} else {
					curWalkStartAssoc = CAnimManager::AddAnimation(GetClump(), moveGroup, ANIM_ID_WALK_START);
				}
				if (curWalkAssoc)
					curWalkAssoc->SetCurrentTime(0.0f);
				if (curRunAssoc)
					curRunAssoc->SetCurrentTime(0.0f);

				delete curIdleAssoc;
				delete RpAnimBlendClumpGetAssociation(GetClump(), ANIM_ID_IDLE_TIRED);
				CAnimBlendAssociation *fightIdleAnim = RpAnimBlendClumpGetAssociation(GetClump(), ANIM_ID_FIGHT_IDLE);
				if (!fightIdleAnim)
					fightIdleAnim = RpAnimBlendClumpGetAssociation(GetClump(), ANIM_ID_FIGHT_IDLE);
				delete fightIdleAnim;
				delete curSprintAssoc;

				curSprintAssoc = nil;
				m_nMoveState = PEDMOVE_WALK;
			}
			if (curRunStopAssoc) {
				delete curRunStopAssoc;
				RestoreHeadingRate();
			}
			if (curRunStopRAssoc) {
				delete curRunStopRAssoc;
				RestoreHeadingRate();
			}
			if (!curWalkAssoc) {
				curWalkAssoc = CAnimManager::AddAnimation(GetClump(), moveGroup, ANIM_ID_WALK);
				if(!curWalkAssoc)
					return;
				curWalkAssoc->m_BlendAmount = 0.0f;
			}
			if (!curRunAssoc) {
				curRunAssoc = CAnimManager::AddAnimation(GetClump(), moveGroup, ANIM_ID_RUN);
				if(!curRunAssoc)
					return;
				curRunAssoc->m_BlendAmount = 0.0f;
			}
			if (curWalkStartAssoc && !(curWalkStartAssoc->IsPlaying())) {
				delete curWalkStartAssoc;
				curWalkStartAssoc = nil;
				curWalkAssoc->m_Flags |= ANIMATION_IS_PLAYING;
				curRunAssoc->m_Flags |= ANIMATION_IS_PLAYING;
			}
			if (m_nMoveState == PEDMOVE_SPRINT) {
				if (TimeCanRun() < 0.0f && (TimeCanRun() <= -150.0f || !curSprintAssoc || curSprintAssoc->m_BlendDelta < 0.0f))
					m_nMoveState = PEDMOVE_STILL;

				if (curWalkStartAssoc)
					m_nMoveState = PEDMOVE_STILL;
			}

			if (curSprintAssoc && (m_nMoveState != PEDMOVE_SPRINT || MoveSpeed() < 0.4f)) {
				// Stop sprinting in various conditions
				if (curSprintAssoc->m_BlendAmount == 0.0f) {
					curSprintAssoc->m_BlendDelta = -1000.0f;
					curSprintAssoc->m_Flags |= ANIMATION_IS_BLEND_AUTO_REMOVE;

				} else if (curSprintAssoc->m_BlendDelta >= 0.0f || curSprintAssoc->m_BlendAmount >= 0.8f) {
					if (MoveSpeed() < 0.4f) {
						AnimationId runStopAnim;
						if (curSprintAssoc->GetTimeProgress() < 0.5) // double
							runStopAnim = ANIM_ID_RUN_STOP;
						else
							runStopAnim = ANIM_ID_RUN_STOPR;
						CAnimBlendAssociation* newRunStopAssoc = CAnimManager::AddAnimation(GetClump(), ANIM_GROUP_DEFAULT, runStopAnim);
						if(newRunStopAssoc){
							newRunStopAssoc->m_BlendAmount = 1.0f;
							newRunStopAssoc->SetDeleteCallback(RestoreHeadingRateCB, this);
							m_headingRate = 0.0f;
						}
						curSprintAssoc->m_Flags |= ANIMATION_IS_BLEND_AUTO_REMOVE;
						curSprintAssoc->m_BlendDelta = -1000.0f;
						curWalkAssoc->m_Flags &= ~ANIMATION_IS_PLAYING;
						curWalkAssoc->m_BlendAmount = 0.0f;
						curWalkAssoc->m_BlendDelta = 0.0f;
						curRunAssoc->m_Flags &= ~ANIMATION_IS_PLAYING;
						curRunAssoc->m_BlendAmount = 0.0f;
						curRunAssoc->m_BlendDelta = 0.0f;

					} else if (curSprintAssoc->m_BlendDelta >= 0.0f) { // this condition is absent on mobile
						// Stop sprinting when tired
						curSprintAssoc->m_Flags |= ANIMATION_IS_BLEND_AUTO_REMOVE;
						curSprintAssoc->m_BlendDelta = -1.0f;
						curRunAssoc->m_BlendDelta = 1.0f;
					}
				} else if (MoveSpeed() < 1.0f) {
					curSprintAssoc->m_BlendDelta = -8.0f;
					curRunAssoc->m_BlendDelta = 8.0f;
				}

			} else if (curWalkStartAssoc) {
				// Walk start and walk/run shouldn't run at the same time
				curWalkAssoc->m_Flags &= ~ANIMATION_IS_PLAYING;
				curRunAssoc->m_Flags &= ~ANIMATION_IS_PLAYING;
				curWalkAssoc->m_BlendAmount = 0.0f;
				curRunAssoc->m_BlendAmount = 0.0f;

			} else if (m_nMoveState == PEDMOVE_SPRINT) {
				if (curSprintAssoc) {
					// We have anim, do it
					if (curSprintAssoc->m_BlendDelta < 0.0f) {
						curSprintAssoc->m_BlendDelta = 2.0f;
						curRunAssoc->m_BlendDelta = -2.0f;
					}
				} else {
					// Transition between run-sprint
					curWalkAssoc->m_BlendAmount = 0.0f;
					curRunAssoc->m_BlendAmount = 1.0f;
					curSprintAssoc = CAnimManager::BlendAnimation(GetClump(), moveGroup, ANIM_ID_SPRINT, 2.0f);
				}
				UseSprintEnergy();
			} else {
				if (MoveSpeed() < 1.0f) {
					curWalkAssoc->m_BlendAmount = 1.0f;
					curRunAssoc->m_BlendAmount = 0.0f;
					m_nMoveState = PEDMOVE_WALK;
				} else if (MoveSpeed() < 2.0f) {
					curWalkAssoc->m_BlendAmount = 2.0f - MoveSpeed();
					curRunAssoc->m_BlendAmount = MoveSpeed() - 1.0f;
					m_nMoveState = PEDMOVE_RUN;
				} else {
					curWalkAssoc->m_BlendAmount = 0.0f;
					curRunAssoc->m_BlendAmount = 1.0f;
					m_nMoveState = PEDMOVE_RUN;
				}
				curWalkAssoc->m_BlendDelta = 0.0f;
				curRunAssoc->m_BlendDelta = 0.0f;
			}
		}
	}
	if (AdrenalineActive()) {
		if (CTimer::GetTimeInMilliseconds() > AdrenalineEndTime()) {
			AdrenalineActive() = false;
			CTimer::SetTimeScale(1.0f);
			if (curWalkStartAssoc)
				curWalkStartAssoc->m_Speed = 1.0f;
			if (curWalkAssoc)
				curWalkAssoc->m_Speed = 1.0f;
			if (curRunAssoc)
				curRunAssoc->m_Speed = 1.0f;
			if (curSprintAssoc)
				curSprintAssoc->m_Speed = 1.0f;
		} else {
			CTimer::SetTimeScale(1.0f / 3);
			if (curWalkStartAssoc)
				curWalkStartAssoc->m_Speed = 2.0f;
			if (curWalkAssoc)
				curWalkAssoc->m_Speed = 2.0f;
			if (curRunAssoc)
				curRunAssoc->m_Speed = 2.0f;
			if (curSprintAssoc)
				curSprintAssoc->m_Speed = 2.0f;
		}
	} else if (curSprintAssoc) {
		if (TheCamera.Cams[TheCamera.ActiveCam].Mode == CCam::MODE_FIXED) {
			curSprintAssoc->m_Speed = 0.7f;
		} else
			curSprintAssoc->m_Speed = 1.0f;
	}
}

void
CPlayerPed::RestoreSprintEnergy(float restoreSpeed)
{
	HandleSprintEnergy(false, restoreSpeed);
}

float
CPlayerPed::DoWeaponSmoothSpray(void)
{
	if (m_nPedState == PED_ATTACK && !m_pPointGunAt) {
		CWeaponInfo *weaponInfo = CWeaponInfo::GetWeaponInfo(GetWeapon()->m_eWeaponType);
		switch (GetWeapon()->m_eWeaponType) {
			case WEAPONTYPE_GOLFCLUB:
			case WEAPONTYPE_NIGHTSTICK:
			case WEAPONTYPE_BASEBALLBAT:
				if (GetFireAnimGround(weaponInfo, false) && RpAnimBlendClumpGetAssociation(GetClump(), GetFireAnimGround(weaponInfo, false)))
					return PI / 176.f;
				else
					return -1.0f;

			case WEAPONTYPE_CHAINSAW:
				if (GetMeleeStartAnim(weaponInfo) && RpAnimBlendClumpGetAssociation(GetClump(), GetMeleeStartAnim(weaponInfo))) {
#ifdef FREE_CAM
					if (TheCamera.Cams[0].Using3rdPersonMouseCam()) return -1.0f;
#endif
					return PI / 128.0f;
				}
				else if (GetFireAnimGround(weaponInfo, false) && RpAnimBlendClumpGetAssociation(GetClump(), GetFireAnimGround(weaponInfo, false)))
					return PI / 176.f;
				else
					return PI / 80.f;

			case WEAPONTYPE_PYTHON:
				return PI / 112.f;
			case WEAPONTYPE_SHOTGUN:
			case WEAPONTYPE_SPAS12_SHOTGUN:
			case WEAPONTYPE_STUBBY_SHOTGUN:
				return PI / 112.f;
			case WEAPONTYPE_UZI:
			case WEAPONTYPE_MP5:
				return PI / 112.f;
			case WEAPONTYPE_M4:
			case WEAPONTYPE_RUGER:
				return PI / 112.f;
			case WEAPONTYPE_FLAMETHROWER:
				return PI / 80.f;
			case WEAPONTYPE_M60:
			case WEAPONTYPE_MINIGUN:
			case WEAPONTYPE_HELICANNON:
				return PI / 176.f;
			default:
				return -1.0f;
		}
	} else if (bIsDucking)
		return PI / 112.f;
	else
		return -1.0f;
}

void
CPlayerPed::DoStuffToGoOnFire(void)
{
	if (m_nPedState == PED_SNIPER_MODE)
		TheCamera.ClearPlayerWeaponMode();
}

bool
CPlayerPed::DoesTargetHaveToBeBroken(CVector target, CWeapon *weaponUsed)
{
	CVector distVec = target - GetPosition();

	if (distVec.Magnitude() > CWeaponInfo::GetWeaponInfo(weaponUsed->m_eWeaponType)->m_fRange)
		return true;

	return false;
}

// Cancels landing anim while running & jumping? I think
void
CPlayerPed::RunningLand(CPad *padUsed)
{
	CAnimBlendAssociation *landAssoc = RpAnimBlendClumpGetAssociation(GetClump(), ANIM_ID_FALL_LAND);
	if (landAssoc && landAssoc->m_CurrentTime == 0.0f && MoveSpeed() > 1.5f
		&& padUsed && (padUsed->GetPedWalkLeftRight() != 0.0f || padUsed->GetPedWalkUpDown() != 0.0f)) {

		landAssoc->m_BlendDelta = -1000.0f;
		landAssoc->m_Flags |= ANIMATION_IS_BLEND_AUTO_REMOVE;

		if (CAnimBlendAssociation *jump = CAnimManager::AddAnimation(GetClump(), ANIM_GROUP_DEFAULT, ANIM_ID_JUMP_LAND))
			jump->SetFinishCallback(FinishJumpCB, this);

		if (m_nPedState == PED_JUMP)
			RestorePreviousState();
	}
}

bool
CPlayerPed::IsThisPedAnAimingPriority(CPed *suspect)
{
	if (!suspect->bIsPlayerFriend)
		return true;

	if (suspect->m_pPointGunAt == this)
		return true;

	switch (suspect->m_objective) {
		case OBJECTIVE_KILL_CHAR_ON_FOOT:
		case OBJECTIVE_KILL_CHAR_ANY_MEANS:
			if (suspect->m_pedInObjective == this)
				return true;

			break;
		default:
			break;
	}
	return suspect->m_nPedState == PED_ABSEIL_FROM_HELI;
}

void
CPlayerPed::PlayerControlSniper(CPad *padUsed)
{
	ProcessWeaponSwitch(padUsed);
	TheCamera.PlayerExhaustion = (1.0f - (TimeCanRun() - -150.0f) / 300.0f) * 0.9f + 0.1f;

	if (padUsed->DuckJustDown() && !bIsDucking && m_nMoveState != PEDMOVE_SPRINT) {
		bCrouchWhenShooting = true;
		SetDuck(60000, true);
	} else if (bIsDucking && (padUsed->DuckJustDown() || m_nMoveState == PEDMOVE_SPRINT)) {
		ClearDuck(true);
		bCrouchWhenShooting = false;
	}

	if (!padUsed->GetTarget() && !m_attachedTo) {
		RestorePreviousState();
		TheCamera.ClearPlayerWeaponMode();
		return;
	}

	int firingRate = GetWeapon()->m_eWeaponType == WEAPONTYPE_LASERSCOPE ? 333 : 266;
	if (padUsed->WeaponJustDown() && CTimer::GetTimeInMilliseconds() > GetWeapon()->m_nTimer) {
		CVector firePos(0.0f, 0.0f, 0.6f);
		firePos = GetMatrix() * firePos;
		GetWeapon()->Fire(this, &firePos);
		PadDownPressedInMilliseconds() = CTimer::GetTimeInMilliseconds();
	} else if (CTimer::GetTimeInMilliseconds() > PadDownPressedInMilliseconds() + firingRate &&
		CTimer::GetTimeInMilliseconds() - CTimer::GetTimeStepInMilliseconds() < PadDownPressedInMilliseconds() + firingRate && padUsed->GetWeapon()) {
		
		if (GetWeapon()->m_nAmmoTotal > 0) {
			DMAudio.PlayFrontEndSound(SOUND_WEAPON_AK47_BULLET_ECHO, GetWeapon()->m_eWeaponType);
		}
	}
	GetWeapon()->Update(m_audioEntityId, nil);
}

// I think R* also used goto in here.
void
CPlayerPed::ProcessWeaponSwitch(CPad *padUsed)
{
	if (CDarkel::FrenzyOnGoing() || m_attachedTo)
		goto switchDetectDone;

	if (!m_pPointGunAt && !bDontAllowWeaponChange && GetWeapon()->m_eWeaponType != WEAPONTYPE_DETONATOR) {
		if (padUsed->CycleWeaponRightJustDown()) {

			if (TheCamera.PlayerWeaponMode.Mode != CCam::MODE_M16_1STPERSON
				&& TheCamera.PlayerWeaponMode.Mode != CCam::MODE_M16_1STPERSON_RUNABOUT
				&& TheCamera.PlayerWeaponMode.Mode != CCam::MODE_SNIPER
				&& TheCamera.PlayerWeaponMode.Mode != CCam::MODE_SNIPER_RUNABOUT
				&& TheCamera.PlayerWeaponMode.Mode != CCam::MODE_ROCKETLAUNCHER
				&& TheCamera.PlayerWeaponMode.Mode != CCam::MODE_ROCKETLAUNCHER_RUNABOUT
				&& TheCamera.PlayerWeaponMode.Mode != CCam::MODE_CAMERA) {

				for (m_nSelectedWepSlot = m_currentWeapon + 1; m_nSelectedWepSlot < TOTAL_WEAPON_SLOTS; ++m_nSelectedWepSlot) {
					if (HasWeaponSlot(m_nSelectedWepSlot) && GetWeapon(m_nSelectedWepSlot).HasWeaponAmmoToBeUsed()) {
#ifdef FIX_BUGS
						goto switchDetectDone;
#else
						goto spentAmmoCheck;
#endif
					}
				}
				m_nSelectedWepSlot = 0;
#ifdef FIX_BUGS
				goto switchDetectDone;
#endif
			}
		} else if (padUsed->CycleWeaponLeftJustDown()) {
			if (TheCamera.PlayerWeaponMode.Mode != CCam::MODE_M16_1STPERSON
				&& TheCamera.PlayerWeaponMode.Mode != CCam::MODE_SNIPER
				&& TheCamera.PlayerWeaponMode.Mode != CCam::MODE_ROCKETLAUNCHER
				&& TheCamera.PlayerWeaponMode.Mode != CCam::MODE_CAMERA) {

				// I don't know what kind of loop that was
				m_nSelectedWepSlot = m_currentWeapon - 1;
				do {
					if (m_nSelectedWepSlot < 0)
						m_nSelectedWepSlot = TOTAL_WEAPON_SLOTS - 1;

					if (m_nSelectedWepSlot == WEAPONSLOT_UNARMED)
						break;

					if (HasWeaponSlot(m_nSelectedWepSlot) && GetWeapon(m_nSelectedWepSlot).HasWeaponAmmoToBeUsed())
						break;
					
					--m_nSelectedWepSlot;
				} while (m_nSelectedWepSlot != WEAPONSLOT_UNARMED);
#ifdef FIX_BUGS
				goto switchDetectDone;
#endif

			}
		}
	}
	
spentAmmoCheck:
	if (CWeaponInfo::GetWeaponInfo(GetWeapon()->m_eWeaponType)->m_eWeaponFire != WEAPON_FIRE_MELEE
		&& (!padUsed->GetWeapon() || GetWeapon()->m_eWeaponType != WEAPONTYPE_MINIGUN)) {
		if (GetWeapon()->m_nAmmoTotal <= 0) {
			if (TheCamera.PlayerWeaponMode.Mode == CCam::MODE_M16_1STPERSON
				|| TheCamera.PlayerWeaponMode.Mode == CCam::MODE_SNIPER
				|| TheCamera.PlayerWeaponMode.Mode == CCam::MODE_ROCKETLAUNCHER)
				return;

			if (GetWeapon()->m_eWeaponType == WEAPONTYPE_DETONATOR
				&& GetWeapon(WEAPONSLOT_PROJECTILE).m_eWeaponType == WEAPONTYPE_DETONATOR_GRENADE)
				m_nSelectedWepSlot = WEAPONSLOT_PROJECTILE;
			else
				m_nSelectedWepSlot = m_currentWeapon - 1;

			for (; m_nSelectedWepSlot >= WEAPONSLOT_UNARMED; --m_nSelectedWepSlot) {

				// BUG: m_nSelectedWepSlot and GetWeapon(..) takes slot in VC but they compared them against weapon types in whole condition! jeez
#ifdef FIX_BUGS
				if (m_nSelectedWepSlot == WEAPONSLOT_MELEE ||
					GetWeapon(m_nSelectedWepSlot).m_nAmmoTotal > 0 && (m_nSelectedWepSlot != WEAPONSLOT_PROJECTILE || GetWeapon(WEAPONSLOT_PROJECTILE).m_eWeaponType == WEAPONTYPE_DETONATOR_GRENADE)) {
#else
				if (m_nSelectedWepSlot == WEAPONTYPE_BASEBALLBAT && GetWeapon(WEAPONTYPE_BASEBALLBAT).m_eWeaponType == WEAPONTYPE_BASEBALLBAT
					|| GetWeapon(m_nSelectedWepSlot).m_nAmmoTotal > 0
					&& m_nSelectedWepSlot != WEAPONTYPE_MOLOTOV && m_nSelectedWepSlot != WEAPONTYPE_GRENADE && m_nSelectedWepSlot != WEAPONTYPE_TEARGAS) {
#endif
					goto switchDetectDone;
				}
			}
			m_nSelectedWepSlot = WEAPONSLOT_UNARMED;
		}
	}

switchDetectDone:
	if (m_nSelectedWepSlot != m_currentWeapon) {
		if (m_nPedState != PED_ATTACK && m_nPedState != PED_AIMGUN && m_nPedState != PED_FIGHT) {
			RemoveWeaponAnims(m_currentWeapon, -1000.0f);
			MakeChangesForNewWeapon(m_nSelectedWepSlot);
		}
	}
}

void
CPlayerPed::PlayerControlM16(CPad *padUsed)
{
	ProcessWeaponSwitch(padUsed);
	TheCamera.PlayerExhaustion = (1.0f - (TimeCanRun() - -150.0f) / 300.0f) * 0.9f + 0.1f;

	if (padUsed->DuckJustDown() && !bIsDucking && m_nMoveState != PEDMOVE_SPRINT) {
		bCrouchWhenShooting = true;
		SetDuck(60000, true);
	} else if (bIsDucking && (padUsed->DuckJustDown() || m_nMoveState == PEDMOVE_SPRINT)) {
		ClearDuck(true);
		bCrouchWhenShooting = false;
	}

	if (!padUsed->GetTarget() && !m_attachedTo) {
		RestorePreviousState();
		TheCamera.ClearPlayerWeaponMode();
	}

	if (padUsed->GetWeapon() && CTimer::GetTimeInMilliseconds() > GetWeapon()->m_nTimer) {
		if (GetWeapon()->m_eWeaponState == WEAPONSTATE_OUT_OF_AMMO) {
			DMAudio.PlayFrontEndSound(SOUND_WEAPON_SNIPER_SHOT_NO_ZOOM, 0.f);
			GetWeapon()->m_nTimer = CWeaponInfo::GetWeaponInfo(GetWeapon()->m_eWeaponType)->m_nFiringRate + CTimer::GetTimeInMilliseconds();
		} else {
			CVector firePos(0.0f, 0.0f, 0.6f);
			firePos = GetMatrix() * firePos;
			GetWeapon()->Fire(this, &firePos);
			PadDownPressedInMilliseconds() = CTimer::GetTimeInMilliseconds();
		}
	} else if (CTimer::GetTimeInMilliseconds() > GetWeapon()->m_nTimer &&
		CTimer::GetTimeInMilliseconds() - CTimer::GetTimeStepInMilliseconds() < GetWeapon()->m_nTimer && GetWeapon()->m_eWeaponState != WEAPONSTATE_OUT_OF_AMMO) {
		DMAudio.PlayFrontEndSound(SOUND_WEAPON_AK47_BULLET_ECHO, GetWeapon()->m_eWeaponType);
	}
	GetWeapon()->Update(m_audioEntityId, nil);
}

void
CPlayerPed::PlayerControlFighter(CPad *padUsed)
{
	float leftRight = padUsed->GetPedWalkLeftRight();
	float upDown = padUsed->GetPedWalkUpDown();
	float padMove = CVector2D(leftRight, upDown).Magnitude();

	if (padMove > 0.0f) {
		m_fRotationDest = CGeneral::GetRadianAngleBetweenPoints(0.0f, 0.0f, -leftRight, upDown) - TheCamera.Orientation;
		m_takeAStepAfterAttack = padMove > (2 * PAD_MOVE_TO_GAME_WORLD_MOVE);
		if (padUsed->GetSprint() && padMove > (1 * PAD_MOVE_TO_GAME_WORLD_MOVE))
			bIsAttacking = false;
	}

	if (!CWeaponInfo::GetWeaponInfo(GetWeapon()->m_eWeaponType)->IsFlagSet(WEAPONFLAG_HEAVY) && padUsed->JumpJustDown()) {
		if (m_nEvadeAmount != 0 && m_pEvadingFrom) {
			SetEvasiveDive((CPhysical*)m_pEvadingFrom, 1);
			m_nEvadeAmount = 0;
			m_pEvadingFrom = nil;
		} else {
			SetJump();
		}
	}
}

void
CPlayerPed::PlayerControl1stPersonRunAround(CPad *padUsed)
{
	float leftRight = padUsed->GetPedWalkLeftRight();
	float upDown = padUsed->GetPedWalkUpDown();
	float padMove = CVector2D(leftRight, upDown).Magnitude();
	float padMoveInGameUnit = padMove / PAD_MOVE_TO_GAME_WORLD_MOVE;
	if (padMoveInGameUnit > 0.0f) {
		m_fRotationDest = CGeneral::LimitRadianAngle(TheCamera.Orientation);
		MoveSpeed() = Min(padMoveInGameUnit, 0.07f * CTimer::GetTimeStep() + MoveSpeed());
	} else {
		MoveSpeed() = 0.0f;
	}

	if (m_nPedState == PED_JUMP) {
		if (bIsInTheAir) {
			if (bUsesCollision && !bHitSteepSlope && (!bHitSomethingLastFrame || m_vecDamageNormal.z > 0.6f)
				&& m_fDistanceTravelled < CTimer::GetTimeStepInSeconds() && m_vecMoveSpeed.MagnitudeSqr() < 0.01f) {

				float angleSin = Sin(m_fRotationCur); // originally sin(DEGTORAD(RADTODEG(m_fRotationCur))) o_O
				float angleCos = Cos(m_fRotationCur);
				ApplyMoveForce(-angleSin * 3.0f, 3.0f * angleCos, 0.05f);
			}
		} else if (bIsLanding) {
			MoveSpeed() = 0.0f;
		}
	}

	if (m_nPedState == PED_ANSWER_MOBILE) {
		SetRealMoveAnim();
		return;
	}

	if (!CWeaponInfo::GetWeaponInfo(GetWeapon()->m_eWeaponType)->IsFlagSet(WEAPONFLAG_HEAVY) && padUsed->GetSprint()) {
		m_nMoveState = PEDMOVE_SPRINT;
	}
	// Same as the third-person path: the air clips own the body, so do not
	// rebuild the ground movement blend while the ped is off its feet.
	if (m_nPedState != PED_FIGHT && !bIsInTheAir && m_nPedState != PED_JUMP)
		SetRealMoveAnim();

	if (!bIsInTheAir && !(CWeaponInfo::GetWeaponInfo(GetWeapon()->m_eWeaponType)->IsFlagSet(WEAPONFLAG_HEAVY)) &&
		padUsed->JumpJustDown() && m_nPedState != PED_JUMP) {

		ClearAttack();
		ClearWeaponTarget();
		if (m_nEvadeAmount != 0 && m_pEvadingFrom) {
			SetEvasiveDive((CPhysical*)m_pEvadingFrom, 1);
			m_nEvadeAmount = 0;
			m_pEvadingFrom = nil;
		} else if (!TryToClimb()) {
			// SA tries the climb first: a jump pressed against a wall the ped
			// can grab becomes a climb instead of a jump, and the jump only
			// happens when the scan found nothing.
			SetJump();
		}
	}

	// FIX: Fact that PlayIdleAnimations only called through PlayerControlZelda was making it visible to only Classic control players. This isn't fair!
#ifdef FIX_BUGS
	if (m_nPedState != PED_FIGHT)
		PlayIdleAnimations(padUsed);
#endif
}

void
CPlayerPed::KeepAreaAroundPlayerClear(void)
{
	BuildPedLists();
	for (int i = 0; i < m_numNearPeds; ++i) {
		CPed *nearPed = m_nearPeds[i];
		if (nearPed->CharCreatedBy == RANDOM_CHAR && nearPed->m_nPedState != PED_DRIVING && !nearPed->DyingOrDead()) {
			if (nearPed->GetIsOnScreen()) {
				if (nearPed->m_objective == OBJECTIVE_NONE) {
					nearPed->SetFindPathAndFlee(this, 5000, true);
				} else {
					if (nearPed->EnteringCar())
						nearPed->QuitEnteringCar();

					nearPed->ClearObjective();
				}
			} else {
				nearPed->FlagToDestroyWhenNextProcessed();
			}
		}
	}
	CVector playerPos = (InVehicle() ? m_pMyVehicle->GetPosition() : GetPosition());

	CVector pos = GetPosition();
	int16 lastVehicle;
	CEntity *vehicles[8];
	CWorld::FindObjectsInRange(pos, CHECK_NEARBY_THINGS_MAX_DIST, true, &lastVehicle, 6, vehicles, false, true, false, false, false);

	for (int i = 0; i < lastVehicle; i++) {
		CVehicle *veh = (CVehicle*)vehicles[i];
		if (veh->VehicleCreatedBy != MISSION_VEHICLE) {
			if (veh->GetStatus() != STATUS_PLAYER && veh->GetStatus() != STATUS_PLAYER_DISABLED) {
				if ((veh->GetPosition() - playerPos).MagnitudeSqr() > 25.0f) {
					veh->AutoPilot.m_nTempAction = TEMPACT_WAIT;
					veh->AutoPilot.m_nTimeTempAction = CTimer::GetTimeInMilliseconds() + 5000;
				} else {
					if (DotProduct2D(playerPos - veh->GetPosition(), veh->GetForward()) > 0.0f)
						veh->AutoPilot.m_nTempAction = TEMPACT_REVERSE;
					else
						veh->AutoPilot.m_nTempAction = TEMPACT_GOFORWARD;

					veh->AutoPilot.m_nTimeTempAction = CTimer::GetTimeInMilliseconds() + 2000;
				}
				CCarCtrl::PossiblyRemoveVehicle(veh);
			}
		}
	}
}

void
CPlayerPed::EvaluateNeighbouringTarget(CEntity *candidate, CEntity **targetPtr, float *lastCloseness, float distLimit, float angleOffset, bool lookToLeft, bool priority)
{
	// priority param is unused
	CVector distVec = candidate->GetPosition() - GetPosition();
	if (distVec.Magnitude2D() <= distLimit) {
		if (!DoesTargetHaveToBeBroken(candidate->GetPosition(), GetWeapon())) {
			float angleBetweenUs = CGeneral::GetATanOfXY(candidate->GetPosition().x - TheCamera.GetPosition().x,
				candidate->GetPosition().y - TheCamera.GetPosition().y);

			angleBetweenUs = CGeneral::LimitAngle(angleBetweenUs - angleOffset);
			float closeness;
			if (lookToLeft) {
				closeness = angleBetweenUs > 0.0f ? -Abs(angleBetweenUs) : -100000.0f;
			} else {
				closeness = angleBetweenUs > 0.0f ? -100000.0f : -Abs(angleBetweenUs);
			}

			if (closeness > *lastCloseness) {
				*targetPtr = candidate;
				*lastCloseness = closeness;
			}
		}
	}
}

void
CPlayerPed::EvaluateTarget(CEntity *candidate, CEntity **targetPtr, float *lastCloseness, float distLimit, float angleOffset, bool priority)
{
	CVector distVec = candidate->GetPosition() - GetPosition();
	float dist = distVec.Magnitude2D();
	if (dist <= distLimit) {
		if (!DoesTargetHaveToBeBroken(candidate->GetPosition(), GetWeapon())) {
			float angleBetweenUs = CGeneral::GetATanOfXY(distVec.x, distVec.y);
			angleBetweenUs = CGeneral::LimitAngle(angleBetweenUs - angleOffset);

			float closeness = -dist - 5.0f * Abs(angleBetweenUs);
			if (priority) {
				closeness += 30.0f;
			}

			if (closeness > *lastCloseness) {
				*targetPtr = candidate;
				*lastCloseness = closeness;
			}
		}
	}
}

bool
CPlayerPed::CanIKReachThisTarget(CVector target, CWeapon* weapon, bool zRotImportant)
{
	float angleToFace = CGeneral::GetRadianAngleBetweenPoints(target.x, target.y, GetPosition().x, GetPosition().y);
	float angleDiff = CGeneral::LimitRadianAngle(angleToFace - m_fRotationCur);

	return (!zRotImportant || CWeaponInfo::GetWeaponInfo(weapon->m_eWeaponType)->IsFlagSet(WEAPONFLAG_CANAIM_WITHARM) || Abs(angleDiff) <= HALFPI) &&
		(CWeaponInfo::GetWeaponInfo(weapon->m_eWeaponType)->IsFlagSet(WEAPONFLAG_CANAIM_WITHARM) || Abs(target.z - GetPosition().z) <= (target - GetPosition()).Magnitude2D());
}

void
CPlayerPed::RotatePlayerToTrackTarget(void)
{
	if (CWeaponInfo::GetWeaponInfo(GetWeapon()->m_eWeaponType)->IsFlagSet(WEAPONFLAG_CANAIM_WITHARM))
		return;

	float angleToFace = CGeneral::GetRadianAngleBetweenPoints(
		m_pPointGunAt->GetPosition().x, m_pPointGunAt->GetPosition().y,
		GetPosition().x, GetPosition().y);

	float angleDiff = CGeneral::LimitRadianAngle(m_fRotationCur - angleToFace);
	if (angleDiff < -DEGTORAD(25.0f)) {
		m_fRotationCur -= angleDiff + DEGTORAD(25.0f);
		m_fRotationDest -= angleDiff + DEGTORAD(25.0f);

	} else if (angleDiff > DEGTORAD(25.0f)) {
		m_fRotationCur -= angleDiff - DEGTORAD(25.0f);
		m_fRotationDest -= angleDiff - DEGTORAD(25.0f);
	}
}

bool
CPlayerPed::FindNextWeaponLockOnTarget(CEntity *previousTarget, bool lookToLeft)
{
	CEntity *nextTarget = nil;
	float weaponRange = CWeaponInfo::GetWeaponInfo(GetWeapon()->m_eWeaponType)->m_fRange;
	// nextTarget = nil; // duplicate
	float lastCloseness = -10000.0f;
	// CGeneral::GetATanOfXY(GetForward().x, GetForward().y); // unused
	CVector distVec = previousTarget->GetPosition() - TheCamera.GetPosition();
	float referenceBeta = CGeneral::GetATanOfXY(distVec.x, distVec.y);

	for (int h = CPools::GetPedPool()->GetSize() - 1; h >= 0; h--) {
		CPed *pedToCheck = CPools::GetPedPool()->GetSlot(h);
		if (pedToCheck) {
			if (pedToCheck != this && pedToCheck != previousTarget) {
				if (!pedToCheck->DyingOrDead()
#ifndef AIMING_VEHICLE_OCCUPANTS // Mobile thing
					&& (!pedToCheck->bInVehicle || (pedToCheck->m_pMyVehicle && pedToCheck->m_pMyVehicle->IsBike()))
#endif
					&& pedToCheck->m_leader != this && !pedToCheck->bNeverEverTargetThisPed
					&& OurPedCanSeeThisOne(pedToCheck, true) && CanIKReachThisTarget(pedToCheck->GetPosition(), GetWeapon(), true)) {

					EvaluateNeighbouringTarget(pedToCheck, &nextTarget, &lastCloseness,
						weaponRange, referenceBeta, lookToLeft, IsThisPedAnAimingPriority(pedToCheck));
				}
			}
		}
	}
	for (int i = 0; i < ARRAY_SIZE(m_nTargettableObjects); i++) {
		CObject *obj = CPools::GetObjectPool()->GetAt(m_nTargettableObjects[i]);
		if (obj && !obj->bHasBeenDamaged && CanIKReachThisTarget(obj->GetPosition(), GetWeapon(), true))
			EvaluateNeighbouringTarget(obj, &nextTarget, &lastCloseness, weaponRange, referenceBeta, lookToLeft, true);
	}
	if (!nextTarget)
		return false;

	SetWeaponLockOnTarget(nextTarget);
	bDontAllowWeaponChange = true;
	SetPointGunAt(nextTarget);
	return true;
}

bool
CPlayerPed::FindWeaponLockOnTarget(void)
{
	CEntity *nextTarget = nil;
	float weaponRange = CWeaponInfo::GetWeaponInfo(GetWeapon()->m_eWeaponType)->m_fRange;

	if (m_pPointGunAt) {
		CVector distVec = m_pPointGunAt->GetPosition() - GetPosition();
		if (distVec.Magnitude2D() > weaponRange) {
			SetWeaponLockOnTarget(nil);
			return false;
		} else {
			return true;
		}
	}

	// nextTarget = nil; // duplicate
	float lastCloseness = -10000.0f;
	float referenceBeta = CGeneral::GetATanOfXY(GetForward().x, GetForward().y);
	for (int h = CPools::GetPedPool()->GetSize() - 1; h >= 0; h--) {
		CPed *pedToCheck = CPools::GetPedPool()->GetSlot(h);
		if (pedToCheck) {
			if (pedToCheck != this) {
				if (!pedToCheck->DyingOrDead()
#ifndef AIMING_VEHICLE_OCCUPANTS // Mobile thing
					&& (!pedToCheck->bInVehicle || (pedToCheck->m_pMyVehicle && pedToCheck->m_pMyVehicle->IsBike()))
#endif
					&& pedToCheck->m_leader != this && !pedToCheck->bNeverEverTargetThisPed
					&& OurPedCanSeeThisOne(pedToCheck) && CanIKReachThisTarget(pedToCheck->GetPosition(), GetWeapon(), true)) {

					EvaluateTarget(pedToCheck, &nextTarget, &lastCloseness,
						weaponRange, referenceBeta, IsThisPedAnAimingPriority(pedToCheck));
				}
			}
		}
	}
	for (int i = 0; i < ARRAY_SIZE(m_nTargettableObjects); i++) {
		CObject *obj = CPools::GetObjectPool()->GetAt(m_nTargettableObjects[i]);
		if (obj && !obj->bHasBeenDamaged && CanIKReachThisTarget(obj->GetPosition(), GetWeapon(), true))
			EvaluateTarget(obj, &nextTarget, &lastCloseness, weaponRange, referenceBeta, true);
	}
	if (!nextTarget)
		return false;

	SetWeaponLockOnTarget(nextTarget);
	bDontAllowWeaponChange = true;
	SetPointGunAt(nextTarget);
	Say(SOUND_PED_AIMING);
	return true;
}

void
CPlayerPed::ProcessAnimGroups(void)
{
	AssocGroupId groupToSet;
#ifdef PC_PLAYER_CONTROLS
	if ((m_fWalkAngle <= -DEGTORAD(50.0f) || m_fWalkAngle >= DEGTORAD(50.0f))
		&& TheCamera.Cams[TheCamera.ActiveCam].Using3rdPersonMouseCam()
		&& CanStrafeOrMouseControl()) {

		if (m_fWalkAngle >= -DEGTORAD(130.0f) && m_fWalkAngle <= DEGTORAD(130.0f)) {
			if (m_fWalkAngle > 0.0f) {
				if (GetWeapon()->m_eWeaponType == WEAPONTYPE_ROCKETLAUNCHER)
					groupToSet = ANIM_GROUP_PLAYERROCKET;
				else if (GetWeapon()->m_eWeaponType == WEAPONTYPE_CHAINSAW ||
					GetWeapon()->m_eWeaponType == WEAPONTYPE_FLAMETHROWER ||
					GetWeapon()->m_eWeaponType == WEAPONTYPE_MINIGUN)
					groupToSet = ANIM_GROUP_PLAYERCSAW;
				else
					groupToSet = ANIM_GROUP_PLAYER;
			} else {
				if (GetWeapon()->m_eWeaponType == WEAPONTYPE_ROCKETLAUNCHER)
					groupToSet = ANIM_GROUP_PLAYERROCKET;
				else if (GetWeapon()->m_eWeaponType == WEAPONTYPE_CHAINSAW ||
					GetWeapon()->m_eWeaponType == WEAPONTYPE_FLAMETHROWER ||
					GetWeapon()->m_eWeaponType == WEAPONTYPE_MINIGUN)
					groupToSet = ANIM_GROUP_PLAYERCSAW;
				else
					groupToSet = ANIM_GROUP_PLAYER;
			}
		} else {
			if (GetWeapon()->m_eWeaponType == WEAPONTYPE_ROCKETLAUNCHER)
				groupToSet = ANIM_GROUP_PLAYERROCKET;
			else if (GetWeapon()->m_eWeaponType == WEAPONTYPE_CHAINSAW ||
				GetWeapon()->m_eWeaponType == WEAPONTYPE_FLAMETHROWER ||
				GetWeapon()->m_eWeaponType == WEAPONTYPE_MINIGUN)
				groupToSet = ANIM_GROUP_PLAYERCSAW;
			else
				groupToSet = ANIM_GROUP_PLAYER;
		}
	} else
#endif
	{
		if (GetWeapon()->m_eWeaponType == WEAPONTYPE_ROCKETLAUNCHER) {
			groupToSet = ANIM_GROUP_PLAYERROCKET;
		} else {
			if (GetWeapon()->m_eWeaponType == WEAPONTYPE_BASEBALLBAT
				 || GetWeapon()->m_eWeaponType == WEAPONTYPE_MACHETE
				 || GetWeapon()->m_eWeaponType == WEAPONTYPE_GOLFCLUB
				 || GetWeapon()->m_eWeaponType == WEAPONTYPE_KATANA)
				groupToSet = ANIM_GROUP_PLAYERBBBAT;
			else if (GetWeapon()->m_eWeaponType == WEAPONTYPE_CHAINSAW ||
				GetWeapon()->m_eWeaponType == WEAPONTYPE_FLAMETHROWER ||
				GetWeapon()->m_eWeaponType == WEAPONTYPE_MINIGUN)
				groupToSet = ANIM_GROUP_PLAYERCSAW;
			else if (GetWeapon()->m_eWeaponType != WEAPONTYPE_COLT45 && GetWeapon()->m_eWeaponType != WEAPONTYPE_UZI
				// I hope this is an inlined function...
				&& GetWeapon()->m_eWeaponType != WEAPONTYPE_PYTHON && GetWeapon()->m_eWeaponType != WEAPONTYPE_TEC9
				&& GetWeapon()->m_eWeaponType != WEAPONTYPE_SILENCED_INGRAM && GetWeapon()->m_eWeaponType != WEAPONTYPE_MP5
				&& GetWeapon()->m_eWeaponType != WEAPONTYPE_CAMERA) {
				if (!GetWeapon()->IsType2Handed()) {
					groupToSet = ANIM_GROUP_PLAYER;
				} else {
					groupToSet = ANIM_GROUP_PLAYER2ARMED;
				}
			} else {
				groupToSet = ANIM_GROUP_PLAYER;
			}
		}
	}

	if (m_animGroup != groupToSet) {
		m_animGroup = groupToSet;
		ReApplyMoveAnims();
	}
}

void
CPlayerPed::ProcessPlayerWeapon(CPad *padUsed)
{
	CWeaponInfo *weaponInfo = CWeaponInfo::GetWeaponInfo(GetWeapon()->m_eWeaponType);
	if (m_bHasLockOnTarget && !m_pPointGunAt) {
		TheCamera.ClearPlayerWeaponMode();
		CWeaponEffects::ClearCrossHair();
		ClearPointGunAt();
	}

	if (padUsed->DuckJustDown() && !bIsDucking && m_nMoveState != PEDMOVE_SPRINT) {
#ifdef FIX_BUGS
		// fix tommy being locked into looking at the same spot if you duck just after starting to shoot
		if(!m_pPointGunAt)
			ClearPointGunAt();
#endif
		bCrouchWhenShooting = true;
		SetDuck(60000, true);
	} else if (bIsDucking && (padUsed->DuckJustDown() || m_nMoveState == PEDMOVE_SPRINT ||
		padUsed->GetSprint() || padUsed->JumpJustDown() || padUsed->ExitVehicleJustDown())) {

#ifdef FIX_BUGS
		// same fix as above except for standing up
		if(!m_pPointGunAt)
			ClearPointGunAt();
#endif
		ClearDuck(true);
		bCrouchWhenShooting = false;
	}

	if(weaponInfo->IsFlagSet(WEAPONFLAG_CANAIM))
		m_wepAccuracy = 95;
	else
		m_wepAccuracy = 100;

	if (!m_pFire) {
		eWeaponType weapon = GetWeapon()->m_eWeaponType;
		const bool use3rdPersonRifleFreeAim =
#ifdef FREE_CAM
			CCamera::bFreeCam && TheCamera.Cams[0].Using3rdPersonMouseCam();
#else
			false;
#endif
		const bool force1stPerson = (weapon == WEAPONTYPE_ROCKETLAUNCHER || weapon == WEAPONTYPE_SNIPERRIFLE ||
			weapon == WEAPONTYPE_LASERSCOPE || weapon == WEAPONTYPE_CAMERA) ||
			(!use3rdPersonRifleFreeAim && (weapon == WEAPONTYPE_M4 || weapon == WEAPONTYPE_RUGER || weapon == WEAPONTYPE_M60));
		if (force1stPerson) {

			if (padUsed->TargetJustDown() || TheCamera.m_bJustJumpedOutOf1stPersonBecauseOfTarget) {
#ifdef FREE_CAM
				if (CCamera::bFreeCam && TheCamera.Cams[0].Using3rdPersonMouseCam()) {
					m_fRotationCur = CGeneral::LimitRadianAngle(-TheCamera.Orientation);
					SetHeading(m_fRotationCur);
				}
#endif
				if (weapon == WEAPONTYPE_ROCKETLAUNCHER)
					TheCamera.SetNewPlayerWeaponMode(CCam::MODE_ROCKETLAUNCHER, 0, 0);
				else if (weapon == WEAPONTYPE_SNIPERRIFLE || weapon == WEAPONTYPE_LASERSCOPE)
					TheCamera.SetNewPlayerWeaponMode(CCam::MODE_SNIPER, 0, 0);
				else if (weapon == WEAPONTYPE_CAMERA)
					TheCamera.SetNewPlayerWeaponMode(CCam::MODE_CAMERA, 0, 0);
				else
					TheCamera.SetNewPlayerWeaponMode(CCam::MODE_M16_1STPERSON, 0, 0);

				MoveSpeed() = 0.0f;
				CAnimManager::BlendAnimation(GetClump(), ANIM_GROUP_DEFAULT, ANIM_ID_IDLE, 1000.0f);
				SetPedState(PED_SNIPER_MODE);
				return;
			}
			if (!TheCamera.Using1stPersonWeaponMode())
				if (weapon == WEAPONTYPE_ROCKETLAUNCHER || weapon == WEAPONTYPE_SNIPERRIFLE || weapon == WEAPONTYPE_LASERSCOPE || weapon == WEAPONTYPE_CAMERA)
					return;
		}
	}

	if (padUsed->GetWeapon() && m_nMoveState != PEDMOVE_SPRINT) {
		if (m_nSelectedWepSlot == m_currentWeapon) {
			if (m_pPointGunAt) {
				if (m_nPedState == PED_ATTACK) {
					AttackButtonCounter() *= Pow(0.94f, CTimer::GetTimeStep());
				} else {
					AttackButtonCounter() = 0.0f;
				}
				SetAttack(m_pPointGunAt);
			} else {
				if (m_nPedState == PED_ATTACK) {
					if (padUsed->WeaponJustDown()) {
						HaveTargetSelected() = true;
					} else if (!HaveTargetSelected()) {
						AttackButtonCounter() += CTimer::GetTimeStepNonClipped();
					}
				} else {
					AttackButtonCounter() = 0.0f;
					HaveTargetSelected() = false;
				}
				if (GetWeapon()->m_eWeaponType != WEAPONTYPE_UNARMED && GetWeapon()->m_eWeaponType != WEAPONTYPE_BRASSKNUCKLE &&
					!weaponInfo->IsFlagSet(WEAPONFLAG_FIGHTMODE)) {

					if (GetWeapon()->m_eWeaponType != WEAPONTYPE_DETONATOR && GetWeapon()->m_eWeaponType != WEAPONTYPE_DETONATOR_GRENADE ||
						padUsed->WeaponJustDown())
						SetAttack(nil);

				} else if (padUsed->WeaponJustDown()) {
					if (MoveSpeed() < 1.0f || m_nPedState == PED_FIGHT)
						StartFightAttack(padUsed->GetWeapon());
					else
						SetAttack(nil);
				}
			}
		}
	} else {
		m_pedIK.m_flags &= ~CPedIK::LOOKAROUND_HEAD_ONLY;
		if (m_nPedState == PED_ATTACK) {
			HaveTargetSelected() = true;
			bIsAttacking = false;
		}
	}

#ifdef FREE_CAM
	static int8 changedHeadingRate = 0;
	static int8 pointedGun = 0;
	if (changedHeadingRate == 2) changedHeadingRate = 1;
	if (pointedGun == 2) pointedGun = 1;

	// Rotate player/arm when shooting. We don't have auto-rotation anymore
	if (CCamera::m_bUseMouse3rdPerson && CCamera::bFreeCam &&
		m_nSelectedWepSlot == m_currentWeapon && m_nMoveState != PEDMOVE_SPRINT) {

#define CAN_AIM_WITH_ARM (weaponInfo->IsFlagSet(WEAPONFLAG_CANAIM_WITHARM) && !bIsDucking && !bCrouchWhenShooting)
#define CAN_AIM_3RD_PERSON (weaponInfo->m_AnimToPlay != ANIM_GROUP_DEFAULT && \
	weaponInfo->m_eWeaponFire == WEAPON_FIRE_INSTANT_HIT && \
	GetWeapon()->m_eWeaponType != WEAPONTYPE_SNIPERRIFLE && \
	GetWeapon()->m_eWeaponType != WEAPONTYPE_LASERSCOPE)
		// Weapons except throwable and melee ones
		if (weaponInfo->m_nWeaponSlot > 2) {
			if ((padUsed->GetTarget() && CAN_AIM_3RD_PERSON) || padUsed->GetWeapon()) {
				float limitedCam = CGeneral::LimitRadianAngle(-TheCamera.Orientation);

				m_cachedCamSource = TheCamera.Cams[TheCamera.ActiveCam].Source;
				m_cachedCamFront = TheCamera.Cams[TheCamera.ActiveCam].Front;
				m_cachedCamUp = TheCamera.Cams[TheCamera.ActiveCam].Up;
				
				// On this one we can rotate arm (or aim 3rd-person while holding target).
				if (CAN_AIM_WITH_ARM || (padUsed->GetTarget() && CAN_AIM_3RD_PERSON)) {
					pointedGun = 2;
					m_bFreeAimActive = true;
					SetLookFlag(limitedCam, true, true);
					SetAimFlag(limitedCam);
					SetLookTimer(INT32_MAX);
					((CPlayerPed*)this)->FPSMoveHeading() = TheCamera.Find3rdPersonQuickAimPitch();
					if (m_nPedState != PED_ATTACK && m_nPedState != PED_AIMGUN && m_nPedState != PED_FIGHT) {
						// This is a seperate ped state just for pointing gun. Used for target button
						SetPointGunAt(nil);
					}
					if (!CAN_AIM_WITH_ARM) {
						m_fRotationDest = limitedCam;
						changedHeadingRate = 2;
						m_headingRate = 12.5f;
						if (padUsed->TargetJustDown() || padUsed->WeaponJustDown()) {
							m_fRotationCur = CGeneral::LimitRadianAngle(m_fRotationCur);
							float limitedRotDest = m_fRotationDest;
							if (m_fRotationCur - PI > m_fRotationDest)
								limitedRotDest += 2 * PI;
							else if (PI + m_fRotationCur < m_fRotationDest)
								limitedRotDest -= 2 * PI;
							m_fRotationCur += (limitedRotDest - m_fRotationCur) / 2;
						}
					}
				} else {
					m_fRotationDest = limitedCam;
					changedHeadingRate = 2;
					m_headingRate = 12.5f;

					// Anim. fix for shotgun, ak47 and m16 (we must finish rot. it quickly)
					if (weaponInfo->IsFlagSet(WEAPONFLAG_CANAIM) && padUsed->WeaponJustDown()) {
						m_fRotationCur = CGeneral::LimitRadianAngle(m_fRotationCur);
						float limitedRotDest = m_fRotationDest;

						if (m_fRotationCur - PI > m_fRotationDest) {
							limitedRotDest += 2 * PI;
						} else if (PI + m_fRotationCur < m_fRotationDest) {
							limitedRotDest -= 2 * PI;
						}

						m_fRotationCur += (limitedRotDest - m_fRotationCur) / 2;
					}
				}
			}
		}
#undef CAN_AIM_3RD_PERSON
#undef CAN_AIM_WITH_ARM
	}
	if (changedHeadingRate == 1) {
		changedHeadingRate = 0;
		RestoreHeadingRate();
	}
	if (pointedGun == 1) {
		if (m_nPedState == PED_ATTACK && padUsed->GetWeapon()) {
			float limitedCam = CGeneral::LimitRadianAngle(-TheCamera.Orientation);
			SetAimFlag(limitedCam);
			((CPlayerPed*)this)->FPSMoveHeading() = TheCamera.Find3rdPersonQuickAimPitch();
			m_bFreeAimActive = true;
		} else {
			pointedGun = 0;
			if (m_nPedState == PED_AIMGUN)
				ClearPointGunAt();
			else
				m_bFreeAimActive = false;
		}
	}
#endif

	if (padUsed->GetTarget() && m_nSelectedWepSlot == m_currentWeapon && m_nMoveState != PEDMOVE_SPRINT && !TheCamera.Using1stPersonWeaponMode() && weaponInfo->IsFlagSet(WEAPONFLAG_CANAIM)) {
		if (m_pPointGunAt) {
			// what??
			if (!m_pPointGunAt
#ifdef FREE_CAM
				|| (!CCamera::bFreeCam && CCamera::m_bUseMouse3rdPerson)
#else
				|| CCamera::m_bUseMouse3rdPerson
#endif		
			) {
				ClearWeaponTarget();
				return;
			}

			if (m_pPointGunAt->IsPed() && (
#ifndef AIMING_VEHICLE_OCCUPANTS
				(((CPed*)m_pPointGunAt)->bInVehicle && (!((CPed*)m_pPointGunAt)->m_pMyVehicle || !((CPed*)m_pPointGunAt)->m_pMyVehicle->IsBike())) ||
#endif
				!CGame::nastyGame && ((CPed*)m_pPointGunAt)->DyingOrDead())) {
				ClearWeaponTarget();
				return;
			}
			if (CPlayerPed::DoesTargetHaveToBeBroken(m_pPointGunAt->GetPosition(), GetWeapon()) || 
				(!bCanPointGunAtTarget && !weaponInfo->IsFlagSet(WEAPONFLAG_CANAIM_WITHARM))) { // this line isn't on Mobile, idk why
				ClearWeaponTarget();
				return;
			}

			if (m_pPointGunAt) {
				RotatePlayerToTrackTarget();
			}

			if (m_pPointGunAt) {
				if (padUsed->ShiftTargetLeftJustDown())
					FindNextWeaponLockOnTarget(m_pPointGunAt, true);
				if (padUsed->ShiftTargetRightJustDown())
					FindNextWeaponLockOnTarget(m_pPointGunAt, false);
			}
			TheCamera.SetNewPlayerWeaponMode(CCam::MODE_SYPHON, 0, 0);
			TheCamera.UpdateAimingCoors(m_pPointGunAt->GetPosition());

#ifdef ANDROID
		} else if (!CCamera::m_bUseMouse3rdPerson || CCamera::bFreeCam) {
#else
		} else if (!CCamera::m_bUseMouse3rdPerson) {
#endif
			if (padUsed->TargetJustDown() || TheCamera.m_bJustJumpedOutOf1stPersonBecauseOfTarget)
				FindWeaponLockOnTarget();
		}
	} else if (m_pPointGunAt) {
		ClearWeaponTarget();
	}

	if (m_pPointGunAt) {
		CVector markPos;
		if (m_pPointGunAt->IsPed()) {
			((CPed*)m_pPointGunAt)->m_pedIK.GetComponentPosition(markPos, PED_NODE_UPPER_TORSO);
		} else {
			markPos = m_pPointGunAt->GetPosition();
		}
		if (bCanPointGunAtTarget) {
			CWeaponEffects::MarkTarget(markPos, 64, 0, 0, 255, 0.8f);
		} else {
			CWeaponEffects::MarkTarget(markPos, 64, 32, 0, 255, 0.8f);
		}
	}
	m_bHasLockOnTarget = m_pPointGunAt != nil;
}

bool
CPlayerPed::MovementDisabledBecauseOfTargeting(void)
{
	return m_pPointGunAt && !CWeaponInfo::GetWeaponInfo(GetWeapon()->m_eWeaponType)->IsFlagSet(WEAPONFLAG_CANAIM_WITHARM);
}

// The command lives in player data rather than CPed: it is transient, and
// changing the raw-saved ped layout would invalidate older saves.
static void
DuckRollFinished(CAnimBlendAssociation *, void *data)
{
	CPlayerPedData *playerData = (CPlayerPedData*)data;
	playerData->m_vecFightMovement.x = 0.0f;
}

static void
SetDuckMoveAnimSpeed(CAnimBlendAssociation *anim, float moveCommand)
{
	anim->m_Speed = Max(0.6f, Abs(moveCommand));
}

void
CPlayerPed::PlayerControlDucked(CPad *padUsed)
{
	CVector2D &cmd = m_pPlayerData->m_vecFightMovement;
	// The player-controlled crouch lasts until cancelled, not for 60 seconds.
	m_duckTimer = CTimer::GetTimeInMilliseconds() + 60000;
	MoveSpeed() = 0.0f;
	m_nMoveState = PEDMOVE_STILL;

	// A lateral command remains latched through the whole roll. It is cleared
	// by the finish callback, including when the association is removed early.
	if (cmd.x != 0.0f) {
		AnimationId rollId = cmd.x < 0.0f ? ANIM_ID_CROUCH_ROLL_L : ANIM_ID_CROUCH_ROLL_R;
		CAnimBlendAssociation *roll = RpAnimBlendClumpGetAssociation(GetClump(), rollId);
		if (roll && roll->IsPlaying() && roll->m_BlendDelta >= 0.0f)
			return;
		cmd.x = 0.0f;
	}

	CAnimBlendAssociation *crouch = RpAnimBlendClumpGetAssociation(GetClump(), ANIM_ID_WEAPON_CROUCH);
	if (!crouch || crouch->m_BlendAmount < 0.99f)
		return;

	float x = Clamp(padUsed->GetPedWalkLeftRight() / 128.0f, -1.0f, 1.0f);
	float y = Clamp(padUsed->GetPedWalkUpDown() / 128.0f, -1.0f, 1.0f);
	float magnitude = Min(1.0f, CVector2D(x, y).Magnitude());
	CWeaponInfo *weapon = CWeaponInfo::GetWeaponInfo(GetWeapon()->m_eWeaponType);
	if (!padUsed->GetTarget() || weapon->m_eWeaponFire == WEAPON_FIRE_MELEE) {
		if (magnitude > 0.0f)
			m_fRotationDest = CGeneral::LimitRadianAngle(
				CGeneral::GetRadianAngleBetweenPoints(0.0f, 0.0f, -x, y) - TheCamera.Orientation);
		x = 0.0f;
		y = -magnitude;
	}

	UpdateDuckMoveCommand(cmd.x, cmd.y, x, y, CTimer::GetTimeStep());

	// Fire and reload use partial associations too. Let them finish instead of
	// continually blending them out with the leg animation on every tick.
	AnimationId fire = GetCrouchFireAnim(weapon);
	AnimationId reload = GetCrouchReloadAnim(weapon);
	if (m_nPedState == PED_ATTACK || m_nPedState == PED_FIGHT ||
		(fire && RpAnimBlendClumpGetAssociation(GetClump(), fire)) ||
		(reload && RpAnimBlendClumpGetAssociation(GetClump(), reload))) {
		cmd = CVector2D(0.0f, 0.0f);
		const AnimationId walks[] = { ANIM_ID_GUNCROUCHFWD, ANIM_ID_GUNCROUCHBWD };
		for (int i = 0; i < ARRAY_SIZE(walks); ++i) {
			CAnimBlendAssociation *walk = RpAnimBlendClumpGetAssociation(GetClump(), walks[i]);
			if (walk) {
				walk->m_Flags |= ANIMATION_IS_BLEND_AUTO_REMOVE;
				walk->m_BlendDelta = -4.0f;
			}
		}
		return;
	}

	if (cmd.x != 0.0f) {
		AnimationId rollId = cmd.x < 0.0f ? ANIM_ID_CROUCH_ROLL_L : ANIM_ID_CROUCH_ROLL_R;
		CAnimBlendAssociation *roll = CAnimManager::BlendAnimation(GetClump(), ANIM_GROUP_DEFAULT, rollId, 8.0f);
		if (roll) {
			// The SA roll is not synchronised with the standing walk cycle.
			roll->m_Flags &= ~ANIMATION_IS_SYNCRONISED;
			roll->Start(0.0f);
			roll->SetFinishCallback(DuckRollFinished, m_pPlayerData);
		} else {
			cmd.x = 0.0f;
		}
		return;
	}

	const AnimationId walkIds[] = { ANIM_ID_GUNCROUCHFWD, ANIM_ID_GUNCROUCHBWD };
	AnimationId wanted = cmd.y < 0.0f ? ANIM_ID_GUNCROUCHFWD : ANIM_ID_GUNCROUCHBWD;
	for (int i = 0; i < ARRAY_SIZE(walkIds); ++i) {
		CAnimBlendAssociation *walk = RpAnimBlendClumpGetAssociation(GetClump(), walkIds[i]);
		if (walk && (cmd.y == 0.0f || walkIds[i] != wanted)) {
			walk->m_Flags |= ANIMATION_IS_BLEND_AUTO_REMOVE;
			walk->m_BlendDelta = -4.0f;
		}
	}
	if (cmd.y != 0.0f) {
		CAnimBlendAssociation *walk = CAnimManager::BlendAnimation(GetClump(), ANIM_GROUP_DEFAULT, wanted, 8.0f);
		if (walk) {
			// Velocity-extraction and synchronisation are distinct SA flags;
			// this adapter conflates them in ANIMATION_IS_SYNCRONISED. Keep extraction
			// but let UpdateTimeStep use the requested playback speed.
			walk->m_Flags &= ~ANIMATION_IS_SYNCRONISED;
			walk->m_Flags |= ANIMATION_IS_PLAYING;
			SetDuckMoveAnimSpeed(walk, cmd.y);
			m_nMoveState = PEDMOVE_WALK;
		}
	}
}

void
CPlayerPed::PlayerControlZelda(CPad *padUsed)
{
	float smoothSprayRate = DoWeaponSmoothSpray();
	float camOrientation = TheCamera.Orientation;
	float leftRight = padUsed->GetPedWalkLeftRight();
	float upDown = padUsed->GetPedWalkUpDown();
	float padMoveInGameUnit;
	bool smoothSprayWithoutMove = false;

	if (MovementDisabledBecauseOfTargeting()) {
		upDown = 0.0f;
		leftRight = 0.0f;
	}

	if (smoothSprayRate > 0.0f && upDown > 0.0f) {
		padMoveInGameUnit = 0.0f;
		smoothSprayWithoutMove = true;
	} else {
		padMoveInGameUnit = CVector2D(leftRight, upDown).Magnitude() / PAD_MOVE_TO_GAME_WORLD_MOVE;
	}

#ifdef FREE_CAM
	if (TheCamera.Cams[0].Using3rdPersonMouseCam() && smoothSprayRate > 0.0f) {
		padMoveInGameUnit = 0.0f;
		smoothSprayWithoutMove = false;
	}
#endif

	if (padMoveInGameUnit > 0.0f || smoothSprayWithoutMove) {
		float padHeading = CGeneral::GetRadianAngleBetweenPoints(0.0f, 0.0f, -leftRight, upDown);
		float neededTurn = CGeneral::LimitRadianAngle(padHeading - camOrientation);
		if (smoothSprayRate > 0.0f) {
			m_fRotationDest = m_fRotationCur - leftRight / 128.0f * smoothSprayRate * CTimer::GetTimeStep();
		} else {
			m_fRotationDest = neededTurn;
		}

		float maxAcc = 0.07f * CTimer::GetTimeStep();
		MoveSpeed() = Min(padMoveInGameUnit, MoveSpeed() + maxAcc);

	} else {
		MoveSpeed() = 0.0f;
	}

	if (m_nPedState == PED_JUMP) {
		if (bIsInTheAir) {
			if (bUsesCollision && !bHitSteepSlope && (!bHitSomethingLastFrame || m_vecDamageNormal.z > 0.6f)
				&& m_fDistanceTravelled < CTimer::GetTimeStepInSeconds() && m_vecMoveSpeed.MagnitudeSqr() < 0.01f) {

				float angleSin = Sin(m_fRotationCur); // originally sin(DEGTORAD(RADTODEG(m_fRotationCur))) o_O
				float angleCos = Cos(m_fRotationCur);
				ApplyMoveForce(-angleSin * 3.0f, 3.0f * angleCos, 0.05f);
			}
		} else if (bIsLanding) {
			MoveSpeed() = 0.0f;
		}
	}

	if (m_nPedState == PED_ANSWER_MOBILE) {
		SetRealMoveAnim();
		return;
	}

	if (!CWeaponInfo::GetWeaponInfo(GetWeapon()->m_eWeaponType)->IsFlagSet(WEAPONFLAG_HEAVY) && padUsed->GetSprint()) {
		if (!m_pCurrentPhysSurface || (!m_pCurrentPhysSurface->bInfiniteMass || m_pCurrentPhysSurface->m_phy_flagA08))
			m_nMoveState = PEDMOVE_SPRINT;
	}

	// A ped that has left the ground runs the launch/glide clips, which own the
	// whole body. Rebuilding the walk/run/idle blend from the on-ground move
	// speed kept the run cycle alive under the jump - the legs kept running and
	// the ped slid forward through the air. Keep the movement set only while
	// the ped is actually on its feet.
	if (m_nPedState != PED_FIGHT && !bIsInTheAir && m_nPedState != PED_JUMP)
		SetRealMoveAnim();

	if (!bIsInTheAir && !CWeaponInfo::GetWeaponInfo(GetWeapon()->m_eWeaponType)->IsFlagSet(WEAPONFLAG_HEAVY)
		&& padUsed->JumpJustDown() && m_nPedState != PED_JUMP) {
		ClearAttack();
		ClearWeaponTarget();
		if (m_nEvadeAmount != 0 && m_pEvadingFrom) {
			SetEvasiveDive((CPhysical*)m_pEvadingFrom, 1);
			m_nEvadeAmount = 0;
			m_pEvadingFrom = nil;
		} else if (!TryToClimb()) {
			SetJump();
		}
	}
	PlayIdleAnimations(padUsed);
}

// Finds nice positions for peds to duck and shoot player. And it's inside PlayerPed, this is treachery!
void
CPlayerPed::FindNewAttackPoints(void)
{
	for (int i=0; i<ARRAY_SIZE(m_pPedAtSafePos); i++) {
		CPed *safeNeighbour = m_pPedAtSafePos[i];
		if (safeNeighbour) {
			if (safeNeighbour->m_nPedState == PED_DEAD || safeNeighbour->m_pedInObjective != this) {
				m_vecSafePos[i].x = 0.0f;
				m_vecSafePos[i].y = 0.0f;
				m_vecSafePos[i].z = 0.0f;
				m_pPedAtSafePos[i] = nil;
			}
		} else {
			m_vecSafePos[i].x = 0.0f;
			m_vecSafePos[i].y = 0.0f;
			m_vecSafePos[i].z = 0.0f;
		}
	}
	CEntity *entities[6];
	int16 numEnts;
	float rightMult, fwdMult;
	CWorld::FindObjectsInRange(GetPosition(), 18.0f, true, &numEnts, 6, entities, true, false, false, true, false);
	for (int i = 0; i < numEnts; ++i) {
		CEntity *ent = entities[i];
		int16 mi = ent->GetModelIndex();
		if (!ent->IsObject() || ((CObject*)ent)->m_nSpecialCollisionResponseCases == COLLRESPONSE_FENCEPART)
			if (!IsTreeModel(mi))
				continue;

		if (mi == MI_TRAFFICLIGHTS) {
			rightMult = 2.957f;
			fwdMult = 0.147f;

		} else if (mi == MI_SINGLESTREETLIGHTS1) {
			rightMult = 0.744f;
			fwdMult = 0.0f;

		} else if (mi == MI_SINGLESTREETLIGHTS2) {
			rightMult = 0.043f;
			fwdMult = 0.0f;

		} else if (mi == MI_SINGLESTREETLIGHTS3) {
			rightMult = 1.143f;
			fwdMult = 0.145f;

		} else if (mi == MI_DOUBLESTREETLIGHTS) {
			rightMult = 0.744f;
			fwdMult = 0.0f;

		} else if (mi == MI_LAMPPOST1) {
			rightMult = 0.744f;
			fwdMult = 0.0f;

		} else if (mi == MI_TRAFFICLIGHT01) {
			rightMult = 2.957f;
			fwdMult = 0.147f;

		} else if (mi == MI_LITTLEHA_POLICE) {
			rightMult = 0.0f;
			fwdMult = 0.0f;

		} else if (mi == MI_PARKBENCH) {
			rightMult = 0.0f;
			fwdMult = 0.0f;

		} else if (IsTreeModel(mi)) {
			rightMult = 0.0f;
			fwdMult = 0.0f;
		} else
			continue;

		CVector entAttackPoint(rightMult * ent->GetRight().x + fwdMult * ent->GetForward().x + ent->GetPosition().x,
			rightMult * ent->GetRight().y + fwdMult * ent->GetForward().y + ent->GetPosition().y,
			ent->GetPosition().z);
		CVector attackerPos = GetPosition() - entAttackPoint; // for now it's dist, not attackerPos
		CVector dirTowardsUs = attackerPos;
		dirTowardsUs.Normalise();
		dirTowardsUs *= 2.0f;
		attackerPos = entAttackPoint - dirTowardsUs; // to make cop farther from us
		CPedPlacement::FindZCoorForPed(&attackerPos);
		if (CPedPlacement::IsPositionClearForPed(attackerPos))
			m_vecSafePos[i] = attackerPos;
	}
}

void
CPlayerPed::ProcessControl(void)
{
	// Mobile has some debug/abandoned cheat thing in here: "gbFrankenTommy"

	if (m_nEvadeAmount != 0)
		--m_nEvadeAmount;

	if (m_nEvadeAmount == 0)
		m_pEvadingFrom = nil;

	if (Wanted()->GetWantedLevel() > 0)
		FindNewAttackPoints();
	
	UpdateMeleeAttackers();

	if (m_pCurrentPhysSurface && m_pCurrentPhysSurface->IsVehicle() && ((CVehicle*)m_pCurrentPhysSurface)->IsBoat()) {
		bTryingToReachDryLand = true;

	} else if (!(((uint8)CTimer::GetFrameCounter() + m_randomSeed) & 0xF)) {
		CVehicle *nearVeh = (CVehicle*)CWorld::TestSphereAgainstWorld(GetPosition(), 7.0f, nil, false, true, false, false, false, false);
		if (nearVeh && nearVeh->IsBoat())
			bTryingToReachDryLand = true;
		else
			bTryingToReachDryLand = false;
	}

	if (FadeDrunkenness()) {
		if (Drunkenness() - 1 > 0) {
			--Drunkenness();
		} else {
			Drunkenness() = 0;
			CMBlur::ClearDrunkBlur();
			FadeDrunkenness() = 0;
		}
	}
	if (Drunkenness() != 0) {
		CMBlur::SetDrunkBlur(Drunkenness() / 255.f);
	}
	CPed::ProcessControl();
	// While a script-command task sits in the primary slot (entering a
	// car above all), the task - not the pad - drives the player's legs,
	// as in SA. The pad control below would otherwise zero his move
	// speed and re-blend him to idle every frame, leaving him turning
	// towards the car door but never walking to it.
	const bool bTaskDriven = GetIntelligence() != nil &&
		GetIntelligence()->GetTaskManager().GetTaskPrimary(TASK_PRIMARY_PRIMARY) != nil;
	SetNearbyPedsToInteractWithPlayer();
	if (bWasPostponed)
		return;

	CPad *padUsed = GetPadFromPlayer(this);
	Wanted()->Update();
	PruneReferences();

	if (GetWeapon()->m_eWeaponType == WEAPONTYPE_MINIGUN) {
		CWeaponInfo *weaponInfo = CWeaponInfo::GetWeaponInfo(GetWeapon()->m_eWeaponType);
		CAnimBlendAssociation *fireAnim = RpAnimBlendClumpGetAssociation(GetClump(), GetPrimaryFireAnim(weaponInfo));
		if (fireAnim && fireAnim->m_CurrentTime - fireAnim->m_TimeStep < weaponInfo->m_fAnimLoopEnd && m_nPedState == PED_ATTACK) {
			if (GunSpinSpeed() < 0.45f) {
				GunSpinSpeed() = Min(0.45f, GunSpinSpeed() + CTimer::GetTimeStep() * 0.013f);
			}

			if (padUsed->GetWeapon() && GetWeapon()->m_nAmmoTotal > 0 && fireAnim->m_CurrentTime >= weaponInfo->m_fAnimLoopStart) {
				DMAudio.PlayOneShot(m_audioEntityId, SOUND_WEAPON_MINIGUN_ATTACK, 0.0f);
			} else {
				DMAudio.PlayOneShot(m_audioEntityId, SOUND_WEAPON_MINIGUN_2, GunSpinSpeed() * (20.f / 9));
			}
		} else {
			if (GunSpinSpeed() > 0.0f) {
				if (GunSpinSpeed() >= 0.45f) {
					DMAudio.PlayOneShot(m_audioEntityId, SOUND_WEAPON_MINIGUN_3,  0.0f);
				}
				GunSpinSpeed() = Max(0.0f, GunSpinSpeed() - CTimer::GetTimeStep() * 0.003f);
			}
		}
	}
	if (GetWeapon()->m_eWeaponType == WEAPONTYPE_CHAINSAW && m_nPedState != PED_ATTACK && !bInVehicle) {
		DMAudio.PlayOneShot(m_audioEntityId, SOUND_WEAPON_CHAINSAW_IDLE, 0.0f);
	}

	if (m_nMoveState != PEDMOVE_RUN && m_nMoveState != PEDMOVE_SPRINT)
		RestoreSprintEnergy(1.0f);
	else if (m_nMoveState == PEDMOVE_RUN)
		RestoreSprintEnergy(0.3f);

	if (m_nPedState == PED_DEAD) {
		ClearWeaponTarget();
		return;
	}
	if (m_nPedState == PED_DIE) {
		ClearWeaponTarget();
		if (CTimer::GetTimeInMilliseconds() > m_bloodyFootprintCountOrDeathTime + 4000)
			SetDead();
		return;
	}
	if (m_nPedState == PED_DRIVING && m_objective != OBJECTIVE_LEAVE_CAR) {
		if (!CReplay::IsPlayingBack() || m_pMyVehicle) {
			if (m_pMyVehicle->IsAutomobile() && ((CAutomobile*)m_pMyVehicle)->Damage.GetDoorStatus(DOOR_FRONT_LEFT) == DOOR_STATUS_SWINGING) {
				CAnimBlendAssociation *rollDoorAssoc = RpAnimBlendClumpGetAssociation(GetClump(), ANIM_ID_CAR_ROLLDOOR);

				if (m_pMyVehicle->m_nGettingOutFlags & CAR_DOOR_FLAG_LF || rollDoorAssoc || (rollDoorAssoc = RpAnimBlendClumpGetAssociation(GetClump(), ANIM_ID_CAR_ROLLDOOR))) {
					if (rollDoorAssoc)
						m_pMyVehicle->ProcessOpenDoor(CAR_DOOR_LF, ANIM_ID_CAR_ROLLDOOR, rollDoorAssoc->m_CurrentTime);

				} else {
					// These comparisons are wrong, they return uint16
					if (padUsed && (padUsed->GetAccelerate() != 0.0f || padUsed->GetSteeringLeftRight() != 0.0f || padUsed->GetBrake() != 0.0f)) {
						if (rollDoorAssoc)
							m_pMyVehicle->ProcessOpenDoor(CAR_DOOR_LF, ANIM_ID_CAR_ROLLDOOR, rollDoorAssoc->m_CurrentTime);

					} else {
						m_pMyVehicle->m_nGettingOutFlags |= CAR_DOOR_FLAG_LF;
						{
							// The rolling-door clip belongs to the vehicle's
							// animation group, resolved the SA way: the
							// handling line names a pair of groups and the
							// group's flags pick one for this clip. The raw
							// handling index is not an AssocGroupId.
							AssocGroupId rollGroup = CVehicleAnimGroupData::GetGroupForAnim(
								(AssocGroupId)m_pMyVehicle->GetAnimGroupId(), ANIM_ID_CAR_ROLLDOOR);
							rollDoorAssoc = CAnimManager::AddAnimation(GetClump(), rollGroup, ANIM_ID_CAR_ROLLDOOR);
						}

						if (rollDoorAssoc)
							rollDoorAssoc->SetFinishCallback(PedAnimDoorCloseRollingCB, this);
						else
							PedAnimDoorCloseRollingCB(nil, this);
					}
				}
			}
		}
		return;
	}
	// SA gives the swim task the whole control path while the player is in
	// water: no jump, no weapon, no state machine. Handling the swim here keeps
	// the on-foot control below from overwriting the stroke's speed and heading
	// with a walking ped's, which is what used to make the player sink and
	// crawl along the bottom.
	if (m_pSwimTask) {
		if (padUsed && IsPedInControl())
			ProcessPlayerWeapon(padUsed);
		return;
	}

	if (m_objective == OBJECTIVE_NONE && !bTaskDriven)
		m_nMoveState = PEDMOVE_STILL;
	if (bIsLanding)
		RunningLand(padUsed);

	if (padUsed && padUsed->WeaponJustDown() && !TheCamera.Using1stPersonWeaponMode()) {
		// ...Really?
		eWeaponType playerWeapon = FindPlayerPed()->GetWeapon()->m_eWeaponType;
		if (playerWeapon == WEAPONTYPE_SNIPERRIFLE || playerWeapon == WEAPONTYPE_LASERSCOPE) {
			DMAudio.PlayFrontEndSound(SOUND_WEAPON_SNIPER_SHOT_NO_ZOOM, 0);
		} else if (playerWeapon == WEAPONTYPE_ROCKETLAUNCHER) {
			DMAudio.PlayFrontEndSound(SOUND_WEAPON_ROCKET_SHOT_NO_ZOOM, 0);
		}
	}

	switch (m_nPedState) {
		case PED_NONE:
		case PED_IDLE:
		case PED_FLEE_POSITION:
		case PED_FLEE_ENTITY:
		case PED_ATTACK:
		case PED_FIGHT:
		case PED_AIMGUN:
		case PED_ANSWER_MOBILE:
			if (!bTaskDriven && !RpAnimBlendClumpGetFirstAssociation(GetClump(), ANIMATION_SECONDARY_TASK_ANIM) && !m_attachedTo) {
				if (bIsDucking && bCrouchWhenShooting && padUsed && !TheCamera.Using1stPersonWeaponMode()) {
					PlayerControlDucked(padUsed);
				} else if (TheCamera.Using1stPersonWeaponMode()) {
					if (padUsed)
						PlayerControlSniper(padUsed);

				} else if (TheCamera.Cams[0].Using3rdPersonMouseCam()
#ifdef FREE_CAM
					&& !CCamera::bFreeCam
#endif
					) {
					if (padUsed)
						PlayerControl1stPersonRunAround(padUsed);

				} else if (m_nPedState == PED_FIGHT) {
					if (padUsed)
						PlayerControlFighter(padUsed);

				} else if (padUsed) {
					PlayerControlZelda(padUsed);
				}
			}
			if (IsPedInControl() && m_nPedState != PED_ANSWER_MOBILE && padUsed &&
				(!bIsDucking || m_pPlayerData->m_vecFightMovement.x == 0.0f))
				ProcessPlayerWeapon(padUsed);
			break;
		case PED_SEEK_ENTITY:
			m_vecSeekPos = m_pSeekTarget->GetPosition();

			// fall through
		case PED_SEEK_POSITION:
			switch (m_nMoveState) {
				case PEDMOVE_WALK:
					MoveSpeed() = 1.0f;
					break;
				case PEDMOVE_RUN:
					MoveSpeed() = 1.8f;
					break;
				case PEDMOVE_SPRINT:
					MoveSpeed() = 2.5f;
					break;
				default:
					MoveSpeed() = 0.0f;
					break;
			}
			SetRealMoveAnim();
			if (Seek()) {
				RestorePreviousState();
				SetMoveState(PEDMOVE_STILL);
			}
			break;
		case PED_SNIPER_MODE:
			if (GetWeapon()->m_eWeaponType == WEAPONTYPE_SNIPERRIFLE || GetWeapon()->m_eWeaponType == WEAPONTYPE_LASERSCOPE) {
				if (padUsed)
					PlayerControlSniper(padUsed);

			} else if (padUsed) {
				PlayerControlM16(padUsed);
			}
			break;
		case PED_JUMP:
			if (padUsed)
				PlayerControlZelda(padUsed);
			if (bIsLanding)
				break;

			// This has been added later it seems
			return;
		case PED_FALL:
		case PED_GETUP:
			ClearWeaponTarget();
			break;
		case PED_ARRESTED:
			break;
		default:
			break;
	}
	if (padUsed && IsPedShootable() && m_nPedState != PED_ANSWER_MOBILE && m_nLastPedState != PED_ANSWER_MOBILE) {
		if (!bIsDucking || m_pPlayerData->m_vecFightMovement.x == 0.0f)
			ProcessWeaponSwitch(padUsed);
		GetWeapon()->Update(m_audioEntityId, this);
	}
	ProcessAnimGroups();
	if (padUsed) {
		if (TheCamera.Cams[TheCamera.ActiveCam].Mode == CCam::MODE_FOLLOWPED
			&& TheCamera.Cams[TheCamera.ActiveCam].DirectionWasLooking == LOOKING_BEHIND) {

			m_lookTimer = 0;
			float camAngle = CGeneral::LimitRadianAngle(TheCamera.Cams[TheCamera.ActiveCam].Front.Heading());
			float angleBetweenPlayerAndCam = Abs(camAngle - m_fRotationCur);

			if (m_nPedState != PED_ATTACK && angleBetweenPlayerAndCam > DEGTORAD(30.0f) && angleBetweenPlayerAndCam < DEGTORAD(330.0f)) {
				if (angleBetweenPlayerAndCam > DEGTORAD(150.0f) && angleBetweenPlayerAndCam < DEGTORAD(210.0f)) {
					float rightTurnAngle = CGeneral::LimitRadianAngle(m_fRotationCur - DEGTORAD(150.0f));
					float leftTurnAngle = CGeneral::LimitRadianAngle(DEGTORAD(150.0f) + m_fRotationCur);

					if (m_fLookDirection == 999999.0f || bIsDucking)
						camAngle = rightTurnAngle;
					else if (Abs(rightTurnAngle - m_fLookDirection) < Abs(leftTurnAngle - m_fLookDirection))
						camAngle = rightTurnAngle;
					else
						camAngle = leftTurnAngle;
				}
				SetLookFlag(camAngle, true);
				SetLookTimer(CTimer::GetTimeStepInMilliseconds() * 5.0f);
			} else {
				ClearLookFlag();
			}
		}
	}
	if (m_nMoveState == PEDMOVE_SPRINT && bIsLooking) {
		ClearLookFlag();
		SetLookTimer(250);
	}

	if (m_vecMoveSpeed.Magnitude2D() < 0.1f) {
		if (m_nSpeedTimer) {
			if (CTimer::GetTimeInMilliseconds() > m_nSpeedTimer)
				m_bSpeedTimerFlag = true;
		} else {
			m_nSpeedTimer = CTimer::GetTimeInMilliseconds() + 500;
		}
	} else {
		m_nSpeedTimer = 0;
		m_bSpeedTimerFlag = false;
	}

	if (bDontAllowWeaponChange && FindPlayerPed() == this) {
		if (!CPad::GetPad(0)->GetTarget())
			bDontAllowWeaponChange = false;
	}

	if (m_nPedState != PED_SNIPER_MODE && (GetWeapon()->m_eWeaponState == WEAPONSTATE_FIRING || m_nPedState == PED_ATTACK))
		PadDownPressedInMilliseconds() = CTimer::GetTimeInMilliseconds();

	if (!bIsVisible)
		UpdateRpHAnim();
}

bool
CPlayerPed::DoesPlayerWantNewWeapon(eWeaponType weapon, bool onlyIfSlotIsEmpty)
{
	// GetPadFromPlayer(); // unused
	uint32 slot = CWeaponInfo::GetWeaponInfo(weapon)->m_nWeaponSlot;

	if (!HasWeaponSlot(slot) || GetWeapon(slot).m_eWeaponType == weapon)
		return true;

	if (onlyIfSlotIsEmpty)
		return false;

	// Check if he's using that slot right now.
	return m_nPedState != PED_ATTACK && m_nPedState != PED_AIMGUN || slot != m_currentWeapon;
}

void
CPlayerPed::PlayIdleAnimations(CPad *padUsed)
{
	CAnimBlendAssociation* assoc;

	if (TheCamera.m_WideScreenOn || bIsDucking)
		return;

	struct animAndGroup {
		AnimationId animId;
		AssocGroupId groupId;
	};

	const animAndGroup idleAnims[] = {
		{ANIM_ID_STRETCH, ANIM_GROUP_PLAYIDLES},
		{ANIM_ID_TIME, ANIM_GROUP_PLAYIDLES},
		{ANIM_ID_SHLDR, ANIM_GROUP_PLAYIDLES},
		{ANIM_ID_STRLEG, ANIM_GROUP_PLAYIDLES},
		{ANIM_ID_XPRESSSCRATCH, ANIM_GROUP_DEFAULT},
	};

	static int32 lastTime = 0;
	static int32 lastAnim = -1;

	bool hasIdleAnim = false;
	CAnimBlock *idleAnimBlock = &CAnimManager::GetAnimBlocks()[idleAnimBlockIndex];
	uint32 sinceLastInput = padUsed->InputHowLongAgo();
	if (sinceLastInput <= 30000) {
		if (idleAnimBlock->IsLoaded) {
			for (assoc = RpAnimBlendClumpGetFirstAssociation(GetClump()); assoc; assoc = RpAnimBlendGetNextAssociation(assoc)) {
				if (assoc->m_Flags & ANIMATION_200) {
					hasIdleAnim = true;
					assoc->m_BlendDelta = -8.0f;
				}
			}
			if (!hasIdleAnim)
				CStreaming::RemoveAnim(idleAnimBlockIndex);
		} else {
			lastTime = 0;
		}
	} else {
		CStreaming::RequestAnim(idleAnimBlockIndex, STREAMFLAGS_DONT_REMOVE);
		if (idleAnimBlock->IsLoaded) {
			for(CAnimBlendAssociation *assoc = RpAnimBlendClumpGetFirstAssociation(GetClump()); assoc; assoc = RpAnimBlendGetNextAssociation(assoc)) {
				int32 firstIdle = idleAnimBlock->FirstAnimIdx;
				int32 index = (int32)CAnimManager::GetAnimIndex(assoc->m_BlendHier);
				if (index >= firstIdle && index < firstIdle + (int32)idleAnimBlock->NumAnims) {
					hasIdleAnim = true;
					break;
				}
			}

			if (!hasIdleAnim && !bIsLooking && !bIsRestoringLook && sinceLastInput - lastTime > 25000) {
				int anim;
				do
					anim = CGeneral::GetRandomNumberInRange(0, ARRAY_SIZE(idleAnims));
				while (lastAnim == anim);

				assoc = CAnimManager::BlendAnimation(GetClump(), idleAnims[anim].groupId, idleAnims[anim].animId, 8.0f);
				// SA ped banks may omit the native playidles entirely.
				if (assoc)
					assoc->m_Flags |= ANIMATION_200;
				else
					REVC_LOG_WARNING("Skipping missing player idle animation (group=%d, id=%d)",
						idleAnims[anim].groupId, idleAnims[anim].animId);
				lastAnim = anim;
				lastTime = sinceLastInput;
			}
		}
	}
}

void
CPlayerPed::SetNearbyPedsToInteractWithPlayer(void)
{
	if (CGame::noProstitutes)
		return;

	for (int i = 0; i < m_numNearPeds; ++i) {
		CPed *nearPed = m_nearPeds[i];
		if (nearPed && nearPed->m_objectiveTimer < CTimer::GetTimeInMilliseconds() && !CTheScripts::IsPlayerOnAMission()) {
			int mi = nearPed->GetModelIndex();
			if (CPopulation::CanSolicitPlayerOnFoot(mi)) {
				CVector distToMe = nearPed->GetPosition() - GetPosition();
				CVector dirToMe = GetPosition() - nearPed->GetPosition();
				dirToMe.Normalise();
				if (DotProduct(dirToMe, nearPed->GetForward()) > 0.707 && DotProduct(GetForward(), nearPed->GetForward()) < -0.707 // those are double
					&& distToMe.MagnitudeSqr() < 9.0f && nearPed->m_objective == OBJECTIVE_NONE) {
					nearPed->SetObjective(OBJECTIVE_SOLICIT_FOOT, this);
					nearPed->m_objectiveTimer = CTimer::GetTimeInMilliseconds() + 10000;
					nearPed->Say(SOUND_PED_SOLICIT);
				}
			} else if (CPopulation::CanSolicitPlayerInCar(mi)) {
				if (InVehicle() && m_pMyVehicle->IsVehicleNormal()) {
					if (m_pMyVehicle->IsAutomobile()) {
						CVector distToVeh = nearPed->GetPosition() - m_pMyVehicle->GetPosition();
						if (distToVeh.MagnitudeSqr() < 25.0f && m_pMyVehicle->IsRoomForPedToLeaveCar(CAR_DOOR_LF, nil) && nearPed->m_objective == OBJECTIVE_NONE) {
							nearPed->SetObjective(OBJECTIVE_SOLICIT_VEHICLE, m_pMyVehicle);
						}
					}
				}
			}
		}
	}
}

void
CPlayerPed::UpdateMeleeAttackers(void)
{
	CVector attackCoord;
	if (((CTimer::GetFrameCounter() + m_randomSeed + 7) & 3) == 0) {
		GetMeleeAttackCoords(attackCoord, m_nAttackDirToCheck, 2.0f);

		// Check if there is any vehicle/building inbetween us and m_nAttackDirToCheck. Peds will be able to attack us from those available directions.
		if (CWorld::GetIsLineOfSightClear(GetPosition(), attackCoord, true, true, false, true, false, false, false)
			&& !CWorld::TestSphereAgainstWorld(attackCoord, 0.4f, m_pMeleeList[m_nAttackDirToCheck], true, true, false, true, false, false)) {
			if (m_pMeleeList[m_nAttackDirToCheck] == this)
				m_pMeleeList[m_nAttackDirToCheck] = nil; // mark it as available
		} else {
			m_pMeleeList[m_nAttackDirToCheck] = this; // slot not available. useful for m_bNoPosForMeleeAttack
		}
		if (++m_nAttackDirToCheck >= ARRAY_SIZE(m_pMeleeList))
			m_nAttackDirToCheck = 0;
	}
	// 6 directions
	for (int i = 0; i < ARRAY_SIZE(m_pMeleeList); ++i) {
		CPed *victim = m_pMeleeList[i];
		if (victim && victim != this) {
			if (victim->m_nPedState != PED_DEAD && victim->m_pedInObjective == this)  {
				if (victim->m_objective == OBJECTIVE_KILL_CHAR_ON_FOOT || victim->m_objective == OBJECTIVE_KILL_CHAR_ANY_MEANS || victim->m_objective == OBJECTIVE_KILL_CHAR_ON_BOAT) {
					GetMeleeAttackCoords(attackCoord, i, 2.0f);
					if ((attackCoord - GetPosition()).MagnitudeSqr() > 12.25f)
						m_pMeleeList[i] = nil;
				} else {
					m_pMeleeList[i] = nil;
				}
			} else {
				m_pMeleeList[i] = nil;
			}
		}
	}
	m_bNoPosForMeleeAttack = m_pMeleeList[0] == this && m_pMeleeList[1] == this && m_pMeleeList[2] == this
#ifdef FIX_BUGS
		&& m_pMeleeList[3] == this
#endif
		&& m_pMeleeList[4] == this && m_pMeleeList[5] == this;
}

void
CPlayerPed::RemovePedFromMeleeList(CPed *ped)
{
	for (uint16 i = 0; i < ARRAY_SIZE(m_pMeleeList); i++) {
		if (m_pMeleeList[i] == ped) {
			m_pMeleeList[i] = nil;
			ped->m_attackTimer = 0;
			return;
		}
	}
}

void
CPlayerPed::GetMeleeAttackCoords(CVector& coords, int8 dir, float dist)
{
	coords = GetPosition();
	switch (dir) {
		case 0:
			coords.y += dist;
			break;
		case 1:
			coords.x += Sqrt(3.f / 4.f) * dist;
			coords.y += 0.5f * dist;
			break;
		case 2:
			coords.x += Sqrt(3.f / 4.f) * dist;
			coords.y -= 0.5f * dist;
			break;
		case 3:
			coords.y -= dist;
			break;
		case 4:
			coords.x -= Sqrt(3.f / 4.f) * dist;
			coords.y -= 0.5f * dist;
			break;
		case 5:
			coords.x -= Sqrt(3.f / 4.f) * dist;
			coords.y += 0.5f * dist;
			break;
		default:
			break;
	}
}

int32
CPlayerPed::FindMeleeAttackPoint(CPed *victim, CVector &dist, uint32 &endOfAttackOut)
{
	endOfAttackOut = 0;
	bool thereIsAnEmptySlot = false;
	int dirToAttack = -1;
	for (int i = 0; i < ARRAY_SIZE(m_pMeleeList); i++) {
		CPed* pedAtThisDir = m_pMeleeList[i];
		if (pedAtThisDir) {
			if (pedAtThisDir == victim) {
				dirToAttack = i;
			} else {
				if (pedAtThisDir->m_attackTimer > endOfAttackOut)
					endOfAttackOut = pedAtThisDir->m_attackTimer;
			}
		} else {
			thereIsAnEmptySlot = true;
		}
	}

	// We don't have victim ped in our melee list
	if (dirToAttack == -1 && thereIsAnEmptySlot) {
		float angle = Atan2(-dist.x, -dist.y);
		float adjustedAngle = angle + DEGTORAD(30.0f);
		if (adjustedAngle < 0.f)
			adjustedAngle += TWOPI;

		int wantedDir = Floor(adjustedAngle / DEGTORAD(60.0f));

		// And we have another ped at the direction of victim ped, so store victim to next empty direction to it's real direction. (Bollocks)
		if (m_pMeleeList[wantedDir]) {
			int closestDirToPreferred = -99;
			int preferredDir = wantedDir;

			for (int i = 0; i < ARRAY_SIZE(m_pMeleeList); i++) {
				if (!m_pMeleeList[i]) {
					if (Abs(i - preferredDir) < Abs(closestDirToPreferred - preferredDir))
						closestDirToPreferred = i;
				}
			}
			if (closestDirToPreferred > 0)
				dirToAttack = closestDirToPreferred;
		} else {

			// Luckily the direction of victim ped is already empty, good
			dirToAttack = wantedDir;
		}

		if (dirToAttack != -1) {
			m_pMeleeList[dirToAttack] = victim;
			victim->RegisterReference((CEntity**) &m_pMeleeList[dirToAttack]);
			if (endOfAttackOut > CTimer::GetTimeInMilliseconds())
				victim->m_attackTimer = endOfAttackOut + CGeneral::GetRandomNumberInRange(1000, 2000);
			else
				victim->m_attackTimer = CTimer::GetTimeInMilliseconds() + CGeneral::GetRandomNumberInRange(500, 1000);
		}
	}
	return dirToAttack;
}

