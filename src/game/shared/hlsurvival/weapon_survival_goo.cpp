//========= HL Survival ======================================================//
//
// Purpose: Goo cannon. Sprays globs of quick-setting goo: build climbable
//          lumps on walls, or coat enemies until they freeze solid. Ammo
//          refills on its own when you stop firing. Uses the gravity gun
//          models.
//
//=============================================================================//

#include "cbase.h"
#include "in_buttons.h"
#include "weapon_hl2mpbasehlmpcombatweapon.h"

#ifdef CLIENT_DLL
	#include "c_hl2mp_player.h"
	#define CWeaponSurvivalGoo C_WeaponSurvivalGoo
#else
	#include "hl2mp_player.h"
	extern void Survival_FireGoo( const Vector &vecOrigin, const Vector &vecVelocity, CBaseEntity *pOwner );
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar sv_survival_goo_firerate( "sv_survival_goo_firerate", "0.11", FCVAR_REPLICATED | FCVAR_NOTIFY, "Seconds between goo globs." );
ConVar sv_survival_goo_speed( "sv_survival_goo_speed", "1000", FCVAR_REPLICATED | FCVAR_NOTIFY, "Launch speed of goo globs." );
ConVar sv_survival_goo_regen( "sv_survival_goo_regen", "0.12", FCVAR_REPLICATED | FCVAR_NOTIFY, "Seconds per point of goo regenerated when not firing." );

class CWeaponSurvivalGoo : public CBaseHL2MPCombatWeapon
{
	DECLARE_CLASS( CWeaponSurvivalGoo, CBaseHL2MPCombatWeapon );
public:
	CWeaponSurvivalGoo();

	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();
#ifndef CLIENT_DLL
	DECLARE_ACTTABLE();
#endif

	virtual void	Precache( void );
	virtual void	PrimaryAttack( void );
	virtual void	SecondaryAttack( void ) {}
	virtual bool	Reload( void ) { return false; }
	virtual void	ItemPostFrame( void );
	virtual void	ItemHolsterFrame( void );
	virtual float	GetFireRate( void ) { return sv_survival_goo_firerate.GetFloat(); }

private:
	void			Regenerate( void );

	float	m_flLastFire;
	float	m_flNextRegen;

	CWeaponSurvivalGoo( const CWeaponSurvivalGoo & );
};

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponSurvivalGoo, DT_WeaponSurvivalGoo )

BEGIN_NETWORK_TABLE( CWeaponSurvivalGoo, DT_WeaponSurvivalGoo )
END_NETWORK_TABLE()

BEGIN_PREDICTION_DATA( CWeaponSurvivalGoo )
END_PREDICTION_DATA()

LINK_ENTITY_TO_CLASS( weapon_survival_goo, CWeaponSurvivalGoo );
PRECACHE_WEAPON_REGISTER( weapon_survival_goo );

#ifndef CLIENT_DLL
acttable_t CWeaponSurvivalGoo::m_acttable[] =
{
	{ ACT_HL2MP_IDLE,					ACT_HL2MP_IDLE_PHYSGUN,					false },
	{ ACT_HL2MP_RUN,					ACT_HL2MP_RUN_PHYSGUN,					false },
	{ ACT_HL2MP_IDLE_CROUCH,			ACT_HL2MP_IDLE_CROUCH_PHYSGUN,			false },
	{ ACT_HL2MP_WALK_CROUCH,			ACT_HL2MP_WALK_CROUCH_PHYSGUN,			false },
	{ ACT_HL2MP_GESTURE_RANGE_ATTACK,	ACT_HL2MP_GESTURE_RANGE_ATTACK_PHYSGUN,	false },
	{ ACT_HL2MP_GESTURE_RELOAD,			ACT_HL2MP_GESTURE_RELOAD_PHYSGUN,		false },
	{ ACT_HL2MP_JUMP,					ACT_HL2MP_JUMP_PHYSGUN,					false },
};
IMPLEMENT_ACTTABLE( CWeaponSurvivalGoo );
#endif

CWeaponSurvivalGoo::CWeaponSurvivalGoo()
{
	m_bFiresUnderwater = true;
	m_flLastFire = 0.0f;
	m_flNextRegen = 0.0f;
}

void CWeaponSurvivalGoo::Precache( void )
{
	BaseClass::Precache();
#ifndef CLIENT_DLL
	UTIL_PrecacheOther( "survival_goo" );
#endif
}

void CWeaponSurvivalGoo::PrimaryAttack( void )
{
	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );
	if ( !pPlayer )
		return;

	if ( pPlayer->GetAmmoCount( m_iPrimaryAmmoType ) <= 0 )
	{
		WeaponSound( EMPTY );
		m_flNextPrimaryAttack = gpGlobals->curtime + 0.3f;
		return;
	}

	WeaponSound( SINGLE );
	SendWeaponAnim( ACT_VM_PRIMARYATTACK );
	pPlayer->SetAnimation( PLAYER_ATTACK1 );

	m_flNextPrimaryAttack = gpGlobals->curtime + GetFireRate();
	m_flLastFire = gpGlobals->curtime;

#ifndef CLIENT_DLL
	pPlayer->RemoveAmmo( 1, m_iPrimaryAmmoType );

	Vector vecForward, vecRight, vecUp;
	pPlayer->EyeVectors( &vecForward, &vecRight, &vecUp );

	// Slight spread so a held stream spatters instead of stacking in one spot.
	Vector vecDir = vecForward + vecRight * RandomFloat( -0.025f, 0.025f ) + vecUp * RandomFloat( -0.02f, 0.03f );
	VectorNormalize( vecDir );

	Vector vecSrc = pPlayer->Weapon_ShootPosition() + vecForward * 18.0f + vecRight * 6.0f - vecUp * 6.0f;

	// Don't spawn inside a wall right in front of us.
	trace_t tr;
	UTIL_TraceLine( pPlayer->Weapon_ShootPosition(), vecSrc, MASK_SOLID, pPlayer, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction < 1.0f )
		vecSrc = tr.endpos - vecForward * 4.0f;

	Vector vecVelocity = vecDir * sv_survival_goo_speed.GetFloat() + pPlayer->GetAbsVelocity() * 0.5f;
	Survival_FireGoo( vecSrc, vecVelocity, pPlayer );
#endif
}

void CWeaponSurvivalGoo::Regenerate( void )
{
#ifndef CLIENT_DLL
	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );
	if ( !pPlayer || gpGlobals->curtime - m_flLastFire < 0.8f || gpGlobals->curtime < m_flNextRegen )
		return;

	m_flNextRegen = gpGlobals->curtime + sv_survival_goo_regen.GetFloat();
	pPlayer->GiveAmmo( 1, m_iPrimaryAmmoType, true );
#endif
}

void CWeaponSurvivalGoo::ItemPostFrame( void )
{
	Regenerate();

	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );
	if ( pPlayer && ( pPlayer->m_nButtons & IN_ATTACK ) && m_flNextPrimaryAttack <= gpGlobals->curtime )
	{
		PrimaryAttack();
		return;
	}

	WeaponIdle();
}

void CWeaponSurvivalGoo::ItemHolsterFrame( void )
{
	BaseClass::ItemHolsterFrame();
	Regenerate();	// refills on your back too
}
