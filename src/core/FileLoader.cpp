#include "common.h"
#include <ctype.h>
#include "main.h"

#include "General.h"
#include "Quaternion.h"
#include "ModelInfo.h"
#include "ModelLoadDispatch.h"
#include "ModelIndices.h"
#include "TempColModels.h"
#include "VisibilityPlugins.h"
#include "FileMgr.h"
#include "cHandlingDataMgr.h"
#include "CarCtrl.h"
#include "CarGen.h"
#include "PedType.h"
#include "Population.h"
#include "AnimManager.h"
#include "PedVoice.h"
#include "Game.h"
#include "RwHelper.h"
#include "NodeName.h"
#include "TxdStore.h"
#include "PathFind.h"
#include "ObjectData.h"
#include "DummyObject.h"
#include "World.h"
#include "Zones.h"
#include "ZoneCull.h"
#include "CdStream.h"
#include <cmath>
#include <vector>
#include "FileLoader.h"
#include "ColRecordBounds.h"
#ifdef CUSTOM_MODELS
#include "CustomModels.h"
#include "CustomWorld.h"
#ifdef LIBRW
#include "SAStaticModel.h"
#include "MeshNormals.h"
#endif
#endif
#include "MemoryHeap.h"
#include "Streaming.h"
#include "ColStore.h"
#include "SACol3.h"
#include "VehicleModelInfo.h"
#include "Occlusion.h"
#include "CustomSky.h"
#include "Coronas.h"
#include "Shadows.h"
#include "Pools.h"
#include "Camera.h"

char CFileLoader::ms_line[256];

const char*
GetFilename(const char *filename)
{
	char *s = strrchr((char*)filename, '\\');
	return s ? s+1 : filename;
}

void
LoadingScreenLoadingFile(const char *filename)
{
	sprintf(gString, "Loading %s", GetFilename(filename));
	LoadingScreen("Loading the Game", gString, nil);
}

// One-time world setup that used to run on the first IPL line of the level
// DAT. The list of level files is gone, so the ordering it provided is now
// explicit: model types, streaming, collision and the animation-file index
// must all be ready before anything is put in the world.
void
CFileLoader::InitialiseWorld(void)
{
#ifdef CUSTOM_MODELS
	// Model types/CDIMAGE records are read. Register archive collisions and
	// native image directories now, before directory indexing; archive
	// IDEs follow.
	CCustomModels::MountImages();
	CCustomWorld::LoadIde();
#endif
	CCustomSky::RegisterModels();
	LoadingScreenLoadingFile("Collision");
	PUSH_MEMID(MEMID_WORLD);
	CObjectData::Initialise(nil);
	CStreaming::Init();
#ifdef CUSTOM_MODELS
	CCustomModels::EnsureVehicleTxdLoaded();
#endif
	CCustomSky::InitAfterStreaming();
	POP_MEMID();
	PUSH_MEMID(MEMID_COLLISION);
	CColStore::LoadAllCollision();
#ifdef CUSTOM_MODELS
	CCustomWorld::LoadCollisions();
#endif
	POP_MEMID();
#ifdef CUSTOM_MODELS
	// Archive anim banks (bikes/bikev/truck/...) become named blocks so
	// ConvertAnimFileIndex below can resolve vehicle anim files; the
	// banks themselves load lazily through CStreaming::RequestAnim.
	CCustomModels::RegisterAnimBlocks();
#endif
	for(int i = 0; i < MODELINFOSIZE; i++)
		if(CModelInfo::GetModelInfo(i))
			CModelInfo::GetModelInfo(i)->ConvertAnimFileIndex();

	// The tail of the old level loader: collision bounds grow, the dynamic
	// objects that hang off the map are repositioned and collision is paged
	// out until it is needed.
	REVC_LOG_INFO("InitialiseWorld: grow collision bounds BEGIN");
	for(int i = 1; i < COLSTORESIZE; i++)
		if(CColStore::GetSlot(i))
			CColStore::GetBoundingBox(i).Grow(120.0f);
	REVC_LOG_INFO("InitialiseWorld: RepositionCertainDynamicObjects BEGIN");
	CWorld::RepositionCertainDynamicObjects();
	REVC_LOG_INFO("InitialiseWorld: RepositionCertainDynamicObjects END");
	REVC_LOG_INFO("InitialiseWorld: RemoveAllCollision BEGIN");
	CColStore::RemoveAllCollision();
	REVC_LOG_INFO("InitialiseWorld: RemoveAllCollision END");
}

char*
CFileLoader::LoadLine(int fd)
{
	int i;
	char *line;

	if(CFileMgr::ReadLine(fd, ms_line, 256) == false)
		return nil;
	for(i = 0; ms_line[i] != '\0'; i++)
		if(ms_line[i] < ' ' || ms_line[i] == ',')
			ms_line[i] = ' ';
	for(line = ms_line; *line <= ' ' && *line != '\0'; line++);
	return line;
}

RwTexDictionary*
CFileLoader::LoadTexDictionary(const char *filename)
{
	RwTexDictionary *txd;
	RwStream *stream;

	txd = nil;
	stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, filename);
	debug("Loading texture dictionary file %s\n", filename);
	if(stream){
		if(RwStreamFindChunk(stream, rwID_TEXDICTIONARY, nil, nil))
			txd = RwTexDictionaryGtaStreamRead(stream);
		RwStreamClose(stream, nil);
	}
	if(txd == nil)
		txd = RwTexDictionaryCreate();
	return txd;
}

struct ColHeader
{
	uint32 ident;
	uint32 size;
};

void
CFileLoader::LoadCollisionFile(const char *filename, uint8 colSlot)
{
	int fd;
	char modelname[24];
	CBaseModelInfo *mi;
	ColHeader header;

	PUSH_MEMID(MEMID_COLLISION);

#ifdef CUSTOM_MODELS
	// holds the collision of one model when it comes from the custom folder
	std::vector<uint8> customColBlock;
#endif

	debug("Loading collision file %s\n", filename);
	fd = CFileMgr::OpenFile(filename, "rb");
	assert(fd > 0);

	while(CFileMgr::Read(fd, (char*)&header, sizeof(header)) == sizeof(header)){
		if(header.ident != 'LLOC' || header.size < 24 || header.size > 16u*1024u*1024u){
			debug("collision file %s: invalid/oversized record %u\n", filename, header.size);
			break;
		}
		std::vector<uint8> record(header.size);
		if(CFileMgr::Read(fd, (char*)record.data(), header.size) != header.size) break;
		memcpy(modelname, record.data(), 24);
		modelname[23] = '\0';
		uint8 *colbody = record.data();
		size_t colbodysize = header.size;

#ifdef CUSTOM_MODELS
		// the custom folder wins over the game's own collision file
		if(CCustomModels::GetCollisionBlock(modelname, customColBlock)){
			colbody = customColBlock.data();
			colbodysize = customColBlock.size();
		}
#endif

		mi = CModelInfo::GetModelInfo(modelname, nil);
#ifdef SA_VEHICLE_MODELS
		if(mi && mi->GetModelType() == MITYPE_VEHICLE &&
		   ((CVehicleModelInfo*)mi)->HasEmbeddedColModel())
			continue; // Never overwrite validated model-owned collision.
#endif
		if(mi){
			if(mi->GetColModel() && mi->DoesOwnColModel()){
				LoadCollisionModel(colbody+24, colbodysize >= 24 ? colbodysize-24 : 0, *mi->GetColModel(), modelname);
			}else{
				CColModel *model = new CColModel;
				model->level = colSlot;
				LoadCollisionModel(colbody+24, colbodysize >= 24 ? colbodysize-24 : 0, *model, modelname);
				mi->SetColModel(model, true);
			}
		}else{
			debug("colmodel %s can't find a modelinfo\n", modelname);
		}
	}

	CFileMgr::CloseFile(fd);

	POP_MEMID();
}


#ifdef SA_VEHICLE_MODELS
// GTA:SA keeps the collision of a vehicle inside its DFF: the clump extension
// (rwID_EXTENSION) holds a Rockstar chunk ("CollisionModel") with a COL3
// collision model. VC instead keeps vehicle collision in models/coll/*.col, so
// without this an SA car would use the collision of the VC vehicle whose model
// id it replaces - the car then floats above the ground or sinks into it,
// because the volume does not match the mesh.
#define SA_RW_COLLISIONMODEL_ID MAKECHUNKID(0x0253F2, 0xFA)

// SA keeps the collision inside the clump, after the atomics. The two part
// model reader does not stop there (the atomics are the last thing it reads),
// so the position of the clump body is remembered in StartLoadClumpFile and
// the chunks are walked from there once the model is complete. Loading a model
// is a strictly sequential, non reentrant operation, so file statics are fine.
static uint32 saClumpBodyPos;
static uint32 saClumpBodySize;
static bool saClumpBodyKnown;

// Walks the chunk list from the current position up to  end looking for the
// SA collision chunk. Extension chunks are entered (that is where SA puts it)
// and the stream is left at the body of the chunk that was found, whose size
// is returned; 0 means the model has no collision.
static uint32
FindSAColChunk(RwStream *stream, uint32 end, int depth)
{
	uint32 header[3];
	uint32 type, size, body, bodyEnd, found;

	if(depth < 0)
		return 0;
	while(STREAMPOS(stream) <= end && end-STREAMPOS(stream) >= 12){
		if(RwStreamRead(stream, header, 12) != 12)
			return 0;
		type = header[0];
		size = header[1];
		body = STREAMPOS(stream);
		if(body > end || size > end-body)
			return 0;
		bodyEnd = body + size;
		if(bodyEnd > end)	// corrupt data, do not walk outside
			return 0;
		if(type == SA_RW_COLLISIONMODEL_ID)
			return size;
		if(type == rwID_EXTENSION){
			found = FindSAColChunk(stream, bodyEnd, depth-1);
			if(found)
				return found;
		}
		stream->seek(bodyEnd, 0);
	}
	return 0;
}

// converts SA surface ids to something VC understands; SA has far more
// materials than VC's table, and an id outside of it would be undefined.
// Everything unknown becomes car panel, which is what the body of a VC vehicle
// uses and what gives the correct friction/sound on a vehicle body.
static uint8
SASurfaceToVC(uint8 surface)
{
	if(surface > SURFACE_CONCRETE_BEACH)
		return SURFACE_CAR_PANEL;
	return surface;
}

static void
ConvertSAColModel(const SACol3 &sa, CColModel &model)
{
	uint32 i;

	model.boundingSphere.Set(sa.boundingRadius, *(const CVector*)sa.boundingCenter);
	model.boundingBox.Set(*(const CVector*)sa.boundingMin, *(const CVector*)sa.boundingMax);

	model.numSpheres = sa.numSpheres;
	if(sa.numSpheres){
		model.spheres = (CColSphere*)RwMalloc(sa.numSpheres*sizeof(CColSphere));
		REGISTER_MEMPTR(&model.spheres);
		for(i = 0; i < sa.numSpheres; i++){
			const uint8 *p = sa.spheres + i*SACOL3_SPHERE_SIZE;
			float radius;
			CVector center;
			memcpy(&radius, p+12, 4);
			memcpy(&center, p, 12);
			model.spheres[i].Set(radius, center, SASurfaceToVC(p[16]), p[17]);
		}
	}else
		model.spheres = nil;

	model.numBoxes = sa.numBoxes;
	if(sa.numBoxes){
		model.boxes = (CColBox*)RwMalloc(sa.numBoxes*sizeof(CColBox));
		REGISTER_MEMPTR(&model.boxes);
		for(i = 0; i < sa.numBoxes; i++){
			const uint8 *p = sa.boxes + i*SACOL3_BOX_SIZE;
			CVector mn, mx;
			memcpy(&mn, p, 12);
			memcpy(&mx, p+12, 12);
			model.boxes[i].Set(mn, mx, SASurfaceToVC(p[24]), p[25]);
		}
	}else
		model.boxes = nil;

	model.numLines = 0;
	model.lines = nil;

	model.numVertices = sa.numVerts;
	if(sa.numVerts){
		model.vertices = (CompressedVector*)RwMalloc(sa.numVerts*sizeof(CompressedVector));
		REGISTER_MEMPTR(&model.vertices);
		for(i = 0; i < sa.numVerts; i++){
			const uint8 *v = (const uint8*)sa.verts + i*6;
			model.vertices[i].Set((int16)SAColRead16(v)/128.0f,
				(int16)SAColRead16(v+2)/128.0f, (int16)SAColRead16(v+4)/128.0f);
		}
	}else
		model.vertices = nil;

	model.numTriangles = sa.numFaces;
	if(sa.numFaces){
		model.triangles = (CColTriangle*)RwMalloc(sa.numFaces*sizeof(CColTriangle));
		REGISTER_MEMPTR(&model.triangles);
		for(i = 0; i < sa.numFaces; i++){
			const uint8 *p = sa.faces + i*SACOL3_FACE_SIZE;
			model.triangles[i].Set(SAColRead16(p), SAColRead16(p+2),
				SAColRead16(p+4), SASurfaceToVC(p[6]));
		}
	}else
		model.triangles = nil;
}

