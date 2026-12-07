// End-to-end regression tests for:
// 1. Disabled archive data/surface.dat & safe CFileMgr::LoadFile > 0 check in SurfaceTable.cpp
// 2. Disabled data/mapzones.json in CustomZones.cpp
// 3. Skin dictionary cache retention & bounded eviction in PlayerSkin.cpp
// 4. UpgradeModelTexturesImmediate on RpAtomic materials in both ASTC GPU and CPU-fallback modes
#include "common.h"
#include "SurfaceTable.h"
#include "ColPoint.h"
#include "CustomZones.h"
#include "PlayerSkin.h"
#include "CustomModels.h"
#include "CustomZip.h"
#include "CustomCol.h"
#include "BpcPipeline.h"
#include "brformats.h"
#include "brtex.h"
#include "CdStream.h"
#include "ColStore.h"
#include "FileLoader.h"
#include "FileMgr.h"
#include "ModelInfo.h"
#include "Streaming.h"
#include "Timer.h"
#include "TxdStore.h"
#include "VehicleModelInfo.h"
#include "Weather.h"
#include "Clock.h"

#include <cassert>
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

static void Check(bool ok, const char *why)
{
	if(!ok){
		std::fprintf(stderr, "RegressionFixesTests FAILED: %s\n", why);
		std::abort();
	}
}

