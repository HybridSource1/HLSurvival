//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//

#include "cbase.h"
#include "in_buttons.h"
#include "takedamageinfo.h"
#include "ammodef.h"
#include "hl2mp_gamerules.h"


#ifdef CLIENT_DLL
extern IVModelInfoClient* modelinfo;
#else
extern IVModelInfo* modelinfo;
#endif


#if defined( CLIENT_DLL )

	#include "vgui/ISurface.h"
	#include "vgui_controls/Controls.h"
	#include "c_hl2mp_player.h"
	#include "hud_crosshair.h"

#else

	#include "hl2mp_player.h"
	#include "vphysics/constraints.h"

#endif

#include "weapon_hl2mpbase.h"

#if defined( HLSURVIVAL ) && !defined( CLIENT_DLL )
#include "ai_basenpc.h"
#include "soundent.h"
#include "npcevent.h"
#endif


// ----------------------------------------------------------------------------- //
// Global functions.
// ----------------------------------------------------------------------------- //

bool IsAmmoType( int iAmmoType, const char *pAmmoName )
{
	return GetAmmoDef()->Index( pAmmoName ) == iAmmoType;
}

static const char * s_WeaponAliasInfo[] = 
{
	"none",	//	WEAPON_NONE = 0,

	//Melee
	"shotgun",	//WEAPON_AMERKNIFE,
	
	NULL,		// end of list marker
};


// ----------------------------------------------------------------------------- //
// CWeaponHL2MPBase tables.
// ----------------------------------------------------------------------------- //

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponHL2MPBase, DT_WeaponHL2MPBase )

BEGIN_NETWORK_TABLE( CWeaponHL2MPBase, DT_WeaponHL2MPBase )

#ifdef CLIENT_DLL
  
#else
	// world weapon models have no aminations
  //	SendPropExclude( "DT_AnimTimeMustBeFirst", "m_flAnimTime" ),
//	SendPropExclude( "DT_BaseAnimating", "m_nSequence" ),
//	SendPropExclude( "DT_LocalActiveWeaponData", "m_flTimeWeaponIdle" ),
#endif
	
END_NETWORK_TABLE()

BEGIN_PREDICTION_DATA( CWeaponHL2MPBase ) 
END_PREDICTION_DATA()

LINK_ENTITY_TO_CLASS( weapon_hl2mp_base, CWeaponHL2MPBase );


#ifdef GAME_DLL

	BEGIN_DATADESC( CWeaponHL2MPBase )

	END_DATADESC()

#endif

// ----------------------------------------------------------------------------- //
// CWeaponHL2MPBase implementation. 
// ----------------------------------------------------------------------------- //
CWeaponHL2MPBase::CWeaponHL2MPBase()
{
	SetPredictionEligible( true );
	AddSolidFlags( FSOLID_TRIGGER ); // Nothing collides with these but it gets touches.

	m_flNextResetCheckTime = 0.0f;
}


bool CWeaponHL2MPBase::IsPredicted() const
{ 
	return true;
}

void CWeaponHL2MPBase::WeaponSound( WeaponSound_t sound_type, float soundtime /* = 0.0f */ )
{
#ifdef CLIENT_DLL

		// If we have some sounds from the weapon classname.txt file, play a random one of them
		const char *shootsound = GetWpnData().aShootSounds[ sound_type ]; 
		if ( !shootsound || !shootsound[0] )
			return;

		CBroadcastRecipientFilter filter; // this is client side only
		if ( !te->CanPredict() )
			return;
				
		CBaseEntity::EmitSound( filter, GetPlayerOwner()->entindex(), shootsound, &GetPlayerOwner()->GetAbsOrigin() ); 
#else
		BaseClass::WeaponSound( sound_type, soundtime );
#endif
}


CBasePlayer* CWeaponHL2MPBase::GetPlayerOwner() const
{
	return dynamic_cast< CBasePlayer* >( GetOwner() );
}

CHL2MP_Player* CWeaponHL2MPBase::GetHL2MPPlayerOwner() const
{
	return dynamic_cast< CHL2MP_Player* >( GetOwner() );
}

#ifdef CLIENT_DLL
	
