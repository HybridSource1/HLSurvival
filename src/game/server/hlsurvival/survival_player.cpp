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
#include "items.h"
#include "in_buttons.h"
#include "survival_pickup_shared.h"
#include "survival_inventory.h"
#include "ai_basenpc.h"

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

	// Clear movement abilities left over from the last life.
	m_bSurvivalSliding = false;
	m_bSurvivalDoubleJumped = false;
	m_flSurvivalMantleStart = 0.0f;
	m_bSurvivalWallRunning = false;
	m_flNextShove = 0.0f;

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

	UpdatePickup();
	UpdateShove();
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

//=============================================================================
// Look-and-use pickups (Dishonored style)
//
// Ground items and weapons don't pick up on touch (the gamerules block it
// unless g_bSurvivalAllowPickup is set). The player looks at one, presses
// +use, and it flies to them over a fraction of a second, then is given.
//=============================================================================
ConVar sv_survival_use_pickup( "sv_survival_use_pickup", "1", FCVAR_NOTIFY | FCVAR_REPLICATED, "Items and weapons must be looked at and +used to pick up (0 = HL2 touch pickup)." );
ConVar sv_survival_pickup_range( "sv_survival_pickup_range", "120", FCVAR_NOTIFY, "How far away you can +use an item." );
ConVar sv_survival_pickup_time( "sv_survival_pickup_time", "0.22", FCVAR_NOTIFY, "How long an item takes to fly to you, in seconds." );

bool g_bSurvivalAllowPickup = false;
static CUtlVector<EHANDLE> s_PickupsInFlight;

int CHLSurvival_Player::GetPickupType( CBaseEntity *pEntity )
{
	if ( !pEntity || pEntity->IsMarkedForDeletion() || pEntity->IsEffectActive( EF_NODRAW ) )
		return SURVIVAL_PICKUP_NONE;

	CBaseCombatWeapon *pWeapon = pEntity->MyCombatWeaponPointer();
	if ( pWeapon )
	{
		if ( pWeapon->GetOwner() || pWeapon->HasSpawnFlags( SF_WEAPON_NO_PLAYER_PICKUP ) )
			return SURVIVAL_PICKUP_NONE;
		if ( FClassnameIs( pWeapon, "weapon_frag" ) )
			return SURVIVAL_PICKUP_GRENADE;
		return SURVIVAL_PICKUP_WEAPON;
	}

	CItem *pItem = dynamic_cast<CItem *>( pEntity );
	if ( !pItem || pItem->GetMoveParent() )
		return SURVIVAL_PICKUP_NONE;

	const char *pszClass = pEntity->GetClassname();
	if ( FStrEq( pszClass, "item_healthkit" ) )
		return SURVIVAL_PICKUP_HEALTHKIT;
	if ( FStrEq( pszClass, "item_healthvial" ) )
		return SURVIVAL_PICKUP_HEALTHVIAL;
	if ( FStrEq( pszClass, "item_battery" ) )
		return SURVIVAL_PICKUP_BATTERY;
	if ( !Q_strnicmp( pszClass, "item_ammo", 9 ) || !Q_strnicmp( pszClass, "item_box", 8 ) ||
		 !Q_strnicmp( pszClass, "item_css_ammo", 13 ) || FStrEq( pszClass, "item_rpg_round" ) )
		return SURVIVAL_PICKUP_AMMO;
	return SURVIVAL_PICKUP_ITEM;
}

bool CHLSurvival_Player::IsPickupInFlight( CBaseEntity *pEntity )
{
	for ( int i = 0; i < s_PickupsInFlight.Count(); i++ )
	{
		if ( s_PickupsInFlight[i].Get() == pEntity )
			return true;
	}
	return false;
}

