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
#include "c_hl2mp_player.h"
#include "c_basecombatweapon.h"
#include "in_buttons.h"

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
ConVar cl_survival_vm_motion( "cl_survival_vm_motion", "1.0", FCVAR_ARCHIVE, "Weapon motion intensity: strafe tilt, jump/land, crouch (0 = off).", true, 0.0f, true, 2.0f );
ConVar cl_survival_vm_slide_tilt( "cl_survival_vm_slide_tilt", "-45", FCVAR_ARCHIVE, "Weapon roll while sliding, degrees (negative tilts it left)." );
ConVar cl_survival_slide_shake( "cl_survival_slide_shake", "1.0", FCVAR_ARCHIVE, "Camera and weapon rumble while sliding (0 = off).", true, 0.0f, true, 3.0f );
ConVar cl_survival_wallrun_tilt( "cl_survival_wallrun_tilt", "12", FCVAR_ARCHIVE, "Camera tilt away from the wall while wall running, degrees." );
ConVar cl_survival_vm_fire_kick( "cl_survival_vm_fire_kick", "1.0", FCVAR_ARCHIVE, "Random weapon kick per shot (0 = off).", true, 0.0f, true, 3.0f );
ConVar cl_survival_vm_wallpush( "cl_survival_vm_wallpush", "1", FCVAR_ARCHIVE, "Pull the weapon back when standing close to a wall." );
ConVar cl_survival_vm_strafe_tilt( "cl_survival_vm_strafe_tilt", "5.0", FCVAR_CHEAT, "Weapon roll when strafing, in degrees (negative flips direction)." );
ConVar cl_survival_vm_wall_dist( "cl_survival_vm_wall_dist", "38", FCVAR_CHEAT, "Distance at which the weapon starts pulling back from walls." );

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
	float	flLastVelZ;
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

	// Pending kicks for the weapon springs (consumed by the viewmodel pass)
	float	flVMImpulseUp;		// units/sec, negative = gun drops
	float	flVMImpulsePitch;	// degrees/sec, positive = muzzle dips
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
		if ( s_View.bWasOnGround && vecVel.z > 50.0f )
		{
			// Jump: the gun dips as you push off, then floats.
			s_View.flVMImpulseUp -= 22.0f;
			s_View.flVMImpulsePitch += 35.0f;
		}
		else if ( !s_View.bWasOnGround && vecVel.z - s_View.flLastVelZ > 150.0f )
		{
			// Double jump: a sharper kick than the first jump.
			s_View.flVMImpulseUp -= 30.0f;
			s_View.flVMImpulsePitch += 45.0f;
		}
		s_View.flLastFallSpeed = MAX( 0.0f, -vecVel.z );
	}
	else if ( !s_View.bWasOnGround && cl_survival_landing.GetBool() )
	{
		float flImpact = clamp( s_View.flLastFallSpeed / 600.0f, 0.0f, 1.0f );
		if ( flImpact > 0.05f )
		{
			// Landing: the gun slams down with the weight of the fall.
			s_View.flVMImpulseUp -= 12.0f + 45.0f * flImpact;
			s_View.flVMImpulsePitch += 25.0f + 70.0f * flImpact;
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
	s_View.flLastVelZ = vecVel.z;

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

static float s_VM_SlideForCamera();
static float s_VM_WallRunForCamera();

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

	// Wall run: lean away from the wall.
	eyeAngles[ROLL] += cl_survival_wallrun_tilt.GetFloat() * s_VM_WallRunForCamera();

	// Slide: lean into it, sit lower, and rumble with the ground speed.
	float flSlide = s_VM_SlideForCamera();
	if ( flSlide > 0.001f )
	{
		float flSpeed = clamp( pPlayer->GetAbsVelocity().Length2D() / 400.0f, 0.0f, 1.0f );
		float t = gpGlobals->curtime;
		float flRumble = flSlide * ( 0.25f + 0.75f * flSpeed ) * cl_survival_slide_shake.GetFloat();
		eyeAngles[ROLL] -= 7.0f * flSlide;
		eyeAngles[PITCH] += ( sinf( t * 61.0f ) * 0.18f + sinf( t * 37.0f ) * 0.12f ) * flRumble;
		eyeAngles[ROLL] += sinf( t * 47.0f + 1.3f ) * 0.25f * flRumble;
		eyeOrigin.z -= 5.0f * flSlide;
	}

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
// Weapon motion. Everything that has weight (strafe lean, jump/land, crouch,
// walls, sprint, look sway) drives a set of springs, so the gun overshoots and
// settles instead of snapping. The footstep bob and idle breathing are layered
// on top. Axes: pos = forward/right/up (units), ang = pitch/yaw/roll (degrees).
//-----------------------------------------------------------------------------
struct SurvivalVMState_t
{
	int		iLastFrame;
	float	pos[3], posVel[3];
	float	ang[3], angVel[3];
	float	sway[2], swayVel[2];	// look sway: pitch, yaw (degrees)
	float	flWall;				// 0..1 smoothed wall proximity
	float	flCrouch;			// 0..1 smoothed crouch
	float	flSlide;			// 0..1 smoothed slide
	float	flMantle;			// 0..1 smoothed mantle
	float	flWallRun;			// -1..1 smoothed wall side (+ = wall on the left)
	bool	bLastShove;
	float	flNextShove;
	EHANDLE	hLastWeapon;
	int		iLastClip;
};
static SurvivalVMState_t s_VM;
static float s_VM_SlideForCamera() { return s_VM.flSlide; }
static float s_VM_WallRunForCamera() { return s_VM.flWallRun; }

static void SpringStep( float &x, float &v, float flTarget, float k, float zeta, float flDt )
{
	// Damped spring, substepped so it stays stable at low frame rates.
	float c = 2.0f * zeta * sqrtf( k );
	int n = MAX( 1, (int)ceilf( flDt * 120.0f ) );
	float h = flDt / n;
	for ( int i = 0; i < n; i++ )
	{
		float a = -k * ( x - flTarget ) - c * v;
		v += a * h;
		x += v * h;
	}
}

static float SurvivalVM_WallProximity( C_BasePlayer *pPlayer, const QAngle &angles )
{
	if ( !cl_survival_vm_wallpush.GetBool() )
		return 0.0f;

	float flMaxDist = MAX( 8.0f, cl_survival_vm_wall_dist.GetFloat() );
	Vector vecForward;
	AngleVectors( angles, &vecForward );
	Vector vecStart = pPlayer->EyePosition();
	Vector vecEnd = vecStart + vecForward * flMaxDist;

	// Small hull so thin gaps don't flicker; ignore NPCs and players so the gun
	// doesn't jerk around in melee range.
	trace_t tr;
	CTraceFilterSimple filter( pPlayer, COLLISION_GROUP_NONE );
	UTIL_TraceHull( vecStart, vecEnd, Vector( -3, -3, -3 ), Vector( 3, 3, 3 ), MASK_SOLID & ~CONTENTS_MONSTER, &filter, &tr );
	if ( tr.startsolid || tr.fraction >= 1.0f )
		return tr.startsolid ? 1.0f : 0.0f;

	float flDist = tr.fraction * flMaxDist;
	return clamp( ( flMaxDist - flDist ) / ( flMaxDist - 10.0f ), 0.0f, 1.0f );
}

static void UpdateViewModelState( C_BasePlayer *pPlayer, const QAngle &angles )
{
	if ( s_VM.iLastFrame == gpGlobals->framecount )
		return;

	bool bReset = ( gpGlobals->framecount - s_VM.iLastFrame > 10 );
	s_VM.iLastFrame = gpGlobals->framecount;
	if ( bReset )
	{
		int iFrame = s_VM.iLastFrame;
		memset( &s_VM, 0, sizeof( s_VM ) );
		s_VM.iLastFrame = iFrame;
	}

	float flDt = clamp( gpGlobals->frametime, 0.0f, 0.1f );
	if ( flDt <= 0.0f )
		return;

	float flMotion = cl_survival_vm_motion.GetFloat();

	Vector vecVel = pPlayer->GetLocalVelocity();
	bool bOnGround = ( pPlayer->GetFlags() & FL_ONGROUND ) != 0;
	bool bDucking = ( pPlayer->GetFlags() & FL_DUCKING ) != 0;

	Vector vecFwd2D, vecRight2D;
	AngleVectors( QAngle( 0, angles[YAW], 0 ), &vecFwd2D, &vecRight2D, NULL );
	float flFwd = clamp( DotProduct( vecVel, vecFwd2D ) / 190.0f, -1.2f, 1.2f );
	float flSideMove = clamp( DotProduct( vecVel, vecRight2D ) / 190.0f, -1.2f, 1.2f );
	float flSprint = s_View.flSprintBlend;

	s_VM.flCrouch = ApproachExp( s_VM.flCrouch, bDucking ? 1.0f : 0.0f, 8.0f, flDt );
	s_VM.flWall = ApproachExp( s_VM.flWall, SurvivalVM_WallProximity( pPlayer, angles ), 10.0f, flDt );

	float tPos[3] = { 0, 0, 0 };
	float tAng[3] = { 0, 0, 0 };

	// Moving forward/back: the gun trails slightly behind you.
	tPos[0] -= flFwd * 0.6f;
	tAng[0] += flFwd * 0.6f;

	// Strafing: the gun lags opposite the movement and leans into it.
	tPos[1] -= flSideMove * 0.8f;
	tAng[2] += flSideMove * cl_survival_vm_strafe_tilt.GetFloat();
	tAng[1] += flSideMove * 1.2f;

	// Airborne: rising pushes the gun down, falling lets it float up.
	if ( !bOnGround )
	{
		float flZ = clamp( vecVel.z / 450.0f, -1.0f, 1.0f );
		tPos[2] -= flZ * 1.0f;
		tAng[0] += flZ * 2.5f;
	}

	// Crouch: tuck the gun in and down a touch, with a slight cant.
	tPos[2] -= s_VM.flCrouch * 0.6f;
	tPos[1] -= s_VM.flCrouch * 0.5f;
	tAng[2] -= s_VM.flCrouch * 3.0f;

	// Sprint: lower and angle the gun.
	tPos[2] -= flSprint * 0.8f;
	tPos[1] += flSprint * 0.4f;
	tAng[0] += flSprint * 6.0f;
	tAng[1] += flSprint * 8.0f;

	// Look sway: a firm grip. The gun trails a turn by a degree or so and
	// catches up quickly with no wobble (its own stiff, critically damped
	// spring below, separate from the bouncier movement springs).
	// The muzzle trails the turn: turning left swings it right, looking up
	// drops it. Applied about the grip (see ApplyViewModel), so the hands stay
	// put and the front of the gun does the lagging.
	float flSway = cl_survival_vm_sway.GetFloat();
	float flYawLag = clamp( s_View.flYawVel * 0.0075f, -5.0f, 5.0f ) * flSway;
	float flPitchLag = clamp( s_View.flPitchVel * 0.006f, -4.0f, 4.0f ) * flSway;
	SpringStep( s_VM.sway[0], s_VM.swayVel[0], -flPitchLag, 210.0f, 0.85f, flDt );
	SpringStep( s_VM.sway[1], s_VM.swayVel[1], -flYawLag, 210.0f, 0.85f, flDt );

	// Slide / mantle blend
	C_HL2MP_Player *pHL2MP = dynamic_cast<C_HL2MP_Player *>( pPlayer );
	bool bSliding = pHL2MP && pHL2MP->m_bSurvivalSliding;
	bool bMantling = pHL2MP && pHL2MP->m_flSurvivalMantleStart > 0.0f;
	s_VM.flSlide = ApproachExp( s_VM.flSlide, bSliding ? 1.0f : 0.0f, bSliding ? 12.0f : 7.0f, flDt );
	s_VM.flMantle = ApproachExp( s_VM.flMantle, bMantling ? 1.0f : 0.0f, bMantling ? 16.0f : 8.0f, flDt );

	// Wall run: which side the wall is on (+1 left, -1 right)
	float flWallSide = 0.0f;
	if ( pHL2MP && pHL2MP->m_bSurvivalWallRunning )
	{
		Vector vecRightFlat;
		AngleVectors( QAngle( 0, angles[YAW], 0 ), NULL, &vecRightFlat, NULL );
		flWallSide = DotProduct( pHL2MP->m_vecSurvivalWallNormal, vecRightFlat ) > 0.0f ? 1.0f : -1.0f;
	}
	s_VM.flWallRun = ApproachExp( s_VM.flWallRun, flWallSide, 9.0f, flDt );

	// Shove (right click): thrust the gun forward and swing it across.
	extern ConVar sv_survival_shove;
	bool bShove = ( pPlayer->m_nButtons & IN_ATTACK3 ) != 0 && sv_survival_shove.GetBool();
	if ( bShove && !s_VM.bLastShove && gpGlobals->curtime >= s_VM.flNextShove )
	{
		s_VM.flNextShove = gpGlobals->curtime + 0.7f;
		s_VM.posVel[0] += 75.0f;
		s_VM.posVel[1] -= 45.0f;
		s_VM.posVel[2] += 10.0f;
		s_VM.angVel[2] -= 280.0f;
		s_VM.angVel[1] += 110.0f;
		s_VM.angVel[0] += 40.0f;
	}
	s_VM.bLastShove = bShove;

	// Firing: every shot gets a slightly different kick so it doesn't look canned.
	C_BaseCombatWeapon *pWeapon = pPlayer->GetActiveWeapon();
	if ( pWeapon )
	{
		int iClip = pWeapon->Clip1();
		if ( s_VM.hLastWeapon.Get() != pWeapon )
		{
			s_VM.hLastWeapon = pWeapon;
		}
		else if ( iClip >= 0 && s_VM.iLastClip >= 0 && iClip < s_VM.iLastClip && cl_survival_vm_fire_kick.GetFloat() > 0.0f )
		{
			// Heavier, slower guns kick harder.
			float flWeight = clamp( pWeapon->GetFireRate() / 0.12f, 0.6f, 2.2f ) * cl_survival_vm_fire_kick.GetFloat();
			s_VM.angVel[0] -= RandomFloat( 18.0f, 34.0f ) * flWeight;	// muzzle climbs
			s_VM.angVel[1] += RandomFloat( -14.0f, 14.0f ) * flWeight;
			s_VM.angVel[2] += RandomFloat( -26.0f, 26.0f ) * flWeight;
			s_VM.posVel[0] -= RandomFloat( 10.0f, 18.0f ) * flWeight;	// pushes back into the shoulder
			s_VM.posVel[1] += RandomFloat( -3.0f, 3.0f ) * flWeight;
			s_VM.posVel[2] += RandomFloat( -2.0f, 4.0f ) * flWeight;
		}
		s_VM.iLastClip = iClip;
	}

	// Scale everything except the wall pose (which is about clipping, not feel).
	for ( int i = 0; i < 3; i++ )
	{
		tPos[i] *= flMotion;
		tAng[i] *= flMotion;
	}

	// Close to a wall: pull the gun back and raise it out of the way.
	float flWall = s_VM.flWall;
	tPos[0] -= flWall * 9.0f;
	tPos[2] -= flWall * 1.5f;
	tPos[1] -= flWall * 1.0f;
	tAng[0] -= flWall * 14.0f;
	tAng[1] += flWall * 10.0f;
	tAng[2] -= flWall * 12.0f;

	// Kicks from jumping and landing
	s_VM.posVel[2] += s_View.flVMImpulseUp * flMotion;
	s_VM.angVel[0] += s_View.flVMImpulsePitch * flMotion;
	s_View.flVMImpulseUp = 0.0f;
	s_View.flVMImpulsePitch = 0.0f;

	// Position springs are slightly bouncy so landings settle with a wobble.
	for ( int i = 0; i < 3; i++ )
	{
		SpringStep( s_VM.pos[i], s_VM.posVel[i], tPos[i], 130.0f, 0.65f, flDt );
		SpringStep( s_VM.ang[i], s_VM.angVel[i], tAng[i], 150.0f, 0.8f, flDt );
		s_VM.pos[i] = clamp( s_VM.pos[i], -12.0f, 12.0f );
		s_VM.ang[i] = clamp( s_VM.ang[i], -30.0f, 30.0f );
	}
}

//-----------------------------------------------------------------------------
// Rotate the viewmodel by delta while keeping a point in its local space
// (forward, right, up) fixed in the world.
//-----------------------------------------------------------------------------
static void RotateAboutPivot( Vector &origin, QAngle &angles, const QAngle &delta, const Vector &vecPivot )
{
	Vector f, r, u;
	AngleVectors( angles, &f, &r, &u );
	Vector vecPivotWorld = origin + f * vecPivot.x + r * vecPivot.y + u * vecPivot.z;

	angles += delta;
	AngleVectors( angles, &f, &r, &u );
	origin = vecPivotWorld - ( f * vecPivot.x + r * vecPivot.y + u * vecPivot.z );
}

//-----------------------------------------------------------------------------
void SurvivalViewBob_ApplyViewModel( C_BasePlayer *pPlayer, Vector &origin, QAngle &angles )
{
	if ( !pPlayer )
		return;

	UpdateViewState( pPlayer, pPlayer->EyeAngles() );
	UpdateViewModelState( pPlayer, pPlayer->EyeAngles() );

	Vector vecForward, vecRight, vecUp;
	AngleVectors( angles, &vecForward, &vecRight, &vecUp );

	// Spring-driven pose
	origin += vecForward * s_VM.pos[0] + vecRight * s_VM.pos[1] + vecUp * s_VM.pos[2];
	angles[PITCH] += s_VM.ang[0];
	angles[YAW] += s_VM.ang[1];
	angles[ROLL] += s_VM.ang[2];

	// Rotations about the grip: look sway, slide tilt, mantle dip. Rotating
	// about the hands (not the eye) keeps the hands planted and swings the
	// front of the gun.
	float flMotionScale = cl_survival_vm_motion.GetFloat();
	QAngle angPivot;
	angPivot[PITCH] = s_VM.sway[0] * flMotionScale + 4.0f * s_VM.flSlide + 22.0f * s_VM.flMantle;
	angPivot[YAW] = s_VM.sway[1] * flMotionScale - 6.0f * s_VM.flSlide;
	angPivot[ROLL] = -s_VM.sway[1] * 0.3f * flMotionScale + cl_survival_vm_slide_tilt.GetFloat() * s_VM.flSlide + 10.0f * s_VM.flMantle + 10.0f * s_VM.flWallRun;
	RotateAboutPivot( origin, angles, angPivot, Vector( 13.0f, 5.0f, -6.0f ) );

	// Gun buzzes a little with the ground while sliding.
	if ( s_VM.flSlide > 0.001f )
	{
		float t = gpGlobals->curtime;
		float flBuzz = s_VM.flSlide * cl_survival_slide_shake.GetFloat();
		angles[PITCH] += sinf( t * 53.0f ) * 0.35f * flBuzz;
		angles[YAW] += sinf( t * 41.0f + 0.7f ) * 0.25f * flBuzz;
	}

	// Slide and mantle also drop the gun a little.
	AngleVectors( angles, &vecForward, &vecRight, &vecUp );
	origin += vecUp * ( -1.2f * s_VM.flSlide - 3.0f * s_VM.flMantle );
	origin += vecRight * ( -1.5f * s_VM.flSlide );
	origin += vecForward * ( -2.0f * s_VM.flMantle );

	// Footstep bob: a small figure-8, damped near walls.
	float flBob = cl_survival_vm_bob.GetFloat() * s_View.flAmount * ( 1.0f - 0.7f * s_VM.flWall );
	float flSprint = s_View.flSprintBlend;
	float flVert = s_View.flVertical * Lerp( flSprint, 0.18f, 0.45f ) * flBob;
	float flSide = s_View.flSide * Lerp( flSprint, 0.3f, 0.65f ) * flBob;
	origin += vecUp * flVert;
	origin += vecRight * flSide;
	angles[ROLL] += s_View.flSide * Lerp( flSprint, 0.3f, 0.8f ) * flBob;
	angles[PITCH] -= s_View.flVertical * Lerp( flSprint, 0.15f, 0.5f ) * flBob;

	// Idle breathing: a slow drift that fades out as you start moving.
	float flBreath = ( 1.0f - clamp( s_View.flAmount, 0.0f, 1.0f ) ) * cl_survival_vm_motion.GetFloat();
	float t = gpGlobals->curtime;
	origin += vecUp * ( sinf( t * 1.5f ) * 0.10f * flBreath );
	angles[PITCH] += sinf( t * 1.5f + 0.7f ) * 0.25f * flBreath;
	angles[YAW] += sinf( t * 0.75f ) * 0.15f * flBreath;
}
