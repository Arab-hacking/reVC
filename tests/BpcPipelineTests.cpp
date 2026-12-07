#include "../tools/custom-folder-verification/shim/common.h"
#include "BpcPipeline.h"
#include "BackgroundAssetQueue.h"
#include "CustomZip.h"
#include "brformats.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

static void Check(bool ok, const char *why)
{
	if(!ok){
		std::fprintf(stderr, "BpcPipelineTests FAILED: %s\n", why);
		std::abort();
	}
}

static void PutU16(std::vector<uint8_t> &b, uint16_t v)
{
	b.push_back((uint8_t)(v & 0xFFu));
	b.push_back((uint8_t)((v >> 8) & 0xFFu));
}

static void PutU32(std::vector<uint8_t> &b, uint32_t v)
{
	b.push_back((uint8_t)(v & 0xFFu));
	b.push_back((uint8_t)((v >> 8) & 0xFFu));
	b.push_back((uint8_t)((v >> 16) & 0xFFu));
	b.push_back((uint8_t)((v >> 24) & 0xFFu));
}

struct ZipTestItem {
	std::string name;
	std::vector<uint8_t> data;
	bool deflateStoredBlock;
};

// Builds an in-memory ZIP archive using stored (method 0) and/or RFC 1951 type-0
// raw deflate streams (method 8) so both stored and compressed .bpc paths run.
static std::vector<uint8_t> BuildSyntheticZip(const std::vector<ZipTestItem> &items)
{
	std::vector<uint8_t> zip;
	struct CdRec {
		std::string name;
		uint16_t method;
		uint32_t compSize;
		uint32_t uncompSize;
		uint32_t localOff;
	};
	std::vector<CdRec> cds;

	for(size_t i = 0; i < items.size(); i++){
		const ZipTestItem &it = items[i];
		std::vector<uint8_t> payload;
		uint16_t method = 0;
		if(it.deflateStoredBlock && it.data.size() <= 65535u){
			method = 8;
			uint16_t len = (uint16_t)it.data.size();
			uint16_t nlen = (uint16_t)~len;
			payload.push_back(0x01u); // BFINAL=1, BTYPE=00 (stored block inside deflate)
			PutU16(payload, len);
			PutU16(payload, nlen);
			payload.insert(payload.end(), it.data.begin(), it.data.end());
		}else{
			payload = it.data;
		}

		CdRec rec;
		rec.name = it.name;
		rec.method = method;
		rec.compSize = (uint32_t)payload.size();
		rec.uncompSize = (uint32_t)it.data.size();
		rec.localOff = (uint32_t)zip.size();
		cds.push_back(rec);

		PutU32(zip, 0x04034B50u);
		PutU16(zip, 20);
		PutU16(zip, 0);
		PutU16(zip, method);
		PutU16(zip, 0);
		PutU16(zip, 0);
		PutU32(zip, 0);
		PutU32(zip, rec.compSize);
		PutU32(zip, rec.uncompSize);
		PutU16(zip, (uint16_t)rec.name.size());
		PutU16(zip, 0);
		zip.insert(zip.end(), rec.name.begin(), rec.name.end());
		zip.insert(zip.end(), payload.begin(), payload.end());
	}

	uint32_t cdOff = (uint32_t)zip.size();
	for(size_t i = 0; i < cds.size(); i++){
		const CdRec &rec = cds[i];
		PutU32(zip, 0x02014B50u);
		PutU16(zip, 20);
		PutU16(zip, 20);
		PutU16(zip, 0);
		PutU16(zip, rec.method);
		PutU16(zip, 0);
		PutU16(zip, 0);
		PutU32(zip, 0);
		PutU32(zip, rec.compSize);
		PutU32(zip, rec.uncompSize);
		PutU16(zip, (uint16_t)rec.name.size());
		PutU16(zip, 0);
		PutU16(zip, 0);
		PutU16(zip, 0);
		PutU16(zip, 0);
		PutU32(zip, 0);
		PutU32(zip, rec.localOff);
		zip.insert(zip.end(), rec.name.begin(), rec.name.end());
	}
	uint32_t cdSize = (uint32_t)zip.size() - cdOff;

	PutU32(zip, 0x06054B50u);
	PutU16(zip, 0);
	PutU16(zip, 0);
	PutU16(zip, (uint16_t)cds.size());
	PutU16(zip, (uint16_t)cds.size());
	PutU32(zip, cdSize);
	PutU32(zip, cdOff);
	PutU16(zip, 0);
	return zip;
}

static void TestVirtualBpcAddressing(void)
{
	uint32_t a0 = bpcpipeline::MakeBpcAddr(0, 0);
	Check(bpcpipeline::IsValidBpcAddr(a0), "archive 0 entry 0 valid");
	Check(bpcpipeline::BpcAddrArchive(a0) == 0 && bpcpipeline::BpcAddrEntry(a0) == 0, "decode 0:0");

	uint32_t aMax = bpcpipeline::MakeBpcAddr(254, 0x00ABCDEFu);
	Check(bpcpipeline::IsValidBpcAddr(aMax), "archive 254 valid");
	Check(bpcpipeline::BpcAddrArchive(aMax) == 254, "decode archive 254");
	Check(bpcpipeline::BpcAddrEntry(aMax) == 0x00ABCDEFu, "decode entry 0xABCDEF");

	Check(!bpcpipeline::IsValidBpcAddr(bpcpipeline::BPC_ADDR_INVALID), "0xFFFFFFFF invalid");
	Check(bpcpipeline::MakeBpcAddr(255, 1) == bpcpipeline::BPC_ADDR_INVALID, "archive 255 reserved");
	Check(bpcpipeline::MakeBpcAddr(1, 0x01000000u) == bpcpipeline::BPC_ADDR_INVALID, "24-bit entry overflow rejected");
}

