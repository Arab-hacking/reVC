#ifndef __REVC_WEAPON_CATALOG_HELPERS_H__
#define __REVC_WEAPON_CATALOG_HELPERS_H__

#include <algorithm>
#include <cctype>
#include <set>
#include <string>
#include <vector>
#include "WeaponType.h"

struct WeaponCatalogEntry {
	eWeaponType weaponType;
	int32 modelId;
	std::string name;
};

struct ExtraWeaponModelDesc {
	int32 modelId;
	std::string name;
	std::string animHint;
};

inline std::string
LowerWeaponCatalogStr(const char *s)
{
	std::string r = s ? s : "";
	for(size_t i = 0; i < r.size(); i++)
		r[i] = (char)std::tolower((unsigned char)r[i]);
	return r;
}

inline bool
ContainsWeaponCatalogToken(const std::string &haystack, const char *needle)
{
	return haystack.find(needle) != std::string::npos;
}

inline bool
IsInternalHelperWeaponModelName(const std::string &lowerName)
{
	return lowerName == "missile" || lowerName == "minigun2" ||
	       lowerName == "bomb" || lowerName == "fingers";
}

inline eWeaponType
InferBaseWeaponTypeForCustomWeapon(const char *modelName, const char *animHint)
{
	const std::string nm = LowerWeaponCatalogStr(modelName);
	const std::string an = LowerWeaponCatalogStr(animHint);

	if(ContainsWeaponCatalogToken(nm, "sniper") || ContainsWeaponCatalogToken(nm, "laser") ||
	   ContainsWeaponCatalogToken(nm, "awp") || ContainsWeaponCatalogToken(nm, "svd") ||
	   ContainsWeaponCatalogToken(nm, "vintorez") || ContainsWeaponCatalogToken(nm, "barrett"))
		return WEAPONTYPE_SNIPERRIFLE;
	if(ContainsWeaponCatalogToken(nm, "cuntgun") || ContainsWeaponCatalogToken(nm, "country") ||
	   ContainsWeaponCatalogToken(nm, "ak47") || ContainsWeaponCatalogToken(nm, "ak74") ||
	   ContainsWeaponCatalogToken(nm, "ruger") || ContainsWeaponCatalogToken(nm, "ak_") ||
	   nm.compare(0, 2, "ak") == 0)
		return WEAPONTYPE_RUGER;
	if(ContainsWeaponCatalogToken(nm, "m4") || ContainsWeaponCatalogToken(nm, "m16") ||
	   ContainsWeaponCatalogToken(nm, "ar15") || ContainsWeaponCatalogToken(nm, "scar") ||
	   ContainsWeaponCatalogToken(nm, "hk416") || an == "rifle")
		return WEAPONTYPE_M4;
	if(ContainsWeaponCatalogToken(nm, "minigun"))
		return WEAPONTYPE_MINIGUN;
	if(ContainsWeaponCatalogToken(nm, "m60"))
		return WEAPONTYPE_M60;
	if(ContainsWeaponCatalogToken(nm, "rocket") || ContainsWeaponCatalogToken(nm, "heatseek") ||
	   ContainsWeaponCatalogToken(nm, "rpg") || an == "rocket" || an == "rocketla")
		return WEAPONTYPE_ROCKETLAUNCHER;
	if(ContainsWeaponCatalogToken(nm, "flame") || ContainsWeaponCatalogToken(nm, "spraycan") ||
	   ContainsWeaponCatalogToken(nm, "fire_ex") || ContainsWeaponCatalogToken(nm, "exting") ||
	   an == "flame" || an == "spraycan")
		return WEAPONTYPE_FLAMETHROWER;
	if(ContainsWeaponCatalogToken(nm, "shotgspa") || ContainsWeaponCatalogToken(nm, "spas"))
		return WEAPONTYPE_SPAS12_SHOTGUN;
	if(ContainsWeaponCatalogToken(nm, "sawnoff") || ContainsWeaponCatalogToken(nm, "buddy"))
		return WEAPONTYPE_STUBBY_SHOTGUN;
	if(ContainsWeaponCatalogToken(nm, "shotg") || ContainsWeaponCatalogToken(nm, "chrome") ||
	   ContainsWeaponCatalogToken(nm, "saiga") || ContainsWeaponCatalogToken(nm, "benelli") ||
	   an == "shotgun" || an == "buddy")
		return WEAPONTYPE_SHOTGUN;
	if(ContainsWeaponCatalogToken(nm, "mp5") || an == "mp5")
		return WEAPONTYPE_MP5;
	if(ContainsWeaponCatalogToken(nm, "tec"))
		return WEAPONTYPE_TEC9;
	if(ContainsWeaponCatalogToken(nm, "uzi") || ContainsWeaponCatalogToken(nm, "mac") ||
	   ContainsWeaponCatalogToken(nm, "smg") || an == "uzi")
		return WEAPONTYPE_UZI;
	if(ContainsWeaponCatalogToken(nm, "silenc") || ContainsWeaponCatalogToken(nm, "ingram") ||
	   ContainsWeaponCatalogToken(nm, "usp") || an == "silenced")
		return WEAPONTYPE_SILENCED_INGRAM;
	if(ContainsWeaponCatalogToken(nm, "deagle") || ContainsWeaponCatalogToken(nm, "desert") ||
	   ContainsWeaponCatalogToken(nm, "python") || ContainsWeaponCatalogToken(nm, "revolver") ||
	   an == "python")
		return WEAPONTYPE_PYTHON;
	if(ContainsWeaponCatalogToken(nm, "pistol") || ContainsWeaponCatalogToken(nm, "colt") ||
	   ContainsWeaponCatalogToken(nm, "glock") || ContainsWeaponCatalogToken(nm, "beretta") ||
	   ContainsWeaponCatalogToken(nm, "tt") || an == "colt45")
		return WEAPONTYPE_COLT45;
	if(ContainsWeaponCatalogToken(nm, "molotov"))
		return WEAPONTYPE_MOLOTOV;
	if(ContainsWeaponCatalogToken(nm, "teargas"))
		return WEAPONTYPE_TEARGAS;
	if(ContainsWeaponCatalogToken(nm, "satchel"))
		return WEAPONTYPE_DETONATOR_GRENADE;
	if(ContainsWeaponCatalogToken(nm, "grenade") || an == "grenade")
		return WEAPONTYPE_GRENADE;
	if(ContainsWeaponCatalogToken(nm, "camera") || ContainsWeaponCatalogToken(nm, "goggles"))
		return WEAPONTYPE_CAMERA;
	if(ContainsWeaponCatalogToken(nm, "katana") || ContainsWeaponCatalogToken(nm, "sword") ||
	   an == "sword" || an == "swords")
		return WEAPONTYPE_KATANA;
	if(ContainsWeaponCatalogToken(nm, "knife") || an == "knife")
		return WEAPONTYPE_KNIFE;
	if(ContainsWeaponCatalogToken(nm, "csaw") || ContainsWeaponCatalogToken(nm, "chainsaw") ||
	   an == "chainsaw" || an == "csaw")
		return WEAPONTYPE_CHAINSAW;
	if(ContainsWeaponCatalogToken(nm, "golf"))
		return WEAPONTYPE_GOLFCLUB;
	if(ContainsWeaponCatalogToken(nm, "nite") || ContainsWeaponCatalogToken(nm, "nightstick") ||
	   ContainsWeaponCatalogToken(nm, "baton"))
		return WEAPONTYPE_NIGHTSTICK;
	if(ContainsWeaponCatalogToken(nm, "knuckle") || ContainsWeaponCatalogToken(nm, "brass"))
		return WEAPONTYPE_BRASSKNUCKLE;
	if(ContainsWeaponCatalogToken(nm, "shovel") || ContainsWeaponCatalogToken(nm, "pool") ||
	   ContainsWeaponCatalogToken(nm, "bat") || ContainsWeaponCatalogToken(nm, "cane") ||
	   ContainsWeaponCatalogToken(nm, "dildo") || ContainsWeaponCatalogToken(nm, "vibe") ||
	   ContainsWeaponCatalogToken(nm, "flower") || ContainsWeaponCatalogToken(nm, "hammer") ||
	   ContainsWeaponCatalogToken(nm, "cleaver") || ContainsWeaponCatalogToken(nm, "machete") ||
	   ContainsWeaponCatalogToken(nm, "screw"))
		return WEAPONTYPE_BASEBALLBAT;
	if(an == "baseball" || an == "baseballbat")
		return WEAPONTYPE_BASEBALLBAT;
	return WEAPONTYPE_BASEBALLBAT;
}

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

