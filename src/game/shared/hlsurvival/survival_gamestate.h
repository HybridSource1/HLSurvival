//========= HL Survival ======================================================//
//
// Purpose: Networked match state. The server owns it; the HUD, buy menu and
//          shared movement code only read it.
//
//=============================================================================//

#ifndef SURVIVAL_GAMESTATE_H
#define SURVIVAL_GAMESTATE_H
#ifdef _WIN32
#pragma once
#endif

#include "survival_shareddefs.h"

#ifdef CLIENT_DLL
#define CSurvivalGameState C_SurvivalGameState
#endif

class CSurvivalGameState : public CBaseEntity
{
public:
	DECLARE_CLASS( CSurvivalGameState, CBaseEntity );
	DECLARE_NETWORKCLASS();

	CSurvivalGameState();
	virtual ~CSurvivalGameState();

#ifdef GAME_DLL
	virtual void	Spawn( void );
	virtual int		UpdateTransmitState( void );
	virtual int		ObjectCaps( void ) { return BaseClass::ObjectCaps() & ~FCAP_ACROSS_TRANSITION; }
#endif

	// --- Match ---
	int		GetWave() const					{ return m_iWave; }
	int		GetPhase() const				{ return m_iPhase; }
	bool	IsPhase( int iPhase ) const		{ return m_iPhase == iPhase; }
	int		GetEnemiesLeft() const			{ return m_iEnemiesLeft; }
	float	GetPhaseEndTime() const			{ return m_flPhaseEndTime; }
	float	GetPhaseTimeLeft() const;
	bool	IsSpecialWave() const			{ return m_bSpecialWave; }
	int		GetBestWave() const				{ return m_iBestWave; }
	int		GetVotesRestart() const			{ return m_iVotesRestart; }
	int		GetVotesNextMap() const			{ return m_iVotesNextMap; }

	// --- Per player (indexed by entindex) ---
	static bool IsValidSlot( int iSlot )	{ return iSlot > 0 && iSlot < SURVIVAL_PLAYER_SLOTS; }

	int		GetMoney( int iSlot ) const			{ return IsValidSlot( iSlot ) ? m_iMoney[iSlot] : 0; }
	int		GetPerks( int iSlot ) const			{ return IsValidSlot( iSlot ) ? m_iPerks[iSlot] : 0; }
	bool	HasPerk( int iSlot, int iPerk ) const	{ return ( GetPerks( iSlot ) & iPerk ) != 0; }
	int		GetKills( int iSlot ) const			{ return IsValidSlot( iSlot ) ? m_iKills[iSlot] : 0; }
	int		GetRevives( int iSlot ) const		{ return IsValidSlot( iSlot ) ? m_iRevives[iSlot] : 0; }
	int		GetMoneyEarned( int iSlot ) const	{ return IsValidSlot( iSlot ) ? m_iMoneyEarned[iSlot] : 0; }
	bool	IsDowned( int iSlot ) const			{ return IsValidSlot( iSlot ) && m_bDowned[iSlot] != 0; }
	float	GetBleedOutTime( int iSlot ) const	{ return IsValidSlot( iSlot ) ? m_flBleedOutTime[iSlot] : 0.0f; }
	float	GetReviveProgress( int iSlot ) const { return IsValidSlot( iSlot ) ? m_flReviveProgress[iSlot] : 0.0f; }
	int		GetReviver( int iSlot ) const		{ return IsValidSlot( iSlot ) ? m_iReviver[iSlot] : 0; }
	bool	IsReady( int iSlot ) const			{ return IsValidSlot( iSlot ) && m_bReady[iSlot] != 0; }

	bool	IsPlayerDowned( CBaseEntity *pPlayer ) const;

#ifdef GAME_DLL
	void	SetWave( int iWave )				{ m_iWave = iWave; }
	void	SetPhase( int iPhase, float flEndTime ) { m_iPhase = iPhase; m_flPhaseEndTime = flEndTime; }
	void	SetPhaseEndTime( float flEndTime )	{ m_flPhaseEndTime = flEndTime; }
	void	SetEnemiesLeft( int iCount )		{ m_iEnemiesLeft = iCount; }
	void	SetSpecialWave( bool bSpecial )		{ m_bSpecialWave = bSpecial; }
	void	SetBestWave( int iWave )			{ m_iBestWave = iWave; }
	void	SetVotes( int iRestart, int iNextMap ) { m_iVotesRestart = iRestart; m_iVotesNextMap = iNextMap; }

	void	SetMoney( int iSlot, int iMoney );
	void	AddMoneyEarned( int iSlot, int iAmount );
	void	SetPerks( int iSlot, int iPerks );
	void	AddKill( int iSlot );
	void	AddRevive( int iSlot );
	void	SetDowned( int iSlot, bool bDowned, float flBleedOutTime );
	void	SetReviveProgress( int iSlot, float flProgress, int iReviver );
	void	SetReady( int iSlot, bool bReady );

	// Clears everything for a slot (player left, or new match).
	void	ResetSlot( int iSlot );
	// New match: wave 0, all slots cleared.
	void	ResetMatch( int iStartingMoney );
#endif

private:
	CNetworkVar( int, m_iWave );
	CNetworkVar( int, m_iPhase );
	CNetworkVar( int, m_iEnemiesLeft );
	CNetworkVar( float, m_flPhaseEndTime );
	CNetworkVar( bool, m_bSpecialWave );
	CNetworkVar( int, m_iBestWave );
	CNetworkVar( int, m_iVotesRestart );
	CNetworkVar( int, m_iVotesNextMap );

	CNetworkArray( int, m_iMoney, SURVIVAL_PLAYER_SLOTS );
	CNetworkArray( int, m_iPerks, SURVIVAL_PLAYER_SLOTS );
	CNetworkArray( int, m_iKills, SURVIVAL_PLAYER_SLOTS );
	CNetworkArray( int, m_iRevives, SURVIVAL_PLAYER_SLOTS );
	CNetworkArray( int, m_iMoneyEarned, SURVIVAL_PLAYER_SLOTS );
	CNetworkArray( int, m_bDowned, SURVIVAL_PLAYER_SLOTS );
	CNetworkArray( float, m_flBleedOutTime, SURVIVAL_PLAYER_SLOTS );
	CNetworkArray( float, m_flReviveProgress, SURVIVAL_PLAYER_SLOTS );
	CNetworkArray( int, m_iReviver, SURVIVAL_PLAYER_SLOTS );
	CNetworkArray( int, m_bReady, SURVIVAL_PLAYER_SLOTS );
};

// The one game state entity, or NULL before it is created / received.
CSurvivalGameState *SurvivalGameState();

#endif // SURVIVAL_GAMESTATE_H
