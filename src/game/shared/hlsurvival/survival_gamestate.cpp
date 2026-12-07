//========= HL Survival ======================================================//
//
// Purpose: Networked match state.
//
//=============================================================================//

#include "cbase.h"
#include "survival_gamestate.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static CSurvivalGameState *s_pSurvivalGameState = NULL;

CSurvivalGameState *SurvivalGameState()
{
	return s_pSurvivalGameState;
}

LINK_ENTITY_TO_CLASS( survival_gamestate, CSurvivalGameState );

IMPLEMENT_NETWORKCLASS_ALIASED( SurvivalGameState, DT_SurvivalGameState )

BEGIN_NETWORK_TABLE_NOBASE( CSurvivalGameState, DT_SurvivalGameState )
#ifdef CLIENT_DLL
	RecvPropInt( RECVINFO( m_iWave ) ),
	RecvPropInt( RECVINFO( m_iPhase ) ),
	RecvPropInt( RECVINFO( m_iEnemiesLeft ) ),
	RecvPropFloat( RECVINFO( m_flPhaseEndTime ) ),
	RecvPropBool( RECVINFO( m_bSpecialWave ) ),
	RecvPropInt( RECVINFO( m_iBestWave ) ),
	RecvPropInt( RECVINFO( m_iVotesRestart ) ),
	RecvPropInt( RECVINFO( m_iVotesNextMap ) ),
	RecvPropArray3( RECVINFO_ARRAY( m_iMoney ), RecvPropInt( RECVINFO( m_iMoney[0] ) ) ),
	RecvPropArray3( RECVINFO_ARRAY( m_iPerks ), RecvPropInt( RECVINFO( m_iPerks[0] ) ) ),
	RecvPropArray3( RECVINFO_ARRAY( m_iKills ), RecvPropInt( RECVINFO( m_iKills[0] ) ) ),
	RecvPropArray3( RECVINFO_ARRAY( m_iRevives ), RecvPropInt( RECVINFO( m_iRevives[0] ) ) ),
	RecvPropArray3( RECVINFO_ARRAY( m_iMoneyEarned ), RecvPropInt( RECVINFO( m_iMoneyEarned[0] ) ) ),
	RecvPropArray3( RECVINFO_ARRAY( m_bDowned ), RecvPropInt( RECVINFO( m_bDowned[0] ) ) ),
	RecvPropArray3( RECVINFO_ARRAY( m_flBleedOutTime ), RecvPropFloat( RECVINFO( m_flBleedOutTime[0] ) ) ),
	RecvPropArray3( RECVINFO_ARRAY( m_flReviveProgress ), RecvPropFloat( RECVINFO( m_flReviveProgress[0] ) ) ),
	RecvPropArray3( RECVINFO_ARRAY( m_iReviver ), RecvPropInt( RECVINFO( m_iReviver[0] ) ) ),
	RecvPropArray3( RECVINFO_ARRAY( m_bReady ), RecvPropInt( RECVINFO( m_bReady[0] ) ) ),
#else
	SendPropInt( SENDINFO( m_iWave ), 10, SPROP_UNSIGNED ),
	SendPropInt( SENDINFO( m_iPhase ), 3, SPROP_UNSIGNED ),
	SendPropInt( SENDINFO( m_iEnemiesLeft ), 10, SPROP_UNSIGNED ),
	SendPropFloat( SENDINFO( m_flPhaseEndTime ), 0, SPROP_NOSCALE ),
	SendPropBool( SENDINFO( m_bSpecialWave ) ),
	SendPropInt( SENDINFO( m_iBestWave ), 10, SPROP_UNSIGNED ),
	SendPropInt( SENDINFO( m_iVotesRestart ), 4, SPROP_UNSIGNED ),
	SendPropInt( SENDINFO( m_iVotesNextMap ), 4, SPROP_UNSIGNED ),
	SendPropArray3( SENDINFO_ARRAY3( m_iMoney ), SendPropInt( SENDINFO_ARRAY( m_iMoney ), -1, SPROP_VARINT | SPROP_UNSIGNED ) ),
	SendPropArray3( SENDINFO_ARRAY3( m_iPerks ), SendPropInt( SENDINFO_ARRAY( m_iPerks ), SURVIVAL_NUM_PERKS, SPROP_UNSIGNED ) ),
	SendPropArray3( SENDINFO_ARRAY3( m_iKills ), SendPropInt( SENDINFO_ARRAY( m_iKills ), -1, SPROP_VARINT | SPROP_UNSIGNED ) ),
	SendPropArray3( SENDINFO_ARRAY3( m_iRevives ), SendPropInt( SENDINFO_ARRAY( m_iRevives ), -1, SPROP_VARINT | SPROP_UNSIGNED ) ),
	SendPropArray3( SENDINFO_ARRAY3( m_iMoneyEarned ), SendPropInt( SENDINFO_ARRAY( m_iMoneyEarned ), -1, SPROP_VARINT | SPROP_UNSIGNED ) ),
	SendPropArray3( SENDINFO_ARRAY3( m_bDowned ), SendPropInt( SENDINFO_ARRAY( m_bDowned ), 1, SPROP_UNSIGNED ) ),
	SendPropArray3( SENDINFO_ARRAY3( m_flBleedOutTime ), SendPropFloat( SENDINFO_ARRAY( m_flBleedOutTime ), 0, SPROP_NOSCALE ) ),
	SendPropArray3( SENDINFO_ARRAY3( m_flReviveProgress ), SendPropFloat( SENDINFO_ARRAY( m_flReviveProgress ), 8, SPROP_ROUNDDOWN, 0.0f, 1.0f ) ),
	SendPropArray3( SENDINFO_ARRAY3( m_iReviver ), SendPropInt( SENDINFO_ARRAY( m_iReviver ), 8, SPROP_UNSIGNED ) ),
	SendPropArray3( SENDINFO_ARRAY3( m_bReady ), SendPropInt( SENDINFO_ARRAY( m_bReady ), 1, SPROP_UNSIGNED ) ),
