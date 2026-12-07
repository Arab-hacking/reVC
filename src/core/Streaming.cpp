#include "common.h"

#include "General.h"
#include "Pad.h"
#include "Hud.h"
#include "Text.h"
#include "Clock.h"
#include "Renderer.h"
#include "ModelInfo.h"
#include "ModelLoadDispatch.h"
#include "TxdStore.h"
#include "ModelIndices.h"
#include "Pools.h"
#include "Wanted.h"
#include "Directory.h"
#include "RwHelper.h"
#include "World.h"
#include "Entity.h"
#include "FileMgr.h"
#include "FileLoader.h"
#include "AnimManager.h"
#include "Zones.h"
#include "Radar.h"
#include "Camera.h"
#include "SunShadowMap.h"
#include "Record.h"
#include "CarCtrl.h"
#include "Population.h"
#include "Gangs.h"
#include "CdStream.h"
#include "Streaming.h"
#include "VehicleRecording.h"
#include "WeaponInfo.h"
#ifdef CUSTOM_MODELS
#include "CustomModels.h"
#include "CustomWorld.h"
#include "ModelNameIndex.h"
#endif
#include "SavehDiag.h"
#include "Replay.h"
#include "main.h"
#include "ColStore.h"
#include "DMAudio.h"
#include "Script.h"
#include "MemoryMgr.h"
#include "MemoryHeap.h"
#include "Font.h"
#include "Frontend.h"
#include "VarConsole.h"

#if defined(_MSC_VER)
#include <intrin.h>
#pragma intrinsic(_ReturnAddress)
#define STREAMING_CALLER_ADDRESS() _ReturnAddress()
#elif defined(__GNUC__) || defined(__clang__)
#define STREAMING_CALLER_ADDRESS() __builtin_return_address(0)
#else
#define STREAMING_CALLER_ADDRESS() nil
#endif

bool CStreaming::ms_disableStreaming;
bool CStreaming::ms_bLoadingBigModel;
int32 CStreaming::ms_numModelsRequested;
CStreamingInfo CStreaming::ms_aInfoForModel[NUMSTREAMINFO];
CStreamingInfo CStreaming::ms_startLoadedList;
CStreamingInfo CStreaming::ms_endLoadedList;
CStreamingInfo CStreaming::ms_startRequestedList;
CStreamingInfo CStreaming::ms_endRequestedList;
int32 CStreaming::ms_oldSectorX;
int32 CStreaming::ms_oldSectorY;
int32 CStreaming::ms_streamingBufferSize;
#ifndef ONE_THREAD_PER_CHANNEL
int8 *CStreaming::ms_pStreamingBuffer[2];
#else
int8 *CStreaming::ms_pStreamingBuffer[4];
#endif
size_t CStreaming::ms_memoryUsed;
CStreamingChannel CStreaming::ms_channel[2];
int32 CStreaming::ms_channelError;
int32 CStreaming::ms_numVehiclesLoaded;
int32 CStreaming::ms_numPedsLoaded;
int32 CStreaming::ms_vehiclesLoaded[MAXVEHICLESLOADED];
int32 CStreaming::ms_lastVehicleDeleted;
bool CStreaming::ms_bIsPedFromPedGroupLoaded[NUMMODELSPERPEDGROUP];
CDirectory *CStreaming::ms_pExtraObjectsDir;
int32 CStreaming::ms_numPriorityRequests;
int32 CStreaming::ms_currentPedGrp;
int32 CStreaming::ms_currentPedLoading;
int32 CStreaming::ms_lastCullZone;
uint16 CStreaming::ms_loadedGangs;
uint16 CStreaming::ms_loadedGangCars;
int32 CStreaming::ms_imageOffsets[NUMCDIMAGES];
int32 CStreaming::ms_lastImageRead;
int32 CStreaming::ms_imageSize;
size_t CStreaming::ms_memoryAvailable;

int32 desiredNumVehiclesLoaded = 12;

CEntity *pIslandLODmainlandEntity;
CEntity *pIslandLODbeachEntity;
int32 islandLODmainland;
int32 islandLODbeach;

#ifndef MASTER
bool gbPrintStats;
bool gbPrintVehiclesInMemory;  // TODO
bool gbPrintStreamingBuffer; // TODO
#endif

bool
CStreamingInfo::GetCdPosnAndSize(uint32 &posn, uint32 &size)
{
#ifdef CUSTOM_MODELS
	// This fixes the one case that ConvertBufferToObject cannot fix by itself:
	// a file that the game's images do not contain at all.
	// The streaming code expects every requested file to have a place in
	// an image (GetNextFileOnCd throws away the requests it cannot place), so
	// such a file is given the position and size of a single sector. Its data
	// is never read - the file is built in memory - and because nothing chains
	// to it, it always ends up alone in a channel: the made up position can
	// never spoil the read of a real file. Files that are in an image keep
	// their real position and size, so the adjacency the channel reader
	// depends on ("load up to 4 adjacent files") is untouched.
	if(m_size == 0){
		intptr_t diff = (intptr_t)this - (intptr_t)CStreaming::ms_aInfoForModel;
		if(diff >= 0 && diff % (intptr_t)sizeof(CStreamingInfo) == 0){
			int32 id = (int32)(diff / (intptr_t)sizeof(CStreamingInfo));
			if(id < NUMSTREAMINFO && CCustomModels::CanServe(id)){
				posn = 0;
				size = 1;
				return true;
			}
		}
	}
#endif
	if(m_size == 0)
		return false;
	posn = m_position;
	size = m_size;
	return true;
}

void
CStreamingInfo::SetCdPosnAndSize(uint32 posn, uint32 size)
{
	m_position = posn;
	m_size = size;
}

void
CStreamingInfo::AddToList(CStreamingInfo *link)
{
	// Insert this after link
	m_next = link->m_next;
	m_prev = link;
	link->m_next = this;
	m_next->m_prev = this;
}

void
CStreamingInfo::RemoveFromList(void)
{
	m_next->m_prev = m_prev;
	m_prev->m_next = m_next;
	m_next = nil;
	m_prev = nil;
}

void
CStreaming::Init2(void)
{
	int i;

	for(i = 0; i < NUMSTREAMINFO; i++){
		ms_aInfoForModel[i].m_loadState = STREAMSTATE_NOTLOADED;
		ms_aInfoForModel[i].m_next = nil;
		ms_aInfoForModel[i].m_prev = nil;
		ms_aInfoForModel[i].m_nextID = -1;
		ms_aInfoForModel[i].m_size = 0;
		ms_aInfoForModel[i].m_position = 0;
	}

	ms_channelError = -1;

	// init lists

	ms_startLoadedList.m_next = &ms_endLoadedList;
	ms_startLoadedList.m_prev = nil;
	ms_endLoadedList.m_prev = &ms_startLoadedList;
	ms_endLoadedList.m_next = nil;

	ms_startRequestedList.m_next = &ms_endRequestedList;
	ms_startRequestedList.m_prev = nil;
	ms_endRequestedList.m_prev = &ms_startRequestedList;
	ms_endRequestedList.m_next = nil;

	// init misc

	ms_oldSectorX = 0;
	ms_oldSectorY = 0;
	ms_streamingBufferSize = 0;
	ms_disableStreaming = false;
	ms_memoryUsed = 0;
	ms_bLoadingBigModel = false;

	// Recorded car paths are streamed through this system, so their tables are
	// cleared with it - a stale playback buffer would point into a freed page.
	CVehicleRecording::Init();

	// init channels

	ms_channel[0].state = CHANNELSTATE_IDLE;
	ms_channel[1].state = CHANNELSTATE_IDLE;
	for(i = 0; i < 4; i++){
		ms_channel[0].streamIds[i] = -1;
		ms_channel[0].offsets[i] = -1;
		ms_channel[1].streamIds[i] = -1;
		ms_channel[1].offsets[i] = -1;
	}

	// init stream info, mark things that are already loaded

	for(i = 0; i < MODELINFOSIZE; i++){
		CBaseModelInfo *mi = CModelInfo::GetModelInfo(i);
		if(mi && mi->GetRwObject()){
			ms_aInfoForModel[i].m_loadState = STREAMSTATE_LOADED;
			ms_aInfoForModel[i].m_flags = STREAMFLAGS_DONT_REMOVE;
			if(mi->IsSimple())
				((CSimpleModelInfo*)mi)->m_alpha = 255;
		}
	}

	for(i = 0; i < TXDSTORESIZE; i++)
		if(CTxdStore::GetSlot(i) && CTxdStore::GetSlot(i)->texDict)
			ms_aInfoForModel[i + STREAM_OFFSET_TXD].m_loadState = STREAMSTATE_LOADED;


	for(i = 0; i < MAXVEHICLESLOADED; i++)
		ms_vehiclesLoaded[i] = -1;
	ms_numVehiclesLoaded = 0;
	ms_numPedsLoaded = 8;

	for(i = 0; i < ARRAY_SIZE(ms_bIsPedFromPedGroupLoaded); i++)
		ms_bIsPedFromPedGroupLoaded[i] = false;

	ms_pExtraObjectsDir = new CDirectory(EXTRADIRSIZE);
	ms_numPriorityRequests = 0;
	ms_currentPedGrp = -1;
	ms_lastCullZone = -1;		// unused because RemoveModelsNotVisibleFromCullzone is gone
	ms_loadedGangs = 0;
	ms_currentPedLoading = NUMMODELSPERPEDGROUP;	// unused, whatever it is

	LoadCdDirectory();

	// allocate streaming buffers
	if(ms_streamingBufferSize & 1) ms_streamingBufferSize++;
#ifndef ONE_THREAD_PER_CHANNEL
	ms_pStreamingBuffer[0] = (int8*)RwMallocAlign(ms_streamingBufferSize*CDSTREAM_SECTOR_SIZE, CDSTREAM_SECTOR_SIZE);
	ms_streamingBufferSize /= 2;
	ms_pStreamingBuffer[1] = ms_pStreamingBuffer[0] + ms_streamingBufferSize*CDSTREAM_SECTOR_SIZE;
#else
	ms_pStreamingBuffer[0] = (int8*)RwMallocAlign(ms_streamingBufferSize*2*CDSTREAM_SECTOR_SIZE, CDSTREAM_SECTOR_SIZE);
	ms_streamingBufferSize /= 2;
	ms_pStreamingBuffer[1] = ms_pStreamingBuffer[0] + ms_streamingBufferSize*CDSTREAM_SECTOR_SIZE;
	ms_pStreamingBuffer[2] = ms_pStreamingBuffer[1] + ms_streamingBufferSize*CDSTREAM_SECTOR_SIZE;
	ms_pStreamingBuffer[3] = ms_pStreamingBuffer[2] + ms_streamingBufferSize*CDSTREAM_SECTOR_SIZE;
#endif
	debug("Streaming buffer size is %d sectors", ms_streamingBufferSize);

	// PC only, figure out how much memory we got
#ifdef GTA_PC
#define MB (1024*1024)
#ifdef FIX_BUGS
	// do what gta3 does
	extern size_t _dwMemAvailPhys;
	ms_memoryAvailable = (_dwMemAvailPhys - 10*MB)/2;
	if(ms_memoryAvailable < 65*MB)
		ms_memoryAvailable = 65*MB;
	desiredNumVehiclesLoaded = (int32)((ms_memoryAvailable / MB - 65) / 3 + 12);
	if(desiredNumVehiclesLoaded > MAXVEHICLESLOADED)
		desiredNumVehiclesLoaded = MAXVEHICLESLOADED;
	// The loaded-vehicle table is wider than the traffic residency target
	// (scripts and cheats may hold many more distinct models); streaming
	// keeps preloading traffic only up to the target it always had.
	if(desiredNumVehiclesLoaded > 50)
		desiredNumVehiclesLoaded = 50;
#else
	ms_memoryAvailable = 65 * MB;
	desiredNumVehiclesLoaded = 25;
	debug("Memory allocated to Streaming is %zuMB", ms_memoryAvailable/MB); // original modifier was %d
#endif
#undef MB
#endif

	// find island LODs

	pIslandLODmainlandEntity = nil;
	pIslandLODbeachEntity = nil;
	islandLODmainland = -1;
	islandLODbeach = -1;
	CModelInfo::GetModelInfo("IslandLODmainland", &islandLODmainland);
	CModelInfo::GetModelInfo("IslandLODbeach", &islandLODbeach);

#ifndef MASTER
	VarConsole.Add("Streaming Debug", &gbPrintStats, true);
	VarConsole.Add("Streaming Vehicle Debug", &gbPrintVehiclesInMemory, true);
	VarConsole.Add("Printf Streaming Buffer contents", &gbPrintStreamingBuffer, true);
#endif
}

void
CStreaming::Init(void)
{
#ifdef USE_TXD_CDIMAGE
	if(!CanVideoCardDoDXT()){
		int txdHandle = CFileMgr::OpenFile("MODELS\\TXD.IMG", "r");
		if (txdHandle)
			CFileMgr::CloseFile(txdHandle);
		if (!CheckVideoCardCaps() && txdHandle) {
			CdStreamAddImage("MODELS\\TXD.IMG");
			CStreaming::Init2();
		} else {
			CStreaming::Init2();
			if (CreateTxdImageForVideoCard()) {
				CStreaming::Shutdown();
				CdStreamAddImage("MODELS\\TXD.IMG");
				CStreaming::Init2();
			}
		}
	} else
		CStreaming::Init2();
#else
	CStreaming::Init2();
#endif
}

void
CStreaming::ReInit(void)
{
	int i;
	CStreaming::FlushRequestList();
	CStreaming::DeleteAllRwObjects();
	CStreaming::RemoveAllUnusedModels();
	for(i = 0; i < MODELINFOSIZE; i++)
		if(CModelInfo::GetModelInfo(i) && ms_aInfoForModel[i].m_flags & STREAMFLAGS_SCRIPTOWNED)
			SetMissionDoesntRequireModel(i);
	CStreaming::ms_disableStreaming = false;
}

void
CStreaming::Shutdown(void)
{
	// Recordings are owned by their own system, but streamed through this one,
	// so they are released here while the streaming buffers are still alive.
	CVehicleRecording::ShutDown();

	RwFreeAlign(ms_pStreamingBuffer[0]);
	ms_streamingBufferSize = 0;
	if(ms_pExtraObjectsDir) {
		delete ms_pExtraObjectsDir;
#ifdef FIX_BUGS
		ms_pExtraObjectsDir = nil;
#endif
	}
}

#ifndef MASTER
uint64 timeProcessingTXD;
uint64 timeProcessingDFF;
#endif

#ifdef ANDROID
#include "OptimizationConfig.h"
namespace {
static float s_mobileRamLodScale = 1.0f;
static int s_mobileVehReqBudget = OPT_vehicleRequestsPerFrame;
static int s_mobileAsyncReqBudget = OPT_asyncRequestsPerFrame;
static uint32 s_lastMemSampleFrame = 0xFFFFFFFFu;
static size_t s_cachedAvailRamMB = 1024;
static size_t s_cachedTotalRamMB = 4096;

// Memory pressure state (analysis ch. 2, 3, 9)
static bool s_inMitigation = false;
static bool s_inCritical = false;
static int   s_mitigationTimerMs = 0;
static int   s_recoveryTimerMs = 0;
static float s_targetDistanceScale = 1.0f;

static size_t
SampleAndroidAvailRamMB(void)
{
	uint32 fc = CTimer::GetFrameCounter();
	if(s_lastMemSampleFrame != 0xFFFFFFFFu && (uint32)(fc - s_lastMemSampleFrame) < 60u)
		return s_cachedAvailRamMB;
	s_lastMemSampleFrame = fc;

	FILE *fp = fopen("/proc/meminfo", "rb");
	if(!fp)
		return s_cachedAvailRamMB;
	char buf[512];
	size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
	fclose(fp);
	buf[n] = '\0';

	const char *p = strstr(buf, "MemAvailable:");
	if(p){
		p += sizeof("MemAvailable:") - 1;
		while(*p == ' ' || *p == '\t') p++;
		unsigned long kb = strtoul(p, nil, 10);
		if(kb > 0)
			s_cachedAvailRamMB = (size_t)(kb / 1024ul);
	}
	p = strstr(buf, "MemTotal:");
	if(p){
		p += sizeof("MemTotal:") - 1;
		while(*p == ' ' || *p == '\t') p++;
		unsigned long kb = strtoul(p, nil, 10);
		if(kb > 0)
			s_cachedTotalRamMB = (size_t)(kb / 1024ul);
	}
	return s_cachedAvailRamMB;
}

// Select memory budget from the scaling table (analysis ch. 8.5)
static size_t
GetMemoryBudgetMb(void)
{
	size_t ramGb = s_cachedTotalRamMB / 1024;
	for(int i = OPT_memoryBudgetScalingCount - 1; i >= 0; i--){
		if(ramGb >= OPT_memoryBudgetScaling[i].minimumRamGb)
			return OPT_memoryBudgetScaling[i].budgetMb;
	}
	return OPT_memoryBudgetScaling[0].budgetMb;
}

static void
UpdateMobileStreamingHeadroom(void)
{
	size_t availMB = SampleAndroidAvailRamMB();
	size_t budgetMB = GetMemoryBudgetMb();
	float headroomMb = (float)(budgetMB - (s_cachedTotalRamMB - availMB));

	// Determine target distance scale (analysis ch. 2, 3, 9)
	// Hysteresis: enter mitigation when headroom < 32MB, leave when > 48MB
	// Enter critical when headroom < 8MB, leave when > 24MB
	float targetScale = 1.0f;
	bool wantMitigation = false;
	bool wantCritical = false;

	if(s_inCritical){
		if(headroomMb > OPT_criticalLeaveHeadroomMb)
			wantMitigation = true; // drop from critical to mitigation
		else
			wantCritical = true;
	}else if(s_inMitigation){
		if(headroomMb > OPT_mitigationLeaveHeadroomMb)
			wantMitigation = false; // leave mitigation
		else
			wantMitigation = true;
		if(headroomMb < OPT_criticalEnterHeadroomMb)
			wantCritical = true;
	}else{
		if(headroomMb < OPT_criticalEnterHeadroomMb)
			wantCritical = true;
		else if(headroomMb < OPT_mitigationEnterHeadroomMb)
			wantMitigation = true;
	}

	if(wantCritical)
		targetScale = OPT_criticalDistanceScale;
	else if(wantMitigation)
		targetScale = OPT_mitigationDistanceScale;

	// Delay timers (analysis ch. 3: mitigationDelayMs / recoveryDelayMs)
	int dtMs = (int)(CTimer::GetTimeStepInSeconds() * 1000.0f);
	if(dtMs <= 0) dtMs = 1;

	if(wantCritical){
		s_inMitigation = true;
		s_inCritical = true;
		s_targetDistanceScale = OPT_criticalDistanceScale;
		s_mobileVehReqBudget = OPT_constrainedVehicleRequestsPerFrame;
		s_mobileAsyncReqBudget = OPT_constrainedAsyncRequestsPerFrame;
	}else if(wantMitigation){
		if(!s_inMitigation){
			s_mitigationTimerMs += dtMs;
			if(s_mitigationTimerMs < OPT_mitigationDelayMs)
				targetScale = 1.0f; // wait for delay to elapse
		}
		if(s_mitigationTimerMs >= OPT_mitigationDelayMs || s_inMitigation){
			s_inMitigation = true;
			s_inCritical = false;
			s_targetDistanceScale = OPT_mitigationDistanceScale;
			s_mobileVehReqBudget = OPT_constrainedVehicleRequestsPerFrame;
			s_mobileAsyncReqBudget = OPT_constrainedAsyncRequestsPerFrame;
		}
	}else{
		// No pressure — recover with recoveryDelayMs
		if(s_inMitigation || s_inCritical){
			s_recoveryTimerMs += dtMs;
			if(s_recoveryTimerMs < OPT_recoveryDelayMs)
				targetScale = s_targetDistanceScale; // hold current scale
		}
		if(s_recoveryTimerMs >= OPT_recoveryDelayMs || (!s_inMitigation && !s_inCritical)){
			s_inMitigation = false;
			s_inCritical = false;
			s_mitigationTimerMs = 0;
			s_recoveryTimerMs = 0;
			s_targetDistanceScale = 1.0f;
			s_mobileVehReqBudget = OPT_vehicleRequestsPerFrame;
			s_mobileAsyncReqBudget = OPT_asyncRequestsPerFrame;
		}
	}

	// Gradual scale change (analysis ch. 3: distanceScaleChangePerSecond)
	float dt = Min(CTimer::GetTimeStepInSeconds(), 0.1f);
	if(dt > 0.0f){
		float maxStep = OPT_distanceScaleChangePerSecond * dt;
		float diff = targetScale - s_mobileRamLodScale;
		if(diff > maxStep) diff = maxStep;
		else if(diff < -maxStep) diff = -maxStep;
		s_mobileRamLodScale += diff;
	}

	// Apply farPlaneMarginScale (analysis ch. 3)
	float marginScale = OPT_farPlaneMarginScale;
	CRenderer::ms_lodDistScale = Clamp(FrontEndMenuManager.m_PrefsLOD * s_mobileRamLodScale * marginScale, DRAWDIST_MIN, DRAWDIST_MAX);

	// Vehicle loaded-count targets (analysis ch. 4, 8).
	// The analysis defines vehicleUnloadDistance/ReloadDistance as streaming
	// distances (35/25 m) for the network vehicle system; in this codebase
	// the loaded-vehicle count is adjusted by pressure state instead.
	int32 loadedVehs = CStreaming::ms_numVehiclesLoaded;
	const int32 normalTarget = Min(25, (int32)MAXVEHICLESLOADED);
	if(s_inCritical)
		desiredNumVehiclesLoaded = Min(15, (int32)MAXVEHICLESLOADED);
	else if(s_inMitigation)
		desiredNumVehiclesLoaded = Min(18, (int32)MAXVEHICLESLOADED);
	else if(loadedVehs > normalTarget + 10)
		desiredNumVehiclesLoaded = normalTarget;
	else if(desiredNumVehiclesLoaded < normalTarget)
		desiredNumVehiclesLoaded = normalTarget;
}
} // namespace
#endif

