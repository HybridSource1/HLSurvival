//========= HL Survival ======================================================//
//
// Purpose: Wave director.
//
//          Match flow:  WAITING -> BUY -> WAVE -> BUY -> WAVE ... -> GAMEOVER
//
//          Each wave gets a budget that grows with the wave number and the
//          number of players. The director spends it on roster entries that
//          have unlocked by that wave, queues them, and spawns them out of
//          the players' sight at a steady pace, never exceeding the live-NPC
//          cap. Every 5th wave is a special (themed) wave.
//
//          All the numbers here are starting values to tune in playtests;
//          most are cvars.
//
//=============================================================================//

#include "cbase.h"
#include "ai_basenpc.h"
#include "ai_network.h"
#include "ai_node.h"
#include "ai_hull.h"
#include "ai_moveprobe.h"
#include "ai_utils.h"
#include "filesystem.h"
#include "KeyValues.h"
#include "hl2mp_player.h"
#include "hlsurvival_gamerules.h"
#include "survival_gamestate.h"
#include "survival_director.h"
#include "survival_entities.h"
#include "survival_ai_util.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

//-----------------------------------------------------------------------------
// Tuning
//-----------------------------------------------------------------------------
extern ConVar sv_survival_ready_to_start;
ConVar sv_survival_ready_timeout( "sv_survival_ready_timeout", "0", FCVAR_NOTIFY, "With ready-to-start on: start anyway after this many seconds (0 = wait forever)." );
ConVar sv_survival_start_delay( "sv_survival_start_delay", "20", FCVAR_NOTIFY, "Seconds after the first player spawns before the first buy phase ends and wave 1 starts." );
ConVar sv_survival_buy_time( "sv_survival_buy_time", "30", FCVAR_NOTIFY, "Length of the buy phase between waves, in seconds." );
ConVar sv_survival_gameover_time( "sv_survival_gameover_time", "20", FCVAR_NOTIFY, "Seconds the end screen stays up before the vote result is applied." );
ConVar sv_survival_start_money( "sv_survival_start_money", "500", FCVAR_NOTIFY, "Money each player starts the match with (and late joiners get)." );
ConVar sv_survival_wave_bonus( "sv_survival_wave_bonus", "250", FCVAR_NOTIFY, "End-of-wave bonus paid to every player." );
ConVar sv_survival_wave_bonus_per_wave( "sv_survival_wave_bonus_per_wave", "50", FCVAR_NOTIFY, "Extra end-of-wave bonus per wave number." );
ConVar sv_survival_budget_base( "sv_survival_budget_base", "6", FCVAR_NOTIFY, "Enemy budget for wave 0; see sv_survival_budget_per_wave." );
ConVar sv_survival_budget_per_wave( "sv_survival_budget_per_wave", "4", FCVAR_NOTIFY, "Enemy budget added per wave." );
ConVar sv_survival_budget_per_player( "sv_survival_budget_per_player", "0.5", FCVAR_NOTIFY, "Budget multiplier added per player beyond the first (0.5 = 4 players get 2.5x)." );
ConVar sv_survival_special_wave_interval( "sv_survival_special_wave_interval", "5", FCVAR_NOTIFY, "Every Nth wave is a special themed wave." );
ConVar sv_survival_special_wave_budget( "sv_survival_special_wave_budget", "1.25", FCVAR_NOTIFY, "Budget multiplier for special waves." );
ConVar sv_survival_max_alive( "sv_survival_max_alive", "24", FCVAR_NOTIFY, "Maximum hostile NPCs alive at once." );
ConVar sv_survival_spawn_interval( "sv_survival_spawn_interval", "2.0", FCVAR_NOTIFY, "Seconds between spawn groups at wave 1." );
ConVar sv_survival_spawn_interval_min( "sv_survival_spawn_interval_min", "0.6", FCVAR_NOTIFY, "Fastest spawn pacing at high waves." );
ConVar sv_survival_spawn_min_dist( "sv_survival_spawn_min_dist", "512", FCVAR_NOTIFY, "Enemies never spawn closer than this to a player." );
ConVar sv_survival_spawn_max_dist( "sv_survival_spawn_max_dist", "3000", FCVAR_NOTIFY, "Spawn points farther than this from every player are used only as a fallback." );
ConVar sv_survival_heavy_per_waves( "sv_survival_heavy_per_waves", "8", FCVAR_NOTIFY, "One extra heavy unit (hunter/gunship/strider) allowed alive per N waves." );
ConVar sv_survival_lost_time( "sv_survival_lost_time", "40", FCVAR_NOTIFY, "Wave enemies that no player has been near or seen for this long are removed (stuck, fell out of the map, wandered off)." );
ConVar sv_survival_lost_dist( "sv_survival_lost_dist", "1500", FCVAR_NOTIFY, "An enemy within this distance of a player counts as found." );
ConVar sv_survival_straggler_time( "sv_survival_straggler_time", "90", FCVAR_NOTIFY, "If only a few enemies are left for this long and none can be found, they are removed so the wave can end." );
ConVar sv_survival_debug( "sv_survival_debug", "0", FCVAR_CHEAT, "Print director decisions to the console." );
ConVar sv_survival_canisters( "sv_survival_canisters", "1", FCVAR_NOTIFY, "Deliver headcrabs by canister (1) or spawn them on the ground (0)." );

#define SURVIVAL_RECORDS_FILE	"survival_records.txt"

//-----------------------------------------------------------------------------
// Roster. Costs are per group. First waves follow the roster table in the
// outline doc; they are starting values to tune in playtests.
//-----------------------------------------------------------------------------
#define THEME( t ) ( 1 << ( t ) )
#define T_NORMAL	THEME( WAVE_THEME_NORMAL )
#define T_SUICIDE	THEME( WAVE_THEME_SUICIDE )
#define T_AIR		THEME( WAVE_THEME_AIR )
#define T_BOSS		THEME( WAVE_THEME_BOSS )
#define T_CHEM		THEME( WAVE_THEME_CHEMICAL )

