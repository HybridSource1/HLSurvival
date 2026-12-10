//========= HL Survival ======================================================//
//
// Purpose: Economy: money from kills (headshot and assist bonuses), the
//          armory purchase flow, loadout rules and the starting kit.
//
//=============================================================================//

#include "cbase.h"
#include "ai_basenpc.h"
#include "ammodef.h"
#include "hl2mp_player.h"
#include "hlsurvival_gamerules.h"
#include "survival_gamestate.h"
#include "survival_director.h"
#include "survival_ai_util.h"
#include "survival_shop.h"
#include "survival_support.h"
#include "survival_entities.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar sv_survival_headshot_bonus( "sv_survival_headshot_bonus", "0.5", FCVAR_NOTIFY, "Extra fraction of the kill reward for a headshot kill." );
ConVar sv_survival_assist_share( "sv_survival_assist_share", "0.25", FCVAR_NOTIFY, "Fraction of the kill reward paid to each player who damaged the enemy but didn't kill it." );
ConVar sv_survival_support_kill_share( "sv_survival_support_kill_share", "0.5", FCVAR_NOTIFY, "Fraction of the reward paid to the owner when a bought sentry or rebel gets the kill." );
ConVar sv_survival_start_pistol_ammo( "sv_survival_start_pistol_ammo", "54", FCVAR_NOTIFY, "Reserve pistol ammo in the starting kit." );

// The four rebel characters, one per co-op slot, so players are easy to tell apart.
static const char *s_pszSurvivalPlayerModels[] =
{
	"models/humans/group03/male_07.mdl",
	"models/humans/group03/female_03.mdl",
	"models/humans/group03/male_03.mdl",
	"models/humans/group03/female_06.mdl",
};

static int GetRewardForNPC( CAI_BaseNPC *pNPC )
{
	// Elites share npc_combine_s with regular soldiers.
	if ( FClassnameIs( pNPC, "npc_combine_s" ) && pNPC->GetModelName() != NULL_STRING &&
		 Q_stristr( STRING( pNPC->GetModelName() ), "super" ) )
	{
		return 300;
	}

	return Survival_GetRewardForClassname( pNPC->GetClassname() );
}

static void GiveMoney( int iSlot, int iAmount )
{
	CSurvivalGameState *pState = SurvivalGameState();
	if ( !pState || iAmount <= 0 )
		return;

	pState->SetMoney( iSlot, pState->GetMoney( iSlot ) + iAmount );
	pState->AddMoneyEarned( iSlot, iAmount );
}

// The player responsible for an attacker: the player itself, or the owner of a bought sentry / rebel.
static CBasePlayer *GetResponsiblePlayer( CBaseEntity *pAttacker, bool *pbViaSupport )
{
	*pbViaSupport = false;
	if ( !pAttacker )
		return NULL;

	if ( pAttacker->IsPlayer() )
		return ToBasePlayer( pAttacker );

	CBaseEntity *pOwner = Survival_GetSupportOwner( pAttacker );
	if ( pOwner && pOwner->IsPlayer() )
	{
		*pbViaSupport = true;
		return ToBasePlayer( pOwner );
	}

	return NULL;
}

//-----------------------------------------------------------------------------
// NPC hooks (from CAI_BaseNPC)
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
// Hit markers: tell the shooter their hit landed (client draws the marker).
//-----------------------------------------------------------------------------
#define SURVIVAL_HIT_KILL		1
#define SURVIVAL_HIT_HEADSHOT	2