void
CStreaming::Update(void)
{
	CStreamingInfo *si, *prev;
	bool requestedSubway = false;

#ifndef MASTER
	timeProcessingTXD = 0;
	timeProcessingDFF = 0;
#endif

#ifdef ANDROID
	UpdateMobileStreamingHeadroom();
#endif
	UpdateMemoryUsed();

	if(ms_channelError != -1){
		RetryLoadFile(ms_channelError);
		return;
	}

	if(CTimer::GetIsPaused())
		return;

#ifdef CUSTOM_MODELS
	// Drain CPU/TexDB background queues and live .tmb -> .btx upgrades every
	// active frame, even when no model is currently sitting in ms_startRequestedList.
	CCustomModels::PumpBackgroundResults();
#endif

	LoadBigBuildingsWhenNeeded();
#if defined(ANDROID) || defined(CUSTOM_MODELS)
	if(!ms_disableStreaming)
#else
	if(!ms_disableStreaming && TheCamera.GetPosition().z < 55.0f)
#endif
		AddModelsToRequestList(TheCamera.GetPosition(), 0);

	DeleteFarAwayRwObjects(TheCamera.GetPosition());

	if(!ms_disableStreaming &&
	   ms_numModelsRequested < 5 &&
	   !CRenderer::m_loadingPriority &&
	   CGame::currArea == AREA_MAIN_MAP &&
	   !CReplay::IsPlayingBack()){
		StreamVehiclesAndPeds();
		StreamZoneModels(FindPlayerCoors());
	}

	CSunShadowMap::RequestPendingCasters();
	LoadRequestedModels();

	if(CWorld::Players[0].m_pRemoteVehicle){
		CColStore::AddCollisionNeededAtPosn(FindPlayerCoors());
		CColStore::LoadCollision(CWorld::Players[0].m_pRemoteVehicle->GetPosition());
		CColStore::EnsureCollisionIsInMemory(CWorld::Players[0].m_pRemoteVehicle->GetPosition());
	}else{
		CColStore::LoadCollision(FindPlayerCoors());
		CColStore::EnsureCollisionIsInMemory(FindPlayerCoors());
	}

	// TODO: PrintRequestList
	//if (CPad::GetPad(1)->GetLeftShoulder2JustDown() && CPad::GetPad(1)->GetRightShoulder1() && CPad::GetPad(1)->GetRightShoulder2())
	//	PrintRequestList();

	for(si = ms_endRequestedList.m_prev; si != &ms_startRequestedList; si = prev){
		prev = si->m_prev;
		if((si->m_flags & (STREAMFLAGS_KEEP_IN_MEMORY|STREAMFLAGS_PRIORITY)) == 0){
			int32 id = si - ms_aInfoForModel;
#ifdef CUSTOM_MODELS
			// Do not cancel in-flight worker decodes at the end of the frame for
			// non-priority requests that missed the per-frame budget or are still
			// decoding on background threads; only clear the request list slot.
			if(si->m_loadState == STREAMSTATE_INQUEUE && CCustomModels::CanServe(id)){
				DecrementRef(id);
				si->RemoveFromList();
				si->m_loadState = STREAMSTATE_NOTLOADED;
				continue;
			}
#endif
			RemoveModel(id);
		}
	}
}

void
CStreaming::LoadCdDirectory(void)
{
	char dirname[132];
	int i;

#ifdef GTA_PC
	ms_imageOffsets[0] = 0;
	ms_imageOffsets[1] = -1;
	ms_imageOffsets[2] = -1;
	ms_imageOffsets[3] = -1;
	ms_imageOffsets[4] = -1;
	ms_imageOffsets[5] = -1;
	ms_imageSize = GetGTA3ImgSize();
	// The original used CFileMgr::GetCdFile on all IMG files to fill the array
#endif

	i = CdStreamGetNumImages();
	while(i-- >= 1){
		strcpy(dirname, CdStreamGetImageName(i));
		strncpy(strrchr(dirname, '.') + 1, "DIR", 3);
		LoadCdDirectory(dirname, i);
	}

#ifdef CUSTOM_MODELS
	// The IMG index is final now. Models installed from custom IDEs were
	// paired before creating their TXD slots; also cover native VC building
	// slots replaced by a DFF + same-name TXD from custom/img/. The winners
	// can come from different auto-mounted IMGs; never pick a stock TXD just
	// because its name collides. Leave unpaired IDE and VC multi-LOD alone.
	int paired = 0, rebound = 0;
	for(int model = 0; model < MODELINFOSIZE; model++){
		CBaseModelInfo *mi = CModelInfo::GetModelInfo(model);
		if(!mi) continue;
		if(mi->IsBuilding()){
			CSimpleModelInfo *simple = (CSimpleModelInfo*)mi;
			// Leave native VC multi-LOD damaged buildings alone unless custom-owned
			if(!CCustomWorld::OwnsModelSlot(model) &&
			   (simple->m_numAtomics != 1 || simple->m_firstDamaged != 0))
				continue;
		}
		CStreamingInfo &dff = ms_aInfoForModel[model];
		if(!dff.GetCdSize()) continue;
		int image = _GET_INDEX(dff.m_position);
		if(!CCustomModels::IsAutoMountedImage(image)) continue;
		int txd = CTxdStore::FindTxdSlot(mi->GetModelName());
		if(txd < 0) continue;
		CStreamingInfo &texture = ms_aInfoForModel[txd + STREAM_OFFSET_TXD];
		if(!texture.GetCdSize() ||
		   !CCustomModels::IsAutoMountedImage(_GET_INDEX(texture.m_position)))
			continue;
		paired++;
		int oldTxd = mi->GetTxdSlot();
		if(oldTxd != txd){
			if(mi->GetRwObject() || mi->GetNumRefs()) continue;
			mi->SetTexDictionary(mi->GetModelName());
			if(oldTxd >= 0 && CTxdStore::GetParentTxdSlot(txd) < 0 &&
			   (ms_aInfoForModel[oldTxd + STREAM_OFFSET_TXD].GetCdSize() > 0 ||
			    CTxdStore::GetSlot(oldTxd)->texDict != nil))
				CTxdStore::SetTxdParent(txd, oldTxd);
			rebound++;
		}
	}
	REVC_LOG_INFO("custom/img/: %d DFF/TXD same-name pairs confirmed, %d model TXD associations updated", paired, rebound);
#endif

	ms_lastImageRead = 0;
	ms_imageSize /= CDSTREAM_SECTOR_SIZE;
}