void CWeaponHL2MPBase::OnDataChanged( DataUpdateType_t type )
{
	BaseClass::OnDataChanged( type );

	if ( GetPredictable() && !ShouldPredict() )
		ShutdownPredictable();
}


bool CWeaponHL2MPBase::ShouldPredict()
{
	if ( GetOwner() && GetOwner() == C_BasePlayer::GetLocalPlayer() )
		return true;

	return BaseClass::ShouldPredict();
}


#else
	
void CWeaponHL2MPBase::Spawn()
{
	BaseClass::Spawn();

	// Set this here to allow players to shoot dropped weapons
	SetCollisionGroup( COLLISION_GROUP_WEAPON );
}

void CWeaponHL2MPBase::Materialize( void )
{
	if ( IsEffectActive( EF_NODRAW ) )
	{
		// changing from invisible state to visible.
		EmitSound( "AlyxEmp.Charge" );
		
		RemoveEffects( EF_NODRAW );
		DoMuzzleFlash();
	}

	if ( HasSpawnFlags( SF_NORESPAWN ) == false )
	{
		VPhysicsInitNormal( SOLID_BBOX, GetSolidFlags() | FSOLID_TRIGGER, false );
		SetMoveType( MOVETYPE_VPHYSICS );

		HL2MPRules()->AddLevelDesignerPlacedObject( this );
	}

	if ( HasSpawnFlags( SF_NORESPAWN ) == false )
	{
		if ( GetOriginalSpawnOrigin() == vec3_origin )
		{
			m_vOriginalSpawnOrigin = GetAbsOrigin();
			m_vOriginalSpawnAngles = GetAbsAngles();
		}
	}

	SetPickupTouch();

	SetThink (NULL);
}

int CWeaponHL2MPBase::ObjectCaps()
{
	return BaseClass::ObjectCaps() & ~FCAP_IMPULSE_USE;
}

#endif

void CWeaponHL2MPBase::FallInit( void )
{
#ifndef CLIENT_DLL
	SetModel( GetWorldModel() );
	VPhysicsDestroyObject();

	if ( HasSpawnFlags( SF_NORESPAWN ) == false )
	{
		SetMoveType( MOVETYPE_NONE );
		SetSolid( SOLID_BBOX );
		AddSolidFlags( FSOLID_TRIGGER );

		UTIL_DropToFloor( this, MASK_SOLID );
	}
	else
	{
		if ( !VPhysicsInitNormal( SOLID_BBOX, GetSolidFlags() | FSOLID_TRIGGER, false ) )
		{
			SetMoveType( MOVETYPE_NONE );
			SetSolid( SOLID_BBOX );
			AddSolidFlags( FSOLID_TRIGGER );
		}
		else
		{
	#if !defined( CLIENT_DLL )
			// Constrained start?
			if ( HasSpawnFlags( SF_WEAPON_START_CONSTRAINED ) )
			{
				//Constrain the weapon in place
				IPhysicsObject *pReferenceObject, *pAttachedObject;
				
				pReferenceObject = g_PhysWorldObject;
				pAttachedObject = VPhysicsGetObject();

				if ( pReferenceObject && pAttachedObject )
				{
					constraint_fixedparams_t fixed;
					fixed.Defaults();
					fixed.InitWithCurrentObjectState( pReferenceObject, pAttachedObject );
					
					fixed.constraint.forceLimit	= lbs2kg( 10000 );
					fixed.constraint.torqueLimit = lbs2kg( 10000 );

					IPhysicsConstraint *pConstraint = GetConstraint();

					pConstraint = physenv->CreateFixedConstraint( pReferenceObject, pAttachedObject, NULL, fixed );

					pConstraint->SetGameData( (void *) this );
				}
			}
	#endif //CLIENT_DLL
		}
	}

	SetPickupTouch();
	
	SetThink( &CBaseCombatWeapon::FallThink );

	SetNextThink( gpGlobals->curtime + 0.1f );

#endif
}

