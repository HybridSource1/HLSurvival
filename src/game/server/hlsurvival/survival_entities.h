//========= HL Survival ======================================================//
//
// Purpose: Map entities for survival arenas:
//            info_survival_spawn  - enemy spawn zone
//            survival_armory      - buy station (weapons / equipment / air support)
//            logic_survival       - wave outputs so each map can script events
//
//=============================================================================//

#ifndef SURVIVAL_ENTITIES_H
#define SURVIVAL_ENTITIES_H
#ifdef _WIN32
#pragma once
#endif

#include "baseentity.h"
#include "baseanimating.h"
#include "entityoutput.h"

//-----------------------------------------------------------------------------
// info_survival_spawn
//-----------------------------------------------------------------------------
enum SurvivalSpawnFlags_t
{
	SURVIVAL_SPAWN_GROUND		= ( 1 << 0 ),	// infantry, zombies, antlions
	SURVIVAL_SPAWN_AIR			= ( 1 << 1 ),	// manhacks, gunships (must be on/near air nodes)
	SURVIVAL_SPAWN_LARGE		= ( 1 << 2 ),	// hunters, striders (needs room + large-hull nodes)
	SURVIVAL_SPAWN_CANISTER		= ( 1 << 3 ),	// headcrab canister landing zone (open sky above)

	SURVIVAL_SPAWN_ALL			= SURVIVAL_SPAWN_GROUND | SURVIVAL_SPAWN_AIR | SURVIVAL_SPAWN_LARGE | SURVIVAL_SPAWN_CANISTER,
};

class CSurvivalSpawnPoint : public CPointEntity
{
public:
	DECLARE_CLASS( CSurvivalSpawnPoint, CPointEntity );
	DECLARE_DATADESC();

	CSurvivalSpawnPoint();

	virtual void Spawn( void );

	bool	IsEnabled() const				{ return !m_bDisabled; }
	bool	AllowsType( int iFlags ) const	{ return ( m_iSpawnTypes & iFlags ) == iFlags; }
	int		GetMinWave() const				{ return m_iMinWave; }
	const char *GetTrackName() const		{ return STRING( m_iszTrack ); }
	float	GetRadius() const				{ return m_flRadius; }

	// Time this point was last used; the director spreads spawns across points.
	float	m_flLastUsedTime;

	COutputEvent m_OnSpawnNPC;

private:
	void InputEnable( inputdata_t &inputdata );
	void InputDisable( inputdata_t &inputdata );

	int			m_iSpawnTypes;
	int			m_iMinWave;
	bool		m_bDisabled;
	float		m_flRadius;
	string_t	m_iszTrack;		// optional path_track for gunships
};

//-----------------------------------------------------------------------------
// survival_armory: +use opens the buy menu for the categories it sells.
//-----------------------------------------------------------------------------
class CSurvivalArmory : public CBaseAnimating
{
public:
	DECLARE_CLASS( CSurvivalArmory, CBaseAnimating );
	DECLARE_DATADESC();

	CSurvivalArmory();

	virtual void	Precache( void );
	virtual void	Spawn( void );
	virtual int		ObjectCaps( void ) { return BaseClass::ObjectCaps() | FCAP_IMPULSE_USE; }
	virtual void	Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value );

	int		GetArmoryMask() const	{ return m_iArmoryMask; }
	bool	IsEnabled() const		{ return !m_bDisabled; }

	COutputEvent m_OnUsed;

private:
	void InputEnable( inputdata_t &inputdata );
	void InputDisable( inputdata_t &inputdata );

	int		m_iArmoryMask;
	bool	m_bDisabled;
};

//-----------------------------------------------------------------------------
// logic_survival: map-side hooks into the match.
//-----------------------------------------------------------------------------
class CLogicSurvival : public CLogicalEntity
{
public:
	DECLARE_CLASS( CLogicSurvival, CLogicalEntity );
	DECLARE_DATADESC();

	COutputInt		m_OnWaveStart;		// passes the wave number
	COutputInt		m_OnWaveEnd;
	COutputInt		m_OnSpecialWave;	// every 5th wave
	COutputInt		m_OnBuyPhaseStart;	// passes the upcoming wave number
	COutputInt		m_OnGameOver;		// passes the last wave reached
	COutputEvent	m_OnMatchStart;

private:
	void InputStartMatch( inputdata_t &inputdata );
	void InputSkipBuyPhase( inputdata_t &inputdata );
	void InputAddMoneyAll( inputdata_t &inputdata );
};

// Broadcast to every logic_survival in the map.
void SurvivalEntities_FireMatchStart();
void SurvivalEntities_FireWaveStart( int iWave, bool bSpecial );
void SurvivalEntities_FireWaveEnd( int iWave );
void SurvivalEntities_FireBuyPhaseStart( int iNextWave );
void SurvivalEntities_FireGameOver( int iWave );

#endif // SURVIVAL_ENTITIES_H
