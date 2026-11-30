// Integration test for Desktop common.zip ped/data/animation fallback:
// - Verifies common.zip entries anim/ped.ani, anim/beach.ani, and
//   data/{ped,melee,pedstats,pedgrp}.dat activate CCustomModels without
//   leaking common.zip anim/* into LoadAnimFileFromCustom().
// - Verifies CCustomModels::ForEachAnimBank / RegisterAnimBlocks registers
//   "ped" and "beach" from common.zip.
// - Verifies CCustomModels::ReadCommonDataFile reads the four ped tables
//   and rejects > 1 MiB oversized tables.
// - Verifies CAnimManager::LoadAnimFiles() and TryLoadAnimBlockFromCustom()
//   load ANP3 .ani banks from common.zip via ReadCommonDataFile fallback.

#include "common.h"
#include "CustomModels.h"
#include "CustomZip.h"
#include "AnimManager.h"
#include "AnimBlendAssociation.h"
#include "AnimBlendAssocGroup.h"
#include "AnimBlendHierarchy.h"
#include "AnimBlendSequence.h"
#include "AnimBlendStaticAssociation.h"
#include "RpAnimBlend.h"
#include "MemoryMgr.h"
#include "CdStream.h"
#include "ColStore.h"
#include "Streaming.h"
#include "ModelInfo.h"
#include "FileLoader.h"
#include "FileMgr.h"
#include "TxdStore.h"
#include "VehicleUpgradeRwStubs.h"
#include "eBoneTag.h"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

// ---- Minimal stubs for CustomModels + AnimManager ----
static std::vector<std::string> images;
extern "C" bool CdStreamAddImage(const char *path) { images.push_back(path); return true; }
extern "C" int32 CdStreamGetNumImages(void) { return (int32)images.size(); }
extern "C" char *CdStreamGetImageName(int cd) { return &images.at(cd)[0]; }
char *CColStore::GetColName(int32) { return nil; }
bool CColStore::LoadCol(int32, uint8 *, int32) { return true; }
void DebugLogPrintf(const char *, ...) {}
void re3_log(const char *, const char *, unsigned int, const char *, const char *, ...) {}
void re3_assert(const char *e, const char *, unsigned int, const char *) {
	std::fprintf(stderr, "ASSERT: %s\n", e);
	std::abort();
}
FILE *_fcaseopen(const char *name, const char *mode) { return std::fopen(name, mode); }
RwBool RwTexDictionaryDestroy(RwTexDictionary *) { return true; }

void *MemoryMgrMalloc(size_t size) { return std::malloc(size); }
void MemoryMgrFree(void *ptr) { std::free(ptr); }

