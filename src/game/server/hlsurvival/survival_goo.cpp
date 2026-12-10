//========= HL Survival ======================================================//
//
// Purpose: Goo cannon blobs (server). See survival_goo_shared.h.
//
//          Projectile: a small glob on a gravity arc. On a surface it becomes
//          (or joins) a STUCK blob: solid, climbable, melts after a while.
//          On an NPC it adds goo; enough goo freezes the NPC in a SHELL blob
//          that follows it until it thaws.
//
//=============================================================================//

#include "cbase.h"
#include "survival_goo_shared.h"
#include "ai_basenpc.h"
#include "soundent.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar sv_survival_goo_lifetime( "sv_survival_goo_lifetime", "60", FCVAR_NOTIFY, "Seconds before a goo blob melts away." );
ConVar sv_survival_goo_max( "sv_survival_goo_max", "120", FCVAR_NOTIFY, "Most stuck goo blobs at once (oldest melt first)." );
ConVar sv_survival_goo_radius( "sv_survival_goo_radius", "11", FCVAR_NOTIFY, "Size of the goo a single glob leaves on a surface." );
ConVar sv_survival_goo_freeze_time( "sv_survival_goo_freeze_time", "6", FCVAR_NOTIFY, "Seconds an enemy stays frozen in goo." );
ConVar sv_survival_goo_freeze_hits( "sv_survival_goo_freeze_hits", "5", FCVAR_NOTIFY, "Globs to freeze a human-sized enemy (scaled by enemy size)." );

class CSurvivalGoo : public CBaseEntity
{
public:
	DECLARE_CLASS( CSurvivalGoo, CBaseEntity );
	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();

	CSurvivalGoo();

	static CSurvivalGoo	*CreateProjectile( const Vector &vecOrigin, const Vector &vecVelocity, CBaseEntity *pOwner );

	virtual void	Precache( void );
	virtual void	Spawn( void );
	virtual void	UpdateOnRemove( void );
	virtual int		UpdateTransmitState( void ) { return SetTransmitState( FL_EDICT_PVSCHECK ); }

	void			ProjectileTouch( CBaseEntity *pOther );
	void			ProjectileThink( void );
	void			BlobThink( void );

private:
	static void		Splat( const Vector &vecPos, const Vector &vecNormal, CBaseEntity *pSurface );
	static void		GooNPC( CAI_BaseNPC *pNPC, const Vector &vecHitPos );
	static CSurvivalGoo *CreateBlob( const Vector &vecPos, CBaseEntity *pParent, int iMode );

	void			AddSphere( const Vector &vecWorldPos, float flRadius );
	void			AddGoo( const Vector &vecWorldPos, float flRadius );
	bool			AbsorbBlob( CSurvivalGoo *pOther );
	float			DistanceToSurface( const Vector &vecWorldPos, int *pNearest );
	void			UpdateBounds( void );
	void			StartDissolve( void );
	bool			IsOverlappingCharacter( void );

	CNetworkVar( int, m_iMode );
	CNetworkVar( int, m_nSpheres );
	CNetworkArray( Vector, m_vecSphere, SURVIVAL_GOO_MAX_SPHERES );	// entity space
	CNetworkArray( float, m_flRadius, SURVIVAL_GOO_MAX_SPHERES );
	CNetworkArray( float, m_flSphereTime, SURVIVAL_GOO_MAX_SPHERES );	// when each sphere appeared (grow-in)
	CNetworkVar( float, m_flDissolveStart );

	float	m_flDieTime;
	float	m_flCreateTime;
	bool	m_bSolid;
	CHandle<CAI_BaseNPC> m_hFrozenNPC;

	static CUtlVector< CHandle<CSurvivalGoo> > s_StuckBlobs;
};

CUtlVector< CHandle<CSurvivalGoo> > CSurvivalGoo::s_StuckBlobs;

LINK_ENTITY_TO_CLASS( survival_goo, CSurvivalGoo );

BEGIN_DATADESC( CSurvivalGoo )
	DEFINE_ENTITYFUNC( ProjectileTouch ),
	DEFINE_THINKFUNC( ProjectileThink ),
	DEFINE_THINKFUNC( BlobThink ),
END_DATADESC()