void
CStreaming::LoadCdDirectory(const char *dirname, int n)
{
	int fd, lastID;
	uint32 imgSelector;
	int modelId;
	CDirectory::DirectoryInfo direntry;
	char *dot;

	lastID = -1;
	fd = CFileMgr::OpenFile(dirname, "rb");
	if(fd <= 0){
		REVC_LOG_ERROR("Cannot read CD directory %s for IMG %d", dirname, n);
		return;
	}

	int entries = 0, registered = 0, duplicates = 0;
	imgSelector = (uint32)n<<24;
#ifdef CUSTOM_MODELS
	int unknownModels = 0, ignoredTypes = 0, fullTxds = 0;
	bool modelsOnly = CCustomModels::IsAutoMountedImage(n);
	// A large custom/data/maps/ IDE can register ~28k models. Scanning the
	// model-info array for each IMG DFF would be quadratic at boot. This
	// temporary metadata index is rebuilt per directory and freed afterward;
	// it does not retain models or change any resident-asset cache budget.
	customimg::ModelNameIndex modelNames(MAX_MODEL_NAME);
	modelNames.Reserve(MODELINFOSIZE);
	for(int id = 0; id < MODELINFOSIZE; id++) {
		CBaseModelInfo *mi = CModelInfo::GetModelInfo(id);
		if(mi) modelNames.Add(mi->GetModelName(), id);
	}
#endif
	assert(sizeof(direntry) == 32);
	while(CFileMgr::Read(fd, (char*)&direntry, sizeof(direntry))){
		entries++;
		bool bAddToStreaming = false;

#ifndef CUSTOM_MODELS
		if(direntry.size > (uint32)ms_streamingBufferSize)
			ms_streamingBufferSize = direntry.size;
#else
		if(!modelsOnly && direntry.size > (uint32)ms_streamingBufferSize)
			ms_streamingBufferSize = direntry.size;
#endif
		direntry.name[23] = '\0';
		dot = strchr(direntry.name, '.');
		if(dot == nil || dot-direntry.name > 20){
			debug("%s is too long\n", direntry.name);
			lastID = -1;
			continue;
		}
#ifdef CUSTOM_MODELS
		// The native streamer receives only DFF/TXD from user IMGs. COL/CLS
		// entries were indexed separately and converted to VC COLL by the
		// custom collision loader; never stream raw SA collision bytes here.
		if(modelsOnly && (dot-direntry.name > 19 || dot[4] != '\0' ||
		   (strncasecmp(dot+1, "DFF", 3) != 0 &&
		    strncasecmp(dot+1, "TXD", 3) != 0))){
			ignoredTypes++;
			lastID = -1;
			continue;
		}
#endif

		*dot = '\0';

		if(strncasecmp(dot+1, "DFF", 3) == 0){
#ifdef CUSTOM_MODELS
			modelId = modelNames.Find(direntry.name);
			// Preserve the game's case-insensitive behavior for rare non-ASCII
			// stock names, which the ASCII-only fast index cannot represent.
			if(modelId == -1 && !customimg::ModelNameIndex::IsASCII(direntry.name))
				CModelInfo::GetModelInfo(direntry.name, &modelId);
			if(modelId >= 0){
#else
			if(CModelInfo::GetModelInfo(direntry.name, &modelId)){
#endif
				bAddToStreaming = true;
			}else{
#ifdef CUSTOM_MODELS
				unknownModels++;
				// Auto-mounted IMGs can hold tens of thousands of DFFs without
				// IDEs, which are not script-loadable special models. Native
				// images must retain theirs; CDirectory grows when needed.
				if(!modelsOnly){
#endif
#ifdef FIX_BUGS
					ms_pExtraObjectsDir->AddItem(direntry, n);
#else
					ms_pExtraObjectsDir->AddItem(direntry);
#endif
#ifdef CUSTOM_MODELS
				}
#endif
				lastID = -1;
			}
		}else if(strncasecmp(dot+1, "TXD", 3) == 0){
#ifdef CUSTOM_MODELS
			// TxdDef::name[20] must hold the full stem, including NUL.
			if(dot-direntry.name > 19) {
				ignoredTypes++;
				lastID = -1;
				continue;
			}
#endif
			modelId = CTxdStore::FindTxdSlot(direntry.name);
#ifdef CUSTOM_MODELS
			if(modelId == -1 && !(modelsOnly ? CTxdStore::HasFreeCustomSlot() : CTxdStore::HasFreeSlot())) {
				fullTxds++;
				lastID = -1;
				continue;
			}
#endif
			if(modelId == -1)
				modelId = CTxdStore::AddTxdSlot(direntry.name);
			if(modelId == -1){
				// Slot pool full: same treatment as a full anim store.
				*dot = '.';
				lastID = -1;
				continue;
			}
			modelId += STREAM_OFFSET_TXD;
			bAddToStreaming = true;
		}else if(strncasecmp(dot+1, "COL", 3) == 0){
			modelId = CColStore::FindColSlot(direntry.name);
			if(modelId == -1)
				modelId = CColStore::AddColSlot(direntry.name);
			if(modelId == -1){
				*dot = '.';
				lastID = -1;
				continue;
			}
			modelId += STREAM_OFFSET_COL;
			bAddToStreaming = true;
		}else if(strncasecmp(dot+1, "IFP", 3) == 0){
			modelId = CAnimManager::RegisterAnimBlock(direntry.name);
			if(modelId == -1){
				// Anim block store full; without a block this IFP can
				// never be addressed, so leave it out of the stream
				// list instead of registering a bogus model index.
				*dot = '.';
				lastID = -1;
			}else{
				modelId += STREAM_OFFSET_ANIM;
				bAddToStreaming = true;
			}
		}else{
			*dot = '.';
			lastID = -1;
		}

		if(bAddToStreaming){
			if(ms_aInfoForModel[modelId].GetCdSize()){
				int previous = _GET_INDEX(ms_aInfoForModel[modelId].m_position);
				const char *image = previous < CdStreamGetNumImages() ?
					CdStreamGetImageName(previous) : nil;
				debug("%s.%s appears more than once in %s; keeping %s\n",
					direntry.name, dot+1, dirname, image ? image : "unknown IMG");
				duplicates++;
				lastID = -1;
			}else{
#ifdef CUSTOM_MODELS
				if(modelsOnly && direntry.size > (uint32)ms_streamingBufferSize)
					ms_streamingBufferSize = direntry.size;
#endif
				direntry.offset |= imgSelector;
				ms_aInfoForModel[modelId].SetCdPosnAndSize(direntry.offset, direntry.size);
				registered++;
				if(lastID != -1)
					ms_aInfoForModel[lastID].m_nextID = modelId;
				lastID = modelId;
			}
		}
	}

	CFileMgr::CloseFile(fd);
	REVC_LOG_INFO("CD directory %s (IMG %d): %d entries, %d registered, %d duplicates",
		dirname, n, entries, registered, duplicates);
#ifdef CUSTOM_MODELS
	if(modelsOnly && (unknownModels || ignoredTypes || fullTxds))
		REVC_LOG_INFO("IMG %d: %d DFF without IDE, %d non-DFF/TXD entries bypassed by native streaming, %d TXDs over slot limit",
			n, unknownModels, ignoredTypes, fullTxds);
	if(!modelsOnly && unknownModels)
		REVC_LOG_INFO("IMG %d: %d DFF without IDE encountered; extra directory now holds %d unique models",
			n, unknownModels, ms_pExtraObjectsDir->numEntries);
	if(!modelsOnly && fullTxds)
		REVC_LOG_ERROR("IMG %d: %d native TXDs could not be registered: TXD slots exhausted", n, fullTxds);
#endif
}

static char*
GetObjectName(int streamId)
{
	static char objname[96];
	if(streamId < STREAM_OFFSET_TXD){
		CBaseModelInfo *mi = CModelInfo::GetModelInfo(streamId);
		snprintf(objname, sizeof(objname), "%s.dff", (mi && mi->GetModelName()) ? mi->GetModelName() : "unknown");
	}else if(streamId >= STREAM_OFFSET_TXD && streamId < STREAM_OFFSET_COL){
		const char *tn = CTxdStore::GetTxdName(streamId-STREAM_OFFSET_TXD);
		snprintf(objname, sizeof(objname), "%s.txd", tn ? tn : "unknown");
	}else if(streamId >= STREAM_OFFSET_COL && streamId < STREAM_OFFSET_ANIM){
		const char *cn = CColStore::GetColName(streamId-STREAM_OFFSET_COL);
		snprintf(objname, sizeof(objname), "%s.col", cn ? cn : "unknown");
	}else{
		assert(streamId < NUMSTREAMINFO);
		CAnimBlock *ab = &CAnimManager::GetAnimBlocks()[streamId-STREAM_OFFSET_ANIM];
		snprintf(objname, sizeof(objname), "%s.ifp", ab ? ab->Name : "unknown");
	}
	return objname;
}

#ifdef USE_CUSTOM_ALLOCATOR
RpAtomic*
RegisterAtomicMemPtrsCB(RpAtomic *atomic, void *data)
{
	// empty because we expect models to be pre-instanced
	return atomic;
}
#endif

bool
CStreaming::ConvertBufferToObject(int8 *buf, int32 streamId)
{
	RwMemory mem;
	RwStream *stream;
	int cdsize;
	uint32 startTime, endTime, timeDiff;
	CBaseModelInfo *mi;
	bool success;

	startTime = CTimer::GetCurrentTimeInCycles() / CTimer::GetCyclesPerMillisecond();

#ifdef CUSTOM_MODELS
	// The file comes from the game's custom folder, so the bytes that were
	// read from the image are not used at all: the file is decompressed and
	// converted in memory instead. Everything around the load is the same, so
	// the model ends up in exactly the state a file from the image would.
	if(CCustomModels::CanServe(streamId)){
		LoadCustomFile(streamId);
		endTime = CTimer::GetCurrentTimeInCycles() / CTimer::GetCyclesPerMillisecond();
		timeDiff = endTime - startTime;
		if(timeDiff > 5)
			debug("%s (custom) took %d ms\n", GetObjectName(streamId), timeDiff);
		return ms_aInfoForModel[streamId].m_loadState == STREAMSTATE_LOADED;
	}
#endif

	cdsize = ms_aInfoForModel[streamId].GetCdSize();
	mem.start = (uint8*)buf;
	mem.length = cdsize * CDSTREAM_SECTOR_SIZE;
	stream = RwStreamOpen(rwSTREAMMEMORY, rwSTREAMREAD, &mem);

	if(streamId < STREAM_OFFSET_TXD){
		// Model
		mi = CModelInfo::GetModelInfo(streamId);

		// Txd (including any streamable txdp parent chain) and anim have to be loaded
		int animId = mi->GetAnimFileIndex();
		int32 txdSlot = mi->GetTxdSlot();
		if(txdSlot < 0 || txdSlot >= TXDSTORESIZE){
			RemoveModel(streamId);
			RwStreamClose(stream, &mem);
			return false;
		}
		TxdDef *ownTxdDef = CTxdStore::GetSlot(txdSlot);
		bool txdReady =
#ifdef FIX_BUGS
			HasTxdLoaded(txdSlot);
#else
			(ownTxdDef && ownTxdDef->texDict != nil);
#endif
		if(txdReady){
			for(int p = CTxdStore::GetParentTxdSlot(txdSlot), depth = 0;
			    p >= 0 && depth < 8; p = CTxdStore::GetParentTxdSlot(p), depth++){
				bool streamable = ms_aInfoForModel[p + STREAM_OFFSET_TXD].GetCdSize() > 0
#ifdef CUSTOM_MODELS
					|| CCustomModels::CanServe(p + STREAM_OFFSET_TXD)
#endif
					;
				TxdDef *parentDef = CTxdStore::GetSlot(p);
				if(streamable && parentDef && parentDef->texDict == nil && !HasTxdLoaded(p)){
					RequestTxd(p, ms_aInfoForModel[streamId].m_flags & STREAMFLAGS_PRIORITY);
					txdReady = false;
				}
			}
		}
		if(!txdReady ||
		   animId != -1 && !CAnimManager::GetAnimBlocks()[animId].IsLoaded){
			RemoveModel(streamId);
			ReRequestModel(streamId);
			RwStreamClose(stream, &mem);
			return false;
		}

		// Set Txd and anims to use
		CTxdStore::AddRef(mi->GetTxdSlot());
		if(animId != -1)
			CAnimManager::AddAnimBlockRef(animId);

		PUSH_MEMID(MEMID_STREAM_MODELS);
		CTxdStore::SetCurrentTxd(mi->GetTxdSlot());
		// The IDE determines the model info type. Never treat an arbitrary DFF
		// as a ped or vehicle merely because of its filename/root-node name.
		switch(GetModelLoadKind(mi->GetModelType())){
		case MODELLOAD_ATOMIC:
			success = CFileLoader::LoadAtomicFile(stream, streamId);
			break;
		case MODELLOAD_VEHICLE:
			// Vehicles must be read in two stages.
			mi->AddRef();
			success = CFileLoader::StartLoadClumpFile(stream, streamId);
			if(success)
				ms_aInfoForModel[streamId].m_loadState = STREAMSTATE_STARTED;
			else
				mi->RemoveRef();
			break;
		case MODELLOAD_PED:
		case MODELLOAD_CLUMP:
			success = CFileLoader::LoadClumpFile(stream, streamId);
#ifdef USE_CUSTOM_ALLOCATOR
			if(success)
				RpClumpForAllAtomics((RpClump*)mi->GetRwObject(), RegisterAtomicMemPtrsCB, nil);
#endif
			break;
		default:
			REVC_LOG_WARNING("Streaming: unsupported model info type %d for %s (id %d)",
				mi->GetModelType(), mi->GetModelName(), streamId);
			success = false;
			break;
		}
		POP_MEMID();
		UpdateMemoryUsed();

		// Txd and anims no longer needed unless we only read part of the file
		if(ms_aInfoForModel[streamId].m_loadState != STREAMSTATE_STARTED){
			CTxdStore::RemoveRefWithoutDelete(mi->GetTxdSlot());
			if(animId != -1)
				CAnimManager::RemoveAnimBlockRefWithoutDelete(animId);
		}

		if(!success){
			CBaseModelInfo *failedInfo = CModelInfo::GetModelInfo(streamId);
			debug("Failed to load %s\n", failedInfo ? failedInfo->GetModelName() : "unknown");
			RemoveModel(streamId);
			ReRequestModel(streamId);
			RwStreamClose(stream, &mem);
			return false;
		}
	}else if(streamId >= STREAM_OFFSET_TXD && streamId < STREAM_OFFSET_COL){
		// Txd
		if((ms_aInfoForModel[streamId].m_flags & STREAMFLAGS_KEEP_IN_MEMORY) == 0 &&
		   !IsTxdUsedByRequestedModels(streamId - STREAM_OFFSET_TXD)){
			RemoveModel(streamId);
			RwStreamClose(stream, &mem);
			return false;
		}

		PUSH_MEMID(MEMID_STREAM_TEXUTRES);
		if(ms_bLoadingBigModel || cdsize > 200){
			success = CTxdStore::StartLoadTxd(streamId - STREAM_OFFSET_TXD, stream);
			if(success)
				ms_aInfoForModel[streamId].m_loadState = STREAMSTATE_STARTED;
		}else
		        success = CTxdStore::LoadTxd(streamId - STREAM_OFFSET_TXD, stream);
		POP_MEMID();
		UpdateMemoryUsed();

		if(!success){
			uint32 pos = ms_aInfoForModel[streamId].m_position;
			int imageIndex = _GET_INDEX(pos);
			const char *image = imageIndex < CdStreamGetNumImages() ?
				CdStreamGetImageName(imageIndex) : nil;
			const uint8 *header = (const uint8*)buf;
			REVC_LOG_ERROR("Failed to load %s.txd from %s (sector=%u, sectors=%d, header=%02X %02X %02X %02X)",
				CTxdStore::GetTxdName(streamId - STREAM_OFFSET_TXD),
				image ? image : "unknown IMG", _GET_OFFSET(pos), cdsize,
				(unsigned)header[0], (unsigned)header[1], (unsigned)header[2], (unsigned)header[3]);
			RemoveModel(streamId);
			ReRequestModel(streamId);
			RwStreamClose(stream, &mem);
			return false;
		}
	}else if(streamId >= STREAM_OFFSET_COL && streamId < STREAM_OFFSET_ANIM){
		PUSH_MEMID(MEMID_STREAM_COLLISION);
		bool success = CColStore::LoadCol(streamId-STREAM_OFFSET_COL, mem.start, mem.length);
		POP_MEMID();
		if(!success){
			debug("Failed to load %s.col\n", CColStore::GetColName(streamId - STREAM_OFFSET_COL));
			RemoveModel(streamId);
			ReRequestModel(streamId);
			RwStreamClose(stream, &mem);
			return false;
		}
	}else if(streamId >= STREAM_OFFSET_ANIM){
		assert(streamId < NUMSTREAMINFO);
		if((ms_aInfoForModel[streamId].m_flags & STREAMFLAGS_KEEP_IN_MEMORY) == 0 &&
		   !AreAnimsUsedByRequestedModels(streamId - STREAM_OFFSET_ANIM)){
			RemoveModel(streamId);
			RwStreamClose(stream, &mem);
			return false;
		}
		PUSH_MEMID(MEMID_STREAM_ANIMATION);
		CAnimManager::LoadAnimFile(stream, true);
		CAnimManager::CreateAnimAssocGroups();
		POP_MEMID();
	}

	RwStreamClose(stream, &mem);
#ifdef CUSTOM_MODELS
	if(streamId >= STREAM_OFFSET_ANIM)
		CUSTOM_LOG("stream animation %d: stream closed\n", streamId - STREAM_OFFSET_ANIM);
#endif

	if(streamId < STREAM_OFFSET_TXD){
		// Model
		// Vehicles and Peds not in loaded list
		if (mi->GetModelType() != MITYPE_VEHICLE && mi->GetModelType() != MITYPE_PED) {
			CSimpleModelInfo *smi = (CSimpleModelInfo*)mi;

			// Set fading for some objects
			if(mi->IsSimple() && !smi->m_isBigBuilding){
				if(ms_aInfoForModel[streamId].m_flags & STREAMFLAGS_NOFADE)
					smi->m_alpha = 255;
				else
					smi->m_alpha = 0;
			}

			if(CanRemoveModel(streamId))
				ms_aInfoForModel[streamId].AddToList(&ms_startLoadedList);
		}
	}else if(streamId >= STREAM_OFFSET_TXD && streamId < STREAM_OFFSET_COL ||
	         streamId >= STREAM_OFFSET_ANIM){
		assert(streamId < NUMSTREAMINFO);
		// Txd and anims
		if(CanRemoveModel(streamId))
			ms_aInfoForModel[streamId].AddToList(&ms_startLoadedList);
#ifdef CUSTOM_MODELS
		if(streamId >= STREAM_OFFSET_ANIM)
			CUSTOM_LOG("stream animation %d: loaded-list update complete\n", streamId - STREAM_OFFSET_ANIM);
#endif
	}

	// Mark objects as loaded
	if(ms_aInfoForModel[streamId].m_loadState != STREAMSTATE_STARTED){
		ms_aInfoForModel[streamId].m_loadState = STREAMSTATE_LOADED;
#ifndef USE_CUSTOM_ALLOCATOR
		ms_memoryUsed += ms_aInfoForModel[streamId].GetCdSize() * CDSTREAM_SECTOR_SIZE;
#endif
	}
#ifdef CUSTOM_MODELS
	if(streamId >= STREAM_OFFSET_ANIM)
		CUSTOM_LOG("stream animation %d: load state committed\n", streamId - STREAM_OFFSET_ANIM);
#endif

	endTime = CTimer::GetCurrentTimeInCycles() / CTimer::GetCyclesPerMillisecond();
	timeDiff = endTime - startTime;
	if(timeDiff > 5)
		debug("%s took %d ms\n", GetObjectName(streamId), timeDiff);
#ifdef CUSTOM_MODELS
	if(streamId >= STREAM_OFFSET_ANIM)
		CUSTOM_LOG("stream animation %d: load routine returning\n", streamId - STREAM_OFFSET_ANIM);
#endif

	return true;
}

bool
CStreaming::FinishLoadingLargeFile(int8 *buf, int32 streamId)
{
	RwMemory mem;
	RwStream *stream;
	uint32 startTime, endTime, timeDiff;
	CBaseModelInfo *mi;
	bool success;

	startTime = CTimer::GetCurrentTimeInCycles() / CTimer::GetCyclesPerMillisecond();

	if(ms_aInfoForModel[streamId].m_loadState != STREAMSTATE_STARTED){
		if(streamId < STREAM_OFFSET_TXD){
			CBaseModelInfo *aborted = CModelInfo::GetModelInfo(streamId);
			if(aborted)
				aborted->RemoveRef();
		}
		return false;
	}

	mem.start = (uint8*)buf;
	mem.length = ms_aInfoForModel[streamId].GetCdSize() * CDSTREAM_SECTOR_SIZE;
	stream = RwStreamOpen(rwSTREAMMEMORY, rwSTREAMREAD, &mem);

	if(streamId < STREAM_OFFSET_TXD){
		// Model
		mi = CModelInfo::GetModelInfo(streamId);
		PUSH_MEMID(MEMID_STREAM_MODELS);
		CTxdStore::SetCurrentTxd(mi->GetTxdSlot());
		success = CFileLoader::FinishLoadClumpFile(stream, streamId);
		if(success){
#ifdef USE_CUSTOM_ALLOCATOR
			RpClumpForAllAtomics((RpClump*)mi->GetRwObject(), RegisterAtomicMemPtrsCB, nil);
#endif
			success = AddToLoadedVehiclesList(streamId);
		}
		POP_MEMID();
		mi->RemoveRef();
		CTxdStore::RemoveRefWithoutDelete(mi->GetTxdSlot());
		if(mi->GetAnimFileIndex() != -1)
			CAnimManager::RemoveAnimBlockRefWithoutDelete(mi->GetAnimFileIndex());
	}else if(streamId >= STREAM_OFFSET_TXD && streamId < STREAM_OFFSET_COL){
		// Txd
		CTxdStore::AddRef(streamId - STREAM_OFFSET_TXD);
		PUSH_MEMID(MEMID_STREAM_TEXUTRES);
		success = CTxdStore::FinishLoadTxd(streamId - STREAM_OFFSET_TXD, stream);
		POP_MEMID();
		CTxdStore::RemoveRefWithoutDelete(streamId - STREAM_OFFSET_TXD);
	}else{
		assert(0 && "invalid streamId");
	}

	RwStreamClose(stream, &mem);

	ms_aInfoForModel[streamId].m_loadState = STREAMSTATE_LOADED;
#ifndef USE_CUSTOM_ALLOCATOR
	ms_memoryUsed += ms_aInfoForModel[streamId].GetCdSize() * CDSTREAM_SECTOR_SIZE;
#endif

	if(!success){
		RemoveModel(streamId);
		ReRequestModel(streamId);
		UpdateMemoryUsed();
		return false;
	}

	UpdateMemoryUsed();

	endTime = CTimer::GetCurrentTimeInCycles() / CTimer::GetCyclesPerMillisecond();
	timeDiff = endTime - startTime;
	if(timeDiff > 5)
		debug("%s took %d ms\n", GetObjectName(streamId), timeDiff);

	return true;
}

void
CStreaming::RequestAnim(int32 animId, int32 flags)
{
#ifdef CUSTOM_MODELS
	// Prefer custom .ani/.ifp banks from mounted BPC archives or custom/anim/
	// over stock VC GTA3.IMG ANPK files even when GTA3.IMG shares the same
	// block name (e.g. colt45, shotgun, uzi, rifle, flame, baseball, knife,
	// chainsaw). That gives SA skeletons matching SA/BR animations instead of
	// legacy Vice City skeletons/clip sets, falling back to GTA3.IMG only when
	// no custom bank exists.
	if (animId >= 0 &&
	    animId < (int32)CAnimManager::GetNumAnimBlocks() &&
	    !CAnimManager::GetAnimBlocks()[animId].IsLoaded &&
	    CAnimManager::TryLoadAnimBlockFromCustom(animId)) {
		CStreamingInfo &si = ms_aInfoForModel[animId + STREAM_OFFSET_ANIM];
		if(si.m_loadState == STREAMSTATE_INQUEUE)
			si.RemoveFromList();
		si.m_loadState = STREAMSTATE_LOADED;
		si.m_flags |= (uint8)(flags | STREAMFLAGS_KEEP_IN_MEMORY);
		return;
	}
#endif
	RequestModel(animId + STREAM_OFFSET_ANIM, flags);
}

bool
CStreaming::EnsureAnimGroupLoaded(AssocGroupId groupId, bool blockUntilLoaded)
{
	if(groupId < 0 || (uint32)groupId >= CAnimManager::GetNumAssocGroupDefs())
		return false;
	const AnimAssocDefinition &def = CAnimManager::GetAssocGroupDefs()[groupId];
	CAnimBlock *block = CAnimManager::GetAnimationBlock(def.BlockName);
	if(block == nil)
		return false;
	if(!block->IsLoaded){
		int32 blockIdx = CAnimManager::GetAnimationBlockIndex(block);
		if(blockIdx < 0 || blockIdx >= (int32)CAnimManager::GetNumAnimBlocks())
			return false;
		RequestAnim(blockIdx, STREAMFLAGS_KEEP_IN_MEMORY | STREAMFLAGS_PRIORITY);
		if(!block->IsLoaded && blockUntilLoaded &&
		   IsObjectInCdImage(blockIdx + STREAM_OFFSET_ANIM)){
			LoadAllRequestedModels(true);
		}
	}
	if(!block->IsLoaded)
		return false;
	CAnimBlendAssocGroup *groups = CAnimManager::GetAssocGroups();
	if(groups == nil)
		return false;
	if(groups[groupId].m_Anims == nil)
		CAnimManager::CreateAnimAssocGroups();
	return groups[groupId].m_Anims != nil;
}

void
CStreaming::RequestModel(int32 id, int32 flags)
{
	CSimpleModelInfo *mi;

	// A request may name a model nobody registered: the native VC IDEs are no
	// longer read, so built-in ids such as MI_POLICE have no model info while
	// the engine still starts traffic and wanted-level preloads. Queueing such
	// an id would dereference nil below (mi->GetTxdSlot).
	if(id < 0 || id >= NUMSTREAMINFO)
		return;
	if(id < STREAM_OFFSET_TXD && CModelInfo::GetModelInfo(id) == nil)
		return;

	if(ms_aInfoForModel[id].m_loadState == STREAMSTATE_INQUEUE){
		// updgrade to priority
		if(flags & STREAMFLAGS_PRIORITY && !ms_aInfoForModel[id].IsPriority()){
			ms_numPriorityRequests++;
			ms_aInfoForModel[id].m_flags |= STREAMFLAGS_PRIORITY;
		}
	}else if(ms_aInfoForModel[id].m_loadState != STREAMSTATE_NOTLOADED){
		flags &= ~STREAMFLAGS_PRIORITY;
	}
	ms_aInfoForModel[id].m_flags |= flags;

	if(ms_aInfoForModel[id].m_loadState == STREAMSTATE_LOADED){
		// Already loaded, only check changed flags

		if(ms_aInfoForModel[id].m_flags & STREAMFLAGS_NOFADE && id < STREAM_OFFSET_TXD){
			mi = (CSimpleModelInfo*)CModelInfo::GetModelInfo(id);
			if(mi->IsSimple())
				mi->m_alpha = 255;
		}

		// reinsert into list
		if(ms_aInfoForModel[id].m_next){
			ms_aInfoForModel[id].RemoveFromList();
			if(CanRemoveModel(id))
				ms_aInfoForModel[id].AddToList(&ms_startLoadedList);
		}
	}else if(ms_aInfoForModel[id].m_loadState == STREAMSTATE_NOTLOADED ||
	         ms_aInfoForModel[id].m_loadState == STREAMSTATE_LOADED){	// how can this be true again?

		if(ms_aInfoForModel[id].m_loadState == STREAMSTATE_NOTLOADED){
			if(id < STREAM_OFFSET_TXD){
				mi = (CSimpleModelInfo*)CModelInfo::GetModelInfo(id);
				RequestTxd(mi->GetTxdSlot(), flags);
				for(int p = CTxdStore::GetParentTxdSlot(mi->GetTxdSlot()), depth = 0;
				    p >= 0 && depth < 8; p = CTxdStore::GetParentTxdSlot(p), depth++){
					bool streamable = ms_aInfoForModel[p + STREAM_OFFSET_TXD].GetCdSize() > 0
#ifdef CUSTOM_MODELS
						|| CCustomModels::CanServe(p + STREAM_OFFSET_TXD)
#endif
						;
					if(streamable)
						RequestTxd(p, flags & STREAMFLAGS_PRIORITY);
				}
				int anim = mi->GetAnimFileIndex();
				if(anim != -1)
					RequestAnim(anim, STREAMFLAGS_DEPENDENCY);
			}
			ms_aInfoForModel[id].AddToList(&ms_startRequestedList);
			ms_numModelsRequested++;
			if(flags & STREAMFLAGS_PRIORITY)
				ms_numPriorityRequests++;
		}

		ms_aInfoForModel[id].m_loadState = STREAMSTATE_INQUEUE;
		ms_aInfoForModel[id].m_flags = flags;
	}
#ifdef CUSTOM_MODELS
	if(ms_aInfoForModel[id].m_loadState == STREAMSTATE_INQUEUE)
		CCustomModels::PrefetchStream(id, ms_aInfoForModel[id].IsPriority());
#endif
}

#define BIGBUILDINGFLAGS STREAMFLAGS_DONT_REMOVE

void
CStreaming::RequestBigBuildings(eLevelName level)
{
	int i, n;
	CBuilding *b;

	n = CPools::GetBuildingPool()->GetSize()-1;
	for(i = n; i >= 0; i--){
		b = CPools::GetBuildingPool()->GetSlot(i);
		if(b && b->bIsBIGBuilding
#ifdef NO_ISLAND_LOADING
		   && (((FrontEndMenuManager.m_PrefsIslandLoading != CMenuManager::ISLAND_LOADING_LOW) && (b != pIslandLODmainlandEntity) &&
		        (b != pIslandLODbeachEntity)) ||
		       (b->m_level == level))
#else
		   && b->m_level == level
#endif
			)
			if(!b->bStreamBIGBuilding)
				RequestModel(b->GetModelIndex(), BIGBUILDINGFLAGS);
	}
	RequestIslands(level);
}

void
CStreaming::RequestBigBuildings(eLevelName level, const CVector &pos)
{
	int i, n;
	CBuilding *b;

	n = CPools::GetBuildingPool()->GetSize()-1;
	for(i = n; i >= 0; i--){
		b = CPools::GetBuildingPool()->GetSlot(i);
		if(b && b->bIsBIGBuilding
#ifdef NO_ISLAND_LOADING
		    && (((FrontEndMenuManager.m_PrefsIslandLoading != CMenuManager::ISLAND_LOADING_LOW) && (b != pIslandLODmainlandEntity) && (b != pIslandLODbeachEntity)
				) || (b->m_level == level))
#else
		   && b->m_level == level
#endif
		)
			if(b->bStreamBIGBuilding){
#ifdef CUSTOM_MODELS
				if(CCustomWorld::OwnsModelSlot(b->GetModelIndex()) &&
				   (b->GetPosition() - pos).MagnitudeSqr() > sq(420.0f))
					continue;
#endif
				if(CRenderer::ShouldModelBeStreamed(b, pos))
					RequestModel(b->GetModelIndex(), 0);
			}else
				RequestModel(b->GetModelIndex(), BIGBUILDINGFLAGS);
	}
	RequestIslands(level);
}

void
CStreaming::InstanceBigBuildings(eLevelName level, const CVector &pos)
{
	int i, n;
	CBuilding *b;

	n = CPools::GetBuildingPool()->GetSize()-1;
	for(i = n; i >= 0; i--){
		b = CPools::GetBuildingPool()->GetSlot(i);
		if(b && b->bIsBIGBuilding && b->m_level == level &&
		   b->bStreamBIGBuilding && b->m_rwObject == nil)
			if(CRenderer::ShouldModelBeStreamed(b, pos))
				b->CreateRwObject();
	}
}

void
CStreaming::InstanceLoadedModelsInSectorList(CPtrList &list)
{
	CPtrNode *node;
	CEntity *e;
	for(node = list.first; node; node = node->next) {
		e = (CEntity *)node->item;
		if(IsAreaVisible(e->m_area) && e->m_rwObject == nil)
			e->CreateRwObject();
	}
}

void
CStreaming::InstanceLoadedModels(const CVector &pos)
{
	int minX = CWorld::GetSectorIndexX(pos.x - 80.0f);

	int minY = CWorld::GetSectorIndexY(pos.y - 80.0f);

	int maxX = CWorld::GetSectorIndexX(pos.x + 80.0f);

	int maxY = CWorld::GetSectorIndexY(pos.y + 80.0f);

	int x, y;
	for(y = minY; y <= maxY; y++){
		for(x = minX; x <= maxX; x++){
			CSector *sector = CWorld::GetSector(x, y);
			InstanceLoadedModelsInSectorList(sector->m_lists[ENTITYLIST_BUILDINGS]);
			InstanceLoadedModelsInSectorList(sector->m_lists[ENTITYLIST_BUILDINGS_OVERLAP]);
			InstanceLoadedModelsInSectorList(sector->m_lists[ENTITYLIST_OBJECTS]);
			InstanceLoadedModelsInSectorList(sector->m_lists[ENTITYLIST_DUMMIES]);
		}
	}
}

void
CStreaming::RequestIslands(eLevelName level)
{
	ISLAND_LOADING_ISNT(HIGH)
	switch(level){
	case LEVEL_MAINLAND:
		if(islandLODbeach != -1)
			RequestModel(islandLODbeach, BIGBUILDINGFLAGS);
		break;
	case LEVEL_BEACH:
		if(islandLODmainland != -1)
			RequestModel(islandLODmainland, BIGBUILDINGFLAGS);
		break;
	default: break;
	}
}

static char *IGnames[] = {
	"player",
	"player2",
	"player3",
	"player4",
	"player5",
	"player6",
	"player7",
	"player8",
	"player9",
	"play10",
	"play11",
	"igken",
	"igcandy",
	"igsonny",
	"igbuddy",
	"igjezz",
	"ighlary",
	"igphil",
	"igmerc",
	"igdick",
	"igdiaz",
	""
};

static char *CSnames[] = {
	"csplay",
	"csplay2",
	"csplay3",
	"csplay4",
	"csplay5",
	"csplay6",
	"csplay7",
	"csplay8",
	"csplay9",
	"csplay10",
	"csplay11",
	"csken",
	"cscandy",
	"cssonny",
	"csbuddy",
	"csjezz",
	"cshlary",
	"csphil",
	"csmerc",
	"csdick",
	"csdiaz",
	""
};

// SA CStreaming::RequestVehicleUpgrade (0x408C70).
void
CStreaming::RequestVehicleUpgrade(int32 modelId, int32 streamingFlags)
{
	RequestModel(modelId, streamingFlags);
	int16 other = CVehicleModelInfo::ms_linkedUpgrades.FindOtherUpgrade((int16)modelId);
	if(other != -1)
		RequestModel(other, streamingFlags);
}

// SA CStreaming::HasVehicleUpgradeLoaded (0x407820).
bool
CStreaming::HasVehicleUpgradeLoaded(int32 modelId)
{
	if(!HasModelLoaded(modelId))
		return false;
	int16 other = CVehicleModelInfo::ms_linkedUpgrades.FindOtherUpgrade((int16)modelId);
	return other == -1 || HasModelLoaded(other);
}

void
CStreaming::RequestSpecialModel(int32 modelId, const char *modelName, int32 flags)
{
	CBaseModelInfo *mi;
	int txdId;
	char oldName[48];
	uint32 pos, size;
	int i, n;

	mi = modelId >= 0 && modelId < MODELINFOSIZE ? CModelInfo::GetModelInfo(modelId) : nil;
	if(mi == nil || modelName == nil || modelName[0] == '\0'){
		CUSTOM_LOG("special model: invalid model id=%d or empty name; request ignored\n", modelId);
		return;
	}
	if(strncasecmp("CSPlay", modelName, 6) == 0){
		CBaseModelInfo *player = CModelInfo::GetModelInfo(MI_PLAYER);
		const char *curname = player ? player->GetModelName() : "";
		for(int i = 0; CSnames[i][0]; i++){
			if(strcasecmp(curname, IGnames[i]) == 0){
				modelName = CSnames[i];
				break;
			}
		}
	}
	// Reject nonterminated/corrupt names before comparing them or copying
	// into CBaseModelInfo::m_name. SCM keys are fixed-width, not C strings.
	size_t nameLen = 0;
	while(nameLen < MAX_MODEL_NAME && modelName[nameLen]) nameLen++;
	if(nameLen == MAX_MODEL_NAME){
		CUSTOM_LOG("special model id=%d: name exceeds %d bytes; request ignored\n",
			modelId, MAX_MODEL_NAME-1);
		return;
	}
	if(!CGeneral::faststrcmp(mi->GetModelName(), modelName)){
		// Already have the correct name, just request it
		RequestModel(modelId, flags);
		return;
	}

	// Ordinary IDE DFFs are not kept in ms_pExtraObjectsDir; user IMGs also
	// omit their orphan DFFs from that directory. Both are valid script
	// special models, so consult the pre-indexed DIR metadata before changing
	// the slot name, unloading its old model or deleting referencing peds.
	bool found = false;
#ifdef CUSTOM_MODELS
	found = CCustomModels::FindModelDffInImage(modelName, pos, size);
#endif
	if(!found) found = ms_pExtraObjectsDir->FindItem(modelName, pos, size);
	if(found && (size == 0 || _GET_INDEX(pos) >= CdStreamGetNumImages())){
		CUSTOM_LOG("special model id=%d name=%s: invalid IMG record index=%u, sectors=%u; keeping old model\n",
			modelId, modelName, (unsigned)_GET_INDEX(pos), (unsigned)size);
		return;
	}
	if(!found){
		CUSTOM_LOG("special model id=%d name=%s (old=%s): no DFF in mounted IMG; keeping old model\n",
			modelId, modelName, mi->GetModelName());
		return;
	}
	CUSTOM_LOG("special model id=%d name=%s (old=%s): source=mounted IMG %s\n",
		modelId, modelName, mi->GetModelName(), CdStreamGetImageName(_GET_INDEX(pos)));

	if(mi->GetNumRefs() > 0){
		n = CPools::GetPedPool()->GetSize()-1;
		for(i = n; i >= 0 && mi->GetNumRefs() > 0; i--){
			CPed *ped = CPools::GetPedPool()->GetSlot(i);
			if(ped && ped->GetModelIndex() == modelId &&
			   !ped->IsPlayer() && ped->CanBeDeletedEvenInVehicle())
				CTheScripts::RemoveThisPed(ped);
		}
		n = CPools::GetObjectPool()->GetSize()-1;
		for(i = n; i >= 0 && mi->GetNumRefs() > 0; i--){
			CObject *obj = CPools::GetObjectPool()->GetSlot(i);
			if(obj && obj->GetModelIndex() == modelId && obj->CanBeDeleted()){
				CWorld::Remove(obj);
				CWorld::RemoveReferencesToDeletedObject(obj);
				delete obj;
			}
		}
	}

	strcpy(oldName, mi->GetModelName());
	mi->SetModelName(modelName);

	// What exactly is going on here?
	if(CModelInfo::GetModelInfo(oldName, nil)){
		txdId = CTxdStore::FindTxdSlot(oldName);
		if(txdId != -1 && CTxdStore::GetSlot(txdId)->texDict){
			CTxdStore::AddRef(txdId);
			RemoveModel(modelId);
			CTxdStore::RemoveRefWithoutDelete(txdId);
		}else
			RemoveModel(modelId);
	}else
		RemoveModel(modelId);

	mi->ClearTexDictionary();
	if(CTxdStore::FindTxdSlot(modelName) == -1)
		mi->SetTexDictionary("generic");
	else
		mi->SetTexDictionary(modelName);
	ms_aInfoForModel[modelId].SetCdPosnAndSize(pos, size);
	RequestModel(modelId, flags);
}

void
CStreaming::RequestSpecialChar(int32 charId, const char *modelName, int32 flags)
{
	RequestSpecialModel(charId + MI_SPECIAL01, modelName, flags);
}

bool
CStreaming::HasSpecialCharLoaded(int32 id)
{
	return HasModelLoaded(id + MI_SPECIAL01);
}

void
CStreaming::SetMissionDoesntRequireSpecialChar(int32 id)
{
	return SetMissionDoesntRequireModel(id + MI_SPECIAL01);
}

void
CStreaming::DecrementRef(int32 id)
{
	ms_numModelsRequested--;
	if(ms_aInfoForModel[id].IsPriority()){
		ms_aInfoForModel[id].m_flags &= ~STREAMFLAGS_PRIORITY;
		ms_numPriorityRequests--;
	}
}

void
CStreaming::RemoveModel(int32 id)
{
	int i;

	// An active animation association owns a block reference. Do not let an
	// explicit removal or memory-pressure path invalidate its hierarchy.
	if(id >= STREAM_OFFSET_ANIM && id < NUMSTREAMINFO &&
	   CAnimManager::GetNumRefsToAnimBlock(id - STREAM_OFFSET_ANIM) > 0){
		debug("Keeping animation block %d loaded while associations reference it\n", id - STREAM_OFFSET_ANIM);
		return;
	}

	if(ms_aInfoForModel[id].m_loadState == STREAMSTATE_NOTLOADED)
		return;

#ifdef CUSTOM_MODELS
	CCustomModels::CancelStreamPrefetch(id);
#endif
	if(ms_aInfoForModel[id].m_loadState == STREAMSTATE_LOADED){
		if(id < STREAM_OFFSET_TXD){
			CBaseModelInfo *loadedInfo = CModelInfo::GetModelInfo(id);
			if(loadedInfo)
				loadedInfo->DeleteRwObject();
		}
		else if(id >= STREAM_OFFSET_TXD && id < STREAM_OFFSET_COL){
#ifdef CUSTOM_MODELS
			// Custom TXDs are already GPU-ready. Keep a bounded number of
			// evicted dictionaries instead of decoding and uploading them again.
			if(!CCustomModels::RetainTxdOnUnload(id - STREAM_OFFSET_TXD))
#endif
				CTxdStore::RemoveTxd(id - STREAM_OFFSET_TXD);
		}else if(id >= STREAM_OFFSET_COL && id < STREAM_OFFSET_ANIM)
			CColStore::RemoveCol(id - STREAM_OFFSET_COL);
		else if(id >= STREAM_OFFSET_ANIM){
			assert(id < NUMSTREAMINFO);
			CAnimManager::RemoveAnimBlock(id - STREAM_OFFSET_ANIM);
		}
		ms_memoryUsed -= ms_aInfoForModel[id].GetCdSize()*CDSTREAM_SECTOR_SIZE;
	}

	if(ms_aInfoForModel[id].m_next){
		// Remove from list, model is neither loaded nor requested
		if(ms_aInfoForModel[id].m_loadState == STREAMSTATE_INQUEUE)
			DecrementRef(id);
		ms_aInfoForModel[id].RemoveFromList();
	}else if(ms_aInfoForModel[id].m_loadState == STREAMSTATE_READING){
		for(i = 0; i < 4; i++){
			if(ms_channel[0].streamIds[i] == id)
				ms_channel[0].streamIds[i] = -1;
			if(ms_channel[1].streamIds[i] == id)
				ms_channel[1].streamIds[i] = -1;
		}
	}

	if(ms_aInfoForModel[id].m_loadState == STREAMSTATE_STARTED){
		if(id < STREAM_OFFSET_TXD)
			RpClumpGtaCancelStream();
		else if(id >= STREAM_OFFSET_TXD && id < STREAM_OFFSET_COL)
			CTxdStore::RemoveTxd(id - STREAM_OFFSET_TXD);
		else if(id >= STREAM_OFFSET_COL && id < STREAM_OFFSET_ANIM)
			CColStore::RemoveCol(id - STREAM_OFFSET_COL);
		else if(id >= STREAM_OFFSET_ANIM){
			assert(id < NUMSTREAMINFO);
			CAnimManager::RemoveAnimBlock(id - STREAM_OFFSET_ANIM);
		}
	}

	ms_aInfoForModel[id].m_loadState = STREAMSTATE_NOTLOADED;
}

void
CStreaming::RemoveUnusedBuildings(eLevelName level)
{
	if(level != LEVEL_BEACH)
		RemoveBuildings(LEVEL_BEACH);
	if(level != LEVEL_MAINLAND)
		RemoveBuildings(LEVEL_MAINLAND);
}

void
CStreaming::RemoveBuildings(eLevelName level)
{
	int i, n;
	CEntity *e;
	CBaseModelInfo *mi;

	n = CPools::GetBuildingPool()->GetSize()-1;
	for(i = n; i >= 0; i--){
		e = CPools::GetBuildingPool()->GetSlot(i);
		if(e && e->m_level == level){
			mi = CModelInfo::GetModelInfo(e->GetModelIndex());
			if(!e->bImBeingRendered){
				e->DeleteRwObject();
				if (mi->GetNumRefs() == 0)
					RemoveModel(e->GetModelIndex());
			}
		}
	}

	n = CPools::GetTreadablePool()->GetSize()-1;
	for(i = n; i >= 0; i--){
		e = CPools::GetTreadablePool()->GetSlot(i);
		if(e && e->m_level == level){
			mi = CModelInfo::GetModelInfo(e->GetModelIndex());
			if(!e->bImBeingRendered){
				e->DeleteRwObject();
				if (mi->GetNumRefs() == 0)
					RemoveModel(e->GetModelIndex());
			}
		}
	}

	n = CPools::GetObjectPool()->GetSize()-1;
	for(i = n; i >= 0; i--){
		e = CPools::GetObjectPool()->GetSlot(i);
		if(e && e->m_level == level){
			mi = CModelInfo::GetModelInfo(e->GetModelIndex());
			if(!e->bImBeingRendered && ((CObject*)e)->ObjectCreatedBy == GAME_OBJECT){
				e->DeleteRwObject();
				if (mi->GetNumRefs() == 0)
					RemoveModel(e->GetModelIndex());
			}
		}
	}

	n = CPools::GetDummyPool()->GetSize()-1;
	for(i = n; i >= 0; i--){
		e = CPools::GetDummyPool()->GetSlot(i);
		if(e && e->m_level == level){
			mi = CModelInfo::GetModelInfo(e->GetModelIndex());
			if(!e->bImBeingRendered){
				e->DeleteRwObject();
				if (mi->GetNumRefs() == 0)
					RemoveModel(e->GetModelIndex());
			}
		}
	}
}

void
CStreaming::RemoveBuildingsNotInArea(int32 area)
{
	int i, n;
	CEntity *e;

	n = CPools::GetBuildingPool()->GetSize()-1;
	for(i = n; i >= 0; i--){
		e = CPools::GetBuildingPool()->GetSlot(i);
		if(e && e->m_rwObject && !IsAreaVisible(area) &&
		   (!e->bIsBIGBuilding || e->bStreamBIGBuilding)){
			if(e->bIsBIGBuilding)
				RequestModel(e->GetModelIndex(), 0);
			if(!e->bImBeingRendered)
				e->DeleteRwObject();
		}
	}

	n = CPools::GetTreadablePool()->GetSize()-1;
	for(i = n; i >= 0; i--){
		e = CPools::GetTreadablePool()->GetSlot(i);
		if(e && e->m_rwObject && !IsAreaVisible(area) &&
		   (!e->bIsBIGBuilding || e->bStreamBIGBuilding)){
			if(e->bIsBIGBuilding)
				RequestModel(e->GetModelIndex(), 0);
			if(!e->bImBeingRendered)
				e->DeleteRwObject();
		}
	}

	n = CPools::GetObjectPool()->GetSize()-1;
	for(i = n; i >= 0; i--){
		e = CPools::GetObjectPool()->GetSlot(i);
		if(e && e->m_rwObject && !IsAreaVisible(area) &&
		   (!e->bIsBIGBuilding || e->bStreamBIGBuilding)){
			if(e->bIsBIGBuilding)
				RequestModel(e->GetModelIndex(), 0);
			if(!e->bImBeingRendered)
				e->DeleteRwObject();
		}
	}

	n = CPools::GetDummyPool()->GetSize()-1;
	for(i = n; i >= 0; i--){
		e = CPools::GetDummyPool()->GetSlot(i);
		if(e && e->m_rwObject && !IsAreaVisible(area) &&
		   (!e->bIsBIGBuilding || e->bStreamBIGBuilding)){
			if(e->bIsBIGBuilding)
				RequestModel(e->GetModelIndex(), 0);
			if(!e->bImBeingRendered)
				e->DeleteRwObject();
		}
	}
}

void
CStreaming::RemoveUnusedBigBuildings(eLevelName level)
{
	ISLAND_LOADING_IS(LOW)
	{
	if(level != LEVEL_BEACH)
		RemoveBigBuildings(LEVEL_BEACH);
	if(level != LEVEL_MAINLAND)
		RemoveBigBuildings(LEVEL_MAINLAND);
	}
	RemoveIslandsNotUsed(level);
}

void
DeleteIsland(CEntity *island)
{
	if(island == nil)
		return;
	if(island->bImBeingRendered)
		debug("Didn't delete island because it was being rendered\n");
	else{
		island->DeleteRwObject();
		CStreaming::RemoveModel(island->GetModelIndex());
	}
}

void
CStreaming::RemoveIslandsNotUsed(eLevelName level)
{
	int i;
	if(pIslandLODmainlandEntity == nil)
	for(i = CPools::GetBuildingPool()->GetSize()-1; i >= 0; i--){
		CBuilding *building = CPools::GetBuildingPool()->GetSlot(i);
		if(building == nil)
			continue;
		if(building->GetModelIndex() == islandLODmainland)
			pIslandLODmainlandEntity = building;
		if(building->GetModelIndex() == islandLODbeach)
			pIslandLODbeachEntity = building;
	}
#ifdef NO_ISLAND_LOADING
	if(FrontEndMenuManager.m_PrefsIslandLoading == CMenuManager::ISLAND_LOADING_HIGH) {
		DeleteIsland(pIslandLODmainlandEntity);
		DeleteIsland(pIslandLODbeachEntity);
	} else
#endif
	switch(level){
	case LEVEL_MAINLAND:
		DeleteIsland(pIslandLODmainlandEntity);
		break;
	case LEVEL_BEACH:
		DeleteIsland(pIslandLODbeachEntity);

		break;
	}
}

void
CStreaming::RemoveBigBuildings(eLevelName level)
{
	int i, n;
	CEntity *e;
	CBaseModelInfo *mi;

	n = CPools::GetBuildingPool()->GetSize()-1;
	for(i = n; i >= 0; i--){
		e = CPools::GetBuildingPool()->GetSlot(i);
		if(e && e->bIsBIGBuilding && e->m_level == level){
			mi = CModelInfo::GetModelInfo(e->GetModelIndex());
			if(!e->bImBeingRendered){
				e->DeleteRwObject();
				if (mi->GetNumRefs() == 0)
					RemoveModel(e->GetModelIndex());
			}
		}
	}
}

bool
CStreaming::RemoveLoadedVehicle(void)
{
	int i, id;

	for(i = 0; i < MAXVEHICLESLOADED; i++){
		ms_lastVehicleDeleted++;
		if(ms_lastVehicleDeleted == MAXVEHICLESLOADED)
			ms_lastVehicleDeleted = 0;
		id = ms_vehiclesLoaded[ms_lastVehicleDeleted];
		if(id != -1 && CModelInfo::GetModelInfo(id) != nil && CanRemoveModel(id) &&
		   CModelInfo::GetModelInfo(id)->GetNumRefs() == 0 &&
		   ms_aInfoForModel[id].m_loadState == STREAMSTATE_LOADED)
			goto found;
	}
	return false;
found:
	RemoveModel(ms_vehiclesLoaded[ms_lastVehicleDeleted]);
	ms_numVehiclesLoaded--;
	ms_vehiclesLoaded[ms_lastVehicleDeleted] = -1;
	CVehicleModelInfo* pVehicleInfo = (CVehicleModelInfo*)CModelInfo::GetModelInfo(id);
	if (pVehicleInfo->m_vehicleClass != -1)
		CCarCtrl::RemoveFromLoadedVehicleArray(id, pVehicleInfo->m_vehicleClass);
	return true;
}

bool
CStreaming::RemoveLeastUsedModel(uint32 excludeMask)
{
	CStreamingInfo *si;
	int streamId;

	for(si = ms_endLoadedList.m_prev; si != &ms_startLoadedList; si = si->m_prev){
		if(si->m_flags & excludeMask)
			continue;
		streamId = si - ms_aInfoForModel;
		if(streamId < STREAM_OFFSET_TXD){
			CBaseModelInfo *loadedInfo = CModelInfo::GetModelInfo(streamId);
			if (loadedInfo == nil || loadedInfo->GetNumRefs() == 0) {
				RemoveModel(streamId);
				return true;
			}
		}else if(streamId >= STREAM_OFFSET_TXD && streamId < STREAM_OFFSET_COL){
			if(CTxdStore::GetNumRefs(streamId - STREAM_OFFSET_TXD) == 0 &&
			   !IsTxdUsedByRequestedModels(streamId - STREAM_OFFSET_TXD)){
				RemoveModel(streamId);
				return true;
			}
		}else if(streamId >= STREAM_OFFSET_ANIM){
			assert(streamId < NUMSTREAMINFO);
			if(CAnimManager::GetNumRefsToAnimBlock(streamId - STREAM_OFFSET_ANIM) == 0 &&
			   !AreAnimsUsedByRequestedModels(streamId - STREAM_OFFSET_ANIM)){
				RemoveModel(streamId);
				return true;
			}
		}
	}
	return (ms_numVehiclesLoaded > 7 || CGame::currArea != AREA_MAIN_MAP && ms_numVehiclesLoaded > 4) && RemoveLoadedVehicle();
}

void
CStreaming::RemoveAllUnusedModels(void)
{
	int i;

	for(i = 0; i < MAXVEHICLESLOADED; i++)
		RemoveLoadedVehicle();

	for(i = NUM_DEFAULT_MODELS; i < MODELINFOSIZE; i++){
		if(ms_aInfoForModel[i].m_loadState == STREAMSTATE_LOADED &&
		    CModelInfo::GetModelInfo(i) != nil &&
		    CModelInfo::GetModelInfo(i)->GetNumRefs() == 0) {
			RemoveModel(i);
			ms_aInfoForModel[i].m_loadState = STREAMSTATE_NOTLOADED;
		}
	}
}

void
CStreaming::RemoveUnusedModelsInLoadedList(void)
{
	// empty
}

bool
CStreaming::RemoveLoadedZoneModel(void)
{
	int i;

	if(ms_currentPedGrp == -1)
		return false;

	for(i = 0; i < NUMMODELSPERPEDGROUP; i++){
		int mi = CPopulation::ms_pPedGroups[ms_currentPedGrp].models[i];
		if(mi != -1 && CModelInfo::GetModelInfo(mi) != nil &&
		   ms_bIsPedFromPedGroupLoaded[i] &&
		   HasModelLoaded(mi) &&  CanRemoveModel(mi) &&
		   CModelInfo::GetModelInfo(mi)->GetNumRefs() == 0){
			RemoveModel(CPopulation::ms_pPedGroups[ms_currentPedGrp].models[i]);
			ms_numPedsLoaded--;
			ms_bIsPedFromPedGroupLoaded[i] = false;
			return true;
		}
	}

	return false;
}

static bool
DoesModelUseTxdInHierarchy(int32 modelStreamId, int32 txdId)
{
	if(modelStreamId < 0 || modelStreamId >= STREAM_OFFSET_TXD)
		return false;
	CBaseModelInfo *mi = CModelInfo::GetModelInfo(modelStreamId);
	if(mi == nil)
		return false;
	for(int cur = mi->GetTxdSlot(), depth = 0; cur >= 0 && depth < 8;
	    cur = CTxdStore::GetParentTxdSlot(cur), depth++){
		if(cur == txdId)
			return true;
	}
	return false;
}

bool
CStreaming::IsTxdUsedByRequestedModels(int32 txdId)
{
	CStreamingInfo *si;
	int streamId;
	int i;

	for(si = ms_startRequestedList.m_next; si != &ms_endRequestedList; si = si->m_next){
		streamId = si - ms_aInfoForModel;
		if(DoesModelUseTxdInHierarchy(streamId, txdId))
			return true;
	}

	for(i = 0; i < 4; i++){
		streamId = ms_channel[0].streamIds[i];
		if(DoesModelUseTxdInHierarchy(streamId, txdId))
			return true;
		streamId = ms_channel[1].streamIds[i];
		if(DoesModelUseTxdInHierarchy(streamId, txdId))
			return true;
	}

	return false;
}

bool
CStreaming::AreAnimsUsedByRequestedModels(int32 animId)
{
	CStreamingInfo *si;
	int streamId;
	int i;

	for(si = ms_startRequestedList.m_next; si != &ms_endRequestedList; si = si->m_next){
		streamId = si - ms_aInfoForModel;
		if(streamId < STREAM_OFFSET_TXD){
			CBaseModelInfo *reqInfo = CModelInfo::GetModelInfo(streamId);
			if(reqInfo && reqInfo->GetAnimFileIndex() == animId)
				return true;
		}
	}

	for(i = 0; i < 4; i++){
		streamId = ms_channel[0].streamIds[i];
		if(streamId != -1 && streamId < STREAM_OFFSET_TXD){
			CBaseModelInfo *ch0Info = CModelInfo::GetModelInfo(streamId);
			if(ch0Info && ch0Info->GetAnimFileIndex() == animId)
				return true;
		}
		streamId = ms_channel[1].streamIds[i];
		if(streamId != -1 && streamId < STREAM_OFFSET_TXD){
			CBaseModelInfo *ch1Info = CModelInfo::GetModelInfo(streamId);
			if(ch1Info && ch1Info->GetAnimFileIndex() == animId)
				return true;
		}
	}

	return false;
}

int32
CStreaming::GetAvailableVehicleSlot(void)
{
	int i;
	for(i = 0; i < MAXVEHICLESLOADED; i++)
		if(ms_vehiclesLoaded[i] == -1)
			return i;
	return -1;
}

bool
CStreaming::AddToLoadedVehiclesList(int32 modelId)
{
	int i;
	int id;

	if(ms_numVehiclesLoaded < desiredNumVehiclesLoaded){
		// still room for vehicles
		for(i = 0; i < MAXVEHICLESLOADED; i++){
			if(ms_vehiclesLoaded[ms_lastVehicleDeleted] == -1)
				break;
			ms_lastVehicleDeleted++;
			if(ms_lastVehicleDeleted == MAXVEHICLESLOADED)
				ms_lastVehicleDeleted = 0;
		}
		assert(ms_vehiclesLoaded[ms_lastVehicleDeleted] == -1);
		ms_numVehiclesLoaded++;
	}else{
		// find vehicle we can remove
		for(i = 0; i < MAXVEHICLESLOADED; i++){
			id = ms_vehiclesLoaded[ms_lastVehicleDeleted];
			if(id != -1 && CModelInfo::GetModelInfo(id) != nil && CanRemoveModel(id) &&
			   CModelInfo::GetModelInfo(id)->GetNumRefs() == 0)
				goto found;
			ms_lastVehicleDeleted++;
			if(ms_lastVehicleDeleted == MAXVEHICLESLOADED)
				ms_lastVehicleDeleted = 0;
		}
		id = -1;
found:
		if(id == -1){
			// didn't find anything, try a free slot
			id = GetAvailableVehicleSlot();
			if(id == -1)
				return false;	// still no luck
			ms_lastVehicleDeleted = id;
			// this is more than we wanted actually
			ms_numVehiclesLoaded++;
		}
		else{
			RemoveModel(id);
			CVehicleModelInfo* pVehicleInfo = (CVehicleModelInfo*)CModelInfo::GetModelInfo(id);
			if (pVehicleInfo->m_vehicleClass != -1)
				CCarCtrl::RemoveFromLoadedVehicleArray(id, pVehicleInfo->m_vehicleClass);
		}
	}

	ms_vehiclesLoaded[ms_lastVehicleDeleted++] = modelId;
	if(ms_lastVehicleDeleted == MAXVEHICLESLOADED)
		ms_lastVehicleDeleted = 0;
	CVehicleModelInfo* pVehicleInfo = (CVehicleModelInfo*)CModelInfo::GetModelInfo(modelId);
	// SA CStreaming::AddToLoadedVehiclesList (0x408000) starts the usage counter
	// of a freshly loaded vehicle at zero: the group sorting and the
	// least-used pick both read it, so a model that has just come in must not
	// inherit the count of the model it replaced.
	pVehicleInfo->m_nTimesUsed = 0;
	if (pVehicleInfo->m_vehicleClass != -1)
		CCarCtrl::AddToLoadedVehicleArray(modelId, pVehicleInfo->m_vehicleClass, pVehicleInfo->m_frequency);
	return true;
}

bool
CStreaming::IsObjectInCdImage(int32 id)
{
	uint32 posn, size;
	return ms_aInfoForModel[id].GetCdPosnAndSize(posn, size);
}

void
CStreaming::SetModelIsDeletable(int32 id)
{
	ms_aInfoForModel[id].m_flags &= ~STREAMFLAGS_DONT_REMOVE;
	if ((id >= STREAM_OFFSET_TXD && id < STREAM_OFFSET_COL || CModelInfo::GetModelInfo(id) == nil ||
	    CModelInfo::GetModelInfo(id)->GetModelType() != MITYPE_VEHICLE) &&
	   (ms_aInfoForModel[id].m_flags & STREAMFLAGS_SCRIPTOWNED) == 0){
		if(ms_aInfoForModel[id].m_loadState != STREAMSTATE_LOADED)
			RemoveModel(id);
		else if(ms_aInfoForModel[id].m_next == nil)
			ms_aInfoForModel[id].AddToList(&ms_startLoadedList);
	}
}

void
CStreaming::SetModelTxdIsDeletable(int32 id)
{
	CBaseModelInfo *txdOwner = CModelInfo::GetModelInfo(id);
	if(txdOwner == nil)
		return;
	SetModelIsDeletable(txdOwner->GetTxdSlot() + STREAM_OFFSET_TXD);
}

void
CStreaming::SetMissionDoesntRequireModel(int32 id)
{
	ms_aInfoForModel[id].m_flags &= ~STREAMFLAGS_SCRIPTOWNED;
	if ((id >= STREAM_OFFSET_TXD || CModelInfo::GetModelInfo(id) == nil ||
	    CModelInfo::GetModelInfo(id)->GetModelType() != MITYPE_VEHICLE) &&
	   (ms_aInfoForModel[id].m_flags & STREAMFLAGS_DONT_REMOVE) == 0){
		if(ms_aInfoForModel[id].m_loadState != STREAMSTATE_LOADED)
			RemoveModel(id);
		else if(ms_aInfoForModel[id].m_next == nil)
			ms_aInfoForModel[id].AddToList(&ms_startLoadedList);
	}
}


void
CStreaming::LoadInitialPeds(void)
{
	RequestModel(MI_COP, STREAMFLAGS_DONT_REMOVE);
	RequestModel(MI_MALE01, STREAMFLAGS_DONT_REMOVE);
	RequestModel(MI_TAXI_D, STREAMFLAGS_DONT_REMOVE);
}

static int32
ResolveInitialWeaponModelId(eWeaponType wt, int32 fallbackMi, const char *nameA, const char *nameB)
{
	auto isWeaponModel = [](int32 modelId) {
		if(modelId < 0 || modelId >= MODELINFOSIZE)
			return false;
		CBaseModelInfo *mi = CModelInfo::GetModelInfo(modelId);
		return mi != nil && mi->GetModelType() == MITYPE_WEAPON;
	};

	CWeaponInfo *wi = CWeaponInfo::GetWeaponInfo(wt);
	if(wi && isWeaponModel(wi->m_nModelId))
		return wi->m_nModelId;
	if(isWeaponModel(fallbackMi))
		return fallbackMi;

	const char *names[2] = { nameA, nameB };
	for(int i = 0; i < 2; i++){
		if(!names[i])
			continue;
		int found = -1;
		CModelInfo::GetModelInfo(names[i], &found);
		if(isWeaponModel(found))
			return found;
	}
	return -1;
}

void
CStreaming::LoadInitialWeapons(void)
{
	int32 nightstickId = ResolveInitialWeaponModelId(WEAPONTYPE_NIGHTSTICK, MI_NIGHTSTICK, "nitestick", "nightstick");
	if(nightstickId >= 0)
		CStreaming::RequestModel(nightstickId, STREAMFLAGS_DONT_REMOVE);

	int32 missileId = ResolveInitialWeaponModelId(WEAPONTYPE_ROCKET, MI_MISSILE, "missile", nil);
	if(missileId >= 0)
		CStreaming::RequestModel(missileId, STREAMFLAGS_DONT_REMOVE);
}

void
CStreaming::LoadInitialVehicles(void)
{
	ms_numVehiclesLoaded = 0;
	ms_lastVehicleDeleted = 0;

	RequestModel(MI_POLICE, STREAMFLAGS_DONT_REMOVE);
}

void
CStreaming::StreamVehiclesAndPeds(void)
{
	int i, model;
	static int timeBeforeNextLoad = 0;
	static int modelQualityClass = 0;

	if(CRecordDataForGame::IsRecording() ||
	   CRecordDataForGame::IsPlayingBack()
#ifdef FIX_BUGS
	   || CReplay::IsPlayingBack()
#endif
		)
		return;

	if(FindPlayerPed()->Wanted()->AreSwatRequired()){
		RequestModel(MI_ENFORCER, STREAMFLAGS_DONT_REMOVE);
		RequestModel(MI_SWAT, STREAMFLAGS_DONT_REMOVE);
	}else{
		SetModelIsDeletable(MI_ENFORCER);
		if(!HasModelLoaded(MI_ENFORCER))
			SetModelIsDeletable(MI_SWAT);
	}

	if(FindPlayerPed()->Wanted()->AreFbiRequired()){
		RequestModel(MI_FBIRANCH, STREAMFLAGS_DONT_REMOVE);
		RequestModel(MI_FBI, STREAMFLAGS_DONT_REMOVE);
	}else{
		SetModelIsDeletable(MI_FBIRANCH);
		if(!HasModelLoaded(MI_FBIRANCH))
			SetModelIsDeletable(MI_FBI);
	}

	if(FindPlayerPed()->Wanted()->AreArmyRequired()){
		RequestModel(MI_RHINO, STREAMFLAGS_DONT_REMOVE);
		RequestModel(MI_BARRACKS, STREAMFLAGS_DONT_REMOVE);
		RequestModel(MI_ARMY, STREAMFLAGS_DONT_REMOVE);
	}else{
		SetModelIsDeletable(MI_RHINO);
		SetModelIsDeletable(MI_BARRACKS);
		if(!HasModelLoaded(MI_RHINO) && !HasModelLoaded(MI_BARRACKS))
			SetModelIsDeletable(MI_ARMY);
	}

	if(FindPlayerPed()->Wanted()->NumOfHelisRequired() > 0)
		RequestModel(MI_CHOPPER, STREAMFLAGS_DONT_REMOVE);
	else
		SetModelIsDeletable(MI_CHOPPER);

	if (FindPlayerPed()->Wanted()->AreMiamiViceRequired()) {
		SetModelIsDeletable(MI_VICE1);
		SetModelIsDeletable(MI_VICE2);
		SetModelIsDeletable(MI_VICE3);
		SetModelIsDeletable(MI_VICE4);
		SetModelIsDeletable(MI_VICE5);
		SetModelIsDeletable(MI_VICE6);
		SetModelIsDeletable(MI_VICE7);
		SetModelIsDeletable(MI_VICE8);
		RequestModel(MI_VICECHEE, STREAMFLAGS_DONT_REMOVE);
		if(CPopulation::NumMiamiViceCops == 0)
			switch (CCarCtrl::MiamiViceCycle) {
			case 0:
				RequestModel(MI_VICE1, STREAMFLAGS_DONT_REMOVE);
				RequestModel(MI_VICE2, STREAMFLAGS_DONT_REMOVE);
				break;
			case 1:
				RequestModel(MI_VICE3, STREAMFLAGS_DONT_REMOVE);
				RequestModel(MI_VICE4, STREAMFLAGS_DONT_REMOVE);
				break;
			case 2:
				RequestModel(MI_VICE5, STREAMFLAGS_DONT_REMOVE);
				RequestModel(MI_VICE6, STREAMFLAGS_DONT_REMOVE);
				break;
			case 3:
				RequestModel(MI_VICE7, STREAMFLAGS_DONT_REMOVE);
				RequestModel(MI_VICE8, STREAMFLAGS_DONT_REMOVE);
				break;
			}
	}
	else {
		SetModelIsDeletable(MI_VICECHEE);
		SetModelIsDeletable(MI_VICE1);
		SetModelIsDeletable(MI_VICE2);
		SetModelIsDeletable(MI_VICE3);
		SetModelIsDeletable(MI_VICE4);
		SetModelIsDeletable(MI_VICE5);
		SetModelIsDeletable(MI_VICE6);
		SetModelIsDeletable(MI_VICE7);
		SetModelIsDeletable(MI_VICE8);
	}

	if(timeBeforeNextLoad >= 0)
		timeBeforeNextLoad--;
	else if(ms_numVehiclesLoaded <= desiredNumVehiclesLoaded){
		CZoneInfo zone;
		CVector coors = FindPlayerCoors();
		CTheZones::GetZoneInfoForTimeOfDay(&coors, &zone);
		int32 maxReq = -1;
		int32 mostRequestedRating = 0;
		for(i = 0; i < CCarCtrl::TOTAL_CUSTOM_CLASSES; i++){
			if(CCarCtrl::NumRequestsOfCarRating[i] > maxReq &&
				((i == 0 && zone.carThreshold[0] != 0) ||
#ifdef FIX_BUGS
				(i < CCarCtrl::NUM_CAR_CLASSES && zone.carThreshold[i] != zone.carThreshold[i-1]) ||
				(i == CCarCtrl::NUM_CAR_CLASSES && zone.boatThreshold[i - CCarCtrl::NUM_CAR_CLASSES] != 0) ||
				(i > CCarCtrl::NUM_CAR_CLASSES && i < CCarCtrl::TOTAL_CUSTOM_CLASSES && zone.boatThreshold[i - CCarCtrl::NUM_CAR_CLASSES] != zone.boatThreshold[i - CCarCtrl::NUM_CAR_CLASSES - 1]))) {
#else
				(i != 0 && zone.carThreshold[i] != zone.carThreshold[i-1]))) {
#endif
				maxReq = CCarCtrl::NumRequestsOfCarRating[i];
				mostRequestedRating = i;
			}
		}
		model = CCarCtrl::ChooseCarModelToLoad(mostRequestedRating);
		if(!HasModelLoaded(model)){
			RequestModel(model, STREAMFLAGS_DEPENDENCY);
			timeBeforeNextLoad = 350;
		}
		CCarCtrl::NumRequestsOfCarRating[mostRequestedRating] = 0;
	}
}