static const SurvivalRosterEntry_t s_Roster[] =
{
	// name					classname				cost	wave	weight	flags									group	reward	keyvalues																					themes

	// Opening waves: headcrab pods and small groups of zombies
	{ "headcrab_canister",	"npc_headcrab",			3,		1,		8,		ROSTER_CANISTER,						3,		25,		"HeadcrabType 0 HeadcrabCount 3",															T_NORMAL },
	{ "zombie",				"npc_zombie",			3,		1,		12,		ROSTER_GROUND,							2,		75,		"",																							T_NORMAL },

	// Fast attackers
	{ "fastzombie",			"npc_fastzombie",		4,		3,		8,		ROSTER_GROUND,							2,		100,	"",																							T_SUICIDE },
	{ "fast_canister",		"npc_headcrab_fast",	4,		3,		4,		ROSTER_CANISTER,						3,		30,		"HeadcrabType 1 HeadcrabCount 3",															T_SUICIDE },
	{ "antlion",			"npc_antlion",			5,		3,		8,		ROSTER_GROUND,							3,		100,	"",																							T_NORMAL },

	// Infantry: metrocops, then Combine soldiers
	{ "metropolice",		"npc_metropolice",		4,		4,		10,		ROSTER_GROUND,							2,		125,	"additionalequipment weapon_pistol",														T_NORMAL },
	{ "metropolice_smg",	"npc_metropolice",		5,		5,		6,		ROSTER_GROUND,							2,		150,	"additionalequipment weapon_smg1 manhacks 1",												T_NORMAL | T_AIR },
	{ "combine_smg",		"npc_combine_s",		8,		6,		10,		ROSTER_GROUND,							3,		175,	"additionalequipment weapon_smg1 model models/combine_soldier.mdl NumGrenades 2",			T_NORMAL | T_AIR | T_BOSS },
	{ "combine_shotgun",	"npc_combine_s",		6,		6,		6,		ROSTER_GROUND,							2,		175,	"additionalequipment weapon_shotgun model models/combine_soldier.mdl NumGrenades 1 skin 1",	T_NORMAL | T_BOSS },

	// Suicide attackers
	{ "zombine",			"npc_zombine",			6,		5,		8,		ROSTER_GROUND,							2,		200,	"",																							T_SUICIDE },

	// Manhacks (fly; may use ground or air spawns)
	{ "manhack",			"npc_manhack",			4,		6,		6,		ROSTER_AIR | ROSTER_GROUND,				3,		75,		"",																							T_AIR },

	// Chemical attack
	{ "poisonzombie",		"npc_poisonzombie",		6,		7,		6,		ROSTER_GROUND,							1,		250,	"",																							T_CHEM },
	{ "poison_canister",	"npc_headcrab_black",	5,		7,		5,		ROSTER_CANISTER,						2,		40,		"HeadcrabType 2 HeadcrabCount 2",															T_CHEM },

	// Elite infantry
	{ "combine_elite",		"npc_combine_s",		12,		8,		6,		ROSTER_GROUND,							2,		300,	"additionalequipment weapon_ar2 model models/combine_super_soldier.mdl NumGrenades 3",		T_NORMAL | T_BOSS },

	// Air attack
	{ "gunship",			"npc_combinegunship",	30,		10,		2,		ROSTER_AIR | ROSTER_HEAVY,				1,		1500,	"",																							T_AIR },

	// Heavy unit
	{ "hunter",				"npc_hunter",			15,		12,		3,		ROSTER_LARGE | ROSTER_HEAVY,			1,		750,	"",																							T_NORMAL | T_BOSS },

	// Boss wave
	{ "strider",			"npc_strider",			50,		15,		1,		ROSTER_LARGE | ROSTER_HEAVY | ROSTER_BOSS,	1,	3000,	"",																							T_BOSS },
};

#undef THEME

static const SurvivalRosterEntry_t *FindRosterEntry( const char *pszName )
{
	for ( int i = 0; i < ARRAYSIZE( s_Roster ); i++ )
	{
		if ( !Q_stricmp( s_Roster[i].pszName, pszName ) )
			return &s_Roster[i];
	}
	return NULL;
}

int Survival_GetRewardForClassname( const char *pszClassname )
{
	if ( !pszClassname )
		return 0;

	// Elites share npc_combine_s; the rules check the model for those.
	for ( int i = 0; i < ARRAYSIZE( s_Roster ); i++ )
	{
		if ( !Q_stricmp( s_Roster[i].pszClassname, pszClassname ) )
			return s_Roster[i].iReward;
	}

	// NPCs the director doesn't spawn directly
	if ( !Q_stricmp( pszClassname, "npc_headcrab_poison" ) )
		return 40;
	if ( !Q_stricmp( pszClassname, "npc_rollermine" ) )
		return 100;
	if ( !Q_stricmp( pszClassname, "npc_cscanner" ) || !Q_stricmp( pszClassname, "npc_clawscanner" ) )
		return 75;

	return 50;
}

static bool IsHeavyClassname( const char *pszClassname )
{
	return !Q_stricmp( pszClassname, "npc_strider" ) || !Q_stricmp( pszClassname, "npc_hunter" ) || !Q_stricmp( pszClassname, "npc_combinegunship" );
}

// Applies "key value key value" pairs to an entity before it spawns.
static void ApplyKeyValueString( CBaseEntity *pEnt, const char *pszKeyValues )
{
	if ( !pszKeyValues || !pszKeyValues[0] )
		return;

	CUtlStringList tokens;
	V_SplitString( pszKeyValues, " ", tokens );

	for ( int i = 0; i + 1 < tokens.Count(); i += 2 )
	{
		pEnt->KeyValue( tokens[i], tokens[i + 1] );
	}
}

//=============================================================================
// CSurvivalDirector
//=============================================================================

CSurvivalDirector::CSurvivalDirector( CHLSurvivalRules *pRules )
{
	m_pRules = pRules;
	m_iWaveTheme = WAVE_THEME_NORMAL;
	m_flNextSpawnTime = 0.0f;
	m_flNextIdleCheckTime = 0.0f;
	m_flWaveStartTime = 0.0f;
	m_flLowEnemiesSince = 0.0f;
	m_iSquadCounter = 0;
	m_iSpawnFailures = 0;
	m_bMatchStarted = false;
	m_flWaitingStartTime = 0.0f;
	m_iBestWaveThisMap = 0;
}

CSurvivalGameState *CSurvivalDirector::State() const
{
	return SurvivalGameState();
}

int CSurvivalDirector::GetWave() const
{
	return State() ? State()->GetWave() : 0;
}

int CSurvivalDirector::GetPhase() const
{
	return State() ? State()->GetPhase() : SURVIVAL_PHASE_WAITING;
}

void CSurvivalDirector::LevelInit()
{
	m_SpawnQueue.RemoveAll();
	m_bMatchStarted = false;
	m_flWaitingStartTime = 0.0f;
	m_iSquadCounter = 0;
	LoadRecords();

	if ( State() )
	{
		State()->ResetMatch( sv_survival_start_money.GetInt() );
		State()->SetBestWave( m_iBestWaveThisMap );
		State()->SetPhase( SURVIVAL_PHASE_WAITING, 0.0f );
	}
}

void CSurvivalDirector::EnterPhase( int iPhase, float flDuration )
{
	if ( !State() )
		return;

	State()->SetPhase( iPhase, flDuration > 0.0f ? gpGlobals->curtime + flDuration : 0.0f );

	for ( int i = 1; i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		State()->SetReady( i, false );
	}

	if ( sv_survival_debug.GetBool() )
	{
		Msg( "[Survival] phase %d, wave %d, %.0fs\n", iPhase, GetWave(), flDuration );
	}
}

