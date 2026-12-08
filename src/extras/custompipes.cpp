#define WITHD3D
#include "common.h"

#ifdef EXTENDED_PIPELINES

#include <vector>
#include <math.h>
#include "main.h"
#include "RwHelper.h"
#include "Lights.h"
#include "Timecycle.h"
#include "FileMgr.h"
#include "Clock.h"
#include "Weather.h"
#include "TxdStore.h"
#include "Renderer.h"
#include "World.h"
#include "Camera.h"
#include "Vehicle.h"
#include "Clouds.h"
#include "CustomSky.h"
#include "ModelInfo.h"
#include "SimpleModelInfo.h"
#include "TimeModelInfo.h"
#include "Timer.h"
#include "VisibilityPlugins.h"
#include "ZoneCull.h"
#include "Game.h"
#include "Frontend.h"
#include "GraphicsPresets.h"
#include "custom/VehicleNormalSmooth.h"
#ifdef CUSTOM_MODELS
#include "SAStaticModel.h"
#include "CustomModels.h"
#endif
#include "custompipes.h"

#ifndef LIBRW
#error "Need librw for EXTENDED_PIPELINES"
#endif

namespace CustomPipes {

rw::int32 CustomMatOffset;

void*
CustomMatCtor(void *object, int32, int32)
{
	CustomMatExt *ext = GetCustomMatExt((rw::Material*)object);
	ext->glossTex = nil;
	ext->haveGloss = false;
	ext->hasSaEnv = false;
	ext->saShininess = 0.0f;
	ext->hasSaSpec = false;
	ext->saSpecularity = 0.0f;
	memset(ext->saSpecTex, 0, sizeof(ext->saSpecTex));
	ext->matRole = 0;
	return object;
}

void*
CustomMatCopy(void *dst, void *src, int32, int32)
{
	CustomMatExt *srcext = GetCustomMatExt((rw::Material*)src);
	CustomMatExt *dstext = GetCustomMatExt((rw::Material*)dst);
	dstext->glossTex = srcext->glossTex;
	dstext->haveGloss = srcext->haveGloss;
	dstext->hasSaEnv = srcext->hasSaEnv;
	dstext->saShininess = srcext->saShininess;
	dstext->hasSaSpec = srcext->hasSaSpec;
	dstext->saSpecularity = srcext->saSpecularity;
	memcpy(dstext->saSpecTex, srcext->saSpecTex, sizeof(dstext->saSpecTex));
	dstext->matRole = srcext->matRole;
	return dst;
}

// SA CustomCarEnvMap (0x0253F2FC, 24 bytes) & CustomCarSpecMap (0x0253F2F6, 28 bytes)
static rw::Stream*
SaCarEnvMatRead(rw::Stream *stream, int32 len, void *object, int32, int32)
{
	CustomMatExt *ext = GetCustomMatExt((rw::Material*)object);
	if(len >= 24){
		float vals[5];
		stream->read32(vals, 20);
		stream->seek(len - 20);
		if(vals[4] >= 0.0f && vals[4] <= 10.0f){
			ext->hasSaEnv = true;
			ext->saShininess = vals[4];
		}
	}else if(len > 0){
		stream->seek(len);
	}
	return stream;
}

static rw::Stream*
SaCarSpecMatRead(rw::Stream *stream, int32 len, void *object, int32, int32)
{
	CustomMatExt *ext = GetCustomMatExt((rw::Material*)object);
	if(len >= 28){
		float spec = stream->readF32();
		stream->read8(ext->saSpecTex, 24);
		ext->saSpecTex[23] = '\0';
		if(len > 28)
			stream->seek(len - 28);
		if(spec >= 0.0f && spec <= 10.0f){
			ext->hasSaSpec = true;
			ext->saSpecularity = spec;
		}
	}else if(len > 0){
		stream->seek(len);
	}
	return stream;
}



rw::TexDictionary *neoTxd;

bool bRenderingEnvMap;
#if defined(ANDROID) || (defined(RW_GL3) && defined(RW_OPENGL))
int32 EnvMapSize = 256;
#else
int32 EnvMapSize = 512;
#endif
rw::uint32 EnvCubemapTex = 0;
int32 EnvCubemapSize = 256;
rw::Camera *EnvMapCam;
rw::Texture *EnvMapTex;
rw::Texture *EnvMaskTex;
static bool zipCarMaskOwned;

void
SetCarReflectionMask(rw::Texture *mask)
{
	if(zipCarMaskOwned && EnvMaskTex) EnvMaskTex->destroy();
	zipCarMaskOwned = mask != nil;
	EnvMaskTex = mask ? mask : (neoTxd ? neoTxd->find("CarReflectionMask") : nil);
}

static rw::RWDEVICE::Im2DVertex EnvScreenQuad[4];
static int16 QuadIndices[6] = { 0, 1, 2, 0, 2, 3 };

static rw::Camera*
CreateEnvMapCam(rw::World *world)
{
	rw::Raster *fbuf = rw::Raster::create(EnvMapSize, EnvMapSize, 0, rw::Raster::CAMERATEXTURE);
	if(fbuf){
		rw::Raster *zbuf = rw::Raster::create(EnvMapSize, EnvMapSize, 0, rw::Raster::ZBUFFER);
		if(zbuf){
			rw::Frame *frame = rw::Frame::create();
			if(frame){
				rw::Camera *cam = rw::Camera::create();
				if(cam){
					cam->frameBuffer = fbuf;
					cam->zBuffer = zbuf;
					cam->setFrame(frame);
					cam->setNearPlane(0.35f);
#ifdef ANDROID
					cam->setFarPlane(300.0f);
#else
					cam->setFarPlane(380.0f);
#endif
					rw::V2d vw = { 1.35f, 1.35f };
					cam->setViewWindow(&vw);
					EnvMapTex = rw::Texture::create(fbuf);
					if(EnvMapTex) {
						world->addCamera(cam);
						EnvMapTex->setFilter(rw::Texture::LINEAR);
						EnvMapTex->setAddressU(rw::Texture::CLAMP);
						EnvMapTex->setAddressV(rw::Texture::CLAMP);
						frame->matrix.right.x = -1.0f;
						frame->matrix.up.y = -1.0f;
						frame->matrix.update();
						return cam;
					}
					cam->destroy();
				}
				frame->destroy();
			}
			zbuf->destroy();
		}
		fbuf->destroy();
	}
	return nil;
}

static void
DestroyCam(rw::Camera *cam)
{
	if(cam == nil)
		return;
	if(cam->frameBuffer){
		cam->frameBuffer->destroy();
		cam->frameBuffer = nil;
	}
	if(cam->zBuffer){
		cam->zBuffer->destroy();
		cam->zBuffer = nil;
	}
	rw::Frame *f = cam->getFrame();
	if(f){
		cam->setFrame(nil);
		f->destroy();
	}
	cam->world->removeCamera(cam);
	cam->destroy();
}

struct EnvEntityEntry {
	CEntity *ent;
	CVector center;
	float radius;
};

static bool
TryPrepareEnvEntity(CEntity *ent, const CVector &probePos, float maxDistSq, float skyFloaterMinZ, bool isBigBuilding, bool &outIsRoad, EnvEntityEntry &outEntry)
{
	if(ent == nil || !ent->bIsVisible || ent->bIsSubway || ent->bUnderwater)
		return false;
	if(ent->m_scanCode == CWorld::GetCurrentScanCode())
		return false;
	ent->m_scanCode = CWorld::GetCurrentScanCode();

	if(ent->m_area != CGame::currArea && ent->m_area != AREA_EVERYWHERE)
		return false;

	CBaseModelInfo *bmi = CModelInfo::GetModelInfo(ent->GetModelIndex());
	if(bmi == nil)
		return false;

	if(ent->IsVehicle()){
		CVehicle *veh = (CVehicle*)ent;
		if(veh == FindPlayerVehicle())
			return false;
		float d2 = (ent->GetPosition() - probePos).MagnitudeSqr();
		if(d2 < 4.2f * 4.2f || d2 > 60.0f * 60.0f)
			return false;
		if(ent->m_rwObject == nil)
			return false;
		outIsRoad = false;
		outEntry.ent = ent;
		outEntry.center = ent->GetBoundCentre();
		outEntry.radius = Max(ent->GetBoundRadius(), 2.0f);
		return true;
	}

	if(!bmi->IsSimple())
		return false;

	CSimpleModelInfo *smi = (CSimpleModelInfo*)bmi;
	if(smi->m_alpha == 0 || smi->m_additive || smi->m_isSubway)
		return false;

	if(bmi->GetModelType() == MITYPE_TIME){
		CTimeModelInfo *ti = (CTimeModelInfo*)bmi;
		if(!CClock::GetIsTimeInRange(ti->GetTimeOn(), ti->GetTimeOff()))
			return false;
	}

	float distSq = (ent->GetPosition() - probePos).MagnitudeSqr();
	if(distSq > maxDistSq)
		return false;

	if(isBigBuilding){
		float nearDist = smi->GetNearDistance();
		if(!smi->m_isBigBuilding && distSq < nearDist * nearDist)
			return false;
		CSimpleModelInfo *nonLOD = smi->GetRelatedModel();
		if(nonLOD != nil && nonLOD->GetRwObject() != nil && nonLOD->m_alpha == 255 && distSq < nearDist * nearDist)
			return false;
	}

	CVector center = ent->GetBoundCentre();
	float radius = Max(ent->GetBoundRadius(), 1.5f);
	if((ent->IsBuilding() || ent->IsDummy()) && (center.z - radius) > skyFloaterMinZ)
		return false;

	if(ent->m_rwObject == nil){
		if((ent->IsBuilding() || ent->IsObject() || ent->IsDummy()) && bmi->GetRwObject() != nil)
			ent->CreateRwObject();
		if(ent->m_rwObject == nil)
			return false;
	}

	outIsRoad = ent->IsBuilding() && smi->m_wetRoadReflection;
	outEntry.ent = ent;
	outEntry.center = center;
	outEntry.radius = radius;
	return true;
}

static void
CollectEnvList(CPtrList &list, const CVector &probePos, float maxDistSq, float skyFloaterMinZ, bool isBigBuilding,
               std::vector<EnvEntityEntry> &roads, std::vector<EnvEntityEntry> &nonRoads)
{
	for(CPtrNode *node = list.first; node; node = node->next){
		CEntity *ent = (CEntity*)node->item;
		bool isRoad = false;
		EnvEntityEntry entry;
		if(TryPrepareEnvEntity(ent, probePos, maxDistSq, skyFloaterMinZ, isBigBuilding, isRoad, entry)){
			if(isRoad)
				roads.push_back(entry);
			else
				nonRoads.push_back(entry);
		}
	}
}

static void
CollectEnvSceneEntities(const CVector &probePos, float nearScanRadius, float bigScanRadius,
                        std::vector<EnvEntityEntry> &roads, std::vector<EnvEntityEntry> &nonRoads)
{
	roads.clear();
	nonRoads.clear();

	const float nearDistSq = nearScanRadius * nearScanRadius;
	const float bigDistSq = bigScanRadius * bigScanRadius;
	const float skyFloaterMinZ = probePos.z + 220.0f;

	const int startSX = CWorld::GetSectorIndexX(probePos.x - nearScanRadius);
	const int endSX = CWorld::GetSectorIndexX(probePos.x + nearScanRadius);
	const int startSY = CWorld::GetSectorIndexY(probePos.y - nearScanRadius);
	const int endSY = CWorld::GetSectorIndexY(probePos.y + nearScanRadius);

	CWorld::AdvanceCurrentScanCode();

	for(int sy = startSY; sy <= endSY; sy++){
		for(int sx = startSX; sx <= endSX; sx++){
			CSector *sec = CWorld::GetSector(sx, sy);
			if(sec == nil)
				continue;
			CollectEnvList(sec->m_lists[ENTITYLIST_BUILDINGS], probePos, nearDistSq, skyFloaterMinZ, false, roads, nonRoads);
			CollectEnvList(sec->m_lists[ENTITYLIST_BUILDINGS_OVERLAP], probePos, nearDistSq, skyFloaterMinZ, false, roads, nonRoads);
			CollectEnvList(sec->m_lists[ENTITYLIST_OBJECTS], probePos, nearDistSq, skyFloaterMinZ, false, roads, nonRoads);
			CollectEnvList(sec->m_lists[ENTITYLIST_OBJECTS_OVERLAP], probePos, nearDistSq, skyFloaterMinZ, false, roads, nonRoads);
			CollectEnvList(sec->m_lists[ENTITYLIST_VEHICLES], probePos, nearDistSq, skyFloaterMinZ, false, roads, nonRoads);
		}
	}

#ifdef CUSTOM_MODELS
	if(CCustomModels::ReplacesNativeWorldMap()){
		CollectEnvList(CWorld::GetBigBuildingList(LEVEL_BEACH), probePos, bigDistSq, skyFloaterMinZ, true, roads, nonRoads);
		CollectEnvList(CWorld::GetBigBuildingList(LEVEL_MAINLAND), probePos, bigDistSq, skyFloaterMinZ, true, roads, nonRoads);
	}else
#endif
#ifdef NO_ISLAND_LOADING
	if(FrontEndMenuManager.m_PrefsIslandLoading == CMenuManager::ISLAND_LOADING_HIGH){
		CollectEnvList(CWorld::GetBigBuildingList(LEVEL_BEACH), probePos, bigDistSq, skyFloaterMinZ, true, roads, nonRoads);
		CollectEnvList(CWorld::GetBigBuildingList(LEVEL_MAINLAND), probePos, bigDistSq, skyFloaterMinZ, true, roads, nonRoads);
	}else
#endif
	{
#ifdef FIX_BUGS
		if(CCollision::ms_collisionInMemory != LEVEL_GENERIC)
#endif
			CollectEnvList(CWorld::GetBigBuildingList(CGame::currLevel), probePos, bigDistSq, skyFloaterMinZ, true, roads, nonRoads);
	}
	CollectEnvList(CWorld::GetBigBuildingList(LEVEL_GENERIC), probePos, bigDistSq, skyFloaterMinZ, true, roads, nonRoads);
}

void
EnvMapRender(void)
{
	if(VehiclePipeSwitch != VEHICLEPIPE_NEO || EnvMapCam == nil || EnvMapTex == nil || Scene.camera == nil)
		return;
#ifdef ANDROID
	const bool isAndroid = true;
#else
	const bool isAndroid = false;
#endif
	int reflTier = graphicspresets::EffectiveQualityTier(
		FrontEndMenuManager.m_PrefsMobileGraphics,
		FrontEndMenuManager.m_PrefsReflectionQuality);
	static uint32 s_lastEnvFrame = 0xFFFFFFFFu;
	uint32 curFrame = CTimer::GetFrameCounter();
	uint32 stride = graphicspresets::GetEnvMapFrameStride(reflTier, isAndroid);
	if(stride > 1u && s_lastEnvFrame != 0xFFFFFFFFu && (uint32)(curFrame - s_lastEnvFrame) < stride)
		return;
	s_lastEnvFrame = curFrame;

	// Place probe slightly above the player vehicle (or active camera in cutscenes/noclip)
	CVector probePos = FindPlayerCoors();
	if(CVehicle *veh = FindPlayerVehicle()){
		probePos = veh->GetPosition();
		probePos.z += 0.9f;
	}else if((TheCamera.GetPosition() - probePos).MagnitudeSqr() > 900.0f){
		probePos = TheCamera.GetPosition();
	}else{
		probePos.z += 0.8f;
	}

	rw::RGBA skycol;
	if(CGame::CanSeeOutSideFromCurrArea()){
		if(CWeather::LightningFlash && !CCullZones::CamNoRain()){
			skycol.red = 255;
			skycol.green = 255;
			skycol.blue = 255;
		}else{
			skycol.red = (CTimeCycle::GetSkyTopRed() + CTimeCycle::GetSkyBottomRed()) / 2;
			skycol.green = (CTimeCycle::GetSkyTopGreen() + CTimeCycle::GetSkyBottomGreen()) / 2;
			skycol.blue = (CTimeCycle::GetSkyTopBlue() + CTimeCycle::GetSkyBottomBlue()) / 2;
		}
	}else{
		skycol.red = 15;
		skycol.green = 18;
		skycol.blue = 22;
	}
	skycol.alpha = 255;

	float envFar = Max(380.0f, CTimeCycle::GetFarClip() * 0.70f);
	EnvMapCam->setFarPlane(envFar);
	EnvMapCam->fogPlane = Min(Max(CTimeCycle::GetFogStart(), 1.0f), envFar * 0.85f);

	static std::vector<EnvEntityEntry> s_envRoads;
	static std::vector<EnvEntityEntry> s_envNonRoads;

#if defined(RW_GL3) && defined(RW_OPENGL) && !defined(ANDROID)
	if(EnvCubemapTex != 0){
		float nearScan = 155.0f;
		float bigScan = 460.0f;
		graphicspresets::GetEnvMapScanRadii(reflTier, nearScan, bigScan);
		CollectEnvSceneEntities(probePos, nearScan, bigScan, s_envRoads, s_envNonRoads);

		// OpenGL cubemap face bases in RW right-handed orthonormal form (right x up == at),
		// matched to gl3::beginUpdate's left-handed X flip (view_x = -dot(R, d)).
		struct CubeFaceBasis {
			rw::V3d right;
			rw::V3d up;
			rw::V3d at;
		};
		static const CubeFaceBasis kCubeFaces[6] = {
			{ {  0.0f,  0.0f,  1.0f }, {  0.0f, -1.0f,  0.0f }, {  1.0f,  0.0f,  0.0f } }, // +X
			{ {  0.0f,  0.0f, -1.0f }, {  0.0f, -1.0f,  0.0f }, { -1.0f,  0.0f,  0.0f } }, // -X
			{ { -1.0f,  0.0f,  0.0f }, {  0.0f,  0.0f,  1.0f }, {  0.0f,  1.0f,  0.0f } }, // +Y
			{ { -1.0f,  0.0f,  0.0f }, {  0.0f,  0.0f, -1.0f }, {  0.0f, -1.0f,  0.0f } }, // -Y
			{ { -1.0f,  0.0f,  0.0f }, {  0.0f, -1.0f,  0.0f }, {  0.0f,  0.0f,  1.0f } }, // +Z
			{ {  1.0f,  0.0f,  0.0f }, {  0.0f, -1.0f,  0.0f }, {  0.0f,  0.0f, -1.0f } }, // -Z
		};

		rw::V2d prevVW = EnvMapCam->viewWindow;
		rw::V2d cubeVW = { 1.0f, 1.0f };
		EnvMapCam->setViewWindow(&cubeVW);

		rw::Frame *camFrame = EnvMapCam->getFrame();
		rw::V3d camPos = probePos;
		CVisibilityPlugins::SetRenderWareCamera(EnvMapCam);
		bRenderingEnvMap = true;

		for(int32 face = 0; face < 6; face++){
			camFrame->matrix.right = kCubeFaces[face].right;
			camFrame->matrix.up = kCubeFaces[face].up;
			camFrame->matrix.at = kCubeFaces[face].at;
			camFrame->matrix.pos = camPos;
			camFrame->matrix.flags = rw::Matrix::TYPEORTHONORMAL;
			camFrame->transform(&camFrame->matrix, rw::COMBINEREPLACE);

			if(!rw::gl3::attachEnvCubemapFace(EnvMapCam->frameBuffer, EnvCubemapTex, face))
				continue;

			EnvMapCam->clear(&skycol, rwCAMERACLEARZ|rwCAMERACLEARIMAGE);
			RwCameraBeginUpdate(EnvMapCam);

			if(CGame::CanSeeOutSideFromCurrArea())
				CCustomSky::Render(probePos, true);

			RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
			RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
			RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)TRUE);
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
			RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
			RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
			SetCullMode(rwCULLMODECULLBACK);
			DeActivateDirectional();
			SetAmbientColours();

			const rw::V3d &R = kCubeFaces[face].right;
			const rw::V3d &U = kCubeFaces[face].up;
			const rw::V3d &A = kCubeFaces[face].at;
			const float envNear = EnvMapCam->nearPlane;

			for(size_t i = 0; i < s_envRoads.size(); i++){
				const EnvEntityEntry &item = s_envRoads[i];
				float dx = item.center.x - camPos.x;
				float dy = item.center.y - camPos.y;
				float dz = item.center.z - camPos.z;
				float az = dx * A.x + dy * A.y + dz * A.z;
				float rad = item.radius;
				if(az + rad < envNear || az - rad > envFar)
					continue;
				float pad = rad * 1.41421356f;
				if(fabsf(dx * R.x + dy * R.y + dz * R.z) > az + pad)
					continue;
				if(fabsf(dx * U.x + dy * U.y + dz * U.z) > az + pad)
					continue;
				CRenderer::RenderOneRoad(item.ent);
			}

			for(size_t i = 0; i < s_envNonRoads.size(); i++){
				const EnvEntityEntry &item = s_envNonRoads[i];
				float dx = item.center.x - camPos.x;
				float dy = item.center.y - camPos.y;
				float dz = item.center.z - camPos.z;
				float az = dx * A.x + dy * A.y + dz * A.z;
				float rad = item.radius;
				if(az + rad < envNear || az - rad > envFar)
					continue;
				float pad = rad * 1.41421356f;
				if(fabsf(dx * R.x + dy * R.y + dz * R.z) > az + pad)
					continue;
				if(fabsf(dx * U.x + dy * U.y + dz * U.z) > az + pad)
					continue;
				CRenderer::RenderOneNonRoad(item.ent);
			}

			RwCameraEndUpdate(EnvMapCam);
		}