CBaseEntity *CHLSurvival_Player::FindPickupTarget( int *pType )
{
	*pType = SURVIVAL_PICKUP_NONE;
	if ( !IsAlive() || IsObserver() || ( HLSurvivalRules() && HLSurvivalRules()->IsPlayerDowned( this ) ) )
		return NULL;

	float flRange = sv_survival_pickup_range.GetFloat();
	Vector vecEye = EyePosition();
	Vector vecForward;
	EyeVectors( &vecForward );

	CBaseEntity *pList[128];
	int nCount = UTIL_EntitiesInSphere( pList, ARRAYSIZE( pList ), vecEye, flRange, 0 );

	CBaseEntity *pBest = NULL;
	float flBestScore = -FLT_MAX;
	for ( int i = 0; i < nCount; i++ )
	{
		CBaseEntity *pEnt = pList[i];
		int iType = GetPickupType( pEnt );
		if ( iType == SURVIVAL_PICKUP_NONE || IsPickupInFlight( pEnt ) )
			continue;

		Vector vecCenter = pEnt->WorldSpaceCenter();
		Vector vecDir = vecCenter - vecEye;
		float flDist = vecDir.NormalizeInPlace();
		if ( flDist > flRange )
			continue;

		// Wider cone up close, tighter far away (roughly the item's size on screen).
		float flRadius = MAX( 8.0f, pEnt->BoundingRadius() );
		float flMinDot = cosf( MIN( atanf( ( flRadius + 6.0f ) / MAX( flDist, 1.0f ) ), DEG2RAD( 40.0f ) ) );
		float flDot = DotProduct( vecDir, vecForward );
		if ( flDot < flMinDot )
			continue;

		trace_t tr;
		UTIL_TraceLine( vecEye, vecCenter, MASK_SOLID & ~CONTENTS_MONSTER, this, COLLISION_GROUP_NONE, &tr );
		if ( tr.fraction < 1.0f && tr.m_pEnt != pEnt )
			continue;

		float flScore = flDot * 4.0f - flDist / flRange;
		if ( flScore > flBestScore )
		{
			flBestScore = flScore;
			pBest = pEnt;
			*pType = iType;
		}
	}

	return pBest;
}

void CHLSurvival_Player::UpdatePickup( void )
{
	if ( m_hPulling.Get() )
	{
		if ( !IsAlive() || IsObserver() )
		{
			ReleasePull( false );
		}
		else
		{
			float flTime = MAX( 0.05f, sv_survival_pickup_time.GetFloat() );
			float t = ( gpGlobals->curtime - m_flPullStart ) / flTime;
			if ( t >= 1.0f )
			{
				FinishPull();
			}
			else
			{
				Vector vecForward;
				EyeVectors( &vecForward );
				Vector vecTarget = EyePosition() + vecForward * 14.0f - Vector( 0, 0, 14.0f );
				float flEase = t * t * ( 3.0f - 2.0f * t );
				m_hPulling->SetAbsOrigin( Lerp( flEase, m_vecPullStart, vecTarget ) );
				QAngle ang = m_hPulling->GetAbsAngles();
				ang[YAW] += 540.0f * gpGlobals->frametime;
				m_hPulling->SetAbsAngles( ang );
			}
		}
	}
	else if ( m_hPulling.IsValid() == false && m_flPullStart != 0.0f )
	{
		m_flPullStart = 0.0f;	// the item got removed mid-flight
	}

	int iType = SURVIVAL_PICKUP_NONE;
	CBaseEntity *pTarget = ( sv_survival_use_pickup.GetBool() && !m_hPulling.Get() ) ? FindPickupTarget( &iType ) : NULL;
	if ( m_hSurvivalPickup.Get() != pTarget )
		m_hSurvivalPickup = pTarget;
	if ( m_iSurvivalPickupType != iType )
		m_iSurvivalPickupType = iType;
}

void CHLSurvival_Player::PlayerUse( void )
{
	if ( sv_survival_use_pickup.GetBool() && ( m_afButtonPressed & IN_USE ) && !m_hPulling.Get() )
	{
		CBaseEntity *pTarget = m_hSurvivalPickup.Get();
		if ( pTarget && GetPickupType( pTarget ) != SURVIVAL_PICKUP_NONE && !IsPickupInFlight( pTarget ) )
		{
			StartPull( pTarget );
			return;
		}
	}

	BaseClass::PlayerUse();
}

void CHLSurvival_Player::StartPull( CBaseEntity *pEntity )
{
	// Take it out of physics and fly it in by hand.
	pEntity->VPhysicsDestroyObject();
	pEntity->SetMoveType( MOVETYPE_NONE );
	pEntity->AddSolidFlags( FSOLID_NOT_SOLID );
	pEntity->SetAbsVelocity( vec3_origin );
	pEntity->SetGroundEntity( NULL );
	pEntity->SetThink( NULL );
	pEntity->SetTouch( NULL );

	m_hPulling = pEntity;
	m_flPullStart = gpGlobals->curtime;
	m_vecPullStart = pEntity->GetAbsOrigin();
	s_PickupsInFlight.AddToTail( pEntity );

	m_hSurvivalPickup = NULL;
	m_iSurvivalPickupType = SURVIVAL_PICKUP_NONE;
}

