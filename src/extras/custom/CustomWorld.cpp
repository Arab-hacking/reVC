#include "common.h"
#include "CustomWorld.h"
#include "ModelIndices.h"

#ifdef CUSTOM_MODELS

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
#include <unordered_set>
#include <unordered_map>
#include <functional>
#include <cctype>

#include "BrCollisionFormat.h"
#include "CustomColFormat.h"
#include "CustomModels.h"
#include "CustomWorldFormat.h"
#include "SAStaticModel.h"
#include "ModelNameIndex.h"
#include "SavehDiag.h"
#include "ModelInfo.h"
#include "TimeModelInfo.h"
#include "PedType.h"
#include "PedVoice.h"
#include "Population.h"
#include "CarCtrl.h"
#include "AnimManager.h"
#include "cHandlingDataMgr.h"
#include "FileLoader.h"
#include "TxdStore.h"
#include "TempColModels.h"
#include "ColStore.h"
#include "ColModel.h"
#include "Pools.h"
#include "Streaming.h"
#include "WaterLevel.h"
#include "World.h"
#include "Game.h"

namespace {

// CEntity::m_modelIndex is signed int16; BR IDs such as 42927 cannot be used
// as indices. Leave the stock VC ID range intact and pack BR models into
// unused int16 slots. Neither the original BR ID nor LOD indices are ever
// handed directly to CModelInfo or CStreaming.
const int FIRST_BR_SLOT = 4900;
std::map<int, int> modelSlots;
std::map<int, int> weaponSlots;
std::map<int, std::string> weaponIdeAnims;
std::map<std::string, int> nameSlots;
std::vector<bool> brSlots; // allocated after the game's heap is initialized
struct AutoLodChain {
    int lod1Slot;
    int lod2Slot;
};
std::map<int, AutoLodChain> lodChainByNearSlot;
std::unordered_set<int> lodTargetSlots;
std::unordered_set<int> selfFarProxySlots;
bool ideLoaded = false, collisionLoaded = false;

struct IdeContext : customworld::ModelIndex {
    unsigned files, parsed, bad, overlong;
    bool hasFeetOffset;
    float feetOffset;
    std::unordered_set<std::string> lodIdeNames;
    IdeContext() : files(0), parsed(0), bad(0), overlong(0), hasFeetOffset(false), feetOffset(1.04f) {}
};

void ReadIde(const char *path, const unsigned char *data, size_t size, void *user)
{
    IdeContext &ctx = *(IdeContext *)user;
    ctx.files++;
    bool isLodFile = false;
    bool isVehModsFile = false;
    if(path) {
        std::string lp = customworld::Lower(path);
        if(lp.size() >= 7 && lp.compare(lp.size() - 7, 7, "lod.ide") == 0 &&
           (lp.size() == 7 || lp[lp.size() - 8] == '/' || lp[lp.size() - 8] == '\\'))
            isLodFile = true;
        if(lp.size() >= 12 && lp.compare(lp.size() - 12, 12, "veh_mods.ide") == 0 &&
           (lp.size() == 12 || lp[lp.size() - 13] == '/' || lp[lp.size() - 13] == '\\'))
            isVehModsFile = true;
    }
    customworld::Stats stats = customworld::ParseIde(data, size,
        [&ctx, isLodFile, isVehModsFile](const customworld::Model &m) {
            ctx.Add(m, isVehModsFile);
            if(isLodFile)
                ctx.lodIdeNames.insert(customworld::Lower(m.name));
        },
        [&ctx](const std::string &child, const std::string &parent) {
            ctx.AddTxdParent(child, parent);
        });
    ctx.parsed += (unsigned)stats.records;
    ctx.bad += (unsigned)stats.rejected;
    ctx.overlong += (unsigned)stats.overlong;
    if(stats.hasFeetOffset) {
        ctx.hasFeetOffset = true;
        ctx.feetOffset = stats.feetOffset;
    }
    if(stats.rejected || stats.overlong)
        CUSTOM_LOG("BR IDE %s: %u accepted, %u invalid, %u long line(s)\n",
            path, (unsigned)stats.records, (unsigned)stats.rejected, (unsigned)stats.overlong);
}

struct ColContext {
    unsigned installed, replaced, invalid, missing, full;
    int freeModels;
    ColContext() : installed(0), replaced(0), invalid(0), missing(0), full(0), freeModels(0) {}
};

// A complete, checked VC COLL block comes from a COL/CLS entry in custom/img/.
// These models own their collisions independently of RW object streaming.
void InstallCollision(const char *name, const uint8_t *game, size_t size, ColContext &ctx)
{
    std::string key = customworld::Lower(customworld::ModelName(name));
    std::map<std::string, int>::const_iterator it = nameSlots.find(key);
    if(it == nameSlots.end()) { ctx.missing++; return; }
    CBaseModelInfo *mi = CModelInfo::GetModelInfo(it->second);
    if(!mi || !mi->IsBuilding()) return;
    std::vector<customcolformat::Block> blocks;
    if(customcolformat::Index(game, size, blocks) || blocks.size() != 1 ||
       customworld::Lower(customworld::ModelName(blocks[0].name)) != key ||
       !customcolformat::ValidVC(game, size)) { ctx.invalid++; return; }
    bool replacing = mi->DoesOwnColModel() && mi->GetColModel() != nil;
    if(ctx.freeModels + (int)replacing <= 100) { ctx.full++; return; }
    if(replacing) { ctx.freeModels++; ctx.replaced++; }
    mi->DeleteCollisionModel();
    CColModel *col = new CColModel;
    col->level = 0; // not an IMG collision slot that the engine may evict
    char modelName[24];
    std::snprintf(modelName, sizeof(modelName), "%s", name);
    CFileLoader::LoadCollisionModel((uint8_t *)game+32, size-32, *col, modelName);
    mi->SetColModel(col, true);
    ctx.freeModels--;
    ctx.installed++;
}

void ReadCollision(const char *name, const unsigned char *block, size_t size, void *user)
{
    ColContext &ctx = *(ColContext *)user;
    std::map<std::string, int>::const_iterator it =
        nameSlots.find(customworld::Lower(customworld::ModelName(name)));
    if(it == nameSlots.end()) { ctx.missing++; return; }
    CBaseModelInfo *mi = CModelInfo::GetModelInfo(it->second);
    if(!mi || !mi->IsBuilding()) return;
    std::vector<uint8_t> game;
    if(!brcollision::Convert(block, size, game)) { ctx.invalid++; return; }
    InstallCollision(name, game.data(), game.size(), ctx);
}

void ReadGameCollision(const char *name, const unsigned char *block, size_t size, void *user)
{
    InstallCollision(name, block, size, *(ColContext *)user);
}

bool HasWorldCollisionTarget(const char *name, void *)
{
    std::map<std::string, int>::const_iterator it =
        nameSlots.find(customworld::Lower(customworld::ModelName(name)));
    return it != nameSlots.end() && CModelInfo::GetModelInfo(it->second)->IsBuilding();
}

struct IplContext {
    unsigned files, parsed, bad, overlong, placed, duplicates, linkedLod, noModel, noAsset, outside, capacity;
    std::unordered_set<customworld::PlacementKey, customworld::PlacementHash> seen;
    std::map<std::string, unsigned> unknownNames, missingDffNames;
    customimg::ModelNameIndex nativeBuildings;
    IplContext() : files(0), parsed(0), bad(0), overlong(0), placed(0), duplicates(0), linkedLod(0),
                   noModel(0), noAsset(0), outside(0), capacity(0), nativeBuildings(MAX_MODEL_NAME) {
        // A partial IMG pack can leave most of the 100k IPL placements without
        // a new IDE slot. Searching 32k model-info entries for each miss would
        // be quadratic. Resolve by *name* among already registered VC buildings;
        // unlike source IPL IDs, these slots can safely reach CFileLoader.
        nativeBuildings.Reserve(FIRST_BR_SLOT);
        for(int id = 0; id < FIRST_BR_SLOT; id++) {
            CBaseModelInfo *mi = CModelInfo::GetModelInfo(id);
            if(mi && mi->IsBuilding()) nativeBuildings.Add(mi->GetModelName(), id);
        }
    }
};

int FindSlot(const customworld::Instance &inst,
             const customimg::ModelNameIndex *nativeBuildings = nullptr)
{
    if(inst.name.empty()) {
        std::map<int, int>::const_iterator id = modelSlots.find(inst.id);
        if(id != modelSlots.end())
            return id->second;
        if(inst.id >= 0 && inst.id < FIRST_BR_SLOT && !CCustomModels::ReplacesNativeWorldMap()) {
            CBaseModelInfo *mi = CModelInfo::GetModelInfo(inst.id);
            if(mi && mi->IsBuilding()) return inst.id;
        }
        return -1;
    }
    std::string key = customworld::Lower(inst.name);
    std::map<int, int>::const_iterator id = modelSlots.find(inst.id);
    if(id != modelSlots.end() &&
       customworld::Lower(CModelInfo::GetModelInfo(id->second)->GetModelName()) == key)
        return id->second;
    // A missing IDE id may still be identified by its name; never pass an
    // untranslated BR numeric ID into the native VC model-info array.
    std::map<std::string, int>::const_iterator named = nameSlots.find(key);
    if(named != nameSlots.end()) return named->second;
    // An IPL can legitimately name a VC building absent from the selected
    // custom IDE. Do not rewire its LOD metadata; placements alone may use
    // the pre-indexed stock building slot. PlaceInstance still checks DFF and
    // collision. Never use an unregistered custom BR slot or its source ID.
    return nativeBuildings ? nativeBuildings->Find(inst.name.c_str()) : -1;
}

void LinkLods(const std::vector<customworld::Instance> &instances, IplContext &ctx)
{
    std::unordered_map<int, size_t> byLineIdx;
    byLineIdx.reserve(instances.size());
    for(size_t n = 0; n < instances.size(); n++) {
        int lineIdx = instances[n].instIndex >= 0 ? instances[n].instIndex : (int)n;
        byLineIdx[lineIdx] = n;
    }
    struct LodPair {
        CSimpleModelInfo *nearModel;
        CSimpleModelInfo *farModel;
        bool nearWasBig;
    };
    std::vector<LodPair> pairs;
    for(size_t n = 0; n < instances.size(); n++) {
        const customworld::Instance &near = instances[n];
        if(near.lod < 0)
            continue;
        std::unordered_map<int, size_t>::const_iterator farIt = byLineIdx.find(near.lod);
        if(farIt == byLineIdx.end() || farIt->second == n)
            continue;
        int nearSlot = FindSlot(near, &ctx.nativeBuildings);
        int farSlot = FindSlot(instances[farIt->second], &ctx.nativeBuildings);
        if(nearSlot < 0 || farSlot < 0 || nearSlot == farSlot) continue;
        CBaseModelInfo *nearInfo = CModelInfo::GetModelInfo(nearSlot);
        CBaseModelInfo *farInfo = CModelInfo::GetModelInfo(farSlot);
        if(!nearInfo || !farInfo || !nearInfo->IsBuilding() || !farInfo->IsBuilding()) continue;
        CSimpleModelInfo *nearModel = (CSimpleModelInfo *)nearInfo;
        CSimpleModelInfo *farModel = (CSimpleModelInfo *)farInfo;
        farModel->m_isBigBuilding = true;
        farModel->m_drawLast = false;
        farModel->SetRelatedModel(nearModel);
        if(!farModel->DoesOwnColModel() && nearModel->GetColModel() &&
           nearModel->GetColModel() != &CTempColModels::ms_colModelBBox)
            farModel->SetColModel(nearModel->GetColModel(), false);
        lodTargetSlots.insert(farSlot);
        selfFarProxySlots.erase(nearSlot);
        LodPair p = { nearModel, farModel, false };
        pairs.push_back(p);
        ctx.linkedLod++;
    }
    for(size_t i = 0; i < pairs.size(); i++)
        pairs[i].nearWasBig = pairs[i].nearModel->m_isBigBuilding != 0;
    for(int pass = 0; pass < 2; pass++) {
        for(size_t i = 0; i < pairs.size(); i++) {
            bool wantBig = (pass == 1);
            if(pairs[i].nearWasBig != wantBig) continue;
            CSimpleModelInfo *nearModel = pairs[i].nearModel;
            CSimpleModelInfo *farModel = pairs[i].farModel;
            farModel->m_lodDistances[2] = wantBig
                ? nearModel->m_lodDistances[0]
                : std::min(nearModel->m_lodDistances[0], 300.0f);
            if(farModel->m_lodDistances[0] < farModel->m_lodDistances[2] + 50.0f)
                farModel->m_lodDistances[0] = farModel->m_lodDistances[2] + 300.0f;
        }
    }
}

void PlaceInstance(const customworld::Instance &inst, IplContext &ctx)
{
    int slot = FindSlot(inst, &ctx.nativeBuildings);
    if(slot < 0) {
        ctx.noModel++;
        ctx.unknownNames[inst.name.empty() ? ("id:" + std::to_string(inst.id))
                                           : customworld::Lower(inst.name)]++;
        return;
    }

    CBaseModelInfo *mi = CModelInfo::GetModelInfo(slot);
    if(!mi || !mi->IsBuilding() || mi->GetColModel() == nil) {
        ctx.noModel++;
        ctx.unknownNames[inst.name.empty() ? ("id:" + std::to_string(inst.id))
                                           : customworld::Lower(inst.name)]++;
        return;
    }
    if(!CCustomModels::HasModelFile(mi->GetModelName()) &&
       !CStreaming::ms_aInfoForModel[slot].m_size) {
        ctx.noAsset++;
        ctx.missingDffNames[inst.name.empty() ? ("id:" + std::to_string(inst.id))
                                              : customworld::Lower(inst.name)]++;
        return;
    }
    CColModel *col = mi->GetColModel();
    float limit[3];
    for(int k = 0; k < 3; k++) {
        float lo = k == 0 ? col->boundingBox.min.x : k == 1 ? col->boundingBox.min.y : col->boundingBox.min.z;
        float hi = k == 0 ? col->boundingBox.max.x : k == 1 ? col->boundingBox.max.y : col->boundingBox.max.z;
        limit[k] = std::max(std::fabs(lo), std::fabs(hi)) * std::fabs(inst.scale[k]);
    }
    // Reject invalid geometry/coordinates, not positions outside the stock
    // grid: CWorld allocates extra sectors on demand in either direction.
    float radius = std::sqrt(limit[0]*limit[0]+limit[1]*limit[1]+limit[2]*limit[2]) + 1.0f;
    if(!std::isfinite(radius) ||
       !std::isfinite(inst.pos[0]-radius) || !std::isfinite(inst.pos[0]+radius) ||
       !std::isfinite(inst.pos[1]-radius) || !std::isfinite(inst.pos[1]+radius) ||
       WorldSectorIndex(inst.pos[0]-radius, WORLD_MIN_X, SECTOR_SIZE_X) == INT_MIN ||
       WorldSectorIndex(inst.pos[0]+radius, WORLD_MIN_X, SECTOR_SIZE_X) == INT_MAX ||
       WorldSectorIndex(inst.pos[1]-radius, WORLD_MIN_Y, SECTOR_SIZE_Y) == INT_MIN ||
       WorldSectorIndex(inst.pos[1]+radius, WORLD_MIN_Y, SECTOR_SIZE_Y) == INT_MAX) {
        ctx.outside++; return;
    }
    customworld::PlacementKey key(slot, inst);
    if(ctx.seen.find(key) != ctx.seen.end()) { ctx.duplicates++; return; }

    // All BR models installed here have m_objectId == -1, i.e. CBuilding.
    // Grow stable pool blocks BEFORE entering CEntity::Add: it creates one
    // pointer node per covered sector, and those nodes may already be linked
    // from vanilla IPLs. A rotated bbox is contained by this sphere. Leave a
    // small reserve for the rest of the game; physical allocation/handle
    // failure is still reported instead of overflowing a fixed pool.
    double nx = std::ceil(2.0 * radius / SECTOR_SIZE_X) + 2.0;
    double ny = std::ceil(2.0 * radius / SECTOR_SIZE_Y) + 2.0;
    // Bound allocation for a single corrupt/giant collision, not map location.
    if(nx * ny > 8192.0) { ctx.capacity++; return; }
    int nodes = (int)nx * (int)ny;
    if(!CPools::GetBuildingPool()->EnsureFree(101) ||
       !CPools::GetPtrNodePool()->EnsureFree(nodes + 10000)) {
        ctx.capacity++; return;
    }
#ifdef ANDROID
    if(CColModel *col = mi->GetColModel())
        col->level = LEVEL_GENERIC;
#endif
    CFileLoader::LoadObjectInstance(slot, inst.interior & 0xFF, inst.pos, inst.quat, inst.scale);
    ctx.seen.insert(key);
    ctx.placed++;

    // Auto-spawn paired distant LOD BigBuilding(s) from data/lods.info (lod.ide)
    std::map<int, AutoLodChain>::const_iterator lodIt = lodChainByNearSlot.find(slot);
    if(lodIt != lodChainByNearSlot.end()) {
        int lodSlots[2] = { lodIt->second.lod1Slot, lodIt->second.lod2Slot };
        for(int li = 0; li < 2; li++) {
            int lodSlot = lodSlots[li];
            if(lodSlot < 0) continue;
            CBaseModelInfo *lodInfo = CModelInfo::GetModelInfo(lodSlot);
            if(!lodInfo || !lodInfo->IsBuilding() || lodInfo->GetColModel() == nil) continue;
            if(!CCustomModels::HasModelFile(lodInfo->GetModelName()) &&
               !CStreaming::ms_aInfoForModel[lodSlot].m_size)
                continue;
            // An IPL in the SA layout lists its LOD entries itself (that is
            // what LinkLods pairs up), so this exact placement may already
            // exist - or may still arrive as a direct entry. Register the
            // spawn the same way PlaceInstance registers its own, or the
            // LOD ends up as two big buildings on the same spot.
            customworld::PlacementKey lodKey(lodSlot, inst);
            if(ctx.seen.find(lodKey) != ctx.seen.end()) { ctx.duplicates++; continue; }
            if(!CPools::GetBuildingPool()->EnsureFree(101) ||
               !CPools::GetPtrNodePool()->EnsureFree(10010))
                break;
            CFileLoader::LoadObjectInstance(lodSlot, inst.interior & 0xFF, inst.pos, inst.quat, inst.scale);
            ctx.seen.insert(lodKey);
            ctx.linkedLod++;
        }
    } else if(selfFarProxySlots.find(slot) != selfFarProxySlots.end()) {
        // Long-range landmarks (drawDist > 305m) without a separate lod.ide mesh:
        // keep the sector CBuilding for collision + <300m draw, and add a far-range
        // BigBuilding proxy on the same slot for 300m..drawDist visibility.
        CSimpleModelInfo *smi = (CSimpleModelInfo *)mi;
        if(!smi->m_isBigBuilding &&
           CPools::GetBuildingPool()->EnsureFree(101) &&
           CPools::GetPtrNodePool()->EnsureFree(10010)) {
            smi->m_isBigBuilding = true;
            CFileLoader::LoadObjectInstance(slot, inst.interior & 0xFF, inst.pos, inst.quat, inst.scale);
            smi->m_isBigBuilding = false;
            ctx.linkedLod++;
        }
    }
}

void ReadIpl(const char *path, const unsigned char *data, size_t size, void *user)
{
    CUSTOM_LOG("BR IPL BEGIN: %s (%zu bytes)\n", path, size);
    IplContext &ctx = *(IplContext *)user;
    ctx.files++;
    std::vector<customworld::Instance> instances;
    customworld::Stats stats = customworld::ParseIpl(data, size,
        [&instances](const customworld::Instance &i) { instances.push_back(i); });
    // Instance::instIndex records the exact 0-based line position inside inst
    // even when an intermediate record is rejected or overlong, so valid LOD
    // indices remain aligned with their target instance.
    CUSTOM_LOG("BR IPL %s: parsed %zu instances; linking LODs\n", path, instances.size());
    LinkLods(instances, ctx);
    for(size_t n = 0; n < instances.size(); n++) {
        if(n % 256 == 0)
            CUSTOM_LOG("BR IPL %s: placing instance %zu/%zu\n", path, n, instances.size());
        PlaceInstance(instances[n], ctx);
    }
    CUSTOM_LOG("BR IPL END: %s; total placed=%u\n", path, ctx.placed);
    ctx.parsed += (unsigned)stats.records;
    ctx.bad += (unsigned)stats.rejected;
    ctx.overlong += (unsigned)stats.overlong;
    if(stats.rejected || stats.overlong)
        CUSTOM_LOG("BR IPL %s: %u accepted, %u invalid, %u long line(s)\n",
            path, (unsigned)stats.records, (unsigned)stats.rejected, (unsigned)stats.overlong);
}

ModelInfoType ModelType(customworld::Model::Kind kind)
{
    switch(kind) {
    case customworld::Model::TIME_OBJECT: return MITYPE_TIME;
    case customworld::Model::PED: return MITYPE_PED;
    case customworld::Model::VEHICLE: return MITYPE_VEHICLE;
    case customworld::Model::WEAPON: return MITYPE_WEAPON;
    default: return MITYPE_SIMPLE;
    }
}

// Class named by a custom vehicle definition. The engine instantiates exactly
// this class, so a definition must not claim a class that has no native
// implementation: trains stay excluded because the BR track/path format is not
// the one CTrain drives on.
// The vehicles.ide class column, mapped exactly the way
// CFileLoader::LoadVehicleObject maps it for a stock row. SA kept the VC
// class names, so an archive row means the same thing as a native one.
// "ignore" (and anything unknown) stays -1: not offered to traffic.
int VehicleClass(const std::string &s)
{
    const std::string c = customworld::Lower(s);
    if(c == "normal") return CCarCtrl::NORMAL;
    if(c == "poorfamily") return CCarCtrl::POOR;
    if(c == "richfamily") return CCarCtrl::RICH;
    if(c == "executive") return CCarCtrl::EXEC;
    if(c == "worker") return CCarCtrl::WORKER;
    if(c == "big") return CCarCtrl::BIG;
    if(c == "taxi") return CCarCtrl::TAXI;
    if(c == "moped") return CCarCtrl::MOPED;
    if(c == "motorbike") return CCarCtrl::MOTORBIKE;
    if(c == "leisureboat") return CCarCtrl::LEISUREBOAT;
    if(c == "workerboat") return CCarCtrl::WORKERBOAT;
    return -1;
}

eVehicleType VehicleType(const std::string &s)
{
    const std::string type = customworld::Lower(s);
    if(type == "car" || type == "van") return VEHICLE_TYPE_AUTOMOBILE;
    if(type == "truck") {
        CUSTOM_LOG("BR IDE: vehicle subtype 'truck' mapped to van/automobile\n");
        return VEHICLE_TYPE_AUTOMOBILE;
    }
    if(type == "mtruck" || type == "monstertruck") return VEHICLE_TYPE_MTRUCK;
    if(type == "quad") return VEHICLE_TYPE_QUAD;
    if(type == "bike") return VEHICLE_TYPE_BIKE;
    if(type == "bmx") return VEHICLE_TYPE_BMX;
    if(type == "boat") return VEHICLE_TYPE_BOAT;
    if(type == "heli" || type == "f_heli") return VEHICLE_TYPE_HELI;
    if(type == "plane") return VEHICLE_TYPE_PLANE;
    if(type == "trailer") return VEHICLE_TYPE_TRAILER;
    return VEHICLE_TYPE_IGNORE; // also excludes trains: the BR track/path format is not VC's
}


bool HandlingMatches(eVehicleType type, int id)
{
    if(id < 0 || id >= mod_HandlingManager.GetNumHandlings()) return false;
    const tHandlingData *h = mod_HandlingManager.GetVehiclePointer((uint32)id);

    // The class of a vehicle comes from its handling line, the same rule the
    // engine uses when it instantiates a model.
    eVehicleType handlingType;
    switch(id) {
    case HANDLING_QUADBIKE: handlingType = VEHICLE_TYPE_QUAD; break;
    case HANDLING_BIKE: case HANDLING_BMX: case HANDLING_MTB: handlingType = VEHICLE_TYPE_BMX; break;
    case HANDLING_MONSTER_A: case HANDLING_MONSTER_B: handlingType = VEHICLE_TYPE_MTRUCK; break;
    case HANDLING_ARTICT1: case HANDLING_ARTICT2: case HANDLING_ARTICT3: handlingType = VEHICLE_TYPE_TRAILER; break;
    default:
        if(h->m_bIsBoat) handlingType = VEHICLE_TYPE_BOAT;
        else if(h->m_bIsPlane) handlingType = VEHICLE_TYPE_PLANE;
        else if(h->m_bIsHeli) handlingType = VEHICLE_TYPE_HELI;
        else if(h->m_bIsBike) handlingType = VEHICLE_TYPE_BIKE;
        else handlingType = VEHICLE_TYPE_AUTOMOBILE;
        break;
    }
    if(id >= NUM_HANDLINGS && handlingType == VEHICLE_TYPE_AUTOMOBILE &&
       (type == VEHICLE_TYPE_MTRUCK || type == VEHICLE_TYPE_QUAD || type == VEHICLE_TYPE_TRAILER))
        handlingType = type;
    if(id >= NUM_HANDLINGS && handlingType == VEHICLE_TYPE_BIKE && type == VEHICLE_TYPE_BMX)
        handlingType = VEHICLE_TYPE_BMX;
    return handlingType == type;
}


int BuiltinHandling(eVehicleType type, const std::string &name, bool &fallback)
{
    std::string id = name;
    for(char &c : id) c = (char)std::toupper((unsigned char)c);
    int result = mod_HandlingManager.GetHandlingId(id.c_str());
    fallback = !HandlingMatches(type, result);
    if(!fallback) return result;
    switch(type) {
    case VEHICLE_TYPE_BIKE: case VEHICLE_TYPE_BMX: return HANDLING_BIKE;
    case VEHICLE_TYPE_BOAT: return HANDLING_PREDATOR;
    case VEHICLE_TYPE_HELI: return HANDLING_MAVERICK;
    case VEHICLE_TYPE_PLANE: return HANDLING_SEAPLANE;
    default: return HANDLING_LANDSTAL;
    }
}

ePedType SafePedType(const std::string &s)
{
    std::string type = customworld::Lower(s);
    if(type == "player1" || type == "player") return PEDTYPE_PLAYER1;
    if(type == "player2") return PEDTYPE_PLAYER2;
    if(type == "player3") return PEDTYPE_PLAYER_NETWORK;
    if(type == "player4") return PEDTYPE_PLAYER_UNUSED;
    if(type == "emergency") return PEDTYPE_MEDIC;
    // Every other name SA writes is in the ped type table under its own
    // spelling (gang10, dealer, bum, the mission types), so look the row up
    // there exactly as CFileLoader::LoadPedObject does instead of shadowing
    // part of the table here and demoting the rest to civilians.
    std::string upper = s;
    for(char &c : upper) c = (char)std::toupper((unsigned char)c);
    ePedType found = CPedType::FindPedType(upper.c_str());
    if(found != NUM_PEDTYPES) return found;
    return PEDTYPE_CIVMALE; // a name the table does not have stays a civilian
}

AssocGroupId SafePedAnimGroup(const std::string &s)
{
    // The group table is indexed by the names SA's peds.ide writes, so a row is
    // resolved by looking its own spelling up, exactly as CFileLoader's
    // LoadPedObject does for a stock ped row. No index is ever trusted from the
    // archive; the name is the only thing carried over.
    std::string group = customworld::Lower(s);
    for(int id = 0; id < NUM_ANIM_ASSOC_GROUPS; id++){
        const char *groupName = CAnimManager::GetAnimGroupName((AssocGroupId)id);
        if(groupName && group == customworld::Lower(groupName))
            return (AssocGroupId)id;
    }
    // Only the spellings that differ from the table's are bridged here: the
    // client tags the skater set "skater" where the table says "skate", and
    // older archives still carry VC's "unarmed", which is SA's standard set.
    struct { const char *ide; AssocGroupId group; } aliases[] = {
        { "skater", ANIM_GROUP_SKATE },
        { "jogman", ANIM_GROUP_JOGGER },
        { "unarmed", ANIM_GROUP_MAN },
    };
    for(int i = 0; i < (int)(sizeof(aliases)/sizeof(aliases[0])); i++)
        if(group == aliases[i].ide) return aliases[i].group;
    // A row naming a set the table does not have used to become the standard
    // male set without a word, which is exactly what a female ped animating
    // like a man looks like. Say which name was dropped so the gap can be
    // filled instead of guessed at.
    CUSTOM_LOG("BR IDE: ped animation group '%s' is not in the animation table; "
               "falling back to default\n", s.c_str());
    return ANIM_GROUP_DEFAULT;
}

bool CanAddModel(ModelInfoType type)
{
    switch(type) {
    case MITYPE_TIME: return CModelInfo::CanAddTimeModel();
    case MITYPE_PED: return CModelInfo::CanAddPedModel();
    case MITYPE_VEHICLE: return CModelInfo::CanAddVehicleModel();
    case MITYPE_WEAPON: return CModelInfo::CanAddWeaponModel();
    default: return CModelInfo::CanAddSimpleModel();
    }
}

void LogUnresolved(const char *reason, const std::map<std::string, unsigned> &counts)
{
    if(counts.empty()) return;
    std::vector<std::pair<unsigned, std::string> > names;
    for(const auto &entry : counts) names.emplace_back(entry.second, entry.first);
    std::sort(names.begin(), names.end(), [](const std::pair<unsigned, std::string> &a,
                                              const std::pair<unsigned, std::string> &b) {
        return a.first != b.first ? a.first > b.first : a.second < b.second;
    });
    const size_t shown = std::min(names.size(), size_t(16));
    for(size_t i = 0; i < shown; i++)
        CUSTOM_LOG("BR IPL: %s %s: %u placement(s)\n",
            reason, names[i].second.c_str(), names[i].first);
    if(names.size() > shown)
        CUSTOM_LOG("BR IPL: %s: %u more unique name(s), showing the 16 most frequent\n",
            reason, (unsigned)(names.size() - shown));
}

} // namespace