//-----------------------------------------------------------------------------
// Main loop, called from the rules' Think every frame.
//-----------------------------------------------------------------------------
void CSurvivalDirector::Think()
{
	CSurvivalGameState *pState = State();
	if ( !pState )
		return;

	// Everyone left mid-match: reset so the next player starts fresh.
	if ( pState->GetPhase() != SURVIVAL_PHASE_WAITING && m_pRules->CountConnectedPlayers() == 0 )
	{
		m_pRules->RestartMatch();
		return;
	}

	switch ( pState->GetPhase() )
	{
	case SURVIVAL_PHASE_WAITING:
		{
			if ( m_pRules->CountActivePlayers( false ) == 0 )
			{
				m_flWaitingStartTime = 0.0f;
				pState->SetPhaseEndTime( 0.0f );
				break;
			}

			if ( sv_survival_ready_to_start.GetBool() )
			{
				// Pre-match: wait until everyone has readied up (doubles as the first buy phase).
				if ( m_flWaitingStartTime == 0.0f )
				{
					m_flWaitingStartTime = gpGlobals->curtime;
					float flTimeout = sv_survival_ready_timeout.GetFloat();
					pState->SetPhaseEndTime( flTimeout > 0.0f ? gpGlobals->curtime + flTimeout : 0.0f );
				}

				bool bTimedOut = pState->GetPhaseEndTime() > 0.0f && pState->GetPhaseTimeLeft() <= 0.0f;
				if ( AllPlayersReady() || bTimedOut )
				{
					StartMatch();
				}
				break;
			}

			// First player is in: start the pre-match countdown (it doubles as the first buy phase).
			if ( m_flWaitingStartTime == 0.0f )
			{
				m_flWaitingStartTime = gpGlobals->curtime;
				pState->SetPhaseEndTime( gpGlobals->curtime + sv_survival_start_delay.GetFloat() );
			}

			if ( pState->GetPhaseTimeLeft() <= 0.0f || AllPlayersReady() )
			{
				StartMatch();
			}
		}
		break;

	case SURVIVAL_PHASE_BUY:
		if ( pState->GetPhaseTimeLeft() <= 0.0f || AllPlayersReady() )
		{
			StartWave();
		}
		break;

	case SURVIVAL_PHASE_WAVE:
		{
			UpdateSpawning();

			if ( gpGlobals->curtime >= m_flNextIdleCheckTime )
			{
				m_flNextIdleCheckTime = gpGlobals->curtime + 3.0f;
				UpdateIdleEnemies();
				CleanupStragglers();
			}

			int iLeft = CountEnemiesLeft();
			pState->SetEnemiesLeft( iLeft );

			if ( m_SpawnQueue.Count() == 0 && iLeft == 0 )
			{
				EndWave();
				break;
			}

			CheckGameOver();
		}
		break;

	case SURVIVAL_PHASE_GAMEOVER:
		UpdateVotes();
		break;
	}
}

void CSurvivalDirector::SnapshotMapEnemies()
{
	m_MapEnemies.RemoveAll();
	m_Tracked.RemoveAll();

	CAI_BaseNPC **ppAIs = g_AI_Manager.AccessAIs();
	for ( int i = 0; i < g_AI_Manager.NumAIs(); i++ )
	{
		CAI_BaseNPC *pNPC = ppAIs[i];
		if ( pNPC && pNPC->GetDefaultRelationshipDisposition( CLASS_PLAYER ) == D_HT )
		{
			m_MapEnemies.AddToTail( pNPC );
		}
	}

	if ( sv_survival_debug.GetBool() )
		Msg( "[Survival] %d map-placed hostiles ignored by the wave counter\n", m_MapEnemies.Count() );
}

bool CSurvivalDirector::IsWaveEnemy( CAI_BaseNPC *pNPC ) const
{
	if ( !Survival_IsHostileNPC( pNPC ) )
		return false;

	for ( int i = 0; i < m_MapEnemies.Count(); i++ )
	{
		if ( m_MapEnemies[i].Get() == pNPC )
			return false;
	}
	return true;
}

void CSurvivalDirector::StartMatch()
{
	m_bMatchStarted = true;
	SnapshotMapEnemies();
	SurvivalEntities_FireMatchStart();

	// The waiting countdown served as the first buy phase.
	StartWave();
}

void CSurvivalDirector::ForceEndBuyPhase()
{
	if ( GetPhase() == SURVIVAL_PHASE_BUY )
		StartWave();
	else if ( GetPhase() == SURVIVAL_PHASE_WAITING )
		StartMatch();
}

void CSurvivalDirector::ForceGameOver()
{
	if ( GetPhase() != SURVIVAL_PHASE_GAMEOVER )
		EnterGameOver();
}

void CSurvivalDirector::StartBuyPhase()
{
	m_SpawnQueue.RemoveAll();

	EnterPhase( SURVIVAL_PHASE_BUY, sv_survival_buy_time.GetFloat() );

	// Anyone who died or bled out comes back now; downed players get back up.
	m_pRules->ReviveAllDowned();
	m_pRules->RespawnDeadPlayers();

	int iNextWave = GetWave() + 1;
	SurvivalEntities_FireBuyPhaseStart( iNextWave );

	int iInterval = MAX( 1, sv_survival_special_wave_interval.GetInt() );
	if ( iNextWave % iInterval == 0 )
	{
		UTIL_ClientPrintAll( HUD_PRINTCENTER, "Buy phase - special wave incoming!" );
	}
	else
	{
		UTIL_ClientPrintAll( HUD_PRINTCENTER, "Buy phase - restock at the armories" );
	}
}

void CSurvivalDirector::StartWave()
{
	CSurvivalGameState *pState = State();
	if ( !pState )
		return;

	int iWave = pState->GetWave() + 1;
	pState->SetWave( iWave );

	int iInterval = MAX( 1, sv_survival_special_wave_interval.GetInt() );
	bool bSpecial = ( iWave % iInterval ) == 0;
	pState->SetSpecialWave( bSpecial );

	m_iWaveTheme = PickWaveTheme( iWave );
	BuildWaveQueue( iWave );

	EnterPhase( SURVIVAL_PHASE_WAVE, 0.0f );
	m_flWaveStartTime = gpGlobals->curtime;
	m_flNextSpawnTime = gpGlobals->curtime + 2.0f;
	m_flLowEnemiesSince = 0.0f;
	m_iSpawnFailures = 0;

	for ( int i = 1; i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		m_pRules->m_bUsedSelfRevive[i] = false;
	}

	pState->SetEnemiesLeft( CountEnemiesLeft() );

	SurvivalEntities_FireWaveStart( iWave, bSpecial );

	static const char *s_pszThemeNames[] = { "", "Suicide attack", "Air attack", "Boss wave", "Chemical attack" };
	if ( bSpecial && m_iWaveTheme > WAVE_THEME_NORMAL && m_iWaveTheme < ARRAYSIZE( s_pszThemeNames ) )
	{
		UTIL_ClientPrintAll( HUD_PRINTCENTER, UTIL_VarArgs( "Wave %d - %s", iWave, s_pszThemeNames[m_iWaveTheme] ) );
	}
	else
	{
		UTIL_ClientPrintAll( HUD_PRINTCENTER, UTIL_VarArgs( "Wave %d", iWave ) );
	}
}

