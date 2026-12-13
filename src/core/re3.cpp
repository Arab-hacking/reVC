#include <csignal>
#define WITHWINDOWS
#include "common.h"
#if defined DETECT_JOYSTICK_MENU && defined XINPUT
#include <xinput.h>
#if !defined(PSAPI_VERSION) || (PSAPI_VERSION > 1)
#pragma comment( lib, "Xinput9_1_0.lib" )
#else
#pragma comment( lib, "Xinput.lib" )
#endif
#endif
#include "Renderer.h"
#include "Occlusion.h"
#include "Credits.h"
#include "Camera.h"
#include "Weather.h"
#include "Timecycle.h"
#ifdef RW_GL3
#include "GL3Atmosphere.h"
#include "GraphicsConfig.h"
#endif
#include "Clock.h"
#include "World.h"
#include "Vehicle.h"
#include "ModelIndices.h"
#include "Streaming.h"
#include "Boat.h"
#include "Heli.h"
#include "Automobile.h"
#include "Bike.h"
#include "Console.h"
#include "Debug.h"
#include "Hud.h"
#include "SceneEdit.h"
#include "Pad.h"
#include "PlayerPed.h"
#include "Radar.h"
#include "debugmenu.h"
#include "Frontend.h"
#include "WaterLevel.h"
#include "main.h"
#include "Script.h"
#include "MBlur.h"
#include "postfx.h"
#include "custompipes.h"
#ifdef SCREEN_DROPLETS
#include "screendroplets.h"
#endif
#include "GraphicsPresets.h"
#include "CustomSky.h"
#include "CustomTimecycle.h"
#include "MemoryHeap.h"
#include "FileMgr.h"
#include "DebugLog.h"
#include "Camera.h"
#include "MBlur.h"
#include "ControllerConfig.h"
#include "CarCtrl.h"
#include "Population.h"
#include "IniFile.h"
#include "Zones.h"
#include "Text.h"
#include "WeaponInfo.h"
#include "ModelInfo.h"
#include "VehicleModelInfo.h"
#include "VehicleTuningHelpers.h"
#include "WeaponCatalogHelpers.h"
#ifdef CUSTOM_MODELS
#include "CustomWorld.h"
#endif
#ifdef CUSTOM_MODELS
#include "CustomModels.h"
#endif

#include "crossplatform.h"

#ifndef _WIN32
#include "assert.h"
#include <stdarg.h>
#endif

#include <list>

#ifdef RWLIBS
extern "C" int vsprintf(char* const _Buffer, char const* const _Format, va_list  _ArgList);
#endif


unsigned long long myrand_seed = 1;

int
myrand(void)
{
	// Use our own implementation of rand
	myrand_seed = 0x5851F42D4C957F2D * myrand_seed + 1;
	return ((myrand_seed >> 32) & 0x7FFFFFFF);
}

void
mysrand(unsigned int seed)
{
	myrand_seed = seed;
}

#ifdef CUSTOM_FRONTEND_OPTIONS
#include "frontendoption.h"



#ifdef MORE_LANGUAGES
void LangPolSelect(int8 action)
{
	if (action == FEOPTION_ACTION_SELECT) {
		FrontEndMenuManager.m_PrefsLanguage = CMenuManager::LANGUAGE_POLISH;
		FrontEndMenuManager.m_bFrontEnd_ReloadObrTxtGxt = true;
		FrontEndMenuManager.InitialiseChangedLanguageSettings();
		FrontEndMenuManager.SaveSettings();
	}
}

void LangRusSelect(int8 action)
{
	if (action == FEOPTION_ACTION_SELECT) {
		FrontEndMenuManager.m_PrefsLanguage = CMenuManager::LANGUAGE_RUSSIAN;
		FrontEndMenuManager.m_bFrontEnd_ReloadObrTxtGxt = true;
		FrontEndMenuManager.InitialiseChangedLanguageSettings();
		FrontEndMenuManager.SaveSettings();
	}
}

void LangJapSelect(int8 action)
{
	if (action == FEOPTION_ACTION_SELECT) {
		FrontEndMenuManager.m_PrefsLanguage = CMenuManager::LANGUAGE_JAPANESE;
		FrontEndMenuManager.m_bFrontEnd_ReloadObrTxtGxt = true;
		FrontEndMenuManager.InitialiseChangedLanguageSettings();
		FrontEndMenuManager.SaveSettings();
	}
}
#endif

void
CustomFrontendOptionsPopulate(void)
{
	// Most of custom options are done statically in MenuScreensCustom.cpp, we add them here only if they're dependent to extra files

	int fd;
	// These work only if we have neo folder, so they're dynamically added
#ifdef EXTENDED_PIPELINES
	const char *vehPipelineNames[] = { "FED_MFX", "FED_NEO" };
	const char *off_on[] = { "FEM_OFF", "FEM_ON" };
#if defined ANDROID
	CFileMgr::ChangeDir("\\");
#endif
	fd = CFileMgr::OpenFile("neo/neo.txd","r");
	if (fd) {
#ifdef GRAPHICS_MENU_OPTIONS
		FrontendOptionSetCursor(MENUPAGE_GRAPHICS_SETTINGS, -3, false);
		FrontendOptionAddSelect("FED_VPL", 0, 0, MENUALIGN_LEFT, vehPipelineNames, ARRAY_SIZE(vehPipelineNames), (int8*)&CustomPipes::VehiclePipeSwitch, false, nil, "Graphics", "VehiclePipeline");
		FrontendOptionAddSelect("FED_PRM", 0, 0, MENUALIGN_LEFT, off_on, 2, (int8*)&CustomPipes::RimlightEnable, false, nil, "Graphics", "NeoRimLight");
		FrontendOptionAddSelect("FED_WLM", 0, 0, MENUALIGN_LEFT, off_on, 2, (int8*)&CustomPipes::LightmapEnable, false, nil, "Graphics", "NeoLightMaps");
		FrontendOptionAddSelect("FED_RGL", 0, 0, MENUALIGN_LEFT, off_on, 2, (int8*)&CustomPipes::GlossEnable, false, nil, "Graphics", "NeoRoadGloss");
#else
		FrontendOptionSetCursor(MENUPAGE_DISPLAY_SETTINGS, -3, false);
		FrontendOptionAddSelect("FED_VPL", 0, 0, MENUALIGN_LEFT, vehPipelineNames, ARRAY_SIZE(vehPipelineNames), (int8*)&CustomPipes::VehiclePipeSwitch, false, nil, "Graphics", "VehiclePipeline");
		FrontendOptionAddSelect("FED_PRM", 0, 0, MENUALIGN_LEFT, off_on, 2, (int8*)&CustomPipes::RimlightEnable, false, nil, "Graphics", "NeoRimLight");
		FrontendOptionAddSelect("FED_WLM", 0, 0, MENUALIGN_LEFT, off_on, 2, (int8*)&CustomPipes::LightmapEnable, false, nil, "Graphics", "NeoLightMaps");
		FrontendOptionAddSelect("FED_RGL", 0, 0, MENUALIGN_LEFT, off_on, 2, (int8*)&CustomPipes::GlossEnable, false, nil, "Graphics", "NeoRoadGloss");
#endif
		CFileMgr::CloseFile(fd);
	}
#endif
	// Add outsourced language translations, if files are found
#ifdef MORE_LANGUAGES
	int fd2;
	FrontendOptionSetCursor(MENUPAGE_LANGUAGE_SETTINGS, 5, false);
#if 0
	if (fd = CFileMgr::OpenFile("text/polish.gxt")) {
		if (fd2 = CFileMgr::OpenFile("models/fonts_p.txd")) {
			FrontendOptionAddDynamic("FEL_POL", 0, 0, MENUALIGN_CENTER, nil, nil, LangPolSelect, nil, nil);
			CFileMgr::CloseFile(fd2);
		}
		CFileMgr::CloseFile(fd);
	}
#endif

	if (fd = CFileMgr::OpenFile("text/russian.gxt")) {
		if (fd2 = CFileMgr::OpenFile("models/fonts_r.txd")) {
			FrontendOptionAddDynamic("FEL_RUS", 0, 0, MENUALIGN_CENTER, nil, nil, LangRusSelect, nil, nil);
			CFileMgr::CloseFile(fd2);
		}
		CFileMgr::CloseFile(fd);
	}

#if 0
	if (fd = CFileMgr::OpenFile("text/japanese.gxt")) {
		if (fd2 = CFileMgr::OpenFile("models/fonts_j.txd")) {
			FrontendOptionAddDynamic("FEL_JAP", 0, 0, MENUALIGN_CENTER, nil, nil, LangJapSelect, nil, nil);
			CFileMgr::CloseFile(fd2);
		}
		CFileMgr::CloseFile(fd);
	}
#endif
#endif

}
#endif

void
SyncGraphicsMenuSelections(void)
{
#ifdef CUSTOM_FRONTEND_OPTIONS
	for (int i = 0; i < MENUPAGES; i++) {
		for (int j = 0; j < NUM_MENUROWS; j++) {
			CMenuScreenCustom::CMenuEntry &option = aScreens[i].m_aEntries[j];
			if (option.m_Action == MENUACTION_NOTHING)
				break;
			if (option.m_Action == MENUACTION_CFO_SELECT && option.m_CFO && option.m_CFO->value) {
				option.m_CFOSelect->lastSavedValue = option.m_CFOSelect->displayedValue = *(int8*)option.m_CFO->value;
			}
		}
	}
#endif
}

void
ApplyGraphicsQualityPreset(int8 quality, bool resetExtraSwitches, bool saveIni)
{
#ifdef ANDROID
	const bool isAndroid = true;
#else
	const bool isAndroid = false;
#endif
	graphicspresets::PresetValues preset = graphicspresets::GetRecommendedPreset(quality, isAndroid);
	FrontEndMenuManager.m_PrefsMobileGraphics = preset.quality;
	FrontEndMenuManager.m_PrefsShadowQuality = preset.shadowQuality;
	FrontEndMenuManager.m_PrefsReflectionQuality = preset.reflectionQuality;
	FrontEndMenuManager.m_PrefsWaterQuality = preset.waterQuality;
	FrontEndMenuManager.m_PrefsParticleQuality = preset.particleQuality;
	FrontEndMenuManager.m_PrefsTestDrawDist = preset.drawDistance;
	FrontEndMenuManager.m_PrefsLOD = Clamp(preset.drawDistance, DRAWDIST_MIN, DRAWDIST_MAX);
	CRenderer::ms_lodDistScale = FrontEndMenuManager.m_PrefsLOD;
	CRenderer::ms_fLightDistScale = Clamp(preset.lightDistance, LIGHTDIST_MIN, LIGHTDIST_MAX);
#ifdef EXTENDED_PIPELINES
	CustomPipes::VehiclePipeSwitch = preset.vehiclePipeline;
	CustomPipes::GlossEnable = preset.glossEnable;
	CustomPipes::PaintClearcoat = preset.paintClearcoat;
	CustomPipes::PaintRoughness = preset.paintRoughness;
	CustomPipes::PaintMetallic = preset.paintMetallic;
	CustomPipes::PaintPearl = preset.paintPearl;
	CustomPipes::PaintFlakes = preset.paintFlakes;
	CustomPipes::EnvReflectionMult = preset.envReflectionMult;
#endif
#ifdef SCREEN_DROPLETS
	ScreenDroplets::ms_enabled = preset.screenDroplets;
	ScreenDroplets::ms_movingEnabled = preset.screenDropletsMoving;
#endif
#ifdef EXTENDED_COLOURFILTER
	CPostFX::EffectSwitch = preset.postfxEffectSwitch;
	CPostFX::Intensity = preset.postfxIntensity;
	CPostFX::BlurOn = preset.postfxBlurOn;
	CPostFX::MotionBlurOn = preset.postfxMotionBlurOn;
#endif
	CMBlur::BlurOn = preset.trailsBlurOn;
	CMBlur::Drunkness = preset.drunkness;
	if (resetExtraSwitches) {
#ifdef RW_GL3
		GL3Atmosphere::Enabled = preset.graphicsEnabled;
		CCustomTimecycle::ReapplyAtmosphere(GL3Atmosphere::Enabled);
#endif
		gBackfaceCulling = preset.backfaceCulling;
#ifdef ALPHA_TEST_EMU
		gAlphaTestEmu = preset.alphaTestEmu;
#endif
#ifdef LIBRW
		rw::MatFX::envMapApplyLight = preset.matfxApplyLight ? 1 : 0;
		rw::MatFX::envMapFlipU = preset.matfxFlipU ? 1 : 0;
		rw::MatFX::envMapUseMatColor = preset.matfxUseMatColor ? 1 : 0;
#endif
#ifdef EXTENDED_PIPELINES
		CustomPipes::VehicleShininess = preset.vehicleShininess;
		CustomPipes::VehicleSpecularity = preset.vehicleSpecularity;
		CustomPipes::RimlightEnable = preset.rimlightEnable;
		CustomPipes::RimlightMult = preset.rimlightMult;
		CustomPipes::LightmapEnable = preset.lightmapEnable;
		CustomPipes::LightmapMult = preset.lightmapMult;
		CustomPipes::GlossMult = preset.glossMult;
#endif
		CCustomSky::SetMode((CCustomSky::Mode)preset.customSkyMode);
	}
	SyncGraphicsMenuSelections();
#ifdef LOAD_INI_SETTINGS
	if (saveIni)
		SaveINISettings();
#endif
}

void
EnableRecommendedGraphics(bool saveIni)
{
	ApplyGraphicsQualityPreset(CMenuManager::MOBILE_GFX_HIGH, true, saveIni);
}

#ifdef LOAD_INI_SETTINGS
#define MINI_CASE_SENSITIVE
#include "ini.h"

#ifdef __APPLE__
static const char *
GetINIFilePath()
{
	static char path[PATH_MAX];
	int length = snprintf(path, sizeof(path), "%s/reVC.ini", GetMacOSUserFilesFolder());
	return length >= 0 && length < (int)sizeof(path) ? path : "reVC.ini";
}

mINI::INIFile ini(GetINIFilePath());
#else
mINI::INIFile ini("reVC.ini");
#endif
mINI::INIStructure cfg;

#ifdef __APPLE__
bool
ReadGamePathFromINI(char *path, size_t pathSize)
{
	mINI::INIStructure settings;
	if(!ini.read(settings))
		return false;

	mINI::INIMap<std::string> general = settings.get("General");
	if(!general.has("GamePath"))
		return false;

	int length = snprintf(path, pathSize, "%s", general.get("GamePath").c_str());
	return length >= 0 && length < (int)pathSize;
}

void
WriteGamePathToINI(const char *path)
{
	mINI::INIStructure settings;
	ini.read(settings);
	settings["General"]["GamePath"] = path;
	ini.write(settings);
}
#endif

bool ReadIniIfExists(const char *cat, const char *key, uint32 *out)
{
	mINI::INIMap<std::string> section = cfg.get(cat);
	if (section.has(key)) {
		char *endPtr;
		*out = strtoul(section.get(key).c_str(), &endPtr, 0);
		return true;
	}
	return false;
}

bool ReadIniIfExists(const char *cat, const char *key, uint8 *out)
{
	mINI::INIMap<std::string> section = cfg.get(cat);
	if (section.has(key)) {
		char *endPtr;
		*out = strtoul(section.get(key).c_str(), &endPtr, 0);
		return true;
	}
	return false;
}

bool ReadIniIfExists(const char *cat, const char *key, bool *out)
{
	mINI::INIMap<std::string> section = cfg.get(cat);
	if (section.has(key)) {
		char *endPtr;
		*out = strtoul(section.get(key).c_str(), &endPtr, 0);
		return true;
	}
	return false;
}

bool ReadIniIfExists(const char *cat, const char *key, int32 *out)
{
	mINI::INIMap<std::string> section = cfg.get(cat);
	if (section.has(key)) {
		char *endPtr;
		*out = strtol(section.get(key).c_str(), &endPtr, 0);
		return true;
	}
	return false;
}

bool ReadIniIfExists(const char *cat, const char *key, int8 *out)
{
	mINI::INIMap<std::string> section = cfg.get(cat);
	if (section.has(key)) {
		char *endPtr;
		*out = strtol(section.get(key).c_str(), &endPtr, 0);
		return true;
	}
	return false;
}

bool ReadIniIfExists(const char *cat, const char *key, float *out)
{
	mINI::INIMap<std::string> section = cfg.get(cat);
	if (section.has(key)) {
		char *endPtr;
		*out = strtof(section.get(key).c_str(), &endPtr);
		return true;
	}
	return false;
}

bool ReadIniIfExists(const char *cat, const char *key, char *out, int size)
{
	mINI::INIMap<std::string> section = cfg.get(cat);
	if (section.has(key)) {
		strncpy(out, section.get(key).c_str(), size - 1);
		out[size - 1] = '\0';
		return true;
	}
	return false;
}