static void TestManifestParsersAndPathCandidates(void)
{
	const char *configText =
		"# Android BR startup manifest\r\n"
		"CDIMAGE mesh\\world_0.bpc\r\n"
		"CDIMAGE mesh\\cars_br.bpc ; inline comment\r\n"
		"CDIMAGE mesh/world_0.bpc\r\n"
		"CDIMAGE ../evil.bpc\r\n"
		"CDIMAGE models/gta3.img\r\n"
		"IDE data\\maps\\city\\center.ide\r\n"
		"EXIT\r\n"
		"CDIMAGE mesh\\after_exit.bpc\r\n";

	std::vector<std::string> cds = bpcpipeline::ParseConfigCdImages(configText, std::strlen(configText));
	Check(cds.size() == 2, "expected 2 deduplicated valid .bpc CDIMAGE entries");
	Check(cds[0] == "mesh/world_0.bpc", "first CDIMAGE normalized");
	Check(cds[1] == "mesh/cars_br.bpc", "second CDIMAGE normalized");

	std::vector<std::string> meshCands = bpcpipeline::BuildCdImageCandidates("custom", cds[0]);
	Check(!meshCands.empty() && meshCands[0] == "custom/zip/mesh/world_0.bpc",
		"primary CDIMAGE candidate points to custom/zip/mesh/world_0.bpc");

	// Exact sample lines matching user's data/texdb.dat
	const char *texdbText =
		"TEXDB text\n"
		"TEXDB textures/BugFix\n"
		"TEXDB textures/Characters\n"
		"TEXDB textures/Roads3-0\n"
		"TEXDB textures/interiors0-9\n"
		"TEXDB textures/Characters.astc.bpc\n"
		"TEXDB textures/Roads3-0.astc.bpc.tmb\n"
		"TEXDB ../outside\n";

	std::vector<std::string> tdbs = bpcpipeline::ParseTexDbManifest(texdbText, std::strlen(texdbText));
	Check(tdbs.size() == 5, "expected 5 deduplicated valid TEXDB entries");
	Check(tdbs[0] == "text", "bare TEXDB text preserved");
	Check(tdbs[2] == "textures/Characters", "TEXDB textures/Characters preserved");
	Check(tdbs[4] == "textures/interiors0-9", "TEXDB textures/interiors0-9 preserved");

	std::vector<std::string> bareBpc = bpcpipeline::BuildTexDbBpcCandidates("custom", tdbs[0]);
	Check(bareBpc.size() >= 2 &&
	      bareBpc[0] == "custom/zip/textures/text.astc.bpc" &&
	      bareBpc[1] == "custom/zip/text.astc.bpc",
		"bare TEXDB resolves textures/text.astc.bpc and text.astc.bpc");

	std::vector<std::string> charBpc = bpcpipeline::BuildTexDbBpcCandidates("custom", tdbs[2]);
	Check(!charBpc.empty() && charBpc[0] == "custom/zip/textures/Characters.astc.bpc",
		"TEXDB textures/Characters resolves to custom/zip/textures/Characters.astc.bpc");

	std::vector<std::string> charTmb = bpcpipeline::BuildTexDbTmbCandidates("custom", tdbs[2]);
	Check(charTmb.size() >= 4 &&
	      charTmb[0] == "custom/zip/textures/Characters.astc.bpc.tmb" &&
	      charTmb[1] == "custom/zip/textures/Characters.bpc.tmb" &&
	      charTmb[2] == "custom/zip/textures/Characters.tmb" &&
	      charTmb[3] == "custom/zip/textures/Characters.astc.tmb",
		"TEXDB companion .tmb prioritizes <db>.astc.bpc.tmb with .bpc.tmb/.tmb/.astc.tmb fallbacks");

	// Game-root layout: the packs sit directly in the root (./textures/...),
	// with no zip/ segment. Regression test: these candidates were missing
	// entirely, so every TEXDB archive reported "not found" and the world
	// rendered without any BR textures.
	std::vector<std::string> rootBpc = bpcpipeline::BuildTexDbBpcCandidates(".", tdbs[2]);
	bool hasRootBpc = false;
	for(size_t i = 0; i < rootBpc.size(); i++)
		if(rootBpc[i] == "./textures/Characters.astc.bpc") hasRootBpc = true;
	Check(hasRootBpc, "game-root TEXDB candidates include ./textures/<db>.astc.bpc");

	std::vector<std::string> rootTmb = bpcpipeline::BuildTexDbTmbCandidates(".", tdbs[2]);
	bool hasRootTmb = false;
	for(size_t i = 0; i < rootTmb.size(); i++)
		if(rootTmb[i] == "./textures/Characters.astc.bpc.tmb") hasRootTmb = true;
	Check(hasRootTmb, "game-root TEXDB candidates include ./textures/<db>.astc.bpc.tmb");
}

static void TestXorCommonBpcAndConcurrentPread(void)
{
	std::vector<ZipTestItem> items(3);
	items[0].name = "data/config.dat";
	const char *cfg = "CDIMAGE mesh\\world_0.bpc\n";
	items[0].data.assign((const uint8_t*)cfg, (const uint8_t*)cfg + std::strlen(cfg));
	items[0].deflateStoredBlock = false;

	items[1].name = "data/texdb.dat";
	const char *tdb = "TEXDB textures/Roads3-0\n";
	items[1].data.assign((const uint8_t*)tdb, (const uint8_t*)tdb + std::strlen(tdb));
	items[1].deflateStoredBlock = true;

	items[2].name = "data/lods.info";
	items[2].data.resize(4099);
	for(size_t i = 0; i < items[2].data.size(); i++)
		items[2].data[i] = (uint8_t)((i * 37u + 11u) & 0xFFu);
	items[2].deflateStoredBlock = true;

	std::vector<uint8_t> plainZip = BuildSyntheticZip(items);
	std::vector<uint8_t> xorBpc = plainZip;
	// Encrypt in odd-sized chunks to verify arbitrary-offset cyclic 20-byte XOR key continuity.
	size_t off = 0;
	while(off < xorBpc.size()){
		size_t chunk = std::min<size_t>(13u, xorBpc.size() - off);
		CustomZip::ApplyBpcXor((uint64)off, xorBpc.data() + off, (uint32)chunk);
		off += chunk;
	}

	const char *xorPath = "test_common_xor.bpc";
	const char *plainPath = "test_mesh_plain.bpc";
	{
		FILE *f = std::fopen(xorPath, "wb");
		Check(f != nullptr && std::fwrite(xorBpc.data(), 1, xorBpc.size(), f) == xorBpc.size(), "write xor bpc");
		std::fclose(f);

		f = std::fopen(plainPath, "wb");
		Check(f != nullptr && std::fwrite(plainZip.data(), 1, plainZip.size(), f) == plainZip.size(), "write plain bpc");
		std::fclose(f);
	}

	CustomZip zReject;
	Check(!zReject.Open(xorPath, false), "encrypted common.bpc must not open when allowXor=false");

	CustomZip zXor;
	Check(zXor.Open(xorPath, true), "encrypted common.bpc opens when allowXor=true");
	Check(zXor.IsXorEncrypted(), "encrypted common.bpc detected as XOR");
	Check(zXor.GetNumEntries() == 3, "3 entries indexed in common.bpc");

	CustomZip zPlain;
	Check(zPlain.Open(plainPath, true), "plain .bpc opens when allowXor=true");
	Check(!zPlain.IsXorEncrypted(), "plain .bpc detected as unencrypted ZIP");

	// Multi-threaded concurrent Extract stress test on the same CustomZip instance
	std::atomic<bool> okAll(true);
	std::vector<std::thread> threads;
	for(int t = 0; t < 4; t++){
		threads.emplace_back([&zXor, &items, &okAll, t]{
			for(int iter = 0; iter < 50; iter++){
				int idx = (t + iter) % 3;
				std::vector<uint8_t> out(items[idx].data.size());
				if(!zXor.Extract(idx, out.data(), (uint32)out.size()) || out != items[idx].data){
					okAll.store(false);
					return;
				}
			}
		});
	}
	for(size_t t = 0; t < threads.size(); t++)
		threads[t].join();
	Check(okAll.load(), "concurrent multi-threaded Extract from XOR .bpc matched byte-for-byte");

	zXor.Close();
	zPlain.Close();
	std::remove(xorPath);
	std::remove(plainPath);
}

static void TeaEncryptBlock8Rounds(uint32_t &v0, uint32_t &v1, const uint32_t k[4])
{
	uint32_t sum = 0;
	for(int r = 0; r < 8; r++){
		sum += 0x9E3779B9u;
		v0 += ((v1 << 4) + k[0]) ^ (v1 + sum) ^ ((v1 >> 5) + k[1]);
		v1 += ((v0 << 4) + k[2]) ^ (v0 + sum) ^ ((v0 >> 5) + k[3]);
	}
}

