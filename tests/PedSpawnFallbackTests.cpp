// Regression tests for CPed::GetFeetOffset, CPed::SetModelIndex fallback,
// and CCopPed / CEmergencyPed model-slot alias/fallback resolution.

#include "common.h"

#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "Ped.h"
#include "CopPed.h"
#include "EmergencyPed.h"
#include "PlayerPed.h"
#include "PedModelInfo.h"
#include "PedType.h"
#include "ModelInfo.h"
#include "ModelIndices.h"
#include "Streaming.h"
#include "AnimManager.h"
#include "AnimBlendAssociation.h"
#include "AnimBlendClumpData.h"
#include "RpAnimBlend.h"
#include "PedIntelligence.h"
#include "TaskSimpleStandStill.h"
#include "TaskSimpleClimb.h"
#include "TaskSimpleSwim.h"
#include "TaskComplexEnterCarAsDriver.h"
#include "Collision.h"
#include "ColModel.h"
#include "ColSphere.h"
#include "ColBox.h"
#include "SurfaceTable.h"
#include "General.h"
#include "Pools.h"
#include "VisibilityPlugins.h"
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

void re3_assert(const char *e, const char *, unsigned int, const char *) {
	std::fprintf(stderr, "ASSERT: %s\n", e);
	std::abort();
}
void re3_log(const char *, const char *, unsigned int, const char *, const char *, ...) {}
void DebugLogPrintf(const char *, ...) {}

CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[MODELINFOSIZE];
CStreamingInfo CStreaming::ms_aInfoForModel[NUMSTREAMINFO];
CPedPool *CPools::ms_pPedPool = nil;
CPedType *CPedType::ms_apPedType[NUM_PEDTYPES];
CPedStat *CPedStats::ms_apPedStats[NUM_PEDSTATS];
static CPedType gDefaultPedTypes[NUM_PEDTYPES];
static CPedStat gDefaultPedStats[NUM_PEDSTATS];

struct FakeClumpBuf {
	rw::Clump clump;
	CAnimBlendClumpData *clumpDataPtr;
};
static CPedModelInfo gPedSlots[32];
static int gNextPedSlot = 0;
static FakeClumpBuf gFakeClumps[32];
static CAnimBlendClumpData gFakeClumpData;
static RwMatrix gIdentityRwMat;
RwInt32 ClumpOffset = (RwInt32)offsetof(FakeClumpBuf, clumpDataPtr);
static bool gCanStreamLoad[MODELINFOSIZE];

void CModelInfo::ShutDown(void) {
	std::memset(ms_modelInfoPtrs, 0, sizeof(ms_modelInfoPtrs));
	std::memset(CStreaming::ms_aInfoForModel, 0, sizeof(CStreaming::ms_aInfoForModel));
	std::memset(gCanStreamLoad, 0, sizeof(gCanStreamLoad));
	std::memset(&gIdentityRwMat, 0, sizeof(gIdentityRwMat));
	gIdentityRwMat.right.x = 1.0f;
	gIdentityRwMat.up.y = 1.0f;
	gIdentityRwMat.at.z = 1.0f;
	for (int i = 0; i < 32; i++) {
		gPedSlots[i].~CPedModelInfo();
		new (&gPedSlots[i]) CPedModelInfo();
		std::memset(&gFakeClumps[i], 0, sizeof(gFakeClumps[i]));
		gFakeClumps[i].clump.object.type = rpCLUMP;
		gFakeClumps[i].clumpDataPtr = &gFakeClumpData;
	}
	gNextPedSlot = 0;
	CPedModelInfo::ms_lastPedSlot = 0;
	CPedType::Initialise();
	for (int i = 0; i < NUM_PEDSTATS; i++) {
		std::memset(&gDefaultPedStats[i], 0, sizeof(gDefaultPedStats[i]));
		gDefaultPedStats[i].m_fHeadingChangeRate = 12.0f + (float)i * 0.25f;
		CPedStats::ms_apPedStats[i] = &gDefaultPedStats[i];
	}
}

