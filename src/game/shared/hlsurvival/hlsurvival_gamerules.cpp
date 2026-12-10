//========= HL Survival ======================================================//
//
// Purpose: HL Survival game rules (core). Economy and shop are in
//          server/hlsurvival/survival_economy.cpp, downed/revive in
//          server/hlsurvival/survival_revive.cpp, the wave director in
//          server/hlsurvival/survival_director.cpp.
//
//=============================================================================//

#include "cbase.h"
#include "hlsurvival_gamerules.h"
#include "survival_gamestate.h"

#ifndef CLIENT_DLL
#include "hl2mp_player.h"
#include "ai_basenpc.h"
#include "team.h"
#include "survival_director.h"
#include "survival_ai_util.h"
#include "survival_shop.h"
#include "ammodef.h"
#include "precache_register.h"
#endif

#include "SoundEmitterSystem/isoundemittersystembase.h"
extern ISoundEmitterSystemBase *soundemitterbase;

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

REGISTER_GAMERULES_CLASS( CHLSurvivalRules );

// Shared (replicated) so the HUD can show the ready-up prompt.
ConVar sv_survival_ready_to_start( "sv_survival_ready_to_start", "1", FCVAR_NOTIFY | FCVAR_REPLICATED, "The first wave waits until every player has readied up (0 = start on a timer)." );

#ifndef CLIENT_DLL
ConVar sv_survival_primary_limit( "sv_survival_primary_limit", "0", FCVAR_NOTIFY | FCVAR_REPLICATED, "Max primary weapons a player can carry (0 = no limit, like HL2)." );
ConVar sv_survival_friendly_fire( "sv_survival_friendly_fire", "0", FCVAR_NOTIFY | FCVAR_REPLICATED,
	"Whether players can damage each other (their own explosives still hurt them)." );
#endif

//-----------------------------------------------------------------------------
// Shared
//-----------------------------------------------------------------------------
CHLSurvivalRules::CHLSurvivalRules()
{
	// CS:S weapon sounds (weapon_css_*). Loaded on both client and server.
	soundemitterbase->AddSoundOverrides( "scripts/game_sounds_weapons_css.txt", true );
	soundemitterbase->AddSoundOverrides( "scripts/game_sounds_survival.txt", true );

#ifndef CLIENT_DLL
	// Build stamp, so a console log shows which server.dll is running.
	Msg( "HL Survival server build %s %s\n", __DATE__, __TIME__ );

	m_pDirector = new CSurvivalDirector( this );
	m_bChangeLevelDone = false;

	for ( int i = 0; i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		m_iLastArmoryMask[i] = 0;
		m_bUsedSelfRevive[i] = false;
		m_bInMatch[i] = false;
		m_iVote[i] = 0;
	}
#endif
}

CHLSurvivalRules::~CHLSurvivalRules()
{
#ifndef CLIENT_DLL
	delete m_pDirector;
	m_pDirector = NULL;
#endif
}

int CHLSurvivalRules::GetPhase() const
{
	CSurvivalGameState *pState = SurvivalGameState();
	return pState ? pState->GetPhase() : SURVIVAL_PHASE_WAITING;
}

int CHLSurvivalRules::GetWave() const
{
	CSurvivalGameState *pState = SurvivalGameState();
	return pState ? pState->GetWave() : 0;
}

bool CHLSurvivalRules::IsPlayerDowned( CBaseEntity *pPlayer ) const
{
	CSurvivalGameState *pState = SurvivalGameState();
	return pState && pState->IsPlayerDowned( pPlayer );
}

#ifndef CLIENT_DLL

//-----------------------------------------------------------------------------
// Setup
//-----------------------------------------------------------------------------
void CHLSurvivalRules::Precache( void )
{
	BaseClass::Precache();

	// NOTE: NPCs are NOT precached here. Game rules precache runs before the
	// world loads the AI schedule tables, and creating an NPC that early
	// leaves its class with broken schedules for the whole map. See
	// Survival_PrecacheNPCs below, which runs after the schedules are loaded.

	CBaseEntity::PrecacheModel( "models/combine_super_soldier.mdl" );
	CBaseEntity::PrecacheModel( "models/combine_soldier.mdl" );

	CBaseEntity::PrecacheScriptSound( "HL2Player.Use" );
	CBaseEntity::PrecacheScriptSound( "BaseExplosionEffect.Sound" );
}

