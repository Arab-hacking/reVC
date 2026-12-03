// Regression tests with real librw + CVisibilityPlugins + CWeaponModelInfo + CSimpleModelInfo + CPed:
// 1. AtomicExt upgradeTag isolation from ATOMIC_FLAG_UPGRADE / ATOMIC_FLAG_DRAWLAST / ATOMIC_FLAG_NOCULL
// 2. CPed::AddWeaponModel rejects non-weapon (MITYPE_PED RpClump*) and non-atomic RW objects
// 3. CPed::Render & CPed::RemoveWeaponModel safely render real weapon atomics and handle nil modelInfo
// 4. Vehicle tuning capacities: CVehicle::NUM_WHEEL_SLOTS == 6, NUM_WHEELS >= 10
#include "common.h"

#include <cassert>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#define TEST_CHECK(cond) do { \
	if (!(cond)) { \
		std::fprintf(stderr, "CHECK FAILED (%s:%d): %s\n", __FILE__, __LINE__, #cond); \
		std::abort(); \
	} \
} while (0)

#include "Ped.h"
#include "PlayerPed.h"
#include "PedModelInfo.h"
#include "PedType.h"
#include "PedIntelligence.h"
#include "ModelInfo.h"
#include "ModelIndices.h"
#include "WeaponModelInfo.h"
#include "VehicleModelInfo.h"
#include "Vehicle.h"
#include "VisibilityPlugins.h"
#include "Streaming.h"
#include "AnimManager.h"
#include "AnimBlendAssociation.h"
#include "AnimBlendClumpData.h"
#include "RpAnimBlend.h"
#include "TaskSimpleStandStill.h"
#include "TaskSimpleSwim.h"
#include "TaskSimpleClimb.h"
#include "TaskComplexEnterCarAsDriver.h"
#include "Collision.h"
#include "ColModel.h"
#include "ColSphere.h"
#include "ColBox.h"
#include "SurfaceTable.h"
#include "General.h"
#include "Pools.h"
#include "MemoryMgr.h"
#include "custompipes.h"
#include "NodeName.h"
#include "World.h"
#include "Weapon.h"
#include "WeaponInfo.h"
#include "DMAudio.h"
#include "CdStream.h"
#include "TxdStore.h"
#include "Script.h"
#include "Accident.h"
#include "Fire.h"
#include "Camera.h"
#include "CarCtrl.h"
#include "Clock.h"
#include "ZoneCull.h"
#include "EventList.h"
#include "Game.h"
#include "Pad.h"
#include "Particle.h"
#include "ParticleObject.h"
#include "PathFind.h"
#include "PedAttractor.h"
#include "PedPlacement.h"
#include "Population.h"
#include "Radar.h"
#include "Replay.h"
#include "Ropes.h"
#include "Shadows.h"
#include "Stats.h"
#include "Stinger.h"
#include "Timecycle.h"
#include "Timer.h"
#include "TrafficLights.h"
#include "Vehicle.h"
#include "WaterLevel.h"
#include "Weather.h"
#include "WindModifiers.h"
#include "Floater.h"
#include "Renderer.h"
#include "Draw.h"
#include "Lights.h"

#ifdef main
#undef main
#endif

void re3_assert(const char *e, const char *, unsigned int, const char *) {
	std::fprintf(stderr, "ASSERT: %s\n", e);
	std::abort();
}
void re3_log(const char *, const char *, unsigned int, const char *, const char *, ...) {}
void DebugLogPrintf(const char *, ...) {}
void DebugLog(const char *, ...) {}

CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[MODELINFOSIZE];
CStreamingInfo CStreaming::ms_aInfoForModel[NUMSTREAMINFO];
CPedPool *CPools::ms_pPedPool = nil;
CPedType *CPedType::ms_apPedType[NUM_PEDTYPES];
CPedStat *CPedStats::ms_apPedStats[NUM_PEDSTATS];
static CPedType gDefaultPedTypes[NUM_PEDTYPES];
static CPedStat gDefaultPedStats[NUM_PEDSTATS];
RwInt32 ClumpOffset = 0;

struct TestPedModel : public CPedModelInfo {
	RwObject *CreateInstance(void) override {
		RpClump *c = RpClumpCreate();
		RwFrame *f = RwFrameCreate();
		RpClumpSetFrame(c, f);
		return (RwObject *)c;
	}
	RwObject *CreateInstance(RwMatrix *) override { return CreateInstance(); }
};

struct LyingWeaponModel : public CWeaponModelInfo {
	RwObject *CreateInstance(void) override {
		RpClump *c = RpClumpCreate();
		RwFrame *f = RwFrameCreate();
		RpClumpSetFrame(c, f);
		return (RwObject *)c;
	}
	RwObject *CreateInstance(RwMatrix *) override { return CreateInstance(); }
};

static int gWeaponRenderedCount = 0;
static RpAtomic *CountWeaponRenderCB(RpAtomic *a) {
	gWeaponRenderedCount++;
	return a;
}

static CWeaponModelInfo *gPendingWeapon = nil;
static CPedModelInfo *gPendingPed = nil;
CWeaponModelInfo *CModelInfo::AddWeaponModel(int id) { ms_modelInfoPtrs[id] = gPendingWeapon; return gPendingWeapon; }
CPedModelInfo *CModelInfo::AddPedModel(int id) { ms_modelInfoPtrs[id] = gPendingPed; return gPendingPed; }
CSimpleModelInfo *CModelInfo::AddSimpleModel(int) { return nil; }
CTimeModelInfo *CModelInfo::AddTimeModel(int) { return nil; }
CVehicleModelInfo *CModelInfo::AddVehicleModel(int) { return nil; }
CBaseModelInfo *CModelInfo::GetModelInfo(const char *, int *) { return nil; }

