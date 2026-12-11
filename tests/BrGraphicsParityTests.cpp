// Regression & parity test suite for BLAYZ RUSSIA graphics Stages 1-3:
// 1. Stage 1: brformats rwEXTRAVERTCOL & rwBRMAT stream round-trip, br::fixTree
//    Generic MatFX10 -> rwBRMAT extraction, brtex::collectTextureNames,
//    SAStaticModel ExtraVertColors merge, and librw uniform state round-trips.
// 2. Stage 2: CustomTimecycle 22x8 JSON + presets + colorcycle.dat 3x4 grading +
//    EvalNightFactor/EvalEmissiveBlink + SkyUnderRGB + PostFX1/2 contrast;
//    CustomZones weather.json snow; CWeather & CTimeCycle 22-weather % 6 safety;
//    Lights.cpp 1.5x ambient boost; PostFX vignette & inline grading state.
// 3. Stage 3: CCustomModels::FindAnyTexture hierarchy & current-TXD precedence.
#include "common.h"

#include "brformats.h"
#include "brtex.h"
#include "SAStaticModel.h"
#include "CustomTimecycle.h"
#include "CustomZones.h"
#include "CustomModels.h"
#include "TxdStore.h"
#include "Timecycle.h"
#include "Weather.h"
#include "Lights.h"
#include "postfx.h"

#include "Clock.h"
#include "Coronas.h"
#include "ColStore.h"
#include "Camera.h"
#include "DMAudio.h"
#include "FileLoader.h"
#include "FileMgr.h"
#include "Frontend.h"
#include "Game.h"
#include "General.h"
#include "GL3Atmosphere.h"
#include "MBlur.h"
#include "ModelInfo.h"
#include "Pad.h"
#include "Particle.h"
#include "Ped.h"
#include "PlayerInfo.h"
#include "Replay.h"
#include "Shadows.h"
#include "SpecialFX.h"
#include "Stats.h"
#include "Streaming.h"
#include "Timer.h"
#include "Vehicle.h"
#include "VehicleModelInfo.h"
#include "World.h"
#include "ZoneCull.h"
#include "skeleton.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

#ifdef main
#undef main
#endif

static void Check(bool cond, const char *msg)
{
	if(!cond){
		std::fprintf(stderr, "BrGraphicsParityTests FAILED: %s\n", msg);
		std::abort();
	}
}

static bool Near(float a, float b, float eps = 1.0e-3f)
{
	return std::fabs(a - b) <= eps;
}

// ---------------------------------------------------------------------------
// Minimal engine/RW stubs (real librw handles Engine, Geometry, Clump, TXD)
// ---------------------------------------------------------------------------
bool GL3Atmosphere::Enabled = true;

char gString[256];
uint8 work_buff[55000];
uint32 CTimer::m_FrameCounter = 1;
uint32 CTimer::m_snTimeInMilliseconds = 0;
float CTimer::ms_fTimeStep = 1.0f;

CStreamingInfo CStreaming::ms_aInfoForModel[NUMSTREAMINFO];
CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[MODELINFOSIZE];
CBaseModelInfo *CModelInfo::GetModelInfo(const char *, int *id) { if(id) *id = -1; return nil; }
RwTexture *CVehicleModelInfo::ms_pLightsTexture = nil;
RwTexture *CVehicleModelInfo::ms_pLightsOnTexture = nil;

uint8 CClock::ms_nGameClockHours = 12;
uint8 CClock::ms_nGameClockMinutes = 0;
uint16 CClock::ms_nGameClockSeconds = 0;
void CClock::SetGameClock(uint8 h, uint8 m)
{
	ms_nGameClockHours = h;
	ms_nGameClockMinutes = m;
}

float CCoronas::LightsMult = 1.0f;
int32 CCullZones::CurrentFlags_Camera = 0;
int32 CCullZones::CurrentFlags_Player = 0;
int32 CGame::currArea = AREA_MAIN_MAP;
bool CGame::CanSeeOutSideFromCurrArea(void) { return true; }
CVector FindPlayerCoors(void) { return CVector(0.0f, 0.0f, 0.0f); }
CPlayerPed *FindPlayerPed(void) { return nil; }
CVehicle *FindPlayerVehicle(void) { return nil; }
uint8 CReplay::Mode = MODE_RECORD;
bool CSpecialFX::bSnapShotActive = false;
int32 CStats::NoMoreHurricanes = 0;
CCamera TheCamera;
cDMAudio DMAudio;
CPad Pads[MAX_PADS];
CMenuManager FrontEndMenuManager;
RsGlobalType RsGlobal;

CMenuManager::CMenuManager(void) {}
void CMenuManager::UnloadTextures(void) {}

int myrand(void) { return 0; }
CCamera::CCamera(void) {}
void CCam::Init(void) {}
CCamPathSplines::CCamPathSplines(void) : m_arr_PathData(nil) {}
void CSprite2d::Delete(void) {}
bool CCamera::GetLookingForwardFirstPerson(void) { return false; }
bool CCamera::GetLookingLRBFirstPerson(void) { return false; }
CPad *CPad::GetPad(int) { return &Pads[0]; }
void CPad::StartShake(int16, uint8) {}
void cDMAudio::PlayOneShot(int32, uint16, float) {}
int32 cDMAudio::CreateEntity(eAudioType, void *) { return -1; }
void cDMAudio::SetEntityStatus(int32, uint8) {}
void CShadows::CalcPedShadowValues(CVector, float *, float *, float *, float *, float *, float *) {}
void CCamera::SetMotionBlur(int32, int32, int32, int32, int32) {}
CParticle *CParticle::AddParticle(tParticleType, CVector const &, CVector const &, CEntity *, float, RwRGBA const &, int32, int32, int32, int32) { return nil; }
CParticle *CParticle::AddParticle(tParticleType, CVector const &, CVector const &, CEntity *, float, int32, int32, int32, int32) { return nil; }
void CParticle::RemovePSystem(tParticleType) {}
float CParticle::m_CosTable[CParticle::SIN_COS_TABLE_SIZE];
float CParticle::m_SinTable[CParticle::SIN_COS_TABLE_SIZE];
bool CPed::CheckIfInTheAir(void) { return false; }
bool CVehicle::CarHasRoof(void) { return true; }
float CWorld::FindGroundZFor3DCoord(float, float, float, bool *) { return 0.0f; }
bool CWorld::ProcessVerticalLine(const CVector &, float, CColPoint &, CEntity *&, bool, bool, bool, bool, bool, bool, CStoredCollPoly *) { return false; }

namespace rw { namespace gl3 {
void Shader::destroy(void) {}
}}

extern RwRGBAReal AmbientLightColourForFrame_PedsCarsAndObjects;

void CFileMgr::SetDir(const char *) {}
ssize_t CFileMgr::LoadFile(const char *, uint8 *, int, const char *) { return -1; }
int32 CFileMgr::OpenFile(const char *, const char *) { return -1; }
size_t CFileMgr::Read(int, char *, ssize_t) { return 0; }
int32 CFileMgr::CloseFile(int32) { return 0; }
FILE *_fcaseopen(const char *p, const char *m) { return std::fopen(p, m); }
void DebugLogPrintf(const char *, ...) {}
void re3_log(const char *, const char *, unsigned int, const char *, const char *, ...) {}
void re3_assert(const char *, const char *, unsigned int, const char *) { std::abort(); }

static std::vector<std::string> g_images;
extern "C" bool CdStreamAddImage(const char *p) { g_images.push_back(p); return true; }
extern "C" int32 CdStreamGetNumImages(void) { return (int32)g_images.size(); }
extern "C" char *CdStreamGetImageName(int cd) { return &g_images.at(cd)[0]; }
extern "C" int32 CdStreamRead(int32, void *, uint32, uint32) { return 0; }
extern "C" int32 CdStreamSync(int32) { return 0; }
char *CColStore::GetColName(int32) { static char w[] = "world"; return w; }
bool CColStore::LoadCol(int32, uint8 *, int32) { return true; }
bool CFileLoader::LoadAtomicFile(RwStream *, uint32) { return false; }
bool CFileLoader::LoadClumpFile(RwStream *, uint32) { return false; }
bool CFileLoader::StartLoadClumpFile(RwStream *, uint32) { return false; }
bool CFileLoader::FinishLoadClumpFile(RwStream *, uint32) { return false; }

// Thin RenderWare C wrappers backed by real headless librw
RwTexDictionary *RwTexDictionaryCreate(void) { return (RwTexDictionary*)rw::TexDictionary::create(); }
RwBool RwTexDictionaryDestroy(RwTexDictionary *d)
{
	if(d) ((rw::TexDictionary*)d)->destroy();
	return true;
}
RwTexDictionary *RwTexDictionaryGetCurrent(void) { return (RwTexDictionary*)rw::TexDictionary::getCurrent(); }
RwTexDictionary *RwTexDictionarySetCurrent(RwTexDictionary *d)
{
	rw::TexDictionary::setCurrent((rw::TexDictionary*)d);
	return d;
}
RwTexture *RwTexDictionaryFindNamedTexture(RwTexDictionary *d, const char *n)
{
	return d ? (RwTexture*)((rw::TexDictionary*)d)->find(n) : nil;
}
RwTexture *RwTexDictionaryAddTexture(RwTexDictionary *d, RwTexture *t)
{
	if(d && t) ((rw::TexDictionary*)d)->add((rw::Texture*)t);
	return t;
}
const RwTexDictionary *RwTexDictionaryForAllTextures(const RwTexDictionary *, RwTextureCallBack, void *) { return nil; }
RwTexDictionary *RwTexDictionaryGtaStreamRead(RwStream *) { return nil; }
RwStream *RwStreamOpen(RwStreamType, RwStreamAccessType, const void *) { return nil; }
RwBool RwStreamClose(RwStream *, void *) { return true; }
RwBool RwStreamFindChunk(RwStream *, RwUInt32, RwUInt32 *, RwUInt32 *) { return false; }
RwRaster *RwRasterCreate(RwInt32, RwInt32, RwInt32, RwInt32) { return nil; }
RwUInt8 *RwRasterLock(RwRaster *, RwUInt8, RwInt32) { return nil; }
RwBool RwRasterDestroy(RwRaster *r) { if(r) ((rw::Raster*)r)->destroy(); return true; }
RwTexture *RwTextureCreate(RwRaster *r) { return (RwTexture*)rw::Texture::create((rw::Raster*)r); }
RwTexture *RwTextureSetAddressing(RwTexture *t, RwTextureAddressMode) { return t; }
RwTexture *RwTextureSetFilterMode(RwTexture *t, RwTextureFilterMode) { return t; }
RwTexture *RwTextureAddRef(RwTexture *t) { if(t) ((rw::Texture*)t)->addRef(); return t; }
RwBool RwTextureDestroy(RwTexture *t) { if(t) ((rw::Texture*)t)->destroy(); return true; }

