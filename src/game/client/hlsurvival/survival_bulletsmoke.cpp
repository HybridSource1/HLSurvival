//========= HL Survival ======================================================//
//
// Purpose: Faint smoke trails left along the path of player bullets. They
//          start a little in front of the muzzle, drift and spread, and fade
//          out over about a second.
//
//=============================================================================//

#include "cbase.h"
#include "particles_simple.h"
#include "prediction.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar cl_survival_bullet_smoke( "cl_survival_bullet_smoke", "1", FCVAR_ARCHIVE, "Smoke trails along player bullet paths." );
ConVar cl_survival_bullet_smoke_alpha( "cl_survival_bullet_smoke_alpha", "45", FCVAR_ARCHIVE, "Opacity of bullet smoke (0-255).", true, 0.0f, true, 255.0f );

void Survival_BulletSmoke( C_BaseEntity *pShooter, const Vector &vecSrc, const Vector &vecEnd, int iShots )
{
	if ( !cl_survival_bullet_smoke.GetBool() || !pShooter )
		return;

	// Only once per shot, not on every prediction re-run.
	if ( prediction->InPrediction() && !prediction->IsFirstTimePredicted() )
		return;

	Vector vecDir = vecEnd - vecSrc;
	float flLength = VectorNormalize( vecDir );
	if ( flLength < 48.0f )
		return;

	// Start near the muzzle rather than at the eye, so the trail is visible
	// from first person instead of pointing straight away from the camera.
	Vector vecStart = vecSrc;
	C_BasePlayer *pPlayer = ToBasePlayer( pShooter );
	if ( pPlayer )
	{
		Vector vecForward, vecRight, vecUp;
		pPlayer->EyeVectors( &vecForward, &vecRight, &vecUp );
		vecStart = vecSrc + vecForward * 28.0f + vecRight * 5.0f - vecUp * 5.0f;
	}

	Vector vecTrail = vecEnd - vecStart;
	float flTrailLength = VectorNormalize( vecTrail );
	flTrailLength = MIN( flTrailLength, 2400.0f );
	if ( flTrailLength < 32.0f )
		return;

	CSmartPtr<CSimpleEmitter> pEmitter = CSimpleEmitter::Create( "SurvivalBulletSmoke" );
	if ( !pEmitter )
		return;
	pEmitter->SetSortOrigin( vecStart + vecTrail * ( flTrailLength * 0.5f ) );

	PMaterialHandle hMaterial = pEmitter->GetPMaterial( "particle/particle_smokegrenade" );

	// Fewer, fainter puffs per pellet for shotguns.
	float flPelletScale = 1.0f / sqrtf( (float)MAX( 1, iShots ) );
	float flSpacing = 20.0f / flPelletScale;
	int nPuffs = clamp( (int)( flTrailLength / flSpacing ), 2, 64 );
	int iBaseAlpha = (int)( cl_survival_bullet_smoke_alpha.GetFloat() * Lerp( flPelletScale, 0.6f, 1.0f ) );

	for ( int i = 0; i < nPuffs; i++ )
	{
		float t = ( i + RandomFloat( 0.0f, 1.0f ) ) / nPuffs;
		Vector vecPos = vecStart + vecTrail * ( flTrailLength * t );

		SimpleParticle *p = pEmitter->AddSimpleParticle( hMaterial, vecPos );
		if ( !p )
			break;

		// Thicker and longer-lived near the gun, thinner downrange.
		float flNear = 1.0f - t;
		p->m_flLifetime = 0.0f;
		p->m_flDieTime = RandomFloat( 1.0f, 1.6f ) + 0.5f * flNear;
		p->m_vecVelocity = RandomVector( -4.0f, 4.0f ) + Vector( 0, 0, RandomFloat( 2.0f, 7.0f ) );
		p->m_uchColor[0] = p->m_uchColor[1] = p->m_uchColor[2] = (unsigned char)RandomInt( 170, 205 );
		p->m_uchStartAlpha = (unsigned char)clamp( (int)( iBaseAlpha * ( 0.55f + 0.45f * flNear ) ), 0, 255 );
		p->m_uchEndAlpha = 0;
		p->m_uchStartSize = (unsigned char)RandomInt( 2, 4 );
		p->m_uchEndSize = (unsigned char)RandomInt( 12, 20 );
		p->m_flRoll = RandomFloat( 0.0f, 360.0f );
		p->m_flRollDelta = RandomFloat( -0.6f, 0.6f );
	}
}
