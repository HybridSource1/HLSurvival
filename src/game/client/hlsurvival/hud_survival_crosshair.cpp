//========= HL Survival ======================================================//
//
// Purpose: Reactive crosshair. The shape depends on the weapon type and it
//          blooms out when firing and moving, then settles back when you stop.
//
//          Styles:  lines   - 4 lines with a gap (pistols, SMGs, rifles)
//                   circle  - a ring (magnums, snipers, crossbow)
//                   bracket - ( ) brackets (shotguns)
//                   dot     - small dot (melee, explosives, tools)
//
//=============================================================================//

#include "cbase.h"
#include "hud.h"
#include "hudelement.h"
#include "iclientmode.h"
#include "c_basecombatweapon.h"
#include <vgui_controls/Panel.h>
#include <vgui/ISurface.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

ConVar cl_survival_crosshair( "cl_survival_crosshair", "1", FCVAR_ARCHIVE, "Use the reactive survival crosshair (0 = classic HL2 crosshair)." );
ConVar cl_survival_crosshair_scale( "cl_survival_crosshair_scale", "1.0", FCVAR_ARCHIVE, "Size of the reactive crosshair.", true, 0.5f, true, 2.5f );
ConVar cl_survival_crosshair_color( "cl_survival_crosshair_color", "255 255 255", FCVAR_ARCHIVE, "Crosshair color, R G B." );
ConVar cl_survival_crosshair_alpha( "cl_survival_crosshair_alpha", "200", FCVAR_ARCHIVE, "Crosshair opacity (0-255)." );
ConVar cl_survival_crosshair_bloom( "cl_survival_crosshair_bloom", "1.0", FCVAR_ARCHIVE, "How much the crosshair expands from firing and moving (0 = static)." );

extern ConVar crosshair;

enum CrosshairStyle_t
{
	XHAIR_LINES = 0,
	XHAIR_CIRCLE,
	XHAIR_BRACKET,
	XHAIR_DOT,
	XHAIR_NONE,
};

struct CrosshairDef_t
{
	const char	*pszClass;
	int			iStyle;
	float		flBaseGap;	// resting size, pixels at 1080p
	float		flKick;		// bloom added per shot
	float		flRecover;	// bloom decay rate (per second)
};

// Anything not listed: lines with average values.
static const CrosshairDef_t s_Crosshairs[] =
{
	// Melee / tools / explosives
	{ "weapon_crowbar",			XHAIR_DOT,		0,	0,	10 },
	{ "weapon_stunstick",		XHAIR_DOT,		0,	0,	10 },
	{ "weapon_physcannon",		XHAIR_DOT,		0,	0,	10 },
	{ "weapon_frag",			XHAIR_DOT,		0,	0,	10 },
	{ "weapon_slam",			XHAIR_DOT,		0,	0,	10 },
	{ "weapon_rpg",				XHAIR_CIRCLE,	22,	0,	10 },
	{ "weapon_bugbait",			XHAIR_DOT,		0,	0,	10 },

	// Heavy single shots: ring
	{ "weapon_357",				XHAIR_CIRCLE,	9,	26,	5 },
	{ "weapon_css_deagle",		XHAIR_CIRCLE,	9,	24,	5 },
	{ "weapon_crossbow",		XHAIR_CIRCLE,	6,	10,	4 },
	{ "weapon_css_awp",			XHAIR_CIRCLE,	7,	30,	3.5f },
	{ "weapon_css_scout",		XHAIR_CIRCLE,	7,	20,	4.5f },
	{ "weapon_css_g3sg1",		XHAIR_CIRCLE,	8,	14,	5 },
	{ "weapon_css_sg550",		XHAIR_CIRCLE,	8,	12,	5 },

	// Shotguns: brackets
	{ "weapon_shotgun",			XHAIR_BRACKET,	26,	18,	5 },
	{ "weapon_css_m3",			XHAIR_BRACKET,	26,	18,	5 },
	{ "weapon_css_xm1014",		XHAIR_BRACKET,	26,	12,	6 },

	// Pistols
	{ "weapon_pistol",			XHAIR_LINES,	6,	8,	9 },
	{ "weapon_css_glock",		XHAIR_LINES,	6,	7,	9 },
	{ "weapon_css_usp",			XHAIR_LINES,	6,	8,	9 },
	{ "weapon_css_p228",		XHAIR_LINES,	6,	8,	9 },
	{ "weapon_css_fiveseven",	XHAIR_LINES,	6,	7,	9 },
	{ "weapon_css_elite",		XHAIR_LINES,	8,	7,	9 },

	// SMGs
	{ "weapon_smg1",			XHAIR_LINES,	8,	4,	7 },
	{ "weapon_css_tmp",			XHAIR_LINES,	8,	4,	7 },
	{ "weapon_css_mac10",		XHAIR_LINES,	9,	5,	7 },
	{ "weapon_css_mp5navy",		XHAIR_LINES,	7,	3.5f,	7 },
	{ "weapon_css_ump45",		XHAIR_LINES,	8,	5,	7 },
	{ "weapon_css_p90",			XHAIR_LINES,	8,	3.5f,	7 },

	// Rifles / MG
	{ "weapon_ar2",				XHAIR_LINES,	7,	4,	6 },
	{ "weapon_css_ak47",		XHAIR_LINES,	7,	6,	5.5f },
	{ "weapon_css_m4a1",		XHAIR_LINES,	6,	4.5f,	6 },
	{ "weapon_css_galil",		XHAIR_LINES,	7,	5,	6 },
	{ "weapon_css_famas",		XHAIR_LINES,	7,	4.5f,	6 },
	{ "weapon_css_aug",			XHAIR_LINES,	6,	4,	6 },
	{ "weapon_css_sg552",		XHAIR_LINES,	6,	4,	6 },
	{ "weapon_css_m249",		XHAIR_LINES,	11,	4,	4.5f },
};