static RwRGBAReal g_lastAmbientSet = { 0, 0, 0, 0 };
RpLight *RpLightSetColor(RpLight *light, const RwRGBAReal *color)
{
	if(light && color){
		((rw::Light*)light)->color = *(const rw::RGBAf*)color;
		g_lastAmbientSet = *color;
	}
	return light;
}
RwFrame *RpLightGetFrame(const RpLight *light) { return light ? (RwFrame*)((const rw::Light*)light)->getFrame() : nil; }
RwMatrix *RwFrameGetMatrix(RwFrame *f) { return f ? (RwMatrix*)&((rw::Frame*)f)->matrix : nil; }
RwMatrix *RwMatrixTransform(RwMatrix *m, const RwMatrix *, RwOpCombineType) { return m; }
RwBool RwMatrixDestroy(RwMatrix *m) { if(m) ((rw::Matrix*)m)->destroy(); return true; }
RwFrame *RwFrameTransform(RwFrame *f, const RwMatrix *, RwOpCombineType) { return f; }
RwBool RwRenderStateSet(RwRenderState, void *) { return true; }
RwBool RwIm2DRenderIndexedPrimitive(RwPrimitiveType, RwIm2DVertex *, RwInt32, RwImVertexIndex *, RwInt32) { return true; }
RwCamera *RwCameraSetFarClipPlane(RwCamera *c, RwReal) { return c; }
RwCamera *RwCameraSetNearClipPlane(RwCamera *c, RwReal) { return c; }
RwCamera *RwCameraSetFogDistance(RwCamera *c, RwReal) { return c; }

// ---------------------------------------------------------------------------
// Helpers for building binary RW chunks & store ZIP archives
// ---------------------------------------------------------------------------
static void PutU16(std::vector<uint8> &out, uint16 v)
{
	out.push_back((uint8)(v & 0xFF));
	out.push_back((uint8)((v >> 8) & 0xFF));
}
static void PutU32(std::vector<uint8> &out, uint32 v)
{
	for(int i = 0; i < 4; i++)
		out.push_back((uint8)(v >> (8 * i)));
}
static void PutF32(std::vector<uint8> &out, float v)
{
	uint32 u;
	std::memcpy(&u, &v, 4);
	PutU32(out, u);
}
static std::vector<uint8> Chunk(uint32 id, const std::vector<uint8> &body, uint32 lib = br::SA_LIBID)
{
	std::vector<uint8> out;
	PutU32(out, id);
	PutU32(out, (uint32)body.size());
	PutU32(out, lib);
	out.insert(out.end(), body.begin(), body.end());
	return out;
}
static void Append(std::vector<uint8> &dst, const std::vector<uint8> &src)
{
	dst.insert(dst.end(), src.begin(), src.end());
}
static std::vector<uint8> MakeStrChunk(const char *s)
{
	std::vector<uint8> b(s, s + std::strlen(s) + 1);
	while(b.size() % 4) b.push_back(0);
	return Chunk(br::rwSTRING, b);
}
static std::vector<uint8> MakeTextureChunk(const char *name)
{
	std::vector<uint8> fl;
	PutU32(fl, 0x1102u);
	std::vector<uint8> tb;
	Append(tb, Chunk(br::rwSTRUCT, fl));
	Append(tb, MakeStrChunk(name));
	Append(tb, MakeStrChunk(""));
	Append(tb, Chunk(br::rwEXTENSION, {}));
	return Chunk(br::rwTEXTURE, tb);
}

static std::vector<uint8> MakeStoreZip(const std::vector<std::pair<std::string, std::string>> &files)
{
	std::vector<uint8> out, cd;
	for(size_t i = 0; i < files.size(); i++){
		const std::string &name = files[i].first;
		const std::string &data = files[i].second;
		uint32 lfh = (uint32)out.size();
		PutU32(out, 0x04034B50u); PutU16(out, 20); PutU16(out, 0); PutU16(out, 0);
		PutU16(out, 0); PutU16(out, 0); PutU32(out, 0);
		PutU32(out, (uint32)data.size()); PutU32(out, (uint32)data.size());
		PutU16(out, (uint16)name.size()); PutU16(out, 0);
		out.insert(out.end(), name.begin(), name.end());
		out.insert(out.end(), data.begin(), data.end());

		PutU32(cd, 0x02014B50u); PutU16(cd, 20); PutU16(cd, 20); PutU16(cd, 0);
		PutU16(cd, 0); PutU16(cd, 0); PutU16(cd, 0); PutU32(cd, 0);
		PutU32(cd, (uint32)data.size()); PutU32(cd, (uint32)data.size());
		PutU16(cd, (uint16)name.size()); PutU16(cd, 0); PutU16(cd, 0);
		PutU16(cd, 0); PutU16(cd, 0); PutU32(cd, 0); PutU32(cd, lfh);
		cd.insert(cd.end(), name.begin(), name.end());
	}
	uint32 cdOff = (uint32)out.size();
	out.insert(out.end(), cd.begin(), cd.end());
	PutU32(out, 0x06054B50u); PutU16(out, 0); PutU16(out, 0);
	PutU16(out, (uint16)files.size()); PutU16(out, (uint16)files.size());
	PutU32(out, (uint32)cd.size()); PutU32(out, cdOff); PutU16(out, 0);
	return out;
}

