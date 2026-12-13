#include "common.h"

#include "SunShadowMap.h"
#include "SunShadowMath.h"
#include "GL3Atmosphere.h"
#include "GraphicsConfig.h"
#include "main.h"
#include "Game.h"
#include "Clock.h"
#include "Weather.h"
#include "Timecycle.h"
#include "Camera.h"
#include "World.h"
#include "Renderer.h"
#include "ModelInfo.h"
#include "TempColModels.h"
#include "VisibilityPlugins.h"
#include "Entity.h"
#include "Vehicle.h"
#include "Ped.h"
#include "PlayerPed.h"
#include "Streaming.h"
#ifdef CUSTOM_MODELS
#include "CustomModels.h"
#endif
#include "Frontend.h"
#include "Timer.h"
#include "GraphicsPresets.h"

static bool s_sunShadowActive = false;

enum { MAX_PENDING_SHADOW_CASTERS = 64 };
struct PendingShadowCaster {
	int32 modelId;
	float distSq;
};
static PendingShadowCaster s_pendingShadowCasters[MAX_PENDING_SHADOW_CASTERS];
static int s_pendingShadowCasterCount = 0;

static void
QueuePendingShadowCaster(int32 modelId, float distSq)
{
	if(modelId < 0 || modelId >= NUMSTREAMINFO)
		return;
	for(int i = 0; i < s_pendingShadowCasterCount; i++){
		if(s_pendingShadowCasters[i].modelId == modelId){
			if(distSq < s_pendingShadowCasters[i].distSq)
				s_pendingShadowCasters[i].distSq = distSq;
			return;
		}
	}
	if(s_pendingShadowCasterCount < MAX_PENDING_SHADOW_CASTERS){
		s_pendingShadowCasters[s_pendingShadowCasterCount++] = { modelId, distSq };
		return;
	}
	int worstIdx = 0;
	for(int i = 1; i < MAX_PENDING_SHADOW_CASTERS; i++){
		if(s_pendingShadowCasters[i].distSq > s_pendingShadowCasters[worstIdx].distSq)
			worstIdx = i;
	}
	if(distSq < s_pendingShadowCasters[worstIdx].distSq)
		s_pendingShadowCasters[worstIdx] = { modelId, distSq };
}

bool
CSunShadowMap::IsActive(void)
{
	return s_sunShadowActive;
}

void
CSunShadowMap::RequestPendingCasters(void)
{
	if(s_pendingShadowCasterCount <= 0)
		return;
	if(CStreaming::ms_disableStreaming || CRenderer::m_loadingPriority ||
	   CStreaming::ms_numModelsRequested >= 12 ||
	   (CStreaming::ms_memoryAvailable > 0 &&
	    CStreaming::ms_memoryUsed >= (CStreaming::ms_memoryAvailable * 82u) / 100u)){
		s_pendingShadowCasterCount = 0;
		return;
	}

	// Sort nearest pending shadow casters first and queue up to 6 per frame.
	for(int i = 0; i < s_pendingShadowCasterCount - 1; i++){
		int best = i;
		for(int j = i + 1; j < s_pendingShadowCasterCount; j++){
			if(s_pendingShadowCasters[j].distSq < s_pendingShadowCasters[best].distSq)
				best = j;
		}
		if(best != i){
			PendingShadowCaster tmp = s_pendingShadowCasters[i];
			s_pendingShadowCasters[i] = s_pendingShadowCasters[best];
			s_pendingShadowCasters[best] = tmp;
		}
	}

	int queued = 0;
	for(int i = 0; i < s_pendingShadowCasterCount && queued < 6; i++){
		int32 id = s_pendingShadowCasters[i].modelId;
		if(id < 0 || id >= STREAM_OFFSET_TXD)
			continue;
		if(CStreaming::ms_aInfoForModel[id].m_loadState != STREAMSTATE_NOTLOADED)
			continue;
		bool canLoad = CStreaming::IsObjectInCdImage(id);
#ifdef CUSTOM_MODELS
		if(!canLoad && CCustomModels::CanServe(id))
			canLoad = true;
#endif
		if(!canLoad)
			continue;
		CStreaming::RequestModel(id, 0);
		queued++;
	}
	s_pendingShadowCasterCount = 0;
}

