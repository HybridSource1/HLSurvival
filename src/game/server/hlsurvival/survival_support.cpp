//========= HL Survival ======================================================//
//
// Purpose: Support drops: sentry guns (HL2 floor turrets), allied rebels and
//          an airstrike, bought from the air-support armory.
//
//=============================================================================//

#include "cbase.h"
#include "ai_basenpc.h"
#include "explode.h"
#include "npc_turret_floor.h"
#include "survival_support.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar sv_survival_max_sentries( "sv_survival_max_sentries", "2", FCVAR_NOTIFY, "Sentry guns each player can have deployed at once." );
ConVar sv_survival_max_allies( "sv_survival_max_allies", "4", FCVAR_NOTIFY, "Rebels each player can have alive at once." );
ConVar sv_survival_airstrike_delay( "sv_survival_airstrike_delay", "2.5", FCVAR_NOTIFY, "Seconds between calling an airstrike and the first bomb." );
ConVar sv_survival_airstrike_damage( "sv_survival_airstrike_damage", "200", FCVAR_NOTIFY, "Damage of each airstrike explosion." );
ConVar sv_survival_airstrike_radius( "sv_survival_airstrike_radius", "320", FCVAR_NOTIFY, "Radius of each airstrike explosion." );

//-----------------------------------------------------------------------------
// Ownership tracking (who bought what), used for kill rewards and limits.
// Kept off the entities themselves so turret/citizen code is untouched.
//-----------------------------------------------------------------------------
struct SupportRecord_t
{
	EHANDLE hSupport;
	EHANDLE hOwner;
	bool	bSentry;
};

static CUtlVector<SupportRecord_t> s_SupportRecords;

static void PruneSupportRecords()
{
	for ( int i = s_SupportRecords.Count() - 1; i >= 0; i-- )
	{
		CBaseEntity *pSupport = s_SupportRecords[i].hSupport;
		if ( !pSupport || !pSupport->IsAlive() )
			s_SupportRecords.FastRemove( i );
	}
}

static int CountOwnedSupport( CBaseEntity *pOwner, bool bSentry )
{
	PruneSupportRecords();

	int iCount = 0;
	for ( int i = 0; i < s_SupportRecords.Count(); i++ )
	{
		if ( s_SupportRecords[i].hOwner == pOwner && s_SupportRecords[i].bSentry == bSentry )
			iCount++;
	}
	return iCount;
}

static void AddSupportRecord( CBaseEntity *pSupport, CBaseEntity *pOwner, bool bSentry )
{
	SupportRecord_t rec;
	rec.hSupport = pSupport;
	rec.hOwner = pOwner;
	rec.bSentry = bSentry;
	s_SupportRecords.AddToTail( rec );
}

CBaseEntity *Survival_GetSupportOwner( CBaseEntity *pSupport )
{
	if ( !pSupport )
		return NULL;

	for ( int i = 0; i < s_SupportRecords.Count(); i++ )
	{
		if ( s_SupportRecords[i].hSupport == pSupport )
			return s_SupportRecords[i].hOwner;
	}
	return NULL;
}

// Find a clear spot on the ground in front of the player for something of this size.
static bool FindDeploySpot( CBasePlayer *pPlayer, const Vector &vecMins, const Vector &vecMaxs, float flDist, Vector *pvecResult )
{
	Vector vecForward;
	QAngle angFlat( 0, pPlayer->EyeAngles().y, 0 );
	AngleVectors( angFlat, &vecForward );

	static const float s_flYawOffsets[] = { 0, 30, -30, 60, -60, 90, -90, 180 };
	for ( int i = 0; i < ARRAYSIZE( s_flYawOffsets ); i++ )
	{
		QAngle angTry( 0, pPlayer->EyeAngles().y + s_flYawOffsets[i], 0 );
		AngleVectors( angTry, &vecForward );

		Vector vecStart = pPlayer->WorldSpaceCenter();
		Vector vecEnd = vecStart + vecForward * flDist;

		// Clear path from the player to the spot
		trace_t tr;
		UTIL_TraceHull( vecStart, vecEnd, vecMins, vecMaxs, MASK_NPCSOLID, pPlayer, COLLISION_GROUP_NONE, &tr );
		if ( tr.startsolid || tr.fraction < 0.5f )
			continue;

		// Drop to the floor
		Vector vecSpot = tr.endpos;
		UTIL_TraceHull( vecSpot, vecSpot - Vector( 0, 0, 256 ), vecMins, vecMaxs, MASK_NPCSOLID, pPlayer, COLLISION_GROUP_NONE, &tr );
		if ( tr.startsolid || tr.fraction >= 1.0f )
			continue;

		*pvecResult = tr.endpos;
		return true;
	}

	return false;
}