static void SendHitMarker( CBasePlayer *pPlayer, CAI_BaseNPC *pNPC, bool bKill )
{
	if ( !pPlayer || pPlayer->IsFakeClient() )
		return;

	// No markers for shooting friendlies.
	if ( pNPC->IRelationType( pPlayer ) == D_LI )
		return;

	int iFlags = bKill ? SURVIVAL_HIT_KILL : 0;
	if ( pNPC->LastHitGroup() == HITGROUP_HEAD )
		iFlags |= SURVIVAL_HIT_HEADSHOT;

	// Networked counters on the player; the client plays the marker when they change.
	CHL2MP_Player *pHL2MP = dynamic_cast<CHL2MP_Player *>( pPlayer );
	if ( !pHL2MP )
		return;
	pHL2MP->m_iSurvivalHitFlags = iFlags & SURVIVAL_HIT_HEADSHOT ? 1 : 0;
	if ( bKill )
		pHL2MP->m_iSurvivalKillCount = ( pHL2MP->m_iSurvivalKillCount + 1 ) & 0xFF;
	else
		pHL2MP->m_iSurvivalHitCount = ( pHL2MP->m_iSurvivalHitCount + 1 ) & 0xFF;

	extern ConVar sv_survival_debug;
	if ( sv_survival_debug.GetBool() )
		Msg( "[Survival] hit marker -> %s (flags %d)\n", pPlayer->GetPlayerName(), iFlags );
}

void CHLSurvivalRules::OnNPCDamaged( CAI_BaseNPC *pNPC, const CTakeDamageInfo &info )
{
	bool bViaSupport;
	CBasePlayer *pPlayer = GetResponsiblePlayer( info.GetAttacker(), &bViaSupport );
	if ( !pPlayer || bViaSupport )
		return;

	if ( info.GetDamage() > 0.0f && pNPC->GetHealth() > 0 )
		SendHitMarker( pPlayer, pNPC, false );

	int iSlot = pPlayer->entindex();
	if ( iSlot > 0 && iSlot < 32 )
	{
		pNPC->m_nSurvivalDamagerMask |= ( 1u << iSlot );
	}
}

void CHLSurvivalRules::OnNPCKilled( CAI_BaseNPC *pNPC, const CTakeDamageInfo &info )
{
	if ( !Survival_IsHostileNPC( pNPC ) && !( pNPC->GetDefaultRelationshipDisposition( CLASS_PLAYER ) == D_HT ) )
		return;

	CSurvivalGameState *pState = SurvivalGameState();
	if ( !pState )
		return;

	int iReward = GetRewardForNPC( pNPC );

	bool bViaSupport;
	CBasePlayer *pKiller = GetResponsiblePlayer( info.GetAttacker(), &bViaSupport );
	int iKillerSlot = pKiller ? pKiller->entindex() : 0;

	if ( pKiller && !bViaSupport )
		SendHitMarker( pKiller, pNPC, true );

	if ( pKiller && CSurvivalGameState::IsValidSlot( iKillerSlot ) )
	{
		int iAmount = iReward;
		if ( bViaSupport )
		{
			iAmount = (int)( iReward * sv_survival_support_kill_share.GetFloat() );
		}
		else if ( pNPC->LastHitGroup() == HITGROUP_HEAD )
		{
			iAmount += (int)( iReward * sv_survival_headshot_bonus.GetFloat() );
		}

		GiveMoney( iKillerSlot, iAmount );
		pState->AddKill( iKillerSlot );
	}

	// Assists
	int iAssist = (int)( iReward * sv_survival_assist_share.GetFloat() );
	for ( int i = 1; i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		if ( i == iKillerSlot )
			continue;

		if ( pNPC->m_nSurvivalDamagerMask & ( 1u << i ) )
		{
			GiveMoney( i, iAssist );
		}
	}

	if ( m_pDirector )
		m_pDirector->OnEnemyKilled( pNPC );
}

//-----------------------------------------------------------------------------
// Armories and buying
//-----------------------------------------------------------------------------
void CHLSurvivalRules::OnArmoryUsed( CHL2MP_Player *pPlayer, CBaseEntity *pArmory, int iArmoryMask )
{
	int iSlot = pPlayer->entindex();
	if ( !CSurvivalGameState::IsValidSlot( iSlot ) )
		return;

	if ( IsPlayerDowned( pPlayer ) || GetPhase() == SURVIVAL_PHASE_GAMEOVER )
		return;

	m_hLastArmory[iSlot] = pArmory;
	m_iLastArmoryMask[iSlot] = iArmoryMask;

	// Tell the client to open the buy menu on the right tabs.
	engine->ClientCommand( pPlayer->edict(), "%s %d\n", SURVIVAL_CMD_OPEN_BUYMENU, iArmoryMask );
}

