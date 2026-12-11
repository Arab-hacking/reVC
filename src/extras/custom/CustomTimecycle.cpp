#include "common.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <cmath>

#include "CustomTimecycle.h"
#include "CustomTimecycleShadow.h"
#include "CustomModels.h"
#include "CustomZones.h"
#include "DebugLog.h"
#include "SavehDiag.h"
#include "Timecycle.h"
#include "Weather.h"
#ifdef RW_GL3
#include "GL3Atmosphere.h"
#endif

#ifdef CUSTOM_MODELS

#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Minimal JSON parser for timecyc.json and timecyclePreset*.json
// ---------------------------------------------------------------------------

struct JValue
{
	enum Type { NIL, BOOL, NUM, STR, ARR, OBJ };
	Type type;
	bool b;
	double num;
	std::string str;
	std::vector<JValue> arr;
	std::vector<std::string> keys;
	std::vector<JValue> vals;

	JValue() : type(NIL), b(false), num(0) {}

	const JValue *Find(const char *key) const {
		if(type != OBJ) return nil;
		for(size_t i = 0; i < keys.size(); i++)
			if(keys[i] == key)
				return &vals[i];
		return nil;
	}
	int NumInt(int def) const { return type == NUM ? (int)lround(num) : def; }
	float NumFloat(float def) const { return type == NUM ? (float)num : def; }
};

struct JParser
{
	const char *p, *end;
	std::string err;

	void SkipWs(void) {
		for(;;){
			while(p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' ||
			                  *p == '\xef' || *p == '\xbb' || *p == '\xbf'))
				p++;
			if(p+1 < end && p[0] == '/' && p[1] == '/'){
				while(p < end && *p != '\n')
					p++;
				continue;
			}
			break;
		}
	}

	bool Parse(JValue &out, int depth = 0) {
		if(depth > 64){ err = "nesting too deep"; return false; }
		SkipWs();
		if(p >= end){ err = "unexpected end"; return false; }
		char c = *p;
		if(c == '{') return ParseObj(out, depth);
		if(c == '[') return ParseArr(out, depth);
		if(c == '"') { out.type = JValue::STR; return ParseStr(out.str); }
		if(c == 't' && end-p >= 4 && strncmp(p, "true", 4) == 0){ p += 4; out.type = JValue::BOOL; out.b = true; return true; }
		if(c == 'f' && end-p >= 5 && strncmp(p, "false", 5) == 0){ p += 5; out.type = JValue::BOOL; out.b = false; return true; }
		if(c == 'n' && end-p >= 4 && strncmp(p, "null", 4) == 0){ p += 4; out.type = JValue::NIL; return true; }
		char *e;
		double v = strtod(p, &e);
		if(e == p){ err = "bad value"; return false; }
		out.type = JValue::NUM;
		out.num = v;
		p = e;
		return true;
	}
	bool ParseObj(JValue &out, int depth) {
		out.type = JValue::OBJ;
		p++;
		SkipWs();
		if(p < end && *p == '}'){ p++; return true; }
		for(;;){
			SkipWs();
			if(p >= end || *p != '"'){ err = "expected a key"; return false; }
			std::string key;
			if(!ParseStr(key)) return false;
			SkipWs();
			if(p >= end || *p != ':'){ err = "expected ':'"; return false; }
			p++;
			JValue v;
			if(!Parse(v, depth + 1)) return false;
			out.keys.push_back(key);
			out.vals.push_back(v);
			SkipWs();
			if(p < end && *p == '}'){ p++; return true; }
			if(p >= end || *p != ','){ err = "expected ',' or '}'"; return false; }
			p++;
		}
	}
	bool ParseArr(JValue &out, int depth) {
		out.type = JValue::ARR;
		p++;
		SkipWs();
		if(p < end && *p == ']'){ p++; return true; }
		for(;;){
			JValue v;
			if(!Parse(v, depth + 1)) return false;
			out.arr.push_back(v);
			SkipWs();
			if(p < end && *p == ']'){ p++; return true; }
			if(p >= end || *p != ','){ err = "expected ',' or ']'"; return false; }
			p++;
		}
	}
	bool ParseStr(std::string &out) {
		p++;
		out.clear();
		while(p < end && *p != '"'){
			if(*p == '\\' && p+1 < end){
				p++;
				switch(*p){
				case 'n': out += '\n'; break;
				case 't': out += '\t'; break;
				case 'r': out += '\r'; break;
				case 'b': case 'f': break;
				case 'u': {
					if(end-p >= 5){
						wchar_t w = (wchar_t)strtol(std::string(p+1, p+5).c_str(), nil, 16);
						if(w < 0x80) out += (char)w;
						else if(w < 0x800){ out += (char)(0xC0 | (w >> 6)); out += (char)(0x80 | (w & 0x3F)); }
						else { out += (char)(0xE0 | (w >> 12)); out += (char)(0x80 | ((w >> 6) & 0x3F)); out += (char)(0x80 | (w & 0x3F)); }
						p += 4;
					}
					break;
				}
				default: out += *p; break;
				}
				p++;
			}else
				out += *p++;
		}
		if(p >= end){ err = "unterminated string"; return false; }
		p++;
		return true;
	}
};

static bool
JsonParse(const std::vector<uint8> &data, JValue &out, std::string &err)
{
	size_t off = 0;
	if(data.size() >= 3 && data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF)
		off = 3;
	std::string text;
	if(data.size() > off)
		text.assign((const char*)data.data() + off, data.size() - off);
	JParser jp;
	jp.p = text.data();
	jp.end = text.data() + text.size();
	if(!jp.Parse(out)){
		err = jp.err;
		return false;
	}
	return true;
}

// ---------------------------------------------------------------------------
// Black Russia 22x8 timecycle table (periods 0, 5, 6, 7, 12, 19, 20, 22)
// ---------------------------------------------------------------------------

enum {
	BR_MAX_WEATHERS = 22,
	BR_NUM_PERIODS = 8,
	BR_EXTRACOLOURS_WEATHER = 6
};

static const int kPeriodStartHour[BR_NUM_PERIODS + 1] = { 0, 5, 6, 7, 12, 19, 20, 22, 24 };

struct CycleSlot
{
	enum {
		F_AMBIENT_R, F_AMBIENT_G, F_AMBIENT_B,
		F_AMBPHYS_R, F_AMBPHYS_G, F_AMBPHYS_B,
		F_DIR_R, F_DIR_G, F_DIR_B,
		F_SKYTOP_R, F_SKYTOP_G, F_SKYTOP_B,
		F_SKYBOT_R, F_SKYBOT_G, F_SKYBOT_B,
		F_SKYUND_R, F_SKYUND_G, F_SKYUND_B,
		F_SUNCORE_R, F_SUNCORE_G, F_SUNCORE_B,
		F_SUNCOR_R, F_SUNCOR_G, F_SUNCOR_B,
		F_SUNSIZE, F_SPRITESIZE, F_SPRITEBRGHT,
		F_SHAD, F_LIGHTSHAD, F_POLESHAD,
		F_FARCLIP, F_FOGSTART, F_LIGHTGND,
		F_CLOUD_R, F_CLOUD_G, F_CLOUD_B,
		F_FLUFFBOT_R, F_FLUFFBOT_G, F_FLUFFBOT_B,
		F_WATER_R, F_WATER_G, F_WATER_B, F_WATER_A,
		F_PFX1_A, F_PFX1_R, F_PFX1_G, F_PFX1_B,
		F_PFX2_A, F_PFX2_R, F_PFX2_G, F_PFX2_B,
		F_COUNT
	};
	bool has[F_COUNT];
	float v[F_COUNT];

