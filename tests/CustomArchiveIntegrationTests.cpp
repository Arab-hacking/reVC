// Exercise the REAL custom folder scanner, common.zip reader, IMG mounting
// and collision conversion. Other ZIPs and loose legacy paths are NEGATIVE
// fixtures. Unused game/RenderWare sections are garbage-collected at link time.
#include "common.h"
#include "CustomModels.h"
#include "CustomZip.h"
#include "CustomColFormat.h"
#include "CustomImgFormat.h"
#include "CustomWorldFormat.h"
#include "CommonWater.h"
#include "CommonCarcols.h"
#include "ModelLoadDispatch.h"
#include "CdStream.h"
#include "ColStore.h"
#include "Streaming.h"
#include "ModelInfo.h"
#include "FileLoader.h"
#include "TxdStore.h"
#include "VehicleUpgradeRwStubs.h"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <dirent.h>
#include <sys/stat.h>
#include <utime.h>
#include <unistd.h>

static std::vector<std::string> images;
extern "C" bool CdStreamAddImage(const char *path) { images.push_back(path); return true; }
extern "C" int32 CdStreamGetNumImages(void) { return (int32)images.size(); }
extern "C" char *CdStreamGetImageName(int cd) { return &images.at(cd)[0]; }
char *CColStore::GetColName(int32 slot) {
    static char world[] = "world";
    return slot == 0 ? world : nullptr;
}
bool CColStore::LoadCol(int32 slot, uint8 *bytes, int32 size) {
    assert(slot == 0 && bytes && size > 0);
    std::vector<customcolformat::Block> blocks;
    assert(customcolformat::Index(bytes, size, blocks) == 0 && !blocks.empty());
    for(const auto &block : blocks)
        assert(block.vc && customcolformat::ValidVC(bytes+block.offset, block.size));
    return true;
}
void DebugLogPrintf(const char *, ...) {}
void re3_log(const char *, const char *, unsigned int, const char *, const char *, ...) {}
void re3_assert(const char *, const char *, unsigned int, const char *) { std::abort(); }
FILE *_fcaseopen(const char *name, const char *mode) { return std::fopen(name, mode); }
RwBool RwTexDictionaryDestroy(RwTexDictionary *) { return true; }

// Desktop BPC serving now reaches model/texture loaders through Load(). This
// scanner/collision test has no renderer: unexpected rendering must fail loudly.
CStreamingInfo CStreaming::ms_aInfoForModel[NUMSTREAMINFO];
CBaseModelInfo *CModelInfo::ms_modelInfoPtrs[MODELINFOSIZE];
CBaseModelInfo *CModelInfo::GetModelInfo(const char *, int *id) { if(id) *id = -1; return nullptr; }
bool CFileLoader::LoadAtomicFile(RwStream *, uint32) { std::abort(); }
bool CFileLoader::LoadClumpFile(RwStream *, uint32) { std::abort(); }
bool CFileLoader::StartLoadClumpFile(RwStream *, uint32) { std::abort(); }
bool CFileLoader::FinishLoadClumpFile(RwStream *, uint32) { std::abort(); }
RwStream *RwStreamOpen(RwStreamType, RwStreamAccessType, const void *) { std::abort(); }
RwBool RwStreamClose(RwStream *, void *) { std::abort(); }
RwBool RwStreamFindChunk(RwStream *, RwUInt32, RwUInt32 *, RwUInt32 *) { std::abort(); }
RwTexDictionary *RwTexDictionaryCreate() { std::abort(); }
RwTexDictionary *RwTexDictionaryGtaStreamRead(RwStream *) { std::abort(); }
RwTexture *RwTexDictionaryFindNamedTexture(RwTexDictionary *, const char *) { std::abort(); }
RwTexture *RwTexDictionaryAddTexture(RwTexDictionary *, RwTexture *) { std::abort(); }
const RwTexDictionary *RwTexDictionaryForAllTextures(const RwTexDictionary *, RwTextureCallBack, void *) { std::abort(); }
RwRaster *RwRasterCreate(RwInt32, RwInt32, RwInt32, RwInt32) { std::abort(); }
RwUInt8 *RwRasterLock(RwRaster *, RwUInt8, RwInt32) { std::abort(); }
RwBool RwRasterDestroy(RwRaster *) { std::abort(); }
RwTexture *RwTextureCreate(RwRaster *) { std::abort(); }
RwTexture *RwTextureSetAddressing(RwTexture *, RwTextureAddressMode) { std::abort(); }
RwTexture *RwTextureSetFilterMode(RwTexture *, RwTextureFilterMode) { std::abort(); }
namespace rw {
int32 platform = PLATFORM_GL3;
void Raster::unlock(int32) { std::abort(); }
namespace gl3 {
int32 nativeRasterOffset = 0;
void setMipLevels(Raster *, int32) { std::abort(); }
}
}

static void W16(std::vector<uint8> &b, size_t at, uint16 n) {
    b[at] = (uint8)n; b[at+1] = (uint8)(n>>8);
}
static void W32(std::vector<uint8> &b, size_t at, uint32 n) {
    W16(b, at, n); W16(b, at+2, n>>16);
}
static void WF(std::vector<uint8> &b, size_t at, float x) {
    uint32 n; std::memcpy(&n, &x, 4); W32(b, at, n);
}
static void A16(std::vector<uint8> &b, uint16 n) {
    b.push_back((uint8)n); b.push_back((uint8)(n>>8));
}
static void A32(std::vector<uint8> &b, uint32 n) {
    A16(b, n); A16(b, n>>16);
}
static std::vector<uint8> Bytes(const std::string &s) {
    return std::vector<uint8>(s.begin(), s.end());
}
static std::vector<uint8> RawBtx(uint32 w, uint32 h) {
    std::vector<uint8> file(4 + 64 + 4 + (size_t)w*h*4, 0);
    std::fill(file.begin() + 4 + 68, file.end(), 255);
    const uint8 magic[12] = { 0xAB, 'K', 'T', 'X', ' ', '1', '1', 0xBB, '\r', '\n', 0x1A, '\n' };
    std::memcpy(file.data() + 4, magic, 12);
    W32(file, 4+12, 0x04030201); W32(file, 4+16, 0x1401);
    W32(file, 4+20, 1); W32(file, 4+24, 0x1908);
    W32(file, 4+28, 0x8058); W32(file, 4+32, 0x1908);
    W32(file, 4+36, w); W32(file, 4+40, h);
    W32(file, 4+52, 1); W32(file, 4+56, 1);
    W32(file, 4+64, w*h*4);
    return file;
}
static void Write(const char *path, const std::vector<uint8> &bytes) {
    FILE *f = std::fopen(path, "wb");
    assert(f && std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size());
    std::fclose(f);
}

struct ImgFile { const char *name; std::vector<uint8> contents; };
static void ImagePair(const std::string &base, const std::vector<ImgFile> &files) {
    std::vector<uint8> img(2048, 0), dir(files.size()*32, 0);
    for(size_t i = 0; i < files.size(); i++) {
        assert(std::strlen(files[i].name) <= 23 && !files[i].contents.empty());
        assert(files[i].contents.size() <= 32768u*2048u);
        size_t sector = img.size()/2048;
        size_t sectors = (files[i].contents.size()+2047)/2048;
        W32(dir, i*32, (uint32)sector);
        W32(dir, i*32+4, (uint32)sectors);
        std::memcpy(dir.data()+i*32+8, files[i].name, std::strlen(files[i].name));
        img.insert(img.end(), files[i].contents.begin(), files[i].contents.end());
        img.resize((sector+sectors)*2048, 0);
    }
    Write((base+".img").c_str(), img);
    Write((base+".dir").c_str(), dir);
}