void
CStreaming::StreamZoneModels(const CVector &pos)
{
	int i, j;
	uint16 gangsToLoad, gangCarsToLoad, bit;
	CZoneInfo info;
	static int timeBeforeNextLoad = 0;

	CTheZones::GetZoneInfoForTimeOfDay(&pos, &info);

	if(info.pedGroup != ms_currentPedGrp){

		// unload pevious group
		if(ms_currentPedGrp != -1)
			for(i = 0; i < NUMMODELSPERPEDGROUP; i++){
				ms_bIsPedFromPedGroupLoaded[i] = false;
				if(CPopulation::ms_pPedGroups[ms_currentPedGrp].models[i] != -1){
					SetModelIsDeletable(CPopulation::ms_pPedGroups[ms_currentPedGrp].models[i]);
					SetModelTxdIsDeletable(CPopulation::ms_pPedGroups[ms_currentPedGrp].models[i]);
				}
			}

		ms_currentPedGrp = info.pedGroup;

		for(i = 0; i < MAXZONEPEDSLOADED; i++){
			do
				j = CGeneral::GetRandomNumberInRange(0, NUMMODELSPERPEDGROUP);
			while(ms_bIsPedFromPedGroupLoaded[j]);
			ms_bIsPedFromPedGroupLoaded[j] = true;
			if(CPopulation::ms_pPedGroups[ms_currentPedGrp].models[j] != -1)
				RequestModel(CPopulation::ms_pPedGroups[ms_currentPedGrp].models[j], STREAMFLAGS_DEPENDENCY);
		}
		ms_numPedsLoaded = MAXZONEPEDSLOADED;
		timeBeforeNextLoad = 300;
	}

	if(timeBeforeNextLoad >= 0)
		timeBeforeNextLoad--;
	else{
		// Switch a ped
		int oldMI;
		// Find a ped to unload
		for(i = 0; i < NUMMODELSPERPEDGROUP; i++)
			if(ms_bIsPedFromPedGroupLoaded[i]){
				oldMI = CPopulation::ms_pPedGroups[ms_currentPedGrp].models[i];
				if(oldMI != -1 && CModelInfo::GetModelInfo(oldMI)->GetNumRefs() == 0)
					break;
			}
		// And load a new one
		if(i != NUMMODELSPERPEDGROUP || ms_numPedsLoaded < MAXZONEPEDSLOADED){
			do
				j = CGeneral::GetRandomNumberInRange(0, NUMMODELSPERPEDGROUP);
			while(ms_bIsPedFromPedGroupLoaded[j]);
			if(ms_numPedsLoaded == MAXZONEPEDSLOADED)
				ms_bIsPedFromPedGroupLoaded[i] = false;
			ms_bIsPedFromPedGroupLoaded[j] = true;
			int newMI = CPopulation::ms_pPedGroups[ms_currentPedGrp].models[j];
			// An empty group slot (-1) is a wasted switch, like picking the
			// model that is already out: nothing to request or remove.
			if(newMI != -1 && newMI != oldMI){
				RequestModel(newMI, STREAMFLAGS_DEPENDENCY);
				debug("Request Ped %s\n", CModelInfo::GetModelInfo(newMI)->GetModelName());
				if(ms_numPedsLoaded == MAXZONEPEDSLOADED){
					SetModelIsDeletable(oldMI);
					SetModelTxdIsDeletable(oldMI);
					debug("Remove Ped %s\n", CModelInfo::GetModelInfo(oldMI)->GetModelName());
				}else
					ms_numPedsLoaded++;
				timeBeforeNextLoad = 300;
			}
		}
	}

	RequestModel(MI_MALE01, STREAMFLAGS_DONT_REMOVE);
	RequestModel(MI_TAXI_D, STREAMFLAGS_DONT_REMOVE);

	gangsToLoad = 0;
	gangCarsToLoad = 0;
	if(info.gangPedThreshold[0] != info.copPedThreshold)
		gangsToLoad = 1;
	for(i = 1; i < NUM_GANGS; i++)
		if(info.gangPedThreshold[i] != info.gangPedThreshold[i-1])
			gangsToLoad |= 1<<i;
	if(info.gangThreshold[0] != info.copThreshold)
		gangCarsToLoad = 1;
	for(i = 1; i < NUM_GANGS; i++)
		if(info.gangThreshold[i] != info.gangThreshold[i-1])
			gangCarsToLoad |= 1<<i;

	if(gangsToLoad == ms_loadedGangs && gangCarsToLoad == ms_loadedGangCars)
		return;

	int gangModelsToload = gangsToLoad | gangCarsToLoad;

	if(gangsToLoad != ms_loadedGangs || gangCarsToLoad != ms_loadedGangCars){
		for(i = 0; i < NUM_GANGS; i++){
			bit = 1<<i;

			if(gangModelsToload & bit && (ms_loadedGangs & bit) == 0){
				RequestModel(CGangs::GetGangPedModel1(i), STREAMFLAGS_DEPENDENCY);
				RequestModel(CGangs::GetGangPedModel2(i), STREAMFLAGS_DEPENDENCY);
				ms_loadedGangs |= bit;
			}else if((gangModelsToload & bit) == 0 && ms_loadedGangs & bit){
				SetModelIsDeletable(CGangs::GetGangPedModel1(i));
				SetModelIsDeletable(CGangs::GetGangPedModel2(i));
				SetModelTxdIsDeletable(CGangs::GetGangPedModel1(i));
				SetModelTxdIsDeletable(CGangs::GetGangPedModel2(i));
				ms_loadedGangs &= ~bit;
			}

			if(CGangs::GetGangVehicleModel(i) != -1){
				if((gangCarsToLoad & bit) && (ms_loadedGangCars & bit) == 0){
					RequestModel(CGangs::GetGangVehicleModel(i), STREAMFLAGS_DEPENDENCY);
				}else if((gangCarsToLoad & bit) == 0 && ms_loadedGangCars & bit){
					SetModelIsDeletable(CGangs::GetGangVehicleModel(i));
					SetModelTxdIsDeletable(CGangs::GetGangVehicleModel(i));
				}
			}
		}
		ms_loadedGangCars = gangCarsToLoad;
	}
}

