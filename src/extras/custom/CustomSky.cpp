#include "common.h"

#include "CustomSky.h"
#include "CustomSkyMath.h"
#include "CustomModels.h"
#include "Clock.h"
#include "Game.h"
#include "Lights.h"
#include "ModelInfo.h"
#include "Streaming.h"
#include "TempColModels.h"
#include "Timecycle.h"
#include "Timer.h"
#include "TxdStore.h"
#include "Weather.h"
#include "RwHelper.h"
#include "DebugLog.h"
#include "Frontend.h"
#include "GraphicsPresets.h"

#include <cmath>
#include <cstring>
#include <ctime>

namespace {

struct SkyModelSpec {
	const char *modelName;
	const char *txdName;
	float drawDist;
};

static const SkyModelSpec kSkyBoxBaseSpecs[customsky::PHASE_COUNT] = {
	{ "BR_Sky_Rasv",  "rip", 500.0f }, // 10656
	{ "BR_Sky_Day",   "rip", 500.0f }, // 10657
	{ "BR_Sky_Zak",   "rip", 500.0f }, // 10658
	{ "BR_Sky_Night", "rip", 500.0f }  // 10659
};

static const SkyModelSpec kSkyBoxBlendSpecs[customsky::PHASE_COUNT] = {
	{ "BR_Sky_Rasv_bl",  "rip", 500.0f }, // 10662
	{ "BR_Sky_Day_bl",   "rip", 500.0f }, // 10663
	{ "BR_Sky_Zak_bl",   "rip", 500.0f }, // 10664
	{ "BR_Sky_Night_bl", "rip", 500.0f }  // 10665
};

static const SkyModelSpec kSkyDomeSpec = {
	"BR_SkyDome", "SkyDome", 100.0f // 14389
};

struct SkyModelEntry {
	int32 slot;
	RpAtomic *atomic;
	RwFrame *frame;
	float normScale;
	bool openBottom;
	bool prepared;
	bool loadAttempted;
	bool hasModelRef;
	// Source node transform captured from the streamed DFF (identity for
	// plain GTA assets; third-party DFFs may position/rotate/scale the
	// sky mesh via the frame hierarchy - dropping it stretched the box).
	RwMatrix srcLTM;
	bool hasSrcLTM;
};

static SkyModelEntry s_skyBoxBase[customsky::PHASE_COUNT];
static SkyModelEntry s_skyBoxBlend[customsky::PHASE_COUNT];
static SkyModelEntry s_skyDome;
static int32 s_mode = CCustomSky::MODE_AUTO;
// True while re-rendering the dome for env-map/water probes: those passes
// use the cheap Low cloud tier (3 steps / 1 light sample / 3 octaves) -
// reflections never need the full-cost6-step march.
static bool s_probePassLowTier = false;
static bool s_initialised = false;
static bool s_hasSkyBox = false;
static bool s_hasSkyDome = false;
// Stage C: one-shot guard for the code-built sphere fallback.
static bool s_procDomeTried = false;

#ifdef RW_GL3
static rw::gl3::ObjPipeline *s_skyDomeProcPipe = nil;
static rw::gl3::Shader *s_skyDomeProcShader = nil;
static bool s_skyDomeUseProcedural = false;
static bool s_skyDomeProcShaderTried = false;
static GLint s_uSkyTopLoc = -1;
static GLint s_uSkyTopColorLoc = -1;
static GLint s_uSkyHorizonLoc = -1;
static GLint s_uSunColorLoc = -1;
static GLint s_uSunDirLoc = -1;
static GLint s_uCloudParamsLoc = -1;
// Stage B: wind/rain/quality, timecycle cloud colours + balance, moon phase.
static GLint s_uSkyWeatherLoc = -1;
static GLint s_uSkyCloudTopLoc = -1;
static GLint s_uSkyCloudBotLoc = -1;
static GLint s_uSkyMoonLoc = -1;

static const char *s_skyDomeVertSrc =
"VSIN(ATTRIB_POS) vec3 in_pos;\n"
"VSOUT vec3 v_localDir;\n"
"VSOUT vec2 v_uv;\n"
"void main(void)\n"
"{\n"
"	vec4 V = u_world * vec4(in_pos, 1.0);\n"
"	gl_Position = u_proj * u_view * V;\n"
"	vec3 rel = V.xyz - u_world[3].xyz;\n"
"	v_localDir = vec3(rel.x, rel.z, rel.y);\n"
"	v_uv = (u_uvMatrix * vec4(in_tex0, 0.0, 1.0)).xy;\n"
"}\n";

// SkyboxDynamicClouds.fs + SkyboxStaticClouds.fs + Noise.glsl + UpdateExposure.fs (Shaders For BLAYZ RUSSIA PC)
static const char *s_skyDomeFragSrc =
"uniform vec4 u_skyTop; // x: Br, y: Bm, z: Mie g, w: white point\n"
"uniform vec4 u_skyTopColor;     // rgb: timecycle SkyTop, w: star visibility\n"
"uniform vec4 u_skyHorizon;      // rgb: timecycle SkyBottom, w: unused\n"
"uniform vec4 u_sunColor;        // rgb: timecycle sun corona, w: unused\n"
"uniform vec4 u_skySunDir;       // xyz: sun direction (Y-up), w: sun visibility\n"
"uniform vec4 u_cloudParams;     // x: time, y: cirrus coverage, z: cumulus coverage, w: lightning flash\n"
"uniform vec4 u_skyWeather;      // xy: wind drift, z: rain, w: cloud quality tier (0..3,3=Ultra reserved)\n"
"uniform vec4 u_skyCloudTop;     // rgb: timecycle FluffyCloudsTop (sRGB)\n"
"uniform vec4 u_skyCloudBot;     // rgb: timecycle FluffyCloudsBottom (sRGB), w: rain/fog colour balance\n"
"uniform vec4 u_skyMoon;         // xyz: moon direction (Y-up), w: lunar phase 0..1 (0=full)\n"
"FSIN vec3 v_localDir;\n"
"FSIN vec2 v_uv;\n"
"\n"
"float br_sky_hash(float n) { return fract(sin(n) * 43758.5453); }\n"
"float br_sky_noise(vec3 x)\n"
"{\n"
"	vec3 f = fract(x);\n"
"	float n = dot(floor(x), vec3(1.0, 157.0, 113.0));\n"
"	return mix(mix(mix(br_sky_hash(n + 0.0), br_sky_hash(n + 1.0), f.x),\n"
"	               mix(br_sky_hash(n + 157.0), br_sky_hash(n + 158.0), f.x), f.y),\n"
"	           mix(mix(br_sky_hash(n + 113.0), br_sky_hash(n + 114.0), f.x),\n"
"	               mix(br_sky_hash(n + 270.0), br_sky_hash(n + 271.0), f.x), f.y), f.z);\n"
"}\n"
"\n"
"// Quality-gated fbm: octaves selected by the cloud quality tier\n"
"// (Low=3, Medium=4, High/Ultra=5). Uniform branches keep it ES3-safe.\n"
"float br_sky_fbm(vec3 p, float oct)\n"
"{\n"
"	mat3 m = mat3(0.0, 1.60, 1.20, -1.60, 0.72, -0.96, -1.20, -0.96, 1.28);\n"
"	float f = br_sky_noise(p) * 0.5;\n"
"	if(oct > 1.5){ p = m * p * 1.1; f += br_sky_noise(p) * 0.25; }\n"
"	if(oct > 2.5){ p = m * p * 1.2; f += br_sky_noise(p) * (1.0 / 6.0); }\n"
"	if(oct > 3.5){ p = m * p * 1.3; f += br_sky_noise(p) * (1.0 / 12.0); }\n"
"	if(oct > 4.5){ p = m * p * 1.4; f += br_sky_noise(p) * (1.0 / 24.0); }\n"
"	return f;\n"
"}\n"
"\n"
"// --- Helpers following robobo1221's \"Real time PBR Volumetric Clouds\"\n"
"// (Shadertoy MstBWs, CC-BY-NC-SA-4.0, algorithm credited to the author):\n"
"// remap, Henyey-Greenstein phase, Schneider height profile.\n"
"\n"
"float br_sky_remap(float v, float o0, float o1, float n0, float n1)\n"
"{\n"
"	return (((v - o0) / max(o1 - o0, 1.0e-5)) * (n1 - n0)) + n0;\n"
"}\n"
"\n"
"float br_sky_hg(float mu, float g)\n"
"{\n"
"	float g2 = g * g;\n"
"	return (1.0 - g2) / pow(max(1.0 + g2 - 2.0 * g * mu, 1.0e-4), 1.5);\n"
"}\n"
"\n"
"// Schneider cloud profile: flat base (0..0.4 rise), tapering top (0.6..1 fall).\n"
"float br_sky_cloudProfile(float h)\n"
"{\n"
"	return clamp(br_sky_remap(h, 0.0, 0.4, 0.0, 1.0), 0.0, 1.0)\n"
"	     * clamp(br_sky_remap(h, 0.6, 1.0, 1.0, 0.0), 0.0, 1.0);\n"
"}\n"
"\n"
"// Cloud optical density at a slab position (his calculateCloudOD, with our\n"
"// domain-warp fbm and coverage threshold recalibrated to our noise range).\n"
"// Slab: heights1.0..2.2 around the virtual eye at the origin.\n"
"float br_sky_cloudOD(vec3 P, float edge, float oct, vec2 adv, vec3 warp)\n"
"{\n"
"	if(P.y < 1.0 || P.y > 2.2)\n"
"		return 0.0;\n"
"	float h = (P.y - 1.0) * (1.0 / 1.2);\n"
"	float profile = br_sky_cloudProfile(h);\n"
"	if(profile <= 0.0)\n"
"		return 0.0;\n"
"	vec3 uvw = vec3(P.x * 4.0, P.z * 4.0, h * 2.0)\n"
"	          + vec3(adv.x, adv.y, 0.0) + warp;\n"
"	float shape = br_sky_fbm(uvw, oct);\n"
"	float dens = clamp(br_sky_remap(shape, edge, edge + 0.28, 0.0, 1.0), 0.0, 1.0);\n"
"	return dens * profile;\n"
"}\n"
"\n"
"// Light march toward the sun (his calculateCloudTransmittanceDepth),\n"
"// tiered:1/2/3 samples on Low/Med/High.\n"
"float br_sky_lightDepth(vec3 P, vec3 sunDir, float stepLen, float lightF,\n"
"                        float edge, float oct, vec2 adv, vec3 warp, float odScale)\n"
"{\n"
"	float depth = 0.0;\n"
"	float t = stepLen * 0.5;\n"
"	for(int j = 0; j < 3; j++){\n"
"		if(float(j) >= lightF)\n"
"			break;\n"
"		depth += br_sky_cloudOD(P + sunDir * t, edge, oct, adv, warp)\n"
"		         * stepLen * odScale;\n"
"		t += stepLen;\n"
"	}\n"
"	return depth;\n"
"}\n"
"\n"
"// Stage E sky: Radmir/SA palette + robobo1221-structured volumetric clouds\n"
"// (OD raymarch, transmittance composite, light march, powder, HG phase,\n"
"// a/b/c multi-scatter octaves), HDR sun, phased moon, two star populations.\n"
"void main(void)\n"
"{\n"
"	vec3 pos = v_localDir * inversesqrt(max(dot(v_localDir, v_localDir), 1.0e-6));\n"
"	vec3 fsun = u_skySunDir.xyz * inversesqrt(max(dot(u_skySunDir.xyz, u_skySunDir.xyz), 1.0e-6));\n"
"	float py = pos.y;\n"
"	float pye = max(py, 0.0);\n"
"	float mu = dot(pos, fsun);\n"
"	float nightMix = smoothstep(0.10, -0.22, fsun.y);\n"
"	float highSun = smoothstep(0.02, 0.58, fsun.y);\n"
"	float sunsetBand = smoothstep(-0.18, 0.08, fsun.y) * (1.0 - smoothstep(0.08, 0.42, fsun.y));\n"
"	float absBlend = clamp(abs(py), 0.0, 1.0);\n"
"	float coverage = clamp(u_atmosphere.y, 0.0, 1.0);\n"
"	float rain = clamp(u_skyWeather.z, 0.0, 1.0);\n"
"\n"
"	// ---- Authored palette (Radmir/SA style): deep saturated day zenith,\n"
"	// soft blue horizon, juicy warm sunset band, clean deep night.\n"
"	vec3 tcTop = BR_SRGBtoLINEAR(clamp(u_skyTopColor.rgb, vec3(0.015), vec3(0.98)));\n"
"	vec3 tcBot = BR_SRGBtoLINEAR(clamp(u_skyHorizon.rgb, vec3(0.025), vec3(0.98)));\n"
"\n"
"	vec3 dayZenith = mix(vec3(0.045, 0.14, 0.46), vec3(0.05, 0.21, 0.63), highSun);\n"
"	dayZenith = mix(dayZenith, tcTop * 0.92, 0.38);\n"
"	vec3 dayHoriz = mix(vec3(0.60, 0.75, 0.93), tcBot, 0.50);\n"
"	// Sunset: warm orange-pink horizon + deep violet-blue upper sky.\n"
"	dayHoriz = mix(dayHoriz, vec3(1.00, 0.50, 0.24), sunsetBand);\n"
"	dayZenith = mix(dayZenith, vec3(0.15, 0.13, 0.40), sunsetBand * 0.85);\n"
"	// Night: deep dark blue (no grey overexposure).\n"
"	vec3 nightZenithM = mix(vec3(0.006, 0.010, 0.032), tcTop * 0.50, 0.45);\n"
"	vec3 nightHorizM = mix(vec3(0.020, 0.030, 0.075), tcBot * 0.50, 0.45);\n"
"	vec3 zenCol = mix(dayZenith, nightZenithM, nightMix);\n"
"	vec3 horCol = mix(dayHoriz, nightHorizM, nightMix);\n"
"\n"
"	// Physical structure over the palette (kept subtle so it adds depth\n"
"	// without washing the colours into pale haze).\n"
"	float Br = max(u_skyTop.x, 1.0e-5);\n"
"	vec3 nitrogen = vec3(0.650, 0.570, 0.475);\n"
"	vec3 Kr = Br / pow(nitrogen, vec3(4.0));\n"
"	float rayleigh = 3.0 / (8.0 * 3.14159265) * (1.0 + mu * mu);\n"
"	float e16 = exp(-pye * 16.0) + 0.1;\n"
"	float fsunDay = max(fsun.y, -0.01);\n"
"	float innerExp = exp(clamp(-((pye + fsunDay * 4.0) * e16 / 80.0) / Br, -40.0, 40.0));\n"
"	vec3 dayExt = exp(-min(innerExp * e16 * Kr / Br, vec3(60.0)))\n"
"	              * exp(-pye * exp(-pye * 8.0) * 4.0) * exp(-pye * 2.0) * 4.0;\n"
"	float dayExp = mix(1.0, 0.28, smoothstep(0.12, 0.78, fsun.y));\n"
"	vec3 phys = max(rayleigh * dayExt * vec3(0.90, 0.95, 1.05) * dayExp, vec3(0.0));\n"
"\n"
"	float horizBand = clamp(py, 0.0, 0.20) * 5.0;\n"
"	vec3 upperSky = mix(horCol, zenCol, pow(absBlend, 0.54));\n"
"	upperSky += phys * 0.22;\n"
"\n"
"	// Sunset glow around the sun (tamed Mie forward peak, g from u_skyTop.z).\n"
"	float g = u_skyTop.z;\n"
"	float miePhase = (1.0 - g * g) / pow(max(1.0 + g * g - 2.0 * g * mu, 1.0e-4), 1.5);\n"
"	float glowDay = smoothstep(-0.05, 0.25, fsun.y);\n"
"	vec3 glowCol = mix(vec3(1.0, 0.45, 0.16),\n"
"	                   mix(vec3(1.0, 0.80, 0.55), vec3(1.0, 0.94, 0.84), highSun),\n"
"	                   sunsetBand * 0.6 + highSun * 0.4);\n"
"	float broadGlow = miePhase * 0.035 * (0.30 + 0.70 * sunsetBand) * glowDay * (1.0 - absBlend * 0.55);\n"
"	float tightGlow = pow(max(mu, 0.0), 24.0) * 0.50 * glowDay;\n"
"	upperSky += glowCol * (broadGlow + tightGlow) * (1.0 - nightMix * 0.85);\n"
"\n"
"	// Below-horizon continuation toward the under-sky colour.\n"
"	vec3 underCol = mix(horCol * 0.86,\n"
"	                    BR_SRGBtoLINEAR(clamp(u_skyUnderColor.rgb, vec3(0.01), vec3(0.98))),\n"
"	                    clamp(u_skyUnderColor.a, 0.0, 1.0) * 0.55);\n"
"	vec3 mSky = py >= 0.0 ? mix(underCol, upperSky, horizBand)\n"
"	                       : mix(horCol, underCol, smoothstep(0.0, -0.35, py));\n"
"\n"
"	// Night sky detail: Milky Way band + two star populations, dimmed by\n"
"	// cloud coverage (stars hide behind the cloud deck).\n"
"	float starVis = u_skyTopColor.w * smoothstep(0.06, 0.28, py) * (1.0 - 0.75 * coverage);\n"
"	if(starVis > 0.01){\n"
"		if(u_skyWeather.w > 0.5){\n"
"			// Tilted galactic plane with fbm dust lanes (Medium+ presets).\n"
"			vec3 galN = normalize(vec3(0.42, 0.62, -0.35));\n"
"			float band = 1.0 - smoothstep(0.04, 0.40, abs(dot(pos, galN)));\n"
"			if(band > 0.01){\n"
"				float mwDust = br_sky_fbm(pos * 7.0 + vec3(4.1, 0.0, 2.7), 3.0);\n"
"				float mwFine = br_sky_fbm(pos * 18.0, 2.0);\n"
"				float mw = band * (0.30 + 0.70 * mwDust) * (0.55 + 0.45 * mwFine);\n"
"				mSky += vec3(0.52, 0.57, 0.75) * mw * 0.24 * starVis;\n"
"			}\n"
"		}\n"
"		// Sparse bright population with colour temperature + twinkle.\n"
"		vec3 starCell = floor(pos * 190.0);\n"
"		float sh = br_sky_hash(dot(starCell, vec3(12.9898, 78.233, 37.719)));\n"
"		float twinkle = 0.75 + 0.25 * sin(u_cloudParams.x * 1.8 + sh * 43.0);\n"
"		float starDot = smoothstep(0.9935, 0.9992, sh) * twinkle * starVis;\n"
"		vec3 starCol = mix(vec3(0.84, 0.90, 1.0), vec3(1.0, 0.87, 0.72),\n"
"		                   smoothstep(0.6, 0.95, br_sky_hash(sh * 71.3)));\n"
"		mSky += starCol * (starDot * 1.05);\n"
"		// Dense faint background population.\n"
"		float fh = br_sky_hash(dot(floor(pos * 420.0), vec3(39.3468, 11.135, 83.155)));\n"
"		float fineDot = smoothstep(0.9978, 0.9997, fh)\n"
"		                * (0.7 + 0.3 * sin(u_cloudParams.x * 2.6 + fh * 91.0)) * starVis;\n"
"		mSky += vec3(0.72, 0.78, 0.92) * fineDot * 0.40;\n"
"	}\n"
"\n"
"	// HDR sun: radiance well above 1 so the core saturates through ACES and\n"
"	// the inner halo crosses the bloom threshold (0.75 luma) in Composite.\n"
"	float sunAbove = smoothstep(-0.03, 0.08, fsun.y) * step(0.0, py);\n"
"	float sunDisc = smoothstep(0.9992, 0.99988, mu) * sunAbove;\n"
"	float sunGlare = pow(max(mu, 0.0), 900.0) * sunAbove;\n"
"	float sunHalo = pow(max(mu, 0.0), 32.0) * sunAbove;\n"
"	vec3 coronaTint = clamp(u_sunColor.rgb, vec3(0.55), vec3(1.0));\n"
"	vec3 sunTint = mix(vec3(1.0, 0.52, 0.26), coronaTint, smoothstep(0.0, 0.35, fsun.y));\n"
"	mSky += sunTint * (sunDisc * 9.0 + sunGlare * 4.5 + sunHalo * 0.80);\n"
"\n"
"	// Moon with day-counter phase, craters, soft terminator and halo.\n"
"	// Night-only; the cloud layers below occlude it naturally.\n"
"	vec3 mdir = normalize(u_skyMoon.xyz);\n"
"	float mmu = dot(pos, mdir);\n"
"	float moonVis = smoothstep(0.10, -0.12, fsun.y) * smoothstep(-0.02, 0.10, mdir.y) * step(0.0, py);\n"
"	if(moonVis > 0.001 && mmu > 0.9988){\n"
"		vec3 tdir = pos - mdir * mmu;\n"
"		float tlen = length(tdir);\n"
"		float sinA = sqrt(max(1.0 - mmu * mmu, 0.0));\n"
"		vec3 n = tlen > 1.0e-5 ? normalize(mdir * mmu + (tdir / tlen) * sinA) : mdir;\n"
"		vec3 mt = cross(vec3(0.0, 1.0, 0.0), mdir);\n"
"		mt = length(mt) > 1.0e-4 ? normalize(mt) : vec3(1.0, 0.0, 0.0);\n"
"		float pa = u_skyMoon.w * 6.2831853;\n"
"		vec3 Lm = normalize(mdir * cos(pa) + mt * sin(pa));\n"
"		float lit = smoothstep(-0.07, 0.12, dot(n, Lm));\n"
"		float limb = 0.60 + 0.40 * smoothstep(0.9988, 0.99995, mmu);\n"
"		float craters = 0.88 + 0.24 * br_sky_noise(n * 90.0);\n"
"		vec3 moonCol = mix(vec3(0.045, 0.055, 0.085), vec3(0.94, 0.92, 0.87), lit);\n"
"		float moonDisc = smoothstep(0.9988, 0.9996, mmu);\n"
"		mSky += moonCol * moonDisc * limb * craters * moonVis;\n"
"		mSky += vec3(0.62, 0.70, 0.90) * pow(max(mmu, 0.0), 160.0) * 0.30 * moonVis;\n"
"	}\n"
"\n"
"	// ---- Dynamic clouds (Stage E): structure follows robobo1221's\n"
"	// volumetric clouds - OD raymarch with front-to-back transmittance,\n"
"	// light march toward the sun, powder effect, HG phase and the a/b/c\n"
"	// multi-scatter octaves (scalar-only). Tiered steps keep it playable:\n"
"	// Low3/1, Medium5/2, High6/3 (march/light samples).\n"
"	float horizonFade = smoothstep(0.015, 0.14, pye);\n"
"	if(horizonFade > 0.002 && py > 0.012){\n"
"		float q = u_skyWeather.w;\n"
"		float oct = q < 0.5 ? 3.0 : (q < 1.5 ? 4.0 : 5.0);\n"
"		float stepsF = q < 0.5 ? 3.0 : (q < 1.5 ? 5.0 : 6.0);\n"
"		float lightF = q < 0.5 ? 1.0 : (q < 1.5 ? 2.0 : 3.0);\n"
"		float balance = clamp(u_skyCloudBot.a, 0.0, 0.9);\n"
"		float sunUp = smoothstep(-0.08, 0.35, fsun.y);\n"
"		float clock = u_cloudParams.x;\n"
"		vec2 wind = u_skyWeather.xy;\n"
"\n"
"		// Cloud colours: direct sun channel (litCol) + sky-ambient channel\n"
"		// (shadowCol) - timecycle hue, rain/fog balance, night conversion.\n"
"		vec3 tcLit = BR_SRGBtoLINEAR(clamp(u_skyCloudTop.rgb, vec3(0.0), vec3(1.0)));\n"
"		vec3 tcBase = BR_SRGBtoLINEAR(clamp(u_skyCloudBot.rgb, vec3(0.0), vec3(1.0)));\n"
"		float tcLitLum = max(dot(tcLit, vec3(0.2126, 0.7152, 0.0722)), 0.05);\n"
"		float tcBaseLum = max(dot(tcBase, vec3(0.2126, 0.7152, 0.0722)), 0.05);\n"
"		vec3 shadowCol = mix(vec3(0.30, 0.37, 0.50), vec3(0.15, 0.18, 0.25), rain);\n"
"		shadowCol *= mix(vec3(1.0), tcBase / tcBaseLum, 0.30);\n"
"		shadowCol *= 1.0 - 0.55 * balance;\n"
"		shadowCol = mix(shadowCol, shadowCol * vec3(1.12, 0.88, 0.78), sunsetBand * 0.55);\n"
"		vec3 litCol = mix(vec3(1.0, 1.0, 1.02), sunTint, 0.20 + 0.55 * sunsetBand);\n"
"		litCol *= mix(vec3(1.0), tcLit / tcLitLum, 0.30);\n"
"		litCol *= (0.88 + 0.30 * highSun) * (1.0 - 0.40 * balance);\n"
"		shadowCol = mix(shadowCol, vec3(0.030, 0.038, 0.062), nightMix * 0.85);\n"
"		litCol = mix(litCol, vec3(0.10, 0.12, 0.18), nightMix * 0.90);\n"
"\n"
"		// Shared domain-warp field (slowly evolving with time) + a very\n"
"		// low-frequency procedural weather patch (his noisetex local\n"
"		// coverage, done without textures): dense regions and breaks.\n"
"		vec3 wq = pos * 3.1 + vec3(0.0, clock * 0.11, 0.0);\n"
"		vec3 warp = vec3(br_sky_noise(wq), br_sky_noise(wq + 17.31),\n"
"		                 br_sky_noise(wq + 43.7)) - vec3(0.5);\n"
"		float weatherPatch = br_sky_noise(pos * 1.3 + vec3(clock * 0.008, 0.0, 7.7));\n"
"		float cumCov = clamp(u_cloudParams.z + 0.10 * rain + (weatherPatch - 0.5) * 0.36,\n"
"		                     0.42, 0.97);\n"
"		float edge = 1.0 - cumCov + 0.07;\n"
"		vec2 adv = wind * 5.0;\n"
"\n"
"		// Heavy overcast leaden wash (rain/thunder ceiling) behind the deck.\n"
"		float lead = smoothstep(0.60, 1.0, coverage + 0.55 * rain);\n"
"		if(lead > 0.002){\n"
"			vec3 leadCol = mix(shadowCol * 1.35, litCol * 0.80, 0.45);\n"
"			mSky = mix(mSky, leadCol, lead * horizonFade * 0.85);\n"
"		}\n"
"\n"
"		// Cirrus veil: high, fast, always present even on sunny days.\n"
"		float cirrusCov = clamp(u_cloudParams.y + 0.06 * (1.0 - coverage), 0.46, 0.75);\n"
"		vec3 cirP = vec3(pos.x * 6.5, pos.y * 15.0, pos.z * 6.5)\n"
"		          + vec3(wind.x, 0.0, wind.y) * 12.0 + warp * 1.6\n"
"		          + vec3(0.0, 0.0, clock * 0.20);\n"
"		float cf = br_sky_fbm(cirP, max(oct - 1.0, 3.0));\n"
"		float cirA = smoothstep(1.0 - cirrusCov, 1.0 - cirrusCov + 0.30, cf) * 0.48;\n"
"		cirA *= horizonFade * (1.0 - 0.55 * rain) * (1.0 - nightMix * 0.35);\n"
"		vec3 cirCol = mix(litCol, sunTint, sunsetBand * 0.65) * (1.0 - 0.30 * balance);\n"
"		mSky = mix(mSky, cirCol, clamp(cirA, 0.0, 0.75));\n"
"\n"
"		// ---- Volumetric raymarch through the slab (his main loop):\n"
"		// front-to-back transmittance, per-step scattering integral.\n"
"		float dy = max(py, 0.02);\n"
"		float t0 = 1.0 / dy;\n"
"		float t1 = 2.2 / dy;\n"
"		float rayLen = (t1 - t0) / stepsF;\n"
"		float odScale = 3.2;\n"
"		// Fixed midpoint start: a random per-pixel hash dither caused\n		// visible salt-and-pepper grain with few march steps (no TAA).\n"
"		float t = t0 + rayLen * 0.5;\n"
"		float transmittance = 1.0;\n"
"		float directSum = 0.0;\n"
"		float ambientSum = 0.0;\n"
"		float lightStepLen = 1.2 / lightF;\n"
"		float phaseG = 0.55;\n"
"\n"
"		for(int i = 0; i < 6; i++){\n"
"			if(float(i) >= stepsF)\n"
"				break;\n"
"			vec3 P = pos * t;\n"
"			t += rayLen;\n"
"			float od = br_sky_cloudOD(P, edge, oct, adv, warp) * rayLen * odScale;\n"
"			if(od <= 0.001)\n"
"				continue;\n"
"\n"
"			// Sun transmittance via a short light march (tiered samples).\n"
"			float lightDepth = br_sky_lightDepth(P, fsun, lightStepLen, lightF,\n"
"			                                     edge, oct, adv, warp, odScale);\n"
"			// Powder effect (his calculatePowderEffect with the vDotL mix).\n"
"			float powder = 1.0 - exp(-od * 2.0);\n"
"			powder = mix(powder, 1.0, mu * 0.5 + 0.5);\n"
"\n"
"			// Scattering integral over the step.\n"
"			float stepTrans = exp(-od);\n"
"			float scatterCoeff = 1.0 - stepTrans;\n"
"			// Multi-scatter octaves (a/b/c): phase flattens, transmittance\n"
"			// relaxes and energy decays each octave - no extra noise.\n"
"			for(int m = 0; m < 3; m++){\n"
"				float fm = float(m);\n"
"				float an = pow(0.5, fm);\n"
"				float bn = pow(0.15, fm);\n"
"				float cn = pow(0.85, fm);\n"
"				float phase = br_sky_hg(mu * cn, phaseG);\n"
"				directSum += scatterCoeff * powder * phase\n"
"				             * exp(-lightDepth * bn) * transmittance * an;\n"
"			}\n"
"			// Sky-ambient scattering: tops catch more of the sky dome.\n"
"			float hStep = clamp((P.y - 1.0) * (1.0 / 1.2), 0.0, 1.0);\n"
"			ambientSum += scatterCoeff * transmittance * (0.35 + 0.65 * hStep) * 1.75;\n"
"\n"
"			transmittance *= stepTrans;\n"
"			if(transmittance < 0.01)\n"
"				break;\n"
"		}\n"
"\n"
"		// Composite (his endResult = backGround * transmittance + scattering).\n"
"		float accA = (1.0 - transmittance) * horizonFade;\n"
"		vec3 scatterCol = directSum * litCol + ambientSum * shadowCol * 0.55;\n"
"		mSky = mSky * (1.0 - accA) + scatterCol * horizonFade;\n"
"	}\n"
"\n"
"	// Dither against banding, then the shared scene tonemap (ACES + grade)\n"
"	// so the sky lands in the same display space as the world shaders.\n"
"	// Banding dither removed: at pos*256 it was a per-pixel noise that\n	// read as fine grain on the smooth sky (no TAA to average it out).\n"
"	float wp = u_skyTop.w > 0.5 ? u_skyTop.w : 4.0;\n"
"	vec3 ldr = BR_TonemapAces(max(mSky, vec3(0.0)), wp, 2.2);\n"
"\n"
"	// Seamless horizon: converge to the exact u_fogColor the distant geometry\n"
"	// and water reach at the far plane; the band widens with fogginess.\n"
"	float fogW = clamp(u_atmosphere.z, 0.0, 1.0);\n"
"	float hazeTop = mix(0.045, 0.22, fogW);\n"
"	float horizonHaze = 1.0 - smoothstep(0.0, hazeTop, abs(py));\n"
"	horizonHaze = pow(horizonHaze, mix(1.7, 1.0, fogW));\n"
"	ldr = mix(ldr, u_fogColor.rgb, horizonHaze);\n"
"\n"
"	// Lightning flash parity with the frame background flash.\n"
"	ldr = mix(ldr, vec3(1.0), clamp(u_cloudParams.w, 0.0, 1.0) * 0.85);\n"
"\n"
"	FRAGCOLOR(vec4(clamp(ldr, 0.0, 1.0), 1.0));\n"
"}\n"
"\n";

static void
SkyDomeProcRenderCB(rw::Atomic *atomic, rw::gl3::InstanceDataHeader *header)
{
	using namespace rw;
	using namespace rw::gl3;

	setWorldMatrix(atomic->getFrame()->getLTM());
	lightingCB(atomic);
	setupVertexInput(header);

	s_skyDomeProcShader->use();

	float topR = CTimeCycle::GetSkyTopRed() / 255.0f;
	float topG = CTimeCycle::GetSkyTopGreen() / 255.0f;
	float topB = CTimeCycle::GetSkyTopBlue() / 255.0f;
	float botR = CTimeCycle::GetSkyBottomRed() / 255.0f;
	float botG = CTimeCycle::GetSkyBottomGreen() / 255.0f;
	float botB = CTimeCycle::GetSkyBottomBlue() / 255.0f;
	float sunR = CTimeCycle::GetSunCoronaRed() / 255.0f;
	float sunG = CTimeCycle::GetSunCoronaGreen() / 255.0f;
	float sunB = CTimeCycle::GetSunCoronaBlue() / 255.0f;
	int curHour = CClock::GetHours();
#ifdef ANDROID
	float starFactor = (curHour <= 4 || curHour > 22) ? 1.0f : 0.0f;
#else
	float starFactor = (curHour <= 4 || curHour > 22) ? 1.0f : (curHour == 5 || curHour == 22 ? 0.45f : 0.0f);
#endif

	CVector sunV = CTimeCycle::m_VectorToSun[CTimeCycle::m_CurrentStoredValue];
	float sunVis = sunV.z > -0.15f ? Clamp((sunV.z + 0.15f) / 0.45f, 0.0f, 1.0f) : 0.0f;
	float tSec = (float)(CTimer::GetTimeInMilliseconds() % 1000000u) * 0.001f;
	float weatherCloud = Clamp(CWeather::CloudCoverage, 0.0f, 1.0f);
	// Stage D audit fix: reVC keeps CloudCoverage = 0.0 through SUNNY /
	// EXTRA_SUNNY (the dominant weather), so the sunny floor itself must
	// already carry readable clouds; coverage then builds the deck up to
	// a heavy overcast for CLOUDY/RAINY.
	float cirrusCov = Clamp(0.48f + 0.18f * weatherCloud, 0.48f, 0.72f);
	float cumulusCov = Clamp(0.44f + 0.40f * weatherCloud, 0.44f, 0.84f);
	// SkyboxDynamicClouds.fs scattering with tamed Mie forward peak (g=0.74) so sunset sky does not white-out
	float uScat[4] = { 0.0025f, 0.00024f, 0.74f, 4.0f };
	float uTopCol[4] = { topR, topG, topB, starFactor };
	float uBot[4] = { botR, botG, botB, 0.0f };
	float uSunCol[4] = { sunR, sunG, sunB, 1.0f };
	// Swizzle GTA Z-up sun vector into SkyboxDynamicClouds Y-up convention: (x, z, y)
	float uSunDir[4] = { sunV.x, sunV.z, sunV.y, sunVis };
	// w: lightning flash (parity with the white frame background flash)
	float lightning = CWeather::LightningFlash ? 1.0f : 0.0f;
	float uCloud[4] = { tSec * 0.035f, cirrusCov, cumulusCov, lightning };

	// Stage B: bounded circular wind drift from CWeather::Wind (the shader
	// adds a per-layer parallax), rain, GraphicsPresets cloud quality tier,
	// timecycle Fluffy colours + SA-style rain/fog balance, moon direction
	// and day-counter-driven phase on the 29.53-day cycle.
	static float s_windPhase = 0.0f;
	static float s_windRadius = 0.0f;
	static int s_moonDays = -1;
	static int s_lastHours = -1;
	if(s_moonDays < 0){
		s_moonDays = (int)((long long)std::time(nullptr) / 86400LL);
		s_lastHours = CClock::GetHours();
	}
	int hrsNow = CClock::GetHours();
	if(hrsNow < s_lastHours) // day rollover (23 -> 0) advances the lunar cycle
		s_moonDays++;
	s_lastHours = hrsNow;
	s_windPhase += CTimer::GetTimeStepFix() * 0.021f;
	float windTarget = Clamp(CWeather::Wind, 0.0f, 1.5f);
	s_windRadius += (windTarget - s_windRadius) * Clamp(CTimer::GetTimeStepFix() * 0.05f, 0.0f, 1.0f);
	float uWeather[4] = {
		std::cos(s_windPhase) * s_windRadius * 0.9f,
		std::sin(s_windPhase) * s_windRadius * 0.9f,
		Clamp(CWeather::Rain, 0.0f, 1.0f),
		s_probePassLowTier
			? (float)graphicspresets::QUALITY_LOW
			: (float)graphicspresets::EffectiveQualityTier(
				FrontEndMenuManager.m_PrefsMobileGraphics, graphicspresets::QUALITY_HIGH)
	};
	float balance = Clamp(0.55f * CWeather::Foggyness + 0.62f * CWeather::Rain
	                     + 0.20f * Max(CWeather::CloudCoverage - 0.7f, 0.0f),
	                     0.0f, 0.85f);
	float uCloudTop[4] = { CTimeCycle::GetFluffyCloudsTopRed() / 255.0f,
	                       CTimeCycle::GetFluffyCloudsTopGreen() / 255.0f,
	                       CTimeCycle::GetFluffyCloudsTopBlue() / 255.0f, 0.0f };
	float uCloudBot[4] = { CTimeCycle::GetFluffyCloudsBottomRed() / 255.0f,
	                       CTimeCycle::GetFluffyCloudsBottomGreen() / 255.0f,
	                       CTimeCycle::GetFluffyCloudsBottomBlue() / 255.0f,
	                       balance };
	CVector moonV(0.0f, -100.0f, 15.0f); // SA moon offset, swizzled like the sun
	moonV.Normalise();
	float moonPhase = std::fmod(s_moonDays / 29.530588f + 0.35f, 1.0f);
	float uMoon[4] = { moonV.x, moonV.z, moonV.y, moonPhase };

	if(s_uSkyTopLoc >= 0) glUniform4fv(s_uSkyTopLoc, 1, uScat);
	if(s_uSkyTopColorLoc >= 0) glUniform4fv(s_uSkyTopColorLoc, 1, uTopCol);
	if(s_uSkyHorizonLoc >= 0) glUniform4fv(s_uSkyHorizonLoc, 1, uBot);
	if(s_uSunColorLoc >= 0) glUniform4fv(s_uSunColorLoc, 1, uSunCol);
	if(s_uSunDirLoc >= 0) glUniform4fv(s_uSunDirLoc, 1, uSunDir);
	if(s_uCloudParamsLoc >= 0) glUniform4fv(s_uCloudParamsLoc, 1, uCloud);
	if(s_uSkyWeatherLoc >= 0) glUniform4fv(s_uSkyWeatherLoc, 1, uWeather);
	if(s_uSkyCloudTopLoc >= 0) glUniform4fv(s_uSkyCloudTopLoc, 1, uCloudTop);
	if(s_uSkyCloudBotLoc >= 0) glUniform4fv(s_uSkyCloudBotLoc, 1, uCloudBot);
	if(s_uSkyMoonLoc >= 0) glUniform4fv(s_uSkyMoonLoc, 1, uMoon);

	InstanceData *inst = header->inst;
	for(rw::uint32 i = 0; i < header->numMeshes; i++){
		rw::SetRenderState(VERTEXALPHA, FALSE);
		flushCache();
		drawInst(header, inst);
		inst++;
	}
	teardownVertexInput(header);
}

static void
EnsureSkyDomeProcShader(void)
{
	if(s_skyDomeProcShader != nil || s_skyDomeProcShaderTried)
		return;
	s_skyDomeProcShaderTried = true;
	const char *vs[] = { rw::gl3::shaderDecl, rw::gl3::header_vert_src, s_skyDomeVertSrc, nil };
	const char *fs[] = { rw::gl3::shaderDecl, rw::gl3::header_frag_src, s_skyDomeFragSrc, nil };
	s_skyDomeProcShader = rw::gl3::Shader::create(vs, fs);
	if(s_skyDomeProcShader){
		s_uSkyTopLoc = glGetUniformLocation(s_skyDomeProcShader->program, "u_skyTop");
		s_uSkyTopColorLoc = glGetUniformLocation(s_skyDomeProcShader->program, "u_skyTopColor");
		s_uSkyHorizonLoc = glGetUniformLocation(s_skyDomeProcShader->program, "u_skyHorizon");
		s_uSunColorLoc = glGetUniformLocation(s_skyDomeProcShader->program, "u_sunColor");
		s_uSunDirLoc = glGetUniformLocation(s_skyDomeProcShader->program, "u_skySunDir");
		s_uCloudParamsLoc = glGetUniformLocation(s_skyDomeProcShader->program, "u_cloudParams");
		s_uSkyWeatherLoc = glGetUniformLocation(s_skyDomeProcShader->program, "u_skyWeather");
		s_uSkyCloudTopLoc = glGetUniformLocation(s_skyDomeProcShader->program, "u_skyCloudTop");
		s_uSkyCloudBotLoc = glGetUniformLocation(s_skyDomeProcShader->program, "u_skyCloudBot");
		s_uSkyMoonLoc = glGetUniformLocation(s_skyDomeProcShader->program, "u_skyMoon");
		s_skyDomeProcPipe = rw::gl3::ObjPipeline::create();
		s_skyDomeProcPipe->instanceCB = rw::gl3::defaultInstanceCB;
		s_skyDomeProcPipe->uninstanceCB = rw::gl3::defaultUninstanceCB;
		s_skyDomeProcPipe->renderCB = SkyDomeProcRenderCB;
	}
}
#endif

static void
ResetEntry(SkyModelEntry &e)
{
	e.slot = -1;
	e.atomic = nil;
	e.frame = nil;
	e.normScale = 1.0f;
	e.openBottom = false;
	e.prepared = false;
	e.loadAttempted = false;
	e.hasModelRef = false;
	e.hasSrcLTM = false;
}

static void
DestroyEntryFrame(SkyModelEntry &e)
{
#ifdef LIBRW
	const bool rwAlive = (rw::engine != nil);
#else
	const bool rwAlive = true;
#endif
	if(rwAlive){
		if(e.atomic && e.frame){
			RpAtomicSetFrame(e.atomic, nil);
		}
		if(e.frame){
			RwFrameDestroy(e.frame);
		}
		if(e.atomic){
#ifdef LIBRW
			e.atomic->pipeline = nil;
#endif
			RpAtomicDestroy(e.atomic);
		}
	}
	e.frame = nil;
	e.atomic = nil;
	if(e.hasModelRef){
		if(e.slot >= 0 && e.slot < MODELINFOSIZE){
			CBaseModelInfo *mi = CModelInfo::GetModelInfo(e.slot);
			if(mi)
				mi->RemoveRef();
		}
		e.hasModelRef = false;
	}
	e.prepared = false;
	e.loadAttempted = false;
}

static int32
FindOrRegisterModel(const SkyModelSpec &spec, int32 &nextFreeSlot)
{
	int32 existingSlot = -1;
	if(CModelInfo::GetModelInfo(spec.modelName, &existingSlot) != nil && existingSlot >= 0)
		return existingSlot;

#ifdef CUSTOM_MODELS
	if(!CCustomModels::HasModelFile(spec.modelName))
		return -1;
#else
	return -1;
#endif

	while(nextFreeSlot < MODELINFOSIZE && CModelInfo::GetModelInfo(nextFreeSlot) != nil)
		nextFreeSlot++;
	if(nextFreeSlot >= MODELINFOSIZE || !CModelInfo::CanAddSimpleModel())
		return -1;

	const char *txdToUse = spec.txdName;
#ifdef CUSTOM_MODELS
	bool paired = CCustomModels::PairedImageTxd(spec.modelName) >= 0;
	if(paired)
		txdToUse = spec.modelName;
#endif
	if(CTxdStore::FindTxdSlot(txdToUse) == -1 && !CTxdStore::HasFreeCustomSlot())
		return -1;

	CSimpleModelInfo *mi = CModelInfo::AddSimpleModel(nextFreeSlot);
	if(mi == nil)
		return -1;
	mi->SetModelName(spec.modelName);
	mi->SetTexDictionary(txdToUse);
#ifdef CUSTOM_MODELS
	if(paired && strcasecmp(spec.modelName, spec.txdName) != 0 &&
	   (CTxdStore::FindTxdSlot(spec.txdName) >= 0 || CCustomModels::HasImageTxd(spec.txdName))){
		int parentSlot = CTxdStore::FindTxdSlot(spec.txdName);
		if(parentSlot == -1 && CTxdStore::HasFreeCustomSlot())
			parentSlot = CTxdStore::AddTxdSlot(spec.txdName);
		if(parentSlot >= 0)
			CTxdStore::SetTxdParent(mi->GetTxdSlot(), parentSlot);
	}
#endif
	mi->SetNumAtomics(1);
	float dists[3] = { spec.drawDist, spec.drawDist, spec.drawDist };
	mi->SetLodDistances(dists);
	mi->m_alpha = 255;
	mi->m_noFade = true;
	mi->m_ignoreLight = true;
	mi->SetColModel(&CTempColModels::ms_colModelBBox);
	REVC_LOG_INFO("CustomSky: auto-registered %s (TXD %s) at slot %d",
		spec.modelName, txdToUse, nextFreeSlot);
	return nextFreeSlot++;
}

static RpMaterial*
NormalizeSkyMaterialCB(RpMaterial *mat, void *data)
{
	RwUInt8 alpha = (RwUInt8)(uintptr)data;
	RwRGBA col = { 255, 255, 255, alpha };
	RpMaterialSetColor(mat, &col);
	RwSurfaceProperties surf = { 1.0f, 0.0f, 1.0f };
	RpMaterialSetSurfaceProperties(mat, &surf);
	if(mat->texture){
		// CLAMP, not WRAP: panoramic sky textures must not bleed the
		// opposite edge across mesh-face seams.
		RwTextureSetAddressing(mat->texture, rwTEXTUREADDRESSCLAMP);
		RwTextureSetFilterMode(mat->texture, rwFILTERLINEAR);
	}
	return mat;
}

static RpAtomic*
FindFirstClumpAtomicCB(RpAtomic *atomic, void *data)
{
	RpAtomic **out = (RpAtomic**)data;
	if(*out == nil)
		*out = atomic;
	return atomic;
}

static bool
IsSlotStreamable(int32 slot)
{
	if(slot < 0 || slot >= MODELINFOSIZE)
		return false;
	CBaseModelInfo *mi = CModelInfo::GetModelInfo(slot);
	if(mi == nil)
		return false;
	if(mi->GetRwObject() != nil)
		return true;
	if(CStreaming::IsObjectInCdImage(slot))
		return true;
#ifdef CUSTOM_MODELS
	if(CCustomModels::CanServe(slot))
		return true;
#endif
	return false;
}

static int32
EnsureAuxTxdLoaded(const char *txdName)
{
	int32 slot = CTxdStore::FindTxdSlot(txdName);
#ifdef CUSTOM_MODELS
	if(slot == -1 && CCustomModels::HasImageTxd(txdName) && CTxdStore::HasFreeCustomSlot())
		slot = CTxdStore::AddTxdSlot(txdName);
#endif
	if(slot < 0)
		return -1;
	TxdDef *def = CTxdStore::GetSlot(slot);
	if(def && def->texDict == nil){
		bool canLoad = CStreaming::IsObjectInCdImage(slot + STREAM_OFFSET_TXD);
#ifdef CUSTOM_MODELS
		if(!canLoad && CCustomModels::CanServe(slot + STREAM_OFFSET_TXD))
			canLoad = true;
#endif
		if(canLoad){
			CStreaming::RequestTxd(slot, STREAMFLAGS_DEPENDENCY | STREAMFLAGS_KEEP_IN_MEMORY | STREAMFLAGS_DONT_REMOVE);
			CStreaming::LoadAllRequestedModels(false);
		}
	}
	return (def && def->texDict != nil) ? slot : -1;
}

static bool
HasValidRaster(RwTexture *t)
{
#ifdef LIBRW
	return t != nil && t->raster != nil && t->raster->width > 0 && t->raster->height > 0;
#else
	return t != nil && RwTextureGetRaster(t) != nil;
#endif
}

static bool
ContainsCI(const char *hay, const char *needle)
{
	if(hay == nil || needle == nil || needle[0] == '\0')
		return false;
	for(const char *p = hay; *p != '\0'; p++){
		const char *a = p;
		const char *b = needle;
		while(*a != '\0' && *b != '\0'){
			unsigned char ca = (unsigned char)*a;
			unsigned char cb = (unsigned char)*b;
			if(ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
			if(cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
			if(ca != cb)
				break;
			a++;
			b++;
		}
		if(*b == '\0')
			return true;
	}
	return false;
}

static RwTexture*
FindFallbackSkyTextureInSlot(int32 txdSlot, const char *modelName, const char *matTexName, bool dedicatedSkyTxd)
{
	if(txdSlot < 0)
		return nil;
	TxdDef *def = CTxdStore::GetSlot(txdSlot);
	if(def == nil || def->texDict == nil)
		return nil;
#ifdef LIBRW
	const bool wantNight = ContainsCI(modelName, "night");
	const bool wantRasv  = ContainsCI(modelName, "rasv");
	const bool wantZak   = ContainsCI(modelName, "zak");
	const bool wantDay   = ContainsCI(modelName, "day");

	if(matTexName != nil && matTexName[0] != '\0'){
		rw::Texture *byMat = def->texDict->find(matTexName);
		if(HasValidRaster(byMat))
			return byMat;
	}
	if(modelName != nil && modelName[0] != '\0'){
		rw::Texture *exact = def->texDict->find(modelName);
		if(HasValidRaster(exact))
			return exact;
	}
	rw::Texture *first = nil;
	FORLIST(lnk, def->texDict->textures){
		rw::Texture *t = rw::Texture::fromDict(lnk);
		if(!HasValidRaster(t))
			continue;
		if(first == nil)
			first = t;
		const bool isSkyNamed = ContainsCI(t->name, "sky") || dedicatedSkyTxd;
		if(!isSkyNamed)
			continue;
		if(wantNight && (ContainsCI(t->name, "night") || ContainsCI(t->name, "brsky")))
			return t;
		if(wantRasv && (ContainsCI(t->name, "rasv") || ContainsCI(t->name, "dawn") || ContainsCI(t->name, "morn")))
			return t;
		if(wantZak && (ContainsCI(t->name, "zak") || ContainsCI(t->name, "dusk") || ContainsCI(t->name, "even")))
			return t;
		if(wantDay && ContainsCI(t->name, "day"))
			return t;
	}
	return dedicatedSkyTxd ? first : nil;
#else
	(void)modelName;
	(void)matTexName;
	(void)dedicatedSkyTxd;
	return nil;
#endif
}

static bool
PrepareSkyEntry(SkyModelEntry &e, bool isSkyDome)
{
	if(e.prepared)
		return e.atomic != nil;
	if(e.loadAttempted || e.slot < 0)
		return false;
	e.loadAttempted = true;
	if(!IsSlotStreamable(e.slot))
		return false;

	CBaseModelInfo *mi = CModelInfo::GetModelInfo(e.slot);
	if(mi == nil)
		return false;

	const int32 brskySlot = EnsureAuxTxdLoaded("brsky");
	const int32 ripSlot   = EnsureAuxTxdLoaded("rip");
	const int32 domeSlot  = EnsureAuxTxdLoaded("SkyDome");
	const int32 modelTxd  = mi->GetTxdSlot();
	if(!isSkyDome){
		if(ripSlot >= 0 && brskySlot >= 0 && ripSlot != brskySlot &&
		   CTxdStore::GetParentTxdSlot(ripSlot) == -1 && CTxdStore::GetParentTxdSlot(brskySlot) != ripSlot)
			CTxdStore::SetTxdParent(ripSlot, brskySlot);
		if(modelTxd >= 0 && CTxdStore::GetParentTxdSlot(modelTxd) == -1){
			if(ripSlot >= 0 && ripSlot != modelTxd)
				CTxdStore::SetTxdParent(modelTxd, ripSlot);
			else if(brskySlot >= 0 && brskySlot != modelTxd)
				CTxdStore::SetTxdParent(modelTxd, brskySlot);
		}
	}else if(modelTxd >= 0 && domeSlot >= 0 && modelTxd != domeSlot &&
	         CTxdStore::GetParentTxdSlot(modelTxd) == -1){
		CTxdStore::SetTxdParent(modelTxd, domeSlot);
	}

	if(mi->GetRwObject() == nil){
		CStreaming::RequestModel(e.slot, STREAMFLAGS_DEPENDENCY | STREAMFLAGS_KEEP_IN_MEMORY | STREAMFLAGS_DONT_REMOVE);
		CStreaming::LoadAllRequestedModels(false);
	}
	RwObject *rwObj = mi->GetRwObject();
	if(rwObj == nil)
		return false;

	RpAtomic *srcAtomic = nil;
	if(RwObjectGetType(rwObj) == rpATOMIC){
		srcAtomic = (RpAtomic*)rwObj;
	}else if(RwObjectGetType(rwObj) == rpCLUMP){
		RpClumpForAllAtomics((RpClump*)rwObj, FindFirstClumpAtomicCB, &srcAtomic);
	}
	if(srcAtomic == nil || RpAtomicGetGeometry(srcAtomic) == nil)
		return false;

	e.atomic = RpAtomicClone(srcAtomic);
	if(e.atomic == nil)
		return false;
	mi->AddRef();
	e.hasModelRef = true;

	// Keep the source atomic's frame transform: the clone gets a fresh
	// identity frame below, which would otherwise discard it.
	e.hasSrcLTM = false;
	RwFrame *srcFrame = RpAtomicGetFrame(srcAtomic);
	if(srcFrame){
		e.srcLTM = *RwFrameGetMatrix(srcFrame);
		e.hasSrcLTM = true;
	}

	e.frame = RwFrameCreate();
	RpAtomicSetFrame(e.atomic, e.frame);
#ifdef LIBRW
	e.atomic->pipeline = nil;
#endif

	bool hasAnyTexture = false;
	RpGeometry *geom = RpAtomicGetGeometry(e.atomic);
	if(geom){
		uint32 flags = RpGeometryGetFlags(geom);
		// Keep rpGEOMETRYLIGHT enabled so SetFullAmbient() + DeActivateDirectional()
		// supplies pure white (1,1,1) ambient in both GL3 and D3D9 without dark prelight.
		flags &= ~rpGEOMETRYPRELIT;
		flags |= rpGEOMETRYLIGHT | rpGEOMETRYMODULATEMATERIALCOLOR;
		RpGeometrySetFlags(geom, flags);

		const int32 nMat = RpGeometryGetNumMaterials(geom);
		for(int32 miIdx = 0; miIdx < nMat; miIdx++){
			RpMaterial *mat = RpGeometryGetMaterial(geom, miIdx);
			if(mat == nil)
				continue;
			if(!HasValidRaster(mat->texture)){
				const char *wantedTex = nil;
#ifdef LIBRW
				if(mat->texture != nil && mat->texture->name[0] != '\0')
					wantedTex = mat->texture->name;
#endif
				if(isSkyDome){
					const int32 domeAux[2] = { modelTxd, domeSlot };
					for(int s = 0; s < 2 && !HasValidRaster(mat->texture); s++){
						RwTexture *fb = FindFallbackSkyTextureInSlot(domeAux[s], mi->GetModelName(), wantedTex, true);
						if(fb)
							RpMaterialSetTexture(mat, fb);
					}
				}else{
					const int32 boxAux[3] = { modelTxd, brskySlot, ripSlot };
					const bool boxDedicated[3] = {
						(modelTxd >= 0 && modelTxd != ripSlot),
						true,
						false
					};
					for(int s = 0; s < 3 && !HasValidRaster(mat->texture); s++){
						RwTexture *fb = FindFallbackSkyTextureInSlot(boxAux[s], mi->GetModelName(), wantedTex, boxDedicated[s]);
						if(fb)
							RpMaterialSetTexture(mat, fb);
					}
				}
			}
			if(HasValidRaster(mat->texture))
				hasAnyTexture = true;
		}
		RpGeometryForAllMaterials(geom, NormalizeSkyMaterialCB, (void*)(uintptr)255);

		RpMorphTarget *mt = RpGeometryGetMorphTarget(geom, 0);
		if(mt){
			RwSphere bs = mt->boundingSphere;
			RwV3d *verts = RpMorphTargetGetVertices(mt);
			int32 nVerts = RpGeometryGetNumVertices(geom);
			bool openBottom = false;
			if(verts && nVerts > 0 && bs.radius > 1.0e-3f){
				float minZ = verts[0].z;
				float maxZ = verts[0].z;
				for(int32 vi = 1; vi < nVerts; vi++){
					if(verts[vi].z < minZ) minZ = verts[vi].z;
					if(verts[vi].z > maxZ) maxZ = verts[vi].z;
				}
				// Detect the hemisphere in the ORIGINAL model space first.
				openBottom = (maxZ > 0.25f * bs.radius) && (minZ > -0.25f * bs.radius);

				// Recenter so the normalized shell surrounds the camera
				// symmetrically: an off-center bounding sphere used to leave
				// one wall close (perspective smear) and the far one distant.
				// Keep z for open hemispheres - their z=0 plane is the horizon.
				float cz = openBottom ? 0.0f : bs.center.z;
				if(bs.center.x != 0.0f || bs.center.y != 0.0f || cz != 0.0f){
					for(int32 vi = 0; vi < nVerts; vi++){
						verts[vi].x -= bs.center.x;
						verts[vi].y -= bs.center.y;
						verts[vi].z -= cz;
					}
					bs.center.x = 0.0f;
					bs.center.y = 0.0f;
					bs.center.z = cz;
					RpMorphTargetSetBoundingSphere(mt, &bs);
				}
			}
			e.openBottom = openBottom;
			float centerLen = std::sqrt(bs.center.x * bs.center.x +
			                            bs.center.y * bs.center.y +
			                            bs.center.z * bs.center.z);
			e.normScale = customsky::ComputeNormalizedSkyScale(centerLen, bs.radius, 50.0f);
			if(e.hasSrcLTM){
				// Fold the source node's uniform scale into normScale so the
				// final shell still reaches extent 50.
				float sx = e.srcLTM.right.x, sy = e.srcLTM.right.y, sz = e.srcLTM.right.z;
				float srcScale = std::sqrt(sx*sx + sy*sy + sz*sz);
				if(srcScale > 1.0e-6f)
					e.normScale /= srcScale;
			}
		}
	}

#ifdef RW_GL3
	if(isSkyDome){
		s_skyDomeUseProcedural = false;
		// Always bind SkyboxDynamicClouds procedural pipeline on BR_SkyDome (#NewSkyDome)
		// so dynamic sky & clouds render cleanly day and night even without static textures.
		EnsureSkyDomeProcShader();
		if(s_skyDomeProcPipe != nil){
			e.atomic->pipeline = s_skyDomeProcPipe;
			s_skyDomeUseProcedural = true;
		}
	}
#else
	(void)isSkyDome;
#endif

	if(!hasAnyTexture && !isSkyDome){
		DestroyEntryFrame(e);
		e.loadAttempted = true;
		return false;
	}

	e.prepared = true;
	return true;
}

// Stage C: procedural sphere fallback so the shader sky is always active
// even when the BR_SkyDome DFF/TXD assets are absent from the build.
// Code-built UV sphere centred on the camera; the direction-based dome
// shader works straight from vertex positions and needs no textures.
static bool
PrepareProceduralSkyDome(SkyModelEntry &e)
{
	if(e.atomic != nil)
		return true;
	if(s_procDomeTried)
		return false;
	s_procDomeTried = true;

	const int32 kSeg = 32;   // longitude segments
	const int32 kRing = 16;  // latitude bands
	const float kRadius = 100.0f;
	const int32 numVerts = (kRing + 1) * (kSeg + 1);
	const int32 numTris = kRing * kSeg * 2;

	RpGeometry *geom = RpGeometryCreate(numVerts, numTris,
		rpGEOMETRYLIGHT | rpGEOMETRYMODULATEMATERIALCOLOR);
	if(geom == nil)
		return false;
	RpMaterial *mat = RpMaterialCreate();
	if(mat == nil){
		RpGeometryDestroy(geom);
		return false;
	}
	RwRGBA white = { 255, 255, 255, 255 };
	RpMaterialSetColor(mat, &white);

	// UV sphere in GTA Z-up local space; the dome is drawn with cull mode
	// NONE so winding does not matter, pole cells collapse harmlessly.
	RwV3d *verts = RpMorphTargetGetVertices(RpGeometryGetMorphTarget(geom, 0));
	if(verts == nil){
		RpMaterialDestroy(mat);
		RpGeometryDestroy(geom);
		return false;
	}
	const float kPi = 3.14159265f;
	for(int32 i = 0; i <= kRing; i++){
		float theta = kPi * (float)i / (float)kRing;
		float st = std::sin(theta), ct = std::cos(theta);
		for(int32 j = 0; j <= kSeg; j++){
			float phi = 2.0f * kPi * (float)j / (float)kSeg;
			RwV3d &v = verts[i * (kSeg + 1) + j];
			v.x = kRadius * st * std::cos(phi);
			v.y = kRadius * st * std::sin(phi);
			v.z = kRadius * ct;
		}
	}
	RpTriangle *tris = RpGeometryGetTriangles(geom);
	for(int32 i = 0; i < kRing; i++){
		for(int32 j = 0; j < kSeg; j++){
			RwUInt16 v00 = (RwUInt16)(i * (kSeg + 1) + j);
			RwUInt16 v01 = (RwUInt16)(v00 + 1);
			RwUInt16 v10 = (RwUInt16)(v00 + (kSeg + 1));
			RwUInt16 v11 = (RwUInt16)(v10 + 1);
			RpTriangle *t = tris + (i * kSeg + j) * 2;
			RpGeometryTriangleSetVertexIndices(geom, t, v00, v10, v11);
			RpGeometryTriangleSetMaterial(geom, t, mat);
			RpGeometryTriangleSetVertexIndices(geom, t + 1, v00, v11, v01);
			RpGeometryTriangleSetMaterial(geom, t + 1, mat);
		}
	}

	RpMorphTarget *mt = RpGeometryGetMorphTarget(geom, 0);
	RwSphere bs;
	RpMorphTargetCalcBoundingSphere(mt, &bs);
	RpMorphTargetSetBoundingSphere(mt, &bs);
	RpGeometryUnlock(geom); // builds the render meshes

	e.frame = RwFrameCreate();
	e.atomic = RpAtomicCreate();
	if(e.frame == nil || e.atomic == nil){
		if(e.atomic)
			RpAtomicDestroy(e.atomic);
		if(e.frame)
			RwFrameDestroy(e.frame);
		e.atomic = nil;
		e.frame = nil;
		RpMaterialDestroy(mat);
		RpGeometryDestroy(geom);
		return false;
	}
	RpAtomicSetGeometry(e.atomic, geom, 0);
	RpAtomicSetFrame(e.atomic, e.frame);
	e.normScale = customsky::ComputeNormalizedSkyScale(0.0f, kRadius, 50.0f);
	e.openBottom = false; // full sphere covers the lower hemisphere too
	e.hasModelRef = false;
#ifdef RW_GL3
	e.atomic->pipeline = nil;
	EnsureSkyDomeProcShader();
	if(s_skyDomeProcPipe != nil){
		e.atomic->pipeline = s_skyDomeProcPipe;
		s_skyDomeUseProcedural = true;
	}
#endif
	// The atomic/geometry hold their own refs now (WaterLevel pattern).
	RpMaterialDestroy(mat);
	RpGeometryDestroy(geom);
	e.prepared = true;
	e.loadAttempted = true;
	REVC_LOG_INFO("CustomSky: BR_SkyDome assets missing - procedural sphere fallback active");
	return true;
}

static void
SetAtomicTintAndAlpha(RpAtomic *atomic, uint8 r, uint8 g, uint8 b, uint8 a)
{
	RpGeometry *geom = RpAtomicGetGeometry(atomic);
	if(geom == nil)
		return;
	int32 nMat = RpGeometryGetNumMaterials(geom);
	for(int32 i = 0; i < nMat; i++){
		RpMaterial *mat = RpGeometryGetMaterial(geom, i);
		if(mat){
			RwRGBA c = { r, g, b, a };
			RpMaterialSetColor(mat, &c);
		}
	}
}

static void
RenderSkyEntry(SkyModelEntry &e, const CVector &camPos, uint8 r, uint8 g, uint8 b, uint8 alpha, bool blended)
{
	if(e.atomic == nil || e.frame == nil)
		return;

	// final = Translate(camPos) * Scale(normScale) * srcLTM
	RwMatrix *m = RwFrameGetMatrix(e.frame);
	RwMatrixSetIdentity(m);
	float s = e.normScale;
	if(e.hasSrcLTM){
		m->right.x = e.srcLTM.right.x * s;
		m->right.y = e.srcLTM.right.y * s;
		m->right.z = e.srcLTM.right.z * s;
		m->up.x = e.srcLTM.up.x * s;
		m->up.y = e.srcLTM.up.y * s;
		m->up.z = e.srcLTM.up.z * s;
		m->at.x = e.srcLTM.at.x * s;
		m->at.y = e.srcLTM.at.y * s;
		m->at.z = e.srcLTM.at.z * s;
		m->pos.x = camPos.x + e.srcLTM.pos.x * s;
		m->pos.y = camPos.y + e.srcLTM.pos.y * s;
		m->pos.z = camPos.z + e.srcLTM.pos.z * s;
	}else{
		m->right.x = s;
		m->up.y = s;
		m->at.z = s;
		m->pos.x = camPos.x;
		m->pos.y = camPos.y;
		m->pos.z = camPos.z;
	}
	RwMatrixUpdate(m);
	RwFrameUpdateObjects(e.frame);

	SetAtomicTintAndAlpha(e.atomic, r, g, b, alpha);

	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)(uintptr)(blended ? TRUE : FALSE));
	if(blended){
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
	}
#ifdef LIBRW
	uint32 prevAlphaFunc = rw::GetRenderState(rw::ALPHATESTFUNC);
	rw::SetRenderState(rw::ALPHATESTFUNC, rw::ALPHAALWAYS);
#endif

	RpAtomicRender(e.atomic);

	// Mirror open-bottom sky hemispheres below Z=0 so the horizon has no clear-color seam
	if(e.openBottom){
		RwV3d atSave = m->at;
		m->at.x = -m->at.x;
		m->at.y = -m->at.y;
		m->at.z = -m->at.z;
		RwMatrixUpdate(m);
		RwFrameUpdateObjects(e.frame);
		RpAtomicRender(e.atomic);
		m->at = atSave;
		RwMatrixUpdate(m);
		RwFrameUpdateObjects(e.frame);
	}

#ifdef LIBRW
	rw::SetRenderState(rw::ALPHATESTFUNC, prevAlphaFunc);
#endif
}

} // namespace