void CPedType::Initialise(void) {
	for (int i = 0; i < NUM_PEDTYPES; i++) {
		std::memset(&gDefaultPedTypes[i], 0, sizeof(gDefaultPedTypes[i]));
		ms_apPedType[i] = &gDefaultPedTypes[i];
	}
}
void CPedType::Shutdown(void) {
	std::memset(ms_apPedType, 0, sizeof(ms_apPedType));
}
void CPools::Initialise(void) {
	if (!ms_pPedPool)
		ms_pPedPool = new CPedPool(16, "Ped");
}
void CPools::ShutDown(void) {
	delete ms_pPedPool;
	ms_pPedPool = nil;
}

CPedModelInfo *CModelInfo::AddPedModel(int id) {
	assert(id >= 0 && id < MODELINFOSIZE && gNextPedSlot < 32);
	CPedModelInfo *mi = &gPedSlots[gNextPedSlot];
	gPedSlots[gNextPedSlot].m_clump = (RpClump *)&gFakeClumps[gNextPedSlot].clump;
	gNextPedSlot++;
	ms_modelInfoPtrs[id] = mi;
	CPedModelInfo::NoteSlot(id);
	return mi;
}
static CPedModelInfo *AddSlot(int id, const char *name, bool resident, bool saAnim, AssocGroupId grp, ePedStats stat) {
	CPedModelInfo *mi = CModelInfo::AddPedModel(id);
	mi->SetModelName(name);
	mi->m_animGroup = grp;
	mi->m_pedStatType = stat;
	mi->m_bSAAnimationModel = saAnim;
	if (!resident)
		mi->m_clump = nil;
	else
		CStreaming::ms_aInfoForModel[id].m_loadState = STREAMSTATE_LOADED;
	return mi;
}

CSimpleModelInfo *CModelInfo::AddSimpleModel(int) { return nil; }
CTimeModelInfo *CModelInfo::AddTimeModel(int) { return nil; }
CVehicleModelInfo *CModelInfo::AddVehicleModel(int) { return nil; }
CWeaponModelInfo *CModelInfo::AddWeaponModel(int) { return nil; }
CBaseModelInfo *CModelInfo::GetModelInfo(const char *name, int *idx) {
	if (!name) return nil;
	for (int i = 0; i < MODELINFOSIZE; i++) {
		if (ms_modelInfoPtrs[i] && !CGeneral::faststricmp(ms_modelInfoPtrs[i]->GetModelName(), name)) {
			if (idx) *idx = i;
			return ms_modelInfoPtrs[i];
		}
	}
	return nil;
}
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
RwObject *CClumpModelInfo::CreateInstance(void) { return (RwObject *)m_clump; }
RwObject *CClumpModelInfo::CreateInstance(RwMatrix *) { return (RwObject *)m_clump; }
void CClumpModelInfo::SetClump(RpClump *c) { m_clump = c; }
void CClumpModelInfo::SetFrameIds(RwObjectNameIdAssocation *) {}
RpAtomic *CClumpModelInfo::SetAtomicRendererCB(RpAtomic *a, void *) { return a; }
void CClumpModelInfo::SetAnimFile(const char *) {}
void CClumpModelInfo::ConvertAnimFileIndex(void) {}

