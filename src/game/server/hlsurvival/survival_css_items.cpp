//========= HL Survival ======================================================//
//
// Purpose: Ammo pickups for the CS:S weapons (item_css_ammo_*), as placed by
//          maps made for Blixibon's "CS:S weapons in HL2". The original uses
//          custom box models; these use HL2's ammo boxes.
//
//=============================================================================//

#include "cbase.h"
#include "items.h"

extern int ITEM_GiveAmmo( CBasePlayer *pPlayer, float flCount, const char *pszAmmoName, bool bSuppressSound );

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class CItem_CSSAmmo : public CItem
{
public:
	DECLARE_CLASS( CItem_CSSAmmo, CItem );

	struct AmmoInfo_t { const char *pszClass; const char *pszAmmo; const char *pszModel; int iSmall; int iLarge; };

	const AmmoInfo_t *GetInfo()
	{
		static const AmmoInfo_t s_Info[] =
		{
			{ "item_css_ammo_45acp",	"45ACP",	"models/items/boxsrounds.mdl",	30, 90 },
			{ "item_css_ammo_357sig",	"357SIG",	"models/items/357ammo.mdl",		13, 26 },
			{ "item_css_ammo_556mm",	"556mm",	"models/items/boxmrounds.mdl",	30, 90 },
			{ "item_css_ammo_762mm",	"762mm",	"models/items/boxmrounds.mdl",	30, 90 },
		};
		for ( int i = 0; i < ARRAYSIZE( s_Info ); i++ )
		{
			if ( !Q_strnicmp( GetClassname(), s_Info[i].pszClass, Q_strlen( s_Info[i].pszClass ) ) )
				return &s_Info[i];
		}
		return &s_Info[0];
	}

	bool IsLarge() { return Q_stristr( GetClassname(), "_large" ) != NULL; }

	void Spawn( void )
	{
		Precache();
		SetModel( GetInfo()->pszModel );
		BaseClass::Spawn();
	}

	void Precache( void )
	{
		PrecacheModel( GetInfo()->pszModel );
	}

	bool MyTouch( CBasePlayer *pPlayer )
	{
		const AmmoInfo_t *pInfo = GetInfo();
		if ( ITEM_GiveAmmo( pPlayer, IsLarge() ? pInfo->iLarge : pInfo->iSmall, pInfo->pszAmmo, false ) )
		{
			if ( g_pGameRules->ItemShouldRespawn( this ) == GR_ITEM_RESPAWN_NO )
			{
				UTIL_Remove( this );
			}
			return true;
		}
		return false;
	}
};

LINK_ENTITY_TO_CLASS( item_css_ammo_45acp, CItem_CSSAmmo );
LINK_ENTITY_TO_CLASS( item_css_ammo_45acp_large, CItem_CSSAmmo );
LINK_ENTITY_TO_CLASS( item_css_ammo_357sig, CItem_CSSAmmo );
LINK_ENTITY_TO_CLASS( item_css_ammo_357sig_large, CItem_CSSAmmo );
LINK_ENTITY_TO_CLASS( item_css_ammo_556mm, CItem_CSSAmmo );
LINK_ENTITY_TO_CLASS( item_css_ammo_556mm_large, CItem_CSSAmmo );
LINK_ENTITY_TO_CLASS( item_css_ammo_762mm, CItem_CSSAmmo );
LINK_ENTITY_TO_CLASS( item_css_ammo_762mm_large, CItem_CSSAmmo );
