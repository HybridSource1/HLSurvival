//========= HL Survival ======================================================//
//
// Purpose: Shop catalogue shared by the server (validation, giving items)
//          and the client (buy menu). One table, so prices can't drift.
//
//=============================================================================//

#ifndef SURVIVAL_SHOP_H
#define SURVIVAL_SHOP_H
#ifdef _WIN32
#pragma once
#endif

#include "survival_shareddefs.h"

enum SurvivalShopAction_t
{
	SURVIVAL_GIVE_WEAPON = 0,	// pszGive = weapon classname, iAmount = reserve ammo to add
	SURVIVAL_GIVE_AMMO,			// pszGive = ammo type, iAmount = count
	SURVIVAL_GIVE_AMMO_REFILL,	// refill reserve ammo for every carried weapon
	SURVIVAL_GIVE_HEALTH,		// iAmount = health
	SURVIVAL_GIVE_ARMOR,		// iAmount = armor
	SURVIVAL_GIVE_PERK,			// iAmount = SurvivalPerk_t bit
	SURVIVAL_GIVE_SENTRY,		// deploy a friendly floor turret
	SURVIVAL_GIVE_ALLIES,		// iAmount = number of rebels
	SURVIVAL_GIVE_AIRSTRIKE,	// strike on the buyer's aim point
};

struct SurvivalShopItem_t
{
	const char	*pszId;			// stable id used by "survival_buy <id>"
	const char	*pszName;		// display name in the buy menu
	int			iCategory;		// SurvivalShopCategory_t
	int			iArmoryMask;	// which armories sell it (SurvivalArmoryType_t)
	int			iPrice;
	int			iMinWave;		// unlocks from this wave (0 = always)
	int			iAction;		// SurvivalShopAction_t
	const char	*pszGive;
	int			iAmount;
	bool		bPrimary;		// weapon takes one of the two primary slots
};

int							SurvivalShop_NumItems();
const SurvivalShopItem_t	*SurvivalShop_GetItem( int i );
const SurvivalShopItem_t	*SurvivalShop_FindItem( const char *pszId );

// Price a player actually pays: armories outside the buy phase charge a markup.
int SurvivalShop_GetPrice( const SurvivalShopItem_t *pItem, bool bDuringWave );

// True if this weapon classname takes up a primary slot (two allowed, plus pistol).
bool SurvivalShop_IsPrimaryWeapon( const char *pszClassname );

#endif // SURVIVAL_SHOP_H