// A few model slots are hard-coded numbers in the engine rather than names
// looked up through CModelInfo: MI_PLAYER is 0, then MI_COP..MI_MALE01. The
// rows that used to fill them lived in DEFAULT.IDE, which is no longer read,
// so the archive rows take those slots over by name. Anything else keeps
// getting an ordinary free slot above the native range.
struct StockWeaponSpec {
    int32 vcSourceId;
    int32 saSourceId;
    const char *name;
    const char *altName;
    const char *txdName;
    float lodDistance;
};

static const StockWeaponSpec kStockWeaponSpecs[] = {
    { MI_BRASS_KNUCKLES, 331, "brassknuckle", "knuckle",      "brassknuckle", 50.0f },
    { MI_SCREWDRIVER,      0, "screwdriver",  nil,            "screwdriver",  50.0f },
    { MI_GOLFCLUB,       333, "golfclub",     nil,            "golfclub",     50.0f },
    { MI_NIGHTSTICK,     334, "nitestick",    "nightstick",   "nitestick",    50.0f },
    { MI_KNIFE,          335, "knifecur",     "knife",        "knifecur",     50.0f },
    { MI_BASEBALL_BAT,   336, "bat",          "baseballbat",  "bat",          50.0f },
    { MI_HAMMER,           0, "hammer",       nil,            "hammer",       50.0f },
    { MI_MEAT_CLEAVER,     0, "cleaver",      nil,            "cleaver",      50.0f },
    { MI_MACHETE,          0, "machete",      nil,            "machete",      50.0f },
    { MI_KATANA,         339, "katana",       nil,            "katana",       50.0f },
    { MI_CHAINSAW,       341, "chnsaw",       "chainsaw",     "chnsaw",       50.0f },
    { MI_GRENADE,        342, "grenade",      nil,            "grenade",      50.0f },
    { MI_TEARGAS,        343, "teargas",      nil,            "teargas",      50.0f },
    { MI_MOLOTOV,        344, "molotov",      nil,            "molotov",      50.0f },
    { MI_MISSILE,        345, "missile",      nil,            "missile",     100.0f },
    { MI_COLT45,         346, "colt45",       "pistol",       "colt45",       75.0f },
    { MI_PYTHON,         348, "python",       "desert_eagle", "python",       75.0f },
    { MI_RUGER,          355, "ruger",        "ak47",         "ruger",        75.0f },
    { MI_SHOTGUN,        349, "shotgun",      "chromegun",    "shotgun",      75.0f },
    { MI_SPAS12_SHOTGUN, 351, "spas12",       "shotgspa",     "spas12",       75.0f },
    { MI_STUBBY_SHOTGUN, 350, "buddyshot",    "sawnoff",      "buddyshot",    75.0f },
    { MI_M4,             356, "m4",           nil,            "m4",           75.0f },
    { MI_TEC9,           357, "tec9",         nil,            "tec9",         75.0f },
    { MI_UZI,            352, "uzi",          "micro_uzi",    "uzi",          75.0f },
    { MI_SILENCEDINGRAM, 347, "ingramsl",     "silenced",     "ingramsl",     75.0f },
    { MI_MP5,            353, "mp5lng",       "mp5",          "mp5lng",       75.0f },
    { MI_SNIPERRIFLE,    358, "sniper",       nil,            "sniper",       75.0f },
    { MI_LASERSCOPE,       0, "laser",        nil,            "laser",        75.0f },
    { MI_ROCKETLAUNCHER, 359, "rocketla",     nil,            "rocketla",     75.0f },
    { MI_FLAMETHROWER,   362, "flame",        nil,            "flame",        75.0f },
    { MI_M60,              0, "m60",          nil,            "m60",          75.0f },
    { MI_MINIGUN,        363, "minigun",      nil,            "minigun",      75.0f },
    { MI_BOMB,           364, "bomb",         "satchel",      "bomb",         50.0f },
    { MI_CAMERA,         367, "camera",       nil,            "camera",       50.0f },
    { MI_FINGERS,          0, "fingers",      nil,            "fingers",      50.0f },
    { MI_MINIGUN2,         0, "minigun2",     nil,            "minigun",      75.0f },
};