		bRenderingEnvMap = false;
		rw::gl3::restoreCameraColorAttachment(EnvMapCam->frameBuffer);
		rw::gl3::generateEnvCubemapMips(EnvCubemapTex);
		EnvMapCam->setViewWindow(&prevVW);
		CVisibilityPlugins::SetRenderWareCamera(Scene.camera);
		return;
	}
#endif

	float nearScan = 155.0f;
	float bigScan = 380.0f;
	graphicspresets::GetEnvMapScanRadii(reflTier, nearScan, bigScan);
	CollectEnvSceneEntities(probePos, nearScan, bigScan, s_envRoads, s_envNonRoads);

	rw::V3d camPos = probePos;
	EnvMapCam->getFrame()->matrix.right.set(-1.0f, 0.0f, 0.0f);
	EnvMapCam->getFrame()->matrix.up.set(0.0f, -1.0f, 0.0f);
	EnvMapCam->getFrame()->matrix.at.set(0.0f, 0.0f, 1.0f);
	EnvMapCam->getFrame()->matrix.pos = camPos;
	EnvMapCam->getFrame()->matrix.flags = rw::Matrix::TYPEORTHONORMAL;
	EnvMapCam->getFrame()->transform(&EnvMapCam->getFrame()->matrix, rw::COMBINEREPLACE);

	CVisibilityPlugins::SetRenderWareCamera(EnvMapCam);
	EnvMapCam->clear(&skycol, rwCAMERACLEARZ|rwCAMERACLEARIMAGE);
	RwCameraBeginUpdate(EnvMapCam);
	bRenderingEnvMap = true;
	if(CGame::CanSeeOutSideFromCurrArea())
		CCustomSky::Render(CVector(camPos.x, camPos.y, camPos.z), true);

	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
	SetCullMode(rwCULLMODECULLBACK);
	DeActivateDirectional();
	SetAmbientColours();

	const float envNear = EnvMapCam->nearPlane;
	const float vwX = Max(EnvMapCam->viewWindow.x, 1.0f);
	const float vwY = Max(EnvMapCam->viewWindow.y, 1.0f);
	const float padScaleX = sqrtf(1.0f + vwX * vwX);
	const float padScaleY = sqrtf(1.0f + vwY * vwY);

	for(size_t i = 0; i < s_envRoads.size(); i++){
		const EnvEntityEntry &item = s_envRoads[i];
		float dx = item.center.x - camPos.x;
		float dy = item.center.y - camPos.y;
		float dz = item.center.z - camPos.z;
		float rad = item.radius;
		if(dz + rad < envNear || dz - rad > envFar)
			continue;
		if(fabsf(dx) > dz * vwX + rad * padScaleX)
			continue;
		if(fabsf(dy) > dz * vwY + rad * padScaleY)
			continue;
		CRenderer::RenderOneRoad(item.ent);
	}

	for(size_t i = 0; i < s_envNonRoads.size(); i++){
		const EnvEntityEntry &item = s_envNonRoads[i];
		float dx = item.center.x - camPos.x;
		float dy = item.center.y - camPos.y;
		float dz = item.center.z - camPos.z;
		float rad = item.radius;
		if(dz + rad < envNear || dz - rad > envFar)
			continue;
		if(fabsf(dx) > dz * vwX + rad * padScaleX)
			continue;
		if(fabsf(dy) > dz * vwY + rad * padScaleY)
			continue;
		CRenderer::RenderOneNonRoad(item.ent);
	}

	bRenderingEnvMap = false;

	if(zipCarMaskOwned && EnvMaskTex){
		rw::SetRenderState(rw::VERTEXALPHA, TRUE);
		rw::SetRenderState(rw::SRCBLEND, rw::BLENDZERO);
		rw::SetRenderState(rw::DESTBLEND, rw::BLENDSRCCOLOR);
		rw::SetRenderStatePtr(rw::TEXTURERASTER, EnvMaskTex->raster);
		rw::im2d::RenderIndexedPrimitive(rw::PRIMTYPETRILIST, EnvScreenQuad, 4, QuadIndices, 6);
		rw::SetRenderState(rw::SRCBLEND, rw::BLENDSRCALPHA);
		rw::SetRenderState(rw::DESTBLEND, rw::BLENDINVSRCALPHA);
	}
	RwCameraEndUpdate(EnvMapCam);
	CVisibilityPlugins::SetRenderWareCamera(Scene.camera);
}

