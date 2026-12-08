//========= HL Survival ======================================================//
//
// Purpose: Client side of HL Survival's player (see server/hlsurvival/survival_player.h).
//
//=============================================================================//

#ifndef C_SURVIVAL_PLAYER_H
#define C_SURVIVAL_PLAYER_H
#ifdef _WIN32
#pragma once
#endif

#include "c_hl2mp_player.h"

class C_HLSurvival_Player : public C_HL2MP_Player
{
public:
	DECLARE_CLASS( C_HLSurvival_Player, C_HL2MP_Player );
	DECLARE_CLIENTCLASS();

	virtual void CalcView( Vector &eyeOrigin, QAngle &eyeAngles, float &zNear, float &zFar, float &fov ) OVERRIDE;
};

#endif // C_SURVIVAL_PLAYER_H
