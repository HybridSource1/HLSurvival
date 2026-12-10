//========= HL Survival ======================================================//
//
// Purpose: Combat feedback.
//          - Hit marker: four small white ticks when your shot lands.
//          - Kill marker: a red X that pops and lingers briefly (TLOU2-style).
//          - Damage direction: red arcs around the crosshair pointing at
//            whoever is hurting you; they track as you turn and fade out.
//
//=============================================================================//

#include "cbase.h"
#include "hud.h"
#include "hudelement.h"
#include "hud_macros.h"
#include "iclientmode.h"
#include "survival_ui.h"
#include "c_basecombatweapon.h"
#include "engine/IEngineSound.h"
#include "c_hl2mp_player.h"
#include <vgui_controls/Panel.h>
#include <vgui/ISurface.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

ConVar cl_survival_hitmarker( "cl_survival_hitmarker", "1", FCVAR_ARCHIVE, "Show a hit marker when your shots land." );
ConVar cl_survival_hitsound( "cl_survival_hitsound", "1", FCVAR_ARCHIVE, "Play a soft tick when your shots land and a chime on kills." );
ConVar cl_survival_killmarker( "cl_survival_killmarker", "1", FCVAR_ARCHIVE, "Show a red X when you get a kill." );
ConVar cl_survival_hitmarker_debug( "cl_survival_hitmarker_debug", "0", 0, "Print a line when a hit marker message arrives." );
ConVar cl_survival_damage_direction( "cl_survival_damage_direction", "1", FCVAR_ARCHIVE, "Show red arcs pointing to where damage came from." );

#define SURVIVAL_HIT_KILL		1
#define SURVIVAL_HIT_HEADSHOT	2

static int GetWhiteTexture()
{
	static int s_iTex = -1;
	if ( s_iTex == -1 )
	{
		s_iTex = surface()->CreateNewTextureID();
		surface()->DrawSetTextureFile( s_iTex, "vgui/white", true, false );
	}
	return s_iTex;
}

static void DrawThickLine( float x0, float y0, float x1, float y1, float flThick )
{
	Vector2D dir( x1 - x0, y1 - y0 );
	float len = dir.Length();
	if ( len < 0.001f )
		return;
	dir /= len;
	Vector2D n( -dir.y * flThick * 0.5f, dir.x * flThick * 0.5f );

	Vertex_t v[4];
	v[0].Init( Vector2D( x0 + n.x, y0 + n.y ) );
	v[1].Init( Vector2D( x1 + n.x, y1 + n.y ) );
	v[2].Init( Vector2D( x1 - n.x, y1 - n.y ) );
	v[3].Init( Vector2D( x0 - n.x, y0 - n.y ) );
	surface()->DrawTexturedPolygon( 4, v );
}

//=============================================================================
// Hit / kill marker
//=============================================================================
class CHudSurvivalHitMarker : public CHudElement, public Panel
{
	DECLARE_CLASS_SIMPLE( CHudSurvivalHitMarker, Panel );

public:
	CHudSurvivalHitMarker( const char *pElementName );

	virtual void	Init( void );
	virtual void	VidInit( void );
	virtual void	ApplySchemeSettings( IScheme *pScheme );
	virtual bool	ShouldDraw( void );
	virtual void	Paint( void );

	void			MsgFunc_SurvivalHit( bf_read &msg );
	void			OnHit( int iFlags );

private:
	void			DrawX( int cx, int cy, float flGap, float flLen, float flThick, Color col );

	void			CheckCounters( void );

	float	m_flHitTime;
	float	m_flKillTime;
	bool	m_bHeadshot;
	int		m_iLastHitCount;
	int		m_iLastKillCount;
	bool	m_bHaveCounters;
};

DECLARE_HUDELEMENT( CHudSurvivalHitMarker );
DECLARE_HUD_MESSAGE( CHudSurvivalHitMarker, SurvivalHit );

static const float HIT_DURATION = 0.22f;
static const float KILL_DURATION = 0.55f;

CHudSurvivalHitMarker::CHudSurvivalHitMarker( const char *pElementName ) : CHudElement( pElementName ), BaseClass( NULL, "HudSurvivalHitMarker" )
{
	SetParent( g_pClientMode->GetViewport() );
	SetHiddenBits( HIDEHUD_PLAYERDEAD );
	m_flHitTime = m_flKillTime = -100.0f;
	m_bHeadshot = false;
	m_iLastHitCount = m_iLastKillCount = 0;
	m_bHaveCounters = false;
}

