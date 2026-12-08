//========= HL Survival ======================================================//
//
// Purpose: HL Survival's player. Everything survival-specific about players
//          (loadout, co-op character models, no teams, downed/revive hooks,
//          late-join spectating, animation on HL2 character models) lives
//          here, so CHL2MP_Player stays stock.
//
//=============================================================================//

#ifndef SURVIVAL_PLAYER_H
#define SURVIVAL_PLAYER_H
#ifdef _WIN32
#pragma once
#endif

#include "hl2mp_player.h"

class CHLSurvival_Player : public CHL2MP_Player
{
public:
	DECLARE_CLASS( CHLSurvival_Player, CHL2MP_Player );
	// No server class of its own: it networks as CHL2MP_Player, so clients use C_HL2MP_Player.

	virtual void	Spawn( void ) OVERRIDE;
	virtual void	PreThink( void ) OVERRIDE;
	virtual void	SetAnimation( PLAYER_ANIM playerAnim ) OVERRIDE;
	virtual void	HandleAnimEvent( animevent_t *pEvent ) OVERRIDE;
	virtual int		OnTakeDamage( const CTakeDamageInfo &inputInfo ) OVERRIDE;
	virtual int		OnTakeDamage_Alive( const CTakeDamageInfo &info ) OVERRIDE;
	virtual bool	Weapon_Switch( CBaseCombatWeapon *pWeapon, int viewmodelindex = 0 ) OVERRIDE;
	virtual void	ChangeTeam( int iTeam ) OVERRIDE;
	virtual bool	HandleCommand_JoinTeam( int team ) OVERRIDE;

	virtual void	GiveDefaultItems( void ) OVERRIDE;
	virtual void	SetPlayerModel( void ) OVERRIDE;
	virtual void	PickDefaultSpawnTeam( void ) OVERRIDE;
	virtual bool	ClientCommand( const CCommand &args ) OVERRIDE;
	void			DropActiveWeapon( void );

private:
	// Picks a sequence for an HL2MP player activity. Uses the HL2MP player
	// animations when the model has them, otherwise the HL2 NPC equivalents,
	// so the HL2 citizen/rebel models animate correctly as players.
	int				SelectPlayerSequence( Activity hl2mpActivity, float flSpeed, Activity *pChosen );
	Activity		SelectPlayerGesture( Activity hl2mpGesture );
};

inline CHLSurvival_Player *ToHLSurvivalPlayer( CBaseEntity *pEntity )
{
	if ( !pEntity || !pEntity->IsPlayer() )
		return NULL;

	return dynamic_cast<CHLSurvival_Player *>( pEntity );
}

#endif // SURVIVAL_PLAYER_H
