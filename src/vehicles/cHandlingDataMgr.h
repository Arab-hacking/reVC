#ifndef __GTA_CHANDLINGDATAMGR_H__
#define __GTA_CHANDLINGDATAMGR_H__

#include "tHandlingData.h"
#include "tBikeHandlingData.h"
#include "tBoatHandlingData.h"
#include "tFlyingHandlingData.h"
#include "tVehicleType.h"

enum {
	MAX_HANDLINGS = 600,
	MAX_BIKE_HANDLINGS = 50,
	MAX_FLYING_HANDLINGS = 50,
	MAX_BOAT_HANDLINGS = 50,
	MAX_CRANE_HANDLINGS = 16,
	HANDLING_NAME_BUF_LEN = 32,
};

// Owns every handling record the game has. One instance, mod_HandlingManager,
// is created by CGame::Initialise(); models store only a handling id
// (CVehicleModelInfo::m_handlingId) and resolve it here.
class cHandlingDataMgr
{
public:
	float field_0;
	float fWheelFriction;	// 0.9
	float field_8;
	float field_C;
	float field_10;

	tHandlingData HandlingData[MAX_HANDLINGS];
	tBikeHandlingData BikeHandlingData[MAX_BIKE_HANDLINGS];
	tFlyingHandlingData FlyingHandlingData[MAX_FLYING_HANDLINGS];
	tBoatHandlingData BoatHandlingData[MAX_BOAT_HANDLINGS];

	char m_aHandlingNames[MAX_HANDLINGS][HANDLING_NAME_BUF_LEN];
	int32 m_nNumHandlings;
	int8 m_aBikeIndices[MAX_HANDLINGS];
	int8 m_aFlyingIndices[MAX_HANDLINGS];
	int8 m_aBoatIndices[MAX_HANDLINGS];
	int32 m_nNumBikeHandlings;
	int32 m_nNumFlyingHandlings;
	int32 m_nNumBoatHandlings;
	tCraneHandlingData CraneHandlingData[MAX_CRANE_HANDLINGS];
	int32 m_nNumCraneHandlings;

	cHandlingDataMgr(void);

	void Initialise(void);
	void LoadHandlingData(void);
	void ResetDynamicHandlings(void);
	int32 FindExactWord(const char *word, const char *names, uint32 entrySize, uint32 numEntries);
	int32 EnsureDynamicHandlingId(const char *name);
	tBikeHandlingData *AllocateBikeHandling(uint32 handlingId);
	tFlyingHandlingData *AllocateFlyingHandling(uint32 handlingId);
	tBoatHandlingData *AllocateBoatHandling(uint32 handlingId);
	bool AddCraneHandling(const char *name, const float *params, int32 numParams);
	int32 GetNumHandlings(void) const { return m_nNumHandlings; }
	void ConvertDataToWorldUnits(tHandlingData *handling);
	void ConvertDataToGameUnits(tHandlingData *handling);
	void ConvertBikeDataToWorldUnits(tBikeHandlingData *handling);
	void ConvertBikeDataToGameUnits(tBikeHandlingData *handling);
	int32 GetHandlingId(const char *name);
	bool HasRearWheelDrive(uint32 handlingId) { return GetVehiclePointer(handlingId)->m_Transmission.m_nDriveType != 'F'; }
	bool HasFrontWheelDrive(uint32 handlingId) { return GetVehiclePointer(handlingId)->m_Transmission.m_nDriveType != 'R'; }

	// Lookup by handling id. The id is a plain index into the name table, so
	// callers may hand over either their enum or a stored m_handlingId.
	tHandlingData *GetVehiclePointer(uint32 handlingId);
	tBikeHandlingData *GetBikeHandlingPointer(uint32 handlingId);
	tFlyingHandlingData *GetFlyingPointer(uint32 handlingId);
	tBoatHandlingData *GetBoatPointer(uint32 handlingId);
};

extern cHandlingDataMgr mod_HandlingManager;

#endif // __GTA_CHANDLINGDATAMGR_H__