void StoreIni(const char *cat, const char *key, uint32 val)
{
	char temp[11];
	sprintf(temp, "%u", val);
	cfg[cat][key] = temp;
}

void StoreIni(const char *cat, const char *key, uint8 val)
{
	char temp[11];
	sprintf(temp, "%u", val);
	cfg[cat][key] = temp;
}

void StoreIni(const char *cat, const char *key, int32 val)
{
	char temp[11];
	sprintf(temp, "%d", val);
	cfg[cat][key] = temp;
}

void StoreIni(const char *cat, const char *key, int8 val)
{
	char temp[11];
	sprintf(temp, "%d", val);
	cfg[cat][key] = temp;
}

void StoreIni(const char *cat, const char *key, float val)
{
	char temp[50];
	sprintf(temp, "%f", val);
	cfg[cat][key] = temp;
}

void StoreIni(const char *cat, const char *key, char *val, int size)
{
	cfg[cat][key] = val;
}

const char *iniControllerActions[] = { "PED_FIREWEAPON", "PED_CYCLE_WEAPON_RIGHT", "PED_CYCLE_WEAPON_LEFT", "GO_FORWARD", "GO_BACK", "GO_LEFT", "GO_RIGHT", "PED_SNIPER_ZOOM_IN",
	"PED_SNIPER_ZOOM_OUT", "VEHICLE_ENTER_EXIT", "CAMERA_CHANGE_VIEW_ALL_SITUATIONS", "PED_JUMPING", "PED_SPRINT", "PED_LOOKBEHIND", "PED_DUCK", "PED_ANSWER_PHONE", 
#ifdef BIND_VEHICLE_FIREWEAPON
	"VEHICLE_FIREWEAPON",
#endif
	"VEHICLE_ACCELERATE", "VEHICLE_BRAKE", "VEHICLE_CHANGE_RADIO_STATION", "VEHICLE_HORN", "TOGGLE_SUBMISSIONS", "VEHICLE_HANDBRAKE", "PED_1RST_PERSON_LOOK_LEFT",
	"PED_1RST_PERSON_LOOK_RIGHT", "VEHICLE_LOOKLEFT", "VEHICLE_LOOKRIGHT", "VEHICLE_LOOKBEHIND", "VEHICLE_TURRETLEFT", "VEHICLE_TURRETRIGHT", "VEHICLE_TURRETUP", "VEHICLE_TURRETDOWN",
	"PED_CYCLE_TARGET_LEFT", "PED_CYCLE_TARGET_RIGHT", "PED_CENTER_CAMERA_BEHIND_PLAYER", "PED_LOCK_TARGET", "NETWORK_TALK", "PED_1RST_PERSON_LOOK_UP", "PED_1RST_PERSON_LOOK_DOWN",
	"_CONTROLLERACTION_36", "TOGGLE_DPAD", "SWITCH_DEBUG_CAM_ON", "TAKE_SCREEN_SHOT", "SHOW_MOUSE_POINTER_TOGGLE", "UNKNOWN_ACTION" };

const char *iniControllerTypes[] = { "kbd:", "2ndKbd:", "mouse:", "joy:" };

const char *iniMouseButtons[] = {"LEFT","MIDDLE","RIGHT","WHLUP","WHLDOWN","X1","X2"};

const char *iniKeyboardButtons[] = {"ESC","F1","F2","F3","F4","F5","F6","F7","F8","F9","F10","F11","F12",
	"INS","DEL","HOME","END","PGUP","PGDN","UP","DOWN","LEFT","RIGHT","DIVIDE","TIMES","PLUS","MINUS","PADDEL",
	"PADEND","PADDOWN","PADPGDN","PADLEFT","PAD5","NUMLOCK","PADRIGHT","PADHOME","PADUP","PADPGUP","PADINS",
	"PADENTER", "SCROLL","PAUSE","BACKSP","TAB","CAPSLK","ENTER","LSHIFT","RSHIFT","SHIFT","LCTRL","RCTRL","LALT",
	"RALT", "LWIN", "RWIN", "APPS", "NULL"};

void LoadINIControllerSettings()
{
#ifdef DETECT_JOYSTICK_MENU
#ifdef XINPUT
	int storedJoy1 = -1;
	if (ReadIniIfExists("Controller", "JoystickName", &storedJoy1)) {
		CPad::XInputJoy1 = -1;
		CPad::XInputJoy2 = -1;
		XINPUT_STATE xstate;
		memset(&xstate, 0, sizeof(XINPUT_STATE));

		// Firstly confirm & set joy 1
		if (XInputGetState(storedJoy1, &xstate) == ERROR_SUCCESS) {
			CPad::XInputJoy1 = storedJoy1;
		}

		for (int i = 0; i <= 3; i++) {
			if (XInputGetState(i, &xstate) == ERROR_SUCCESS) {
				if (CPad::XInputJoy1 == -1)
					CPad::XInputJoy1 = i;
				else if (CPad::XInputJoy2 == -1 && i != CPad::XInputJoy1)
					CPad::XInputJoy2 = i;
			}
		}

		// There is no plug event on XInput, so let's leave XInputJoy1/2 as 0/1 respectively, and hotplug will be possible.
		if (CPad::XInputJoy1 == -1) {
			CPad::XInputJoy1 = 0;
			CPad::XInputJoy2 = 1;
		} else if (CPad::XInputJoy2 == -1) {
			CPad::XInputJoy2 = (CPad::XInputJoy1 + 1) % 4;
		}
	}
#else
	ReadIniIfExists("Controller", "JoystickName", gSelectedJoystickName, 128);
#endif
#endif
	// force to default GTA behaviour (never overwrite bindings on joy change/initialization) if user init'ed/set bindings before we introduced that
	if (!ReadIniIfExists("Controller", "PadButtonsInited", &ControlsManager.ms_padButtonsInited)) {
		ControlsManager.ms_padButtonsInited = cfg.get("Bindings").size() != 0 ? 16 : 0;
	}

	for (int32 i = 0; i < MAX_CONTROLLERACTIONS; i++) {
		char value[128];
		if (ReadIniIfExists("Bindings", iniControllerActions[i], value, 128)) {
			for (int32 j = 0; j < MAX_CONTROLLERTYPES; j++){
				ControlsManager.ClearSettingsAssociatedWithAction((e_ControllerAction)i, (eControllerType)j);
			}

			for (char *binding = strtok(value,", "); binding != nil; binding = strtok(nil, ", ")) {
				int contType = -1;
				for (int32 k = 0; k < ARRAY_SIZE(iniControllerTypes); k++) {
					int len = strlen(iniControllerTypes[k]);
					if (strncmp(binding, iniControllerTypes[k], len) == 0) {
						contType = k;
						binding += len;
						break;
					}
				}
				if (contType == -1)
					continue;

				int contKey;
				if (contType == JOYSTICK) {
					char *temp;
					contKey = strtol(binding, &temp, 0);

				} else if (contType == KEYBOARD || contType == OPTIONAL_EXTRA) {
					if (strlen(binding) == 1) {
						contKey = binding[0];
					} else if(strcmp(binding, "SPC") == 0) {
						contKey = ' ';
					} else {
						for (int32 k = 0; k < ARRAY_SIZE(iniKeyboardButtons); k++) {
							if(strcmp(binding, iniKeyboardButtons[k]) == 0) {
								contKey = 1000 + k;
								break;
							}
						}
					}
				} else if (contType == MOUSE) {
					for (int32 k = 0; k < ARRAY_SIZE(iniMouseButtons); k++) {
						if(strcmp(binding, iniMouseButtons[k]) == 0) {
							contKey = 1 + k;
							break;
						}
					}
				}

				ControlsManager.SetControllerKeyAssociatedWithAction((e_ControllerAction)i, contKey, (eControllerType)contType);
			}
		}
	}
}

void SaveINIControllerSettings()
{
	for (int32 i = 0; i < MAX_CONTROLLERACTIONS; i++) {
		char value[128] = { '\0' };

		// upper limit should've been GetNumOfSettingsForAction(i), but sadly even R* doesn't use it's own system correctly, and there are gaps between orders.
		for (int32 j = SETORDER_1; j < MAX_SETORDERS; j++){

			// We respect the m_ContSetOrder, and join/implode/order the bindings according to that; using comma as seperator.
			for (int32 k = 0; k < MAX_CONTROLLERTYPES; k++){
				if (ControlsManager.m_aSettings[i][k].m_ContSetOrder == j) {
					char next[32];
					if (k == JOYSTICK) {
						snprintf(next, 32, "%s%d,", iniControllerTypes[k], ControlsManager.m_aSettings[i][k].m_Key);

					} else if (k == KEYBOARD || k == OPTIONAL_EXTRA) {
						if (ControlsManager.m_aSettings[i][k].m_Key == ' ')
							snprintf(next, 32, "%sSPC,", iniControllerTypes[k]);
						else if (ControlsManager.m_aSettings[i][k].m_Key < 256)
							snprintf(next, 32, "%s%c,", iniControllerTypes[k], ControlsManager.m_aSettings[i][k].m_Key);
						else
							snprintf(next, 32, "%s%s,", iniControllerTypes[k], iniKeyboardButtons[ControlsManager.m_aSettings[i][k].m_Key - 1000]);

					} else if (k == MOUSE) {
						snprintf(next, 32, "%s%s,", iniControllerTypes[k], iniMouseButtons[ControlsManager.m_aSettings[i][k].m_Key - 1]);
					}
					strcat(value, next);
					break;
				}
			}
		}
		int len = strlen(value);
		if (len > 0)
			value[len - 1] = '\0'; // to remove comma

		StoreIni("Bindings", iniControllerActions[i], value, 128);
	}

#ifdef DETECT_JOYSTICK_MENU
#ifdef XINPUT
	StoreIni("Controller", "JoystickName", CPad::XInputJoy1);
#else
	StoreIni("Controller", "JoystickName", gSelectedJoystickName, 128);
#endif
#endif
	StoreIni("Controller", "PadButtonsInited", ControlsManager.ms_padButtonsInited);

	if(!ini.write(cfg))
		REVC_LOG_ERROR("Could not save controller settings to reVC.ini");
	else
		REVC_LOG_INFO("Saved controller settings to reVC.ini");
}