static void
EnvMapInit(void)
{
	if(neoTxd)
		EnvMaskTex = neoTxd->find("CarReflectionMask");

	EnvMapCam = CreateEnvMapCam(Scene.world);
	if(EnvMapCam == nil || EnvMapTex == nil) {
		VehiclePipeSwitch = VEHICLEPIPE_MATFX;
		return; // unsupported/failed RT, do not dereference an absent camera
	}

#if defined(RW_GL3) && defined(RW_OPENGL) && !defined(ANDROID)
	EnvCubemapTex = rw::gl3::createEnvCubemap(EnvCubemapSize);
#endif

	int width = EnvMapCam->frameBuffer->width;
	int height = EnvMapCam->frameBuffer->height;
	float screenZ = RwIm2DGetNearScreenZ();
	float recipZ = 1.0f/EnvMapCam->nearPlane;

	EnvScreenQuad[0].setScreenX(0.0f);
	EnvScreenQuad[0].setScreenY(0.0f);
	EnvScreenQuad[0].setScreenZ(screenZ);
	EnvScreenQuad[0].setCameraZ(EnvMapCam->nearPlane);
	EnvScreenQuad[0].setRecipCameraZ(recipZ);
	EnvScreenQuad[0].setColor(255, 255, 255, 255);
	EnvScreenQuad[0].setU(0.0f, recipZ);
	EnvScreenQuad[0].setV(0.0f, recipZ);

	EnvScreenQuad[1].setScreenX(0.0f);
	EnvScreenQuad[1].setScreenY(height);
	EnvScreenQuad[1].setScreenZ(screenZ);
	EnvScreenQuad[1].setCameraZ(EnvMapCam->nearPlane);
	EnvScreenQuad[1].setRecipCameraZ(recipZ);
	EnvScreenQuad[1].setColor(255, 255, 255, 255);
	EnvScreenQuad[1].setU(0.0f, recipZ);
	EnvScreenQuad[1].setV(1.0f, recipZ);

	EnvScreenQuad[2].setScreenX(width);
	EnvScreenQuad[2].setScreenY(height);
	EnvScreenQuad[2].setScreenZ(screenZ);
	EnvScreenQuad[2].setCameraZ(EnvMapCam->nearPlane);
	EnvScreenQuad[2].setRecipCameraZ(recipZ);
	EnvScreenQuad[2].setColor(255, 255, 255, 255);
	EnvScreenQuad[2].setU(1.0f, recipZ);
	EnvScreenQuad[2].setV(1.0f, recipZ);

	EnvScreenQuad[3].setScreenX(width);
	EnvScreenQuad[3].setScreenY(0.0f);
	EnvScreenQuad[3].setScreenZ(screenZ);
	EnvScreenQuad[3].setCameraZ(EnvMapCam->nearPlane);
	EnvScreenQuad[3].setRecipCameraZ(recipZ);
	EnvScreenQuad[3].setColor(255, 255, 255, 255);
	EnvScreenQuad[3].setU(1.0f, recipZ);
	EnvScreenQuad[3].setV(0.0f, recipZ);
}