void
CStreaming::RemoveCurrentZonesModels(void)
{
	int i;

	if (ms_currentPedGrp != -1)
		for (i = 0; i < NUMMODELSPERPEDGROUP; i++) {
			ms_bIsPedFromPedGroupLoaded[i] = false;
			if (CPopulation::ms_pPedGroups[ms_currentPedGrp].models[i] != -1) {
				SetModelIsDeletable(CPopulation::ms_pPedGroups[ms_currentPedGrp].models[i]);
				SetModelTxdIsDeletable(CPopulation::ms_pPedGroups[ms_currentPedGrp].models[i]);
			}
		}

	CStreaming::RequestModel(MI_MALE01, STREAMFLAGS_DONT_REMOVE);
	CStreaming::RequestModel(MI_TAXI_D, STREAMFLAGS_DONT_REMOVE);

	for (i = 0; i < NUM_GANGS; i++) {
		if (CGangs::GetGangPedModel1(i) != -1) {
			SetModelIsDeletable(CGangs::GetGangPedModel1(i));
			SetModelTxdIsDeletable(CGangs::GetGangPedModel1(i));
		}
		if (CGangs::GetGangPedModel2(i) != -1) {
			SetModelIsDeletable(CGangs::GetGangPedModel2(i));
			SetModelTxdIsDeletable(CGangs::GetGangPedModel2(i));
		}
		if (CGangs::GetGangVehicleModel(i) != -1) {
			SetModelIsDeletable(CGangs::GetGangVehicleModel(i));
			SetModelTxdIsDeletable(CGangs::GetGangVehicleModel(i));
		}
	}

	ms_currentPedGrp = -1;
	ms_loadedGangs = 0;
	ms_loadedGangCars = 0;
}

void
CStreaming::LoadBigBuildingsWhenNeeded(void)
{
	// Very much like CCollision::Update and CCollision::LoadCollisionWhenINeedIt
	if(CTheZones::m_CurrLevel == LEVEL_GENERIC || 
	   CTheZones::m_CurrLevel == CGame::currLevel)
		return;

#ifdef CUSTOM_MODELS
	if(CCustomModels::ReplacesNativeWorldMap()){
		CGame::currLevel = CTheZones::m_CurrLevel;
		return;
	}
#endif

	CTimer::Suspend();
	CGame::currLevel = CTheZones::m_CurrLevel;
	ISLAND_LOADING_IS(LOW)
	{
		DMAudio.SetEffectsFadeVol(0);
		CPad::StopPadsShaking();
		CCollision::LoadCollisionScreen(CGame::currLevel);
		DMAudio.Service();

		RemoveUnusedBigBuildings(CGame::currLevel);
		RemoveUnusedBuildings(CGame::currLevel);
		RemoveUnusedModelsInLoadedList();
		CGame::TidyUpMemory(true, true);
	}
	CReplay::EmptyReplayBuffer();
	if(CGame::currLevel != LEVEL_GENERIC)
		LoadSplash(GetLevelSplashScreen(CGame::currLevel));

	ISLAND_LOADING_IS(LOW)
		CStreaming::RequestBigBuildings(CGame::currLevel, TheCamera.GetPosition());
#ifdef NO_ISLAND_LOADING
	else if(FrontEndMenuManager.m_PrefsIslandLoading == CMenuManager::ISLAND_LOADING_MEDIUM) {
		RemoveIslandsNotUsed(CGame::currLevel);
		CStreaming::RequestIslands(CGame::currLevel);
	}
#endif

	CStreaming::LoadAllRequestedModels(false);

	CGame::TidyUpMemory(true, true);
	CTimer::Resume();

	ISLAND_LOADING_IS(LOW)
		DMAudio.SetEffectsFadeVol(127);
}


// Find starting offset of the cdimage we next want to read
// Not useful at all on PC...
int32
CStreaming::GetCdImageOffset(int32 lastPosn)
{
	int offset, off;
	int i, img;
	int dist, mindist;

	img = -1;
	mindist = INT32_MAX;
	offset = ms_imageOffsets[ms_lastImageRead];
	if(lastPosn <= offset || lastPosn > offset + ms_imageSize){
		// last read position is not in last image
		for(i = 0; i < NUMCDIMAGES; i++){
			off = ms_imageOffsets[i];
			if(off == -1) continue;
			if((uint32)lastPosn > (uint32)off)
				// after start of image, get distance from end
				// negative if before end!
				dist = lastPosn - (off + ms_imageSize);
			else
				// before image, get offset to start
				// this will never be negative
				dist = off - lastPosn;
			if(dist < mindist){
				img = i;
				mindist = dist;
			}
		}
		assert(img >= 0);
		offset = ms_imageOffsets[img];
		ms_lastImageRead = img;
	}
	return offset;
}

inline bool
ModelNotLoaded(int32 modelId)
{
	CStreamingInfo *si = &CStreaming::ms_aInfoForModel[modelId];
	return si->m_loadState != STREAMSTATE_LOADED && si->m_loadState != STREAMSTATE_READING;
}

inline bool TxdNotLoaded(int32 txdId) { return ModelNotLoaded(txdId + STREAM_OFFSET_TXD); }
inline bool AnimNotLoaded(int32 animId) { return animId != -1 && ModelNotLoaded(animId + STREAM_OFFSET_ANIM); }