#if defined(LIBRW) && defined(RW_GL3)

static bool
TryGetRwAtomicWorldSphere(CEntity *ent, CBaseModelInfo *mi, CVector &outCenter, float &outRadius)
{
	RwObject *rwObj = ent->m_rwObject != nil ? ent->m_rwObject : mi->GetRwObject();
	if(rwObj == nil)
		return false;
	if(RwObjectGetType(rwObj) == rpATOMIC){
		rw::Atomic *atom = (rw::Atomic*)rwObj;
		float r = atom->boundingSphere.radius;
		if(r <= 0.01f)
			return false;
		const rw::V3d &lc = atom->boundingSphere.center;
		outCenter = ent->GetMatrix() * CVector(lc.x, lc.y, lc.z);
		outRadius = r;
		return true;
	}
	if(RwObjectGetType(rwObj) == rpCLUMP){
		rw::Clump *clump = (rw::Clump*)rwObj;
		bool have = false;
		CVector accCenter(0.0f, 0.0f, 0.0f);
		float accRadius = 0.0f;
		FORLIST(lnk, clump->atomics){
			rw::Atomic *atom = rw::Atomic::fromClump(lnk);
			if(atom == nil || !(atom->object.object.flags & rw::Atomic::RENDER))
				continue;
			float r = atom->boundingSphere.radius;
			if(r <= 0.01f)
				continue;
			rw::V3d lc = atom->boundingSphere.center;
			if(ent->m_rwObject != nil && atom->getFrame() != nil){
				const rw::Matrix *ltm = atom->getFrame()->getLTM();
				if(ltm != nil){
					CVector worldPt(ltm->pos.x + ltm->right.x * lc.x + ltm->up.x * lc.y + ltm->at.x * lc.z,
					                ltm->pos.y + ltm->right.y * lc.x + ltm->up.y * lc.y + ltm->at.y * lc.z,
					                ltm->pos.z + ltm->right.z * lc.x + ltm->up.z * lc.y + ltm->at.z * lc.z);
					lc.x = worldPt.x;
					lc.y = worldPt.y;
					lc.z = worldPt.z;
					goto have_world_sphere;
				}
			}
			{
				CVector w = ent->GetMatrix() * CVector(lc.x, lc.y, lc.z);
				lc.x = w.x; lc.y = w.y; lc.z = w.z;
			}
have_world_sphere:
			CVector c(lc.x, lc.y, lc.z);
			if(!have){
				accCenter = c;
				accRadius = r;
				have = true;
			}else{
				float dist = (c - accCenter).Magnitude();
				if(dist + accRadius <= r){
					accCenter = c;
					accRadius = r;
				}else if(dist + r > accRadius && dist > 1.0e-4f){
					float newR = 0.5f * (accRadius + dist + r);
					float t = (newR - accRadius) / dist;
					accCenter = accCenter + (c - accCenter) * t;
					accRadius = newR;
				}
			}
		}
		if(have){
			outCenter = accCenter;
			outRadius = accRadius;
			return true;
		}
	}
	return false;
}

