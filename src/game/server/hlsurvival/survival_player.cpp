//========= HL Survival ======================================================//
//
// Purpose: HL Survival's player (see survival_player.h).
//
//=============================================================================//

#include "cbase.h"
#include "survival_player.h"
#include "hlsurvival_gamerules.h"
#include "team.h"
#include "npcevent.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

LINK_ENTITY_TO_CLASS( player, CHLSurvival_Player );


// Below this speed a moving player plays a walk instead of a run (HL2 models only;
// the HL2MP player models have one blended run).
static const float SURVIVAL_PLAYER_WALK_SPEED = 150.0f;

ConVar sv_survival_player_npcanims( "sv_survival_player_npcanims", "1", 0, "Animate players on HL2 character models with the HL2 NPC animations (0 = HL2MP player animations only)." );

//-----------------------------------------------------------------------------
// Spawning, loadout, character model, teams
//-----------------------------------------------------------------------------
void CHLSurvival_Player::Spawn( void )
{
	bool bSpectate = HLSurvivalRules() && HLSurvivalRules()->ShouldSpawnAsSpectator( this );

	BaseClass::Spawn();

	// Never leave a player without a model (clients crash on a model-less player).
	if ( !GetModelPtr() )
		SetPlayerModel();

	if ( bSpectate )
	{
		// Joined while a wave is running: watch until the next buy phase.
		RemoveAllItems( true );
		State_Transition( STATE_OBSERVER_MODE );
		ClientPrint( this, HUD_PRINTCENTER, "Wave in progress - you'll join at the next buy phase" );
	}
}

void CHLSurvival_Player::GiveDefaultItems( void )
{
	if ( HLSurvivalRules() )
	{
		HLSurvivalRules()->GiveStartingLoadout( this );
		return;
	}

	BaseClass::GiveDefaultItems();
}

void CHLSurvival_Player::SetPlayerModel( void )
{
	// One fixed rebel character per co-op slot, so players are easy to tell apart.
	// cl_playermodel is ignored.
	if ( !HLSurvivalRules() )
	{
		BaseClass::SetPlayerModel();
		return;
	}

	const char *pszModel = HLSurvivalRules()->GetSurvivalPlayerModel( this );
	m_iModelType = TEAM_REBELS;
	SetModel( pszModel );
	SetupPlayerSoundsByModel( pszModel );
}

void CHLSurvival_Player::PickDefaultSpawnTeam( void )
{
	// Co-op: every player is on one side. Spectators stay spectators.
	// A new player has no model yet: ChangeTeam registers them with the team and
	// calls SetPlayerModel (CHL2MP_Player::ChangeTeam), like HL2MP does on join.
	if ( GetTeamNumber() == TEAM_SPECTATOR )
		return;

	if ( GetTeamNumber() != TEAM_UNASSIGNED || GetModelPtr() == NULL )
	{
		ChangeTeam( TEAM_UNASSIGNED );
	}
}

void CHLSurvival_Player::ChangeTeam( int iTeam )
{
	if ( iTeam != TEAM_SPECTATOR )
		iTeam = TEAM_UNASSIGNED;

	BaseClass::ChangeTeam( iTeam );
}

bool CHLSurvival_Player::HandleCommand_JoinTeam( int team )
{
	if ( team == TEAM_SPECTATOR )
		return BaseClass::HandleCommand_JoinTeam( team );

	// Any other team means "play".
	if ( GetTeamNumber() != TEAM_SPECTATOR )
		return true;

	ChangeTeam( TEAM_UNASSIGNED );
	StopObserverMode();
	State_Transition( STATE_ACTIVE );
	ForceRespawn();	// Spawn() sends mid-wave joiners back to spectating until the buy phase.
	return true;
}

//-----------------------------------------------------------------------------
// Survival hooks: downed/revive, damage scaling, weapon limits while downed
//-----------------------------------------------------------------------------
void CHLSurvival_Player::PreThink( void )
{
	BaseClass::PreThink();

	if ( HLSurvivalRules() )
	{
		HLSurvivalRules()->PlayerPreThink( this );
	}
}

int CHLSurvival_Player::OnTakeDamage( const CTakeDamageInfo &inputInfo )
{
	// Wave damage scaling; allies never hurt players.
	CTakeDamageInfo info = inputInfo;
	if ( HLSurvivalRules() && !HLSurvivalRules()->ModifyPlayerDamage( this, info ) )
		return 0;

	return BaseClass::OnTakeDamage( info );
}