	void Clear(void) { memset(has, 0, sizeof(has)); memset(v, 0, sizeof(v)); }

	void ReadRGB(const JValue *obj, const char *key, int f0) {
		const JValue *a = obj->Find(key);
		if(a == nil || a->type != JValue::ARR || a->arr.size() < 3)
			return;
		for(int c = 0; c < 3; c++)
			if(a->arr[c].type != JValue::NUM || !std::isfinite(a->arr[c].num))
				return;
		has[f0+0] = has[f0+1] = has[f0+2] = true;
		v[f0+0] = a->arr[0].NumFloat(0);
		v[f0+1] = a->arr[1].NumFloat(0);
		v[f0+2] = a->arr[2].NumFloat(0);
	}
	void ReadRGBA(const JValue *obj, const char *key, int f0) {
		const JValue *a = obj->Find(key);
		if(a == nil || a->type != JValue::ARR || a->arr.size() < 4)
			return;
		for(int i = 0; i < 4; i++)
			if(a->arr[i].type != JValue::NUM || !std::isfinite(a->arr[i].num))
				return;
		for(int i = 0; i < 4; i++){
			has[f0+i] = true;
			v[f0+i] = a->arr[i].NumFloat(0);
		}
	}
	void ReadNum(const JValue *obj, const char *key, int f) {
		const JValue *a = obj->Find(key);
		if(a == nil || a->type != JValue::NUM || !std::isfinite(a->num))
			return;
		has[f] = true;
		v[f] = (float)a->num;
	}
	void Read(const JValue *obj) {
		ReadRGB(obj, "AmbientRGB", F_AMBIENT_R);
		ReadRGB(obj, "AmbientPhysicalRGB", F_AMBPHYS_R);
		ReadRGB(obj, "DirectionalRGB", F_DIR_R);
		ReadRGB(obj, "SkyTopRGB", F_SKYTOP_R);
		ReadRGB(obj, "SkyBottomRGB", F_SKYBOT_R);
		ReadRGB(obj, "SkyUnderRGB", F_SKYUND_R);
		if(!has[F_SKYUND_R] && has[F_SKYBOT_R]){
			has[F_SKYUND_R] = has[F_SKYUND_G] = has[F_SKYUND_B] = true;
			v[F_SKYUND_R] = v[F_SKYBOT_R];
			v[F_SKYUND_G] = v[F_SKYBOT_G];
			v[F_SKYUND_B] = v[F_SKYBOT_B];
		}
		ReadRGB(obj, "SunCoreRGB", F_SUNCORE_R);
		ReadRGB(obj, "SunCoronaRGB", F_SUNCOR_R);
		ReadRGB(obj, "CloudRGB", F_CLOUD_R);
		ReadRGB(obj, "FluffyBottomRGB", F_FLUFFBOT_R);
		ReadRGBA(obj, "WaterRGBA", F_WATER_R);
		ReadRGBA(obj, "PostFX1ARGB", F_PFX1_A);
		ReadRGBA(obj, "PostFX2ARGB", F_PFX2_A);
		ReadNum(obj, "SunSize", F_SUNSIZE);
		ReadNum(obj, "SpriteSize", F_SPRITESIZE);
		ReadNum(obj, "SpriteBrght", F_SPRITEBRGHT);
		ReadNum(obj, "Shad", F_SHAD);
		ReadNum(obj, "LightShad", F_LIGHTSHAD);
		ReadNum(obj, "PoleShad", F_POLESHAD);
		ReadNum(obj, "FarClip", F_FARCLIP);
		ReadNum(obj, "FogStart", F_FOGSTART);
		ReadNum(obj, "LightGnd", F_LIGHTGND);
	}
};

struct SlotGrid
{
	bool present[BR_NUM_PERIODS];
	CycleSlot slots[BR_NUM_PERIODS];
};

static bool s_tcActive = false;
static SlotGrid s_grids[BR_MAX_WEATHERS];
static int s_numWeathers = 0;

static bool s_presetActive = false;
static uint8 s_presetWeather = 0;
static uint8 s_presetPeriod = 0;

static int s_curPostFX1[4] = { 255, 128, 128, 128 };
static int s_curPostFX2[4] = { 255, 128, 128, 128 };
static float s_colorInterp = 0.0f;
static float s_emissiveBlink = 1.0f;
static uint32 s_blinkLastMs = 0;
static bool s_blinkInit = false;
static float s_blinkPhase = 0.0f;
static const float kBlinkFreq = 0.25f;

static bool
ParseTimecycle(const std::vector<uint8> &data, SlotGrid grids[BR_MAX_WEATHERS], int &weathersOut)
{
	JValue root;
	std::string err;
	if(!JsonParse(data, root, err) || root.type != JValue::ARR){
		CUSTOM_LOG("timecycle: timecyc.json could not be parsed (%s)\n", err.c_str());
		return false;
	}

	for(int w = 0; w < BR_MAX_WEATHERS; w++)
		for(int sI = 0; sI < BR_NUM_PERIODS; sI++)
			grids[w].slots[sI].Clear();
	memset(grids, 0, sizeof(SlotGrid) * BR_MAX_WEATHERS);

	int weathers = root.arr.size() < BR_MAX_WEATHERS ? (int)root.arr.size() : BR_MAX_WEATHERS;
	int slotsRead = 0;

	for(int w = 0; w < weathers; w++){
		const JValue &jw = root.arr[w];
		if(jw.type != JValue::ARR)
			continue;
		int n = jw.arr.size() < BR_NUM_PERIODS ? (int)jw.arr.size() : BR_NUM_PERIODS;
		for(int sI = 0; sI < n; sI++){
			if(jw.arr[sI].type != JValue::OBJ)
				continue;
			grids[w].slots[sI].Read(&jw.arr[sI]);
			grids[w].present[sI] = true;
			slotsRead++;
		}
	}
	weathersOut = weathers;
	if(slotsRead == 0){
		CUSTOM_LOG("timecycle: timecyc.json holds no usable slots\n");
		return false;
	}
	return true;
}

static bool
SampleSlotHour(const SlotGrid &grid, int h, int f, float &val)
{
	int p0 = 0;
	while(p0 < BR_NUM_PERIODS - 1 && h >= kPeriodStartHour[p0 + 1])
		p0++;
	int p1 = (p0 + 1) % BR_NUM_PERIODS;
	float t = (float)(h - kPeriodStartHour[p0]) / (float)(kPeriodStartHour[p0 + 1] - kPeriodStartHour[p0]);
	bool has0 = grid.present[p0] && grid.slots[p0].has[f];
	bool has1 = grid.present[p1] && grid.slots[p1].has[f];
	if(!has0 && !has1)
		return false;
	float a = has0 ? grid.slots[p0].v[f] : grid.slots[p1].v[f];
	float b = has1 ? grid.slots[p1].v[f] : grid.slots[p0].v[f];
	val = a + (b - a) * t;
	return std::isfinite(val);
}

template<typename T>
static void
ExpandField(T arr[NUMHOURS][NUMWEATHERS], int w, const SlotGrid &grid, int f,
            float scale, float lo, float hi)
{
	for(int h = 0; h < NUMHOURS; h++){
		float val;
		if(!SampleSlotHour(grid, h, f, val))
			continue;
		val *= scale;
		if(val < lo) val = lo;
		if(val > hi) val = hi;
		arr[h][w] = (T)(int)lroundf(val);
	}
}