//-----------------------------------------------------------------------------
// Sentry gun
//-----------------------------------------------------------------------------
bool Survival_DeploySentry( CBasePlayer *pBuyer )
{
	if ( CountOwnedSupport( pBuyer, true ) >= sv_survival_max_sentries.GetInt() )
	{
		ClientPrint( pBuyer, HUD_PRINTCENTER, "You already have the maximum number of sentries" );
		return false;
	}

	Vector vecSpot;
	if ( !FindDeploySpot( pBuyer, Vector( -16, -16, 0 ), Vector( 16, 16, 64 ), 72.0f, &vecSpot ) )
	{
		ClientPrint( pBuyer, HUD_PRINTCENTER, "No room to deploy a sentry here" );
		return false;
	}

	CBaseEntity *pTurret = CreateEntityByName( "npc_turret_floor" );
	if ( !pTurret )
		return false;

	pTurret->AddSpawnFlags( SF_FLOOR_TURRET_CITIZEN );
	pTurret->SetAbsOrigin( vecSpot );
	pTurret->SetAbsAngles( QAngle( 0, pBuyer->EyeAngles().y, 0 ) );
	DispatchSpawn( pTurret );
	pTurret->Activate();

	AddSupportRecord( pTurret, pBuyer, true );
	ClientPrint( pBuyer, HUD_PRINTCENTER, "Sentry deployed" );
	return true;
}

//-----------------------------------------------------------------------------
// Rebels
//-----------------------------------------------------------------------------
bool Survival_SpawnAllies( CBasePlayer *pBuyer, int iCount )
{
	if ( CountOwnedSupport( pBuyer, false ) + iCount > sv_survival_max_allies.GetInt() )
	{
		ClientPrint( pBuyer, HUD_PRINTCENTER, "Your squad is full" );
		return false;
	}

	static const char *s_pszWeapons[] = { "weapon_smg1", "weapon_ar2", "weapon_shotgun" };
	char szSquad[64];
	Q_snprintf( szSquad, sizeof( szSquad ), "survival_rebels_%d", pBuyer->entindex() );

	int iSpawned = 0;
	for ( int i = 0; i < iCount; i++ )
	{
		Vector vecSpot;
		if ( !FindDeploySpot( pBuyer, Vector( -16, -16, 0 ), Vector( 16, 16, 72 ), 96.0f + 48.0f * i, &vecSpot ) )
			continue;

		CBaseEntity *pRebel = CreateEntityByName( "npc_citizen" );
		if ( !pRebel )
			continue;

		pRebel->KeyValue( "citizentype", "3" ); // rebel
		pRebel->KeyValue( "additionalequipment", s_pszWeapons[random->RandomInt( 0, ARRAYSIZE( s_pszWeapons ) - 1 )] );
		pRebel->KeyValue( "squadname", szSquad );
		pRebel->KeyValue( "ammosupply", "SMG1" );
		pRebel->KeyValue( "ammoamount", "0" );
		pRebel->SetAbsOrigin( vecSpot );
		pRebel->SetAbsAngles( QAngle( 0, pBuyer->EyeAngles().y, 0 ) );
		DispatchSpawn( pRebel );
		pRebel->Activate();

		AddSupportRecord( pRebel, pBuyer, false );
		iSpawned++;
	}

	if ( iSpawned == 0 )
	{
		ClientPrint( pBuyer, HUD_PRINTCENTER, "No room for your squad here" );
		return false;
	}

	ClientPrint( pBuyer, HUD_PRINTCENTER, "Rebels reporting in" );
	return true;
}

