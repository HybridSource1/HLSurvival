//========= HL Survival ======================================================//
//
// Purpose: AI helpers for running HL2's single-player NPCs against 4 players.
//
//=============================================================================//

#include "cbase.h"
#include "ai_basenpc.h"
#include "ai_utils.h"
#include "survival_ai_util.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar sv_survival_enemy_infighting( "sv_survival_enemy_infighting", "0", FCVAR_NOTIFY,
	"1 = Combine and Xen enemies fight each other as in HL2. 0 = all enemies are on one side. Applies on map load." );
ConVar sv_survival_health_per_wave( "sv_survival_health_per_wave", "0.05", FCVAR_NOTIFY,
	"Enemy health increase per wave, as a fraction of base health (0.05 = +5% each wave)." );
ConVar sv_survival_health_scale_max( "sv_survival_health_scale_max", "3.0", FCVAR_NOTIFY,
	"Cap on the enemy health multiplier." );
ConVar sv_survival_damage_per_wave( "sv_survival_damage_per_wave", "0.03", FCVAR_NOTIFY,
	"Increase in damage enemies deal to players per wave (0.03 = +3% each wave)." );
ConVar sv_survival_damage_scale_max( "sv_survival_damage_scale_max", "2.5", FCVAR_NOTIFY,
	"Cap on the enemy damage multiplier." );
ConVar sv_survival_waves_per_proficiency( "sv_survival_waves_per_proficiency", "4", FCVAR_NOTIFY,
	"Enemy weapon accuracy goes up one step (poor -> average -> good -> very good -> perfect) every N waves." );

// HL2's relationship table, shared with CHalfLife2 (hl2_gamerules.cpp).
extern void HL2_InitDefaultAIRelationships( void );

//-----------------------------------------------------------------------------
// Everything that fights the players in survival.
//-----------------------------------------------------------------------------
static const Class_T s_EnemyClasses[] =
{
	CLASS_ANTLION,
	CLASS_BARNACLE,
	CLASS_COMBINE,
	CLASS_COMBINE_GUNSHIP,
	CLASS_COMBINE_HUNTER,
	CLASS_HEADCRAB,
	CLASS_MANHACK,
	CLASS_METROPOLICE,
	CLASS_MILITARY,
	CLASS_SCANNER,
	CLASS_STALKER,
	CLASS_ZOMBIE,
	CLASS_PROTOSNIPER,
};

// The players' side: players, bought rebels, hacked turrets/rollermines.
static const Class_T s_PlayerSideClasses[] =
{
	CLASS_PLAYER,
	CLASS_PLAYER_ALLY,
	CLASS_PLAYER_ALLY_VITAL,
	CLASS_CITIZEN_REBEL,
	CLASS_CITIZEN_PASSIVE,
	CLASS_VORTIGAUNT,
	CLASS_HACKED_ROLLERMINE,
};

void Survival_InitDefaultAIRelationships()
{
	HL2_InitDefaultAIRelationships();

	// Enemies always hate the players' side, and the players' side hates them back.
	for ( int i = 0; i < ARRAYSIZE( s_EnemyClasses ); i++ )
	{
		for ( int j = 0; j < ARRAYSIZE( s_PlayerSideClasses ); j++ )
		{
			// Players are the priority target; allies are secondary.
			int iPriority = ( s_PlayerSideClasses[j] == CLASS_PLAYER ) ? 1 : 0;
			CBaseCombatCharacter::SetDefaultRelationship( s_EnemyClasses[i], s_PlayerSideClasses[j], D_HT, iPriority );
			CBaseCombatCharacter::SetDefaultRelationship( s_PlayerSideClasses[j], s_EnemyClasses[i], D_HT, 0 );
		}
	}

	// Players' side is friendly with itself.
	for ( int i = 0; i < ARRAYSIZE( s_PlayerSideClasses ); i++ )
	{
		for ( int j = 0; j < ARRAYSIZE( s_PlayerSideClasses ); j++ )
		{
			CBaseCombatCharacter::SetDefaultRelationship( s_PlayerSideClasses[i], s_PlayerSideClasses[j], D_LI, 0 );
		}
	}

	if ( sv_survival_enemy_infighting.GetBool() )
		return;

	// Like MW3 survival, every enemy faction is on the same side, so mixed
	// waves don't thin themselves out before reaching the players.
	for ( int i = 0; i < ARRAYSIZE( s_EnemyClasses ); i++ )
	{
		for ( int j = 0; j < ARRAYSIZE( s_EnemyClasses ); j++ )
		{
			Disposition_t disp = ( s_EnemyClasses[i] == s_EnemyClasses[j] ) ? D_LI : D_NU;
			CBaseCombatCharacter::SetDefaultRelationship( s_EnemyClasses[i], s_EnemyClasses[j], disp, 0 );
		}
	}
}