void
CCustomSky::RegisterModels(void)
{
	for(int i = 0; i < customsky::PHASE_COUNT; i++){
		ResetEntry(s_skyBoxBase[i]);
		ResetEntry(s_skyBoxBlend[i]);
	}
	ResetEntry(s_skyDome);
	s_initialised = false;
	s_hasSkyBox = false;
	s_hasSkyDome = false;
	s_procDomeTried = false;

	int32 nextFree = 4900;
	for(int i = 0; i < customsky::PHASE_COUNT; i++){
		s_skyBoxBase[i].slot = FindOrRegisterModel(kSkyBoxBaseSpecs[i], nextFree);
		s_skyBoxBlend[i].slot = FindOrRegisterModel(kSkyBoxBlendSpecs[i], nextFree);
	}
	s_skyDome.slot = FindOrRegisterModel(kSkyDomeSpec, nextFree);
}

void
CCustomSky::InitAfterStreaming(void)
{
	s_hasSkyBox = false;
	s_hasSkyDome = false;
	for(int i = 0; i < customsky::PHASE_COUNT; i++){
		if(s_skyBoxBase[i].slot == -1)
			CModelInfo::GetModelInfo(kSkyBoxBaseSpecs[i].modelName, &s_skyBoxBase[i].slot);
		if(s_skyBoxBlend[i].slot == -1)
			CModelInfo::GetModelInfo(kSkyBoxBlendSpecs[i].modelName, &s_skyBoxBlend[i].slot);
		if(IsSlotStreamable(s_skyBoxBase[i].slot))
			s_hasSkyBox = true;
	}
	if(s_skyDome.slot == -1)
		CModelInfo::GetModelInfo(kSkyDomeSpec.modelName, &s_skyDome.slot);
	// Stage C: the shader sky is ALWAYS a source - BR_SkyDome assets when
	// streamable, the code-built sphere fallback otherwise (AUTO -> SkyDome,
	// textured SkyBox stays manual-only).
	s_hasSkyDome = true;

	s_initialised = true;
	if(s_hasSkyBox || s_hasSkyDome)
		REVC_LOG_INFO("CustomSky: available sources skybox=%d (rip) skydome=%d (SkyDome)",
			s_hasSkyBox ? 1 : 0, s_hasSkyDome ? 1 : 0);
}