const CHL2MPSWeaponInfo &CWeaponHL2MPBase::GetHL2MPWpnData() const
{
	const FileWeaponInfo_t *pWeaponInfo = &GetWpnData();
	const CHL2MPSWeaponInfo *pHL2MPInfo;

	#ifdef _DEBUG
		pHL2MPInfo = dynamic_cast< const CHL2MPSWeaponInfo* >( pWeaponInfo );
		Assert( pHL2MPInfo );
	#else
		pHL2MPInfo = static_cast< const CHL2MPSWeaponInfo* >( pWeaponInfo );
	#endif

	return *pHL2MPInfo;
}
void CWeaponHL2MPBase::FireBullets( const FireBulletsInfo_t &info )
{
	FireBulletsInfo_t modinfo = info;

	modinfo.m_iPlayerDamage = GetHL2MPWpnData().m_iPlayerDamage;

	BaseClass::FireBullets( modinfo );
}


#if defined( CLIENT_DLL )

#include "c_te_effect_dispatch.h"

#define NUM_MUZZLE_FLASH_TYPES 4

bool CWeaponHL2MPBase::OnFireEvent( C_BaseViewModel *pViewModel, const Vector& origin, const QAngle& angles, int event, const char *options )
{
	return BaseClass::OnFireEvent( pViewModel, origin, angles, event, options );
}


void UTIL_ClipPunchAngleOffset( QAngle &in, const QAngle &punch, const QAngle &clip )
{
	QAngle	final = in + punch;

	//Clip each component
	for ( int i = 0; i < 3; i++ )
	{
		if ( final[i] > clip[i] )
		{
			final[i] = clip[i];
		}
		else if ( final[i] < -clip[i] )
		{
			final[i] = -clip[i];
		}

		//Return the result
		in[i] = final[i] - punch[i];
	}
}

#endif

#if defined( HLSURVIVAL ) && !defined( CLIENT_DLL )
//=============================================================================
// NPC use of HL2MP weapons (ported from HL2's server/hl2/weapon_*.cpp).
//=============================================================================
static ConVar sv_survival_debug_npcfire( "sv_survival_debug_npcfire", "0", 0, "Print NPC weapon anim events and shots (HL Survival debugging)." );

int CWeaponHL2MPBase::CapabilitiesGet( void )
{
	if ( IsNPCRangedWeapon() )
		return bits_CAP_WEAPON_RANGE_ATTACK1;

	return BaseClass::CapabilitiesGet();
}

void CWeaponHL2MPBase::FireNPCPrimaryAttack( CBaseCombatCharacter *pOperator, bool bUseWeaponAngles, const char *pszAttachment )
{
	CAI_BaseNPC *pNPC = pOperator ? pOperator->MyNPCPointer() : NULL;
	if ( !pNPC )
		return;

	Vector vecShootOrigin, vecShootDir;
	if ( bUseWeaponAngles )
	{
		QAngle angShootDir;
		GetAttachment( LookupAttachment( "muzzle" ), vecShootOrigin, angShootDir );
		AngleVectors( angShootDir, &vecShootDir );
	}
	else
	{
		// Support old-style attachment point firing from the animation event.
		QAngle angDiscard;
		if ( !pszAttachment || !pszAttachment[0] || !pOperator->GetAttachment( pszAttachment, vecShootOrigin, angDiscard ) )
		{
			vecShootOrigin = pOperator->Weapon_ShootPosition();
		}
		vecShootDir = pNPC->GetActualShootTrajectory( vecShootOrigin );
	}

	if ( sv_survival_debug_npcfire.GetBool() )
	{
		Msg( "[NPCFire] %s fires %s: %d bullet(s), ammo type %d, damage vs player %.1f\n",
			pOperator->GetClassname(), GetClassname(), GetNPCBulletsPerShot(), m_iPrimaryAmmoType,
			g_pGameRules->GetAmmoDamage( pOperator, UTIL_GetNearestPlayer( pOperator->GetAbsOrigin() ), m_iPrimaryAmmoType ) );
	}

	WeaponSound( SINGLE_NPC );
	CSoundEnt::InsertSound( SOUND_COMBAT | SOUND_CONTEXT_GUNFIRE, pOperator->GetAbsOrigin(), SOUNDENT_VOLUME_MACHINEGUN, 0.2, pOperator, SOUNDENT_CHANNEL_WEAPON, pOperator->GetEnemy() );

	pOperator->FireBullets( GetNPCBulletsPerShot(), vecShootOrigin, vecShootDir, GetNPCBulletSpread(), MAX_TRACE_LENGTH, m_iPrimaryAmmoType, 2, entindex(), 0 );
	pOperator->DoMuzzleFlash();

	m_iClip1 = MAX( 0, m_iClip1 - 1 );
}

