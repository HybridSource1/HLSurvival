//========= HL Survival ======================================================//
//
// Purpose: Footstep-synced view bob and the rest of the camera feel.
//
//          The bob is a phase that advances with movement speed and is
//          phase-locked to the footstep sounds: every footstep pulls the phase
//          onto a multiple of pi, which is where the camera is at its lowest.
//          So the camera dips on each footfall, alternating left/right sway
//          per step, and the weapon follows the same rhythm.
//
//          Tuning values are cvars during development; lock them in for release.
//
//=============================================================================//

#include "cbase.h"
#include "c_baseplayer.h"
#include "survival_viewbob.h"
#include "survival_movement.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

// Comfort settings (player-facing)
ConVar cl_survival_bob( "cl_survival_bob", "1.0", FCVAR_ARCHIVE, "View bob intensity (0 = off, 1 = default, up to 1.5).", true, 0.0f, true, 1.5f );
ConVar cl_survival_roll( "cl_survival_roll", "1", FCVAR_ARCHIVE, "Camera roll when strafing and stumbling (0 = off, for motion sickness)." );
ConVar cl_survival_landing( "cl_survival_landing", "1", FCVAR_ARCHIVE, "Camera dip and kick when landing." );

// Tuning (development)
ConVar cl_survival_bob_walk_height( "cl_survival_bob_walk_height", "0.25", FCVAR_CHEAT, "Vertical camera bob at walk/run speed, in units." );
ConVar cl_survival_bob_walk_side( "cl_survival_bob_walk_side", "0.0", FCVAR_CHEAT, "Side-to-side camera sway at walk/run speed, in units." );
ConVar cl_survival_bob_sprint_height( "cl_survival_bob_sprint_height", "0.5", FCVAR_CHEAT, "Vertical camera bob while sprinting." );
ConVar cl_survival_bob_sprint_side( "cl_survival_bob_sprint_side", "0.1", FCVAR_CHEAT, "Side-to-side sway while sprinting." );
ConVar cl_survival_bob_sprint_pitch( "cl_survival_bob_sprint_pitch", "0.15", FCVAR_CHEAT, "Pitch nod per step while sprinting, in degrees." );
ConVar cl_survival_bob_ease( "cl_survival_bob_ease", "6.0", FCVAR_CHEAT, "How fast the bob eases in and out when starting/stopping (per second)." );
ConVar cl_survival_bob_phase_lock( "cl_survival_bob_phase_lock", "10.0", FCVAR_CHEAT, "How hard footsteps pull the bob phase into sync (per second)." );
ConVar cl_survival_roll_angle( "cl_survival_roll_angle", "0.5", FCVAR_CHEAT, "Max camera roll when strafing, in degrees." );
ConVar cl_survival_landing_dip( "cl_survival_landing_dip", "3.5", FCVAR_CHEAT, "Max camera drop on a hard landing, in units." );
ConVar cl_survival_landing_kick( "cl_survival_landing_kick", "1.2", FCVAR_CHEAT, "Max pitch kick on a hard landing, in degrees." );
ConVar cl_survival_landing_stumble_speed( "cl_survival_landing_stumble_speed", "450", FCVAR_CHEAT, "Fall speed above which a landing causes a short stumble." );
ConVar cl_survival_stair_smooth( "cl_survival_stair_smooth", "14.0", FCVAR_CHEAT, "Stair/step camera smoothing rate (0 = off)." );
ConVar cl_survival_vm_sway( "cl_survival_vm_sway", "1.0", FCVAR_CHEAT, "Weapon sway/lag when turning." );
ConVar cl_survival_vm_bob( "cl_survival_vm_bob", "1.0", FCVAR_CHEAT, "Weapon bob scale." );

#define SPRINT_SPEED_THRESHOLD	230.0f	// HL2MP run is 190, sprint 320
#define DEFAULT_STEP_INTERVAL	0.34f

//-----------------------------------------------------------------------------
// State for the local player (only the local player's view is ever bobbed).
//-----------------------------------------------------------------------------
struct SurvivalViewState_t
{
	int		iLastFrame;
	float	flPhase;			// radians; footfalls at multiples of pi
	float	flPhaseError;		// pending correction from the last footstep
	float	flStepInterval;		// smoothed seconds between footsteps
	float	flLastStepTime;
	float	flAmount;			// 0..1+ eased bob intensity
	float	flSprintBlend;		// 0 = walk pattern, 1 = sprint pattern

	// Landing
	bool	bWasOnGround;
	float	flLastFallSpeed;
	float	flLandOffset;		// current camera drop (units)
	float	flLandVel;			// spring velocity
	float	flLandKick;			// pitch kick (degrees), decays
	float	flStumble;			// stumble intensity, decays
	float	flStumbleTime;