static int
PinnedSlot(ModelInfoType type, const std::string &key, bool hasCop, bool hasMedic, bool hasFireman,
           const std::map<std::string, customworld::Model> &defs)
{
    static const struct { const char *name; int slot; } kPinnedPeds[] = {
        { "player",   MI_PLAYER },
        { "cop",      MI_COP },
        { "swat",     MI_SWAT },
        { "fbi",      MI_FBI },
        { "army",     MI_ARMY },
        { "medic",    MI_MEDIC },
        { "fireman",  MI_FIREMAN },
        { "male01",   MI_MALE01 },
    };
    if(type == MITYPE_PED) {
        for(size_t i = 0; i < sizeof(kPinnedPeds)/sizeof(kPinnedPeds[0]); i++)
            if(key == kPinnedPeds[i].name) return kPinnedPeds[i].slot;
        // SA/BR peds.ide names emergency services as lapd1/laemt1/lafd1 rather
        // than VC's cop/medic/fireman. Pin them when the VC names are absent so
        // CStreaming / CCopPed / CEmergencyPed find valid SA models at MI_COP..MI_FIREMAN.
        if(!hasCop && (key == "lapd1" || key == "sfpd1" || key == "lvpd1"))
            return MI_COP;
        if(!hasMedic && (key == "laemt1" || key == "lvemt1" || key == "sfemt1"))
            return MI_MEDIC;
        if(!hasFireman && (key == "lafd1" || key == "lvfd1" || key == "sffd1"))
            return MI_FIREMAN;
    } else if(type == MITYPE_WEAPON) {
        for(size_t i = 0; i < sizeof(kStockWeaponSpecs)/sizeof(kStockWeaponSpecs[0]); i++)
            if(key == kStockWeaponSpecs[i].name) return kStockWeaponSpecs[i].vcSourceId;
        for(size_t i = 0; i < sizeof(kStockWeaponSpecs)/sizeof(kStockWeaponSpecs[0]); i++) {
            const StockWeaponSpec &spec = kStockWeaponSpecs[i];
            if(spec.altName && key == spec.altName &&
               defs.find(spec.name) == defs.end() &&
               !CCustomModels::HasModelFile(spec.name))
                return spec.vcSourceId;
        }
    }
    return -1;
}