static const CrosshairDef_t s_DefaultCrosshair = { "", XHAIR_LINES, 7, 5, 7 };

static const CrosshairDef_t &GetCrosshairDef( const char *pszClass )
{
	for ( int i = 0; i < ARRAYSIZE( s_Crosshairs ); i++ )
	{
		if ( !Q_stricmp( s_Crosshairs[i].pszClass, pszClass ) )
			return s_Crosshairs[i];
	}
	return s_DefaultCrosshair;
}

//-----------------------------------------------------------------------------
class CHudSurvivalCrosshair : public CHudElement, public Panel
{
	DECLARE_CLASS_SIMPLE( CHudSurvivalCrosshair, Panel );

public:
	CHudSurvivalCrosshair( const char *pElementName );

	virtual void	ApplySchemeSettings( IScheme *pScheme );
	virtual bool	ShouldDraw( void );
	virtual void	Paint( void );

private:
	void	UpdateBloom( C_BasePlayer *pPlayer, C_BaseCombatWeapon *pWeapon, const CrosshairDef_t &def );
	void	DrawLine( int x0, int y0, int x1, int y1, int iThick );
	void	DrawRing( int cx, int cy, float flRadius, int iThick, float flStartDeg, float flEndDeg );

	EHANDLE	m_hLastWeapon;
	int		m_iLastClip;
	float	m_flBloom;		// pixels (1080p) of extra spread
	float	m_flMoveBloom;
	float	m_flAlphaScale;
};

DECLARE_HUDELEMENT( CHudSurvivalCrosshair );

CHudSurvivalCrosshair::CHudSurvivalCrosshair( const char *pElementName ) : CHudElement( pElementName ), BaseClass( NULL, "HudSurvivalCrosshair" )
{
	SetParent( g_pClientMode->GetViewport() );
	SetHiddenBits( HIDEHUD_PLAYERDEAD | HIDEHUD_CROSSHAIR );
	m_iLastClip = -1;
	m_flBloom = 0.0f;
	m_flMoveBloom = 0.0f;
	m_flAlphaScale = 1.0f;
}

void CHudSurvivalCrosshair::ApplySchemeSettings( IScheme *pScheme )
{
	BaseClass::ApplySchemeSettings( pScheme );
	SetPaintBackgroundEnabled( false );
	SetMouseInputEnabled( false );
	SetKeyBoardInputEnabled( false );

	int w, h;
	surface()->GetScreenSize( w, h );
	SetBounds( 0, 0, w, h );
}