CStreamingInfo CStreaming::ms_aInfoForModel[NUMSTREAMINFO];
void CStreaming::RemoveModel(int32) {}
CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[MODELINFOSIZE];
CBaseModelInfo *CModelInfo::GetModelInfo(const char *, int *id) { if (id) *id = -1; return nil; }
bool CFileLoader::LoadAtomicFile(RwStream *, uint32) { return false; }
bool CFileLoader::LoadClumpFile(RwStream *, uint32) { return false; }
bool CFileLoader::StartLoadClumpFile(RwStream *, uint32) { return false; }
bool CFileLoader::FinishLoadClumpFile(RwStream *, uint32) { return false; }
char *CFileLoader::LoadLine(int) { return nil; }
void CFileMgr::SetDir(const char *) {}
int CFileMgr::OpenFile(const char *, const char *) { return 0; }
int CFileMgr::CloseFile(int) { return 0; }
class MemStream : public RwStream {
public:
	const uint8 *data;
	size_t len, pos;
	MemStream(const void *p, size_t n) : data((const uint8 *)p), len(n), pos(0) {}
	uint32 write8(const void *, uint32) override { return 0; }
	uint32 read8(void *out, uint32 n) override {
		size_t c = std::min((size_t)n, len - pos);
		std::memcpy(out, data + pos, c);
		pos += c;
		return (uint32)c;
	}
	void seek(int32 off, int32 whence = 1) override {
		if (whence == 0) pos = (size_t)off;
		else if (whence == 1) pos += (size_t)off;
		else pos = len - (size_t)off;
	}
	uint32 tell(void) override { return (uint32)pos; }
	bool eof(void) override { return pos >= len; }
};
RwStream *RwStreamOpen(RwStreamType type, RwStreamAccessType, const void *data) {
	if (type == rwSTREAMMEMORY && data != nil) {
		const RwMemory *mem = (const RwMemory *)data;
		return new MemStream(mem->start, mem->length);
	}
	return nil;
}
RwBool RwStreamClose(RwStream *s, void *) { delete (MemStream *)s; return TRUE; }
RwBool RwStreamFindChunk(RwStream *, RwUInt32, RwUInt32 *, RwUInt32 *) { return FALSE; }
RwUInt32 RwStreamRead(RwStream *stream, void *buf, RwUInt32 len) { return stream->read8(buf, len); }
RwStream *RwStreamSkip(RwStream *stream, RwUInt32 offset) { stream->seek((int32)offset, 1); return stream; }
RwTexDictionary *RwTexDictionaryCreate() { return nil; }
RwTexDictionary *RwTexDictionaryGtaStreamRead(RwStream *) { return nil; }
RwTexture *RwTexDictionaryFindNamedTexture(RwTexDictionary *, const char *) { return nil; }
RwTexture *RwTexDictionaryAddTexture(RwTexDictionary *, RwTexture *) { return nil; }
const RwTexDictionary *RwTexDictionaryForAllTextures(const RwTexDictionary *, RwTextureCallBack, void *) { return nil; }
RwRaster *RwRasterCreate(RwInt32, RwInt32, RwInt32, RwInt32) { return nil; }
RwUInt8 *RwRasterLock(RwRaster *, RwUInt8, RwInt32) { return nil; }
RwBool RwRasterDestroy(RwRaster *) { return TRUE; }
RwTexture *RwTextureCreate(RwRaster *) { return nil; }
RwTexture *RwTextureSetAddressing(RwTexture *, RwTextureAddressMode) { return nil; }
RwTexture *RwTextureSetFilterMode(RwTexture *, RwTextureFilterMode) { return nil; }
namespace rw {
int32 platform = PLATFORM_GL3;
void Raster::unlock(int32) {}
namespace gl3 {
int32 nativeRasterOffset = 0;
void setMipLevels(Raster *, int32) {}
}
}

// AnimAssoc stub helpers so AnimManager::LoadAnimFiles / TryLoadAnimBlockFromCustom link standalone.
CAnimBlendAssocGroup::~CAnimBlendAssocGroup() {}
void CAnimBlendAssocGroup::CreateAssociations(const char *) {}
void CAnimBlendAssocGroup::CreateAssociations(const char *, const char *, const char *, uint32) {}
void CAnimBlendAssocGroup::CreateAssociations(const char *, RpClump *, const char **, uint32) {}
void CAnimBlendAssocGroup::DestroyAssociations(void) {}
CAnimBlendStaticAssociation *CAnimBlendAssocGroup::GetAnimation(AnimationId) { return nil; }
void CAnimBlendStaticAssociation::Init(RpClump *, CAnimBlendHierarchy *) {}
void RpAnimBlendClumpInit(RpClump *) {}
bool IsClumpSkinned(RpClump *) { return false; }
RpAtomic *AtomicRemoveAnimFromSkinCB(RpAtomic *a, void *) { return a; }
RpClump *RpClumpForAllAtomics(RpClump *c, RpAtomicCallBack, void *) { return c; }
CAnimBlendAssociation::CAnimBlendAssociation(void) {}
CAnimBlendAssociation::~CAnimBlendAssociation(void) {}