// Find stream id of next requested file in cdimage
int32
CStreaming::GetNextFileOnCd(int32 lastPosn, bool priority)
{
	CStreamingInfo *si, *next;
	int streamId;
	uint32 posn, size;
	int streamIdFirst, streamIdNext;
	uint32 posnFirst, posnNext;

	streamIdFirst = -1;
	streamIdNext = -1;
	posnFirst = UINT32_MAX;
	posnNext = UINT32_MAX;

	for(si = ms_startRequestedList.m_next; si != &ms_endRequestedList; si = next){
		next = si->m_next;
		streamId = si - ms_aInfoForModel;

		// only priority requests if there are any
		if(priority && ms_numPriorityRequests != 0 && !si->IsPriority())
			continue;

		// request Txds or anims if necessary
		if(streamId < STREAM_OFFSET_TXD){
			if(CModelInfo::GetModelInfo(streamId) == nil){
				// Queued but never registered; there is nothing to make ready.
				continue;
			}
			int txdId = CModelInfo::GetModelInfo(streamId)->GetTxdSlot();
			if(TxdNotLoaded(txdId)){
				ReRequestTxd(txdId);
				continue;
			}
			int animId = CModelInfo::GetModelInfo(streamId)->GetAnimFileIndex();
			if(AnimNotLoaded(animId)){
				ReRequestAnim(animId);
				continue;
			}
		}

#ifdef CUSTOM_MODELS
		// Keep the request (and the usual TXD-before-model ordering) alive
		// while the worker reads/decodes custom CPU assets. Do not block a
		// frame on the archive, and do not pin objects behind the camera.
		if(!CCustomModels::IsStreamPrepared(streamId, false))
			continue;
#endif
		if(ms_aInfoForModel[streamId].GetCdPosnAndSize(posn, size)){
			if(posn < posnFirst){
				// find first requested file in image
				streamIdFirst = streamId;
				posnFirst = posn;
			}
			if(posn < posnNext && posn >= (uint32)lastPosn){
				// find first requested file after last read position
				streamIdNext = streamId;
				posnNext = posn;
			}
		}else{
			// empty file
			DecrementRef(streamId);
			si->RemoveFromList();
			si->m_loadState = STREAMSTATE_LOADED;
		}
	}

	// wrap around
	if(streamIdNext == -1)
		streamIdNext = streamIdFirst;

	if(streamIdNext == -1 && priority && ms_numPriorityRequests != 0){
		// Try non-priority files while priority assets prepare. Do not zero
		// the live request count: DecrementRef still needs it when those
		// deferred priority requests eventually reach the CD channel.
		streamIdNext = GetNextFileOnCd(lastPosn, false);
	}

	return streamIdNext;
}

/*
 * Streaming buffer size is half of the largest file.
 * Files larger than the buffer size can only be loaded by channel 0,
 * which then uses both buffers, while channel 1 is idle.
 * ms_bLoadingBigModel is set to true to indicate this state.
 */

// Make channel read from disc
void
CStreaming::RequestModelStream(int32 ch)
{
	int lastPosn, imgOffset, streamId;
	int totalSize;
	uint32 posn, size, unused;
	int i;
	int haveBigFile, havePed;

	lastPosn = CdStreamGetLastPosn();
	imgOffset = GetCdImageOffset(lastPosn);
	streamId = GetNextFileOnCd(lastPosn - imgOffset, true);

	// remove Txds and Anims that aren't requested anymore
	while(streamId != -1){
		if(ms_aInfoForModel[streamId].m_flags & STREAMFLAGS_KEEP_IN_MEMORY)
			break;
		if(streamId >= STREAM_OFFSET_TXD && streamId < STREAM_OFFSET_COL){
			if(IsTxdUsedByRequestedModels(streamId - STREAM_OFFSET_TXD))
				break;
		}else if(streamId >= STREAM_OFFSET_ANIM){
			assert(streamId < NUMSTREAMINFO);
			if(AreAnimsUsedByRequestedModels(streamId - STREAM_OFFSET_ANIM))
				break;
		}else
			break;
		RemoveModel(streamId);
		// so try next file
		ms_aInfoForModel[streamId].GetCdPosnAndSize(posn, size);
		streamId = GetNextFileOnCd(posn + size, true);
	}

	if(streamId == -1)
		return;

	ms_aInfoForModel[streamId].GetCdPosnAndSize(posn, size);
	if(size > (uint32)ms_streamingBufferSize){
		// Can only load big models on channel 0, and 1 has to be idle
		if(ch == 1 || ms_channel[1].state != CHANNELSTATE_IDLE)
			return;
		ms_bLoadingBigModel = true;
	}

// Load up to 4 adjacent files
	haveBigFile = 0;
	havePed = 0;
	totalSize = 0;
#ifdef CUSTOM_MODELS
	bool haveCustomAsset = false;
	// GetNextFileOnCd may return a normal file if priority CPU work is
	// still outstanding; do not reject that very file in the batch loop.
	bool allowNormal = !ms_aInfoForModel[streamId].IsPriority();
#endif
	for(i = 0; i < 4; i++){
		// no more files we can read
		if(streamId == -1 || ms_aInfoForModel[streamId].m_loadState != STREAMSTATE_INQUEUE)
			break;

		// also stop at non-priority files
#ifdef CUSTOM_MODELS
		// Adjacent CD entries bypass GetNextFileOnCd; they must not slip
		// into the same channel before their custom CPU data is ready.
		if(!CCustomModels::IsStreamPrepared(streamId, false))
			break;
		bool customAsset = CCustomModels::CanServe(streamId);
		// RW/GPU uploads still happen on the game thread. Avoid batching
		// multiple custom TXDs/models into a single channel conversion.
		if(customAsset && haveCustomAsset)
			break;
#endif
#ifdef CUSTOM_MODELS
		// A just-completed validation can remove a provisional custom file
		// with no native IMG entry. Let GetNextFileOnCd handle it next pass.
		if(!ms_aInfoForModel[streamId].GetCdPosnAndSize(unused, size))
			break;
#else
		ms_aInfoForModel[streamId].GetCdPosnAndSize(unused, size);
#endif
#ifdef CUSTOM_MODELS
		if(ms_numPriorityRequests != 0 && !allowNormal && !ms_aInfoForModel[streamId].IsPriority())
#else
		if(ms_numPriorityRequests != 0 && !ms_aInfoForModel[streamId].IsPriority())
#endif
			break;

		// Can't load certain combinations of files together
		if(streamId < STREAM_OFFSET_TXD){
			// A request can name an id nothing registered; the native IDEs are
			// gone, so engine-side preloads still ask for ids no IDE row fills.
			// GetModelType reads a field at a fixed offset from the pointer, so
			// a nil model faults at that offset rather than reading as "not a
			// ped". Leave such an id out of the transfer.
			if(CModelInfo::GetModelInfo(streamId) == nil)
				break;
			if (havePed && CModelInfo::GetModelInfo(streamId)->GetModelType() == MITYPE_PED ||
			    haveBigFile && CModelInfo::GetModelInfo(streamId)->GetModelType() == MITYPE_VEHICLE ||
			    TxdNotLoaded(CModelInfo::GetModelInfo(streamId)->GetTxdSlot()) ||
			    AnimNotLoaded(CModelInfo::GetModelInfo(streamId)->GetAnimFileIndex()))
				break;
		}else{
			if(haveBigFile && size > 200)
				break;
		}

		// Now add the file
#ifdef CUSTOM_MODELS
		if(customAsset) haveCustomAsset = true;
#endif
		ms_channel[ch].streamIds[i] = streamId;
		ms_channel[ch].offsets[i] = totalSize;
		totalSize += size;

		// To big for buffer, remove again
		if(totalSize > ms_streamingBufferSize && i > 0){
			totalSize -= size;
			break;
		}
		if(streamId < STREAM_OFFSET_TXD){
			if (CModelInfo::GetModelInfo(streamId)->GetModelType() == MITYPE_PED)
				havePed = 1;
			if (CModelInfo::GetModelInfo(streamId)->GetModelType() == MITYPE_VEHICLE)
				haveBigFile = 1;
		}else{
			if(size > 200)
				haveBigFile = 1;
		}
		ms_aInfoForModel[streamId].m_loadState = STREAMSTATE_READING;
		ms_aInfoForModel[streamId].RemoveFromList();
		DecrementRef(streamId);

		streamId = ms_aInfoForModel[streamId].m_nextID;
	}

	// clear remaining slots
	for(; i < 4; i++)
		ms_channel[ch].streamIds[i] = -1;
#ifdef CUSTOM_MODELS
	if(totalSize == 0){
		ms_bLoadingBigModel = false;
		return; // nothing actually entered the channel
	}
#endif
	// Now read the data
	assert(!(ms_bLoadingBigModel && ch == 1));	// this would clobber the buffer
	if(CdStreamRead(ch, ms_pStreamingBuffer[ch], imgOffset+posn, totalSize) == STREAM_NONE)
		debug("FUCKFUCKFUCK\n");
	ms_channel[ch].state = CHANNELSTATE_READING;
	ms_channel[ch].field24 = 0;
	ms_channel[ch].size = totalSize;
	ms_channel[ch].position = imgOffset+posn;
	ms_channel[ch].numTries = 0;
}

#ifdef CUSTOM_MODELS
// Loads one file from the game's custom folder. This is the place where such a
// file turns into a game object, and it is written so that afterwards nothing
// can tell the difference to a file that was read from the image: the texture
// dictionary and the animations are referenced while the model is read, the
// dictionary is the current one, the vehicle list is updated, the stream info
// goes to "loaded" and the memory the file uses is accounted for.
//
// The caller (ConvertBufferToObject) has already taken the file out of the
// requested list and dropped its reference, exactly like before any other load.
void
CStreaming::LoadCustomFile(int32 streamId)
{
	uint32 startTime, endTime, timeDiff;
	CBaseModelInfo *mi;
	int animId;
	bool success;

	startTime = CTimer::GetCurrentTimeInCycles() / CTimer::GetCyclesPerMillisecond();

	if(streamId < STREAM_OFFSET_TXD){
		// Model
		mi = CModelInfo::GetModelInfo(streamId);
		// CanServe only says the archive holds the file; the slot itself may
		// still be empty, because a model is registered by an IDE row and the
		// native IDEs are no longer read.
		if(mi == nil){
			RemoveModel(streamId);
			return;
		}
		animId = mi->GetAnimFileIndex();

		// Txd (including any streamable txdp parent chain) and anim have to be loaded.
		// GetSlot reports a slot that was never registered as nil, so a missing
		// dictionary has to be checked for rather than assumed away: it means
		// "not loaded yet", which is what makes this wait instead of faulting.
		int32 txdSlot = mi->GetTxdSlot();
		if(txdSlot < 0 || txdSlot >= TXDSTORESIZE){
			RemoveModel(streamId);
			return;
		}
		TxdDef *ownTxd = CTxdStore::GetSlot(txdSlot);
		bool txdReady = ownTxd && ownTxd->texDict != nil;
		if(txdReady){
			for(int p = CTxdStore::GetParentTxdSlot(txdSlot), depth = 0;
			    p >= 0 && depth < 8; p = CTxdStore::GetParentTxdSlot(p), depth++){
				bool streamable = ms_aInfoForModel[p + STREAM_OFFSET_TXD].GetCdSize() > 0 ||
				                  CCustomModels::CanServe(p + STREAM_OFFSET_TXD);
				TxdDef *parentTxd = CTxdStore::GetSlot(p);
				if(streamable && parentTxd && parentTxd->texDict == nil){
					RequestTxd(p, ms_aInfoForModel[streamId].m_flags & STREAMFLAGS_PRIORITY);
					txdReady = false;
				}
			}
		}
		if(!txdReady ||
		   animId != -1 && !CAnimManager::GetAnimBlocks()[animId].IsLoaded){
			RemoveModel(streamId);
			ReRequestModel(streamId);
			return;
		}

		CTxdStore::AddRef(mi->GetTxdSlot());
		if(animId != -1)
			CAnimManager::AddAnimBlockRef(animId);

		PUSH_MEMID(MEMID_STREAM_MODELS);
		CTxdStore::SetCurrentTxd(mi->GetTxdSlot());
		success = CCustomModels::Load(streamId);
		bool noVehicleSlot = false;
		if(success && mi->GetModelType() == MITYPE_VEHICLE)
			noVehicleSlot = !AddToLoadedVehiclesList(streamId);
		POP_MEMID();
		UpdateMemoryUsed();

		// Txd and anims no longer needed
		CTxdStore::RemoveRefWithoutDelete(mi->GetTxdSlot());
		if(animId != -1)
			CAnimManager::RemoveAnimBlockRefWithoutDelete(animId);

		if(!success || noVehicleSlot){
			if(noVehicleSlot){
				// The model itself loaded fine; every vehicle tracking slot
				// is held by a vehicle still in the world. Unloading and
				// re-requesting would reload the same DFF forever (the
				// debug-13 loop after the 51st spawned car), so drop it
				// without re-requesting, as the stock loader does.
				debug("No vehicle slot free for %s; not retrying\n", mi->GetModelName());
				RemoveModel(streamId);
				return;
			}
			debug("Failed to load %s from the custom folder\n", mi->GetModelName());
			RemoveModel(streamId);
			ReRequestModel(streamId);
			return;
		}
	}else if(streamId >= STREAM_OFFSET_TXD && streamId < STREAM_OFFSET_COL){
		// Txd
		if((ms_aInfoForModel[streamId].m_flags & STREAMFLAGS_KEEP_IN_MEMORY) == 0 &&
		   !IsTxdUsedByRequestedModels(streamId - STREAM_OFFSET_TXD)){
			RemoveModel(streamId);
			return;
		}

		PUSH_MEMID(MEMID_STREAM_TEXUTRES);
		success = CCustomModels::Load(streamId);
		POP_MEMID();
		UpdateMemoryUsed();

		if(!success){
			debug("Failed to load %s.txd from the custom folder\n", CTxdStore::GetTxdName(streamId - STREAM_OFFSET_TXD));
			RemoveModel(streamId);
			ReRequestModel(streamId);
			return;
		}
	}else if(streamId >= STREAM_OFFSET_COL && streamId < STREAM_OFFSET_ANIM){
		PUSH_MEMID(MEMID_STREAM_COLLISION);
		success = CCustomModels::Load(streamId);
		POP_MEMID();

		if(!success){
			debug("Failed to load %s.col from the custom folder\n", CColStore::GetColName(streamId - STREAM_OFFSET_COL));
			RemoveModel(streamId);
			ReRequestModel(streamId);
			return;
		}
	}else{
		assert(0 && "invalid streamId");
		return;
	}

	// Model
	// Vehicles and Peds not in loaded list
	if(streamId < STREAM_OFFSET_TXD){
		if(mi->GetModelType() != MITYPE_VEHICLE && mi->GetModelType() != MITYPE_PED){
			CSimpleModelInfo *smi = (CSimpleModelInfo*)mi;

			// Set fading for some objects
			if(mi->IsSimple() && !smi->m_isBigBuilding){
				if(ms_aInfoForModel[streamId].m_flags & STREAMFLAGS_NOFADE)
					smi->m_alpha = 255;
				else
					smi->m_alpha = 0;
			}

			if(CanRemoveModel(streamId))
				ms_aInfoForModel[streamId].AddToList(&ms_startLoadedList);
		}
	}else if(streamId >= STREAM_OFFSET_TXD && streamId < STREAM_OFFSET_COL ||
	         streamId >= STREAM_OFFSET_ANIM){
		// Txd and anims
		if(CanRemoveModel(streamId))
			ms_aInfoForModel[streamId].AddToList(&ms_startLoadedList);
	}

	// Mark objects as loaded; no speculative jobs for this request need to
	// keep a reference to the archive or their per-request readiness markers.
	ms_aInfoForModel[streamId].m_loadState = STREAMSTATE_LOADED;
	CCustomModels::CancelStreamPrefetch(streamId);
#ifndef USE_CUSTOM_ALLOCATOR
	ms_memoryUsed += ms_aInfoForModel[streamId].GetCdSize() * CDSTREAM_SECTOR_SIZE;
#endif

	endTime = CTimer::GetCurrentTimeInCycles() / CTimer::GetCyclesPerMillisecond();
	timeDiff = endTime - startTime;
	if(timeDiff > 5)
		debug("%s (custom) took %d ms\n", GetObjectName(streamId), timeDiff);
}
#endif

// Load data previously read from disc
bool
CStreaming::ProcessLoadingChannel(int32 ch)
{
	int status;
	int i, id, cdsize;

	status = CdStreamGetStatus(ch);
	if(status != STREAM_NONE){
		// busy
		if(status != STREAM_READING && status != STREAM_WAITING){
			ms_channelError = ch;
			ms_channel[ch].state = CHANNELSTATE_ERROR;
			ms_channel[ch].status = status;
		}
		return false;
	}

	if(ms_channel[ch].state == CHANNELSTATE_STARTED){
		ms_channel[ch].state = CHANNELSTATE_IDLE;
		FinishLoadingLargeFile(&ms_pStreamingBuffer[ch][ms_channel[ch].offsets[0]*CDSTREAM_SECTOR_SIZE],
			ms_channel[ch].streamIds[0]);
		ms_channel[ch].streamIds[0] = -1;
	}else{
		ms_channel[ch].state = CHANNELSTATE_IDLE;
		for(i = 0; i < 4; i++){
			id = ms_channel[ch].streamIds[i];
			if(id == -1)
				continue;

			cdsize = ms_aInfoForModel[id].GetCdSize();
			// A queued id can name a model nothing registered - the native VC
			// IDEs are gone, so built-in ids the engine still asks for have no
			// model info. GetModelType reads a field at a fixed offset from the
			// pointer, so a nil here faults at that offset instead of standing
			// out as a null dereference.
			if(id < STREAM_OFFSET_TXD && CModelInfo::GetModelInfo(id) == nil){
				// Nothing to convert into; drop the request instead of
				// dereferencing the missing model below.
				ms_channel[ch].streamIds[i] = -1;
				continue;
			}
			CBaseModelInfo *channelModel = id < STREAM_OFFSET_TXD ? CModelInfo::GetModelInfo(id) : nil;
			if(id < STREAM_OFFSET_TXD && channelModel->GetModelType() == MITYPE_VEHICLE &&
			   ms_numVehiclesLoaded >= desiredNumVehiclesLoaded &&
			   !RemoveLoadedVehicle() &&
			   (CanRemoveModel(id) || GetAvailableVehicleSlot() == -1)){
				// can't load vehicle
				RemoveModel(id);
				if(!CanRemoveModel(id))
					ReRequestModel(id);
				else if(CTxdStore::GetNumRefs(CModelInfo::GetModelInfo(id)->GetTxdSlot()) == 0)
					RemoveTxd(CModelInfo::GetModelInfo(id)->GetTxdSlot());
			}else{
				MakeSpaceFor(cdsize * CDSTREAM_SECTOR_SIZE);
#ifdef CUSTOM_MODELS
				CUSTOM_LOG("stream channel %d: converting id=%d at slot %d\n", ch, id, i);
#endif
				ConvertBufferToObject(&ms_pStreamingBuffer[ch][ms_channel[ch].offsets[i]*CDSTREAM_SECTOR_SIZE],
					id);
#ifdef CUSTOM_MODELS
				CUSTOM_LOG("stream channel %d: conversion returned for id=%d, state=%d\n",
					ch, id, ms_aInfoForModel[id].m_loadState);
#endif
				if(ms_aInfoForModel[id].m_loadState == STREAMSTATE_STARTED){
					// queue for second part
					ms_channel[ch].state = CHANNELSTATE_STARTED;
					ms_channel[ch].offsets[0] = ms_channel[ch].offsets[i];
					ms_channel[ch].streamIds[0] = id;
					if(i != 0)
						ms_channel[ch].streamIds[i] = -1;
				}else
					ms_channel[ch].streamIds[i] = -1;
#ifdef CUSTOM_MODELS
				CUSTOM_LOG("stream channel %d: slot %d bookkeeping complete for id=%d\n",
					ch, i, id);
#endif
			}
		}
	}

	if(ms_bLoadingBigModel && ms_channel[ch].state != CHANNELSTATE_STARTED){
		ms_bLoadingBigModel = false;
		// reset channel 1 after loading a big model
		for(i = 0; i < 4; i++)
			ms_channel[1].streamIds[i] = -1;
		ms_channel[1].state = CHANNELSTATE_IDLE;
	}
#ifdef CUSTOM_MODELS
	CUSTOM_LOG("stream channel %d: processing complete\n", ch);
#endif

	return true;
}

void
CStreaming::RetryLoadFile(int32 ch)
{
	Const char *key;

	CPad::StopPadsShaking();

	if(ms_channel[ch].numTries >= 3){
		switch(ms_channel[ch].status){
		case STREAM_ERROR_NOCD: key = "NOCD"; break;
		case STREAM_ERROR_OPENCD: key = "OPENCD"; break;
		case STREAM_ERROR_WRONGCD: key = "WRONGCD"; break;
		default: key = "CDERROR"; break;
		}
		CHud::SetMessage(TheText.Get(key));
		CTimer::SetCodePause(true);
	}

	switch(ms_channel[ch].state){
	case CHANNELSTATE_ERROR:
		ms_channel[ch].numTries++;
		if (CdStreamGetStatus(ch) == STREAM_READING || CdStreamGetStatus(ch) == STREAM_WAITING) break;
	case CHANNELSTATE_IDLE:
		CdStreamRead(ch, ms_pStreamingBuffer[ch], ms_channel[ch].position, ms_channel[ch].size);
		ms_channel[ch].state = CHANNELSTATE_READING;
		ms_channel[ch].field24 = -600;
		break;
	case CHANNELSTATE_READING:
		if(ProcessLoadingChannel(ch)){
			ms_channelError = -1;
			CTimer::SetCodePause(false);
		}
		break;
	}
}