static void
EnvMapShutdown(void)
{
	SetCarReflectionMask(nil); // release any optional mask; neo.txd owns its fallback
#if defined(RW_GL3) && defined(RW_OPENGL) && !defined(ANDROID)
	if(EnvCubemapTex){
		rw::gl3::bindEnvCubemapStage(9, 0);
		rw::gl3::destroyEnvCubemap(EnvCubemapTex);
		EnvCubemapTex = 0;
	}
#endif
	if(EnvMapTex) {
		EnvMapTex->raster = nil;
		EnvMapTex->destroy();
		EnvMapTex = nil;
	}
	DestroyCam(EnvMapCam);
	EnvMapCam = nil;
}

/*
 * Tweak values
 */

#define INTERP_SETUP \
		int h1 = CClock::GetHours();								  \
		int h2 = (h1+1)%24;										  \
		int w1 = CWeather::OldWeatherType;								  \
		int w2 = CWeather::NewWeatherType;								  \
		float timeInterp = (CClock::GetSeconds()/60.0f + CClock::GetMinutes())/60.0f;	  \
		float c0 = (1.0f-timeInterp)*(1.0f-CWeather::InterpolationValue);				  \
		float c1 = timeInterp*(1.0f-CWeather::InterpolationValue);					  \
		float c2 = (1.0f-timeInterp)*CWeather::InterpolationValue;					  \
		float c3 = timeInterp*CWeather::InterpolationValue;