bool CHudSurvivalCrosshair::ShouldDraw( void )
{
	if ( !cl_survival_crosshair.GetBool() || !crosshair.GetBool() || !CHudElement::ShouldDraw() )
		return false;

	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer || !pPlayer->IsAlive() || pPlayer->IsObserver() )
		return false;

	if ( engine->IsPaused() || !g_pClientMode->ShouldDrawCrosshair() )
		return false;

	C_BaseCombatWeapon *pWeapon = pPlayer->GetActiveWeapon();
	if ( !pWeapon || !pWeapon->ShouldDrawCrosshair() )
		return false;

	// Scoped in: the scope overlay is the crosshair.
	if ( pPlayer->GetFOV() < pPlayer->GetDefaultFOV() - 10 )
		return false;

	return true;
}

void CHudSurvivalCrosshair::UpdateBloom( C_BasePlayer *pPlayer, C_BaseCombatWeapon *pWeapon, const CrosshairDef_t &def )
{
	float flDt = clamp( gpGlobals->frametime, 0.0f, 0.1f );

	// A shot = the clip went down on the same weapon.
	int iClip = pWeapon->Clip1();
	if ( m_hLastWeapon.Get() != pWeapon )
	{
		m_hLastWeapon = pWeapon;
		m_iLastClip = iClip;
		m_flBloom = 0.0f;
	}
	else if ( iClip >= 0 && m_iLastClip >= 0 && iClip < m_iLastClip )
	{
		m_flBloom += def.flKick * ( m_iLastClip - iClip );
	}
	m_iLastClip = iClip;

	m_flBloom = MIN( m_flBloom, 60.0f );
	m_flBloom *= expf( -def.flRecover * flDt );

	// Movement and air spread
	float flSpeed = pPlayer->GetAbsVelocity().Length2D();
	float flMoveTarget = clamp( flSpeed / 190.0f, 0.0f, 1.5f ) * 8.0f;
	if ( !( pPlayer->GetFlags() & FL_ONGROUND ) )
		flMoveTarget += 10.0f;
	else if ( pPlayer->GetFlags() & FL_DUCKING )
		flMoveTarget -= 2.0f;
	m_flMoveBloom += ( flMoveTarget - m_flMoveBloom ) * ( 1.0f - expf( -10.0f * flDt ) );

	// Fade a bit while reloading
	float flAlphaTarget = pWeapon->m_bInReload ? 0.35f : 1.0f;
	m_flAlphaScale += ( flAlphaTarget - m_flAlphaScale ) * ( 1.0f - expf( -12.0f * flDt ) );
}

void CHudSurvivalCrosshair::DrawLine( int x0, int y0, int x1, int y1, int iThick )
{
	if ( x0 == x1 )
		surface()->DrawFilledRect( x0 - iThick / 2, MIN( y0, y1 ), x0 - iThick / 2 + iThick, MAX( y0, y1 ) );
	else
		surface()->DrawFilledRect( MIN( x0, x1 ), y0 - iThick / 2, MAX( x0, x1 ), y0 - iThick / 2 + iThick );
}

void CHudSurvivalCrosshair::DrawRing( int cx, int cy, float flRadius, int iThick, float flStartDeg, float flEndDeg )
{
	// Filled quads between an inner and outer arc.
	int nSegs = clamp( (int)( flRadius * ( flEndDeg - flStartDeg ) / 90.0f ), 6, 64 );
	float flInner = flRadius - iThick * 0.5f;
	float flOuter = flRadius + iThick * 0.5f;

	for ( int i = 0; i < nSegs; i++ )
	{
		float a0 = DEG2RAD( flStartDeg + ( flEndDeg - flStartDeg ) * i / nSegs );
		float a1 = DEG2RAD( flStartDeg + ( flEndDeg - flStartDeg ) * ( i + 1 ) / nSegs );
		float c0 = cosf( a0 ), s0 = sinf( a0 ), c1 = cosf( a1 ), s1 = sinf( a1 );

		Vertex_t v[4];
		v[0].Init( Vector2D( cx + c0 * flOuter, cy + s0 * flOuter ) );
		v[1].Init( Vector2D( cx + c1 * flOuter, cy + s1 * flOuter ) );
		v[2].Init( Vector2D( cx + c1 * flInner, cy + s1 * flInner ) );
		v[3].Init( Vector2D( cx + c0 * flInner, cy + s0 * flInner ) );
		surface()->DrawTexturedPolygon( 4, v );
	}
}