// ---- Synthetic ZIP & ANP3 builders ----
static void W16(std::vector<uint8> &b, size_t at, uint16 n) { b[at] = (uint8)n; b[at+1] = (uint8)(n>>8); }
static void W32(std::vector<uint8> &b, size_t at, uint32 n) { W16(b, at, n); W16(b, at+2, n>>16); }
static void PushName(std::vector<uint8> &v, const char *s, size_t len) {
	size_t sl = std::strlen(s);
	v.insert(v.end(), s, s + std::min(sl, len));
	if (sl < len) v.insert(v.end(), len - sl, '\0');
}
static void PushU32(std::vector<uint8> &v, uint32 x) {
	v.push_back((uint8)x); v.push_back((uint8)(x>>8)); v.push_back((uint8)(x>>16)); v.push_back((uint8)(x>>24));
}
static void PushFloat(std::vector<uint8> &v, float f) {
	uint32 x; std::memcpy(&x, &f, 4); PushU32(v, x);
}
static std::vector<uint8> MakeMobileAnp3(const char *blockName, const char *clipName) {
	std::vector<uint8> v;
	v.insert(v.end(), "ANP3", "ANP3" + 4);
	PushName(v, blockName, 24);
	PushU32(v, 1); // 1 clip
	PushU32(v, 0); // ignored group value
	PushName(v, clipName, 24);
	PushU32(v, 1); // 1 sequence
	PushU32(v, 64); // frame data bytes
	PushU32(v, 0);
	PushName(v, "Root", 24);
	PushU32(v, 2); // KeyFrameTrans
	PushU32(v, 2); // 2 frames
	PushU32(v, BONE_ROOT);
	for (int i = 0; i < 2; i++) {
		PushFloat(v, 0.25f); PushFloat(v, 0.0f); PushFloat(v, 0.0f); PushFloat(v, 0.9682458f);
		PushFloat(v, i * 0.5f);
		PushFloat(v, (float)i); PushFloat(v, 0.0f); PushFloat(v, 0.0f);
	}
	return v;
}

static void WriteZip(const char *path, const std::vector<std::pair<std::string, std::vector<uint8> > > &entries) {
	std::vector<uint8> out, cd;
	for (size_t i = 0; i < entries.size(); i++) {
		const std::string &name = entries[i].first;
		const std::vector<uint8> &data = entries[i].second;
		uint32 lho = (uint32)out.size();
		std::vector<uint8> lh(30 + name.size(), 0);
		W32(lh, 0, 0x04034B50U); W16(lh, 4, 20); W16(lh, 8, 0);
		W32(lh, 18, (uint32)data.size()); W32(lh, 22, (uint32)data.size());
		W16(lh, 26, (uint16)name.size());
		std::memcpy(&lh[30], name.data(), name.size());
		out.insert(out.end(), lh.begin(), lh.end());
		out.insert(out.end(), data.begin(), data.end());

		std::vector<uint8> ch(46 + name.size(), 0);
		W32(ch, 0, 0x02014B50U); W16(ch, 4, 20); W16(ch, 6, 20);
		W32(ch, 20, (uint32)data.size()); W32(ch, 24, (uint32)data.size());
		W16(ch, 28, (uint16)name.size()); W32(ch, 42, lho);
		std::memcpy(&ch[46], name.data(), name.size());
		cd.insert(cd.end(), ch.begin(), ch.end());
	}
	uint32 cdOff = (uint32)out.size();
	out.insert(out.end(), cd.begin(), cd.end());
	std::vector<uint8> eocd(22, 0);
	W32(eocd, 0, 0x06054B50U);
	W16(eocd, 8, (uint16)entries.size());
	W16(eocd, 10, (uint16)entries.size());
	W32(eocd, 12, (uint32)cd.size());
	W32(eocd, 16, cdOff);
	out.insert(out.end(), eocd.begin(), eocd.end());

	FILE *f = std::fopen(path, "wb");
	assert(f != nil);
	assert(std::fwrite(out.data(), 1, out.size(), f) == out.size());
	std::fclose(f);
}

static void RecordBankCb(const char *name, void *ctx) {
	((std::vector<std::string> *)ctx)->push_back(name);
}