static void
ApplyPedModelFields(CPedModelInfo *ped, const customworld::Model &m)
{
    ped->m_pedType = SafePedType(m.subtype);
    ped->m_animGroup = SafePedAnimGroup(m.animGroup);
    std::string stat = m.pedStats;
    for(char &c : stat) c = (char)std::toupper((unsigned char)c);
    ped->m_pedStatType = CPedStats::GetPedStatType(&stat[0]);
    if(ped->m_pedStatType == PEDSTAT_NONE) ped->m_pedStatType = PEDSTAT_STD_MISSION;
    ped->m_nPedFlags = (uint16)m.flags;
    if(m.hasPedFeetOffset)
        ped->SetModelFeetOffset(m.pedFeetOffset);
    if(ped->GetAnimFileIndex() == -1 && !m.anim.empty())
        ped->SetAnimFile(m.anim.c_str());
    if(!m.pedVoiceType.empty()){
        eAudioPedType audioType = CPedVoice::GetAudioPedType(m.pedVoiceType.c_str());
        ped->m_nPedAudioType = (int16)audioType;
        ped->m_nVoiceMin = !m.voiceMin.empty() ? CPedVoice::GetVoice(m.voiceMin.c_str(), audioType) : -1;
        ped->m_nVoiceMax = !m.voiceMax.empty() ? CPedVoice::GetVoice(m.voiceMax.c_str(), audioType) : -1;
        ped->m_nVoiceId = ped->m_nVoiceMin;
    }
}