	// Roll and sway
	float	flRoll;
	float	flLastYaw;
	float	flLastPitch;
	float	flYawVel;			// smoothed degrees/sec
	float	flPitchVel;

	// Stairs
	float	flSmoothedZ;
	bool	bSmoothedZValid;

	// Results, shared with the viewmodel pass
	float	flVertical;			// -1..1 vertical bob value (1 = top of stride)
	float	flSide;				// -1..1 lateral value (sign alternates per step)
};

static SurvivalViewState_t s_View;

static void ResetViewState()
{
	memset( &s_View, 0, sizeof( s_View ) );
	s_View.iLastFrame = -1;
	s_View.flStepInterval = DEFAULT_STEP_INTERVAL;
	s_View.bWasOnGround = true;
}

static float ApproachExp( float flCurrent, float flTarget, float flRate, float flDt )
{
	// Frame-rate independent exponential approach.
	float flAlpha = 1.0f - expf( -flRate * flDt );
	return flCurrent + ( flTarget - flCurrent ) * flAlpha;
}

static float AngleDiffDeg( float a, float b )
{
	float d = fmodf( a - b, 360.0f );
	if ( d > 180.0f ) d -= 360.0f;
	if ( d < -180.0f ) d += 360.0f;
	return d;
}

//-----------------------------------------------------------------------------
void SurvivalViewBob_OnFootstep( C_BasePlayer *pPlayer )
{
	if ( pPlayer != C_BasePlayer::GetLocalPlayer() )
		return;

	float flNow = gpGlobals->curtime;
	float flDelta = flNow - s_View.flLastStepTime;
	s_View.flLastStepTime = flNow;

	// Learn the cadence from real footsteps.
	if ( flDelta > 0.15f && flDelta < 0.8f )
	{
		s_View.flStepInterval = Lerp( 0.5f, s_View.flStepInterval, flDelta );
	}

	// Pull the phase onto the nearest footfall (multiple of pi).
	float flNearest = floorf( s_View.flPhase / M_PI_F + 0.5f ) * M_PI_F;
	s_View.flPhaseError = flNearest - s_View.flPhase;
}