//-----------------------------------------------------------------------------
// Precache everything the director and shop create at runtime. Registered with
// CPrecacheRegister, which CWorld::Precache runs after the AI schedules load.
//-----------------------------------------------------------------------------
static void Survival_PrecacheNPCs( void *pUser )
{
	if ( !HLSurvivalRules() )
		return;

	static const char *s_pszPrecache[] =
	{
		"npc_headcrab", "npc_headcrab_fast", "npc_headcrab_black", "npc_zombie", "npc_fastzombie",
		"npc_poisonzombie", "npc_zombine", "npc_antlion", "npc_metropolice", "npc_combine_s",
		"npc_manhack", "npc_combinegunship", "npc_hunter", "npc_strider", "env_headcrabcanister",
		"npc_turret_floor", "npc_citizen",
	};

	for ( int i = 0; i < ARRAYSIZE( s_pszPrecache ); i++ )
	{
		UTIL_PrecacheOther( s_pszPrecache[i] );
	}
}
PRECACHE_REGISTER_FN( Survival_PrecacheNPCs );

void CHLSurvivalRules::CreateStandardEntities( void )
{
	BaseClass::CreateStandardEntities();

	CBaseEntity::Create( "survival_gamestate", vec3_origin, vec3_angle );
}

void CHLSurvivalRules::LevelInitPostEntity( void )
{
	BaseClass::LevelInitPostEntity();

	for ( int i = 0; i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		m_hLastArmory[i] = NULL;
		m_iLastArmoryMask[i] = 0;
		m_bUsedSelfRevive[i] = false;
		m_bInMatch[i] = false;
		m_iVote[i] = 0;
	}

	if ( m_pDirector )
		m_pDirector->LevelInit();
}

void CHLSurvivalRules::InitDefaultAIRelationships( void )
{
	Survival_InitDefaultAIRelationships();
}

//-----------------------------------------------------------------------------
// Think: no frag or time limit. The director runs the match.
//-----------------------------------------------------------------------------
void CHLSurvivalRules::Think( void )
{
	CGameRules::Think();

	if ( g_fGameOver )
	{
		// Intermission from a map change vote.
		if ( m_flIntermissionEndTime < gpGlobals->curtime && !m_bChangeLevelDone )
		{
			m_bChangeLevelDone = true;
			ChangeLevel();
		}
		return;
	}

	if ( m_pDirector )
		m_pDirector->Think();
}

void CHLSurvivalRules::ClientSettingsChanged( CBasePlayer *pPlayer )
{
	// Skip CHL2MPRules: its cl_playermodel handling swaps models and teams.
	// Survival characters are fixed per slot (CHLSurvival_Player::SetPlayerModel).
	CTeamplayRules::ClientSettingsChanged( pPlayer );
}

int CHLSurvivalRules::ItemShouldRespawn( CItem *pItem )
{
	// Map-placed ammo/health is a one-time find, not a deathmatch respawning pickup.
	return GR_ITEM_RESPAWN_NO;
}

void CHLSurvivalRules::GoToIntermission( void )
{
	// Only used for the "next map" vote; survival has no frag/time limit.
	BaseClass::GoToIntermission();
}