// Mirror the first 6 base weathers into VC's [24][NUMWEATHERS] tables so legacy callers
// see consistent entries (leaving column 6 = WEATHER_EXTRACOLOURS untouched).
struct NativeSkySnapshot {
	bool valid;
	int32 skyTopR[NUMHOURS][NUMWEATHERS];
	int32 skyTopG[NUMHOURS][NUMWEATHERS];
	int32 skyTopB[NUMHOURS][NUMWEATHERS];
	int32 skyBotR[NUMHOURS][NUMWEATHERS];
	int32 skyBotG[NUMHOURS][NUMWEATHERS];
	int32 skyBotB[NUMHOURS][NUMWEATHERS];
	int32 sunCoreR[NUMHOURS][NUMWEATHERS];
	int32 sunCoreG[NUMHOURS][NUMWEATHERS];
	int32 sunCoreB[NUMHOURS][NUMWEATHERS];
	int32 sunCoronaR[NUMHOURS][NUMWEATHERS];
	int32 sunCoronaG[NUMHOURS][NUMWEATHERS];
	int32 sunCoronaB[NUMHOURS][NUMWEATHERS];
	int32 cloudTopR[NUMHOURS][NUMWEATHERS];
	int32 cloudTopG[NUMHOURS][NUMWEATHERS];
	int32 cloudTopB[NUMHOURS][NUMWEATHERS];
	int32 lowCloudR[NUMHOURS][NUMWEATHERS];
	int32 lowCloudG[NUMHOURS][NUMWEATHERS];
	int32 lowCloudB[NUMHOURS][NUMWEATHERS];
	int32 cloudBotR[NUMHOURS][NUMWEATHERS];
	int32 cloudBotG[NUMHOURS][NUMWEATHERS];
	int32 cloudBotB[NUMHOURS][NUMWEATHERS];
};
static NativeSkySnapshot s_nativeSky = { false };

static void
CaptureNativeSkyOnce(void)
{
	if(s_nativeSky.valid)
		return;
	memcpy(s_nativeSky.skyTopR, CTimeCycle::m_nSkyTopRed, sizeof(CTimeCycle::m_nSkyTopRed));
	memcpy(s_nativeSky.skyTopG, CTimeCycle::m_nSkyTopGreen, sizeof(CTimeCycle::m_nSkyTopGreen));
	memcpy(s_nativeSky.skyTopB, CTimeCycle::m_nSkyTopBlue, sizeof(CTimeCycle::m_nSkyTopBlue));
	memcpy(s_nativeSky.skyBotR, CTimeCycle::m_nSkyBottomRed, sizeof(CTimeCycle::m_nSkyBottomRed));
	memcpy(s_nativeSky.skyBotG, CTimeCycle::m_nSkyBottomGreen, sizeof(CTimeCycle::m_nSkyBottomGreen));
	memcpy(s_nativeSky.skyBotB, CTimeCycle::m_nSkyBottomBlue, sizeof(CTimeCycle::m_nSkyBottomBlue));
	memcpy(s_nativeSky.sunCoreR, CTimeCycle::m_nSunCoreRed, sizeof(CTimeCycle::m_nSunCoreRed));
	memcpy(s_nativeSky.sunCoreG, CTimeCycle::m_nSunCoreGreen, sizeof(CTimeCycle::m_nSunCoreGreen));
	memcpy(s_nativeSky.sunCoreB, CTimeCycle::m_nSunCoreBlue, sizeof(CTimeCycle::m_nSunCoreBlue));
	memcpy(s_nativeSky.sunCoronaR, CTimeCycle::m_nSunCoronaRed, sizeof(CTimeCycle::m_nSunCoronaRed));
	memcpy(s_nativeSky.sunCoronaG, CTimeCycle::m_nSunCoronaGreen, sizeof(CTimeCycle::m_nSunCoronaGreen));
	memcpy(s_nativeSky.sunCoronaB, CTimeCycle::m_nSunCoronaBlue, sizeof(CTimeCycle::m_nSunCoronaBlue));
	memcpy(s_nativeSky.cloudTopR, CTimeCycle::m_nFluffyCloudsTopRed, sizeof(CTimeCycle::m_nFluffyCloudsTopRed));
	memcpy(s_nativeSky.cloudTopG, CTimeCycle::m_nFluffyCloudsTopGreen, sizeof(CTimeCycle::m_nFluffyCloudsTopGreen));
	memcpy(s_nativeSky.cloudTopB, CTimeCycle::m_nFluffyCloudsTopBlue, sizeof(CTimeCycle::m_nFluffyCloudsTopBlue));
	memcpy(s_nativeSky.lowCloudR, CTimeCycle::m_nLowCloudsRed, sizeof(CTimeCycle::m_nLowCloudsRed));
	memcpy(s_nativeSky.lowCloudG, CTimeCycle::m_nLowCloudsGreen, sizeof(CTimeCycle::m_nLowCloudsGreen));
	memcpy(s_nativeSky.lowCloudB, CTimeCycle::m_nLowCloudsBlue, sizeof(CTimeCycle::m_nLowCloudsBlue));
	memcpy(s_nativeSky.cloudBotR, CTimeCycle::m_nFluffyCloudsBottomRed, sizeof(CTimeCycle::m_nFluffyCloudsBottomRed));
	memcpy(s_nativeSky.cloudBotG, CTimeCycle::m_nFluffyCloudsBottomGreen, sizeof(CTimeCycle::m_nFluffyCloudsBottomGreen));
	memcpy(s_nativeSky.cloudBotB, CTimeCycle::m_nFluffyCloudsBottomBlue, sizeof(CTimeCycle::m_nFluffyCloudsBottomBlue));
	s_nativeSky.valid = true;
}

static void
RestoreNativeSky(void)
{
	if(!s_nativeSky.valid)
		return;
	memcpy(CTimeCycle::m_nSkyTopRed, s_nativeSky.skyTopR, sizeof(CTimeCycle::m_nSkyTopRed));
	memcpy(CTimeCycle::m_nSkyTopGreen, s_nativeSky.skyTopG, sizeof(CTimeCycle::m_nSkyTopGreen));
	memcpy(CTimeCycle::m_nSkyTopBlue, s_nativeSky.skyTopB, sizeof(CTimeCycle::m_nSkyTopBlue));
	memcpy(CTimeCycle::m_nSkyBottomRed, s_nativeSky.skyBotR, sizeof(CTimeCycle::m_nSkyBottomRed));
	memcpy(CTimeCycle::m_nSkyBottomGreen, s_nativeSky.skyBotG, sizeof(CTimeCycle::m_nSkyBottomGreen));
	memcpy(CTimeCycle::m_nSkyBottomBlue, s_nativeSky.skyBotB, sizeof(CTimeCycle::m_nSkyBottomBlue));
	memcpy(CTimeCycle::m_nSunCoreRed, s_nativeSky.sunCoreR, sizeof(CTimeCycle::m_nSunCoreRed));
	memcpy(CTimeCycle::m_nSunCoreGreen, s_nativeSky.sunCoreG, sizeof(CTimeCycle::m_nSunCoreGreen));
	memcpy(CTimeCycle::m_nSunCoreBlue, s_nativeSky.sunCoreB, sizeof(CTimeCycle::m_nSunCoreBlue));
	memcpy(CTimeCycle::m_nSunCoronaRed, s_nativeSky.sunCoronaR, sizeof(CTimeCycle::m_nSunCoronaRed));
	memcpy(CTimeCycle::m_nSunCoronaGreen, s_nativeSky.sunCoronaG, sizeof(CTimeCycle::m_nSunCoronaGreen));
	memcpy(CTimeCycle::m_nSunCoronaBlue, s_nativeSky.sunCoronaB, sizeof(CTimeCycle::m_nSunCoronaBlue));
	memcpy(CTimeCycle::m_nFluffyCloudsTopRed, s_nativeSky.cloudTopR, sizeof(CTimeCycle::m_nFluffyCloudsTopRed));
	memcpy(CTimeCycle::m_nFluffyCloudsTopGreen, s_nativeSky.cloudTopG, sizeof(CTimeCycle::m_nFluffyCloudsTopGreen));
	memcpy(CTimeCycle::m_nFluffyCloudsTopBlue, s_nativeSky.cloudTopB, sizeof(CTimeCycle::m_nFluffyCloudsTopBlue));
	memcpy(CTimeCycle::m_nLowCloudsRed, s_nativeSky.lowCloudR, sizeof(CTimeCycle::m_nLowCloudsRed));
	memcpy(CTimeCycle::m_nLowCloudsGreen, s_nativeSky.lowCloudG, sizeof(CTimeCycle::m_nLowCloudsGreen));
	memcpy(CTimeCycle::m_nLowCloudsBlue, s_nativeSky.lowCloudB, sizeof(CTimeCycle::m_nLowCloudsBlue));
	memcpy(CTimeCycle::m_nFluffyCloudsBottomRed, s_nativeSky.cloudBotR, sizeof(CTimeCycle::m_nFluffyCloudsBottomRed));
	memcpy(CTimeCycle::m_nFluffyCloudsBottomGreen, s_nativeSky.cloudBotG, sizeof(CTimeCycle::m_nFluffyCloudsBottomGreen));
	memcpy(CTimeCycle::m_nFluffyCloudsBottomBlue, s_nativeSky.cloudBotB, sizeof(CTimeCycle::m_nFluffyCloudsBottomBlue));
}