// Build a valid RW 3.6 Clump DFF carrying rwEXTRAVERTCOL + rwBRMAT or Generic MatFX10
static std::vector<uint8> BuildBrDffFixture(bool useGenericMatFx10, uint8 nightR, uint8 nightG, uint8 nightB)
{
	// FrameList (1 identity frame)
	std::vector<uint8> fl;
	PutU32(fl, 1);
	for(int i = 0; i < 12; i++){
		float v = (i == 0 || i == 4 || i == 8) ? 1.0f : 0.0f;
		PutF32(fl, v);
	}
	PutU32(fl, 0xFFFFFFFFu); // parent = -1
	PutU32(fl, 0);           // flags
	std::vector<uint8> frameListBody;
	Append(frameListBody, Chunk(br::rwSTRUCT, fl));
	Append(frameListBody, Chunk(br::rwEXTENSION, {}));

	// Material (with diffuse texture + either direct rwBRMAT or Generic MatFX10)
	std::vector<uint8> matStruct;
	PutU32(matStruct, 0);
	matStruct.push_back(255); matStruct.push_back(255); matStruct.push_back(255); matStruct.push_back(200);
	PutU32(matStruct, 0);
	PutU32(matStruct, 1); // textured
	PutF32(matStruct, 1.0f); PutF32(matStruct, 1.0f); PutF32(matStruct, 1.0f);

	std::vector<uint8> matExt;
	if(!useGenericMatFx10){
		br::BrMatExtData brm;
		brm.flags = br::BR_MAT_SMOOTH_ALPHA | br::BR_MAT_TWO_SIDED |
		            br::BR_MAT_EMISSIVE | br::BR_MAT_HAS_EMISSION | br::BR_MAT_LIGHTMAP;
		brm.emissionColor[0] = 0.8f;
		brm.emissionColor[1] = 0.4f;
		brm.emissionColor[2] = 0.2f;
		brm.emissionColor[3] = 1.5f;
		brm.emissionStrength = 2.5f;
		brm.emissionPulse = 3.0f;
		std::strncpy(brm.emissionTex, "neon_sign_em", 31);
		std::strncpy(brm.lightMapTex, "bldg_lm01", 31);
		br::RwNode brmNode = br::buildBrMatNode(brm);
		Append(matExt, Chunk(br::rwBRMAT, brmNode.data));
	}else{
		// Construct BR MatFX type 10 Generic blob matching parseGenericParams layout:
		// effectsType=10, slot0Type=10, then 9 sections: tex, tex2, float, vec2, vec3, vec4, mat4, str, int
		std::vector<uint8> fx;
		PutU32(fx, 10); // effectsType = 10
		PutU32(fx, 10); // slot 0 type = 10
		auto addKey = [&](const char *k){
			uint32 len = (uint32)std::strlen(k);
			PutU32(fx, len);
			fx.insert(fx.end(), k, k + len);
		};
		// 1: textures
		PutU32(fx, 2);
		std::vector<uint8> emChunk = MakeTextureChunk("gen_em_tex.png");
		std::vector<uint8> lmChunk = MakeTextureChunk("gen_lm_tex");
		addKey("emissionTex"); fx.insert(fx.end(), emChunk.begin(), emChunk.end());
		addKey("lightMapTex"); fx.insert(fx.end(), lmChunk.begin(), lmChunk.end());
		// 2: textures2
		PutU32(fx, 0);
		// 3: float
		PutU32(fx, 2);
		addKey("emissionStrength"); PutF32(fx, 2.25f);
		addKey("emissionPulse"); PutF32(fx, 1.75f);
		// 4: vec2
		PutU32(fx, 0);
		// 5: vec3
		PutU32(fx, 0);
		// 6: vec4
		PutU32(fx, 1);
		addKey("emissionColor"); PutF32(fx, 1.0f); PutF32(fx, 0.5f); PutF32(fx, 0.25f); PutF32(fx, 1.0f);
		// 7: mat4
		PutU32(fx, 0);
		// 8: string
		PutU32(fx, 1);
		addKey("materialName");
		const char *mn = "pbrBuilding";
		PutU32(fx, (uint32)std::strlen(mn));
		fx.insert(fx.end(), mn, mn + std::strlen(mn));
		// 9: int
		PutU32(fx, 2);
		addKey("opacityMode"); PutU32(fx, 1);
		addKey("isTwoSided"); PutU32(fx, 1);
		Append(matExt, Chunk(br::rwMATFX, fx));
	}

	std::vector<uint8> matBody;
	Append(matBody, Chunk(br::rwSTRUCT, matStruct));
	Append(matBody, MakeTextureChunk("wall_diff"));
	Append(matBody, Chunk(br::rwEXTENSION, matExt));

	std::vector<uint8> matListStruct;
	PutU32(matListStruct, 1);
	PutU32(matListStruct, 0xFFFFFFFFu);
	std::vector<uint8> matListBody;
	Append(matListBody, Chunk(br::rwSTRUCT, matListStruct));
	Append(matListBody, Chunk(br::rwMATERIAL, matBody));

	// Geometry: 3 vertices, 1 triangle, POSITIONS | TEXTURED | PRELIT | NORMALS | LIGHT | MODULATE
	const uint32 geomFlags = 0x02u | 0x04u | 0x08u | 0x10u | 0x20u | 0x40u | (1u << 16);
	std::vector<uint8> gs;
	PutU32(gs, geomFlags);
	PutU32(gs, 1); // numTriangles
	PutU32(gs, 3); // numVertices
	PutU32(gs, 1); // numMorphTargets
	// Day vertex colors (3 * RGBA)
	for(int i = 0; i < 3; i++){
		gs.push_back(200); gs.push_back(210); gs.push_back(220); gs.push_back(255);
	}
	// UVs (3 * UV)
	for(int i = 0; i < 3; i++){
		PutF32(gs, 0.25f * i); PutF32(gs, 0.5f);
	}
	// Triangle: v1, v0, matId, v2 (RW 3.x uint16 layout: v[1], v[0], mat, v[2])
	PutU16(gs, 1); PutU16(gs, 0); PutU16(gs, 0); PutU16(gs, 2);
	// MorphTarget sphere + hasVerts + hasNorms + vertices + normals
	PutF32(gs, 0.0f); PutF32(gs, 0.0f); PutF32(gs, 0.0f); PutF32(gs, 2.0f);
	PutU32(gs, 1); PutU32(gs, 1);
	PutF32(gs, 0.0f); PutF32(gs, 0.0f); PutF32(gs, 0.0f);
	PutF32(gs, 1.0f); PutF32(gs, 0.0f); PutF32(gs, 0.0f);
	PutF32(gs, 0.0f); PutF32(gs, 1.0f); PutF32(gs, 0.0f);
	for(int i = 0; i < 3; i++){
		PutF32(gs, 0.0f); PutF32(gs, 0.0f); PutF32(gs, 1.0f);
	}

	// ExtraVertColors chunk (0x0253F2F9): magic u32 (0 = non-zero or 1) + 3 * RGBA
	std::vector<uint8> evc;
	PutU32(evc, 1);
	for(int i = 0; i < 3; i++){
		evc.push_back(nightR); evc.push_back(nightG); evc.push_back(nightB); evc.push_back(255);
	}
	std::vector<uint8> geomExt;
	Append(geomExt, Chunk(br::rwEXTRAVERTCOL, evc));

	std::vector<uint8> geomBody;
	Append(geomBody, Chunk(br::rwSTRUCT, gs));
	Append(geomBody, Chunk(br::rwMATLIST, matListBody));
	Append(geomBody, Chunk(br::rwEXTENSION, geomExt));

	std::vector<uint8> geomListStruct;
	PutU32(geomListStruct, 1);
	std::vector<uint8> geomListBody;
	Append(geomListBody, Chunk(br::rwSTRUCT, geomListStruct));
	Append(geomListBody, Chunk(br::rwGEOMETRY, geomBody));

	// Atomic
	std::vector<uint8> atomicStruct;
	PutU32(atomicStruct, 0); // frameIndex
	PutU32(atomicStruct, 0); // geomIndex
	PutU32(atomicStruct, 5); // flags
	PutU32(atomicStruct, 0); // unused
	std::vector<uint8> atomicBody;
	Append(atomicBody, Chunk(br::rwSTRUCT, atomicStruct));
	Append(atomicBody, Chunk(br::rwEXTENSION, {}));

	// Clump
	std::vector<uint8> clumpStruct;
	PutU32(clumpStruct, 1); PutU32(clumpStruct, 0); PutU32(clumpStruct, 0);
	std::vector<uint8> clumpBody;
	Append(clumpBody, Chunk(br::rwSTRUCT, clumpStruct));
	Append(clumpBody, Chunk(br::rwFRAMELIST, frameListBody));
	Append(clumpBody, Chunk(br::rwGEOMLIST, geomListBody));
	Append(clumpBody, Chunk(br::rwATOMIC, atomicBody));
	Append(clumpBody, Chunk(br::rwEXTENSION, {}));
	return Chunk(br::rwCLUMP, clumpBody);
}