void CSurvivalDirector::EndWave()
{
	CSurvivalGameState *pState = State();
	int iWave = GetWave();

	// End-of-wave bonus for everyone in the match (downed and dead players included:
	// it's a team game, and the bonus helps them rebuy).
	int iBonus = sv_survival_wave_bonus.GetInt() + sv_survival_wave_bonus_per_wave.GetInt() * iWave;
	for ( int i = 1; i <= gpGlobals->maxClients && i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		CBasePlayer *pPlayer = UTIL_PlayerByIndex( i );
		if ( !pPlayer || !pPlayer->IsConnected() || !m_pRules->m_bInMatch[i] )
			continue;

		pState->SetMoney( i, pState->GetMoney( i ) + iBonus );
		pState->AddMoneyEarned( i, iBonus );
	}

	if ( iWave > m_iBestWaveThisMap )
	{
		m_iBestWaveThisMap = iWave;
		pState->SetBestWave( iWave );
		SaveRecords();
	}

	SurvivalEntities_FireWaveEnd( iWave );
	UTIL_ClientPrintAll( HUD_PRINTTALK, UTIL_VarArgs( "Wave %d survived! Bonus: $%d\n", iWave, iBonus ) );

	StartBuyPhase();
}

void CSurvivalDirector::EnterGameOver()
{
	m_SpawnQueue.RemoveAll();

	EnterPhase( SURVIVAL_PHASE_GAMEOVER, sv_survival_gameover_time.GetFloat() );

	for ( int i = 1; i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		m_pRules->m_iVote[i] = 0;
	}
	State()->SetVotes( 0, 0 );

	// The last wave wasn't survived, so the record is the one before it.
	int iSurvived = MAX( 0, GetWave() - 1 );
	if ( iSurvived > m_iBestWaveThisMap )
	{
		m_iBestWaveThisMap = iSurvived;
		State()->SetBestWave( iSurvived );
		SaveRecords();
	}

	SurvivalEntities_FireGameOver( GetWave() );
	UTIL_ClientPrintAll( HUD_PRINTCENTER, UTIL_VarArgs( "Game over - survived %d waves", iSurvived ) );
	UTIL_ClientPrintAll( HUD_PRINTTALK, "Vote: type survival_vote restart or survival_vote nextmap in the console\n" );
}

void CSurvivalDirector::CheckGameOver()
{
	if ( m_pRules->CountConnectedPlayers() == 0 )
		return;

	// The match ends when nobody is left standing.
	if ( m_pRules->CountActivePlayers( false ) == 0 )
	{
		EnterGameOver();
	}
}

void CSurvivalDirector::UpdateVotes()
{
	int iRestart = 0, iNextMap = 0, iVoters = 0;
	for ( int i = 1; i <= gpGlobals->maxClients && i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		CBasePlayer *pPlayer = UTIL_PlayerByIndex( i );
		if ( !pPlayer || !pPlayer->IsConnected() )
			continue;

		iVoters++;
		if ( m_pRules->m_iVote[i] == 1 )
			iRestart++;
		else if ( m_pRules->m_iVote[i] == 2 )
			iNextMap++;
	}

	State()->SetVotes( iRestart, iNextMap );

	bool bMajority = ( iVoters > 0 ) && ( iRestart * 2 > iVoters || iNextMap * 2 > iVoters );
	if ( !bMajority && State()->GetPhaseTimeLeft() > 0.0f )
		return;

	// Ties and no votes restart on the same map.
	if ( iNextMap > iRestart )
	{
		m_pRules->ChangeToNextMap();
	}
	else
	{
		m_pRules->RestartMatch();
	}
}

bool CSurvivalDirector::AllPlayersReady()
{
	int iPlayers = 0;
	for ( int i = 1; i <= gpGlobals->maxClients && i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		CBasePlayer *pPlayer = UTIL_PlayerByIndex( i );
		if ( !pPlayer || !pPlayer->IsConnected() || pPlayer->IsFakeClient() )
			continue;

		iPlayers++;
		if ( !State()->IsReady( i ) )
			return false;
	}

	return iPlayers > 0;
}

void CSurvivalDirector::OnPlayerReadyChanged()
{
	// Think picks this up next frame.
}

//-----------------------------------------------------------------------------
// Budget and composition
//-----------------------------------------------------------------------------
int CSurvivalDirector::GetWaveBudget( int iWave ) const
{
	int iPlayers = MAX( 1, m_pRules->CountConnectedPlayers() );
	float flBudget = sv_survival_budget_base.GetFloat() + sv_survival_budget_per_wave.GetFloat() * iWave;
	flBudget *= 1.0f + sv_survival_budget_per_player.GetFloat() * ( iPlayers - 1 );

	int iInterval = MAX( 1, sv_survival_special_wave_interval.GetInt() );
	if ( iWave % iInterval == 0 )
		flBudget *= sv_survival_special_wave_budget.GetFloat();

	return MAX( 1, (int)flBudget );
}

int CSurvivalDirector::PickWaveTheme( int iWave ) const
{
	int iInterval = MAX( 1, sv_survival_special_wave_interval.GetInt() );
	if ( iWave % iInterval != 0 )
		return WAVE_THEME_NORMAL;

	// 5: suicide, 10: air, 15: boss, 20: chemical, then repeat.
	static const int s_Themes[] = { WAVE_THEME_SUICIDE, WAVE_THEME_AIR, WAVE_THEME_BOSS, WAVE_THEME_CHEMICAL };
	int iSpecialIndex = ( iWave / iInterval ) - 1;
	return s_Themes[iSpecialIndex % ARRAYSIZE( s_Themes )];
}

const SurvivalRosterEntry_t *CSurvivalDirector::PickRosterEntry( int iWave, int iBudgetLeft, int iTheme )
{
	int iTotalWeight = 0;
	int weights[ARRAYSIZE( s_Roster )];

	int iHeavyQueued = 0;
	for ( int i = 0; i < m_SpawnQueue.Count(); i++ )
	{
		if ( m_SpawnQueue[i]->iFlags & ROSTER_HEAVY )
			iHeavyQueued++;
	}
	int iHeavyCap = 1 + iWave / MAX( 1, sv_survival_heavy_per_waves.GetInt() );

	for ( int i = 0; i < ARRAYSIZE( s_Roster ); i++ )
	{
		const SurvivalRosterEntry_t &entry = s_Roster[i];
		weights[i] = 0;

		if ( entry.iFirstWave > iWave || entry.iCost > iBudgetLeft )
			continue;
		if ( entry.iFlags & ROSTER_BOSS )
			continue; // bosses are only added explicitly
		if ( ( entry.iFlags & ROSTER_HEAVY ) && iHeavyQueued >= iHeavyCap )
			continue;

		int iWeight = entry.iWeight;

		// Newest unlocks show up more, so each tier gets introduced properly.
		if ( entry.iFirstWave >= iWave - 2 )
			iWeight *= 2;

		// Special waves lean hard on their theme.
		if ( iTheme != WAVE_THEME_NORMAL && ( entry.iThemeMask & ( 1 << iTheme ) ) )
			iWeight *= 4;

		weights[i] = iWeight;
		iTotalWeight += iWeight;
	}

	if ( iTotalWeight <= 0 )
		return NULL;

	int iPick = random->RandomInt( 0, iTotalWeight - 1 );
	for ( int i = 0; i < ARRAYSIZE( s_Roster ); i++ )
	{
		iPick -= weights[i];
		if ( iPick < 0 )
			return &s_Roster[i];
	}

	return NULL;
}

