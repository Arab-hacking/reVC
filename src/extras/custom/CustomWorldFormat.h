#ifndef REVC_CUSTOM_WORLD_FORMAT_H
#define REVC_CUSTOM_WORLD_FORMAT_H

// BR's IDE and IPL records look like SA records, not VC's IDE/axis-angle IPL.
// Keep the text parser independent of RenderWare so malformed archive entries
// can be exercised without loading a game (and never reach VC's sscanf code).
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <climits>
#include <clocale>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>
#include <map>
#include <functional>

namespace customworld {

enum { MAX_IDE_MODEL_NAME_LEN = 23, MAX_IDE_TXD_NAME_LEN = 31 };

struct Model {
    enum Kind { OBJECT, TIME_OBJECT, ANIM_OBJECT, PED, VEHICLE, WEAPON } kind;
    int id;
    std::string name, txd, anim;
    float distance;
    unsigned flags;
    int timeOn, timeOff;
    // Only the SA IDE fields that can be mapped safely to a VC model-info.
    // The game's handling.cfg/physics.json are deliberately NOT parsed.
    std::string subtype, handling, gameName, pedStats, animGroup, vehicleClass;
    std::string pedVoiceType, voiceMin, voiceMax;
    unsigned driveMask;
    int radio1, radio2;
    bool hasPedFeetOffset = false;
    float pedFeetOffset = 0.0f;
    float wheelScale;
    // vehicles.ide traffic fields. Without them a vehicle model exists but
    // traffic generation can never pick it.
    int frequency = 0;
    int level = 0;
};

struct Instance {
    int id, interior, lod;
    int instIndex;          // 0-based line index inside the IPL's inst section
    std::string name;
    float pos[3], scale[3], quat[4];  // x, y, z, w
    Instance() : id(-1), interior(0), lod(-1), instIndex(-1) {
        pos[0] = pos[1] = pos[2] = 0.0f;
        scale[0] = scale[1] = scale[2] = 1.0f;
        quat[0] = quat[1] = quat[2] = 0.0f;
        quat[3] = 1.0f;
    }
};

// Identical instances exported into multiple IPLs need only one building;
// otherwise duplicate geometry z-fights at the same position. Compare the
// actual resolved VC model, area, position, scale and rotation, not the BR
// numeric ID (which is reused) or an imprecisely rounded position. q and -q
// are the same rotation. Keep genuinely distinct placements and scenery.
struct PlacementKey {
    int slot, interior;
    float v[10];
    PlacementKey(int modelSlot, const Instance &i) : slot(modelSlot), interior(i.interior) {
        for(int k = 0; k < 3; k++) v[k] = i.pos[k];
        int sign = 1;
        for(int k = 3; k >= 0; k--)
            if(i.quat[k] != 0.0f) { sign = i.quat[k] < 0.0f ? -1 : 1; break; }
        for(int k = 0; k < 4; k++) v[3+k] = sign * i.quat[k];
        for(int k = 0; k < 3; k++) v[7+k] = i.scale[k];
    }
    bool operator==(const PlacementKey &other) const {
        if(slot != other.slot || interior != other.interior) return false;
        for(int k = 0; k < 10; k++) if(v[k] != other.v[k]) return false;
        return true;
    }
};
struct PlacementHash {
    size_t operator()(const PlacementKey &key) const {
        size_t h = std::hash<int>()(key.slot);
        h ^= std::hash<int>()(key.interior) + 0x9e3779b9U + (h<<6) + (h>>2);
        for(int k = 0; k < 10; k++)
            h ^= std::hash<float>()(key.v[k]) + 0x9e3779b9U + (h<<6) + (h>>2);
        return h;
    }
};

struct Stats {
    size_t records, rejected, overlong;
    bool hasFeetOffset;
    float feetOffset;
    Stats() : records(0), rejected(0), overlong(0), hasFeetOffset(false), feetOffset(1.04f) {}
};

inline std::string Lower(const std::string &s)
{
    std::string out = s;
    for(size_t i = 0; i < out.size(); i++)
        out[i] = (char)std::tolower((unsigned char)out[i]);
    return out;
}

// The numeric ID is not a unique key across IDE files. Keep all names so an
// IPL with a reused ID can resolve its *actual* model instead of the last IDE's
// unrelated definition. Within one name the last file still wins.
struct ModelIndex {
    std::map<std::string, Model> definitions;
    std::map<int, std::string> lastNameForId;
    std::map<std::string, std::string> txdParents; // lower(child) -> parent
    size_t conflicts, sharedNames;
    ModelIndex() : conflicts(0), sharedNames(0) {}
    void Add(const Model &m, bool preserveExistingId = false) {
        std::string key = Lower(m.name);
        std::map<int, std::string>::iterator prev = lastNameForId.find(m.id);
        if(prev != lastNameForId.end() && prev->second != key) conflicts++;
        if(!preserveExistingId || prev == lastNameForId.end())
            lastNameForId[m.id] = key;
        std::map<std::string, Model>::iterator same = definitions.find(key);
        if(same != definitions.end() && same->second.id != m.id) sharedNames++;
        definitions[key] = m;
    }
    void AddTxdParent(const std::string &child, const std::string &parent) {
        std::string c = Lower(child), p = Lower(parent);
        if(!c.empty() && !p.empty() && c != p)
            txdParents[c] = parent;
    }
};

// Some submitted records visually use Cyrillic С/с in an otherwise Latin
// model name. The matching IDE/DFF (e.g. L1_r3_rdBridgC) uses Latin C. Repair
// only this observed confusable, not arbitrary UTF-8 or a lossy global recode.
inline std::string ModelName(const std::string &source)
{
    std::string out;
    for(size_t i = 0; i < source.size();) {
        if(i+1 < source.size() && (unsigned char)source[i] == 0xD0 &&
           (unsigned char)source[i+1] == 0xA1) {
            out += 'C'; i += 2;
        } else if(i+1 < source.size() && (unsigned char)source[i] == 0xD1 &&
                  (unsigned char)source[i+1] == 0x81) {
            out += 'c'; i += 2;
        } else out += source[i++];
    }
    return out;
}

inline bool Name(const std::string &s, size_t maxLen)
{
    if(s.empty() || s.size() > maxLen) return false;
    for(size_t i = 0; i < s.size(); i++) {
        unsigned char c = (unsigned char)s[i];
        if(c >= 128 || !(std::isalnum(c) || c == '_' || c == '-' || c == '.' ||
                         c == '(' || c == ')')) return false;
    }
    return true;
}

inline bool Int(const std::string &s, int &out)
{
    if(s.empty()) return false;
    char *end;
    errno = 0;
    long n = std::strtol(s.c_str(), &end, 10);
    if(errno || *end || n < INT_MIN || n > INT_MAX) return false;
    out = (int)n;
    return true;
}

inline bool UInt(const std::string &s, unsigned &out)
{
    if(s.empty() || s[0] == '-') return false;
    char *end;
    errno = 0;
    unsigned long n = std::strtoul(s.c_str(), &end,
        s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X') ? 16 : 10);
    if(errno || *end || n > UINT_MAX) return false;
    out = (unsigned)n;
    return true;
}

inline bool Hex(const std::string &s, unsigned &out)
{
    if(s.empty() || s[0] == '-') return false;
    char *end;
    errno = 0;
    unsigned long n = std::strtoul(s.c_str(), &end, 16);
    if(errno || *end || n > UINT_MAX) return false;
    out = (unsigned)n;
    return true;
}

inline bool Float(const std::string &s, float &out)
{
    if(s.empty()) return false;
    char *end;
    errno = 0;
    float n = std::strtof(s.c_str(), &end);
    if((errno || *end) && *end == '.') {
        const struct lconv *lc = std::localeconv();
        if(lc && lc->decimal_point && lc->decimal_point[0] != '\0' &&
           lc->decimal_point[0] != '.') {
            std::string fixed = s;
            for(size_t k = 0; k < fixed.size(); k++)
                if(fixed[k] == '.') fixed[k] = lc->decimal_point[0];
            errno = 0;
            n = std::strtof(fixed.c_str(), &end);
            if(errno || *end || !std::isfinite(n)) return false;
            out = n;
            return true;
        }
    }
    if(errno || *end || !std::isfinite(n)) return false;
    out = n;
    return true;
}

inline std::vector<std::string> Tokens(const std::string &line)
{
    std::vector<std::string> out;
    size_t start = 0;
    for(size_t i = 0; i <= line.size(); i++) {
        bool sep = i == line.size() || line[i] == ',' ||
                   std::isspace((unsigned char)line[i]);
        if(!sep) continue;
        if(i > start) out.push_back(line.substr(start, i - start));
        start = i + 1;
        if(out.size() > 32) break;
    }
    return out;
}

inline bool ParseModel(const std::vector<std::string> &t, Model &m)
{
    if(t.size() < 5 || t.size() > 10 || !Int(t[0], m.id) || m.id < 0) return false;
    m.name = ModelName(t[1]);
    if(!Name(m.name, MAX_IDE_MODEL_NAME_LEN)) return false;
    m.anim.clear();
    m.timeOn = m.timeOff = -1;
    if(m.kind == Model::ANIM_OBJECT) {
        // SA anim: id, model, TXD, animBlock, drawdist, flags. Confusing
        // these two names assigned the animation dictionary as a TXD, leaving
        // several placed objects with the wrong or missing textures.
        if(t.size() != 6 || !Name(t[3], 63)) return false;
        m.txd = ModelName(t[2]);
        // One supplied IDE repeats its 15-byte model/TXD name twice in the
        // TXD column. The engine slot name is limited to 19 bytes; repair
        // this exact duplication, but never truncate an arbitrary name.
        if(m.txd.size() > 19 && Lower(m.txd) == Lower(m.name + m.name))
            m.txd = m.name;
        if(!Name(m.txd, MAX_IDE_TXD_NAME_LEN)) return false;
        m.anim = t[3]; // VC has no compatible per-object SA animation here.
        if(!Float(t[4], m.distance) || !UInt(t[5], m.flags)) return false;
    } else {
        m.txd = ModelName(t[2]);
        if(m.txd.size() > 19 && Lower(m.txd) == Lower(m.name + m.name))
            m.txd = m.name;
        if(!Name(m.txd, MAX_IDE_TXD_NAME_LEN)) return false;
        size_t end = t.size();
        if(m.kind == Model::TIME_OBJECT) {
            if(end == 5) {
                // Several landfill "tobj" records have no time fields at all.
                // They can be placed as ordinary, always-visible objects; a
                // time window cannot be guessed from an incomplete export.
                m.kind = Model::OBJECT;
            } else {
                if(end < 7 || !Int(t[end-2], m.timeOn) ||
                   !Int(t[end-1], m.timeOff) ||
                   m.timeOn < 0 || m.timeOn > 24 ||
                   m.timeOff < 0 || m.timeOff > 24) return false;
                end -= 2;
            }
        }
        // SA IDE: either one draw distance, or a mesh count (1..3) followed
        // by that many draw distances. The LAST field before the time window
        // is always flags. Treating the mesh count as the draw distance made
        // 202 objects disappear at distance 1 and misread their flags.
        if(end < 5 || end > 8) return false;
        size_t count = end == 5 ? 1 : end - 5;
        size_t first = end == 5 ? 3 : 4;
        int declared;
        if(end != 5 && (!Int(t[3], declared) || declared != (int)count)) return false;
        m.distance = 0.0f;
        for(size_t k = 0; k < count; k++) {
            float d;
            if(!Float(t[first+k], d) || d <= 0.0f || d >= 100000.0f) return false;
            if(d > m.distance) m.distance = d; // VC uses one flattened atomic
        }
        if(!UInt(t[end-1], m.flags)) return false;
    }
    return m.distance > 0.0f && m.distance < 100000.0f;
}

// SA/BR peds have optional radio2, per-ped feetOffset (12th column float),
// or SA voice metadata fields after the radio channels (plus possible extra
// trailing tokens in BR exports).
inline bool ParsePed(const std::vector<std::string> &t, Model &m)
{
    if(t.size() < 10 || !Int(t[0], m.id) || m.id < 0) return false;
    m.name = ModelName(t[1]);
    m.txd = ModelName(t[2]);
    m.subtype = t[3];
    m.pedStats = t[4];
    m.animGroup = t[5];
    m.anim = t[8];
    m.radio2 = -1;
    m.hasPedFeetOffset = false;
    m.pedFeetOffset = 0.0f;
    m.pedVoiceType.clear();
    m.voiceMin.clear();
    m.voiceMax.clear();
    if(!Name(m.name, MAX_IDE_MODEL_NAME_LEN) || !Name(m.txd, MAX_IDE_TXD_NAME_LEN) || !Name(m.subtype, 24) ||
       !Name(m.pedStats, 31) || !Name(m.animGroup, 31) || !Name(m.anim, 63) ||
       !Hex(t[6], m.driveMask) || !Hex(t[7], m.flags) ||
       !Int(t[9], m.radio1) || m.radio1 < -1 || m.radio1 > 255)
        return false;
    if(t.size() > 10) {
        if(Int(t[10], m.radio2)) {
            if(m.radio2 < -1 || m.radio2 > 255)
                return false;
            if(t.size() == 12) {
                float f = 0.0f;
                if(Float(t[11], f) && f > 0.0f && f < 5.0f) {
                    m.hasPedFeetOffset = true;
                    m.pedFeetOffset = f;
                } else {
                    m.pedVoiceType = t[11];
                }
            } else if(t.size() >= 13) {
                m.pedVoiceType = t[11];
                m.voiceMin = t[12];
                if(t.size() >= 14) {
                    float f = 0.0f;
                    if(t.size() == 14 && Float(t[13], f) && f > 0.0f && f < 5.0f) {
                        m.hasPedFeetOffset = true;
                        m.pedFeetOffset = f;
                    } else {
                        m.voiceMax = t[13];
                    }
                }
                if(t.size() >= 15) {
                    float f = 0.0f;
                    if(Float(t[14], f) && f > 0.0f && f < 5.0f) {
                        m.hasPedFeetOffset = true;
                        m.pedFeetOffset = f;
                    }
                }
            }
        } else if(Lower(t[10]).compare(0, 9, "ped_type_") == 0) {
            m.radio2 = -1;
            m.pedVoiceType = t[10];
            if(t.size() > 11) m.voiceMin = t[11];
            if(t.size() > 12) {
                float f = 0.0f;
                if(t.size() == 13 && Float(t[12], f) && f > 0.0f && f < 5.0f) {
                    m.hasPedFeetOffset = true;
                    m.pedFeetOffset = f;
                } else {
                    m.voiceMax = t[12];
                }
            }
            if(t.size() >= 14) {
                float f = 0.0f;
                if(Float(t[13], f) && f > 0.0f && f < 5.0f) {
                    m.hasPedFeetOffset = true;
                    m.pedFeetOffset = f;
                }
            }
        } else if(t.size() == 11) {
            float f = 0.0f;
            if(Float(t[10], f) && f > 0.0f && f < 5.0f) {
                m.radio2 = -1;
                m.hasPedFeetOffset = true;
                m.pedFeetOffset = f;
            } else {
                return false;
            }
        } else {
            return false;
        }
    }
    return true;
}

inline bool ParseVehicle(const std::vector<std::string> &t, Model &m)
{
    // Most records have 15 fields; boats and planes also use an 11-field
    // shape. Do not pass SA fields/flags to VC's unchecked sscanf loader.
    if((t.size() != 11 && t.size() != 15) || !Int(t[0], m.id) || m.id < 0)
        return false;
    m.name = ModelName(t[1]);
    m.txd = ModelName(t[2]);
    m.subtype = Lower(t[3]);
    m.handling = t[4];
    m.gameName = t[5];
    m.anim = t[6];
    m.vehicleClass = Lower(t[7]);
    unsigned frequency, level;
    if(!Name(m.name, MAX_IDE_MODEL_NAME_LEN) || !Name(m.txd, MAX_IDE_TXD_NAME_LEN) || !Name(m.subtype, 16) ||
       !Name(m.handling, 16) || !Name(m.gameName, 31) ||
       !Name(m.anim, 63) || !Name(m.vehicleClass, 31) ||
       !UInt(t[8], frequency) || frequency > 255 ||
       !UInt(t[9], level) || level > 127 || !Hex(t[10], m.flags))
        return false;
    m.frequency = (int)frequency;
    m.level = (int)level;
    m.wheelScale = 1.0f;
    if(t.size() == 15 && (!Float(t[12], m.wheelScale) ||
       m.wheelScale < 0.1f || m.wheelScale > 5.0f))
        return false;
    return true;
}

inline bool ParseWeapon(const std::vector<std::string> &t, Model &m)
{
    if(!Int(t[0], m.id) || m.id < 0) return false;
    if(t.size() == 3) {
        m.name = ModelName(t[1]);
        m.txd = m.name; // BR WEAP supplies no TXD; use same-named IMG pair if present
        return Name(m.name, MAX_IDE_MODEL_NAME_LEN) && Name(m.txd, MAX_IDE_TXD_NAME_LEN) &&
               Float(t[2], m.distance) && m.distance > 0.0f && m.distance < 100000.0f;
    }
    if(t.size() == 6) {
        // SA / VC weapon IDE: id, model, txd, anim, objCount, drawDistance
        m.name = ModelName(t[1]);
        m.txd = ModelName(t[2]);
        if(Lower(m.txd) == "null" || m.txd.empty())
            m.txd = m.name;
        m.anim = ModelName(t[3]);
        unsigned objCount = 0;
        return Name(m.name, MAX_IDE_MODEL_NAME_LEN) && Name(m.txd, MAX_IDE_TXD_NAME_LEN) &&
               Name(m.anim, 63) && UInt(t[4], objCount) &&
               Float(t[5], m.distance) && m.distance > 0.0f && m.distance < 100000.0f;
    }
    return false;
}

inline bool ParseInstance(const std::vector<std::string> &t, Instance &i)
{
    if(t.size() < 10 || t.size() > 13 || !Int(t[0], i.id) || i.id < 0)
        return false;
    i.name = ModelName(t[1]);
    if(!Name(i.name, MAX_IDE_MODEL_NAME_LEN)) return false;

    size_t posIdx = 3, quatIdx = 6;
    i.scale[0] = i.scale[1] = i.scale[2] = 1.0f;
    if(t.size() == 10 || t.size() == 11) {
        if(!Int(t[2], i.interior) || i.interior < 0 || i.interior > 0xFFFF)
            return false;
    } else if(t.size() == 13) {
        // VC format: id, model, interior, x, y, z, sx, sy, sz, qx, qy, qz, qw
        if(!Int(t[2], i.interior) || i.interior < 0 || i.interior > 0xFFFF)
            return false;
        for(int k = 0; k < 3; k++) {
            float sc;
            if(!Float(t[6+k], sc) || sc <= 0.0f || sc >= 10000.0f) return false;
            i.scale[k] = sc;
        }
        posIdx = 3;
        quatIdx = 9;
    } else {
        // GTA3 format (12 tokens): id, model, x, y, z, sx, sy, sz, qx, qy, qz, qw
        i.interior = 0;
        for(int k = 0; k < 3; k++) {
            float sc;
            if(!Float(t[5+k], sc) || sc <= 0.0f || sc >= 10000.0f) return false;
            i.scale[k] = sc;
        }
        posIdx = 2;
        quatIdx = 8;
    }

    for(int k = 0; k < 3; k++)
        if(!Float(t[posIdx+k], i.pos[k]) || std::fabs(i.pos[k]) > 100000.0f) return false;
    double norm = 0;
    for(int k = 0; k < 4; k++) {
        if(!Float(t[quatIdx+k], i.quat[k])) return false;
        norm += (double)i.quat[k] * i.quat[k];
    }
    const double minNorm = t.size() == 12 ? 0.5 : 0.01;
    const double maxNorm = t.size() == 12 ? 2.0 : 100.0;
    if(norm < minNorm || norm > maxNorm) return false;
    float scale = 1.0f / (float)std::sqrt(norm);
    for(int k = 0; k < 4; k++) i.quat[k] *= scale;
    i.lod = -1;
    if(t.size() != 11) return true;
    if(Int(t[10], i.lod)) return true;
    if(t[10] == "-1-1") { i.lod = -1; return true; }
    // Quest/race IPLs export a floating-point draw distance here (200.0 or
    // 299.0), not an index into the inst section. Their IDE already supplies
    // that distance; never turn it into a LOD link to an unrelated object.
    float drawDistance;
    return t[10].find_first_of(".eE") != std::string::npos &&
           Float(t[10], drawDistance) && drawDistance > 0.0f &&
           drawDistance < 100000.0f;
}

inline std::string RepairInstDecimalCommas(const std::string &line)
{
    if(line.find_first_of(" \t") == std::string::npos)
        return std::string();
    std::string out = line;
    bool changed = false;
    int fieldIdx = 0;
    bool inTok = false;
    bool mergedInField = false;
    for(size_t p = 0; p < out.size(); p++) {
        unsigned char c = (unsigned char)out[p];
        if(c == ',' || std::isspace(c)) {
            if(c == ',' && !mergedInField && fieldIdx >= 3 && fieldIdx <= 9 &&
               p > 0 && p + 1 < out.size() &&
               std::isdigit((unsigned char)out[p - 1]) &&
               std::isdigit((unsigned char)out[p + 1])) {
                size_t q = p + 1;
                while(q < out.size() && (std::isdigit((unsigned char)out[q]) ||
                      out[q] == 'e' || out[q] == 'E' || out[q] == '+' || out[q] == '-'))
                    q++;
                if(q + 1 >= out.size() || out[q] != ',' ||
                   (!std::isdigit((unsigned char)out[q + 1]) &&
                    out[q + 1] != '-' && out[q + 1] != '+')) {
                    out[p] = '.';
                    changed = true;
                    mergedInField = true;
                    continue;
                }
            }
            if(inTok) {
                fieldIdx++;
                inTok = false;
                mergedInField = false;
            }
        } else {
            inTok = true;
        }
    }
    return changed ? out : std::string();
}

// SA's IPL loader conjugates the quaternion for tilted objects and uses a
// negative heading for upright ones. VC's LoadObjectInstance already rotates
// by -2*acos(w): passing the ORIGINAL IPL axis gives that same orientation.
// Negating xyz here would cancel VC's negative angle and turn the map backwards.
inline void ViceAxis(const Instance &i, float axis[3], float &w)
{
    w = std::fmax(-1.0f, std::fmin(1.0f, i.quat[3]));
    float sinHalf = std::sqrt(std::fmax(0.0f, 1.0f - w*w));
    if(sinHalf < 1.0e-6f) {
        axis[0] = axis[1] = 0.0f; axis[2] = 1.0f;
    } else {
        for(int k = 0; k < 3; k++) axis[k] = i.quat[k] / sinHalf;
    }
}

// Parse a complete file without relying on a trailing NUL, commas, or native
// line endings. A too-long line is rejected as a whole (not parsed in pieces).
template<class ModelFn, class InstanceFn, class TxdParentFn>
Stats ParseWithTxdParents(const unsigned char *data, size_t size, bool ide,
                          ModelFn onModel, InstanceFn onInstance, TxdParentFn onTxdParent)
{
    Stats stats;
    if(!data || size > 64u*1024u*1024u) { stats.rejected++; return stats; }
    if(!ide && size >= 76 && std::memcmp(data, "bnry", 4) == 0) {
        auto rdU32 = [&](size_t off) -> uint32_t {
            return (uint32_t)data[off] | ((uint32_t)data[off+1] << 8) |
                   ((uint32_t)data[off+2] << 16) | ((uint32_t)data[off+3] << 24);
        };
        uint32_t numInst = rdU32(4);
        uint32_t instOff = rdU32(28);
        if(instOff < 76 || instOff > size || (size_t)numInst > (size - instOff) / 40) {
            stats.rejected++;
            return stats;
        }
        for(uint32_t n = 0; n < numInst; n++) {
            size_t off = (size_t)instOff + (size_t)n * 40;
            Instance i;
            std::memcpy(i.pos, data + off, 12);
            std::memcpy(i.quat, data + off + 12, 16);
            int32_t rawId = 0, rawInterior = 0, rawLod = -1;
            std::memcpy(&rawId, data + off + 28, 4);
            std::memcpy(&rawInterior, data + off + 32, 4);
            std::memcpy(&rawLod, data + off + 36, 4);
            i.id = (int)rawId;
            i.interior = (int)rawInterior;
            i.lod = (int)rawLod;
            i.instIndex = (int)n;
            if(i.id < 0 || i.interior < 0 || i.interior > 0xFFFF || i.lod < -1 ||
               !std::isfinite(i.pos[0]) || !std::isfinite(i.pos[1]) || !std::isfinite(i.pos[2]) ||
               std::fabs(i.pos[0]) > 100000.0f || std::fabs(i.pos[1]) > 100000.0f || std::fabs(i.pos[2]) > 100000.0f ||
               !std::isfinite(i.quat[0]) || !std::isfinite(i.quat[1]) || !std::isfinite(i.quat[2]) || !std::isfinite(i.quat[3])) {
                stats.rejected++;
                continue;
            }
            double norm = 0;
            for(int k = 0; k < 4; k++) norm += (double)i.quat[k] * i.quat[k];
            if(norm < 0.01 || norm > 100.0) {
                stats.rejected++;
                continue;
            }
            float scale = 1.0f / (float)std::sqrt(norm);
            for(int k = 0; k < 4; k++) i.quat[k] *= scale;
            onInstance(i);
            stats.records++;
        }
        return stats;
    }
    std::string section;
    int instLineIdx = 0;
    for(size_t pos = 0; pos < size;) {
        size_t end = pos;
        while(end < size && data[end] != '\n') end++;
        size_t n = end - pos;
        if(n > 511 || std::memchr(data + pos, 0, n) != NULL) {
            if(!ide && section == "inst") instLineIdx++;
            stats.overlong++; pos = end + (end < size); continue;
        }
        std::string line((const char *)data + pos, n);
        pos = end + (end < size);
        while(line.compare(0, 3, "\xef\xbb\xbf") == 0) line.erase(0, 3);
        size_t comment = line.find('#');
        size_t semi = line.find(';');
        size_t slash = line.find("//");
        if(semi < comment) comment = semi;
        if(slash < comment) comment = slash;
        if(comment != std::string::npos) line.resize(comment);
        std::vector<std::string> t = Tokens(line);
        if(t.empty()) continue;
        // SA/BR peds.ide supports inline FEET_OFFSET = <float> metadata directives
        // (including compact FEET_OFFSET=1.04 without spaces).
        if(ide && section == "peds" && Lower(t[0]).compare(0, 11, "feet_offset") == 0) {
            std::string first = Lower(t[0]);
            std::string valStr;
            if(first.size() > 11 && first[11] == '=')
                valStr = t[0].substr(12);
            else if(t.size() >= 3 && t[1] == "=")
                valStr = t[2];
            else if(t.size() >= 2 && t[1][0] == '=')
                valStr = t[1].size() > 1 ? t[1].substr(1) : (t.size() >= 3 ? t[2] : std::string());
            else if(t.size() >= 2)
                valStr = t[1];
            float f = 0.0f;
            if(Float(valStr, f) && f > 0.0f && f < 5.0f) {
                stats.feetOffset = f;
                stats.hasFeetOffset = true;
            }
            continue;
        }
        if(t.size() == 1) {
            std::string keyword = Lower(t[0]);
            if(keyword == "end") section.clear();
            else {
                section = keyword; // BR files do not all use 'end' between sections
                if(section == "inst") instLineIdx = 0;
            }
            continue;
        }
        if(ide && (section == "objs" || section == "tobj" || section == "anim" ||
                   section == "cars" || section == "peds" || section == "weap")) {
            Model m;
            m.kind = section == "tobj" ? Model::TIME_OBJECT :
                     section == "anim" ? Model::ANIM_OBJECT :
                     section == "cars" ? Model::VEHICLE :
                     section == "peds" ? Model::PED :
                     section == "weap" ? Model::WEAPON : Model::OBJECT;
            bool valid = m.kind == Model::VEHICLE ? ParseVehicle(t, m) :
                         m.kind == Model::PED ? ParsePed(t, m) :
                         m.kind == Model::WEAPON ? ParseWeapon(t, m) : ParseModel(t, m);
            if(valid) { onModel(m); stats.records++; }
            else stats.rejected++;
        } else if(ide && section == "txdp") {
            if(t.size() == 2) {
                std::string child = ModelName(t[0]), parent = ModelName(t[1]);
                if(Name(child, 31) && Name(parent, 31) && Lower(child) != Lower(parent)) {
                    onTxdParent(child, parent);
                    stats.records++;
                } else {
                    stats.rejected++;
                }
            } else {
                stats.rejected++;
            }
        } else if(!ide && section == "inst") {
            int curInstIdx = instLineIdx++;
            Instance i;
            bool ok = false;
            if(t.size() == 10 || t.size() == 11 || t.size() == 13) {
                ok = ParseInstance(t, i);
            } else if(t.size() >= 12) {
                std::string repaired = RepairInstDecimalCommas(line);
                if(!repaired.empty()) {
                    std::vector<std::string> rt = Tokens(repaired);
                    if(rt.size() == 10 || rt.size() == 11 || rt.size() == 13)
                        ok = ParseInstance(rt, i);
                }
                if(!ok && t.size() == 12)
                    ok = ParseInstance(t, i);
                if(!ok && t.size() == 12 && !t[5].empty() && t[6].size() >= 1 &&
                   t[6].size() <= 6 &&
                   t[5].find_first_not_of("-0123456789") == std::string::npos &&
                   t[6].find_first_not_of("0123456789") == std::string::npos) {
                    std::vector<std::string> merged = t;
                    merged[5] += "." + merged[6];
                    merged.erase(merged.begin() + 6);
                    ok = ParseInstance(merged, i);
                }
            }
            if(ok) { i.instIndex = curInstIdx; onInstance(i); stats.records++; }
            else stats.rejected++;
        }
        // Other sections (e.g. BR occl and 2dfx) do not have VC's layout.
    }
    return stats;
}

template<class ModelFn, class InstanceFn>
Stats Parse(const unsigned char *data, size_t size, bool ide,
            ModelFn onModel, InstanceFn onInstance)
{
    return ParseWithTxdParents(data, size, ide, onModel, onInstance,
                               [](const std::string &, const std::string &) {});
}

template<class Fn>
Stats ParseIde(const unsigned char *data, size_t size, Fn fn) {
    return Parse(data, size, true, fn, [](const Instance &) {});
}
template<class Fn, class TxdParentFn>
Stats ParseIde(const unsigned char *data, size_t size, Fn fn, TxdParentFn txdpFn) {
    return ParseWithTxdParents(data, size, true, fn, [](const Instance &) {}, txdpFn);
}
template<class Fn>
Stats ParseIpl(const unsigned char *data, size_t size, Fn fn) {
    return Parse(data, size, false, [](const Model &) {}, fn);
}

// Collect candidate base (near) model names for a lowercase LOD model name from lod.ide.
inline void CollectLodBaseCandidates(const std::string &nm, std::vector<std::string> &baseCands)
{
    baseCands.clear();
    if(nm.size() > 5 && nm.compare(0, 5, "lod1_") == 0)
        baseCands.push_back(nm.substr(5));
    if(nm.size() > 4 && nm.compare(0, 4, "lod1") == 0)
        baseCands.push_back(nm.substr(4));
    if(nm.size() > 4 && nm.compare(0, 4, "lod_") == 0) {
        baseCands.push_back(nm.substr(4));
        baseCands.push_back("sm_" + nm.substr(4));
    }
    if(nm.size() > 3 && nm.compare(0, 3, "lod") == 0 && nm[3] != '_')
        baseCands.push_back(nm.substr(3));
    if(nm.size() > 3 && nm.compare(0, 3, "l2_") == 0) {
        baseCands.push_back(nm.substr(3));
        baseCands.push_back("l1_" + nm.substr(3));
        baseCands.push_back("1_" + nm.substr(3));
    }
    if(nm.size() > 2 && nm.compare(0, 2, "2_") == 0) {
        baseCands.push_back("1_" + nm.substr(2));
        baseCands.push_back(nm.substr(2));
    }
    if(nm.size() > 5 && nm.compare(nm.size() - 5, 5, "_lod2") == 0)
        baseCands.push_back(nm.substr(0, nm.size() - 5));
    if(nm.size() > 5 && nm.compare(nm.size() - 5, 5, "_lod1") == 0)
        baseCands.push_back(nm.substr(0, nm.size() - 5));
    if(nm.size() > 4 && nm.compare(nm.size() - 4, 4, "_lod") == 0)
        baseCands.push_back(nm.substr(0, nm.size() - 4));
}

} // namespace customworld
#endif
