#include <cassert>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>

#include "GraphicsPresets.h"

static std::string
ReadTextFile(const char *path)
{
	std::ifstream ifs(path);
	assert(ifs.good());
	std::ostringstream oss;
	oss << ifs.rdbuf();
	return oss.str();
}

static bool
ApproxEq(float a, float b, float eps = 1e-4f)
{
	return std::fabs(a - b) <= eps;
}

static void
TestClampAndEffectiveTier()
{
	using namespace graphicspresets;
	assert(ClampQuality(-10) == QUALITY_LOW);
	assert(ClampQuality(0) == QUALITY_LOW);
	assert(ClampQuality(1) == QUALITY_MEDIUM);
	assert(ClampQuality(2) == QUALITY_HIGH);
	assert(ClampQuality(99) == QUALITY_HIGH);

	assert(EffectiveQualityTier(QUALITY_LOW, QUALITY_HIGH) == QUALITY_LOW);
	assert(EffectiveQualityTier(QUALITY_MEDIUM, QUALITY_HIGH) == QUALITY_MEDIUM);
	assert(EffectiveQualityTier(QUALITY_HIGH, QUALITY_LOW) == QUALITY_LOW);
	assert(EffectiveQualityTier(QUALITY_HIGH, QUALITY_MEDIUM) == QUALITY_MEDIUM);
	assert(EffectiveQualityTier(QUALITY_HIGH, QUALITY_HIGH) == QUALITY_HIGH);
	assert(EffectiveQualityTier(5, 3) == QUALITY_HIGH);
}

static void
TestRecommendedPresets()
{
	using namespace graphicspresets;

	const bool platforms[2] = { false, true };
	for (int p = 0; p < 2; p++) {
		bool isAndroid = platforms[p];
		PresetValues low = GetRecommendedPreset(QUALITY_LOW, isAndroid);
		PresetValues med = GetRecommendedPreset(QUALITY_MEDIUM, isAndroid);
		PresetValues high = GetRecommendedPreset(QUALITY_HIGH, isAndroid);

		assert(low.quality == QUALITY_LOW);
		assert(med.quality == QUALITY_MEDIUM);
		assert(high.quality == QUALITY_HIGH);

		// Extra switches configured cleanly across all presets
		const PresetValues *all[3] = { &low, &med, &high };
		for (int i = 0; i < 3; i++) {
			const PresetValues *v = all[i];
			assert(v->graphicsEnabled == true);
			assert(v->backfaceCulling == true);
			assert(v->alphaTestEmu == true);
			assert(v->matfxApplyLight == true);
			assert(v->matfxFlipU == true);
			assert(v->matfxUseMatColor == true);
			assert(v->postfxEffectSwitch == (isAndroid ? 0 : (i == 0 ? 1 : 2)));
			assert(ApproxEq(v->postfxIntensity, i == 0 ? 0.65f : (i == 1 ? 0.82f : 1.0f)));
			assert(v->postfxBlurOn == false);
			assert(v->postfxMotionBlurOn == false);
			assert(v->trailsBlurOn == false);
			assert(ApproxEq(v->drunkness, 0.0f));
			assert(v->vehiclePipeline == 1);
			assert(v->rimlightEnable == false);
			assert(v->lightmapEnable == true);
			assert(v->customSkyMode == 0);
			assert(v->screenDropletsMoving == true);
		}

		// Quality progression Low < Medium <= High
		assert(low.shadowQuality == 0 && med.shadowQuality == 1 && high.shadowQuality == 2);
		assert(low.reflectionQuality == 0 && med.reflectionQuality == 1 && high.reflectionQuality == 2);
		assert(low.waterQuality == 0 && med.waterQuality == 1 && high.waterQuality == 2);
		assert(low.particleQuality == 0 && med.particleQuality == 1 && high.particleQuality == 2);
		assert(low.drawDistance < med.drawDistance && med.drawDistance < high.drawDistance);
		assert(low.lightDistance < med.lightDistance && med.lightDistance <= high.lightDistance);
		assert(low.glossEnable == false && med.glossEnable == true && high.glossEnable == true);
		assert(low.postfxEffectSwitch <= med.postfxEffectSwitch && med.postfxEffectSwitch == high.postfxEffectSwitch);
		assert(low.postfxIntensity < med.postfxIntensity && med.postfxIntensity < high.postfxIntensity);
		assert(low.envReflectionMult < med.envReflectionMult && med.envReflectionMult < high.envReflectionMult);
		assert(low.paintClearcoat < med.paintClearcoat && med.paintClearcoat < high.paintClearcoat);
		assert(low.paintRoughness > med.paintRoughness && med.paintRoughness > high.paintRoughness);
		assert(low.screenDroplets == false && med.screenDroplets == true && high.screenDroplets == true);
	}
}