CBaseModelInfo::CBaseModelInfo(ModelInfoType type) {
	m_type = type;
	m_nKey = 0;
	m_num2dEffects = 0;
	m_bOwnsColModel = false;
	m_colModel = nil;
	m_2dEffectsID = -1;
	m_objectId = -1;
	m_txdSlot = -1;
	m_nVehicleMod = VEHICLE_MOD_NONE;
	m_bUsesVehDummy = false;
	m_refCount = 0;
	SetModelName("");
}
void CBaseModelInfo::DeleteCollisionModel(void) {}
void CBaseModelInfo::SetTexDictionary(const char *) {}
void CBaseModelInfo::Shutdown(void) { DeleteCollisionModel(); DeleteRwObject(); }
void CBaseModelInfo::AddRef(void) { m_refCount++; }
void CBaseModelInfo::RemoveRef(void) { m_refCount--; }
void CBaseModelInfo::AddTexDictionaryRef(void) {}
void CBaseModelInfo::RemoveTexDictionaryRef(void) {}
void CClumpModelInfo::DeleteRwObject(void) { m_clump = nil; }
RwObject *CClumpModelInfo::CreateInstance(void) { return nil; }
RwObject *CClumpModelInfo::CreateInstance(RwMatrix *) { return nil; }
void CClumpModelInfo::SetClump(RpClump *c) { m_clump = c; }
void CClumpModelInfo::SetFrameIds(RwObjectNameIdAssocation *) {}
RpAtomic *CClumpModelInfo::SetAtomicRendererCB(RpAtomic *a, void *) { return a; }
void CClumpModelInfo::SetAnimFile(const char *) {}
void CClumpModelInfo::ConvertAnimFileIndex(void) {}

void CPedType::Initialise(void) {
	for (int i = 0; i < NUM_PEDTYPES; i++) {
		std::memset(&gDefaultPedTypes[i], 0, sizeof(gDefaultPedTypes[i]));
		ms_apPedType[i] = &gDefaultPedTypes[i];
	}
}
void CPedType::Shutdown(void) { std::memset(ms_apPedType, 0, sizeof(ms_apPedType)); }
void CPools::Initialise(void) { if (!ms_pPedPool) ms_pPedPool = new CPedPool(16, "Ped"); }
void CPools::ShutDown(void) { delete ms_pPedPool; ms_pPedPool = nil; }

// ---- RW / Anim / Graphics stubs ----
bool IsClumpSkinned(RpClump *) { return false; }
static RwMatrix gSkinBoneMat;
static RpHAnimHierarchy *gActiveSkinHier = nil;
RpHAnimHierarchy *GetAnimHierarchyFromSkinClump(RpClump *) { return gActiveSkinHier; }
RpHAnimHierarchy *GetAnimHierarchyFromClump(RpClump *) { return nil; }
bool NodeNamePluginAttach(void);

void CustomPipes::AttachRimPipe(RpClump *) {}
void CustomPipes::AttachWorldPipe(RpAtomic *) {}
void CustomPipes::AttachGlossPipe(RpAtomic *) {}

CEntity::CEntity(void) : m_rwObject(nil), m_type(ENTITY_TYPE_NOTHING), m_status(STATUS_ABANDONED), m_modelIndex(0), m_area(AREA_MAIN_MAP) {}
CEntity::~CEntity(void) {}
void CEntity::Render(void) {}
void CEntity::Add(void) {}
void CEntity::Remove(void) {}
CRect CEntity::GetBoundRect(void) { return CRect(0.0f, 0.0f, 0.0f, 0.0f); }
void CEntity::SetModelIndex(uint32 id) { m_modelIndex = (uint16)id; }
void CEntity::SetModelIndexNoCreate(uint32 id) { m_modelIndex = (uint16)id; }
void CEntity::DeleteRwObject(void) { m_rwObject = nil; }
void CEntity::CreateRwObject(void) {}
void CEntity::PreRender(void) {}
bool CEntity::SetupLighting(void) { return false; }
void CEntity::RemoveLighting(bool) {}
void CEntity::RegisterReference(CEntity **) {}
void CEntity::CleanUpOldReference(CEntity **) {}
void CEntity::PruneReferences(void) {}
void CEntity::UpdateRpHAnim(void) {}
CVector CEntity::GetBoundCentre(void) { return CVector(0.0f, 0.0f, 0.0f); }
float CEntity::GetBoundRadius(void) { return 1.0f; }
bool CEntity::GetIsOnScreen(void) { return false; }
bool IsEntityPointerValid(CEntity *e) { return e != nil; }
void CStreaming::LoadAllRequestedModels(bool) {}
int32 CAnimManager::GetAnimationBlockIndex(const char *) { return -1; }

CPhysical::CPhysical(void) {
	m_audioEntityId = 0; m_nLastTimeCollided = 0;
	m_vecMoveSpeed = m_vecTurnSpeed = m_vecMoveFriction = m_vecTurnFriction = CVector(0,0,0);
	m_vecMoveSpeedAvg = m_vecTurnSpeedAvg = m_vecCentreOfMass = CVector(0,0,0);
	m_fMass = m_fTurnMass = m_fForceMultiplier = 1.0f;
	m_fAirResistance = m_fElasticity = m_fBuoyancyConstant = m_fDistanceTravelled = m_fDamageImpulse = 0.0f;
	m_movingListNode = nil; m_nStaticFrames = m_nCollisionRecords = 0;
	std::memset(m_aCollisionRecords, 0, sizeof(m_aCollisionRecords));
	m_pDamageEntity = nil; m_nDamagePieceType = 0;
	bIsHeavy = bAffectedByGravity = bInfiniteMass = m_phy_flagA08 = bIsInWater = m_phy_flagA20 = bHitByTrain = bSkipLineCol = 0;
	bIsFrozen = bDontLoadCollision = m_bIsVehicleBeingShifted = bJustCheckCollision = 0;
	m_nSurfaceTouched = 0; m_nZoneLevel = 0;
}
CPhysical::~CPhysical(void) {}
void CPhysical::Add(void) {}
void CPhysical::Remove(void) {}
CRect CPhysical::GetBoundRect(void) { return CRect(0.0f, 0.0f, 0.0f, 0.0f); }
void CPhysical::ProcessControl(void) {}
void CPhysical::ProcessCollision(void) {}
void CPhysical::ProcessShift(void) {}
int32 CPhysical::ProcessEntityCollision(CEntity *, CColPoint *) { return 0; }
void CPhysical::ApplyMoveSpeed(void) {}
void CPhysical::ApplyTurnSpeed(void) {}
void CPhysical::ApplyMoveForce(float, float, float) {}
void CPhysical::AddCollisionRecord(CEntity *) {}
bool CPhysical::GetHasCollidedWith(CEntity *) { return false; }
CVector CPhysical::GetSpeed(const CVector &) { return CVector(0.0f, 0.0f, 0.0f); }
void CEntryInfoNode::operator delete(void *p, size_t) { ::operator delete(p); }