bool
CFileLoader::LoadSAVehicleColModel(RwStream *stream, uint32 id, uint32 colSize)
{
	CBaseModelInfo *mi;
	CColModel *col;
	uint8 *buf;
	SACol3 sa;

	mi = CModelInfo::GetModelInfo(id);
	if(mi == nil || mi->GetModelType() != MITYPE_VEHICLE)
		return false;
	if(colSize < 0x6C || colSize > 16u*1024u*1024u)
		return false;
	buf = (uint8*)RwMalloc(colSize);
	if(buf == nil)
		return false;
	if(RwStreamRead(stream, buf, colSize) != colSize){
		RwFree(buf);
		return false;
	}
	if(!SACol3Parse(buf, colSize, sa)){
		RwFree(buf);
		return false;
	}
	col = new CColModel;
	if(col == nil){
		RwFree(buf);
		return false;
	}
	// SACol3 contains views into buf, not owned arrays. Copy before freeing it.
	ConvertSAColModel(sa, *col);
	RwFree(buf);
	((CVehicleModelInfo*)mi)->SetEmbeddedColModel(col);
	debug("SA collision model loaded from %s.dff: %d spheres, %d boxes, %d triangles\n",
		mi->GetModelName(), col->numSpheres, col->numBoxes, col->numTriangles);
	return true;
}
static bool
LoadEmbeddedVehicleCollision(RwStream *stream, uint32 id, uint32 body, uint32 size)
{
	if(size > 0xFFFFFFFFu-body) return false;
	uint32 save = STREAMPOS(stream);
	stream->seek(body, 0);
	uint32 colSize = FindSAColChunk(stream, body+size, 4);
	bool loaded = colSize != 0 && CFileLoader::LoadSAVehicleColModel(stream, id, colSize);
	stream->seek(save, 0);
	return loaded;
}

#endif

bool
CFileLoader::LoadCollisionFileFirstTime(uint8 *buffer, uint32 size, uint8 colSlot)
{
	uint32 modelsize;
	char modelname[24];
	CBaseModelInfo *mi;
	ColHeader *header;
	int modelIndex;

	while(size > 8){
		header = (ColHeader*)buffer;
		modelsize = header->size;
		if(header->ident != 'LLOC')
			return size-8 < CDSTREAM_SECTOR_SIZE;
		if(modelsize < 24 || modelsize > size-8){
			debug("colmodel stream: invalid/truncated record %u (%u bytes left)\n", modelsize, size);
			return false;
		}
		memcpy(modelname, buffer+8, 24);
		modelname[23] = '\0';
		// Parse from the bounded stream itself: large valid records must not
		// overflow the fixed work_buff used by the loose-file loader.
		uint8 *colbody = buffer+32;
		size_t colbodysize = modelsize-24;
		size -= 8 + modelsize;
		buffer += 8 + modelsize;

		mi = CModelInfo::GetModelInfo(modelname, &modelIndex);
#ifdef SA_VEHICLE_MODELS
		if(mi && mi->GetModelType() == MITYPE_VEHICLE &&
		   ((CVehicleModelInfo*)mi)->HasEmbeddedColModel()){
			debug("colmodel %s: collision is inside the DFF, keeping it\n", modelname);
			mi = nil;
		}
#endif
		if(mi){
			CColStore::IncludeModelIndex(colSlot, modelIndex);
			CColModel *model = new CColModel;
			model->level = colSlot;
			LoadCollisionModel(colbody, colbodysize, *model, modelname);
			mi->SetColModel(model, true);
		}else{
			debug("colmodel %s can't find a modelinfo\n", modelname);
		}
	}
	return true;
}

bool
CFileLoader::LoadCollisionFile(uint8 *buffer, uint32 size, uint8 colSlot)
{
	uint32 modelsize;
	char modelname[24];
	CBaseModelInfo *mi;
	ColHeader *header;

	while(size > 8){
		header = (ColHeader*)buffer;
		modelsize = header->size;
		if(header->ident != 'LLOC')
			return size-8 < CDSTREAM_SECTOR_SIZE;
		if(modelsize < 24 || modelsize > size-8){
			debug("colmodel stream: invalid/truncated record %u (%u bytes left)\n", modelsize, size);
			return false;
		}
		memcpy(modelname, buffer+8, 24);
		modelname[23] = '\0';
		// Parse from the bounded stream itself: large valid records must not
		// overflow the fixed work_buff used by the loose-file loader.
		uint8 *colbody = buffer+32;
		size_t colbodysize = modelsize-24;
		size -= 8 + modelsize;
		buffer += 8 + modelsize;

		mi = CModelInfo::GetModelInfo(modelname, CColStore::GetSlot(colSlot)->minIndex, CColStore::GetSlot(colSlot)->maxIndex);
#ifdef SA_VEHICLE_MODELS
		if(mi && mi->GetModelType() == MITYPE_VEHICLE &&
		   ((CVehicleModelInfo*)mi)->HasEmbeddedColModel()){
			debug("colmodel %s: collision is inside the DFF, keeping it\n", modelname);
			mi = nil;
		}
#endif
		if(mi){
			if(mi->GetColModel()){
				LoadCollisionModel(colbody, colbodysize, *mi->GetColModel(), modelname);
			}else{
				CColModel *model = new CColModel;
				model->level = colSlot;
				LoadCollisionModel(colbody, colbodysize, *model, modelname);
				mi->SetColModel(model, true);
			}
		}else{
			debug("colmodel %s can't find a modelinfo\n", modelname);
		}
	}
	return true;
}

void
CFileLoader::LoadCollisionModel(uint8 *buf, size_t bufsize, CColModel &model, char *modelname)
{
	colrecord::Layout layout;
	if(!colrecord::Validate(buf, bufsize, layout)){
		debug("colmodel %s: invalid/truncated COLL body (%u bytes), retaining previous collision\n",
		      modelname, (unsigned)bufsize);
		return;
	}
	// Validation is complete. Retire any old planes/arrays before replacing them.
	model.RemoveCollisionVolumes();
	model.ownsCollisionVolumes = true;
	model.boundingSphere.radius = *(float*)buf;
	model.boundingSphere.center = *(CVector*)(buf+4);
	model.boundingBox.min = *(CVector*)(buf+16);
	model.boundingBox.max = *(CVector*)(buf+28);
	model.numSpheres = layout.count[0];
	model.numBoxes = layout.count[2];
	model.numVertices = layout.count[3];
	model.numTriangles = layout.count[4];
	// Suspension lines come from the vehicle DFF. Skip their full on-disk
	// count, not CColModel's int8 count, when locating the following sections.
	if(model.numSpheres){
		model.spheres = (CColSphere*)RwMalloc(model.numSpheres*sizeof(CColSphere));
		REGISTER_MEMPTR(&model.spheres);
		for(int i = 0; i < model.numSpheres; i++){
			uint8 *p = buf + layout.offset[0] + i*20;
			model.spheres[i].Set(*(float*)p, *(CVector*)(p+4), p[16], p[17]);
		}
	}
	if(model.numBoxes){
		model.boxes = (CColBox*)RwMalloc(model.numBoxes*sizeof(CColBox));
		REGISTER_MEMPTR(&model.boxes);
		for(int i = 0; i < model.numBoxes; i++){
			uint8 *p = buf + layout.offset[2] + i*28;
			model.boxes[i].Set(*(CVector*)p, *(CVector*)(p+12), p[24], p[25]);
		}
	}
	if(model.numVertices){
		model.vertices = (CompressedVector*)RwMalloc(model.numVertices*sizeof(CompressedVector));
		REGISTER_MEMPTR(&model.vertices);
		for(int i = 0; i < model.numVertices; i++){
			uint8 *p = buf + layout.offset[3] + i*12;
			model.vertices[i].Set(*(float*)p, *(float*)(p+4), *(float*)(p+8));
		}
	}
	if(model.numTriangles){
		model.triangles = (CColTriangle*)RwMalloc(model.numTriangles*sizeof(CColTriangle));
		REGISTER_MEMPTR(&model.triangles);
		for(int i = 0; i < model.numTriangles; i++){
			uint8 *p = buf + layout.offset[4] + i*16;
			model.triangles[i].Set(*(int32*)p, *(int32*)(p+4), *(int32*)(p+8), p[12], p[15]);
		}
	}
}

static void
GetNameAndLOD(const char *nodename, char *name, int *n)
{
	const char *underscore = nil;
	for(const char *s = nodename; *s != '\0'; s++){
		if(s[0] == '_' && (s[1] == 'l' || s[1] == 'L') && isdigit(s[2]))
			underscore = s;
	}
	// Every caller supplies name[24]. Imported frame names may be longer.
	size_t length = underscore ? (size_t)(underscore - nodename) : strlen(nodename);
	length = Min(length, (size_t)23);
	memcpy(name, nodename, length);
	name[length] = '\0';
	*n = underscore ? atoi(underscore + 2) : 0;
}

RpAtomic*
CFileLoader::FindRelatedModelInfoCB(RpAtomic *atomic, void *data)
{
	char *nodename, name[24];
	int n;
	RpClump *clump = (RpClump*)data;

	nodename = GetFrameNodeName(RpAtomicGetFrame(atomic));
	GetNameAndLOD(nodename ? nodename : "", name, &n);
	CBaseModelInfo *info = CModelInfo::GetModelInfo(name, nil);
	if(info && GetModelLoadKind(info->GetModelType()) == MODELLOAD_ATOMIC && n >= 0 && n < 3){
		CSimpleModelInfo *mi = (CSimpleModelInfo*)info;
		CVisibilityPlugins::SetAtomicRenderCallback(atomic, nil);
		mi->SetAtomic(n, atomic);
		RpClumpRemoveAtomic(clump, atomic);
		RpAtomicSetFrame(atomic, RwFrameCreate());
		CVisibilityPlugins::SetAtomicModelInfo(atomic, mi);
	}else{
		if(info)
			REVC_LOG_WARNING("Atomic %s: IDE model type %d or LOD %d is not a simple object; ignoring",
				name, info->GetModelType(), n);
		else
			debug("Can't find Atomic %s\n", name);
	}

	return atomic;
}

#ifdef LIBRW
// Angle-weighted smooth normals for geometries that ship without usable
// normals (stub (0,0,1) or the NORMALS flag missing). Runs on every loaded
// clump; meshes that already have normals pass a single flag check.
static RpAtomic*
FixClumpNormalsCB(RpAtomic *atomic, void*)
{
	rw::Geometry *g = atomic ? atomic->geometry : nil;
	if(g == nil || !meshnormals::NeedsSmoothNormals(g))
		return atomic;
	rw::Geometry *smoothed = meshnormals::BuildSmoothNormalsGeometry(g);
	if(smoothed){
		atomic->setGeometry(smoothed, 0);	// addrefs new, releases old
		smoothed->destroy();			// drop our creation ref
	}
	return atomic;
}

void
InitClump(RpClump *clump)
{
	RpClumpForAllAtomics(clump, ConvertPlatformAtomic, nil);
	RpClumpForAllAtomics(clump, FixClumpNormalsCB, nil);
}
#else
#define InitClump(clump)
#endif

struct LoadedClumpStructure {
	int atomics;
	bool invalidAtomic;
	bool skinned;
	int maxSkinBones;
};

static RpAtomic*
InspectLoadedAtomic(RpAtomic *atomic, void *data)
{
	LoadedClumpStructure *structure = (LoadedClumpStructure*)data;
	structure->atomics++;
	RpGeometry *geometry = RpAtomicGetGeometry(atomic);
	if(!geometry || !RpAtomicGetFrame(atomic)){
		structure->invalidAtomic = true;
		return atomic;
	}
	RpSkin *skin = RpSkinGeometryGetSkin(geometry);
	if(skin){
		structure->skinned = true;
		structure->maxSkinBones = Max(structure->maxSkinBones, (int)RpSkinGetNumBones(skin));
	}
	return atomic;
}