void
CCustomSky::Shutdown(void)
{
#ifdef LIBRW
	const bool rwAlive = (rw::engine != nil);
#else
	const bool rwAlive = true;
#endif
	for(int i = 0; i < customsky::PHASE_COUNT; i++){
		DestroyEntryFrame(s_skyBoxBase[i]);
		DestroyEntryFrame(s_skyBoxBlend[i]);
	}
	DestroyEntryFrame(s_skyDome);
#ifdef RW_GL3
	if(rwAlive){
		if(s_skyDomeProcShader){
			s_skyDomeProcShader->destroy();
		}
		if(s_skyDomeProcPipe){
			s_skyDomeProcPipe->destroy();
		}
	}
	s_skyDomeProcShader = nil;
	s_skyDomeProcPipe = nil;
	s_skyDomeUseProcedural = false;
	s_skyDomeProcShaderTried = false;
	s_uSkyTopLoc = -1;
	s_uSkyTopColorLoc = -1;
	s_uSkyHorizonLoc = -1;
	s_uSunColorLoc = -1;
	s_uSunDirLoc = -1;
	s_uCloudParamsLoc = -1;
	s_uSkyWeatherLoc = -1;
	s_uSkyCloudTopLoc = -1;
	s_uSkyCloudBotLoc = -1;
	s_uSkyMoonLoc = -1;
#endif
	s_initialised = false;
	s_hasSkyBox = false;
	s_hasSkyDome = false;
	s_procDomeTried = false;
}