//-----------------------------------------------------------------------------
// NPC bullet damage. HL2MP's ammo table only has player damage (players use
// their weapon script damage), so NPC bullets would do nothing. Use HL2's
// sk_npc_dmg_* values, with HL2's defaults when the cvar isn't set.
//-----------------------------------------------------------------------------
float CHLSurvivalRules::GetAmmoDamage( CBaseEntity *pAttacker, CBaseEntity *pVictim, int nAmmoType )
{
	float flDamage = BaseClass::GetAmmoDamage( pAttacker, pVictim, nAmmoType );
	if ( flDamage > 0.0f || !pAttacker )
		return flDamage;

	Ammo_t *pAmmo = GetAmmoDef()->GetAmmoOfIndex( nAmmoType );
	if ( !pAmmo || !pAmmo->pName )
		return flDamage;

	if ( pAttacker->IsPlayer() )
	{
		// HL2MP's own guns pass their script damage, but the CS:S weapons rely on the
		// ammo table, where HL2MP's player damage is 0. Use HL2's player values.
		struct PlayerDamage_t { const char *pszAmmo; float flDamage; };
		static const PlayerDamage_t s_PlayerDamage[] =
		{
			{ "Pistol",		8.0f },
			{ "SMG1",		5.0f },
			{ "AR2",		8.0f },
			{ "Buckshot",	8.0f },
			{ "357",		40.0f },
		};
		for ( int i = 0; i < ARRAYSIZE( s_PlayerDamage ); i++ )
		{
			if ( !Q_stricmp( pAmmo->pName, s_PlayerDamage[i].pszAmmo ) )
				return s_PlayerDamage[i].flDamage;
		}
		return flDamage;
	}

	struct NPCDamage_t { const char *pszAmmo; const char *pszCvar; float flDefault; };
	static const NPCDamage_t s_NPCDamage[] =
	{
		{ "Pistol",		"sk_npc_dmg_pistol",		3.0f },
		{ "SMG1",		"sk_npc_dmg_smg1",			3.0f },
		{ "AR2",		"sk_npc_dmg_ar2",			3.0f },
		{ "Buckshot",	"sk_npc_dmg_buckshot",		3.0f },
		{ "357",		"sk_npc_dmg_357",			30.0f },
		{ "XBowBolt",	"sk_npc_dmg_crossbow",		10.0f },
	};

	for ( int i = 0; i < ARRAYSIZE( s_NPCDamage ); i++ )
	{
		if ( Q_stricmp( pAmmo->pName, s_NPCDamage[i].pszAmmo ) )
			continue;

		ConVarRef cvar( s_NPCDamage[i].pszCvar, true );
		float flCvar = cvar.IsValid() ? cvar.GetFloat() : 0.0f;
		return ( flCvar > 0.0f ) ? flCvar : s_NPCDamage[i].flDefault;
	}

	return flDamage;
}

//-----------------------------------------------------------------------------
// Players are one team.
//-----------------------------------------------------------------------------
int CHLSurvivalRules::PlayerRelationship( CBaseEntity *pPlayer, CBaseEntity *pTarget )
{
	if ( pPlayer && pTarget && pPlayer->IsPlayer() && pTarget->IsPlayer() )
		return GR_TEAMMATE;

	return GR_NOTTEAMMATE;
}

bool CHLSurvivalRules::FPlayerCanTakeDamage( CBasePlayer *pPlayer, CBaseEntity *pAttacker, const CTakeDamageInfo &info )
{
	if ( pAttacker && pAttacker->IsPlayer() && pAttacker != pPlayer && !sv_survival_friendly_fire.GetBool() )
		return false;

	return BaseClass::FPlayerCanTakeDamage( pPlayer, pAttacker, info );
}

bool CHLSurvivalRules::ModifyPlayerDamage( CHL2MP_Player *pPlayer, CTakeDamageInfo &info )
{
	CBaseEntity *pAttacker = info.GetAttacker();
	if ( !pAttacker )
		return true;

	// Bought allies (sentries, rebels) never hurt players.
	CAI_BaseNPC *pNPC = pAttacker->MyNPCPointer();
	if ( pNPC && pNPC->GetDefaultRelationshipDisposition( CLASS_PLAYER ) == D_LI )
		return false;

	// Enemies hit harder as waves go on.
	if ( pNPC && Survival_IsHostileNPC( pNPC ) )
	{
		info.ScaleDamage( Survival_GetEnemyDamageScale( GetWave() ) );
	}

	return true;
}

//-----------------------------------------------------------------------------
// Spawning
//-----------------------------------------------------------------------------
bool CHLSurvivalRules::FPlayerCanRespawn( CBasePlayer *pPlayer )
{
	// During waves dead players wait for the next buy phase (the director
	// respawns them). Outside of waves, e.g. a fall during buy time, respawn normally.
	return GetPhase() == SURVIVAL_PHASE_WAITING || GetPhase() == SURVIVAL_PHASE_BUY;
}

void CHLSurvivalRules::PlayerSpawn( CBasePlayer *pPlayer )
{
	BaseClass::PlayerSpawn( pPlayer );

	int iSlot = pPlayer->entindex();
	CSurvivalGameState *pState = SurvivalGameState();
	if ( !pState || !CSurvivalGameState::IsValidSlot( iSlot ) )
		return;

	// Late joiners are only added to the match outside of waves (they spectate until then).
	if ( !m_bInMatch[iSlot] && !IsWaveInProgress() )
	{
		// First time in this match (or joined mid-match): starting money.
		m_bInMatch[iSlot] = true;
		pState->ResetSlot( iSlot );
		pState->SetMoney( iSlot, ConVarRef( "sv_survival_start_money" ).GetInt() );
	}

	pState->SetDowned( iSlot, false, 0.0f );

	// Juggernaut perk
	if ( pState->HasPerk( iSlot, SURVIVAL_PERK_EXTRA_HEALTH ) )
	{
		pPlayer->SetMaxHealth( 150 );
		pPlayer->SetHealth( 150 );
	}
	else
	{
		pPlayer->SetMaxHealth( 100 );
	}
}