CPedIK::CPedIK(CPed *p) : m_ped(p) {
	m_flags = 0;
	m_headOrient.yaw = m_headOrient.pitch = 0.0f;
	m_torsoOrient.yaw = m_torsoOrient.pitch = 0.0f;
	m_upperArmOrient.yaw = m_upperArmOrient.pitch = 0.0f;
	m_lowerArmOrient.yaw = m_lowerArmOrient.pitch = 0.0f;
	m_fSlopePitch = m_fSlopePitchLimitMult = m_fSlopeRoll = m_fBodyRoll = 0.0f;
}
void CPedIK::GetComponentPosition(RwV3d &pos, uint32) { pos.x = pos.y = pos.z = 0.0f; }
bool CPedIK::LookAtPosition(CVector const &) { return false; }
bool CPedIK::LookInDirection(float, float) { return false; }
void CPedIK::PitchForSlope(void) {}
void CPedIK::PointGunAtPosition(const CVector &, float) {}
bool CPedIK::PointGunInDirection(float, float, bool, float) { return false; }
bool CPedIK::PointGunInDirectionUsingArm(float, float) { return false; }
bool CPedIK::RestoreGunPosn(void) { return false; }
bool CPedIK::RestoreLookAt(void) { return false; }
void CPedIK::RotateTorsoForArm(const CVector &) {}

CEntityScanner::CEntityScanner(void) : m_pClosestEntityInRange(nil) { std::memset(m_apEntities, 0, sizeof(m_apEntities)); }
CEntityScanner::~CEntityScanner(void) {}
void CEntityScanner::ScanForEntitiesInRange(eRepeatSectorList, CPed &) {}
CEventHandler::CEventHandler(CPed *) {}
CEventHandlerHistory::~CEventHandlerHistory(void) {}
CEventGroup::CEventGroup(CPed *p) : m_pPed(p), m_count(0) { std::memset(m_events, 0, sizeof(m_events)); }
CEventGroup::~CEventGroup(void) {}
CEventScanner::CEventScanner(void) : m_nNextScanTime(0) {}
void *CPedIntelligence::operator new(size_t sz) { return ::operator new(sz); }
void CPedIntelligence::operator delete(void *p) { ::operator delete(p); }
CPedIntelligence::CPedIntelligence(CPed *p)
	: m_pPed(p), m_TaskMgr(p), m_eventHandler(p), m_eventGroup(p),
	  m_nDecisionMakerType(0), m_nDecisionMakerTypeInGroup(0),
	  m_fHearingRange(0), m_fSeeingRange(0), m_nDmNumPedsToScan(0), m_fDmRadius(0),
	  m_FollowNodeThresholdDistance(0), m_NextEventResponseSequence(0), m_nEventId(0), m_nEventPriority(0),
	  m_AnotherStaticCounter(0), m_StaticCounter(0) { std::memset(m_apInterestingEntities, 0, sizeof(m_apInterestingEntities)); }
CPedIntelligence::~CPedIntelligence(void) {}
void CPedIntelligence::AddTaskPrimaryMaybeInGroup(CTask *t, bool) { delete t; }
CTask *CPedIntelligence::FindTaskByType(eTaskType) { return nil; }
void CPedIntelligence::Process(void) {}
void CPedIntelligence::ProcessFirst(void) {}
void *CTask::operator new(size_t sz) { return ::operator new(sz); }
void CTask::operator delete(void *p) { ::operator delete(p); }
void CTask::StopTimer(const CEvent *) {}
CTaskManager::CTaskManager(CPed *p) : m_pPed(p) {
	std::memset(m_aPrimaryTasks, 0, sizeof(m_aPrimaryTasks));
	std::memset(m_aSecondaryTasks, 0, sizeof(m_aSecondaryTasks));
}
CTaskManager::~CTaskManager(void) {
	for (int i = 0; i < TASK_PRIMARY_MAX; i++) { delete m_aPrimaryTasks[i]; m_aPrimaryTasks[i] = nil; }
	for (int i = 0; i < TASK_SECONDARY_MAX; i++) { delete m_aSecondaryTasks[i]; m_aSecondaryTasks[i] = nil; }
}
void CTaskManager::ChangeTaskInSlot(CTask *&slot, CTask *task) { delete slot; slot = task; }
CTaskSimpleStandStill::CTaskSimpleStandStill(int32 nTime, bool looped, bool bUseAnimIdleStance, float fBlendData)
	: m_nTime(nTime), m_bLooped(looped), m_bUseAnimIdleStance(bUseAnimIdleStance), m_fBlendData(fBlendData) {}
bool CTaskSimpleStandStill::MakeAbortable(CPed *, eAbortPriority, const CEvent *) { return true; }
bool CTaskSimpleStandStill::ProcessPed(CPed *) { return false; }
CTaskSimpleClimb::~CTaskSimpleClimb(void) {}
bool CTaskSimpleClimb::ProcessPed(CPed *) { return true; }
CTaskSimpleSwim::CTaskSimpleSwim(void) {}
CTaskSimpleSwim::~CTaskSimpleSwim(void) {}
bool CTaskSimpleSwim::ProcessPed(CPed *) { return true; }
CTaskComplexEnterCarAsDriver::CTaskComplexEnterCarAsDriver(CVehicle *v) : CTaskComplexEnterCar(v, true, false, false, false) {}
CTaskComplexEnterCarAsDriver::CTaskComplexEnterCarAsDriver(const CTaskComplexEnterCarAsDriver &o) : CTaskComplexEnterCar(o) {}
CTaskComplexEnterCar::CTaskComplexEnterCar(CVehicle *, bool, bool, bool, bool) {}
CTaskComplexEnterCar::CTaskComplexEnterCar(const CTaskComplexEnterCar &o) : CTaskComplex(o) {}
CTaskComplexEnterCar::~CTaskComplexEnterCar(void) {}
CTask *CTaskComplexEnterCar::CreateNextSubTask(CPed *) { return nil; }
CTask *CTaskComplexEnterCar::CreateFirstSubTask(CPed *) { return nil; }
CTask *CTaskComplexEnterCar::ControlSubTask(CPed *) { return nil; }
CTask *CTaskComplexEnterCar::CreateNextSubTask_AfterSimpleCarAlign(CPed *) { return nil; }
bool CTaskComplexEnterCar::MakeAbortable(CPed *, eAbortPriority, const CEvent *) { return true; }