bool
CCustomSky::IsActive(void)
{
	if(!s_initialised || s_mode == MODE_OFF)
		return false;
	if(s_mode == MODE_SKYBOX)
		return s_hasSkyBox;
	if(s_mode == MODE_SKYDOME)
		return s_hasSkyDome;
	return s_hasSkyBox || s_hasSkyDome;
}

CCustomSky::Mode
CCustomSky::GetMode(void)
{
	return (CCustomSky::Mode)s_mode;
}

void
CCustomSky::SetMode(Mode mode)
{
	int32 m = (int32)mode;
	if(m < (int32)MODE_AUTO || m > (int32)MODE_OFF)
		m = (int32)MODE_AUTO;
	s_mode = m;
}

int32 &
CCustomSky::GetModeRef(void)
{
	return s_mode;
}

const char*
CCustomSky::GetModeName(Mode mode)
{
	switch(mode){
	case MODE_AUTO: return "AUTO";
	case MODE_SKYBOX: return "SKYBOX";
	case MODE_SKYDOME: return "SKYDOME";
	default: return "VANILLA";
	}
}

CCustomSky::Mode
CCustomSky::CycleMode(void)
{
	if(s_hasSkyBox && s_hasSkyDome){
		// AUTO is the dome now: cycle AUTO -> SKYBOX -> SKYDOME -> OFF -> AUTO.
		if(s_mode == MODE_AUTO)
			s_mode = MODE_SKYBOX;
		else if(s_mode == MODE_SKYBOX)
			s_mode = MODE_SKYDOME;
		else if(s_mode == MODE_SKYDOME)
			s_mode = MODE_OFF;
		else
			s_mode = MODE_AUTO;
	}else if(s_hasSkyBox){
		s_mode = (s_mode == MODE_OFF) ? MODE_SKYBOX : MODE_OFF;
	}else if(s_hasSkyDome){
		s_mode = (s_mode == MODE_OFF) ? MODE_SKYDOME : MODE_OFF;
	}
	return (CCustomSky::Mode)s_mode;
}