//-----------------------------------------------------------------------------
// Airstrike: a short-lived entity that drops a string of bombs.
//-----------------------------------------------------------------------------
class CSurvivalAirstrike : public CLogicalEntity
{
public:
	DECLARE_CLASS( CSurvivalAirstrike, CLogicalEntity );
	DECLARE_DATADESC();

	void Start( CBasePlayer *pOwner, const Vector &vecTarget, int iExplosions )
	{
		m_hOwner = pOwner;
		m_vecTarget = vecTarget;
		m_iRemaining = iExplosions;
		SetThink( &CSurvivalAirstrike::BombThink );
		SetNextThink( gpGlobals->curtime + sv_survival_airstrike_delay.GetFloat() );
	}

	void BombThink()
	{
		if ( m_iRemaining-- <= 0 )
		{
			UTIL_Remove( this );
			return;
		}

		// Walk the bombs across the target area
		Vector vecOffset( random->RandomFloat( -256, 256 ), random->RandomFloat( -256, 256 ), 0 );
		Vector vecBomb = m_vecTarget + vecOffset;

		// Find the ground under the drop point
		trace_t tr;
		UTIL_TraceLine( vecBomb + Vector( 0, 0, 512 ), vecBomb - Vector( 0, 0, 512 ), MASK_SOLID_BRUSHONLY, NULL, COLLISION_GROUP_NONE, &tr );
		if ( tr.fraction < 1.0f )
			vecBomb = tr.endpos + tr.plane.normal * 16.0f;

		CBaseEntity *pOwner = m_hOwner;
		ExplosionCreate( vecBomb, vec3_angle, pOwner, sv_survival_airstrike_damage.GetInt(), sv_survival_airstrike_radius.GetInt(), true );
		UTIL_ScreenShake( vecBomb, 20.0f, 150.0f, 1.0f, 1500.0f, SHAKE_START );

		SetNextThink( gpGlobals->curtime + 0.3f );
	}

private:
	CHandle<CBasePlayer> m_hOwner;
	Vector	m_vecTarget;
	int		m_iRemaining;
};

LINK_ENTITY_TO_CLASS( survival_airstrike, CSurvivalAirstrike );

BEGIN_DATADESC( CSurvivalAirstrike )
	DEFINE_FIELD( m_hOwner, FIELD_EHANDLE ),
	DEFINE_FIELD( m_vecTarget, FIELD_POSITION_VECTOR ),
	DEFINE_FIELD( m_iRemaining, FIELD_INTEGER ),
	DEFINE_THINKFUNC( BombThink ),
END_DATADESC()

bool Survival_CallAirstrike( CBasePlayer *pBuyer, int iExplosions )
{
	// Strike where the buyer is looking.
	Vector vecForward;
	pBuyer->EyeVectors( &vecForward );

	trace_t tr;
	UTIL_TraceLine( pBuyer->EyePosition(), pBuyer->EyePosition() + vecForward * 8192.0f, MASK_SHOT, pBuyer, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction >= 1.0f || ( tr.surface.flags & SURF_SKY ) )
	{
		ClientPrint( pBuyer, HUD_PRINTCENTER, "Aim at the ground to call the airstrike" );
		return false;
	}

	// The strike needs open sky above the target.
	trace_t trSky;
	UTIL_TraceLine( tr.endpos + Vector( 0, 0, 16 ), tr.endpos + Vector( 0, 0, MAX_TRACE_LENGTH ), MASK_SOLID_BRUSHONLY, NULL, COLLISION_GROUP_NONE, &trSky );
	if ( !( trSky.surface.flags & SURF_SKY ) )
	{
		ClientPrint( pBuyer, HUD_PRINTCENTER, "Airstrikes need open sky over the target" );
		return false;
	}

	CSurvivalAirstrike *pStrike = (CSurvivalAirstrike *)CBaseEntity::Create( "survival_airstrike", tr.endpos, vec3_angle );
	if ( !pStrike )
		return false;

	pStrike->Start( pBuyer, tr.endpos, iExplosions );
	UTIL_ClientPrintAll( HUD_PRINTTALK, UTIL_VarArgs( "%s called in an airstrike!\n", pBuyer->GetPlayerName() ) );
	return true;
}