void CHudSurvivalHitMarker::Init( void )
{
	HOOK_HUD_MESSAGE( CHudSurvivalHitMarker, SurvivalHit );
}

void CHudSurvivalHitMarker::VidInit( void )
{
	m_flHitTime = m_flKillTime = -100.0f;
	m_bHaveCounters = false;
	C_BaseEntity::PrecacheScriptSound( "Player.SurvivalHit" );
	C_BaseEntity::PrecacheScriptSound( "Player.SurvivalHeadshot" );
	C_BaseEntity::PrecacheScriptSound( "Player.SurvivalKill" );
}

static void PlayHitSound( const char *pszSound )
{
	static float s_flLastSound = -100.0f;
	if ( !cl_survival_hitsound.GetBool() || gpGlobals->realtime - s_flLastSound < 0.05f )
		return;	// shotgun pellets: one tick per blast
	s_flLastSound = gpGlobals->realtime;

	CLocalPlayerFilter filter;
	C_BaseEntity::EmitSound( filter, SOUND_FROM_LOCAL_PLAYER, pszSound );
}

void CHudSurvivalHitMarker::ApplySchemeSettings( IScheme *pScheme )
{
	BaseClass::ApplySchemeSettings( pScheme );
	SetPaintBackgroundEnabled( false );
	SetMouseInputEnabled( false );
	SetKeyBoardInputEnabled( false );
	int w, h;
	surface()->GetScreenSize( w, h );
	SetBounds( 0, 0, w, h );
}

void CHudSurvivalHitMarker::MsgFunc_SurvivalHit( bf_read &msg )
{
	OnHit( msg.ReadByte() );
}

void CHudSurvivalHitMarker::OnHit( int iFlags )
{
	if ( cl_survival_hitmarker_debug.GetBool() )
		Msg( "[Survival] hit marker received (flags %d)\n", iFlags );
	if ( iFlags & SURVIVAL_HIT_KILL )
	{
		if ( cl_survival_killmarker.GetBool() )
			m_flKillTime = gpGlobals->realtime;
		PlayHitSound( "Player.SurvivalKill" );
	}
	else
	{
		if ( cl_survival_hitmarker.GetBool() )
		{
			m_flHitTime = gpGlobals->realtime;
			m_bHeadshot = ( iFlags & SURVIVAL_HIT_HEADSHOT ) != 0;
		}
		PlayHitSound( ( iFlags & SURVIVAL_HIT_HEADSHOT ) ? "Player.SurvivalHeadshot" : "Player.SurvivalHit" );
	}
}

void CHudSurvivalHitMarker::CheckCounters( void )
{
	C_HL2MP_Player *pPlayer = dynamic_cast<C_HL2MP_Player *>( C_BasePlayer::GetLocalPlayer() );
	if ( !pPlayer )
		return;

	if ( !m_bHaveCounters )
	{
		m_iLastHitCount = pPlayer->m_iSurvivalHitCount;
		m_iLastKillCount = pPlayer->m_iSurvivalKillCount;
		m_bHaveCounters = true;
		return;
	}

	int iFlags = pPlayer->m_iSurvivalHitFlags ? SURVIVAL_HIT_HEADSHOT : 0;
	if ( pPlayer->m_iSurvivalKillCount != m_iLastKillCount )
	{
		m_iLastKillCount = pPlayer->m_iSurvivalKillCount;
		m_iLastHitCount = pPlayer->m_iSurvivalHitCount;
		OnHit( SURVIVAL_HIT_KILL | iFlags );
	}
	else if ( pPlayer->m_iSurvivalHitCount != m_iLastHitCount )
	{
		m_iLastHitCount = pPlayer->m_iSurvivalHitCount;
		OnHit( iFlags );
	}
}

bool CHudSurvivalHitMarker::ShouldDraw( void )
{
	CheckCounters();
	if ( !CHudElement::ShouldDraw() )
		return false;
	float t = gpGlobals->realtime;
	return ( t - m_flHitTime < HIT_DURATION ) || ( t - m_flKillTime < KILL_DURATION );
}

void CHudSurvivalHitMarker::DrawX( int cx, int cy, float flGap, float flLen, float flThick, Color col )
{
	static const float s_Dirs[4][2] = { { 1, 1 }, { -1, 1 }, { 1, -1 }, { -1, -1 } };
	const float k = 0.70710678f;

	// Soft dark outline first, then the color
	for ( int pass = 0; pass < 2; pass++ )
	{
		surface()->DrawSetTexture( GetWhiteTexture() );
		surface()->DrawSetColor( pass == 0 ? Color( 0, 0, 0, col.a() / 3 ) : col );
		float flT = pass == 0 ? flThick + 2.0f : flThick;
		for ( int i = 0; i < 4; i++ )
		{
			float dx = s_Dirs[i][0] * k, dy = s_Dirs[i][1] * k;
			DrawThickLine( cx + dx * flGap, cy + dy * flGap, cx + dx * ( flGap + flLen ), cy + dy * ( flGap + flLen ), flT );
		}
	}
}