bool LoadINISettings()
{
	// The native Vice City map is gone: GTA_VC.DAT/DEFAULT.DAT are no longer
	// read, so the archive is the only world source. There is nothing left for
	// a LoadViceCityMap switch to turn on or off.
	if (!ini.read(cfg)){
		REVC_LOG_WARNING("Could not read reVC.ini; using default settings");
#ifdef EXTENDED_COLOURFILTER
#ifndef ANDROID
		CPostFX::EffectSwitch = CPostFX::POSTFX_NORMAL;
#endif
#endif
#ifdef SCREEN_DROPLETS
		ScreenDroplets::ms_enabled = true;
		ScreenDroplets::ms_movingEnabled = true;
#endif
		SyncGraphicsMenuSelections();
		return false;
	}
	REVC_LOG_INFO("Loaded settings from reVC.ini");

#ifdef IMPROVED_VIDEOMODE
	ReadIniIfExists("VideoMode", "Width", &FrontEndMenuManager.m_nPrefsWidth);
	ReadIniIfExists("VideoMode", "Height", &FrontEndMenuManager.m_nPrefsHeight);
	ReadIniIfExists("VideoMode", "Depth", &FrontEndMenuManager.m_nPrefsDepth);
	ReadIniIfExists("VideoMode", "Subsystem", &FrontEndMenuManager.m_nPrefsSubsystem);
	// Windowed mode is loaded below in CUSTOM_FRONTEND_OPTIONS section
#else
	ReadIniIfExists("Graphics", "VideoMode", &FrontEndMenuManager.m_nDisplayVideoMode);
#endif
	ReadIniIfExists("Controller", "HeadBob1stPerson", &TheCamera.m_bHeadBob);
	ReadIniIfExists("Controller", "HorizantalMouseSens", &TheCamera.m_fMouseAccelHorzntl);
	ReadIniIfExists("Controller", "InvertMouseVertically", &MousePointerStateHelper.bInvertVertically);
	ReadIniIfExists("Controller", "DisableMouseSteering", &CVehicle::m_bDisableMouseSteering);
	ReadIniIfExists("Controller", "Vibration", &FrontEndMenuManager.m_PrefsUseVibration);
	ReadIniIfExists("Audio", "SfxVolume", &FrontEndMenuManager.m_PrefsSfxVolume);
	ReadIniIfExists("Audio", "MusicVolume", &FrontEndMenuManager.m_PrefsMusicVolume);
	ReadIniIfExists("Audio", "MP3BoostVolume", &FrontEndMenuManager.m_PrefsMP3BoostVolume);
	ReadIniIfExists("Audio", "Radio", &FrontEndMenuManager.m_PrefsRadioStation);
#ifdef EXTERNAL_3D_SOUND
	ReadIniIfExists("Audio", "SpeakerType", &FrontEndMenuManager.m_PrefsSpeakers);
	ReadIniIfExists("Audio", "Provider", &FrontEndMenuManager.m_nPrefsAudio3DProviderIndex);
#endif
	ReadIniIfExists("Audio", "DynamicAcoustics", &FrontEndMenuManager.m_PrefsDMA);
	ReadIniIfExists("Display", "Brightness", &FrontEndMenuManager.m_PrefsBrightness);
	if (ReadIniIfExists("Display", "DrawDistance", &FrontEndMenuManager.m_PrefsLOD)) {
		FrontEndMenuManager.m_PrefsLOD = Clamp(FrontEndMenuManager.m_PrefsLOD, DRAWDIST_MIN, DRAWDIST_MAX);
		CRenderer::ms_lodDistScale = FrontEndMenuManager.m_PrefsLOD;
	}
	if (ReadIniIfExists("Display", "LightDistance", &CRenderer::ms_fLightDistScale)) {
		int32 lightDistVer = 0;
		ReadIniIfExists("Display", "LightDistanceVersion", &lightDistVer);
		if (lightDistVer < 2 && CRenderer::ms_fLightDistScale < LIGHTDIST_DEFAULT)
			CRenderer::ms_fLightDistScale = LIGHTDIST_DEFAULT;
		CRenderer::ms_fLightDistScale = Clamp(CRenderer::ms_fLightDistScale, LIGHTDIST_MIN, LIGHTDIST_MAX);
	}
	ReadIniIfExists("Display", "Subtitles", &FrontEndMenuManager.m_PrefsShowSubtitles);
	ReadIniIfExists("Graphics", "AspectRatio", &FrontEndMenuManager.m_PrefsUseWideScreen);
	ReadIniIfExists("Graphics", "FrameLimiter", &FrontEndMenuManager.m_PrefsFrameLimiter);
#ifdef LEGACY_MENU_OPTIONS
	ReadIniIfExists("Graphics", "VSync", &FrontEndMenuManager.m_PrefsVsyncDisp);
	ReadIniIfExists("Graphics", "Trails", &CMBlur::BlurOn);
#endif
	ReadIniIfExists("General", "SkinFile", FrontEndMenuManager.m_PrefsSkinFile, 256);
#ifdef RW_GL3
	ReadIniIfExists("Rendering", "GL3Atmosphere", &GL3Atmosphere::Enabled);
#endif
	// HDR / MSAA / shadow cascades: absent keys keep the first-run defaults
	// from GraphicsConfig.h (HDR=1, MSAA=4, 2 cascades).
	ReadIniIfExists("Rendering", "HDR", &graphicsconfig::HdrEnabled());
	ReadIniIfExists("Rendering", "MSAA", &graphicsconfig::MsaaSamples());
	ReadIniIfExists("Rendering", "ShadowCascades", &graphicsconfig::ShadowCascades());
	graphicsconfig::ClampAll();
	ReadIniIfExists("Controller", "Method", &FrontEndMenuManager.m_ControlMethod);
	ReadIniIfExists("General", "Language", &FrontEndMenuManager.m_PrefsLanguage);
	ReadIniIfExists("Display", "ShowHud", &FrontEndMenuManager.m_PrefsShowHud);
	ReadIniIfExists("Display", "RadarMode", &FrontEndMenuManager.m_PrefsRadarMode);
	ReadIniIfExists("Display", "ShowLegends", &FrontEndMenuManager.m_PrefsShowLegends);

#ifdef EXTENDED_COLOURFILTER
	ReadIniIfExists("CustomPipesValues", "PostFXIntensity", &CPostFX::Intensity);
#endif
#ifdef EXTENDED_PIPELINES
	ReadIniIfExists("CustomPipesValues", "NeoVehicleShininess", &CustomPipes::VehicleShininess);
	ReadIniIfExists("CustomPipesValues", "NeoVehicleSpecularity", &CustomPipes::VehicleSpecularity);
	ReadIniIfExists("CustomPipesValues", "PaintClearcoat", &CustomPipes::PaintClearcoat);
	ReadIniIfExists("CustomPipesValues", "PaintRoughness", &CustomPipes::PaintRoughness);
	ReadIniIfExists("CustomPipesValues", "PaintMetallic", &CustomPipes::PaintMetallic);
	ReadIniIfExists("CustomPipesValues", "PaintPearl", &CustomPipes::PaintPearl);
	ReadIniIfExists("CustomPipesValues", "PaintFlakes", &CustomPipes::PaintFlakes);
	ReadIniIfExists("CustomPipesValues", "EnvReflectionMult", &CustomPipes::EnvReflectionMult);
	ReadIniIfExists("CustomPipesValues", "RimlightMult", &CustomPipes::RimlightMult);
	ReadIniIfExists("CustomPipesValues", "LightmapMult", &CustomPipes::LightmapMult);
	ReadIniIfExists("CustomPipesValues", "GlossMult", &CustomPipes::GlossMult);
#endif
	ReadIniIfExists("Rendering", "BackfaceCulling", &gBackfaceCulling);
#ifdef NEW_RENDERER
	ReadIniIfExists("Rendering", "NewRenderer", &gbNewRenderer);
#endif

#ifdef PROPER_SCALING
	ReadIniIfExists("Draw", "ProperScaling", &CDraw::ms_bProperScaling);	
#endif
#ifdef FIX_RADAR
	ReadIniIfExists("Draw", "FixRadar", &CDraw::ms_bFixRadar);	
#endif
#ifdef FIX_SPRITES
	ReadIniIfExists("Draw", "FixSprites", &CDraw::ms_bFixSprites);	
#endif
#ifdef DRAW_GAME_VERSION_TEXT
	ReadIniIfExists("General", "DrawVersionText", &gbDrawVersionText);
#endif
#ifdef NO_MOVIES
	ReadIniIfExists("General", "NoMovies", &gbNoMovies);
#endif

#ifdef CUSTOM_FRONTEND_OPTIONS
	bool migrate = cfg.get("FrontendOptions").size() != 0;
	for (int i = 0; i < MENUPAGES; i++) {
		for (int j = 0; j < NUM_MENUROWS; j++) {
			CMenuScreenCustom::CMenuEntry &option = aScreens[i].m_aEntries[j];
			if (option.m_Action == MENUACTION_NOTHING)
				break;
				
			// CFO check
			if (option.m_Action < MENUACTION_NOTHING && option.m_CFO->save) {
				// Migrate from old .ini to new .ini
				// Old values can only be int8, new ones can contain float if it is slider
				if (migrate && ReadIniIfExists("FrontendOptions", option.m_CFO->save, (int8*)option.m_CFO->value))
					cfg["FrontendOptions"].remove(option.m_CFO->save);
				else if (option.m_Action == MENUACTION_CFO_SLIDER)
					ReadIniIfExists(option.m_CFO->saveCat, option.m_CFO->save, (float*)option.m_CFO->value);
				else
					ReadIniIfExists(option.m_CFO->saveCat, option.m_CFO->save, (int8*)option.m_CFO->value);

				if (option.m_Action == MENUACTION_CFO_SELECT) {
					option.m_CFOSelect->lastSavedValue = option.m_CFOSelect->displayedValue = *(int8*)option.m_CFO->value;
				}
			}
		}
	}
#endif

	// Fetched in above block, but needs evaluation
#ifdef PED_CAR_DENSITY_SLIDERS
	CPopulation::MaxNumberOfPedsInUse = DEFAULT_MAX_NUMBER_OF_PEDS * CIniFile::PedNumberMultiplier;
	CPopulation::MaxNumberOfPedsInUseInterior = DEFAULT_MAX_NUMBER_OF_PEDS_INTERIOR * CIniFile::PedNumberMultiplier;
	CCarCtrl::MaxNumberOfCarsInUse = DEFAULT_MAX_NUMBER_OF_CARS * CIniFile::CarNumberMultiplier;
#endif

	int32 gfxConfigVer = 0;
	ReadIniIfExists("Graphics", "GraphicsConfigVersion", &gfxConfigVer);

	if (!ReadIniIfExists("Graphics", "Quality", &FrontEndMenuManager.m_PrefsMobileGraphics))
		ReadIniIfExists("Graphics", "MobileQuality", &FrontEndMenuManager.m_PrefsMobileGraphics);
	FrontEndMenuManager.m_PrefsMobileGraphics = (int8)graphicspresets::ClampQuality(FrontEndMenuManager.m_PrefsMobileGraphics);

	ReadIniIfExists("Graphics", "ShadowQuality", &FrontEndMenuManager.m_PrefsShadowQuality);
	ReadIniIfExists("Graphics", "ReflectionQuality", &FrontEndMenuManager.m_PrefsReflectionQuality);
	ReadIniIfExists("Graphics", "WaterQuality", &FrontEndMenuManager.m_PrefsWaterQuality);
	ReadIniIfExists("Graphics", "ParticleQuality", &FrontEndMenuManager.m_PrefsParticleQuality);
	FrontEndMenuManager.m_PrefsShadowQuality = (int8)Clamp((int)FrontEndMenuManager.m_PrefsShadowQuality, 0, 2);
	FrontEndMenuManager.m_PrefsReflectionQuality = (int8)Clamp((int)FrontEndMenuManager.m_PrefsReflectionQuality, 0, 2);
	FrontEndMenuManager.m_PrefsWaterQuality = (int8)Clamp((int)FrontEndMenuManager.m_PrefsWaterQuality, 0, 2);
	FrontEndMenuManager.m_PrefsParticleQuality = (int8)Clamp((int)FrontEndMenuManager.m_PrefsParticleQuality, 0, 2);

	if (ReadIniIfExists("Graphics", "TestDrawDistance", &FrontEndMenuManager.m_PrefsTestDrawDist))
		FrontEndMenuManager.m_PrefsTestDrawDist = Clamp(FrontEndMenuManager.m_PrefsTestDrawDist, DRAWDIST_MIN, DRAWDIST_MAX);
	else
		FrontEndMenuManager.m_PrefsTestDrawDist = FrontEndMenuManager.m_PrefsLOD;

#ifdef ALPHA_TEST_EMU
	if (!ReadIniIfExists("Graphics", "AlphaTestEmu", &gAlphaTestEmu))
		ReadIniIfExists("Rendering", "AlphaTestEmu", &gAlphaTestEmu);
#endif
#ifdef LIBRW
	{
		bool tmpBool = true;
		if (ReadIniIfExists("Rendering", "MatFXEnvApplyLight", &tmpBool))
			rw::MatFX::envMapApplyLight = tmpBool ? 1 : 0;
		if (ReadIniIfExists("Rendering", "MatFXEnvFlipU", &tmpBool))
			rw::MatFX::envMapFlipU = tmpBool ? 1 : 0;
		if (ReadIniIfExists("Rendering", "MatFXEnvUseMatColor", &tmpBool))
			rw::MatFX::envMapUseMatColor = tmpBool ? 1 : 0;
	}
#endif
#ifdef EXTENDED_COLOURFILTER
	{
		int32 cf = CPostFX::EffectSwitch;
		if (ReadIniIfExists("Graphics", "ColourFilter", &cf))
			CPostFX::EffectSwitch = Clamp(cf, (int32)CPostFX::POSTFX_OFF, (int32)CPostFX::POSTFX_MOBILE);
		ReadIniIfExists("Graphics", "PostFXBlur", &CPostFX::BlurOn);
		ReadIniIfExists("Graphics", "MotionBlur", &CPostFX::MotionBlurOn);
	}
#endif
#ifdef EXTENDED_PIPELINES
	{
		int32 vp = CustomPipes::VehiclePipeSwitch;
		if (ReadIniIfExists("Graphics", "VehiclePipeline", &vp))
			CustomPipes::VehiclePipeSwitch = Clamp(vp, (int32)CustomPipes::VEHICLEPIPE_MATFX, (int32)CustomPipes::VEHICLEPIPE_NEO);
		ReadIniIfExists("Graphics", "NeoRimLight", &CustomPipes::RimlightEnable);
		ReadIniIfExists("Graphics", "NeoLightMaps", &CustomPipes::LightmapEnable);
		ReadIniIfExists("Graphics", "NeoRoadGloss", &CustomPipes::GlossEnable);
	}
#endif
#ifdef SCREEN_DROPLETS
	ReadIniIfExists("Rendering", "ScreenDroplets", &ScreenDroplets::ms_enabled);
	ReadIniIfExists("Rendering", "ScreenDropletsMoving", &ScreenDroplets::ms_movingEnabled);
#endif
	{
		int32 skyMode = (int32)CCustomSky::GetMode();
		if (ReadIniIfExists("Rendering", "CustomSkyMode", &skyMode))
			CCustomSky::SetMode((CCustomSky::Mode)skyMode);
	}
	{
		int32 maxFps = RsGlobal.maxFPS;
		if (ReadIniIfExists("Rendering", "MaxFPS", &maxFps))
			RsGlobal.maxFPS = Clamp(maxFps, 1, 1000);
	}

	if (gfxConfigVer < graphicspresets::GRAPHICS_CONFIG_VERSION) {
		bool hadAtmosKey = cfg.get("Rendering").has("GL3Atmosphere");
#ifdef RW_GL3
		bool prevAtmos = GL3Atmosphere::Enabled;
#endif
		bool hadDrawDist = cfg.get("Display").has("DrawDistance");
		float prevDrawDist = FrontEndMenuManager.m_PrefsLOD;
		bool hadLightDist = cfg.get("Display").has("LightDistance");
		float prevLightDist = CRenderer::ms_fLightDistScale;

		ApplyGraphicsQualityPreset(FrontEndMenuManager.m_PrefsMobileGraphics, true, false);

#ifdef RW_GL3
		if (hadAtmosKey)
			GL3Atmosphere::Enabled = prevAtmos;
#endif
		if (hadDrawDist) {
			FrontEndMenuManager.m_PrefsLOD = Clamp(prevDrawDist, DRAWDIST_MIN, DRAWDIST_MAX);
			CRenderer::ms_lodDistScale = FrontEndMenuManager.m_PrefsLOD;
			FrontEndMenuManager.m_PrefsTestDrawDist = FrontEndMenuManager.m_PrefsLOD;
		}
		if (hadLightDist)
			CRenderer::ms_fLightDistScale = Clamp(prevLightDist, LIGHTDIST_MIN, LIGHTDIST_MAX);
	}

#ifdef ANDROID
	FrontEndMenuManager.m_PrefsFrameLimiter = 0;
	FrontEndMenuManager.m_PrefsVsync = 0;
	FrontEndMenuManager.m_PrefsVsyncDisp = 0;
	FrontEndMenuManager.m_ControlMethod = CONTROL_STANDARD;
	CCamera::m_bUseMouse3rdPerson = true;
	CVehicle::m_bDisableMouseSteering = true;
#ifdef EXTENDED_COLOURFILTER
	{
		int32 mobilePostFxVer = 0;
		ReadIniIfExists("Graphics", "MobilePostFXVersion", &mobilePostFxVer);
		if (mobilePostFxVer < 1)
			CPostFX::EffectSwitch = CPostFX::POSTFX_OFF;
	}
#endif
#ifdef FREE_CAM
	CCamera::bFreeCam = true;
#endif
#endif

	SyncGraphicsMenuSelections();
	return true;
}

void SaveINISettings()
{
#ifdef IMPROVED_VIDEOMODE
	StoreIni("VideoMode", "Width", FrontEndMenuManager.m_nPrefsWidth);
	StoreIni("VideoMode", "Height", FrontEndMenuManager.m_nPrefsHeight);
	StoreIni("VideoMode", "Depth", FrontEndMenuManager.m_nPrefsDepth);
	StoreIni("VideoMode", "Subsystem", FrontEndMenuManager.m_nPrefsSubsystem);
	// Windowed mode is loaded below in CUSTOM_FRONTEND_OPTIONS section
#else
	StoreIni("Graphics", "VideoMode", FrontEndMenuManager.m_nDisplayVideoMode);
#endif
	StoreIni("Controller", "HeadBob1stPerson", TheCamera.m_bHeadBob);
	StoreIni("Controller", "HorizantalMouseSens", TheCamera.m_fMouseAccelHorzntl);
	StoreIni("Controller", "InvertMouseVertically", MousePointerStateHelper.bInvertVertically);
	StoreIni("Controller", "DisableMouseSteering", CVehicle::m_bDisableMouseSteering);
	StoreIni("Controller", "Vibration", FrontEndMenuManager.m_PrefsUseVibration);
	StoreIni("Audio", "SfxVolume", FrontEndMenuManager.m_PrefsSfxVolume);
	StoreIni("Audio", "MusicVolume", FrontEndMenuManager.m_PrefsMusicVolume);
	StoreIni("Audio", "MP3BoostVolume", FrontEndMenuManager.m_PrefsMP3BoostVolume);
	StoreIni("Audio", "Radio", FrontEndMenuManager.m_PrefsRadioStation);
#ifdef EXTERNAL_3D_SOUND
	StoreIni("Audio", "SpeakerType", FrontEndMenuManager.m_PrefsSpeakers);
	StoreIni("Audio", "Provider", FrontEndMenuManager.m_nPrefsAudio3DProviderIndex);
#endif
	StoreIni("Audio", "DynamicAcoustics", FrontEndMenuManager.m_PrefsDMA);
	StoreIni("Display", "Brightness", FrontEndMenuManager.m_PrefsBrightness);
	StoreIni("Display", "DrawDistance", FrontEndMenuManager.m_PrefsLOD);
	StoreIni("Display", "LightDistance", CRenderer::ms_fLightDistScale);
	StoreIni("Display", "LightDistanceVersion", (int32)2);
	StoreIni("Display", "Subtitles", FrontEndMenuManager.m_PrefsShowSubtitles);
	StoreIni("Graphics", "AspectRatio", FrontEndMenuManager.m_PrefsUseWideScreen);
#ifdef LEGACY_MENU_OPTIONS
	StoreIni("Graphics", "VSync", FrontEndMenuManager.m_PrefsVsyncDisp);
	StoreIni("Graphics", "Trails", (uint8)(CMBlur::BlurOn ? 1 : 0));
#endif
	StoreIni("Graphics", "FrameLimiter", (uint8)(FrontEndMenuManager.m_PrefsFrameLimiter ? 1 : 0));
	StoreIni("General", "SkinFile", FrontEndMenuManager.m_PrefsSkinFile, 256);
	StoreIni("Rendering", "HDR", (int32)graphicsconfig::HdrEnabled());
	StoreIni("Rendering", "MSAA", (int32)graphicsconfig::MsaaSamples());
	StoreIni("Rendering", "ShadowCascades", (int32)graphicsconfig::ShadowCascades());
	StoreIni("Controller", "Method", FrontEndMenuManager.m_ControlMethod);
	StoreIni("General", "Language", FrontEndMenuManager.m_PrefsLanguage);
	StoreIni("Display", "ShowHud", FrontEndMenuManager.m_PrefsShowHud);
	StoreIni("Display", "RadarMode", FrontEndMenuManager.m_PrefsRadarMode);
	StoreIni("Display", "ShowLegends", FrontEndMenuManager.m_PrefsShowLegends);

#ifdef PROPER_SCALING	
	StoreIni("Draw", "ProperScaling", (uint8)(CDraw::ms_bProperScaling ? 1 : 0));
#endif
#ifdef FIX_RADAR
	StoreIni("Draw", "FixRadar", (uint8)(CDraw::ms_bFixRadar ? 1 : 0));
#endif
#ifdef FIX_SPRITES
	StoreIni("Draw", "FixSprites", (uint8)(CDraw::ms_bFixSprites ? 1 : 0));
#endif
#ifdef DRAW_GAME_VERSION_TEXT
	StoreIni("General", "DrawVersionText", (uint8)(gbDrawVersionText ? 1 : 0));
#endif
#ifdef NO_MOVIES
	StoreIni("General", "NoMovies", (uint8)(gbNoMovies ? 1 : 0));
#endif
#ifdef CUSTOM_FRONTEND_OPTIONS
	for (int i = 0; i < MENUPAGES; i++) {
		for (int j = 0; j < NUM_MENUROWS; j++) {
			CMenuScreenCustom::CMenuEntry &option = aScreens[i].m_aEntries[j];
			if (option.m_Action == MENUACTION_NOTHING)
				break;
				
			if (option.m_Action < MENUACTION_NOTHING && option.m_CFO->save) {
				if (option.m_Action == MENUACTION_CFO_SLIDER)
					StoreIni(option.m_CFO->saveCat, option.m_CFO->save, *(float*)option.m_CFO->value);
				else
					StoreIni(option.m_CFO->saveCat, option.m_CFO->save, *(int8*)option.m_CFO->value);
			}
		}
	}
#endif

	StoreIni("Graphics", "GraphicsConfigVersion", (int32)graphicspresets::GRAPHICS_CONFIG_VERSION);
	StoreIni("Graphics", "Quality", (int8)graphicspresets::ClampQuality(FrontEndMenuManager.m_PrefsMobileGraphics));
	StoreIni("Graphics", "MobileQuality", (int8)graphicspresets::ClampQuality(FrontEndMenuManager.m_PrefsMobileGraphics));
	StoreIni("Graphics", "ShadowQuality", (int8)Clamp((int)FrontEndMenuManager.m_PrefsShadowQuality, 0, 2));
	StoreIni("Graphics", "ReflectionQuality", (int8)Clamp((int)FrontEndMenuManager.m_PrefsReflectionQuality, 0, 2));
	StoreIni("Graphics", "WaterQuality", (int8)Clamp((int)FrontEndMenuManager.m_PrefsWaterQuality, 0, 2));
	StoreIni("Graphics", "ParticleQuality", (int8)Clamp((int)FrontEndMenuManager.m_PrefsParticleQuality, 0, 2));
	StoreIni("Graphics", "TestDrawDistance", FrontEndMenuManager.m_PrefsTestDrawDist);
#ifdef ALPHA_TEST_EMU
	StoreIni("Graphics", "AlphaTestEmu", (uint8)(gAlphaTestEmu ? 1 : 0));
#endif
#ifdef EXTENDED_COLOURFILTER
	StoreIni("Graphics", "ColourFilter", (int32)CPostFX::EffectSwitch);
	StoreIni("Graphics", "PostFXBlur", (uint8)(CPostFX::BlurOn ? 1 : 0));
	StoreIni("Graphics", "MotionBlur", (uint8)(CPostFX::MotionBlurOn ? 1 : 0));
	StoreIni("CustomPipesValues", "PostFXIntensity", CPostFX::Intensity);
#endif
#ifdef EXTENDED_PIPELINES
	StoreIni("Graphics", "VehiclePipeline", (int32)CustomPipes::VehiclePipeSwitch);
	StoreIni("Graphics", "NeoRimLight", (uint8)(CustomPipes::RimlightEnable ? 1 : 0));
	StoreIni("Graphics", "NeoLightMaps", (uint8)(CustomPipes::LightmapEnable ? 1 : 0));
	StoreIni("Graphics", "NeoRoadGloss", (uint8)(CustomPipes::GlossEnable ? 1 : 0));
	StoreIni("CustomPipesValues", "NeoVehicleShininess", CustomPipes::VehicleShininess);
	StoreIni("CustomPipesValues", "NeoVehicleSpecularity", CustomPipes::VehicleSpecularity);
	StoreIni("CustomPipesValues", "PaintClearcoat", CustomPipes::PaintClearcoat);
	StoreIni("CustomPipesValues", "PaintRoughness", CustomPipes::PaintRoughness);
	StoreIni("CustomPipesValues", "PaintMetallic", CustomPipes::PaintMetallic);
	StoreIni("CustomPipesValues", "PaintPearl", CustomPipes::PaintPearl);
	StoreIni("CustomPipesValues", "PaintFlakes", CustomPipes::PaintFlakes);
	StoreIni("CustomPipesValues", "EnvReflectionMult", CustomPipes::EnvReflectionMult);
	StoreIni("CustomPipesValues", "RimlightMult", CustomPipes::RimlightMult);
	StoreIni("CustomPipesValues", "LightmapMult", CustomPipes::LightmapMult);
	StoreIni("CustomPipesValues", "GlossMult", CustomPipes::GlossMult);
#endif
#ifdef RW_GL3
	StoreIni("Rendering", "GL3Atmosphere", (uint8)(GL3Atmosphere::Enabled ? 1 : 0));
#endif
	StoreIni("Rendering", "BackfaceCulling", (uint8)(gBackfaceCulling ? 1 : 0));
#ifdef NEW_RENDERER
	StoreIni("Rendering", "NewRenderer", (uint8)(gbNewRenderer ? 1 : 0));
#endif
#ifdef LIBRW
	StoreIni("Rendering", "MatFXEnvApplyLight", (uint8)(rw::MatFX::envMapApplyLight ? 1 : 0));
	StoreIni("Rendering", "MatFXEnvFlipU", (uint8)(rw::MatFX::envMapFlipU ? 1 : 0));
	StoreIni("Rendering", "MatFXEnvUseMatColor", (uint8)(rw::MatFX::envMapUseMatColor ? 1 : 0));
#endif
#ifdef SCREEN_DROPLETS
	StoreIni("Rendering", "ScreenDroplets", (uint8)(ScreenDroplets::ms_enabled ? 1 : 0));
	StoreIni("Rendering", "ScreenDropletsMoving", (uint8)(ScreenDroplets::ms_movingEnabled ? 1 : 0));
#endif
	StoreIni("Rendering", "CustomSkyMode", (int32)CCustomSky::GetMode());
	StoreIni("Rendering", "MaxFPS", (int32)RsGlobal.maxFPS);

#if defined(ANDROID) && defined(EXTENDED_COLOURFILTER)
	StoreIni("Graphics", "MobilePostFXVersion", (int32)1);
#endif

	if(!ini.write(cfg))
		REVC_LOG_ERROR("Could not save reVC.ini");
	else
		REVC_LOG_INFO("Saved settings to reVC.ini");
}

