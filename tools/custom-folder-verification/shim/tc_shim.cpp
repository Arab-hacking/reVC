// Stand-ins for the game-side symbols CustomTimecycle.cpp needs when it runs
// outside of the game: the debug log prints to stdout, and ReadDataFile
// serves the files of a real BlackRussia "common" folder (TC_DATA_DIR).
#include "common.h"

#include <stdarg.h>
#include <string>
#include <vector>

#include "CustomModels.h"
#include "CustomZones.h"
#include "Timecycle.h"
#include "DebugLog.h"

void
DebugLogInit(void) {}

void
DebugLogEnsure(void) {}

void
DebugLogPrintf(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
}

const char *
DebugLogPath(void)
{
	return "<stdout>";
}

bool
CCustomModels::ReadDataFile(const char *relpath, std::vector<uint8> &out, bool *fromCommon)
{
	// The rig only ever reads the loose TC_DATA_DIR tree, which stands in for
	// the game root — never the archive.
	if(fromCommon) *fromCommon = false;
	const char *dir = getenv("TC_DATA_DIR");
	if(dir == nil || dir[0] == '\0')
		return false;
	std::string path = std::string(dir) + "/" + relpath;
	FILE *f = fopen(path.c_str(), "rb");
	if(f == nil)
		return false;
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	fseek(f, 0, SEEK_SET);
	if(size <= 0){
		fclose(f);
		return false;
	}
	out.resize(size);
	bool ok = fread(out.data(), 1, size, f) == (size_t)size;
	fclose(f);
	if(ok)
		printf("data file %s: read (%u bytes)\n", relpath, (unsigned)out.size());
	return ok;
}

// ---- standalone timecycle rig (test_custom2) ----
// CustomTimecycle.cpp mirrors the game per-frame "current" cells into
// CTimeCycle; the rig never runs the VC timecycle update loop, so the
// scalars are defined here (the hour/weather tables live in
// test_custom2.cpp). Values mirror the real initial state.
float CTimeCycle::m_fCurrentAmbientRed;
float CTimeCycle::m_fCurrentAmbientGreen;
float CTimeCycle::m_fCurrentAmbientBlue;
float CTimeCycle::m_fCurrentAmbientRed_Obj;
float CTimeCycle::m_fCurrentAmbientGreen_Obj;
float CTimeCycle::m_fCurrentAmbientBlue_Obj;
float CTimeCycle::m_fCurrentAmbientRed_Bl;
float CTimeCycle::m_fCurrentAmbientGreen_Bl;
float CTimeCycle::m_fCurrentAmbientBlue_Bl;
float CTimeCycle::m_fCurrentAmbientRed_Obj_Bl;
float CTimeCycle::m_fCurrentAmbientGreen_Obj_Bl;
float CTimeCycle::m_fCurrentAmbientBlue_Obj_Bl;
float CTimeCycle::m_fCurrentDirectionalRed;
float CTimeCycle::m_fCurrentDirectionalGreen;
float CTimeCycle::m_fCurrentDirectionalBlue;
int32 CTimeCycle::m_nCurrentSkyTopRed;
int32 CTimeCycle::m_nCurrentSkyTopGreen;
int32 CTimeCycle::m_nCurrentSkyTopBlue;
int32 CTimeCycle::m_nCurrentSkyBottomRed;
int32 CTimeCycle::m_nCurrentSkyBottomGreen;
int32 CTimeCycle::m_nCurrentSkyBottomBlue;
int32 CTimeCycle::m_nCurrentSkyUnderRed;
int32 CTimeCycle::m_nCurrentSkyUnderGreen;
int32 CTimeCycle::m_nCurrentSkyUnderBlue;
int32 CTimeCycle::m_nCurrentSunCoreRed;
int32 CTimeCycle::m_nCurrentSunCoreGreen;
int32 CTimeCycle::m_nCurrentSunCoreBlue;
int32 CTimeCycle::m_nCurrentSunCoronaRed;
int32 CTimeCycle::m_nCurrentSunCoronaGreen;
int32 CTimeCycle::m_nCurrentSunCoronaBlue;
float CTimeCycle::m_fCurrentSunSize;
float CTimeCycle::m_fCurrentSpriteSize;
float CTimeCycle::m_fCurrentSpriteBrightness;
int32 CTimeCycle::m_nCurrentShadowStrength;
int32 CTimeCycle::m_nCurrentLightShadowStrength;
int32 CTimeCycle::m_nCurrentPoleShadowStrength;
float CTimeCycle::m_fCurrentFogStart;
float CTimeCycle::m_fCurrentFarClip;
float CTimeCycle::m_fCurrentLightsOnGroundBrightness;
int32 CTimeCycle::m_nCurrentLowCloudsRed;
int32 CTimeCycle::m_nCurrentLowCloudsGreen;
int32 CTimeCycle::m_nCurrentLowCloudsBlue;
int32 CTimeCycle::m_nCurrentFluffyCloudsTopRed;
int32 CTimeCycle::m_nCurrentFluffyCloudsTopGreen;
int32 CTimeCycle::m_nCurrentFluffyCloudsTopBlue;
int32 CTimeCycle::m_nCurrentFluffyCloudsBottomRed;
int32 CTimeCycle::m_nCurrentFluffyCloudsBottomGreen;
int32 CTimeCycle::m_nCurrentFluffyCloudsBottomBlue;
float CTimeCycle::m_fCurrentBlurRed;
float CTimeCycle::m_fCurrentBlurGreen;
float CTimeCycle::m_fCurrentBlurBlue;
float CTimeCycle::m_fCurrentWaterRed;
float CTimeCycle::m_fCurrentWaterGreen;
float CTimeCycle::m_fCurrentWaterBlue;
float CTimeCycle::m_fCurrentWaterAlpha;
int32 CTimeCycle::m_nCurrentFogColourRed;
int32 CTimeCycle::m_nCurrentFogColourGreen;
int32 CTimeCycle::m_nCurrentFogColourBlue;
int32 CTimeCycle::m_FogReduction;
int32 CTimeCycle::m_bExtraColourOn;
int32 CTimeCycle::m_ExtraColour;
float CTimeCycle::m_ExtraColourInter;
int32 CTimeCycle::m_CurrentStoredValue;

// CCustomZones.cpp (s_brightness default 1.0f) is not linked either.
float CCustomZones::CurrentBrightness(void) { return 1.0f; }