bool
CCustomSky::Render(const CVector &camPos, bool forEnvMap)
{
	(void)forEnvMap;
	if(!IsActive() || !CGame::CanSeeOutSideFromCurrArea())
		return false;

	// AUTO prefers the shader SkyDome (the quality default); the textured
	// SkyBox is a manual choice or the fallback when the dome asset is absent.
	bool wantSkyDome = (s_mode == MODE_SKYDOME) || (s_mode == MODE_AUTO && s_hasSkyDome);
	bool wantSkyBox = (s_mode == MODE_SKYBOX) || (s_mode == MODE_AUTO && !s_hasSkyDome && s_hasSkyBox);

	RwBool prevZTest = TRUE, prevZWrite = TRUE, prevVertAlpha = FALSE;
	int32 prevCull = rwCULLMODECULLBACK;
	int32 prevSrcBlend = rwBLENDSRCALPHA, prevDstBlend = rwBLENDINVSRCALPHA;
	RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &prevZTest);
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &prevZWrite);
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &prevVertAlpha);
	RwRenderStateGet(rwRENDERSTATECULLMODE, &prevCull);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &prevSrcBlend);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &prevDstBlend);

	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATECULLMODE, (void*)rwCULLMODECULLNONE);

#if defined(LIBRW) && defined(RW_GL3)
	rw::RGBAf prevSunMat = rw::getSunMaterialParams();
	rw::RGBAf prevAtmos = rw::getAtmosphereParams();
	rw::setSunMaterialParams(rw::makeRGBAf(0.0f, 0.0f, 0.0f, 0.0f));
	rw::setAtmosphereParams(rw::makeRGBAf(0.0f, 0.0f, 0.0f, 0.0f));