#endif

#ifdef DEBUGMENU
void WeaponCheat1();
void WeaponCheat2();
void WeaponCheat3();
void HealthCheat();
void VehicleCheat(int model);
void BlowUpCarsCheat();
void ChangePlayerCheat();
void MayhemCheat();
void EverybodyAttacksPlayerCheat();
void WeaponsForAllCheat();
void FastTimeCheat();
void SlowTimeCheat();
void MoneyCheat();
void ArmourCheat();
void WantedLevelUpCheat();
void WantedLevelDownCheat();
void SunnyWeatherCheat();
void CloudyWeatherCheat();
void RainyWeatherCheat();
void FoggyWeatherCheat();
void FastWeatherCheat();
void OnlyRenderWheelsCheat();
void StrongGripCheat();
void SpecialCarCheats();
void PickUpChicksCheat();

DebugMenuEntry *carCol1;
DebugMenuEntry *carCol2;

void
SpawnCar(int id)
{
	CVector playerpos;
	CStreaming::RequestModel(id, 0);
	CStreaming::LoadAllRequestedModels(false);
	if(CStreaming::HasModelLoaded(id)){
		playerpos = FindPlayerCoors();
		int node;
		if(!CModelInfo::IsBoatModel(id)){
			node = ThePaths.FindNodeClosestToCoors(playerpos, 0, 100.0f, false, false);
			if(node < 0)
				return;
		}

		CVehicle *v = CCarCtrl::GetNewVehicleDependingOnCarModel(id, RANDOM_VEHICLE);
		if(v == nil)
			return;

		v->bHasBeenOwnedByPlayer = true;
		if(carCol1)
			DebugMenuEntrySetAddress(carCol1, &v->m_currentColour1);
		if(carCol2)
			DebugMenuEntrySetAddress(carCol2, &v->m_currentColour2);

		if(CModelInfo::IsBoatModel(id))
			v->SetPosition(TheCamera.GetPosition() + TheCamera.GetForward()*15.0f);
		else
			v->SetPosition(ThePaths.m_pathNodes[node].GetPosition());

		v->GetMatrix().GetPosition().z += 4.0f;
		v->SetOrientation(0.0f, 0.0f, 3.49f);
		v->SetStatus(STATUS_ABANDONED);
		v->m_nDoorLock = CARLOCK_UNLOCKED;
		CWorld::Add(v);
	}
}

static void
FixCar(void)
{
	CVehicle *veh = FindPlayerVehicle();
	if(veh == nil)
		return;
	veh->m_fHealth = 1000.0f;
	if(veh->IsAutomobile()){
		((CAutomobile*)veh)->Damage.SetEngineStatus(0);
		((CAutomobile*)veh)->Fix();
	}else if(veh->IsBike()){
		((CBike*)veh)->Fix();
	}
}

#ifdef MAP_ENHANCEMENTS
static void
TeleportToWaypoint(void)
{
	if (CRadar::TargetMarkerId == -1)
		return;
	CEntity* pEntityToTeleport = FindPlayerEntity();
	CVector vNewPos = CRadar::TargetMarkerPos;
	CStreaming::LoadScene(vNewPos);
	CStreaming::LoadSceneCollision(vNewPos);
	vNewPos.z = CWorld::FindGroundZForCoord(vNewPos.x, vNewPos.y) + pEntityToTeleport->GetDistanceFromCentreOfMassToBaseOfModel();
	pEntityToTeleport->Teleport(vNewPos);
}
#endif

static void
SwitchCarCollision(void)
{
	if (FindPlayerVehicle() && FindPlayerVehicle()->IsAutomobile())
		FindPlayerVehicle()->bUsesCollision = !FindPlayerVehicle()->bUsesCollision;
}

static void
ToggleComedy(void)
{
	CVehicle *veh = FindPlayerVehicle();
	if(veh == nil)
		return;
	veh->bComedyControls = !veh->bComedyControls;
}

static void
PlaceOnRoad(void)
{
	CVehicle *veh = FindPlayerVehicle();
	if(veh == nil)
		return;

	if(veh->IsAutomobile())
		((CAutomobile*)veh)->PlaceOnRoadProperly();
}

static void
ResetCamStatics(void)
{
	TheCamera.Cams[TheCamera.ActiveCam].ResetStatics = true;
}

static const char *carnames[] = {
	"landstal", "idaho", "stinger", "linerun", "peren", "sentinel", "rio", "firetruk", "trash", "stretch", "manana",
	"infernus", "voodoo", "pony", "mule", "cheetah", "ambulan", "fbicar", "moonbeam", "esperant", "taxi", "washing",
	"bobcat", "mrwhoop", "bfinject", "hunter", "police", "enforcer", "securica", "banshee", "predator", "bus",
	"rhino", "barracks", "cuban", "chopper", "angel", "coach", "cabbie", "stallion", "rumpo", "rcbandit", "romero",
	"packer", "sentxs", "admiral", "squalo", "seaspar", "pizzaboy", "gangbur", "airtrain", "deaddodo", "speeder",
	"reefer", "tropic", "flatbed", "yankee", "caddy", "zebra", "topfun", "skimmer", "pcj600", "faggio", "freeway",
	"rcbaron", "rcraider", "glendale", "oceanic", "sanchez", "sparrow", "patriot", "lovefist", "coastg", "dinghy",
	"hermes", "sabre", "sabretur", "pheonix", "walton", "regina", "comet", "deluxo", "burrito", "spand", "marquis",
	"baggage", "kaufman", "maverick", "vcnmav", "rancher", "fbiranch", "virgo", "greenwoo", "jetmax", "hotring",
	"sandking", "blistac", "polmav", "boxville", "benson", "mesa", "rcgoblin", "hotrina", "hotrinb",
	"bloodra", "bloodrb", "vicechee"
};

static CTweakVar** TweakVarsList;
static int TweakVarsListSize = -1;
static bool bAddTweakVarsNow = false;
static const char *pTweakVarsDefaultPath = NULL;

void CTweakVars::Add(CTweakVar *var)
{
	if(TweakVarsListSize == -1) {
		TweakVarsList = (CTweakVar**)malloc(64 * sizeof(CTweakVar*));
		TweakVarsListSize = 0;
	}
	if(TweakVarsListSize > 63)
		TweakVarsList = (CTweakVar**) realloc(TweakVarsList, (TweakVarsListSize + 1) * sizeof(CTweakVar*));

	TweakVarsList[TweakVarsListSize++] = var;
//	TweakVarsList.push_back(var);
	
	if ( bAddTweakVarsNow )
		var->AddDBG(pTweakVarsDefaultPath);
}

void CTweakVars::AddDBG(const char *path)
{
	pTweakVarsDefaultPath = path;

	for(int i = 0; i < TweakVarsListSize; ++i)
		TweakVarsList[i]->AddDBG(pTweakVarsDefaultPath);
	
	bAddTweakVarsNow = true;
}

void CTweakSwitch::AddDBG(const char *path)
{		
	DebugMenuEntry *e = DebugMenuAddVar(m_pPath == NULL ? path : m_pPath, m_pVarName, (int32_t *)m_pIntVar, m_pFunc, 1, m_nMin, m_nMax, m_aStr);
	DebugMenuEntrySetWrap(e, true);
}
	
void CTweakFunc::AddDBG  (const char *path) { DebugMenuAddCmd     (m_pPath == NULL ? path : m_pPath, m_pVarName, m_pFunc); }
void CTweakBool::AddDBG  (const char *path) { DebugMenuAddVarBool8(m_pPath == NULL ? path : m_pPath, m_pVarName, (int8_t *)m_pBoolVar,  NULL); }
void CTweakInt8::AddDBG  (const char *path) { DebugMenuAddVar     (m_pPath == NULL ? path : m_pPath, m_pVarName, (int8_t *)m_pIntVar,   NULL, m_nStep, m_nLoawerBound, m_nUpperBound, NULL); }
void CTweakUInt8::AddDBG (const char *path) { DebugMenuAddVar     (m_pPath == NULL ? path : m_pPath, m_pVarName, (uint8_t *)m_pIntVar,  NULL, m_nStep, m_nLoawerBound, m_nUpperBound, NULL); }
void CTweakInt16::AddDBG (const char *path) { DebugMenuAddVar     (m_pPath == NULL ? path : m_pPath, m_pVarName, (int16_t *)m_pIntVar,  NULL, m_nStep, m_nLoawerBound, m_nUpperBound, NULL); }
void CTweakUInt16::AddDBG(const char *path) { DebugMenuAddVar     (m_pPath == NULL ? path : m_pPath, m_pVarName, (uint16_t *)m_pIntVar, NULL, m_nStep, m_nLoawerBound, m_nUpperBound, NULL); }
void CTweakInt32::AddDBG (const char *path) { DebugMenuAddVar     (m_pPath == NULL ? path : m_pPath, m_pVarName, (int32_t *)m_pIntVar,  NULL, m_nStep, m_nLoawerBound, m_nUpperBound, NULL); }
void CTweakUInt32::AddDBG(const char *path) { DebugMenuAddVar     (m_pPath == NULL ? path : m_pPath, m_pVarName, (uint32_t *)m_pIntVar, NULL, m_nStep, m_nLoawerBound, m_nUpperBound, NULL); }
void CTweakFloat::AddDBG (const char *path) { DebugMenuAddVar     (m_pPath == NULL ? path : m_pPath, m_pVarName, (float *)m_pIntVar,    NULL, m_nStep, m_nLoawerBound, m_nUpperBound); }

/*
static const char *wt[] = {
			"Sunny", "Cloudy", "Rainy", "Foggy"
		};

SETTWEAKPATH("TEST");		
TWEAKSWITCH(CWeather::NewWeatherType, 0, 3, wt, NULL);
*/

void
switchWeather(void)
{
	CWeather::StreamAfterRainTimer = 0;
}

static uint8 s_tuningCol1 = 0;
static uint8 s_tuningCol2 = 0;
static uint8 s_tuningCol3 = 0;
static uint8 s_tuningCol4 = 0;
static int32 s_tuningPaintjob = -1;

static int32 s_slotSelectedOption[NUM_VEHICLE_UPGRADES];
static int32 s_slotMappedSlot[NUM_VEHICLE_UPGRADES];
static std::vector<int32> s_slotPartIds[NUM_VEHICLE_UPGRADES];
static std::vector<std::string> s_slotOptionNames[NUM_VEHICLE_UPGRADES];
static std::vector<const char *> s_slotOptionPtrs[NUM_VEHICLE_UPGRADES];

static int32 s_wheelSelectedOption[NUM_WHEELS];
static std::vector<int32> s_wheelPartIds[NUM_WHEELS];
static std::vector<std::string> s_wheelOptionNames[NUM_WHEELS];
static std::vector<const char *> s_wheelOptionPtrs[NUM_WHEELS];

static std::vector<WeaponCatalogEntry> s_weaponCatalogEntries;
static std::vector<std::string> s_weaponCatalogNames;
static std::vector<const char *> s_weaponCatalogPtrs;
static size_t s_weaponCatalogModelCount = 0;
static size_t s_weaponCatalogBoundCount = 0;
static int32 s_selectedWeaponIndex = 0;
static int32 s_selectedWeaponAmmo = 500;

static void RefreshVehicleTuningCatalog(void);

static void
SetTuningHelpMessage(const char *ascii)
{
	if(ascii == nil || ascii[0] == '\0')
		return;
	AsciiToUnicode(ascii, gUString);
	CHud::SetHelpMessage(gUString, true);
}