void CCustomWorld::LoadIde(void)
{
    // The world IDEs are registered once per game start; a restart clears the
    // flag in CCustomWorld::Shutdown.
    if(ideLoaded) return;
    ideLoaded = true;
    modelSlots.clear();
    weaponSlots.clear();
    weaponIdeAnims.clear();
    nameSlots.clear();
    CCustomModels::SetSourceModelResolver(&CCustomWorld::ResolveSourceModelId);
    CCustomModels::SetWeaponSourceModelResolver(&CCustomWorld::ResolveWeaponSourceModelId);
    if(!CCustomModels::HasWorldFiles()) return;
    std::vector<std::pair<int, std::string> > weaponSources;
    brSlots.assign(MODELINFOSIZE, false);
    IdeContext ctx;
    CCustomModels::ForEachWorldFile(true, ReadIde, &ctx);
    if(ctx.hasFeetOffset) {
        CPedModelInfo::SetFeetOffset(ctx.feetOffset);
        CUSTOM_LOG("BR IDE: applied FEET_OFFSET = %.3f\n", ctx.feetOffset);
    }
    int next = FIRST_BR_SLOT;
    unsigned installed = 0, full = 0, paired = 0;
    std::vector<const customworld::Model *> ordered;
    for(std::map<std::string, customworld::Model>::const_iterator it = ctx.definitions.begin();
        it != ctx.definitions.end(); ++it)
        ordered.push_back(&it->second);
    // Rebind duplicate stock names before allocating int16 slots or consuming
    // a type-specific model store. Existing script IDs and native metadata stay
    // intact; mismatched types must never be loaded through the wrong handler.
    std::unordered_map<std::string, int> existing;
    for(int id = 0; id < MODELINFOSIZE; id++) {
        CBaseModelInfo *mi = CModelInfo::GetModelInfo(id);
        if(mi && mi->GetModelName()[0]) existing.emplace(customworld::Lower(mi->GetModelName()), id);
    }
    std::sort(ordered.begin(), ordered.end(), [](const customworld::Model *a,
                                                  const customworld::Model *b) {
        return a->id != b->id ? a->id < b->id : customworld::Lower(a->name) < customworld::Lower(b->name);
    });
    const bool hasExplicitCop = ctx.definitions.count("cop") != 0;
    const bool hasExplicitMedic = ctx.definitions.count("medic") != 0;
    const bool hasExplicitFireman = ctx.definitions.count("fireman") != 0;
    unsigned reusedNative = 0, incompatible = 0, unsupported = 0, noAsset = 0, fallbackHandling = 0;
    unsigned pedsSeen = 0, pedsInstalled = 0, pedsNoAsset = 0;
    unsigned noAssetPed = 0;
    for(const customworld::Model *item : ordered) {
        const customworld::Model &m = *item;
        const std::string key = customworld::Lower(m.name);
        const ModelInfoType type = ModelType(m.kind);
        if(type == MITYPE_PED) pedsSeen++;
        const int vehicleType = type == MITYPE_VEHICLE ? (int)VehicleType(m.subtype) : (int)VEHICLE_TYPE_IGNORE;
        if(type == MITYPE_VEHICLE && vehicleType < 0) { unsupported++; continue; }
        std::unordered_map<std::string, int>::const_iterator old = existing.find(key);
        if(old != existing.end()) {
            CBaseModelInfo *mi = CModelInfo::GetModelInfo(old->second);
            if(mi->GetModelType() != type ||
               (type == MITYPE_VEHICLE && ((CVehicleModelInfo *)mi)->m_nVehicleType != vehicleType)) {
                incompatible++;
                continue;
            }
            // The DFF, collision and script identity stay native, but a ped's
            // animation set comes from the IDE row that names the model. The SA
            // peds.ide gives HFYRI the "woman" set while the Vice City default
            // gives it no usable group, and reusing the native row whole left
            // such peds animating like the standard male set. Take the actor
            // fields from the archive row, keep everything else native.
            if(type == MITYPE_PED) {
                ApplyPedModelFields((CPedModelInfo *)mi, m);
                reusedNative++;
                nameSlots[key] = old->second;
                continue;
            }
            if(type == MITYPE_WEAPON) {
                CSimpleModelInfo *wmi = (CSimpleModelInfo *)mi;
                if(wmi->m_lodDistances[0] < 50.0f)
                    wmi->m_lodDistances[0] = 50.0f;
                weaponSources.emplace_back(m.id, key);
                if(!m.anim.empty())
                    weaponIdeAnims[old->second] = m.anim;
            }
            nameSlots[key] = old->second;
            reusedNative++;
            continue; // keep known-safe native collision, scripts, ped/vehicle data
        }
        // The manifest has more names than the archive has actual assets.
        // An orphan definition would exhaust model/TXD slots without ever
        // appearing. Native models above can still reuse their stock DFFs.
        bool hasCustomDff = CCustomModels::HasModelFile(m.name.c_str());
        bool hasNativeWeaponDff = (type == MITYPE_WEAPON && CCustomModels::HasNativeImgDff(m.name.c_str()));
        if(!hasCustomDff && !hasNativeWeaponDff) {
            noAsset++;
            if(type == MITYPE_PED) {
                pedsNoAsset++;
                if(noAssetPed++ < 5)
                    CUSTOM_LOG("BR IDE ped %s: no model file (dff/mod) in any mounted archive\n", m.name.c_str());
            }
            continue;
        }
        // A same-name TXD in any user IMG takes precedence over the IDE TXD,
        // even if the DFF lives in another mounted IMG.
        bool hasPair = CCustomModels::PairedImageTxd(m.name.c_str()) >= 0;
        std::string chosenTxd = hasPair ? m.name : m.txd;
        if(!hasPair && hasNativeWeaponDff) {
            if(CTxdStore::FindTxdSlot(chosenTxd.c_str()) == -1 &&
               !CCustomModels::HasImageTxd(chosenTxd.c_str()) &&
               !CCustomModels::HasNativeImgTxd(chosenTxd.c_str())) {
                if(CCustomModels::HasNativeImgTxd(m.name.c_str()))
                    chosenTxd = m.name;
                else if(CTxdStore::FindTxdSlot("generic") >= 0)
                    chosenTxd = "generic";
            }
        }
        const char *txdName = chosenTxd.c_str();
        // The engine does not look a few models up by name: MI_PLAYER is the
        // literal 0 and MI_COP..MI_MALE01 follow it, so a ped named "player"
        // must occupy slot 0. Similarly, VC weapon constants MI_BRASS_KNUCKLES..MI_MINIGUN2
        // are hardcoded 259..294 enum slots used by pickups, cheats and weapon data.
        int slot = PinnedSlot(type, key, hasExplicitCop, hasExplicitMedic, hasExplicitFireman, ctx.definitions);
        if(slot < 0 || CModelInfo::GetModelInfo(slot) != nil){
            while(next < MODELINFOSIZE && CModelInfo::GetModelInfo(next) != nil) next++;
            slot = next;
        }
        if(slot >= MODELINFOSIZE) { full++; continue; }
        if(slot >= next) next = slot + 1;
        // The slot itself is already known to be usable; where the scan
        // pointer ended up (including past the last slot, after taking it)
        // must not reject this row - a pinned model whose own slot is free
        // still has to install when every ordinary slot is gone.
        bool needTxdAlloc = (CTxdStore::FindTxdSlot(txdName) == -1);
        bool nativeImgTxd = hasNativeWeaponDff && CCustomModels::HasNativeImgTxd(txdName);
        bool txdSlotOk = !needTxdAlloc || (nativeImgTxd ? CTxdStore::HasFreeSlot() : CTxdStore::HasFreeCustomSlot());
        if(!CanAddModel(type) || !txdSlotOk) {
            full++;
            continue;
        }
        CBaseModelInfo *mi = nil;
        if(type == MITYPE_TIME) {
            CTimeModelInfo *time = CModelInfo::AddTimeModel(slot);
            if(time == nil) { full++; continue; }
            time->SetTimes(m.timeOn, m.timeOff);
            mi = time;
        } else if(type == MITYPE_SIMPLE) {
            mi = CModelInfo::AddSimpleModel(slot);
        } else if(type == MITYPE_PED) {
            CPedModelInfo *ped = CModelInfo::AddPedModel(slot);
            if(ped == nil) { full++; continue; }
            ped->m_carsCanDrive = 0; // SA vehicle-category mask != VC mask
            ped->radio1 = ped->radio2 = -1;
            ped->m_nPedAudioType = -1;
            ped->m_nVoiceMin = -1;
            ped->m_nVoiceMax = -1;
            ped->m_nVoiceId = -1;
            ApplyPedModelFields(ped, m);
            // Race drives the voice set the ped picks, and SA derives it from
            // the model name, so an archive row gets the same treatment as an
            // ide row instead of staying on RACE_DEFAULT.
            ped->m_nRace = (uint8)CPopulation::FindPedRaceFromName(m.name.c_str());
            ped->SetColModel(&CTempColModels::ms_colModelPed1);
            CPedModelInfo::NoteSlot(slot);
            pedsInstalled++;
            mi = ped;
        } else if(type == MITYPE_VEHICLE) {
            CVehicleModelInfo *vehicle = CModelInfo::AddVehicleModel(slot);
            if(vehicle == nil) { full++; continue; }
            bool fallback = false;
            vehicle->m_nVehicleType = (eVehicleType)vehicleType;
            vehicle->m_handlingId = BuiltinHandling((eVehicleType)vehicleType, m.handling, fallback);
            fallbackHandling += fallback;
            // Custom vehicles reuse the built-in handling line they named; the
            // engine supplies the physics from that line and the class it
            // declares. No wheel model id or component rules are imported
            // from the archive, but the traffic fields are: with class -1
            // and frequency 0 the model could never be picked for traffic,
            // which is why archive cars never spawned. The class, frequency
            // and level come from the IDE row, as they do for a native car.
            vehicle->m_wheelId = -1; // SA wheels are embedded in the DFF
            vehicle->m_wheelScale = 1.0f;
            vehicle->m_bikeSteerAngle =
                vehicleType == VEHICLE_TYPE_BIKE || vehicleType == VEHICLE_TYPE_BMX ? 35.0f : 0.0f;
            vehicle->m_compRules = 0;
            vehicle->m_vehicleClass = (int8)VehicleClass(m.vehicleClass);
            vehicle->m_level = (int8)m.level;
            vehicle->m_frequency = (int16)m.frequency;
            if(vehicle->m_vehicleClass >= 0)
                CCarCtrl::AddToCarArray(slot, vehicle->m_vehicleClass);
            // SA/BR carcols.dat defaults; overridden per-model by data/carcols.dat
            // when LoadVehicleColours runs.
            static const uint8 defaultColours[8][2] = {
                { 1, 1 }, { 3, 1 }, { 79, 1 }, { 6, 0 },
                { 8, 8 }, { 0, 0 }, { 86, 1 }, { 2, 1 }
            };
            vehicle->m_numColours = (uint8)ARRAY_SIZE(defaultColours);
            vehicle->m_hasFourColours = false;
            for(int c = 0; c < (int)ARRAY_SIZE(defaultColours); c++) {
                vehicle->m_colours1[c] = defaultColours[c][0];
                vehicle->m_colours2[c] = defaultColours[c][1];
                vehicle->m_colours3[c] = defaultColours[c][0];
                vehicle->m_colours4[c] = defaultColours[c][1];
            }
            std::snprintf(vehicle->m_gameName, sizeof(vehicle->m_gameName), "%.9s", m.gameName.c_str());
            // The archive row names the animation bank (SA vehicles.ide
            // column); without it GetAnimFileIndex stays -1, the bank is
            // never requested, and the vehicle's enter/ride animations
            // silently never play.
            vehicle->SetAnimFile(m.anim.c_str());
            vehicle->SetColModel(&CTempColModels::ms_colModelBBox);
            mi = vehicle;
        } else {
            CWeaponModelInfo *weapon = CModelInfo::AddWeaponModel(slot);
            if(weapon == nil) { full++; continue; }
            weapon->SetNumAtomics(1);
            weapon->m_lodDistances[0] = m.distance > 50.0f ? m.distance : 50.0f;
            weapon->SetColModel(&CTempColModels::ms_colModelWeapon);
            // Weapon behavior/animation remains VC weapon.dat, not SA fields.
            mi = weapon;
        }
        if(!mi) { full++; continue; }
        mi->SetModelName(m.name.c_str());
        mi->SetTexDictionary(txdName);
        if(hasPair) {
            paired++;
            if(customworld::Lower(m.name) != customworld::Lower(m.txd) &&
               (CTxdStore::FindTxdSlot(m.txd.c_str()) >= 0 ||
                CCustomModels::HasImageTxd(m.txd.c_str()))) {
                int parentSlot = CTxdStore::FindTxdSlot(m.txd.c_str());
                if(parentSlot == -1 && CTxdStore::HasFreeCustomSlot())
                    parentSlot = CTxdStore::AddTxdSlot(m.txd.c_str());
                if(parentSlot >= 0 && CTxdStore::GetParentTxdSlot(mi->GetTxdSlot()) < 0)
                    CTxdStore::SetTxdParent(mi->GetTxdSlot(), parentSlot);
            }
        }
        if(type == MITYPE_SIMPLE || type == MITYPE_TIME) {
            CSimpleModelInfo *object = (CSimpleModelInfo *)mi;
            object->SetNumAtomics(1);
            float effDist = m.distance;
#ifdef LIBRW
            if(!ctx.lodIdeNames.count(key))
                effDist = SAStaticModel::EffectiveStaticDrawDistance(m.name.c_str(), m.distance, false);
#endif
            float distances[3] = { effDist, effDist, effDist };
            object->SetLodDistances(distances);
            object->m_alpha = 255;
            // Only VC-compatible object flags; BR flags are not LOD IDs.
            // SA/BR bit 0x20 does not match VC IGNORE_LIGHT and stripping rpGEOMETRYLIGHT
            // suppresses normal sun shading/shadow receivers on static world meshes.
            object->m_noFade = !!(m.flags & 2);
            object->m_drawLast = !!(m.flags & 4);
            object->m_additive = !!(m.flags & 8);
            object->m_ignoreLight = (type == MITYPE_TIME && m.timeOn >= 18 && m.timeOff <= 8);
            object->m_noZwrite = !!(m.flags & 0x40);
            object->m_noShadows = !!(m.flags & 0x80);
            object->SetColModel(&CTempColModels::ms_colModelBBox);
        }
        // The native IDE reader bound the well-known MI_* names to slots while
        // it walked DATA/*.IDE. That reader is gone with the level DATs and
        // nothing called MatchModelString any more, so every MI_* stayed -1 -
        // MatchModelString compares case-sensitively against lower-case table
        // entries, hence the already-lowered key.
        MatchModelString(key.c_str(), slot);
        existing.emplace(key, slot);
        nameSlots[key] = slot;
        if(type == MITYPE_WEAPON) {
            weaponSources.emplace_back(m.id, key);
            if(!m.anim.empty())
                weaponIdeAnims[slot] = m.anim;
        }
        if(hasCustomDff)
            brSlots[slot] = true;
        installed++;
    }
    unsigned weaponFallback = 0;
    for(size_t i = 0; i < sizeof(kStockWeaponSpecs)/sizeof(kStockWeaponSpecs[0]); i++) {
        const StockWeaponSpec &spec = kStockWeaponSpecs[i];
        std::unordered_map<std::string, int>::const_iterator ex = existing.find(spec.name);
        if(ex != existing.end()) {
            if(spec.saSourceId > 0 && weaponSlots.find(spec.saSourceId) == weaponSlots.end()) {
                CBaseModelInfo *emi = CModelInfo::GetModelInfo(ex->second);
                if(emi && emi->GetModelType() == MITYPE_WEAPON)
                    weaponSlots[spec.saSourceId] = ex->second;
            }
            continue;
        }
        if(spec.altName) {
            std::unordered_map<std::string, int>::const_iterator altEx = existing.find(spec.altName);
            if(altEx != existing.end()) {
                if(spec.saSourceId > 0 && weaponSlots.find(spec.saSourceId) == weaponSlots.end()) {
                    CBaseModelInfo *ami = CModelInfo::GetModelInfo(altEx->second);
                    if(ami && ami->GetModelType() == MITYPE_WEAPON)
                        weaponSlots[spec.saSourceId] = altEx->second;
                }
                if(CModelInfo::GetModelInfo(spec.vcSourceId) != nil ||
                   (!CCustomModels::HasModelFile(spec.name) && !CCustomModels::HasNativeImgDff(spec.name)))
                    continue;
            }
        }
        const char *chosenModelName = spec.name;
        bool hasCustomDff = CCustomModels::HasModelFile(chosenModelName);
        bool hasNativeDff = CCustomModels::HasNativeImgDff(chosenModelName);
        if(!hasCustomDff && !hasNativeDff && spec.altName) {
            bool altCustom = CCustomModels::HasModelFile(spec.altName);
            bool altNative = CCustomModels::HasNativeImgDff(spec.altName);
            if(altCustom || altNative) {
                chosenModelName = spec.altName;
                hasCustomDff = altCustom;
                hasNativeDff = altNative;
            }
        }
        if(!hasCustomDff && !hasNativeDff)
            continue;
        const bool hasPair = CCustomModels::PairedImageTxd(chosenModelName) >= 0;
        std::string chosenTxd = hasPair ? chosenModelName : spec.txdName;
        if(!hasPair &&
           CTxdStore::FindTxdSlot(chosenTxd.c_str()) == -1 &&
           !CCustomModels::HasImageTxd(chosenTxd.c_str()) &&
           !CCustomModels::HasNativeImgTxd(chosenTxd.c_str())) {
            if(CCustomModels::HasNativeImgTxd(chosenModelName) || CCustomModels::HasImageTxd(chosenModelName))
                chosenTxd = chosenModelName;
            else if(CTxdStore::FindTxdSlot("generic") >= 0)
                chosenTxd = "generic";
        }
        int slot = spec.vcSourceId;
        if(slot < 0 || slot >= MODELINFOSIZE || CModelInfo::GetModelInfo(slot) != nil) {
            while(next < MODELINFOSIZE && CModelInfo::GetModelInfo(next) != nil) next++;
            slot = next;
        }
        if(slot >= MODELINFOSIZE) { full++; continue; }
        if(slot >= next) next = slot + 1;
        bool needTxdAlloc = (CTxdStore::FindTxdSlot(chosenTxd.c_str()) == -1);
        bool nativeImgTxd = !hasCustomDff && CCustomModels::HasNativeImgTxd(chosenTxd.c_str());
        bool txdSlotOk = !needTxdAlloc || (nativeImgTxd ? CTxdStore::HasFreeSlot() : CTxdStore::HasFreeCustomSlot());
        if(!CanAddModel(MITYPE_WEAPON) || !txdSlotOk) {
            full++;
            continue;
        }
        CWeaponModelInfo *weapon = CModelInfo::AddWeaponModel(slot);
        if(weapon == nil) { full++; continue; }
        weapon->SetNumAtomics(1);
        weapon->m_lodDistances[0] = spec.lodDistance > 50.0f ? spec.lodDistance : 50.0f;
        weapon->SetColModel(&CTempColModels::ms_colModelWeapon);
        weapon->SetModelName(chosenModelName);
        weapon->SetTexDictionary(chosenTxd.c_str());
        MatchModelString(chosenModelName, slot);
        existing.emplace(chosenModelName, slot);
        nameSlots[chosenModelName] = slot;
        if(hasCustomDff)
            brSlots[slot] = true;
        if(spec.saSourceId > 0 && weaponSlots.find(spec.saSourceId) == weaponSlots.end())
            weaponSlots[spec.saSourceId] = slot;
        weaponFallback++;
    }
    for(std::map<int, std::string>::const_iterator it = ctx.lastNameForId.begin();
        it != ctx.lastNameForId.end(); ++it) {
        std::map<std::string, int>::const_iterator slot = nameSlots.find(it->second);
        if(slot != nameSlots.end()) modelSlots[it->first] = slot->second;
    }
    for(size_t i = 0; i < weaponSources.size(); i++) {
        std::map<std::string, int>::const_iterator slot = nameSlots.find(weaponSources[i].second);
        if(slot != nameSlots.end()) {
            CBaseModelInfo *wmi = CModelInfo::GetModelInfo(slot->second);
            if(wmi && wmi->GetModelType() == MITYPE_WEAPON)
                weaponSlots[weaponSources[i].first] = slot->second;
        }
    }
    // VC tobj pairs refer to their day/night sibling; source numeric IDs
    // have changed, so resolve the companion using our remapped name table.
    for(std::map<std::string, customworld::Model>::const_iterator it = ctx.definitions.begin();
        it != ctx.definitions.end(); ++it) {
        if(it->second.kind != customworld::Model::TIME_OBJECT) continue;
        std::map<std::string, int>::const_iterator slot = nameSlots.find(it->first);
        if(slot == nameSlots.end()) continue;
        std::string other = it->first;
        size_t suffix = other.find("_nt");
        if(suffix != std::string::npos) other.replace(suffix, 3, "_dy");
        else if((suffix = other.find("_dy")) != std::string::npos) other.replace(suffix, 3, "_nt");
        else continue;
        std::map<std::string, int>::const_iterator related = nameSlots.find(other);
        if(related != nameSlots.end() && related->second != slot->second &&
           CModelInfo::GetModelInfo(slot->second)->GetModelType() == MITYPE_TIME &&
           CModelInfo::GetModelInfo(related->second)->GetModelType() == MITYPE_TIME)
            ((CTimeModelInfo *)CModelInfo::GetModelInfo(slot->second))->SetOtherTimeModel(related->second);
    }
    unsigned txdParentsLinked = 0;
    for(std::map<std::string, std::string>::const_iterator it = ctx.txdParents.begin();
        it != ctx.txdParents.end(); ++it) {
        int childSlot = CTxdStore::FindTxdSlot(it->first.c_str());
        if(childSlot < 0) continue;
        int parentSlot = CTxdStore::FindTxdSlot(it->second.c_str());
        if(parentSlot < 0 && CCustomModels::HasImageTxd(it->second.c_str()) &&
           CTxdStore::HasFreeCustomSlot())
            parentSlot = CTxdStore::AddTxdSlot(it->second.c_str());
        if(parentSlot >= 0 && childSlot != parentSlot) {
            CTxdStore::SetTxdParent(childSlot, parentSlot);
            txdParentsLinked++;
        }
    }

    lodChainByNearSlot.clear();
    lodTargetSlots.clear();
    selfFarProxySlots.clear();
    auto bindLodChain = [&](int nearSlot, int lod1Slot, int lod2Slot) -> bool {
        if(nearSlot < FIRST_BR_SLOT || lod1Slot < FIRST_BR_SLOT || nearSlot == lod1Slot)
            return false;
        if(lodChainByNearSlot.find(nearSlot) != lodChainByNearSlot.end())
            return false;
        CBaseModelInfo *nearInfo = CModelInfo::GetModelInfo(nearSlot);
        CBaseModelInfo *lod1Info = CModelInfo::GetModelInfo(lod1Slot);
        if(!nearInfo || !lod1Info || !nearInfo->IsBuilding() || !lod1Info->IsBuilding())
            return false;
        CSimpleModelInfo *nearMi = (CSimpleModelInfo *)nearInfo;
        CSimpleModelInfo *lod1Mi = (CSimpleModelInfo *)lod1Info;
        lod1Mi->m_isBigBuilding = true;
        lod1Mi->m_drawLast = false;
        lod1Mi->SetRelatedModel(nearMi);
        lod1Mi->m_lodDistances[2] = std::min(nearMi->m_lodDistances[0], 300.0f);
        if(lod1Mi->m_lodDistances[0] < lod1Mi->m_lodDistances[2] + 50.0f)
            lod1Mi->m_lodDistances[0] = lod1Mi->m_lodDistances[2] + 300.0f;
        lodTargetSlots.insert(lod1Slot);

        int validLod2 = -1;
        if(lod2Slot >= FIRST_BR_SLOT && lod2Slot != nearSlot && lod2Slot != lod1Slot) {
            CBaseModelInfo *lod2Info = CModelInfo::GetModelInfo(lod2Slot);
            if(lod2Info && lod2Info->IsBuilding()) {
                CSimpleModelInfo *lod2Mi = (CSimpleModelInfo *)lod2Info;
                lod2Mi->m_isBigBuilding = true;
                lod2Mi->m_drawLast = false;
                lod2Mi->SetRelatedModel(lod1Mi);
                lod2Mi->m_lodDistances[2] = lod1Mi->m_lodDistances[0];
                if(lod2Mi->m_lodDistances[0] < lod2Mi->m_lodDistances[2] + 50.0f)
                    lod2Mi->m_lodDistances[0] = lod2Mi->m_lodDistances[2] + 400.0f;
                lodTargetSlots.insert(lod2Slot);
                validLod2 = lod2Slot;
            }
        }
        AutoLodChain chain = { lod1Slot, validLod2 };
        lodChainByNearSlot[nearSlot] = chain;
        return true;
    };

    // 1. Authoritative <nearId>,<lod1Id>[,<lod2Id>] table from custom/common.zip:data/lods.info
    std::vector<uint8> lodInfoData;
    if(CCustomModels::ReadDataFile("data/lods.info", lodInfoData) && !lodInfoData.empty()) {
        size_t pos = 0;
        while(pos < lodInfoData.size()) {
            size_t end = pos;
            while(end < lodInfoData.size() && lodInfoData[end] != '\n' && lodInfoData[end] != '\r')
                end++;
            std::string line((const char *)&lodInfoData[pos], end - pos);
            pos = end;
            while(pos < lodInfoData.size() && (lodInfoData[pos] == '\r' || lodInfoData[pos] == '\n'))
                pos++;
            size_t hashPos = line.find('#');
            if(hashPos != std::string::npos)
                line.erase(hashPos);
            int parsedIds[3] = { -1, -1, -1 };
            int idCount = 0;
            size_t cur = 0;
            while(cur < line.size() && idCount < 3) {
                while(cur < line.size() && (std::isspace((unsigned char)line[cur]) || line[cur] == ','))
                    cur++;
                if(cur >= line.size()) break;
                char *numEnd = nil;
                long val = std::strtol(line.c_str() + cur, &numEnd, 10);
                if(numEnd == line.c_str() + cur) break;
                if(val > 0 && val < INT_MAX)
                    parsedIds[idCount++] = (int)val;
                cur = (size_t)(numEnd - line.c_str());
            }
            if(idCount >= 2) {
                std::map<int, int>::const_iterator it0 = modelSlots.find(parsedIds[0]);
                std::map<int, int>::const_iterator it1 = modelSlots.find(parsedIds[1]);
                int s2 = -1;
                if(idCount >= 3) {
                    std::map<int, int>::const_iterator it2 = modelSlots.find(parsedIds[2]);
                    if(it2 != modelSlots.end()) s2 = it2->second;
                }
                if(it0 != modelSlots.end() && it1 != modelSlots.end())
                    bindLodChain(it0->second, it1->second, s2);
            }
        }
    }

    // 2. Complete lod.ide / naming-convention pairing (covers loose custom/data/maps/IDE/lod.ide
    //    setups without lods.info as well as any lod.ide entries absent from lods.info).
    for(std::map<std::string, int>::const_iterator it = nameSlots.begin(); it != nameSlots.end(); ++it) {
        int candSlot = it->second;
        if(lodTargetSlots.find(candSlot) != lodTargetSlots.end()) continue;
        CBaseModelInfo *candInfo = CModelInfo::GetModelInfo(candSlot);
        if(!candInfo || !candInfo->IsBuilding()) continue;
        CSimpleModelInfo *candMi = (CSimpleModelInfo *)candInfo;

        const std::string &nm = it->first;
        const bool fromLodIde = ctx.lodIdeNames.find(nm) != ctx.lodIdeNames.end();
        if(!fromLodIde && candMi->m_lodDistances[0] <= 300.0f) continue;

        std::vector<std::string> baseCands;
        customworld::CollectLodBaseCandidates(nm, baseCands);

        for(size_t ci = 0; ci < baseCands.size(); ci++) {
            std::map<std::string, int>::const_iterator baseIt = nameSlots.find(baseCands[ci]);
            if(baseIt == nameSlots.end() || baseIt->second == candSlot) continue;
            if(lodTargetSlots.find(baseIt->second) != lodTargetSlots.end()) continue;
            CBaseModelInfo *baseInfo = CModelInfo::GetModelInfo(baseIt->second);
            if(!baseInfo || !baseInfo->IsBuilding()) continue;
            CSimpleModelInfo *baseMi = (CSimpleModelInfo *)baseInfo;
            if(candMi->m_lodDistances[0] <= baseMi->m_lodDistances[0]) continue;

            // Check optional 3rd-tier LOD (3_<stem> or l3_<stem>)
            int tier3Slot = -1;
            std::string stem;
            if(nm.size() > 2 && nm.compare(0, 2, "2_") == 0) stem = nm.substr(2);
            else if(nm.size() > 3 && nm.compare(0, 3, "l2_") == 0) stem = nm.substr(3);
            if(!stem.empty()) {
                std::map<std::string, int>::const_iterator t3 = nameSlots.find("3_" + stem);
                if(t3 == nameSlots.end()) t3 = nameSlots.find("l3_" + stem);
                if(t3 != nameSlots.end() && lodTargetSlots.find(t3->second) == lodTargetSlots.end())
                    tier3Slot = t3->second;
            }
            if(bindLodChain(baseIt->second, candSlot, tier3Slot))
                break;
        }
    }

    // 3. Long-range landmarks (drawDist > 305m) with no separate LOD mesh
    for(int s = FIRST_BR_SLOT; s < next; s++) {
        if(!OwnsModelSlot(s) || lodTargetSlots.find(s) != lodTargetSlots.end() ||
           lodChainByNearSlot.find(s) != lodChainByNearSlot.end())
            continue;
        CBaseModelInfo *info = CModelInfo::GetModelInfo(s);
        if(!info || !info->IsBuilding()) continue;
        std::string lowName = customworld::Lower(info->GetModelName());
        if(lowName.compare(0, 7, "br_sky_") == 0 || lowName == "br_skydome")
            continue;
        CSimpleModelInfo *smi = (CSimpleModelInfo *)info;
        if(!smi->m_isBigBuilding && smi->m_lodDistances[0] > 305.0f) {
            smi->m_lodDistances[2] = 300.0f;
            selfFarProxySlots.insert(s);
        }
    }

    CUSTOM_LOG("BR IDE peds: %u record(s), %u installed, %u without DFF; ped slot bound %d\n",
        pedsSeen, pedsInstalled, pedsNoAsset, (int)CPedModelInfo::ms_lastPedSlot);
    CUSTOM_LOG("BR IDE: %u file(s), %u record(s), %u invalid, %u long, %u source ID conflicts, %u installed, %u native reused, %u incompatible, %u unsupported vehicle types, %u without DFF, %u over capacity, %u handling fallbacks, %u paired IMG TXDs, %u txdp links, %u LOD chains, %u long-range landmarks, %u fallback weapons\n",
        ctx.files, ctx.parsed, ctx.bad, ctx.overlong, ctx.conflicts, installed,
        reusedNative, incompatible, unsupported, noAsset, full, fallbackHandling, paired, txdParentsLinked,
        (unsigned)lodChainByNearSlot.size(), (unsigned)selfFarProxySlots.size(), weaponFallback);
    if(full) CUSTOM_LOG("BR IDE: free model, TXD or int16 ID slots exhausted; some records were skipped\n");
}