//-----------------------------------------------------------------------------
// Lethal damage downs the player instead of killing them. Runs before
// CBaseCombatCharacter::OnTakeDamage checks health, so a downed player never
// goes through Event_Killed.
//-----------------------------------------------------------------------------
int CHLSurvival_Player::OnTakeDamage_Alive( const CTakeDamageInfo &info )
{
	int iRet = BaseClass::OnTakeDamage_Alive( info );

	if ( m_iHealth <= 0 && HLSurvivalRules() )
	{
		HLSurvivalRules()->OnPlayerLethalDamage( this, info );
	}

	return iRet;
}

bool CHLSurvival_Player::Weapon_Switch( CBaseCombatWeapon *pWeapon, int viewmodelindex )
{
	if ( HLSurvivalRules() && !HLSurvivalRules()->CanPlayerSwitchTo( this, pWeapon ) )
		return false;

	return BaseClass::Weapon_Switch( pWeapon, viewmodelindex );
}

//-----------------------------------------------------------------------------
// Animation
//
// Same state logic as HL2MP, but sequences are picked from a list of
// candidates: the HL2MP player activity first (HL2DM-style player models),
// then the matching HL2 NPC activity, translated through the weapon's NPC
// activity table (the HL2 rebel models players use). The sequence is chosen
// on the server and networked, so every client sees the same animation.
//-----------------------------------------------------------------------------
static Activity Survival_NPCActivityFor( Activity act, bool bArmed, float flSpeed, bool bPlain )
{
	switch ( act )
	{
	case ACT_HL2MP_IDLE:
		return ( bArmed && !bPlain ) ? ACT_IDLE_ANGRY : ACT_IDLE;

	case ACT_HL2MP_RUN:
		if ( flSpeed < SURVIVAL_PLAYER_WALK_SPEED )
			return ( bArmed && !bPlain ) ? ACT_WALK_AIM : ACT_WALK;
		return ( bArmed && !bPlain ) ? ACT_RUN_AIM : ACT_RUN;

	case ACT_HL2MP_IDLE_CROUCH:
		return ( bArmed && !bPlain ) ? ACT_RANGE_AIM_LOW : ACT_COVER_LOW;

	case ACT_HL2MP_WALK_CROUCH:
		return ( bArmed && !bPlain ) ? ACT_WALK_CROUCH_AIM : ACT_WALK_CROUCH;

	case ACT_HL2MP_JUMP:
		return bPlain ? ACT_GLIDE : ACT_JUMP;

	case ACT_HL2MP_GESTURE_RANGE_ATTACK:
		return ACT_GESTURE_RANGE_ATTACK1;

	case ACT_HL2MP_GESTURE_RELOAD:
		return ACT_GESTURE_RELOAD;

	default:
		return ACT_INVALID;
	}
}

int CHLSurvival_Player::SelectPlayerSequence( Activity hl2mpActivity, float flSpeed, Activity *pChosen )
{
	bool bArmed = ( GetActiveWeapon() != NULL );

	Activity candidates[6];
	int nCandidates = 0;
	candidates[nCandidates++] = Weapon_TranslateActivity( hl2mpActivity );
	candidates[nCandidates++] = hl2mpActivity;

	Activity npcAct = sv_survival_player_npcanims.GetBool() ? Survival_NPCActivityFor( hl2mpActivity, bArmed, flSpeed, false ) : ACT_INVALID;
	if ( npcAct != ACT_INVALID )
	{
		candidates[nCandidates++] = Weapon_TranslateActivity( npcAct );
		candidates[nCandidates++] = npcAct;
		candidates[nCandidates++] = Survival_NPCActivityFor( hl2mpActivity, bArmed, flSpeed, true );
	}
	candidates[nCandidates++] = ACT_IDLE;

	for ( int i = 0; i < nCandidates; i++ )
	{
		if ( candidates[i] == ACT_INVALID )
			continue;

		int iSequence = SelectWeightedSequence( candidates[i] );
		if ( iSequence != ACTIVITY_NOT_AVAILABLE )
		{
			if ( pChosen )
				*pChosen = candidates[i];
			return iSequence;
		}
	}

	return 0;
}

Activity CHLSurvival_Player::SelectPlayerGesture( Activity hl2mpGesture )
{
	Activity candidates[3];
	candidates[0] = Weapon_TranslateActivity( hl2mpGesture );
	Activity npcAct = sv_survival_player_npcanims.GetBool() ? Survival_NPCActivityFor( hl2mpGesture, true, 0.0f, false ) : ACT_INVALID;
	candidates[1] = ( npcAct != ACT_INVALID ) ? Weapon_TranslateActivity( npcAct ) : ACT_INVALID;
	candidates[2] = npcAct;

	for ( int i = 0; i < ARRAYSIZE( candidates ); i++ )
	{
		if ( candidates[i] != ACT_INVALID && SelectWeightedSequence( candidates[i] ) != ACTIVITY_NOT_AVAILABLE )
			return candidates[i];
	}

	return ACT_INVALID;
}