bool CHLSurvivalRules::TryBuy( CHL2MP_Player *pPlayer, const char *pszItemId )
{
	CSurvivalGameState *pState = SurvivalGameState();
	int iSlot = pPlayer->entindex();
	if ( !pState || !CSurvivalGameState::IsValidSlot( iSlot ) )
		return false;

	const SurvivalShopItem_t *pItem = SurvivalShop_FindItem( pszItemId );
	if ( !pItem )
	{
		ClientPrint( pPlayer, HUD_PRINTCONSOLE, UTIL_VarArgs( "Unknown item '%s'\n", pszItemId ) );
		return false;
	}

	if ( !pPlayer->IsAlive() || IsPlayerDowned( pPlayer ) || GetPhase() == SURVIVAL_PHASE_GAMEOVER )
		return false;

	// Must be standing at an armory that sells this.
	CBaseEntity *pArmory = m_hLastArmory[iSlot];
	if ( !pArmory || !( m_iLastArmoryMask[iSlot] & pItem->iArmoryMask ) ||
		 ( pArmory->WorldSpaceCenter() - pPlayer->WorldSpaceCenter() ).LengthSqr() > Square( SURVIVAL_ARMORY_USE_RADIUS ) )
	{
		ClientPrint( pPlayer, HUD_PRINTCENTER, "Use an armory to buy this" );
		return false;
	}

	int iUnlockWave = IsWaveInProgress() ? GetWave() : GetWave() + 1;
	if ( pItem->iMinWave > iUnlockWave )
	{
		ClientPrint( pPlayer, HUD_PRINTCENTER, UTIL_VarArgs( "%s unlocks at wave %d", pItem->pszName, pItem->iMinWave ) );
		return false;
	}

	int iPrice = SurvivalShop_GetPrice( pItem, IsWaveInProgress() );
	if ( iPrice < 0 )
	{
		ClientPrint( pPlayer, HUD_PRINTCENTER, "Armories are closed during waves" );
		return false;
	}

	if ( pState->GetMoney( iSlot ) < iPrice )
	{
		ClientPrint( pPlayer, HUD_PRINTCENTER, UTIL_VarArgs( "Not enough money ($%d needed)", iPrice ) );
		return false;
	}

	if ( !GiveShopItem( pPlayer, pItem ) )
		return false;

	pState->SetMoney( iSlot, pState->GetMoney( iSlot ) - iPrice );
	pPlayer->EmitSound( "HL2Player.Use" );
	return true;
}

extern ConVar sv_survival_primary_limit;

void CHLSurvivalRules::EnforcePrimarySlots( CHL2MP_Player *pPlayer, const char *pszNewWeapon )
{
	int iLimit = sv_survival_primary_limit.GetInt();
	if ( iLimit <= 0 )
		return;	// HL2-style: carry everything

	if ( !SurvivalShop_IsPrimaryWeapon( pszNewWeapon ) || pPlayer->Weapon_OwnsThisType( pszNewWeapon ) )
		return;

	CBaseCombatWeapon *pPrimaries[MAX_WEAPONS];
	int iPrimaries = 0;
	for ( int i = 0; i < pPlayer->WeaponCount(); i++ )
	{
		CBaseCombatWeapon *pWeapon = pPlayer->GetWeapon( i );
		if ( pWeapon && SurvivalShop_IsPrimaryWeapon( pWeapon->GetClassname() ) )
			pPrimaries[iPrimaries++] = pWeapon;
	}

	if ( iPrimaries < iLimit )
		return;

	// Replace the weapon in hand if it's a primary, otherwise the first one.
	CBaseCombatWeapon *pReplace = pPrimaries[0];
	CBaseCombatWeapon *pActive = pPlayer->GetActiveWeapon();
	if ( pActive && SurvivalShop_IsPrimaryWeapon( pActive->GetClassname() ) )
		pReplace = pActive;

	if ( pReplace == pActive )
	{
		pPlayer->ClearActiveWeapon();
	}

	pPlayer->Weapon_Detach( pReplace );
	UTIL_Remove( pReplace );
}