static bool
PreloadVehicleUpgradeModel(int32 partId)
{
	if(partId < 0 || partId >= MODELINFOSIZE || CModelInfo::GetModelInfo(partId) == nil)
		return false;
	if(CStreaming::HasVehicleUpgradeLoaded(partId))
		return true;

	int16 linkedId = CVehicleModelInfo::ms_linkedUpgrades.FindOtherUpgrade((int16)partId);
	{
#if defined(CUSTOM_MODELS) && defined(CUSTOM_BPC_TEXDB)
		CCustomModels::ScopedBlockingLoad blockingScope;
		CCustomModels::ScopedImmediateTextures immTexScope;
#endif
		CStreaming::RequestVehicleUpgrade(partId, STREAMFLAGS_DEPENDENCY);
		CStreaming::LoadAllRequestedModels(false);
#if defined(CUSTOM_MODELS) && defined(CUSTOM_BPC_TEXDB)
		CCustomModels::UpgradeModelTexturesImmediate(partId);
		if(linkedId >= 0)
			CCustomModels::UpgradeModelTexturesImmediate(linkedId);
#endif
	}
	return CStreaming::HasVehicleUpgradeLoaded(partId);
}

static bool
InstallVehiclePartWithStreaming(CVehicle *veh, int32 partId)
{
	if(veh == nil || !veh->IsAutomobile())
		return false;
	if(!PreloadVehicleUpgradeModel(partId))
		return false;
	veh->AddVehicleUpgrade(partId);
	return true;
}

#ifdef CUSTOM_MODELS
static int32
ResolveBrPartModelId(int32 brModel)
{
	int32 mapped = CCustomModels::ResolveSourceModelId(brModel);
	if(mapped >= 0 && mapped < MODELINFOSIZE && CModelInfo::GetModelInfo(mapped) != nil)
		return mapped;
	if(brModel >= 0 && brModel < MODELINFOSIZE && CModelInfo::GetModelInfo(brModel) != nil)
		return brModel;
	return -1;
}
#endif

static int32
FindUpgradeModelForVehicle(CVehicle *veh, int32 targetModKind, const char *const *fallbackNames, int32 numFallbackNames)
{
	if(veh == nil)
		return -1;
	CVehicleModelInfo *vmi = (CVehicleModelInfo*)CModelInfo::GetModelInfo(veh->GetModelIndex());
	if(vmi){
		for(int32 i = 0; i < NUM_MODEL_UPGRADES; i++){
			int16 id = vmi->m_anUpgrades[i];
			if(id < 0 || id >= MODELINFOSIZE)
				continue;
			CBaseModelInfo *pmi = CModelInfo::GetModelInfo(id);
			if(pmi && pmi->m_nVehicleMod == targetModKind)
				return id;
		}
	}
#ifdef CUSTOM_MODELS
	std::vector<brvehicle::Upgrade> brUpgrades;
	CCustomModels::GetVehicleUpgrades(veh->GetModelIndex(), brUpgrades);
	for(size_t i = 0; i < brUpgrades.size(); i++){
		if(brUpgrades[i].slot == targetModKind){
			int32 partId = ResolveBrPartModelId(brUpgrades[i].model);
			if(partId >= 0)
				return partId;
		}
	}
#endif
	for(int32 i = 0; i < numFallbackNames; i++){
		int partId = -1;
		CBaseModelInfo *pmi = CModelInfo::GetModelInfo(fallbackNames[i], &partId);
		if(pmi && partId >= 0)
			return partId;
	}
	return -1;
}

static void
SyncTuningColoursAndPaintjob(CVehicle *veh)
{
	if(veh == nil){
		s_tuningCol1 = 0;
		s_tuningCol2 = 0;
		s_tuningCol3 = 0;
		s_tuningCol4 = 0;
		s_tuningPaintjob = -1;
		return;
	}
	veh->GetColours(s_tuningCol1, s_tuningCol2, s_tuningCol3, s_tuningCol4);
	s_tuningPaintjob = veh->GetPaintjob();
}

static void
OnTuningColourChanged(void)
{
	CVehicle *veh = FindPlayerVehicle();
	if(veh == nil)
		return;
	veh->SetColours(s_tuningCol1, s_tuningCol2, s_tuningCol3, s_tuningCol4);
}

static void
OnTuningPaintjobChanged(void)
{
	CVehicle *veh = FindPlayerVehicle();
	if(veh == nil)
		return;
	CVehicleModelInfo *vmi = (CVehicleModelInfo*)CModelInfo::GetModelInfo(veh->GetModelIndex());
	if(vmi == nil)
		return;
	int32 numRemaps = vmi->GetNumRemaps();
	if(numRemaps <= 0){
		s_tuningPaintjob = -1;
		veh->SetPaintjob(-1);
		return;
	}
	if(s_tuningPaintjob >= numRemaps)
		s_tuningPaintjob = numRemaps - 1;
	if(s_tuningPaintjob < -1)
		s_tuningPaintjob = -1;

	if(s_tuningPaintjob >= 0){
		int32 txdSlot = vmi->m_anRemapTxds[s_tuningPaintjob];
		if(txdSlot >= 0){
#if defined(CUSTOM_MODELS) && defined(CUSTOM_BPC_TEXDB)
			CCustomModels::ScopedBlockingLoad blockingScope;
			CCustomModels::ScopedImmediateTextures immTexScope;
#endif
			CStreaming::RequestTxd(txdSlot, STREAMFLAGS_KEEP_IN_MEMORY);
			CStreaming::LoadAllRequestedModels(false);
		}
	}
	veh->SetPaintjob(s_tuningPaintjob);
	veh->ApplyRemapTexture();
}

static void
ApplyVehicleNitro(CVehicle *veh, bool enable, int8 boosts)
{
	if(veh == nil || !veh->IsAutomobile()){
		SetTuningHelpMessage("Enter a car first");
		return;
	}
	CAutomobile *car = (CAutomobile*)veh;
	static const char *const kNitroNames[] = { "nto_b_s", "nto_b_l", "nto_b_tw" };
	if(enable){
		int32 nitroModel = FindUpgradeModelForVehicle(veh, VEHICLE_MOD_UPGRADE_NITRO, kNitroNames, 3);
		if(nitroModel >= 0)
			InstallVehiclePartWithStreaming(veh, nitroModel);
		car->NitrousControl(boosts);
		SetTuningHelpMessage("Nitro installed (Fire: LCtrl / LMB / Num0)");
	}else{
		if(veh->m_anUpgrades[VEHICLE_MOD_UPGRADE_NITRO] >= 0)
			veh->RemoveVehicleUpgrade(veh->m_anUpgrades[VEHICLE_MOD_UPGRADE_NITRO]);
		car->NitrousControl(-1);
		SetTuningHelpMessage("Nitro removed");
	}
}

static void
ApplyVehicleHydraulics(CVehicle *veh, bool enable)
{
	if(veh == nil || !veh->IsAutomobile()){
		SetTuningHelpMessage("Enter a car first");
		return;
	}
	static const char *const kHydNames[] = { "hydralics" };
	if(enable){
		int32 hydModel = FindUpgradeModelForVehicle(veh, VEHICLE_MOD_UPGRADE_HYDRAULICS, kHydNames, 1);
		if(hydModel >= 0)
			InstallVehiclePartWithStreaming(veh, hydModel);
		veh->SetHydraulicsInstalled(true);
		SetTuningHelpMessage("Hydraulics installed (Hop: Shift | Tilt: I/J/K/L or Num4/5/6/9)");
	}else{
		if(veh->m_anUpgrades[VEHICLE_MOD_UPGRADE_HYDRAULICS] >= 0)
			veh->RemoveVehicleUpgrade(veh->m_anUpgrades[VEHICLE_MOD_UPGRADE_HYDRAULICS]);
		veh->SetHydraulicsInstalled(false);
		SetTuningHelpMessage("Hydraulics removed");
	}
}

static void
ToggleNitroInfCmd(void)
{
	CVehicle *veh = FindPlayerVehicle();
	if(veh == nil || !veh->IsAutomobile()){
		SetTuningHelpMessage("Enter a car first");
		return;
	}
	ApplyVehicleNitro(veh, !veh->HasNitro(), 101);
	RefreshVehicleTuningCatalog();
}

static void
InstallNitro10Cmd(void)
{
	CVehicle *veh = FindPlayerVehicle();
	if(veh == nil || !veh->IsAutomobile()){
		SetTuningHelpMessage("Enter a car first");
		return;
	}
	ApplyVehicleNitro(veh, true, 10);
	RefreshVehicleTuningCatalog();
}

static void
TriggerNitroNowCmd(void)
{
	CVehicle *veh = FindPlayerVehicle();
	if(veh == nil || !veh->IsAutomobile()){
		SetTuningHelpMessage("Enter a car first");
		return;
	}
	if(!veh->HasNitro() || veh->GetNitroBoosts() == 0)
		ApplyVehicleNitro(veh, true, 101);
	((CAutomobile*)veh)->SetNitroActive(true);
	SetTuningHelpMessage("Nitro triggered");
}

static void
ToggleHydraulicsCmd(void)
{
	CVehicle *veh = FindPlayerVehicle();
	if(veh == nil || !veh->IsAutomobile()){
		SetTuningHelpMessage("Enter a car first");
		return;
	}
	ApplyVehicleHydraulics(veh, !veh->AreHydraulicsInstalled());
	RefreshVehicleTuningCatalog();
}

static void
ApplySlotSelection(int index)
{
	if(index < 0 || index >= NUM_VEHICLE_UPGRADES)
		return;
	CVehicle *veh = FindPlayerVehicle();
	if(veh == nil || !veh->IsAutomobile())
		return;
	int32 slot = s_slotMappedSlot[index];
	if(slot < 0 || slot >= NUM_VEHICLE_UPGRADES)
		return;

	int32 sel = s_slotSelectedOption[index];
	if(sel <= 0){
		if(veh->m_anUpgrades[slot] >= 0)
			veh->RemoveVehicleUpgrade(veh->m_anUpgrades[slot]);
		if(slot == VEHICLE_MOD_UPGRADE_HYDRAULICS)
			veh->SetHydraulicsInstalled(false);
		else if(slot == VEHICLE_MOD_UPGRADE_NITRO)
			((CAutomobile*)veh)->NitrousControl(-1);
		return;
	}

	if(sel - 1 >= (int32)s_slotPartIds[index].size())
		return;
	int32 partId = s_slotPartIds[index][sel - 1];
	if(!InstallVehiclePartWithStreaming(veh, partId)){
		SetTuningHelpMessage("Upgrade model is not available in archives");
		int32 current = veh->m_anUpgrades[slot];
		s_slotSelectedOption[index] = 0;
		for(size_t k = 0; k < s_slotPartIds[index].size(); k++){
			if(s_slotPartIds[index][k] == current){
				s_slotSelectedOption[index] = (int32)k + 1;
				break;
			}
		}
	}
}

template<int Index>
static void OnTuningSlotChanged(void)
{
	ApplySlotSelection(Index);
}

typedef void (*TuningSlotCallbackFn)(void);
static const TuningSlotCallbackFn kTuningSlotCallbacks[NUM_VEHICLE_UPGRADES] = {
	OnTuningSlotChanged<0>,  OnTuningSlotChanged<1>,  OnTuningSlotChanged<2>,
	OnTuningSlotChanged<3>,  OnTuningSlotChanged<4>,  OnTuningSlotChanged<5>,
	OnTuningSlotChanged<6>,  OnTuningSlotChanged<7>,  OnTuningSlotChanged<8>,
	OnTuningSlotChanged<9>,  OnTuningSlotChanged<10>, OnTuningSlotChanged<11>,
	OnTuningSlotChanged<12>, OnTuningSlotChanged<13>, OnTuningSlotChanged<14>,
	OnTuningSlotChanged<15>, OnTuningSlotChanged<16>, OnTuningSlotChanged<17>
};

static void
ApplyWheelSelection(int setIdx)
{
	if(setIdx < 0 || setIdx >= NUM_WHEELS)
		return;
	CVehicle *veh = FindPlayerVehicle();
	if(veh == nil || !veh->IsAutomobile())
		return;

	int32 sel = s_wheelSelectedOption[setIdx];
	if(sel <= 0){
		if(veh->m_anUpgrades[VEHICLE_MOD_REPLACEMENT_WHEEL] >= 0)
			veh->RemoveVehicleUpgrade(veh->m_anUpgrades[VEHICLE_MOD_REPLACEMENT_WHEEL]);
		return;
	}

	if(sel - 1 >= (int32)s_wheelPartIds[setIdx].size())
		return;
	int32 wheelId = s_wheelPartIds[setIdx][sel - 1];
	if(InstallVehiclePartWithStreaming(veh, wheelId)){
		for(int s = 0; s < NUM_WHEELS; s++){
			if(s != setIdx)
				s_wheelSelectedOption[s] = 0;
		}
	}else{
		SetTuningHelpMessage("Wheel model is not available in archives");
		s_wheelSelectedOption[setIdx] = 0;
	}
}

template<int SetIdx>
static void OnWheelOptionChanged(void)
{
	ApplyWheelSelection(SetIdx);
}

static const TuningSlotCallbackFn kWheelCallbacks[NUM_WHEELS] = {
	OnWheelOptionChanged<0>, OnWheelOptionChanged<1>,
	OnWheelOptionChanged<2>, OnWheelOptionChanged<3>,
	OnWheelOptionChanged<4>, OnWheelOptionChanged<5>,
	OnWheelOptionChanged<6>, OnWheelOptionChanged<7>,
	OnWheelOptionChanged<8>, OnWheelOptionChanged<9>,
	OnWheelOptionChanged<10>, OnWheelOptionChanged<11>
};

static std::vector<VehicleTuningSlotCatalog>
CollectCurrentVehicleCatalog(CVehicle *veh)
{
	std::vector<VehicleTuningSlotCatalog> empty;
	if(veh == nil || !veh->IsAutomobile())
		return empty;

	CVehicleModelInfo *vmi = (CVehicleModelInfo*)CModelInfo::GetModelInfo(veh->GetModelIndex());
	if(vmi == nil)
		return empty;

	std::vector<int32> extraParts;
#ifdef CUSTOM_MODELS
	std::vector<brvehicle::Upgrade> brUpgrades;
	CCustomModels::GetVehicleUpgrades(veh->GetModelIndex(), brUpgrades);
	for(size_t i = 0; i < brUpgrades.size(); i++){
		int32 partId = ResolveBrPartModelId(brUpgrades[i].model);
		if(partId >= 0)
			extraParts.push_back(partId);
	}
#endif

	return BuildVehicleTuningCatalog(
		vmi->m_anUpgrades, NUM_MODEL_UPGRADES,
		extraParts, veh->m_anUpgrades, NUM_VEHICLE_UPGRADES,
		[veh](int32 partId, int32 &outSlot, std::string &outName) -> bool {
			bool brCustom = false;
			if(!veh->ResolveUpgradeSlot(partId, outSlot, brCustom))
				return false;
			CBaseModelInfo *pmi = CModelInfo::GetModelInfo(partId);
			if(pmi == nil)
				return false;
			char buf[64];
			const char *mname = pmi->GetModelName();
			snprintf(buf, sizeof(buf), "%s", (mname && mname[0]) ? mname : "part");
			outName = buf;
			return true;
		});
}