IMPLEMENT_SERVERCLASS_ST( CSurvivalGoo, DT_SurvivalGoo )
	SendPropInt( SENDINFO( m_iMode ), 2, SPROP_UNSIGNED ),
	SendPropInt( SENDINFO( m_nSpheres ), 5, SPROP_UNSIGNED ),
	SendPropArray3( SENDINFO_ARRAY3( m_vecSphere ), SendPropVector( SENDINFO_ARRAY( m_vecSphere ), -1, SPROP_NOSCALE ) ),
	SendPropArray3( SENDINFO_ARRAY3( m_flRadius ), SendPropFloat( SENDINFO_ARRAY( m_flRadius ), 10, SPROP_ROUNDDOWN, 0.0f, 64.0f ) ),
	SendPropArray3( SENDINFO_ARRAY3( m_flSphereTime ), SendPropFloat( SENDINFO_ARRAY( m_flSphereTime ), -1, SPROP_NOSCALE ) ),
	SendPropFloat( SENDINFO( m_flDissolveStart ), -1, SPROP_NOSCALE ),
END_SEND_TABLE()

CSurvivalGoo::CSurvivalGoo()
{
	m_iMode = SURVIVAL_GOO_PROJECTILE;
	m_nSpheres = 0;
	m_flDissolveStart = 0.0f;
	m_flDieTime = 0.0f;
	m_flCreateTime = 0.0f;
	m_bSolid = false;
}

void CSurvivalGoo::Precache( void )
{
	PrecacheScriptSound( "SurvivalGoo.Splat" );
	PrecacheScriptSound( "SurvivalGoo.Freeze" );
}

void CSurvivalGoo::Spawn( void )
{
	Precache();
	m_flCreateTime = gpGlobals->curtime;
	SetModelName( NULL_STRING );
	AddEFlags( EFL_FORCE_CHECK_TRANSMIT );
}

void CSurvivalGoo::UpdateOnRemove( void )
{
	s_StuckBlobs.FindAndRemove( this );
	BaseClass::UpdateOnRemove();
}

//-----------------------------------------------------------------------------
// Projectile
//-----------------------------------------------------------------------------
CSurvivalGoo *CSurvivalGoo::CreateProjectile( const Vector &vecOrigin, const Vector &vecVelocity, CBaseEntity *pOwner )
{
	CSurvivalGoo *pGoo = (CSurvivalGoo *)CreateEntityByName( "survival_goo" );
	if ( !pGoo )
		return NULL;

	pGoo->SetAbsOrigin( vecOrigin );
	pGoo->SetOwnerEntity( pOwner );
	pGoo->Spawn();

	pGoo->m_iMode = SURVIVAL_GOO_PROJECTILE;
	pGoo->m_nSpheres = 1;
	pGoo->m_vecSphere.Set( 0, vec3_origin );
	pGoo->m_flRadius.Set( 0, 3.5f );
	pGoo->m_flSphereTime.Set( 0, gpGlobals->curtime - 1.0f );	// already full size

	pGoo->SetSolid( SOLID_BBOX );
	pGoo->AddSolidFlags( FSOLID_NOT_STANDABLE );
	pGoo->SetSize( Vector( -2, -2, -2 ), Vector( 2, 2, 2 ) );
	pGoo->SetCollisionGroup( COLLISION_GROUP_PROJECTILE );
	pGoo->SetMoveType( MOVETYPE_FLYGRAVITY, MOVECOLLIDE_FLY_CUSTOM );
	pGoo->SetGravity( 0.55f );
	pGoo->SetAbsVelocity( vecVelocity );
	pGoo->SetTouch( &CSurvivalGoo::ProjectileTouch );
	pGoo->SetThink( &CSurvivalGoo::ProjectileThink );
	pGoo->SetNextThink( gpGlobals->curtime + 4.0f );
	return pGoo;
}

void CSurvivalGoo::ProjectileThink( void )
{
	UTIL_Remove( this );	// flew off into nothing
}