#endif
	SetFullAmbient();
	DeActivateDirectional();

	bool rendered = false;
	if(wantSkyBox){
		customsky::BlendState bs = customsky::EvaluateSkyBlend(
			CClock::GetHours(), CClock::GetMinutes(), (float)CClock::GetSeconds());

		SkyModelEntry *baseEntry = &s_skyBoxBase[bs.base];
		if(!PrepareSkyEntry(*baseEntry, false)){
			// Fallback to any available phase if one phase DFF is absent
			for(int i = 0; i < customsky::PHASE_COUNT; i++){
				if(PrepareSkyEntry(s_skyBoxBase[i], false)){
					baseEntry = &s_skyBoxBase[i];
					break;
				}
			}
		}
		if(baseEntry->atomic != nil){
			RenderSkyEntry(*baseEntry, camPos, 255, 255, 255, 255, false);
			rendered = true;

			int alphaByte = (int)(bs.alpha * 255.0f + 0.5f);
			if(alphaByte > 1 && bs.overlay != bs.base){
				SkyModelEntry *ovEntry = &s_skyBoxBlend[bs.overlay];
				if(!PrepareSkyEntry(*ovEntry, false))
					ovEntry = &s_skyBoxBase[bs.overlay];
				if(PrepareSkyEntry(*ovEntry, false) && ovEntry->atomic != nil){
					uint8 clampedAlpha = (uint8)(alphaByte > 254 ? 254 : alphaByte);
					RenderSkyEntry(*ovEntry, camPos, 255, 255, 255, clampedAlpha, true);
				}
			}
		}else if(s_mode == MODE_AUTO && s_hasSkyDome){
			wantSkyDome = true;
		}
	}

	if(!rendered && wantSkyDome){
		// Stage C: missing BR_SkyDome assets fall back to the procedural
		// sphere so the shader sky stays active in any build.
		if(!PrepareSkyEntry(s_skyDome, true) || s_skyDome.atomic == nil)
			PrepareProceduralSkyDome(s_skyDome);
		if(s_skyDome.atomic != nil){
			uint8 tr = 255, tg = 255, tb = 255;
#ifdef RW_GL3
			bool proc = s_skyDomeUseProcedural;
#else
			bool proc = false;
#endif
#if defined(LIBRW) && defined(RW_GL3)
			if(proc)
				rw::setAtmosphereParams(prevAtmos);
#endif
			if(!proc){
				// Modulate single-texture panoramic SkyDome smoothly across time of day
				customsky::BlendState bs = customsky::EvaluateSkyBlend(
					CClock::GetHours(), CClock::GetMinutes(), (float)CClock::GetSeconds());
				struct RGBf { float r, g, b; };
				static const RGBf phaseTints[customsky::PHASE_COUNT] = {
					{ 1.00f, 0.84f, 0.74f }, // Rasv (warm dawn)
					{ 1.00f, 1.00f, 1.00f }, // Day  (pure daylight)
					{ 1.00f, 0.76f, 0.62f }, // Zak  (sunset glow)
					{ 0.24f, 0.28f, 0.42f }  // Night
				};
				RGBf a = phaseTints[bs.base];
				RGBf b = phaseTints[bs.overlay];
				float rr = a.r + (b.r - a.r) * bs.alpha;
				float gg = a.g + (b.g - a.g) * bs.alpha;
				float bb = a.b + (b.b - a.b) * bs.alpha;
				tr = (uint8)(rr * 255.0f + 0.5f);
				tg = (uint8)(gg * 255.0f + 0.5f);
				tb = (uint8)(bb * 255.0f + 0.5f);
			}
			s_probePassLowTier = forEnvMap && proc;
			RenderSkyEntry(s_skyDome, camPos, tr, tg, tb, 255, false);
			s_probePassLowTier = false;
			rendered = true;
		}else if(s_mode == MODE_AUTO && s_hasSkyBox){
			wantSkyBox = true;
		}
	}

	if(!rendered && wantSkyBox){
		customsky::BlendState bs = customsky::EvaluateSkyBlend(
			CClock::GetHours(), CClock::GetMinutes(), (float)CClock::GetSeconds());
		SkyModelEntry *baseEntry = &s_skyBoxBase[bs.base];
		if(PrepareSkyEntry(*baseEntry, false) && baseEntry->atomic != nil){
			RenderSkyEntry(*baseEntry, camPos, 255, 255, 255, 255, false);
			rendered = true;
		}
	}

	SetAmbientColours();
	ActivateDirectional();
#if defined(LIBRW) && defined(RW_GL3)
	rw::setSunMaterialParams(prevSunMat);
	rw::setAtmosphereParams(prevAtmos);
#endif
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)(uintptr)prevZTest);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)(uintptr)prevZWrite);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)(uintptr)prevVertAlpha);
	RwRenderStateSet(rwRENDERSTATECULLMODE, (void*)(uintptr)prevCull);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)(uintptr)prevSrcBlend);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)(uintptr)prevDstBlend);

	return rendered;
}