void
CStreaming::LoadRequestedModels(void)
{
	static int currentChannel = 0;

#if defined(CUSTOM_BPC_TEXDB) && defined(CUSTOM_MODELS)
	// Directly service already-prepared custom .bpc/.img TXDs and models on
	// GL3 without routing them through dummy 1-sector GTA3.IMG CdStreamRead
	// round-trips. Strictly bounded per frame to prevent frame-time spikes.
	if(ms_channelError == -1){
		const uint32 cpm = CTimer::GetCyclesPerMillisecond();
		const uint32 budgetStartMs = cpm ? (CTimer::GetCurrentTimeInCycles() / cpm) : 0;
		int customModelsLoaded = 0;
		int customVehModelsLoaded = 0;
		int customAsyncModelsLoaded = 0;
		int customTxdsLoaded = 0;
#ifdef ANDROID
		const int vehicleBudget = s_mobileVehReqBudget;
		const int asyncBudget = s_mobileAsyncReqBudget;
#else
		const int vehicleBudget = 1;
		const int asyncBudget = 3;
#endif
		const int maxTotalModels = vehicleBudget + asyncBudget;
		for(int pass = 0; pass < 24; pass++){
			if(cpm && customModelsLoaded > 0){
				uint32 nowMs = CTimer::GetCurrentTimeInCycles() / cpm;
				if((uint32)(nowMs - budgetStartMs) >= 4u)
					break;
			}
			if(customModelsLoaded >= maxTotalModels && ms_numPriorityRequests == 0)
				break;

			int chosenId = -1;
			for(int prioPass = 0; prioPass < 2 && chosenId == -1; prioPass++){
				const bool requirePrio = (prioPass == 0 && ms_numPriorityRequests != 0);
				int prefetched = 0;
				for(CStreamingInfo *si = ms_startRequestedList.m_next;
				    si != &ms_endRequestedList; si = si->m_next){
					int sid = (int)(si - ms_aInfoForModel);
					if(si->m_loadState != STREAMSTATE_INQUEUE)
						continue;
					if(requirePrio && !si->IsPriority())
						continue;
					if(sid >= STREAM_OFFSET_COL)
						continue;

					if(sid < STREAM_OFFSET_TXD){
						CBaseModelInfo *mi = CModelInfo::GetModelInfo(sid);
						if(!mi) continue;
						if(!si->IsPriority()){
							if(mi->GetModelType() == MITYPE_VEHICLE){
								if(customVehModelsLoaded >= vehicleBudget)
									continue;
							}else{
								if(customAsyncModelsLoaded >= asyncBudget)
									continue;
							}
						}
						int missingTxd = -1;
						int txdId = mi->GetTxdSlot();
						if(txdId >= 0 && TxdNotLoaded(txdId)){
							missingTxd = txdId;
						}else if(txdId >= 0){
							for(int p = CTxdStore::GetParentTxdSlot(txdId), depth = 0;
							    p >= 0 && depth < 8;
							    p = CTxdStore::GetParentTxdSlot(p), depth++){
								bool streamable = ms_aInfoForModel[p + STREAM_OFFSET_TXD].GetCdSize() > 0 ||
								                  CCustomModels::CanServe(p + STREAM_OFFSET_TXD);
								if(streamable && CTxdStore::GetSlot(p) && CTxdStore::GetSlot(p)->texDict == nil){
									missingTxd = p;
									break;
								}
							}
						}
						if(missingTxd >= 0){
							int txdSid = missingTxd + STREAM_OFFSET_TXD;
							if(ms_aInfoForModel[txdSid].m_loadState == STREAMSTATE_INQUEUE &&
							   CCustomModels::CanServe(txdSid) &&
							   CCustomModels::IsStreamPrepared(txdSid, false)){
								chosenId = txdSid;
								break;
							}
							if(ms_aInfoForModel[txdSid].m_loadState == STREAMSTATE_NOTLOADED)
								RequestTxd(missingTxd, si->m_flags & STREAMFLAGS_PRIORITY);
							continue;
						}
						int animId = mi->GetAnimFileIndex();
						if(AnimNotLoaded(animId)){
							int animSid = animId + STREAM_OFFSET_ANIM;
							if(ms_aInfoForModel[animSid].m_loadState == STREAMSTATE_NOTLOADED)
								RequestAnim(animId, si->m_flags & STREAMFLAGS_PRIORITY);
							continue;
						}
					}else if(sid >= STREAM_OFFSET_TXD && sid < STREAM_OFFSET_COL){
						int txdId = sid - STREAM_OFFSET_TXD;
						int missingParent = -1;
						for(int p = CTxdStore::GetParentTxdSlot(txdId), depth = 0;
						    p >= 0 && depth < 8;
						    p = CTxdStore::GetParentTxdSlot(p), depth++){
							bool streamable = ms_aInfoForModel[p + STREAM_OFFSET_TXD].GetCdSize() > 0 ||
							                  CCustomModels::CanServe(p + STREAM_OFFSET_TXD);
							if(streamable && CTxdStore::GetSlot(p) && CTxdStore::GetSlot(p)->texDict == nil){
								missingParent = p;
								break;
							}
						}
						if(missingParent >= 0){
							int pSid = missingParent + STREAM_OFFSET_TXD;
							if(ms_aInfoForModel[pSid].m_loadState == STREAMSTATE_INQUEUE &&
							   CCustomModels::CanServe(pSid) &&
							   CCustomModels::IsStreamPrepared(pSid, false)){
								chosenId = pSid;
								break;
							}
							if(ms_aInfoForModel[pSid].m_loadState == STREAMSTATE_NOTLOADED)
								RequestTxd(missingParent, si->m_flags & STREAMFLAGS_PRIORITY);
							continue;
						}
					}

					if(!CCustomModels::CanServe(sid))
						continue;
					if(!CCustomModels::IsStreamPrepared(sid, false)){
						if(prefetched < 16){
							CCustomModels::PrefetchStream(sid);
							prefetched++;
						}
						continue;
					}
					chosenId = sid;
					break;
				}
			}

			if(chosenId == -1)
				break;

			const bool isTxd = (chosenId >= STREAM_OFFSET_TXD && chosenId < STREAM_OFFSET_COL);
			const bool isVehModel = (!isTxd && chosenId < STREAM_OFFSET_TXD &&
			                         CModelInfo::GetModelInfo(chosenId) &&
			                         CModelInfo::GetModelInfo(chosenId)->GetModelType() == MITYPE_VEHICLE);
			ms_aInfoForModel[chosenId].m_loadState = STREAMSTATE_READING;
			ms_aInfoForModel[chosenId].RemoveFromList();
			DecrementRef(chosenId);
			LoadCustomFile(chosenId);
			if(isTxd){
				if(++customTxdsLoaded >= 32 && customModelsLoaded > 0)
					break;
			}else{
				customModelsLoaded++;
				if(isVehModel)
					customVehModelsLoaded++;
				else
					customAsyncModelsLoaded++;
			}
		}
	}
#endif

	// We can't read with channel 1 while channel 0 is using its buffer
	if(ms_bLoadingBigModel)
		currentChannel = 0;

	// We have data, load
	if(ms_channel[currentChannel].state == CHANNELSTATE_READING ||
	   ms_channel[currentChannel].state == CHANNELSTATE_STARTED)
		ProcessLoadingChannel(currentChannel);

	if(ms_channelError == -1){
		// Channel is idle, read more data
		if(ms_channel[currentChannel].state == CHANNELSTATE_IDLE)
			RequestModelStream(currentChannel);
		// Switch channel
		if(ms_channel[currentChannel].state != CHANNELSTATE_STARTED)
			currentChannel = 1 - currentChannel;
	}
}


// Let's load models in 4 threads; when one of them becomes idle, process the file, and fill thread with another file. Unfortunately processing models are still single-threaded.
// Currently only supported on POSIX streamer.
// WIP - some files are loaded swapped (CdStreamPosix problem?)
#if 0 //def ONE_THREAD_PER_CHANNEL
void
CStreaming::LoadAllRequestedModels(bool priority)
{
	static bool bInsideLoadAll = false;
	int imgOffset, streamId, status;
	int i;
	uint32 posn, size;

	if(bInsideLoadAll)
		return;
	bInsideLoadAll = true;

	FlushChannels();
	imgOffset = GetCdImageOffset(CdStreamGetLastPosn());

	int streamIds[ARRAY_SIZE(ms_pStreamingBuffer)];
	int streamSizes[ARRAY_SIZE(ms_pStreamingBuffer)];
	int streamPoses[ARRAY_SIZE(ms_pStreamingBuffer)];
	int readOrder[4] = {-1}; // Channel IDs ordered by read time
	int readI = 0;
	int processI = 0;
	bool first = true;

	// All those "first" checks are because of variables aren't initialized in first pass.

	while (true) {
		for (int i=0; i<ARRAY_SIZE(ms_pStreamingBuffer); i++) {

			// Channel has file to load
			if (!first && streamIds[i] != -1) {
				continue;
			}

			if(ms_endRequestedList.m_prev != &ms_startRequestedList){
				streamId = GetNextFileOnCd(0, priority);
				if(streamId == -1){
					streamIds[i] = -1;
					break;
				}

				if (ms_aInfoForModel[streamId].GetCdPosnAndSize(posn, size)) {
					streamIds[i] = -1;

					// Big file, needs 2 buffer
					if (size > (uint32)ms_streamingBufferSize) {
						if (i + 1 == ARRAY_SIZE(ms_pStreamingBuffer))
							break;
						else if (!first && streamIds[i+1] != -1)
							continue;

					} else {
						// Buffer of current channel is part of a "big file", pass
						if (i != 0 && streamIds[i-1] != -1 && streamSizes[i-1] > (uint32)ms_streamingBufferSize)
							continue;
					}
					ms_aInfoForModel[streamId].RemoveFromList();
					DecrementRef(streamId);

					streamIds[i] = streamId;
					streamSizes[i] = size;
					streamPoses[i] = posn;

					if (!first)
						assert(readOrder[readI] == -1);

					//printf("read: order %d, ch %d, id %d, size %d\n", readI, i, streamId, size);

					CdStreamRead(i, ms_pStreamingBuffer[i], imgOffset+posn, size);
					readOrder[readI] = i;
					if (first && readI+1 != ARRAY_SIZE(readOrder))
						readOrder[readI+1] = -1;

					readI = (readI + 1) % ARRAY_SIZE(readOrder);
				} else {
					ms_aInfoForModel[streamId].RemoveFromList();
					DecrementRef(streamId);

					ms_aInfoForModel[streamId].m_loadState = STREAMSTATE_LOADED;
					streamIds[i] = -1;
				}
			} else {
				streamIds[i] = -1;
				break;
			}
		}

		first = false;
		int nextChannel = readOrder[processI];

		// Now start processing
		if (nextChannel == -1 || streamIds[nextChannel] == -1)
			break;

		//printf("process: order %d, ch %d, id %d\n", processI, nextChannel, streamIds[nextChannel]);

		// Try again on error
		while (CdStreamSync(nextChannel) != STREAM_NONE) {
			CdStreamRead(nextChannel, ms_pStreamingBuffer[nextChannel], imgOffset+streamPoses[nextChannel], streamSizes[nextChannel]);
		}
		ms_aInfoForModel[streamIds[nextChannel]].m_loadState = STREAMSTATE_READING;

		MakeSpaceFor(streamSizes[nextChannel] * CDSTREAM_SECTOR_SIZE);
		ConvertBufferToObject(ms_pStreamingBuffer[nextChannel], streamIds[nextChannel]);
		if(ms_aInfoForModel[streamIds[nextChannel]].m_loadState == STREAMSTATE_STARTED)
			FinishLoadingLargeFile(ms_pStreamingBuffer[nextChannel], streamIds[nextChannel]);

		if(streamIds[nextChannel] < STREAM_OFFSET_TXD){
			// A slot without a model info is dropped before it gets here and by
			// ConvertBufferToObject after it, so this is normally non-nil; the
			// test keeps the unusual case from turning into a nil dereference.
			CBaseModelInfo *info = CModelInfo::GetModelInfo(streamIds[nextChannel]);
			if(info && info->IsSimple())
				((CSimpleModelInfo*)info)->m_alpha = 255;
		}
		streamIds[nextChannel] = -1;
		readOrder[processI] = -1;
		processI = (processI + 1) % ARRAY_SIZE(readOrder);
	}

	ms_bLoadingBigModel = false;
	for(i = 0; i < 4; i++){
		ms_channel[1].streamIds[i] = -1;
		ms_channel[1].offsets[i] = -1;
	}
	ms_channel[1].state = CHANNELSTATE_IDLE;
	bInsideLoadAll = false;
}
#else
#if defined(ANDROID) && defined(RW_GL3) && defined(LIBRW_SDL2)
void psPumpLoadingEvents(void);
#endif

void
CStreaming::LoadAllRequestedModels(bool priority)
{
#ifdef CUSTOM_MODELS
	void *callerAddress = STREAMING_CALLER_ADDRESS();
#endif
	static bool bInsideLoadAll = false;
	int imgOffset, streamId, status;
	int i;
	uint32 posn, size;

	int numRequests = 4*ms_numModelsRequested;
	int traceAfterAnimation = 0;
	bool sawAnimation = false;

	if(bInsideLoadAll)
		return;
	bInsideLoadAll = true;
#if defined(CUSTOM_BPC_TEXDB) && defined(CUSTOM_MODELS)
	CCustomModels::ScopedBlockingLoad blockingLoadScope;
	int pumpCounter = 0;
#endif

	if(priority)
		numRequests = ms_numPriorityRequests;

	FlushChannels();
	imgOffset = GetCdImageOffset(CdStreamGetLastPosn());

#if defined(CUSTOM_BPC_TEXDB) && defined(CUSTOM_MODELS)
	for(CStreamingInfo *queued = ms_startRequestedList.m_next;
	    queued != &ms_endRequestedList; queued = queued->m_next)
		CCustomModels::PrefetchStream(queued - ms_aInfoForModel, priority);
#endif

	while(ms_endRequestedList.m_prev != &ms_startRequestedList && numRequests > 0){
		bool traceIteration = traceAfterAnimation > 0;
		if(traceIteration)
			CUSTOM_LOG("stream single: checking next request, remaining=%d\n", numRequests);
		numRequests--;
#if defined(ANDROID) && defined(RW_GL3) && defined(LIBRW_SDL2)
		if((++pumpCounter & 31) == 0)
			psPumpLoadingEvents();
#endif
#if defined(CUSTOM_MODELS) && !defined(CUSTOM_BPC_TEXDB)
		// Unlike normal per-frame streaming, this entry point deliberately
		// waits for scripted/startup requests. Never let a still-queued CPU
		// asset be mistaken for an empty file by GetNextFileOnCd.
		for(CStreamingInfo *queued = ms_startRequestedList.m_next;
		    queued != &ms_endRequestedList; queued = queued->m_next)
			CCustomModels::IsStreamPrepared(queued - ms_aInfoForModel, true);
#endif
		streamId = GetNextFileOnCd(0, priority);
		if(streamId == -1){
			if(traceIteration)
				CUSTOM_LOG("stream single: no next request\n");
			break;
		}
		if(streamId >= STREAM_OFFSET_ANIM){
			traceAfterAnimation = 3;
			sawAnimation = true;
			CUSTOM_LOG("stream single: selected animation id=%d name=%s\n", streamId, GetObjectName(streamId));
		}else if(traceIteration)
			CUSTOM_LOG("stream single: selected id=%d name=%s after animation\n", streamId, GetObjectName(streamId));

		ms_aInfoForModel[streamId].RemoveFromList();
		ms_channel[0].streamIds[0] = streamId;
		DecrementRef(streamId);
		if(streamId >= STREAM_OFFSET_ANIM || traceIteration)
			CUSTOM_LOG("stream single: request dequeued id=%d\n", streamId);

		if(ms_aInfoForModel[streamId].GetCdPosnAndSize(posn, size)){
#if defined(CUSTOM_BPC_TEXDB) && defined(CUSTOM_MODELS)
			if(!CCustomModels::CanServe(streamId)){
				do
					status = CdStreamRead(0, ms_pStreamingBuffer[0], imgOffset+posn, size);
				while(CdStreamSync(0) || status == STREAM_NONE);
			}
#else
			do
				status = CdStreamRead(0, ms_pStreamingBuffer[0], imgOffset+posn, size);
			while(CdStreamSync(0) || status == STREAM_NONE);
#endif
			ms_aInfoForModel[streamId].m_loadState = STREAMSTATE_READING;
			if(streamId >= STREAM_OFFSET_ANIM || traceIteration)
				CUSTOM_LOG("stream single: read complete id=%d sectors=%u\n", streamId, size);

			MakeSpaceFor(size * CDSTREAM_SECTOR_SIZE);
			if(streamId >= STREAM_OFFSET_ANIM || traceIteration)
				CUSTOM_LOG("stream single: space ready id=%d\n", streamId);
			ConvertBufferToObject(ms_pStreamingBuffer[0], streamId);
			if(streamId >= STREAM_OFFSET_ANIM || traceIteration)
				CUSTOM_LOG("stream single: conversion returned id=%d state=%d\n", streamId, ms_aInfoForModel[streamId].m_loadState);
			if(ms_aInfoForModel[streamId].m_loadState == STREAMSTATE_STARTED)
				FinishLoadingLargeFile(ms_pStreamingBuffer[0], streamId);

			if(streamId < STREAM_OFFSET_TXD){
				CBaseModelInfo *info = CModelInfo::GetModelInfo(streamId);
				if(info && info->IsSimple())
					((CSimpleModelInfo*)info)->m_alpha = 255;
			}
		}else{
			// empty
			ms_aInfoForModel[streamId].m_loadState = STREAMSTATE_LOADED;
		}
		if(streamId >= STREAM_OFFSET_ANIM || traceIteration)
			CUSTOM_LOG("stream single: iteration complete id=%d\n", streamId);
		if(traceAfterAnimation > 0)
			traceAfterAnimation--;
	}
	if(sawAnimation)
		CUSTOM_LOG("stream single: request loop finished, remaining=%d\n", numRequests);

	ms_bLoadingBigModel = false;
	for(i = 0; i < 4; i++){
		ms_channel[1].streamIds[i] = -1;
		ms_channel[1].offsets[i] = -1;
	}
	ms_channel[1].state = CHANNELSTATE_IDLE;
	bInsideLoadAll = false;
	if(sawAnimation)
		CUSTOM_LOG("stream single: LoadAllRequestedModels returning; caller=%p\n", callerAddress);
}
#endif
#undef STREAMING_CALLER_ADDRESS

void
CStreaming::FlushChannels(void)
{
	if(ms_channel[1].state == CHANNELSTATE_STARTED)
		ProcessLoadingChannel(1);

	if(ms_channel[0].state == CHANNELSTATE_READING){
		CdStreamSync(0);
		ProcessLoadingChannel(0);
	}
	if(ms_channel[0].state == CHANNELSTATE_STARTED)
		ProcessLoadingChannel(0);

	if(ms_channel[1].state == CHANNELSTATE_READING){
		CdStreamSync(1);
		ProcessLoadingChannel(1);
	}
	if(ms_channel[1].state == CHANNELSTATE_STARTED)
		ProcessLoadingChannel(1);
}

void
CStreaming::FlushRequestList(void)
{
	CStreamingInfo *si, *next;

	for(si = ms_startRequestedList.m_next; si != &ms_endRequestedList; si = next){
		next = si->m_next;
		RemoveModel(si - ms_aInfoForModel);
	}
#ifdef FLUSHABLE_STREAMING
	if(ms_channel[0].state == CHANNELSTATE_READING) {
		flushStream[0] = 1;
	}
	if(ms_channel[1].state == CHANNELSTATE_READING) {
		flushStream[1] = 1;
	}
#endif
	FlushChannels();
}


void
CStreaming::ImGonnaUseStreamingMemory(void)
{
	PUSH_MEMID(MEMID_STREAM);
}

void
CStreaming::IHaveUsedStreamingMemory(void)
{
	POP_MEMID();
	UpdateMemoryUsed();
}

void
CStreaming::UpdateMemoryUsed(void)
{
#ifdef USE_CUSTOM_ALLOCATOR
	ms_memoryUsed =
		gMainHeap.GetMemoryUsed(MEMID_STREAM) +
		gMainHeap.GetMemoryUsed(MEMID_STREAM_MODELS) +
		gMainHeap.GetMemoryUsed(MEMID_STREAM_TEXUTRES) +
		gMainHeap.GetMemoryUsed(MEMID_STREAM_COLLISION) +
		gMainHeap.GetMemoryUsed(MEMID_STREAM_ANIMATION);
#endif
}

#define STREAM_DIST 80.0f

void
CStreaming::AddModelsToRequestList(const CVector &pos, int32 flags)
{
	float xmin, xmax, ymin, ymax;
	int ixmin, ixmax, iymin, iymax;
	int ix, iy;
	int dx, dy, d;
	CSector *sect;

	xmin = pos.x - STREAM_DIST;
	ymin = pos.y - STREAM_DIST;
	xmax = pos.x + STREAM_DIST;
	ymax = pos.y + STREAM_DIST;

	ixmin = CWorld::GetSectorIndexX(xmin);
	ixmax = CWorld::GetSectorIndexX(xmax);
	iymin = CWorld::GetSectorIndexY(ymin);
	iymax = CWorld::GetSectorIndexY(ymax);

	CWorld::AdvanceCurrentScanCode();

	for(iy = iymin; iy <= iymax; iy++){
		dy = iy - CWorld::GetSectorIndexY(pos.y);
		for(ix = ixmin; ix <= ixmax; ix++){

			if(CRenderer::m_loadingPriority && ms_numModelsRequested > 5)
				return;

			dx = ix - CWorld::GetSectorIndexX(pos.x);
			d = dx*dx + dy*dy;
			sect = CWorld::GetSector(ix, iy);
			if(d <= 0){
				ProcessEntitiesInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS], flags);
				ProcessEntitiesInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS_OVERLAP], flags);
				ProcessEntitiesInSectorList(sect->m_lists[ENTITYLIST_OBJECTS], flags);
				ProcessEntitiesInSectorList(sect->m_lists[ENTITYLIST_DUMMIES], flags);
			}else if(d <= 3*3){
				ProcessEntitiesInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS], pos.x, pos.y, xmin, ymin, xmax, ymax, flags);
				ProcessEntitiesInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS_OVERLAP], pos.x, pos.y, xmin, ymin, xmax, ymax, flags);
				ProcessEntitiesInSectorList(sect->m_lists[ENTITYLIST_OBJECTS], pos.x, pos.y, xmin, ymin, xmax, ymax, flags);
				ProcessEntitiesInSectorList(sect->m_lists[ENTITYLIST_DUMMIES], pos.x, pos.y, xmin, ymin, xmax, ymax, flags);
			}
		}
	}
}