static void TestClientCatalogueOrder(void)
{
	// The original client's ZipFS_GetEntries drops directories and sorts
	// the catalogue case-insensitively; MountBpcArchive applies that order
	// to every .bpc so entry indices match the client's cdPos packing.
	std::vector<ZipTestItem> items(5);
	items[0].name = "zeta/last.mod";   items[0].data = { 'Z' };
	items[1].name = "zeta/";           items[1].data = {};
	items[2].name = "alpha/first.mod"; items[2].data = { 'A' };
	items[3].name = "Alpha/second.mod"; items[3].data = { 'B' };
	items[4].name = "mid.mod";         items[4].data = { 'M' };
	std::vector<uint8_t> zipBytes = BuildSyntheticZip(items);

	const char *path = "test_catalogue_order.bpc";
	FILE *f = std::fopen(path, "wb");
	Check(f != nullptr && std::fwrite(zipBytes.data(), 1, zipBytes.size(), f) == zipBytes.size(), "write catalogue zip");
	std::fclose(f);

	CustomZip zip;
	Check(zip.Open(path, false), "catalogue zip opens");
	Check(zip.GetNumEntries() == 5, "plain Open keeps central-directory order and entries");
	Check(std::strcmp(zip.GetEntry(0)->name, "zeta/last.mod") == 0, "unsorted catalogue is untouched");

	zip.SortCatalogueLikeClient();
	Check(zip.GetNumEntries() == 4, "directory entry dropped like in the client");
	Check(std::strcmp(zip.GetEntry(0)->name, "alpha/first.mod") == 0, "sorted[0] = alpha/first.mod");
	Check(std::strcmp(zip.GetEntry(1)->name, "Alpha/second.mod") == 0, "sorted[1] = Alpha/second.mod (case-insensitive)");
	Check(std::strcmp(zip.GetEntry(2)->name, "mid.mod") == 0, "sorted[2] = mid.mod");
	Check(std::strcmp(zip.GetEntry(3)->name, "zeta/last.mod") == 0, "sorted[3] = zeta/last.mod");

	uint8_t out[1];
	Check(zip.Extract(0, out, 1) && out[0] == 'A', "extract by sorted index 0");
	Check(zip.Extract(3, out, 1) && out[0] == 'Z', "extract by sorted index 3");
	std::remove(path);
}

static void TestModPartialHeadTeaDecrypt(void)
{
	// Construct a payload > 0x800 bytes where ONLY the first 1 * 0x800 block is TEA-encrypted
	// and the tail after 0x800 remains plain bytes, matching STARTUP_PIPELINE.md section 2.2.
	std::vector<uint8_t> expected(0x1000, 0);
	// Minimal RW Clump header at offset 0 of payload
	uint32_t clumpId = br::rwCLUMP, clumpSz = 12, libId = br::SA_LIBID;
	uint32_t structId = br::rwSTRUCT, structSz = 0;
	std::memcpy(&expected[0], &clumpId, 4);
	std::memcpy(&expected[4], &clumpSz, 4);
	std::memcpy(&expected[8], &libId, 4);
	std::memcpy(&expected[12], &structId, 4);
	std::memcpy(&expected[16], &structSz, 4);
	std::memcpy(&expected[20], &libId, 4);
	for(size_t i = 24; i < expected.size(); i++)
		expected[i] = (uint8_t)((i * 19u + 3u) & 0xFFu);

	uint32_t key[4];
	for(int i = 0; i < 4; i++)
		key[i] = br::ror32(br::MOD_KEY_RAW[i] ^ 0x12913AFBu, 19);

	std::vector<uint8_t> mod(br::MOD_HDR + expected.size(), 0);
	uint32_t magic = br::MOD_MAGIC;
	uint32_t origLen = (uint32_t)expected.size();
	uint32_t nBlocks = 1; // encrypt ONLY the first 0x800 bytes!
	std::memcpy(&mod[0], &magic, 4);
	std::memcpy(&mod[4], &origLen, 4);
	std::memcpy(&mod[8], &nBlocks, 4);
	std::memcpy(&mod[br::MOD_HDR], expected.data(), expected.size());

	for(size_t off = 0; off < 0x800u; off += 8u){
		uint32_t v0 = br::rd32(&mod[br::MOD_HDR + off]);
		uint32_t v1 = br::rd32(&mod[br::MOD_HDR + off + 4]);
		TeaEncryptBlock8Rounds(v0, v1, key);
		br::wr32(&mod[br::MOD_HDR + off], v0);
		br::wr32(&mod[br::MOD_HDR + off + 4], v1);
	}

	uint32_t decLen = br::decryptModInplace(mod.data(), (uint32_t)mod.size());
	Check(decLen == expected.size(), "partial head TEA .mod decrypted in place");
	mod.resize(decLen);
	Check(mod == expected, "head 0x800 decrypted and unencrypted tail preserved verbatim");
}

static std::vector<uint8_t> MakeSyntheticBtx(
	uint32_t rfmt, uint32_t glType, uint32_t glFormat, uint32_t glInternal,
	uint32_t w, uint32_t h, const std::vector<std::vector<uint8_t> > &mips)
{
	static const uint8_t kKtxMagic[12] = {
		0xAB, 0x4B, 0x54, 0x58, 0x20, 0x31, 0x31, 0xBB, 0x0D, 0x0A, 0x1A, 0x0A
	};
	std::vector<uint8_t> b;
	PutU32(b, rfmt);
	b.insert(b.end(), kKtxMagic, kKtxMagic + 12);
	PutU32(b, 0x04030201u);             // endianness
	PutU32(b, glType);                  // glType
	PutU32(b, glType ? 1u : 1u);        // glTypeSize
	PutU32(b, glFormat);                // glFormat
	PutU32(b, glInternal);              // glInternalFormat
	PutU32(b, glFormat ? glFormat : 0x1908u); // glBaseInternalFormat
	PutU32(b, w);                       // pixelWidth
	PutU32(b, h);                       // pixelHeight
	PutU32(b, 0);                       // pixelDepth
	PutU32(b, 0);                       // numberOfArrayElements
	PutU32(b, 1);                       // numberOfFaces
	PutU32(b, (uint32_t)mips.size());   // numberOfMipmapLevels
	PutU32(b, 0);                       // bytesOfKeyValueData
	for(size_t i = 0; i < mips.size(); i++){
		PutU32(b, (uint32_t)mips[i].size());
		b.insert(b.end(), mips[i].begin(), mips[i].end());
		while((b.size() - 4u) & 3u)
			b.push_back(0);
	}
	return b;
}