void CHudSurvivalHitMarker::Paint( void )
{
	int w, h;
	GetSize( w, h );
	int cx = w / 2, cy = h / 2;
	float flRes = h / 1080.0f;
	float t = gpGlobals->realtime;

	float flKillAge = t - m_flKillTime;
	if ( flKillAge < KILL_DURATION )
	{
		// Pops in slightly large, settles, then fades.
		float flPop = 1.0f + 0.35f * MAX( 0.0f, 1.0f - flKillAge / 0.08f );
		float flFade = clamp( ( KILL_DURATION - flKillAge ) / 0.25f, 0.0f, 1.0f );
		DrawX( cx, cy, 9.0f * flRes * flPop, 11.0f * flRes * flPop, MAX( 2.0f, 3.0f * flRes ), Color( 225, 45, 35, (int)( 235 * flFade ) ) );
		return;
	}

	float flHitAge = t - m_flHitTime;
	if ( flHitAge < HIT_DURATION )
	{
		float flPop = 1.0f + 0.25f * MAX( 0.0f, 1.0f - flHitAge / 0.06f );
		float flFade = clamp( ( HIT_DURATION - flHitAge ) / 0.12f, 0.0f, 1.0f );
		float flSize = m_bHeadshot ? 1.15f : 1.0f;
		DrawX( cx, cy, 8.0f * flRes * flPop * flSize, 7.0f * flRes * flPop * flSize, MAX( 1.5f, 2.0f * flRes ), Color( 255, 255, 255, (int)( 220 * flFade ) ) );
	}
}

//=============================================================================
// Damage direction
//=============================================================================
struct DamageDir_t
{
	Vector	vecFrom;
	float	flTime;
	float	flStrength;	// 0..1
};

static const int MAX_DAMAGE_DIRS = 8;
static const float DAMAGE_DIR_DURATION = 1.6f;
static DamageDir_t s_DamageDirs[MAX_DAMAGE_DIRS];

static float GetScreenAngle( const Vector &vecFrom )
{
	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer )
		return 0.0f;

	Vector vecDelta = vecFrom - pPlayer->EyePosition();
	float flYawTo = RAD2DEG( atan2f( vecDelta.y, vecDelta.x ) );
	float flYaw = pPlayer->EyeAngles()[YAW];
	return AngleNormalize( flYaw - flYawTo );	// 0 = in front, +90 = to the right
}

void SurvivalDamageDir_Add( const Vector &vecFrom, int iDamage )
{
	if ( !cl_survival_damage_direction.GetBool() || vecFrom == vec3_origin )
		return;

	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer || ( vecFrom - pPlayer->GetAbsOrigin() ).Length2D() < 8.0f )
		return;	// no real direction (falling, drowning...)

	float flStrength = clamp( 0.45f + iDamage / 30.0f, 0.45f, 1.0f );
	float flAngle = GetScreenAngle( vecFrom );

	// Refresh an arc already pointing that way instead of stacking them.
	int iSlot = -1;
	float flOldest = FLT_MAX;
	for ( int i = 0; i < MAX_DAMAGE_DIRS; i++ )
	{
		DamageDir_t &d = s_DamageDirs[i];
		bool bActive = gpGlobals->curtime - d.flTime < DAMAGE_DIR_DURATION;
		if ( bActive && fabsf( AngleDiff( GetScreenAngle( d.vecFrom ), flAngle ) ) < 25.0f )
		{
			iSlot = i;
			flStrength = MAX( flStrength, d.flStrength );
			break;
		}
		if ( d.flTime < flOldest )
		{
			flOldest = d.flTime;
			iSlot = i;
		}
	}

	s_DamageDirs[iSlot].vecFrom = vecFrom;
	s_DamageDirs[iSlot].flTime = gpGlobals->curtime;
	s_DamageDirs[iSlot].flStrength = flStrength;
}