// Validate before calling the model-specific SetClump: both ped animation
// binding and vehicle hierarchy preprocessing assume a usable RW structure.
// This runs for native as well as custom DFFs and leaves native VC frame peds
// alone (an SA skin is NOT required for a VC ped).
static bool
InstallLoadedClump(RpClump *clump, CBaseModelInfo *info, const char *source, uint32 clumpVersion = 0)
{
	LoadedClumpStructure structure = { 0, false, false, 0 };
	ModelLoadKind kind = info ? GetModelLoadKind(info->GetModelType()) : MODELLOAD_UNSUPPORTED;
	bool hasRoot = clump && RpClumpGetFrame(clump);
	if(clump)
		RpClumpForAllAtomics(clump, InspectLoadedAtomic, &structure);
	RpHAnimHierarchy *hier = hasRoot && structure.skinned ? GetAnimHierarchyFromClump(clump) : nil;
	if(!IsModelClumpCompatible(kind, hasRoot, structure.atomics > 0,
	                        structure.skinned, hier != nil) || structure.invalidAtomic ||
	   (structure.skinned && (structure.maxSkinBones <= 0 ||
	                          (hier && (hier->numNodes <= 0 || structure.maxSkinBones > hier->numNodes))))){
		REVC_LOG_WARNING("DFF %s: model %s (type %d) has an incompatible clump (root=%d, atomics=%d, skin=%d, bones=%d, hierarchy=%d); refusing model",
			source, info ? info->GetModelName() : "unknown", info ? info->GetModelType() : -1,
			hasRoot, structure.atomics, structure.skinned, structure.maxSkinBones, hier ? hier->numNodes : 0);
		if(clump)
			RpClumpDestroy(clump);
		return false;
	}
	if(info->GetModelType() == MITYPE_PED)
		((CPedModelInfo*)info)->SetClumpStreamVersion(clumpVersion);
	((CClumpModelInfo*)info)->SetClump(clump);
	return true;
}

struct LoadedClumpGeometry {
	int atomics;
	bool invalid;
};

static RpAtomic*
InspectLoadedGeometry(RpAtomic *atomic, void *data)
{
	LoadedClumpGeometry *geometry = (LoadedClumpGeometry*)data;
	geometry->atomics++;
	if(!RpAtomicGetGeometry(atomic) || !RpAtomicGetFrame(atomic))
		geometry->invalid = true;
	return atomic;
}

#if defined(CUSTOM_MODELS) && defined(LIBRW)
static void
InstallCustomModel2dfxLights(CBaseModelInfo *info, const std::vector<SAStaticModel::LightEffect> &lights)
{
	if(info == nil || info->GetNum2dEffects() != 0 || lights.empty())
		return;
	const bool isStreetLamp = SAStaticModel::IsOutdoorStreetLampName(info->GetModelName());
	const size_t count = lights.size() > 32 ? 32 : lights.size();
	const int firstIdx = CModelInfo::Get2dEffectStore().allocPtr;
	if(firstIdx < 0 || firstIdx + (int)count > 32760)
		return;

	const int particleSlot = CTxdStore::FindTxdSlot("particle");
	if(particleSlot != -1){
		CTxdStore::PushCurrentTxd();
		CTxdStore::SetCurrentTxd(particleSlot);
	}

	for(size_t i = 0; i < count; i++){
		const SAStaticModel::LightEffect &fx = lights[i];
		C2dEffect *effect = CModelInfo::Get2dEffectStore().Alloc();
		if(effect == nil)
			break;
		info->Add2dEffect(effect);
		effect->pos = CVector(fx.pos[0], fx.pos[1], fx.pos[2]);
		effect->col = CRGBA(fx.r, fx.g, fx.b, fx.a ? fx.a : 200);
		effect->type = EFFECT_LIGHT;

		const bool withoutCorona = (fx.flags1 & 0x08) != 0;
		const bool atDay = (fx.flags1 & 0x20) != 0;
		const bool atNight = (fx.flags1 & 0x40) != 0;
		const bool nightOnly = isStreetLamp ? true : (!atDay || (atNight && !atDay));

		const float minCoronaDist = isStreetLamp ? 280.0f : 185.0f;
		effect->light.dist = fx.coronaDist > minCoronaDist ? fx.coronaDist : minCoronaDist;
		effect->light.range = fx.pointlightRange;
		if(isStreetLamp && effect->light.range < 18.0f)
			effect->light.range = 22.0f;
		effect->light.size = withoutCorona ? 0.0f : (fx.coronaSize > 0.0f ? fx.coronaSize : 0.85f);
		effect->light.shadowSize = fx.shadowSize;
		effect->light.shadowIntensity = fx.shadowIntensity;

		switch(fx.flashType){
		case 1:
		case 2:
			effect->light.lightType = nightOnly ? LIGHT_FLICKER_NIGHT : LIGHT_FLICKER;
			break;
		case 3:
		case 4:
			effect->light.lightType = nightOnly ? LIGHT_RANDOM_FLICKER_NIGHT : LIGHT_RANDOM_FLICKER;
			break;
		case 5:
		case 6:
			effect->light.lightType = nightOnly ? LIGHT_FLASH1_NIGHT : LIGHT_FLASH1;
			break;
		case 7:
		case 8:
			effect->light.lightType = nightOnly ? LIGHT_FLASH2_NIGHT : LIGHT_FLASH2;
			break;
		case 9:
			effect->light.lightType = nightOnly ? LIGHT_FLASH3_NIGHT : LIGHT_FLASH3;
			break;
		default:
			effect->light.lightType = nightOnly ? LIGHT_ON_NIGHT : LIGHT_ON;
			break;
		}

		effect->light.roadReflection = fx.reflection ? 1 : 0;
		effect->light.flareType = fx.flareType <= 2 ? fx.flareType : 0;

		uint8 vcFlags = 0;
		if(fx.flags1 & 0x01)
			vcFlags |= LIGHTFLAG_LOSCHECK;
		if(fx.flags1 & 0x10)
			vcFlags |= LIGHTFLAG_LONG_DIST;
		effect->light.flags = vcFlags;

		effect->light.corona = (!withoutCorona && fx.coronaName[0]) ? RwTextureRead(fx.coronaName, nil) : nil;
		if(!withoutCorona && effect->light.corona == nil && gpCoronaTexture[0]){
			effect->light.corona = gpCoronaTexture[0];
			RwTextureAddRef(effect->light.corona);
		}

		effect->light.shadow = (fx.shadowSize > 0.0f && fx.shadowName[0]) ? RwTextureRead(fx.shadowName, nil) : nil;
		if(fx.shadowSize > 0.0f && effect->light.shadow == nil && gpShadowExplosionTex){
			effect->light.shadow = gpShadowExplosionTex;
			RwTextureAddRef(effect->light.shadow);
		}
		if(effect->light.shadow == nil)
			effect->light.shadowSize = 0.0f;
	}

	if(particleSlot != -1)
		CTxdStore::PopCurrentTxd();

	// Keep static light-bearing fixtures & lampposts visible as far as their coronas
	// so coronas never float in mid-air after a short-drawDist pole disappears.
	if(info->IsBuilding() && info->GetNum2dEffects() > 0){
		CSimpleModelInfo *smi = (CSimpleModelInfo*)info;
		if(!smi->m_isBigBuilding && smi->m_lodDistances[0] > 0.0f && smi->m_lodDistances[0] < 299.0f){
			float boosted = SAStaticModel::EffectiveStaticDrawDistance(
				smi->GetModelName(), smi->m_lodDistances[0], true);
			if(boosted > smi->m_lodDistances[0])
				smi->m_lodDistances[0] = boosted;
		}
	}
}
#endif

#ifdef SA_VEHICLE_MODELS
static bool
PrepareVehicleCollision(RwStream *stream, int32 id, uint32 body, uint32 size)
{
	CVehicleModelInfo *mi = (CVehicleModelInfo*)CModelInfo::GetModelInfo(id);
	if(LoadEmbeddedVehicleCollision(stream, id, body, size)) return true;
	if(mi->m_nVehicleType != VEHICLE_TYPE_AUTOMOBILE) return true;
#ifdef CUSTOM_MODELS
	if(CCustomModels::CanServe(id)){
		// BR may ship collision separately in CLS/COL archives. Read by model
		// name, never by the VC slot whose geometry the custom car replaces.
		std::vector<uint8> block;
		colrecord::Layout layout;
		if(CCustomModels::GetCollisionBlock(mi->GetModelName(), block) &&
		   block.size() >= 24 && colrecord::Validate(block.data()+24, block.size()-24, layout)){
			CColModel *col = new CColModel;
			CFileLoader::LoadCollisionModel(block.data()+24, block.size()-24, *col, mi->GetModelName());
			mi->SetEmbeddedColModel(col); // protects model-owned collision from stock COL reloads
			return true;
		}
		REVC_LOG_WARNING("Custom car %s: neither valid embedded nor matching archive collision", mi->GetModelName());
		return false;
	}
#endif
	// SA support does not make stock IMG vehicles SA files. Their validated
	// external COLL was loaded before streaming; absence of a COL3 is normal.
	return mi->GetColModel() != nil && mi->DoesOwnColModel();
}

// Some custom vehicles ship without any usable collision (no COL3 in the DFF
// and no matching archive record). Rejecting the clump there made streaming
// remove the model and immediately re-request it, reloading the whole DFF on
// the game thread in a tight loop (thousands of retries in debug-11, the main
// spawn stutter). Give such models a coarse sphere/box from their own bounds
// instead: playable collision, loaded once.
static void
InstallFallbackVehicleCollision(RpClump *clump, CVehicleModelInfo *mi)
{
	if(mi == nil || mi->GetColModel() != nil)
		return;
	RwSphere sphere = { 0.0f, 0.0f, 0.0f, 0.0f };
	if(RpClumpGetBoundingSphere(clump, &sphere, false) == nil)
		return;
	float radius = sphere.radius;
	if(radius < 0.5f)
		radius = 0.5f;
	if(radius > 6.0f)
		radius = 6.0f;
	CVector centre(sphere.center.x, sphere.center.y, sphere.center.z);
	CColModel *col = new CColModel;
	col->boundingSphere.Set(radius, centre);
	col->boundingBox.min = CVector(centre.x - radius, centre.y - radius, centre.z - radius);
	col->boundingBox.max = CVector(centre.x + radius, centre.y + radius, centre.z + radius);
	CColSphere *volume = new CColSphere;
	volume->Set(radius, centre, SURFACE_DEFAULT, 0);
	col->spheres = volume;
	col->numSpheres = 1;
	mi->SetEmbeddedColModel(col);
}
#endif

static bool
PrepareAndInstallClump(RpClump *clump, CBaseModelInfo *info, const char *source, uint32 clumpVersion = 0)
{
	LoadedClumpGeometry geometry = { 0, false };
	if(clump)
		RpClumpForAllAtomics(clump, InspectLoadedGeometry, &geometry);
	if(!clump || !RpClumpGetFrame(clump) || !geometry.atomics || geometry.invalid){
		REVC_LOG_WARNING("DFF %s: %s has no usable root/atomic geometry", source,
			info ? info->GetModelName() : "unknown");
		if(clump)
			RpClumpDestroy(clump);
		return false;
	}
	InitClump(clump);
#if defined(CUSTOM_MODELS) && defined(LIBRW)
	if(info && info->GetNum2dEffects() == 0 &&
	   GetModelLoadKind(info->GetModelType()) == MODELLOAD_CLUMP){
		std::vector<SAStaticModel::LightEffect> clumpLights;
		SAStaticModel::ExtractClumpLights(clump, clumpLights);
		if(clumpLights.empty() && SAStaticModel::IsOutdoorStreetLampName(info->GetModelName())){
			FORLIST(lnk, clump->atomics){
				RpAtomic *a = rw::Atomic::fromClump(lnk);
				if(a && (a->object.object.flags & rw::Atomic::RENDER)){
					SAStaticModel::EstimateStreetLampLights(a, clumpLights);
					if(!clumpLights.empty())
						break;
				}
			}
		}
		InstallCustomModel2dfxLights(info, clumpLights);
	}
#endif
	return InstallLoadedClump(clump, info, source, clumpVersion);
}

void
CFileLoader::LoadModelFile(const char *filename)
{
	RwStream *stream;
	RpClump *clump;

	debug("Loading model file %s\n", filename);
	stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, filename);
	if(RwStreamFindChunk(stream, rwID_CLUMP, nil, nil)){
		clump = RpClumpStreamRead(stream);
		if(clump){
			InitClump(clump);
			RpClumpForAllAtomics(clump, FindRelatedModelInfoCB, clump);
			RpClumpDestroy(clump);
		}
	}
	RwStreamClose(stream, nil);
}