int main(void) {
	char tmpTmpl[] = "/tmp/revc_commonzip_pedanim_XXXXXX";
	char *dir = mkdtemp(tmpTmpl);
	assert(dir != nil);
	char prevCwd[4096];
	assert(getcwd(prevCwd, sizeof(prevCwd)) != nil);
	assert(chdir(dir) == 0);
	assert(mkdir("custom", 0755) == 0);
	assert(mkdir("models", 0755) == 0);

	// Part 1: common.zip containing ONLY anim/ped.ani + anim/beach.ani must activate CCustomModels!
	WriteZip("custom/common.zip", {
		{ "anim/ped.ani", MakeMobileAnp3("ped", "walk_ped") },
		{ "anim/beach.ani", MakeMobileAnp3("beach", "bather_lay") },
	});
	CTxdStore::Initialise();
	CCustomModels::MountImages();
	assert(CCustomModels::IsActive());

	// Contract check: LoadAnimFileFromCustom must NOT serve common.zip anim entries directly
	std::vector<uint8> buf;
	assert(!CCustomModels::LoadAnimFileFromCustom("ANIM\\PED.IFP", buf));
	assert(!CCustomModels::LoadAnimFileFromCustom("ANIM\\BEACH.IFP", buf));

	// ForEachAnimBank must still enumerate "ped" and "beach"
	std::vector<std::string> banks;
	CCustomModels::ForEachAnimBank(RecordBankCb, &banks);
	assert(std::find(banks.begin(), banks.end(), "ped") != banks.end());
	assert(std::find(banks.begin(), banks.end(), "beach") != banks.end());

	// Exercise real CAnimManager::Initialise + RegisterAnimBlocks + LoadAnimFiles + TryLoadAnimBlockFromCustom!
	CAnimManager::Initialise();
	CCustomModels::RegisterAnimBlocks();
	int32 pedBlock = CAnimManager::GetAnimationBlockIndex("ped");
	int32 beachBlock = CAnimManager::GetAnimationBlockIndex("beach");
	assert(pedBlock >= 0 && beachBlock >= 0);
	CAnimManager::LoadAnimFiles();
	CAnimBlock *pedBlk = CAnimManager::GetAnimationBlock("ped");
	CAnimBlock *beachBlk = CAnimManager::GetAnimationBlock("beach");
	assert(pedBlk && pedBlk->IsLoaded);
	assert(CAnimManager::GetAnimation("walk_ped", pedBlk) != nil);
	assert(beachBlk && !beachBlk->IsLoaded);
	assert(CAnimManager::TryLoadAnimBlockFromCustom(beachBlock));
	assert(beachBlk->IsLoaded);
	assert(CAnimManager::GetAnimation("bather_lay", beachBlk) != nil);

	CAnimManager::Shutdown();
	CCustomModels::Shutdown();
	CTxdStore::Shutdown();

	// Part 2: data/{ped,melee,pedstats,pedgrp}.dat in common.zip readable via ReadCommonDataFile,
	// while oversized (> 1 MiB) data/ped.dat is rejected by the guard.
	std::vector<uint8> bigPed(1024 * 1024 + 16, ' ');
	std::vector<uint8> meleeBytes = { 'P','U','N','C','H','\n' };
	std::vector<uint8> statsBytes = { 'P','L','A','Y','E','R','\n' };
	std::vector<uint8> grpBytes = { 'm','a','l','e','0','1','\n' };
	WriteZip("custom/common.zip", {
		{ "data/ped.dat", bigPed },
		{ "data/melee.dat", meleeBytes },
		{ "data/pedstats.dat", statsBytes },
		{ "data/pedgrp.dat", grpBytes },
	});
	CTxdStore::Initialise();
	CCustomModels::MountImages();
	assert(CCustomModels::IsActive());
	assert(!CCustomModels::ReadCommonDataFile("data/ped.dat", buf));
	assert(CCustomModels::ReadCommonDataFile("data/melee.dat", buf) && buf == meleeBytes);
	assert(CCustomModels::ReadCommonDataFile("data/pedstats.dat", buf) && buf == statsBytes);
	assert(CCustomModels::ReadCommonDataFile("data/pedgrp.dat", buf) && buf == grpBytes);

	CCustomModels::Shutdown();
	CTxdStore::Shutdown();

	assert(chdir(prevCwd) == 0);
	std::remove((std::string(dir) + "/custom/common.zip").c_str());
	rmdir((std::string(dir) + "/custom").c_str());
	rmdir((std::string(dir) + "/models").c_str());
	rmdir(dir);

	std::printf("CommonZipPedAnimTests: ALL PASSED\n");
	return 0;
}