void CCustomWorld::LoadCollisions(void)
{
    if(collisionLoaded || modelSlots.empty()) return;
    collisionLoaded = true;
    ColContext ctx;
    ctx.freeModels = CPools::GetColModelPool()->GetNoOfFreeSpaces();
    CCustomModels::ForEachBrCollision(ReadCollision, &ctx); // CED2 .cls entries in user IMGs
    CCustomModels::ForEachGameCollision(ReadGameCollision, &ctx, HasWorldCollisionTarget); // .col and legacy .cls
    // Share near-model bounding volumes with paired LOD models (owns = false)
    // so GetIsOnScreenComplex frustum checks never clip large LOD shells at screen edges.
    for(std::map<int, AutoLodChain>::const_iterator it = lodChainByNearSlot.begin();
        it != lodChainByNearSlot.end(); ++it) {
        CBaseModelInfo *nearInfo = CModelInfo::GetModelInfo(it->first);
        if(!nearInfo || !nearInfo->GetColModel()) continue;
        CColModel *nearCol = nearInfo->GetColModel();
        int lodSlots[2] = { it->second.lod1Slot, it->second.lod2Slot };
        for(int li = 0; li < 2; li++) {
            if(lodSlots[li] < 0) continue;
            CBaseModelInfo *lodInfo = CModelInfo::GetModelInfo(lodSlots[li]);
            if(lodInfo && !lodInfo->DoesOwnColModel())
                lodInfo->SetColModel(nearCol, false);
        }
    }
    CUSTOM_LOG("custom IMG collision: %u installed, %u replacements, %u invalid, %u outside IDE, %u over pool capacity\n",
        ctx.installed, ctx.replaced, ctx.invalid, ctx.missing, ctx.full);
}