void
CFileLoader::LoadClumpFile(const char *filename)
{
	RwStream *stream;
	RpClump *clump;
	char *nodename, name[24];
	int n;
	CBaseModelInfo *mi;

	uint32 clumpVersion = 0;

	debug("Loading model file %s\n", filename);
	stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, filename);
	uint32 clumpSize = 0;
	while(RwStreamFindChunk(stream, rwID_CLUMP, &clumpSize, &clumpVersion)){
		uint32 clumpBody = STREAMPOS(stream);
		int modelIndex = -1;
		clump = RpClumpStreamRead(stream);
		if(clump){
			if(!RpClumpGetFrame(clump)){
				REVC_LOG_WARNING("DFF %s: missing clump root frame", filename);
				RpClumpDestroy(clump);
				continue;
			}
			nodename = GetFrameNodeName(RpClumpGetFrame(clump));
			GetNameAndLOD(nodename ? nodename : "", name, &n);
			mi = CModelInfo::GetModelInfo(name, &modelIndex);
#ifdef SA_VEHICLE_MODEL_NAME_FALLBACK
			if(mi == nil || !mi->IsClump()){
				// SA models and mods converted from them often keep the node
				// name of the car they were converted from, so the name in the
				// DFF may have nothing to do with the model it is used as.
				// The file name is the name the model was requested by.
				char basename[32];
				const char *base, *p;

				base = filename;
				for(p = filename; *p; p++)
					if(*p == '\\' || *p == '/')
						base = p+1;
				strncpy(basename, base, 31);
				basename[31] = '\0';
				p = strrchr(basename, '.');
				if(p)
					basename[p - basename] = '\0';
				GetNameAndLOD(basename, name, &n);
			mi = CModelInfo::GetModelInfo(name, &modelIndex);
			if(mi)
				debug("Model file %s: node name doesn't match, using file name\n", filename);
			}
#endif
			if(mi && (GetModelLoadKind(mi->GetModelType()) == MODELLOAD_CLUMP ||
			          GetModelLoadKind(mi->GetModelType()) == MODELLOAD_PED ||
			          GetModelLoadKind(mi->GetModelType()) == MODELLOAD_VEHICLE)){
#ifdef SA_VEHICLE_MODELS
				if(mi->GetModelType() == MITYPE_VEHICLE){
					bool collisionReady = PrepareVehicleCollision(stream, modelIndex, clumpBody, clumpSize);
					if(!collisionReady){
						InstallFallbackVehicleCollision(clump, (CVehicleModelInfo*)mi);
						if(((CVehicleModelInfo*)mi)->GetColModel() == nil){
							REVC_LOG_WARNING("SA car %s: missing/invalid embedded collision", mi->GetModelName());
							RpClumpDestroy(clump);
							continue;
						}
						REVC_LOG_WARNING("SA car %s: missing/invalid embedded collision; installed generated collision from model bounds", mi->GetModelName());
					}
				}
#endif
				PrepareAndInstallClump(clump, mi, filename, clumpVersion);
			}else{
				if(mi)
					REVC_LOG_WARNING("DFF %s: %s is IDE type %d, not a clump model",
						filename, mi->GetModelName(), mi->GetModelType());
				RpClumpDestroy(clump);
			}
		}
	}
	RwStreamClose(stream, nil);
}

bool
CFileLoader::LoadClumpFile(RwStream *stream, uint32 id)
{
	CBaseModelInfo *mi = CModelInfo::GetModelInfo(id);
	if(!mi || (GetModelLoadKind(mi->GetModelType()) != MODELLOAD_PED &&
	           GetModelLoadKind(mi->GetModelType()) != MODELLOAD_CLUMP)){
		REVC_LOG_WARNING("DFF stream id %u: expected ped/clump model info, got type %d",
			id, mi ? mi->GetModelType() : -1);
		return false;
	}
	uint32 clumpVersion = 0;
	if(!RwStreamFindChunk(stream, rwID_CLUMP, nil, &clumpVersion))
		return false;
	RpClump *clump = RpClumpStreamRead(stream);
	if(clump == nil)
		return false;
	return PrepareAndInstallClump(clump, mi, "stream", clumpVersion);
}

bool
CFileLoader::StartLoadClumpFile(RwStream *stream, uint32 id)
{
	CBaseModelInfo *mi = CModelInfo::GetModelInfo(id);
	if(!mi || GetModelLoadKind(mi->GetModelType()) != MODELLOAD_VEHICLE){
		REVC_LOG_WARNING("DFF stream id %u: expected vehicle model info, got type %d",
			id, mi ? mi->GetModelType() : -1);
		return false;
	}
	uint32 size = 0;
#ifdef SA_VEHICLE_MODELS
	saClumpBodyKnown = false;
#endif

	if(RwStreamFindChunk(stream, rwID_CLUMP, &size, nil)){
#ifdef SA_VEHICLE_MODELS
		// remember where the clump is; the collision inside it is read in
		// FinishLoadClumpFile, after the atomics are in
		saClumpBodyPos = STREAMPOS(stream);
		saClumpBodySize = size;
		saClumpBodyKnown = true;
#else
		(void)size;
#endif
		printf("Start loading %s\n", CModelInfo::GetModelInfo(id)->GetModelName());
		return RpClumpGtaStreamRead1(stream);
	}else{
		printf("FAILED\n");
		return false;
	}
}

bool
CFileLoader::FinishLoadClumpFile(RwStream *stream, uint32 id)
{
	CBaseModelInfo *mi = CModelInfo::GetModelInfo(id);
	if(!mi || GetModelLoadKind(mi->GetModelType()) != MODELLOAD_VEHICLE){
		REVC_LOG_WARNING("DFF stream id %u: vehicle load completed with wrong model info type %d",
			id, mi ? mi->GetModelType() : -1);
		return false;
	}
	printf("Finish loading %s\n", mi->GetModelName());
	RpClump *clump = RpClumpGtaStreamRead2(stream);

	if(clump){
#ifdef SA_VEHICLE_MODELS
		bool collisionReady = saClumpBodyKnown &&
			PrepareVehicleCollision(stream, id, saClumpBodyPos, saClumpBodySize);
		saClumpBodyKnown = false;
		if(!collisionReady){
			REVC_LOG_WARNING("Vehicle %s: no valid model collision after embedded/archive lookup; installing generated collision from model bounds", mi->GetModelName());
			InstallFallbackVehicleCollision(clump, (CVehicleModelInfo*)mi);
			if(((CVehicleModelInfo*)mi)->GetColModel() == nil){
				RpClumpDestroy(clump);
				return false;
			}
		}
#endif
		return PrepareAndInstallClump(clump, mi, "vehicle stream");
	}else{
		printf("FAILED\n");
		return false;
	}
}

CSimpleModelInfo *gpRelatedModelInfo;

#if defined(CUSTOM_MODELS) && defined(LIBRW)
struct SAStaticTxdScope {
	RwTexDictionary *previous;
	bool changed;
	SAStaticTxdScope() : previous(RwTexDictionaryGetCurrent()), changed(false) {}
	void Set(RwTexDictionary *dict) { RwTexDictionarySetCurrent(dict); changed = true; }
	~SAStaticTxdScope() { if(changed) RwTexDictionarySetCurrent(previous); }
};

struct SAStaticTextureStats {
	int uvMaterials, resolved;
};

static RpAtomic *
CountSAStaticTextures(RpAtomic *atomic, void *data)
{
	SAStaticTextureStats *stats = (SAStaticTextureStats*)data;
	rw::Geometry *g = atomic->geometry;
	if((atomic->object.object.flags & rw::Atomic::RENDER) &&
	   g && (g->numTriangles > 0 || (g->meshHeader && g->meshHeader->totalIndices >= 3)) &&
	   g->numTexCoordSets > 0){
		for(int i = 0; i < g->matList.numMaterials; i++){
			stats->uvMaterials++;
			if(g->matList.materials[i] && g->matList.materials[i]->texture)
				stats->resolved++;
		}
	}
	return atomic;
}
#endif

bool
CFileLoader::LoadAtomicFile(RwStream *stream, uint32 id)
{
	CBaseModelInfo *info = CModelInfo::GetModelInfo(id);
	if(!info || GetModelLoadKind(info->GetModelType()) != MODELLOAD_ATOMIC){
		REVC_LOG_WARNING("DFF stream id %u: expected simple model info, got type %d",
			id, info ? info->GetModelType() : -1);
		return false;
	}
	RpClump *clump;

#if defined(CUSTOM_MODELS) && defined(LIBRW)
	// Only custom IDE statics and simple objects need the SA clump path.
	// Native VC simple models still use their named _lN atomics and
	// draw-distance slots unchanged.
	bool saStatic = CCustomWorld::OwnsModelSlot(id);
	SAStaticTxdScope txdScope;
	CSimpleModelInfo *mi = (CSimpleModelInfo*)CModelInfo::GetModelInfo(id);
	if(saStatic && mi->GetModelType() == MITYPE_WEAPON &&
	   !CCustomModels::CanServe(id) &&
	   !(CStreaming::ms_aInfoForModel[id].m_size &&
	     CCustomModels::IsAutoMountedImage(_GET_INDEX(CStreaming::ms_aInfoForModel[id].m_position))))
		saStatic = false;
	if(!saStatic && mi->IsBuilding() && mi->m_numAtomics == 1 &&
	   mi->m_firstDamaged == 0 && CStreaming::ms_aInfoForModel[id].m_size)
		saStatic = CCustomModels::IsAutoMountedImage(
			_GET_INDEX(CStreaming::ms_aInfoForModel[id].m_position));
	if(!saStatic && CCustomModels::CanServe(id))
		saStatic = true;
	if(saStatic){
		// The streamer normally does this already. The model's own TXD is
		// selected for matched IMG pairs; otherwise the IDE assignment stays.
		// RpClumpStreamRead resolves material names at read time, not later.
		int32 txdSlot = mi->GetTxdSlot();
		TxdDef *txd = (txdSlot >= 0 && txdSlot < TXDSTORESIZE) ? CTxdStore::GetSlot(txdSlot) : nil;
		if(txd == nil || txd->texDict == nil){
			REVC_LOG_ERROR("SA static %s: selected TXD slot %d has not loaded",
				mi->GetModelName(), txdSlot);
			return false;
		}
		txdScope.Set(txd->texDict);
	}
#endif
	if(RwStreamFindChunk(stream, rwID_CLUMP, nil, nil)){
		clump = RpClumpStreamRead(stream);
		if(clump == nil)
			return false;
		LoadedClumpGeometry geometry = { 0, false };
		RpClumpForAllAtomics(clump, InspectLoadedGeometry, &geometry);
		if(!RpClumpGetFrame(clump) || !geometry.atomics || geometry.invalid){
			REVC_LOG_WARNING("DFF stream id %u (%s): no usable static atomics", id, info->GetModelName());
			RpClumpDestroy(clump);
			return false;
		}
		InitClump(clump);
#if defined(CUSTOM_MODELS) && defined(LIBRW)
		if(saStatic){
			bool hasDeclaredTextures = true;
			CCustomModels::GetCurrentModelHasDeclaredTextures(hasDeclaredTextures);
			SAStaticTextureStats texStats = { 0, 0 };
			RpClumpForAllAtomics(clump, CountSAStaticTextures, &texStats);
			if(hasDeclaredTextures && texStats.uvMaterials && !texStats.resolved)
				REVC_LOG_WARNING("SA static %s: no material textures resolved from TXD %s; check the names in DFF/TXD",
					mi->GetModelName(), CTxdStore::GetTxdName(mi->GetTxdSlot()));
			std::vector<SAStaticModel::LightEffect> dffLights;
			if(mi->GetNum2dEffects() == 0)
				SAStaticModel::ExtractClumpLights(clump, dffLights);
			const char *error = nil;
			RpAtomic *atomic = SAStaticModel::TakeAtomic(clump, &error);
			if(atomic){
				CVisibilityPlugins::SetAtomicRenderCallback(atomic, nil);
				if(!CCustomWorld::OwnsModelSlot(id) &&
				   (mi->m_numAtomics > 1 || mi->m_firstDamaged != 0)){
					float maxDist = mi->m_lodDistances[0];
					for(int lod = 1; lod < mi->m_numAtomics; lod++)
						if(mi->m_lodDistances[lod] > maxDist)
							maxDist = mi->m_lodDistances[lod];
					mi->m_lodDistances[0] = maxDist;
					mi->m_numAtomics = 1;
					mi->m_firstDamaged = 0;
				}
				mi->SetAtomic(0, atomic); // one draw-distance slot, all clump parts
				CVisibilityPlugins::SetAtomicModelInfo(atomic, mi);
				if(mi->GetColModel() == &CTempColModels::ms_colModelBBox){
					RpGeometry *geom = RpAtomicGetGeometry(atomic);
					if(geom){
						CVector bmin(1e30f, 1e30f, 1e30f), bmax(-1e30f, -1e30f, -1e30f);
						bool haveBounds = false;
						int32 nVerts = RpGeometryGetNumVertices(geom);
						RpMorphTarget *mt = RpGeometryGetMorphTarget(geom, 0);
						const RwV3d *verts = mt ? RpMorphTargetGetVertices(mt) : nil;
						if(verts && nVerts > 0){
							for(int32 vi = 0; vi < nVerts; vi++){
								const RwV3d &v = verts[vi];
								if(!(v.x == v.x && v.y == v.y && v.z == v.z)) continue;
								if(v.x < bmin.x) bmin.x = v.x;
								if(v.y < bmin.y) bmin.y = v.y;
								if(v.z < bmin.z) bmin.z = v.z;
								if(v.x > bmax.x) bmax.x = v.x;
								if(v.y > bmax.y) bmax.y = v.y;
								if(v.z > bmax.z) bmax.z = v.z;
								haveBounds = true;
							}
						}
						if(haveBounds){
							CVector mid = (bmin + bmax) * 0.5f;
							CVector halfExt = (bmax - bmin) * 0.5f;
							float rad = halfExt.Magnitude();
								if(rad > 1.5f && rad < 4000.0f &&
								   CPools::GetColModelPool() &&
								   CPools::GetColModelPool()->EnsureFree(8)){
									CColModel *col = new CColModel();
									if(col){
										col->boundingBox.Set(bmin, bmax);
										col->boundingSphere.Set(rad, mid);
										col->level = LEVEL_GENERIC;
										std::vector<CEntity*> relink;
										CWorld::AdvanceCurrentScanCode();
										const uint16 scanCode = CWorld::GetCurrentScanCode();
										CWorld::ForEachAllocatedSector([&](CSector *sec){
											static const int kStaticLists[6] = {
												ENTITYLIST_BUILDINGS, ENTITYLIST_BUILDINGS_OVERLAP,
												ENTITYLIST_OBJECTS, ENTITYLIST_OBJECTS_OVERLAP,
												ENTITYLIST_DUMMIES, ENTITYLIST_DUMMIES_OVERLAP
											};
											for(int lk = 0; lk < 6; lk++){
												CPtrList &lst = sec->m_lists[kStaticLists[lk]];
												for(CPtrNode *nd = lst.first; nd; nd = nd->next){
													CEntity *ent = (CEntity*)nd->item;
													if(ent && ent->m_scanCode != scanCode &&
													   (uint32)ent->GetModelIndex() == id &&
													   !ent->bIsBIGBuilding){
														ent->m_scanCode = scanCode;
														relink.push_back(ent);
													}
												}
											}
										});
										// Remove BEFORE replacing mi's colModel so GetBoundRect() matches
										// the sectors/lists the entity was originally inserted into.
										for(size_t ri = 0; ri < relink.size(); ri++)
											CWorld::Remove(relink[ri]);
										mi->SetColModel(col, true);
										for(int lvl = 0; lvl < NUM_LEVELS; lvl++){
											for(CPtrNode *nd = CWorld::GetBigBuildingList((eLevelName)lvl).first; nd; nd = nd->next){
												CEntity *bigEnt = (CEntity*)nd->item;
												if(!bigEnt) continue;
												CBaseModelInfo *bigMi = CModelInfo::GetModelInfo(bigEnt->GetModelIndex());
												if(bigMi && bigMi->IsSimple()){
													CSimpleModelInfo *lodSmi = (CSimpleModelInfo*)bigMi;
													if(lodSmi->GetRelatedModel() == mi &&
													   !lodSmi->DoesOwnColModel() &&
													   lodSmi->GetColModel() == &CTempColModels::ms_colModelBBox)
														lodSmi->SetColModel(col, false);
												}
											}
										}
										if(!relink.empty()){
											if(CPools::GetPtrNodePool()){
												size_t est = relink.size() * 4 + 256;
												if(est > 65536) est = 65536;
												CPools::GetPtrNodePool()->EnsureFree((int32)est);
											}
											for(size_t ri = 0; ri < relink.size(); ri++)
												CWorld::Add(relink[ri]);
										}
									}
								}
						}
					}
				}
				if(mi->GetNum2dEffects() == 0){
					if(dffLights.empty() && SAStaticModel::IsOutdoorStreetLampName(mi->GetModelName()))
						SAStaticModel::EstimateStreetLampLights(atomic, dffLights);
					InstallCustomModel2dfxLights(mi, dffLights);
				}
			}else
				REVC_LOG_ERROR("SA static %s: cannot use DFF (%s)",
					mi->GetModelName(), error ? error : "unknown reason");
			RpClumpDestroy(clump);
			return atomic != nil;
		}
#endif
		gpRelatedModelInfo = (CSimpleModelInfo*)info;
		RpClumpForAllAtomics(clump, SetRelatedModelInfoCB, clump);
		RpClumpDestroy(clump);
		return gpRelatedModelInfo->GetRwObject() != nil;
	}
	return false;
}