// ---------------------------------------------------------------------------
// Stage 1 tests: brformats + brtex + librw ExtraVertColors / BrMaterialExt / uniforms
// ---------------------------------------------------------------------------
static void TestStage1FormatsPluginsAndUniforms(void)
{
	// Verify BR RW plugin IDs
	Check(br::rw2DFX == 0x0253F2F8u, "rw2DFX ID");
	Check(br::rwEXTRAVERTCOL == 0x0253F2F9u, "rwEXTRAVERTCOL ID");
	Check(br::rwMATFX == 0x120u, "rwMATFX ID");
	Check(br::rwBRMAT == 0x52424D54u, "rwBRMAT ID");

	// 1a. Direct rwEXTRAVERTCOL + rwBRMAT stream read into librw
	std::vector<uint8> fixedDirect = BuildBrDffFixture(false, 12, 34, 56);
	br::RwFixStats st1;
	Check(br::normalizeDffToSA(fixedDirect, st1), "normalizeDffToSA direct failed");

	std::vector<std::string> texNamesDirect;
	brtex::collectTextureNames(fixedDirect.data(), fixedDirect.size(), texNamesDirect);
	auto hasTex = [](const std::vector<std::string> &v, const char *s){
		for(const auto &x : v) if(x == s) return true;
		return false;
	};
	Check(hasTex(texNamesDirect, "wall_diff"), "collectTextureNames diffuse");
	Check(hasTex(texNamesDirect, "neon_sign_em"), "collectTextureNames rwBRMAT emissionTex");
	Check(hasTex(texNamesDirect, "bldg_lm01"), "collectTextureNames rwBRMAT lightMapTex");

	// Read with librw Clump::streamRead
	rw::StreamMemory mem;
	mem.open(fixedDirect.data(), (rw::uint32)fixedDirect.size());
	Check(rw::findChunk(&mem, rw::ID_CLUMP, nil, nil), "find clump chunk");
	rw::Clump *clump = rw::Clump::streamRead(&mem);
	Check(clump != nil, "Clump::streamRead direct");
	Check(!clump->atomics.isEmpty(), "clump has atomics");
	rw::Atomic *atomic = rw::Atomic::fromClump(clump->atomics.link.next);
	Check(atomic && atomic->geometry, "atomic & geometry present");

	const rw::RGBA *evc = rw::getExtraVertColors(atomic->geometry);
	Check(evc != nil, "ExtraVertColors loaded by librw");
	Check(evc[0].red == 12 && evc[0].green == 34 && evc[0].blue == 56 && evc[0].alpha == 255,
	      "ExtraVertColors byte values preserved");

	const rw::BrMaterialExt *ext = rw::getBrMaterialExt(atomic->geometry->matList.materials[0]);
	Check(ext != nil, "BrMaterialExt loaded by librw");
	Check((ext->flags & rw::BR_MATF_SMOOTH_ALPHA) != 0, "BR_MATF_SMOOTH_ALPHA flag");
	Check((ext->flags & rw::BR_MATF_TWO_SIDED) != 0, "BR_MATF_TWO_SIDED flag");
	Check((ext->flags & rw::BR_MATF_EMISSIVE) != 0, "BR_MATF_EMISSIVE flag");
	Check((ext->flags & rw::BR_MATF_LIGHTMAP) != 0, "BR_MATF_LIGHTMAP flag");
	Check(Near(ext->emissionStrength, 2.5f) && Near(ext->emissionPulse, 3.0f), "emission strength/pulse");
	Check(std::strcmp(ext->emissionTexName, "neon_sign_em") == 0, "emissionTexName");
	Check(std::strcmp(ext->lightMapTexName, "bldg_lm01") == 0, "lightMapTexName");

	// Merge through SAStaticModel::TakeAtomic and verify ExtraVertColors survive
	const char *err = nil;
	rw::Atomic *taken = SAStaticModel::TakeAtomic(clump, &err);
	Check(taken != nil, err ? err : "TakeAtomic failed");
	const rw::RGBA *takenEvc = rw::getExtraVertColors(taken->geometry);
	Check(takenEvc != nil && takenEvc[1].red == 12 && takenEvc[1].green == 34 && takenEvc[1].blue == 56,
	      "SAStaticModel::TakeAtomic preserved ExtraVertColors");
	if(rw::Frame *tf = taken->getFrame()){
		taken->setFrame(nil);
		tf->destroy();
	}
	taken->destroy();
	clump->destroy();

	// 1b. Generic MatFX10 -> rwBRMAT conversion through br::normalizeDffToSA
	std::vector<uint8> fixedGen = BuildBrDffFixture(true, 99, 88, 77);
	br::RwFixStats st2;
	Check(br::normalizeDffToSA(fixedGen, st2), "normalizeDffToSA Generic MatFX10 failed");
	std::vector<std::string> texNamesGen;
	brtex::collectTextureNames(fixedGen.data(), fixedGen.size(), texNamesGen);
	Check(hasTex(texNamesGen, "gen_em_tex") && hasTex(texNamesGen, "gen_lm_tex"),
	      "MatFX10 -> rwBRMAT texture collection");

	rw::StreamMemory mem2;
	mem2.open(fixedGen.data(), (rw::uint32)fixedGen.size());
	Check(rw::findChunk(&mem2, rw::ID_CLUMP, nil, nil), "find gen clump");
	rw::Clump *clump2 = rw::Clump::streamRead(&mem2);
	Check(clump2 != nil, "Clump::streamRead Generic MatFX10");
	Check(!clump2->atomics.isEmpty(), "gen clump has atomics");
	rw::Atomic *a2 = rw::Atomic::fromClump(clump2->atomics.link.next);
	const rw::BrMaterialExt *ext2 = rw::getBrMaterialExt(a2->geometry->matList.materials[0]);
	Check(ext2 != nil, "BrMaterialExt extracted from Generic MatFX10");
	Check((ext2->flags & (rw::BR_MATF_BUILDING | rw::BR_MATF_SMOOTH_ALPHA | rw::BR_MATF_TWO_SIDED |
	                      rw::BR_MATF_EMISSIVE | rw::BR_MATF_LIGHTMAP)) != 0,
	      "BrMaterialExt flags from Generic MatFX10");
		Check(Near(ext2->emissionStrength, 2.25f) && Near(ext2->emissionPulse, 1.75f),
		      "Generic MatFX10 emissionStrength/emissionPulse");
		Check(std::strcmp(ext2->emissionTexName, "gen_em_tex") == 0, "Generic emissionTexName stripped ext");
		Check(std::strcmp(ext2->lightMapTexName, "gen_lm_tex") == 0, "Generic lightMapTexName");
		clump2->destroy();

		// 1b-2. Generic MatFX10 non-emissive material carrying default emissionColor +
		// emissionStrength=0.0f must NOT get BR_MAT_HAS_EMISSION or BR_MAT_EMISSIVE.
		{
			std::vector<uint8> fx0;
			PutU32(fx0, 10); PutU32(fx0, 10);
			auto addKey0 = [&](const char *k){
				uint32 len = (uint32)std::strlen(k);
				PutU32(fx0, len);
				fx0.insert(fx0.end(), k, k + len);
			};
			PutU32(fx0, 1); addKey0("diffuseTex"); { std::vector<uint8> dc = MakeTextureChunk("road_diff.png"); fx0.insert(fx0.end(), dc.begin(), dc.end()); }
			PutU32(fx0, 0);
			PutU32(fx0, 3);
			addKey0("emissionStrength"); PutF32(fx0, 0.0f);
			addKey0("emissionAlbedoMult"); PutF32(fx0, 1.0f);
			addKey0("emissionPulse"); PutF32(fx0, 0.0f);
			PutU32(fx0, 0); PutU32(fx0, 0);
			PutU32(fx0, 1); addKey0("emissionColor"); PutF32(fx0, 1.0f); PutF32(fx0, 1.0f); PutF32(fx0, 1.0f); PutF32(fx0, 1.0f);
			PutU32(fx0, 0);
			PutU32(fx0, 1); addKey0("materialName");
			{ const char *mn0 = "pbrBuilding"; PutU32(fx0, (uint32)std::strlen(mn0)); fx0.insert(fx0.end(), mn0, mn0 + std::strlen(mn0)); }
			PutU32(fx0, 0);
			std::vector<uint8> matStruct0;
			PutU32(matStruct0, 0); matStruct0.push_back(255); matStruct0.push_back(255); matStruct0.push_back(255); matStruct0.push_back(255);
			PutU32(matStruct0, 0); PutU32(matStruct0, 0); PutF32(matStruct0, 1.f); PutF32(matStruct0, 0.f); PutF32(matStruct0, 1.f);
			std::vector<uint8> matExt0; Append(matExt0, Chunk(br::rwMATFX, fx0));
			std::vector<uint8> matBody0; Append(matBody0, Chunk(br::rwSTRUCT, matStruct0)); Append(matBody0, Chunk(br::rwEXTENSION, matExt0));
			std::vector<uint8> mlS0; PutU32(mlS0, 1); PutU32(mlS0, 0xFFFFFFFFu);
			std::vector<uint8> mlB0; Append(mlB0, Chunk(br::rwSTRUCT, mlS0)); Append(mlB0, Chunk(br::rwMATERIAL, matBody0));
			std::vector<uint8> gs0; PutU32(gs0, 0x16u | (1u << 16)); PutU32(gs0, 1); PutU32(gs0, 3); PutU32(gs0, 1);
			for(int i=0;i<3;i++){ PutF32(gs0, 0.25f*i); PutF32(gs0, 0.5f); }
			PutU16(gs0,1); PutU16(gs0,0); PutU16(gs0,0); PutU16(gs0,2);
			PutF32(gs0,0); PutF32(gs0,0); PutF32(gs0,0); PutF32(gs0,2); PutU32(gs0,1); PutU32(gs0,1);
			PutF32(gs0,0); PutF32(gs0,0); PutF32(gs0,0); PutF32(gs0,1); PutF32(gs0,0); PutF32(gs0,0); PutF32(gs0,0); PutF32(gs0,1); PutF32(gs0,0);
			for(int i=0;i<3;i++){ PutF32(gs0,0); PutF32(gs0,0); PutF32(gs0,1); }
			std::vector<uint8> gb0; Append(gb0, Chunk(br::rwSTRUCT, gs0)); Append(gb0, Chunk(br::rwMATLIST, mlB0)); Append(gb0, Chunk(br::rwEXTENSION, {}));
			std::vector<uint8> gls0; PutU32(gls0, 1); std::vector<uint8> glb0; Append(glb0, Chunk(br::rwSTRUCT, gls0)); Append(glb0, Chunk(br::rwGEOMETRY, gb0));
			std::vector<uint8> fl0; PutU32(fl0, 1); for(int i=0;i<12;i++) PutF32(fl0, (i==0||i==4||i==8)?1.f:0.f); PutU32(fl0, 0xFFFFFFFFu); PutU32(fl0, 0);
			std::vector<uint8> flb0; Append(flb0, Chunk(br::rwSTRUCT, fl0)); Append(flb0, Chunk(br::rwEXTENSION, {}));
			std::vector<uint8> ats0; PutU32(ats0,0); PutU32(ats0,0); PutU32(ats0,5); PutU32(ats0,0);
			std::vector<uint8> atb0; Append(atb0, Chunk(br::rwSTRUCT, ats0)); Append(atb0, Chunk(br::rwEXTENSION, {}));
			std::vector<uint8> cls0; PutU32(cls0, 1); PutU32(cls0, 0); PutU32(cls0, 0);
			std::vector<uint8> clb0; Append(clb0, Chunk(br::rwSTRUCT, cls0)); Append(clb0, Chunk(br::rwFRAMELIST, flb0)); Append(clb0, Chunk(br::rwGEOMLIST, glb0)); Append(clb0, Chunk(br::rwATOMIC, atb0)); Append(clb0, Chunk(br::rwEXTENSION, {}));
			std::vector<uint8> nonEmDff = Chunk(br::rwCLUMP, clb0);
			br::RwFixStats st0;
			Check(br::normalizeDffToSA(nonEmDff, st0), "normalizeDffToSA non-emissive Generic");
			rw::StreamMemory mem0;
			mem0.open(nonEmDff.data(), (rw::uint32)nonEmDff.size());
			Check(rw::findChunk(&mem0, rw::ID_CLUMP, nil, nil), "find non-emissive clump");
			rw::Clump *clump0 = rw::Clump::streamRead(&mem0);
			Check(clump0 != nil && !clump0->atomics.isEmpty(), "read non-emissive clump");
			rw::Atomic *a0 = rw::Atomic::fromClump(clump0->atomics.link.next);
			const rw::BrMaterialExt *ext0 = rw::getBrMaterialExt(a0->geometry->matList.materials[0]);
			Check(ext0 != nil, "BrMaterialExt present for pbrBuilding");
			Check((ext0->flags & (rw::BR_MATF_EMISSIVE | rw::BR_MATF_HAS_EMISSION)) == 0,
			      "non-emissive Generic with emissionStrength=0 must NOT set BR_MATF_HAS_EMISSION");
			clump0->destroy();
		}

		// 1b-3. Generic MatFX10 explicit non-emissive material ("pbrBuilding") with NO emissionTex
		// must NOT become emissive/pulsing even if template floats emissionStrength/emissionPulse are non-zero.
		{
			std::vector<uint8> fxB;
			PutU32(fxB, 10); PutU32(fxB, 10);
			auto addKeyB = [&](const char *k){
				uint32 len = (uint32)std::strlen(k);
				PutU32(fxB, len);
				fxB.insert(fxB.end(), k, k + len);
			};
			PutU32(fxB, 1); addKeyB("diffuseTex"); { std::vector<uint8> dc = MakeTextureChunk("wall_diff.png"); fxB.insert(fxB.end(), dc.begin(), dc.end()); }
			PutU32(fxB, 0);
			PutU32(fxB, 3);
			addKeyB("emissionStrength"); PutF32(fxB, 1.5f);
			addKeyB("emissionAlbedoMult"); PutF32(fxB, 1.0f);
			addKeyB("emissionPulse"); PutF32(fxB, 1.0f);
			PutU32(fxB, 0); PutU32(fxB, 0);
			PutU32(fxB, 1); addKeyB("emissionColor"); PutF32(fxB, 1.0f); PutF32(fxB, 1.0f); PutF32(fxB, 1.0f); PutF32(fxB, 1.0f);
			PutU32(fxB, 0);
			PutU32(fxB, 1); addKeyB("materialName");
			{ const char *mnB = "pbrBuilding"; PutU32(fxB, (uint32)std::strlen(mnB)); fxB.insert(fxB.end(), mnB, mnB + std::strlen(mnB)); }
			PutU32(fxB, 0);
			std::vector<uint8> matStructB;
			PutU32(matStructB, 0); matStructB.push_back(255); matStructB.push_back(255); matStructB.push_back(255); matStructB.push_back(255);
			PutU32(matStructB, 0); PutU32(matStructB, 0); PutF32(matStructB, 1.f); PutF32(matStructB, 0.f); PutF32(matStructB, 1.f);
			std::vector<uint8> matExtB; Append(matExtB, Chunk(br::rwMATFX, fxB));
			std::vector<uint8> matBodyB; Append(matBodyB, Chunk(br::rwSTRUCT, matStructB)); Append(matBodyB, Chunk(br::rwEXTENSION, matExtB));
			std::vector<uint8> mlSB; PutU32(mlSB, 1); PutU32(mlSB, 0xFFFFFFFFu);
			std::vector<uint8> mlBB; Append(mlBB, Chunk(br::rwSTRUCT, mlSB)); Append(mlBB, Chunk(br::rwMATERIAL, matBodyB));
			std::vector<uint8> gsB; PutU32(gsB, 0x16u | (1u << 16)); PutU32(gsB, 1); PutU32(gsB, 3); PutU32(gsB, 1);
			for(int i=0;i<3;i++){ PutF32(gsB, 0.25f*i); PutF32(gsB, 0.5f); }
			PutU16(gsB,1); PutU16(gsB,0); PutU16(gsB,0); PutU16(gsB,2);
			PutF32(gsB,0); PutF32(gsB,0); PutF32(gsB,0); PutF32(gsB,2); PutU32(gsB,1); PutU32(gsB,1);
			PutF32(gsB,0); PutF32(gsB,0); PutF32(gsB,0); PutF32(gsB,1); PutF32(gsB,0); PutF32(gsB,0); PutF32(gsB,0); PutF32(gsB,1); PutF32(gsB,0);
			for(int i=0;i<3;i++){ PutF32(gsB,0); PutF32(gsB,0); PutF32(gsB,1); }
			std::vector<uint8> gbB; Append(gbB, Chunk(br::rwSTRUCT, gsB)); Append(gbB, Chunk(br::rwMATLIST, mlBB)); Append(gbB, Chunk(br::rwEXTENSION, {}));
			std::vector<uint8> glsB; PutU32(glsB, 1); std::vector<uint8> glbB; Append(glbB, Chunk(br::rwSTRUCT, glsB)); Append(glbB, Chunk(br::rwGEOMETRY, gbB));
			std::vector<uint8> flB; PutU32(flB, 1); for(int i=0;i<12;i++) PutF32(flB, (i==0||i==4||i==8)?1.f:0.f); PutU32(flB, 0xFFFFFFFFu); PutU32(flB, 0);
			std::vector<uint8> flbB; Append(flbB, Chunk(br::rwSTRUCT, flB)); Append(flbB, Chunk(br::rwEXTENSION, {}));
			std::vector<uint8> atsB; PutU32(atsB,0); PutU32(atsB,0); PutU32(atsB,5); PutU32(atsB,0);
			std::vector<uint8> atbB; Append(atbB, Chunk(br::rwSTRUCT, atsB)); Append(atbB, Chunk(br::rwEXTENSION, {}));
			std::vector<uint8> clsB; PutU32(clsB, 1); PutU32(clsB, 0); PutU32(clsB, 0);
			std::vector<uint8> clbB; Append(clbB, Chunk(br::rwSTRUCT, clsB)); Append(clbB, Chunk(br::rwFRAMELIST, flbB)); Append(clbB, Chunk(br::rwGEOMLIST, glbB)); Append(clbB, Chunk(br::rwATOMIC, atbB)); Append(clbB, Chunk(br::rwEXTENSION, {}));
			std::vector<uint8> bldDff = Chunk(br::rwCLUMP, clbB);
			br::RwFixStats stB;
			Check(br::normalizeDffToSA(bldDff, stB), "normalizeDffToSA pbrBuilding no-emissionTex");
			rw::StreamMemory memB;
			memB.open(bldDff.data(), (rw::uint32)bldDff.size());
			Check(rw::findChunk(&memB, rw::ID_CLUMP, nil, nil), "find pbrBuilding clump");
			rw::Clump *clumpB = rw::Clump::streamRead(&memB);
			Check(clumpB != nil && !clumpB->atomics.isEmpty(), "read pbrBuilding clump");
			rw::Atomic *aB = rw::Atomic::fromClump(clumpB->atomics.link.next);
			const rw::BrMaterialExt *extB = rw::getBrMaterialExt(aB->geometry->matList.materials[0]);
			Check(extB != nil && (extB->flags & rw::BR_MATF_BUILDING) != 0, "pbrBuilding keeps BR_MATF_BUILDING");
			Check((extB->flags & (rw::BR_MATF_EMISSIVE | rw::BR_MATF_HAS_EMISSION)) == 0 && Near(extB->emissionPulse, 0.0f),
			      "pbrBuilding without emissionTex ignores template emissionStrength/emissionPulse");
			clumpB->destroy();
		}

	// 1c. librw uniform getters/setters round-trip
	rw::setColorInterp(0.75f);
	Check(Near(rw::getColorInterp(), 0.75f), "colorInterp round-trip");

	const float cpIn[4] = { 0.0f, 0.0f, 1.0f, -12.5f };
	float cpOut[4] = {};
	rw::setClipPlane(cpIn);
	rw::getClipPlane(cpOut);
	Check(Near(cpOut[2], 1.0f) && Near(cpOut[3], -12.5f), "clipPlane round-trip");
	const float zero4[4] = { 0, 0, 0, 0 };
	rw::setClipPlane(zero4);

	rw::setLightmapMulti(0.65f);
	Check(Near(rw::getLightmapMulti(), 0.65f), "lightmapMulti round-trip");

	const float snowCol[4] = { 0.8f, 0.9f, 1.0f, 0.75f };
	float snowP[4] = {}, snowC[4] = {};
	rw::setSnowParams(2.5f, 0.6f, 1.0f, snowCol, nil);
	rw::getSnowParams(snowP, snowC);
	Check(Near(snowP[0], 2.5f) && Near(snowP[1], 0.6f) && Near(snowP[2], 1.0f) && Near(snowC[3], 0.75f),
	      "snowParams round-trip");

	rw::setSkyUnderColor({ 0.12f, 0.23f, 0.34f, 0.85f });
	rw::RGBAf su = rw::getSkyUnderColor();
	Check(Near(su.red, 0.12f) && Near(su.green, 0.23f) && Near(su.blue, 0.34f) && Near(su.alpha, 0.85f),
	      "skyUnderColor round-trip");

	const float vigIn[4] = { 1.77f, 2.5f, -0.4f, 0.8f };
	const float conIn[4] = { 0.1f, 0.2f, 0.3f, 1.0f };
	float vigOut[4] = {}, conOut[4] = {};
	rw::setPostFXVignette(vigIn, conIn);
	rw::getPostFXVignette(vigOut, conOut);
	Check(Near(vigOut[0], 1.77f) && Near(vigOut[3], 0.8f) && Near(conOut[3], 1.0f), "postFXVignette round-trip");

	const float emIn[4] = { 0.9f, 0.3f, 0.1f, 1.0f };
	float emOut[4] = {}, emStr = 0.0f, emSat = 0.0f;
	rw::setEmissiveParams(emIn, 3.25f, 1.4f);
	rw::getEmissiveParams(emOut, &emStr, &emSat);
	Check(Near(emOut[0], 0.9f) && Near(emStr, 3.25f) && Near(emSat, 1.4f), "emissiveParams round-trip");

	rw::setEmissiveBlink(0.42f);
	Check(Near(rw::getEmissiveBlink(), 0.42f), "emissiveBlink round-trip");

	rw::setEnvMapCoef(0.85f);
	Check(Near(rw::getEnvMapCoef(), 0.85f), "envMapCoef round-trip");

	// 1d. Terrain UV0 repair, gen.textures2 fallback, landscapeScale*, single-layer
	// landscapeMap planar tiling, rectangular bakeTerrain proportions, and CLSF/BOLL parity.
	{
		auto buildTerrainTestDff = [&](const char *matName, bool useTex2, bool collapsedUv, float scaleR, float scaleG) {
			std::vector<uint8> fx;
			PutU32(fx, 10); PutU32(fx, 10);
			auto addKey = [&](const char *k) {
				uint32 len = (uint32)std::strlen(k);
				PutU32(fx, len);
				fx.insert(fx.end(), k, k + len);
			};
			if(!useTex2){
				PutU32(fx, 1);
				addKey("landscapeMapR"); { std::vector<uint8> tc = MakeTextureChunk("lay_r.png"); Append(fx, tc); }
				PutU32(fx, 0);
			}else{
				// Mask only in textures (1), and 4 detail layers in textures2 (2)
				PutU32(fx, 1);
				addKey("landscapeMask"); { std::vector<uint8> tc = MakeTextureChunk("ter_mask"); Append(fx, tc); }
				PutU32(fx, 4);
				addKey("landscapeMapR"); { std::vector<uint8> tc = MakeTextureChunk("lay_r.png"); Append(fx, tc); }
				addKey("landscapeMapG"); { std::vector<uint8> tc = MakeTextureChunk("lay_g.png"); Append(fx, tc); }
				addKey("landscapeMapB"); { std::vector<uint8> tc = MakeTextureChunk("lay_b.png"); Append(fx, tc); }
				addKey("landscapeMapA"); { std::vector<uint8> tc = MakeTextureChunk("lay_a.png"); Append(fx, tc); }
			}
			// float params
			PutU32(fx, 4);
			addKey("landscapeScaleR"); PutF32(fx, scaleR);
			addKey("landscapeScaleG"); PutF32(fx, scaleG);
			addKey("landscapeScaleB"); PutF32(fx, 4.0f);
			addKey("landscapeScaleA"); PutF32(fx, 0.5f);
			PutU32(fx, 0); // vec2
			PutU32(fx, 0); // vec3
			PutU32(fx, 0); // vec4
			PutU32(fx, 0); // mat4
			PutU32(fx, 1); addKey("materialName");
			{ uint32 ml = (uint32)std::strlen(matName); PutU32(fx, ml); fx.insert(fx.end(), matName, matName + ml); }
			PutU32(fx, 0); // int

			std::vector<uint8> matStruct;
			PutU32(matStruct, 0);
			matStruct.push_back(255); matStruct.push_back(255); matStruct.push_back(255); matStruct.push_back(255);
			PutU32(matStruct, 0); PutU32(matStruct, useTex2 ? 1 : 0);
			PutF32(matStruct, 1.f); PutF32(matStruct, 0.f); PutF32(matStruct, 1.f);
			std::vector<uint8> matBody;
			Append(matBody, Chunk(br::rwSTRUCT, matStruct));
			if(useTex2) Append(matBody, MakeTextureChunk("ter_mask"));
			Append(matBody, Chunk(br::rwEXTENSION, Chunk(br::rwMATFX, fx)));
			std::vector<uint8> mlS; PutU32(mlS, 1); PutU32(mlS, 0xFFFFFFFFu);
			std::vector<uint8> mlB; Append(mlB, Chunk(br::rwSTRUCT, mlS)); Append(mlB, Chunk(br::rwMATERIAL, matBody));

			// 3 vertices spanning 20m x 10m rectangle: (0,0,0), (20,0,0), (20,10,0)
			std::vector<uint8> gs;
			PutU32(gs, 0x02u | 0x04u | 0x10u | (1u << 16));
			PutU32(gs, 1); PutU32(gs, 3); PutU32(gs, 1);
			for(int i = 0; i < 3; i++){
				if(collapsedUv){
					PutF32(gs, 0.0f); PutF32(gs, 0.0f);
				}else{
					PutF32(gs, i == 0 ? 0.1f : 0.9f); PutF32(gs, i == 2 ? 0.8f : 0.2f);
				}
			}
			PutU16(gs, 1); PutU16(gs, 0); PutU16(gs, 0); PutU16(gs, 2);
			PutF32(gs, 10.f); PutF32(gs, 5.f); PutF32(gs, 0.f); PutF32(gs, 12.f);
			PutU32(gs, 1); PutU32(gs, 1);
			PutF32(gs, 0.f);  PutF32(gs, 0.f);  PutF32(gs, 0.f);
			PutF32(gs, 20.f); PutF32(gs, 0.f);  PutF32(gs, 0.f);
			PutF32(gs, 20.f); PutF32(gs, 10.f); PutF32(gs, 0.f);
			for(int i = 0; i < 3; i++){ PutF32(gs, 0.f); PutF32(gs, 0.f); PutF32(gs, 1.f); }

			std::vector<uint8> gb; Append(gb, Chunk(br::rwSTRUCT, gs)); Append(gb, Chunk(br::rwMATLIST, mlB)); Append(gb, Chunk(br::rwEXTENSION, {}));
			std::vector<uint8> gls; PutU32(gls, 1); std::vector<uint8> glb; Append(glb, Chunk(br::rwSTRUCT, gls)); Append(glb, Chunk(br::rwGEOMETRY, gb));
			std::vector<uint8> fl; PutU32(fl, 1); for(int i = 0; i < 12; i++) PutF32(fl, (i == 0 || i == 4 || i == 8) ? 1.f : 0.f); PutU32(fl, 0xFFFFFFFFu); PutU32(fl, 0);
			std::vector<uint8> flb; Append(flb, Chunk(br::rwSTRUCT, fl)); Append(flb, Chunk(br::rwEXTENSION, {}));
			std::vector<uint8> ats; PutU32(ats, 0); PutU32(ats, 0); PutU32(ats, 5); PutU32(ats, 0);
			std::vector<uint8> atb; Append(atb, Chunk(br::rwSTRUCT, ats)); Append(atb, Chunk(br::rwEXTENSION, {}));
			std::vector<uint8> cls; PutU32(cls, 1); PutU32(cls, 0); PutU32(cls, 0);
			std::vector<uint8> clb; Append(clb, Chunk(br::rwSTRUCT, cls)); Append(clb, Chunk(br::rwFRAMELIST, flb)); Append(clb, Chunk(br::rwGEOMLIST, glb)); Append(clb, Chunk(br::rwATOMIC, atb)); Append(clb, Chunk(br::rwEXTENSION, {}));
			return Chunk(br::rwCLUMP, clb);
		};

		// 1d-1: pbrTerrain with gen.textures2, invalid landscapeScaleG=-5.0, and collapsed UV0
		std::vector<uint8> terDff = buildTerrainTestDff("pbrTerrain", true, true, 2.0f, -5.0f);
		br::RwFixStats terSt;
		Check(br::normalizeDffToSA(terDff, terSt), "normalizeDffToSA pbrTerrain");
		Check(terSt.recipes.size() == 1, "pbrTerrain recipe extracted");
		const br::TerrainRecipe &rec = terSt.recipes[0];
		Check(rec.layers[0] == "lay_r" && rec.layers[1] == "lay_g" &&
		      rec.layers[2] == "lay_b" && rec.layers[3] == "lay_a",
		      "pbrTerrain layers populated from gen.textures2 fallback");
		Check(Near(rec.scale[0], 2.0f) && Near(rec.scale[1], 1.0f) &&
		      Near(rec.scale[2], 4.0f) && Near(rec.scale[3], 0.5f),
		      "landscapeScaleR/G/B/A parsed and negative scale sanitized to 1.0");
		Check(Near(rec.extentX, 20.0f) && Near(rec.extentY, 10.0f),
		      "rectangular chunk extentX/extentY preserved in TerrainRecipe");

		rw::StreamMemory terMem;
		terMem.open(terDff.data(), (rw::uint32)terDff.size());
		Check(rw::findChunk(&terMem, rw::ID_CLUMP, nil, nil), "find pbrTerrain clump");
		rw::Clump *terClump = rw::Clump::streamRead(&terMem);
		Check(terClump != nil && !terClump->atomics.isEmpty(), "read pbrTerrain clump");
		rw::Atomic *terAt = rw::Atomic::fromClump(terClump->atomics.link.next);
		rw::TexCoords *terUv = terAt->geometry->texCoords[0];
		Check(terUv != nil, "pbrTerrain texCoords[0] present");
		Check(Near(terUv[0].u, 0.0f) && Near(terUv[0].v, 1.0f) &&
		      Near(terUv[1].u, 1.0f) && Near(terUv[1].v, 1.0f) &&
		      Near(terUv[2].u, 1.0f) && Near(terUv[2].v, 0.0f),
		      "collapsed pbrTerrain UV0 repaired to [0, 1] planar coordinates");
		terClump->destroy();

		// 1d-2: single-layer landscapeMap with collapsed UV0 gets tiled world-space planar UVs
		std::vector<uint8> landDff = buildTerrainTestDff("landscapeMap", false, true, 3.0f, 1.0f);
		br::RwFixStats landSt;
		Check(br::normalizeDffToSA(landDff, landSt), "normalizeDffToSA landscapeMap");
		rw::StreamMemory landMem;
		landMem.open(landDff.data(), (rw::uint32)landDff.size());
		Check(rw::findChunk(&landMem, rw::ID_CLUMP, nil, nil), "find landscapeMap clump");
		rw::Clump *landClump = rw::Clump::streamRead(&landMem);
		Check(landClump != nil && !landClump->atomics.isEmpty(), "read landscapeMap clump");
		rw::Atomic *landAt = rw::Atomic::fromClump(landClump->atomics.link.next);
		rw::TexCoords *landUv = landAt->geometry->texCoords[0];
		Check(landUv != nil, "landscapeMap texCoords[0] present");
		// 20m * 0.2 * 3.0 = 12.0, 10m * 0.2 * 3.0 = 6.0
		Check(Near(landUv[0].u, 0.0f) && Near(landUv[0].v, 0.0f) &&
		      Near(landUv[1].u, 12.0f) && Near(landUv[1].v, 0.0f) &&
		      Near(landUv[2].u, 12.0f) && Near(landUv[2].v, -6.0f),
		      "collapsed single-layer landscapeMap UV0 tiled proportionally without stretching");
		landClump->destroy();

		// 1d-3: bakeTerrain separates tilesX vs tilesY for rectangular extentX != extentY
		brtex::Texture maskTex;
		maskTex.name = "rect_mask";
		maskTex.hasAlpha = true;
		{
			brtex::Mip m; m.w = 4; m.h = 4; m.rgba.resize(4 * 4 * 4);
			for(size_t i = 0; i < 16; i++){
				m.rgba[i*4+0] = 255; m.rgba[i*4+1] = 0; m.rgba[i*4+2] = 0; m.rgba[i*4+3] = 0;
			}
			maskTex.mips.push_back(m);
		}
		brtex::Texture layTex;
		layTex.name = "checker_lay";
		{
			brtex::Mip m; m.w = 4; m.h = 4; m.rgba.resize(4 * 4 * 4, 255);
			for(int y = 0; y < 4; y++){
				for(int x = 0; x < 4; x++){
					uint8_t v = ((x < 2) == (y < 2)) ? 255 : 0;
					size_t p = (size_t)(y * 4 + x) * 4;
					m.rgba[p+0] = v; m.rgba[p+1] = v; m.rgba[p+2] = v; m.rgba[p+3] = 255;
				}
			}
			layTex.mips.push_back(m);
		}
		br::TerrainRecipe rectRec;
		rectRec.tex = "rect_mask";
		rectRec.layers[0] = "checker_lay";
		rectRec.scale[0] = 1.0f;
		rectRec.extentX = 20.0f; // 20 * 0.2 * 1 = 4 tiles across X
		rectRec.extentY = 10.0f; // 10 * 0.2 * 1 = 2 tiles across Y
		brtex::Texture baked;
		auto loader = [&](const std::string &nm, brtex::Texture &dst) -> bool {
			if(nm == "rect_mask") { dst = maskTex; return true; }
			if(nm == "checker_lay") { dst = layTex; return true; }
			return false;
		};
		Check(brtex::bakeTerrain(rectRec, loader, baked, 256) && !baked.mips.empty(),
		      "bakeTerrain succeeded on rectangular TerrainRecipe");
		const auto &bm = baked.mips[0];
		auto isBright = [&](uint32_t x, uint32_t y) { return bm.rgba[((size_t)y * bm.w + x) * 4] > 128; };
		int horizTrans = 0, vertTrans = 0;
		const uint32_t probeRow = bm.h / 8;
		const uint32_t probeCol = bm.w / 16;
		for(uint32_t x = 1; x < bm.w; x++)
			if(isBright(x, probeRow) != isBright(x - 1, probeRow)) horizTrans++;
		for(uint32_t y = 1; y < bm.h; y++)
			if(isBright(probeCol, y) != isBright(probeCol, y - 1)) vertTrans++;
		Check(horizTrans >= 6 && vertTrans <= 4 && horizTrans > vertTrans,
		      "bakeTerrain preserves aspect ratio (tilesX=4, tilesY=2 -> 2x more X transitions than Y)");

		// 1d-4: br::convertClsToCol converts large CLSF (>256m) without +-256m clamping on BOTH desktop and Android
		std::vector<uint8> clsfBig(72 + 16 + 3 * 12 + 4 + 16, 0);
		std::memcpy(&clsfBig[0], "CLSF", 4);
		std::memcpy(&clsfBig[8], "BigClsfRoad", 11);
		size_t h = 32;
		auto wf = [&](size_t o, float v){ uint32 u; std::memcpy(&u, &v, 4); clsfBig[o]=u; clsfBig[o+1]=u>>8; clsfBig[o+2]=u>>16; clsfBig[o+3]=u>>24; };
		auto wu32 = [&](size_t o, uint32 u){ clsfBig[o]=u; clsfBig[o+1]=u>>8; clsfBig[o+2]=u>>16; clsfBig[o+3]=u>>24; };
		wf(h + 0x00, 421.f);
		wf(h + 0x04,   0.f); wf(h + 0x08,   0.f); wf(h + 0x0c,  0.f);
		wf(h + 0x10, -420.f); wf(h + 0x14, -10.f); wf(h + 0x18, -1.f);
		wf(h + 0x1c,  420.f); wf(h + 0x20,  10.f); wf(h + 0x24,  1.f);
		wu32(72, 0); // nS
		wu32(76, 0); // nL
		wu32(80, 0); // nB
		wu32(84, 3); // nV
		size_t vOff = 88;
		wf(vOff +  0, -420.f); wf(vOff +  4, 0.f);  wf(vOff +  8, 0.f);
		wf(vOff + 12,  420.f); wf(vOff + 16, 0.f);  wf(vOff + 20, 0.f);
		wf(vOff + 24,    0.f); wf(vOff + 28, 10.f); wf(vOff + 32, 0.f);
		size_t fCntOff = vOff + 36;
		wu32(fCntOff, 1); // nF
		size_t tOff = fCntOff + 4;
		wu32(tOff + 0, 0); wu32(tOff + 4, 1); wu32(tOff + 8, 2);
		clsfBig[tOff + 12] = 80;
		wu32(4, (uint32)(clsfBig.size() - 8));
		br::ClsStats clsSt;
		std::vector<uint8> vcCol = br::convertClsToCol(clsfBig, clsSt);
		Check(clsSt.blocks == 1 && clsSt.bad == 0 && vcCol.size() >= 100 && std::memcmp(vcCol.data(), "COLL", 4) == 0,
		      "br::convertClsToCol converts large CLSF to COLL on desktop & Android");
		float firstVx = 0.0f;
		// COLL header 72 + 4 (nS) + 4 (nL) + 4 (nB) + 4 (nV) -> vertex 0 @ offset 88
		std::memcpy(&firstVx, &vcCol[88], 4);
		Check(Near(firstVx, -420.0f), "CLSF >256m vertex preserved on desktop & Android without +-256m clamp");
	}

	const float ttm[4] = { 1.0f, 2.0f, 3.0f, 4.0f };
	float ttmOut[4] = {};
	rw::setTerrainTileMult(ttm);
	rw::getTerrainTileMult(ttmOut);
	Check(Near(ttmOut[2], 3.0f) && Near(ttmOut[3], 4.0f), "terrainTileMult round-trip");
}