void CCustomWorld::LoadIpl(void)
{
    if(modelSlots.empty()) return;
    IplContext ctx;
    CCustomModels::ForEachWorldFile(false, ReadIpl, &ctx);
    CUSTOM_LOG("BR IPL: %u file(s), %u record(s), %u placed, %u exact duplicates, %u LOD link(s), %u invalid, %u long, %u unknown models, %u without DFF, %u invalid coordinates, %u allocation/handle failures; pools %d buildings / %d sector nodes\n",
        ctx.files, ctx.parsed, ctx.placed, ctx.duplicates, ctx.linkedLod, ctx.bad, ctx.overlong,
        ctx.noModel, ctx.noAsset, ctx.outside, ctx.capacity,
        CPools::GetBuildingPool()->GetSize(), CPools::GetPtrNodePool()->GetSize());
    LogUnresolved("unresolved model", ctx.unknownNames);
    LogUnresolved("missing DFF", ctx.missingDffNames);
}

bool CCustomWorld::OwnsModelSlot(int slot)
{
    return slot >= 0 && slot < (int)brSlots.size() && brSlots[slot];
}

namespace {

struct CustomMapLandmark {
    float x;
    float y;
    float heading;
    const char *label;
};

static const CustomMapLandmark kCustomMapLandmarks[] = {
    {  822.0f,   773.0f, 110.0f, "Arzamas Station"   },
    { 1795.0f,  2505.0f, 180.0f, "Batyrevo Station"  },
    { 2700.0f, -2435.0f,  90.0f, "Yuzhny Station"    },
    {-2335.0f,  -195.0f,   0.0f, "Lytkarino Hospital"}
};

static bool SampleDryGroundZ(float x, float y, float &outGroundZ)
{
    bool found = false;
    // Probe below rooftop height first so street-level plazas are preferred over tall roofs.
    float groundZ = CWorld::FindGroundZFor3DCoord(x, y, 45.0f, &found);
    if(!found)
        groundZ = CWorld::FindGroundZFor3DCoord(x, y, 1000.0f, &found);
    if(!found || !std::isfinite(groundZ) || groundZ <= MAP_Z_LOW_LIMIT)
        return false;

    float waterZ = 0.0f;
    if(CWaterLevel::GetWaterLevelNoWaves(x, y, groundZ, &waterZ) && waterZ >= groundZ - 0.5f)
        return false;

    outGroundZ = groundZ;
    return true;
}

static bool FindDynamicDryBuildingGround(const CVector &target, CVector &outPos)
{
    CBuildingPool *pool = CPools::GetBuildingPool();
    if(!pool)
        return false;

    float bestDistSq = 1e30f;
    bool haveBest = false;
    CVector bestPos(0.0f, 0.0f, 20.0f);

    const int n = pool->GetSize();
    for(int i = 0; i < n; i++) {
        CBuilding *b = pool->GetSlot(i);
        if(!b || b->m_area != AREA_MAIN_MAP || b->bIsBIGBuilding)
            continue;
        CBaseModelInfo *mi = CModelInfo::GetModelInfo(b->GetModelIndex());
        if(!mi || !mi->GetColModel() || mi->GetColModel()->numTriangles <= 0)
            continue;
        const CVector bp = b->GetPosition();
        const float dx = bp.x - target.x;
        const float dy = bp.y - target.y;
        const float d2 = dx * dx + dy * dy;
        if(d2 >= bestDistSq)
            continue;

        float gz = 0.0f;
        if(SampleDryGroundZ(bp.x, bp.y, gz)) {
            bestDistSq = d2;
            bestPos = CVector(bp.x, bp.y, gz);
            haveBest = true;
        }
    }

    if(haveBest)
        outPos = bestPos;
    return haveBest;
}

} // namespace