RpAtomic*
CFileLoader::SetRelatedModelInfoCB(RpAtomic *atomic, void *data)
{
	char *nodename, name[24];
	int n;
	RpClump *clump = (RpClump*)data;

	nodename = GetFrameNodeName(RpAtomicGetFrame(atomic));
	GetNameAndLOD(nodename ? nodename : "", name, &n);
	if(n < 0 || n >= 3){
		REVC_LOG_WARNING("DFF %s: invalid static atomic LOD index %d (%s)",
			gpRelatedModelInfo->GetModelName(), n, name);
		return atomic;
	}
	CVisibilityPlugins::SetAtomicRenderCallback(atomic, nil);
	gpRelatedModelInfo->SetAtomic(n, atomic);
	RpClumpRemoveAtomic(clump, atomic);
	RpAtomicSetFrame(atomic, RwFrameCreate());
	CVisibilityPlugins::SetAtomicModelInfo(atomic, gpRelatedModelInfo);
	return atomic;
}

RpClump*
CFileLoader::LoadAtomicFile2Return(const char *filename)
{
	RwStream *stream;
	RpClump *clump;

	clump = nil;
	debug("Loading model file %s\n", filename);
	stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, filename);
	if(RwStreamFindChunk(stream, rwID_CLUMP, nil, nil))
		clump = RpClumpStreamRead(stream);
	if(clump)
		InitClump(clump);
	RwStreamClose(stream, nil);
	return clump;
}

static RwTexture*
MoveTexturesCB(RwTexture *texture, void *pData)
{
	RwTexDictionaryAddTexture((RwTexDictionary*)pData, texture);
	return texture;
}

void
CFileLoader::AddTexDictionaries(RwTexDictionary *dst, RwTexDictionary *src)
{
	RwTexDictionaryForAllTextures(src, MoveTexturesCB, dst);
}

#define isLine3(l, a, b, c) ((l[0] == a) && (l[1] == b) && (l[2] == c))
#define isLine4(l, a, b, c, d) ((l[0] == a) && (l[1] == b) && (l[2] == c) && (l[3] == d))

void
CFileLoader::LoadObjectTypes(const char *filename)
{
	enum {
		NONE,
		OBJS,
		MLO,	// unused but enum still has it
		TOBJ,
		WEAP,
		HIER,
		CARS,
		PEDS,
		TWODFX,
		TXDP
	};
	char *line;
	int fd;
	int section;
	int id;
	int minID, maxID;

	section = NONE;
	minID = INT32_MAX;
	maxID = -1;
	debug("Loading object types from %s...\n", filename);

	fd = CFileMgr::OpenFile(filename, "rb");
	assert(fd > 0);
	for(line = CFileLoader::LoadLine(fd); line; line = CFileLoader::LoadLine(fd)){
		if(*line == '\0' || *line == '#')
			continue;

		if(section == NONE){
			if(isLine4(line, 'o','b','j','s')) section = OBJS;
			else if(isLine4(line, 't','o','b','j')) section = TOBJ;
			else if(isLine4(line, 'w','e','a','p')) section = WEAP;
			else if(isLine4(line, 'h','i','e','r')) section = HIER;
			else if(isLine4(line, 'c','a','r','s')) section = CARS;
			else if(isLine4(line, 'p','e','d','s')) section = PEDS;
			else if(isLine4(line, '2','d','f','x')) section = TWODFX;
			else if(isLine4(line, 't','x','d','p')) section = TXDP;
		}else if(isLine3(line, 'e','n','d')){
			section = NONE;
		}else switch(section){
		case OBJS:
			id = LoadObject(line);
			if(id > maxID) maxID = id;
			if(id < minID) minID = id;
			break;
		case TOBJ:
			id = LoadTimeObject(line);
			if(id > maxID) maxID = id;
			if(id < minID) minID = id;
			break;
		case WEAP:
			LoadWeaponObject(line);
			break;
		case HIER:
			LoadClumpObject(line);
			break;
		case CARS:
			LoadVehicleObject(line);
			break;
		case PEDS:
			LoadPedObject(line);
			break;
		case TWODFX:
			Load2dEffect(line);
			break;
		case TXDP:
		{
			char childName[32], parentName[32];
			if(sscanf(line, "%31[^, \t]%*[, \t]%31[^, \t\r\n]", childName, parentName) == 2){
				int childSlot = CTxdStore::FindTxdSlot(childName);
				int parentSlot = CTxdStore::FindTxdSlot(parentName);
				if(parentSlot == -1 && CTxdStore::HasFreeSlot())
					parentSlot = CTxdStore::AddTxdSlot(parentName);
				if(childSlot >= 0 && parentSlot >= 0 && childSlot != parentSlot)
					CTxdStore::SetTxdParent(childSlot, parentSlot);
			}
			break;
		}
		}
	}
	CFileMgr::CloseFile(fd);

	for(id = minID; id <= maxID; id++){
		CSimpleModelInfo *mi = (CSimpleModelInfo*)CModelInfo::GetModelInfo(id);
		if(mi && mi->IsBuilding())
			mi->SetupBigBuilding(minID, maxID);
	}
}

void
SetModelInfoFlags(CSimpleModelInfo *mi, uint32 flags)
{
	mi->m_wetRoadReflection =	!!(flags & 1);
	mi->m_noFade =	!!(flags & 2);
	mi->m_drawLast =	!!(flags & (4|8));
	mi->m_additive =	!!(flags & 8);
	mi->m_isSubway =	!!(flags & 0x10);
	mi->m_ignoreLight =	!!(flags & 0x20);
	mi->m_noZwrite =	!!(flags & 0x40);
	mi->m_noShadows =	!!(flags & 0x80);
	mi->m_ignoreDrawDist =	!!(flags & 0x100);
	mi->m_isCodeGlass =	!!(flags & 0x200);
	mi->m_isArtistGlass =	!!(flags & 0x400);
}

int
CFileLoader::LoadObject(const char *line)
{
	int id, numObjs;
	char model[24], txd[24];
	float dist[3];
	uint32 flags;
	int damaged;
	CSimpleModelInfo *mi;

	if(sscanf(line, "%d %23s %23s %d", &id, model, txd, &numObjs) != 4)
		return 0;	// game returns return value

	// A numObjs outside 1..3 leaves dist/flags unset and later indexes
	// the three-entry lod distance and atomic tables with it.
	if(numObjs < 1 || numObjs > 3){
		debug("OBJS: bad numObjs %d (%s)\n", numObjs, model);
		return 0;
	}
	flags = 0;
	memset(dist, 0, sizeof(dist));

	switch(numObjs){
	case 1:
		sscanf(line, "%d %23s %23s %d %f %d",
			&id, model, txd, &numObjs, &dist[0], &flags);
		damaged = 0;
		break;
	case 2:
		sscanf(line, "%d %23s %23s %d %f %f %d",
			&id, model, txd, &numObjs, &dist[0], &dist[1], &flags);
		damaged = dist[0] < dist[1] ?	// Are distances increasing?
			0 :	// Yes, no damage model
			1;	// No, 1 is damaged
		break;
	case 3:
		sscanf(line, "%d %23s %23s %d %f %f %f %d",
			&id, model, txd, &numObjs, &dist[0], &dist[1], &dist[2], &flags);
		damaged = dist[0] < dist[1] ?	// Are distances increasing?
				(dist[1] < dist[2] ? 0 : 2) :	// Yes, only 2 can still be a damage model
			1;	// No, 1 and 2 are damaged
		break;
	}

	mi = CModelInfo::AddSimpleModel(id);
	if(mi == nil)
		return 0;
	mi->SetModelName(model);
	mi->SetNumAtomics(numObjs);
	mi->SetLodDistances(dist);
	SetModelInfoFlags(mi, flags);
	mi->m_firstDamaged = damaged;
	mi->SetTexDictionary(txd);
	MatchModelString(model, id);

	return id;
}

