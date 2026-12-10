//========= HL Survival ======================================================//
//
// Purpose: Shared constants for the HL Survival co-op wave-survival mode.
//
//=============================================================================//

#ifndef SURVIVAL_SHAREDDEFS_H
#define SURVIVAL_SHAREDDEFS_H
#ifdef _WIN32
#pragma once
#endif

// Co-op is designed for 1-4 players.
#define SURVIVAL_MAX_PLAYERS		4

// Per-player arrays in the game state are indexed by player entindex (1..N).
// Slot 0 is unused. Sized for a little headroom above SURVIVAL_MAX_PLAYERS.
#define SURVIVAL_PLAYER_SLOTS		9

//-----------------------------------------------------------------------------
// Match phases
//-----------------------------------------------------------------------------
enum SurvivalPhase_t
{
	SURVIVAL_PHASE_WAITING = 0,		// waiting for players before wave 1
	SURVIVAL_PHASE_BUY,				// between waves: armories open, dead players respawn
	SURVIVAL_PHASE_WAVE,			// fighting
	SURVIVAL_PHASE_GAMEOVER,		// everyone went down; end screen and vote

	SURVIVAL_PHASE_COUNT
};

//-----------------------------------------------------------------------------
// Perks (bought, reset each match). Stored as a bitmask per player.
//-----------------------------------------------------------------------------
enum SurvivalPerk_t
{
	SURVIVAL_PERK_FAST_RELOAD	= ( 1 << 0 ),	// reloads 30% faster
	SURVIVAL_PERK_EXTRA_HEALTH	= ( 1 << 1 ),	// +50 max health
	SURVIVAL_PERK_FAST_REVIVE	= ( 1 << 2 ),	// revive teammates twice as fast
	SURVIVAL_PERK_STAMINA		= ( 1 << 3 ),	// sprint drains slower, recovers sooner
	SURVIVAL_PERK_LAST_STAND	= ( 1 << 4 ),	// longer bleed-out, can self-revive once per wave
	SURVIVAL_PERK_DOUBLE_JUMP	= ( 1 << 5 ),	// jump again in mid-air (Titanfall 2 style)
	SURVIVAL_PERK_WALLRUN		= ( 1 << 6 ),	// run along walls (Titanfall 2 style)
};

#define SURVIVAL_NUM_PERKS	7

//-----------------------------------------------------------------------------
// Armory types. A survival_armory entity sells the categories in its mask.
//-----------------------------------------------------------------------------
enum SurvivalArmoryType_t
{
	SURVIVAL_ARMORY_WEAPONS		= ( 1 << 0 ),
	SURVIVAL_ARMORY_EQUIPMENT	= ( 1 << 1 ),
	SURVIVAL_ARMORY_AIRSUPPORT	= ( 1 << 2 ),

	SURVIVAL_ARMORY_ALL			= SURVIVAL_ARMORY_WEAPONS | SURVIVAL_ARMORY_EQUIPMENT | SURVIVAL_ARMORY_AIRSUPPORT,
};

// Shop item categories (tabs in the buy menu)
enum SurvivalShopCategory_t
{
	SURVIVAL_SHOP_WEAPON = 0,
	SURVIVAL_SHOP_EQUIPMENT,
	SURVIVAL_SHOP_PERK,
	SURVIVAL_SHOP_AIRSUPPORT,

	SURVIVAL_SHOP_CATEGORY_COUNT
};

// How close a player must be to an armory to buy from it.
#define SURVIVAL_ARMORY_USE_RADIUS	160.0f

// How close a player must be to a downed teammate to revive them.
#define SURVIVAL_REVIVE_RADIUS		80.0f

// Client commands
#define SURVIVAL_CMD_BUY			"survival_buy"			// survival_buy <item id>
#define SURVIVAL_CMD_READY			"survival_ready"		// skip the rest of the buy phase
#define SURVIVAL_CMD_VOTE			"survival_vote"			// survival_vote restart|nextmap
#define SURVIVAL_CMD_OPEN_BUYMENU	"survival_buymenu"		// server -> client: survival_buymenu <armory mask>

#endif // SURVIVAL_SHAREDDEFS_H