void CSurvivalGoo::ProjectileTouch( CBaseEntity *pOther )
{
	if ( !pOther || pOther->IsSolidFlagSet( FSOLID_TRIGGER | FSOLID_VOLUME_CONTENTS ) )
		return;
	if ( pOther == GetOwnerEntity() )
		return;

	const trace_t &tr = GetTouchTrace();
	Vector vecPos = GetAbsOrigin();
	Vector vecNormal = tr.plane.normal;
	if ( vecNormal.IsZero() )
	{
		vecNormal = -GetAbsVelocity();
		VectorNormalize( vecNormal );
	}

	CSurvivalGoo *pHitGoo = dynamic_cast<CSurvivalGoo *>( pOther );
	CAI_BaseNPC *pNPC = pOther->MyNPCPointer();
	if ( pHitGoo && pHitGoo->m_iMode == SURVIVAL_GOO_STUCK && pHitGoo->m_flDissolveStart == 0.0f )
	{
		// Goo on goo: the lump grows where it was hit.
		pHitGoo->AddGoo( vecPos, sv_survival_goo_radius.GetFloat() * RandomFloat( 0.85f, 1.15f ) );
		pHitGoo->m_flDieTime = gpGlobals->curtime + sv_survival_goo_lifetime.GetFloat();
		pHitGoo->EmitSound( "SurvivalGoo.Splat" );
	}
	else if ( pHitGoo )
	{
		// shell or melting goo: just splat
	}
	else if ( pNPC && pNPC->IsAlive() )
	{
		GooNPC( pNPC, vecPos );
	}
	else if ( !pOther->IsPlayer() && !pOther->MyNPCPointer() )
	{
		Splat( tr.fraction < 1.0f ? tr.endpos : vecPos, vecNormal, pOther );
	}

	SetTouch( NULL );
	UTIL_Remove( this );
}

//-----------------------------------------------------------------------------
// Stuck blobs
//-----------------------------------------------------------------------------
CSurvivalGoo *CSurvivalGoo::CreateBlob( const Vector &vecPos, CBaseEntity *pParent, int iMode )
{
	CSurvivalGoo *pGoo = (CSurvivalGoo *)CreateEntityByName( "survival_goo" );
	if ( !pGoo )
		return NULL;

	pGoo->SetAbsOrigin( vecPos );
	pGoo->SetAbsAngles( vec3_angle );
	pGoo->Spawn();
	pGoo->m_iMode = iMode;
	pGoo->SetMoveType( MOVETYPE_NONE );
	pGoo->SetSolid( SOLID_BBOX );
	pGoo->AddSolidFlags( FSOLID_NOT_SOLID );	// becomes solid once nobody is inside it
	pGoo->SetCollisionGroup( COLLISION_GROUP_NONE );
	if ( pParent && !pParent->IsWorld() )
		pGoo->SetParent( pParent );

	pGoo->m_flDieTime = gpGlobals->curtime + sv_survival_goo_lifetime.GetFloat();
	pGoo->SetThink( &CSurvivalGoo::BlobThink );
	pGoo->SetNextThink( gpGlobals->curtime + 0.1f );
	return pGoo;
}

void CSurvivalGoo::AddSphere( const Vector &vecWorldPos, float flRadius )
{
	int i = m_nSpheres;
	if ( i >= SURVIVAL_GOO_MAX_SPHERES )
	{
		// Full: swell the nearest sphere instead.
		int iBest = 0;
		float flBest = FLT_MAX;
		Vector vecLocal;
		WorldToEntitySpace( vecWorldPos, &vecLocal );
		for ( int j = 0; j < m_nSpheres; j++ )
		{
			float d = ( m_vecSphere[j] - vecLocal ).LengthSqr();
			if ( d < flBest ) { flBest = d; iBest = j; }
		}
		m_flRadius.Set( iBest, MIN( m_flRadius[iBest] * 1.08f, 40.0f ) );
		m_flSphereTime.Set( iBest, gpGlobals->curtime );
		UpdateBounds();
		return;
	}

	Vector vecLocal;
	WorldToEntitySpace( vecWorldPos, &vecLocal );
	m_vecSphere.Set( i, vecLocal );
	m_flRadius.Set( i, flRadius );
	m_flSphereTime.Set( i, gpGlobals->curtime );
	m_nSpheres = i + 1;
	UpdateBounds();
}