class CHudSurvivalDamageDir : public CHudElement, public Panel
{
	DECLARE_CLASS_SIMPLE( CHudSurvivalDamageDir, Panel );

public:
	CHudSurvivalDamageDir( const char *pElementName ) : CHudElement( pElementName ), BaseClass( NULL, "HudSurvivalDamageDir" )
	{
		SetParent( g_pClientMode->GetViewport() );
		SetHiddenBits( HIDEHUD_PLAYERDEAD );
	}

	virtual void VidInit( void )
	{
		for ( int i = 0; i < MAX_DAMAGE_DIRS; i++ )
			s_DamageDirs[i].flTime = -100.0f;
	}

	virtual void ApplySchemeSettings( IScheme *pScheme )
	{
		BaseClass::ApplySchemeSettings( pScheme );
		SetPaintBackgroundEnabled( false );
		SetMouseInputEnabled( false );
		SetKeyBoardInputEnabled( false );
		int w, h;
		surface()->GetScreenSize( w, h );
		SetBounds( 0, 0, w, h );
	}

	virtual bool ShouldDraw( void )
	{
		if ( !cl_survival_damage_direction.GetBool() || !CHudElement::ShouldDraw() )
			return false;
		for ( int i = 0; i < MAX_DAMAGE_DIRS; i++ )
		{
			if ( gpGlobals->curtime - s_DamageDirs[i].flTime < DAMAGE_DIR_DURATION )
				return true;
		}
		return false;
	}

	virtual void Paint( void )
	{
		int w, h;
		GetSize( w, h );
		float cx = w * 0.5f, cy = h * 0.5f;
		float flRes = h / 1080.0f;
		float flRadius = 150.0f * flRes;
		float flThick = 7.0f * flRes;

		for ( int i = 0; i < MAX_DAMAGE_DIRS; i++ )
		{
			const DamageDir_t &d = s_DamageDirs[i];
			float flAge = gpGlobals->curtime - d.flTime;
			if ( flAge >= DAMAGE_DIR_DURATION )
				continue;

			// Quick flash in, slow fade out
			float flFade = flAge < 0.08f ? 1.0f : clamp( 1.0f - ( flAge - 0.08f ) / ( DAMAGE_DIR_DURATION - 0.08f ), 0.0f, 1.0f );
			flFade = flFade * flFade * ( 3.0f - 2.0f * flFade );
			int a = (int)( 230 * flFade * d.flStrength );
			float flPop = 1.0f + 0.12f * MAX( 0.0f, 1.0f - flAge / 0.1f );

			float flCenter = GetScreenAngle( d.vecFrom ) - 90.0f;	// screen space: 0 deg = right, -90 = up
			float flHalf = 22.0f * ( 0.7f + 0.3f * d.flStrength );
			DrawArc( cx, cy, flRadius * flPop, flThick, flCenter - flHalf, flCenter + flHalf, Color( 215, 30, 25, a ) );
		}
	}

private:
	void DrawArc( float cx, float cy, float flRadius, float flThick, float flStartDeg, float flEndDeg, Color col )
	{
		surface()->DrawSetTexture( GetWhiteTexture() );
		const int nSegs = 16;
		for ( int s = 0; s < nSegs; s++ )
		{
			float f0 = (float)s / nSegs, f1 = (float)( s + 1 ) / nSegs;
			// Taper the ends so the arc reads as a soft wedge
			float t0 = sinf( f0 * M_PI ), t1 = sinf( f1 * M_PI );
			float a0 = DEG2RAD( flStartDeg + ( flEndDeg - flStartDeg ) * f0 );
			float a1 = DEG2RAD( flStartDeg + ( flEndDeg - flStartDeg ) * f1 );
			float in0 = flRadius - flThick * 0.5f * ( 0.3f + 0.7f * t0 ), out0 = flRadius + flThick * 0.5f * ( 0.3f + 0.7f * t0 );
			float in1 = flRadius - flThick * 0.5f * ( 0.3f + 0.7f * t1 ), out1 = flRadius + flThick * 0.5f * ( 0.3f + 0.7f * t1 );

			int alpha = (int)( col.a() * ( 0.35f + 0.65f * 0.5f * ( t0 + t1 ) ) );
			surface()->DrawSetColor( Color( col.r(), col.g(), col.b(), alpha ) );

			Vertex_t v[4];
			v[0].Init( Vector2D( cx + cosf( a0 ) * out0, cy + sinf( a0 ) * out0 ) );
			v[1].Init( Vector2D( cx + cosf( a1 ) * out1, cy + sinf( a1 ) * out1 ) );
			v[2].Init( Vector2D( cx + cosf( a1 ) * in1, cy + sinf( a1 ) * in1 ) );
			v[3].Init( Vector2D( cx + cosf( a0 ) * in0, cy + sinf( a0 ) * in0 ) );
			surface()->DrawTexturedPolygon( 4, v );
		}
	}
};