void CHLSurvival_Player::HandleAnimEvent( animevent_t *pEvent )
{
	// The HL2 NPC animations players use carry NPC weapon events (fire, reload).
	// Players fire through their weapons, so ignore those instead of warning.
	if ( pEvent->event >= EVENT_WEAPON && pEvent->event <= EVENT_WEAPON_LAST )
		return;

	BaseClass::HandleAnimEvent( pEvent );
}

void CHLSurvival_Player::SetAnimation( PLAYER_ANIM playerAnim )
{
	if ( !GetModelPtr() )
		return;

	float flSpeed = GetAbsVelocity().Length2D();

	if ( GetFlags() & ( FL_FROZEN | FL_ATCONTROLS ) )
	{
		flSpeed = 0;
		playerAnim = PLAYER_IDLE;
	}

	Activity idealActivity = ACT_HL2MP_RUN;

	if ( playerAnim == PLAYER_JUMP )
	{
		idealActivity = ACT_HL2MP_JUMP;
	}
	else if ( playerAnim == PLAYER_DIE )
	{
		if ( m_lifeState == LIFE_ALIVE )
			return;
	}
	else if ( playerAnim == PLAYER_ATTACK1 )
	{
		Activity current = GetActivity();
		if ( current == ACT_HOVER || current == ACT_SWIM || current == ACT_HOP || current == ACT_LEAP || current == ACT_DIESIMPLE )
		{
			idealActivity = current;
		}
		else
		{
			idealActivity = ACT_HL2MP_GESTURE_RANGE_ATTACK;
		}
	}
	else if ( playerAnim == PLAYER_RELOAD )
	{
		idealActivity = ACT_HL2MP_GESTURE_RELOAD;
	}
	else if ( playerAnim == PLAYER_IDLE || playerAnim == PLAYER_WALK )
	{
		if ( !( GetFlags() & FL_ONGROUND ) && GetActivity() == ACT_HL2MP_JUMP )
		{
			idealActivity = GetActivity();	// Still jumping
		}
		else if ( GetFlags() & FL_DUCKING )
		{
			idealActivity = ( flSpeed > 0 ) ? ACT_HL2MP_WALK_CROUCH : ACT_HL2MP_IDLE_CROUCH;
		}
		else
		{
			idealActivity = ( flSpeed > 0 ) ? ACT_HL2MP_RUN : ACT_HL2MP_IDLE;
		}
	}

	if ( idealActivity == ACT_HL2MP_GESTURE_RANGE_ATTACK || idealActivity == ACT_HL2MP_GESTURE_RELOAD )
	{
		Activity gesture = SelectPlayerGesture( idealActivity );
		if ( gesture != ACT_INVALID )
		{
			RestartGesture( gesture );
		}
		return;
	}

	// The tracked activity stays the HL2MP one, so the state checks above keep working.
	SetActivity( idealActivity );

	int iSequence = SelectPlayerSequence( idealActivity, flSpeed, NULL );

	// Already using the desired animation? (Walk <-> run switches are picked up here too.)
	if ( GetSequence() == iSequence )
		return;

	m_flPlaybackRate = 1.0;
	ResetSequence( iSequence );
	SetCycle( 0 );
}

//-----------------------------------------------------------------------------
// Dropping weapons ("drop", also sent by the dropprimary bind on G)
//-----------------------------------------------------------------------------
bool CHLSurvival_Player::ClientCommand( const CCommand &args )
{
	if ( FStrEq( args[0], "drop" ) )
	{
		DropActiveWeapon();
		return true;
	}

	return BaseClass::ClientCommand( args );
}

void CHLSurvival_Player::DropActiveWeapon( void )
{
	if ( !IsAlive() || IsObserver() )
		return;

	if ( HLSurvivalRules() && HLSurvivalRules()->IsPlayerDowned( this ) )
		return;

	CBaseCombatWeapon *pWeapon = GetActiveWeapon();
	if ( !pWeapon || !pWeapon->CanHolster() )
		return;

	// Keep the melee weapon and the gravity gun.
	const char *pszClass = pWeapon->GetClassname();
	if ( FStrEq( pszClass, "weapon_crowbar" ) || FStrEq( pszClass, "weapon_stunstick" ) || FStrEq( pszClass, "weapon_physcannon" ) )
		return;

	Vector vecForward;
	EyeVectors( &vecForward );
	Vector vecThrow = vecForward * 250.0f + Vector( 0, 0, 120.0f ) + GetAbsVelocity();

	Weapon_Drop( pWeapon, NULL, &vecThrow );
	SwitchToNextBestWeapon( NULL );
}