void CSurvivalGoo::UpdateBounds( void )
{
	Vector vecMins( FLT_MAX, FLT_MAX, FLT_MAX ), vecMaxs( -FLT_MAX, -FLT_MAX, -FLT_MAX );
	for ( int i = 0; i < m_nSpheres; i++ )
	{
		// Collision is a bit smaller than the visual so edges don't feel sticky.
		float r = m_flRadius[i] * 0.8f;
		Vector c = m_vecSphere[i];
		vecMins = vecMins.Min( c - Vector( r, r, r ) );
		vecMaxs = vecMaxs.Max( c + Vector( r, r, r ) );
	}
	if ( m_nSpheres > 0 )
		SetCollisionBounds( vecMins, vecMaxs );
}

void CSurvivalGoo::Splat( const Vector &vecPos, const Vector &vecNormal, CBaseEntity *pSurface )
{
	float flRadius = sv_survival_goo_radius.GetFloat() * RandomFloat( 0.85f, 1.15f );
	Vector vecCenter = vecPos + vecNormal * ( flRadius * 0.25f );	// mostly sitting on the surface

	// Join nearby goo on the same surface so globs build up into one lump,
	// and fuse any separate lumps this glob bridges.
	CBaseEntity *pParent = ( pSurface && !pSurface->IsWorld() ) ? pSurface : NULL;
	float flReach = flRadius * 3.2f;
	CUtlVector<CSurvivalGoo *> touching;
	CSurvivalGoo *pBest = NULL;
	float flBest = FLT_MAX;
	for ( int i = 0; i < s_StuckBlobs.Count(); i++ )
	{
		CSurvivalGoo *pBlob = s_StuckBlobs[i];
		if ( !pBlob || pBlob->m_flDissolveStart > 0.0f || pBlob->GetMoveParent() != pParent )
			continue;
		float d = pBlob->DistanceToSurface( vecCenter, NULL );
		if ( d > flReach )
			continue;
		touching.AddToTail( pBlob );
		if ( d < flBest )
		{
			flBest = d;
			pBest = pBlob;
		}
	}

	if ( !pBest )
	{
		pBest = CreateBlob( vecCenter, pParent, SURVIVAL_GOO_STUCK );
		if ( !pBest )
			return;
		s_StuckBlobs.AddToTail( pBest );

		// Too many: melt the oldest.
		int nMax = MAX( 8, sv_survival_goo_max.GetInt() );
		for ( int i = 0; i < s_StuckBlobs.Count() && s_StuckBlobs.Count() > nMax; i++ )
		{
			if ( s_StuckBlobs[i] && s_StuckBlobs[i]->m_flDissolveStart == 0.0f )
			{
				s_StuckBlobs[i]->StartDissolve();
				break;
			}
		}
	}
	else
	{
		pBest->m_flDieTime = gpGlobals->curtime + sv_survival_goo_lifetime.GetFloat();	// fresh goo keeps it around
		for ( int i = 0; i < touching.Count(); i++ )
		{
			if ( touching[i] != pBest )
				pBest->AbsorbBlob( touching[i] );
		}
	}

	pBest->AddGoo( vecCenter, flRadius );
	pBest->EmitSound( "SurvivalGoo.Splat" );
}

// Distance from a point to the blob's surface (approximate: nearest sphere edge).
float CSurvivalGoo::DistanceToSurface( const Vector &vecWorldPos, int *pNearest )
{
	Vector vecLocal;
	WorldToEntitySpace( vecWorldPos, &vecLocal );
	float flBest = FLT_MAX;
	int iBest = -1;
	for ( int i = 0; i < m_nSpheres; i++ )
	{
		float d = ( m_vecSphere[i] - vecLocal ).Length() - m_flRadius[i];
		if ( d < flBest ) { flBest = d; iBest = i; }
	}
	if ( pNearest )
		*pNearest = iBest;
	return flBest;
}

// Add goo at a point: lands inside/right on an existing sphere -> that sphere
// swells (volumes add); otherwise a new sphere that blends into the lump.
void CSurvivalGoo::AddGoo( const Vector &vecWorldPos, float flRadius )
{
	int iNearest;
	float flDist = DistanceToSurface( vecWorldPos, &iNearest );
	if ( iNearest >= 0 && ( flDist < -m_flRadius[iNearest] * 0.35f || m_nSpheres >= SURVIVAL_GOO_MAX_SPHERES ) )
	{
		float r = m_flRadius[iNearest];
		float flNew = powf( r * r * r + flRadius * flRadius * flRadius * 0.7f, 1.0f / 3.0f );
		// Grow toward where it was hit a little, so the lump creeps outward.
		Vector vecLocal;
		WorldToEntitySpace( vecWorldPos, &vecLocal );
		m_vecSphere.Set( iNearest, m_vecSphere[iNearest] + ( vecLocal - m_vecSphere[iNearest] ) * 0.2f );
		m_flRadius.Set( iNearest, MIN( flNew, 42.0f ) );
		m_flSphereTime.Set( iNearest, gpGlobals->curtime - SURVIVAL_GOO_GROW_TIME * 0.5f );	// a quick wobble, not a full regrow
		UpdateBounds();
		return;
	}
	AddSphere( vecWorldPos, flRadius );
}

