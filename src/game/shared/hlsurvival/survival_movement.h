//========= HL Survival ======================================================//
//
// Purpose: Player helpers used by shared (predicted) code on both client and
//          server: downed state, perk scales, and the movement-feel tuning.
//
//          Everything here reads only replicated cvars and the networked
//          survival_gamestate, so client prediction matches the server.
//
//=============================================================================//

#ifndef SURVIVAL_MOVEMENT_H
#define SURVIVAL_MOVEMENT_H
#ifdef _WIN32
#pragma once
#endif

#include "survival_shareddefs.h"
#include "survival_gamestate.h"

// --- Movement tuning (replicated) ---
extern ConVar sv_survival_move_start_accel;		// accel scale from a standstill
extern ConVar sv_survival_move_start_speed;		// speed (fraction of max) at which full accel returns
extern ConVar sv_survival_move_turn_slowdown;	// extra slowdown when reversing direction
extern ConVar sv_survival_move_airaccelerate;	// air control (HL2MP default is 10)
extern ConVar sv_survival_move_jump_speedcap;	// horizontal speed cap on jump (fraction of max speed), stops bunny hopping
extern ConVar sv_survival_downed_speed;			// crawl speed while downed
extern ConVar sv_survival_sprint_drain;			// sprint drain scale (1 = HL2MP)
extern ConVar sv_survival_stamina_winded;		// below this suit power, recharge is slowed
extern ConVar sv_survival_stamina_winded_scale;	// recharge scale while winded

inline bool Survival_IsPlayerDowned( const CBaseEntity *pPlayer )
{
	CSurvivalGameState *pState = SurvivalGameState();
	return pState && pPlayer && pState->IsDowned( pPlayer->entindex() );
}

inline bool Survival_PlayerHasPerk( const CBaseEntity *pPlayer, int iPerk )
{
	CSurvivalGameState *pState = SurvivalGameState();
	return pState && pPlayer && pState->HasPerk( pPlayer->entindex(), iPerk );
}

// Multiplier on reload time (perk: Sleight of Hand).
inline float Survival_GetReloadTimeScale( const CBaseEntity *pPlayer )
{
	return Survival_PlayerHasPerk( pPlayer, SURVIVAL_PERK_FAST_RELOAD ) ? 0.7f : 1.0f;
}

// Multiplier on sprint drain (perk: Marathon).
inline float Survival_GetSprintDrainScale( const CBaseEntity *pPlayer )
{
	float flScale = sv_survival_sprint_drain.GetFloat();
	if ( Survival_PlayerHasPerk( pPlayer, SURVIVAL_PERK_STAMINA ) )
		flScale *= 0.5f;
	return flScale;
}

// Multiplier on suit power recharge. When winded (low power) recovery is slow at
// first, which acts as a short recovery delay without needing extra predicted state.
inline float Survival_GetStaminaRechargeScale( const CBaseEntity *pPlayer, float flSuitPower )
{
	if ( Survival_PlayerHasPerk( pPlayer, SURVIVAL_PERK_STAMINA ) )
		return 1.25f;

	if ( flSuitPower < sv_survival_stamina_winded.GetFloat() )
		return sv_survival_stamina_winded_scale.GetFloat();

	return 1.0f;
}

#endif // SURVIVAL_MOVEMENT_H