void CHudSurvivalCrosshair::Paint( void )
{
	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer )
		return;
	C_BaseCombatWeapon *pWeapon = pPlayer->GetActiveWeapon();
	if ( !pWeapon )
		return;

	const CrosshairDef_t &def = GetCrosshairDef( pWeapon->GetClassname() );
	UpdateBloom( pPlayer, pWeapon, def );

	int w, h;
	GetSize( w, h );
	int cx = w / 2;
	int cy = h / 2;

	float flRes = ( h / 1080.0f ) * cl_survival_crosshair_scale.GetFloat();
	float flBloom = ( m_flBloom + MAX( 0.0f, m_flMoveBloom ) ) * cl_survival_crosshair_bloom.GetFloat();
	float flGap = ( def.flBaseGap + flBloom ) * flRes;
	int iThick = MAX( 1, (int)( 2.0f * flRes + 0.5f ) );

	int r = 255, g = 255, b = 255;
	sscanf( cl_survival_crosshair_color.GetString(), "%d %d %d", &r, &g, &b );
	int a = (int)( clamp( cl_survival_crosshair_alpha.GetInt(), 0, 255 ) * m_flAlphaScale );
	Color col( r, g, b, a );
	Color shadow( 0, 0, 0, a / 2 );

	// Untextured white for the polygon rings
	static int s_iWhiteTex = -1;
	if ( s_iWhiteTex == -1 )
	{
		s_iWhiteTex = surface()->CreateNewTextureID();
		surface()->DrawSetTextureFile( s_iWhiteTex, "vgui/white", true, false );
	}

	// Draw twice: a soft dark outline offset, then the color.
	for ( int pass = 0; pass < 2; pass++ )
	{
		int o = ( pass == 0 ) ? 1 : 0;
		Color c = ( pass == 0 ) ? shadow : col;
		surface()->DrawSetColor( c );
		surface()->DrawSetTexture( s_iWhiteTex );

		switch ( def.iStyle )
		{
		case XHAIR_LINES:
		{
			int len = (int)( 7.0f * flRes + 0.5f );
			int gap = (int)flGap;
			DrawLine( cx + o, cy - gap - len + o, cx + o, cy - gap + o, iThick );
			DrawLine( cx + o, cy + gap + o, cx + o, cy + gap + len + o, iThick );
			DrawLine( cx - gap - len + o, cy + o, cx - gap + o, cy + o, iThick );
			DrawLine( cx + gap + o, cy + o, cx + gap + len + o, cy + o, iThick );
			break;
		}
		case XHAIR_CIRCLE:
			DrawRing( cx + o, cy + o, MAX( 3.0f, flGap ), iThick, 0, 360 );
			surface()->DrawFilledRect( cx - iThick / 2 + o, cy - iThick / 2 + o, cx - iThick / 2 + iThick + o, cy - iThick / 2 + iThick + o );
			break;
		case XHAIR_BRACKET:
			// ( ) : two arcs facing each other, plus a center dot
			DrawRing( cx + o, cy + o, flGap, iThick, 140, 220 );
			DrawRing( cx + o, cy + o, flGap, iThick, -40, 40 );
			surface()->DrawFilledRect( cx - iThick / 2 + o, cy - iThick / 2 + o, cx - iThick / 2 + iThick + o, cy - iThick / 2 + iThick + o );
			break;
		case XHAIR_DOT:
		{
			int d = MAX( 2, (int)( 3.0f * flRes ) );
			surface()->DrawFilledRect( cx - d / 2 + o, cy - d / 2 + o, cx - d / 2 + d + o, cy - d / 2 + d + o );
			break;
		}
		default:
			break;
		}
	}
}