// ---- RW / Anim / Graphics / World stubs ----
bool IsClumpSkinned(RpClump *) { return false; }
RpHAnimHierarchy *GetAnimHierarchyFromSkinClump(RpClump *) { return nil; }
RpHAnimHierarchy *GetAnimHierarchyFromClump(RpClump *) { return nil; }
RwInt32 RpHAnimIDGetIndex(RpHAnimHierarchy *, RwInt32) { return -1; }
RwMatrix *RpHAnimHierarchyGetMatrixArray(RpHAnimHierarchy *) { return nil; }
RwFrame *RpClumpGetFrame(const RpClump *) { return nil; }
RpClump *RpClumpForAllAtomics(RpClump *c, RpAtomicCallBack, void *) { return c; }
char *GetFrameNodeName(RwFrame *) { return nil; }
RwFrame *RwFrameForAllChildren(RwFrame *f, RwFrameCallBack, void *) { return f; }
RwMatrix *RwFrameGetMatrix(RwFrame *) { return &gIdentityRwMat; }
RwBool RwFrameDestroy(RwFrame *) { return TRUE; }
RwFrame *RwFrameUpdateObjects(RwFrame *f) { return f; }
RwMatrix *RwMatrixCreate(void) { return new RwMatrix(gIdentityRwMat); }
RwBool RwMatrixDestroy(RwMatrix *m) { delete m; return TRUE; }
RwMatrix *RwMatrixInvert(RwMatrix *o, const RwMatrix *in) { if (o && in) *o = *in; return o; }
RwMatrix *RwMatrixTransform(RwMatrix *o, const RwMatrix *, RwOpCombineType) { return o; }
RwMatrix *RwMatrixUpdate(RwMatrix *m) { return m; }
void RwMatrixCopy(RwMatrix *dst, const RwMatrix *src) { if (dst && src) *dst = *src; }
RwMatrix *RwMatrixScale(RwMatrix *m, const RwV3d *, RwOpCombineType) { return m; }
RwV3d *RwV3dTransformPoints(RwV3d *p, const RwV3d *, RwInt32, const RwMatrix *) { return p; }
RwUInt8 RwObjectGetType(const RwObject *obj) { return obj ? obj->type : 0; }
RwBool RpAtomicDestroy(RpAtomic *) { return TRUE; }
RwFrame *RpAtomicGetFrame(const RpAtomic *) { return nil; }
RpAtomic *RpAtomicRender(RpAtomic *a) { return a; }
RpAtomicCallBackRender RpAtomicGetRenderCallBack(const RpAtomic *a) { return a ? (RpAtomicCallBackRender)a->renderCB : nil; }
void RpAtomicSetRenderCallBack(RpAtomic *a, RpAtomicCallBackRender cb) { if (a) a->renderCB = (rw::Atomic::RenderCB)cb; }
RpAtomic *AtomicDefaultRenderCallBack(RpAtomic *a) { return a; }
RwBool RpClumpDestroy(RpClump *) { return TRUE; }
RtQuat *RtQuatRotate(RtQuat *q, const RwV3d *, RwReal, RwOpCombineType) { return q; }
void *RwMalloc(size_t sz) { return std::malloc(sz); }
void RwFree(void *p) { std::free(p); }
void RwFreeAlign(void *p) { std::free(p); }
RpAtomic *CVisibilityPlugins::RenderPedCB(RpAtomic *a) { return a; }
RpAtomic *CVisibilityPlugins::RenderPlayerCB(RpAtomic *a) { return a; }
CSimpleModelInfo *CVisibilityPlugins::GetAtomicModelInfo(RpAtomic *) { return nil; }
void CVisibilityPlugins::SetClumpAlpha(RpClump *, int) {}
int CVisibilityPlugins::GetClumpAlpha(RpClump *) { return 255; }
void CustomPipes::AttachRimPipe(RpClump *) {}

void CStreaming::RequestModel(int32 id, int32) {
	if (id >= 0 && id < MODELINFOSIZE && gCanStreamLoad[id]) {
		CBaseModelInfo *base = CModelInfo::GetModelInfo(id);
		if (base && base->GetModelType() == MITYPE_PED) {
			CPedModelInfo *pmi = (CPedModelInfo *)base;
			if (!pmi->m_clump)
				pmi->m_clump = (RpClump *)&gFakeClumps[31].clump;
			ms_aInfoForModel[id].m_loadState = STREAMSTATE_LOADED;
		}
	}
}
void CStreaming::LoadAllRequestedModels(bool) {}
bool CStreaming::EnsureAnimGroupLoaded(AssocGroupId, bool) { return false; }