bool CPed::SetupLighting(void) { return false; }
void CPed::RemoveLighting(bool) {}
void CPed::Attack(void) {}
void CPed::ClearAttack(void) {}
void CPed::ClearDuck(bool) {}
void CPed::ClearInvestigateEvent(void) {}
void CPed::ClearObjective(void) {}
void CPed::ClearPointGunAt(void) {}
void CPed::CollideWithPed(CPed *) {}
void CPed::CreateDeadPedMoney(void) {}
void CPed::CreateDeadPedWeaponPickups(void) {}
void CPed::DeadPedMakesTyresBloody(void) {}
void CPed::DriveVehicle(void) {}
void CPed::Duck(void) {}
void CPed::EndFight(uint8) {}
bool CPed::EnteringCar(void) { return false; }
void CPed::Fight(void) {}
bool CPed::BeingDraggedOutOfCar(void) { return false; }
bool CPed::CanSeeEntity(CEntity *, float) { return false; }
CVector CPed::GetPositionToOpenCarDoor(CVehicle *, uint32, CPed *) { return CVector(0.0f, 0.0f, 0.0f); }
bool CPed::InflictDamage(CEntity *, eWeaponType, float, ePedPieceTypes, uint8) { return false; }
void CPed::InvestigateEvent(void) {}
bool CPed::IsPedHeadAbovePos(float) { return true; }
void CPed::KillPedWithCar(CVehicle *, float) {}
bool CPed::LeavingCar(void) { return false; }
void CPed::LineUpPedWithCar(PedLineUpPhase) {}
bool CPed::PlacePedOnDryLand(void) { return false; }
void CPed::PointGunAt(void) {}
void CPed::ProcessObjective(void) {}
void CPed::QuitEnteringCar(void) {}
void CPed::ReactToAttack(CEntity *) {}
void CPed::ReactToPointGun(CEntity *) {}
void CPed::RemoveWeaponAnims(int, float) {}
void CPed::RestorePreviousObjective(void) {}
void CPed::Say(uint16) {}
void CPed::ServiceTalking(void) {}
bool CPed::ServiceTalkingWhenDead(void) { return false; }
void CPed::SetAttack(CEntity *) {}
void CPed::SetDuck(uint32, bool) {}
void CPed::SetObjective(eObjective) {}
void CPed::SetObjective(eObjective, CVector) {}
void CPed::SetObjective(eObjective, void *) {}
void CPed::SetObjectiveTimer(int) {}

void RpAnimBlendClumpInit(RpClump *) {}
void RpAnimBlendClumpFillFrameArray(RpClump *, AnimBlendFrameData **frames) { if (frames) std::memset(frames, 0, sizeof(AnimBlendFrameData *) * TOTAL_PED_NODES); }
CAnimBlendAssociation *RpAnimBlendClumpGetAssociation(RpClump *, uint32) { return nil; }
CAnimBlendAssociation *RpAnimBlendClumpGetFirstAssociation(RpClump *) { return nil; }
CAnimBlendAssociation *RpAnimBlendClumpGetFirstAssociation(RpClump *, uint32) { return nil; }
void RpAnimBlendClumpSetBlendDeltas(RpClump *, uint32, float) {}
CAnimBlendAssociation *RpAnimBlendGetNextAssociation(CAnimBlendAssociation *) { return nil; }
CAnimBlendAssociation *RpAnimBlendGetNextAssociation(CAnimBlendAssociation *, uint32) { return nil; }
void CAnimBlendAssociation::SetCurrentTime(float) {}
void CAnimBlendAssociation::SetDeleteCallback(void (*)(CAnimBlendAssociation *, void *), void *) {}
void CAnimBlendAssociation::SetFinishCallback(void (*)(CAnimBlendAssociation *, void *), void *) {}
void CAnimManager::CreateAnimAssocGroups(void) {}
CAnimBlendAssociation *CAnimManager::AddAnimation(RpClump *, AssocGroupId, AnimationId) { return nil; }
CAnimBlendAssociation *CAnimManager::BlendAnimation(RpClump *, AssocGroupId, AnimationId, float) { return nil; }
CAnimBlendStaticAssociation *CAnimManager::GetAnimAssociation(AssocGroupId, AnimationId) { return nil; }
void CAnimManager::AddAnimBlockRef(int32) {}
void CAnimManager::RemoveAnimBlockRef(int32) {}
void CAnimManager::RemoveAnimBlockRefWithoutDelete(int32) {}
eBoneTag32 ConvertPedNode2BoneTag(ePedNode) { return BONE_ROOT; }

int myrand(void) { return 1; }
cDMAudio DMAudio;
int32 cDMAudio::CreateEntity(eAudioType, void *) { return 0; }
void cDMAudio::DestroyEntity(int32) {}
void cDMAudio::SetEntityStatus(int32, uint8) {}
void cDMAudio::PlayOneShot(int32, uint16, float) {}

CCamPathSplines::CCamPathSplines(void) : m_arr_PathData(nil) {}
void CCam::Init(void) {}
CCamera::CCamera(void) {}
CCamera TheCamera;
bool CCamera::bFreeCam = false;
bool CCam::Using3rdPersonMouseCam(void) { return false; }
bool CCam::GetWeaponFirstPersonOn(void) { return false; }

CPathFind ThePaths;
void CPathFind::DoPathSearch(uint8, CVector, int32, CVector, CPathNode **, int16 *, int16, CVehicle *, float *, float, int32) {}
void CPathFind::FindNextNodeWandering(uint8, CVector, CPathNode **, CPathNode **, uint8, uint8 *) {}
int32 CPathFind::FindNodeClosestToCoors(CVector, uint8, float, bool, bool, bool, bool) { return 0; }
CVector CPathFind::TakeWidthIntoAccountForWandering(CPathNode *, uint16) { return CVector(0.0f, 0.0f, 0.0f); }
bool CPathFind::TestCrossesRoad(CPathNode *, CPathNode *) { return false; }
bool CPathFind::TestForPedTrafficLight(CPathNode *, CPathNode *) { return false; }

uint8 CWorld::PlayerInFocus = 0;
CPlayerInfo CWorld::Players[NUMPLAYERS];
bool CWorld::bForceProcessControl = false;
void CWorld::Add(CEntity *) {}
void CWorld::Remove(CEntity *) {}
CSector *CWorld::GetSector(int, int) { return nil; }
bool CWorld::GetIsLineOfSightClear(const CVector &, const CVector &, bool, bool, bool, bool, bool, bool, bool) { return true; }
bool CWorld::IsWanderPathClear(CVector const &, CVector const &, float, int) { return true; }
bool CWorld::ProcessLineOfSight(const CVector &, const CVector &, CColPoint &, CEntity *&, bool, bool, bool, bool, bool, bool, bool, bool) { return false; }
bool CWorld::ProcessVerticalLine(const CVector &, float, CColPoint &, CEntity *&, bool, bool, bool, bool, bool, bool, CStoredCollPoly *) { return false; }
CEntity *CWorld::TestSphereAgainstWorld(CVector, float, CEntity *, bool, bool, bool, bool, bool, bool) { return nil; }
void CWorld::FindObjectsInRange(Const CVector &, float, bool, int16 *n, int16, CEntity **, bool, bool, bool, bool, bool) { if (n) *n = 0; }
CPlayerPed *FindPlayerPed(void) { return nil; }
const CVector &FindPlayerSpeed(void) { static CVector z(0.0f, 0.0f, 0.0f); return z; }
CVehicle *FindPlayerVehicle(void) { return nil; }