void CSurvivalDirector::BuildWaveQueue( int iWave )
{
	m_SpawnQueue.RemoveAll();

	int iBudget = GetWaveBudget( iWave );

	// Themed waves open with their centerpiece.
	if ( m_iWaveTheme == WAVE_THEME_BOSS )
	{
		const SurvivalRosterEntry_t *pStrider = FindRosterEntry( "strider" );
		int iStriders = 1 + MAX( 0, ( iWave - 15 ) / 15 );
		for ( int i = 0; i < iStriders && pStrider; i++ )
		{
			m_SpawnQueue.AddToTail( pStrider );
			iBudget -= pStrider->iCost;
		}
	}
	else if ( m_iWaveTheme == WAVE_THEME_AIR && iWave >= 10 )
	{
		const SurvivalRosterEntry_t *pGunship = FindRosterEntry( "gunship" );
		if ( pGunship )
		{
			m_SpawnQueue.AddToTail( pGunship );
			iBudget -= pGunship->iCost;
		}
	}

	int iSafety = 256;
	while ( iBudget > 0 && iSafety-- > 0 )
	{
		const SurvivalRosterEntry_t *pEntry = PickRosterEntry( iWave, iBudget, m_iWaveTheme );
		if ( !pEntry )
			break;

		m_SpawnQueue.AddToTail( pEntry );
		iBudget -= pEntry->iCost;
	}

	// Never an empty wave.
	if ( m_SpawnQueue.Count() == 0 )
	{
		m_SpawnQueue.AddToTail( FindRosterEntry( "zombie" ) );
	}

	// Shuffle the order (keeping themed centerpieces near the front is not important;
	// they are heavy and will spawn when the cap allows).
	for ( int i = m_SpawnQueue.Count() - 1; i > 0; i-- )
	{
		int j = random->RandomInt( 0, i );
		V_swap( m_SpawnQueue[i], m_SpawnQueue[j] );
	}

	if ( sv_survival_debug.GetBool() )
	{
		Msg( "[Survival] wave %d theme %d budget %d queue:", iWave, m_iWaveTheme, GetWaveBudget( iWave ) );
		for ( int i = 0; i < m_SpawnQueue.Count(); i++ )
			Msg( " %s", m_SpawnQueue[i]->pszName );
		Msg( "\n" );
	}
}

//-----------------------------------------------------------------------------
// Spawning
//-----------------------------------------------------------------------------
void CSurvivalDirector::UpdateSpawning()
{
	if ( m_SpawnQueue.Count() == 0 || gpGlobals->curtime < m_flNextSpawnTime )
		return;

	int iHeavyAlive = 0;
	int iAlive = CountAliveEnemies( &iHeavyAlive );

	const SurvivalRosterEntry_t *pEntry = m_SpawnQueue[0];

	if ( iAlive + pEntry->iGroupSize > sv_survival_max_alive.GetInt() )
		return;

	int iHeavyCap = 1 + GetWave() / MAX( 1, sv_survival_heavy_per_waves.GetInt() );
	if ( ( pEntry->iFlags & ROSTER_HEAVY ) && iHeavyAlive >= iHeavyCap )
	{
		// Let something else go first.
		if ( m_SpawnQueue.Count() > 1 )
		{
			m_SpawnQueue.Remove( 0 );
			m_SpawnQueue.AddToTail( pEntry );
		}
		m_flNextSpawnTime = gpGlobals->curtime + 1.0f;
		return;
	}

	if ( SpawnQueuedEntry( pEntry ) )
	{
		m_SpawnQueue.Remove( 0 );
		m_iSpawnFailures = 0;
	}
	else
	{
		// Try again later; rotate so one bad entry doesn't block the wave.
		m_iSpawnFailures++;
		m_SpawnQueue.Remove( 0 );
		if ( m_iSpawnFailures < 50 )
		{
			m_SpawnQueue.AddToTail( pEntry );
		}
		else
		{
			Warning( "[Survival] Couldn't find anywhere to spawn %s; dropping it. Add info_survival_spawn points or a node graph.\n", pEntry->pszName );
			m_iSpawnFailures = 0;
		}
	}

	float flInterval = sv_survival_spawn_interval.GetFloat() - 0.05f * GetWave();
	m_flNextSpawnTime = gpGlobals->curtime + MAX( sv_survival_spawn_interval_min.GetFloat(), flInterval );
}

bool CSurvivalDirector::SpawnQueuedEntry( const SurvivalRosterEntry_t *pEntry )
{
	Vector vecPos;
	QAngle angles;
	CSurvivalSpawnPoint *pPoint = NULL;

	if ( !FindSpawnPosition( pEntry->iFlags, &vecPos, &angles, &pPoint ) )
	{
		if ( sv_survival_debug.GetBool() )
			Msg( "[Survival] no spawn position for %s yet (try %d)\n", pEntry->pszName, m_iSpawnFailures + 1 );
		return false;
	}

	if ( ( pEntry->iFlags & ROSTER_CANISTER ) && sv_survival_canisters.GetBool() )
	{
		if ( sv_survival_debug.GetBool() )
			Msg( "[Survival] spawning %s canister at %.0f %.0f %.0f\n", pEntry->pszName, vecPos.x, vecPos.y, vecPos.z );

		if ( SpawnCanister( pEntry, vecPos ) )
		{
			if ( pPoint )
				pPoint->m_flLastUsedTime = gpGlobals->curtime;
			return true;
		}
		// No sky here: drop the headcrabs in directly instead.
	}

	char szSquad[64];
	Q_snprintf( szSquad, sizeof( szSquad ), "survival_squad_%d", ++m_iSquadCounter );

	int iSpawned = 0;
	for ( int i = 0; i < pEntry->iGroupSize; i++ )
	{
		// Spread the group out around the spawn position.
		Vector vecOffset( 0, 0, 0 );
		if ( i > 0 )
		{
			float flYaw = random->RandomFloat( 0, 360 );
			float flDist = 48.0f + 24.0f * i;
			vecOffset.x = cos( DEG2RAD( flYaw ) ) * flDist;
			vecOffset.y = sin( DEG2RAD( flYaw ) ) * flDist;
		}

		if ( SpawnNPC( pEntry, vecPos + vecOffset, angles, szSquad, pPoint ) )
			iSpawned++;
	}

	if ( iSpawned > 0 && pPoint )
	{
		pPoint->m_flLastUsedTime = gpGlobals->curtime;
		pPoint->m_OnSpawnNPC.FireOutput( pPoint, pPoint );
	}

	return iSpawned > 0;
}

