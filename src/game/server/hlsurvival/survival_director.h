//========= HL Survival ======================================================//
//
// Purpose: Wave director. Runs the match: picks each wave's enemies from a
//          budget that grows with the wave number and the player count,
//          spawns them out of sight with pacing and a live-NPC cap, and runs
//          the buy phase between waves.
//
//=============================================================================//

#ifndef SURVIVAL_DIRECTOR_H
#define SURVIVAL_DIRECTOR_H
#ifdef _WIN32
#pragma once
#endif

#include "utlvector.h"
#include "survival_shareddefs.h"

class CHLSurvivalRules;
class CSurvivalGameState;
class CSurvivalSpawnPoint;
class CAI_BaseNPC;

//-----------------------------------------------------------------------------
// One kind of enemy the director can spawn.
//-----------------------------------------------------------------------------
enum SurvivalRosterFlags_t
{
	ROSTER_GROUND		= ( 1 << 0 ),
	ROSTER_AIR			= ( 1 << 1 ),
	ROSTER_LARGE		= ( 1 << 2 ),
	ROSTER_CANISTER		= ( 1 << 3 ),	// delivered by headcrab canister
	ROSTER_HEAVY		= ( 1 << 4 ),	// counts against the heavy-unit cap
	ROSTER_BOSS			= ( 1 << 5 ),	// only in boss waves
};

enum SurvivalWaveTheme_t
{
	WAVE_THEME_NORMAL = 0,
	WAVE_THEME_SUICIDE,		// zombines and fast zombies
	WAVE_THEME_AIR,			// gunship + manhacks + infantry
	WAVE_THEME_BOSS,		// strider + combine
	WAVE_THEME_CHEMICAL,	// poison zombies and poison canisters
};

struct SurvivalRosterEntry_t
{
	const char	*pszName;			// roster id (for debugging / cvars)
	const char	*pszClassname;
	int			iCost;				// budget points per unit
	int			iFirstWave;			// first wave it can appear in (starting value; tune in playtests)
	int			iWeight;			// relative pick weight once unlocked
	int			iFlags;				// SurvivalRosterFlags_t
	int			iGroupSize;			// spawned together (same squad)
	int			iReward;			// money per kill
	const char	*pszKeyValues;		// "key value key value ..." applied before spawn
	int			iThemeMask;			// (1 << theme) for themed waves it is favored in
};

// Money for killing an NPC the director did not spawn itself (headcrabs off zombies, metrocop manhacks).
int Survival_GetRewardForClassname( const char *pszClassname );

//-----------------------------------------------------------------------------
// The director
//-----------------------------------------------------------------------------
class CSurvivalDirector
{
public:
	CSurvivalDirector( CHLSurvivalRules *pRules );

	void	LevelInit();
	void	Think();

	// Match control
	void	StartMatch();
	void	ForceEndBuyPhase();
	void	ForceGameOver();

	int		GetWave() const;
	int		GetPhase() const;
	int		GetWaveTheme() const		{ return m_iWaveTheme; }

	// Player readiness during buy time
	void	OnPlayerReadyChanged();

	// Called when an enemy dies (from the rules' NPC hook).
	void	OnEnemyKilled( CAI_BaseNPC *pNPC );

	// Total of everything still to kill this wave: queued + alive.
	int		CountEnemiesLeft();

	// Debug
	void	DebugPrintState();
	void	DebugSkipToWave( int iWave );
	void	DebugKillAllEnemies();

private:
	void	EnterPhase( int iPhase, float flDuration );
	void	StartBuyPhase();
	void	StartWave();
	void	EndWave();
	void	EnterGameOver();

	void	BuildWaveQueue( int iWave );
	int		GetWaveBudget( int iWave ) const;
	int		PickWaveTheme( int iWave ) const;
	const SurvivalRosterEntry_t *PickRosterEntry( int iWave, int iBudgetLeft, int iTheme );

	void	UpdateSpawning();
	bool	SpawnQueuedEntry( const SurvivalRosterEntry_t *pEntry );
	CAI_BaseNPC *SpawnNPC( const SurvivalRosterEntry_t *pEntry, const Vector &vecPos, const QAngle &angles, const char *pszSquad, CSurvivalSpawnPoint *pPoint );
	bool	SpawnCanister( const SurvivalRosterEntry_t *pEntry, const Vector &vecPos );
	bool	FindSpawnPosition( int iRosterFlags, Vector *pvecPos, QAngle *pAngles, CSurvivalSpawnPoint **ppPoint );
	bool	FindNodeSpawnPosition( int iRosterFlags, Vector *pvecPos );
	bool	IsGoodSpawnPosition( const Vector &vecPos, float flMinPlayerDist );
	bool	HasSkyAbove( const Vector &vecPos, QAngle *pFlightAngles );

	int		CountAliveEnemies( int *pHeavyCount = NULL );
	// Hostile NPC that belongs to the waves (not one the map placed before the match).
	bool	IsWaveEnemy( CAI_BaseNPC *pNPC ) const;
	void	SnapshotMapEnemies();
	void	UpdateIdleEnemies();
	void	CleanupStragglers();

	bool	AllPlayersReady();
	void	CheckGameOver();
	void	UpdateVotes();
	void	LoadRecords();
	void	SaveRecords();

	CSurvivalGameState *State() const;

	CHLSurvivalRules	*m_pRules;

	CUtlVector<const SurvivalRosterEntry_t *> m_SpawnQueue;

	// Hostiles the map itself placed: they don't count toward (or block) waves.
	CUtlVector<EHANDLE>	m_MapEnemies;
	// When each wave enemy was last near or visible to a player (lost-enemy cleanup).
	struct TrackedEnemy_t { EHANDLE hNPC; float flLastSeen; };
	CUtlVector<TrackedEnemy_t> m_Tracked;
	int		m_iWaveTheme;
	float	m_flNextSpawnTime;
	float	m_flNextIdleCheckTime;
	float	m_flWaveStartTime;
	float	m_flLowEnemiesSince;
	int		m_iSquadCounter;
	int		m_iSpawnFailures;
	bool	m_bMatchStarted;
	float	m_flWaitingStartTime;
	int		m_iBestWaveThisMap;
};

#endif // SURVIVAL_DIRECTOR_H