// 92-byte VC COLL bounding box with no geometry. Its name is INTERNAL to a
// world.col file, not the filename of the archive entry.
static std::vector<uint8> Col(const char *name) {
    std::vector<uint8> b(92, 0);
    std::memcpy(b.data(), "COLL", 4); W32(b, 4, 84);
    std::memcpy(b.data()+8, name, std::strlen(name));
    WF(b, 32, 2);
    WF(b, 48, -1); WF(b, 52, -1); WF(b, 56, -1);
    WF(b, 60, 1); WF(b, 64, 1); WF(b, 68, 1);
    assert(customcolformat::ValidVC(b.data(), b.size()));
    return b;
}
static std::vector<uint8> Col3(const char *name) {
    std::vector<uint8> b(120, 0);
    std::memcpy(b.data(), "COL3", 4); W32(b, 4, 112);
    std::memcpy(b.data()+8, name, std::strlen(name));
    WF(b, 32, -1); WF(b, 36, -1); WF(b, 40, -1);
    WF(b, 44, 1); WF(b, 48, 1); WF(b, 52, 1);
    WF(b, 56, 2); // bounds in SA COL3 box-then-sphere order
    return b;
}
static std::vector<uint8> Cls(const char *name) {
    std::vector<uint8> b(148, 0);
    std::memcpy(b.data(), "CLST", 4); W32(b, 4, 140);
    std::memcpy(b.data()+8, name, std::strlen(name));
    std::memcpy(b.data()+28, "CED2", 4);
    WF(b, 44, 2);
    WF(b, 48, -1); WF(b, 52, -1); WF(b, 56, -1);
    WF(b, 60, 1); WF(b, 64, 1); WF(b, 68, 1);
    b[74] = 1; // one box, not a bounds-only CLST stub
    W32(b, 88, 116); // payload-relative pointer + 4
    WF(b, 120, -1); WF(b, 124, -1); WF(b, 128, -1);
    WF(b, 132, 1); WF(b, 136, 1); WF(b, 140, 1);
    return b;
}
static std::vector<uint8> LegacyCls(const char *name) {
    std::vector<uint8> b = Cls(name);
    std::memcpy(b.data()+28, "OLD0", 4); // not a CED2 block
    return b;
}

struct File { std::string path; std::vector<uint8> contents; bool deflate; bool broken; };
// A raw DEFLATE stored block exercises ZIP method 8 without a zlib dependency.
static std::vector<uint8> DeflateStored(const std::vector<uint8> &input) {
    assert(input.size() <= 65535);
    uint16 n = (uint16)input.size();
    std::vector<uint8> out = { 1, (uint8)n, (uint8)(n>>8),
                               (uint8)~n, (uint8)(~n>>8) };
    out.insert(out.end(), input.begin(), input.end());
    return out;
}
static void Zip(const char *path, const std::vector<File> &files) {
    std::vector<uint8> z;
    std::vector<uint32> offsets, sizes;
    for(size_t i = 0; i < files.size(); i++) {
        offsets.push_back((uint32)z.size());
        const File &f = files[i];
        std::vector<uint8> payload = f.deflate ? DeflateStored(f.contents) : f.contents;
        // The central directory remains valid, but extraction must reject
        // this entry (reserved DEFLATE block type) and use a loose fallback.
        if(f.broken) { assert(f.deflate && !payload.empty()); payload[0] = 0x07; }
        sizes.push_back((uint32)payload.size());
        A32(z, 0x04034b50); A16(z, 20); A16(z, 0); A16(z, f.deflate ? 8 : 0);
        A32(z, 0); A32(z, 0); A32(z, sizes.back());
        A32(z, (uint32)f.contents.size()); A16(z, (uint16)f.path.size()); A16(z, 0);
        z.insert(z.end(), f.path.begin(), f.path.end());
        z.insert(z.end(), payload.begin(), payload.end());
    }
    uint32 cd = (uint32)z.size();
    for(size_t i = 0; i < files.size(); i++) {
        const File &f = files[i];
        A32(z, 0x02014b50); A16(z, 20); A16(z, 20); A16(z, 0); A16(z, f.deflate ? 8 : 0);
        A32(z, 0); A32(z, 0);
        A32(z, sizes[i]); A32(z, (uint32)f.contents.size());
        A16(z, (uint16)f.path.size()); A16(z, 0); A16(z, 0); A16(z, 0); A16(z, 0);
        A32(z, 0); A32(z, offsets[i]);
        z.insert(z.end(), f.path.begin(), f.path.end());
    }
    uint32 len = (uint32)z.size()-cd;
    A32(z, 0x06054b50); A16(z, 0); A16(z, 0);
    A16(z, (uint16)files.size()); A16(z, (uint16)files.size());
    A32(z, len); A32(z, cd); A16(z, 0);
    Write(path, z);
}

static void WorldFile(const char *name, const unsigned char *data, size_t size, void *user) {
    std::map<std::string, std::string> &out = *(std::map<std::string, std::string> *)user;
    out[name] = std::string((const char *)data, size);
}
static void Collision(const char *name, const unsigned char *data, size_t size, void *user) {
    std::map<std::string, std::string> &out = *(std::map<std::string, std::string> *)user;
    assert(customcolformat::ValidVC(data, size));
    out[name] = std::string((const char *)data+8); // internal model name in VC block
}
static void Ced2(const char *name, const unsigned char *data, size_t size, void *user) {
    std::map<std::string, std::string> &out = *(std::map<std::string, std::string> *)user;
    assert(size == 148 && !std::memcmp(data, "CLST", 4));
    out[name] = std::string((const char *)data+8);
}

static void MkDir(const char *path) { assert(mkdir(path, 0700) == 0); }

// Only delete files beneath the private mkdtemp root after chdir back out.
static void RemoveTree(const std::string &path) {
    struct stat st;
    assert(lstat(path.c_str(), &st) == 0);
    if(!S_ISDIR(st.st_mode)) { assert(std::remove(path.c_str()) == 0); return; }
    DIR *dir = opendir(path.c_str()); assert(dir);
    struct dirent *e;
    while((e = readdir(dir)) != nullptr)
        if(std::strcmp(e->d_name, ".") && std::strcmp(e->d_name, ".."))
            RemoveTree(path + "/" + e->d_name);
    assert(closedir(dir) == 0);
    assert(rmdir(path.c_str()) == 0);
}