CAI_BaseNPC *CSurvivalDirector::SpawnNPC( const SurvivalRosterEntry_t *pEntry, const Vector &vecPos, const QAngle &angles, const char *pszSquad, CSurvivalSpawnPoint *pPoint )
{
	if ( sv_survival_debug.GetBool() )
		Msg( "[Survival] spawning %s (%s) at %.0f %.0f %.0f\n", pEntry->pszName, pEntry->pszClassname, vecPos.x, vecPos.y, vecPos.z );

	CBaseEntity *pEnt = CreateEntityByName( pEntry->pszClassname );
	CAI_BaseNPC *pNPC = pEnt ? pEnt->MyNPCPointer() : NULL;
	if ( !pNPC )
	{
		if ( pEnt )
			UTIL_Remove( pEnt );
		Warning( "[Survival] Couldn't create %s\n", pEntry->pszClassname );
		return NULL;
	}

	// Canister entries carry canister keyvalues; don't pass those to the NPC.
	if ( !( pEntry->iFlags & ROSTER_CANISTER ) )
	{
		ApplyKeyValueString( pNPC, pEntry->pszKeyValues );
	}

	// Squads give Combine their slot/flank/grenade tactics.
	if ( pszSquad && ( pEntry->iGroupSize > 1 ) )
	{
		pNPC->KeyValue( "squadname", pszSquad );
	}

	// Gunships follow a path_track if the spawn point names one.
	if ( pPoint && pPoint->GetTrackName()[0] && !Q_stricmp( pEntry->pszClassname, "npc_combinegunship" ) )
	{
		pNPC->KeyValue( "target", pPoint->GetTrackName() );
	}

	pNPC->AddSpawnFlags( SF_NPC_FADE_CORPSE | SF_NPC_ALWAYSTHINK );
	pNPC->SetAbsOrigin( vecPos + Vector( 0, 0, 8 ) );
	pNPC->SetAbsAngles( angles );

	DispatchSpawn( pNPC );
	pNPC->Activate();

	// Make sure it isn't stuck in something.
	if ( !( pEntry->iFlags & ROSTER_AIR ) || ( pEntry->iFlags & ROSTER_GROUND ) )
	{
		trace_t tr;
		UTIL_TraceHull( pNPC->GetAbsOrigin(), pNPC->GetAbsOrigin(), pNPC->GetHullMins(), pNPC->GetHullMaxs(), MASK_NPCSOLID, pNPC, COLLISION_GROUP_NONE, &tr );
		if ( tr.startsolid )
		{
			Vector vecFree;
			if ( CAI_BaseNPC::FindSpotForNPCInRadius( &vecFree, vecPos, pNPC, 64.0f ) ||
				 CAI_BaseNPC::FindSpotForNPCInRadius( &vecFree, vecPos, pNPC, 128.0f ) )
			{
				pNPC->SetAbsOrigin( vecFree );
			}
			else
			{
				UTIL_Remove( pNPC );
				return NULL;
			}
		}

		if ( pNPC->GetMoveType() == MOVETYPE_STEP )
		{
			UTIL_DropToFloor( pNPC, MASK_NPCSOLID );
		}
	}

	Survival_ApplyWaveScaling( pNPC, GetWave() );
	Survival_AlertToPlayers( pNPC );

	return pNPC;
}

bool CSurvivalDirector::HasSkyAbove( const Vector &vecPos, QAngle *pFlightAngles )
{
	// The canister flies in along its forward vector and lands at its origin,
	// so the line back along -forward has to reach the sky.
	for ( int iTry = 0; iTry < 6; iTry++ )
	{
		QAngle angFlight( random->RandomFloat( 55.0f, 75.0f ), random->RandomFloat( 0.0f, 360.0f ), 0.0f );
		Vector vecForward;
		AngleVectors( angFlight, &vecForward );

		trace_t tr;
		UTIL_TraceLine( vecPos + Vector( 0, 0, 16 ), vecPos + Vector( 0, 0, 16 ) - vecForward * MAX_TRACE_LENGTH, MASK_SOLID_BRUSHONLY, NULL, COLLISION_GROUP_NONE, &tr );
		if ( tr.surface.flags & SURF_SKY )
		{
			*pFlightAngles = angFlight;
			return true;
		}
	}

	return false;
}

bool CSurvivalDirector::SpawnCanister( const SurvivalRosterEntry_t *pEntry, const Vector &vecPos )
{
	QAngle angFlight;
	if ( !HasSkyAbove( vecPos, &angFlight ) )
		return false;

	CBaseEntity *pCanister = CreateEntityByName( "env_headcrabcanister" );
	if ( !pCanister )
		return false;

	ApplyKeyValueString( pCanister, pEntry->pszKeyValues );
	pCanister->KeyValue( "FlightSpeed", "3000" );
	pCanister->KeyValue( "FlightTime", "3" );
	pCanister->KeyValue( "Damage", "50" );
	pCanister->KeyValue( "DamageRadius", "250" );
	pCanister->KeyValue( "SmokeLifetime", "10" );
	pCanister->SetAbsOrigin( vecPos );
	pCanister->SetAbsAngles( angFlight );

	DispatchSpawn( pCanister );
	pCanister->Activate();

	variant_t emptyVariant;
	pCanister->AcceptInput( "FireCanister", NULL, NULL, emptyVariant, 0 );

	// The canister removes itself a while after opening.
	return true;
}

bool CSurvivalDirector::IsGoodSpawnPosition( const Vector &vecPos, float flMinPlayerDist )
{
	CBasePlayer *pNearest = UTIL_GetNearestPlayer( vecPos );
	if ( pNearest && ( pNearest->GetAbsOrigin() - vecPos ).LengthSqr() < flMinPlayerDist * flMinPlayerDist )
		return false;

	Vector vecTest = vecPos + Vector( 0, 0, 40 );

	// Nobody has line of sight to it from close range, and nobody is looking at it from further away.
	if ( UTIL_IsPositionVisibleToAnyPlayer( vecTest, false, 1200.0f ) )
		return false;
	if ( UTIL_IsPositionVisibleToAnyPlayer( vecTest, true, 0.0f ) )
		return false;

	return true;
}

static int RosterFlagsToSpawnFlags( int iRosterFlags )
{
	if ( iRosterFlags & ROSTER_CANISTER )
		return SURVIVAL_SPAWN_CANISTER;
	if ( iRosterFlags & ROSTER_LARGE )
		return SURVIVAL_SPAWN_LARGE;
	if ( ( iRosterFlags & ROSTER_AIR ) && !( iRosterFlags & ROSTER_GROUND ) )
		return SURVIVAL_SPAWN_AIR;
	return SURVIVAL_SPAWN_GROUND;
}