static void
TestPipelineScalers()
{
	using namespace graphicspresets;

	// EnvMap stride & scan radii
	assert(GetEnvMapFrameStride(QUALITY_LOW, false) == 4u);
	assert(GetEnvMapFrameStride(QUALITY_MEDIUM, false) == 2u);
	assert(GetEnvMapFrameStride(QUALITY_HIGH, false) == 1u);
	assert(GetEnvMapFrameStride(QUALITY_LOW, true) == 5u);
	assert(GetEnvMapFrameStride(QUALITY_MEDIUM, true) == 3u);
	assert(GetEnvMapFrameStride(QUALITY_HIGH, true) == 2u);

	float nL = 0, bL = 0, nM = 0, bM = 0, nH = 0, bH = 0;
	GetEnvMapScanRadii(QUALITY_LOW, nL, bL);
	GetEnvMapScanRadii(QUALITY_MEDIUM, nM, bM);
	GetEnvMapScanRadii(QUALITY_HIGH, nH, bH);
	assert(nL < nM && nM < nH);
	assert(bL < bM && bM < bH);

	// Water reflection stride
	assert(GetWaterReflectionStride(QUALITY_LOW, false) == 0u);
	assert(GetWaterReflectionStride(QUALITY_MEDIUM, false) == 2u);
	assert(GetWaterReflectionStride(QUALITY_HIGH, false) == 1u);
	assert(GetWaterReflectionStride(QUALITY_LOW, true) == 0u);
	assert(GetWaterReflectionStride(QUALITY_MEDIUM, true) == 2u);
	assert(GetWaterReflectionStride(QUALITY_HIGH, true) == 2u);

	// Sun shadow distances
	float he = 0, sd = 0, cm = 0;
	GetSunShadowDistances(QUALITY_LOW, false, he, sd, cm);
	assert(ApproxEq(he, 0.0f) && ApproxEq(sd, 0.0f) && ApproxEq(cm, 0.0f));
	GetSunShadowDistances(QUALITY_MEDIUM, false, he, sd, cm);
	assert(ApproxEq(he, 88.0f) && ApproxEq(sd, 220.0f) && ApproxEq(cm, 95.0f));
	GetSunShadowDistances(QUALITY_HIGH, false, he, sd, cm);
	assert(ApproxEq(he, 128.0f) && ApproxEq(sd, 300.0f) && ApproxEq(cm, 165.0f));
	GetSunShadowDistances(QUALITY_HIGH, true, he, sd, cm);
	assert(ApproxEq(he, 110.0f) && ApproxEq(sd, 260.0f) && ApproxEq(cm, 115.0f));
}