static bool
ShouldRenderShadowEntity(CEntity *ent, const SunShadowMath::ShadowSetup &setup, float skyFloaterMinZ, bool fromVisibleList)
{
	if(ent == nil || !ent->bIsVisible || ent->bIsSubway || ent->bUnderwater)
		return false;
	// Unlike streamed world objects, actors/vehicles must already own a render object;
	// their specialized shadow render paths dereference the clump/skin atomic directly.
	if((ent->IsVehicle() || ent->IsPed()) && ent->m_rwObject == nil)
		return false;

	if(ent->m_area != CGame::currArea && ent->m_area != AREA_EVERYWHERE)
		return false;

	CBaseModelInfo *mi = CModelInfo::GetModelInfo(ent->GetModelIndex());
	if(mi == nil)
		return false;

	if(mi->IsSimple()){
		CSimpleModelInfo *smi = (CSimpleModelInfo*)mi;
		if(smi->m_additive || smi->m_isSubway || smi->m_isCodeGlass || smi->m_isArtistGlass)
			return false;

		if(ent->bIsBIGBuilding && !fromVisibleList){
			float distSq = (TheCamera.GetPosition() - ent->GetPosition()).MagnitudeSqr();
			float nearDist = smi->GetNearDistance();
			if(!smi->m_isBigBuilding && distSq < nearDist * nearDist)
				return false; // self far-proxy replaced by regular sector building at near distance

			CSimpleModelInfo *nonLOD = smi->GetRelatedModel();
			if(nonLOD != nil && nonLOD->GetRwObject() != nil && nonLOD->m_alpha == 255 && distSq < nearDist * nearDist)
				return false; // near model is loaded & opaque and casts the shadow itself
			if(ent->m_rwObject == nil && nonLOD == nil && distSq < nearDist * nearDist)
				return false;
		}
	}

	if(mi->GetModelType() == MITYPE_TIME){
		CTimeModelInfo *ti = (CTimeModelInfo*)mi;
		if(!CClock::GetIsTimeInRange(ti->GetTimeOn(), ti->GetTimeOff()))
			return false;
	}

	CColModel *col = mi->GetColModel();
	bool hasWeakCol = (col == nil || col == &CTempColModels::ms_colModelBBox);
	CVector boundCenter = ent->GetBoundCentre();
	float rawBoundRadius = ent->GetBoundRadius();
	float boundRadius = Max(rawBoundRadius, 1.5f);

	CVector rwCenter;
	float rwRadius = 0.0f;
	bool hasGeomSphere = TryGetRwAtomicWorldSphere(ent, mi, rwCenter, rwRadius);
	if(hasGeomSphere){
		if(hasWeakCol){
			boundCenter = rwCenter;
			boundRadius = Max(rwRadius, 1.5f);
		}else{
			float dist = (rwCenter - boundCenter).Magnitude();
			if(dist + boundRadius <= rwRadius){
				boundCenter = rwCenter;
				boundRadius = rwRadius;
			}else if(dist + rwRadius > boundRadius && dist > 1.0e-4f){
				float newR = 0.5f * (boundRadius + dist + rwRadius);
				float t = (newR - boundRadius) / dist;
				boundCenter = boundCenter + (rwCenter - boundCenter) * t;
				boundRadius = newR;
			}
		}
	}

#ifdef ANDROID
	if((ent->IsBuilding() || ent->IsObject() || ent->IsDummy()) && rawBoundRadius < 0.8f && (!hasGeomSphere || rwRadius < 0.8f))
		return false;
#endif

	// Skip ungrounded interior shells / floating map blocks suspended high in empty sky
	// (custom SA/BR IPLs often place interiors at Z = +150..+1500 with interior=0).
	if((ent->IsBuilding() || ent->IsDummy()) && (boundCenter.z - boundRadius) > skyFloaterMinZ)
		return false;

	if(!SunShadowMath::DoesSphereOverlapShadowVolume(
		setup,
		SunShadowMath::MakeVec3(boundCenter.x, boundCenter.y, boundCenter.z),
		boundRadius))
		return false;

	if(ent->m_rwObject == nil){
		if((ent->IsBuilding() || ent->IsObject() || ent->IsDummy()) && mi->GetRwObject() != nil)
			ent->CreateRwObject();
		if(ent->m_rwObject == nil){
			if((ent->IsBuilding() || ent->IsObject() || ent->IsDummy()) &&
			   !ent->bDontStream &&
			   (!ent->bStreamingDontDelete || (ent->bIsBIGBuilding && ent->bStreamBIGBuilding))){
				float dx = boundCenter.x - setup.focusWorld.x;
				float dy = boundCenter.y - setup.focusWorld.y;
				float dz = boundCenter.z - setup.focusWorld.z;
				QueuePendingShadowCaster(ent->GetModelIndex(), dx * dx + dy * dy + dz * dz);
			}
			return false;
		}
	}

	return true;
}