bool CSurvivalDirector::FindSpawnPosition( int iRosterFlags, Vector *pvecPos, QAngle *pAngles, CSurvivalSpawnPoint **ppPoint )
{
	*ppPoint = NULL;
	*pAngles = vec3_angle;

	int iNeeded = RosterFlagsToSpawnFlags( iRosterFlags );
	float flMinDist = sv_survival_spawn_min_dist.GetFloat();
	float flMaxDist = sv_survival_spawn_max_dist.GetFloat();

	// Score every usable spawn point; prefer ones near the fight that haven't been used recently.
	struct Candidate_t { CSurvivalSpawnPoint *pPoint; float flScore; };
	CUtlVector<Candidate_t> candidates;

	CBaseEntity *pEnt = NULL;
	while ( ( pEnt = gEntList.FindEntityByClassname( pEnt, "info_survival_spawn" ) ) != NULL )
	{
		CSurvivalSpawnPoint *pPoint = static_cast<CSurvivalSpawnPoint *>( pEnt );
		if ( !pPoint->IsEnabled() || pPoint->GetMinWave() > GetWave() )
			continue;

		bool bAllowed = pPoint->AllowsType( iNeeded );
		// Fliers that can also walk (manhacks) can use air points too.
		if ( !bAllowed && ( iRosterFlags & ROSTER_AIR ) && ( iRosterFlags & ROSTER_GROUND ) )
			bAllowed = pPoint->AllowsType( SURVIVAL_SPAWN_AIR );
		if ( !bAllowed )
			continue;

		if ( !IsGoodSpawnPosition( pPoint->GetAbsOrigin(), flMinDist ) )
			continue;

		CBasePlayer *pNearest = UTIL_GetNearestPlayer( pPoint->GetAbsOrigin() );
		float flDist = pNearest ? ( pNearest->GetAbsOrigin() - pPoint->GetAbsOrigin() ).Length() : flMaxDist;

		float flScore = 0.0f;
		flScore -= MAX( 0.0f, flDist - flMaxDist ) * 2.0f;				// too far from everyone
		flScore -= flDist * 0.25f;										// closer is better
		flScore += MIN( 20.0f, gpGlobals->curtime - pPoint->m_flLastUsedTime ) * 40.0f; // spread usage
		flScore += random->RandomFloat( 0.0f, 200.0f );

		Candidate_t c = { pPoint, flScore };
		candidates.AddToTail( c );
	}

	if ( candidates.Count() > 0 )
	{
		int iBest = 0;
		for ( int i = 1; i < candidates.Count(); i++ )
		{
			if ( candidates[i].flScore > candidates[iBest].flScore )
				iBest = i;
		}

		CSurvivalSpawnPoint *pPoint = candidates[iBest].pPoint;
		Vector vecPos = pPoint->GetAbsOrigin();

		// Random spot within the point's radius.
		if ( pPoint->GetRadius() > 0.0f && !( iRosterFlags & ROSTER_LARGE ) )
		{
			float flYaw = random->RandomFloat( 0, 360 );
			float flDist = random->RandomFloat( 0, pPoint->GetRadius() );
			Vector vecTry = vecPos + Vector( cos( DEG2RAD( flYaw ) ) * flDist, sin( DEG2RAD( flYaw ) ) * flDist, 0 );

			trace_t tr;
			UTIL_TraceLine( vecPos + Vector( 0, 0, 16 ), vecTry + Vector( 0, 0, 16 ), MASK_NPCSOLID_BRUSHONLY, NULL, COLLISION_GROUP_NONE, &tr );
			if ( tr.fraction >= 1.0f )
				vecPos = vecTry;
		}

		*pvecPos = vecPos;
		*pAngles = pPoint->GetAbsAngles();
		*ppPoint = pPoint;
		return true;
	}

	// No placed spawn points work: fall back to the node graph.
	return FindNodeSpawnPosition( iRosterFlags, pvecPos );
}

bool CSurvivalDirector::FindNodeSpawnPosition( int iRosterFlags, Vector *pvecPos )
{
	if ( !g_pBigAINet || g_pBigAINet->NumNodes() == 0 )
		return false;

	NodeType_e wantedType = ( ( iRosterFlags & ROSTER_AIR ) && !( iRosterFlags & ROSTER_GROUND ) ) ? NODE_AIR : NODE_GROUND;
	float flMinDist = sv_survival_spawn_min_dist.GetFloat();
	float flMaxDistSqr = Square( sv_survival_spawn_max_dist.GetFloat() );

	int iNumNodes = g_pBigAINet->NumNodes();
	for ( int iTry = 0; iTry < 48; iTry++ )
	{
		CAI_Node *pNode = g_pBigAINet->GetNode( random->RandomInt( 0, iNumNodes - 1 ), false );
		if ( !pNode || pNode->GetType() != wantedType )
			continue;

		Vector vecPos = pNode->GetOrigin();

		CBasePlayer *pNearest = UTIL_GetNearestPlayer( vecPos );
		if ( pNearest && ( pNearest->GetAbsOrigin() - vecPos ).LengthSqr() > flMaxDistSqr )
			continue;

		if ( !IsGoodSpawnPosition( vecPos, flMinDist ) )
			continue;

		if ( iRosterFlags & ROSTER_CANISTER )
		{
			QAngle angUnused;
			if ( !HasSkyAbove( vecPos, &angUnused ) )
				continue;
		}

		*pvecPos = vecPos;
		return true;
	}

	return false;
}

//-----------------------------------------------------------------------------
// Counting and cleanup
//-----------------------------------------------------------------------------
int CSurvivalDirector::CountAliveEnemies( int *pHeavyCount )
{
	int iCount = 0;
	int iHeavy = 0;

	CAI_BaseNPC **ppAIs = g_AI_Manager.AccessAIs();
	for ( int i = 0; i < g_AI_Manager.NumAIs(); i++ )
	{
		CAI_BaseNPC *pNPC = ppAIs[i];
		if ( !IsWaveEnemy( pNPC ) )
			continue;

		// Things that only exist as part of another enemy (bullseyes, etc.) are CLASS_NONE and filtered above.
		iCount++;
		if ( IsHeavyClassname( pNPC->GetClassname() ) )
			iHeavy++;
	}

	if ( pHeavyCount )
		*pHeavyCount = iHeavy;

	return iCount;
}

int CSurvivalDirector::CountEnemiesLeft()
{
	int iQueued = 0;
	for ( int i = 0; i < m_SpawnQueue.Count(); i++ )
	{
		iQueued += m_SpawnQueue[i]->iGroupSize;
	}

	return iQueued + CountAliveEnemies();
}

void CSurvivalDirector::OnEnemyKilled( CAI_BaseNPC *pNPC )
{
	if ( State() && GetPhase() == SURVIVAL_PHASE_WAVE )
	{
		// The NPC is still in the AI list this frame; subtract it.
		State()->SetEnemiesLeft( MAX( 0, CountEnemiesLeft() - 1 ) );
	}
}

void CSurvivalDirector::UpdateIdleEnemies()
{
	CAI_BaseNPC **ppAIs = g_AI_Manager.AccessAIs();
	for ( int i = 0; i < g_AI_Manager.NumAIs(); i++ )
	{
		CAI_BaseNPC *pNPC = ppAIs[i];
		if ( IsWaveEnemy( pNPC ) && !pNPC->GetEnemy() )
		{
			Survival_AlertToPlayers( pNPC );
		}
	}
}