static void
TestSourceContracts()
{
	std::string re3Src = ReadTextFile(REPO_ROOT "/src/core/re3.cpp");
	const char *requiredRe3Tokens[] = {
		"EnableRecommendedGraphics",
		"ApplyGraphicsQualityPreset",
		"\"Graphics\"",
		"\"Enable Graphics (Defaults)\"",
		"\"Graphics|Advanced\"",
		"\"Graphics Quality\"",
		"\"Quality Level\"",
		"\"Low\"",
		"\"Medium\"",
		"\"High\"",
		"\"GraphicsConfigVersion\"",
		"\"MobileQuality\"",
		"\"ShadowQuality\"",
		"\"ReflectionQuality\"",
		"\"WaterQuality\"",
		"\"ParticleQuality\"",
		"\"TestDrawDistance\"",
		"\"GL3Atmosphere\"",
		"\"VehiclePipeline\"",
		"\"NeoRimLight\"",
		"\"NeoLightMaps\"",
		"\"NeoRoadGloss\"",
		"\"AlphaTestEmu\"",
		"\"ColourFilter\"",
		"\"PostFXBlur\"",
		"\"MotionBlur\"",
		"\"ScreenDroplets\"",
		"\"ScreenDropletsMoving\"",
		"\"CustomSkyMode\"",
		"\"MatFXEnvApplyLight\"",
		"\"MatFXEnvFlipU\"",
		"\"MatFXEnvUseMatColor\"",
		"\"MaxFPS\""
	};
	for (size_t i = 0; i < sizeof(requiredRe3Tokens) / sizeof(requiredRe3Tokens[0]); i++) {
		assert(re3Src.find(requiredRe3Tokens[i]) != std::string::npos);
	}

	std::string matfxSrc = ReadTextFile(REPO_ROOT "/vendor/librw/src/matfx.cpp");
	assert(matfxSrc.find("bool32 MatFX::envMapFlipU = 1;") != std::string::npos);
	assert(matfxSrc.find("bool32 MatFX::envMapApplyLight = 1;") != std::string::npos);
	assert(matfxSrc.find("bool32 MatFX::envMapUseMatColor = 1;") != std::string::npos);

	std::string vehiclePipeSrc = ReadTextFile(REPO_ROOT "/src/extras/custompipes_gl.cpp");
	assert(vehiclePipeSrc.find("if(isShadowPass())") != std::string::npos);
	assert(vehiclePipeSrc.find("shadowRenderAtomic(atomic, header, false)") != std::string::npos);

	std::string shadowsSrc = ReadTextFile(REPO_ROOT "/src/renderer/Shadows.cpp");
	const std::string vehicleShadowFn = shadowsSrc.substr(shadowsSrc.find("CShadows::StoreShadowForVehicle"),
		shadowsSrc.find("CShadows::StoreShadowForPed", shadowsSrc.find("CShadows::StoreShadowForVehicle")) - shadowsSrc.find("CShadows::StoreShadowForVehicle"));
	assert(vehicleShadowFn.find("if ( CSunShadowMap::IsActive() )\n\t\treturn;") != std::string::npos);
	assert(vehicleShadowFn.find("0.62f") == std::string::npos);
	std::string gl3DeviceSrc = ReadTextFile(REPO_ROOT "/vendor/librw/src/gl/gl3device.cpp");
	assert(gl3DeviceSrc.find("setAlphaTest(true);") != std::string::npos);
	assert(gl3DeviceSrc.find("setAlphaTest(s_savedShadowAlphaTest);") != std::string::npos);

	std::string particleSrc = ReadTextFile(REPO_ROOT "/src/renderer/Particle.cpp");
	assert(particleSrc.find("FrontEndMenuManager.m_PrefsParticleQuality") != std::string::npos);
	assert(particleSrc.find("particleQuality == graphicspresets::QUALITY_LOW") != std::string::npos);

	std::string gameSrc = ReadTextFile(REPO_ROOT "/src/core/Game.cpp");
	assert(gameSrc.find("rw::MatFX::envMapApplyLight = true;") == std::string::npos);
	assert(gameSrc.find("rw::MatFX::envMapUseMatColor = true;") == std::string::npos);
	assert(gameSrc.find("rw::MatFX::envMapFlipU = true;") == std::string::npos);

	std::string postfxSrc = ReadTextFile(REPO_ROOT "/src/extras/postfx.cpp");
	assert(postfxSrc.find("int CPostFX::EffectSwitch = POSTFX_OFF;") != std::string::npos);
}

int
main()
{
	TestClampAndEffectiveTier();
	TestRecommendedPresets();
	TestPipelineScalers();
	TestSourceContracts();
	return 0;
}