//-----------------------------------------------------------------------------
// Advance everything once per frame.
//-----------------------------------------------------------------------------
static void UpdateViewState( C_BasePlayer *pPlayer, const QAngle &eyeAngles )
{
	if ( s_View.iLastFrame == gpGlobals->framecount )
		return;

	bool bFirstFrame = ( s_View.iLastFrame < 0 ) || ( gpGlobals->framecount - s_View.iLastFrame > 10 );
	s_View.iLastFrame = gpGlobals->framecount;

	float flDt = clamp( gpGlobals->frametime, 0.0f, 0.1f );
	if ( flDt <= 0.0f )
		return;

	if ( bFirstFrame )
	{
		s_View.flLastYaw = eyeAngles[YAW];
		s_View.flLastPitch = eyeAngles[PITCH];
		s_View.bSmoothedZValid = false;
	}

	Vector vecVel = pPlayer->GetLocalVelocity();
	float flSpeed = vecVel.Length2D();
	bool bOnGround = ( pPlayer->GetFlags() & FL_ONGROUND ) != 0;
	bool bDowned = Survival_IsPlayerDowned( pPlayer );

	// --- Bob intensity, eased in and out so nothing snaps ---
	float flTarget = 0.0f;
	if ( bOnGround && flSpeed > 10.0f )
	{
		flTarget = clamp( flSpeed / 190.0f, 0.0f, 1.0f );
		if ( pPlayer->GetFlags() & FL_DUCKING )
			flTarget *= bDowned ? 0.8f : 0.5f;
	}
	s_View.flAmount = ApproachExp( s_View.flAmount, flTarget, cl_survival_bob_ease.GetFloat(), flDt );

	float flSprintTarget = ( flSpeed > SPRINT_SPEED_THRESHOLD && bOnGround ) ? 1.0f : 0.0f;
	s_View.flSprintBlend = ApproachExp( s_View.flSprintBlend, flSprintTarget, 4.0f, flDt );

	// --- Phase: advance at the footstep cadence, phase-locked to real steps ---
	float flInterval = s_View.flStepInterval;
	if ( gpGlobals->curtime - s_View.flLastStepTime > 0.8f )
	{
		// No recent footsteps (crouching, slow walk): estimate cadence from speed.
		flInterval = clamp( DEFAULT_STEP_INTERVAL * ( 190.0f / MAX( flSpeed, 60.0f ) ), 0.25f, 0.6f );
	}

	if ( s_View.flAmount > 0.01f )
	{
		s_View.flPhase += ( M_PI_F / flInterval ) * flDt;
	}

	float flCorrection = s_View.flPhaseError * MIN( 1.0f, cl_survival_bob_phase_lock.GetFloat() * flDt );
	s_View.flPhase += flCorrection;
	s_View.flPhaseError -= flCorrection;

	if ( s_View.flPhase > 1000.0f * M_PI_F )
		s_View.flPhase -= 1000.0f * M_PI_F;

	// |sin| is 0 at each footfall and 1 mid-stride; sin alternates sign per step.
	float flSin = sinf( s_View.flPhase );
	s_View.flVertical = -cosf( 2.0f * s_View.flPhase );	// smooth: -1 at footfall, 1 mid-stride
	s_View.flSide = flSin;

	// --- Landing ---
	if ( !bOnGround )
	{
		s_View.flLastFallSpeed = MAX( 0.0f, -vecVel.z );
	}
	else if ( !s_View.bWasOnGround && cl_survival_landing.GetBool() )
	{
		float flImpact = clamp( s_View.flLastFallSpeed / 600.0f, 0.0f, 1.0f );
		if ( flImpact > 0.05f )
		{
			s_View.flLandVel -= flImpact * cl_survival_landing_dip.GetFloat() * 12.0f;
			s_View.flLandKick = MAX( s_View.flLandKick, flImpact * cl_survival_landing_kick.GetFloat() );
		}

		if ( s_View.flLastFallSpeed > cl_survival_landing_stumble_speed.GetFloat() )
		{
			s_View.flStumble = 1.0f;
			s_View.flStumbleTime = 0.0f;
		}
		s_View.flLastFallSpeed = 0.0f;
	}
	s_View.bWasOnGround = bOnGround;

	// Critically damped spring back to 0
	const float flSpringK = 120.0f;
	const float flSpringD = 2.0f * sqrtf( flSpringK );
	float flAccel = -flSpringK * s_View.flLandOffset - flSpringD * s_View.flLandVel;
	s_View.flLandVel += flAccel * flDt;
	s_View.flLandOffset += s_View.flLandVel * flDt;
	s_View.flLandOffset = clamp( s_View.flLandOffset, -cl_survival_landing_dip.GetFloat(), 2.0f );
	s_View.flLandKick = ApproachExp( s_View.flLandKick, 0.0f, 8.0f, flDt );

	s_View.flStumbleTime += flDt;
	s_View.flStumble = ApproachExp( s_View.flStumble, 0.0f, 3.0f, flDt );

	// --- Turn rates for sway ---
	float flYawDelta = AngleDiffDeg( eyeAngles[YAW], s_View.flLastYaw );
	float flPitchDelta = AngleDiffDeg( eyeAngles[PITCH], s_View.flLastPitch );
	s_View.flLastYaw = eyeAngles[YAW];
	s_View.flLastPitch = eyeAngles[PITCH];
	s_View.flYawVel = ApproachExp( s_View.flYawVel, clamp( flYawDelta / flDt, -720.0f, 720.0f ), 12.0f, flDt );
	s_View.flPitchVel = ApproachExp( s_View.flPitchVel, clamp( flPitchDelta / flDt, -720.0f, 720.0f ), 12.0f, flDt );

	// --- Strafe roll ---
	Vector vecRight;
	AngleVectors( QAngle( 0, eyeAngles[YAW], 0 ), NULL, &vecRight, NULL );
	float flSideSpeed = DotProduct( vecVel, vecRight );
	float flRollTarget = cl_survival_roll.GetBool() ? clamp( flSideSpeed / 190.0f, -1.0f, 1.0f ) * cl_survival_roll_angle.GetFloat() : 0.0f;
	s_View.flRoll = ApproachExp( s_View.flRoll, flRollTarget, 6.0f, flDt );
}

