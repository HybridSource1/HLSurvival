//========= HL Survival ======================================================//
//
// Purpose: Map entities for survival arenas. See survival_entities.h.
//
//=============================================================================//

#include "cbase.h"
#include "hl2mp_player.h"
#include "hlsurvival_gamerules.h"
#include "survival_gamestate.h"
#include "survival_director.h"
#include "survival_entities.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

//=============================================================================
// info_survival_spawn
//=============================================================================
LINK_ENTITY_TO_CLASS( info_survival_spawn, CSurvivalSpawnPoint );

BEGIN_DATADESC( CSurvivalSpawnPoint )
	DEFINE_KEYFIELD( m_iSpawnTypes, FIELD_INTEGER, "spawntypes" ),
	DEFINE_KEYFIELD( m_iMinWave, FIELD_INTEGER, "minwave" ),
	DEFINE_KEYFIELD( m_bDisabled, FIELD_BOOLEAN, "StartDisabled" ),
	DEFINE_KEYFIELD( m_flRadius, FIELD_FLOAT, "radius" ),
	DEFINE_KEYFIELD( m_iszTrack, FIELD_STRING, "track" ),
	DEFINE_FIELD( m_flLastUsedTime, FIELD_TIME ),

	DEFINE_INPUTFUNC( FIELD_VOID, "Enable", InputEnable ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Disable", InputDisable ),

	DEFINE_OUTPUT( m_OnSpawnNPC, "OnSpawnNPC" ),
END_DATADESC()

CSurvivalSpawnPoint::CSurvivalSpawnPoint()
{
	m_iSpawnTypes = SURVIVAL_SPAWN_GROUND;
	m_iMinWave = 0;
	m_bDisabled = false;
	m_flRadius = 64.0f;
	m_iszTrack = NULL_STRING;
	m_flLastUsedTime = 0.0f;
}

void CSurvivalSpawnPoint::Spawn( void )
{
	BaseClass::Spawn();

	if ( m_iSpawnTypes == 0 )
		m_iSpawnTypes = SURVIVAL_SPAWN_GROUND;

	m_flLastUsedTime = -100.0f;
}

void CSurvivalSpawnPoint::InputEnable( inputdata_t &inputdata )
{
	m_bDisabled = false;
}

void CSurvivalSpawnPoint::InputDisable( inputdata_t &inputdata )
{
	m_bDisabled = true;
}

//=============================================================================
// survival_armory
//=============================================================================
#define SURVIVAL_ARMORY_DEFAULT_MODEL	"models/items/ammocrate_smg1.mdl"

LINK_ENTITY_TO_CLASS( survival_armory, CSurvivalArmory );

BEGIN_DATADESC( CSurvivalArmory )
	DEFINE_KEYFIELD( m_iArmoryMask, FIELD_INTEGER, "armorytype" ),
	DEFINE_KEYFIELD( m_bDisabled, FIELD_BOOLEAN, "StartDisabled" ),

	DEFINE_INPUTFUNC( FIELD_VOID, "Enable", InputEnable ),
	DEFINE_INPUTFUNC( FIELD_VOID, "Disable", InputDisable ),

	DEFINE_OUTPUT( m_OnUsed, "OnUsed" ),
END_DATADESC()

CSurvivalArmory::CSurvivalArmory()
{
	m_iArmoryMask = SURVIVAL_ARMORY_ALL;
	m_bDisabled = false;
}

void CSurvivalArmory::Precache( void )
{
	if ( GetModelName() == NULL_STRING )
		SetModelName( AllocPooledString( SURVIVAL_ARMORY_DEFAULT_MODEL ) );

	PrecacheModel( STRING( GetModelName() ) );
	PrecacheScriptSound( "AmmoCrate.Open" );
}

void CSurvivalArmory::Spawn( void )
{
	Precache();
	BaseClass::Spawn();

	SetModel( STRING( GetModelName() ) );
	SetSolid( SOLID_VPHYSICS );
	SetMoveType( MOVETYPE_NONE );
	VPhysicsInitStatic();

	if ( m_iArmoryMask == 0 )
		m_iArmoryMask = SURVIVAL_ARMORY_ALL;
}

void CSurvivalArmory::Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
{
	if ( m_bDisabled )
		return;

	CHL2MP_Player *pPlayer = ToHL2MPPlayer( pActivator );
	if ( !pPlayer || !HLSurvivalRules() )
		return;

	EmitSound( "AmmoCrate.Open" );
	m_OnUsed.FireOutput( pActivator, this );
	HLSurvivalRules()->OnArmoryUsed( pPlayer, this, m_iArmoryMask );
}

void CSurvivalArmory::InputEnable( inputdata_t &inputdata )
{
	m_bDisabled = false;
	RemoveEffects( EF_NODRAW );
}

void CSurvivalArmory::InputDisable( inputdata_t &inputdata )
{
	m_bDisabled = true;
}

//=============================================================================
// logic_survival
//=============================================================================
LINK_ENTITY_TO_CLASS( logic_survival, CLogicSurvival );

BEGIN_DATADESC( CLogicSurvival )
	DEFINE_OUTPUT( m_OnWaveStart, "OnWaveStart" ),
	DEFINE_OUTPUT( m_OnWaveEnd, "OnWaveEnd" ),
	DEFINE_OUTPUT( m_OnSpecialWave, "OnSpecialWave" ),
	DEFINE_OUTPUT( m_OnBuyPhaseStart, "OnBuyPhaseStart" ),
	DEFINE_OUTPUT( m_OnGameOver, "OnGameOver" ),
	DEFINE_OUTPUT( m_OnMatchStart, "OnMatchStart" ),

	DEFINE_INPUTFUNC( FIELD_VOID, "StartMatch", InputStartMatch ),
	DEFINE_INPUTFUNC( FIELD_VOID, "SkipBuyPhase", InputSkipBuyPhase ),
	DEFINE_INPUTFUNC( FIELD_INTEGER, "AddMoneyAll", InputAddMoneyAll ),
END_DATADESC()

void CLogicSurvival::InputStartMatch( inputdata_t &inputdata )
{
	if ( HLSurvivalRules() && HLSurvivalRules()->GetDirector() && HLSurvivalRules()->GetPhase() == SURVIVAL_PHASE_WAITING )
		HLSurvivalRules()->GetDirector()->ForceEndBuyPhase();
}

void CLogicSurvival::InputSkipBuyPhase( inputdata_t &inputdata )
{
	if ( HLSurvivalRules() && HLSurvivalRules()->GetDirector() )
		HLSurvivalRules()->GetDirector()->ForceEndBuyPhase();
}

void CLogicSurvival::InputAddMoneyAll( inputdata_t &inputdata )
{
	CSurvivalGameState *pState = SurvivalGameState();
	if ( !pState )
		return;

	int iAmount = inputdata.value.Int();
	for ( int i = 1; i <= gpGlobals->maxClients && i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		CBasePlayer *pPlayer = UTIL_PlayerByIndex( i );
		if ( pPlayer && pPlayer->IsConnected() )
		{
			pState->SetMoney( i, pState->GetMoney( i ) + iAmount );
			if ( iAmount > 0 )
				pState->AddMoneyEarned( i, iAmount );
		}
	}
}

//-----------------------------------------------------------------------------
// Broadcast helpers
//-----------------------------------------------------------------------------
template< typename FN >
static void ForEachLogicSurvival( FN fn )
{
	CBaseEntity *pEnt = NULL;
	while ( ( pEnt = gEntList.FindEntityByClassname( pEnt, "logic_survival" ) ) != NULL )
	{
		fn( static_cast<CLogicSurvival *>( pEnt ) );
	}
}

void SurvivalEntities_FireMatchStart()
{
	ForEachLogicSurvival( []( CLogicSurvival *p ) { p->m_OnMatchStart.FireOutput( p, p ); } );
}

void SurvivalEntities_FireWaveStart( int iWave, bool bSpecial )
{
	ForEachLogicSurvival( [=]( CLogicSurvival *p )
	{
		p->m_OnWaveStart.Set( iWave, p, p );
		if ( bSpecial )
			p->m_OnSpecialWave.Set( iWave, p, p );
	} );
}

void SurvivalEntities_FireWaveEnd( int iWave )
{
	ForEachLogicSurvival( [=]( CLogicSurvival *p ) { p->m_OnWaveEnd.Set( iWave, p, p ); } );
}

void SurvivalEntities_FireBuyPhaseStart( int iNextWave )
{
	ForEachLogicSurvival( [=]( CLogicSurvival *p ) { p->m_OnBuyPhaseStart.Set( iNextWave, p, p ); } );
}

void SurvivalEntities_FireGameOver( int iWave )
{
	ForEachLogicSurvival( [=]( CLogicSurvival *p ) { p->m_OnGameOver.Set( iWave, p, p ); } );
}