void CHLSurvivalRules::PlayerKilled( CBasePlayer *pVictim, const CTakeDamageInfo &info )
{
	BaseClass::PlayerKilled( pVictim, info );

	CSurvivalGameState *pState = SurvivalGameState();
	if ( pState )
		pState->SetDowned( pVictim->entindex(), false, 0.0f );

	UTIL_ClientPrintAll( HUD_PRINTTALK, UTIL_VarArgs( "%s has died. They'll be back next buy phase.\n", pVictim->GetPlayerName() ) );
}

int CHLSurvivalRules::CountActivePlayers( bool bIncludeDowned ) const
{
	int iCount = 0;
	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pPlayer = UTIL_PlayerByIndex( i );
		if ( !pPlayer || !pPlayer->IsConnected() || !pPlayer->IsAlive() || pPlayer->IsObserver() )
			continue;

		if ( !bIncludeDowned && IsPlayerDowned( pPlayer ) )
			continue;

		iCount++;
	}
	return iCount;
}

int CHLSurvivalRules::CountConnectedPlayers() const
{
	int iCount = 0;
	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pPlayer = UTIL_PlayerByIndex( i );
		if ( pPlayer && pPlayer->IsConnected() )
			iCount++;
	}
	return iCount;
}

void CHLSurvivalRules::RespawnDeadPlayers()
{
	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CHL2MP_Player *pPlayer = ToHL2MPPlayer( UTIL_PlayerByIndex( i ) );
		if ( !pPlayer || !pPlayer->IsConnected() )
			continue;

		if ( pPlayer->IsAlive() && !pPlayer->IsObserver() )
			continue;

		if ( pPlayer->IsObserver() )
		{
			pPlayer->StopObserverMode();
			pPlayer->State_Transition( STATE_ACTIVE );
		}

		pPlayer->Spawn();
	}
}

void CHLSurvivalRules::RestartMatch()
{
	if ( m_pDirector )
	{
		m_pDirector->DebugKillAllEnemies();
	}

	for ( int i = 0; i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		m_bInMatch[i] = false;
		m_iVote[i] = 0;
		m_bUsedSelfRevive[i] = false;
	}

	CleanUpMap();

	if ( m_pDirector )
	{
		m_pDirector->LevelInit();
	}

	// Everybody starts fresh: kill their loadouts and respawn.
	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CHL2MP_Player *pPlayer = ToHL2MPPlayer( UTIL_PlayerByIndex( i ) );
		if ( !pPlayer || !pPlayer->IsConnected() )
			continue;

		pPlayer->RemoveAllItems( true );
		if ( pPlayer->IsObserver() )
		{
			pPlayer->StopObserverMode();
			pPlayer->State_Transition( STATE_ACTIVE );
		}
		pPlayer->Spawn();
	}
}

void CHLSurvivalRules::ChangeToNextMap()
{
	GoToIntermission();
}

//-----------------------------------------------------------------------------
// Disconnects: a leaving player's money is dropped.
//-----------------------------------------------------------------------------
void CHLSurvivalRules::ClientDisconnected( edict_t *pClient )
{
	CBasePlayer *pPlayer = (CBasePlayer *)CBaseEntity::Instance( pClient );
	if ( pPlayer )
	{
		int iSlot = pPlayer->entindex();
		if ( CSurvivalGameState::IsValidSlot( iSlot ) )
		{
			if ( SurvivalGameState() )
				SurvivalGameState()->ResetSlot( iSlot );

			m_bInMatch[iSlot] = false;
			m_iVote[iSlot] = 0;
			m_hLastArmory[iSlot] = NULL;
		}
	}

	BaseClass::ClientDisconnected( pClient );
}

//-----------------------------------------------------------------------------
// Weapons
//-----------------------------------------------------------------------------
#ifdef GAME_DLL
bool g_bSurvivalCheatGive = false;
#endif

#ifdef GAME_DLL
extern bool g_bSurvivalAllowPickup;
extern ConVar sv_survival_use_pickup;

