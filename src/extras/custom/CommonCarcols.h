#ifndef REVC_COMMON_CARCOLS_H
#define REVC_COMMON_CARCOLS_H

// Parses data/carcols.dat from custom archives (col RGB palette plus car and
// car4 colour combination tables). Palette indices are validated against 0..255
// and applied to CVehicleModelInfo::ms_vehicleColourTable and per-model colour
// combination lists by model name.
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace commoncarcols {

enum { MAX_CARCOLS_BYTES = 1024 * 1024 };

struct RGB { uint8_t r, g, b; };

struct ColourCombo {
    uint8_t c1;
    uint8_t c2;
    uint8_t c3;
    uint8_t c4;
};

struct VehicleColours {
    std::string modelName;
    std::vector<ColourCombo> combinations;
    bool isFourColour;
};

struct Data {
    std::vector<RGB> palette;
    std::vector<VehicleColours> vehicles;
};

namespace detail {

inline std::string LowerAscii(const std::string &s)
{
    std::string out = s;
    for(size_t i = 0; i < out.size(); i++)
        out[i] = (char)std::tolower((unsigned char)out[i]);
    return out;
}

inline bool ParseByteToken(const std::string &tok, uint8_t &out)
{
    if(tok.empty()) return false;
    const char *p = tok.c_str();
    char *end = nullptr;
    long v = std::strtol(p, &end, 10);
    if(end == p || *end != '\0' || v < 0 || v > 255) return false;
    out = (uint8_t)v;
    return true;
}

inline bool ParseVehicleLine(const std::string &line, bool fourColour, VehicleColours &out)
{
    out.modelName.clear();
    out.combinations.clear();
    out.isFourColour = fourColour;

    std::vector<std::string> tokens;
    size_t i = 0;
    while(i < line.size()) {
        while(i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == ','))
            i++;
        if(i >= line.size()) break;
        size_t start = i;
        while(i < line.size() && line[i] != ' ' && line[i] != '\t' && line[i] != ',')
            i++;
        tokens.push_back(line.substr(start, i - start));
    }
    if(tokens.empty()) return true;
    out.modelName = tokens[0];
    // Lines with a vehicle name and no colour indices carry no overrides; skip
    // them harmlessly rather than failing the whole table.
    if(tokens.size() == 1) return true;

    const size_t nNums = tokens.size() - 1;
    const size_t stride = fourColour ? 4 : 2;
    if(nNums < stride || (nNums % stride) != 0) return false;

    out.combinations.reserve(nNums / stride);
    for(size_t k = 1; k < tokens.size(); k += stride) {
        ColourCombo combo = {};
        if(!ParseByteToken(tokens[k + 0], combo.c1) ||
           !ParseByteToken(tokens[k + 1], combo.c2))
            return false;
        if(fourColour) {
            if(!ParseByteToken(tokens[k + 2], combo.c3) ||
               !ParseByteToken(tokens[k + 3], combo.c4))
                return false;
        } else {
            combo.c3 = combo.c1;
            combo.c4 = combo.c2;
        }
        out.combinations.push_back(combo);
    }
    return true;
}

} // namespace detail

inline bool Parse(const uint8_t *bytes, size_t length, Data &out)
{
    out.palette.clear();
    out.vehicles.clear();
    if(!bytes || length == 0 || length > MAX_CARCOLS_BYTES) return false;

    enum Section { SEC_NONE, SEC_COL, SEC_CAR, SEC_CAR4 };
    Section section = SEC_NONE;
    bool foundCol = false, endedCol = false;
    bool firstLine = true;
    std::unordered_map<std::string, size_t> vehicleIndex;

    for(size_t pos = 0; pos < length;) {
        size_t end = pos;
        while(end < length && bytes[end] != '\n') end++;
        if(end - pos > 8191 || std::memchr(bytes + pos, 0, end - pos)) {
            out.palette.clear();
            out.vehicles.clear();
            return false;
        }
        std::string line((const char *)bytes + pos, end - pos);
        pos = end + (end < length);

        if(firstLine) {
            firstLine = false;
            if(line.size() >= 3 &&
               (uint8_t)line[0] == 0xEF && (uint8_t)line[1] == 0xBB && (uint8_t)line[2] == 0xBF)
                line.erase(0, 3);
        }

        size_t comment = line.find('#');
        size_t semi = line.find(';');
        if(semi != std::string::npos && (comment == std::string::npos || semi < comment))
            comment = semi;
        size_t slash = line.find("//");
        if(slash != std::string::npos && (comment == std::string::npos || slash < comment))
            comment = slash;
        if(comment != std::string::npos) line.resize(comment);

        size_t first = line.find_first_not_of(" \t\r");
        if(first == std::string::npos) continue;
        line.erase(0, first);
        line.erase(line.find_last_not_of(" \t\r") + 1);

        const std::string lower = detail::LowerAscii(line);
        if(lower == "end") {
            if(section == SEC_COL) endedCol = true;
            section = SEC_NONE;
            continue;
        }
        if(section == SEC_NONE) {
            if(lower == "col") { section = SEC_COL; foundCol = true; continue; }
            if(lower == "car") { section = SEC_CAR; continue; }
            if(lower == "car4") { section = SEC_CAR4; continue; }
            continue;
        }

        if(section == SEC_COL) {
            if(out.palette.size() >= 256) {
                out.palette.clear();
                out.vehicles.clear();
                return false;
            }
            const char *p = line.c_str();
            RGB rgb = {};
            uint8_t *channels[3] = { &rgb.r, &rgb.g, &rgb.b };
            for(int i = 0; i < 3; i++) {
                char *next = nullptr;
                long value = std::strtol(p, &next, 10);
                if(next == p || value < 0 || value > 255) {
                    out.palette.clear();
                    out.vehicles.clear();
                    return false;
                }
                *channels[i] = (uint8_t)value;
                p = next;
                while(*p == ' ' || *p == '\t' || *p == '\r') p++;
                if(i < 2) {
                    if(*p != ',') {
                        out.palette.clear();
                        out.vehicles.clear();
                        return false;
                    }
                    p++;
                } else if(*p) {
                    out.palette.clear();
                    out.vehicles.clear();
                    return false;
                }
            }
            out.palette.push_back(rgb);
        } else {
            VehicleColours vc;
            if(!detail::ParseVehicleLine(line, section == SEC_CAR4, vc)) {
                out.palette.clear();
                out.vehicles.clear();
                return false;
            }
            if(!vc.combinations.empty()) {
                const std::string key = detail::LowerAscii(vc.modelName);
                std::unordered_map<std::string, size_t>::iterator it = vehicleIndex.find(key);
                if(it != vehicleIndex.end()) {
                    out.vehicles[it->second] = vc;
                } else {
                    vehicleIndex.insert(std::make_pair(key, out.vehicles.size()));
                    out.vehicles.push_back(vc);
                }
            }
        }
    }

    if(!foundCol || !endedCol || out.palette.empty()) {
        out.palette.clear();
        out.vehicles.clear();
        return false;
    }
    return true;
}

inline bool Parse(const uint8_t *bytes, size_t length, std::vector<RGB> &out)
{
    out.clear();
    Data data;
    if(!Parse(bytes, length, data)) return false;
    out.swap(data.palette);
    return true;
}

} // namespace commoncarcols
#endif
