//========= HL Survival ======================================================//
//
// Purpose: Shop catalogue. Prices are starting values to tune in playtests.
//
//=============================================================================//

#include "cbase.h"
#include "survival_shop.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar sv_survival_armory_wave_markup( "sv_survival_armory_wave_markup", "1.5", FCVAR_REPLICATED | FCVAR_NOTIFY,
	"Price multiplier for buying from an armory while a wave is in progress. 0 = armories closed during waves." );

#define W	SURVIVAL_ARMORY_WEAPONS
#define E	SURVIVAL_ARMORY_EQUIPMENT
#define A	SURVIVAL_ARMORY_AIRSUPPORT

static const SurvivalShopItem_t s_ShopItems[] =
{
	//  id						name						category					armory	price	wave	action						give					amount							primary

	// Weapons
	{ "weapon_357",				".357 Magnum",				SURVIVAL_SHOP_WEAPON,		W,		500,	0,		SURVIVAL_GIVE_WEAPON,		"weapon_357",			12,								true },
	{ "weapon_smg1",			"SMG",						SURVIVAL_SHOP_WEAPON,		W,		750,	0,		SURVIVAL_GIVE_WEAPON,		"weapon_smg1",			135,							true },
	{ "weapon_shotgun",			"Shotgun",					SURVIVAL_SHOP_WEAPON,		W,		1000,	0,		SURVIVAL_GIVE_WEAPON,		"weapon_shotgun",		24,								true },
	{ "weapon_ar2",				"Pulse Rifle (AR2)",		SURVIVAL_SHOP_WEAPON,		W,		1750,	3,		SURVIVAL_GIVE_WEAPON,		"weapon_ar2",			90,								true },
	{ "weapon_crossbow",		"Crossbow",					SURVIVAL_SHOP_WEAPON,		W,		2000,	5,		SURVIVAL_GIVE_WEAPON,		"weapon_crossbow",		10,								true },
	{ "weapon_rpg",				"RPG",						SURVIVAL_SHOP_WEAPON,		W,		3000,	8,		SURVIVAL_GIVE_WEAPON,		"weapon_rpg",			3,								true },
	// CS:S weapons (shared/hlsurvival/css, ported from Blixibon's "CS:S weapons in HL2"; models/sounds from CS:S)
	{ "weapon_survival_goo",	"Goo Cannon",				SURVIVAL_SHOP_WEAPON,		W,		1500,	2,		SURVIVAL_GIVE_WEAPON,		"weapon_survival_goo",	0,								true },
	{ "weapon_css_deagle",		"Desert Eagle",				SURVIVAL_SHOP_WEAPON,		W,		650,	0,		SURVIVAL_GIVE_WEAPON,		"weapon_css_deagle",	14,								true },
	{ "weapon_css_mp5navy",		"MP5",						SURVIVAL_SHOP_WEAPON,		W,		900,	0,		SURVIVAL_GIVE_WEAPON,		"weapon_css_mp5navy",	120,							true },
	{ "weapon_css_ump45",		"UMP-45",					SURVIVAL_SHOP_WEAPON,		W,		1000,	1,		SURVIVAL_GIVE_WEAPON,		"weapon_css_ump45",		75,								true },
	{ "weapon_css_m3",			"M3 Shotgun",				SURVIVAL_SHOP_WEAPON,		W,		1100,	1,		SURVIVAL_GIVE_WEAPON,		"weapon_css_m3",		24,								true },
	{ "weapon_css_p90",			"P90",						SURVIVAL_SHOP_WEAPON,		W,		1300,	2,		SURVIVAL_GIVE_WEAPON,		"weapon_css_p90",		150,							true },
	{ "weapon_css_ak47",		"AK-47",					SURVIVAL_SHOP_WEAPON,		W,		1600,	3,		SURVIVAL_GIVE_WEAPON,		"weapon_css_ak47",		90,								true },
	{ "weapon_css_m4a1",		"M4A1",						SURVIVAL_SHOP_WEAPON,		W,		1700,	3,		SURVIVAL_GIVE_WEAPON,		"weapon_css_m4a1",		90,								true },
	{ "weapon_css_xm1014",		"XM1014 Auto Shotgun",		SURVIVAL_SHOP_WEAPON,		W,		1800,	4,		SURVIVAL_GIVE_WEAPON,		"weapon_css_xm1014",	28,								true },
	{ "weapon_css_awp",			"AWP",						SURVIVAL_SHOP_WEAPON,		W,		2500,	6,		SURVIVAL_GIVE_WEAPON,		"weapon_css_awp",		20,								true },
	{ "weapon_css_m249",		"M249",						SURVIVAL_SHOP_WEAPON,		W,		3000,	8,		SURVIVAL_GIVE_WEAPON,		"weapon_css_m249",		200,							true },

	// Equipment
	{ "ammo_refill",			"Ammo Refill",				SURVIVAL_SHOP_EQUIPMENT,	E,		250,	0,		SURVIVAL_GIVE_AMMO_REFILL,	"",						0,								false },
	{ "frag",					"Frag Grenades x2",			SURVIVAL_SHOP_EQUIPMENT,	E,		300,	0,		SURVIVAL_GIVE_WEAPON,		"weapon_frag",			2,								false },
	{ "smg1_grenade",			"SMG Grenade",				SURVIVAL_SHOP_EQUIPMENT,	E,		400,	0,		SURVIVAL_GIVE_AMMO,			"SMG1_Grenade",			1,								false },
	{ "ar2_altfire",			"Energy Ball",				SURVIVAL_SHOP_EQUIPMENT,	E,		450,	3,		SURVIVAL_GIVE_AMMO,			"AR2AltFire",			1,								false },
	{ "slam",					"S.L.A.M x2",				SURVIVAL_SHOP_EQUIPMENT,	E,		600,	4,		SURVIVAL_GIVE_WEAPON,		"weapon_slam",			2,								false },
	{ "healthkit",				"Medkit",					SURVIVAL_SHOP_EQUIPMENT,	E,		250,	0,		SURVIVAL_GIVE_HEALTH,		"",						50,								false },
	{ "armor",					"HEV Armor",				SURVIVAL_SHOP_EQUIPMENT,	E,		500,	0,		SURVIVAL_GIVE_ARMOR,		"",						100,							false },

	// Perks
	{ "perk_fast_reload",		"Sleight of Hand (faster reload)",	SURVIVAL_SHOP_PERK,	E,	1500,	0,		SURVIVAL_GIVE_PERK,			"",						SURVIVAL_PERK_FAST_RELOAD,		false },
	{ "perk_extra_health",		"Juggernaut (+50 health)",			SURVIVAL_SHOP_PERK,	E,	2000,	0,		SURVIVAL_GIVE_PERK,			"",						SURVIVAL_PERK_EXTRA_HEALTH,		false },
	{ "perk_fast_revive",		"Medic (revive 2x faster)",			SURVIVAL_SHOP_PERK,	E,	1500,	0,		SURVIVAL_GIVE_PERK,			"",						SURVIVAL_PERK_FAST_REVIVE,		false },
	{ "perk_stamina",			"Marathon (better sprint)",			SURVIVAL_SHOP_PERK,	E,	1000,	0,		SURVIVAL_GIVE_PERK,			"",						SURVIVAL_PERK_STAMINA,			false },
	{ "perk_last_stand",		"Last Stand (self-revive)",			SURVIVAL_SHOP_PERK,	E,	2500,	5,		SURVIVAL_GIVE_PERK,			"",						SURVIVAL_PERK_LAST_STAND,		false },
	{ "perk_double_jump",		"Jump Kit (double jump)",			SURVIVAL_SHOP_PERK,	E,	2000,	0,		SURVIVAL_GIVE_PERK,			"",						SURVIVAL_PERK_DOUBLE_JUMP,		false },
	{ "perk_wallrun",			"Wall Runner (wall running)",		SURVIVAL_SHOP_PERK,	E,	2500,	0,		SURVIVAL_GIVE_PERK,			"",						SURVIVAL_PERK_WALLRUN,			false },

	// Air support
	{ "sentry",					"Sentry Gun",				SURVIVAL_SHOP_AIRSUPPORT,	A,		1500,	0,		SURVIVAL_GIVE_SENTRY,		"npc_turret_floor",		1,								false },
	{ "rebels",					"Rebel Squad (2)",			SURVIVAL_SHOP_AIRSUPPORT,	A,		2000,	3,		SURVIVAL_GIVE_ALLIES,		"npc_citizen",			2,								false },
	{ "airstrike",				"Airstrike",				SURVIVAL_SHOP_AIRSUPPORT,	A,		2500,	5,		SURVIVAL_GIVE_AIRSTRIKE,	"",						6,								false },
};