#define INTERP(v) v[h1][w1]*c0 + v[h2][w1]*c1 + v[h1][w2]*c2 + v[h2][w2]*c3;
#define INTERPF(v,f) v[h1][w1].f*c0 + v[h2][w1].f*c1 + v[h1][w2].f*c2 + v[h2][w2].f*c3;

InterpolatedFloat::InterpolatedFloat(float init)
{
	curInterpolator = -1.0f;
	for(int h = 0; h < 24; h++)
		for(int w = 0; w < NUMWEATHERS; w++)
			data[h][w] = init;
}

void
InterpolatedFloat::Read(char *s, int line, int field)
{
	sscanf(s, "%f", &data[line][field]);
}

float
InterpolatedFloat::Get(void)
{
	float key = (float)(CClock::GetHours() * 3600 + CClock::GetMinutes() * 60 + CClock::GetSeconds());
	if(curInterpolator != key){
		INTERP_SETUP
		curVal = INTERP(data);
		curInterpolator = key;
	}
	return curVal;
}

InterpolatedColor::InterpolatedColor(const Color &init)
{
	curInterpolator = -1.0f;
	for(int h = 0; h < 24; h++)
		for(int w = 0; w < NUMWEATHERS; w++)
			data[h][w] = init;
}

void
InterpolatedColor::Read(char *s, int line, int field)
{
	int r = 0, g = 0, b = 0, a = 0;
	sscanf(s, "%i, %i, %i, %i", &r, &g, &b, &a);
	data[line][field] = Color(r/255.0f, g/255.0f, b/255.0f, a/255.0f);
}