bool CHLSurvivalRules::CanHaveItem( CBasePlayer *pPlayer, CItem *pItem )
{
	// Ground items need to be looked at and +used (see survival_player.cpp).
	if ( sv_survival_use_pickup.GetBool() && !g_bSurvivalAllowPickup )
		return false;

	return BaseClass::CanHaveItem( pPlayer, pItem );
}
#endif

bool CHLSurvivalRules::CanHavePlayerItem( CBasePlayer *pPlayer, CBaseCombatWeapon *pWeapon )
{
#ifdef GAME_DLL
	if ( sv_survival_use_pickup.GetBool() && !g_bSurvivalAllowPickup )
		return false;
#endif

	// Downed players can't pick anything up.
	if ( IsPlayerDowned( pPlayer ) )
		return false;

	// Two primary slots: picking up a third primary off the ground isn't allowed
	// (buying one replaces a slot instead).
	bool bCheatGive = false;
#ifdef GAME_DLL
	bCheatGive = g_bSurvivalCheatGive;
#endif
	int iLimit = sv_survival_primary_limit.GetInt();
	if ( iLimit > 0 && !bCheatGive && SurvivalShop_IsPrimaryWeapon( pWeapon->GetClassname() ) && !pPlayer->Weapon_OwnsThisType( pWeapon->GetClassname() ) )
	{
		int iPrimaries = 0;
		for ( int i = 0; i < pPlayer->WeaponCount(); i++ )
		{
			CBaseCombatWeapon *pOwned = pPlayer->GetWeapon( i );
			if ( pOwned && SurvivalShop_IsPrimaryWeapon( pOwned->GetClassname() ) )
				iPrimaries++;
		}

		if ( iPrimaries >= iLimit )
		{
#ifdef GAME_DLL
			static float s_flLastHint = 0.0f;
			if ( gpGlobals->curtime - s_flLastHint > 2.0f )
			{
				s_flLastHint = gpGlobals->curtime;
				ClientPrint( pPlayer, HUD_PRINTCENTER, UTIL_VarArgs( "You can only carry %d primary weapons", iLimit ) );
			}
#endif
			return false;
		}
	}

	return BaseClass::CanHavePlayerItem( pPlayer, pWeapon );
}

int CHLSurvivalRules::WeaponShouldRespawn( CBaseCombatWeapon *pWeapon )
{
	// Weapons come from the armories, not respawning pickups.
	return GR_WEAPON_RESPAWN_NO;
}

//-----------------------------------------------------------------------------
// Client commands
//-----------------------------------------------------------------------------
bool CHLSurvivalRules::ClientCommand( CBaseEntity *pEdict, const CCommand &args )
{
	CHL2MP_Player *pPlayer = ToHL2MPPlayer( pEdict );
	if ( pPlayer && args.ArgC() > 0 )
	{
		const char *pszCmd = args[0];
		int iSlot = pPlayer->entindex();

		if ( !Q_stricmp( pszCmd, SURVIVAL_CMD_BUY ) )
		{
			if ( args.ArgC() >= 2 )
				TryBuy( pPlayer, args[1] );
			return true;
		}

		if ( !Q_stricmp( pszCmd, SURVIVAL_CMD_READY ) )
		{
			CSurvivalGameState *pState = SurvivalGameState();
			if ( pState && IsBuyPhase() )
			{
				bool bReady = !pState->IsReady( iSlot );
				pState->SetReady( iSlot, bReady );
				UTIL_ClientPrintAll( HUD_PRINTTALK, UTIL_VarArgs( "%s is %s\n", pPlayer->GetPlayerName(), bReady ? "ready" : "not ready" ) );
				if ( m_pDirector )
					m_pDirector->OnPlayerReadyChanged();
			}
			return true;
		}

		if ( !Q_stricmp( pszCmd, SURVIVAL_CMD_VOTE ) )
		{
			if ( GetPhase() == SURVIVAL_PHASE_GAMEOVER && args.ArgC() >= 2 && CSurvivalGameState::IsValidSlot( iSlot ) )
			{
				if ( !Q_stricmp( args[1], "restart" ) )
					m_iVote[iSlot] = 1;
				else if ( !Q_stricmp( args[1], "nextmap" ) )
					m_iVote[iSlot] = 2;
			}
			return true;
		}
	}

	return BaseClass::ClientCommand( pEdict, args );
}

#endif // !CLIENT_DLL