void CHLSurvival_Player::FinishPull( void )
{
	ReleasePull( true );
}

void CHLSurvival_Player::ReleasePull( bool bTryGive )
{
	CBaseEntity *pEntity = m_hPulling.Get();
	m_hPulling = NULL;
	m_flPullStart = 0.0f;
	if ( !pEntity )
		return;

	s_PickupsInFlight.FindAndRemove( pEntity );
	pEntity->RemoveSolidFlags( FSOLID_NOT_SOLID );

	bool bTaken = false;
	CBaseCombatWeapon *pWeapon = pEntity->MyCombatWeaponPointer();
	CItem *pItem = pWeapon ? NULL : dynamic_cast<CItem *>( pEntity );

	if ( bTryGive )
	{
		bool bOld = g_bSurvivalAllowPickup;
		g_bSurvivalAllowPickup = true;
		if ( pWeapon )
		{
			bTaken = BumpWeapon( pWeapon );

			// Category full: swap with the one in hand (or one of that kind).
			if ( !bTaken && !Weapon_OwnsThisType( pWeapon->GetClassname() ) )
			{
				int iCategory = Survival_GetWeaponCategory( pWeapon->GetClassname() );
				int iLimit = Survival_GetCategorySlots( iCategory );
				CBaseCombatWeapon *pReplace = ( iLimit > 0 && Survival_CountWeaponsInCategory( this, iCategory ) >= iLimit ) ? Survival_GetWeaponToReplace( this, iCategory ) : NULL;
				if ( pReplace )
				{
					Vector vecFwd;
					EyeVectors( &vecFwd );
					Vector vecToss = vecFwd * 120.0f + Vector( 0, 0, 80.0f );
					Weapon_Drop( pReplace, NULL, &vecToss );
					pWeapon->RemoveSolidFlags( FSOLID_NOT_SOLID );
					bTaken = BumpWeapon( pWeapon );
					if ( bTaken )
						Weapon_Switch( pWeapon );
				}
			}
		}
		else if ( pItem )
		{
			pItem->ItemTouch( this );
			bTaken = pItem->IsMarkedForDeletion() || pItem->IsEffectActive( EF_NODRAW );
		}
		g_bSurvivalAllowPickup = bOld;

		if ( pWeapon && pWeapon->GetOwner() == this )
			bTaken = true;
	}

	if ( bTaken )
		return;

	if ( bTryGive )
		ClientPrint( this, HUD_PRINTCENTER, "You can't carry any more of that" );

	// Couldn't take it: drop it in front of the player.
	Vector vecForward;
	EyeVectors( &vecForward );
	Vector vecToss = vecForward * 60.0f + Vector( 0, 0, 60.0f );
	if ( pWeapon )
	{
		pWeapon->Drop( vecToss );
	}
	else
	{
		pEntity->SetMoveType( MOVETYPE_VPHYSICS );
		IPhysicsObject *pPhys = pEntity->VPhysicsInitNormal( SOLID_VPHYSICS, pEntity->GetSolidFlags(), false );
		if ( pPhys )
		{
			pPhys->Wake();
			pPhys->SetVelocity( &vecToss, NULL );
		}
		else
		{
			pEntity->SetMoveType( MOVETYPE_FLYGRAVITY );
			pEntity->SetAbsVelocity( vecToss );
		}
		if ( pItem )
			pItem->SetTouch( &CItem::ItemTouch );
	}
}

CBaseEntity *CHLSurvival_Player::GiveNamedItem( const char *szName, int iSubType )
{
	// Things handed over by code (shop, loadout, give, map equip) skip the +use rule.
	bool bOld = g_bSurvivalAllowPickup;
	g_bSurvivalAllowPickup = true;
	CBaseEntity *pResult = BaseClass::GiveNamedItem( szName, iSubType );
	g_bSurvivalAllowPickup = bOld;
	return pResult;
}

void CHLSurvival_Player::UpdateOnRemove( void )
{
	ReleasePull( false );
	BaseClass::UpdateOnRemove();
}

void CHLSurvival_Player::Precache( void )
{
	BaseClass::Precache();
	PrecacheScriptSound( "Player.SurvivalSlide" );
	PrecacheScriptSound( "Player.SurvivalMantle" );
	PrecacheScriptSound( "Player.SurvivalDoubleJump" );
	PrecacheScriptSound( "Weapon_Crowbar.Single" );
	PrecacheScriptSound( "Weapon_Crowbar.Melee_Hit" );
}