static void
ExpandSkyGrids(const SlotGrid grids[BR_MAX_WEATHERS], int weathers)
{
	int expandCount = weathers < WEATHER_EXTRACOLOURS ? weathers : (int)WEATHER_EXTRACOLOURS;
	for(int w = 0; w < expandCount; w++){
		const SlotGrid &g = grids[w];
		if(!g.present[0])
			continue;
		const bool *has = g.slots[0].has;
		if(has[CycleSlot::F_SKYTOP_R]){
			ExpandField(CTimeCycle::m_nSkyTopRed, w, g, CycleSlot::F_SKYTOP_R, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nSkyTopGreen, w, g, CycleSlot::F_SKYTOP_G, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nSkyTopBlue, w, g, CycleSlot::F_SKYTOP_B, 1.0f, 0, 255);
		}
		if(has[CycleSlot::F_SKYBOT_R]){
			ExpandField(CTimeCycle::m_nSkyBottomRed, w, g, CycleSlot::F_SKYBOT_R, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nSkyBottomGreen, w, g, CycleSlot::F_SKYBOT_G, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nSkyBottomBlue, w, g, CycleSlot::F_SKYBOT_B, 1.0f, 0, 255);
		}
		if(has[CycleSlot::F_SUNCORE_R]){
			ExpandField(CTimeCycle::m_nSunCoreRed, w, g, CycleSlot::F_SUNCORE_R, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nSunCoreGreen, w, g, CycleSlot::F_SUNCORE_G, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nSunCoreBlue, w, g, CycleSlot::F_SUNCORE_B, 1.0f, 0, 255);
		}
		if(has[CycleSlot::F_SUNCOR_R]){
			ExpandField(CTimeCycle::m_nSunCoronaRed, w, g, CycleSlot::F_SUNCOR_R, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nSunCoronaGreen, w, g, CycleSlot::F_SUNCOR_G, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nSunCoronaBlue, w, g, CycleSlot::F_SUNCOR_B, 1.0f, 0, 255);
		}
		if(has[CycleSlot::F_CLOUD_R]){
			ExpandField(CTimeCycle::m_nFluffyCloudsTopRed, w, g, CycleSlot::F_CLOUD_R, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nFluffyCloudsTopGreen, w, g, CycleSlot::F_CLOUD_G, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nFluffyCloudsTopBlue, w, g, CycleSlot::F_CLOUD_B, 1.0f, 0, 255);
		}
		if(has[CycleSlot::F_FLUFFBOT_R]){
			ExpandField(CTimeCycle::m_nLowCloudsRed, w, g, CycleSlot::F_FLUFFBOT_R, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nLowCloudsGreen, w, g, CycleSlot::F_FLUFFBOT_G, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nLowCloudsBlue, w, g, CycleSlot::F_FLUFFBOT_B, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nFluffyCloudsBottomRed, w, g, CycleSlot::F_FLUFFBOT_R, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nFluffyCloudsBottomGreen, w, g, CycleSlot::F_FLUFFBOT_G, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nFluffyCloudsBottomBlue, w, g, CycleSlot::F_FLUFFBOT_B, 1.0f, 0, 255);
		}
	}
}