static void TestDirectGpuBtxKtxParser(void)
{
	// Original-client semantics (TextureDatabase/TinyKtx): the parser trusts
	// the KTX header's glInternalFormat verbatim and takes hasAlpha ONLY
	// from btxFlags bit 0x02; compressed blocks are never inspected.

	// 1. Header declares 0x93D4 (sRGB ASTC 6x6). The client would upload
	//    with the header format; reVC maps sRGB ASTC to its linear twin
	//    (no sRGB framebuffer), i.e. 0x93B4. btxFlags=1 -> no alpha bit.
	uint8_t opaqueVoidExtent[16] = {
		0xFC, 0xFD, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
		0x80, 0x80, 0x40, 0x40, 0x20, 0x20, 0xFF, 0xFF
	};
	std::vector<uint8_t> astcMip0(64, 0), astcMip1(16, 0);
	for(int i = 0; i < 4; i++)
		std::memcpy(&astcMip0[i * 16], opaqueVoidExtent, 16);
	std::memcpy(&astcMip1[0], opaqueVoidExtent, 16);

	std::vector<uint8_t> astcBtx = MakeSyntheticBtx(
		1u, 0u, 0u, 0x93D4u, 8u, 8u, { astcMip0, astcMip1 });

	bpcpipeline::BtxKtxGpuInfo info;
	std::string err;
	Check(bpcpipeline::ParseBtxKtxGpu(astcBtx.data(), astcBtx.size(), info, &err), err.c_str());
	Check(info.isCompressed && info.isAstc, "parsed as compressed ASTC");
	Check(info.btxFlags == 1u, "btxFlags prefix preserved");
	Check(info.blockW == 6 && info.blockH == 6, "ASTC block footprint taken from glInternalFormat (6x6), not from level sizes");
	Check(info.glInternalFormat == 0x93B4u,
		"sRGB ASTC 6x6 header mapped to linear 0x93B4 for the non-sRGB reVC pipeline");
	Check(info.headerWasSrgb, "recorded original sRGB ASTC header flag");
	Check(!info.hasAlpha, "btxFlags bit 0x02 clear -> hasAlpha=false regardless of block content");
	Check(info.hasMips, "two kept levels -> hasMips=true");
	Check(info.mips.size() == 2 && info.mips[0].byteSize == 64u && info.mips[1].byteSize == 16u,
		"both ASTC mip slices indexed with stored imageSize for glCompressedTexImage2D");

	// Same payload, btxFlags bit 0x02 set -> hasAlpha=true without probing.
	std::vector<uint8_t> alphaAstcBtx = MakeSyntheticBtx(
		3u, 0u, 0u, 0x93B0u, 8u, 8u, { astcMip0, astcMip1 });
	Check(bpcpipeline::ParseBtxKtxGpu(alphaAstcBtx.data(), alphaAstcBtx.size(), info, &err) && info.hasAlpha,
		"btxFlags bit 0x02 set -> hasAlpha=true");

	// Flags with bits 0x0C set but no alpha bit on an ASTC payload: the
	// client takes the UNCOMPRESSED path purely from btxFlags, and the
	// header's glType (0) is then invalid -> parse must fail.
	std::vector<uint8_t> wrongPathBtx = MakeSyntheticBtx(
		0x08u, 0u, 0u, 0x93B0u, 8u, 8u, { astcMip0, astcMip1 });
	Check(!bpcpipeline::ParseBtxKtxGpu(wrongPathBtx.data(), wrongPathBtx.size(), info, &err),
		"btxFlags 0x0C set forces uncompressed path (glType 0 rejected)");

	// 2. ETC2 compressed (0x9278 = RGBA8_ETC2_EAC): accepted verbatim like
	//    the client; 4x4 blocks of 16 bytes, 8x8 -> 4 blocks = 64 bytes.
	std::vector<uint8_t> etc2Btx = MakeSyntheticBtx(
		0u, 0u, 0u, 0x9278u, 8u, 8u, { astcMip0, astcMip1 });
	Check(bpcpipeline::ParseBtxKtxGpu(etc2Btx.data(), etc2Btx.size(), info, &err), "ETC2 KTX1 parsed");
	Check(info.isCompressed && !info.isAstc && info.glInternalFormat == 0x9278u &&
	      info.blockW == 4 && info.blockH == 4 && info.mips.size() == 2,
		"ETC2 internal format kept verbatim with 4x4 blocks");

	// 3. Mip policy: keepMips=false collapses to one level; loadTopMip=false
	//    drops the top level (dims halved) and uploads starting at level 1.
	Check(bpcpipeline::ParseBtxKtxGpu(astcBtx.data(), astcBtx.size(), info, &err, true, false),
		"keepMips=false parse");
	Check(info.mips.size() == 1 && !info.hasMips && info.width == 8u,
		"keepMips=false keeps only level 0 at full size");
	Check(bpcpipeline::ParseBtxKtxGpu(astcBtx.data(), astcBtx.size(), info, &err, false, true),
		"loadTopMip=false parse");
	// Client quirk: skip is computed from the post-policy level count, so
	// dropping the top mip of a 2-level file leaves mips==1 -> skip==0 and
	// level 0 is uploaded into the halved raster.
	Check(info.mips.size() == 1 && info.width == 4u && info.height == 4u && info.mips[0].byteSize == 64u,
		"loadTopMip=false on 2-level file uploads level 0 at halved size (client quirk)");
	// With 3 stored levels the same policy uploads levels 1..2 at halved size.
	std::vector<uint8_t> astcMip2(16, 0);
	std::memcpy(&astcMip2[0], opaqueVoidExtent, 16);
	std::vector<uint8_t> astc3Btx = MakeSyntheticBtx(
		1u, 0u, 0u, 0x93D4u, 8u, 8u, { astcMip0, astcMip1, astcMip2 });
	Check(bpcpipeline::ParseBtxKtxGpu(astc3Btx.data(), astc3Btx.size(), info, &err, false, true),
		"loadTopMip=false 3-level parse");
	Check(info.mips.size() == 2 && info.hasMips && info.width == 4u &&
	      info.mips[0].byteSize == 16u && info.mips[1].byteSize == 16u,
		"loadTopMip=false on 3-level file uploads stored levels 1..2");

	// 4. Uncompressed RGB8 (btxFlags 0x08: uncompressed, no alpha) with
	//    4-byte KTX row alignment on odd width (3x2: rowBytes=9, pitch=12).
	std::vector<uint8_t> rgbMip0(24, 0xAAu);
	std::vector<uint8_t> rgbBtx = MakeSyntheticBtx(
		0x08u, bpcpipeline::BTX_GL_UNSIGNED_BYTE, bpcpipeline::BTX_GL_RGB, bpcpipeline::BTX_GL_RGB8,
		3u, 2u, { rgbMip0 });
	Check(bpcpipeline::ParseBtxKtxGpu(rgbBtx.data(), rgbBtx.size(), info, &err), "RGB8 KTX1 parsed");
	Check(!info.isCompressed && info.bpp == 3 && !info.hasAlpha, "RGB8 bpp=3 hasAlpha=false");
	Check(info.mips.size() == 1 && info.mips[0].unpackAlignment == 4 && info.mips[0].byteSize == 24u,
		"RGB8 KTX 4-byte row alignment preserved");

	// 5. Uncompressed RGBA4444, btxFlags 0x0A (uncompressed + alpha).
	std::vector<uint8_t> rgba4444Mip0(4 * 4 * 2, 0xFFu);
	std::vector<uint8_t> rgba4444Btx = MakeSyntheticBtx(
		0x0Au, bpcpipeline::BTX_GL_UNSIGNED_SHORT_4_4_4_4, bpcpipeline::BTX_GL_RGBA, bpcpipeline::BTX_GL_RGBA4,
		4u, 4u, { rgba4444Mip0 });
	Check(bpcpipeline::ParseBtxKtxGpu(rgba4444Btx.data(), rgba4444Btx.size(), info, &err), "RGBA4444 KTX1 parsed");
	Check(!info.isCompressed && info.glInternalFormat == bpcpipeline::BTX_GL_RGBA4 && info.hasAlpha,
		"RGBA4444 with btxFlags 0x0A hasAlpha=true");
}

static void TestMultiWorkerQueueAndFreezeMonitor(void)
{
	customcache::BackgroundAssetQueue<int> pool(64, 32, 3);
	std::atomic<int> ran(0);
	for(int i = 0; i < 24; i++){
		char key[32];
		std::snprintf(key, sizeof(key), "job:%d", i);
		Check(pool.Schedule(key, [i, &ran]{
			ran.fetch_add(1);
			return std::make_shared<int>(i * 10);
		}, (i % 4) == 0), "schedule on 3-worker pool");
	}
	int popped = 0;
	while(popped < 24){
		customcache::BackgroundAssetQueue<int>::Completed c;
		if(pool.Pop(c)){
			Check(c.value != nullptr, "multi-worker result non-null");
			popped++;
		}else{
			pool.WaitForResult();
		}
	}
	Check(ran.load() == 24, "all 24 jobs executed across worker pool");
	pool.Stop();

	bpcpipeline::BpcFreezeMonitor mon(2500ull, 12000ull);
	mon.BeginFrame();
	Check(mon.HasFrameBudget(), "fresh frame has budget");
	Check(!mon.RecordMainThreadWork("road_01", 1800ull), "1.8 ms is not a spike");
	Check(mon.HasFrameBudget(), "still under 2.5 ms budget");
	Check(!mon.RecordMainThreadWork("road_02", 900ull), "0.9 ms is not a spike");
	Check(!mon.HasFrameBudget(), "2.7 ms total exceeds 2.5 ms frame budget");
	mon.BeginFrame();
	Check(mon.HasFrameBudget(), "BeginFrame resets per-frame budget");
	Check(mon.RecordMainThreadWork("huge_building", 14500ull), "14.5 ms triggers spike log");
	Check(mon.TotalSpikes() == 1 && mon.SlowestAsset() == "huge_building", "FreezeMonitor tracked slowest asset");
}