void
CStreaming::ProcessEntitiesInSectorList(CPtrList &list, float x, float y, float xmin, float ymin, float xmax, float ymax, int32 flags)
{
	CPtrNode *node;
	CEntity *e;
	float lodDistSq;
	CVector2D pos;

	for(node = list.first; node; node = node->next){
		e = (CEntity*)node->item;

		if(e->m_scanCode == CWorld::GetCurrentScanCode())
			continue;

		e->m_scanCode = CWorld::GetCurrentScanCode();
		if(!e->bStreamingDontDelete && IsAreaVisible(e->m_area) && !e->bDontStream && e->bIsVisible){
			CTimeModelInfo *mi = (CTimeModelInfo*)CModelInfo::GetModelInfo(e->GetModelIndex());
			if (mi->GetModelType() != MITYPE_TIME || CClock::GetIsTimeInRange(mi->GetTimeOn(), mi->GetTimeOff())) {
				lodDistSq = sq(mi->GetLargestLodDistance());
				lodDistSq = Min(lodDistSq, sq(STREAM_DIST));
				pos = CVector2D(e->GetPosition());
				if(xmin < pos.x && pos.x < xmax &&
				   ymin < pos.y && pos.y < ymax &&
				   (CVector2D(x, y) - pos).MagnitudeSqr() < lodDistSq)
					RequestModel(e->GetModelIndex(), flags);
			}
		}
	}
}

void
CStreaming::ProcessEntitiesInSectorList(CPtrList &list, int32 flags)
{
	CPtrNode *node;
	CEntity *e;

	for(node = list.first; node; node = node->next){
		e = (CEntity*)node->item;

		if(e->m_scanCode == CWorld::GetCurrentScanCode())
			continue;

		e->m_scanCode = CWorld::GetCurrentScanCode();
		if(!e->bStreamingDontDelete && IsAreaVisible(e->m_area) && !e->bDontStream && e->bIsVisible){
			CTimeModelInfo *mi = (CTimeModelInfo*)CModelInfo::GetModelInfo(e->GetModelIndex());
			if (mi->GetModelType() != MITYPE_TIME || CClock::GetIsTimeInRange(mi->GetTimeOn(), mi->GetTimeOff()))
				RequestModel(e->GetModelIndex(), flags);
		}
	}
}

void
CStreaming::DeleteFarAwayRwObjects(const CVector &pos)
{
	int posx, posy;
	int x, y;
	int r, i;
	CSector *sect;

	posx = CWorld::GetSectorIndexX(pos.x);
	posy = CWorld::GetSectorIndexY(pos.y);
	// A teleport should evict old RW instances once, not step through every
	// intervening sector. Models remain streamable on the next visible frame.
	if((int64)posx - ms_oldSectorX > 30 || (int64)ms_oldSectorX - posx > 30 ||
	   (int64)posy - ms_oldSectorY > 30 || (int64)ms_oldSectorY - posy > 30){
		DeleteAllRwObjects();
		ms_oldSectorX = posx;
		ms_oldSectorY = posy;
		return;
	}

	// Move oldSectorX/Y to new sector and delete RW objects in its "wake" for every step:
	// O is the old sector, <- is the direction in which we move it,
	// X are the sectors we delete RW objects from (except we go up to 10)
	//            X
	//          X X
	//        X X X
	//        X X X
	// <- O   X X X
	//        X X X
	//        X X X
	//          X X
	//            X

	while(posx != ms_oldSectorX){
		if(posx < ms_oldSectorX){
			for(r = 2; r <= 10; r++){
				x = ms_oldSectorX + r;

				for(i = -r; i <= r; i++){
					y = ms_oldSectorY + i;

					sect = CWorld::GetSector(x, y);
					DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS]);
					DeleteRwObjectsInOverlapSectorList(sect->m_lists[ENTITYLIST_BUILDINGS_OVERLAP], ms_oldSectorX, ms_oldSectorY);
					DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_OBJECTS]);
					DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_DUMMIES]);
				}
			}
			ms_oldSectorX--;
		}else{
			for(r = 2; r <= 10; r++){
				x = ms_oldSectorX - r;

				for(i = -r; i <= r; i++){
					y = ms_oldSectorY + i;

					sect = CWorld::GetSector(x, y);
					DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS]);
					DeleteRwObjectsInOverlapSectorList(sect->m_lists[ENTITYLIST_BUILDINGS_OVERLAP], ms_oldSectorX, ms_oldSectorY);
					DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_OBJECTS]);
					DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_DUMMIES]);
				}
			}
			ms_oldSectorX++;
		}
	}

	while(posy != ms_oldSectorY){
		if(posy < ms_oldSectorY){
			for(r = 2; r <= 10; r++){
				y = ms_oldSectorY + r;

				for(i = -r; i <= r; i++){
					x = ms_oldSectorX + i;

					sect = CWorld::GetSector(x, y);
					DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS]);
					DeleteRwObjectsInOverlapSectorList(sect->m_lists[ENTITYLIST_BUILDINGS_OVERLAP], ms_oldSectorX, ms_oldSectorY);
					DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_OBJECTS]);
					DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_DUMMIES]);
				}
			}
			ms_oldSectorY--;
		}else{
			for(r = 2; r <= 10; r++){
				y = ms_oldSectorY - r;

				for(i = -r; i <= r; i++){
					x = ms_oldSectorX + i;

					sect = CWorld::GetSector(x, y);
					DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS]);
					DeleteRwObjectsInOverlapSectorList(sect->m_lists[ENTITYLIST_BUILDINGS_OVERLAP], ms_oldSectorX, ms_oldSectorY);
					DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_OBJECTS]);
					DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_DUMMIES]);
				}
			}
			ms_oldSectorY++;
		}
	}
}

void
CStreaming::DeleteAllRwObjects(void)
{
	CWorld::ForEachAllocatedSector([](CSector *sect) {
		DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS]);
		DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS_OVERLAP]);
		DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_OBJECTS]);
		DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_OBJECTS_OVERLAP]);
		DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_DUMMIES]);
		DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_DUMMIES_OVERLAP]);
	});
}

void
CStreaming::DeleteRwObjectsAfterDeath(const CVector &pos)
{
	int ix = CWorld::GetSectorIndexX(pos.x);
	int iy = CWorld::GetSectorIndexY(pos.y);
	for(int x = 0; x < NUMSECTORS_X; x++)
		for(int y = 0; y < NUMSECTORS_Y; y++)
			if(Abs(ix - x) > 3.0f && Abs(iy - y) > 3.0f){
				CSector *sect = CWorld::GetSector(x, y);
				DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS]);
				DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS_OVERLAP]);
				DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_OBJECTS]);
				DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_OBJECTS_OVERLAP]);
				DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_DUMMIES]);
				DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_DUMMIES_OVERLAP]);
			}
	for(const auto &entry : CWorld::GetExtraSectors()){
		int x = entry.first.first, y = entry.first.second;
		if(Abs(ix - x) <= 3.0f || Abs(iy - y) <= 3.0f) continue;
		CSector *sect = CWorld::GetSector(x, y);
		DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS]);
		DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS_OVERLAP]);
		DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_OBJECTS]);
		DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_OBJECTS_OVERLAP]);
		DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_DUMMIES]);
		DeleteRwObjectsInSectorList(sect->m_lists[ENTITYLIST_DUMMIES_OVERLAP]);
	}
}

void
CStreaming::DeleteRwObjectsBehindCamera(size_t mem)
{
	int ix, iy;
	int x, y;
	int xmin, xmax, ymin, ymax;
	int inc;
	CSector *sect;

	if(ms_memoryUsed < mem)
		return;

#ifdef CUSTOM_MODELS
	// Linked BR LODs are VC big buildings, which live outside the ordinary
	// sector lists and have bStreamingDontDelete set. They must not pin their
	// RW clones (or their streamed models) behind the camera under pressure.
	// Leave stock big buildings alone and keep on-screen custom LODs intact.
	for(int level = 0; level < NUM_LEVELS; level++) {
		for(CPtrNode *node = CWorld::GetBigBuildingList((eLevelName)level).first;
		    node; node = node->next) {
			CEntity *e = (CEntity *)node->item;
			int id = e->GetModelIndex();
			if(!CCustomWorld::OwnsModelSlot(id) || !e->bStreamBIGBuilding ||
			   !e->m_rwObject || e->bImBeingRendered || e->GetIsOnScreen()) continue;
			e->DeleteRwObject();
			CBaseModelInfo *lodInfo = CModelInfo::GetModelInfo(id);
			if(lodInfo && lodInfo->GetNumRefs() == 0 &&
			   CanRemoveModel(id) && ms_aInfoForModel[id].m_loadState == STREAMSTATE_LOADED)
				RemoveModel(id);
			if(ms_memoryUsed < mem) return;
		}
	}
#endif

	ix = CWorld::GetSectorIndexX(TheCamera.GetPosition().x);
	iy = CWorld::GetSectorIndexY(TheCamera.GetPosition().y);

	if(Abs(TheCamera.GetForward().x) > Abs(TheCamera.GetForward().y)){
		// looking west/east

		ymin = iy - 10;
		ymax = iy + 10;
		assert(ymin <= ymax);

		// Delete a block of sectors that we know is behind the camera
		if(TheCamera.GetForward().x > 0.0f){
			// looking east
			xmax = ix - 2;
			xmin = ix - 10;
			inc = 1;
		}else{
			// looking west
			xmax = ix + 2;
			xmin = ix + 10;
			inc = -1;
		}
		for(y = ymin; y <= ymax; y++){
			for(x = xmin; x != xmax; x += inc){
				sect = CWorld::GetSector(x, y);
				if(DeleteRwObjectsBehindCameraInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS], mem) ||
				   DeleteRwObjectsBehindCameraInSectorList(sect->m_lists[ENTITYLIST_DUMMIES], mem) ||
				   DeleteRwObjectsBehindCameraInSectorList(sect->m_lists[ENTITYLIST_OBJECTS], mem))
					return;
			}
		}

		
		while(RemoveLoadedZoneModel())
			if(ms_memoryUsed < mem)
				return;

		// Now a block that intersects with the camera's frustum
		if(TheCamera.GetForward().x > 0.0f){
			// looking east
			xmax = ix + 10;
			xmin = ix - 2;
			inc = 1;
		}else{
			// looking west
			xmax = ix - 10;
			xmin = ix + 2;
			inc = -1;
		}
		for(y = ymin; y <= ymax; y++){
			for(x = xmin; x != xmax; x += inc){
				sect = CWorld::GetSector(x, y);
				if(DeleteRwObjectsNotInFrustumInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS], mem) ||
				   DeleteRwObjectsNotInFrustumInSectorList(sect->m_lists[ENTITYLIST_DUMMIES], mem) ||
				   DeleteRwObjectsNotInFrustumInSectorList(sect->m_lists[ENTITYLIST_OBJECTS], mem))
					return;
			}
		}

		// As last resort, delete objects from the last step more aggressively
		for(y = ymin; y <= ymax; y++){
			for(x = xmax; x != xmin; x -= inc){
				sect = CWorld::GetSector(x, y);
				if(DeleteRwObjectsBehindCameraInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS], mem) ||
				   DeleteRwObjectsBehindCameraInSectorList(sect->m_lists[ENTITYLIST_DUMMIES], mem) ||
				   DeleteRwObjectsBehindCameraInSectorList(sect->m_lists[ENTITYLIST_OBJECTS], mem))
					return;
			}
		}
	}else{
		// looking north/south

		xmin = ix - 10;
		xmax = ix + 10;
		assert(xmin <= xmax);

		// Delete a block of sectors that we know is behind the camera
		if(TheCamera.GetForward().y > 0.0f){
			// looking north
			ymax = iy - 2;
			ymin = iy - 10;
			inc = 1;
		}else{
			// looking south
			ymax = iy + 2;
			ymin = iy + 10;
			inc = -1;
		}
		for(x = xmin; x <= xmax; x++){
			for(y = ymin; y != ymax; y += inc){
				sect = CWorld::GetSector(x, y);
				if(DeleteRwObjectsBehindCameraInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS], mem) ||
				   DeleteRwObjectsBehindCameraInSectorList(sect->m_lists[ENTITYLIST_DUMMIES], mem) ||
				   DeleteRwObjectsBehindCameraInSectorList(sect->m_lists[ENTITYLIST_OBJECTS], mem))
					return;
			}
		}

		while(RemoveLoadedZoneModel())
			if(ms_memoryUsed < mem)
				return;

		// Now a block that intersects with the camera's frustum
		if(TheCamera.GetForward().y > 0.0f){
			// looking north
			ymax = iy + 10;
			ymin = iy - 2;
			inc = 1;
		}else{
			// looking south
			ymax = iy - 10;
			ymin = iy + 2;
			inc = -1;
		}
		for(x = xmin; x <= xmax; x++){
			for(y = ymin; y != ymax; y += inc){
				sect = CWorld::GetSector(x, y);
				if(DeleteRwObjectsNotInFrustumInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS], mem) ||
				   DeleteRwObjectsNotInFrustumInSectorList(sect->m_lists[ENTITYLIST_DUMMIES], mem) ||
				   DeleteRwObjectsNotInFrustumInSectorList(sect->m_lists[ENTITYLIST_OBJECTS], mem))
					return;
			}
		}

// this is gone in mobile together with RemoveReferencedTxds
//		if(RemoveReferencedTxds(mem))
//			return;

		// As last resort, delete objects from the last step more aggressively
		for(x = xmin; x <= xmax; x++){
			for(y = ymax; y != ymin; y -= inc){
				sect = CWorld::GetSector(x, y);
				if(DeleteRwObjectsBehindCameraInSectorList(sect->m_lists[ENTITYLIST_BUILDINGS], mem) ||
				   DeleteRwObjectsBehindCameraInSectorList(sect->m_lists[ENTITYLIST_DUMMIES], mem) ||
				   DeleteRwObjectsBehindCameraInSectorList(sect->m_lists[ENTITYLIST_OBJECTS], mem))
					return;
			}
		}
	}

	while(ms_memoryUsed >= mem && RemoveLeastUsedModel(0));
}

void
CStreaming::DeleteRwObjectsInSectorList(CPtrList &list)
{
	CPtrNode *node;
	CEntity *e;

	for(node = list.first; node; node = node->next){
		e = (CEntity*)node->item;
		if(!e->bStreamingDontDelete && !e->bImBeingRendered)
			e->DeleteRwObject();
	}
}

void
CStreaming::DeleteRwObjectsInOverlapSectorList(CPtrList &list, int32 x, int32 y)
{
	CPtrNode *node;
	CEntity *e;

	for(node = list.first; node; node = node->next){
		e = (CEntity*)node->item;
		if(e->m_rwObject && !e->bStreamingDontDelete && !e->bImBeingRendered){
			// Now this is pretty weird...
			if(Abs(CWorld::GetSectorIndexX(e->GetPosition().x) - x) >= 1.6f)
//			{
				e->DeleteRwObject();
//				return;		// BUG?
//			}
			else	// FIX?
			if(Abs(CWorld::GetSectorIndexY(e->GetPosition().y) - y) >= 1.6f)
				e->DeleteRwObject();
		}
	}
}

bool
CStreaming::DeleteRwObjectsBehindCameraInSectorList(CPtrList &list, size_t mem)
{
	CPtrNode *node;
	CEntity *e;

	for(node = list.first; node; node = node->next){
		e = (CEntity*)node->item;
		if(!e->bStreamingDontDelete && !e->bImBeingRendered &&
		   e->m_rwObject && ms_aInfoForModel[e->GetModelIndex()].m_next &&
		   FindPlayerPed()->m_pCurSurface != e){
			e->DeleteRwObject();
			if (CModelInfo::GetModelInfo(e->GetModelIndex())->GetNumRefs() == 0) {
				RemoveModel(e->GetModelIndex());
				if(ms_memoryUsed < mem)
					return true;
			}
		}
	}
	return false;
}

bool
CStreaming::DeleteRwObjectsNotInFrustumInSectorList(CPtrList &list, size_t mem)
{
	CPtrNode *node;
	CEntity *e;

	for(node = list.first; node; node = node->next){
		e = (CEntity*)node->item;
		if(!e->bStreamingDontDelete && !e->bImBeingRendered &&
		   e->m_rwObject && (!e->IsVisible() || e->bOffscreen) && ms_aInfoForModel[e->GetModelIndex()].m_next){
			e->DeleteRwObject();
			if (CModelInfo::GetModelInfo(e->GetModelIndex())->GetNumRefs() == 0) {
				RemoveModel(e->GetModelIndex());
				if(ms_memoryUsed < mem)
					return true;
			}
		}
	}
	return false;
}

void
CStreaming::MakeSpaceFor(int32 size)
{
#ifdef FIX_BUGS
#define MB (1024 * 1024)
	if(ms_memoryAvailable == 0) {
		extern size_t _dwMemAvailPhys;
		ms_memoryAvailable = (_dwMemAvailPhys - 10 * MB) / 2;
		if(ms_memoryAvailable < 65 * MB) ms_memoryAvailable = 65 * MB;
	}
#undef MB
#endif
	while(ms_memoryUsed >= ms_memoryAvailable - size)
		if(!RemoveLeastUsedModel(STREAMFLAGS_20)){
			DeleteRwObjectsBehindCamera(ms_memoryAvailable - size);
			return;
		}
}

void
CStreaming::LoadScene(const CVector &pos)
{
	CStreamingInfo *si, *prev;
	eLevelName level;

	level = CTheZones::GetLevelFromPosition(&pos);
	debug("Start load scene\n");
	for(si = ms_endRequestedList.m_prev; si != &ms_startRequestedList; si = prev){
		prev = si->m_prev;
		if((si->m_flags & (STREAMFLAGS_KEEP_IN_MEMORY|STREAMFLAGS_PRIORITY)) == 0)
			RemoveModel(si - ms_aInfoForModel);
	}
	CRenderer::m_loadingPriority = false;
	DeleteAllRwObjects();
	if(level == LEVEL_GENERIC)
		level = CGame::currLevel;
	CGame::currLevel = level;
	RemoveUnusedBigBuildings(level);
	RequestBigBuildings(level, pos);
	RequestBigBuildings(LEVEL_GENERIC, pos);
	RemoveIslandsNotUsed(level);
	LoadAllRequestedModels(false);
	InstanceBigBuildings(level, pos);
	InstanceBigBuildings(LEVEL_GENERIC, pos);
	AddModelsToRequestList(pos, STREAMFLAGS_20);
	CRadar::StreamRadarSections(pos);

	if (!CGame::IsInInterior()) {
		for (int i = 0; i < 5; i++) {
			CZoneInfo zone;
			CTheZones::GetZoneInfoForTimeOfDay(&pos, &zone);
			int32 model = CCarCtrl::ChooseCarModelToLoad(CCarCtrl::ChooseCarRating(&zone));
			CStreaming::RequestModel(model, STREAMFLAGS_DEPENDENCY);
		}
	}
	LoadAllRequestedModels(false);
	InstanceLoadedModels(pos);

	for(int i = 0; i < NUMSTREAMINFO; i++)
		ms_aInfoForModel[i].m_flags &= ~STREAMFLAGS_20;
	debug("End load scene\n");
}

void
CStreaming::LoadSceneCollision(const CVector &pos)
{
	CColStore::LoadCollision(pos);
	CStreaming::LoadAllRequestedModels(false);
}



void
CStreaming::UpdateForAnimViewer(void)
{
	if (CStreaming::ms_channelError == -1) {
		CStreaming::AddModelsToRequestList(CVector(0.0f, 0.0f, 0.0f), 0);
		CStreaming::LoadRequestedModels();
		// original modifier was %d
		sprintf(gString, "Requested %d, memory size %zuK\n", CStreaming::ms_numModelsRequested, 2 * CStreaming::ms_memoryUsed);
	}
	else {
		CStreaming::RetryLoadFile(CStreaming::ms_channelError);
	}
}


void
CStreaming::PrintStreamingBufferState()
{
	char str[128];
	wchar wstr[128];
	uint32 offset, size;

	CTimer::Stop();
	int i = 0;
	while (i < NUMSTREAMINFO) {
		while (true) {
			int j = 0;
			DoRWStuffStartOfFrame(50, 50, 50, 0, 0, 0, 255);
			CPad::UpdatePads();
			CSprite2d::InitPerFrame();
			CFont::InitPerFrame();
			DefinedState();

			CRect unusedRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
			CRGBA unusedColor(255, 255, 255, 255);
			CFont::SetFontStyle(FONT_BANK);
			CFont::SetBackgroundOff();
			CFont::SetWrapx(DEFAULT_SCREEN_WIDTH);
			CFont::SetScale(0.5f, 0.75f);
			CFont::SetCentreOff();
			CFont::SetCentreSize(DEFAULT_SCREEN_WIDTH);
			CFont::SetJustifyOff();
			CFont::SetColor(CRGBA(200, 200, 200, 200));
			CFont::SetBackGroundOnlyTextOff();
			int modelIndex = i;
			if (modelIndex < NUMSTREAMINFO) {
				int y = 24;
				for ( ; j < 34 && modelIndex < NUMSTREAMINFO; modelIndex++) {
					CStreamingInfo *streamingInfo = &ms_aInfoForModel[modelIndex];
					CBaseModelInfo *modelInfo = CModelInfo::GetModelInfo(modelIndex);
					if (streamingInfo->m_loadState != STREAMSTATE_LOADED || !streamingInfo->GetCdPosnAndSize(offset, size))
						continue;

					if (modelIndex >= STREAM_OFFSET_TXD)
						sprintf(str, "txd %s, refs %d, size %dK, flags 0x%x", CTxdStore::GetTxdName(modelIndex - STREAM_OFFSET_TXD),
						        CTxdStore::GetNumRefs(modelIndex - STREAM_OFFSET_TXD), 2 * size, streamingInfo->m_flags);
					else
						sprintf(str, "model %d,%s, refs%d, size%dK, flags%x", modelIndex, modelInfo->GetModelName(), modelInfo->GetNumRefs(), 2 * size,
						        streamingInfo->m_flags);
					AsciiToUnicode(str, wstr);
					CFont::PrintString(24.0f, y, wstr);
					y += 12;
					j++;
				}
			}

			if (CPad::GetPad(1)->GetCrossJustDown())
				i = modelIndex;

			if (!CPad::GetPad(1)->GetTriangleJustDown())
				break;

			i = 0;
			CFont::DrawFonts();
			DoRWStuffEndOfFrame();
		}
		CFont::DrawFonts();
		DoRWStuffEndOfFrame();
	}
	CTimer::Update();
}