static void PutU32(std::vector<uint8> &out, uint32 v)
{
	for(int i = 0; i < 4; ++i)
		out.push_back((uint8)(v >> (8 * i)));
}
static void PutU16(std::vector<uint8> &out, uint16 v)
{
	out.push_back((uint8)(v & 0xFF));
	out.push_back((uint8)((v >> 8) & 0xFF));
}
static std::vector<uint8> Bytes(const char *s)
{
	return std::vector<uint8>((const uint8*)s, (const uint8*)s + std::strlen(s));
}
static std::vector<uint8> MakeZip(const std::vector<std::pair<std::string, std::vector<uint8>>> &entries, bool xorEnc)
{
	std::vector<uint8> out, cd;
	for(size_t i = 0; i < entries.size(); ++i){
		const std::string &name = entries[i].first;
		const std::vector<uint8> &data = entries[i].second;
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
	PutU16(out, (uint16)entries.size()); PutU16(out, (uint16)entries.size());
	PutU32(out, (uint32)cd.size()); PutU32(out, cdOff); PutU16(out, 0);
	if(xorEnc)
		CustomZip::ApplyBpcXor(0, out.data(), (uint32)out.size());
	return out;
}
static void WriteFileBytes(const char *path, const std::vector<uint8> &bytes)
{
	FILE *f = std::fopen(path, "wb");
	Check(f != nullptr, "fopen write");
	Check(bytes.empty() || std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size(), "fwrite");
	std::fclose(f);
}

static std::vector<uint8> MakeRgb565Btx(uint32 glType, uint16 pixel, uint32 flags = 0x08u)
{
	static const uint8 kKtxMagic[12] = {
		0xAB, 0x4B, 0x54, 0x58, 0x20, 0x31, 0x31, 0xBB, 0x0D, 0x0A, 0x1A, 0x0A
	};
	std::vector<uint8> b;
	PutU32(b, flags);
	b.insert(b.end(), kKtxMagic, kKtxMagic + 12);
	PutU32(b, 0x04030201u); PutU32(b, glType); PutU32(b, 2u); PutU32(b, 0x1907u);
	PutU32(b, 0x8D62u); PutU32(b, 0x1907u);
	PutU32(b, 1u); PutU32(b, 1u); PutU32(b, 0u); PutU32(b, 0u);
	PutU32(b, 1u); PutU32(b, 1u); PutU32(b, 0u); PutU32(b, 4u);
	PutU16(b, pixel);
	PutU16(b, 0u);
	return b;
}

static std::vector<uint8> MakeAstcBtxSized(uint32 w, uint32 h, uint32 flags = 1u)
{
	static const uint8 kKtxMagic[12] = {
		0xAB, 0x4B, 0x54, 0x58, 0x20, 0x31, 0x31, 0xBB, 0x0D, 0x0A, 0x1A, 0x0A
	};
	static const uint8 kVoidBlock[16] = {
		0xFC, 0xFD, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
		0x80, 0x80, 0x40, 0x40, 0x20, 0x20, 0xFF, 0xFF
	};
	const uint32 bx = (w + 3u) / 4u;
	const uint32 by = (h + 3u) / 4u;
	const uint32 imgBytes = bx * by * 16u;
	std::vector<uint8> b;
	PutU32(b, flags);
	b.insert(b.end(), kKtxMagic, kKtxMagic + 12);
	PutU32(b, 0x04030201u); PutU32(b, 0u); PutU32(b, 1u); PutU32(b, 0u);
	PutU32(b, 0x93D0u); PutU32(b, 0x1908u);
	PutU32(b, w); PutU32(b, h); PutU32(b, 0u); PutU32(b, 0u);
	PutU32(b, 1u); PutU32(b, 1u); PutU32(b, 0u); PutU32(b, imgBytes);
	for(uint32 i = 0; i < bx * by; ++i)
		b.insert(b.end(), kVoidBlock, kVoidBlock + 16);
	return b;
}

static void TeaEncrypt8Rounds(uint32 &v0, uint32 &v1, const uint32 k[4])
{
	uint32 sum = 0;
	for(int r = 0; r < 8; r++){
		sum += 0x9E3779B9u;
		v0 += ((v1 << 4) + k[0]) ^ (v1 + sum) ^ ((v1 >> 5) + k[1]);
		v1 += ((v0 << 4) + k[2]) ^ (v0 + sum) ^ ((v0 >> 5) + k[3]);
	}
}

static std::vector<uint8> MakeSimpleEncryptedMod(void)
{
	std::vector<uint8> dff = br::buildDummyDff();
	size_t origLen = dff.size();
	if(dff.size() < br::MOD_BLOCK)
		dff.resize(br::MOD_BLOCK, 0);
	uint32 key[4];
	for(int i = 0; i < 4; i++)
		key[i] = br::ror32(br::MOD_KEY_RAW[i] ^ 0x12913AFBu, 19);
	std::vector<uint8> mod(br::MOD_HDR + dff.size(), 0);
	br::wr32(&mod[0], br::MOD_MAGIC);
	br::wr32(&mod[4], (uint32)origLen);
	br::wr32(&mod[8], 1u);
	std::memcpy(&mod[br::MOD_HDR], dff.data(), dff.size());
	for(size_t off = 0; off < br::MOD_BLOCK; off += 8){
		uint32 v0 = br::rd32(&mod[br::MOD_HDR + off]);
		uint32 v1 = br::rd32(&mod[br::MOD_HDR + off + 4]);
		TeaEncrypt8Rounds(v0, v1, key);
		br::wr32(&mod[br::MOD_HDR + off], v0);
		br::wr32(&mod[br::MOD_HDR + off + 4], v1);
	}
	return mod;
}

// Engine / RW globals & stubs
char gString[256];
uint8 work_buff[55000];
uint32 CTimer::m_FrameCounter = 1;
float CTimer::ms_fTimeStep = 1.0f;
CStreamingInfo CStreaming::ms_aInfoForModel[NUMSTREAMINFO];
RwTexture *CVehicleModelInfo::ms_pLightsTexture = nullptr;
RwTexture *CVehicleModelInfo::ms_pLightsOnTexture = nullptr;
static int g_forceWeatherCalls = 0;
void CWeather::ForceWeatherNow(int16) { g_forceWeatherCalls++; }
uint8 CClock::ms_nGameClockHours = 12;
uint8 CClock::ms_nGameClockMinutes = 0;
uint16 CClock::ms_nGameClockSeconds = 0;
void CClock::SetGameClock(uint8 h, uint8 m) { ms_nGameClockHours = h; ms_nGameClockMinutes = m; }
CVector FindPlayerCoors(void) { return CVector(0.0f, 0.0f, 0.0f); }

static int g_loadFileCalls = 0;
void CFileMgr::SetDir(const char *) {}
ssize_t CFileMgr::LoadFile(const char *, uint8 *, int, const char *) {
	g_loadFileCalls++;
	return -1; // Simulate missing DATA\SURFACE.DAT without touching work_buff!
}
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

static RwTexDictionary *g_curDict = nullptr;
static int g_liveTex = 0;
static int g_uploadCalls = 0;

struct TestDict {
	rw::TexDictionary base;
	std::vector<RwTexture*> texs;
};
static std::map<RwTexture*, TestDict*> g_texOwners;

namespace rw {
int32 platform = PLATFORM_GL3;
Texture *(*Texture::findCB)(const char *) = nullptr;
Raster *Raster::create(int32 w, int32 h, int32 d, int32 fmt, int32) {
	Raster *r = (Raster*)std::calloc(1, sizeof(Raster) + 64);
	r->width = w; r->height = h; r->depth = d; r->format = fmt;
	return r;
}
void Raster::unlock(int32) {}
namespace gl3 {
Gl3Caps gl3Caps;
int32 nativeRasterOffset = (int32)sizeof(rw::Raster);
void setMipLevels(Raster *, int32) {}
bool32 uploadKtxDirect(Raster *raster, int32, int32, int32, int32, bool32, bool32,
                       int32 numLevels, const KtxMipUploadSlice *levels) {
	if(!raster || numLevels <= 0 || !levels) return 0;
	g_uploadCalls++;
	raster->width = levels[0].width;
	raster->height = levels[0].height;
	return 1;
}
}
}

RwRaster *RwRasterCreate(RwInt32 w, RwInt32 h, RwInt32 d, RwInt32 f) { return rw::Raster::create(w, h, d, f, 0); }
RwUInt8 *RwRasterLock(RwRaster *, RwUInt8, RwInt32) { static RwUInt8 row[4096]; return row; }
RwBool RwRasterDestroy(RwRaster *r) { std::free(r); return true; }
RwTexture *RwTextureCreate(RwRaster *r) {
	RwTexture *t = (RwTexture*)std::calloc(1, sizeof(RwTexture));
	t->raster = r; t->refCount = 1; g_liveTex++;
	return t;
}
RwTexture *RwTextureAddRef(RwTexture *t) { if(t) t->refCount++; return t; }
RwBool RwTextureDestroy(RwTexture *t) {
	if(!t) return true;
	if(--t->refCount <= 0){
		std::map<RwTexture*, TestDict*>::iterator it = g_texOwners.find(t);
		if(it != g_texOwners.end()){
			TestDict *d = it->second;
			for(size_t i = 0; i < d->texs.size(); ++i){
				if(d->texs[i] == t){
					d->texs.erase(d->texs.begin() + (ptrdiff_t)i);
					break;
				}
			}
			g_texOwners.erase(it);
		}
		if(t->raster) RwRasterDestroy(t->raster);
		std::free(t);
		g_liveTex--;
	}
	return true;
}
RwTexture *RwTextureSetFilterMode(RwTexture *t, RwTextureFilterMode) { return t; }
RwTexture *RwTextureSetAddressing(RwTexture *t, RwTextureAddressMode) { return t; }
RwTexture *RwTextureSetName(RwTexture *t, const RwChar *name) {
	if(t && name){ std::strncpy(t->name, name, 31); t->name[31] = '\0'; }
	return t;
}
RwTexture *RwTextureRead(const RwChar *name, const RwChar *) {
	if(!g_curDict || !name) return nullptr;
	TestDict *d = (TestDict*)g_curDict;
	for(size_t i = 0; i < d->texs.size(); ++i){
		if(strcasecmp(d->texs[i]->name, name) == 0){
			RwTextureAddRef(d->texs[i]);
			return d->texs[i];
		}
	}
	return nullptr;
}
RwTexDictionary *RwTexDictionaryCreate(void) {
	TestDict *d = new TestDict();
	std::memset(&d->base, 0, sizeof(d->base));
	d->base.textures.init();
	return (RwTexDictionary*)d;
}
RwBool RwTexDictionaryDestroy(RwTexDictionary *dict) {
	if(!dict) return true;
	TestDict *d = (TestDict*)dict;
	while(!d->texs.empty())
		RwTextureDestroy(d->texs.back());
	if(g_curDict == dict) g_curDict = nullptr;
	delete d;
	return true;
}
RwTexDictionary *RwTexDictionarySetCurrent(RwTexDictionary *d) { g_curDict = d; return d; }
RwTexDictionary *RwTexDictionaryGetCurrent(void) { return g_curDict; }
RwTexture *RwTexDictionaryAddTexture(RwTexDictionary *dict, RwTexture *tex) {
	if(dict && tex){
		TestDict *d = (TestDict*)dict;
		d->texs.push_back(tex);
		g_texOwners[tex] = d;
	}
	return tex;
}
RwTexture *RwTexDictionaryFindNamedTexture(RwTexDictionary *dict, const RwChar *name) {
	if(!dict || !name) return nullptr;
	TestDict *d = (TestDict*)dict;
	for(size_t i = 0; i < d->texs.size(); ++i)
		if(strcasecmp(d->texs[i]->name, name) == 0)
			return d->texs[i];
	return nullptr;
}
const RwTexDictionary *RwTexDictionaryForAllTextures(const RwTexDictionary *dict, RwTextureCallBack fp, void *data) {
	if(!dict || !fp) return dict;
	const TestDict *d = (const TestDict*)dict;
	std::vector<RwTexture*> snap = d->texs;
	for(size_t i = 0; i < snap.size(); ++i)
		if(!fp(snap[i], data)) break;
	return dict;
}
RwTexDictionary *RwTexDictionaryGtaStreamRead(RwStream *) { return nullptr; }
RwStream *RwStreamOpen(RwStreamType, RwStreamAccessType, const void *) {
	return (RwStream*)std::calloc(1, sizeof(RwStream));
}
RwBool RwStreamFindChunk(RwStream *, RwUInt32, RwUInt32 *, RwUInt32 *) { return true; }
RwBool RwStreamClose(RwStream *s, void *) { std::free(s); return true; }
RwImage *RtBMPImageRead(const RwChar *path) {
	if(!path) return nullptr;
	// Convert backslash path for POSIX test
	std::string p(path);
	for(size_t i = 0; i < p.size(); ++i)
		if(p[i] == '\\') p[i] = '/';
	FILE *f = std::fopen(p.c_str(), "rb");
	if(!f) return nullptr;
	std::fclose(f);
	return (RwImage*)std::calloc(1, sizeof(RwImage));
}
RwImage *RwImageFindRasterFormat(RwImage *img, RwInt32, RwInt32 *w, RwInt32 *h, RwInt32 *d, RwInt32 *fmt) {
	if(w) *w = 4; if(h) *h = 4; if(d) *d = 32; if(fmt) *fmt = rwRASTERTYPETEXTURE | rwRASTERFORMAT8888;
	return img;
}
RwBool RwImageDestroy(RwImage *img) { std::free(img); return true; }
RwRaster *RwRasterSetFromImage(RwRaster *r, RwImage *) { return r; }
RpClump *RpClumpStreamRead(RwStream *) { return nullptr; }
RwBool RpClumpDestroy(RpClump *) { return true; }
RwBool RpAtomicDestroy(RpAtomic *) { return true; }
RwBool RwFrameDestroy(RwFrame *) { return true; }
RpClump *RpClumpRemoveAtomic(RpClump *c, RpAtomic *) { return c; }
RpClump *RpAtomicGetClump(const RpAtomic *) { return nullptr; }
RwFrame *RpClumpGetFrame(const RpClump *) { return nullptr; }
RwFrame *RpAtomicGetFrame(const RpAtomic *) { return nullptr; }
RwFrame *RwFrameGetParent(const RwFrame *) { return nullptr; }
RwFrame *RwFrameRemoveChild(RwFrame *) { return nullptr; }
RpAtomic *RpAtomicSetFrame(RpAtomic *a, RwFrame *) { return a; }

// Real RpAtomic / RpGeometry / RpMaterial stub so UpgradeModelTexturesImmediate walks materials!
static RpMaterial g_testMat;
static RpGeometry g_testGeom;
static RpAtomic g_testAtomic;
RwUInt8 RwObjectGetType(const RwObject *o) { return o ? o->type : 0; }
RpGeometry *RpGeometryForAllMaterials(RpGeometry *g, RpMaterialCallBack fp, void *d) {
	if(g && fp) fp(&g_testMat, d);
	return g;
}
RpClump *RpClumpForAllAtomics(RpClump *c, RpAtomicCallBack fp, void *d) {
	if(c && fp) fp(&g_testAtomic, d);
	return c;
}

struct AtomicModelStub : CBaseModelInfo {
	RwObject *obj;
	AtomicModelStub() : CBaseModelInfo(MITYPE_SIMPLE), obj(nullptr) {}
	void DeleteRwObject(void) override { obj = nullptr; }
	RwObject *CreateInstance(void) override { return nullptr; }
	RwObject *CreateInstance(RwMatrix *) override { return nullptr; }
	RwObject *GetRwObject(void) override { return obj; }
};
static AtomicModelStub g_model200;
static AtomicModelStub g_model201;
static AtomicModelStub g_model202;
CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[MODELINFOSIZE];
CBaseModelInfo::CBaseModelInfo(ModelInfoType t)
	: m_type((uint8)t), m_num2dEffects(0), m_bOwnsColModel(false),
	  m_colModel(nullptr), m_2dEffectsID(-1), m_objectId(-1), m_refCount(0), m_txdSlot(-1) {
	m_name[0] = '\0';
}
void CBaseModelInfo::Shutdown(void) {}
void CBaseModelInfo::RemoveRef(void) {}
void CBaseModelInfo::SetTexDictionary(const char *name) {
	int32 slot = CTxdStore::FindTxdSlot(name);
	if(slot == -1) slot = CTxdStore::AddTxdSlot(name);
	m_txdSlot = (int16)slot;
}
CSimpleModelInfo *CModelInfo::AddSimpleModel(int id) {
	if(id == 200){
		ms_modelInfoPtrs[id] = &g_model200;
		return (CSimpleModelInfo*)&g_model200;
	}
	if(id == 201){
		ms_modelInfoPtrs[id] = &g_model201;
		return (CSimpleModelInfo*)&g_model201;
	}
	if(id == 202){
		ms_modelInfoPtrs[id] = &g_model202;
		return (CSimpleModelInfo*)&g_model202;
	}
	return nullptr;
}
CBaseModelInfo *CModelInfo::GetModelInfo(const char *, int *id) { if(id) *id = -1; return nullptr; }
void CModelInfo::ShutDown(void) { ms_modelInfoPtrs[200] = nullptr; ms_modelInfoPtrs[201] = nullptr; ms_modelInfoPtrs[202] = nullptr; }

bool CFileLoader::LoadAtomicFile(RwStream *, uint32 modelId) {
	if((modelId == 200 || modelId == 201 || modelId == 202) && rw::Texture::findCB){
		const char *tname = (modelId == 200) ? "skin_preview_gpu"
			: ((modelId == 201) ? "skin_preview_cpu" : "missing_tex_fallback");
		RwTexture *t = rw::Texture::findCB(tname);
		if(t){
			RwTextureAddRef(t);
			std::memset(&g_testAtomic, 0, sizeof(g_testAtomic));
			std::memset(&g_testGeom, 0, sizeof(g_testGeom));
			std::memset(&g_testMat, 0, sizeof(g_testMat));
			g_testAtomic.object.object.type = rpATOMIC;
			g_testAtomic.geometry = &g_testGeom;
			g_testMat.texture = t;
			AtomicModelStub &stub = (modelId == 200) ? g_model200 : ((modelId == 201) ? g_model201 : g_model202);
			stub.obj = (RwObject*)&g_testAtomic;
			return true;
		}
	}
	return false;
}
bool CFileLoader::LoadClumpFile(RwStream *, uint32) { return false; }
bool CFileLoader::StartLoadClumpFile(RwStream *, uint32) { return false; }
bool CFileLoader::FinishLoadClumpFile(RwStream *, uint32) { return false; }

static std::vector<uint8> MakeTinyBmp24(uint8 r, uint8 g, uint8 b)
{
	std::vector<uint8> bmp(54 + 4, 0);
	bmp[0] = 'B'; bmp[1] = 'M';
	PutU32(bmp, 0); // unused tail
	bmp.resize(54 + 4, 0);
	bmp[10] = 54; bmp[14] = 40;
	bmp[18] = 1; bmp[22] = 1; bmp[26] = 1; bmp[28] = 24;
	bmp[54] = b; bmp[55] = g; bmp[56] = r;
	return bmp;
}

static RwTexture *CountTexturesCB(RwTexture *, void *data)
{
	int *n = (int*)data;
	(*n)++;
	return (RwTexture*)1;
}

static void RunImmediateUpgradeCase(int modelId, bool astcSupported)
{
	std::memset(&rw::gl3::gl3Caps, 0, sizeof(rw::gl3::gl3Caps));
	rw::gl3::gl3Caps.glversion = 33;
	rw::gl3::gl3Caps.astcSupported = astcSupported;
	CTimer::SetFrameCounter(CTimer::GetFrameCounter() + 1);
	g_testMat.texture = nullptr;
	((modelId == 200) ? g_model200 : g_model201).obj = nullptr;

	// First load WITHOUT ScopedImmediateTextures -> gets 4x4 .tmb preview with brFlags=0x01
	Check(CCustomModels::Load(modelId), "load model with .tmb preview");
	Check(g_testMat.texture && g_testMat.texture->raster, "material bound to preview texture");
	Check(g_testMat.texture->raster->width == 4 && g_testMat.texture->raster->height == 4,
		"initial preview texture raster is 4x4");
	Check((g_testMat.texture->brFlags & 0x01u) != 0,
		"preview texture sets brFlags preview bit 0x01");

	// Now call UpgradeModelTexturesImmediate -> MUST upgrade to 8x8 immediately
	// in BOTH hardware ASTC mode and CPU-fallback mode and preserve brFlags 0x04!
	CCustomModels::UpgradeModelTexturesImmediate(modelId);
	Check(g_testMat.texture->raster->width == 8 && g_testMat.texture->raster->height == 8,
		"UpgradeModelTexturesImmediate upgraded material preview to 8x8");
	Check((g_testMat.texture->brFlags & 0x01u) == 0 && (g_testMat.texture->brFlags & 0x04u) != 0,
		"UpgradeModelTexturesImmediate clears brFlags 0x01 and preserves btxFlags 0x10 -> brFlags 0x04");
	RwTextureDestroy(g_testMat.texture);
	g_testMat.texture = nullptr;
	((modelId == 200) ? g_model200 : g_model201).obj = nullptr;
}

int main()
{
	char root[] = "/tmp/revc_reg_XXXXXX";
	Check(mkdtemp(root) != nullptr, "mkdtemp");
	char old[4096];
	Check(getcwd(old, sizeof(old)) && chdir(root) == 0, "chdir");

	mkdir("custom", 0755);
	mkdir("custom/zip", 0755);
	mkdir("custom/zip/mesh", 0755);
	mkdir("custom/zip/textures", 0755);
	mkdir("skins", 0755);

	// Deliberately plant bogus data/surface.dat AND data/mapzones.json in common.bpc
	WriteFileBytes("custom/zip/common.bpc", MakeZip({
		{ "data/config.dat", Bytes("CDIMAGE mesh/world.bpc\n") },
		{ "data/texdb.dat", Bytes("TEXDB textures/skins_db\nTEXDB textures/priority_second\n") },
		{ "data/surface.dat", Bytes("RUBBER 0.99\nHARD 0.99 0.99\nROAD 0.99 0.99 0.99\nLOOSE 0.99 0.99 0.99 0.99\nSAND 0.99 0.99 0.99 0.99 0.99\nWET 0.99 0.99 0.99 0.99 0.99 0.99\n") },
		{ "data/mapzones.json", Bytes("{\"zones\":[{\"name\":\"z\",\"min\":[-100,-100,-100],\"max\":[100,100,100],\"weather\":3}]}") }
	}, true));
	WriteFileBytes("custom/zip/mesh/world.bpc", MakeZip({
		{ "prop_skin_200.mod", MakeSimpleEncryptedMod() },
		{ "prop_skin_201.mod", MakeSimpleEncryptedMod() },
		{ "prop_missing_202.mod", MakeSimpleEncryptedMod() }
	}, false));

	std::vector<std::pair<std::string, std::vector<uint8>>> skinTexEntries;
	skinTexEntries.push_back(std::make_pair("skin_preview_gpu.btx", MakeAstcBtxSized(8, 8, 0x11u)));
	skinTexEntries.push_back(std::make_pair("skin_preview_cpu.btx", MakeAstcBtxSized(8, 8, 0x11u)));
	skinTexEntries.push_back(std::make_pair("replaceme.btx", MakeAstcBtxSized(4, 4, 0x01u)));
	skinTexEntries.push_back(std::make_pair("sub/prio_dup.btx", MakeAstcBtxSized(8, 8, 0x01u)));
	for(int i = 1; i < 40; ++i){
		char btxName[64];
		std::snprintf(btxName, sizeof(btxName), "skin_%02d.btx", i);
		skinTexEntries.push_back(std::make_pair(btxName, MakeAstcBtxSized(4, 4)));
	}
	WriteFileBytes("custom/zip/textures/skins_db.astc.bpc", MakeZip(skinTexEntries, false));
	WriteFileBytes("custom/zip/textures/skins_db.astc.bpc.tmb", MakeZip({
		{ "skin_preview_gpu.btx", MakeAstcBtxSized(4, 4, 0x11u) },
		{ "skin_preview_cpu.btx", MakeAstcBtxSized(4, 4, 0x11u) }
	}, false));
	WriteFileBytes("custom/zip/textures/priority_second.astc.bpc", MakeZip({
		{ "sub/prio_dup.btx", MakeAstcBtxSized(16, 16, 0x01u) }
	}, false));

	// Exercise BMP skin path for skin_00 and .btx skin path for skin_01..skin_39
	WriteFileBytes("skins/skin_00.bmp", MakeTinyBmp24(10, 100, 200));

	CTxdStore::Initialise();
	int slot = CTxdStore::AddTxdSlot("shared_native");
	CTxdStore::Create(slot);
	CBaseModelInfo *mi200 = CModelInfo::AddSimpleModel(200);
	mi200->SetModelName("prop_skin_200");
	mi200->SetTexDictionary("shared_native");
	CBaseModelInfo *mi201 = CModelInfo::AddSimpleModel(201);
	mi201->SetModelName("prop_skin_201");
	mi201->SetTexDictionary("shared_native");
	CBaseModelInfo *mi202 = CModelInfo::AddSimpleModel(202);
	mi202->SetModelName("prop_missing_202");
	mi202->SetTexDictionary("shared_native");

	CCustomModels::Initialise();

	// 1. SurfaceTable: disabled archive data/surface.dat AND safe when game file missing
	std::memset(work_buff, 'X', sizeof(work_buff));
	work_buff[sizeof(work_buff) - 1] = '\0';
	CSurfaceTable::Initialise("DATA\\SURFACE.DAT");
	Check(g_loadFileCalls == 1, "SurfaceTable falls back to CFileMgr::LoadFile when archive read is disabled");
	CColPoint cp;
	std::memset(&cp, 0, sizeof(cp));
	cp.surfaceA = SURFACE_RUBBER;
	cp.surfaceB = SURFACE_TARMAC;
	Check(CSurfaceTable::GetAdhesiveLimit(cp) == 0.0f,
		"SurfaceTable does not parse bogus archive surface.dat or uninitialized work_buff");

	// 2. CustomZones: data/mapzones.json disabled
	CCustomZones::Update();
	Check(g_forceWeatherCalls == 0, "CustomZones does not read disabled data/mapzones.json");

	// 3. PlayerSkin dictionary cache + bounded 32-entry eviction
	CPlayerSkin::Initialise();
	RwTexture *s0 = CPlayerSkin::GetSkinTexture("skin_00");
	Check(s0 != nullptr && s0->refCount == 2,
		"new skin texture is cached in m_txdSlot with refCount == 2");
	RwTextureDestroy(s0); // Simulate DeletePlayerSkin()
	Check(g_liveTex == 1 && s0->refCount == 1,
		"skin texture remains alive in m_txdSlot after DeletePlayerSkin()");
	RwTexture *s0Again = CPlayerSkin::GetSkinTexture("skin_00");
	Check(s0Again == s0 && s0Again->refCount == 2,
		"repeat skin request resolves instantly from m_txdSlot cache");
	RwTextureDestroy(s0Again);

	for(int i = 1; i < 40; ++i){
		char name[32];
		std::snprintf(name, sizeof(name), "skin_%02d", i);
		RwTexture *t = CPlayerSkin::GetSkinTexture(name);
		Check(t != nullptr, "load distinct skin");
		RwTextureDestroy(t); // drop caller ref so cache can evict oldest entries
	}
	Check(g_liveTex <= 32, "skin cache caps retained textures at <= 32 entries");

	// Also verify CPlayerSkin::Shutdown frees every cached skin texture cleanly
	CPlayerSkin::Shutdown();
	Check(g_liveTex == 0, "CPlayerSkin::Shutdown destroys all cached skin textures cleanly");

	// 4. UpgradeModelTexturesImmediate on RpAtomic material in ASTC AND CPU-fallback modes
	CTxdStore::SetCurrentTxd(slot);
	RunImmediateUpgradeCase(200, true);
	RunImmediateUpgradeCase(201, false);

	// 5. brtex RAW_565 0x8364 vs 0x8363 R/B channel parity + first-TexDB wins + replaceme fallback
	{
		brtex::Texture tRev, tStd;
		std::string perr;
		std::vector<uint8> bRev = MakeRgb565Btx(0x8364u, 0x001Fu); // BGR565: R in low 5 bits
		std::vector<uint8> bStd = MakeRgb565Btx(0x8363u, 0xF800u); // RGB565: R in high 5 bits
		Check(brtex::parseBtx(bRev.data(), bRev.size(), tRev, &perr) && !tRev.mips.empty(),
			"brtex::parseBtx decodes 0x8364 RGB565_REV");
		Check(brtex::parseBtx(bStd.data(), bStd.size(), tStd, &perr) && !tStd.mips.empty(),
			"brtex::parseBtx decodes 0x8363 RGB565");
		Check(tRev.mips[0].rgba[0] == 255 && tRev.mips[0].rgba[1] == 0 && tRev.mips[0].rgba[2] == 0,
			"0x8364 BGR565 low-bits red decodes to R=255,G=0,B=0 without R/B inversion");
		Check(tStd.mips[0].rgba[0] == 255 && tStd.mips[0].rgba[1] == 0 && tStd.mips[0].rgba[2] == 0,
			"0x8363 RGB565 high-bits red decodes to R=255,G=0,B=0");

		// First TexDB wins ("skins_db" has 8x8 sub/prio_dup.btx; "priority_second" has 16x16)
		RwTexture *dupTex = CCustomModels::SkinTextureFromBtx("prio_dup");
		Check(dupTex && dupTex->raster && dupTex->raster->width == 8 && dupTex->raster->height == 8,
			"first TexDB in texdb.dat wins over later TexDB with same texture");
		if(dupTex) RwTextureDestroy(dupTex);

		// Missing texture inside model load resolves TexDB "replaceme" fallback
		std::memset(&rw::gl3::gl3Caps, 0, sizeof(rw::gl3::gl3Caps));
		rw::gl3::gl3Caps.glversion = 33;
		rw::gl3::gl3Caps.astcSupported = true;
		CTimer::SetFrameCounter(CTimer::GetFrameCounter() + 1);
		g_testMat.texture = nullptr;
		g_model202.obj = nullptr;
		Check(CCustomModels::Load(202), "model with missing texture loads via replaceme fallback");
		Check(g_testMat.texture && std::strcmp(g_testMat.texture->name, "replaceme") == 0,
			"BpcDirectTexFindCB falls back to replaceme when texture is absent everywhere");
		if(g_testMat.texture){
			RwTextureDestroy(g_testMat.texture);
			g_testMat.texture = nullptr;
		}
		g_model202.obj = nullptr;
	}

	CTxdStore::RemoveTxd(slot);
	CCustomModels::Shutdown();
	CModelInfo::ShutDown();
	CTxdStore::Shutdown();
	Check(g_liveTex == 0, "no texture leaks at end of RegressionFixesTests");

	Check(chdir(old) == 0, "restore cwd");
	std::string cmd = std::string("rm -rf ") + root;
	std::system(cmd.c_str());
	std::puts("RegressionFixesTests: ALL PASSED");
	return 0;
}