int
CFileLoader::LoadTimeObject(const char *line)
{
	int id, numObjs;
	char model[24], txd[24];
	float dist[3];
	uint32 flags;
	int timeOn, timeOff;
	int damaged;
	CTimeModelInfo *mi, *other;

	if(sscanf(line, "%d %23s %23s %d", &id, model, txd, &numObjs) != 4)
		return 0;	// game returns return value

	// As in LoadObject: an out-of-range numObjs leaves the parsed
	// fields half-set and later indexes fixed-size tables with it.
	if(numObjs < 1 || numObjs > 3){
		debug("TOBJ: bad numObjs %d (%s)\n", numObjs, model);
		return 0;
	}
	flags = 0;
	timeOn = timeOff = 0;
	memset(dist, 0, sizeof(dist));

	switch(numObjs){
	case 1:
		sscanf(line, "%d %23s %23s %d %f %d %d %d",
			&id, model, txd, &numObjs, &dist[0], &flags, &timeOn, &timeOff);
		damaged = 0;
		break;
	case 2:
		sscanf(line, "%d %23s %23s %d %f %f %d %d %d",
			&id, model, txd, &numObjs, &dist[0], &dist[1], &flags, &timeOn, &timeOff);
		damaged = dist[0] < dist[1] ?	// Are distances increasing?
			0 :	// Yes, no damage model
			1;	// No, 1 is damaged
		break;
	case 3:
		sscanf(line, "%d %23s %23s %d %f %f %f %d %d %d",
			&id, model, txd, &numObjs, &dist[0], &dist[1], &dist[2], &flags, &timeOn, &timeOff);
		damaged = dist[0] < dist[1] ?	// Are distances increasing?
				(dist[1] < dist[2] ? 0 : 2) :	// Yes, only 2 can still be a damage model
			1;	// No, 1 and 2 are damaged
		break;
	}

	mi = CModelInfo::AddTimeModel(id);
	if(mi == nil)
		return 0;
	mi->SetModelName(model);
	mi->SetNumAtomics(numObjs);
	mi->SetLodDistances(dist);
	SetModelInfoFlags(mi, flags);
	mi->m_firstDamaged = damaged;
	mi->SetTimes(timeOn, timeOff);
	mi->SetTexDictionary(txd);
	other = mi->FindOtherTimeModel();
	if(other)
		other->SetOtherTimeModel(id);
	MatchModelString(model, id);

	return id;
}

int
CFileLoader::LoadWeaponObject(const char *line)
{
	int id, numObjs;
	char model[24], txd[24], animFile[16];
	float dist;
	CWeaponModelInfo *mi;

	sscanf(line, "%d %23s %23s %15s %d %f", &id, model, txd, animFile, &numObjs, &dist);

	mi = CModelInfo::AddWeaponModel(id);
	if(mi == nil)
		return 0;
	mi->SetModelName(model);
	mi->SetNumAtomics(1);
	mi->m_lodDistances[0] = dist;
	mi->SetTexDictionary(txd);
	mi->SetAnimFile(animFile);
	mi->SetColModel(&CTempColModels::ms_colModelWeapon);
	MatchModelString(model, id);
	return id;
}

void
CFileLoader::LoadClumpObject(const char *line)
{
	int id;
	char model[24], txd[24];
	CClumpModelInfo *mi;

	if(sscanf(line, "%d %23s %23s", &id, model, txd) == 3){
		mi = CModelInfo::AddClumpModel(id);
		if(mi == nil)
			return;
		mi->SetModelName(model);
		mi->SetTexDictionary(txd);
		mi->SetColModel(&CTempColModels::ms_colModelBBox);
	}
}

void
CFileLoader::LoadVehicleObject(const char *line)
{
	int id;
	char model[24], txd[24];
	char type[8], handlingId[16], gamename[32], animFile[16], vehclass[12];
	uint32 frequency, comprules;
	int32 level, misc;
	float wheelScale;
	CVehicleModelInfo *mi;
	char *p;

	sscanf(line, "%d %23s %23s %7s %15s %31s %15s %11s %d %d %x %d %f",
		&id, model, txd,
		type, handlingId, gamename, animFile, vehclass,
		&frequency, &level, &comprules, &misc, &wheelScale);

	mi = CModelInfo::AddVehicleModel(id);
	if(mi == nil)
		return;
	mi->SetModelName(model);
	mi->SetTexDictionary(txd);
	mi->SetAnimFile(animFile);
	for(p = gamename; *p; p++)
		if(*p == '_') *p = ' ';
	// The field holds 9 characters and the terminator; a longer name in
	// the IDE is cut, the way the custom model path already writes it.
	strncpy(mi->m_gameName, gamename, sizeof(mi->m_gameName) - 1);
	mi->m_gameName[sizeof(mi->m_gameName) - 1] = '\0';
	mi->m_level = level;
	mi->m_compRules = comprules;

	// The type column names the runtime class. The SA spelling of every class the
	// engine instantiates is accepted, so a converted data set does not have to be
	// translated into the VC subset first.
	if(strcmp(type, "car") == 0 || strcmp(type, "van") == 0){
		mi->m_nVehicleType = VEHICLE_TYPE_AUTOMOBILE;
		mi->m_wheelId = misc;
		mi->m_wheelScale = wheelScale;
	}else if(strcmp(type, "truck") == 0){
		REVC_LOG_INFO("LoadVehicleObject: vehicle %d (%s) subtype 'truck' mapped to 'van'", id, model);
		mi->m_nVehicleType = VEHICLE_TYPE_AUTOMOBILE;
		mi->m_wheelId = misc;
		mi->m_wheelScale = wheelScale;
	}else if(strcmp(type, "mtruck") == 0){
		mi->m_nVehicleType = VEHICLE_TYPE_MTRUCK;
		mi->m_wheelId = misc;
		mi->m_wheelScale = wheelScale;
	}else if(strcmp(type, "quad") == 0){
		mi->m_nVehicleType = VEHICLE_TYPE_QUAD;
		mi->m_wheelId = misc;
		mi->m_wheelScale = wheelScale;
	}else if(strcmp(type, "heli") == 0){
		mi->m_nVehicleType = VEHICLE_TYPE_HELI;
		mi->m_wheelId = misc;
		mi->m_wheelScale = wheelScale;
	}else if(strcmp(type, "plane") == 0){
		mi->m_nVehicleType = VEHICLE_TYPE_PLANE;
		mi->m_wheelId = misc;
		mi->m_wheelScale = wheelScale;
	}else if(strcmp(type, "f_plane") == 0){
		mi->m_nVehicleType = VEHICLE_TYPE_FPLANE;
		mi->m_planeLodId = misc;
		mi->m_wheelScale = 1.0f;
	}else if(strcmp(type, "boat") == 0){
		mi->m_nVehicleType = VEHICLE_TYPE_BOAT;
	}else if(strcmp(type, "train") == 0){
		mi->m_nVehicleType = VEHICLE_TYPE_TRAIN;
	}else if(strcmp(type, "bike") == 0){
		mi->m_nVehicleType = VEHICLE_TYPE_BIKE;
		mi->m_bikeSteerAngle = misc;
		mi->m_wheelScale = wheelScale;
	}else if(strcmp(type, "bmx") == 0){
		mi->m_nVehicleType = VEHICLE_TYPE_BMX;
		mi->m_bikeSteerAngle = misc;
		mi->m_wheelScale = wheelScale;
	}else if(strcmp(type, "trailer") == 0){
		mi->m_nVehicleType = VEHICLE_TYPE_TRAILER;
		mi->m_wheelId = misc;
		mi->m_wheelScale = wheelScale;
	}else
		assert(0);

	// A model whose handling line this build does not name would otherwise fall
	// on the zeroed record and drive with no mass, no grip and no engine. Give
	// it the handling of its class instead, the same way a custom model does.
	mi->m_handlingId = mod_HandlingManager.GetHandlingId(handlingId);
	if(mi->m_handlingId < 0){
		switch(mi->m_nVehicleType){
		case VEHICLE_TYPE_BIKE:
		case VEHICLE_TYPE_BMX:    mi->m_handlingId = HANDLING_BIKE; break;
		case VEHICLE_TYPE_BOAT:   mi->m_handlingId = HANDLING_PREDATOR; break;
		case VEHICLE_TYPE_HELI:   mi->m_handlingId = HANDLING_MAVERICK; break;
		case VEHICLE_TYPE_PLANE:  mi->m_handlingId = HANDLING_SEAPLANE; break;
		default:                  mi->m_handlingId = HANDLING_LANDSTAL; break;
		}
		REVC_LOG_INFO("vehicles.ide: %s has no handling line, using the %s default",
			handlingId, mi->m_nVehicleType == VEHICLE_TYPE_BIKE ? "bike" : "car");
	}

	if(strcmp(vehclass, "normal") == 0)
		mi->m_vehicleClass = CCarCtrl::NORMAL;
	else if(strcmp(vehclass, "poorfamily") == 0)
		mi->m_vehicleClass = CCarCtrl::POOR;
	else if(strcmp(vehclass, "richfamily") == 0)
		mi->m_vehicleClass = CCarCtrl::RICH;
	else if(strcmp(vehclass, "executive") == 0)
		mi->m_vehicleClass = CCarCtrl::EXEC;
	else if(strcmp(vehclass, "worker") == 0)
		mi->m_vehicleClass = CCarCtrl::WORKER;
	else if(strcmp(vehclass, "big") == 0)
		mi->m_vehicleClass = CCarCtrl::BIG;
	else if(strcmp(vehclass, "taxi") == 0)
		mi->m_vehicleClass = CCarCtrl::TAXI;
	else if(strcmp(vehclass, "moped") == 0)
		mi->m_vehicleClass = CCarCtrl::MOPED;
	else if(strcmp(vehclass, "motorbike") == 0)
		mi->m_vehicleClass = CCarCtrl::MOTORBIKE;
	else if(strcmp(vehclass, "leisureboat") == 0)
		mi->m_vehicleClass = CCarCtrl::LEISUREBOAT;
	else if(strcmp(vehclass, "workerboat") == 0)
		mi->m_vehicleClass = CCarCtrl::WORKERBOAT;
	else if(strcmp(vehclass, "ignore") == 0) {
		mi->m_vehicleClass = -1;
		return;
	}
	CCarCtrl::AddToCarArray(id, mi->m_vehicleClass);
	mi->m_frequency = frequency;
}