//-----------------------------------------------------------------------------
void SurvivalViewBob_ApplyCamera( C_BasePlayer *pPlayer, Vector &eyeOrigin, QAngle &eyeAngles )
{
	if ( !pPlayer || !pPlayer->IsAlive() || pPlayer->IsObserver() )
	{
		ResetViewState();
		return;
	}

	if ( s_View.flStepInterval <= 0.0f )
		ResetViewState();

	UpdateViewState( pPlayer, eyeAngles );

	float flScale = cl_survival_bob.GetFloat();
	float flDt = clamp( gpGlobals->frametime, 0.0f, 0.1f );

	// --- Bob: walk and sprint patterns blended ---
	float flHeight = Lerp( s_View.flSprintBlend, cl_survival_bob_walk_height.GetFloat(), cl_survival_bob_sprint_height.GetFloat() );
	float flSide = Lerp( s_View.flSprintBlend, cl_survival_bob_walk_side.GetFloat(), cl_survival_bob_sprint_side.GetFloat() );

	Vector vecRight;
	AngleVectors( QAngle( 0, eyeAngles[YAW], 0 ), NULL, &vecRight, NULL );

	float flAmount = s_View.flAmount * flScale;
	eyeOrigin.z += s_View.flVertical * flHeight * 0.5f * flAmount;
	eyeOrigin += vecRight * ( s_View.flSide * flSide * flAmount );

	// Sprint nods the head slightly on each step
	eyeAngles[PITCH] += -s_View.flVertical * cl_survival_bob_sprint_pitch.GetFloat() * 0.5f * s_View.flSprintBlend * flAmount;

	// --- Landing dip, kick and stumble ---
	if ( cl_survival_landing.GetBool() )
	{
		eyeOrigin.z += s_View.flLandOffset * MAX( flScale, 0.5f );
		eyeAngles[PITCH] += s_View.flLandKick;

		if ( s_View.flStumble > 0.01f && cl_survival_roll.GetBool() )
		{
			eyeAngles[ROLL] += sinf( s_View.flStumbleTime * 14.0f ) * 1.5f * s_View.flStumble;
		}
	}

	// --- Strafe roll ---
	eyeAngles[ROLL] += s_View.flRoll;

	// --- Stair smoothing: ease the camera up/down steps instead of popping ---
	float flStairRate = cl_survival_stair_smooth.GetFloat();
	bool bOnGround = ( pPlayer->GetFlags() & FL_ONGROUND ) != 0;
	if ( flStairRate > 0.0f && bOnGround && s_View.bSmoothedZValid )
	{
		float flDiff = eyeOrigin.z - s_View.flSmoothedZ;
		if ( fabsf( flDiff ) < 24.0f )
		{
			s_View.flSmoothedZ = ApproachExp( s_View.flSmoothedZ, eyeOrigin.z, flStairRate, flDt );
			eyeOrigin.z = s_View.flSmoothedZ;
		}
		else
		{
			s_View.flSmoothedZ = eyeOrigin.z;
		}
	}
	else
	{
		s_View.flSmoothedZ = eyeOrigin.z;
	}
	s_View.bSmoothedZValid = true;
}

//-----------------------------------------------------------------------------
void SurvivalViewBob_ApplyViewModel( C_BasePlayer *pPlayer, Vector &origin, QAngle &angles )
{
	if ( !pPlayer )
		return;

	UpdateViewState( pPlayer, pPlayer->EyeAngles() );

	Vector vecForward, vecRight, vecUp;
	AngleVectors( angles, &vecForward, &vecRight, &vecUp );

	float flBob = cl_survival_vm_bob.GetFloat() * s_View.flAmount;
	float flSprint = s_View.flSprintBlend;

	// Same rhythm as the camera: down on each footfall, across on alternate steps.
	float flVert = s_View.flVertical * Lerp( flSprint, 0.18f, 0.45f ) * flBob;
	float flSide = s_View.flSide * Lerp( flSprint, 0.3f, 0.65f ) * flBob;

	origin += vecUp * flVert;
	origin += vecRight * flSide;
	angles[ROLL] += s_View.flSide * Lerp( flSprint, 0.3f, 0.8f ) * flBob;
	angles[PITCH] -= s_View.flVertical * Lerp( flSprint, 0.15f, 0.5f ) * flBob;

	// Inertia: the weapon lags behind fast turns.
	float flSway = cl_survival_vm_sway.GetFloat();
	float flYawLag = clamp( s_View.flYawVel * 0.004f, -2.5f, 2.5f ) * flSway;
	float flPitchLag = clamp( s_View.flPitchVel * 0.003f, -2.0f, 2.0f ) * flSway;
	origin -= vecRight * flYawLag * 0.6f;
	origin += vecUp * flPitchLag * 0.4f;
	angles[YAW] += flYawLag;
	angles[ROLL] -= flYawLag * 0.4f;
	angles[PITCH] -= flPitchLag;

	// Landing: the weapon dips with the camera, a little more.
	if ( cl_survival_landing.GetBool() )
	{
		origin += vecUp * ( s_View.flLandOffset * 0.25f );
		angles[PITCH] -= s_View.flLandKick * 0.4f;
	}

	// Pull the weapon down and in while sprinting.
	origin -= vecUp * ( 0.6f * flSprint );
	angles[PITCH] += 4.0f * flSprint;
}