CAccidentManager gAccidentManager;
CAccident *CAccidentManager::FindNearestAccident(CVector, float *) { return nil; }
bool CAccidentManager::UnattendedAccidents() { return false; }
CFire::CFire(void) { std::memset(this, 0, sizeof(*this)); }
CFire::~CFire(void) {}
CFireManager gFireManager;
CFire *CFireManager::FindNearestFire(CVector, float *) { return nil; }
void CFire::Extinguish(void) {}
int32 CCarCtrl::NumAmbulancesOnDuty = 0;
void CCarCtrl::JoinCarWithRoadSystem(CVehicle *) {}
uint8 CClock::ms_nGameClockHours = 12;
int32 CGame::currArea = 0;
bool CGame::nastyGame = true;
uint8 CReplay::Mode = 0;
float CWeather::Rain = 0.0f;
uint32 CTimer::m_FrameCounter = 0;
uint32 CTimer::m_snTimeInMilliseconds = 0;
float CTimer::ms_fTimeStep = 1.0f;
float CDraw::ms_fLODDistance = 300.0f;
float CRenderer::ms_fLightDistScale = 1.0f;
int32 CCullZones::CurrentFlags_Camera = 0;
int32 CCullZones::CurrentFlags_Player = 0;
CAttributeZone *CCullZones::FindZoneWithStairsAttributeForPlayer(void) { return nil; }
int32 CTimeCycle::m_CurrentStoredValue = 0;
float CTimeCycle::m_fCurrentAmbientRed = 0.0f, CTimeCycle::m_fCurrentAmbientGreen = 0.0f, CTimeCycle::m_fCurrentAmbientBlue = 0.0f;
float CTimeCycle::m_fCurrentDirectionalRed = 0.0f, CTimeCycle::m_fCurrentDirectionalGreen = 0.0f, CTimeCycle::m_fCurrentDirectionalBlue = 0.0f;
float CTimeCycle::m_fShadowFrontX[16], CTimeCycle::m_fShadowFrontY[16], CTimeCycle::m_fShadowSideX[16], CTimeCycle::m_fShadowSideY[16], CTimeCycle::m_fShadowDisplacementX[16], CTimeCycle::m_fShadowDisplacementY[16];
CScriptEvent gaEvent[NUMEVENTS];
void CEventList::ClearEvent(int32) {}
bool CEventList::FindClosestEvent(eScriptEventType, CVector, int32 *) { return false; }
void CEventList::RegisterEvent(eScriptEventType, eEventEntity, CEntity *, CPed *, int32) {}
static CPad gDummyPad;
CPad *CPad::GetPad(int32) { return &gDummyPad; }
int16 CPad::GetPedWalkLeftRight(void) { return 0; }
int16 CPad::GetPedWalkUpDown(void) { return 0; }
bool CPad::JumpJustDown(void) { return false; }
CParticle *CParticle::AddParticle(tParticleType, CVector const &, CVector const &, CEntity *, float, int32, int32, int32, int32) { return nil; }
CParticle *CParticle::AddParticle(tParticleType, CVector const &, CVector const &, CEntity *, float, RwRGBA const &, int32, int32, int32, int32) { return nil; }
CParticleObject *CParticleObject::AddObject(uint16, CVector const &, CVector const &, float, uint32, RwRGBA const &, uint8) { return nil; }
static CPedAttractorManager gPedAttractorMgr;
CPedAttractorManager *GetPedAttractorManager(void) { return &gPedAttractorMgr; }
bool CPedAttractorManager::BroadcastDeparture(CPed *, CPedAttractor *) { return false; }
bool CPedAttractorManager::DeRegisterPed(CPed *, CPedAttractor *) { return false; }
bool CPedAttractorManager::IsInQueue(CPed *, CPedAttractor *) { return false; }
bool CPedPlacement::FindZCoorForPed(CVector *) { return true; }
CEntity *CPedPlacement::IsPositionClearOfCars(Const CVector *) { return nil; }
void CPlayerPed::AnnoyPlayerPed(bool) {}
void CPlayerPed::SetWantedLevelNoDrop(int32) {}
CPed *CPools::GetPed(int32) { return nil; }
CVehicle *CPools::GetVehicle(int32) { return nil; }
CObject *CPools::GetObject(int32) { return nil; }
uint32 CPopulation::ms_nTotalCarPassengerPeds = 0;
uint32 CPopulation::NumMiamiViceCops = 0;
bool CPopulation::CanJeerAtStripper(int32) { return false; }
bool CPopulation::IsSkateable(CVector const &) { return false; }
void CPopulation::UpdatePedCount(ePedType, bool) {}
void CRadar::ClearBlipForEntity(eBlipType, int32) {}
bool CRopes::FindCoorsAlongRope(uintptr, float, CVector *) { return false; }
RwTexture *gpShadowPedTex = nil;
RwTexture *gpBloodPoolTex = nil;
void CShadows::AddPermanentShadow(uint8, RwTexture *, CVector *, float, float, float, float, int16, uint8, uint8, uint8, float, uint32, float) {}
void CShadows::StoreShadowForPed(CPed *, float, float, float, float, float, float) {}
bool CShadows::StoreStaticShadow(uint32, uint8, RwTexture *, Const CVector *, float, float, float, float, int16, uint8, uint8, uint8, float, float, float, bool, float) { return false; }
float CStats::GetFatAndMuscleModifier(eStatModAbilities) { return 0.0f; }
CStinger::CStinger(void) { std::memset(this, 0, sizeof(*this)); }
void CStinger::Deploy(CPed *) {}
void CStinger::Process(void) {}
void CStinger::Remove(void) {}
int CSurfaceTable::GetAdhesionGroup(uint8) { return 0; }
bool CSurfaceTable::IsSoftLanding(uint8) { return false; }
uint8 CTrafficLights::LightForPeds(void) { return 0; }
bool CWaterLevel::GetWaterLevel(float, float, float, float *, bool) { return false; }
bool CWindModifiers::FindWindModifier(CVector, float *, float *) { return false; }
static CWeaponInfo gDummyWeaponInfo;
int32 CWeaponInfo::ms_aMaxAmmoForWeapon[WEAPONTYPE_TOTALWEAPONS];
CWeaponInfo *CWeaponInfo::GetWeaponInfo(eWeaponType) { return &gDummyWeaponInfo; }
void CWeapon::Initialise(eWeaponType type, int32 ammo) { m_eWeaponType = type; m_nAmmoTotal = ammo; }
bool CWeapon::IsType2Handed(void) { return false; }
bool CWeapon::IsTypeMelee(void) { return m_eWeaponType == WEAPONTYPE_UNARMED; }
void CWeapon::Reload(void) {}
void CWeapon::Shutdown(void) {}
void CWeapon::Update(int32, CPed *) {}
bool CVehicle::CanPedEnterCar(void) { return false; }
bool CVehicle::IsLawEnforcementVehicle(void) { return false; }
bool CVehicle::IsUpsideDown(void) { return false; }
void CVehicle::RemovePassenger(CPed *) {}
cBuoyancy mod_Buoyancy;
bool cBuoyancy::ProcessBuoyancy(CPhysical *, float, CVector *, CVector *) { return false; }
CColModel::CColModel(void) { std::memset(this, 0, sizeof(*this)); level = LEVEL_GENERIC; ownsCollisionVolumes = true; }
CColModel::~CColModel(void) { if (ownsCollisionVolumes) std::free(spheres); spheres = nil; }
void *CColModel::operator new(size_t sz) throw() { return ::operator new(sz); }
void CColModel::operator delete(void *p, size_t) throw() { ::operator delete(p); }
void CColSphere::Set(float r, const CVector &c, uint8 s, uint8 m) { radius = r; center = c; surface = s; material = m; }
bool CColSphere::IntersectRay(CVector const &, CVector const &, CVector &, CVector &) { return false; }
bool CCollision::IsStoredPolyStillValidVerticalLine(const CVector &, float, CColPoint &, CStoredCollPoly *) { return false; }
int32 CCollision::ProcessColModels(const CMatrix &, CColModel &, const CMatrix &, CColModel &, CColPoint *, CColPoint *, float *) { return 0; }
bool CCollision::ProcessVerticalLine(const CColLine &, const CMatrix &, CColModel &, CColPoint &, float &, bool, bool, CStoredCollPoly *) { return false; }
void CStreaming::RequestModel(int32, int32) {}
bool CStreaming::EnsureAnimGroupLoaded(AssocGroupId, bool) { return false; }

