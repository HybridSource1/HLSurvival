//========= HL Survival ======================================================//
//
// Purpose: Downed and revive.
//
//          Lethal damage puts a player into the downed state instead of
//          killing them: they keep a pool of "downed health", can only use the
//          pistol, and crawl (movement is limited in shared game movement so it
//          predicts). Teammates revive them by holding +use. They die for real
//          if the downed health runs out or the bleed-out timer expires. The
//          match ends when nobody is left standing.
//
//=============================================================================//

#include "cbase.h"
#include "in_buttons.h"
#include "hl2mp_player.h"
#include "hlsurvival_gamerules.h"
#include "survival_gamestate.h"
#include "survival_director.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar sv_survival_downed_health( "sv_survival_downed_health", "100", FCVAR_NOTIFY, "Health pool a downed player has before they die." );
ConVar sv_survival_bleedout_time( "sv_survival_bleedout_time", "30", FCVAR_NOTIFY, "Seconds a downed player has before bleeding out." );
ConVar sv_survival_laststand_bonus_time( "sv_survival_laststand_bonus_time", "15", FCVAR_NOTIFY, "Extra bleed-out time with the Last Stand perk." );
ConVar sv_survival_revive_time( "sv_survival_revive_time", "4", FCVAR_NOTIFY, "Seconds of holding +use to revive a teammate." );
ConVar sv_survival_self_revive_time( "sv_survival_self_revive_time", "8", FCVAR_NOTIFY, "Seconds to self-revive with Last Stand." );
ConVar sv_survival_revive_health( "sv_survival_revive_health", "50", FCVAR_NOTIFY, "Health a revived player gets back." );
ConVar sv_survival_revive_reward( "sv_survival_revive_reward", "100", FCVAR_NOTIFY, "Money for reviving a teammate." );

//-----------------------------------------------------------------------------
// Called from CHL2MP_Player::OnTakeDamage_Alive when health has reached zero.
//-----------------------------------------------------------------------------
bool CHLSurvivalRules::OnPlayerLethalDamage( CHL2MP_Player *pPlayer, const CTakeDamageInfo &info )
{
	// Already downed: this is the killing blow (or bleed-out).
	if ( IsPlayerDowned( pPlayer ) )
		return false;

	// Only during waves; outside of them players just die and respawn.
	if ( GetPhase() != SURVIVAL_PHASE_WAVE )
		return false;

	// Falling into a pit / trigger_hurt kill volumes still kill.
	if ( info.GetDamageType() & ( DMG_FALL | DMG_REMOVENORAGDOLL ) && info.GetDamage() >= 1000.0f )
		return false;

	DownPlayer( pPlayer );
	return true;
}

void CHLSurvivalRules::DownPlayer( CHL2MP_Player *pPlayer )
{
	CSurvivalGameState *pState = SurvivalGameState();
	int iSlot = pPlayer->entindex();
	if ( !pState || !CSurvivalGameState::IsValidSlot( iSlot ) )
		return;

	float flBleedOut = sv_survival_bleedout_time.GetFloat();
	if ( pState->HasPerk( iSlot, SURVIVAL_PERK_LAST_STAND ) )
		flBleedOut += sv_survival_laststand_bonus_time.GetFloat();

	pState->SetDowned( iSlot, true, gpGlobals->curtime + flBleedOut );
	pPlayer->SetHealth( sv_survival_downed_health.GetInt() );

	// Pistol only
	CBaseCombatWeapon *pPistol = pPlayer->Weapon_OwnsThisType( "weapon_pistol" );
	if ( !pPistol )
	{
		pPlayer->GiveNamedItem( "weapon_pistol" );
		pPistol = pPlayer->Weapon_OwnsThisType( "weapon_pistol" );
	}
	if ( pPistol )
	{
		pPlayer->Weapon_Switch( pPistol );
	}

	// Drop anything held with the gravity gun / +use
	pPlayer->ForceDropOfCarriedPhysObjects( NULL );

	UTIL_ClientPrintAll( HUD_PRINTTALK, UTIL_VarArgs( "%s is down! Hold USE on them to revive.\n", pPlayer->GetPlayerName() ) );
}

void CHLSurvivalRules::RevivePlayer( CHL2MP_Player *pPlayer, CHL2MP_Player *pReviver )
{
	CSurvivalGameState *pState = SurvivalGameState();
	int iSlot = pPlayer->entindex();
	if ( !pState || !IsPlayerDowned( pPlayer ) )
		return;

	pState->SetDowned( iSlot, false, 0.0f );
	pPlayer->SetHealth( MIN( pPlayer->GetMaxHealth(), sv_survival_revive_health.GetInt() ) );

	if ( pReviver && pReviver != pPlayer )
	{
		int iReviverSlot = pReviver->entindex();
		pState->AddRevive( iReviverSlot );
		int iReward = sv_survival_revive_reward.GetInt();
		pState->SetMoney( iReviverSlot, pState->GetMoney( iReviverSlot ) + iReward );
		pState->AddMoneyEarned( iReviverSlot, iReward );

		UTIL_ClientPrintAll( HUD_PRINTTALK, UTIL_VarArgs( "%s revived %s\n", pReviver->GetPlayerName(), pPlayer->GetPlayerName() ) );
	}
	else
	{
		UTIL_ClientPrintAll( HUD_PRINTTALK, UTIL_VarArgs( "%s got back up\n", pPlayer->GetPlayerName() ) );
	}
}

void CHLSurvivalRules::ReviveAllDowned()
{
	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CHL2MP_Player *pPlayer = ToHL2MPPlayer( UTIL_PlayerByIndex( i ) );
		if ( pPlayer && pPlayer->IsAlive() && IsPlayerDowned( pPlayer ) )
		{
			RevivePlayer( pPlayer, NULL );
		}
	}
}