bool CCustomWorld::ResolveSpawnPosition(CVector &pos, float *outHeading)
{
    float groundZ = 0.0f;
    if(SampleDryGroundZ(pos.x, pos.y, groundZ)) {
        if(pos.z <= MAP_Z_LOW_LIMIT)
            pos.z = groundZ;
        return false;
    }

    const CVector orig = pos;
    const size_t count = sizeof(kCustomMapLandmarks) / sizeof(kCustomMapLandmarks[0]);
    for(size_t i = 0; i < count; i++) {
        if(SampleDryGroundZ(kCustomMapLandmarks[i].x, kCustomMapLandmarks[i].y, groundZ)) {
            pos = CVector(kCustomMapLandmarks[i].x, kCustomMapLandmarks[i].y, groundZ);
            if(outHeading)
                *outHeading = kCustomMapLandmarks[i].heading;
            CUSTOM_LOG("CustomWorld: redirected spawn (%.1f, %.1f) -> %s (%.1f, %.1f, %.2f)\n",
                orig.x, orig.y, kCustomMapLandmarks[i].label, pos.x, pos.y, pos.z);
            return true;
        }
    }

    CVector dynPos;
    if(FindDynamicDryBuildingGround(CVector(0.0f, 0.0f, 0.0f), dynPos)) {
        pos = dynPos;
        if(outHeading)
            *outHeading = 0.0f;
        CUSTOM_LOG("CustomWorld: redirected spawn (%.1f, %.1f) -> dynamic ground (%.1f, %.1f, %.2f)\n",
            orig.x, orig.y, pos.x, pos.y, pos.z);
        return true;
    }

    return false;
}

bool CCustomWorld::ResolveRestartPosition(const CVector &refPos, CVector &inOutRestartPos, float *inOutHeading)
{
    float bestDistSq = 1e30f;
    int bestIdx = -1;
    float bestZ = 0.0f;

    const size_t count = sizeof(kCustomMapLandmarks) / sizeof(kCustomMapLandmarks[0]);
    for(size_t i = 0; i < count; i++) {
        float gz = 0.0f;
        if(!SampleDryGroundZ(kCustomMapLandmarks[i].x, kCustomMapLandmarks[i].y, gz))
            continue;
        const float dx = kCustomMapLandmarks[i].x - refPos.x;
        const float dy = kCustomMapLandmarks[i].y - refPos.y;
        const float d2 = dx * dx + dy * dy;
        if(d2 < bestDistSq) {
            bestDistSq = d2;
            bestIdx = (int)i;
            bestZ = gz;
        }
    }

    if(bestIdx >= 0) {
        inOutRestartPos = CVector(kCustomMapLandmarks[bestIdx].x, kCustomMapLandmarks[bestIdx].y, bestZ);
        if(inOutHeading)
            *inOutHeading = kCustomMapLandmarks[bestIdx].heading;
        return true;
    }

    float curZ = 0.0f;
    if(SampleDryGroundZ(inOutRestartPos.x, inOutRestartPos.y, curZ)) {
        inOutRestartPos.z = curZ;
        return false;
    }

    CVector dynPos;
    if(FindDynamicDryBuildingGround(refPos, dynPos)) {
        inOutRestartPos = dynPos;
        if(inOutHeading)
            *inOutHeading = 0.0f;
        return true;
    }

    return false;
}

int CCustomWorld::ResolveSourceModelId(int sourceId)
{
    std::map<int, int>::const_iterator it = modelSlots.find(sourceId);
    return it != modelSlots.end() ? it->second : -1;
}

int CCustomWorld::ResolveWeaponSourceModelId(int sourceId)
{
    std::map<int, int>::const_iterator it = weaponSlots.find(sourceId);
    if(it != weaponSlots.end()) {
        CBaseModelInfo *mi = CModelInfo::GetModelInfo(it->second);
        if(mi && mi->GetModelType() == MITYPE_WEAPON)
            return it->second;
    }
    std::map<int, int>::const_iterator fallback = modelSlots.find(sourceId);
    if(fallback != modelSlots.end()) {
        CBaseModelInfo *mi = CModelInfo::GetModelInfo(fallback->second);
        if(mi && mi->GetModelType() == MITYPE_WEAPON)
            return fallback->second;
    }
    return -1;
}

const char *CCustomWorld::GetWeaponIdeAnimName(int slot)
{
    std::map<int, std::string>::const_iterator it = weaponIdeAnims.find(slot);
    return it != weaponIdeAnims.end() ? it->second.c_str() : "";
}

void CCustomWorld::Shutdown(void)
{
    CCustomModels::SetSourceModelResolver(nil);
    CCustomModels::SetWeaponSourceModelResolver(nil);
    CPedModelInfo::SetFeetOffset(1.04f);
    modelSlots.clear();
    weaponSlots.clear();
    weaponIdeAnims.clear();
    nameSlots.clear();
    lodChainByNearSlot.clear();
    lodTargetSlots.clear();
    selfFarProxySlots.clear();
    std::fill(brSlots.begin(), brSlots.end(), false);
    ideLoaded = false;
    collisionLoaded = false;
}

#endif // CUSTOM_MODELS