void CSurvivalDirector::CleanupStragglers()
{
	// 1. Lost enemies: any wave enemy no player has been near or seen for a while
	//    (stuck in geometry, fell out of the map, spawned somewhere unreachable).
	float flLostTime = sv_survival_lost_time.GetFloat();
	float flLostDistSqr = Square( sv_survival_lost_dist.GetFloat() );

	for ( int i = m_Tracked.Count() - 1; i >= 0; i-- )
	{
		if ( !m_Tracked[i].hNPC.Get() )
			m_Tracked.Remove( i );
	}

	CAI_BaseNPC **ppAIs = g_AI_Manager.AccessAIs();
	for ( int i = 0; i < g_AI_Manager.NumAIs(); i++ )
	{
		CAI_BaseNPC *pNPC = ppAIs[i];
		if ( !IsWaveEnemy( pNPC ) )
			continue;

		int iTracked = -1;
		for ( int t = 0; t < m_Tracked.Count(); t++ )
		{
			if ( m_Tracked[t].hNPC.Get() == pNPC )
			{
				iTracked = t;
				break;
			}
		}
		if ( iTracked < 0 )
		{
			TrackedEnemy_t entry;
			entry.hNPC = pNPC;
			entry.flLastSeen = gpGlobals->curtime;
			iTracked = m_Tracked.AddToTail( entry );
		}

		CBasePlayer *pNearest = UTIL_GetNearestPlayer( pNPC->GetAbsOrigin() );
		bool bFound = ( pNearest && ( pNearest->GetAbsOrigin() - pNPC->GetAbsOrigin() ).LengthSqr() < flLostDistSqr ) ||
			UTIL_IsPositionVisibleToAnyPlayer( pNPC->WorldSpaceCenter(), false, 0.0f );
		if ( bFound )
		{
			m_Tracked[iTracked].flLastSeen = gpGlobals->curtime;
			continue;
		}

		if ( flLostTime > 0.0f && gpGlobals->curtime - m_Tracked[iTracked].flLastSeen > flLostTime )
		{
			if ( sv_survival_debug.GetBool() )
				Msg( "[Survival] removing lost %s at %.0f %.0f %.0f (no player near it for %.0fs)\n", pNPC->GetClassname(),
					pNPC->GetAbsOrigin().x, pNPC->GetAbsOrigin().y, pNPC->GetAbsOrigin().z, flLostTime );
			UTIL_Remove( pNPC );
			m_Tracked.Remove( iTracked );
		}
	}

	// 2. Stragglers: the last few enemies, out of sight for a long time, so the wave can end.
	if ( m_SpawnQueue.Count() > 0 )
	{
		m_flLowEnemiesSince = 0.0f;
		return;
	}

	int iAlive = CountAliveEnemies();
	if ( iAlive == 0 || iAlive > 3 )
	{
		m_flLowEnemiesSince = 0.0f;
		return;
	}

	if ( m_flLowEnemiesSince == 0.0f )
	{
		m_flLowEnemiesSince = gpGlobals->curtime;
		return;
	}

	if ( gpGlobals->curtime - m_flLowEnemiesSince < sv_survival_straggler_time.GetFloat() )
		return;

	for ( int i = 0; i < g_AI_Manager.NumAIs(); i++ )
	{
		CAI_BaseNPC *pNPC = ppAIs[i];
		if ( !IsWaveEnemy( pNPC ) )
			continue;

		if ( UTIL_IsPositionVisibleToAnyPlayer( pNPC->WorldSpaceCenter(), false, 0.0f ) )
			continue;

		if ( sv_survival_debug.GetBool() )
			Msg( "[Survival] removing straggler %s at %.0f %.0f %.0f\n", pNPC->GetClassname(), pNPC->GetAbsOrigin().x, pNPC->GetAbsOrigin().y, pNPC->GetAbsOrigin().z );

		UTIL_Remove( pNPC );
	}

	m_flLowEnemiesSince = gpGlobals->curtime;
}

//-----------------------------------------------------------------------------
// Per-map best score
//-----------------------------------------------------------------------------
void CSurvivalDirector::LoadRecords()
{
	m_iBestWaveThisMap = 0;

	KeyValues *pRecords = new KeyValues( "SurvivalRecords" );
	if ( pRecords->LoadFromFile( filesystem, SURVIVAL_RECORDS_FILE, "MOD" ) )
	{
		m_iBestWaveThisMap = pRecords->GetInt( STRING( gpGlobals->mapname ), 0 );
	}
	pRecords->deleteThis();
}

void CSurvivalDirector::SaveRecords()
{
	KeyValues *pRecords = new KeyValues( "SurvivalRecords" );
	pRecords->LoadFromFile( filesystem, SURVIVAL_RECORDS_FILE, "MOD" );
	pRecords->SetInt( STRING( gpGlobals->mapname ), m_iBestWaveThisMap );
	pRecords->SaveToFile( filesystem, SURVIVAL_RECORDS_FILE, "MOD" );
	pRecords->deleteThis();
}

//-----------------------------------------------------------------------------
// Debug
//-----------------------------------------------------------------------------
void CSurvivalDirector::DebugPrintState()
{
	int iHeavy = 0;
	int iAlive = CountAliveEnemies( &iHeavy );
	Msg( "Survival: phase %d wave %d theme %d | queued groups %d | alive %d (heavy %d) | budget next %d\n",
		GetPhase(), GetWave(), m_iWaveTheme, m_SpawnQueue.Count(), iAlive, iHeavy, GetWaveBudget( GetWave() + 1 ) );
}

void CSurvivalDirector::DebugSkipToWave( int iWave )
{
	DebugKillAllEnemies();
	m_SpawnQueue.RemoveAll();
	if ( State() )
	{
		State()->SetWave( MAX( 0, iWave - 1 ) );
	}
	StartWave();
}

void CSurvivalDirector::DebugKillAllEnemies()
{
	CAI_BaseNPC **ppAIs = g_AI_Manager.AccessAIs();
	for ( int i = 0; i < g_AI_Manager.NumAIs(); i++ )
	{
		if ( Survival_IsHostileNPC( ppAIs[i] ) )
		{
			UTIL_Remove( ppAIs[i] );
		}
	}
}

//-----------------------------------------------------------------------------
// Console commands (cheats)
//-----------------------------------------------------------------------------
CON_COMMAND_F( survival_status, "Print the survival director's state.", FCVAR_NONE )
{
	if ( HLSurvivalRules() && HLSurvivalRules()->GetDirector() )
		HLSurvivalRules()->GetDirector()->DebugPrintState();
}

CON_COMMAND_F( survival_skip_buy, "End the buy phase now.", FCVAR_CHEAT )
{
	if ( HLSurvivalRules() && HLSurvivalRules()->GetDirector() )
		HLSurvivalRules()->GetDirector()->ForceEndBuyPhase();
}

CON_COMMAND_F( survival_wave, "Jump to a wave: survival_wave <n>", FCVAR_CHEAT )
{
	if ( args.ArgC() < 2 || !HLSurvivalRules() || !HLSurvivalRules()->GetDirector() )
		return;

	HLSurvivalRules()->GetDirector()->DebugSkipToWave( atoi( args[1] ) );
}

CON_COMMAND_F( survival_killall, "Remove every enemy.", FCVAR_CHEAT )
{
	if ( HLSurvivalRules() && HLSurvivalRules()->GetDirector() )
		HLSurvivalRules()->GetDirector()->DebugKillAllEnemies();
}

CON_COMMAND_F( survival_gameover, "End the match now.", FCVAR_CHEAT )
{
	if ( HLSurvivalRules() && HLSurvivalRules()->GetDirector() )
		HLSurvivalRules()->GetDirector()->ForceGameOver();
}
