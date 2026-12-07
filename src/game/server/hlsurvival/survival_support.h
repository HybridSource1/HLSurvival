//========= HL Survival ======================================================//
//
// Purpose: Support drops bought from the air-support armory.
//
//=============================================================================//

#ifndef SURVIVAL_SUPPORT_H
#define SURVIVAL_SUPPORT_H
#ifdef _WIN32
#pragma once
#endif

class CBasePlayer;
class CBaseEntity;

// Friendly floor turret placed in front of the buyer.
bool Survival_DeploySentry( CBasePlayer *pBuyer );

// Rebels with SMGs/AR2s spawned near the buyer.
bool Survival_SpawnAllies( CBasePlayer *pBuyer, int iCount );

// Bombing run on the point the buyer is aiming at.
bool Survival_CallAirstrike( CBasePlayer *pBuyer, int iExplosions );

// Who bought this sentry/rebel (for kill rewards), or NULL.
CBaseEntity *Survival_GetSupportOwner( CBaseEntity *pSupport );

#endif // SURVIVAL_SUPPORT_H