#endif
END_NETWORK_TABLE()

CSurvivalGameState::CSurvivalGameState()
{
	Assert( !s_pSurvivalGameState );
	s_pSurvivalGameState = this;

	m_iWave = 0;
	m_iPhase = SURVIVAL_PHASE_WAITING;
	m_iEnemiesLeft = 0;
	m_flPhaseEndTime = 0.0f;
	m_bSpecialWave = false;
	m_iBestWave = 0;
	m_iVotesRestart = 0;
	m_iVotesNextMap = 0;

#ifdef GAME_DLL
	for ( int i = 0; i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		ResetSlot( i );
	}
#endif
	// (client entities are zero-initialized on allocation)
}

CSurvivalGameState::~CSurvivalGameState()
{
	if ( s_pSurvivalGameState == this )
		s_pSurvivalGameState = NULL;
}

float CSurvivalGameState::GetPhaseTimeLeft() const
{
	if ( m_flPhaseEndTime <= 0.0f )
		return 0.0f;

	return MAX( 0.0f, m_flPhaseEndTime - gpGlobals->curtime );
}

bool CSurvivalGameState::IsPlayerDowned( CBaseEntity *pPlayer ) const
{
	return pPlayer && pPlayer->IsPlayer() && IsDowned( pPlayer->entindex() );
}

#ifdef GAME_DLL

void CSurvivalGameState::Spawn( void )
{
	BaseClass::Spawn();
	AddEFlags( EFL_FORCE_CHECK_TRANSMIT );
	AddEffects( EF_NODRAW );
	SetSolid( SOLID_NONE );
}

int CSurvivalGameState::UpdateTransmitState( void )
{
	return SetTransmitState( FL_EDICT_ALWAYS );
}

void CSurvivalGameState::SetMoney( int iSlot, int iMoney )
{
	if ( IsValidSlot( iSlot ) )
		m_iMoney.Set( iSlot, MAX( 0, iMoney ) );
}

void CSurvivalGameState::AddMoneyEarned( int iSlot, int iAmount )
{
	if ( IsValidSlot( iSlot ) && iAmount > 0 )
		m_iMoneyEarned.Set( iSlot, m_iMoneyEarned[iSlot] + iAmount );
}

void CSurvivalGameState::SetPerks( int iSlot, int iPerks )
{
	if ( IsValidSlot( iSlot ) )
		m_iPerks.Set( iSlot, iPerks );
}

void CSurvivalGameState::AddKill( int iSlot )
{
	if ( IsValidSlot( iSlot ) )
		m_iKills.Set( iSlot, m_iKills[iSlot] + 1 );
}

void CSurvivalGameState::AddRevive( int iSlot )
{
	if ( IsValidSlot( iSlot ) )
		m_iRevives.Set( iSlot, m_iRevives[iSlot] + 1 );
}

void CSurvivalGameState::SetDowned( int iSlot, bool bDowned, float flBleedOutTime )
{
	if ( !IsValidSlot( iSlot ) )
		return;

	m_bDowned.Set( iSlot, bDowned ? 1 : 0 );
	m_flBleedOutTime.Set( iSlot, bDowned ? flBleedOutTime : 0.0f );
	if ( !bDowned )
		SetReviveProgress( iSlot, 0.0f, 0 );
}

void CSurvivalGameState::SetReviveProgress( int iSlot, float flProgress, int iReviver )
{
	if ( !IsValidSlot( iSlot ) )
		return;

	m_flReviveProgress.Set( iSlot, clamp( flProgress, 0.0f, 1.0f ) );
	m_iReviver.Set( iSlot, iReviver );
}

void CSurvivalGameState::SetReady( int iSlot, bool bReady )
{
	if ( IsValidSlot( iSlot ) )
		m_bReady.Set( iSlot, bReady ? 1 : 0 );
}

void CSurvivalGameState::ResetSlot( int iSlot )
{
	if ( iSlot < 0 || iSlot >= SURVIVAL_PLAYER_SLOTS )
		return;

	m_iMoney.Set( iSlot, 0 );
	m_iPerks.Set( iSlot, 0 );
	m_iKills.Set( iSlot, 0 );
	m_iRevives.Set( iSlot, 0 );
	m_iMoneyEarned.Set( iSlot, 0 );
	m_bDowned.Set( iSlot, 0 );
	m_flBleedOutTime.Set( iSlot, 0.0f );
	m_flReviveProgress.Set( iSlot, 0.0f );
	m_iReviver.Set( iSlot, 0 );
	m_bReady.Set( iSlot, 0 );
}

void CSurvivalGameState::ResetMatch( int iStartingMoney )
{
	m_iWave = 0;
	m_iEnemiesLeft = 0;
	m_bSpecialWave = false;
	m_iVotesRestart = 0;
	m_iVotesNextMap = 0;

	for ( int i = 1; i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		ResetSlot( i );
		m_iMoney.Set( i, iStartingMoney );
	}
}

#endif // GAME_DLL