static std::vector<uint8_t> WrapRwChunkTest(uint32_t type, const std::vector<uint8_t> &payload, uint32_t ver = 0x1803FFFFu)
{
	std::vector<uint8_t> out;
	PutU32(out, type);
	PutU32(out, (uint32_t)payload.size());
	PutU32(out, ver);
	out.insert(out.end(), payload.begin(), payload.end());
	return out;
}

static void AppendBytes(std::vector<uint8_t> &dst, const std::vector<uint8_t> &src)
{
	dst.insert(dst.end(), src.begin(), src.end());
}

static std::vector<uint8_t> BuildMultiGeomMeshOnlyDff(uint32_t badVertIdx)
{
	const uint32_t ver = 0x1803FFFFu;
	// FrameList with 2 frames
	std::vector<uint8_t> flStruct;
	PutU32(flStruct, 2u);
	for(int f = 0; f < 2; f++){
		float mat[12] = { 1,0,0, 0,1,0, 0,0,1, 0,0,0 };
		const uint8_t *mp = (const uint8_t*)mat;
		flStruct.insert(flStruct.end(), mp, mp + sizeof(mat));
		PutU32(flStruct, (f == 0) ? 0xFFFFFFFFu : 0u);
		PutU32(flStruct, 0u);
	}
	std::vector<uint8_t> frameListBody = WrapRwChunkTest(0x0001u, flStruct, ver);
	AppendBytes(frameListBody, WrapRwChunkTest(0x0003u, std::vector<uint8_t>(), ver));
	AppendBytes(frameListBody, WrapRwChunkTest(0x0003u, std::vector<uint8_t>(), ver));
	std::vector<uint8_t> frameList = WrapRwChunkTest(0x000Eu, frameListBody, ver);

	// MaterialList with 2 materials (reused)
	auto makeMat = [&]() -> std::vector<uint8_t> {
		std::vector<uint8_t> ms;
		PutU32(ms, 0u);
		ms.push_back(255); ms.push_back(255); ms.push_back(255); ms.push_back(255);
		PutU32(ms, 0u);
		PutU32(ms, 0u);
		float surf[3] = { 1.0f, 0.0f, 1.0f };
		const uint8_t *sp = (const uint8_t*)surf;
		ms.insert(ms.end(), sp, sp + sizeof(surf));
		std::vector<uint8_t> mb = WrapRwChunkTest(0x0001u, ms, ver);
		AppendBytes(mb, WrapRwChunkTest(0x0003u, std::vector<uint8_t>(), ver));
		return WrapRwChunkTest(0x0007u, mb, ver);
	};

	// Geometry 0: 0-vert, 0-tri helper/dummy geometry (as found in multi-atomic SA vehicles/props)
	std::vector<uint8_t> g0s;
	PutU32(g0s, 0u); PutU32(g0s, 0u); PutU32(g0s, 0u); PutU32(g0s, 1u);
	float bs0[4] = { 0, 0, 0, 0 };
	g0s.insert(g0s.end(), (const uint8_t*)bs0, (const uint8_t*)bs0 + sizeof(bs0));
	PutU32(g0s, 1u); PutU32(g0s, 0u);
	std::vector<uint8_t> ml0s; PutU32(ml0s, 0u);
	std::vector<uint8_t> g0b = WrapRwChunkTest(0x0001u, g0s, ver);
	AppendBytes(g0b, WrapRwChunkTest(0x0008u, WrapRwChunkTest(0x0001u, ml0s, ver), ver));
	AppendBytes(g0b, WrapRwChunkTest(0x0003u, std::vector<uint8_t>(), ver));
	std::vector<uint8_t> geom0 = WrapRwChunkTest(0x000Fu, g0b, ver);

	// Geometry 1: meshOnly geometry (numTris == 0 in rwSTRUCT, faces in BinMeshPLG 0x050E)
	std::vector<uint8_t> g1s;
	PutU32(g1s, 0x00000002u); // POSITIONS
	PutU32(g1s, 0u);          // numTriangles = 0
	PutU32(g1s, 3u);          // numVertices = 3
	PutU32(g1s, 1u);
	float bs1[4] = { 0, 0, 0, 5.0f };
	g1s.insert(g1s.end(), (const uint8_t*)bs1, (const uint8_t*)bs1 + sizeof(bs1));
	PutU32(g1s, 1u); PutU32(g1s, 0u);
	float verts[9] = { 0,0,0, 2,0,0, 0,2,0 };
	g1s.insert(g1s.end(), (const uint8_t*)verts, (const uint8_t*)verts + sizeof(verts));

	std::vector<uint8_t> ml1s;
	PutU32(ml1s, 2u); PutU32(ml1s, 0xFFFFFFFFu); PutU32(ml1s, 0xFFFFFFFFu);
	std::vector<uint8_t> ml1b = WrapRwChunkTest(0x0001u, ml1s, ver);
	AppendBytes(ml1b, makeMat());
	AppendBytes(ml1b, makeMat());

	std::vector<uint8_t> bm;
	PutU32(bm, 0u);  // triList
	PutU32(bm, 2u);  // 2 splits: split 0 is empty (0 indices), split 1 has 3 indices
	PutU32(bm, 3u);  // totalIndices = 3
	PutU32(bm, 0u); PutU32(bm, 0u);
	PutU32(bm, 3u); PutU32(bm, 1u);
	PutU32(bm, 0u); PutU32(bm, 1u); PutU32(bm, badVertIdx);
	std::vector<uint8_t> g1Ext = WrapRwChunkTest(0x050Eu, bm, ver);

	std::vector<uint8_t> g1b = WrapRwChunkTest(0x0001u, g1s, ver);
	AppendBytes(g1b, WrapRwChunkTest(0x0008u, ml1b, ver));
	AppendBytes(g1b, WrapRwChunkTest(0x0003u, g1Ext, ver));
	std::vector<uint8_t> geom1 = WrapRwChunkTest(0x000Fu, g1b, ver);

	std::vector<uint8_t> gls; PutU32(gls, 2u);
	std::vector<uint8_t> glb = WrapRwChunkTest(0x0001u, gls, ver);
	AppendBytes(glb, geom0);
	AppendBytes(glb, geom1);
	std::vector<uint8_t> geomList = WrapRwChunkTest(0x001Au, glb, ver);

	auto makeAtomic = [&](uint32_t fi, uint32_t gi) -> std::vector<uint8_t> {
		std::vector<uint8_t> as;
		PutU32(as, fi); PutU32(as, gi); PutU32(as, 5u); PutU32(as, 0u);
		std::vector<uint8_t> ab = WrapRwChunkTest(0x0001u, as, ver);
		AppendBytes(ab, WrapRwChunkTest(0x0003u, std::vector<uint8_t>(), ver));
		return WrapRwChunkTest(0x0014u, ab, ver);
	};

	std::vector<uint8_t> cs;
	PutU32(cs, 2u); PutU32(cs, 0u); PutU32(cs, 0u);
	std::vector<uint8_t> cb = WrapRwChunkTest(0x0001u, cs, ver);
	AppendBytes(cb, frameList);
	AppendBytes(cb, geomList);
	AppendBytes(cb, makeAtomic(0u, 0u));
	AppendBytes(cb, makeAtomic(1u, 1u));
	AppendBytes(cb, WrapRwChunkTest(0x0003u, std::vector<uint8_t>(), ver));
	return WrapRwChunkTest(0x0010u, cb, ver);
}

