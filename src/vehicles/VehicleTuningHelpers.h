#ifndef __REVC_VEHICLE_TUNING_HELPERS_H__
#define __REVC_VEHICLE_TUNING_HELPERS_H__

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "cTransmission.h"

inline eTransmissionCheat
ComputeAutomobileTransmissionCheat(bool isNitroActive, bool gripCheat)
{
	if(isNitroActive)
		return CHEAT_HANDLING_NITROS;
	return gripCheat ? CHEAT_HANDLING_PERFECT : CHEAT_HANDLING_NONE;
}

inline float
ComputeNitroDriveGasPedal(bool isNitroActive, float gasPedal, float brakePedal)
{
	// Match SA nitro behaviour: engaging nitro delivers full forward thrust
	// even if throttle was released, unless the driver is braking or reversing.
	if(isNitroActive && gasPedal >= 0.0f && brakePedal < 0.1f)
		return gasPedal > 1.0f ? gasPedal : 1.0f;
	return gasPedal;
}

inline bool
HasVehicleHydraulicsActive(int32 modelIndex, int32 voodooModelIndex, bool hydraulicInst)
{
	return modelIndex == voodooModelIndex || hydraulicInst;
}

inline bool
ShouldPlayPlainVehicleHorn(int32 modelIndex, int32 voodooModelIndex, bool hydraulicInst, bool cheat3, bool carHasNitro)
{
	return modelIndex != voodooModelIndex && !hydraulicInst && !cheat3 && !carHasNitro;
}

inline void
CombineHydraulicTiltAxes(int16 stickUpDown, int16 stickLeftRight,
	bool keyUp, bool keyDown, bool keyLeft, bool keyRight,
	float &outRear, float &outRight)
{
	outRear = (float)stickUpDown / 128.0f;
	if(outRear == 0.0f){
		if(keyUp && !keyDown)
			outRear = 1.0f;
		else if(keyDown && !keyUp)
			outRear = -1.0f;
	}

	outRight = (float)stickLeftRight / 128.0f;
	if(outRight == 0.0f){
		if(keyRight && !keyLeft)
			outRight = 1.0f;
		else if(keyLeft && !keyRight)
			outRight = -1.0f;
	}
}

inline const char *
GetVehicleUpgradeSlotLabel(int32 slot)
{
	switch(slot){
	case 0: return "Bonnet";
	case 1: return "Bonnet L/R";
	case 2: return "Spoiler";
	case 3: return "Wing";
	case 4: return "Front Bullbar";
	case 5: return "Rear Bullbar";
	case 6: return "Lights";
	case 7: return "Roof";
	case 8: return "Nitro";
	case 9: return "Hydraulics";
	case 10: return "Stereo";
	case 11: return "Chassis";
	case 12: return "Wheels";
	case 13: return "Exhaust";
	case 14: return "Front Bumper";
	case 15: return "Rear Bumper";
	case 16: return "Misc";
	case 17: return "Custom Slot";
	default: return "Extra Slot";
	}
}

struct VehicleTuningPartOption {
	int32 modelId;
	std::string label;
};

struct VehicleTuningSlotCatalog {
	int32 slot;
	std::string slotName;
	std::vector<VehicleTuningPartOption> parts; // real parts only; menu index 0 = Stock / None, 1..N = parts[i-1]
	int32 selectedOption; // 0 = Stock / None, 1..N = active installed part
};

template<typename ResolveFn>
inline std::vector<VehicleTuningSlotCatalog>
BuildVehicleTuningCatalog(
	const int16 *modelUpgrades, int32 maxModelUpgrades,
	const std::vector<int32> &extraPartIds,
	const int16 *installedSlots, int32 numUpgradeSlots,
	ResolveFn resolvePart)
{
	std::vector<VehicleTuningSlotCatalog> result;
	if(numUpgradeSlots <= 0)
		return result;

	std::vector<VehicleTuningSlotCatalog> bySlot((size_t)numUpgradeSlots);
	for(int32 s = 0; s < numUpgradeSlots; s++){
		bySlot[(size_t)s].slot = s;
		bySlot[(size_t)s].slotName = GetVehicleUpgradeSlotLabel(s);
		bySlot[(size_t)s].selectedOption = 0;
	}

	std::vector<int32> seenPartIds;
	auto tryAddPart = [&](int32 partId) {
		if(partId < 0)
			return;
		if(std::find(seenPartIds.begin(), seenPartIds.end(), partId) != seenPartIds.end())
			return;
		int32 slot = -1;
		std::string name;
		if(!resolvePart(partId, slot, name))
			return;
		if(slot < 0 || slot >= numUpgradeSlots)
			return;
		seenPartIds.push_back(partId);
		VehicleTuningPartOption opt;
		opt.modelId = partId;
		opt.label = name;
		bySlot[(size_t)slot].parts.push_back(opt);
	};

	if(modelUpgrades != nil){
		for(int32 i = 0; i < maxModelUpgrades; i++)
			tryAddPart(modelUpgrades[i]);
	}
	for(size_t i = 0; i < extraPartIds.size(); i++)
		tryAddPart(extraPartIds[i]);

	if(installedSlots != nil){
		for(int32 s = 0; s < numUpgradeSlots; s++){
			int32 installedId = installedSlots[s];
			if(installedId < 0)
				continue;
			// Ensure an externally fitted part is always visible and removable in the UI.
			tryAddPart(installedId);
			std::vector<VehicleTuningPartOption> &parts = bySlot[(size_t)s].parts;
			for(size_t k = 0; k < parts.size(); k++){
				if(parts[k].modelId == installedId){
					bySlot[(size_t)s].selectedOption = (int32)k + 1;
					break;
				}
			}
		}
	}

	for(int32 s = 0; s < numUpgradeSlots; s++){
		if(!bySlot[(size_t)s].parts.empty())
			result.push_back(bySlot[(size_t)s]);
	}
	return result;
}

inline std::vector<int32>
CollectFirstPartPerSlotForInstallAll(const std::vector<VehicleTuningSlotCatalog> &catalog)
{
	std::vector<int32> parts;
	parts.reserve(catalog.size());
	for(size_t i = 0; i < catalog.size(); i++){
		if(!catalog[i].parts.empty())
			parts.push_back(catalog[i].parts[0].modelId);
	}
	return parts;
}

#endif
