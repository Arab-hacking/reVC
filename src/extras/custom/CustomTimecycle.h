#ifndef __GTA_CUSTOMTIMECYCLE_H__
#define __GTA_CUSTOMTIMECYCLE_H__

// Reads optional data/timecyc.json and data/colorcycle.dat (plus optional
// data/timecyclePresets/timecyclePreset*.json) from custom/common.zip,
// custom/common.bpc, or loose custom/data/ after native TIMECYC.DAT init.
// Supports all 22 BR weathers x 8 BR time periods ({0,5,6,7,12,19,20,22}),
// SkyUnderRGB, PostFX1ARGB/PostFX2ARGB, ambient brightening, colorcycle 3x4
// grading, and custom building day/night interpolation + emissive blink.
// Without a valid file the native timecycle and color pipeline stay intact.
class CCustomTimecycle
{
public:
	static void Apply(void);
	static void ReapplyAtmosphere(bool atmosphere);
	static bool IsActive(void);
	static bool HasColorcycle(void);

	static bool LoadPreset(int presetId);
	static void ClearPreset(void);
	static bool IsPresetActive(void);
	static uint8 GetPresetWeather(void);
	static uint8 GetPresetPeriod(void);
	static int GetPeriodStartHour(int period);

	static void UpdateFrame(int hour, int minute, int second,
	                        int oldWeather, int newWeather, float weatherInterp,
	                        uint32 nowMs, int extraColour, float extraInter);

	static float GetColorInterp(void);
	static float GetEmissiveBlink(void);
	static void GetPostFXColors(int outPfx1[4], int outPfx2[4]);

	static void ComputeColorcycleMatrix(int oldWeather, int newWeather, float weatherInterp, float outRows12[12]);
	static void ComputePostFXContrast(int oldWeather, int newWeather, float weatherInterp, float outMult[3], float outAdd[3]);
	static void EvaluateColorGrade(float fHour, int oldWeather, int newWeather, float weatherInterp, float outRows12[12]);
};

#endif // __GTA_CUSTOMTIMECYCLE_H__