// CFileLoader::LoadPedObject, 0x5B7420. The ide row carries fourteen fields;
// the last three name the voice set, and the two radio stations are stored
// one past what the file says because -1 means "none".
void
CFileLoader::LoadPedObject(const char *line)
{
	if(strncasecmp(line, "FEET_OFFSET", 11) == 0 &&
	   (line[11] == '\0' || line[11] == '=' || (uint8)line[11] <= ' ')){
		const char *p = line + 11;
		while(*p && (*p == '=' || (uint8)*p <= ' '))
			p++;
		float feetOffset = 0.0f;
		if(sscanf(p, "%f", &feetOffset) == 1)
			CPedModelInfo::SetFeetOffset(feetOffset);
		return;
	}

	int id;
	char model[24], txd[24];
	char pedType[24], pedStats[24], animGroup[24], animFile[16];
	char pedVoiceType[16] = "", voiceMin[56] = "", voiceMax[60] = "";
	int32 carsCanDrive = 0, pedFlags = 0;
	int32 radio1 = -1, radio2 = -1;
	CPedModelInfo *mi;

	// SA writes the masks as hex and without a sign, so they are read as one.
	// Accept 10..14 fields (older/BR tables may omit radio2 or trailing voice fields,
	// or carry a per-ped float feetOffset in field 12).
	int fields = sscanf(line, "%d %23s %23s %23s %23s %23s %x %x %15s %d %d %15s %55s %59s",
	                    &id, model, txd,
	                    pedType, pedStats, animGroup, &carsCanDrive, &pedFlags,
	                    animFile, &radio1, &radio2,
	                    pedVoiceType, voiceMin, voiceMax);
	if(fields < 10)
		return;
	float perPedFeetOffset = -1.0f;
	if(fields == 10 || fields == 11){
		char opt1[16] = "", opt2[56] = "", opt3[60] = "", opt4[32] = "";
		int alt = sscanf(line, "%*d %*23s %*23s %*23s %*23s %*23s %*x %*x %*15s %*d %15s %55s %59s %31s",
		                 opt1, opt2, opt3, opt4);
		if(fields == 10 && alt >= 1 && strncasecmp(opt1, "PED_TYPE_", 9) == 0){
			radio2 = -1;
			strncpy(pedVoiceType, opt1, sizeof(pedVoiceType) - 1);
			pedVoiceType[sizeof(pedVoiceType) - 1] = '\0';
			if(alt >= 2){
				strncpy(voiceMin, opt2, sizeof(voiceMin) - 1);
				voiceMin[sizeof(voiceMin) - 1] = '\0';
			}
			if(alt >= 3){
				char *end = nil;
				float f = strtof(opt3, &end);
				if(alt == 3 && end != opt3 && *end == '\0' && f > 0.0f && f < 5.0f){
					perPedFeetOffset = f;
				}else{
					strncpy(voiceMax, opt3, sizeof(voiceMax) - 1);
					voiceMax[sizeof(voiceMax) - 1] = '\0';
				}
			}
			if(alt >= 4){
				char *end = nil;
				float f = strtof(opt4, &end);
				if(end != opt4 && *end == '\0' && f > 0.0f && f < 5.0f)
					perPedFeetOffset = f;
			}
		}else if(alt == 1 && strchr(opt1, '.') != nil){
			char *end = nil;
			float f = strtof(opt1, &end);
			if(end != opt1 && *end == '\0' && f > 0.0f && f < 5.0f){
				radio2 = -1;
				perPedFeetOffset = f;
			}
		}else if(fields == 10){
			radio2 = -1;
		}
		if(perPedFeetOffset <= 0.0f && fields == 11){
			pedVoiceType[0] = '\0';
			voiceMin[0] = '\0';
			voiceMax[0] = '\0';
		}
	}else{
		if(fields == 12){
			char *end = nil;
			float f = strtof(pedVoiceType, &end);
			if(end != pedVoiceType && *end == '\0' && f > 0.0f && f < 5.0f){
				perPedFeetOffset = f;
				pedVoiceType[0] = '\0';
			}
			voiceMin[0] = '\0';
			voiceMax[0] = '\0';
		}else if(fields == 13){
			voiceMax[0] = '\0';
		}else if(fields >= 14){
			char opt5[32] = "";
			if(sscanf(line, "%*d %*23s %*23s %*23s %*23s %*23s %*x %*x %*15s %*d %*d %*15s %*55s %*59s %31s", opt5) == 1){
				char *end = nil;
				float f = strtof(opt5, &end);
				if(end != opt5 && *end == '\0' && f > 0.0f && f < 5.0f)
					perPedFeetOffset = f;
			}
		}
	}

	mi = CModelInfo::AddPedModel(id);
	if(mi == nil)
		return;
	mi->SetModelName(model);
	mi->SetTexDictionary(txd);
	mi->SetAnimFile(animFile);
	if(perPedFeetOffset > 0.0f)
		mi->SetModelFeetOffset(perPedFeetOffset);
	mi->SetColModel(&CTempColModels::ms_colModelPed1);
	mi->m_pedType = CPedType::FindPedType(pedType);
	if(mi->m_pedType == NUM_PEDTYPES)
		mi->m_pedType = PEDTYPE_CIVMALE;
	// The stats array is indexed by this value later, so an unknown name has to
	// fall back to a real entry instead of running off the end of it.
	mi->m_pedStatType = CPedStats::GetPedStatType(pedStats);
	if(mi->m_pedStatType == PEDSTAT_NONE)
		mi->m_pedStatType = PEDSTAT_STD_MISSION;
	// Every style san Andreas names in peds.ide is a group id in its own right,
	// including MAN, VAN and COACH: the table carries those spellings, so the
	// name is looked up as written.
	int32 animGroupId;
	for(animGroupId = 0; animGroupId < NUM_ANIM_ASSOC_GROUPS; animGroupId++){
		const char *groupName = CAnimManager::GetAnimGroupName((AssocGroupId)animGroupId);
		if(groupName && strcasecmp(animGroup, groupName) == 0)
			break;
	}
	// An IDE naming a group the tables do not define falls back to the
	// standard set rather than pointing at an out-of-range id.
	if(animGroupId >= NUM_ANIM_ASSOC_GROUPS)
		animGroupId = ANIM_GROUP_DEFAULT;
	mi->m_animGroup = (AssocGroupId)animGroupId;
	mi->m_carsCanDrive = (uint16)carsCanDrive;
	mi->m_nPedFlags = (uint16)pedFlags;
	// The race comes from the first letter of the model name, not from the row.
	mi->m_nRace = (uint8)CPopulation::FindPedRaceFromName(model);
	// SA stores `radio + 1` because its eRadioID starts at zero for the first
	// station and -1 means "none". The station numbering this fork still uses
	// is Vice City's, so the offset is applied when the radio layer is
	// converted; until then the raw ide value is kept so nothing shifts by one.
	mi->radio1 = (int8)radio1;
	mi->radio2 = (int8)radio2;
	// The two remaining fields are the voice set and the range of voices in it.
	// A row from an older ide can leave them off; sscanf then returns short and
	// the ped keeps the defaults its constructor set.
	mi->m_nPedAudioType = -1;
	mi->m_nVoiceMin = -1;
	mi->m_nVoiceMax = -1;
	mi->m_nVoiceId = -1;
	if(pedVoiceType[0]){
		eAudioPedType audioType = CPedVoice::GetAudioPedType(pedVoiceType);
		mi->m_nPedAudioType = (int16)audioType;
		mi->m_nVoiceMin = CPedVoice::GetVoice(voiceMin, audioType);
		mi->m_nVoiceMax = CPedVoice::GetVoice(voiceMax, audioType);
		mi->m_nVoiceId = mi->m_nVoiceMin;
	}
}

void
CFileLoader::Load2dEffect(const char *line)
{
	int id, r, g, b, a, type, ptype;
	float x, y, z;
	char corona[32], shadow[32];
	int shadowIntens, lightType, roadReflection, flare, flags, probability;
	CBaseModelInfo *mi;
	C2dEffect *effect;
	char *p;

	if(sscanf(line, "%d %f %f %f %d %d %d %d %d", &id, &x, &y, &z, &r, &g, &b, &a, &type) != 9)
		return;

	CTxdStore::PushCurrentTxd();
	CTxdStore::SetCurrentTxd(CTxdStore::FindTxdSlot("particle"));

	// A 2dfx row can name a model the IDE never defined, and the effect
	// store can be full; both read as "no effect" instead of a nil write.
	mi = CModelInfo::GetModelInfo(id);
	if(mi == nil)
		return;
	effect = CModelInfo::Get2dEffectStore().Alloc();
	if(effect == nil)
		return;
	mi->Add2dEffect(effect);
	effect->pos = CVector(x, y, z);
	effect->col = CRGBA(r, g, b, a);
	effect->type = type;

	switch(effect->type){
	case EFFECT_LIGHT:
		// The two quoted texture names: a row without both quotes, or with
		// a name longer than the buffer, must not walk or write past either.
		while(*line && *line++ != '"');
		p = corona;
		while(*line && *line != '"' && p < corona + sizeof(corona) - 1) *p++ = *line++;
		*p = '\0';
		if(*line == '"')
			line++;

		while(*line && *line++ != '"');
		p = shadow;
		while(*line && *line != '"' && p < shadow + sizeof(shadow) - 1) *p++ = *line++;
		*p = '\0';
		if(*line == '"')
			line++;

		sscanf(line, "%f %f %f %f %d %d %d %d %d",
			&effect->light.dist,
			&effect->light.range,
			&effect->light.size,
			&effect->light.shadowSize,
			&shadowIntens, &lightType, &roadReflection, &flare, &flags);
		effect->light.corona = RwTextureRead(corona, nil);
		effect->light.shadow = RwTextureRead(shadow, nil);
		effect->light.shadowIntensity = shadowIntens;
#if defined(CUSTOM_MODELS) && defined(LIBRW)
		if(SAStaticModel::IsOutdoorStreetLampName(mi->GetModelName())){
			switch(lightType){
			case LIGHT_ON: lightType = LIGHT_ON_NIGHT; break;
			case LIGHT_FLICKER: lightType = LIGHT_FLICKER_NIGHT; break;
			case LIGHT_RANDOM_FLICKER: lightType = LIGHT_RANDOM_FLICKER_NIGHT; break;
			case LIGHT_FLASH1: lightType = LIGHT_FLASH1_NIGHT; break;
			case LIGHT_FLASH2: lightType = LIGHT_FLASH2_NIGHT; break;
			case LIGHT_FLASH3: lightType = LIGHT_FLASH3_NIGHT; break;
			}
		}
#endif
		effect->light.lightType = lightType;
		effect->light.roadReflection = roadReflection;
		effect->light.flareType = flare;

		if(flags & LIGHTFLAG_FOG_ALWAYS)
			flags &= ~LIGHTFLAG_FOG_NORMAL;
		effect->light.flags = flags;
		break;

	case EFFECT_PARTICLE:
		sscanf(line, "%d %f %f %f %d %d %d %d %d %d %f %f %f %f",
			&id, &x, &y, &z, &r, &g, &b, &a, &type,
			&effect->particle.particleType,
			&effect->particle.dir.x,
			&effect->particle.dir.y,
			&effect->particle.dir.z,
			&effect->particle.scale);
		break;

	case EFFECT_ATTRACTOR:
		sscanf(line, "%d %f %f %f %d %d %d %d %d %d %f %f %f %d",
			&id, &x, &y, &z, &r, &g, &b, &a, &type,
			&flags,
			&effect->attractor.dir.x,
			&effect->attractor.dir.y,
			&effect->attractor.dir.z,
			&probability);
		effect->attractor.type = flags;
#ifdef FIX_BUGS
		effect->attractor.probability = Clamp(probability, 0, 255);
#else
		effect->attractor.probability = probability;
#endif
		break;
	case EFFECT_PED_ATTRACTOR:
		sscanf(line, "%d %f %f %f %d %d %d %d %d %d %f %f %f %f %f %f",
			&id, &x, &y, &z, &r, &g, &b, &a, &type,
			&ptype,
			&effect->pedattr.queueDir.x,
			&effect->pedattr.queueDir.y,
			&effect->pedattr.queueDir.z,
			&effect->pedattr.useDir.x,
			&effect->pedattr.useDir.y,
			&effect->pedattr.useDir.z);
		effect->pedattr.type = ptype;
		break;
	}

	CTxdStore::PopCurrentTxd();
}

void
CFileLoader::LoadScene(const char *filename)
{
	// ZONE, CULL, OCCL, PICK and PATH sections came from the level DAT list -
	// navig.zon, info.zon, cull.ipl, occlu.ipl and paths.ipl. None of those
	// files is read any more, so only instances remain.
	enum {
		NONE,
		INST,
		CARS,
	};
	char *line;
	int fd;
	int section;

	section = NONE;
	debug("Creating objects from %s...\n", filename);

	fd = CFileMgr::OpenFile(filename, "rb");
	assert(fd > 0);
	for(line = CFileLoader::LoadLine(fd); line; line = CFileLoader::LoadLine(fd)){
		while((unsigned char)line[0] == 0xEF &&
		      (unsigned char)line[1] == 0xBB &&
		      (unsigned char)line[2] == 0xBF)
			line += 3;
		while(*line == ' ' || *line == '\t')
			line++;
		for(char *c = line; *c != '\0'; c++){
			if(*c == '#' || *c == ';' || (*c == '/' && c[1] == '/')){
				*c = '\0';
				break;
			}
		}
		size_t len = strlen(line);
		while(len > 0 && (line[len - 1] == ' ' || line[len - 1] == '\t'))
			line[--len] = '\0';
		if(*line == '\0')
			continue;

		if(section == NONE){
			if(isLine4(line, 'i','n','s','t')) section = INST;
			else if(isLine4(line, 'c','a','r','s')) section = CARS;
		}else if(isLine3(line, 'e','n','d')){
			section = NONE;
		}else switch(section){
		case INST:
			LoadObjectInstance(line);
			break;
		case CARS:
			LoadCarGenerator(line, 0);
			break;
		}
	}
	CFileMgr::CloseFile(fd);

	debug("Finished loading IPL\n");
}