static void
RenderShadowEntity(CEntity *ent)
{
	if(ent->IsVehicle()){
		CVehicle *veh = (CVehicle*)ent;
		CVisibilityPlugins::SetupVehicleVariables((RpClump*)veh->m_rwObject);
		CVisibilityPlugins::InitAlphaAtomicList();

		if(veh->pDriver && veh->pDriver->m_nPedState == PED_DRIVING && veh->pDriver->m_rwObject){
			veh->pDriver->UpdateRpHAnim();
			veh->pDriver->Render();
		}
		for(int i = 0; i < 8; i++){
			if(veh->pPassengers[i] && veh->pPassengers[i]->m_nPedState == PED_DRIVING && veh->pPassengers[i]->m_rwObject){
				veh->pPassengers[i]->UpdateRpHAnim();
				veh->pPassengers[i]->Render();
			}
		}

		// The same bracket CRenderer::RenderOneNonRoad puts around a vehicle:
		// the shadow pass draws the same materials, and a material left
		// swapped by this pass would be visible in the main one.
		veh->SetupRender();
		veh->Render();
		veh->bImBeingRendered = true;
		CVisibilityPlugins::RenderAlphaAtomics();
		CVisibilityPlugins::RenderBoatAlphaAtomics();
		veh->bImBeingRendered = false;
		veh->ResetAfterRender();
		return;
	}

	if(ent->IsPed()){
		CPed *ped = (CPed*)ent;
		if(ped->bInVehicle && ped->m_nPedState == PED_DRIVING)
			return; // rendered with vehicle above
		ped->UpdateRpHAnim();
	}

	ent->Render();
}

static void
RenderShadowEntityIfNeeded(CEntity *ent, const SunShadowMath::ShadowSetup &setup, float skyFloaterMinZ, bool fromVisibleList)
{
	if(ent == nil || ent->m_scanCode == CWorld::GetCurrentScanCode())
		return;
	ent->m_scanCode = CWorld::GetCurrentScanCode();

	if(!ShouldRenderShadowEntity(ent, setup, skyFloaterMinZ, fromVisibleList))
		return;

	RenderShadowEntity(ent);
}

static void
RenderShadowSectorList(CPtrList &list, const SunShadowMath::ShadowSetup &setup, float skyFloaterMinZ)
{
	for(CPtrNode *node = list.first; node != nil; node = node->next){
		RenderShadowEntityIfNeeded((CEntity*)node->item, setup, skyFloaterMinZ, false);
	}
}