static void
ExpandGrids(const SlotGrid grids[BR_MAX_WEATHERS], int weathers, bool atmosphere)
{
	CaptureNativeSkyOnce();
	int expandCount = weathers < WEATHER_EXTRACOLOURS ? weathers : (int)WEATHER_EXTRACOLOURS;
	for(int w = 0; w < expandCount; w++){
		const SlotGrid &g = grids[w];
		if(!g.present[0])
			continue;
		const bool *has = g.slots[0].has;

		if(has[CycleSlot::F_AMBIENT_R]){
			ExpandField(CTimeCycle::m_nAmbientRed, w, g, CycleSlot::F_AMBIENT_R, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nAmbientGreen, w, g, CycleSlot::F_AMBIENT_G, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nAmbientBlue, w, g, CycleSlot::F_AMBIENT_B, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nAmbientRed_Bl, w, g, CycleSlot::F_AMBIENT_R, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nAmbientGreen_Bl, w, g, CycleSlot::F_AMBIENT_G, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nAmbientBlue_Bl, w, g, CycleSlot::F_AMBIENT_B, 1.0f, 0, 255);
		}
		if(has[CycleSlot::F_AMBPHYS_R]){
			ExpandField(CTimeCycle::m_nAmbientRed_Obj, w, g, CycleSlot::F_AMBPHYS_R, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nAmbientGreen_Obj, w, g, CycleSlot::F_AMBPHYS_G, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nAmbientBlue_Obj, w, g, CycleSlot::F_AMBPHYS_B, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nAmbientRed_Obj_Bl, w, g, CycleSlot::F_AMBPHYS_R, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nAmbientGreen_Obj_Bl, w, g, CycleSlot::F_AMBPHYS_G, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nAmbientBlue_Obj_Bl, w, g, CycleSlot::F_AMBPHYS_B, 1.0f, 0, 255);
		}
		if(has[CycleSlot::F_DIR_R]){
			ExpandField(CTimeCycle::m_nDirectionalRed, w, g, CycleSlot::F_DIR_R, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nDirectionalGreen, w, g, CycleSlot::F_DIR_G, 1.0f, 0, 255);
			ExpandField(CTimeCycle::m_nDirectionalBlue, w, g, CycleSlot::F_DIR_B, 1.0f, 0, 255);
		}

		auto expandShadowField = [&](uint8 table[NUMHOURS][NUMWEATHERS], int fieldIdx, bool enforceDayFloor){
			bool hasArr[8];
			float valArr[8];
			for(int sI = 0; sI < 8; sI++){
				hasArr[sI] = g.slots[sI].has[fieldIdx];
				valArr[sI] = g.slots[sI].v[fieldIdx];
			}
			float scale = 1.0f;
			if(CustomTimecycleShadow::DetermineShadowFieldScale(g.present, hasArr, valArr, scale))
				ExpandField(table, w, g, fieldIdx, scale, 0, 255);
			if(enforceDayFloor){
				for(int h = 0; h < NUMHOURS; h++){
					float dirPeak = Max(Max((float)CTimeCycle::m_nDirectionalRed[h][w],
					                        (float)CTimeCycle::m_nDirectionalGreen[h][w]),
					                        (float)CTimeCycle::m_nDirectionalBlue[h][w]);
					table[h][w] = (uint8)CustomTimecycleShadow::EnsureDaytimeShadowFloor(
						table[h][w], h, w, dirPeak);
				}
			}
		};
		expandShadowField(CTimeCycle::m_nShadowStrength, CycleSlot::F_SHAD, true);
		expandShadowField(CTimeCycle::m_nLightShadowStrength, CycleSlot::F_LIGHTSHAD, false);
		expandShadowField(CTimeCycle::m_nPoleShadowStrength, CycleSlot::F_POLESHAD, false);

		if(has[CycleSlot::F_FARCLIP])
			ExpandField(CTimeCycle::m_fFarClip, w, g, CycleSlot::F_FARCLIP, 1.0f, 150.0f, 2200.0f);
		if(has[CycleSlot::F_FOGSTART])
			ExpandField(CTimeCycle::m_fFogStart, w, g, CycleSlot::F_FOGSTART, 1.0f, -200.0f, 2100.0f);
		if(has[CycleSlot::F_SUNSIZE])
			ExpandField(CTimeCycle::m_fSunSize, w, g, CycleSlot::F_SUNSIZE, 10.0f, 1.0f, 127.0f);
		if(has[CycleSlot::F_SPRITESIZE])
			ExpandField(CTimeCycle::m_fSpriteSize, w, g, CycleSlot::F_SPRITESIZE, 10.0f, 1.0f, 127.0f);
		if(has[CycleSlot::F_SPRITEBRGHT])
			ExpandField(CTimeCycle::m_fSpriteBrightness, w, g, CycleSlot::F_SPRITEBRGHT, 10.0f, 1.0f, 127.0f);
		if(has[CycleSlot::F_WATER_R]){
			ExpandField(CTimeCycle::m_fWaterRed, w, g, CycleSlot::F_WATER_R, 1.0f, 0.0f, 255.0f);
			ExpandField(CTimeCycle::m_fWaterGreen, w, g, CycleSlot::F_WATER_G, 1.0f, 0.0f, 255.0f);
			ExpandField(CTimeCycle::m_fWaterBlue, w, g, CycleSlot::F_WATER_B, 1.0f, 0.0f, 255.0f);
			ExpandField(CTimeCycle::m_fWaterAlpha, w, g, CycleSlot::F_WATER_A, 1.0f, 0.0f, 255.0f);
		}
		if(has[CycleSlot::F_LIGHTGND])
			ExpandField(CTimeCycle::m_fLightsOnGroundBrightness, w, g, CycleSlot::F_LIGHTGND, 10.0f, 0, 255);
	}
	if(atmosphere)
		ExpandSkyGrids(grids, weathers);
}

// ---------------------------------------------------------------------------
// Colorcycle (data/colorcycle.dat): 22 weathers x 8 periods, 12 floats/line
// ---------------------------------------------------------------------------