static void
RefreshVehicleTuningCatalog(void)
{
	CVehicle *veh = FindPlayerVehicle();
	SyncTuningColoursAndPaintjob(veh);

	DebugMenuClearMenu("Vehicle Tuning|Compatible Parts");
	DebugMenuClearMenu("Vehicle Tuning|Wheels");

	if(veh == nil){
		DebugMenuAddCmd("Vehicle Tuning|Compatible Parts", "Enter a car first", nil);
		DebugMenuAddCmd("Vehicle Tuning|Wheels", "Enter a car first", nil);
		return;
	}
	if(!veh->IsAutomobile()){
		DebugMenuAddCmd("Vehicle Tuning|Compatible Parts", "Parts only apply to cars", nil);
		DebugMenuAddCmd("Vehicle Tuning|Wheels", "Wheels only apply to cars", nil);
		return;
	}

	std::vector<VehicleTuningSlotCatalog> catalog = CollectCurrentVehicleCatalog(veh);
	int32 count = (int32)catalog.size();
	if(count > NUM_VEHICLE_UPGRADES)
		count = NUM_VEHICLE_UPGRADES;

	if(count == 0){
		DebugMenuAddCmd("Vehicle Tuning|Compatible Parts", "No model parts (use Nitro/Hydraulics/Colors)", nil);
	}else{
		for(int32 i = 0; i < count; i++){
			const VehicleTuningSlotCatalog &grp = catalog[(size_t)i];
			s_slotMappedSlot[i] = grp.slot;
			s_slotSelectedOption[i] = grp.selectedOption;
			s_slotPartIds[i].clear();
			s_slotOptionNames[i].clear();
			s_slotOptionPtrs[i].clear();

			s_slotOptionNames[i].push_back("Stock");
			for(size_t k = 0; k < grp.parts.size(); k++){
				s_slotPartIds[i].push_back(grp.parts[k].modelId);
				s_slotOptionNames[i].push_back(grp.parts[k].label);
			}
			for(size_t k = 0; k < s_slotOptionNames[i].size(); k++)
				s_slotOptionPtrs[i].push_back(s_slotOptionNames[i][k].c_str());

			DebugMenuEntry *e = DebugMenuAddVar("Vehicle Tuning|Compatible Parts",
				grp.slotName.c_str(), &s_slotSelectedOption[i],
				kTuningSlotCallbacks[i], 1, 0, (int32)s_slotPartIds[i].size(),
				s_slotOptionPtrs[i].data());
			DebugMenuEntrySetWrap(e, true);
		}
	}

	static const char *const kWheelSetNames[NUM_WHEELS] = {
		"Offroad Wheels", "Tuning Wheels", "Sport Wheels", "Classic Wheels",
		"Wheel Set 5", "Wheel Set 6", "Wheel Set 7", "Wheel Set 8",
		"Wheel Set 9", "Wheel Set 10", "Wheel Set 11", "Wheel Set 12"
	};
	int32 installedWheelId = veh->m_anUpgrades[VEHICLE_MOD_REPLACEMENT_WHEEL];
	bool anyWheels = false;
	for(int setIdx = 0; setIdx < NUM_WHEELS; setIdx++){
		s_wheelSelectedOption[setIdx] = 0;
		s_wheelPartIds[setIdx].clear();
		s_wheelOptionNames[setIdx].clear();
		s_wheelOptionPtrs[setIdx].clear();

		int32 numWheels = CVehicleModelInfo::GetNumWheelUpgrades(setIdx);
		if(numWheels <= 0)
			continue;

		s_wheelOptionNames[setIdx].push_back("Stock");
		for(int32 w = 0; w < numWheels; w++){
			int32 wid = CVehicleModelInfo::GetWheelUpgrade(setIdx, w);
			CBaseModelInfo *wmi = (wid >= 0 && wid < MODELINFOSIZE) ? CModelInfo::GetModelInfo(wid) : nil;
			if(wmi == nil)
				continue;
			s_wheelPartIds[setIdx].push_back(wid);
			const char *wname = wmi->GetModelName();
			s_wheelOptionNames[setIdx].push_back((wname && wname[0]) ? wname : "wheel");
			if(wid == installedWheelId)
				s_wheelSelectedOption[setIdx] = (int32)s_wheelPartIds[setIdx].size();
		}
		if(s_wheelPartIds[setIdx].empty())
			continue;

		anyWheels = true;
		for(size_t k = 0; k < s_wheelOptionNames[setIdx].size(); k++)
			s_wheelOptionPtrs[setIdx].push_back(s_wheelOptionNames[setIdx][k].c_str());

		DebugMenuEntry *e = DebugMenuAddVar("Vehicle Tuning|Wheels",
			kWheelSetNames[setIdx], &s_wheelSelectedOption[setIdx],
			kWheelCallbacks[setIdx], 1, 0, (int32)s_wheelPartIds[setIdx].size(),
			s_wheelOptionPtrs[setIdx].data());
		DebugMenuEntrySetWrap(e, true);
	}
	if(!anyWheels)
		DebugMenuAddCmd("Vehicle Tuning|Wheels", "No wheel upgrades loaded", nil);
}

static void
InstallAllCompatibleTuningCmd(void)
{
	CVehicle *veh = FindPlayerVehicle();
	if(veh == nil || !veh->IsAutomobile()){
		SetTuningHelpMessage("Enter a car first");
		return;
	}

	std::vector<VehicleTuningSlotCatalog> catalog = CollectCurrentVehicleCatalog(veh);
	std::vector<int32> parts = CollectFirstPartPerSlotForInstallAll(catalog);
	int32 fittedCount = 0;
	for(size_t i = 0; i < parts.size(); i++){
		if(InstallVehiclePartWithStreaming(veh, parts[i]))
			fittedCount++;
	}

	// Ensure nitro and hydraulics are enabled even for cars without 3D part entries.
	ApplyVehicleHydraulics(veh, true);
	ApplyVehicleNitro(veh, true, 101);
	RefreshVehicleTuningCatalog();

	char msg[128];
	snprintf(msg, sizeof(msg), "Full tuning applied (%d parts + Nitro + Hydraulics)", fittedCount);
	SetTuningHelpMessage(msg);
}

static void
RemoveAllTuningCmd(void)
{
	CVehicle *veh = FindPlayerVehicle();
	if(veh == nil)
		return;
	veh->RemoveAllUpgrades();
	veh->SetHydraulicsInstalled(false);
	if(veh->IsAutomobile())
		((CAutomobile*)veh)->NitrousControl(-1);
	RefreshVehicleTuningCatalog();
	SetTuningHelpMessage("All tuning removed");
}

static void
GivePlayerWeaponWithStreaming(const WeaponCatalogEntry &entry, int32 requestedAmmo, bool showHud)
{
	eWeaponType wt = entry.weaponType;
	CPlayerPed *ped = FindPlayerPed();
	if(ped == nil || !IsSelectablePlayerWeapon(wt))
		return;
	CWeaponInfo *wi = CWeaponInfo::GetWeaponInfo(wt);
	if(wi == nil)
		return;

	const int32 primaryModelId = (entry.modelId >= 0) ? entry.modelId : wi->m_nModelId;
	std::vector<int32> modelIds;
	CollectWeaponModelsToPreload(primaryModelId, wi->m_nModel2Id, wt, MI_BOMB, modelIds);

	std::vector<uint8> prevFlags(modelIds.size(), 0);
	std::vector<bool> requested(modelIds.size(), false);
	{
#if defined(CUSTOM_MODELS) && defined(CUSTOM_BPC_TEXDB)
		CCustomModels::ScopedBlockingLoad blockingScope;
		CCustomModels::ScopedImmediateTextures immTexScope;
#endif
		for(size_t i = 0; i < modelIds.size(); i++){
			int32 id = modelIds[i];
			if(id < 0 || id >= MODELINFOSIZE)
				continue;
			CBaseModelInfo *wmi = CModelInfo::GetModelInfo(id);
			if(wmi == nil || wmi->GetModelType() != MITYPE_WEAPON)
				continue;
			prevFlags[i] = CStreaming::ms_aInfoForModel[id].m_flags;
			CStreaming::RequestModel(id, STREAMFLAGS_DONT_REMOVE);
			requested[i] = true;
		}
		CStreaming::EnsureAnimGroupLoaded(wi->m_AnimToPlay, false);
		CStreaming::LoadAllRequestedModels(false);
#if defined(CUSTOM_MODELS) && defined(CUSTOM_BPC_TEXDB)
		for(size_t i = 0; i < modelIds.size(); i++){
			if(requested[i])
				CCustomModels::UpgradeModelTexturesImmediate(modelIds[i]);
		}
#endif
	}

	int32 finalAmmo = ResolveRequestedWeaponAmmo(wi->m_nWeaponSlot, requestedAmmo);
	ped->GiveWeapon(wt, (uint32)finalAmmo, true);
	ped->SetSlotWeaponModelOverride((int32)wi->m_nWeaponSlot, entry.modelId);

	for(size_t i = 0; i < modelIds.size(); i++){
		if(requested[i] && !(prevFlags[i] & STREAMFLAGS_DONT_REMOVE))
			CStreaming::SetModelIsDeletable(modelIds[i]);
	}

	if(ShouldEquipWeaponNow(wi->m_nWeaponSlot, ped->InVehicle()))
		ped->SetCurrentWeapon(wt);

	if(showHud){
		const char *label = !entry.name.empty() ? entry.name.c_str() : CWeaponInfo::GetWeaponName(wt);
		char msg[96];
		snprintf(msg, sizeof(msg), "Weapon given: %s (%d)", label, finalAmmo);
		SetTuningHelpMessage(msg);
	}
}

static void
GivePlayerWeaponWithStreaming(eWeaponType wt, int32 requestedAmmo, bool showHud)
{
	WeaponCatalogEntry entry;
	entry.weaponType = wt;
	entry.modelId = -1;
	entry.name = CWeaponInfo::GetWeaponName(wt);
	GivePlayerWeaponWithStreaming(entry, requestedAmmo, showHud);
}

static void
GiveSelectedWeaponCmd(void)
{
	if(s_selectedWeaponIndex < 0 || s_selectedWeaponIndex >= (int32)s_weaponCatalogEntries.size())
		return;
	GivePlayerWeaponWithStreaming(s_weaponCatalogEntries[(size_t)s_selectedWeaponIndex], s_selectedWeaponAmmo, true);
}

static void
GiveBestArsenalCmd(void)
{
	std::vector<eWeaponType> arsenal = GetBestArsenalPerSlot();
	for(size_t i = 0; i < arsenal.size(); i++)
		GivePlayerWeaponWithStreaming(arsenal[i], s_selectedWeaponAmmo, false);
	SetTuningHelpMessage("Full arsenal equipped");
}

static void
ClearAllWeaponsCmd(void)
{
	CPlayerPed *ped = FindPlayerPed();
	if(ped){
		ped->ClearWeapons();
		SetTuningHelpMessage("All weapons cleared");
	}
}

enum { MAX_QUICK_GIVE_WEAPON_CALLBACKS = 128 };

template<int Idx>
static void OnQuickGiveWeapon(void)
{
	if(Idx >= 0 && Idx < (int)s_weaponCatalogEntries.size())
		GivePlayerWeaponWithStreaming(s_weaponCatalogEntries[(size_t)Idx], s_selectedWeaponAmmo, true);
}

#define QUICK_WEAP_CB_8(base) \
	OnQuickGiveWeapon<(base)+0>, OnQuickGiveWeapon<(base)+1>, OnQuickGiveWeapon<(base)+2>, OnQuickGiveWeapon<(base)+3>, \
	OnQuickGiveWeapon<(base)+4>, OnQuickGiveWeapon<(base)+5>, OnQuickGiveWeapon<(base)+6>, OnQuickGiveWeapon<(base)+7>

static const TriggerFunc kQuickGiveWeaponCallbacks[MAX_QUICK_GIVE_WEAPON_CALLBACKS] = {
	QUICK_WEAP_CB_8(0),   QUICK_WEAP_CB_8(8),   QUICK_WEAP_CB_8(16),  QUICK_WEAP_CB_8(24),
	QUICK_WEAP_CB_8(32),  QUICK_WEAP_CB_8(40),  QUICK_WEAP_CB_8(48),  QUICK_WEAP_CB_8(56),
	QUICK_WEAP_CB_8(64),  QUICK_WEAP_CB_8(72),  QUICK_WEAP_CB_8(80),  QUICK_WEAP_CB_8(88),
	QUICK_WEAP_CB_8(96),  QUICK_WEAP_CB_8(104), QUICK_WEAP_CB_8(112), QUICK_WEAP_CB_8(120)
};
#undef QUICK_WEAP_CB_8

static void
RebuildWeaponCatalogMenu(bool force)
{
	size_t weaponModelCount = 0;
	std::vector<ExtraWeaponModelDesc> extraModels;
	for(int32 id = 0; id < MODELINFOSIZE; id++){
		CBaseModelInfo *mi = CModelInfo::GetModelInfo(id);
		if(mi && mi->GetModelType() == MITYPE_WEAPON){
			weaponModelCount++;
			ExtraWeaponModelDesc desc;
			desc.modelId = id;
			desc.name = mi->GetModelName();
#ifdef CUSTOM_MODELS
			desc.animHint = CCustomWorld::GetWeaponIdeAnimName(id);
#endif
			extraModels.push_back(desc);
		}
	}
	std::vector<eWeaponType> baseTypes = GetSelectablePlayerWeaponTypes();
	std::set<int32> boundModelIds;
	for(size_t i = 0; i < baseTypes.size(); i++){
		CWeaponInfo *wi = CWeaponInfo::GetWeaponInfo(baseTypes[i]);
		if(wi){
			if(wi->m_nModelId >= 0)
				boundModelIds.insert(wi->m_nModelId);
			if(wi->m_nModel2Id >= 0)
				boundModelIds.insert(wi->m_nModel2Id);
		}
	}
	if(!force && weaponModelCount == s_weaponCatalogModelCount &&
	   boundModelIds.size() == s_weaponCatalogBoundCount &&
	   !s_weaponCatalogEntries.empty())
		return;
	s_weaponCatalogModelCount = weaponModelCount;
	s_weaponCatalogBoundCount = boundModelIds.size();

	std::set<std::string> existingNamesLower;
	s_weaponCatalogEntries.clear();
	for(size_t i = 0; i < baseTypes.size(); i++){
		eWeaponType wt = baseTypes[i];
		WeaponCatalogEntry entry;
		entry.weaponType = wt;
		entry.modelId = -1;
		entry.name = CWeaponInfo::GetWeaponName(wt);
		existingNamesLower.insert(LowerWeaponCatalogStr(entry.name.c_str()));
		s_weaponCatalogEntries.push_back(entry);
	}
	AppendExtraWeaponCatalogEntries(boundModelIds, existingNamesLower, extraModels, s_weaponCatalogEntries);

	s_weaponCatalogNames.clear();
	s_weaponCatalogPtrs.clear();
	for(size_t i = 0; i < s_weaponCatalogEntries.size(); i++)
		s_weaponCatalogNames.push_back(s_weaponCatalogEntries[i].name);
	for(size_t i = 0; i < s_weaponCatalogNames.size(); i++)
		s_weaponCatalogPtrs.push_back(s_weaponCatalogNames[i].c_str());

	if(s_selectedWeaponIndex < 0 || s_selectedWeaponIndex >= (int32)s_weaponCatalogEntries.size())
		s_selectedWeaponIndex = 0;

	DebugMenuClearMenu("Weapons");
	if(!s_weaponCatalogPtrs.empty()){
		DebugMenuEntry *e = DebugMenuAddVar("Weapons", "Selected Weapon", &s_selectedWeaponIndex, nil,
			1, 0, (int32)s_weaponCatalogPtrs.size() - 1, s_weaponCatalogPtrs.data());
		DebugMenuEntrySetWrap(e, true);
	}
	DebugMenuAddVar("Weapons", "Ammo", &s_selectedWeaponAmmo, nil, 50, 1, 9999, nil);
	DebugMenuAddCmd("Weapons", "Give & Equip Selected", GiveSelectedWeaponCmd);
	DebugMenuAddCmd("Weapons", "Weapon Set 1 (Thug)", WeaponCheat1);
	DebugMenuAddCmd("Weapons", "Weapon Set 2 (Pro)", WeaponCheat2);
	DebugMenuAddCmd("Weapons", "Weapon Set 3 (Nutter)", WeaponCheat3);
	DebugMenuAddCmd("Weapons", "Give All (Best per Slot)", GiveBestArsenalCmd);
	DebugMenuAddCmd("Weapons", "Clear All Weapons", ClearAllWeaponsCmd);

	for(size_t i = 0; i < s_weaponCatalogEntries.size() && i < MAX_QUICK_GIVE_WEAPON_CALLBACKS; i++){
		DebugMenuAddCmd("Weapons|Quick Give Single Weapon",
			s_weaponCatalogNames[i].c_str(), kQuickGiveWeaponCallbacks[i]);
	}
}

static void
OnDebugMenuSaveGraphicsINI(void)
{
	SyncGraphicsMenuSelections();
#ifdef LOAD_INI_SETTINGS
	SaveINISettings();
#endif
}

static void
OnDebugGraphicsEnabledChanged(void)
{
#ifdef RW_GL3
	CCustomTimecycle::ReapplyAtmosphere(GL3Atmosphere::Enabled);
#endif
	OnDebugMenuSaveGraphicsINI();
}

static void
OnDebugGraphicsQualityChanged(void)
{
	ApplyGraphicsQualityPreset(FrontEndMenuManager.m_PrefsMobileGraphics, false, true);
}

static void
OnDebugDrawDistanceChanged(void)
{
	FrontEndMenuManager.m_PrefsLOD = Clamp(FrontEndMenuManager.m_PrefsLOD, DRAWDIST_MIN, DRAWDIST_MAX);
	CRenderer::ms_lodDistScale = FrontEndMenuManager.m_PrefsLOD;
	FrontEndMenuManager.m_PrefsTestDrawDist = FrontEndMenuManager.m_PrefsLOD;
	OnDebugMenuSaveGraphicsINI();
}

static void
OnDebugVsyncChanged(void)
{
#ifdef LEGACY_MENU_OPTIONS
	FrontEndMenuManager.m_PrefsVsync = FrontEndMenuManager.m_PrefsVsyncDisp;
#endif
	OnDebugMenuSaveGraphicsINI();
}

static void
OnDebugMenuOpened(void)
{
	RefreshVehicleTuningCatalog();
	RebuildWeaponCatalogMenu(false);
}