void
CSunShadowMap::Render(void)
{
	static bool s_haveCachedShadow = false;
	static CVector s_lastShadowCamPos(0.0f, 0.0f, 0.0f);
	s_sunShadowActive = false;

	if(!GL3Atmosphere::Enabled || Scene.camera == nil || !CGame::CanSeeOutSideFromCurrArea()){
		s_haveCachedShadow = false;
		s_pendingShadowCasterCount = 0;
		rw::gl3::disableShadowMap();
		return;
	}
#ifdef ANDROID
	const bool isAndroid = true;
#else
	const bool isAndroid = false;
#endif
	int shadowTier = graphicspresets::EffectiveQualityTier(
		FrontEndMenuManager.m_PrefsMobileGraphics,
		FrontEndMenuManager.m_PrefsShadowQuality);
	if(shadowTier <= graphicspresets::QUALITY_LOW){
		s_haveCachedShadow = false;
		s_pendingShadowCasterCount = 0;
		rw::gl3::disableShadowMap();
		return;
	}
	if(shadowTier == graphicspresets::QUALITY_MEDIUM &&
	   s_haveCachedShadow &&
	   (CTimer::GetFrameCounter() & 1u) != 0u &&
	   (TheCamera.GetPosition() - s_lastShadowCamPos).MagnitudeSqr() < 16.0f){
		s_sunShadowActive = true;
		return;
	}
	s_pendingShadowCasterCount = 0;

	float rawShad = CTimeCycle::GetShadowStrength() / 255.0f;
	float cloudFactor = 1.0f - 0.55f * GL3Atmosphere::Clamp01(CWeather::CloudCoverage)
	                         - 0.45f * GL3Atmosphere::Clamp01(CWeather::Rain);
	if(cloudFactor < 0.18f)
		cloudFactor = 0.18f;

	CVector sunDir = CTimeCycle::GetSunDirection();
	CVector camPos = TheCamera.GetPosition();
	CVector camFwd = TheCamera.GetForward();

	float shadowHalfExtent = 128.0f;
	float shadowMaxDist = 300.0f;
	float casterMargin = 165.0f;
	graphicspresets::GetSunShadowDistances(shadowTier, isAndroid,
		shadowHalfExtent, shadowMaxDist, casterMargin);

	// --- Cascade shadow splits (2 default, 3 via reVC.ini) ---
	const int cascadeCount = graphicsconfig::ShadowCascades();
	// Runtime atlas size per quality tier (checked every frame: the tier can
	// change at runtime and gl3device recreates the FBO on size change).
	// Desktop High/Ultra (the default preset) =4096, Medium/Low =2048;
	// ANDROID keeps its historical small sizes.
#ifdef ANDROID
	rw::gl3::shadowMapSize = shadowTier >= graphicspresets::QUALITY_HIGH ? 2048 : 1024;
#else
	rw::gl3::shadowMapSize = shadowTier >= graphicspresets::QUALITY_HIGH ? 4096 : 2048;
#endif
	const int mapSize = rw::gl3::shadowMapSize;
	float csmSplits[3];
	// Authored boundaries: cascade0 =16 m for contact-shadow density,
	// cascade1 =55 m street, cascade2 =180 m skyline (2-cascade:20/180).
	SunShadowMath::GetCascadeBoundaries(cascadeCount, csmSplits);
	int regionY[3];
	int regionH[3];
	for(int ci = 0; ci < cascadeCount; ci++){
		regionY[ci] = (ci * mapSize) / cascadeCount;
		regionH[ci] = ((ci + 1) * mapSize) / cascadeCount - regionY[ci];
	}

	// First cascade decides overall validity (sun elevation / fade are shared).
	SunShadowMath::ShadowSetup setup = SunShadowMath::ComputeCascadeSunSetup(
		SunShadowMath::MakeVec3(sunDir.x, sunDir.y, sunDir.z),
		SunShadowMath::MakeVec3(camPos.x, camPos.y, camPos.z),
		SunShadowMath::MakeVec3(camFwd.x, camFwd.y, camFwd.z),
		1.0f,
		csmSplits[0],
		SunShadowMath::CascadeMinExtent(0),
		220.0f,
		mapSize,
		regionH[0],
		mapSize);

	float strength = Max(rawShad, 0.72f) * setup.fadeStrength * cloudFactor;
	if(!setup.active || strength <= 0.02f){
		s_haveCachedShadow = false;
		rw::gl3::disableShadowMap();
		return;
	}

	float csmMatrices[3][16];
	float csmParams[3][4];
	for(int ci = 0; ci < 3; ci++){
		memset(csmMatrices[ci], 0, sizeof(csmMatrices[ci]));
		memset(csmParams[ci], 0, sizeof(csmParams[ci]));
		csmMatrices[ci][0] = csmMatrices[ci][5] = csmMatrices[ci][10] = csmMatrices[ci][15] = 1.0f;
	}
	float prevSliceNear = 1.0f;

	// Each cascade renders into its horizontal strip of the shared map.
	for(int ci = 0; ci < cascadeCount; ci++){
		if(ci > 0){
			setup = SunShadowMath::ComputeCascadeSunSetup(
				SunShadowMath::MakeVec3(sunDir.x, sunDir.y, sunDir.z),
				SunShadowMath::MakeVec3(camPos.x, camPos.y, camPos.z),
				SunShadowMath::MakeVec3(camFwd.x, camFwd.y, camFwd.z),
				prevSliceNear,
				csmSplits[ci],
				SunShadowMath::CascadeMinExtent(ci),
				220.0f,
				mapSize,
				regionH[ci],
				mapSize);
		}
		prevSliceNear = csmSplits[ci];
		if(!setup.active)
			continue;

		if(!rw::gl3::beginShadowPass(
			setup.lightView,
			setup.lightProj,
			Min(1.0f, strength),
			0.075f,
			setup.halfExtentXY,
			regionY[ci],
			regionH[ci])){
			s_haveCachedShadow = false;
			rw::gl3::disableShadowMap();
			return;
		}
		memcpy(csmMatrices[ci], setup.shadowMatrix, sizeof(setup.shadowMatrix));
		csmParams[ci][0] = (float)regionH[ci] / (float)mapSize;
		csmParams[ci][1] = (float)regionY[ci] / (float)mapSize;
		// Texel-scaled bias: normal offset in world metres (k texels, tightest
		// on cascade0 for zero-peter-panning contact shadows) and one depth
		// texel in NDC for the shader's slope term.
		csmParams[ci][2] = SunShadowMath::CascadeNormalOffset(
			setup.halfExtentXY, regionH[ci], ci);
		csmParams[ci][3] = SunShadowMath::CascadeDepthTexelNdc(
			setup.halfExtentXY, setup.halfDepthZ, regionH[ci]);


	CVisibilityPlugins::SetRenderWareCamera(Scene.camera);
	float prevCullComps = CVisibilityPlugins::ms_cullCompsDist;
	CVisibilityPlugins::ms_cullCompsDist = 1000000.0f;

	CPed *playerPed = FindPlayerPed();
	float refZ = playerPed ? Max(camPos.z, playerPed->GetPosition().z) : camPos.z;
	const float skyFloaterMinZ = refZ + 220.0f;

	// The light-space square rotates with sun azimuth. Use its conservative world-axis
	// bounds plus the caster reach, otherwise diagonal angles clip edge casters.
	// Strips are twice as wide as tall: scan with the larger half-extent.
	const float scanExtent = SunShadowMath::GetShadowCasterScanExtent(
		Max(setup.halfExtentX, setup.halfExtentXY), casterMargin);
	const float minWorldX = setup.focusWorld.x - scanExtent;
	const float maxWorldX = setup.focusWorld.x + scanExtent;
	const float minWorldY = setup.focusWorld.y - scanExtent;
	const float maxWorldY = setup.focusWorld.y + scanExtent;

	const int startSX = CWorld::GetSectorIndexX(minWorldX);
	const int endSX   = CWorld::GetSectorIndexX(maxWorldX);
	const int startSY = CWorld::GetSectorIndexY(minWorldY);
	const int endSY   = CWorld::GetSectorIndexY(maxWorldY);

	CWorld::AdvanceCurrentScanCode();

	for(int sy = startSY; sy <= endSY; sy++){
		for(int sx = startSX; sx <= endSX; sx++){
			CSector *sec = CWorld::GetSector(sx, sy);
			if(sec == nil)
				continue;
			RenderShadowSectorList(sec->m_lists[ENTITYLIST_BUILDINGS], setup, skyFloaterMinZ);
			RenderShadowSectorList(sec->m_lists[ENTITYLIST_BUILDINGS_OVERLAP], setup, skyFloaterMinZ);
			RenderShadowSectorList(sec->m_lists[ENTITYLIST_OBJECTS], setup, skyFloaterMinZ);
			RenderShadowSectorList(sec->m_lists[ENTITYLIST_OBJECTS_OVERLAP], setup, skyFloaterMinZ);
			RenderShadowSectorList(sec->m_lists[ENTITYLIST_DUMMIES], setup, skyFloaterMinZ);
			RenderShadowSectorList(sec->m_lists[ENTITYLIST_DUMMIES_OVERLAP], setup, skyFloaterMinZ);
			RenderShadowSectorList(sec->m_lists[ENTITYLIST_VEHICLES], setup, skyFloaterMinZ);
			RenderShadowSectorList(sec->m_lists[ENTITYLIST_VEHICLES_OVERLAP], setup, skyFloaterMinZ);
			RenderShadowSectorList(sec->m_lists[ENTITYLIST_PEDS], setup, skyFloaterMinZ);
			RenderShadowSectorList(sec->m_lists[ENTITYLIST_PEDS_OVERLAP], setup, skyFloaterMinZ);
		}
	}

	// Include visible entities already collected by ConstructRenderList() (covers large buildings
	// whose pivots lie outside casterMargin or whose collision is ms_colModelBBox).
	for(int i = 0; i < CRenderer::ms_nNoOfVisibleEntities; i++)
		RenderShadowEntityIfNeeded(CRenderer::ms_aVisibleEntityPtrs[i], setup, skyFloaterMinZ, true);
#ifdef NEW_RENDERER
	if(gbNewRenderer){
		for(int i = 0; i < CRenderer::ms_nNoOfVisibleBuildings; i++)
			RenderShadowEntityIfNeeded(CRenderer::ms_aVisibleBuildingPtrs[i], setup, skyFloaterMinZ, true);
		for(int i = 0; i < CRenderer::ms_nNoOfVisibleVehicles; i++)
			RenderShadowEntityIfNeeded(CRenderer::ms_aVisibleVehiclePtrs[i], setup, skyFloaterMinZ, true);
		for(CLink<CVisibilityPlugins::AlphaObjectInfo> *node = CVisibilityPlugins::m_alphaBuildingList.head.next;
		    node != &CVisibilityPlugins::m_alphaBuildingList.tail;
		    node = node->next)
			RenderShadowEntityIfNeeded(node->item.entity, setup, skyFloaterMinZ, true);
	}
#endif
	for(CLink<CVisibilityPlugins::AlphaObjectInfo> *node = CVisibilityPlugins::m_alphaEntityList.head.next;
	    node != &CVisibilityPlugins::m_alphaEntityList.tail;
	    node = node->next)
		RenderShadowEntityIfNeeded(node->item.entity, setup, skyFloaterMinZ, true);

	// Include active big buildings / landmarks stored only in ms_bigBuildingsList.
	for(int lvl = 0; lvl < NUM_LEVELS; lvl++)
		RenderShadowSectorList(CWorld::GetBigBuildingList((eLevelName)lvl), setup, skyFloaterMinZ);

	CVisibilityPlugins::InitAlphaAtomicList();
	CVisibilityPlugins::ms_cullCompsDist = prevCullComps;

	rw::gl3::endShadowPass();
	}

	rw::gl3::setShadowCascades(cascadeCount, &csmMatrices[0][0], csmSplits, &csmParams[0][0]);
	s_haveCachedShadow = true;
	s_lastShadowCamPos = camPos;
	s_sunShadowActive = true;
}

#else

void
CSunShadowMap::Render(void)
{
	s_sunShadowActive = false;
}

#endif