bool CHLSurvivalRules::GiveShopItem( CHL2MP_Player *pPlayer, const SurvivalShopItem_t *pItem )
{
	CSurvivalGameState *pState = SurvivalGameState();
	int iSlot = pPlayer->entindex();

	switch ( pItem->iAction )
	{
	case SURVIVAL_GIVE_WEAPON:
		{
			CBaseCombatWeapon *pOwned = pPlayer->Weapon_OwnsThisType( pItem->pszGive );
			if ( pOwned )
			{
				// Already have it: buying again restocks its ammo.
				int iAmmoType = pOwned->GetPrimaryAmmoType();
				if ( iAmmoType < 0 || pPlayer->GiveAmmo( pItem->iAmount, iAmmoType, false ) <= 0 )
				{
					ClientPrint( pPlayer, HUD_PRINTCENTER, "You can't carry any more" );
					return false;
				}
				return true;
			}

			EnforcePrimarySlots( pPlayer, pItem->pszGive );

			CBaseEntity *pGiven = pPlayer->GiveNamedItem( pItem->pszGive );
			CBaseCombatWeapon *pWeapon = pPlayer->Weapon_OwnsThisType( pItem->pszGive );
			if ( !pWeapon )
			{
				if ( pGiven )
					UTIL_Remove( pGiven );
				return false;
			}

			// Grenade-type weapons count as one when given; top up to the bought amount.
			int iAmmoType = pWeapon->GetPrimaryAmmoType();
			if ( iAmmoType >= 0 )
			{
				int iExtra = pItem->bPrimary ? pItem->iAmount : MAX( 0, pItem->iAmount - 1 );
				if ( iExtra > 0 )
					pPlayer->GiveAmmo( iExtra, iAmmoType, false );
			}

			if ( pItem->bPrimary )
				pPlayer->Weapon_Switch( pWeapon );

			return true;
		}

	case SURVIVAL_GIVE_AMMO:
		if ( pPlayer->CBaseCombatCharacter::GiveAmmo( pItem->iAmount, pItem->pszGive, false ) <= 0 )
		{
			ClientPrint( pPlayer, HUD_PRINTCENTER, "You can't carry any more" );
			return false;
		}
		return true;

	case SURVIVAL_GIVE_AMMO_REFILL:
		{
			int iGiven = 0;
			for ( int i = 0; i < pPlayer->WeaponCount(); i++ )
			{
				CBaseCombatWeapon *pWeapon = pPlayer->GetWeapon( i );
				if ( !pWeapon )
					continue;

				int iTypes[2] = { pWeapon->GetPrimaryAmmoType(), pWeapon->GetSecondaryAmmoType() };
				for ( int t = 0; t < 2; t++ )
				{
					if ( iTypes[t] < 0 )
						continue;
					// Don't refill grenades/energy balls; those are bought individually.
					if ( !Q_stricmp( GetAmmoDef()->GetAmmoOfIndex( iTypes[t] )->pName, "grenade" ) ||
						 !Q_stricmp( GetAmmoDef()->GetAmmoOfIndex( iTypes[t] )->pName, "slam" ) ||
						 t == 1 )
						continue;

					iGiven += pPlayer->GiveAmmo( pPlayer->GetMaxAmmo( iTypes[t] ), iTypes[t], false );
				}
			}

			if ( iGiven <= 0 )
			{
				ClientPrint( pPlayer, HUD_PRINTCENTER, "Ammo already full" );
				return false;
			}
			return true;
		}

	case SURVIVAL_GIVE_HEALTH:
		if ( pPlayer->GetHealth() >= pPlayer->GetMaxHealth() )
		{
			ClientPrint( pPlayer, HUD_PRINTCENTER, "Health already full" );
			return false;
		}
		pPlayer->TakeHealth( pItem->iAmount, DMG_GENERIC );
		return true;

	case SURVIVAL_GIVE_ARMOR:
		if ( pPlayer->ArmorValue() >= pItem->iAmount )
		{
			ClientPrint( pPlayer, HUD_PRINTCENTER, "Armor already full" );
			return false;
		}
		pPlayer->SetArmorValue( pItem->iAmount );
		return true;

	case SURVIVAL_GIVE_PERK:
		if ( pState->HasPerk( iSlot, pItem->iAmount ) )
		{
			ClientPrint( pPlayer, HUD_PRINTCENTER, "You already have that perk" );
			return false;
		}
		pState->SetPerks( iSlot, pState->GetPerks( iSlot ) | pItem->iAmount );

		if ( pItem->iAmount == SURVIVAL_PERK_EXTRA_HEALTH )
		{
			pPlayer->SetMaxHealth( 150 );
			pPlayer->TakeHealth( 50, DMG_GENERIC );
		}
		return true;

	case SURVIVAL_GIVE_SENTRY:
		return Survival_DeploySentry( pPlayer );

	case SURVIVAL_GIVE_ALLIES:
		return Survival_SpawnAllies( pPlayer, pItem->iAmount );

	case SURVIVAL_GIVE_AIRSTRIKE:
		return Survival_CallAirstrike( pPlayer, pItem->iAmount );
	}

	return false;
}