// ---------------------------------------------------------------------------
// Stage 2 & 3 tests: CustomTimecycle + CustomZones + Weather + Lights + PostFX + FindAnyTexture
// ---------------------------------------------------------------------------
static std::string BuildSyntheticTimecycJson(void)
{
	// 22 weathers x 8 periods root 2D array
	std::string j = "[";
	for(int w = 0; w < 22; w++){
		if(w > 0) j += ",";
		j += "[";
		for(int p = 0; p < 8; p++){
			if(p > 0) j += ",";
			int r = (w == 17) ? 200 : (40 + w);
			int g = (w == 17) ? 100 : (60 + p * 5);
			int b = (w == 17) ? 50 : (80 + p * 5);
			char buf[1024];
			std::snprintf(buf, sizeof(buf),
				"{\"AmbientRGB\":[30,40,50],\"AmbientPhysicalRGB\":[100,120,140],"
				"\"DirectionalRGB\":[255,240,220],"
				"\"SkyTopRGB\":[%d,%d,%d],\"SkyBottomRGB\":[110,130,150],"
				"\"SkyUnderRGB\":[%d,%d,%d],"
				"\"SunCoreRGB\":[255,250,200],\"SunCoronaRGB\":[255,220,180],"
				"\"CloudRGB\":[220,225,230],\"FluffyBottomRGB\":[180,190,200],"
				"\"WaterRGBA\":[40,120,180,210],"
				"\"PostFX1ARGB\":[255,140,120,100],\"PostFX2ARGB\":[255,160,150,140],"
				"\"SunSize\":2.0,\"SpriteSize\":1.0,\"SpriteBrght\":1.0,"
				"\"Shad\":160,\"LightShad\":128,\"PoleShad\":128,"
				"\"FarClip\":900,\"FogStart\":120,\"LightGnd\":1.0}",
				r, g, b, (w == 17 ? 17 : 90), (w == 17 ? 77 : 95), (w == 17 ? 177 : 100));
			j += buf;
		}
		j += "]";
	}
	j += "]";
	return j;
}