static void TestMeshOnlyMultiGeomAndCorruptedBinMesh(void)
{
	// 1. Valid multi-geometry clump (empty helper geom + meshOnly geom with empty split)
	std::vector<uint8_t> validDff = BuildMultiGeomMeshOnlyDff(2u);
	std::string reason;
	Check(br::validateClumpForGame(validDff.data(), validDff.size(), reason),
		"multi-geometry clump with dummy 0-face helper + meshOnly BinMeshPLG accepted");
	std::vector<uint8_t> fixed = validDff;
	br::RwFixStats st;
	Check(br::normalizeDffToSA(fixed, st), "normalizeDffToSA succeeded on multi-geom meshOnly DFF");
	Check(fixed.size() < validDff.size(),
		"normalizeDffToSA compacted empty 0-index split from BinMeshPLG");
	Check(br::validateClumpForGame(fixed.data(), fixed.size(), reason) && br::validateDff(fixed).empty(),
		"fixed multi-geometry meshOnly DFF passes both validateClumpForGame and validateDff");

	// 2. Corrupted BinMeshPLG with out-of-bounds vertex index (99 >= numVertices=3) MUST fail!
	std::vector<uint8_t> badDff = BuildMultiGeomMeshOnlyDff(99u);
	reason.clear();
	Check(!br::validateClumpForGame(badDff.data(), badDff.size(), reason),
		"corrupted BinMeshPLG vertex index out of range rejected cleanly");
	Check(!br::validateDff(badDff).empty(),
		"validateDff also rejects corrupted BinMeshPLG vertex index");
}

static void PutF32(std::vector<uint8_t> &b, float v)
{
	uint32_t u;
	std::memcpy(&u, &v, 4);
	PutU32(b, u);
}

static void PutChunk(std::vector<uint8_t> &b, uint32_t id, const std::vector<uint8_t> &payload)
{
	PutU32(b, id);
	PutU32(b, (uint32_t)payload.size());
	PutU32(b, br::SA_LIBID);
	b.insert(b.end(), payload.begin(), payload.end());
}

static void PutDictStr(std::vector<uint8_t> &b, const std::string &s)
{
	PutU32(b, (uint32_t)s.size());
	b.insert(b.end(), s.begin(), s.end());
}

static std::vector<uint8_t> MakeTexChunkBytes(const std::string &name)
{
	std::vector<uint8_t> inner;
	std::vector<uint8_t> sdata;
	PutU32(sdata, 2);   // filterAddressing = LINEAR, как во всех образцах BR
	PutChunk(inner, br::rwSTRUCT, sdata);
	std::vector<uint8_t> nm(name.begin(), name.end());
	while(nm.size() % 4)
		nm.push_back(0);
	PutChunk(inner, br::rwSTRING, nm);
	PutChunk(inner, br::rwSTRING, std::vector<uint8_t>(4, 0));
	PutChunk(inner, br::rwEXTENSION, std::vector<uint8_t>());
	std::vector<uint8_t> out;
	PutChunk(out, br::rwTEXTURE, inner);
	return out;
}

// MatFX-blob типа 10 (Generic) по клиентской раскладке: девять словарей.
// textures2 и vec2 НАМЕРЕННО непустые — старый разбор хвоста на них
// рассинхронизировался, клиентский обязан дойти до string/int.
static std::vector<uint8_t> MakeGenericBlob(const std::string &matName, const std::string &diffuseName)
{
	std::vector<uint8_t> b;
	PutU32(b, 10);   // effectsType
	PutU32(b, 10);   // slot 0 type
	PutU32(b, 2);    // textures
	PutDictStr(b, "diffuseTex");
	{ std::vector<uint8_t> t = MakeTexChunkBytes(diffuseName); b.insert(b.end(), t.begin(), t.end()); }
	PutDictStr(b, "normalsTex");
	{ std::vector<uint8_t> t = MakeTexChunkBytes("wall_n"); b.insert(b.end(), t.begin(), t.end()); }
	PutU32(b, 1);    // textures2
	PutDictStr(b, "extraTex");
	{ std::vector<uint8_t> t = MakeTexChunkBytes("extra"); b.insert(b.end(), t.begin(), t.end()); }
	PutU32(b, 1);    // float
	PutDictStr(b, "roughness"); PutF32(b, 0.25f);
	PutU32(b, 1);    // vec2
	PutDictStr(b, "someVec2"); PutF32(b, 0.5f); PutF32(b, 0.25f);
	PutU32(b, 0);    // vec3
	PutU32(b, 1);    // vec4
	PutDictStr(b, "albedoColor"); PutF32(b, 1.0f); PutF32(b, 0.5f); PutF32(b, 0.25f); PutF32(b, 1.0f);
	PutU32(b, 0);    // mat4
	PutU32(b, 1);    // string
	PutDictStr(b, "materialName"); PutDictStr(b, matName);
	PutU32(b, 2);    // int
	PutDictStr(b, "opacityMode"); PutU32(b, 1);
	PutDictStr(b, "isTwoSided"); PutU32(b, 1);
	PutU32(b, 0);    // slot 1 type
	return b;
}