// ---- CEntity / CPhysical / CColModel / CEntryInfoNode ----
CEntity::CEntity(void) {
	m_rwObject = nil;
	m_type = ENTITY_TYPE_NOTHING;
	m_status = STATUS_ABANDONED;
	m_scanCode = 0;
	m_randomSeed = 0;
	m_modelIndex = -1;
	m_area = 0;
	m_pFirstReference = nil;
	bUsesCollision = bCollisionProcessed = bIsStatic = bHasContacted = bPedPhysics = bIsStuck = bIsInSafePosition = bUseCollisionRecords = 0;
	bWasPostponed = bExplosionProof = bIsVisible = bHasCollided = bRenderScorched = bHasBlip = bIsBIGBuilding = bStreamBIGBuilding = bDontUpdateHierarchy = 0;
	bRenderDamaged = bBulletProof = bFireProof = bCollisionProof = bMeleeProof = bOnlyDamagedByPlayer = bStreamingDontDelete = bRemoveFromWorld = 0;
	bHasHitWall = bImBeingRendered = bTouchingWater = bIsSubway = bDrawLast = bDistanceFade = bIsStaticWaitingForCollision = 0;
}
CEntity::~CEntity(void) {}
void CEntity::Add(void) {}
void CEntity::Remove(void) {}
CRect CEntity::GetBoundRect(void) { return CRect(0.0f, 0.0f, 0.0f, 0.0f); }
void CEntity::CreateRwObject(void) {}
void CEntity::PreRender(void) {}
void CEntity::Render(void) {}
bool CEntity::SetupLighting(void) { return false; }
void CEntity::RemoveLighting(bool) {}
void CEntity::SetModelIndex(uint32 id) {
	m_modelIndex = (uint16)id;
	CBaseModelInfo *mi = CModelInfo::GetModelInfo((int)id);
	if (mi && mi->GetRwObject())
		m_rwObject = mi->CreateInstance();
	else
		m_rwObject = nil;
}
void CEntity::SetModelIndexNoCreate(uint32 id) { m_modelIndex = (uint16)id; }
void CEntity::DeleteRwObject(void) { m_rwObject = nil; }
void CEntity::RegisterReference(CEntity **) {}
void CEntity::CleanUpOldReference(CEntity **) {}
void CEntity::PruneReferences(void) {}
void CEntity::UpdateRpHAnim(void) {}
CVector CEntity::GetBoundCentre(void) { return CVector(0.0f, 0.0f, 0.0f); }
float CEntity::GetBoundRadius(void) { return 1.0f; }
bool CEntity::GetIsOnScreen(void) { return false; }
bool IsEntityPointerValid(CEntity *e) { return e != nil; }

