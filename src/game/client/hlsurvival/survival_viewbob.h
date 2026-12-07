//========= HL Survival ======================================================//
//
// Purpose: Client-side camera and viewmodel motion for the player controller
//          revamp: footstep-synced view bob, landing dip, strafe roll, turn
//          sway, weapon inertia and stair smoothing.
//
//          Everything here is client-only and purely visual, so it can never
//          cause prediction errors.
//
//=============================================================================//

#ifndef SURVIVAL_VIEWBOB_H
#define SURVIVAL_VIEWBOB_H
#ifdef _WIN32
#pragma once
#endif

class C_BasePlayer;
class C_BaseViewModel;

// A footstep sound was just played for the local player (first prediction only).
void SurvivalViewBob_OnFootstep( C_BasePlayer *pPlayer );

// Adds camera motion. Call at the end of the local player's CalcView.
void SurvivalViewBob_ApplyCamera( C_BasePlayer *pPlayer, Vector &eyeOrigin, QAngle &eyeAngles );

// Adds weapon motion that follows the same rhythm as the camera.
void SurvivalViewBob_ApplyViewModel( C_BasePlayer *pPlayer, Vector &origin, QAngle &angles );

#endif // SURVIVAL_VIEWBOB_H