Color
InterpolatedColor::Get(void)
{
	float key = (float)(CClock::GetHours() * 3600 + CClock::GetMinutes() * 60 + CClock::GetSeconds());
	if(curInterpolator != key){
		INTERP_SETUP
		curVal.r = INTERPF(data, r);
		curVal.g = INTERPF(data, g);
		curVal.b = INTERPF(data, b);
		curVal.a = INTERPF(data, a);
		curInterpolator = key;
	}
	return curVal;
}

void
InterpolatedLight::Read(char *s, int line, int field)
{
	int r = 0, g = 0, b = 0, a = 0;
	sscanf(s, "%i, %i, %i, %i", &r, &g, &b, &a);
	data[line][field] = Color(r/255.0f, g/255.0f, b/255.0f, a/100.0f);
}

char*
ReadTweakValueTable(char *fp, InterpolatedValue &interp)
{
	char buf[24], *p;
	int c;
	int line, field;

	line = 0;
	c = *fp++;
	while(c != '\0' && line < 24){
		field = 0;
		if(c != '\0' && c != '#'){
			while(c != '\0' && c != '\n' && field < NUMWEATHERS){
				p = buf;
				while(c != '\0' && c == '\t')
					c = *fp++;
				// A field longer than the buffer is truncated, but the
				// input cursor still runs to its end so the rest of the
				// table stays aligned; it must not write past buf.
				*p++ = c;
				while(c = *fp++, c != '\0' && c != '\t' && c != '\n')
					if(p < buf + (int)sizeof(buf) - 1)
						*p++ = c;
				*p = '\0';
				interp.Read(buf, line, field);
				field++;
			}
			line++;
		}
		while(c != '\0' && c != '\n')
			c = *fp++;
		c = *fp++;
	}
	return fp-1;
}