DECLARE_HUDELEMENT( CHudSurvivalDamageDir );

//=============================================================================
// Slide overlay: darkened screen edges and faint speed streaks while sliding,
// so a slide is obvious at a glance.
//=============================================================================
#include "c_hl2mp_player.h"

ConVar cl_survival_slide_overlay( "cl_survival_slide_overlay", "1", FCVAR_ARCHIVE, "Darken the screen edges and show speed streaks while sliding." );

class CHudSurvivalSlideFX : public CHudElement, public Panel
{
	DECLARE_CLASS_SIMPLE( CHudSurvivalSlideFX, Panel );

public:
	CHudSurvivalSlideFX( const char *pElementName ) : CHudElement( pElementName ), BaseClass( NULL, "HudSurvivalSlideFX" )
	{
		SetParent( g_pClientMode->GetViewport() );
		SetHiddenBits( HIDEHUD_PLAYERDEAD );
		m_flBlend = 0.0f;
	}

	virtual void ApplySchemeSettings( IScheme *pScheme )
	{
		BaseClass::ApplySchemeSettings( pScheme );
		SetPaintBackgroundEnabled( false );
		SetMouseInputEnabled( false );
		SetKeyBoardInputEnabled( false );
		int w, h;
		surface()->GetScreenSize( w, h );
		SetBounds( 0, 0, w, h );
	}

	virtual bool ShouldDraw( void )
	{
		if ( !cl_survival_slide_overlay.GetBool() || !CHudElement::ShouldDraw() )
		{
			m_flBlend = 0.0f;
			return false;
		}

		C_HL2MP_Player *pPlayer = dynamic_cast<C_HL2MP_Player *>( C_BasePlayer::GetLocalPlayer() );
		bool bSliding = pPlayer && pPlayer->IsAlive() && pPlayer->m_bSurvivalSliding;
		float flDt = clamp( gpGlobals->frametime, 0.0f, 0.1f );
		float flTarget = bSliding ? 1.0f : 0.0f;
		m_flBlend += ( flTarget - m_flBlend ) * ( 1.0f - expf( -( bSliding ? 14.0f : 6.0f ) * flDt ) );
		return m_flBlend > 0.01f;
	}

	virtual void Paint( void )
	{
		int w, h;
		GetSize( w, h );
		float b = m_flBlend;

		// Edge vignette
		int iEdgeX = (int)( w * 0.16f );
		int iEdgeY = (int)( h * 0.14f );
		int a = (int)( 150 * b );
		surface()->DrawSetColor( Color( 0, 0, 0, 255 ) );
		surface()->DrawFilledRectFade( 0, 0, iEdgeX, h, a, 0, true );
		surface()->DrawFilledRectFade( w - iEdgeX, 0, w, h, 0, a, true );
		surface()->DrawFilledRectFade( 0, 0, w, iEdgeY, a / 2, 0, false );
		surface()->DrawFilledRectFade( 0, h - iEdgeY, w, h, 0, a, false );

		// Speed streaks rushing outward along the sides
		float t = gpGlobals->curtime;
		float flRes = h / 1080.0f;
		for ( int i = 0; i < 14; i++ )
		{
			float flSeed = i * 12.9898f;
			float flY = fmodf( sinf( flSeed ) * 43758.5453f, 1.0f );
			if ( flY < 0.0f ) flY += 1.0f;
			float flPhase = fmodf( t * ( 2.2f + 0.15f * ( i % 5 ) ) + i * 0.37f, 1.0f );
			float flLen = ( 60.0f + 50.0f * ( i % 3 ) ) * flRes;
			int iy = (int)( h * ( 0.18f + 0.64f * flY ) );
			int iAlpha = (int)( 55 * b * sinf( flPhase * M_PI ) );
			int iThick = MAX( 1, (int)( 2.0f * flRes ) );
			surface()->DrawSetColor( Color( 255, 255, 255, iAlpha ) );

			// left side moves left, right side moves right
			bool bLeft = ( i & 1 ) == 0;
			float flStart = Lerp( flPhase, w * 0.20f, w * 0.0f );
			int x0 = bLeft ? (int)flStart - (int)flLen : w - (int)flStart;
			surface()->DrawFilledRect( x0, iy, x0 + (int)flLen, iy + iThick );
		}
	}

private:
	float m_flBlend;
};

DECLARE_HUDELEMENT( CHudSurvivalSlideFX );