//=============================================================================
// Melee shove (Left 4 Dead style). The client sends it as IN_ATTACK3 (right
// click is remapped in ClientModeShared::CreateMove). Knocks back and staggers
// whatever is in front of you, with a short cooldown.
//=============================================================================
ConVar sv_survival_shove( "sv_survival_shove", "1", FCVAR_NOTIFY | FCVAR_REPLICATED, "Right click shoves (melee) instead of secondary fire." );
ConVar sv_survival_shove_damage( "sv_survival_shove_damage", "12", FCVAR_NOTIFY, "Damage of a shove." );
ConVar sv_survival_shove_range( "sv_survival_shove_range", "72", FCVAR_NOTIFY, "Reach of a shove." );
ConVar sv_survival_shove_cooldown( "sv_survival_shove_cooldown", "0.7", FCVAR_NOTIFY | FCVAR_REPLICATED, "Seconds between shoves." );
ConVar sv_survival_shove_force( "sv_survival_shove_force", "110", FCVAR_NOTIFY, "Knockback speed given to small enemies." );

void CHLSurvival_Player::UpdateShove( void )
{
	if ( !sv_survival_shove.GetBool() || !( m_afButtonPressed & IN_ATTACK3 ) )
		return;
	if ( !IsAlive() || IsObserver() || gpGlobals->curtime < m_flNextShove )
		return;
	if ( HLSurvivalRules() && HLSurvivalRules()->IsPlayerDowned( this ) )
		return;

	m_flNextShove = gpGlobals->curtime + sv_survival_shove_cooldown.GetFloat();

	// Don't let a gun fire in the middle of the shove.
	if ( GetActiveWeapon() )
		GetActiveWeapon()->m_flNextPrimaryAttack = MAX( GetActiveWeapon()->m_flNextPrimaryAttack.Get(), gpGlobals->curtime + 0.35f );

	EmitSound( "Weapon_Crowbar.Single" );

	Vector vecEye = EyePosition();
	Vector vecForward;
	EyeVectors( &vecForward );
	float flRange = sv_survival_shove_range.GetFloat();

	CBaseEntity *pList[64];
	int nCount = UTIL_EntitiesInSphere( pList, ARRAYSIZE( pList ), vecEye + vecForward * ( flRange * 0.5f ), flRange * 0.75f, 0 );

	bool bHitAnything = false;
	for ( int i = 0; i < nCount; i++ )
	{
		CBaseEntity *pEnt = pList[i];
		if ( !pEnt || pEnt == this || pEnt->IsPlayer() || !pEnt->IsSolid() )
			continue;

		Vector vecTo = pEnt->WorldSpaceCenter() - vecEye;
		float flDist = vecTo.NormalizeInPlace();
		if ( flDist > flRange + pEnt->BoundingRadius() * 0.5f || DotProduct( vecTo, vecForward ) < 0.55f )
			continue;

		trace_t tr;
		UTIL_TraceLine( vecEye, pEnt->WorldSpaceCenter(), MASK_SOLID_BRUSHONLY, this, COLLISION_GROUP_NONE, &tr );
		if ( tr.fraction < 1.0f )
			continue;	// wall in the way

		Vector vecPush = vecForward;
		vecPush.z = 0.0f;
		VectorNormalize( vecPush );

		CAI_BaseNPC *pNPC = pEnt->MyNPCPointer();
		if ( pNPC )
		{
			if ( pNPC->IRelationType( this ) == D_LI )
				continue;	// don't shove friendlies

			CTakeDamageInfo info( this, this, sv_survival_shove_damage.GetFloat(), DMG_CLUB );
			info.SetDamagePosition( pEnt->WorldSpaceCenter() );
			info.SetDamageForce( vecPush * 6000.0f );
			pNPC->TakeDamage( info );

			if ( pNPC->IsAlive() )
			{
				// Stagger: interrupt whatever it was doing and shove it back.
				pNPC->SetSchedule( SCHED_SMALL_FLINCH );
				pNPC->ApplyAbsVelocityImpulse( vecPush * sv_survival_shove_force.GetFloat() );
			}
			bHitAnything = true;
			continue;
		}

		IPhysicsObject *pPhys = pEnt->VPhysicsGetObject();
		if ( pPhys && pPhys->IsMoveable() )
		{
			pPhys->ApplyForceCenter( vecPush * pPhys->GetMass() * 250.0f );
			bHitAnything = true;
		}
	}

	if ( bHitAnything )
		EmitSound( "Weapon_Crowbar.Melee_Hit" );
}