// Satisfy VisibilityPlugins.cpp references
float CEntity::GetDistanceFromCentreOfMassToBaseOfModel(void) { return 0.0f; }

int main(void)
{
	rw::Engine::init();
	rw::EngineOpenParams params = {};
	TEST_CHECK(rw::Engine::open(&params));
	TEST_CHECK(RpWorldPluginAttach());
	rw::registerHAnimPlugin();
	TEST_CHECK(NodeNamePluginAttach());
	TEST_CHECK(CVisibilityPlugins::PluginAttach());
	TEST_CHECK(rw::Engine::start());
	TEST_CHECK(GetFrameNodeName(nil) == nil);

	// 1. Real AtomicExt upgradeTag isolation test
	TheCamera.LODDistMultiplier = 1.0f;
	RwCamera *cam = RwCameraCreate();
	TEST_CHECK(cam != nil);
	RwFrame *camFrame = RwFrameCreate();
	TEST_CHECK(camFrame != nil);
	RwCameraSetFrame(cam, camFrame);
	CVisibilityPlugins::SetRenderWareCamera(cam);
	{
		RpAtomic *atomic = RpAtomicCreate();
		TEST_CHECK(atomic != nil);
		RwFrame *f = RwFrameCreate();
		RpAtomicSetFrame(atomic, f);

		CVisibilityPlugins::SetAtomicId(atomic, ATOMIC_FLAG_UPGRADE);
		CVisibilityPlugins::SetAtomicUpgradeTag(atomic, ((5722u & 0xFFFFu) << 16) | (8u & 0xFFFFu));
		CVisibilityPlugins::SetAtomicFlag(atomic, ATOMIC_FLAG_DRAWLAST | ATOMIC_FLAG_NOCULL);

		int32 flags = CVisibilityPlugins::GetAtomicId(atomic);
		uint32 tag = CVisibilityPlugins::GetAtomicUpgradeTag(atomic);
		TEST_CHECK((flags & ATOMIC_FLAG_UPGRADE) != 0);
		TEST_CHECK((flags & ATOMIC_FLAG_DRAWLAST) != 0);
		TEST_CHECK((flags & ATOMIC_FLAG_NOCULL) != 0);
		TEST_CHECK((int32)(tag & 0xFFFFu) == 8);
		TEST_CHECK((int32)((tag >> 16) & 0xFFFFu) == 5722);

		RpAtomic *cloned = RpAtomicClone(atomic);
		TEST_CHECK(cloned != nil);
		TEST_CHECK(CVisibilityPlugins::GetAtomicId(cloned) == flags);
		TEST_CHECK(CVisibilityPlugins::GetAtomicUpgradeTag(cloned) == tag);

		RpAtomicDestroy(cloned);
		RpAtomicDestroy(atomic);
		RwFrameDestroy(f);
	}

	// 2. Real CPed::AddWeaponModel + Render + RemoveWeaponModel with real librw Clump & Atomic
	{
		CPools::Initialise();
		CPedType::Initialise();
		for (int i = 0; i < NUM_PEDSTATS; i++) {
			std::memset(&gDefaultPedStats[i], 0, sizeof(gDefaultPedStats[i]));
			CPedStats::ms_apPedStats[i] = &gDefaultPedStats[i];
		}

		TestPedModel pedModel;
		pedModel.SetModelName("heck2");
		gPendingPed = &pedModel;
		CModelInfo::AddPedModel(5155);

		LyingWeaponModel lyingWeapon;
		lyingWeapon.Init();
		lyingWeapon.SetModelName("broken_weap");
		gPendingWeapon = &lyingWeapon;
		CModelInfo::AddWeaponModel(4951);

		CWeaponModelInfo goodWeapon;
		goodWeapon.Init();
		goodWeapon.SetModelName("colt45");
		goodWeapon.SetNumAtomics(1);
		float lodDists[3] = { 100.0f, 100.0f, 100.0f };
		goodWeapon.SetLodDistances(lodDists);
		RpAtomic *protoAtomic = RpAtomicCreate();
		RpGeometry *protoGeom = RpGeometryCreate(3, 1, rw::Geometry::POSITIONS);
		RpAtomicSetGeometry(protoAtomic, protoGeom, 0);
		RwFrame *protoFrame = RwFrameCreate();
		RpAtomicSetFrame(protoAtomic, protoFrame);
		goodWeapon.SetAtomic(0, protoAtomic);
		CVisibilityPlugins::SetAtomicModelInfo(protoAtomic, &goodWeapon);
		gPendingWeapon = &goodWeapon;
		CModelInfo::AddWeaponModel(4950);

		rw::int32 nodeIDs[1] = { 24 };
		rw::int32 nodeFlags[1] = { 0 };
		RpHAnimHierarchy *skinHier = rw::HAnimHierarchy::create(1, nodeFlags, nodeIDs, 0, 0);
		TEST_CHECK(skinHier != nil);
		skinHier->matrices[0].setIdentity();
		AnimBlendFrameData rightHandFrame = {};
		rightHandFrame.BoneTag = 24;
		gActiveSkinHier = skinHier;

		CPed *ped = new CPed(PEDTYPE_CIVMALE);
		TEST_CHECK(ped != nil);
		ped->m_pFrames[PED_NODE_RIGHT_HAND] = &rightHandFrame;

		// A: Ped model 5155 heck2 (MITYPE_PED, whose CreateInstance returns RpClump*)
		//    must be rejected cleanly and NEVER stored into m_pWeaponModel!
		gWeaponRenderedCount = 0;
		ped->AddWeaponModel(5155);
		TEST_CHECK(ped->m_pWeaponModel == nil && ped->m_wepModelID == -1);
		ped->Render();
		TEST_CHECK(gWeaponRenderedCount == 0);

		// B: Even if a MITYPE_WEAPON somehow returns an RpClump* instead of RpAtomic*,
		//    RwObjectGetType != rpATOMIC catches it, destroys the clump, and keeps m_pWeaponModel == nil!
		ped->AddWeaponModel(4951);
		TEST_CHECK(ped->m_pWeaponModel == nil && ped->m_wepModelID == -1);
		ped->Render();
		TEST_CHECK(gWeaponRenderedCount == 0);

		// C: Real MITYPE_WEAPON atomic attaches cleanly and renders through RenderWeaponCB + CountWeaponRenderCB
		ped->AddWeaponModel(4950);
		TEST_CHECK(ped->m_pWeaponModel != nil);
		TEST_CHECK(RwObjectGetType((RwObject *)ped->m_pWeaponModel) == rpATOMIC);
		TEST_CHECK(ped->m_wepModelID == 4950);
		TEST_CHECK(RpAtomicGetRenderCallBack(ped->m_pWeaponModel) == CVisibilityPlugins::RenderWeaponCB);
		ped->Render();
		CVisibilityPlugins::SetAtomicRenderCallback(ped->m_pWeaponModel, CountWeaponRenderCB);
		ped->Render();
		TEST_CHECK(gWeaponRenderedCount == 1);

		// RemoveWeaponModel must safely handle nil modelInfo / cleanup
		CVisibilityPlugins::SetAtomicModelInfo(ped->m_pWeaponModel, nil);
		ped->RemoveWeaponModel(-1);
		TEST_CHECK(ped->m_pWeaponModel == nil && ped->m_wepModelID == -1);

		// D: RenderWeaponCB must safely ignore nil atomic, nil frame, nil modelInfo, or nil ms_pCameraPosn
		TEST_CHECK(CVisibilityPlugins::RenderWeaponCB(nil) == nil);
		{
			RpAtomic *badAtomic = RpAtomicCreate();
			TEST_CHECK(CVisibilityPlugins::RenderWeaponCB(badAtomic) == badAtomic); // nil frame & nil modelInfo
			RwFrame *badFrame = RwFrameCreate();
			RpAtomicSetFrame(badAtomic, badFrame);
			TEST_CHECK(CVisibilityPlugins::RenderWeaponCB(badAtomic) == badAtomic); // nil modelInfo
			CVisibilityPlugins::SetAtomicModelInfo(badAtomic, &goodWeapon);
			RwV3d *savedCamPos = CVisibilityPlugins::ms_pCameraPosn;
			CVisibilityPlugins::ms_pCameraPosn = nil;
			TEST_CHECK(CVisibilityPlugins::RenderWeaponCB(badAtomic) == badAtomic); // nil camera pos
			CVisibilityPlugins::ms_pCameraPosn = savedCamPos;
			RpAtomicDestroy(badAtomic);
			RwFrameDestroy(badFrame);
		}

		// E: CPed weapon slot / weapon type bounds guards must reject WEAPONTYPE_UNIDENTIFIED & invalid slots
		gDummyWeaponInfo.m_nWeaponSlot = WEAPONSLOT_HANDGUN;
		TEST_CHECK(ped->GetWeaponSlot(WEAPONTYPE_UNIDENTIFIED) == WEAPONSLOT_UNARMED);
		TEST_CHECK(ped->GetWeaponSlot((eWeaponType)-1) == WEAPONSLOT_UNARMED);
		TEST_CHECK(ped->GiveWeapon(WEAPONTYPE_UNIDENTIFIED, 50, true) == ped->m_currentWeapon);
		TEST_CHECK(ped->GiveWeapon((eWeaponType)-1, 50, true) == ped->m_currentWeapon);
		ped->SetCurrentWeapon(-1);
		ped->SetCurrentWeapon(TOTAL_WEAPON_SLOTS + 5);
		ped->SetCurrentWeapon(WEAPONTYPE_UNIDENTIFIED);
		ped->GrantAmmo(WEAPONTYPE_UNIDENTIFIED, 50);
		ped->SetAmmo(WEAPONTYPE_UNIDENTIFIED, 50);
		// Out-of-range m_nWeaponSlot from a malformed weapon info must not index m_weapons[] out of bounds
		gDummyWeaponInfo.m_nWeaponSlot = TOTAL_WEAPON_SLOTS + 3;
		TEST_CHECK(ped->GiveWeapon(WEAPONTYPE_COLT45, 50, true) == ped->m_currentWeapon);
		ped->GrantAmmo(WEAPONTYPE_COLT45, 50);
		ped->SetAmmo(WEAPONTYPE_COLT45, 50);
		gDummyWeaponInfo.m_nWeaponSlot = 0;

		// F: Melee vs Gun animation ID selection helpers (SA melee groups use FIGHT_* = 214..223, not FIRE = 224)
		CWeaponInfo swordWi = {};
		swordWi.m_eWeaponFire = WEAPON_FIRE_MELEE;
		swordWi.m_AnimToPlay = ANIM_GROUP_SWORD_1;
		swordWi.m_Flags = WEAPONFLAG_FIGHTMODE | WEAPONFLAG_USE_2ND | WEAPONFLAG_GROUND_2ND | WEAPONFLAG_COP3_RD;
		TEST_CHECK(CPed::IsMeleeWeaponOrGroup(&swordWi));
		TEST_CHECK(CPed::GetPrimaryFireAnim(&swordWi) == ANIM_ID_FIGHT_1);
		TEST_CHECK(CPed::GetSecondFireAnim(&swordWi) == ANIM_ID_FIGHT_2);
		TEST_CHECK(CPed::GetFireAnimGround(&swordWi, false) == ANIM_ID_FIGHT_G);
		TEST_CHECK(CPed::Get3rdFireAnim(&swordWi) == ANIM_ID_FIGHT_3);

		CWeaponInfo gunWi = {};
		gunWi.m_eWeaponFire = WEAPON_FIRE_INSTANT_HIT;
		gunWi.m_AnimToPlay = ANIM_GROUP_COLT45;
		gunWi.m_Flags = WEAPONFLAG_USE_2ND | WEAPONFLAG_GROUND_2ND | WEAPONFLAG_CROUCHFIRE | WEAPONFLAG_COP3_RD;
		TEST_CHECK(!CPed::IsMeleeWeaponOrGroup(&gunWi));
		TEST_CHECK(CPed::GetPrimaryFireAnim(&gunWi) == ANIM_ID_FIRE);
		TEST_CHECK(CPed::GetSecondFireAnim(&gunWi) == ANIM_ID_FIRE);
		TEST_CHECK(CPed::GetFireAnimGround(&gunWi, false) == ANIM_ID_CROUCHFIRE);
		TEST_CHECK(CPed::Get3rdFireAnim(&gunWi) == ANIM_ID_FIRE);

		// G: CPed::SetSlotWeaponModelOverride equips extra common.bpc weapon models
		//    into a slot and clears cleanly on replacement or ClearWeapons().
		CWeaponModelInfo extraWeapon;
		extraWeapon.Init();
		extraWeapon.SetModelName("ak74");
		extraWeapon.SetNumAtomics(1);
		extraWeapon.SetLodDistances(lodDists);
		RpAtomic *extraProtoAtomic = RpAtomicCreate();
		RpAtomicSetGeometry(extraProtoAtomic, protoGeom, 0);
		RwFrame *extraProtoFrame = RwFrameCreate();
		RpAtomicSetFrame(extraProtoAtomic, extraProtoFrame);
		extraWeapon.SetAtomic(0, extraProtoAtomic);
		CVisibilityPlugins::SetAtomicModelInfo(extraProtoAtomic, &extraWeapon);
		gPendingWeapon = &extraWeapon;
		CModelInfo::AddWeaponModel(4952);

		gDummyWeaponInfo.m_nWeaponSlot = WEAPONSLOT_HANDGUN;
		gDummyWeaponInfo.m_nModelId = 4950;
		ped->GiveWeapon(WEAPONTYPE_COLT45, 50, true);
		ped->SetCurrentWeapon(WEAPONTYPE_COLT45);
		TEST_CHECK(ped->GetEffectiveWeaponModelId(WEAPONSLOT_HANDGUN) == 4950);
		TEST_CHECK(ped->m_wepModelID == 4950);
		ped->SetSlotWeaponModelOverride(WEAPONSLOT_HANDGUN, 4950);
		TEST_CHECK(ped->GetEffectiveWeaponModelId(WEAPONSLOT_HANDGUN) == 4950);
		ped->SetSlotWeaponModelOverride(WEAPONSLOT_HANDGUN, 4952);
		TEST_CHECK(ped->GetEffectiveWeaponModelId(WEAPONSLOT_HANDGUN) == 4952);
		ped->SetCurrentWeapon(WEAPONTYPE_COLT45);
		TEST_CHECK(ped->m_wepModelID == 4952 && ped->m_pWeaponModel != nil);
		// Switching weapon type in that slot clears override back to stock model
		ped->GiveWeapon(WEAPONTYPE_PYTHON, 40, true);
		TEST_CHECK(ped->GetEffectiveWeaponModelId(WEAPONSLOT_HANDGUN) == 4950);
		ped->SetSlotWeaponModelOverride(WEAPONSLOT_HANDGUN, 4952);
		ped->ClearWeapons();
		TEST_CHECK(ped->GetEffectiveWeaponModelId(WEAPONSLOT_HANDGUN) == 4950); // override removed, returns gDummyWeaponInfo.m_nModelId
		gDummyWeaponInfo.m_nModelId = -1;
		gDummyWeaponInfo.m_nWeaponSlot = 0;

		// H: Aiming suppresses torso-look fight (LOOKAROUND_HEAD_ONLY) in MoveHeadToLook(),
		//    and ClearAimFlag() restores torso look capability when standing.
		ped->SetLookFlag(0.5f, true, true);
		TEST_CHECK((ped->m_pedIK.m_flags & CPedIK::LOOKAROUND_HEAD_ONLY) == 0);
		ped->SetAimFlag(0.5f);
		TEST_CHECK(ped->bIsAimingGun);
		ped->MoveHeadToLook();
		TEST_CHECK((ped->m_pedIK.m_flags & CPedIK::LOOKAROUND_HEAD_ONLY) != 0);
		ped->ClearAimFlag();
		TEST_CHECK(!ped->bIsAimingGun);
		TEST_CHECK((ped->m_pedIK.m_flags & CPedIK::LOOKAROUND_HEAD_ONLY) == 0);

		gActiveSkinHier = nil;
		skinHier->destroy();
		RpGeometryDestroy(protoGeom);
		extraWeapon.DeleteRwObject();
		goodWeapon.DeleteRwObject();
		delete ped;
		CPools::ShutDown();
		CPedType::Shutdown();
	}
	RwCameraDestroy(cam);
	RwFrameDestroy(camFrame);

	// 3. Tuning capacity constants
	TEST_CHECK(CVehicle::NUM_WHEEL_SLOTS == 6);
	TEST_CHECK(NUM_WHEELS >= 10);

	rw::Engine::stop();
	rw::Engine::close();
	rw::Engine::term();

	std::printf("WeaponAtomicAndUpgradeTagTests: ALL PASSED\n");
	return 0;
}