#undef W
#undef E
#undef A

int SurvivalShop_NumItems()
{
	return ARRAYSIZE( s_ShopItems );
}

const SurvivalShopItem_t *SurvivalShop_GetItem( int i )
{
	if ( i < 0 || i >= ARRAYSIZE( s_ShopItems ) )
		return NULL;

	return &s_ShopItems[i];
}

const SurvivalShopItem_t *SurvivalShop_FindItem( const char *pszId )
{
	if ( !pszId || !pszId[0] )
		return NULL;

	for ( int i = 0; i < ARRAYSIZE( s_ShopItems ); i++ )
	{
		if ( !Q_stricmp( s_ShopItems[i].pszId, pszId ) )
			return &s_ShopItems[i];
	}

	return NULL;
}

int SurvivalShop_GetPrice( const SurvivalShopItem_t *pItem, bool bDuringWave )
{
	if ( !pItem )
		return 0;

	if ( !bDuringWave )
		return pItem->iPrice;

	float flMarkup = sv_survival_armory_wave_markup.GetFloat();
	if ( flMarkup <= 0.0f )
		return -1; // closed

	// Round to the nearest 10 so prices read cleanly
	int iPrice = (int)( pItem->iPrice * flMarkup + 5.0f );
	return iPrice - ( iPrice % 10 );
}

bool SurvivalShop_IsPrimaryWeapon( const char *pszClassname )
{
	if ( !pszClassname )
		return false;

	for ( int i = 0; i < ARRAYSIZE( s_ShopItems ); i++ )
	{
		if ( s_ShopItems[i].bPrimary && !Q_stricmp( s_ShopItems[i].pszGive, pszClassname ) )
			return true;
	}

	return false;
}