// Минимальный валидный Clump (1 кадр, 1 геометрия-треугольник, 1 материал)
// с заданным MatFX-блобом — для сквозной проверки convertModToDff.
static std::vector<uint8_t> MakeMiniMod(const std::vector<uint8_t> &matfxBlob)
{
	// Material: Struct(149-gray, textured=0) + Extension{ MatFX }
	std::vector<uint8_t> mstruct;
	PutU32(mstruct, 0);
	mstruct.push_back(149); mstruct.push_back(149); mstruct.push_back(149); mstruct.push_back(255);
	PutU32(mstruct, 0); PutU32(mstruct, 0);
	PutF32(mstruct, 1.0f); PutF32(mstruct, 0.0f); PutF32(mstruct, 1.0f);
	std::vector<uint8_t> mbody, mfxHolder;
	PutChunk(mbody, br::rwSTRUCT, mstruct);
	PutChunk(mfxHolder, 0x120, matfxBlob);
	PutChunk(mbody, br::rwEXTENSION, mfxHolder);
	std::vector<uint8_t> material;
	PutChunk(material, br::rwMATERIAL, mbody);

	// Geometry: 3 вершины, 1 треугольник, 1 morph target
	std::vector<uint8_t> gstruct;
	PutU32(gstruct, 0x10016u);   // POSITIONS|TEXTURED|NORMALS, 1 UV-набор
	PutU32(gstruct, 1); PutU32(gstruct, 3); PutU32(gstruct, 1);
	for(int i = 0; i < 6; i++) PutF32(gstruct, 0.0f);            // UV
	PutU32(gstruct, (0u << 16) | 1u); PutU32(gstruct, (2u << 16) | 0u);   // треугольник
	PutF32(gstruct, 0.0f); PutF32(gstruct, 0.0f); PutF32(gstruct, 0.0f); PutF32(gstruct, 1.0f);   // сфера
	PutU32(gstruct, 1); PutU32(gstruct, 1);                       // hasVerts, hasNormals
	for(int i = 0; i < 9; i++) PutF32(gstruct, 0.0f);             // вершины
	for(int i = 0; i < 3; i++){ PutF32(gstruct, 0.0f); PutF32(gstruct, 0.0f); PutF32(gstruct, 1.0f); }   // нормали
	std::vector<uint8_t> mlstruct;
	PutU32(mlstruct, 1); PutU32(mlstruct, 0xFFFFFFFFu);
	std::vector<uint8_t> matlist, geomBody;
	PutChunk(matlist, br::rwSTRUCT, mlstruct);
	matlist.insert(matlist.end(), material.begin(), material.end());
	PutChunk(geomBody, br::rwSTRUCT, gstruct);
	PutChunk(geomBody, br::rwMATLIST, matlist);
	PutChunk(geomBody, br::rwEXTENSION, std::vector<uint8_t>());
	std::vector<uint8_t> geometry;
	PutChunk(geometry, br::rwGEOMETRY, geomBody);

	// FrameList: один кадр + NodeName
	std::vector<uint8_t> fstruct;
	{ float m[12] = { 1,0,0, 0,1,0, 0,0,1, 0,0,0 }; for(int i = 0; i < 12; i++) PutF32(fstruct, m[i]); }
	PutU32(fstruct, 0xFFFFFFFFu); PutU32(fstruct, 0);
	std::vector<uint8_t> nodeName;
	PutChunk(nodeName, 0x253F2FEu, std::vector<uint8_t>({'r','o','o','t'}));
	std::vector<uint8_t> frameBody;
	PutChunk(frameBody, br::rwSTRUCT, fstruct);
	PutChunk(frameBody, br::rwEXTENSION, nodeName);
	std::vector<uint8_t> framelist;
	PutChunk(framelist, br::rwFRAMELIST, frameBody);

	std::vector<uint8_t> glstruct;
	PutU32(glstruct, 1);
	std::vector<uint8_t> geomBodyList;
	PutChunk(geomBodyList, br::rwSTRUCT, glstruct);
	geomBodyList.insert(geomBodyList.end(), geometry.begin(), geometry.end());
	std::vector<uint8_t> geomlist;
	PutChunk(geomlist, br::rwGEOMLIST, geomBodyList);

	std::vector<uint8_t> astruct;
	PutU32(astruct, 0); PutU32(astruct, 0); PutU32(astruct, 5); PutU32(astruct, 0);
	std::vector<uint8_t> atomicBody;
	PutChunk(atomicBody, br::rwSTRUCT, astruct);
	PutChunk(atomicBody, br::rwEXTENSION, std::vector<uint8_t>());
	std::vector<uint8_t> atomic;
	PutChunk(atomic, br::rwATOMIC, atomicBody);

	std::vector<uint8_t> cstruct;
	PutU32(cstruct, 1); PutU32(cstruct, 0); PutU32(cstruct, 0);
	std::vector<uint8_t> clumpBody;
	PutChunk(clumpBody, br::rwSTRUCT, cstruct);
	clumpBody.insert(clumpBody.end(), framelist.begin(), framelist.end());
	clumpBody.insert(clumpBody.end(), geomlist.begin(), geomlist.end());
	clumpBody.insert(clumpBody.end(), atomic.begin(), atomic.end());
	PutChunk(clumpBody, br::rwEXTENSION, std::vector<uint8_t>());
	std::vector<uint8_t> dff;
	PutChunk(dff, br::rwCLUMP, clumpBody);

	// .mod: заголовок + незашифрованный поток (клиент принимает и такой)
	std::vector<uint8_t> mod;
	PutU32(mod, br::MOD_MAGIC);
	PutU32(mod, (uint32_t)dff.size());
	PutU32(mod, 0);
	for(int i = 0; i < 4; i++) PutU32(mod, 0);
	mod.insert(mod.end(), dff.begin(), dff.end());
	return mod;
}

static const br::RwNode *FindChild(const br::RwNode &n, uint32_t id)
{
	for(size_t i = 0; i < n.kids.size(); i++)
		if(n.kids[i].id == id) return &n.kids[i];
	return nullptr;
}

// Клиентская семантика .mod/Generic по пакету анализа MOD (документы 02, 06, 10).
static void TestModGenericClientSemantics(void)
{
	// 1. Ключ TEA после Mod_KeySetup — точные значения из проверки на образцах
	uint32_t key[4]; uint32_t rounds = 0;
	br::modKey(0, key, rounds);
	Check(rounds == 8, "client TEA uses 8 rounds");
	Check(key[0] == 0x1a902f89u && key[1] == 0xab921033u && key[2] == 0xe5921033u && key[3] == 0x1a904ab3u,
		"derived client TEA key matches the analysed key schedule");

	// 2. Полный обход девяти словарей: float/vec4/string/int находятся,
	//    несмотря на непустые textures2 и vec2 перед ними
	std::vector<uint8_t> blob = MakeGenericBlob("pbrNormal", "wall.v2");
	br::GenericParams g;
	Check(br::parseGenericParams(blob.data(), blob.size(), g), "Generic blob parses");
	float fv = 0.0f;
	Check(br::genericFloat(g, "roughness", fv) && fv == 0.25f, "Generic float dict reached past textures2");
	float v4[4] = { 0, 0, 0, 0 };
	Check(br::genericVec4(g, "albedoColor", v4) && v4[0] == 1.0f && v4[1] == 0.5f && v4[2] == 0.25f && v4[3] == 1.0f,
		"Generic vec4 dict reached past the vec2 dict");
	uint32_t iv = 0;
	Check(br::genericInt(g, "opacityMode", iv) && iv == 1, "Generic int dict reached (opacityMode)");
	const std::string *mn = br::genericString(g, "materialName");
	Check(mn && *mn == "pbrNormal", "Generic string dict reached (materialName)");
	Check(br::genericTex(g, "diffuseTex") != nullptr, "Generic textures dict indexed");

	// 3. Сквозная конверсия: diffuseTex выносится в Texture-чанк, имя режется
	//    по первой точке (stripExt=1), цвет материала — из albedoColor
	{
		std::vector<uint8_t> mod = MakeMiniMod(MakeGenericBlob("pbrNormal", "wall.v2"));
		br::RwFixStats st; std::string err;
		std::vector<uint8_t> dff = br::convertModToDff(mod, st, err);
		Check(!dff.empty(), "synthetic .mod converts to DFF");
		Check(st.matfxTexExtracted == 1, "Generic diffuse texture extracted");
		std::vector<br::RwNode> roots;
		Check(br::parseChildren(dff.data(), dff.size(), roots, 0) && roots.size() == 1, "converted DFF re-parses");
		const br::RwNode *geomList = FindChild(roots[0], br::rwGEOMLIST);
		const br::RwNode *geom = geomList ? FindChild(*geomList, br::rwGEOMETRY) : nullptr;
		const br::RwNode *matList = geom ? FindChild(*geom, br::rwMATLIST) : nullptr;
		const br::RwNode *mat = matList ? FindChild(*matList, br::rwMATERIAL) : nullptr;
		Check(mat != nullptr, "converted DFF has the material");
		const br::RwNode *tex = mat ? FindChild(*mat, br::rwTEXTURE) : nullptr;
		Check(tex != nullptr, "material gained a Texture chunk from diffuseTex");
		const br::RwNode *nameNode = tex ? FindChild(*tex, br::rwSTRING) : nullptr;
		Check(nameNode && nameNode->data.size() >= 4 &&
			std::memcmp(nameNode->data.data(), "wall", 4) == 0 &&
			(nameNode->data.size() == 4 || nameNode->data[4] == 0),
			"Generic texture name cut at the first dot (wall.v2 -> wall)");
		const br::RwNode *mstruct = mat ? FindChild(*mat, br::rwSTRUCT) : nullptr;
		Check(mstruct && mstruct->data.size() >= 28, "material struct present");
		Check(br::rd32(&mstruct->data[12]) == 1, "material marked textured");
		Check(mstruct->data[4] == 255 && mstruct->data[5] == 128 && mstruct->data[6] == 64 && mstruct->data[7] == 255,
			"material color comes from albedoColor (client overwrites the 149-gray)");
	}

	// 4. pbrTerrain: клиент текстуру материалу НЕ назначает, цвет всё равно ставит
	{
		std::vector<uint8_t> mod = MakeMiniMod(MakeGenericBlob("pbrTerrain", "wall.v2"));
		br::RwFixStats st; std::string err;
		std::vector<uint8_t> dff = br::convertModToDff(mod, st, err);
		Check(!dff.empty(), "terrain .mod converts to DFF");
		std::vector<br::RwNode> roots;
		Check(br::parseChildren(dff.data(), dff.size(), roots, 0) && roots.size() == 1, "terrain DFF re-parses");
		const br::RwNode *geomList = FindChild(roots[0], br::rwGEOMLIST);
		const br::RwNode *geom = geomList ? FindChild(*geomList, br::rwGEOMETRY) : nullptr;
		const br::RwNode *matList = geom ? FindChild(*geom, br::rwMATLIST) : nullptr;
		const br::RwNode *mat = matList ? FindChild(*matList, br::rwMATERIAL) : nullptr;
		Check(mat != nullptr, "terrain DFF has the material");
		Check(FindChild(*mat, br::rwTEXTURE) == nullptr, "pbrTerrain material gets no diffuse texture (client rule)");
		const br::RwNode *mstruct = mat ? FindChild(*mat, br::rwSTRUCT) : nullptr;
		Check(mstruct && mstruct->data[4] == 255 && mstruct->data[5] == 128 && mstruct->data[6] == 64,
			"albedoColor still applied for pbrTerrain");
	}
}

