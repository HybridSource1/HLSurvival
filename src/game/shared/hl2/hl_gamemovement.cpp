//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: Special handling for hl2 usable ladders
//
//=============================================================================//
#include "cbase.h"
#include "hl_gamemovement.h"
#include "in_buttons.h"
#include "utlrbtree.h"
#include "hl2_shareddefs.h"
#ifdef HLSURVIVAL
#include "survival_movement.h"
#endif

#ifdef HL2MP
#ifdef CLIENT_DLL
#include "hl2mp/c_hl2mp_player.h"
#else
#include "hl2mp/hl2mp_player.h"
#endif
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#ifdef HLSURVIVAL
ConVar sv_survival_slide( "sv_survival_slide", "1", FCVAR_REPLICATED | FCVAR_NOTIFY, "Crouch while sprinting to slide." );
ConVar sv_survival_slide_minspeed( "sv_survival_slide_minspeed", "170", FCVAR_REPLICATED, "Speed needed to start a slide." );
ConVar sv_survival_slide_endspeed( "sv_survival_slide_endspeed", "120", FCVAR_REPLICATED, "A slide ends below this speed." );
ConVar sv_survival_slide_boost( "sv_survival_slide_boost", "130", FCVAR_REPLICATED, "Speed added when a slide starts." );
ConVar sv_survival_slide_maxspeed( "sv_survival_slide_maxspeed", "480", FCVAR_REPLICATED, "Speed cap for the slide boost." );
ConVar sv_survival_slide_friction( "sv_survival_slide_friction", "0.12", FCVAR_REPLICATED, "Ground friction scale while sliding." );
ConVar sv_survival_slide_maxtime( "sv_survival_slide_maxtime", "1.5", FCVAR_REPLICATED, "Longest a slide can last, in seconds." );
ConVar sv_survival_slide_cooldown( "sv_survival_slide_cooldown", "0.45", FCVAR_REPLICATED, "Delay before you can slide again." );
ConVar sv_survival_mantle( "sv_survival_mantle", "1", FCVAR_REPLICATED | FCVAR_NOTIFY, "Hold jump into a ledge to climb onto it." );
ConVar sv_survival_mantle_height( "sv_survival_mantle_height", "76", FCVAR_REPLICATED, "Highest ledge (above your feet) you can mantle." );
ConVar sv_survival_mantle_time_scale( "sv_survival_mantle_time_scale", "1.0", FCVAR_REPLICATED, "Mantle duration scale." );
ConVar sv_survival_doublejump_speed( "sv_survival_doublejump_speed", "250", FCVAR_REPLICATED, "Upward speed of the double jump." );
ConVar sv_survival_doublejump_minspeed( "sv_survival_doublejump_minspeed", "200", FCVAR_REPLICATED, "Horizontal speed the double jump gives you toward where you're steering." );
ConVar sv_survival_wallrun_speed( "sv_survival_wallrun_speed", "360", FCVAR_REPLICATED, "Speed along the wall while wall running." );
ConVar sv_survival_wallrun_time( "sv_survival_wallrun_time", "3.0", FCVAR_REPLICATED, "Longest wall run, in seconds." );
ConVar sv_survival_wallrun_minspeed( "sv_survival_wallrun_minspeed", "110", FCVAR_REPLICATED, "Speed needed to start a wall run." );
ConVar sv_survival_wallrun_jump( "sv_survival_wallrun_jump", "270", FCVAR_REPLICATED, "Upward speed of a jump off a wall." );
ConVar sv_survival_wallrun_push( "sv_survival_wallrun_push", "260", FCVAR_REPLICATED, "Speed away from the wall when jumping off it." );
ConVar sv_survival_move_debug( "sv_survival_move_debug", "0", FCVAR_REPLICATED, "Print slide / wall run / mantle events (server console)." );
ConVar sv_survival_wallrun_reach( "sv_survival_wallrun_reach", "34", FCVAR_REPLICATED, "How far from a wall you can be to latch on." );
ConVar sv_survival_wallrun_everyone( "sv_survival_wallrun_everyone", "0", FCVAR_REPLICATED | FCVAR_CHEAT, "Give everyone wall running without the perk (testing)." );
ConVar sv_survival_doublejump_everyone( "sv_survival_doublejump_everyone", "0", FCVAR_REPLICATED | FCVAR_CHEAT, "Give everyone double jump without the perk (testing)." );
#endif

static ConVar sv_autoladderdismount( "sv_autoladderdismount", "1", FCVAR_REPLICATED, "Automatically dismount from ladders when you reach the end (don't have to +USE)." );
static ConVar sv_ladderautomountdot( "sv_ladderautomountdot", "0.4", FCVAR_REPLICATED, "When auto-mounting a ladder by looking up its axis, this is the tolerance for looking now directly along the ladder axis." );

static ConVar sv_ladder_useonly( "sv_ladder_useonly", "0", FCVAR_REPLICATED, "If set, ladders can only be mounted by pressing +USE" );