namespace {
struct ColorcycleTable {
	bool loaded;
	int numWeathers;
	float rows[BR_NUM_PERIODS][BR_MAX_WEATHERS][12]; // [period][weather][12]
};
static ColorcycleTable s_colorcycle = { false, 0, {} };

static void
FixColorcycleRow(float r[4])
{
	// Colorcycle_Init (0x16b23c0): overbright rows get pulled down slightly,
	// then every component is divided by 1.5.
	float s = r[0] + r[1] + r[2];
	if(s > 1.7f)
		r[3] += (s - 1.7f) * -0.13f;
	r[0] /= 1.5f; r[1] /= 1.5f; r[2] /= 1.5f; r[3] /= 1.5f;
}

static void
LoadColorcycleDat(void)
{
	s_colorcycle.loaded = false;
	s_colorcycle.numWeathers = 0;
	for(int p = 0; p < BR_NUM_PERIODS; p++){
		for(int w = 0; w < BR_MAX_WEATHERS; w++){
			static const float id12[12] = { 1,0,0,0, 0,1,0,0, 0,0,1,0 };
			memcpy(s_colorcycle.rows[p][w], id12, sizeof(id12));
		}
	}

	std::vector<uint8> raw;
	if(!CCustomModels::ReadDataFile("data/colorcycle.dat", raw) || raw.empty())
		return;

	std::string text((const char*)raw.data(), raw.size());
	std::vector<float> vals;
	vals.reserve(23 * 8 * 12);
	const char *p = text.c_str();
	while(*p){
		while(*p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n'))
			p++;
		if(!*p) break;
		if(*p == '#' || (*p == '/' && p[1] == '/')){
			while(*p && *p != '\n') p++;
			continue;
		}
		char *endp = nil;
		float v = std::strtof(p, &endp);
		if(endp == p){
			while(*p && *p != '\n') p++;
			continue;
		}
		if(std::isfinite(v))
			vals.push_back(v);
		p = endp;
	}

	int totalSlots = (int)(vals.size() / 12);
	int weathers = totalSlots / BR_NUM_PERIODS;
	if(weathers <= 0)
		return;
	if(weathers > BR_MAX_WEATHERS)
		weathers = BR_MAX_WEATHERS;

	for(int w = 0; w < weathers; w++){
		for(int s = 0; s < BR_NUM_PERIODS; s++){
			const float *src = &vals[(w * BR_NUM_PERIODS + s) * 12];
			float *dst = s_colorcycle.rows[s][w];
			memcpy(dst, src, sizeof(float) * 12);
			FixColorcycleRow(&dst[0]);
			FixColorcycleRow(&dst[4]);
			FixColorcycleRow(&dst[8]);
		}
	}
	s_colorcycle.numWeathers = weathers;
	s_colorcycle.loaded = true;
	CUSTOM_LOG("data/colorcycle.dat: %d weather(s) x 8 periods loaded\n", weathers);
}
} // namespace

// ---------------------------------------------------------------------------
// CustomBuilding day/night interpolation & emissive triangular blink
// ---------------------------------------------------------------------------

static float
EvalNightFactor(int hour, int minute)
{
	float t = (float)minute + (float)hour * 60.0f;
	if(t < 360.0f) return 1.0f;                          // 00:00..06:00 night
	if(t < 420.0f) return (420.0f - t) / 60.0f;          // 06:00..07:00 dawn 1 -> 0
	if(t < 1200.0f) return 0.0f;                         // 07:00..20:00 day
	if(t < 1260.0f) return (t - 1200.0f) / 60.0f;        // 20:00..21:00 dusk 0 -> 1
	return 1.0f;                                         // 21:00..24:00 night
}

static float
EvalEmissiveBlink(float freq, uint32 nowMs)
{
	if(freq < 0.0f) return 0.0f;
	if(freq == 0.0f) return 1.0f;
	if(!s_blinkInit){
		s_blinkLastMs = nowMs;
		s_blinkInit = true;
	}
	uint32 d = nowMs - s_blinkLastMs;
	s_blinkLastMs = nowMs;
	float period = 1.0f / freq;
	float p = s_blinkPhase + (float)d / 1000.0f;
	if(p > period) p = 0.0f;
	s_blinkPhase = p;
	float halfP = period * 0.5f;
	float tri = (p <= halfP) ? p : (period - p);
	return tri / halfP;
}

void
CCustomTimecycle::Apply(void)
{
	s_tcActive = false;
	s_numWeathers = 0;
	s_presetActive = false;

	std::vector<uint8> data;
	bool fromCommon = false;
	if(CCustomModels::ReadDataFile("data/timecyc.json", data, &fromCommon)){
		if(ParseTimecycle(data, s_grids, s_numWeathers)){
			s_tcActive = true;
			bool atmosphere = false;
#ifdef RW_GL3
			atmosphere = GL3Atmosphere::Enabled;
#endif
			ExpandGrids(s_grids, s_numWeathers, atmosphere);
			CUSTOM_LOG("%s: %d weather(s) x 8 periods loaded (22-weather BR mode active)\n",
				fromCommon ? "common.bpc:data/timecyc.json" : "game root:data/timecyc.json",
				s_numWeathers);
		}
	}
	LoadColorcycleDat();
}

void
CCustomTimecycle::ReapplyAtmosphere(bool atmosphere)
{
	if(!s_tcActive)
		return;
	RestoreNativeSky();
	if(atmosphere)
		ExpandSkyGrids(s_grids, s_numWeathers);
}

bool CCustomTimecycle::IsActive(void) { return s_tcActive; }
bool CCustomTimecycle::HasColorcycle(void) { return s_colorcycle.loaded; }
bool CCustomTimecycle::IsPresetActive(void) { return s_presetActive; }
uint8 CCustomTimecycle::GetPresetWeather(void) { return s_presetWeather; }
uint8 CCustomTimecycle::GetPresetPeriod(void) { return s_presetPeriod; }
int CCustomTimecycle::GetPeriodStartHour(int period)
{
	if(period < 0) period = 0;
	if(period >= BR_NUM_PERIODS) period = BR_NUM_PERIODS - 1;
	return kPeriodStartHour[period];
}

bool
CCustomTimecycle::LoadPreset(int presetId)
{
	if(!s_tcActive)
		return false;
	char relPath[128];
	snprintf(relPath, sizeof(relPath), "data/timecyclePresets/timecyclePreset%d.json", presetId);
	std::vector<uint8> data;
	if(!CCustomModels::ReadDataFile(relPath, data)){
		s_presetActive = false;
		return false;
	}
	JValue obj;
	std::string err;
	if(!JsonParse(data, obj, err) || obj.type != JValue::OBJ){
		s_presetActive = false;
		return false;
	}
	int period = obj.Find("TimePeriod") ? obj.Find("TimePeriod")->NumInt(-1) : -1;
	int weather = obj.Find("Weather") ? obj.Find("Weather")->NumInt(-1) : -1;
	if(period < 0 || period >= BR_NUM_PERIODS || weather < 0 || weather >= s_numWeathers){
		s_presetActive = false;
		return false;
	}
	s_grids[weather].slots[period].Clear();
	s_grids[weather].slots[period].Read(&obj);
	s_grids[weather].present[period] = true;
	s_presetPeriod = (uint8)period;
	s_presetWeather = (uint8)weather;
	s_presetActive = true;
	return true;
}

void
CCustomTimecycle::ClearPreset(void)
{
	s_presetActive = false;
}

static float
SampleField22(int w0, int w1, int p0, int p1, float f, float wi,
              bool applyExtra, int extraPeriod, float extraInter, int field, float defVal)
{
	auto getVal = [&](int w, int p) -> float {
		if(w < 0 || w >= s_numWeathers || p < 0 || p >= BR_NUM_PERIODS)
			return defVal;
		const SlotGrid &g = s_grids[w];
		if(g.present[p] && g.slots[p].has[field])
			return g.slots[p].v[field];
		return defVal;
	};
	float o = getVal(w0, p0) + (getVal(w0, p1) - getVal(w0, p0)) * f;
	float n = getVal(w1, p0) + (getVal(w1, p1) - getVal(w1, p0)) * f;
	float v = o * (1.0f - wi) + n * wi;
	if(applyExtra && extraInter > 0.0f && s_numWeathers > BR_EXTRACOLOURS_WEATHER){
		float e = getVal(BR_EXTRACOLOURS_WEATHER, extraPeriod);
		v = v * (1.0f - extraInter) + e * extraInter;
	}
	return v;
}

void
CCustomTimecycle::UpdateFrame(int hour, int minute, int second,
                              int oldWeather, int newWeather, float weatherInterp,
                              uint32 nowMs, int extraColour, float extraInter)
{
	s_colorInterp = EvalNightFactor(hour, minute);
	s_emissiveBlink = EvalEmissiveBlink(kBlinkFreq, nowMs);
#ifdef LIBRW
	rw::setColorInterp(s_colorInterp);
	rw::setEmissiveBlink(s_emissiveBlink);
#endif

	if(!s_tcActive || s_numWeathers <= 0)
		return;

	float tod = (float)hour + (float)minute / 60.0f + (float)second / 3600.0f;
	if(tod < 0.0f) tod = 0.0f;
	if(tod > 23.999f) tod = 23.999f;

	int p0 = 0;
	while(p0 < BR_NUM_PERIODS - 1 && tod >= (float)kPeriodStartHour[p0 + 1])
		p0++;
	int p1 = (p0 + 1) % BR_NUM_PERIODS;
	float f = (tod - (float)kPeriodStartHour[p0]) / (float)(kPeriodStartHour[p0 + 1] - kPeriodStartHour[p0]);
	if(f < 0.0f) f = 0.0f;
	if(f > 1.0f) f = 1.0f;

	int w0 = oldWeather;
	if(w0 < 0) w0 = 0;
	if(w0 >= s_numWeathers) w0 = s_numWeathers - 1;
	int w1 = newWeather;
	if(w1 < 0) w1 = 0;
	if(w1 >= s_numWeathers) w1 = s_numWeathers - 1;
	float wi = weatherInterp < 0.0f ? 0.0f : (weatherInterp > 1.0f ? 1.0f : weatherInterp);

	int ep = 0;
	if(extraColour >= 0 && extraColour < BR_NUM_PERIODS){
		ep = extraColour;
	}else if(extraColour >= BR_NUM_PERIODS){
		int eh = extraColour % 24;
		while(ep < BR_NUM_PERIODS - 1 && eh >= kPeriodStartHour[ep + 1])
			ep++;
	}

	auto F = [&](int field, bool useExtra, float defVal) -> float {
		return SampleField22(w0, w1, p0, p1, f, wi, useExtra, ep, extraInter, field, defVal);
	};

	// BR ambient brightening (asm 0x1709550..0x17096d8):
	// m = max(r,g,b); c += 2.6*m; if(m < 0.15599) c *= 0.15599/m
	float ambR = F(CycleSlot::F_AMBIENT_R, true, 64.0f) / 255.0f;
	float ambG = F(CycleSlot::F_AMBIENT_G, true, 64.0f) / 255.0f;
	float ambB = F(CycleSlot::F_AMBIENT_B, true, 64.0f) / 255.0f;
	float m = Max(ambR, Max(ambG, ambB));
	ambR += 2.6f * m;
	ambG += 2.6f * m;
	ambB += 2.6f * m;
	if(m > 1.0e-6f && m < 0.15599f){
		float k = 0.15599f / m;
		ambR *= k;
		ambG *= k;
		ambB *= k;
	}else if(m <= 1.0e-6f){
		ambR = ambG = ambB = 0.5616f;
	}

	CTimeCycle::m_fCurrentAmbientRed = ambR;
	CTimeCycle::m_fCurrentAmbientGreen = ambG;
	CTimeCycle::m_fCurrentAmbientBlue = ambB;
	CTimeCycle::m_fCurrentAmbientRed_Bl = ambR;
	CTimeCycle::m_fCurrentAmbientGreen_Bl = ambG;
	CTimeCycle::m_fCurrentAmbientBlue_Bl = ambB;

	float objR = F(CycleSlot::F_AMBPHYS_R, true, 128.0f) / 255.0f;
	float objG = F(CycleSlot::F_AMBPHYS_G, true, 128.0f) / 255.0f;
	float objB = F(CycleSlot::F_AMBPHYS_B, true, 128.0f) / 255.0f;
	CTimeCycle::m_fCurrentAmbientRed_Obj = objR;
	CTimeCycle::m_fCurrentAmbientGreen_Obj = objG;
	CTimeCycle::m_fCurrentAmbientBlue_Obj = objB;
	CTimeCycle::m_fCurrentAmbientRed_Obj_Bl = objR;
	CTimeCycle::m_fCurrentAmbientGreen_Obj_Bl = objG;
	CTimeCycle::m_fCurrentAmbientBlue_Obj_Bl = objB;

	CTimeCycle::m_fCurrentDirectionalRed = F(CycleSlot::F_DIR_R, true, 255.0f) / 255.0f;
	CTimeCycle::m_fCurrentDirectionalGreen = F(CycleSlot::F_DIR_G, true, 255.0f) / 255.0f;
	CTimeCycle::m_fCurrentDirectionalBlue = F(CycleSlot::F_DIR_B, true, 255.0f) / 255.0f;

	CTimeCycle::m_nCurrentSkyTopRed = (int32)F(CycleSlot::F_SKYTOP_R, true, 80.0f);
	CTimeCycle::m_nCurrentSkyTopGreen = (int32)F(CycleSlot::F_SKYTOP_G, true, 130.0f);
	CTimeCycle::m_nCurrentSkyTopBlue = (int32)F(CycleSlot::F_SKYTOP_B, true, 210.0f);

	CTimeCycle::m_nCurrentSkyBottomRed = (int32)F(CycleSlot::F_SKYBOT_R, true, 120.0f);
	CTimeCycle::m_nCurrentSkyBottomGreen = (int32)F(CycleSlot::F_SKYBOT_G, true, 160.0f);
	CTimeCycle::m_nCurrentSkyBottomBlue = (int32)F(CycleSlot::F_SKYBOT_B, true, 220.0f);

	CTimeCycle::m_nCurrentSkyUnderRed = (int32)F(CycleSlot::F_SKYUND_R, true, (float)CTimeCycle::m_nCurrentSkyBottomRed);
	CTimeCycle::m_nCurrentSkyUnderGreen = (int32)F(CycleSlot::F_SKYUND_G, true, (float)CTimeCycle::m_nCurrentSkyBottomGreen);
	CTimeCycle::m_nCurrentSkyUnderBlue = (int32)F(CycleSlot::F_SKYUND_B, true, (float)CTimeCycle::m_nCurrentSkyBottomBlue);

	// BR parity: fog colour == SkyBottomRGB
	CTimeCycle::m_nCurrentFogColourRed = CTimeCycle::m_nCurrentSkyBottomRed;
	CTimeCycle::m_nCurrentFogColourGreen = CTimeCycle::m_nCurrentSkyBottomGreen;
	CTimeCycle::m_nCurrentFogColourBlue = CTimeCycle::m_nCurrentSkyBottomBlue;

	CTimeCycle::m_nCurrentSunCoreRed = (int32)F(CycleSlot::F_SUNCORE_R, true, 255.0f);
	CTimeCycle::m_nCurrentSunCoreGreen = (int32)F(CycleSlot::F_SUNCORE_G, true, 240.0f);
	CTimeCycle::m_nCurrentSunCoreBlue = (int32)F(CycleSlot::F_SUNCORE_B, true, 200.0f);

	CTimeCycle::m_nCurrentSunCoronaRed = (int32)F(CycleSlot::F_SUNCOR_R, true, 255.0f);
	CTimeCycle::m_nCurrentSunCoronaGreen = (int32)F(CycleSlot::F_SUNCOR_G, true, 220.0f);
	CTimeCycle::m_nCurrentSunCoronaBlue = (int32)F(CycleSlot::F_SUNCOR_B, true, 180.0f);

	CTimeCycle::m_fCurrentSunSize = F(CycleSlot::F_SUNSIZE, true, 2.0f);
	CTimeCycle::m_fCurrentSpriteSize = F(CycleSlot::F_SPRITESIZE, true, 1.0f);
	CTimeCycle::m_fCurrentSpriteBrightness = F(CycleSlot::F_SPRITEBRGHT, true, 1.0f);

	float shadVal = F(CycleSlot::F_SHAD, true, 160.0f);
	float dirPeak = Max(CTimeCycle::m_fCurrentDirectionalRed,
	                    Max(CTimeCycle::m_fCurrentDirectionalGreen, CTimeCycle::m_fCurrentDirectionalBlue)) * 255.0f;
	if(shadVal <= 1.0f && s_grids[w0].slots[p0].has[CycleSlot::F_SHAD]){
		bool hasArr[8]; float valArr[8];
		for(int sI = 0; sI < 8; sI++){
			hasArr[sI] = s_grids[w0].slots[sI].has[CycleSlot::F_SHAD];
			valArr[sI] = s_grids[w0].slots[sI].v[CycleSlot::F_SHAD];
		}
		float scale = 1.0f;
		if(CustomTimecycleShadow::DetermineShadowFieldScale(s_grids[w0].present, hasArr, valArr, scale))
			shadVal *= scale;
		else
			shadVal = 160.0f;
	}
	CTimeCycle::m_nCurrentShadowStrength = CustomTimecycleShadow::EnsureDaytimeShadowFloor(
		(int)shadVal, hour, w0, dirPeak);
	CTimeCycle::m_nCurrentLightShadowStrength = (int32)F(CycleSlot::F_LIGHTSHAD, true, 128.0f);
	CTimeCycle::m_nCurrentPoleShadowStrength = (int32)F(CycleSlot::F_POLESHAD, true, 128.0f);

	CTimeCycle::m_fCurrentFarClip = F(CycleSlot::F_FARCLIP, true, 700.0f);
	CTimeCycle::m_fCurrentFogStart = F(CycleSlot::F_FOGSTART, true, 64.0f);
	if(CTimeCycle::m_FogReduction != 0)
		CTimeCycle::m_fCurrentFarClip = Max(CTimeCycle::m_fCurrentFarClip, CTimeCycle::m_FogReduction / 64.0f * 650.0f);

	CTimeCycle::m_fCurrentLightsOnGroundBrightness = F(CycleSlot::F_LIGHTGND, true, 1.0f);

	CTimeCycle::m_nCurrentLowCloudsRed = (int32)F(CycleSlot::F_FLUFFBOT_R, true, 200.0f);
	CTimeCycle::m_nCurrentLowCloudsGreen = (int32)F(CycleSlot::F_FLUFFBOT_G, true, 200.0f);
	CTimeCycle::m_nCurrentLowCloudsBlue = (int32)F(CycleSlot::F_FLUFFBOT_B, true, 210.0f);

	CTimeCycle::m_nCurrentFluffyCloudsTopRed = (int32)F(CycleSlot::F_CLOUD_R, true, 240.0f);
	CTimeCycle::m_nCurrentFluffyCloudsTopGreen = (int32)F(CycleSlot::F_CLOUD_G, true, 240.0f);
	CTimeCycle::m_nCurrentFluffyCloudsTopBlue = (int32)F(CycleSlot::F_CLOUD_B, true, 245.0f);

	CTimeCycle::m_nCurrentFluffyCloudsBottomRed = CTimeCycle::m_nCurrentLowCloudsRed;
	CTimeCycle::m_nCurrentFluffyCloudsBottomGreen = CTimeCycle::m_nCurrentLowCloudsGreen;
	CTimeCycle::m_nCurrentFluffyCloudsBottomBlue = CTimeCycle::m_nCurrentLowCloudsBlue;

	CTimeCycle::m_fCurrentBlurRed = 200.0f;
	CTimeCycle::m_fCurrentBlurGreen = 200.0f;
	CTimeCycle::m_fCurrentBlurBlue = 200.0f;

	CTimeCycle::m_fCurrentWaterRed = F(CycleSlot::F_WATER_R, true, 64.0f);
	CTimeCycle::m_fCurrentWaterGreen = F(CycleSlot::F_WATER_G, true, 128.0f);
	CTimeCycle::m_fCurrentWaterBlue = F(CycleSlot::F_WATER_B, true, 160.0f);
	CTimeCycle::m_fCurrentWaterAlpha = F(CycleSlot::F_WATER_A, true, 200.0f);

	// PostFX1/2 do NOT participate in extra colours (verified against BR Update)
	s_curPostFX1[0] = (int)F(CycleSlot::F_PFX1_A, false, 255.0f);
	s_curPostFX1[1] = (int)F(CycleSlot::F_PFX1_R, false, 128.0f);
	s_curPostFX1[2] = (int)F(CycleSlot::F_PFX1_G, false, 128.0f);
	s_curPostFX1[3] = (int)F(CycleSlot::F_PFX1_B, false, 128.0f);

	s_curPostFX2[0] = (int)F(CycleSlot::F_PFX2_A, false, 255.0f);
	s_curPostFX2[1] = (int)F(CycleSlot::F_PFX2_R, false, 128.0f);
	s_curPostFX2[2] = (int)F(CycleSlot::F_PFX2_G, false, 128.0f);
	s_curPostFX2[3] = (int)F(CycleSlot::F_PFX2_B, false, 128.0f);
}

float CCustomTimecycle::GetColorInterp(void) { return s_colorInterp; }
float CCustomTimecycle::GetEmissiveBlink(void) { return s_emissiveBlink; }

void
CCustomTimecycle::GetPostFXColors(int outPfx1[4], int outPfx2[4])
{
	for(int i = 0; i < 4; i++){
		outPfx1[i] = s_curPostFX1[i];
		outPfx2[i] = s_curPostFX2[i];
	}
}

void
CCustomTimecycle::ComputeColorcycleMatrix(int oldWeather, int newWeather, float weatherInterp, float outRows12[12])
{
	static const float id12[12] = { 1,0,0,0, 0,1,0,0, 0,0,1,0 };
	if(!s_colorcycle.loaded || s_colorcycle.numWeathers <= 0){
		memcpy(outRows12, id12, sizeof(id12));
		return;
	}
	int w0 = oldWeather < 0 ? 0 : (oldWeather >= s_colorcycle.numWeathers ? s_colorcycle.numWeathers - 1 : oldWeather);
	int w1 = newWeather < 0 ? 0 : (newWeather >= s_colorcycle.numWeathers ? s_colorcycle.numWeathers - 1 : newWeather);
	float wi = weatherInterp < 0.0f ? 0.0f : (weatherInterp > 1.0f ? 1.0f : weatherInterp);

	// Colorcycle_GetMatrix (0x16b2cbc): time weights collapsed to 0.96*period3 + 0.04*period4
	for(int k = 0; k < 12; k++){
		float a = s_colorcycle.rows[3][w0][k] * 0.96f + s_colorcycle.rows[4][w0][k] * 0.04f;
		float b = s_colorcycle.rows[3][w1][k] * 0.96f + s_colorcycle.rows[4][w1][k] * 0.04f;
		outRows12[k] = a * (1.0f - wi) + b * wi;
	}
	const float zb = CCustomZones::CurrentBrightness();
	if(zb != 1.0f){
		for(int k = 0; k < 12; k++)
			if(k % 4 != 3) outRows12[k] *= zb;
	}
}

void
CCustomTimecycle::ComputePostFXContrast(int oldWeather, int newWeather, float weatherInterp, float outMult[3], float outAdd[3])
{
	float M[12];
	ComputeColorcycleMatrix(oldWeather, newWeather, weatherInterp, M);

	float r = (float)(s_curPostFX1[1] + s_curPostFX2[1]);
	float g = (float)(s_curPostFX1[2] + s_curPostFX2[2]);
	float b = (float)(s_curPostFX1[3] + s_curPostFX2[3]);
	float len2 = r * r + g * g + b * b;
	float kR = 1.0f, kG = 1.0f, kB = 1.0f;
	if(len2 > 1.0e-4f){
		float inv = 1.0f / std::sqrt(len2);
		kR = (inv * r * 1.732f + 1.5f) * 0.4f;
		kG = (inv * g * 1.732f + 1.5f) * 0.4f;
		kB = (inv * b * 1.732f + 1.5f) * 0.4f;
	}
	outMult[0] = M[0] * kR + M[1] + M[2];
	outMult[1] = M[4] + M[5] * kG + M[6];
	outMult[2] = M[8] + M[9] + M[10] * kB;
	outAdd[0] = M[3];
	outAdd[1] = M[7];
	outAdd[2] = M[11];
}

void
CCustomTimecycle::EvaluateColorGrade(float, int oldWeather, int newWeather, float weatherInterp, float outRows12[12])
{
	ComputeColorcycleMatrix(oldWeather, newWeather, weatherInterp, outRows12);
}

#else // CUSTOM_MODELS

void CCustomTimecycle::Apply(void) {}
void CCustomTimecycle::ReapplyAtmosphere(bool) {}
bool CCustomTimecycle::IsActive(void) { return false; }
bool CCustomTimecycle::HasColorcycle(void) { return false; }
bool CCustomTimecycle::LoadPreset(int) { return false; }
void CCustomTimecycle::ClearPreset(void) {}
bool CCustomTimecycle::IsPresetActive(void) { return false; }
uint8 CCustomTimecycle::GetPresetWeather(void) { return 0; }
uint8 CCustomTimecycle::GetPresetPeriod(void) { return 0; }
int CCustomTimecycle::GetPeriodStartHour(int) { return 0; }
void CCustomTimecycle::UpdateFrame(int, int, int, int, int, float, uint32, int, float) {}
float CCustomTimecycle::GetColorInterp(void) { return 0.0f; }
float CCustomTimecycle::GetEmissiveBlink(void) { return 1.0f; }
void CCustomTimecycle::GetPostFXColors(int outPfx1[4], int outPfx2[4])
{
	for(int i = 0; i < 4; i++){ outPfx1[i] = 128; outPfx2[i] = 128; }
}
void CCustomTimecycle::ComputeColorcycleMatrix(int, int, float, float outRows12[12])
{
	static const float id12[12] = { 1,0,0,0, 0,1,0,0, 0,0,1,0 };
	memcpy(outRows12, id12, sizeof(id12));
}
void CCustomTimecycle::ComputePostFXContrast(int, int, float, float outMult[3], float outAdd[3])
{
	outMult[0] = outMult[1] = outMult[2] = 1.0f;
	outAdd[0] = outAdd[1] = outAdd[2] = 0.0f;
}
void CCustomTimecycle::EvaluateColorGrade(float, int, int, float, float outRows12[12])
{
	ComputeColorcycleMatrix(0, 0, 0.0f, outRows12);
}

#endif // CUSTOM_MODELS
