#ifndef __GTA_FILELOADER_H__
#define __GTA_FILELOADER_H__

class CFileLoader
{
	static char ms_line[256];
public:
	static void InitialiseWorld(void);
	static char *LoadLine(int fd);
	static RwTexDictionary *LoadTexDictionary(const char *filename);
	static void LoadCollisionFile(const char *filename, uint8 colSlot);
	static bool LoadCollisionFileFirstTime(uint8 *buffer, uint32 size, uint8 colSlot);
	static bool LoadCollisionFile(uint8 *buffer, uint32 size, uint8 colSlot);
	static void LoadCollisionModel(uint8 *buf, size_t bufsize, struct CColModel &model, char *name);
	static void LoadModelFile(const char *filename);
	static RpAtomic *FindRelatedModelInfoCB(RpAtomic *atomic, void *data);
	static void LoadClumpFile(const char *filename);
	static bool LoadClumpFile(RwStream *stream, uint32 id);
	static bool StartLoadClumpFile(RwStream *stream, uint32 id);
	static bool FinishLoadClumpFile(RwStream *stream, uint32 id);
#ifdef SA_VEHICLE_MODELS
	// reads the collision model that SA stores inside a vehicle DFF and installs
	// it on the model info (returns false for models without one)
	static bool LoadSAVehicleColModel(RwStream *stream, uint32 id, uint32 colSize);
#endif
	static bool LoadAtomicFile(RwStream *stream, uint32 id);
	static RpAtomic *SetRelatedModelInfoCB(RpAtomic *atomic, void *data);
	static RpClump *LoadAtomicFile2Return(const char *filename);
	static void AddTexDictionaries(RwTexDictionary *dst, RwTexDictionary *src);

	static void LoadObjectTypes(const char *filename);
	static int LoadObject(const char *line);
	static int LoadTimeObject(const char *line);
	static int LoadWeaponObject(const char *line);
	static void LoadClumpObject(const char *line);
	static void LoadVehicleObject(const char *line);
	static void LoadPedObject(const char *line);
	static void Load2dEffect(const char *line);

	static void LoadScene(const char *filename);
	static void LoadCarGenerator(const char *line, int32 iplId);
	static void LoadObjectInstance(const char *line);
	static void LoadObjectInstance(int id, int area, const float pos[3], const float quat[4]);
	static void LoadObjectInstance(int id, int area, const float pos[3], const float quat[4], const float scale[3]);

	static void ReloadObjectTypes(const char *filename);
	static void ReloadObject(const char *line);
	static void ReLoadScene(const char *filename); // unused mobile function
};

#endif // __GTA_FILELOADER_H__