/*
 * Neo Vehicle pipe
 */

int32 VehiclePipeSwitch = VEHICLEPIPE_NEO;
float VehicleShininess = 1.0f;
float VehicleSpecularity = 1.0f;
float PaintClearcoat = 0.40f;
float PaintRoughness = 0.13f;
float PaintMetallic = 0.18f;
float PaintPearl = 0.20f;
float PaintFlakes = 0.14f;
float EnvReflectionMult = 0.52f;
InterpolatedFloat Fresnel(0.4f);
InterpolatedFloat Power(18.0f);
InterpolatedLight DiffColor(Color(0.0f, 0.0f, 0.0f, 0.0f));
InterpolatedLight SpecColor(Color(0.7f, 0.7f, 0.7f, 1.0f));
rw::ObjPipeline *vehiclePipe;

void
SmoothVehicleAtomicNormals(rw::Atomic *atomic, float creaseAngleDeg)
{
	if(atomic == nil || atomic->geometry == nil)
		return;
	rw::Geometry *geo = atomic->geometry;
	if((geo->flags & rw::Geometry::NATIVE) ||
	   geo->numVertices <= 0 || geo->numTriangles <= 0 ||
	   geo->triangles == nil || geo->numMorphTargets <= 0 || geo->morphTargets == nil)
		return;

	if(!geo->ensureNormals())
		return;

	std::vector<customveh::SmoothTri> tris((size_t)geo->numTriangles);
	for(int32 t = 0; t < geo->numTriangles; t++){
		tris[t].v[0] = geo->triangles[t].v[0];
		tris[t].v[1] = geo->triangles[t].v[1];
		tris[t].v[2] = geo->triangles[t].v[2];
	}

	std::vector<customveh::SmoothVec3> pos((size_t)geo->numVertices);
	std::vector<customveh::SmoothVec3> existing((size_t)geo->numVertices);
	std::vector<customveh::SmoothVec3> smoothed((size_t)geo->numVertices);

	bool updated = false;
	for(int32 m = 0; m < geo->numMorphTargets; m++){
		rw::MorphTarget *mt = &geo->morphTargets[m];
		if(mt->vertices == nil || mt->normals == nil)
			continue;
		for(int32 v = 0; v < geo->numVertices; v++){
			pos[v] = { mt->vertices[v].x, mt->vertices[v].y, mt->vertices[v].z };
			existing[v] = { mt->normals[v].x, mt->normals[v].y, mt->normals[v].z };
		}
		if(customveh::SmoothMeshNormals(pos.data(), geo->numVertices, tris.data(), geo->numTriangles,
		                                existing.data(), smoothed.data(), creaseAngleDeg)){
			for(int32 v = 0; v < geo->numVertices; v++){
				mt->normals[v].x = smoothed[v].x;
				mt->normals[v].y = smoothed[v].y;
				mt->normals[v].z = smoothed[v].z;
			}
			updated = true;
		}
	}

	if(updated)
		geo->lockedSinceInst |= rw::Geometry::LOCKNORMALS;
}

void
SmoothVehicleClumpNormals(rw::Clump *clump, float creaseAngleDeg)
{
	if(clump == nil)
		return;
	FORLIST(lnk, clump->atomics)
		SmoothVehicleAtomicNormals(rw::Atomic::fromClump(lnk), creaseAngleDeg);
}