inline void
AppendExtraWeaponCatalogEntries(
	const std::set<int32> &boundModelIds,
	const std::set<std::string> &existingDisplayNamesLower,
	const std::vector<ExtraWeaponModelDesc> &extraModels,
	std::vector<WeaponCatalogEntry> &inOutEntries)
{
	std::vector<ExtraWeaponModelDesc> sorted = extraModels;
	std::sort(sorted.begin(), sorted.end(), [](const ExtraWeaponModelDesc &a, const ExtraWeaponModelDesc &b) {
		std::string la = LowerWeaponCatalogStr(a.name.c_str());
		std::string lb = LowerWeaponCatalogStr(b.name.c_str());
		return la != lb ? la < lb : a.modelId < b.modelId;
	});
	std::set<std::string> seenLower = existingDisplayNamesLower;
	for(size_t i = 0; i < sorted.size(); i++){
		const ExtraWeaponModelDesc &m = sorted[i];
		if(m.modelId < 0 || m.name.empty())
			continue;
		if(boundModelIds.find(m.modelId) != boundModelIds.end())
			continue;
		std::string low = LowerWeaponCatalogStr(m.name.c_str());
		if(IsInternalHelperWeaponModelName(low))
			continue;
		if(!seenLower.insert(low).second)
			continue;
		WeaponCatalogEntry entry;
		entry.weaponType = InferBaseWeaponTypeForCustomWeapon(m.name.c_str(), m.animHint.c_str());
		entry.modelId = m.modelId;
		entry.name = m.name;
		inOutEntries.push_back(entry);
	}
}

#endif