int main() {
    // Selecting an IMG DFF must still dispatch by the IDE model-info type.
    assert(GetModelLoadKind(MITYPE_SIMPLE) == MODELLOAD_ATOMIC);
    assert(GetModelLoadKind(MITYPE_TIME) == MODELLOAD_ATOMIC);
    assert(GetModelLoadKind(MITYPE_WEAPON) == MODELLOAD_ATOMIC);
    assert(GetModelLoadKind(MITYPE_CLUMP) == MODELLOAD_CLUMP);
    assert(GetModelLoadKind(MITYPE_VEHICLE) == MODELLOAD_VEHICLE);
    assert(GetModelLoadKind(MITYPE_PED) == MODELLOAD_PED);
    assert(GetModelLoadKind(MITYPE_MLO) == MODELLOAD_UNSUPPORTED);
    assert(GetModelLoadKind(MITYPE_XTRACOMPS) == MODELLOAD_UNSUPPORTED);
    assert(!IsModelClumpCompatible(MODELLOAD_PED, true, true, false, false));
    assert(IsModelClumpCompatible(MODELLOAD_PED, true, true, true, true));
    assert(!IsModelClumpCompatible(MODELLOAD_PED, true, true, true, false));
    assert(IsModelClumpCompatible(MODELLOAD_VEHICLE, true, true, false, false));
    assert(!IsModelClumpCompatible(MODELLOAD_VEHICLE, false, true, false, false));
    assert(!IsModelClumpCompatible(MODELLOAD_CLUMP, true, false, false, false));
    assert(!IsModelClumpCompatible(MODELLOAD_ATOMIC, true, true, false, false));

    assert(unsetenv("REVC_CUSTOM_DIR") == 0);
    char temp[] = "revc-custom-layout-XXXXXX";
    char *dir = mkdtemp(temp);
    assert(dir && chdir(dir) == 0);
    const std::string root(dir);
    MkDir("custom"); MkDir("custom/maps"); MkDir("custom/img"); MkDir("custom/img/area");
    MkDir("custom/anim"); MkDir("custom/collision");
    MkDir("custom/collision/nested"); MkDir("custom/data");
    MkDir("custom/data/maps"); MkDir("custom/data/maps/ide");
    MkDir("custom/data/maps/level_events");
    MkDir("models"); MkDir("img"); MkDir("common"); MkDir("common/data");
    MkDir("common/data/maps"); MkDir("zip");

    std::vector<uint8> img(5*2048, 0), dirBytes(5*32, 0);
    W32(dirBytes, 0, 1); W32(dirBytes, 4, 2);
    std::memcpy(dirBytes.data()+8, "house1.dff", 11);
    W32(dirBytes, 32, 3); W32(dirBytes, 36, 1);
    std::memcpy(dirBytes.data()+40, "R3.txd", 7); // named IDE TXD
    W32(dirBytes, 64, 4); W32(dirBytes, 68, 1);
    std::memcpy(dirBytes.data()+72, "house5.col", 11); // COL in a mixed model/texture IMG
    std::vector<uint8> mixedCol = Col("house5");
    std::copy(mixedCol.begin(), mixedCol.end(), img.begin()+4*2048);
    W32(dirBytes, 96, 99); W32(dirBytes, 100, 9000);
    std::memcpy(dirBytes.data()+104, "unused.ifp", 11); // not an IMG resource
    W32(dirBytes, 128, 0x1000000); W32(dirBytes, 132, 1);
    std::memcpy(dirBytes.data()+136, "broken.col", 11); // skip, keep DFF/TXD
    Write("custom/img/map.img", img); Write("custom/img/map.dir", dirBytes);
    std::vector<uint8> extraDir(32, 0);
    W32(extraDir, 0, 1); W32(extraDir, 4, 1);
    std::memcpy(extraDir.data()+8, "HOUSE1.TXD", 11); // paired across two custom IMGs
    Write("custom/img/area/extra.img", img); Write("custom/img/area/extra.dir", extraDir);
    Write("custom/img/no_dir.img", img);
    img[0] = 'V'; img[1] = 'E'; img[2] = 'R'; img[3] = '2';
    Write("custom/img/v2.img", img); Write("custom/img/v2.dir", dirBytes);
    std::vector<uint8> legacyImg(3*2048, 0), legacyDir(2*32, 0);
    W32(legacyDir, 0, 1); W32(legacyDir, 4, 1);
    std::memcpy(legacyDir.data()+8, "rootonly.dff", 13);
    W32(legacyDir, 32, 2); W32(legacyDir, 36, 1);
    std::memcpy(legacyDir.data()+40, "rootonly.txd", 13);
    Write("img/obsolete.img", legacyImg); Write("img/obsolete.dir", legacyDir);

    std::vector<uint8> nativeDir(4*32, 0);
    W32(nativeDir, 0, 1); W32(nativeDir, 4, 1);
    std::memcpy(nativeDir.data()+8, "R3.TXD", 7);
    W32(nativeDir, 32, 2); W32(nativeDir, 36, 1);
    std::memcpy(nativeDir.data()+40, "baseonly.TXD", 13);
    W32(nativeDir, 64, 3); W32(nativeDir, 68, 1);
    std::memcpy(nativeDir.data()+72, "baseonly.DFF", 13);
    W32(nativeDir, 96, 4); W32(nativeDir, 100, 1);
    std::memcpy(nativeDir.data()+104, "house1.TXD", 11);
    Write("models/gta3.DIR", nativeDir); // stock IMG remains available
    images.push_back("models/gta3.img");

    Write("custom/data/maps/ide/test.ide", Bytes("objs\n1 house1 r3 100 0\nend\n"));
    Write("custom/data/maps/level_events/test.ipl", Bytes("inst\n1 house1 0 0 0 0 0 0 0 1 -1\nend\n"));
    Write("custom/data/maps/level_events/alternate.ipl", Bytes("inst\n2 house1 0 2 0 0 0 0 0 1 -1\nend\n"));
    // Root IDEs and new SA data tables only come from the permitted ZIP,
    // never the loose data tree (timecyc.json is the sole loose exception).
    Write("custom/data/peds.ide", Bytes("peds\n3 loose_ped bad\nend\n"));
    Write("custom/data/vehicles.ide", Bytes("cars\n400 loose_car bad\nend\n"));
    Write("custom/data/weapons.ide", Bytes("weap\n321 loose_weapon 50\nend\n"));
    Write("custom/data/carcols.dat", Bytes("col\n1,2,3\nend\n"));
    Write("custom/data/water.dat", Bytes("processed\nloose water\n"));
    Write("custom/data/timecyc.json", Bytes("{\"ambient\":1}"));
    std::vector<uint8> ifp = Bytes("ANPK12345678"); // only the indexing/reader is under test
    Write("custom/anim/userbank.ifp", ifp);
    Write("custom/anim/bad.ifp", Bytes("short"));
    Write("custom/anim/userbank_extra.ani", ifp);
    Write("custom/anim/wrong.txt", ifp); // wrong extension in the right directory

    std::vector<uint8> twoBlocks = Col("house3");
    std::vector<uint8> override = Col("house1");
    WF(override, 32, 3); // IMG .col wins over the same model's .cls
    twoBlocks.insert(twoBlocks.end(), override.begin(), override.end());
    std::vector<uint8> badOffset = Col3("badOffset");
    W32(badOffset, 84, 0xfffffff0);
    ImagePair("custom/img/br_collision", {
        { "world.col", twoBlocks },             // COLL with two internal names
        { "part.cls", Cls("house1") },         // CED2, same basename twice
        { "PART.CLS", Cls("house2") },
        { "other.col", Col("house4") },        // name differs from DIR filename
        { "legacy.cls", LegacyCls("house6") },
        { "sa.COL", Col3("house7") },         // SA fixed-point -> VC COLL
        { "bad.col", badOffset },             // corrupt geometry is rejected
        { "ignored.ifp", ifp }                 // IFP in IMG is not indexed
    });
    // The old loose collision folder must be completely inert, including
    // names that could otherwise override an IMG entry.
    Write("custom/collision/world.col", Col("looseonly"));
    Write("custom/collision/part.cls", Cls("loosecls"));
    Write("custom/collision/nested/sa.col", Col("ignorednested"));
    std::vector<uint8> badDir(32, 0);
    W32(badDir, 0, 0x1000000); W32(badDir, 4, 1);
    std::memcpy(badDir.data()+8, "invalid.col", 11);
    Write("custom/img/bad.img", img); Write("custom/img/bad.dir", badDir);

    // All of these legacy or unrelated paths must be inert, even if the ZIPs
    // are valid and contain filenames that used to be indexed as custom data.
    Zip("custom/old.zip", {
        { "anim/zipbank.ifp", ifp },
        { "collision/zip.col", Col("zipcollision") },
        { "data/maps/ide/ziponly.ide", Bytes("objs\n1 ziphouse bad 100 0\nend\n") },
        { "data/maps/level_events/ziponly.ipl", Bytes("inst\n1 ziphouse 0 0 0 0 0 0 0 1 -1\nend\n") },
        { "data/peds.ide", Bytes("peds\n3 ziponlyped bad\nend\n") },
        { "data/vehicles.ide", Bytes("cars\n400 ziponlycar bad\nend\n") },
        { "data/weapons.ide", Bytes("weap\n321 ziponlyweapon 50\nend\n") },
        { "data/water.dat", Bytes("processed\nold ZIP water\n") },
        { "data/carcols.dat", Bytes("col\n255,0,0\nend\n") },
        { "models/SPECIAL1.dff", Bytes("ZIP model") },
        { "textures/ziptexture.btx", RawBtx(32, 32) },
        { "data/timecyc.json", Bytes("ZIP lighting") }
    });
    Zip("zip/visuals.ZIP", {
        { "vehicles/CarReflectionMask.btx", RawBtx(32, 32) },
        { "lightmaps/window_LM.btx", RawBtx(32, 16) },
        { "models/forbidden.dff", Bytes("ZIP model") }
    });
    Zip("custom/img/unused.zip", { { "models/zipimg.dff", Bytes("ZIP model") } });
    Zip("custom/img/common.zip", { { "data/maps/ide/nested.ide", Bytes("wrong ZIP directory") } });
    Write("custom/old.ifp", ifp);
    Write("custom/old.col", Col("oldcollision"));
    Write("custom/maps/old.ide", Bytes("objs\n1 oldhouse bad 100 0\nend\n"));
    Write("custom/data/old.ipl", Bytes("inst\n1 oldhouse 0 0 0 0 0 0 0 1 -1\nend\n"));
    Write("common/data/config.dat", Bytes("IDE data/maps/test.ide\nIPL data/maps/test.ipl\n"));
    Write("common/data/peds.ide", Bytes("peds\n3 rootped bad\nend\n"));
    Write("common/data/vehicles.ide", Bytes("cars\n400 rootcar bad\nend\n"));
    Write("common/data/weapons.ide", Bytes("weap\n321 rootweapon 50\nend\n"));
    Write("common/data/water.dat", Bytes("processed\nroot water\n"));
    Write("common/data/carcols.dat", Bytes("col\n254,254,254\nend\n"));
    Write("common/data/maps/test.ide", Bytes("objs\n1 commonhouse bad 100 0\nend\n"));
    Write("common/data/maps/test.ipl", Bytes("inst\n1 commonhouse 0 0 0 0 0 0 0 1 -1\nend\n"));
    Write("common/data/timecyc.json", Bytes("{\"ambient\":999}"));

    CTxdStore::Initialise();
    CCustomModels::ResetImageMounts(); CCustomModels::MountImages();
    assert(images.size() == 4); // stock + two model IMG pairs + collision-only IMG
    assert(images[1].find("custom/img/area/extra.img") != std::string::npos);
    assert(images[2].find("custom/img/br_collision.img") != std::string::npos);
    assert(images[3].find("custom/img/map.img") != std::string::npos);
    assert(CCustomModels::IsActive());
    assert(CCustomModels::IsAutoMountedImage(1) && CCustomModels::IsAutoMountedImage(2) &&
           CCustomModels::IsAutoMountedImage(3));
    assert(!CCustomModels::IsAutoMountedImage(0));
    assert(CTxdStore::FindTxdSlot("r3") >= 0);
    assert(CTxdStore::FindTxdSlot("BASEONLY") >= 0);
    assert(CCustomModels::PairedImageTxd("HoUsE1") == 1); // DFF 2 + TXD 1
    assert(CCustomModels::PairedImageTxd("baseonly") == -1); // stock pair is not custom
    assert(CCustomModels::PairedImageTxd("rootonly") == -1);
    uint32 specialPos = 0, specialSize = 0;
    assert(CCustomModels::FindModelDffInImage("HoUsE1", specialPos, specialSize));
    assert(specialPos == (3u<<24 | 1u) && specialSize == 2);
    assert(CCustomModels::FindModelDffInImage("baseonly", specialPos, specialSize));
    assert(specialPos == 3 && specialSize == 1); // stock VC is still allowed
    assert(!CCustomModels::FindModelDffInImage("rootonly", specialPos, specialSize));
    assert(!CCustomModels::FindModelDffInImage("SPECIAL1", specialPos, specialSize));
    CCustomModels::MountImages(); assert(images.size() == 4); // idempotent
    assert(CCustomModels::HasModelFile("house1"));
    assert(CCustomModels::HasModelFile("baseonly"));
    assert(!CCustomModels::CanServe(0)); // DFF/TXD use the native IMG streamer
    assert(!CCustomModels::CanServe(STREAM_OFFSET_TXD));
    assert(CCustomModels::CanServe(STREAM_OFFSET_COL)); // IMG world.col still serves COLFILE
    assert(CCustomModels::Load(STREAM_OFFSET_COL)); // converted VC COLL reaches CColStore
    assert(!CCustomModels::CanServe(STREAM_OFFSET_COL + 1));
    assert(!CCustomModels::HasModelFile("rootonly"));
    assert(!CCustomModels::HasModelFile("SPECIAL1"));
    assert(!CCustomModels::HasModelFile("forbidden"));
    assert(!CCustomModels::HasModelFile("zipimg"));

    std::map<std::string, std::string> ide, ipl, cls, col;
    assert(CCustomModels::HasWorldFiles());
    CCustomModels::ForEachWorldFile(true, WorldFile, &ide);
    CCustomModels::ForEachWorldFile(false, WorldFile, &ipl);
    CCustomModels::ForEachBrCollision(Ced2, &cls);
    CCustomModels::ForEachGameCollision(Collision, &col);
    assert(ide.size() == 1 && ide.count("data/maps/ide/test.ide"));
    assert(ide.begin()->second.find("house1 r3 100") != std::string::npos);
    assert(ipl.size() == 2 && ipl.count("data/maps/level_events/test.ipl") &&
           ipl.count("data/maps/level_events/alternate.ipl"));
    // A CED2 marker is optional: native CLST records use the same parser.
    assert(cls.size() == 3 && cls["house1"] == "house1" && cls["house2"] == "house2" && cls["house6"] == "house6");
    assert(col.size() == 5 && col["house1"] == "house1" && col["house3"] == "house3" &&
           col["house4"] == "house4" && col["house5"] == "house5" &&
           col["house7"] == "house7");
    std::vector<uint8> selected;
    assert(CCustomModels::GetCollisionBlock("house1", selected));
    float radius = 0; std::memcpy(&radius, selected.data()+24, 4);
    assert(radius == 3);
    assert(CCustomModels::GetCollisionBlock("house2", selected));
    std::memcpy(&radius, selected.data()+24, 4);
    assert(radius == 2);
    assert(CCustomModels::GetCollisionBlock("house5", selected)); // mixed DFF/TXD/COL IMG
    assert(std::string((const char *)selected.data()) == "house5");
    assert(CCustomModels::GetCollisionBlock("house7", selected));
    assert(selected.size() == 84 && std::string((const char *)selected.data()) == "house7");
    assert(!CCustomModels::GetCollisionBlock("zipcollision", selected));
    assert(!CCustomModels::GetCollisionBlock("oldcollision", selected));
    assert(!CCustomModels::GetCollisionBlock("looseonly", selected));
    assert(!CCustomModels::GetCollisionBlock("loosecls", selected));
    assert(!CCustomModels::GetCollisionBlock("ignorednested", selected));
    assert(!CCustomModels::GetCollisionBlock("badOffset", selected));
    assert(CCustomModels::LoadAnimFileFromCustom("USERBANK.IFP", selected) && selected == ifp);
    assert(!CCustomModels::LoadAnimFileFromCustom("zipbank.ifp", selected));
    assert(CCustomModels::LoadAnimFileFromCustom("userbank_extra.ani", selected) && selected == ifp);
    assert(!CCustomModels::LoadAnimFileFromCustom("wrong.txt", selected));
    assert(!CCustomModels::LoadAnimFileFromCustom("old.ifp", selected));
    assert(!CCustomModels::LoadAnimFileFromCustom("bad.ifp", selected));
    bool fromCommon = true;
    assert(CCustomModels::ReadDataFile("data/timecyc.json", selected, &fromCommon));
    assert(!fromCommon && std::string(selected.begin(), selected.end()) == "{\"ambient\":1}");
    assert(!CCustomModels::ReadDataFile("data/carcols.dat", selected));
    assert(!CCustomModels::ReadDataFile("data/water.dat", selected));
    assert(!CCustomModels::ReadDataFile("data/features/ignored.ide", selected));
    assert(!CCustomModels::ReadDataFile("audio/ignored.ipl", selected));
    assert(!CCustomModels::ReadDataFile("../common/data/timecyc.json", selected));
    assert(std::remove("custom/data/timecyc.json") == 0);
    assert(!CCustomModels::ReadDataFile("data/timecyc.json", selected)); // no common/ or ZIP fallback

    Write("custom/active_ipl.txt", Bytes("data/maps/level_events/unknown.ipl\n"));
    ipl.clear(); CCustomModels::ForEachWorldFile(false, WorldFile, &ipl);
    assert(ipl.size() == 2); // old manifest path is ignored
    Write("custom/data/maps/active_ipl.txt", Bytes(
        "# select one real custom IPL (zip-only and old paths cannot activate)\n"
        " DATA\\Maps\\Level_Events\\test.IPL // selected\n"
        "data/maps/level_events/ziponly.ipl\n"));
    ipl.clear(); CCustomModels::ForEachWorldFile(false, WorldFile, &ipl);
    assert(ipl.size() == 1 && ipl.count("data/maps/level_events/test.ipl"));
    ide.clear(); CCustomModels::ForEachWorldFile(true, WorldFile, &ide);
    assert(ide.size() == 1); // manifest does not filter IDE
    Write("custom/data/maps/active_ipl.txt", Bytes("# intentionally empty\n"));
    ipl.clear(); CCustomModels::ForEachWorldFile(false, WorldFile, &ipl);
    assert(ipl.empty());
    assert(std::remove("custom/data/maps/active_ipl.txt") == 0);

    CCustomModels::Shutdown(); CTxdStore::Shutdown();
    assert(CCustomModels::PairedImageTxd("house1") == -1);
    assert(!CCustomModels::FindModelDffInImage("house1", specialPos, specialSize));

    // The single ZIP exception supplies map text and lighting, but no other
    // resource types. Canonical and maps/ alias paths must not double-load.
    Zip("custom/common.zip", {
        { "data/maps/ide/test.ide", Bytes("objs\n1 zip_duplicate bad 100 0\nend\n"), true },
        { "maps/ide/test.ide", Bytes("objs\n1 alias_duplicate bad 100 0\nend\n") },
        { "data/maps/ide/archive.ide", Bytes("objs\n9 archive_model r3 100 0\nend\n"), true },
        { "MAPS\\IDE\\alias.IDE", Bytes("objs\n8 alias_model r3 100 0\nend\n") },
        { "data/maps/ide/disabled.ide", Bytes("objs\n10 disabled_model r3 100 0\nend\n") },
        { "data/maps/ide/after_exit.ide", Bytes("objs\n11 after_exit_model r3 100 0\nend\n") },
        { "DATA\\PEDS.IDE", Bytes("peds\n24, WBDYG1, WBDYG1, CIVMALE, STAT_TOUGH_GUY, man, 170F, 1, man, 10, 11, PED_TYPE_GEN, VOICE_GEN, VOICE_GEN\nend\n"), true },
        { "data/vehicles.ide", Bytes("cars\n400, landstal, landstal, car, LANDSTAL, LANDSTK, null, normal, 7, 0, 0, -1, 0.75, 0.75, 0\nend\n"), true },
        { "data/misc.ide", Bytes("objs\n2 misc r3 100 0\nend\n") },
        { "DATA\\WEAPONS.IDE", Bytes("weap\n321, zip_weapon, 50\nend\n"), true },
        { "data/vehicle.ide", Bytes("cars\n400 singular bad\nend\n") },
        { "data/maps/level_events/test.ipl", Bytes("inst\n9 zip_duplicate 0 9 0 0 0 0 0 1 -1\nend\n"), true },
        { "maps/level_events/test.ipl", Bytes("inst\n9 alias_duplicate 0 9 0 0 0 0 0 1 -1\nend\n") },
        { "data/maps/level_events/zip_scene.ipl", Bytes("inst\n9 archive_model 0 3 0 0 0 0 0 1 -1\nend\n"), true },
        { "data/maps/level_events/disabled.ipl", Bytes("inst\n8 alias_model 0 8 0 0 0 0 0 1 -1\nend\n") },
        { "data/config.dat", Bytes("IDE DATA\\PEDS.IDE\n"
                                   "IDE DATA\\VEHICLES.IDE\n"
                                   "IDE data/maps/ide/test.ide\n"
                                   "IDE data/maps/ide/archive.ide\n"
                                   "IDE data/maps/ide/alias.ide\n"
                                   "#IDE data/maps/ide/disabled.ide\n"
                                   "IPL data/maps/level_events/test.ipl\n"
                                   "IPL data/maps/level_events/zip_scene.ipl\n"
                                   "#IPL data/maps/level_events/disabled.ipl\n"
                                   "EXIT\n"
                                   "IDE data/maps/ide/after_exit.ide\n"
                                   "IPL data/maps/level_events/disabled.ipl\n"), true },
        { "data/timecyc.json", Bytes("{\"ambient\":2}"), true },
        { "DATA/WATER.DAT", Bytes("processed\n"
            "-2800 2000 1 0 0 0 0  -2800 2100 1 0 0 0 0  "
            "-3000 2000 1 0 0 0 0  -3000 2100 1 0 0 0 0  1\n"), true },
        { "DATA\\CARCOLS.DAT", Bytes("col\n0,0,0 # black\n245,245,245 # white\nend\n"), true },
        { "data/features/ignored.ide", Bytes("ignored") },
        { "anim/zipbank.ifp", ifp },
        { "collision/zip.col", Col("zipcollision") },
        { "collision/zip.cls", Cls("zipced2") },
        { "models/zippaint.dff", Bytes("ZIP model") },
        { "models/zipmod.mod", Bytes("ZIP model") },
        { "textures/zippaint.btx", RawBtx(32, 32) },
        { "textures/zippaint.txd", Bytes("ZIP texture") },
        { "data/maps/ignored.bpc", Bytes("ZIP binary placements") },
        { "data/maps/../outside.ide", Bytes("traversal") },
        { "/data/maps/ide/absolute.ide", Bytes("absolute") },
        { "data/maps/ide/" + std::string(260, 'x') + ".ide", Bytes("too long") }
    });
    // The ZIP wins even if the loose map has a newer filesystem timestamp.
    struct stat zipStat;
    assert(stat("custom/common.zip", &zipStat) == 0);
    struct utimbuf newer = { zipStat.st_mtime + 3600, zipStat.st_mtime + 3600 };
    assert(utime("custom/data/maps/ide/test.ide", &newer) == 0);
    assert(utime("custom/data/maps/level_events/test.ipl", &newer) == 0);
    images.clear(); images.push_back("models/gta3.img");
    CTxdStore::Initialise(); CCustomModels::MountImages();
    assert(images.size() == 4 && CCustomModels::IsActive());
    ide.clear(); ipl.clear();
    CCustomModels::ForEachWorldFile(true, WorldFile, &ide);
    CCustomModels::ForEachWorldFile(false, WorldFile, &ipl);
    assert(ide.size() == 6 && ide.count("data/maps/ide/test.ide") &&
           ide.count("data/maps/ide/archive.ide") && ide.count("data/maps/ide/alias.ide") &&
           ide.count("data/peds.ide") && ide.count("data/vehicles.ide") &&
           ide.count("data/weapons.ide"));
    assert(!ide.count("data/misc.ide") && !ide.count("data/vehicle.ide") &&
           !ide.count("data/features/ignored.ide") &&
           !ide.count("data/maps/ide/disabled.ide") &&
           !ide.count("data/maps/ide/after_exit.ide"));
    std::vector<customworld::Model> actorModels;
    const std::string &pedIde = ide.at("data/peds.ide");
    customworld::Stats pedStats = customworld::ParseIde(
        (const unsigned char*)pedIde.data(), pedIde.size(),
        [&actorModels](const customworld::Model &m) { actorModels.push_back(m); });
    const std::string &vehicleIde = ide.at("data/vehicles.ide");
    customworld::Stats vehicleStats = customworld::ParseIde(
        (const unsigned char*)vehicleIde.data(), vehicleIde.size(),
        [&actorModels](const customworld::Model &m) { actorModels.push_back(m); });
    assert(pedStats.records == 1 && vehicleStats.records == 1 &&
           pedStats.rejected == 0 && vehicleStats.rejected == 0);
    assert(actorModels.size() == 2 && actorModels[0].kind == customworld::Model::PED &&
           actorModels[0].name == "WBDYG1" && actorModels[0].driveMask == 0x170F &&
           actorModels[1].kind == customworld::Model::VEHICLE &&
           actorModels[1].name == "landstal" && actorModels[1].subtype == "car");
    std::vector<customworld::Model> weaponModels;
    const std::string &weaponIde = ide.at("data/weapons.ide");
    customworld::Stats weaponStats = customworld::ParseIde(
        (const unsigned char*)weaponIde.data(), weaponIde.size(),
        [&weaponModels](const customworld::Model &m) { weaponModels.push_back(m); });
    assert(weaponStats.records == 1 && weaponStats.rejected == 0 &&
           weaponModels.size() == 1 && weaponModels[0].kind == customworld::Model::WEAPON &&
           weaponModels[0].name == "zip_weapon");
    assert(ide.at("data/maps/ide/test.ide").find("zip_duplicate") != std::string::npos);
    assert(ide.at("data/maps/ide/test.ide").find("alias_duplicate") == std::string::npos);
    assert(ipl.size() == 2 && ipl.count("data/maps/level_events/test.ipl") &&
           ipl.count("data/maps/level_events/zip_scene.ipl"));
    assert(ipl.at("data/maps/level_events/test.ipl").find("zip_duplicate") != std::string::npos);
    assert(ipl.at("data/maps/level_events/test.ipl").find("alias_duplicate") == std::string::npos);
    assert(!CCustomModels::HasModelFile("zippaint") && !CCustomModels::HasModelFile("zipmod"));
    assert(!CCustomModels::GetCollisionBlock("zipcollision", selected));
    assert(!CCustomModels::GetCollisionBlock("zipced2", selected));
    assert(!CCustomModels::LoadAnimFileFromCustom("zipbank.ifp", selected));
    assert(CCustomModels::ReadDataFile("data/carcols.dat", selected, &fromCommon) && fromCommon);
    std::vector<commoncarcols::RGB> palette;
    assert(commoncarcols::Parse(selected.data(), selected.size(), palette) &&
           palette.size() == 2 && palette[1].r == 245);
    assert(CCustomModels::ReadDataFile("data/water.dat", selected, &fromCommon) && fromCommon);
    std::vector<commonwater::Quad> quads;
    commonwater::Stats waterStats;
    assert(commonwater::Parse(selected.data(), selected.size(), quads, waterStats) &&
           waterStats.accepted == 1 && waterStats.invalid == 0);
    float waterHeight = 0;
    assert(commonwater::Sample(quads, -2900, 2050, waterHeight) && waterHeight == 1.0f);
    assert(CCustomModels::ReadDataFile("data/config.dat", selected, &fromCommon) && fromCommon);
    assert(CCustomModels::ReadDataFile("data/features/ignored.ide", selected, &fromCommon) && fromCommon);
    assert(!CCustomModels::ReadDataFile("audio/ignored.ipl", selected));
    assert(CCustomModels::ReadDataFile("data/timecyc.json", selected, &fromCommon));
    assert(fromCommon && std::string(selected.begin(), selected.end()) == "{\"ambient\":2}");
    Write("custom/data/timecyc.json", Bytes("{\"ambient\":3}"));
    assert(CCustomModels::ReadDataFile("data/timecyc.json", selected, &fromCommon));
    assert(fromCommon && std::string(selected.begin(), selected.end()) == "{\"ambient\":2}");
    assert(std::remove("custom/data/timecyc.json") == 0);

    Write("custom/data/maps/active_ipl.txt", Bytes(
        "data/maps/level_events/alternate.ipl\n"
        "data/maps/level_events/disabled.ipl\n"));
    ipl.clear(); CCustomModels::ForEachWorldFile(false, WorldFile, &ipl);
    assert(ipl.size() == 2 && ipl.count("data/maps/level_events/alternate.ipl") &&
           ipl.count("data/maps/level_events/disabled.ipl"));
    Write("custom/data/maps/active_ipl.txt", Bytes("# disable all custom IPLs\n"));
    ipl.clear(); CCustomModels::ForEachWorldFile(false, WorldFile, &ipl);
    assert(ipl.empty());
    assert(std::remove("custom/data/maps/active_ipl.txt") == 0);

    // An archive entry is still served if the shadowed loose file vanishes;
    // without any loose maps, ZIP-only installs still read config.dat.
    assert(std::remove("custom/data/maps/ide/test.ide") == 0);
    ide.clear(); CCustomModels::ForEachWorldFile(true, WorldFile, &ide);
    assert(ide.size() == 6 && ide.at("data/maps/ide/test.ide").find("zip_duplicate") != std::string::npos);
    assert(ide.count("data/peds.ide") && ide.count("data/vehicles.ide") && ide.count("data/weapons.ide"));
    CCustomModels::Shutdown(); CTxdStore::Shutdown();
    assert(std::rename("custom/data/maps", "custom/data/maps_off") == 0);
    images.clear(); images.push_back("models/gta3.img");
    CTxdStore::Initialise(); CCustomModels::MountImages();
    ide.clear(); ipl.clear();
    CCustomModels::ForEachWorldFile(true, WorldFile, &ide);
    CCustomModels::ForEachWorldFile(false, WorldFile, &ipl);
    assert(CCustomModels::HasWorldFiles() && ide.size() == 6 && ipl.size() == 2);
    assert(ide.count("data/peds.ide") && ide.count("data/vehicles.ide") && ide.count("data/weapons.ide"));
    assert(ide.at("data/maps/ide/test.ide").find("zip_duplicate") != std::string::npos);
    assert(ipl.at("data/maps/level_events/test.ipl").find("zip_duplicate") != std::string::npos);
    assert(CCustomModels::ReadDataFile("data/timecyc.json", selected, &fromCommon) && fromCommon);
    assert(CCustomModels::ReadDataFile("data/water.dat", selected, &fromCommon) && fromCommon);
    assert(CCustomModels::ReadDataFile("data/carcols.dat", selected, &fromCommon) && fromCommon);
    CCustomModels::Shutdown(); CTxdStore::Shutdown();

    // Without a config.dat selection, all ZIP IPLs remain eligible.
    Zip("custom/common.zip", {
        { "data/maps/ide/alone.ide", Bytes("objs\n1 alone r3 100 0\nend\n") },
        { "data/maps/a.ipl", Bytes("inst\n1 alone 0 0 0 0 0 0 0 1 -1\nend\n") },
        { "data/maps/b.ipl", Bytes("inst\n1 alone 0 1 0 0 0 0 0 1 -1\nend\n"), true }
    });
    assert(CCustomModels::HasWorldFiles()); // reinitialise after archive replacement
    ide.clear(); ipl.clear();
    CCustomModels::ForEachWorldFile(true, WorldFile, &ide);
    CCustomModels::ForEachWorldFile(false, WorldFile, &ipl);
    assert(ide.size() == 1 && ipl.size() == 2);
    assert(!CCustomModels::ReadDataFile("data/timecyc.json", selected)); // no stale ZIP entries
    assert(!CCustomModels::ReadDataFile("data/water.dat", selected));
    assert(!CCustomModels::ReadDataFile("data/carcols.dat", selected));
    CCustomModels::Shutdown(); CTxdStore::Shutdown();

    // Root ped/vehicle/weapon/misc IDEs work even without loose map files or IPLs,
    // while arbitrary root IDE files outside that allowlist remain ignored.
    Zip("custom/common.zip", {
        { "data/peds.ide", Bytes("peds\n3, ANDRE, ANDRE, CIVMALE, STAT_SENSIBLE_GUY, man, 0, 0, man, 1, 4, PED_TYPE_GEN, VOICE_GEN, VOICE_GEN\nend\n"), true },
        { "data/vehicles.ide", Bytes("cars\n400, landstal, landstal, car, LANDSTAL, LANDSTK, null, normal, 7, 0, 0, -1, 0.75, 0.75, 0\nend\n"), true },
        { "data/weapons.ide", Bytes("weap\n321, weapon_only, 50\nend\n"), true },
        { "data/misc.ide", Bytes("objs\n2 wheel_only r3 100 0\nend\n"), true },
        { "data/unwanted_root.ide", Bytes("objs\n1 unwanted bad 100 0\nend\n") }
    });
    assert(CCustomModels::HasWorldFiles());
    ide.clear(); ipl.clear();
    CCustomModels::ForEachWorldFile(true, WorldFile, &ide);
    CCustomModels::ForEachWorldFile(false, WorldFile, &ipl);
    assert(ide.size() == 4 && ide.count("data/peds.ide") && ide.count("data/vehicles.ide") &&
           ide.count("data/weapons.ide") && ide.count("data/misc.ide") && ipl.empty());
    CCustomModels::Shutdown(); CTxdStore::Shutdown();

    // A corrupt entry with a valid central directory must not mask the loose
    // IDE/IPL/lighting at the same path. ZIP-only corrupt maps are skipped.
    assert(std::rename("custom/data/maps_off", "custom/data/maps") == 0);
    Write("custom/data/maps/ide/test.ide", Bytes("objs\n1 loose_fallback r3 100 0\nend\n"));
    Write("custom/data/timecyc.json", Bytes("{\"ambient\":4}"));
    Zip("custom/common.zip", {
        { "data/maps/ide/test.ide", Bytes("objs\n1 corrupt_zip r3 100 0\nend\n"), true, true },
        { "data/maps/ide/zip_broken.ide", Bytes("objs\n2 corrupt_only r3 100 0\nend\n"), true, true },
        { "data/peds.ide", Bytes("peds\n3 corrupt_actor bad\nend\n"), true, true },
        { "data/weapons.ide", Bytes("weap\n321 corrupt_weapon 50\nend\n"), true, true },
        { "data/water.dat", Bytes("processed\ncorrupt water\n"), true, true },
        { "data/carcols.dat", Bytes("col\n50,60,70\nend\n"), true, true },
        { "data/maps/level_events/test.ipl", Bytes("inst\n1 corrupt_zip 0 9 0 0 0 0 0 1 -1\nend\n"), true, true },
        { "data/timecyc.json", Bytes("{\"ambient\":5}"), true, true },
        { "data/config.dat", Bytes("IPL data/maps/level_events/test.ipl\n") }
    });
    images.clear(); images.push_back("models/gta3.img");
    CTxdStore::Initialise(); CCustomModels::MountImages();
    ide.clear(); ipl.clear();
    CCustomModels::ForEachWorldFile(true, WorldFile, &ide);
    CCustomModels::ForEachWorldFile(false, WorldFile, &ipl);
    assert(ide.size() == 1 && !ide.count("data/peds.ide") && !ide.count("data/weapons.ide") &&
           ide.at("data/maps/ide/test.ide").find("loose_fallback") != std::string::npos);
    assert(ipl.size() == 1 && ipl.at("data/maps/level_events/test.ipl").find("house1") != std::string::npos);
    assert(CCustomModels::ReadDataFile("data/timecyc.json", selected, &fromCommon));
    assert(!fromCommon && std::string(selected.begin(), selected.end()) == "{\"ambient\":4}");
    assert(!CCustomModels::ReadDataFile("data/water.dat", selected, &fromCommon) && !fromCommon);
    assert(!CCustomModels::ReadDataFile("data/carcols.dat", selected, &fromCommon) && !fromCommon);
    CCustomModels::Shutdown(); CTxdStore::Shutdown();

    // With only unrelated ZIP and loose collision inputs, no world, animation,
    // collision, graphics, models or native-IMG replacements are selected.
    assert(std::rename("custom", "custom_off") == 0);
    MkDir("custom");
    Zip("custom/only.zip", {
        { "anim/zipbank.ifp", ifp },
        { "collision/zip.col", Col("zipcollision") },
        { "data/maps/zip.ide", Bytes("objs\n1 ziphouse bad 100 0\nend\n") },
        { "data/weapons.ide", Bytes("weap\n321 zipweapon 50\nend\n") },
        { "data/water.dat", Bytes("processed\nother ZIP water\n") },
        { "data/carcols.dat", Bytes("col\n1,2,3\nend\n") },
        { "data/timecyc.json", Bytes("ZIP lighting") }
    });
    MkDir("custom/collision");
    Write("custom/collision/world.col", Col("looseonly")); // alone must not activate custom
    images.clear(); images.push_back("models/gta3.img");
    CTxdStore::Initialise(); CCustomModels::MountImages();
    assert(images.size() == 1 && !CCustomModels::IsActive());
    assert(!CCustomModels::HasWorldFiles());
    assert(!CCustomModels::LoadAnimFileFromCustom("zipbank.ifp", selected));
    assert(!CCustomModels::GetCollisionBlock("zipcollision", selected));
    assert(!CCustomModels::GetCollisionBlock("looseonly", selected));
    assert(!CCustomModels::CanServe(STREAM_OFFSET_COL));
    assert(!CCustomModels::ReadDataFile("data/timecyc.json", selected));
    assert(!CCustomModels::ReadDataFile("data/water.dat", selected));
    assert(!CCustomModels::ReadDataFile("data/carcols.dat", selected));
    assert(!CCustomModels::HasModelFile("rootonly"));
    assert(CCustomModels::HasModelFile("baseonly")); // stock VC unaffected
    CCustomModels::Shutdown(); CTxdStore::Shutdown();

    // A ZIP with only the two data tables still activates their reader but
    // must not invent world files or begin reading unrelated ZIP entries.
    Zip("custom/common.zip", {
        { "data/water.dat", Bytes("processed\n"
            "20 0 2 0 0 0 0  20 10 2 0 0 0 0  "
            "0 0 2 0 0 0 0  0 10 2 0 0 0 0  1\n") },
        { "data/carcols.dat", Bytes("col\n2,3,4\nend\n") },
        { "data/weapon.dat", Bytes("$ PISTOL INSTANT_HIT 25 35 346 -1 2 colt45 17 25 0 0 0 1 0 1.0 1.0 6 17 7 6 17 7 99 3033\n") },
        { "data/lods.info", Bytes("43316,43326\n35621,35622,35623\n") },
        { "data/features/physics.json", Bytes("{\"ok\":1}") },
        { "audio/ignored.bin", Bytes("ignored") }
    });
    assert(CCustomModels::IsActive() && !CCustomModels::HasWorldFiles());
    assert(CCustomModels::ReadDataFile("data/water.dat", selected, &fromCommon) && fromCommon);
    assert(CCustomModels::ReadDataFile("data/carcols.dat", selected, &fromCommon) && fromCommon);
    assert(CCustomModels::ReadDataFile("data/weapon.dat", selected, &fromCommon) && fromCommon);
    assert(CCustomModels::ReadDataFile("data/lods.info", selected, &fromCommon) && fromCommon);
    assert(CCustomModels::ReadDataFile("data/features/physics.json", selected, &fromCommon) && fromCommon);
    assert(!CCustomModels::ReadDataFile("audio/ignored.bin", selected));
    CCustomModels::Shutdown();
    // Overlarge tables must not be inflated into the game: the entry cap for
    // water/palette/lods/weapon is lower than the generic 64 MiB map-file cap.
    Zip("custom/common.zip", {
        { "data/water.dat", Bytes(std::string(1024*1024+1, 'w')) },
        { "data/lods.info", Bytes(std::string(1024*1024+1, 'l')) },
        { "data/carcols.dat", Bytes(std::string(1024*1024+1, 'c')) },
        { "data/weapon.dat", Bytes(std::string(1024*1024+1, 'x')) }
    });
    assert(!CCustomModels::ReadDataFile("data/water.dat", selected));
    assert(!CCustomModels::ReadDataFile("data/lods.info", selected));
    assert(!CCustomModels::ReadDataFile("data/carcols.dat", selected));
    assert(!CCustomModels::ReadDataFile("data/weapon.dat", selected));
    CCustomModels::Shutdown();
    assert(std::remove("custom/common.zip") == 0);

    // Loose custom/data/lods.info fallback works when common.zip is absent.
    MkDir("custom/data");
    Write("custom/data/lods.info", Bytes("18849,18850\n"));
    assert(CCustomModels::ReadDataFile("data/lods.info", selected, &fromCommon) && !fromCommon);
    assert(std::remove("custom/data/lods.info") == 0);
    CCustomModels::Shutdown();

    // IMG-only directory: no IDE/IFP needed for valid user models.
    MkDir("custom/img");
    std::vector<uint8> onlyDir(2*32, 0);
    W32(onlyDir, 0, 1); W32(onlyDir, 4, 1);
    std::memcpy(onlyDir.data()+8, "imgonly.dff", 12);
    W32(onlyDir, 32, 2); W32(onlyDir, 36, 1);
    std::memcpy(onlyDir.data()+40, "imgonly.txd", 12);
    Write("custom/img/only.img", legacyImg); Write("custom/img/only.dir", onlyDir);
    images.clear(); images.push_back("models/gta3.img");
    CTxdStore::Initialise(); CCustomModels::MountImages();
    assert(images.size() == 2 && CCustomModels::IsActive());
    assert(CCustomModels::HasModelFile("imgonly") && CCustomModels::PairedImageTxd("imgonly") == 1);
    assert(!CCustomModels::HasWorldFiles() && !CCustomModels::HasModelFile("rootonly"));
    CCustomModels::Shutdown(); CTxdStore::Shutdown();

    // A collision-only IMG works even when no IDE, animation, DFF or TXD is
    // present. Resetting mounts must discard its offsets before a game restart.
    assert(std::rename("custom", "custom_models_off") == 0);
    MkDir("custom"); MkDir("custom/img");
    ImagePair("custom/img/br_collision", { { "world.col", Col("onlyIMG") } });
    images.clear(); images.push_back("models/gta3.img");
    CTxdStore::Initialise(); CCustomModels::MountImages();
    assert(images.size() == 2 && CCustomModels::IsActive());
    assert(!CCustomModels::HasWorldFiles() && !CCustomModels::HasModelFile("onlyIMG"));
    assert(CCustomModels::CanServe(STREAM_OFFSET_COL) && CCustomModels::Load(STREAM_OFFSET_COL));
    assert(CCustomModels::GetCollisionBlock("onlyIMG", selected));
    col.clear(); CCustomModels::ForEachGameCollision(Collision, &col);
    assert(col.size() == 1 && col["onlyimg"] == "onlyIMG");
    CCustomModels::ResetImageMounts();
    assert(!CCustomModels::IsActive() && !CCustomModels::CanServe(STREAM_OFFSET_COL));
    assert(!CCustomModels::GetCollisionBlock("onlyIMG", selected));
    images.clear(); images.push_back("models/gta3.img");
    CCustomModels::MountImages();
    assert(CCustomModels::IsActive() && CCustomModels::GetCollisionBlock("onlyIMG", selected));
    CCustomModels::Shutdown(); CTxdStore::Shutdown();

    // Desktop (no ANDROID define): common.bpc manifests mount mesh and TexDB
    // archives; entries can be extracted, collisions loaded and reopened.
    assert(std::rename("custom", "custom_collision_off") == 0);
    MkDir("custom"); MkDir("custom/zip");
    MkDir("custom/zip/mesh"); MkDir("custom/zip/textures");
    Zip("custom/zip/common.bpc", {
        { "data/config.dat", Bytes("CDIMAGE mesh/world.bpc\n") },
        { "data/texdb.dat", Bytes("TEXDB textures/roads\n") },
        { "data/lods.info", Bytes("bpc_model,bpc_lod\n") },
        { "data/carmods-legacy.dat", Bytes("mods\n400, wheel_gn1\nend\n") },
        { "data/particle.cfg", Bytes("SPARK 1 1 1\n;the end\n") },
        { "data/weapon.dat", Bytes("% colt45 0.25 0.12 0.2 0.05 12 27 12 27\nENDWEAPONDATA\n") },
        { "data/maps/bpc.ide", Bytes("objs\nend\n") }
    });
    Zip("custom/zip/mesh/world.bpc", {
        { "world.col", Col("bpcOnly") },
        { "bpc_model.dff", Bytes("indexed model fixture") }
    });
    Zip("custom/zip/textures/roads.astc.bpc", { { "bpc_tex.btx", RawBtx(4, 4) } });
    // Exercise the XOR-encrypted common archive with the real scanner as well.
    FILE *common = std::fopen("custom/zip/common.bpc", "rb");
    assert(common);
    std::fseek(common, 0, SEEK_END);
    std::vector<uint8> encrypted((size_t)std::ftell(common));
    std::rewind(common);
    assert(std::fread(encrypted.data(), 1, encrypted.size(), common) == encrypted.size());
    std::fclose(common);
    CustomZip::ApplyBpcXor(0, encrypted.data(), (uint32)encrypted.size());
    Write("custom/zip/common.bpc", encrypted);
    for(int pass = 0; pass < 2; ++pass) {
        images.clear(); images.push_back("models/gta3.img");
        CTxdStore::Initialise(); CCustomModels::MountImages();
        assert(CCustomModels::IsActive() && CCustomModels::HasWorldFiles());
        assert(CCustomModels::HasModelFile("bpc_model"));
        assert(CCustomModels::HasImageTxd("bpc_tex"));
        std::vector<uint8> config;
        assert(CCustomModels::ReadDataFile("data/lods.info", config));
        assert(config == Bytes("bpc_model,bpc_lod\n"));
        assert(CCustomModels::ReadCommonDataFile("data/carmods-legacy.dat", config) &&
               config == Bytes("mods\n400, wheel_gn1\nend\n"));
        assert(CCustomModels::ReadCommonDataFile("data/particle.cfg", config) &&
               config == Bytes("SPARK 1 1 1\n;the end\n"));
        assert(CCustomModels::ReadCommonDataFile("data/weapon.dat", config) &&
               config == Bytes("% colt45 0.25 0.12 0.2 0.05 12 27 12 27\nENDWEAPONDATA\n"));
        assert(CCustomModels::GetCollisionBlock("bpcOnly", selected));
        assert(CCustomModels::CanServe(STREAM_OFFSET_COL));
        assert(CCustomModels::Load(STREAM_OFFSET_COL));
        CCustomModels::Shutdown(); CTxdStore::Shutdown();
    }

    assert(chdir("..") == 0);
    RemoveTree(root);
    std::puts("custom layout: IMG/DIR + loose maps/anim + selective common.zip served; other ZIP and legacy paths rejected");
}