CPhysical::CPhysical(void) {
	m_audioEntityId = 0;
	m_nLastTimeCollided = 0;
	m_vecMoveSpeed = CVector(0.0f, 0.0f, 0.0f);
	m_vecTurnSpeed = CVector(0.0f, 0.0f, 0.0f);
	m_vecMoveFriction = CVector(0.0f, 0.0f, 0.0f);
	m_vecTurnFriction = CVector(0.0f, 0.0f, 0.0f);
	m_vecMoveSpeedAvg = CVector(0.0f, 0.0f, 0.0f);
	m_vecTurnSpeedAvg = CVector(0.0f, 0.0f, 0.0f);
	m_fMass = 1.0f;
	m_fTurnMass = 1.0f;
	m_fForceMultiplier = 1.0f;
	m_fAirResistance = 0.0f;
	m_fElasticity = 0.0f;
	m_fBuoyancyConstant = 0.0f;
	m_vecCentreOfMass = CVector(0.0f, 0.0f, 0.0f);
	m_movingListNode = nil;
	m_nStaticFrames = 0;
	m_nCollisionRecords = 0;
	std::memset(m_aCollisionRecords, 0, sizeof(m_aCollisionRecords));
	m_fDistanceTravelled = 0.0f;
	m_fDamageImpulse = 0.0f;
	m_pDamageEntity = nil;
	m_nDamagePieceType = 0;
	bIsHeavy = bAffectedByGravity = bInfiniteMass = m_phy_flagA08 = bIsInWater = m_phy_flagA20 = bHitByTrain = bSkipLineCol = 0;
	bIsFrozen = bDontLoadCollision = m_bIsVehicleBeingShifted = bJustCheckCollision = 0;
	m_nSurfaceTouched = 0;
	m_nZoneLevel = 0;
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

// ---- Ped subsystems / AI / Fight / Tasks / Events ----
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
	  m_fHearingRange(0.0f), m_fSeeingRange(0.0f), m_nDmNumPedsToScan(0), m_fDmRadius(0.0f),
	  m_FollowNodeThresholdDistance(0.0f), m_NextEventResponseSequence(0), m_nEventId(0), m_nEventPriority(0),
	  m_AnotherStaticCounter(0), m_StaticCounter(0) {
	std::memset(m_apInterestingEntities, 0, sizeof(m_apInterestingEntities));
}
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
void CTaskManager::ChangeTaskInSlot(CTask *&slot, CTask *task) {
	delete slot;
	slot = task;
}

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

// ---- CPed external methods (PedAI.cpp / PedFight.cpp / PedLights) ----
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

// ---- Animation stubs ----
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
eBoneTag32 ConvertPedNode2BoneTag(ePedNode) { return BONE_ROOT; }

// ---- Global managers / gameplay stubs ----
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
int32 CCullZones::CurrentFlags_Camera = 0;
int32 CCullZones::CurrentFlags_Player = 0;
CAttributeZone *CCullZones::FindZoneWithStairsAttributeForPlayer(void) { return nil; }

int32 CTimeCycle::m_CurrentStoredValue = 0;
float CTimeCycle::m_fCurrentAmbientRed = 0.0f;
float CTimeCycle::m_fCurrentAmbientGreen = 0.0f;
float CTimeCycle::m_fCurrentAmbientBlue = 0.0f;
float CTimeCycle::m_fCurrentDirectionalRed = 0.0f;
float CTimeCycle::m_fCurrentDirectionalGreen = 0.0f;
float CTimeCycle::m_fCurrentDirectionalBlue = 0.0f;
float CTimeCycle::m_fShadowFrontX[16];
float CTimeCycle::m_fShadowFrontY[16];
float CTimeCycle::m_fShadowSideX[16];
float CTimeCycle::m_fShadowSideY[16];
float CTimeCycle::m_fShadowDisplacementX[16];
float CTimeCycle::m_fShadowDisplacementY[16];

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

int main(void) {
	CPools::Initialise();
	CModelInfo::ShutDown();
	CPedModelInfo::SetFeetOffset(1.04f);

	// 1) CPed::GetFeetOffset() per-model vs global fallback
	CPedModelInfo *shortPed = AddSlot(4900, "shortped", true, true, ANIM_GROUP_WOMAN, PEDSTAT_SENSIBLE_GIRL);
	shortPed->SetModelFeetOffset(0.87f);
	AddSlot(MI_MALE01, "male01", true, true, ANIM_GROUP_MAN, PEDSTAT_STREET_GUY);
	gCanStreamLoad[MI_MALE01] = true;

	CPed *ped = new CPed(PEDTYPE_CIVFEMALE);
	ped->SetModelIndex(4900);
	assert(ped->GetClump() != nil);
	assert(std::fabs(ped->GetFeetOffset() - 0.87f) < 0.001f);
	assert(ped->m_animGroup == ANIM_GROUP_WOMAN);
	assert(std::fabs(ped->m_headingRate - gDefaultPedStats[PEDSTAT_SENSIBLE_GIRL].m_fHeadingChangeRate) < 0.001f);

	// Unregistered model ID falls back to MI_MALE01 cleanly
	ped->SetModelIndex(12345);
	assert(ped->GetModelIndex() == MI_MALE01 && ped->GetClump() != nil);
	assert(std::fabs(ped->GetFeetOffset() - 1.04f) < 0.001f);
	assert(ped->m_animGroup == ANIM_GROUP_MAN);
	delete ped;

	// 2) Fallback when MI_MALE01 is ALSO missing -> picks first registered SA ped
	CModelInfo::ShutDown();
	AddSlot(4905, "sa_alt", false, true, ANIM_GROUP_PRO, PEDSTAT_PROSTITUTE);
	gCanStreamLoad[4905] = true;
	CPed *ped2 = new CPed(PEDTYPE_CIVFEMALE);
	ped2->SetModelIndex(MI_COP); // unregistered!
	assert(ped2->GetModelIndex() == 4905 && ped2->GetClump() != nil);
	assert(ped2->m_animGroup == ANIM_GROUP_PRO);
	delete ped2;

	// 3) CCopPed & CEmergencyPed alias/fallback resolution when MI_COP / MI_VICE1 / MI_MEDIC / MI_FIREMAN are absent
	CModelInfo::ShutDown();
	AddSlot(4910, "lapd1", true, true, ANIM_GROUP_MAN, PEDSTAT_COP);
	AddSlot(4911, "laemt1", true, true, ANIM_GROUP_MAN, PEDSTAT_MEDIC);
	AddSlot(4912, "lafd1", true, true, ANIM_GROUP_MAN, PEDSTAT_FIREMAN);

	CCopPed *streetCop = new CCopPed(COP_STREET, 0);
	assert(streetCop->GetModelIndex() == 4910 && streetCop->GetClump() != nil);
	delete streetCop;

	CCopPed *fbiCop = new CCopPed(COP_FBI, 0);
	assert(fbiCop->GetModelIndex() == 4910 && fbiCop->GetClump() != nil);
	delete fbiCop;

	CCopPed *swatCop = new CCopPed(COP_SWAT, 0);
	assert(swatCop->GetModelIndex() == 4910 && swatCop->GetClump() != nil);
	delete swatCop;

	CCopPed *armyCop = new CCopPed(COP_ARMY, 0);
	assert(armyCop->GetModelIndex() == 4910 && armyCop->GetClump() != nil);
	delete armyCop;

	CCopPed *viceCop = new CCopPed(COP_MIAMIVICE, 0);
	assert(viceCop->GetModelIndex() == 4910 && viceCop->GetClump() != nil);
	delete viceCop;

	CEmergencyPed *medic = new CEmergencyPed(PEDTYPE_MEDIC);
	assert(medic->GetModelIndex() == 4911 && medic->GetClump() != nil);
	delete medic;

	CEmergencyPed *fireman = new CEmergencyPed(PEDTYPE_FIREMAN);
	assert(fireman->GetModelIndex() == 4912 && fireman->GetClump() != nil);
	delete fireman;

	// 4) Pinned MI_COP / MI_MEDIC / MI_FIREMAN preferred over alias search, and MI_MALE01 fallback when aliases absent
	CModelInfo::ShutDown();
	AddSlot(MI_MALE01, "male01", true, true, ANIM_GROUP_MAN, PEDSTAT_STREET_GUY);
	CCopPed *fallbackCop = new CCopPed(COP_STREET, 0);
	assert(fallbackCop->GetModelIndex() == MI_MALE01 && fallbackCop->GetClump() != nil);
	delete fallbackCop;
	CEmergencyPed *fallbackMedic = new CEmergencyPed(PEDTYPE_MEDIC);
	assert(fallbackMedic->GetModelIndex() == MI_MALE01 && fallbackMedic->GetClump() != nil);
	delete fallbackMedic;
	CEmergencyPed *fallbackFire = new CEmergencyPed(PEDTYPE_FIREMAN);
	assert(fallbackFire->GetModelIndex() == MI_MALE01 && fallbackFire->GetClump() != nil);
	delete fallbackFire;

	AddSlot(MI_COP, "lapd1", true, true, ANIM_GROUP_MAN, PEDSTAT_COP);
	AddSlot(MI_MEDIC, "laemt1", true, true, ANIM_GROUP_MAN, PEDSTAT_MEDIC);
	AddSlot(MI_FIREMAN, "lafd1", true, true, ANIM_GROUP_MAN, PEDSTAT_FIREMAN);
	CCopPed *pinnedCop = new CCopPed(COP_STREET, 0);
	assert(pinnedCop->GetModelIndex() == MI_COP && pinnedCop->GetClump() != nil);
	delete pinnedCop;
	CEmergencyPed *pinnedMedic = new CEmergencyPed(PEDTYPE_MEDIC);
	assert(pinnedMedic->GetModelIndex() == MI_MEDIC && pinnedMedic->GetClump() != nil);
	delete pinnedMedic;
	CEmergencyPed *pinnedFire = new CEmergencyPed(PEDTYPE_FIREMAN);
	assert(pinnedFire->GetModelIndex() == MI_FIREMAN && pinnedFire->GetClump() != nil);
	// Regression: passing a ped model slot (e.g. 5155 heck2 from ID 259 collision)
	// into AddWeaponModel must be rejected and never assign RpClump* into m_pWeaponModel.
	pinnedFire->AddWeaponModel(MI_COP);
	assert(pinnedFire->m_pWeaponModel == nil && pinnedFire->m_wepModelID == -1);
	delete pinnedFire;

	CPools::ShutDown();
	CPedType::Shutdown();

	std::printf("PedSpawnFallbackTests: ALL PASSED\n");
	return 0;
}