#define USE_DISMOUNT_SPEED 100

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CHL2GameMovement::CHL2GameMovement()
{
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : type - 
// Output : int
//-----------------------------------------------------------------------------
int CHL2GameMovement::GetCheckInterval( IntervalType_t type )
{
	// HL2 ladders need to check every frame!!!
	if ( type == LADDER )
		return 1;

	return BaseClass::GetCheckInterval( type );
}

//-----------------------------------------------------------------------------
// Purpose: 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CHL2GameMovement::IsForceMoveActive()
{
	LadderMove_t *lm = GetLadderMove();
	return lm->m_bForceLadderMove;
}

//-----------------------------------------------------------------------------
// Purpose: Debounce the USE button
//-----------------------------------------------------------------------------
void CHL2GameMovement::SwallowUseKey()
{
	mv->m_nOldButtons |= IN_USE;
	player->m_afButtonPressed &= ~IN_USE;

	GetHL2Player()->m_bPlayUseDenySound = false;
}

#if !defined( CLIENT_DLL )
// This is a simple helper class to reserver a player sized hull at a spot, owned by the current player so that nothing
//  can move into this spot and cause us to get stuck when we get there
class CReservePlayerSpot : public CBaseEntity
{
	DECLARE_CLASS( CReservePlayerSpot, CBaseEntity )
public:
	static CReservePlayerSpot *ReserveSpot( CBasePlayer *owner, const Vector& org, const Vector& mins, const Vector& maxs, bool& validspot );

	virtual void Spawn();
};

CReservePlayerSpot *CReservePlayerSpot::ReserveSpot( 
	CBasePlayer *owner, const Vector& org, const Vector& mins, const Vector& maxs, bool& validspot )
{
	CReservePlayerSpot *spot = ( CReservePlayerSpot * )CreateEntityByName( "reserved_spot" );
	Assert( spot );

	spot->SetAbsOrigin( org );
	UTIL_SetSize( spot, mins, maxs );
	spot->SetOwnerEntity( owner );
	spot->Spawn();

	// See if spot is valid
	trace_t tr;
	UTIL_TraceHull(
		org, 
		org, 
		mins,
		maxs,
		MASK_PLAYERSOLID,
		owner,
		COLLISION_GROUP_PLAYER_MOVEMENT,
		&tr );

	validspot = !tr.startsolid;

	if ( !validspot )
	{
		Vector org2 = org + Vector( 0, 0, 1 );

		// See if spot is valid
		trace_t tr;
		UTIL_TraceHull(
			org2, 
			org2, 
			mins,
			maxs,
			MASK_PLAYERSOLID,
			owner,
			COLLISION_GROUP_PLAYER_MOVEMENT,
			&tr );
		validspot = !tr.startsolid;
	}

	return spot;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CReservePlayerSpot::Spawn()
{
	BaseClass::Spawn();

	SetSolid( SOLID_BBOX );
	SetMoveType( MOVETYPE_NONE );
	// Make entity invisible
	AddEffects( EF_NODRAW );
}

LINK_ENTITY_TO_CLASS( reserved_spot, CReservePlayerSpot );

#endif
//-----------------------------------------------------------------------------
// Purpose: 
// Input  : mounting - 
//			transit_speed - 
//			goalpos - 
//			*ladder - 
//-----------------------------------------------------------------------------
void CHL2GameMovement::StartForcedMove( bool mounting, float transit_speed, const Vector& goalpos, CFuncLadder *ladder )
{
	LadderMove_t* lm = GetLadderMove();
	Assert( lm );
	// Already active, just ignore
	if ( lm->m_bForceLadderMove )
	{
		return;
	}

	if ( ladder )
	{
		ladder->PlayerGotOn( GetHL2Player() );

		// If the Ladder only wants to be there for automount checking, abort now
		if ( ladder->DontGetOnLadder() )
			return;
	}
		
#if !defined( CLIENT_DLL )
	// Reserve goal slot here
	bool valid = false;
	lm->m_hReservedSpot = CReservePlayerSpot::ReserveSpot( 
		player, 
		goalpos, 
		GetPlayerMins( ( player->GetFlags() & FL_DUCKING ) ? true : false ), 
		GetPlayerMaxs( ( player->GetFlags() & FL_DUCKING ) ? true : false ), 
		valid );
	if ( !valid )
	{
		// FIXME:  Play a deny sound?
		if ( lm->m_hReservedSpot )
		{
			UTIL_Remove( lm->m_hReservedSpot );
			lm->m_hReservedSpot = NULL;
		}
		return;
	}
#endif

	// Use current player origin as start and new origin as dest
	lm->m_vecGoalPosition	= goalpos;
	lm->m_vecStartPosition	= mv->GetAbsOrigin();

	// Figure out how long it will take to make the gap based on transit_speed
	Vector delta = lm->m_vecGoalPosition - lm->m_vecStartPosition;

	float distance = delta.Length();
	
	Assert( transit_speed > 0.001f );

	// Compute time required to move that distance
	float transit_time = distance / transit_speed;
	if ( transit_time < 0.001f )
	{
		transit_time = 0.001f;
	}

	lm->m_bForceLadderMove	= true;
	lm->m_bForceMount		= mounting;

	lm->m_flStartTime		= gpGlobals->curtime;
	lm->m_flArrivalTime		= lm->m_flStartTime + transit_time;

	lm->m_hForceLadder		= ladder;

	// Don't get stuck during this traversal since we'll just be slamming the player origin
	player->SetMoveType( MOVETYPE_NONE );
	player->SetMoveCollide( MOVECOLLIDE_DEFAULT );
	player->SetSolid( SOLID_NONE );
	SetLadder( ladder );

	// Debounce the use key
	SwallowUseKey();
}

//-----------------------------------------------------------------------------
// Purpose: Returns false when finished
//-----------------------------------------------------------------------------
bool CHL2GameMovement::ContinueForcedMove()
{
	LadderMove_t* lm = GetLadderMove();
	Assert( lm );
	Assert( lm->m_bForceLadderMove );

	// Suppress regular motion
	mv->m_flForwardMove = 0.0f;
	mv->m_flSideMove = 0.0f;
	mv->m_flUpMove = 0.0f;

	// How far along are we
	float frac = ( gpGlobals->curtime - lm->m_flStartTime ) / ( lm->m_flArrivalTime - lm->m_flStartTime );
	if ( frac > 1.0f )
	{
		lm->m_bForceLadderMove = false;
#if !defined( CLIENT_DLL )
		// Remove "reservation entity"
		if ( lm->m_hReservedSpot )
		{
			UTIL_Remove( lm->m_hReservedSpot );
			lm->m_hReservedSpot = NULL;
		}
#endif
	}

	frac = clamp( frac, 0.0f, 1.0f );

	// Move origin part of the way
	Vector delta = lm->m_vecGoalPosition - lm->m_vecStartPosition;

	// Compute interpolated position
	Vector org;
	VectorMA( lm->m_vecStartPosition, frac, delta, org );
	mv->SetAbsOrigin( org );

	// If finished moving, reset player to correct movetype (or put them on the ladder)
	if ( !lm->m_bForceLadderMove )
	{
		player->SetSolid( SOLID_BBOX );
		player->SetMoveType( MOVETYPE_WALK );

		if ( lm->m_bForceMount && lm->m_hForceLadder != NULL )
		{
			player->SetMoveType( MOVETYPE_LADDER );
			SetLadder( lm->m_hForceLadder );
		}

		// Zero out any velocity
		mv->m_vecVelocity.Init();
	}

	// Stil active
	return lm->m_bForceLadderMove;
}

//-----------------------------------------------------------------------------
// Purpose: Returns true if the player is on a ladder
// Input  : &trace - ignored
//-----------------------------------------------------------------------------
bool CHL2GameMovement::OnLadder( trace_t &trace )
{
	return ( GetLadder() != NULL ) ? true : false;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : ladders - 
//			maxdist - 
//			**ppLadder - 
//			ladderOrigin - 
//-----------------------------------------------------------------------------
void CHL2GameMovement::Findladder( float maxdist, CFuncLadder **ppLadder, Vector& ladderOrigin, const CFuncLadder *skipLadder )
{
	CFuncLadder *bestLadder = NULL;
	float bestDist = MAX_COORD_INTEGER;
	Vector bestOrigin;

	bestOrigin.Init();

	float maxdistSqr = maxdist * maxdist;


	int c = CFuncLadder::GetLadderCount();
	for ( int i = 0 ; i < c; i++ )
	{
		CFuncLadder *ladder = CFuncLadder::GetLadder( i );

		if ( !ladder->IsEnabled() )
			continue;

		if ( skipLadder && ladder == skipLadder )
			continue;

		Vector topPosition;
		Vector bottomPosition;

		ladder->GetTopPosition( topPosition );
		ladder->GetBottomPosition( bottomPosition );

		Vector closest;
		CalcClosestPointOnLineSegment( mv->GetAbsOrigin(), bottomPosition, topPosition, closest, NULL );

		float distSqr = ( closest - mv->GetAbsOrigin() ).LengthSqr();

		// Too far away
		if ( distSqr > maxdistSqr )
		{
			continue;
		}

		// Need to trace to see if it's clear
		trace_t tr;

		UTIL_TraceLine( mv->GetAbsOrigin(), closest, 
			MASK_PLAYERSOLID,
			player,
			COLLISION_GROUP_NONE,
			&tr );

		if ( tr.fraction != 1.0f &&
			 tr.m_pEnt &&
			 tr.m_pEnt != ladder )
		{
			// Try a trace stepped up from the ground a bit, in case there's something at ground level blocking us.
			float sizez = GetPlayerMaxs().z - GetPlayerMins().z;

			UTIL_TraceLine( mv->GetAbsOrigin() + Vector( 0, 0, sizez * 0.5f ), closest, 
				MASK_PLAYERSOLID,
				player,
				COLLISION_GROUP_NONE,
				&tr );

			if ( tr.fraction != 1.0f &&
				 tr.m_pEnt &&
				 tr.m_pEnt != ladder &&
				 !tr.m_pEnt->IsSolidFlagSet( FSOLID_TRIGGER ) )
			{
				continue;
			}
		}

		// See if this is the best one so far
		if ( distSqr < bestDist )
		{
			bestDist = distSqr;
			bestLadder = ladder;
			bestOrigin = closest;
		}
	}

	// Return best ladder spot
	*ppLadder = bestLadder;
	ladderOrigin = bestOrigin;

}

static bool NearbyDismountLessFunc( const NearbyDismount_t& lhs, const NearbyDismount_t& rhs )
{
	return lhs.distSqr < rhs.distSqr;
}

void CHL2GameMovement::GetSortedDismountNodeList( const Vector &org, float radius, CFuncLadder *ladder, CUtlRBTree< NearbyDismount_t, int >& list )
{
	float radiusSqr = radius * radius;

	int i;
	int c = ladder->GetDismountCount();
	for ( i = 0; i < c; i++ )
	{
		CInfoLadderDismount *spot = ladder->GetDismount( i );
		if ( !spot )
			continue;

		float distSqr = ( spot->GetAbsOrigin() - org ).LengthSqr();
		if ( distSqr > radiusSqr )
			continue;

		NearbyDismount_t nd;
		nd.dismount = spot;
		nd.distSqr = distSqr;

		list.Insert( nd );
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//			*ladder - 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CHL2GameMovement::ExitLadderViaDismountNode( CFuncLadder *ladder, bool strict, bool useAlternate )
{
	// Find the best ladder exit node
	float bestDot = -99999.0f;
	float bestDistance = 99999.0f;
	Vector bestDest;
	bool found = false;

	// For 'alternate' dismount
	bool foundAlternate = false;
	Vector alternateDest;
	float alternateDist = 99999.0f;

	CUtlRBTree< NearbyDismount_t, int >	nearbyDismounts( 0, 0, NearbyDismountLessFunc );

	GetSortedDismountNodeList( mv->GetAbsOrigin(), 100.0f, ladder, nearbyDismounts );

	int i;

	for ( i = nearbyDismounts.FirstInorder(); i != nearbyDismounts.InvalidIndex() ; i = nearbyDismounts.NextInorder( i ) )
	{
		CInfoLadderDismount *spot = nearbyDismounts[ i ].dismount;
		if ( !spot )
		{
			Assert( !"What happened to the spot!!!" );
			continue;
		}

		// See if it's valid to put the player there...
		Vector org = spot->GetAbsOrigin() + Vector( 0, 0, 1 );

		trace_t tr;
		UTIL_TraceHull(
			org, 
			org, 
			GetPlayerMins( ( player->GetFlags() & FL_DUCKING ) ? true : false ),
			GetPlayerMaxs( ( player->GetFlags() & FL_DUCKING ) ? true : false ),
			MASK_PLAYERSOLID,
			player,
			COLLISION_GROUP_PLAYER_MOVEMENT,
			&tr );

		// Nope...
		if ( tr.startsolid )
		{
			continue;
		}

		// Find the best dot product
		Vector vecToSpot = org - ( mv->GetAbsOrigin() + player->GetViewOffset() );
		vecToSpot.z = 0.0f;
		float d = VectorNormalize( vecToSpot );

		float dot = vecToSpot.Dot( m_vecForward );

		// We're not facing at it...ignore
		if ( dot < 0.5f )
		{
			if( useAlternate && d < alternateDist )
			{
				alternateDest = org;
				alternateDist = d;
				foundAlternate = true;
			}

			continue;
		}

		if ( dot > bestDot )
		{
			bestDest = org;
			bestDistance = d;
			bestDot = dot;
			found = true;
		}
	}

	if ( found )
	{
		// Require a more specific 
		if ( strict && 
			( ( bestDot < 0.7f ) || ( bestDistance > 40.0f ) ) )
		{
			return false;
		}

		StartForcedMove( false, this->MaxSpeed(), bestDest, NULL );
		return true;
	}

	if( useAlternate )
	{
		// Desperate. Don't refuse to let a person off of a ladder if it can be helped. Use the
		// alternate dismount if there is one.
		if( foundAlternate && alternateDist <= 60.0f )
		{
			StartForcedMove( false, this->MaxSpeed(), alternateDest, NULL );
			return true;
		}
	}

	return false;
}

void CHL2GameMovement::ProcessMovement( CBasePlayer *pPlayer, CMoveData *pMove )
{
	BaseClass::ProcessMovement( pPlayer, pMove );
}

void CHL2GameMovement::CheckParameters( void )
{
#ifdef HLSURVIVAL
	// Downed players crawl: forced crouch, no sprint or jump.
	bool bDowned = Survival_IsPlayerDowned( player );
	if ( bDowned )
	{
		mv->m_nButtons &= ~( IN_SPEED | IN_JUMP | IN_WALK );
		mv->m_nButtons |= IN_DUCK;
	}
#endif

#if defined( HL2_DLL ) || defined( HL2_CLIENT_DLL )
	// Handle speed changes here so they are predicted correctly.
#ifdef HL2MP
	CHL2MP_Player* pHL2Player = static_cast< CHL2MP_Player* >( player );
#else
	CHL2_Player* pHL2Player = static_cast< CHL2_Player* >( player );
#endif
	pHL2Player->HandleSpeedChanges( mv );
#endif

#ifdef HLSURVIVAL
	if ( bDowned )
	{
		// Downed players are always ducked, and ducking scales speed by
		// 1/3 (CGameMovement::HandleDuckingSpeedCrop), so divide it back out to get the crawl speed.
		mv->m_flClientMaxSpeed = MIN( mv->m_flClientMaxSpeed, sv_survival_downed_speed.GetFloat() / 0.33333333f );
	}
#endif

	BaseClass::CheckParameters();
}

#ifdef HLSURVIVAL
//-----------------------------------------------------------------------------
// Ground acceleration with weight: slower to get going from a standstill and a
// short slowdown when reversing direction. Top speed is unchanged.
//-----------------------------------------------------------------------------
void CHL2GameMovement::Accelerate( Vector& wishdir, float wishspeed, float accel )
{
	if ( player->GetGroundEntity() != NULL && wishspeed > 1.0f && !player->pl.deadflag )
	{
		Vector vecVel2D( mv->m_vecVelocity.x, mv->m_vecVelocity.y, 0.0f );
		float flSpeed = vecVel2D.Length();

		// Ease in from a standstill.
		float flFullAccelSpeed = MAX( 1.0f, wishspeed * sv_survival_move_start_speed.GetFloat() );
		float flFrac = clamp( flSpeed / flFullAccelSpeed, 0.0f, 1.0f );
		accel *= Lerp( flFrac, sv_survival_move_start_accel.GetFloat(), 1.0f );

		// Bleed off speed while pushing against the current direction of travel.
		float flTurnSlowdown = sv_survival_move_turn_slowdown.GetFloat();
		if ( flSpeed > 1.0f && flTurnSlowdown > 0.0f )
		{
			vecVel2D /= flSpeed;
			float flDot = DotProduct( vecVel2D, wishdir );
			if ( flDot < 0.0f )
			{
				float flDrop = flSpeed * flTurnSlowdown * -flDot * gpGlobals->frametime;
				float flNewSpeed = MAX( 0.0f, flSpeed - flDrop );
				float flScale = flNewSpeed / flSpeed;
				mv->m_vecVelocity.x *= flScale;
				mv->m_vecVelocity.y *= flScale;
			}
		}
	}

	BaseClass::Accelerate( wishdir, wishspeed, accel );
}

//-----------------------------------------------------------------------------
// Less steering in the air than HL2.
//-----------------------------------------------------------------------------
void CHL2GameMovement::AirAccelerate( Vector& wishdir, float wishspeed, float accel )
{
	BaseClass::AirAccelerate( wishdir, wishspeed, sv_survival_move_airaccelerate.GetFloat() );
}

//-----------------------------------------------------------------------------
// No bunny hopping: HL2's jump adds forward speed; clamp horizontal speed on takeoff.
//-----------------------------------------------------------------------------
bool CHL2GameMovement::CheckJumpButton( void )
{
	if ( SurvivalTryDoubleJump() )
		return true;

	CHL2MP_Player *pSurvivor = static_cast< CHL2MP_Player * >( player );
	bool bWasSliding = pSurvivor->m_bSurvivalSliding;

	if ( !BaseClass::CheckJumpButton() )
		return false;

	if ( bWasSliding )
	{
		// Jumping out of a slide keeps the momentum (that's the point of it).
		pSurvivor->m_bSurvivalSliding = false;
		pSurvivor->m_flSurvivalSlideNext = gpGlobals->curtime + sv_survival_slide_cooldown.GetFloat();
		return true;
	}

	float flCap = sv_survival_move_jump_speedcap.GetFloat();
	if ( flCap > 0.0f )
	{
		float flBase = ( mv->m_flClientMaxSpeed > 0.0f ) ? mv->m_flClientMaxSpeed : mv->m_flMaxSpeed;
		float flMax = MAX( 1.0f, flBase ) * flCap;
		Vector vecVel2D( mv->m_vecVelocity.x, mv->m_vecVelocity.y, 0.0f );
		float flSpeed = vecVel2D.Length();
		if ( flSpeed > flMax )
		{
			float flScale = flMax / flSpeed;
			mv->m_vecVelocity.x *= flScale;
			mv->m_vecVelocity.y *= flScale;
		}
	}

	return true;
}

static void SurvivalMoveDebug( const char *pszFmt, float flValue )
{
#ifdef GAME_DLL
	if ( sv_survival_move_debug.GetBool() )
		Msg( pszFmt, flValue );
#endif
}

//=============================================================================
// Slide (Titanfall 2 style): crouch while sprinting. Low friction, no
// acceleration, ends when you stand, slow down, leave the ground or time out.
//=============================================================================
void CHL2GameMovement::SurvivalUpdateSlide( void )
{
	CHL2MP_Player *p = static_cast< CHL2MP_Player * >( player );
	bool bOnGround = player->GetGroundEntity() != NULL;
	Vector vecVel2D( mv->m_vecVelocity.x, mv->m_vecVelocity.y, 0.0f );
	float flSpeed = vecVel2D.Length();

	if ( p->m_bSurvivalSliding )
	{
		bool bEnd = !( mv->m_nButtons & IN_DUCK ) || !bOnGround || flSpeed < sv_survival_slide_endspeed.GetFloat() ||
			gpGlobals->curtime - p->m_flSurvivalSlideStart > sv_survival_slide_maxtime.GetFloat() ||
			Survival_IsPlayerDowned( player ) || player->GetWaterLevel() >= WL_Waist;
		if ( bEnd )
		{
			p->m_bSurvivalSliding = false;
			p->m_flSurvivalSlideNext = gpGlobals->curtime + sv_survival_slide_cooldown.GetFloat();
			SurvivalMoveDebug( "[Move] slide end, speed %.0f\n", flSpeed );
		}
		return;
	}

	if ( !sv_survival_slide.GetBool() || !bOnGround )
		return;
	if ( !( mv->m_nButtons & IN_DUCK ) || ( mv->m_nOldButtons & IN_DUCK ) )
		return;	// needs a fresh crouch press
	if ( flSpeed < sv_survival_slide_minspeed.GetFloat() || gpGlobals->curtime < p->m_flSurvivalSlideNext )
	{
		SurvivalMoveDebug( "[Move] crouch pressed, no slide (speed %.0f too low or on cooldown)\n", flSpeed );
		return;
	}
	if ( Survival_IsPlayerDowned( player ) || player->GetWaterLevel() >= WL_Waist || player->GetMoveType() != MOVETYPE_WALK )
		return;

	// Kick off with a small boost along the direction of travel.
	vecVel2D /= flSpeed;
	float flNewSpeed = MIN( flSpeed + sv_survival_slide_boost.GetFloat(), sv_survival_slide_maxspeed.GetFloat() );
	flNewSpeed = MAX( flNewSpeed, flSpeed );
	mv->m_vecVelocity.x = vecVel2D.x * flNewSpeed;
	mv->m_vecVelocity.y = vecVel2D.y * flNewSpeed;

	p->m_bSurvivalSliding = true;
	p->m_flSurvivalSlideStart = gpGlobals->curtime;
	SurvivalMoveDebug( "[Move] slide start, speed %.0f\n", flNewSpeed );
	MoveHelper()->StartSound( mv->GetAbsOrigin(), "Player.SurvivalSlide" );
}

//=============================================================================
// Mantle: hold jump while moving into a ledge up to about chest-to-head height
// and the player pulls up onto it. The move is scripted (up, then over).
//=============================================================================
bool CHL2GameMovement::SurvivalTryStartMantle( void )
{
	CHL2MP_Player *p = static_cast< CHL2MP_Player * >( player );
	if ( !sv_survival_mantle.GetBool() || p->m_flSurvivalMantleStart > 0.0f )
		return false;
	if ( !( mv->m_nButtons & IN_JUMP ) || mv->m_flForwardMove <= 0.0f )
		return false;
	if ( player->GetMoveType() != MOVETYPE_WALK || player->GetWaterLevel() >= WL_Waist || Survival_IsPlayerDowned( player ) )
		return false;

	bool bOnGround = player->GetGroundEntity() != NULL;

	Vector vecForward( cosf( DEG2RAD( mv->m_vecViewAngles[YAW] ) ), sinf( DEG2RAD( mv->m_vecViewAngles[YAW] ) ), 0.0f );
	Vector vecOrigin = mv->GetAbsOrigin();
	unsigned int fMask = PlayerSolidMask();

	// 1) A wall right in front of us
	trace_t trWall;
	TracePlayerBBox( vecOrigin, vecOrigin + vecForward * 20.0f, fMask, COLLISION_GROUP_PLAYER_MOVEMENT, trWall );
	if ( trWall.startsolid || trWall.fraction >= 1.0f )
		return false;
	if ( DotProduct( trWall.plane.normal, vecForward ) > -0.5f || fabsf( trWall.plane.normal.z ) > 0.3f )
		return false;
	float flWallDist = 20.0f * trWall.fraction;

	// 2) Room to rise straight up to the highest ledge we can grab
	float flMaxHeight = sv_survival_mantle_height.GetFloat();
	Vector vecUp( vecOrigin.x, vecOrigin.y, vecOrigin.z + flMaxHeight + 1.0f );
	trace_t trUp;
	TracePlayerBBox( vecOrigin, vecUp, fMask, COLLISION_GROUP_PLAYER_MOVEMENT, trUp );
	float flClearHeight = trUp.startsolid ? 0.0f : ( trUp.endpos.z - vecOrigin.z );

	// 3) The ledge surface, found from above
	Vector vecTop = vecOrigin + vecForward * ( flWallDist + 18.0f );
	vecTop.z = vecOrigin.z + flMaxHeight + 1.0f;
	trace_t trDown;
	TracePlayerBBox( vecTop, Vector( vecTop.x, vecTop.y, vecOrigin.z + 1.0f ), fMask, COLLISION_GROUP_PLAYER_MOVEMENT, trDown );
	if ( trDown.startsolid || trDown.fraction >= 1.0f || trDown.plane.normal.z < 0.7f )
		return false;

	float flHeight = trDown.endpos.z - vecOrigin.z;
	float flMinHeight = bOnGround ? player->GetStepSize() + 6.0f : 6.0f;
	if ( flHeight < flMinHeight || flHeight > flMaxHeight || flHeight > flClearHeight - 1.0f )
		return false;

	// 4) Clear path over the lip
	Vector vecLift( vecOrigin.x, vecOrigin.y, trDown.endpos.z + 1.0f );
	Vector vecLand = trDown.endpos + Vector( 0, 0, 1.0f );
	trace_t trOver;
	TracePlayerBBox( vecLift, vecLand, fMask, COLLISION_GROUP_PLAYER_MOVEMENT, trOver );
	if ( trOver.startsolid || trOver.fraction < 1.0f )
		return false;

	p->m_flSurvivalMantleStart = gpGlobals->curtime;
	p->m_flSurvivalMantleDuration = clamp( 0.18f + flHeight * 0.0035f, 0.22f, 0.5f ) * sv_survival_mantle_time_scale.GetFloat();
	p->m_vecSurvivalMantleFrom = vecOrigin;
	p->m_vecSurvivalMantleTo = vecLand;
	p->m_bSurvivalSliding = false;
	mv->m_vecVelocity.Init();
	MoveHelper()->StartSound( vecOrigin, "Player.SurvivalMantle" );
	return true;
}

bool CHL2GameMovement::SurvivalMantleMove( void )
{
	CHL2MP_Player *p = static_cast< CHL2MP_Player * >( player );
	if ( p->m_flSurvivalMantleStart <= 0.0f )
		return false;

	if ( !player->IsAlive() || Survival_IsPlayerDowned( player ) || player->GetMoveType() != MOVETYPE_WALK )
	{
		p->m_flSurvivalMantleStart = 0.0f;
		return false;
	}

	float flDuration = MAX( 0.05f, p->m_flSurvivalMantleDuration );
	float t = ( gpGlobals->curtime - p->m_flSurvivalMantleStart ) / flDuration;
	Vector vecFrom = p->m_vecSurvivalMantleFrom;
	Vector vecTo = p->m_vecSurvivalMantleTo;

	if ( t >= 1.0f || t < 0.0f )
	{
		// Done: put them on the ledge with a little forward carry.
		mv->SetAbsOrigin( vecTo );
		Vector vecDir( vecTo.x - vecFrom.x, vecTo.y - vecFrom.y, 0.0f );
		VectorNormalize( vecDir );
		mv->m_vecVelocity = vecDir * 120.0f;
		p->m_flSurvivalMantleStart = 0.0f;
		mv->m_nOldButtons |= IN_JUMP;	// don't jump the moment we land
		CategorizePosition();
		return true;
	}

	// Rise for the first 60%, then pull over the lip.
	const float flRise = 0.6f;
	Vector vecPos;
	if ( t < flRise )
	{
		float u = t / flRise;
		u = 1.0f - ( 1.0f - u ) * ( 1.0f - u );	// ease out
		vecPos.Init( vecFrom.x, vecFrom.y, Lerp( u, vecFrom.z, vecTo.z ) );
	}
	else
	{
		float u = ( t - flRise ) / ( 1.0f - flRise );
		u = u * u * ( 3.0f - 2.0f * u );
		vecPos.Init( Lerp( u, vecFrom.x, vecTo.x ), Lerp( u, vecFrom.y, vecTo.y ), vecTo.z );
	}

	mv->SetAbsOrigin( vecPos );
	mv->m_vecVelocity.Init();
	mv->m_nOldButtons |= IN_JUMP;
	SetGroundEntity( NULL );
	return true;
}

//=============================================================================
// Double jump (perk): one extra jump in the air that also redirects you
// toward the direction you're holding.
//=============================================================================
bool CHL2GameMovement::SurvivalTryDoubleJump( void )
{
	CHL2MP_Player *p = static_cast< CHL2MP_Player * >( player );
	if ( player->GetGroundEntity() != NULL || ( mv->m_nOldButtons & IN_JUMP ) || p->m_bSurvivalDoubleJumped )
		return false;
	if ( !Survival_PlayerHasPerk( player, SURVIVAL_PERK_DOUBLE_JUMP ) && !sv_survival_doublejump_everyone.GetBool() )
		return false;
	if ( player->GetMoveType() != MOVETYPE_WALK || player->GetWaterLevel() >= WL_Waist || Survival_IsPlayerDowned( player ) || p->m_flSurvivalMantleStart > 0.0f )
		return false;
	if ( player->pl.deadflag )
		return false;

	Vector vecForward, vecRight;
	AngleVectors( QAngle( 0, mv->m_vecViewAngles[YAW], 0 ), &vecForward, &vecRight, NULL );
	Vector vecWish = vecForward * mv->m_flForwardMove + vecRight * mv->m_flSideMove;
	vecWish.z = 0.0f;
	float flWish = VectorNormalize( vecWish );

	if ( flWish > 1.0f )
	{
		Vector vecVel2D( mv->m_vecVelocity.x, mv->m_vecVelocity.y, 0.0f );
		float flSpeed = MAX( vecVel2D.Length(), sv_survival_doublejump_minspeed.GetFloat() );
		mv->m_vecVelocity.x = vecWish.x * flSpeed;
		mv->m_vecVelocity.y = vecWish.y * flSpeed;
	}
	mv->m_vecVelocity.z = sv_survival_doublejump_speed.GetFloat();

	p->m_bSurvivalDoubleJumped = true;
	mv->m_nOldButtons |= IN_JUMP;
	MoveHelper()->StartSound( mv->GetAbsOrigin(), "Player.SurvivalDoubleJump" );
	return true;
}

//=============================================================================
// Wall running (perk, Titanfall 2 style): jump at a wall at speed while
// holding forward and you run along it with almost no gravity for a moment.
// Jump to kick off (away and up); the double jump is refreshed.
//=============================================================================
bool CHL2GameMovement::SurvivalFindWall( const Vector &vecOrigin, const Vector &vecDir, Vector *pNormal, trace_t *pTrace )
{
	trace_t tr;
	TracePlayerBBox( vecOrigin, vecOrigin + vecDir * sv_survival_wallrun_reach.GetFloat(), PlayerSolidMask(), COLLISION_GROUP_PLAYER_MOVEMENT, tr );
	if ( pTrace )
		*pTrace = tr;
	if ( tr.startsolid || tr.fraction >= 1.0f || fabsf( tr.plane.normal.z ) > 0.25f )
		return false;
	if ( tr.m_pEnt && !tr.m_pEnt->IsWorld() && tr.m_pEnt->GetMoveType() != MOVETYPE_PUSH && tr.m_pEnt->GetMoveType() != MOVETYPE_NONE )
		return false;	// no wall running on moving props or NPCs
	*pNormal = tr.plane.normal;
	return true;
}

bool CHL2GameMovement::SurvivalTryStartWallRun( void )
{
	CHL2MP_Player *p = static_cast< CHL2MP_Player * >( player );
	if ( player->GetGroundEntity() != NULL || p->m_bSurvivalWallRunning || gpGlobals->curtime < p->m_flSurvivalWallRunNext )
		return false;
	if ( !Survival_PlayerHasPerk( player, SURVIVAL_PERK_WALLRUN ) && !sv_survival_wallrun_everyone.GetBool() )
		return false;
	if ( ( mv->m_flForwardMove <= 0.0f && fabsf( mv->m_flSideMove ) < 1.0f ) || player->GetMoveType() != MOVETYPE_WALK || player->GetWaterLevel() >= WL_Waist || Survival_IsPlayerDowned( player ) )
		return false;
	if ( mv->m_vecVelocity.z < -650.0f )
		return false;	// falling too fast to catch a wall

	Vector vecVel2D( mv->m_vecVelocity.x, mv->m_vecVelocity.y, 0.0f );
	float flSpeed = vecVel2D.Length();
	if ( flSpeed < sv_survival_wallrun_minspeed.GetFloat() )
		return false;

	// Need some air under us so we don't catch walls while just hopping.
	Vector vecOrigin = mv->GetAbsOrigin();
	trace_t trGround;
	TracePlayerBBox( vecOrigin, vecOrigin - Vector( 0, 0, 10.0f ), PlayerSolidMask(), COLLISION_GROUP_PLAYER_MOVEMENT, trGround );
	if ( trGround.fraction < 1.0f )
		return false;

	Vector vecForward, vecRight;
	AngleVectors( QAngle( 0, mv->m_vecViewAngles[YAW], 0 ), &vecForward, &vecRight, NULL );

	// Look for a wall to either side, and diagonally ahead, so you don't have
	// to hit it at a perfect angle.
	Vector vecDiagR = vecForward + vecRight; VectorNormalize( vecDiagR );
	Vector vecDiagL = vecForward - vecRight; VectorNormalize( vecDiagL );
	const Vector vecDirs[4] = { vecRight, -vecRight, vecDiagR, vecDiagL };
	Vector vecNormal;
	bool bFound = false;
	for ( int i = 0; i < 4 && !bFound; i++ )
		bFound = SurvivalFindWall( vecOrigin, vecDirs[i], &vecNormal );
	if ( !bFound )
		return false;

	// Not when running straight into it (that's a mantle or a bonk).
	vecVel2D /= flSpeed;
	if ( DotProduct( vecVel2D, -vecNormal ) > 0.93f )
		return false;

	p->m_bSurvivalWallRunning = true;
	p->m_flSurvivalWallRunStart = gpGlobals->curtime;
	player->m_flStepSoundTime = 0.0f;	// first footstep right away
	SurvivalMoveDebug( "[Move] wall run start, speed %.0f\n", flSpeed );
	p->m_vecSurvivalWallNormal = vecNormal;
	p->m_bSurvivalDoubleJumped = false;	// double jump refreshes on a wall
	MoveHelper()->StartSound( vecOrigin, "Player.SurvivalMantle" );
	return true;
}

bool CHL2GameMovement::SurvivalWallRunMove( void )
{
	CHL2MP_Player *p = static_cast< CHL2MP_Player * >( player );
	if ( !p->m_bSurvivalWallRunning )
		return false;

	Vector vecOrigin = mv->GetAbsOrigin();
	Vector vecNormal = p->m_vecSurvivalWallNormal;
	float flElapsed = gpGlobals->curtime - p->m_flSurvivalWallRunStart;

	// Direction along the wall that matches where we're going/looking.
	Vector vecAlong = CrossProduct( vecNormal, Vector( 0, 0, 1 ) );
	vecAlong.z = 0.0f;
	VectorNormalize( vecAlong );
	Vector vecForward;
	AngleVectors( QAngle( 0, mv->m_vecViewAngles[YAW], 0 ), &vecForward );
	if ( DotProduct( vecAlong, vecForward ) < 0.0f )
		vecAlong = -vecAlong;

	Vector vecWallNormal;
	trace_t trWall;
	bool bStillOnWall = SurvivalFindWall( vecOrigin, -vecNormal, &vecWallNormal, &trWall );

	bool bEnd = !bStillOnWall || player->GetGroundEntity() != NULL || ( mv->m_flForwardMove <= 0.0f && fabsf( mv->m_flSideMove ) < 1.0f ) ||
		flElapsed > sv_survival_wallrun_time.GetFloat() || DotProduct( vecForward, vecNormal ) > 0.6f ||
		player->GetMoveType() != MOVETYPE_WALK || Survival_IsPlayerDowned( player );

	// Kick off the wall
	if ( !bEnd && ( mv->m_nButtons & IN_JUMP ) && !( mv->m_nOldButtons & IN_JUMP ) )
	{
		float flSpeed = MAX( Vector( mv->m_vecVelocity.x, mv->m_vecVelocity.y, 0 ).Length(), sv_survival_wallrun_speed.GetFloat() );
		mv->m_vecVelocity = vecAlong * flSpeed * 0.85f + vecNormal * sv_survival_wallrun_push.GetFloat();
		mv->m_vecVelocity.z = sv_survival_wallrun_jump.GetFloat();
		mv->m_nOldButtons |= IN_JUMP;
		p->m_bSurvivalWallRunning = false;
		p->m_flSurvivalWallRunNext = gpGlobals->curtime + 0.25f;
		MoveHelper()->StartSound( vecOrigin, "Player.SurvivalDoubleJump" );
		SetGroundEntity( NULL );
		return false;	// let the normal air move carry the jump this tick
	}

	if ( bEnd )
	{
		p->m_bSurvivalWallRunning = false;
		p->m_flSurvivalWallRunNext = gpGlobals->curtime + 0.35f;
		return false;
	}

	if ( bStillOnWall )
		p->m_vecSurvivalWallNormal = vecWallNormal;

	// Run along the wall: hold speed, float at first then slowly sink.
	float flSpeed = Vector( mv->m_vecVelocity.x, mv->m_vecVelocity.y, 0 ).Length();
	float flTarget = sv_survival_wallrun_speed.GetFloat();
	flSpeed += ( flTarget - flSpeed ) * MIN( 1.0f, 6.0f * gpGlobals->frametime );
	float flFrac = clamp( flElapsed / MAX( 0.1f, sv_survival_wallrun_time.GetFloat() ), 0.0f, 1.0f );
	// Titanfall-ish: hold height for most of the run, then slide down the wall.
	float flVertical = Lerp( flFrac * flFrac * flFrac, 30.0f, -260.0f );

	// Footsteps on the wall
	if ( player->m_flStepSoundTime <= 0.0f )
	{
		surfacedata_t *pSurface = physprops->GetSurfaceData( trWall.surface.surfaceProps );
		if ( pSurface )
			player->PlayStepSound( (Vector &)mv->GetAbsOrigin(), pSurface, 0.75f, true );
		player->m_flStepSoundTime = 260.0f;	// ms
	}

	mv->m_vecVelocity = vecAlong * flSpeed - vecNormal * 30.0f;	// press into the wall to stay on it
	mv->m_vecVelocity.z = flVertical;

	TryPlayerMove();
	CategorizePosition();
	mv->m_nOldButtons = mv->m_nButtons;
	return true;
}

void CHL2GameMovement::FullWalkMove()
{
	CHL2MP_Player *p = static_cast< CHL2MP_Player * >( player );

	if ( SurvivalMantleMove() )
		return;

	if ( player->GetGroundEntity() != NULL )
		p->m_bSurvivalDoubleJumped = false;

	if ( SurvivalWallRunMove() )
		return;
	if ( SurvivalTryStartWallRun() )
	{
		SurvivalWallRunMove();
		return;
	}

	if ( SurvivalTryStartMantle() )
	{
		SurvivalMantleMove();
		return;
	}

	SurvivalUpdateSlide();
	if ( p->m_bSurvivalSliding )
	{
		// Friction() and Accelerate() both scale by surface friction; it's
		// re-read from the ground surface after the move, so set it every tick.
		player->m_surfaceFriction = sv_survival_slide_friction.GetFloat();
	}

	BaseClass::FullWalkMove();
}

#endif // HLSURVIVAL

void CHL2GameMovement::ReduceTimers( void )
{
#if defined( HL2_DLL ) || defined( HL2_CLIENT_DLL )
	// Handle speed changes here so they are predicted correctly.
#ifdef HL2MP
	CHL2MP_Player* pHL2Player = static_cast< CHL2MP_Player* >( player );
#else
	CHL2_Player* pHL2Player = static_cast< CHL2_Player* >( player );
#endif
	pHL2Player->ReduceTimers( mv );
#endif

	BaseClass::ReduceTimers();
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : bOnLadder - 
//-----------------------------------------------------------------------------
void CHL2GameMovement::FullLadderMove()
{
	CFuncLadder *ladder = GetLadder();
	Assert( ladder );
	if ( !ladder )
	{
		return;
	}

	CheckWater();

	// Was jump button pressed?  If so, don't do anything here
	if ( mv->m_nButtons & IN_JUMP )
	{
		CheckJumpButton();
		return;
	}
	else
	{
		mv->m_nOldButtons &= ~IN_JUMP;
	}

	player->SetGroundEntity( NULL );

	// Remember old positions in case we cancel this movement
	Vector oldVelocity	= mv->m_vecVelocity;
	Vector oldOrigin	= mv->GetAbsOrigin();

	Vector topPosition;
	Vector bottomPosition;

	ladder->GetTopPosition( topPosition );
	ladder->GetBottomPosition( bottomPosition );

	// Compute parametric distance along ladder vector...
	float oldt;
	CalcDistanceSqrToLine( mv->GetAbsOrigin(), topPosition, bottomPosition, &oldt );
	
	// Perform the move accounting for any base velocity.
	VectorAdd (mv->m_vecVelocity, player->GetBaseVelocity(), mv->m_vecVelocity);
	TryPlayerMove();
	VectorSubtract (mv->m_vecVelocity, player->GetBaseVelocity(), mv->m_vecVelocity);

	// Pressed buttons are "changed(xor)" and'ed with the mask of currently held buttons
	int buttonsChanged	= ( mv->m_nOldButtons ^ mv->m_nButtons );	// These buttons have changed this frame
	int buttonsPressed = buttonsChanged & mv->m_nButtons;
	bool pressed_use = ( buttonsPressed & IN_USE ) ? true : false;
	bool pressing_forward_or_side = mv->m_flForwardMove != 0.0f || mv->m_flSideMove != 0.0f;

	Vector ladderVec = topPosition - bottomPosition;
	float LadderLength = VectorNormalize( ladderVec );
	// This test is not perfect by any means, but should help a bit
	bool moving_along_ladder = false;
	if ( pressing_forward_or_side )
	{
		float fwdDot = m_vecForward.Dot( ladderVec );
		if ( fabs( fwdDot ) > 0.9f )
		{
			moving_along_ladder = true;
		}
	}

	// Compute parametric distance along ladder vector...
	float newt;
	CalcDistanceSqrToLine( mv->GetAbsOrigin(), topPosition, bottomPosition, &newt );

	// Fudge of 2 units
	float tolerance = 1.0f / LadderLength;

	bool wouldleaveladder = false;
	// Moving pPast top or bottom?
	if ( newt < -tolerance )
	{
		wouldleaveladder = newt < oldt;
	}
	else if ( newt > ( 1.0f + tolerance ) )
	{
		wouldleaveladder = newt > oldt;
	}

	// See if we are near the top or bottom but not moving
	float dist1sqr, dist2sqr;

	dist1sqr = ( topPosition - mv->GetAbsOrigin() ).LengthSqr();
	dist2sqr = ( bottomPosition - mv->GetAbsOrigin() ).LengthSqr();

	float dist = MIN( dist1sqr, dist2sqr );
	bool neardismountnode = ( dist < 16.0f * 16.0f ) ? true : false;
	float ladderUnitsPerTick = ( MAX_CLIMB_SPEED * gpGlobals->interval_per_tick );
	bool neardismountnode2 = ( dist < ladderUnitsPerTick * ladderUnitsPerTick ) ? true : false;

	// Really close to node, cvar is set, and pressing a key, then simulate a +USE
	bool auto_dismount_use = ( neardismountnode2 && 
								sv_autoladderdismount.GetBool() && 
								pressing_forward_or_side && 
								!moving_along_ladder );

	bool fully_underwater = ( player->GetWaterLevel() == WL_Eyes ) ? true : false;

	// If the user manually pressed use or we're simulating it, then use_dismount will occur
	bool use_dismount = pressed_use || auto_dismount_use;

	if ( fully_underwater && !use_dismount )
	{
		// If fully underwater, we require looking directly at a dismount node 
		///  to "float off" a ladder mid way...
		if ( ExitLadderViaDismountNode( ladder, true ) )
		{
			// See if they +used a dismount point mid-span..
			return;
		}
	}

	// If the movement would leave the ladder and they're not automated or pressing use, disallow the movement
	if ( !use_dismount )
	{
		if ( wouldleaveladder )
		{
			// Don't let them leave the ladder if they were on it
			mv->m_vecVelocity = oldVelocity;
			mv->SetAbsOrigin( oldOrigin );
		}
		return;
	}

	// If the move would not leave the ladder and we're near close to the end, then just accept the move
	if ( !wouldleaveladder && !neardismountnode )
	{
		// Otherwise, if the move would leave the ladder, disallow it.
		if ( pressed_use )
		{
			if ( ExitLadderViaDismountNode( ladder, false, IsX360() ) )
			{
				// See if they +used a dismount point mid-span..
				return;
			}

			player->SetMoveType( MOVETYPE_WALK );
			player->SetMoveCollide( MOVECOLLIDE_DEFAULT );
			SetLadder( NULL );
			GetHL2Player()->m_bPlayUseDenySound = false;

			// Dismount with a bit of velocity in facing direction
			VectorScale( m_vecForward, USE_DISMOUNT_SPEED, mv->m_vecVelocity );
			mv->m_vecVelocity.z = 50;
		}
		return;
	}

	// Debounce the use key
	if ( pressed_use )
	{
		SwallowUseKey();
	}

	// Try auto exit, if possible
	if ( ExitLadderViaDismountNode( ladder, false, pressed_use ) )
	{
		return;
	}

	if ( wouldleaveladder )
	{
		// Otherwise, if the move would leave the ladder, disallow it.
		if ( pressed_use )
		{
			player->SetMoveType( MOVETYPE_WALK );
			player->SetMoveCollide( MOVECOLLIDE_DEFAULT );
			SetLadder( NULL );

			// Dismount with a bit of velocity in facing direction
			VectorScale( m_vecForward, USE_DISMOUNT_SPEED, mv->m_vecVelocity );
			mv->m_vecVelocity.z = 50;
		}
		else
		{
			mv->m_vecVelocity = oldVelocity;
			mv->SetAbsOrigin( oldOrigin );
		}
	}
}

bool CHL2GameMovement::CheckLadderAutoMountEndPoint( CFuncLadder *ladder, const Vector& bestOrigin )
{
	// See if we're really near an endpoint
	if ( !ladder )
		return false;

	Vector top, bottom;
	ladder->GetTopPosition( top );
	ladder->GetBottomPosition( bottom );

	float d1, d2;

	d1 = ( top - mv->GetAbsOrigin() ).LengthSqr();
	d2 = ( bottom - mv->GetAbsOrigin() ).LengthSqr();

	if ( d1 > 16 * 16 && d2 > 16 * 16 )
		return false;

	Vector ladderAxis;

	if ( d1 < 16 * 16 )
	{
		// Close to top
		ladderAxis = bottom - top;
	}
	else
	{
		ladderAxis = top - bottom;
	}

	VectorNormalize( ladderAxis );

	if ( ladderAxis.Dot( m_vecForward ) > sv_ladderautomountdot.GetFloat() )
	{
		StartForcedMove( true, this->MaxSpeed(), bestOrigin, ladder );
		return true;
	}

	return false;
}

bool CHL2GameMovement::CheckLadderAutoMountCone( CFuncLadder *ladder, const Vector& bestOrigin, float maxAngleDelta, float maxDistToLadder )
{
	// Never 'back' onto ladders or stafe onto ladders
	if ( ladder != NULL && 
		( mv->m_flForwardMove > 0.0f ) )
	{
		Vector top, bottom;
		ladder->GetTopPosition( top );
		ladder->GetBottomPosition( bottom );

		Vector ladderAxis = top - bottom;
		VectorNormalize( ladderAxis );

		Vector probe = mv->GetAbsOrigin();

		Vector closest;
		CalcClosestPointOnLineSegment( probe, bottom, top, closest, NULL );

		Vector vecToLadder = closest - probe;

		float dist = VectorNormalize( vecToLadder );

		Vector flatLadder = vecToLadder;
		flatLadder.z = 0.0f;
		Vector flatForward = m_vecForward;
		flatForward.z = 0.0f;

		VectorNormalize( flatLadder );
		VectorNormalize( flatForward );

		float facingDot = flatForward.Dot( flatLadder );
		float angle = acos( facingDot ) * 180 / M_PI;

		bool closetoladder = ( dist != 0.0f && dist < maxDistToLadder ) ? true : false;
		bool reallyclosetoladder = ( dist != 0.0f && dist < 4.0f ) ? true : false;

		bool facingladderaxis = ( angle < maxAngleDelta ) ? true : false;
		bool facingalongaxis = ( (float)fabs( ladderAxis.Dot( m_vecForward ) ) > sv_ladderautomountdot.GetFloat() ) ? true : false;
#if 0
		Msg( "close %i length %.3f maxdist %.3f facing %.3f dot %.3f ang %.3f\n",
			closetoladder ? 1 : 0,
			dist,
			maxDistToLadder,
			(float)fabs( ladderAxis.Dot( m_vecForward ) ),
			facingDot, 
			angle);
#endif

		// Tracker 21776:  Don't mount ladders this way if strafing
		bool strafing = ( fabs( mv->m_flSideMove ) < 1.0f ) ? false : true;

		if ( ( ( facingDot > 0.0f && !strafing ) || facingalongaxis  ) && 
			( facingladderaxis || reallyclosetoladder ) && 
			closetoladder )
		{
			StartForcedMove( true, this->MaxSpeed(), bestOrigin, ladder );
			return true;
		}
	}

	return false;
}

//-----------------------------------------------------------------------------
// Purpose: Must be facing toward ladder
// Input  : *ladder - 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CHL2GameMovement::LookingAtLadder( CFuncLadder *ladder )
{
	if ( !ladder )
	{
		return false;
	}

	// Get ladder end points
	Vector top, bottom;
	ladder->GetTopPosition( top );
	ladder->GetBottomPosition( bottom );

	// Find closest point on ladder to player (could be an endpoint)
	Vector closest;
	CalcClosestPointOnLineSegment( mv->GetAbsOrigin(), bottom, top, closest, NULL );

	// Flatten our view direction to 2D
	Vector flatForward = m_vecForward;
	flatForward.z = 0.0f;

	// Because the ladder itself is not a solid, the player's origin may actually be 
	// permitted to pass it, and that will screw up our dot product.
	// So back up the player's origin a bit to do the facing calculation.
	Vector vecAdjustedOrigin = mv->GetAbsOrigin() - 8.0f * flatForward;

	// Figure out vector from player to closest point on ladder
	Vector vecToLadder = closest - vecAdjustedOrigin;

	// Flatten it to 2D
	Vector flatLadder = vecToLadder;
	flatLadder.z = 0.0f;

	// Normalize the vectors (unnecessary)
	VectorNormalize( flatLadder );
	VectorNormalize( flatForward );

	// Compute dot product to see if forward is in same direction as vec to ladder
	float facingDot = flatForward.Dot( flatLadder );

	float requiredDot = ( sv_ladder_useonly.GetBool() ) ? -0.99 : 0.0;

	// Facing same direction if dot > = requiredDot...
	bool facingladder = ( facingDot >= requiredDot );

	return facingladder;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : &trace - 
//-----------------------------------------------------------------------------
bool CHL2GameMovement::CheckLadderAutoMount( CFuncLadder *ladder, const Vector& bestOrigin )
{
	if ( ladder != NULL )
	{
		StartForcedMove( true, this->MaxSpeed(), bestOrigin, ladder );
		return true;
	}

	return false;
}

float CHL2GameMovement::MaxSpeed()
{
	if ( mv )
	{
		if ( mv->m_flClientMaxSpeed )
			return Min( mv->m_flClientMaxSpeed, mv->m_flMaxSpeed );

		return mv->m_flMaxSpeed;
	}

	return player->MaxSpeed();
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
bool CHL2GameMovement::LadderMove( void )
{

	if ( player->GetMoveType() == MOVETYPE_NOCLIP )
	{
		SetLadder( NULL );
		return false;
	}

	// If being forced to mount/dismount continue to act like we are on the ladder
	if ( IsForceMoveActive() && ContinueForcedMove() )
	{
		return true;
	}

	CFuncLadder *bestLadder = NULL;
	Vector bestOrigin( 0, 0, 0 );

	CFuncLadder *ladder = GetLadder();

	// Something 1) deactivated the ladder...  or 2) something external applied
	//  a force to us.  In either case  make the player fall, etc.
	if ( ladder && 
		 ( !ladder->IsEnabled() ||
		 ( player->GetBaseVelocity().LengthSqr() > 1.0f ) ) )
	{
		GetHL2Player()->ExitLadder();
		ladder = NULL;
	}

	if ( !ladder )
	{
		Findladder( 64.0f, &bestLadder, bestOrigin, NULL );
	}

#if !defined (CLIENT_DLL)
	if( !ladder && bestLadder && sv_ladder_useonly.GetBool() )
	{
		GetHL2Player()->DisplayLadderHudHint();
	}
#endif

	int buttonsChanged	= ( mv->m_nOldButtons ^ mv->m_nButtons );	// These buttons have changed this frame
	int buttonsPressed = buttonsChanged & mv->m_nButtons;
	bool pressed_use = ( buttonsPressed & IN_USE ) ? true : false;

	// If I'm already moving on a ladder, use the previous ladder direction
	if ( !ladder && !pressed_use )
	{
		// If flying through air, allow mounting ladders if we are facing < 15 degress from the ladder and we are close
		if ( !ladder && !sv_ladder_useonly.GetBool() )
		{
			// Tracker 6625:  Don't need to be leaping to auto mount using this method...
			// But if we are on the ground, then we must not be backing into the ladder (Tracker 12961)
			bool onground = player->GetGroundEntity() ? true : false;
			if ( !onground || ( mv->m_flForwardMove > 0.0f ) )
			{
				if ( CheckLadderAutoMountCone( bestLadder, bestOrigin, 15.0f, 32.0f ) )
				{
					return true;
				}
			}
			
			// Pressing forward while looking at ladder and standing (or floating) near a mounting point
			if ( mv->m_flForwardMove > 0.0f )
			{
				if ( CheckLadderAutoMountEndPoint( bestLadder, bestOrigin ) )
				{
					return true;
				}
			}
		}

		return false;
	}

	if ( !ladder && 
		LookingAtLadder( bestLadder ) &&
		CheckLadderAutoMount( bestLadder, bestOrigin ) )
	{
		return true;
	}

	// Reassign the ladder
	ladder = GetLadder();
	if ( !ladder )
	{
		return false;
	}

	// Don't play the deny sound
	if ( pressed_use )
	{
		GetHL2Player()->m_bPlayUseDenySound = false;
	}

	// Make sure we are on the ladder
	player->SetMoveType( MOVETYPE_LADDER );
	player->SetMoveCollide( MOVECOLLIDE_DEFAULT );

	player->SetGravity( 0.0f );
	
	float forwardSpeed = 0.0f;
	float rightSpeed = 0.0f;

	float speed = this->MaxSpeed();


	if ( mv->m_nButtons & IN_BACK )
	{
		forwardSpeed -= speed;
	}
	
	if ( mv->m_nButtons & IN_FORWARD )
	{
		forwardSpeed += speed;
	}
	
	if ( mv->m_nButtons & IN_MOVELEFT )
	{
		rightSpeed -= speed;
	}
	
	if ( mv->m_nButtons & IN_MOVERIGHT )
	{
		rightSpeed += speed;
	}
	
	if ( mv->m_nButtons & IN_JUMP )
	{
		player->SetMoveType( MOVETYPE_WALK );
		// Remove from ladder
		SetLadder( NULL );

		// Jump in view direction
		Vector jumpDir = m_vecForward;

		// unless pressing backward or something like that
		if ( mv->m_flForwardMove < 0.0f )
		{
			jumpDir = -jumpDir;
		}

		VectorNormalize( jumpDir );

		VectorScale( jumpDir, MAX_CLIMB_SPEED, mv->m_vecVelocity );
		// Tracker 13558:  Don't add any extra z velocity if facing downward at all
		if ( m_vecForward.z >= 0.0f )
		{
			mv->m_vecVelocity.z = mv->m_vecVelocity.z + 50;
		}
		return false;
	}

	if ( forwardSpeed != 0 || rightSpeed != 0 )
	{
		// See if the player is looking toward the top or the bottom
		Vector velocity;

		VectorScale( m_vecForward, forwardSpeed, velocity );
		VectorMA( velocity, rightSpeed, m_vecRight, velocity );

		VectorNormalize( velocity );

		Vector ladderUp;
		ladder->ComputeLadderDir( ladderUp );
		VectorNormalize( ladderUp );

		Vector topPosition;
		Vector bottomPosition;

		ladder->GetTopPosition( topPosition );
		ladder->GetBottomPosition( bottomPosition );

		// Check to see if we've mounted the ladder in a bogus spot and, if so, just fall off the ladder...
		float dummyt = 0.0f;
		float distFromLadderSqr = CalcDistanceSqrToLine( mv->GetAbsOrigin(), topPosition, bottomPosition, &dummyt );
		if ( distFromLadderSqr > 36.0f )
		{
			// Uh oh, we fell off zee ladder...
			player->SetMoveType( MOVETYPE_WALK );
			// Remove from ladder
			SetLadder( NULL );
			return false;
		}

		bool ishorizontal = fabs( topPosition.z - bottomPosition.z ) < 64.0f ? true : false;

		float changeover = ishorizontal ? 0.0f : 0.3f;

		float factor = 1.0f;
		if ( velocity.z >= 0 )
		{
			float dotTop = ladderUp.Dot( velocity );
			if ( dotTop < -changeover )
			{
				// Aimed at bottom
				factor = -1.0f;
			}
		}
		else
		{
			float dotBottom = -ladderUp.Dot( velocity );
			if ( dotBottom > changeover )
			{
				factor = -1.0f;
			}
		}

#ifdef _XBOX
		if( sv_ladders_useonly.GetBool() )
		{
			// Stick up climbs up, stick down climbs down. No matter which way you're looking.
			if ( mv->m_nButtons & IN_FORWARD )
			{
				factor = 1.0f;
			}
			else if( mv->m_nButtons & IN_BACK )
			{
				factor = -1.0f;
			}
		}
#endif//_XBOX

		mv->m_vecVelocity = MAX_CLIMB_SPEED * factor * ladderUp;
	}
	else
	{
		mv->m_vecVelocity.Init();
	}

	return true;
}

void CHL2GameMovement::SetGroundEntity( trace_t *pm )
{
	CBaseEntity *newGround = pm ? pm->m_pEnt : NULL;

	//Adrian: Special case for combine balls.
	if ( newGround && newGround->GetCollisionGroup() == HL2COLLISION_GROUP_COMBINE_BALL_NPC )
	{
		return;
	}

	BaseClass::SetGroundEntity( pm );
}

bool CHL2GameMovement::CanAccelerate()
{
#ifdef HL2MP 
	if ( player->IsObserver() )
	{
		return true;
	}
#endif

	BaseClass::CanAccelerate();

	return true;
}


#ifndef PORTAL	// Portal inherits from this but needs to declare it's own global interface
	// Expose our interface.
	static CHL2GameMovement g_GameMovement;
	IGameMovement *g_pGameMovement = ( IGameMovement * )&g_GameMovement;

	EXPOSE_SINGLE_INTERFACE_GLOBALVAR(CGameMovement, IGameMovement,INTERFACENAME_GAMEMOVEMENT, g_GameMovement );
#endif
