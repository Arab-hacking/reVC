#ifndef __GTA_GRAPHICSPRESETS_H__
#define __GTA_GRAPHICSPRESETS_H__

#include <stdint.h>

namespace graphicspresets
{

enum QualityLevel
{
	QUALITY_LOW = 0,
	QUALITY_MEDIUM = 1,
	QUALITY_HIGH = 2,
	QUALITY_COUNT = 3
};

enum
{
	GRAPHICS_CONFIG_VERSION = 2
};

struct PresetValues
{
	bool graphicsEnabled;
	int8_t quality;

	int8_t shadowQuality;
	int8_t reflectionQuality;
	int8_t waterQuality;
	int8_t particleQuality;

	float drawDistance;
	float lightDistance;

	bool backfaceCulling;
	bool alphaTestEmu;
	bool matfxApplyLight;
	bool matfxFlipU;
	bool matfxUseMatColor;

	int32_t postfxEffectSwitch;
	float postfxIntensity;
	bool postfxBlurOn;
	bool postfxMotionBlurOn;
	bool trailsBlurOn;
	float drunkness;

	int32_t vehiclePipeline;
	float vehicleShininess;
	float vehicleSpecularity;
	float paintClearcoat;
	float paintRoughness;
	float paintMetallic;
	float paintPearl;
	float paintFlakes;
	float envReflectionMult;
	bool rimlightEnable;
	float rimlightMult;
	bool lightmapEnable;
	float lightmapMult;
	bool glossEnable;
	float glossMult;

	bool screenDroplets;
	bool screenDropletsMoving;
	int32_t customSkyMode;
};

inline int
ClampQuality(int q)
{
	if(q <= QUALITY_LOW)
		return QUALITY_LOW;
	if(q >= QUALITY_HIGH)
		return QUALITY_HIGH;
	return QUALITY_MEDIUM;
}

inline int
EffectiveQualityTier(int globalQuality, int perFeatureQuality)
{
	int g = ClampQuality(globalQuality);
	int f = perFeatureQuality;
	if(f < QUALITY_LOW) f = QUALITY_LOW;
	if(f > QUALITY_HIGH) f = QUALITY_HIGH;
	return g < f ? g : f;
}

inline uint32_t
GetEnvMapFrameStride(int reflTier, bool isAndroid)
{
	int t = ClampQuality(reflTier);
	if(t <= QUALITY_LOW)
		return isAndroid ? 5u : 4u;
	if(t == QUALITY_MEDIUM)
		return isAndroid ? 3u : 2u;
	return isAndroid ? 2u : 1u;
}

inline void
GetEnvMapScanRadii(int reflTier, float &outNearRadius, float &outBigRadius)
{
	int t = ClampQuality(reflTier);
	if(t <= QUALITY_LOW){
		outNearRadius = 95.0f;
		outBigRadius = 260.0f;
	}else if(t == QUALITY_MEDIUM){
		outNearRadius = 125.0f;
		outBigRadius = 360.0f;
	}else{
		outNearRadius = 155.0f;
		outBigRadius = 460.0f;
	}
}

inline uint32_t
GetWaterReflectionStride(int waterTier, bool isAndroid)
{
	int t = ClampQuality(waterTier);
	if(t <= QUALITY_LOW)
		return 0u;
	if(t == QUALITY_MEDIUM)
		return 2u;
	return isAndroid ? 2u : 1u;
}

inline void
GetSunShadowDistances(int shadowTier, bool isAndroid,
                      float &outHalfExtent, float &outShadowDist, float &outCasterMargin)
{
	int t = ClampQuality(shadowTier);
	if(t <= QUALITY_LOW){
		outHalfExtent = 0.0f;
		outShadowDist = 0.0f;
		outCasterMargin = 0.0f;
	}else if(t == QUALITY_MEDIUM){
		outHalfExtent = 88.0f;
		outShadowDist = 220.0f;
		outCasterMargin = 95.0f;
	}else if(isAndroid){
		outHalfExtent = 110.0f;
		outShadowDist = 260.0f;
		outCasterMargin = 115.0f;
	}else{
		outHalfExtent = 128.0f;
		outShadowDist = 300.0f;
		outCasterMargin = 165.0f;
	}
}

inline PresetValues
GetRecommendedPreset(int quality, bool isAndroid)
{
	int q = ClampQuality(quality);
	PresetValues p;
	p.graphicsEnabled = true;
	p.quality = (int8_t)q;

	p.shadowQuality = (int8_t)q;
	p.reflectionQuality = (int8_t)q;
	p.waterQuality = (int8_t)q;
	p.particleQuality = (int8_t)q;

	if(q == QUALITY_LOW){
		p.drawDistance = 0.90f;
		p.lightDistance = 1.50f;
		p.glossEnable = false;
		p.screenDroplets = false;
		p.postfxIntensity = 0.65f;
		p.paintClearcoat = 0.22f;
		p.paintRoughness = 0.22f;
		p.paintMetallic = 0.08f;
		p.paintPearl = 0.08f;
		p.paintFlakes = 0.05f;
		p.envReflectionMult = 0.28f;
	}else if(q == QUALITY_MEDIUM){
		p.drawDistance = 1.20f;
		p.lightDistance = 2.00f;
		p.glossEnable = true;
		p.screenDroplets = true;
		p.postfxIntensity = 0.82f;
		p.paintClearcoat = 0.32f;
		p.paintRoughness = 0.17f;
		p.paintMetallic = 0.13f;
		p.paintPearl = 0.14f;
		p.paintFlakes = 0.10f;
		p.envReflectionMult = 0.40f;
	}else{
		p.drawDistance = 1.50f;
		p.lightDistance = isAndroid ? 2.00f : 2.50f;
		p.glossEnable = true;
		p.screenDroplets = true;
		p.postfxIntensity = 1.0f;
		p.paintClearcoat = 0.40f;
		p.paintRoughness = 0.13f;
		p.paintMetallic = 0.18f;
		p.paintPearl = 0.20f;
		p.paintFlakes = 0.14f;
		p.envReflectionMult = 0.52f;
	}

	p.backfaceCulling = true;
	p.alphaTestEmu = true;
	p.matfxApplyLight = true;
	p.matfxFlipU = true;
	p.matfxUseMatColor = true;

	// POSTFX_OFF = 0 (mobile inline grading), POSTFX_NORMAL = 2 (desktop)
	p.postfxEffectSwitch = isAndroid ? 0 : (q == QUALITY_LOW ? 1 : 2);
	p.postfxBlurOn = false;
	p.postfxMotionBlurOn = false;
	p.trailsBlurOn = false;
	p.drunkness = 0.0f;

	// VEHICLEPIPE_NEO = 1
	p.vehiclePipeline = 1;
	p.vehicleShininess = 1.0f;
	p.vehicleSpecularity = 1.0f;
	p.rimlightEnable = false;
	p.rimlightMult = 1.0f;
	p.lightmapEnable = true;
	p.lightmapMult = 1.0f;
	p.glossMult = 1.0f;

	p.screenDropletsMoving = true;
	p.customSkyMode = 0; // CCustomSky::MODE_AUTO
	return p;
}

} // namespace graphicspresets

#endif // __GTA_GRAPHICSPRESETS_H__