//-----------------------------------------------------------------------------
// Weapons while downed
//-----------------------------------------------------------------------------
bool CHLSurvivalRules::CanPlayerSwitchTo( CHL2MP_Player *pPlayer, CBaseCombatWeapon *pWeapon )
{
	if ( !IsPlayerDowned( pPlayer ) || !pWeapon )
		return true;

	return FClassnameIs( pWeapon, "weapon_pistol" );
}

//-----------------------------------------------------------------------------
// Per frame
//-----------------------------------------------------------------------------
void CHLSurvivalRules::PlayerPreThink( CHL2MP_Player *pPlayer )
{
	if ( !pPlayer->IsAlive() )
		return;

	CSurvivalGameState *pState = SurvivalGameState();
	int iSlot = pPlayer->entindex();
	if ( !pState || !CSurvivalGameState::IsValidSlot( iSlot ) )
		return;

	if ( pState->IsDowned( iSlot ) )
	{
		// Bleed out
		if ( gpGlobals->curtime >= pState->GetBleedOutTime( iSlot ) )
		{
			CBaseEntity *pWorld = CBaseEntity::Instance( INDEXENT( 0 ) );
			CTakeDamageInfo info( pWorld, pWorld, pPlayer->GetHealth() + 1000.0f, DMG_GENERIC | DMG_PREVENT_PHYSICS_FORCE );
			pPlayer->TakeDamage( info );
			return;
		}

		// Last Stand: hold +use to get yourself up, once per wave.
		if ( pState->HasPerk( iSlot, SURVIVAL_PERK_LAST_STAND ) && !m_bUsedSelfRevive[iSlot] )
		{
			int iReviver = pState->GetReviver( iSlot );
			if ( ( pPlayer->m_nButtons & IN_USE ) && ( iReviver == 0 || iReviver == iSlot ) )
			{
				float flProgress = pState->GetReviveProgress( iSlot ) + gpGlobals->frametime / MAX( 0.1f, sv_survival_self_revive_time.GetFloat() );
				if ( flProgress >= 1.0f )
				{
					m_bUsedSelfRevive[iSlot] = true;
					RevivePlayer( pPlayer, pPlayer );
				}
				else
				{
					pState->SetReviveProgress( iSlot, flProgress, iSlot );
				}
			}
			else if ( iReviver == iSlot )
			{
				pState->SetReviveProgress( iSlot, 0.0f, 0 );
			}
		}
		return;
	}

	UpdateReviving( pPlayer );
}

CHL2MP_Player *CHLSurvivalRules::FindRevivableTeammate( CHL2MP_Player *pReviver )
{
	CHL2MP_Player *pBest = NULL;
	float flBestDistSqr = Square( SURVIVAL_REVIVE_RADIUS );

	Vector vecForward;
	pReviver->EyeVectors( &vecForward );

	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CHL2MP_Player *pPlayer = ToHL2MPPlayer( UTIL_PlayerByIndex( i ) );
		if ( !pPlayer || pPlayer == pReviver || !pPlayer->IsAlive() || !IsPlayerDowned( pPlayer ) )
			continue;

		Vector vecTo = pPlayer->WorldSpaceCenter() - pReviver->EyePosition();
		float flDistSqr = pPlayer->GetAbsOrigin().DistToSqr( pReviver->GetAbsOrigin() );
		if ( flDistSqr > flBestDistSqr )
			continue;

		// Roughly facing them (they're on the floor, so be generous).
		VectorNormalize( vecTo );
		if ( DotProduct( vecTo, vecForward ) < 0.3f )
			continue;

		flBestDistSqr = flDistSqr;
		pBest = pPlayer;
	}

	return pBest;
}

void CHLSurvivalRules::UpdateReviving( CHL2MP_Player *pReviver )
{
	CSurvivalGameState *pState = SurvivalGameState();
	int iReviverSlot = pReviver->entindex();

	// Is this player already reviving someone?
	CHL2MP_Player *pCurrent = NULL;
	for ( int i = 1; i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		if ( pState->IsDowned( i ) && pState->GetReviver( i ) == iReviverSlot )
		{
			pCurrent = ToHL2MPPlayer( UTIL_PlayerByIndex( i ) );
			break;
		}
	}

	bool bHoldingUse = ( pReviver->m_nButtons & IN_USE ) != 0;

	if ( pCurrent )
	{
		int iSlot = pCurrent->entindex();
		bool bStillValid = bHoldingUse && pCurrent->IsAlive() &&
			pCurrent->GetAbsOrigin().DistToSqr( pReviver->GetAbsOrigin() ) <= Square( SURVIVAL_REVIVE_RADIUS * 1.25f );

		if ( !bStillValid )
		{
			pState->SetReviveProgress( iSlot, 0.0f, 0 );
			return;
		}

		float flTime = sv_survival_revive_time.GetFloat();
		if ( pState->HasPerk( iReviverSlot, SURVIVAL_PERK_FAST_REVIVE ) )
			flTime *= 0.5f;

		float flProgress = pState->GetReviveProgress( iSlot ) + gpGlobals->frametime / MAX( 0.1f, flTime );
		if ( flProgress >= 1.0f )
		{
			RevivePlayer( pCurrent, pReviver );
		}
		else
		{
			pState->SetReviveProgress( iSlot, flProgress, iReviverSlot );
		}
		return;
	}

	if ( !bHoldingUse )
		return;

	CHL2MP_Player *pTarget = FindRevivableTeammate( pReviver );
	if ( !pTarget )
		return;

	int iTargetSlot = pTarget->entindex();
	if ( pState->GetReviver( iTargetSlot ) != 0 )
		return; // someone else is on it

	pState->SetReviveProgress( iTargetSlot, 0.0f, iReviverSlot );
}
