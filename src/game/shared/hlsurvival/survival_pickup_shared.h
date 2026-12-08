//========= HL Survival ======================================================//
//
// Purpose: Look-and-use pickups. Items and weapons on the ground no longer
//          pick up on touch; look at one, press +use and it flies to you.
//
//=============================================================================//
#ifndef SURVIVAL_PICKUP_SHARED_H
#define SURVIVAL_PICKUP_SHARED_H
#pragma once

enum SurvivalPickupType_t
{
	SURVIVAL_PICKUP_NONE = 0,
	SURVIVAL_PICKUP_WEAPON,
	SURVIVAL_PICKUP_HEALTHKIT,
	SURVIVAL_PICKUP_HEALTHVIAL,
	SURVIVAL_PICKUP_BATTERY,
	SURVIVAL_PICKUP_AMMO,
	SURVIVAL_PICKUP_GRENADE,
	SURVIVAL_PICKUP_ITEM,

	SURVIVAL_PICKUP_COUNT
};

inline const char *SurvivalPickup_Label( int iType )
{
	switch ( iType )
	{
	case SURVIVAL_PICKUP_HEALTHKIT:		return "Health Kit";
	case SURVIVAL_PICKUP_HEALTHVIAL:	return "Health Vial";
	case SURVIVAL_PICKUP_BATTERY:		return "Suit Battery";
	case SURVIVAL_PICKUP_AMMO:			return "Ammo";
	case SURVIVAL_PICKUP_GRENADE:		return "Grenade";
	case SURVIVAL_PICKUP_WEAPON:		return "Weapon";
	default:							return "Item";
	}
}

#endif // SURVIVAL_PICKUP_SHARED_H