void
DebugMenuPopulate(void)
{
	if(1){
		static const char *weathers[] = {
			"Sunny", "Cloudy", "Rainy", "Foggy", "Extrasunny", "Stormy"
		};
		static const char *extracols[] = {
			"1 - Malibu club",
			"2 - Strib club",
			"3 - Hotel",
			"4 - Bank",
			"5 - Police HQ",
			"6 - Mall",
			"7 - Rifle Range",
			"8 - Mansion",
			"9 - Dirt ring",
			"10 - Blood ring",
			"11 - Hot ring",
			"12 - Concert hall",
			"13 - Auntie Poulets",
			"14 - Intro at docks",
			"15 - Biker bar",
			"16 - Intro cafe",
			"17 - Studio",
			"18", "19", "20", "21", "22", "23", "24"
		};
		DebugMenuEntry *e;
		e = DebugMenuAddVar("Time & Weather", "Current Hour", &CClock::GetHoursRef(), nil, 1, 0, 23, nil);
		DebugMenuEntrySetWrap(e, true);
		e = DebugMenuAddVar("Time & Weather", "Current Minute", &CClock::GetMinutesRef(),
			[](){ CWeather::InterpolationValue = CClock::GetMinutes()/60.0f; }, 1, 0, 59, nil);
			DebugMenuEntrySetWrap(e, true);
		e = DebugMenuAddVar("Time & Weather", "Old Weather", (int16*)&CWeather::OldWeatherType, switchWeather, 1, 0, 5, weathers);
		DebugMenuEntrySetWrap(e, true);
		e = DebugMenuAddVar("Time & Weather", "New Weather", (int16*)&CWeather::NewWeatherType, switchWeather, 1, 0, 5, weathers);
		DebugMenuEntrySetWrap(e, true);
		DebugMenuAddVarBool32("Time & Weather", "Extracolours On", &CTimeCycle::m_bExtraColourOn, nil);
		DebugMenuAddVar("Time & Weather", "Extracolour", &CTimeCycle::m_ExtraColour, nil, 1, 0, 23, extracols);
		DebugMenuAddVar("Time & Weather", "Time scale", (float*)&CTimer::GetTimeScale(), nil, 0.1f, 0.0f, 10.0f);

		DebugMenuAddCmd("Cheats", "Weapon set 1", WeaponCheat1);
		DebugMenuAddCmd("Cheats", "Weapon set 2", WeaponCheat2);
		DebugMenuAddCmd("Cheats", "Weapon set 3", WeaponCheat3);
		DebugMenuAddCmd("Cheats", "Money", MoneyCheat);
		DebugMenuAddCmd("Cheats", "Health", HealthCheat);
		DebugMenuAddCmd("Cheats", "Wanted level up", WantedLevelUpCheat);
		DebugMenuAddCmd("Cheats", "Wanted level down", WantedLevelDownCheat);
		DebugMenuAddCmd("Cheats", "Tank", []() { VehicleCheat(MI_TAXI); });
		DebugMenuAddCmd("Cheats", "Blow up cars", BlowUpCarsCheat);
		DebugMenuAddCmd("Cheats", "Change player", ChangePlayerCheat);
		DebugMenuAddCmd("Cheats", "Mayhem", MayhemCheat);
		DebugMenuAddCmd("Cheats", "Everybody attacks player", EverybodyAttacksPlayerCheat);
		DebugMenuAddCmd("Cheats", "Weapons for all", WeaponsForAllCheat);
		DebugMenuAddCmd("Cheats", "Fast time", FastTimeCheat);
		DebugMenuAddCmd("Cheats", "Slow time", SlowTimeCheat);
		DebugMenuAddCmd("Cheats", "Armour", ArmourCheat);
		DebugMenuAddCmd("Cheats", "Sunny weather", SunnyWeatherCheat);
		DebugMenuAddCmd("Cheats", "Cloudy weather", CloudyWeatherCheat);
		DebugMenuAddCmd("Cheats", "Rainy weather", RainyWeatherCheat);
		DebugMenuAddCmd("Cheats", "Foggy weather", FoggyWeatherCheat);
		DebugMenuAddCmd("Cheats", "Fast weather", FastWeatherCheat);
		DebugMenuAddCmd("Cheats", "Only render wheels", OnlyRenderWheelsCheat);
		DebugMenuAddCmd("Cheats", "Strong grip", StrongGripCheat);
		DebugMenuAddCmd("Cheats", "Special car", SpecialCarCheats);
		DebugMenuAddCmd("Cheats", "Pickup chicks", PickUpChicksCheat);

		static int spawnCarId = MI_LANDSTAL;
		e = DebugMenuAddVar("Spawn", "Spawn Car ID", &spawnCarId, nil, 1, MI_LANDSTAL, MI_VICECHEE, carnames);
		DebugMenuEntrySetWrap(e, true);
		DebugMenuAddCmd("Spawn", "Spawn Car", [](){
			if(spawnCarId == MI_CHOPPER ||
			   spawnCarId == MI_AIRTRAIN ||
			   spawnCarId == MI_DEADDODO)
				return;
			SpawnCar(spawnCarId);
		});
		static uint8 dummy;
		carCol1 = DebugMenuAddVar("Spawn", "First colour", &dummy, nil, 1, 0, 255, nil);
		carCol2 = DebugMenuAddVar("Spawn", "Second colour", &dummy, nil, 1, 0, 255, nil);
		DebugMenuAddCmd("Spawn", "Spawn Stinger", [](){ SpawnCar(MI_STINGER); });
		DebugMenuAddCmd("Spawn", "Spawn Infernus", [](){ SpawnCar(MI_INFERNUS); });
		DebugMenuAddCmd("Spawn", "Spawn Cheetah", [](){ SpawnCar(MI_CHEETAH); });
		DebugMenuAddCmd("Spawn", "Spawn Phoenix", [](){ SpawnCar(MI_PHEONIX); });
		DebugMenuAddCmd("Spawn", "Spawn Banshee", [](){ SpawnCar(MI_BANSHEE); });
		DebugMenuAddCmd("Spawn", "Spawn Esperanto", [](){ SpawnCar(MI_ESPERANT); });
		DebugMenuAddCmd("Spawn", "Spawn Stallion", [](){ SpawnCar(MI_STALLION); });
		DebugMenuAddCmd("Spawn", "Spawn Admiral", [](){ SpawnCar(MI_ADMIRAL); });
		DebugMenuAddCmd("Spawn", "Spawn Washington", [](){ SpawnCar(MI_WASHING); });
		DebugMenuAddCmd("Spawn", "Spawn Taxi", [](){ SpawnCar(MI_TAXI); });
		DebugMenuAddCmd("Spawn", "Spawn Police", [](){ SpawnCar(MI_POLICE); });
		DebugMenuAddCmd("Spawn", "Spawn Enforcer", [](){ SpawnCar(MI_ENFORCER); });
		DebugMenuAddCmd("Spawn", "Spawn Cuban", [](){ SpawnCar(MI_CUBAN); });
		DebugMenuAddCmd("Spawn", "Spawn Voodoo", [](){ SpawnCar(MI_VOODOO); });
		DebugMenuAddCmd("Spawn", "Spawn BF injection", [](){ SpawnCar(MI_BFINJECT); });
		DebugMenuAddCmd("Spawn", "Spawn Maverick", [](){ SpawnCar(MI_MAVERICK); });
		DebugMenuAddCmd("Spawn", "Spawn VCN Maverick", [](){ SpawnCar(MI_VCNMAV); });
		DebugMenuAddCmd("Spawn", "Spawn Sparrow", [](){ SpawnCar(MI_SPARROW); });
		DebugMenuAddCmd("Spawn", "Spawn Sea Sparrow", [](){ SpawnCar(MI_SEASPAR); });
		DebugMenuAddCmd("Spawn", "Spawn Hunter", [](){ SpawnCar(MI_HUNTER); });
		DebugMenuAddCmd("Spawn", "Spawn Rhino", [](){ SpawnCar(MI_RHINO); });
		DebugMenuAddCmd("Spawn", "Spawn Firetruck", [](){ SpawnCar(MI_FIRETRUCK); });
		DebugMenuAddCmd("Spawn", "Spawn Predator", [](){ SpawnCar(MI_PREDATOR); });
		DebugMenuAddCmd("Spawn", "Spawn PCJ 600", [](){ SpawnCar(MI_PCJ600); });
		DebugMenuAddCmd("Spawn", "Spawn Faggio", [](){ SpawnCar(MI_FAGGIO); });
		DebugMenuAddCmd("Spawn", "Spawn Freeway", [](){ SpawnCar(MI_FREEWAY); });
		DebugMenuAddCmd("Spawn", "Spawn Squalo", [](){ SpawnCar(MI_SQUALO); });
		DebugMenuAddCmd("Spawn", "Spawn Skimmer", [](){ SpawnCar(MI_SKIMMER); });

		static const char *gfxQualityNames[] = { "Low", "Medium", "High" };
		static const char *customSkyModeNames[] = { "Auto", "SkyBox", "SkyDome", "Vanilla" };

		DebugMenuAddCmd("Graphics", "Enable Graphics (Defaults)", [](){
			EnableRecommendedGraphics(true);
		});
#ifdef RW_GL3
		DebugMenuAddVarBool8("Graphics", "Graphics", &GL3Atmosphere::Enabled, OnDebugGraphicsEnabledChanged);
#endif
		e = DebugMenuAddVar("Graphics", "Quality", &FrontEndMenuManager.m_PrefsMobileGraphics,
			OnDebugGraphicsQualityChanged, (int8)1,
			(int8)CMenuManager::MOBILE_GFX_LOW, (int8)CMenuManager::MOBILE_GFX_HIGH, gfxQualityNames);
		DebugMenuEntrySetWrap(e, true);
		DebugMenuAddVar("Graphics", "Draw Distance", &FrontEndMenuManager.m_PrefsLOD,
			OnDebugDrawDistanceChanged, 0.05f, DRAWDIST_MIN, DRAWDIST_MAX);
		DebugMenuAddVar("Graphics", "Light Distance", &CRenderer::ms_fLightDistScale,
			OnDebugMenuSaveGraphicsINI, 0.1f, LIGHTDIST_MIN, LIGHTDIST_MAX);
		DebugMenuAddCmd("Graphics", "Save Graphics Settings (INI)", OnDebugMenuSaveGraphicsINI);

		e = DebugMenuAddVar("Graphics|Advanced", "Shadow Quality", &FrontEndMenuManager.m_PrefsShadowQuality,
			OnDebugMenuSaveGraphicsINI, (int8)1, (int8)0, (int8)2, gfxQualityNames);
		DebugMenuEntrySetWrap(e, true);
		e = DebugMenuAddVar("Graphics|Advanced", "Reflection Quality", &FrontEndMenuManager.m_PrefsReflectionQuality,
			OnDebugMenuSaveGraphicsINI, (int8)1, (int8)0, (int8)2, gfxQualityNames);
		DebugMenuEntrySetWrap(e, true);
		e = DebugMenuAddVar("Graphics|Advanced", "Water Reflection", &FrontEndMenuManager.m_PrefsWaterQuality,
			OnDebugMenuSaveGraphicsINI, (int8)1, (int8)0, (int8)2, gfxQualityNames);
		DebugMenuEntrySetWrap(e, true);
		e = DebugMenuAddVar("Graphics|Advanced", "Particle Quality", &FrontEndMenuManager.m_PrefsParticleQuality,
			OnDebugMenuSaveGraphicsINI, (int8)1, (int8)0, (int8)2, gfxQualityNames);
		DebugMenuEntrySetWrap(e, true);
		e = DebugMenuAddVar("Graphics|Advanced", "Custom Sky Mode", &CCustomSky::GetModeRef(),
			OnDebugMenuSaveGraphicsINI, 1, CCustomSky::MODE_AUTO, CCustomSky::MODE_OFF, customSkyModeNames);
		DebugMenuEntrySetWrap(e, true);
#ifdef SCREEN_DROPLETS
		DebugMenuAddVarBool8("Graphics|Advanced", "Screen Droplets", &ScreenDroplets::ms_enabled, OnDebugMenuSaveGraphicsINI);
		DebugMenuAddVarBool8("Graphics|Advanced", "Moving Droplets", &ScreenDroplets::ms_movingEnabled, OnDebugMenuSaveGraphicsINI);
#endif
#ifdef EXTENDED_COLOURFILTER
		static const char *filternames[] = { "None", "Simple", "Normal", "Mobile" };
		e = DebugMenuAddVar("Graphics|Advanced", "Colourfilter", &CPostFX::EffectSwitch,
			OnDebugMenuSaveGraphicsINI, 1, CPostFX::POSTFX_OFF, CPostFX::POSTFX_MOBILE, filternames);
		DebugMenuEntrySetWrap(e, true);
		DebugMenuAddVar("Graphics|Advanced", "Intensity", &CPostFX::Intensity, OnDebugMenuSaveGraphicsINI, 0.05f, 0.0f, 10.0f);
		DebugMenuAddVarBool8("Graphics|Advanced", "Blur", &CPostFX::BlurOn, OnDebugMenuSaveGraphicsINI);
		DebugMenuAddVarBool8("Graphics|Advanced", "Motion Blur", &CPostFX::MotionBlurOn, OnDebugMenuSaveGraphicsINI);
#endif
		DebugMenuAddVarBool8("Graphics|Advanced", "Trails", &CMBlur::BlurOn, OnDebugMenuSaveGraphicsINI);
		DebugMenuAddVar("Graphics|Advanced", "Drunkness", &CMBlur::Drunkness, OnDebugMenuSaveGraphicsINI, 0.05f, 0.0f, 1.0f);
		DebugMenuAddVarBool8("Graphics|Advanced", "Backface Culling", &gBackfaceCulling, OnDebugMenuSaveGraphicsINI);
#ifdef ALPHA_TEST_EMU
		DebugMenuAddVarBool8("Graphics|Advanced", "Alpha Test Emu", &gAlphaTestEmu, OnDebugMenuSaveGraphicsINI);
#endif
#ifdef LIBRW
		DebugMenuAddVarBool32("Graphics|Advanced", "MatFX env map apply light", &rw::MatFX::envMapApplyLight, OnDebugMenuSaveGraphicsINI);
		DebugMenuAddVarBool32("Graphics|Advanced", "MatFX env map flip U", &rw::MatFX::envMapFlipU, OnDebugMenuSaveGraphicsINI);
		DebugMenuAddVarBool32("Graphics|Advanced", "MatFX env map use matcolor", &rw::MatFX::envMapUseMatColor, OnDebugMenuSaveGraphicsINI);
#endif
#ifdef EXTENDED_PIPELINES
		static const char *vehpipenames[] = { "MatFX", "Neo" };
		e = DebugMenuAddVar("Graphics|Advanced", "Vehicle Pipeline", &CustomPipes::VehiclePipeSwitch,
			OnDebugMenuSaveGraphicsINI, 1, CustomPipes::VEHICLEPIPE_MATFX, CustomPipes::VEHICLEPIPE_NEO, vehpipenames);
		DebugMenuEntrySetWrap(e, true);
		DebugMenuAddVar("Graphics|Advanced", "Neo Vehicle Shininess", &CustomPipes::VehicleShininess, OnDebugMenuSaveGraphicsINI, 0.1f, 0.0f, 1.0f);
		DebugMenuAddVar("Graphics|Advanced", "Neo Vehicle Specularity", &CustomPipes::VehicleSpecularity, OnDebugMenuSaveGraphicsINI, 0.1f, 0.0f, 1.0f);
		DebugMenuAddVar("Graphics|Advanced", "Car Paint Clearcoat", &CustomPipes::PaintClearcoat, OnDebugMenuSaveGraphicsINI, 0.05f, 0.0f, 2.0f);
		DebugMenuAddVar("Graphics|Advanced", "Car Paint Roughness", &CustomPipes::PaintRoughness, OnDebugMenuSaveGraphicsINI, 0.01f, 0.02f, 0.45f);
		DebugMenuAddVar("Graphics|Advanced", "Car Paint Metallic", &CustomPipes::PaintMetallic, OnDebugMenuSaveGraphicsINI, 0.05f, 0.0f, 1.0f);
		DebugMenuAddVar("Graphics|Advanced", "Car Paint Pearl", &CustomPipes::PaintPearl, OnDebugMenuSaveGraphicsINI, 0.05f, 0.0f, 1.0f);
		DebugMenuAddVar("Graphics|Advanced", "Car Paint Flakes", &CustomPipes::PaintFlakes, OnDebugMenuSaveGraphicsINI, 0.05f, 0.0f, 1.0f);
		DebugMenuAddVar("Graphics|Advanced", "Env Reflection Mult", &CustomPipes::EnvReflectionMult, OnDebugMenuSaveGraphicsINI, 0.05f, 0.0f, 3.0f);
		DebugMenuAddVarBool8("Graphics|Advanced", "Neo Ped Rim Light", &CustomPipes::RimlightEnable, OnDebugMenuSaveGraphicsINI);
		DebugMenuAddVar("Graphics|Advanced", "Neo Ped Rim Light Mult", &CustomPipes::RimlightMult, OnDebugMenuSaveGraphicsINI, 0.1f, 0.0f, 1.0f);
		DebugMenuAddVarBool8("Graphics|Advanced", "Neo World Lightmaps", &CustomPipes::LightmapEnable, OnDebugMenuSaveGraphicsINI);
		DebugMenuAddVar("Graphics|Advanced", "Neo World Lightmaps Mult", &CustomPipes::LightmapMult, OnDebugMenuSaveGraphicsINI, 0.1f, 0.0f, 1.0f);
		DebugMenuAddVarBool8("Graphics|Advanced", "Neo Road Gloss", &CustomPipes::GlossEnable, OnDebugMenuSaveGraphicsINI);
		DebugMenuAddVar("Graphics|Advanced", "Neo Road Gloss Mult", &CustomPipes::GlossMult, OnDebugMenuSaveGraphicsINI, 0.1f, 0.0f, 1.0f);
#endif

		e = DebugMenuAddVar("Graphics Quality", "Quality Level", &FrontEndMenuManager.m_PrefsMobileGraphics,
			OnDebugGraphicsQualityChanged, (int8)1,
			(int8)CMenuManager::MOBILE_GFX_LOW, (int8)CMenuManager::MOBILE_GFX_HIGH, gfxQualityNames);
		DebugMenuEntrySetWrap(e, true);
		DebugMenuAddCmd("Graphics Quality", "Low", [](){
			ApplyGraphicsQualityPreset(CMenuManager::MOBILE_GFX_LOW, false, true);
		});
		DebugMenuAddCmd("Graphics Quality", "Medium", [](){
			ApplyGraphicsQualityPreset(CMenuManager::MOBILE_GFX_MEDIUM, false, true);
		});
		DebugMenuAddCmd("Graphics Quality", "High", [](){
			ApplyGraphicsQualityPreset(CMenuManager::MOBILE_GFX_HIGH, false, true);
		});
		DebugMenuAddCmd("Graphics Quality", "Reset Graphics Defaults (High)", [](){
			EnableRecommendedGraphics(true);
		});

		DebugMenuAddVarBool8("Render", "Draw hud", &CHud::m_Wants_To_Draw_Hud, nil);
#ifdef PROPER_SCALING	
		DebugMenuAddVarBool8("Render", "Proper Scaling", &CDraw::ms_bProperScaling, OnDebugMenuSaveGraphicsINI);
#endif
#ifdef FIX_RADAR
		DebugMenuAddVarBool8("Render", "Fix Radar", &CDraw::ms_bFixRadar, OnDebugMenuSaveGraphicsINI);
#endif
#ifdef FIX_SPRITES
		DebugMenuAddVarBool8("Render", "Fix Sprites", &CDraw::ms_bFixSprites, OnDebugMenuSaveGraphicsINI);
#endif
		DebugMenuAddVarBool8("Render", "Backface Culling", &gBackfaceCulling, OnDebugMenuSaveGraphicsINI);
		DebugMenuAddVarBool8("Render", "Alpha test Emu", &gAlphaTestEmu, OnDebugMenuSaveGraphicsINI);
		DebugMenuAddVarBool8("Render", "Frame limiter", &FrontEndMenuManager.m_PrefsFrameLimiter, OnDebugMenuSaveGraphicsINI);
		DebugMenuAddVarBool8("Render", "VSynch", &FrontEndMenuManager.m_PrefsVsyncDisp, OnDebugVsyncChanged);
		DebugMenuAddVar("Render", "Max FPS", &RsGlobal.maxFPS, OnDebugMenuSaveGraphicsINI, 1, 1, 1000, nil);
#ifdef NEW_RENDERER
		DebugMenuAddVarBool8("Render", "New Renderer", &gbNewRenderer, OnDebugMenuSaveGraphicsINI);
extern bool gbRenderRoads;
extern bool gbRenderEverythingBarRoads;
extern bool gbRenderFadingInUnderwaterEntities;
extern bool gbRenderFadingInEntities;
extern bool gbRenderWater;
extern bool gbRenderBoats;
extern bool gbRenderVehicles;
extern bool gbRenderWorld0;
extern bool gbRenderWorld1;
extern bool gbRenderWorld2;
		DebugMenuAddVarBool8("Debug Render", "gbRenderRoads", &gbRenderRoads, nil);
		DebugMenuAddVarBool8("Debug Render", "gbRenderEverythingBarRoads", &gbRenderEverythingBarRoads, nil);
		DebugMenuAddVarBool8("Debug Render", "gbRenderFadingInUnderwaterEntities", &gbRenderFadingInUnderwaterEntities, nil);
		DebugMenuAddVarBool8("Debug Render", "gbRenderFadingInEntities", &gbRenderFadingInEntities, nil);
		DebugMenuAddVarBool8("Debug Render", "gbRenderWater", &gbRenderWater, nil);
		DebugMenuAddVarBool8("Debug Render", "gbRenderBoats", &gbRenderBoats, nil);
		DebugMenuAddVarBool8("Debug Render", "gbRenderVehicles", &gbRenderVehicles, nil);
		DebugMenuAddVarBool8("Debug Render", "gbRenderWorld0", &gbRenderWorld0, nil);
		DebugMenuAddVarBool8("Debug Render", "gbRenderWorld1", &gbRenderWorld1, nil);
		DebugMenuAddVarBool8("Debug Render", "gbRenderWorld2", &gbRenderWorld2, nil);
#endif

#ifndef MASTER
		DebugMenuAddVarBool8("Render", "Occlusion debug", &bDispayOccDebugStuff, nil);
#endif
		DebugMenuAddVarBool8("Debug Render", "Show Ped Paths", &gbShowPedPaths, nil);
		DebugMenuAddVarBool8("Debug Render", "Show Car Paths", &gbShowCarPaths, nil);
		DebugMenuAddVarBool8("Debug Render", "Show Car Path Links", &gbShowCarPathsLinks, nil);
		DebugMenuAddVarBool8("Debug Render", "Show Collision Lines", &gbShowCollisionLines, nil);
		DebugMenuAddVarBool8("Debug Render", "Show Collision Polys", &gbShowCollisionPolys, nil);
		DebugMenuAddVarBool8("Debug Render", "Don't render Buildings", &gbDontRenderBuildings, nil);
		DebugMenuAddVarBool8("Debug Render", "Don't render Big Buildings", &gbDontRenderBigBuildings, nil);
		DebugMenuAddVarBool8("Debug Render", "Don't render Peds", &gbDontRenderPeds, nil);
		DebugMenuAddVarBool8("Debug Render", "Don't render Vehicles", &gbDontRenderVehicles, nil);
		DebugMenuAddVarBool8("Debug Render", "Don't render Objects", &gbDontRenderObjects, nil);
		DebugMenuAddVarBool8("Debug Render", "Don't Render Water", &gbDontRenderWater, nil);
		
		
#ifdef DRAW_GAME_VERSION_TEXT
		DebugMenuAddVarBool8("Debug", "Version Text", &gbDrawVersionText, nil);
#endif
		DebugMenuAddVarBool8("Debug", "Show DebugStuffInRelease", &gbDebugStuffInRelease, nil);
#ifdef TIMEBARS
		DebugMenuAddVarBool8("Debug", "Show Timebars", &gbShowTimebars, nil);
#endif
#ifndef FINAL
		DebugMenuAddVarBool8("Debug", "Use debug render groups", &bDebugRenderGroups, nil);
		DebugMenuAddVarBool8("Debug", "Print Memory Usage", &gbPrintMemoryUsage, nil);
#ifdef USE_CUSTOM_ALLOCATOR
		DebugMenuAddCmd("Debug", "Parse Heap", ParseHeap);
#endif
#endif

		DebugMenuAddVarBool8("Debug", "pad 1 -> pad 2", &CPad::m_bMapPadOneToPadTwo, nil);
#ifdef GTA_SCENE_EDIT
		DebugMenuAddVarBool8("Debug", "Edit on", &CSceneEdit::m_bEditOn, nil);
#endif
		//DebugMenuAddCmd("Debug", "Start Credits", CCredits::Start);
		//DebugMenuAddCmd("Debug", "Stop Credits", CCredits::Stop);

#ifdef RELOADABLES
// maybe put it back if we have more to reload 
//		DebugMenuAddCmd("Reload", "HUD.TXD", CHud::ReloadTXD);
#endif

#ifdef MAP_ENHANCEMENTS
		DebugMenuAddCmd("Game", "Teleport to map waypoint", TeleportToWaypoint);
#endif
		DebugMenuAddCmd("Game", "Fix Car", FixCar);
		DebugMenuAddCmd("Game", "Place Car on Road", PlaceOnRoad);
		DebugMenuAddCmd("Game", "Switch car collision", SwitchCarCollision);
		DebugMenuAddCmd("Game", "Toggle Comedy Controls", ToggleComedy);


		extern bool PrintDebugCode;
		extern int16 DebugCamMode;
		DebugMenuAddVarBool8("Cam", "Use mouse Cam", &CCamera::m_bUseMouse3rdPerson, nil);
#ifdef FREE_CAM
		DebugMenuAddVarBool8("Cam", "Free Cam", &CCamera::bFreeCam, nil);
#endif
		DebugMenuAddVarBool8("Cam", "Print Debug Code", &PrintDebugCode, nil);
		DebugMenuAddVar("Cam", "Cam Mode", &DebugCamMode, nil, 1, 0, CCam::MODE_EDITOR, nil);
		DebugMenuAddCmd("Cam", "Normal", []() { DebugCamMode = 0; });
		DebugMenuAddCmd("Cam", "Reset Statics", ResetCamStatics);

		// Vehicle Tuning (Nitro, Hydraulics, Colors, Paintjobs, Wheels, Compatible Parts)
		DebugMenuAddCmd("Vehicle Tuning", "Nitro: Install / Remove (Inf)", ToggleNitroInfCmd);
		DebugMenuAddCmd("Vehicle Tuning", "Nitro: Install (x10 Boosts)", InstallNitro10Cmd);
		DebugMenuAddCmd("Vehicle Tuning", "Nitro: Trigger Boost Now", TriggerNitroNowCmd);
		DebugMenuAddCmd("Vehicle Tuning", "Hydraulics: Install / Remove", ToggleHydraulicsCmd);
		DebugMenuAddCmd("Vehicle Tuning", "Install All Compatible Tuning", InstallAllCompatibleTuningCmd);
		DebugMenuAddCmd("Vehicle Tuning", "Remove All Tuning", RemoveAllTuningCmd);
		DebugMenuAddCmd("Vehicle Tuning", "Repair Vehicle", FixCar);
		DebugMenuAddVar("Vehicle Tuning", "Colour 1", &s_tuningCol1, OnTuningColourChanged, 1, 0, 255, nil);
		DebugMenuAddVar("Vehicle Tuning", "Colour 2", &s_tuningCol2, OnTuningColourChanged, 1, 0, 255, nil);
		DebugMenuAddVar("Vehicle Tuning", "Colour 3", &s_tuningCol3, OnTuningColourChanged, 1, 0, 255, nil);
		DebugMenuAddVar("Vehicle Tuning", "Colour 4", &s_tuningCol4, OnTuningColourChanged, 1, 0, 255, nil);
		e = DebugMenuAddVar("Vehicle Tuning", "Paintjob (-1 = Stock)", &s_tuningPaintjob, OnTuningPaintjobChanged, 1, -1, 3, nil);
		DebugMenuEntrySetWrap(e, true);
		DebugMenuAddCmd("Vehicle Tuning", "Refresh Catalog for Current Car", RefreshVehicleTuningCatalog);

		// Weapons (individual weapon picker + quick sets 1/2/3 + extra common.bpc weap models)
		RebuildWeaponCatalogMenu(true);

		DebugMenuSetOnOpenCallback(OnDebugMenuOpened);
		RefreshVehicleTuningCatalog();

		CTweakVars::AddDBG("Debug");
	}
}
#endif