void
AttachVehiclePipe(rw::Atomic *atomic)
{
	atomic->pipeline = vehiclePipe;
}

void
AttachVehiclePipe(rw::Clump *clump)
{
	FORLIST(lnk, clump->atomics)
		AttachVehiclePipe(rw::Atomic::fromClump(lnk));
}



/*
 * Neo World pipe
 */

bool LightmapEnable = true;
float LightmapMult = 1.0f;
InterpolatedFloat WorldLightmapBlend(1.0f);
rw::ObjPipeline *worldPipe;

void
AttachWorldPipe(rw::Atomic *atomic)
{
	atomic->pipeline = worldPipe;
}

void
AttachWorldPipe(rw::Clump *clump)
{
	FORLIST(lnk, clump->atomics)
		AttachWorldPipe(rw::Atomic::fromClump(lnk));
}




/*
 * Neo Gloss pipe
 */

bool GlossEnable = true;
float GlossMult = 1.0f;
rw::ObjPipeline *glossPipe;

rw::Texture*
GetGlossTex(rw::Material *mat)
{
	if(neoTxd == nil)
		return nil;
	CustomMatExt *ext = GetCustomMatExt(mat);
	if(!ext->haveGloss){
		char glossname[128];
		strcpy(glossname, mat->texture->name);
		strcat(glossname, "_gloss");
		ext->glossTex = neoTxd->find(glossname);
		ext->haveGloss = true;
	}
	return ext->glossTex;
}

void
AttachGlossPipe(rw::Atomic *atomic)
{
	atomic->pipeline = glossPipe;
}

void
AttachGlossPipe(rw::Clump *clump)
{
	FORLIST(lnk, clump->atomics)
		AttachGlossPipe(rw::Atomic::fromClump(lnk));
}



/*
 * Neo Rim pipes
 */

bool RimlightEnable = false;
float RimlightMult = 1.0f;
InterpolatedColor RampStart(Color(0.0f, 0.0f, 0.0f, 1.0f));
InterpolatedColor RampEnd(Color(1.0f, 1.0f, 1.0f, 1.0f));
InterpolatedFloat Offset(0.5f);
InterpolatedFloat Scale(1.5f);
InterpolatedFloat Scaling(2.0f);
rw::ObjPipeline *rimPipe;
rw::ObjPipeline *rimSkinPipe;

void
AttachRimPipe(rw::Atomic *atomic)
{
	if(rw::Skin::get(atomic->geometry))
		atomic->pipeline = rimSkinPipe;
	else
		atomic->pipeline = rimPipe;
}

void
AttachRimPipe(rw::Clump *clump)
{
	FORLIST(lnk, clump->atomics)
		AttachRimPipe(rw::Atomic::fromClump(lnk));
}

/*
 * High level stuff
 */

void
CustomPipeInit(void)
{
	RwStream *stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, "neo/neo.txd");
	if(stream == nil)
		printf("Error: couldn't open 'neo/neo.txd'\n");
	else{
		if(RwStreamFindChunk(stream, rwID_TEXDICTIONARY, nil, nil))
			neoTxd = RwTexDictionaryGtaStreamRead(stream);
		RwStreamClose(stream, nil);
	}

	EnvMapInit();

	CreateVehiclePipe();
	CreateWorldPipe();
	CreateGlossPipe();
	CreateRimLightPipes();
}

void
CustomPipeShutdown(void)
{
	DestroyVehiclePipe();
	DestroyWorldPipe();
	DestroyGlossPipe();
	DestroyRimLightPipes();

	EnvMapShutdown();

	if(neoTxd){
		neoTxd->destroy();
		neoTxd = nil;
	}
}

void
CustomPipeRegister(void)
{
#ifdef RW_OPENGL
	CustomPipeRegisterGL();
#endif

	CustomMatOffset = rw::Material::registerPlugin(sizeof(CustomMatExt), MAKECHUNKID(rwVENDORID_ROCKSTAR, 0x80),
		CustomMatCtor, nil, CustomMatCopy);
	rw::Material::registerPluginStream(0x0253F2FC, SaCarEnvMatRead, nil, nil);
	rw::Material::registerPluginStream(0x0253F2F6, SaCarSpecMatRead, nil, nil);
#ifdef CUSTOM_MODELS
	SAStaticModel::RegisterPlugins();
#endif
}


// Load textures from TXD parent chain / vehicle.txd / generic as fallback

rw::TexDictionary *genericTxd;
rw::Texture *(*defaultFindCB)(const char *name);

static rw::Texture*
customFindCB(const char *name)
{
	rw::Texture *res = defaultFindCB(name);
	if(res == nil)
		res = CTxdStore::FindTextureInHierarchy(CTxdStore::GetCurrentTxdSlot(), name);
	if(res == nil && genericTxd)
		res = genericTxd->find(name);
	return res;
}

void
SetTxdFindCallback(void)
{
	int slot = CTxdStore::FindTxdSlot("generic");
	CTxdStore::AddRef(slot);
	// TODO: function for this
	genericTxd = CTxdStore::GetSlot(slot)->texDict;
	assert(genericTxd);
	if(defaultFindCB == nil)
		defaultFindCB = rw::Texture::findCB;
	rw::Texture::findCB = customFindCB;
}

}

#endif