//-----------------------------------------------------------------------------
// Starting kit and character models
//-----------------------------------------------------------------------------
void CHLSurvivalRules::GiveStartingLoadout( CHL2MP_Player *pPlayer )
{
	pPlayer->EquipSuit();

	pPlayer->CBaseCombatCharacter::GiveAmmo( sv_survival_start_pistol_ammo.GetInt(), "Pistol", true );
	pPlayer->GiveNamedItem( "weapon_crowbar" );
	pPlayer->GiveNamedItem( "weapon_pistol" );
	pPlayer->GiveNamedItem( "weapon_frag" );

	CBaseCombatWeapon *pPistol = pPlayer->Weapon_OwnsThisType( "weapon_pistol" );
	if ( pPistol )
		pPlayer->Weapon_Switch( pPistol );
}

const char *CHLSurvivalRules::GetSurvivalPlayerModel( CHL2MP_Player *pPlayer )
{
	int iIndex = MAX( 0, pPlayer->entindex() - 1 ) % ARRAYSIZE( s_pszSurvivalPlayerModels );
	return s_pszSurvivalPlayerModels[iIndex];
}

bool CHLSurvivalRules::ShouldSpawnAsSpectator( CHL2MP_Player *pPlayer )
{
	// Joining mid-wave: watch until the buy phase.
	int iSlot = pPlayer->entindex();
	if ( !CSurvivalGameState::IsValidSlot( iSlot ) )
		return true;

	return IsWaveInProgress() && !m_bInMatch[iSlot];
}

//-----------------------------------------------------------------------------
// survival_givemoney <amount> [all | player name]   (cheat)
//-----------------------------------------------------------------------------
CON_COMMAND_F( survival_givemoney, "Give cash. survival_givemoney <amount> [all | player name]. Defaults to you.", FCVAR_CHEAT )
{
	CSurvivalGameState *pState = SurvivalGameState();
	if ( !pState || args.ArgC() < 2 )
	{
		Msg( "Usage: survival_givemoney <amount> [all | player name]\n" );
		return;
	}

	int iAmount = atoi( args[1] );
	const char *pszWho = args.ArgC() >= 3 ? args[2] : NULL;

	for ( int i = 1; i <= gpGlobals->maxClients && i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		CBasePlayer *pPlayer = UTIL_PlayerByIndex( i );
		if ( !pPlayer )
			continue;

		bool bMatch;
		if ( !pszWho )
			bMatch = ( pPlayer == UTIL_GetCommandClient() ) || ( !UTIL_GetCommandClient() && i == 1 );
		else if ( !Q_stricmp( pszWho, "all" ) )
			bMatch = true;
		else
			bMatch = Q_stristr( pPlayer->GetPlayerName(), pszWho ) != NULL;

		if ( !bMatch )
			continue;

		pState->SetMoney( i, MAX( 0, pState->GetMoney( i ) + iAmount ) );
		Msg( "Gave $%d to %s (now $%d)\n", iAmount, pPlayer->GetPlayerName(), pState->GetMoney( i ) );
	}
}