static std::string BuildSyntheticColorcycleDat(void)
{
	std::string out;
	for(int w = 0; w < 22; w++){
		for(int p = 0; p < 8; p++){
			float m00 = (w == 17) ? 1.25f : 1.0f;
			float m03 = (w == 17) ? 0.05f : 0.0f;
			char buf[256];
			std::snprintf(buf, sizeof(buf),
				"%.3f 0 0 %.3f  0 1 0 0  0 0 1 0\n", m00, m03);
			out += buf;
		}
	}
	return out;
}

static void TestStage2AndStage3(void)
{
	char tmpDir[] = "/tmp/revc-br-gfx-parity-XXXXXX";
	Check(mkdtemp(tmpDir) != nil, "mkdtemp");
	std::string dir(tmpDir);
	std::string bpcPath = dir + "/common.bpc";

	const std::string tcJson = BuildSyntheticTimecycJson();
	const std::string ccDat = BuildSyntheticColorcycleDat();
	const std::string preset3Json =
		"{\"TimePeriod\":4,\"Weather\":14,\"SkyTopRGB\":[11,22,33],\"SkyUnderRGB\":[44,55,66]}";
	const std::string weatherJson =
		"{\"snow\":{\"enabled\":true,\"texture\":\"snow_ground\","
		"\"color\":[220,230,255,192],\"amount\":0.75,\"tile\":2.5}}";

	std::vector<std::pair<std::string, std::string>> entries;
	entries.push_back(std::make_pair("data/timecyc.json", tcJson));
	entries.push_back(std::make_pair("data/colorcycle.dat", ccDat));
	entries.push_back(std::make_pair("data/timecyclePresets/timecyclePreset3.json", preset3Json));
	entries.push_back(std::make_pair("data/weather.json", weatherJson));

	std::vector<uint8> zipBytes = MakeStoreZip(entries);
	FILE *zf = std::fopen(bpcPath.c_str(), "wb");
	Check(zf != nil, "fopen common.bpc");
	Check(std::fwrite(zipBytes.data(), 1, zipBytes.size(), zf) == zipBytes.size(), "fwrite common.bpc");
	std::fclose(zf);

	// The game root is the working directory: scan common.bpc from inside tmpdir.
	char origCwd[4096];
	Check(getcwd(origCwd, sizeof(origCwd)) != nil, "getcwd");
	Check(chdir(dir.c_str()) == 0, "chdir tmpdir");
	CCustomModels::Initialise();
	CCustomTimecycle::Apply();
	Check(CCustomTimecycle::IsActive(), "CCustomTimecycle::IsActive() with 22x8 timecyc.json");
	Check(CCustomTimecycle::HasColorcycle(), "CCustomTimecycle::HasColorcycle() with colorcycle.dat");

	// Verify 8 BR period start hours
	static const int expectedPeriods[8] = { 0, 5, 6, 7, 12, 19, 20, 22 };
	for(int i = 0; i < 8; i++)
		Check(CCustomTimecycle::GetPeriodStartHour(i) == expectedPeriods[i], "BR period start hour");

	// Verify day/night EvalNightFactor across hours + kPeriodStartHour[8]==24 boundary at 23:30
	CCustomTimecycle::UpdateFrame(2, 0, 0, 17, 17, 0.0f, 1000, 0, 0.0f);
	Check(Near(CCustomTimecycle::GetColorInterp(), 1.0f), "02:00 night colorInterp == 1.0");
	Check(Near(rw::getColorInterp(), 1.0f), "02:00 librw colorInterp synced");
	Check(CTimeCycle::m_nCurrentSkyTopRed == 200 && CTimeCycle::m_nCurrentSkyUnderRed == 17 &&
	      CTimeCycle::m_nCurrentSkyUnderGreen == 77 && CTimeCycle::m_nCurrentSkyUnderBlue == 177,
	      "weather 17 SkyTopRGB & SkyUnderRGB loaded");

	CCustomTimecycle::UpdateFrame(6, 30, 0, 17, 17, 0.0f, 1250, 0, 0.0f);
	Check(Near(CCustomTimecycle::GetColorInterp(), 0.5f), "06:30 dawn colorInterp == 0.5");

	CCustomTimecycle::UpdateFrame(13, 0, 0, 17, 17, 0.0f, 1500, 0, 0.0f);
	Check(Near(CCustomTimecycle::GetColorInterp(), 0.0f), "13:00 day colorInterp == 0.0");

	CCustomTimecycle::UpdateFrame(20, 30, 0, 17, 17, 0.0f, 1625, 0, 0.0f);
	Check(Near(CCustomTimecycle::GetColorInterp(), 0.5f), "20:30 dusk colorInterp == 0.5");

	CCustomTimecycle::UpdateFrame(23, 30, 0, 17, 17, 0.0f, 1750, 0, 0.0f);
	Check(Near(CCustomTimecycle::GetColorInterp(), 1.0f), "23:30 late-night boundary colorInterp == 1.0");

	// Emissive blink triangular oscillation & librw sync
	float b1 = CCustomTimecycle::GetEmissiveBlink();
	CCustomTimecycle::UpdateFrame(23, 30, 0, 17, 17, 0.0f, 1875, 0, 0.0f);
	float b2 = CCustomTimecycle::GetEmissiveBlink();
	Check(b1 >= 0.0f && b1 <= 1.0f && b2 >= 0.0f && b2 <= 1.0f && std::fabs(b2 - b1) > 0.01f,
	      "EvalEmissiveBlink advances over time");
	Check(Near(rw::getEmissiveBlink(), b2), "librw getEmissiveBlink synced");

	// Presets
	Check(CCustomTimecycle::LoadPreset(3), "LoadPreset(3)");
	Check(CCustomTimecycle::IsPresetActive() &&
	      CCustomTimecycle::GetPresetWeather() == 14 &&
	      CCustomTimecycle::GetPresetPeriod() == 4, "Preset 3 metadata");
	CCustomTimecycle::UpdateFrame(12, 0, 0, 14, 14, 0.0f, 2000, 0, 0.0f);
	Check(CTimeCycle::m_nCurrentSkyTopRed == 11 && CTimeCycle::m_nCurrentSkyUnderRed == 44,
	      "Preset 3 values applied to CTimeCycle");
	CCustomTimecycle::ClearPreset();
	Check(!CCustomTimecycle::IsPresetActive(), "ClearPreset");

	// CustomZones weather.json snow
	CCustomZones::Update();
	Check(CCustomZones::SnowEnabled(), "weather.json snow enabled");
	Check(std::strcmp(CCustomZones::SnowTexture(), "snow_ground") == 0, "weather.json snow texture");
	Check(Near(CCustomZones::SnowAmount(), 0.75f) && Near(CCustomZones::SnowTile(), 2.5f), "weather.json snow amount/tile");
	uint8 sr, sg, sb, sa;
	CCustomZones::SnowColour(sr, sg, sb, sa);
	Check(sr == 220 && sg == 230 && sb == 255 && sa == 192, "weather.json snow colour");

	// Colorcycle 3x4 grading + PostFX contrast (FixColorcycleRow divides each component by 1.5)
	float M[12] = {};
	CCustomTimecycle::ComputeColorcycleMatrix(17, 17, 0.0f, M);
	Check(Near(M[0], 1.25f / 1.5f) && Near(M[3], 0.05f / 1.5f), "colorcycle 3x4 matrix for weather 17");
	float mult[3] = {}, add[3] = {};
	CCustomTimecycle::ComputePostFXContrast(17, 17, 0.0f, mult, add);
	Check(mult[0] > 0.7f && Near(add[0], 0.05f / 1.5f), "ComputePostFXContrast uses colorcycle + PostFX1/2");

	// Weather 22 % 6 & Timecycle::Update safety with BR weather 17
	CWeather::OldWeatherType = 17;
	CWeather::NewWeatherType = 17;
	CWeather::InterpolationValue = 0.0f;
	CClock::ms_nGameClockHours = 12;
	CClock::ms_nGameClockMinutes = 15;
	CClock::ms_nGameClockSeconds = 0;
	CWeather::Update();
	// 17 % 6 == 5 (WEATHER_HURRICANE -> Windyness[5] == 2.0f)
	Check(Near(CWeather::Wind, 2.0f), "CWeather::Update maps weather 17 % 6 == 5 for Windyness");
	Check(CWeather::OldWeatherType == 17 && CWeather::NewWeatherType == 17, "Weather 17 preserved");
	CTimeCycle::Update();
	Check(CTimeCycle::m_nCurrentSkyTopRed == 200, "CTimeCycle::Update updates BR weather 17");

	// Lights.cpp 1.5x AmbientLightColourForFrame_PedsCarsAndObjects boost when CustomTimecycle active
	rw::Light *amb = rw::Light::create(rw::Light::AMBIENT);
	Check(amb != nil, "create ambient light");
	pAmbient = (RpLight*)amb;
	pDirect = nil;
	CPostFX::EffectSwitch = CPostFX::POSTFX_NORMAL;
	CCoronas::LightsMult = 1.0f;
	SetLightsWithTimeOfDayColour(nil);
	Check(Near(AmbientLightColourForFrame_PedsCarsAndObjects.red, CTimeCycle::GetAmbientRed_Obj_Bl() * 1.5f),
	      "Lights.cpp 1.5x ambient boost for peds/cars/objects");
	pAmbient = nil;
	amb->destroy();

	// PostFX vignette & inline grading mode
	CPostFX::EffectSwitch = CPostFX::POSTFX_OFF;
	Check(CPostFX::IsInlineGradingActive(), "Inline grading active under POSTFX_OFF + colorcycle");
	CPostFX::EffectSwitch = CPostFX::POSTFX_NORMAL;
	Check(!CPostFX::IsInlineGradingActive(), "Inline grading inactive under POSTFX_NORMAL");
	CPostFX::EffectSwitch = CPostFX::POSTFX_MOBILE;
	Check(!CPostFX::IsInlineGradingActive(), "Inline grading inactive under POSTFX_MOBILE");

	CPostFX::SetVignette(0.2f, 0.9f, 0.1f, 0.2f, 0.3f, 0.8f);
	CPostFX::UpdateVignette(50.0f);
	float vParams[4] = {}, vColor[4] = {};
	CPostFX::GetVignetteShaderParams(vParams, vColor, 16.0f / 9.0f);
	Check(vParams[3] > 0.05f && Near(vParams[0], (16.0f/9.0f)*(16.0f/9.0f)), "Vignette active params");
	CPostFX::Close();
	CPostFX::GetVignetteShaderParams(vParams, vColor, 16.0f / 9.0f);
	Check(Near(vParams[3], 0.0f), "CPostFX::Close resets vignette");

	// Stage 3: CCustomModels::FindAnyTexture
	CTxdStore::Initialise();
	int sSnow = CTxdStore::AddTxdSlot("snow");
	int sOther = CTxdStore::AddTxdSlot("other");
	rw::TexDictionary *snowDict = rw::TexDictionary::create();
	rw::TexDictionary *otherDict = rw::TexDictionary::create();
	rw::Texture *tSnow = rw::Texture::create(nil);
	std::strcpy(tSnow->name, "snow_ground");
	snowDict->add(tSnow);
	rw::Texture *tLocal = rw::Texture::create(nil);
	std::strcpy(tLocal->name, "snow_ground");
	otherDict->add(tLocal);
	CTxdStore::GetSlot(sSnow)->texDict = (RwTexDictionary*)snowDict;
	CTxdStore::GetSlot(sOther)->texDict = (RwTexDictionary*)otherDict;

	rw::TexDictionary::setCurrent(nil);
	Check(CCustomModels::FindAnyTexture("snow_ground") == (RwTexture*)tSnow,
	      "FindAnyTexture resolves from snow TXD");
	rw::TexDictionary::setCurrent(otherDict);
	Check(CCustomModels::FindAnyTexture("snow_ground") == (RwTexture*)tLocal,
	      "FindAnyTexture prioritizes current TXD");
	rw::TexDictionary::setCurrent(nil);

	CTxdStore::GameShutdown();
	CTxdStore::Shutdown();

	std::remove(bpcPath.c_str());
	Check(chdir(origCwd) == 0, "chdir back");
	rmdir(dir.c_str());
}

int main(void)
{
	rw::Engine::init();
	rw::registerMeshPlugin();
	rw::registerNativeDataPlugin();
	rw::registerMaterialRightsPlugin();
	SAStaticModel::RegisterPlugins();
	rw::EngineOpenParams openParams = {};
	Check(rw::Engine::open(&openParams), "rw::Engine::open");
	Check(rw::Engine::start(), "rw::Engine::start");

	TestStage1FormatsPluginsAndUniforms();
	TestStage2AndStage3();

	rw::Engine::stop();
	rw::Engine::close();
	rw::Engine::term();
	std::puts("BrGraphicsParityTests: ALL PASSED");
	return 0;
}