static void TestPathHelpersFormatPairsAnd565Rev(void)
{
	// 1. Path helpers parity with client Path_FileName / Path_StripAllExt / Path_StemLastExt
	Check(bpcpipeline::PathFileName("textures\\roads/brick.wall.btx") == "brick.wall.btx", "PathFileName handles both slashes");
	Check(bpcpipeline::PathFileName("flat_tex") == "flat_tex", "PathFileName with bare name");
	Check(bpcpipeline::PathStripAllExt("sub\\dir/brick.wall.btx") == "sub/dir/brick", "PathStripAllExt cuts at first dot of filename");
	Check(bpcpipeline::PathStripAllExt("v1.0/brick_tex.btx") == "v1.0/brick_tex", "PathStripAllExt preserves dots in parent dirs");
	Check(bpcpipeline::PathStemLastExt("sub/dir/brick.wall.btx") == "brick.wall", "PathStemLastExt keeps earlier dots");
	Check(bpcpipeline::PathStemLastExt("flat") == "flat", "PathStemLastExt without extension");

	// 2. ParseTexDbManifest handles .dxt/.pvrtc/.zip companion suffixes cleanly
	const char *extTexDb =
		"TEXDB textures/City.dxt.bpc\n"
		"TEXDB textures/Vehicles.pvrtc.zip.tmb\n"
		"TEXDB textures/Props.zip\n"
		"TEXDB textures/Props.etc2.bpc\n";
	std::vector<std::string> parsed = bpcpipeline::ParseTexDbManifest(extTexDb, std::strlen(extTexDb));
	Check(parsed.size() == 3 &&
	      parsed[0] == "textures/City" &&
	      parsed[1] == "textures/Vehicles" &&
	      parsed[2] == "textures/Props",
		"ParseTexDbManifest strips .dxt/.pvrtc/.etc2/.bpc/.zip/.tmb cleanly and deduplicates");

	// 3. GL caps priority ASTC > DXT > PVRTC > ETC2 + raw fallback
	bpcpipeline::TexDbFormatCaps allCaps(true, true, true, true);
	std::vector<std::string> orderAll = bpcpipeline::BuildTexDbFormatSuffixOrder(allCaps);
	Check(orderAll.size() == 5 && orderAll[0] == ".astc" && orderAll[1] == ".dxt" &&
	      orderAll[2] == ".pvrtc" && orderAll[3] == ".etc2" && orderAll[4].empty(),
		"format suffix priority follows ASTC > DXT > PVRTC > ETC2 > raw");

	bpcpipeline::TexDbFormatCaps dxtOnly(false, true, false, false);
	std::vector<bpcpipeline::TexDbArchivePair> pairs =
		bpcpipeline::BuildTexDbArchivePairCandidates("custom", "textures/City", dxtOnly);
	bool foundDxtBpcPair = false, foundZipPair = false;
	for(size_t i = 0; i < pairs.size(); i++){
		if(pairs[i].fullPath == "custom/zip/textures/City.dxt.bpc" &&
		   !pairs[i].tmbCandidates.empty() &&
		   pairs[i].tmbCandidates[0] == "custom/zip/textures/City.dxt.bpc.tmb")
			foundDxtBpcPair = true;
		if(pairs[i].fullPath == "custom/zip/textures/City.zip" &&
		   !pairs[i].tmbCandidates.empty() &&
		   pairs[i].tmbCandidates[0] == "custom/zip/textures/City.zip.tmb")
			foundZipPair = true;
	}
	Check(foundDxtBpcPair && foundZipPair,
		"BuildTexDbArchivePairCandidates emits DXT .bpc pair and .zip companion pair");

	// 4. ParseBtxKtxGpu preserves 0x8364 (GL_UNSIGNED_SHORT_5_6_5_REV) and rejects sz==0 mip
	bpcpipeline::BtxKtxGpuInfo info;
	std::string err;
	std::vector<uint8_t> mip565(4 * 4 * 2, 0x11u);
	std::vector<uint8_t> btx565Rev = MakeSyntheticBtx(
		0x18u, bpcpipeline::BTX_GL_UNSIGNED_SHORT_5_6_5_REV, bpcpipeline::BTX_GL_RGB, bpcpipeline::BTX_GL_RGB565,
		4u, 4u, { mip565 });
	Check(bpcpipeline::ParseBtxKtxGpu(btx565Rev.data(), btx565Rev.size(), info, &err),
		"0x8364 UNSIGNED_SHORT_5_6_5_REV KTX1 parsed");
	Check(info.glType == bpcpipeline::BTX_GL_UNSIGNED_SHORT_5_6_5_REV && info.bpp == 2 && !info.hasAlpha,
		"0x8364 glType preserved verbatim with bpp=2 and hasAlpha=false");

	std::vector<uint8_t> zeroMip(0);
	std::vector<uint8_t> badZeroSz = MakeSyntheticBtx(
		0x08u, bpcpipeline::BTX_GL_UNSIGNED_BYTE, bpcpipeline::BTX_GL_RGBA, bpcpipeline::BTX_GL_RGBA8,
		4u, 4u, { zeroMip });
	Check(!bpcpipeline::ParseBtxKtxGpu(badZeroSz.data(), badZeroSz.size(), info, &err),
		"ParseBtxKtxGpu rejects mip imageSize==0");
}

int main(void)
{
	TestVirtualBpcAddressing();
	TestManifestParsersAndPathCandidates();
	TestXorCommonBpcAndConcurrentPread();
	TestModPartialHeadTeaDecrypt();
	TestModGenericClientSemantics();
	TestClientCatalogueOrder();
	TestDirectGpuBtxKtxParser();
	TestMultiWorkerQueueAndFreezeMonitor();
	TestMeshOnlyMultiGeomAndCorruptedBinMesh();
	TestPathHelpersFormatPairsAnd565Rev();
	std::printf("BpcPipelineTests: ALL PASSED\n");
	return 0;
}