// Pull another lump's spheres into this one (if they fit) and remove it.
bool CSurvivalGoo::AbsorbBlob( CSurvivalGoo *pOther )
{
	if ( !pOther || pOther == this || pOther->m_flDissolveStart > 0.0f )
		return false;
	if ( m_nSpheres + pOther->m_nSpheres > SURVIVAL_GOO_MAX_SPHERES )
		return false;

	for ( int i = 0; i < pOther->m_nSpheres; i++ )
	{
		Vector vecWorld;
		pOther->EntityToWorldSpace( pOther->m_vecSphere[i], &vecWorld );
		Vector vecLocal;
		WorldToEntitySpace( vecWorld, &vecLocal );
		int j = m_nSpheres;
		m_vecSphere.Set( j, vecLocal );
		m_flRadius.Set( j, pOther->m_flRadius[i] );
		m_flSphereTime.Set( j, gpGlobals->curtime - SURVIVAL_GOO_GROW_TIME * 2.0f );	// already full size
		m_nSpheres = j + 1;
	}
	if ( pOther->m_bSolid )
	{
		RemoveSolidFlags( FSOLID_NOT_SOLID );
		m_bSolid = true;
	}
	UpdateBounds();

	s_StuckBlobs.FindAndRemove( pOther );
	pOther->m_nSpheres = 0;
	UTIL_Remove( pOther );
	return true;
}

bool CSurvivalGoo::IsOverlappingCharacter( void )
{
	Vector vecMins, vecMaxs;
	CollisionProp()->WorldSpaceAABB( &vecMins, &vecMaxs );
	CBaseEntity *pList[32];
	int n = UTIL_EntitiesInBox( pList, ARRAYSIZE( pList ), vecMins, vecMaxs, FL_CLIENT | FL_NPC );
	for ( int i = 0; i < n; i++ )
	{
		if ( pList[i] && pList[i]->IsAlive() && pList[i]->IsSolid() )
			return true;
	}
	return false;
}

void CSurvivalGoo::BlobThink( void )
{
	SetNextThink( gpGlobals->curtime + 0.2f );

	// Melting
	if ( m_flDissolveStart > 0.0f )
	{
		if ( gpGlobals->curtime - m_flDissolveStart > SURVIVAL_GOO_DISSOLVE_TIME )
			UTIL_Remove( this );
		return;
	}

	if ( m_iMode == SURVIVAL_GOO_SHELL )
	{
		CAI_BaseNPC *pNPC = m_hFrozenNPC.Get();
		if ( !pNPC || !pNPC->IsAlive() || !pNPC->IsSurvivalGooFrozen() )
		{
			StartDissolve();
			return;
		}
		if ( gpGlobals->curtime >= pNPC->m_flSurvivalGooThawTime )
		{
			pNPC->SurvivalGooThaw();
			StartDissolve();
		}
		return;
	}

	if ( gpGlobals->curtime >= m_flDieTime )
	{
		StartDissolve();
		return;
	}

	// Solid once nobody is standing inside it (so you can't get stuck in your own goo).
	if ( !m_bSolid && !IsOverlappingCharacter() )
	{
		RemoveSolidFlags( FSOLID_NOT_SOLID );
		m_bSolid = true;
	}
}

void CSurvivalGoo::StartDissolve( void )
{
	if ( m_flDissolveStart > 0.0f )
		return;
	m_flDissolveStart = gpGlobals->curtime;
	AddSolidFlags( FSOLID_NOT_SOLID );
	s_StuckBlobs.FindAndRemove( this );
	SetThink( &CSurvivalGoo::BlobThink );
	SetNextThink( gpGlobals->curtime + 0.1f );
}