// SA CFileLoader::LoadCarGenerator (0x5B4740) / (0x537990).
//
// An IPL "cars" line is: x y z angle modelId colour1 colour2 flags alarm lock
// minDelay maxDelay. The flags word is a bitfield: bit 0 forces the spawn, bit 1
// lifts the population limit.
void
CFileLoader::LoadCarGenerator(const char *line, int32 iplId)
{
	CFileCarGenerator carGen;
	int32 flags;
	memset(&carGen, 0, sizeof(carGen));

	if(sscanf(line, "%f %f %f %f %d %d %d %d %d %d %d %d",
	          &carGen.m_vecPosn.x, &carGen.m_vecPosn.y, &carGen.m_vecPosn.z,
	          &carGen.m_fAngle,
	          &carGen.m_nModelId,
	          &carGen.m_nPrimaryColor,
	          &carGen.m_nSecondaryColor,
	          &flags,
	          &carGen.m_nAlarmChance,
	          &carGen.m_nDoorLockChance,
	          &carGen.m_nMinDelay,
	          &carGen.m_nMaxDelay) != 12)
		return;
	carGen.m_nFlags = (uint32)flags;

	int32 index = CTheCarGenerators::CreateCarGenerator(carGen.m_vecPosn, carGen.m_fAngle,
		carGen.m_nModelId, carGen.m_nPrimaryColor, carGen.m_nSecondaryColor,
		carGen.m_bForceSpawn, carGen.m_nAlarmChance, carGen.m_nDoorLockChance,
		carGen.m_nMinDelay, carGen.m_nMaxDelay, iplId, carGen.m_bIgnorePopulationLimit);
	if(index >= 0)
		CTheCarGenerators::Get(index)->SwitchOn();
}

static void
ScaleMatrixAxes(RwMatrix *xform, const float scale[3])
{
	if(scale == nil)
		return;
	const float sx = (std::isfinite(scale[0]) && std::fabs(scale[0]) >= 1.0e-4f) ? scale[0] : 1.0f;
	const float sy = (std::isfinite(scale[1]) && std::fabs(scale[1]) >= 1.0e-4f) ? scale[1] : 1.0f;
	const float sz = (std::isfinite(scale[2]) && std::fabs(scale[2]) >= 1.0e-4f) ? scale[2] : 1.0f;
	if(sx == 1.0f && sy == 1.0f && sz == 1.0f)
		return;
	xform->right.x *= sx; xform->right.y *= sx; xform->right.z *= sx;
	xform->up.x    *= sy; xform->up.y    *= sy; xform->up.z    *= sy;
	xform->at.x    *= sz; xform->at.y    *= sz; xform->at.z    *= sz;
}

static void
BuildMatrixFromQuatPos(RwMatrix *xform, const float pos[3], const float quat[4], const float scale[3] = nil)
{
	double norm = (double)quat[0]*quat[0] + (double)quat[1]*quat[1] +
	              (double)quat[2]*quat[2] + (double)quat[3]*quat[3];
	float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f;
	if(norm > 1.0e-12){
		double inv = 1.0 / sqrt(norm);
		qx = -(float)(quat[0] * inv);
		qy = -(float)(quat[1] * inv);
		qz = -(float)(quat[2] * inv);
		qw =  (float)(quat[3] * inv);
	}
	float x2 = qx + qx, y2 = qy + qy, z2 = qz + qz;
	float xx = qx * x2, xy = qx * y2, xz = qx * z2;
	float yy = qy * y2, yz = qy * z2, zz = qz * z2;
	float wx = qw * x2, wy = qw * y2, wz = qw * z2;

	RwMatrixSetIdentity(xform);
	xform->right.x = 1.0f - (yy + zz);
	xform->up.x    = xy - wz;
	xform->at.x    = xz + wy;
	xform->right.y = xy + wz;
	xform->up.y    = 1.0f - (xx + zz);
	xform->at.y    = yz - wx;
	xform->right.z = xz - wy;
	xform->up.z    = yz + wx;
	xform->at.z    = 1.0f - (xx + yy);
	ScaleMatrixAxes(xform, scale);
	xform->pos.x   = pos[0];
	xform->pos.y   = pos[1];
	xform->pos.z   = pos[2];
	RwMatrixUpdate(xform);
}

static void
CreatePlacedObjectInstance(int id, int area, RwMatrix *xform)
{
	CSimpleModelInfo *mi = (CSimpleModelInfo*)CModelInfo::GetModelInfo(id);
	if(mi == nil || !mi->IsSimple()){
		RwMatrixDestroy(xform);
		return;
	}

	if(!CStreaming::IsObjectInCdImage(id))
		debug("Not in cdimage %s\n", mi->GetModelName());

	CEntity *entity;
	if(mi->GetObjectID() == -1){
		if(ThePaths.IsPathObject(id)){
			entity = new CTreadable;
			ThePaths.RegisterMapObject((CTreadable*)entity);
		}else
			entity = new CBuilding;
		entity->SetModelIndexNoCreate(id);
		entity->GetMatrix() = CMatrix(xform);
#ifdef CUSTOM_MODELS
		// The archive's map replaces the island, so its entities are not part
		// of any Vice City level; streaming must treat them as generic.
		entity->m_level = CCustomModels::ReplacesNativeWorldMap()
			? LEVEL_GENERIC
			: CTheZones::GetLevelFromPosition(&entity->GetPosition());
#else
		entity->m_level = CTheZones::GetLevelFromPosition(&entity->GetPosition());
#endif
		entity->m_area = (int8)(area & 0xFF);
		if(mi->IsBuilding()){
			if(mi->m_isBigBuilding)
				entity->SetupBigBuilding();
			if(mi->m_isSubway)
				entity->bIsSubway = true;
		}
		if(mi->GetLargestLodDistance() < 2.0f)
			entity->bIsVisible = false;
		CWorld::Add(entity);

		CColModel *col = entity->GetColModel();
		if(col && (col->numSpheres || col->numBoxes || col->numTriangles)){
			if(col->level != 0)
				CColStore::GetBoundingBox(col->level).ContainRect(entity->GetBoundRect());
		}else
			entity->bUsesCollision = false;

		if(col){
			const CVector &u = entity->GetMatrix().GetUp();
			const float upMag = std::sqrt(u.x*u.x + u.y*u.y + u.z*u.z);
			if(entity->GetPosition().z + col->boundingBox.min.z * upMag < 6.0f)
				entity->bUnderwater = true;
		}
	}else{
		entity = new CDummyObject;
		entity->SetModelIndexNoCreate(id);
		entity->GetMatrix() = CMatrix(xform);
		CWorld::Add(entity);
		if(IsGlass(entity->GetModelIndex()) && !mi->m_isArtistGlass)
			entity->bIsVisible = false;
#ifdef CUSTOM_MODELS
		// The archive's map replaces the island, so its entities are not part
		// of any Vice City level; streaming must treat them as generic.
		entity->m_level = CCustomModels::ReplacesNativeWorldMap()
			? LEVEL_GENERIC
			: CTheZones::GetLevelFromPosition(&entity->GetPosition());
#else
		entity->m_level = CTheZones::GetLevelFromPosition(&entity->GetPosition());
#endif
		entity->m_area = (int8)(area & 0xFF);
	}

	RwMatrixDestroy(xform);
}

void
CFileLoader::LoadObjectInstance(int id, int area, const float pos[3], const float quat[4])
{
	LoadObjectInstance(id, area, pos, quat, nil);
}

void
CFileLoader::LoadObjectInstance(int id, int area, const float pos[3], const float quat[4], const float scale[3])
{
	RwMatrix *xform = RwMatrixCreate();
	BuildMatrixFromQuatPos(xform, pos, quat, scale);
	CreatePlacedObjectInstance(id, area, xform);
}

void
CFileLoader::LoadObjectInstance(const char *line)
{
	int id;
	char name[24];
	RwV3d trans, scale, axis;
	float angle;
	RwMatrix *xform;
	float area;
	int lod;

	if(sscanf(line, "%d %23s %f %f %f %f %f %f %f %f %f %f %f",
	          &id, name, &area,
	          &trans.x, &trans.y, &trans.z,
	          &scale.x, &scale.y, &scale.z,
	          &axis.x, &axis.y, &axis.z, &angle) == 13){
		angle = -RADTODEG(2.0f * Acos(angle));
		xform = RwMatrixCreate();
		RwMatrixRotate(xform, &axis, angle, rwCOMBINEREPLACE);
		const float sc[3] = { scale.x, scale.y, scale.z };
		ScaleMatrixAxes(xform, sc);
		RwMatrixUpdate(xform);
		RwMatrixTranslate(xform, &trans, rwCOMBINEPOSTCONCAT);
		CreatePlacedObjectInstance(id, (int)area, xform);
		return;
	}

	if(sscanf(line, "%d %23s %f %f %f %f %f %f %f %f %f %f",
	          &id, name,
	          &trans.x, &trans.y, &trans.z,
	          &scale.x, &scale.y, &scale.z,
	          &axis.x, &axis.y, &axis.z, &angle) == 12){
		angle = -RADTODEG(2.0f * Acos(angle));
		xform = RwMatrixCreate();
		RwMatrixRotate(xform, &axis, angle, rwCOMBINEREPLACE);
		const float sc[3] = { scale.x, scale.y, scale.z };
		ScaleMatrixAxes(xform, sc);
		RwMatrixUpdate(xform);
		RwMatrixTranslate(xform, &trans, rwCOMBINEPOSTCONCAT);
		CreatePlacedObjectInstance(id, 0, xform);
		return;
	}

	float pos[3], quat[4];
	int matched = sscanf(line, "%d %23s %f %f %f %f %f %f %f %f %d",
	                     &id, name, &area,
	                     &pos[0], &pos[1], &pos[2],
	                     &quat[0], &quat[1], &quat[2], &quat[3], &lod);
	if(matched == 10 || matched == 11)
		LoadObjectInstance(id, (int)area, pos, quat);
}

void
CFileLoader::ReloadObjectTypes(const char *filename)
{
	enum {
		NONE,
		OBJS,
		TOBJ,
		TWODFX
	};
	char *line;
	int section = NONE;
	CModelInfo::ReInit2dEffects();
	debug("Reloading object types from %s...\n", filename);

	CFileMgr::ChangeDir("\\DATA\\MAPS\\");
	int fd = CFileMgr::OpenFile(filename, "r");
	assert(fd > 0);
	CFileMgr::ChangeDir("\\");
	for (line = CFileLoader::LoadLine(fd); line; line = CFileLoader::LoadLine(fd)) {
		if (*line == '\0' || *line == '#')
			continue;

		if (section == NONE) {
			if (isLine4(line, 'o','b','j','s')) section = OBJS;
			else if (isLine4(line, 't','o','b','j')) section = TOBJ;
			else if (isLine4(line, '2','d','f','x')) section = TWODFX;
		} else if (isLine3(line, 'e','n','d')) {
			section = NONE;
		} else {
			switch (section) {
				case OBJS:
				case TOBJ:
					ReloadObject(line);
					break;
				case TWODFX:
					Load2dEffect(line);
					break;
				default:
					break;
			}
		}
	}
	CFileMgr::CloseFile(fd);
}

void
CFileLoader::ReloadObject(const char *line)
{
	int id, numObjs;
	char model[24], txd[24];
	float dist[3];
	uint32 flags;
	CSimpleModelInfo *mi;

	if(sscanf(line, "%d %23s %23s %d", &id, model, txd, &numObjs) != 4)
		return;

	// See LoadObject: dist/flags must start settled and numObjs in range.
	if(numObjs < 1 || numObjs > 3){
		printf("Can't reload %s\n", model);
		return;
	}
	flags = 0;
	memset(dist, 0, sizeof(dist));

	switch(numObjs){
	case 1:
		sscanf(line, "%d %23s %23s %d %f %d",
			&id, model, txd, &numObjs, &dist[0], &flags);
		break;
	case 2:
		sscanf(line, "%d %23s %23s %d %f %f %d",
			&id, model, txd, &numObjs, &dist[0], &dist[1], &flags);
		break;
	case 3:
		sscanf(line, "%d %23s %23s %d %f %f %f %d",
			&id, model, txd, &numObjs, &dist[0], &dist[1], &dist[2], &flags);
		break;
	}

	mi = (CSimpleModelInfo*) CModelInfo::GetModelInfo(id);
	if (
#ifdef FIX_BUGS
		mi &&
#endif
	    mi->GetModelType() == MITYPE_SIMPLE && !strcmp(mi->GetModelName(), model) && mi->m_numAtomics == numObjs) {
		mi->SetLodDistances(dist);
		SetModelInfoFlags(mi, flags);
	} else {
		printf("Can't reload %s\n", model);
	}
}

// unused mobile function - crashes
void
CFileLoader::ReLoadScene(const char *filename)
{
	char *line;
	CFileMgr::ChangeDir("\\DATA\\");
	int fd = CFileMgr::OpenFile(filename, "r");
	assert(fd > 0);
	CFileMgr::ChangeDir("\\");

	for (line = CFileLoader::LoadLine(fd); line; line = CFileLoader::LoadLine(fd)) {
		if (*line == '#')
			continue;

		if (strncmp(line, "EXIT", 4) == 0)
			break;

		if (strncmp(line, "IDE", 3) == 0) {
			LoadObjectTypes(line + 4);
		}
	}
	CFileMgr::CloseFile(fd);
}