void CWeaponHL2MPBase::Operator_ForceNPCFire( CBaseCombatCharacter *pOperator, bool bSecondary )
{
	if ( !IsNPCRangedWeapon() )
	{
		BaseClass::Operator_ForceNPCFire( pOperator, bSecondary );
		return;
	}

	if ( bSecondary )
	{
		FireNPCSecondaryAttack( pOperator, true );
		return;
	}

	// Ensure we have enough rounds in the clip
	m_iClip1++;
	FireNPCPrimaryAttack( pOperator, true );
}

void CWeaponHL2MPBase::SurvivalNPCFallbackFire( CAI_BaseNPC *pNPC )
{
	if ( !pNPC || !IsNPCRangedWeapon() || !pNPC->GetEnemy() )
		return;

	// The animation's own fire events worked recently: leave it alone.
	if ( gpGlobals->curtime - m_flSurvivalLastEventShot < 3.0f )
		return;

	bool bAttacking = ( pNPC->GetActivity() == ACT_RANGE_ATTACK1 ) ||
		pNPC->IsPlayingGesture( ACT_GESTURE_RANGE_ATTACK1 ) ||
		pNPC->IsPlayingGesture( pNPC->Weapon_TranslateActivity( ACT_GESTURE_RANGE_ATTACK1 ) );
	if ( !bAttacking )
		return;

	float flRate = MAX( GetFireRate(), 0.08f );
	if ( gpGlobals->curtime - m_flSurvivalLastFallbackShot < flRate * 1.25f )
		return;
	m_flSurvivalLastFallbackShot = gpGlobals->curtime;

	if ( !m_bSurvivalFallbackWarned )
	{
		m_bSurvivalFallbackWarned = true;
		CStudioHdr *pHdr = pNPC->GetModelPtr();
		int nEvents = ( pHdr && pNPC->GetSequence() >= 0 && pNPC->GetSequence() < pHdr->GetNumSeq() ) ? pHdr->pSeqdesc( pNPC->GetSequence() ).numevents : -1;
		Warning( "[Survival] %s (%s) got no fire event from sequence '%s' (%d events, model %s); using fallback fire.\n",
			pNPC->GetClassname(), GetClassname(), pNPC->GetSequenceName( pNPC->GetSequence() ), nEvents, STRING( pNPC->GetModelName() ) );
	}

	m_iClip1++;
	FireNPCPrimaryAttack( pNPC, false );
}

void CWeaponHL2MPBase::Operator_HandleAnimEvent( animevent_t *pEvent, CBaseCombatCharacter *pOperator )
{
	m_flSurvivalLastEventShot = gpGlobals->curtime;
	if ( sv_survival_debug_npcfire.GetBool() )
	{
		Msg( "[NPCFire] %s event %d (type %d, options '%s') on %s, ranged %d\n",
			pOperator ? pOperator->GetClassname() : "?", pEvent->event, pEvent->type,
			pEvent->options ? pEvent->options : "", GetClassname(), IsNPCRangedWeapon() ? 1 : 0 );
	}

	if ( IsNPCRangedWeapon() )
	{
		switch ( pEvent->event )
		{
		case EVENT_WEAPON_SMG1:
		case EVENT_WEAPON_SMG2:
		case EVENT_WEAPON_AR1:
		case EVENT_WEAPON_AR2:
		case EVENT_WEAPON_PISTOL_FIRE:
		case EVENT_WEAPON_SHOTGUN_FIRE:
			FireNPCPrimaryAttack( pOperator, false, pEvent->options );
			return;

		case EVENT_WEAPON_AR2_ALTFIRE:
			FireNPCSecondaryAttack( pOperator, false );
			return;
		}
	}

	BaseClass::Operator_HandleAnimEvent( pEvent, pOperator );
}
#endif // HLSURVIVAL && !CLIENT_DLL
