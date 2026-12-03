// Share the synthetic BPC/ASTC fixtures and headless RenderWare stubs, but
// compile the real CustomModels.cpp WITHOUT ANDROID (desktop GL TexDB).
#define REVC_DESKTOP_BPC_TEST
#include "AndroidBpcArchiveIntegrationTests.cpp"

static std::vector<uint8> Chunk(uint32 type, const std::vector<uint8> &payload)
{
	std::vector<uint8> out;
	PutU32(out, type); PutU32(out, (uint32)payload.size()); PutU32(out, 0x1803FFFFu);
	out.insert(out.end(), payload.begin(), payload.end());
	return out;
}
static void Append(std::vector<uint8> &out, const std::vector<uint8> &part)
{
	out.insert(out.end(), part.begin(), part.end());
}
static std::vector<uint8> TexturedTree(const uint8 *data, size_t size, const char *name)
{
	std::vector<uint8> out;
	for(size_t off = 0; off + 12 <= size; ){
		uint32 type = br::rd32(data + off), len = br::rd32(data + off + 4);
		Check(len <= size - off - 12, "valid fixture chunk");
		const uint8 *p = data + off + 12;
		std::vector<uint8> payload(p, p + len);
		if(type == 0x10 || type == 0x1A || type == 0x0F || type == 0x08 || type == 0x0E || type == 0x14)
			payload = TexturedTree(p, len, name);
		if(type == 0x07){
			Check(payload.size() >= 40, "material struct");
			W32At(payload, 12 + 12, 1); // material.textured
			std::vector<uint8> tex, flags;
			PutU32(flags, 0x1102);
			Append(tex, Chunk(1, flags));
			std::vector<uint8> text(name, name + std::strlen(name) + 1);
			while(text.size() % 4) text.push_back(0);
			Append(tex, Chunk(2, text));
			Append(tex, Chunk(2, std::vector<uint8>(4, 0)));
			Append(tex, Chunk(3, {}));
			// Material extension is empty; insert the texture before it.
			std::vector<uint8> texture = Chunk(6, tex);
			payload.insert(payload.begin() + 40, texture.begin(), texture.end());
		}
		Append(out, Chunk(type, payload));
		off += 12 + len;
	}
	return out;
}
static std::vector<uint8> TexturedMod(const char *name)
{
	std::vector<uint8> dff = br::buildDummyDff();
	return EncryptDffToMod(TexturedTree(dff.data(), dff.size(), name));
}
static std::vector<uint8> UvAnimPrefixedTexturedMod(const char *name)
{
	std::vector<uint8> dff = br::buildDummyDff();
	std::vector<uint8> textured = TexturedTree(dff.data(), dff.size(), name);
	std::vector<uint8> uvStruct;
	PutU32(uvStruct, 0); // 0 animations in rwUVANIMDICT
	std::vector<uint8> uvDict = Chunk(0x2Bu, Chunk(0x01u, uvStruct));
	std::vector<uint8> combined;
	Append(combined, uvDict);
	Append(combined, textured);
	return EncryptDffToMod(combined);
}
static std::vector<uint8> MakeAstcBtxSized(uint32 w, uint32 h)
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
	PutU32(b, 1u);
	b.insert(b.end(), kKtxMagic, kKtxMagic + 12);
	PutU32(b, 0x04030201u);
	PutU32(b, 0u);
	PutU32(b, 1u);
	PutU32(b, 0u);
	PutU32(b, 0x93D0u);
	PutU32(b, 0x1908u);
	PutU32(b, w);
	PutU32(b, h);
	PutU32(b, 0u);
	PutU32(b, 0u);
	PutU32(b, 1u);
	PutU32(b, 1u);
	PutU32(b, 0u);
	PutU32(b, imgBytes);
	for(uint32 i = 0; i < bx * by; ++i)
		b.insert(b.end(), kVoidBlock, kVoidBlock + 16);
	return b;
}
int main(int argc, char **)
{
#ifdef CUSTOM_BPC_TEXDB
	std::memset(&rw::gl3::gl3Caps, 0, sizeof(rw::gl3::gl3Caps));
	rw::gl3::gl3Caps.glversion = 33;
	rw::gl3::gl3Caps.astcSupported = argc == 1;
#endif
	char root[] = "/tmp/revc_desktop_tex_XXXXXX";
	Check(mkdtemp(root) != nullptr, "temporary directory");
	char old[4096]; Check(getcwd(old, sizeof(old)) && chdir(root) == 0, "cwd");
	mkdir("custom", 0755); mkdir("custom/zip", 0755);
	mkdir("custom/zip/mesh", 0755); mkdir("custom/zip/textures", 0755);
	WriteFileBytes("custom/zip/common.bpc", MakeZip({
		{ "data/config.dat", Bytes("CDIMAGE mesh/world.bpc\n") },
		{ "data/texdb.dat", Bytes("TEXDB textures/roads\n") },
		{ "data/carmods.dat", Bytes("79 420 9 chassis_dummy 1807 exhaust_stock exhaust ; comment\n"
		                           "79 420 9 chassis_dummy 9999 ignored_duplicate\n"
		                           "90, 551, 6, boot, 3501351, null\n") }
	}, true));
	WriteFileBytes("custom/zip/mesh/world.bpc", MakeZip({
		{ "road_br_01.mod", TexturedMod("road_asphalt_br") },
		{ "road_br_02.mod", TexturedMod("other_btx") },
		{ "tree_br_01.mod", TexturedMod("tree_leaf_br") },
		{ "l1_pr_h26_candlea.mod", UvAnimPrefixedTexturedMod("road_asphalt_br") }
	}, false));
	WriteFileBytes("custom/zip/textures/roads.astc.bpc", MakeZip({
		{ "road_asphalt_br.btx", MakeAstcBtx() },
		{ "other_btx.btx", MakeAstcBtx() },
		{ "tree_leaf_br.btx", MakeAstcBtxSized(8, 8) }
	}, false));
	WriteFileBytes("custom/zip/textures/roads.astc.bpc.tmb", MakeZip({
		{ "tree_leaf_br.btx", MakeAstcBtxSized(4, 4) }
	}, false));
	CTxdStore::Initialise();
	int slot = CTxdStore::AddTxdSlot("shared_native");
	CTxdStore::Create(slot);
	for(int id = 100; id <= 103; ++id){
		CBaseModelInfo *mi = CModelInfo::AddSimpleModel(id);
		const char *mname = id == 100 ? "road_br_01" : (id == 101 ? "road_br_02" : (id == 102 ? "tree_br_01" : "l1_pr_h26_candlea"));
		mi->SetModelName(mname);
		mi->SetTexDictionary("shared_native");
	}
	CCustomModels::Initialise();
	Check(CCustomModels::LoadVehicleUpgrades(), "read real carmods path from common.bpc");
	std::vector<brvehicle::Upgrade> upgrades;
	CCustomModels::GetVehicleUpgrades(420, upgrades);
	Check(upgrades.size() == 1 && upgrades[0].id == 79 && upgrades[0].stockParts.size() == 2,
		"vehicle-specific sparse upgrade lookup preserves multiple stock names");
	brvehicle::Upgrade spec;
	Check(CCustomModels::GetVehicleUpgradeSpec(420, 1807, spec) && spec.model == 1807 && spec.slot == 9 &&
		spec.dummy == "chassis_dummy", "GetVehicleUpgradeSpec returns first upgrade definition when duplicate IDs exist");
	CCustomModels::GetVehicleUpgrades(551, upgrades);
	Check(upgrades.size() == 1 && upgrades[0].model == 3501351 && upgrades[0].stockParts.empty(),
		"large external BR IDs retained in metadata without truncation");
	CCustomModels::GetVehicleUpgrades(999, upgrades);
	Check(upgrades.empty(), "unknown vehicle has no upgrades");
	// Native TXD is not replaced, but each custom model must contribute its own
	// textures even when that shared dictionary is already nonempty.
	CStreaming::ms_aInfoForModel[STREAM_OFFSET_TXD + slot].m_size = 1;
	Check(!CCustomModels::CanServe(STREAM_OFFSET_TXD + slot), "preserve native TXD streamer");
	CTxdStore::SetCurrentTxd(slot);
	for(int id = 100; id <= 101; ++id){
		Check(CCustomModels::Load(id), "per-model ASTC texture resolved before reading materials");
		Check(g_lastResolvedTex && g_lastResolvedTex->raster, "material resolved a real raster");
#ifdef CUSTOM_BPC_TEXDB
		Check(rw::Texture::findCB == nullptr, "model scope restored the previous find callback");
		Check(RwTexDictionaryFindNamedTexture(g_currentDict,
			id == 100 ? "road_asphalt_br" : "other_btx") == nullptr,
			"shared TexDB does not populate or replace the native dictionary");
		RwTextureDestroy(g_lastResolvedTex); // material released; cache keeps its reference
#endif
	}
	Check(g_liveRwTextures == 2, "both models' textures retained without duplication");
	Check(CCustomModels::Load(101) && g_liveRwTextures == 2, "no duplicate GPU uploads on reload");
#ifdef CUSTOM_BPC_TEXDB
	RwTextureDestroy(g_lastResolvedTex);
	Check(g_directGpuUploads == 2, "ASTC hardware upload or RGBA8 worker-decoded uploadKtxDirect both upload on GL3");
	Check(g_compressedGpuUploads == (argc == 1 ? 2 : 0), "compressed upload count matches ASTC hardware capability");
	// Model 102 has a 4x4 .astc.bpc.tmb preview and 8x8 full .astc.bpc.
	// PumpBackgroundResults() alone (matching per-frame CStreaming::Update) must
	// promote it to 8x8 in both ASTC hardware and CPU-fallback modes.
	g_lastResolvedTex = nullptr;
	Check(CCustomModels::Load(102), "tree_br_01 loaded with .tmb preview");
	RwTexture *treeTex = g_lastResolvedTex;
	Check(treeTex && treeTex->raster && treeTex->raster->width == 4 && treeTex->raster->height == 4,
		"initial .tmb preview raster is 4x4");
	Check((treeTex->brFlags & 0x01u) != 0,
		"initial .tmb preview marks brFlags preview bit 0x01");
	for(int spin = 0; spin < 200 && treeTex->raster->width != 8; ++spin){
		usleep(2000);
		CCustomModels::PumpBackgroundResults();
	}
	Check(treeTex->raster && treeTex->raster->width == 8 && treeTex->raster->height == 8,
		"PumpBackgroundResults upgrades .tmb preview to full 8x8 in both ASTC and cpu-fallback modes");
	Check((treeTex->brFlags & 0x01u) == 0,
		"upgraded full .btx clears brFlags preview bit 0x01");
	RwTextureDestroy(treeTex);
	Check(g_liveRwTextures == 3, "upgraded preview texture kept in TexDB cache without extra copies");

	// Model 103 starts with rwUVANIMDICT (0x2B) before rwCLUMP (0x10) — previously rejected as "not a clump".
	g_lastResolvedTex = nullptr;
	Check(CCustomModels::CanServe(103), "CanServe accepts rwUVANIMDICT-prefixed .mod clump");
	Check(CCustomModels::Load(103), "Load succeeds for rwUVANIMDICT-prefixed .mod clump");
	Check(g_lastResolvedTex != nullptr && g_lastResolvedTex->raster != nullptr,
		"rwUVANIMDICT-prefixed .mod resolved its TexDB texture");
	RwTextureDestroy(g_lastResolvedTex);

	// Validate br::validateClumpForGame rejects rwUVANIMDICT followed by an empty CLUMP (0 atomics).
	{
		std::vector<uint8> uvStruct; PutU32(uvStruct, 0);
		std::vector<uint8> badStream = Chunk(0x2Bu, Chunk(0x01u, uvStruct));
		std::vector<uint8> emptyClumpStruct; PutU32(emptyClumpStruct, 0); PutU32(emptyClumpStruct, 0); PutU32(emptyClumpStruct, 0);
		Append(badStream, Chunk(0x10u, Chunk(0x01u, emptyClumpStruct)));
		std::string why;
		Check(!br::validateClumpForGame(badStream.data(), badStream.size(), why),
			"validateClumpForGame still rejects rwUVANIMDICT followed by empty clump");
	}
#endif
	int absent = CTxdStore::AddTxdSlot("no_custom_model");
	for(int i = 0; i < 8; ++i)
		Check(!CCustomModels::CanServe(STREAM_OFFSET_TXD + absent), "native/missing TXD fallback");
	Check(g_linearGetModelInfoByNameCalls == 0, "no nested linear model-name lookup on TXD misses");
	CTxdStore::RemoveTxd(slot);
	CCustomModels::Shutdown(); CModelInfo::ShutDown(); CTxdStore::Shutdown();
	Check(g_liveRwTextures == 0, "no texture ownership leaks");
	Check(chdir(old) == 0, "restore cwd");
	std::string cmd = std::string("rm -rf ") + root;
	std::system(cmd.c_str());
	std::puts("DesktopBpcTexturesTests: ALL PASSED");
}
