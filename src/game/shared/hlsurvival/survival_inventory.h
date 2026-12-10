//========= HL Survival ======================================================//
//
// Purpose: Inventory layout: 2 large weapons, 2 small weapons, and equipment
//          (gravity gun, melee, grenades, SLAM). Shared so the HUD, the
//          weapon slots (number keys) and the pickup rules agree.
//
//=============================================================================//
#ifndef SURVIVAL_INVENTORY_H
#define SURVIVAL_INVENTORY_H
#pragma once

enum SurvivalWeaponCategory_t
{
	SURVIVAL_CAT_LARGE = 0,		// rifles, SMGs, shotguns, snipers, launchers, goo cannon   (key 1)
	SURVIVAL_CAT_SMALL,			// pistols and revolvers                                  (key 2)
	SURVIVAL_CAT_EQUIPMENT,		// gravity gun, melee, grenades, SLAM                     (key 3)

	SURVIVAL_CAT_COUNT
};

#define SURVIVAL_EQUIPMENT_SLOTS	4

inline int Survival_GetWeaponCategory( const char *pszClass )
{
	static const char *s_pszSmall[] =
	{
		"weapon_pistol", "weapon_357",
		"weapon_css_glock", "weapon_css_usp", "weapon_css_p228", "weapon_css_deagle",
		"weapon_css_fiveseven", "weapon_css_elite",
	};
	static const char *s_pszEquipment[] =
	{
		"weapon_physcannon", "weapon_crowbar", "weapon_stunstick",
		"weapon_frag", "weapon_slam", "weapon_bugbait",
	};

	if ( !pszClass )
		return SURVIVAL_CAT_LARGE;
	for ( int i = 0; i < (int)ARRAYSIZE( s_pszSmall ); i++ )
		if ( !Q_stricmp( pszClass, s_pszSmall[i] ) )
			return SURVIVAL_CAT_SMALL;
	for ( int i = 0; i < (int)ARRAYSIZE( s_pszEquipment ); i++ )
		if ( !Q_stricmp( pszClass, s_pszEquipment[i] ) )
			return SURVIVAL_CAT_EQUIPMENT;
	return SURVIVAL_CAT_LARGE;
}

// Slots per category (0 = unlimited). Replicated cvars live in hlsurvival_gamerules.cpp.
extern ConVar sv_survival_large_slots;
extern ConVar sv_survival_small_slots;

inline int Survival_GetCategorySlots( int iCategory )
{
	switch ( iCategory )
	{
	case SURVIVAL_CAT_LARGE:	return sv_survival_large_slots.GetInt();
	case SURVIVAL_CAT_SMALL:	return sv_survival_small_slots.GetInt();
	default:					return 0;
	}
}

inline int Survival_CountWeaponsInCategory( CBaseCombatCharacter *pOwner, int iCategory )
{
	int nCount = 0;
	for ( int i = 0; pOwner && i < pOwner->WeaponCount(); i++ )
	{
		CBaseCombatWeapon *pWeapon = pOwner->GetWeapon( i );
		if ( pWeapon && Survival_GetWeaponCategory( pWeapon->GetClassname() ) == iCategory )
			nCount++;
	}
	return nCount;
}

// The weapon to give up when a category is full: the one in hand if it's in
// that category, otherwise the first one found.
inline CBaseCombatWeapon *Survival_GetWeaponToReplace( CBaseCombatCharacter *pOwner, int iCategory )
{
	CBaseCombatWeapon *pActive = pOwner ? pOwner->GetActiveWeapon() : NULL;
	if ( pActive && Survival_GetWeaponCategory( pActive->GetClassname() ) == iCategory )
		return pActive;
	for ( int i = 0; pOwner && i < pOwner->WeaponCount(); i++ )
	{
		CBaseCombatWeapon *pWeapon = pOwner->GetWeapon( i );
		if ( pWeapon && Survival_GetWeaponCategory( pWeapon->GetClassname() ) == iCategory )
			return pWeapon;
	}
	return NULL;
}

#endif // SURVIVAL_INVENTORY_H
