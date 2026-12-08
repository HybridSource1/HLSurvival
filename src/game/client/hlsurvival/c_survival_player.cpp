//========= HL Survival ======================================================//
//
// Purpose: Client side of HL Survival's player.
//
//=============================================================================//

#include "cbase.h"
#include "c_survival_player.h"
#include "survival_viewbob.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

LINK_ENTITY_TO_CLASS( player, C_HLSurvival_Player );

IMPLEMENT_CLIENTCLASS_DT( C_HLSurvival_Player, DT_HLSurvival_Player, CHLSurvival_Player )
END_RECV_TABLE()

void C_HLSurvival_Player::CalcView( Vector &eyeOrigin, QAngle &eyeAngles, float &zNear, float &zFar, float &fov )
{
	BaseClass::CalcView( eyeOrigin, eyeAngles, zNear, zFar, fov );

	// Footstep-synced bob, landing dip, strafe roll, stair smoothing (visual only).
	if ( IsLocalPlayer() && !IsObserver() && IsAlive() )
	{
		SurvivalViewBob_ApplyCamera( this, eyeOrigin, eyeAngles );
	}
}