#ifndef __MWERKS__
static const int re3_buffsize = 4096;

static void
FormatLogMessage(char *buffer, size_t size, const char *format, va_list args)
{
	int length = vsnprintf(buffer, size, format, args);
	if(length < 0){
		strcpy(buffer, "[format error]");
	}else if(length >= (int)size){
		const char suffix[] = " ... [truncated]";
		memcpy(buffer + size - sizeof(suffix), suffix, sizeof(suffix));
	}
}

static void
PrintDebugMessage(const char *message, const char *prefix)
{
#ifndef MASTER
	char display[re3_buffsize + 32];
	snprintf(display, sizeof(display), "%s%s", prefix, message);
#if defined ANDROID
	__android_log_print(strcmp(prefix, "[ERROR]: ") == 0 ? ANDROID_LOG_ERROR : ANDROID_LOG_DEBUG,
		"reVC-DEBUG", "%s", display);
#endif
	printf("%s", display);
	CDebug::DebugAddText(display);
#else
	(void)message;
	(void)prefix;
#endif
}

#ifndef MASTER
void
re3_assert(const char *expr, const char *filename, unsigned int lineno, const char *func)
{
	DebugLog::Write("FATAL", filename, lineno, func, "Assertion failed: %s", expr);

	char message[re3_buffsize];
	snprintf(message, sizeof(message),
		"Assertion failed!\nFile: %s\nLine: %u\nFunction: %s\nExpression: %s\n\n(Press Retry to debug the application)",
		filename, lineno, func, expr);
#ifdef _WIN32
	int code = ::MessageBoxA(nil, message, "reVC Assertion Failed!",
		MB_ABORTRETRYIGNORE|MB_ICONHAND|MB_SETFOREGROUND|MB_TASKMODAL);
	if(code == IDABORT){
		raise(SIGABRT);
		_exit(3);
	}
	if(code == IDRETRY){
		__debugbreak();
		return;
	}
	if(code == IDIGNORE)
		return;
	abort();
#else
	fprintf(stderr, "%s\n", message);
	abort();
#endif
}
#endif

void
re3_debug(const char *format, ...)
{
	char message[re3_buffsize];
	va_list args;
	va_start(args, format);
	FormatLogMessage(message, sizeof(message), format, args);
	va_end(args);
	DebugLog::WriteMessage("DEBUG", nil, 0, nil, message);
	PrintDebugMessage(message, "");
}

void
re3_log(const char *level, const char *filename, unsigned int lineno, const char *func, const char *format, ...)
{
	char message[re3_buffsize];
	va_list args;
	va_start(args, format);
	FormatLogMessage(message, sizeof(message), format, args);
	va_end(args);
	DebugLog::WriteMessage(level, filename, lineno, func, message);

	// Keep the existing console/on-screen debug output alongside the file log.
	if(strcmp(level, "DEBUG") == 0)
		PrintDebugMessage(message, "[DBG]: ");
	else if(strcmp(level, "ERROR") == 0)
		PrintDebugMessage(message, "[ERROR]: ");
	else if(strcmp(level, "DEV") == 0)
		PrintDebugMessage(message, "[DEV]: ");
}

void
re3_trace(const char *filename, unsigned int lineno, const char *func, const char *format, ...)
{
	char message[re3_buffsize];
	va_list args;
	va_start(args, format);
	FormatLogMessage(message, sizeof(message), format, args);
	va_end(args);
	DebugLog::WriteMessage("TRACE", filename, lineno, func, message);

#ifndef MASTER
	char display[re3_buffsize * 2];
	snprintf(display, sizeof(display), "[%s.%s:%u]: %s", filename, func, lineno, message);
#if defined ANDROID
	__android_log_print(ANDROID_LOG_DEBUG, "reVC-TRACE", "%s", display);
#endif
#ifdef _WIN32
	OutputDebugString(display);
#else
	// OutputDebugString maps to re3_debug on POSIX; do not log the same trace twice.
	char consoleText[sizeof(display) + 16];
	snprintf(consoleText, sizeof(consoleText), "[DBG-2]: %s\n", display);
	printf("%s", consoleText);
	CDebug::DebugAddText(consoleText);
#endif
#endif
}

#ifndef MASTER
void
re3_usererror(const char *format, ...)
{
	char message[re3_buffsize];
	va_list args;
	va_start(args, format);
	FormatLogMessage(message, sizeof(message), format, args);
	va_end(args);
	DebugLog::WriteMessage("FATAL", nil, 0, nil, message);
#ifdef _WIN32
	::MessageBoxA(nil, message, "reVC Error!",
		MB_OK|MB_ICONHAND|MB_SETFOREGROUND|MB_TASKMODAL);
	raise(SIGABRT);
	_exit(3);
#else
#if defined ANDROID
	__android_log_print(ANDROID_LOG_ERROR, "reVC-ERROR", "%s", message);
#endif
	fprintf(stderr, "\nreVC Error!\n\t%s\n", message);
	abort();
#endif
}
#endif
#endif