bool Survival_IsHostileNPC( CAI_BaseNPC *pNPC )
{
	if ( !pNPC || !pNPC->IsAlive() )
		return false;

	if ( pNPC->GetSleepState() > AISS_AWAKE && pNPC->HasSpawnFlags( SF_NPC_WAIT_FOR_SCRIPT ) )
		return false;

	return pNPC->GetDefaultRelationshipDisposition( CLASS_PLAYER ) == D_HT;
}

void Survival_ApplyWaveScaling( CAI_BaseNPC *pNPC, int iWave )
{
	if ( !pNPC )
		return;

	iWave = MAX( 1, iWave );

	// Health
	float flHealthScale = 1.0f + ( iWave - 1 ) * sv_survival_health_per_wave.GetFloat();
	flHealthScale = clamp( flHealthScale, 1.0f, MAX( 1.0f, sv_survival_health_scale_max.GetFloat() ) );
	if ( flHealthScale > 1.0f )
	{
		int iMaxHealth = (int)( pNPC->GetMaxHealth() * flHealthScale );
		pNPC->SetMaxHealth( iMaxHealth );
		pNPC->SetHealth( iMaxHealth );
	}

	// Accuracy: one proficiency step every N waves, never worse than the NPC's own default.
	int iWavesPerStep = MAX( 1, sv_survival_waves_per_proficiency.GetInt() );
	int iProficiency = WEAPON_PROFICIENCY_POOR + ( iWave - 1 ) / iWavesPerStep;
	iProficiency = MAX( iProficiency, (int)pNPC->GetCurrentWeaponProficiency() );
	iProficiency = MIN( iProficiency, (int)WEAPON_PROFICIENCY_PERFECT );
	pNPC->SetCurrentWeaponProficiency( (WeaponProficiency_t)iProficiency );
}

float Survival_GetEnemyDamageScale( int iWave )
{
	iWave = MAX( 1, iWave );
	float flScale = 1.0f + ( iWave - 1 ) * sv_survival_damage_per_wave.GetFloat();
	return clamp( flScale, 1.0f, MAX( 1.0f, sv_survival_damage_scale_max.GetFloat() ) );
}

void Survival_AlertToPlayers( CAI_BaseNPC *pNPC )
{
	if ( !pNPC || !pNPC->IsAlive() || pNPC->GetEnemy() )
		return;

	CBasePlayer *pPlayer = UTIL_GetNearestPlayer( pNPC->GetAbsOrigin() );
	if ( !pPlayer )
		return;

	// Tell the NPC where the player is, so it hunts them instead of idling.
	pNPC->UpdateEnemyMemory( pPlayer, pPlayer->GetAbsOrigin() );
	if ( pNPC->GetState() == NPC_STATE_IDLE || pNPC->GetState() == NPC_STATE_ALERT )
	{
		pNPC->SetState( NPC_STATE_COMBAT );
	}
}

//-----------------------------------------------------------------------------
// The Hunter's code (episodic/npc_hunter.cpp) talks to Episode Two's strider
// buster (Magnusson device). Survival doesn't ship that weapon, so these report
// that nothing is a strider buster.
//-----------------------------------------------------------------------------
bool StriderBuster_IsAttachedStriderBuster( CBaseEntity *pEntity, CBaseEntity *pAttachedTo )	{ return false; }
void StriderBuster_OnAddToCargoHold( CBaseEntity *pEntity )									{ }
bool StriderBuster_OnFlechetteAttach( CBaseEntity *pEntity, Vector &vecForceDir )				{ return false; }
int StriderBuster_NumFlechettesAttached( CBaseEntity *pEntity )									{ return 0; }
float StriderBuster_GetPickupTime( CBaseEntity *pEntity )										{ return 0.0f; }
bool StriderBuster_WasKnockedOffStrider( CBaseEntity *pEntity )									{ return false; }
