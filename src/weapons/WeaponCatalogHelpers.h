#ifndef __REVC_WEAPON_CATALOG_HELPERS_H__
#define __REVC_WEAPON_CATALOG_HELPERS_H__

#include <algorithm>
#include <vector>
#include "WeaponType.h"

inline bool
IsSelectablePlayerWeapon(eWeaponType weaponType)
{
	if(weaponType <= WEAPONTYPE_UNARMED || weaponType >= WEAPONTYPE_TOTALWEAPONS)
		return false;
	// Projectile-only and heli-mounted entries are not handheld player weapons.
	if(weaponType == WEAPONTYPE_ROCKET || weaponType == WEAPONTYPE_HELICANNON)
		return false;
	return true;
}

inline int32
ResolveRequestedWeaponAmmo(uint32 weaponSlot, int32 requestedAmmo)
{
	if(weaponSlot == WEAPONSLOT_MELEE)
		return requestedAmmo > 0 ? (requestedAmmo < 99999 ? requestedAmmo : 99999) : 1;
	if(requestedAmmo < 1)
		return 1;
	if(requestedAmmo > 99999)
		return 99999;
	return requestedAmmo;
}

inline bool
ShouldEquipWeaponNow(uint32 weaponSlot, bool inVehicle)
{
	if(!inVehicle)
		return true;
	return weaponSlot == WEAPONSLOT_SUBMACHINEGUN;
}

inline void
CollectWeaponModelsToPreload(int32 modelId1, int32 modelId2,
	eWeaponType weaponType, int32 detonatorBombModelId,
	std::vector<int32> &outModels)
{
	outModels.clear();
	auto pushUnique = [&](int32 id) {
		if(id < 0)
			return;
		if(std::find(outModels.begin(), outModels.end(), id) == outModels.end())
			outModels.push_back(id);
	};
	pushUnique(modelId1);
	pushUnique(modelId2);
	if((weaponType == WEAPONTYPE_DETONATOR_GRENADE || weaponType == WEAPONTYPE_DETONATOR) && detonatorBombModelId >= 0)
		pushUnique(detonatorBombModelId);
}

inline std::vector<eWeaponType>
GetSelectablePlayerWeaponTypes(void)
{
	std::vector<eWeaponType> list;
	for(int32 i = 0; i < WEAPONTYPE_TOTALWEAPONS; i++){
		eWeaponType wt = (eWeaponType)i;
		if(IsSelectablePlayerWeapon(wt))
			list.push_back(wt);
	}
	return list;
}

inline std::vector<eWeaponType>
GetBestArsenalPerSlot(void)
{
	// One top-tier handheld weapon per occupied VC weapon slot (2..8).
	std::vector<eWeaponType> list;
	list.push_back(WEAPONTYPE_KATANA);
	list.push_back(WEAPONTYPE_GRENADE);
	list.push_back(WEAPONTYPE_PYTHON);
	list.push_back(WEAPONTYPE_SPAS12_SHOTGUN);
	list.push_back(WEAPONTYPE_MP5);
	list.push_back(WEAPONTYPE_M4);
	list.push_back(WEAPONTYPE_MINIGUN);
	list.push_back(WEAPONTYPE_LASERSCOPE);
	return list;
}

#endif