//-----------------------------------------------------------------------------
// Goo on enemies: builds up, then freezes them in a shell.
//-----------------------------------------------------------------------------
void CSurvivalGoo::GooNPC( CAI_BaseNPC *pNPC, const Vector &vecHitPos )
{
	CPASAttenuationFilter filter( pNPC, "SurvivalGoo.Splat" );
	EmitSound( filter, pNPC->entindex(), "SurvivalGoo.Splat" );

	if ( pNPC->IsSurvivalGooFrozen() )
	{
		// More goo on a frozen enemy keeps it frozen a little longer.
		pNPC->m_flSurvivalGooThawTime = MIN( pNPC->m_flSurvivalGooThawTime + 0.5f, gpGlobals->curtime + sv_survival_goo_freeze_time.GetFloat() * 1.5f );
		return;
	}

	// Goo slowly wears off between hits.
	float flDecay = ( gpGlobals->curtime - pNPC->m_flSurvivalGooTime ) * 0.8f;
	pNPC->m_flSurvivalGoo = MAX( 0.0f, pNPC->m_flSurvivalGoo - flDecay ) + 1.0f;
	pNPC->m_flSurvivalGooTime = gpGlobals->curtime;

	// Bigger enemies need more goo (by hull volume relative to a human).
	Vector vecSize = pNPC->WorldAlignSize();
	float flVolume = vecSize.x * vecSize.y * vecSize.z / ( 26.0f * 26.0f * 72.0f );
	float flNeeded = clamp( sv_survival_goo_freeze_hits.GetFloat() * sqrtf( MAX( flVolume, 0.05f ) ), 1.5f, 20.0f );
	if ( pNPC->m_flSurvivalGoo < flNeeded )
		return;

	pNPC->SurvivalGooFreeze( sv_survival_goo_freeze_time.GetFloat() );
	CPASAttenuationFilter filterFreeze( pNPC, "SurvivalGoo.Freeze" );
	EmitSound( filterFreeze, pNPC->entindex(), "SurvivalGoo.Freeze" );

	// Shell: spheres stacked up the body, parented to the NPC.
	CSurvivalGoo *pShell = CreateBlob( pNPC->GetAbsOrigin(), pNPC, SURVIVAL_GOO_SHELL );
	if ( !pShell )
		return;
	pShell->m_hFrozenNPC = pNPC;
	pShell->SetSolid( SOLID_NONE );

	Vector vecMins = pNPC->WorldAlignMins();
	Vector vecMaxs = pNPC->WorldAlignMaxs();
	float flHeight = vecMaxs.z - vecMins.z;
	float flWidth = MAX( vecMaxs.x - vecMins.x, vecMaxs.y - vecMins.y );
	int nLayers = clamp( (int)( flHeight / ( flWidth * 0.7f ) ) + 1, 2, 5 );
	for ( int i = 0; i < nLayers; i++ )
	{
		float t = ( i + 0.5f ) / nLayers;
		Vector vecLocal( RandomFloat( -2, 2 ), RandomFloat( -2, 2 ), vecMins.z + flHeight * t );
		Vector vecWorld = pNPC->GetAbsOrigin() + vecLocal;
		pShell->AddSphere( vecWorld, flWidth * RandomFloat( 0.55f, 0.7f ) );
	}
	// A few lumps around the outside so it doesn't look like a capsule.
	for ( int i = 0; i < 3 && pShell->m_nSpheres < SURVIVAL_GOO_MAX_SPHERES; i++ )
	{
		Vector vecLocal( RandomFloat( -1, 1 ) * flWidth * 0.5f, RandomFloat( -1, 1 ) * flWidth * 0.5f, vecMins.z + flHeight * RandomFloat( 0.2f, 0.9f ) );
		pShell->AddSphere( pNPC->GetAbsOrigin() + vecLocal, flWidth * RandomFloat( 0.3f, 0.45f ) );
	}
	pNPC->m_hSurvivalGooShell = pShell;
}

//-----------------------------------------------------------------------------
// Entry point for the weapon
//-----------------------------------------------------------------------------
void Survival_FireGoo( const Vector &vecOrigin, const Vector &vecVelocity, CBaseEntity *pOwner )
{
	CSurvivalGoo::CreateProjectile( vecOrigin, vecVelocity, pOwner );
}
