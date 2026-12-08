//========= HL Survival ======================================================//
//
// Purpose: Highlight for look-and-use pickups: corner brackets around the
//          item the server says you're looking at, plus "[E] Pick up <name>".
//
//=============================================================================//

#include "cbase.h"
#include "hud.h"
#include "hudelement.h"
#include "iclientmode.h"
#include "c_hl2mp_player.h"
#include "c_basecombatweapon.h"
#include "survival_pickup_shared.h"
#include <vgui_controls/Panel.h>
#include <vgui/ISurface.h>
#include <vgui/ILocalize.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

class CHudSurvivalPickup : public CHudElement, public Panel
{
	DECLARE_CLASS_SIMPLE( CHudSurvivalPickup, Panel );

public:
	CHudSurvivalPickup( const char *pElementName );

	virtual void	ApplySchemeSettings( IScheme *pScheme );
	virtual bool	ShouldDraw( void );
	virtual void	Paint( void );

private:
	CPanelAnimationVar( HFont, m_hFont, "TextFont", "HudHintTextSmall" );

	EHANDLE	m_hLastTarget;
	float	m_flTargetTime;
};

DECLARE_HUDELEMENT( CHudSurvivalPickup );

CHudSurvivalPickup::CHudSurvivalPickup( const char *pElementName ) : CHudElement( pElementName ), BaseClass( NULL, "HudSurvivalPickup" )
{
	SetParent( g_pClientMode->GetViewport() );
	SetHiddenBits( HIDEHUD_PLAYERDEAD );
	m_flTargetTime = 0.0f;
}

void CHudSurvivalPickup::ApplySchemeSettings( IScheme *pScheme )
{
	BaseClass::ApplySchemeSettings( pScheme );
	SetPaintBackgroundEnabled( false );
	SetMouseInputEnabled( false );
	SetKeyBoardInputEnabled( false );

	int w, h;
	surface()->GetScreenSize( w, h );
	SetBounds( 0, 0, w, h );
}

static C_BaseEntity *GetPickupTarget( int *pType )
{
	C_HL2MP_Player *pPlayer = dynamic_cast<C_HL2MP_Player *>( C_BasePlayer::GetLocalPlayer() );
	if ( !pPlayer || !pPlayer->IsAlive() )
		return NULL;
	*pType = pPlayer->m_iSurvivalPickupType;
	C_BaseEntity *pEnt = pPlayer->m_hSurvivalPickup.Get();
	if ( !pEnt || pEnt->IsDormant() || *pType == SURVIVAL_PICKUP_NONE )
		return NULL;
	return pEnt;
}

bool CHudSurvivalPickup::ShouldDraw( void )
{
	int iType;
	return CHudElement::ShouldDraw() && GetPickupTarget( &iType ) != NULL;
}

void CHudSurvivalPickup::Paint( void )
{
	int iType = SURVIVAL_PICKUP_NONE;
	C_BaseEntity *pEnt = GetPickupTarget( &iType );
	if ( !pEnt )
		return;

	if ( m_hLastTarget.Get() != pEnt )
	{
		m_hLastTarget = pEnt;
		m_flTargetTime = gpGlobals->curtime;
	}

	// Screen-space bounds of the item's world box
	Vector vecMins, vecMaxs;
	pEnt->CollisionProp()->WorldSpaceAABB( &vecMins, &vecMaxs );
	int x0 = INT_MAX, y0 = INT_MAX, x1 = INT_MIN, y1 = INT_MIN;
	for ( int i = 0; i < 8; i++ )
	{
		Vector vecCorner( ( i & 1 ) ? vecMaxs.x : vecMins.x, ( i & 2 ) ? vecMaxs.y : vecMins.y, ( i & 4 ) ? vecMaxs.z : vecMins.z );
		int sx, sy;
		if ( !GetVectorInScreenSpace( vecCorner, sx, sy ) )
			return;
		x0 = MIN( x0, sx ); y0 = MIN( y0, sy );
		x1 = MAX( x1, sx ); y1 = MAX( y1, sy );
	}

	int w, h;
	GetSize( w, h );
	float flRes = h / 1080.0f;

	// Pop in: start a little wider and ease in. Then pulse gently.
	float flAge = gpGlobals->curtime - m_flTargetTime;
	float flPop = 1.0f - clamp( flAge / 0.15f, 0.0f, 1.0f );
	int pad = (int)( ( 6.0f + 14.0f * flPop * flPop ) * flRes );
	x0 -= pad; y0 -= pad; x1 += pad; y1 += pad;

	int iMinSize = (int)( 24 * flRes );
	if ( x1 - x0 < iMinSize ) { int c = ( x0 + x1 ) / 2; x0 = c - iMinSize / 2; x1 = c + iMinSize / 2; }
	if ( y1 - y0 < iMinSize ) { int c = ( y0 + y1 ) / 2; y0 = c - iMinSize / 2; y1 = c + iMinSize / 2; }

	float flPulse = 0.75f + 0.25f * sinf( gpGlobals->curtime * 5.0f );
	int a = (int)( 230 * flPulse * ( 1.0f - flPop * 0.6f ) );
	Color col( 255, 210, 90, a );
	int t = MAX( 2, (int)( 2.0f * flRes + 0.5f ) );
	int len = MAX( 6, MIN( x1 - x0, y1 - y0 ) / 4 );

	for ( int pass = 0; pass < 2; pass++ )
	{
		int o = pass == 0 ? 1 : 0;
		surface()->DrawSetColor( pass == 0 ? Color( 0, 0, 0, a / 2 ) : col );
		// Four corners
		surface()->DrawFilledRect( x0 + o, y0 + o, x0 + len + o, y0 + t + o );
		surface()->DrawFilledRect( x0 + o, y0 + o, x0 + t + o, y0 + len + o );
		surface()->DrawFilledRect( x1 - len + o, y0 + o, x1 + o, y0 + t + o );
		surface()->DrawFilledRect( x1 - t + o, y0 + o, x1 + o, y0 + len + o );
		surface()->DrawFilledRect( x0 + o, y1 - t + o, x0 + len + o, y1 + o );
		surface()->DrawFilledRect( x0 + o, y1 - len + o, x0 + t + o, y1 + o );
		surface()->DrawFilledRect( x1 - len + o, y1 - t + o, x1 + o, y1 + o );
		surface()->DrawFilledRect( x1 - t + o, y1 - len + o, x1 + o, y1 + o );
	}

	// Label
	wchar_t wszName[128];
	wszName[0] = 0;
	C_BaseCombatWeapon *pWeapon = pEnt->MyCombatWeaponPointer();
	if ( pWeapon )
	{
		const char *pszPrint = pWeapon->GetPrintName();
		const wchar_t *pLocalized = ( pszPrint && pszPrint[0] == '#' ) ? g_pVGuiLocalize->Find( pszPrint ) : NULL;
		if ( pLocalized )
			V_wcsncpy( wszName, pLocalized, sizeof( wszName ) );
		else
			g_pVGuiLocalize->ConvertANSIToUnicode( pszPrint ? pszPrint : "Weapon", wszName, sizeof( wszName ) );
	}
	else
	{
		g_pVGuiLocalize->ConvertANSIToUnicode( SurvivalPickup_Label( iType ), wszName, sizeof( wszName ) );
	}

	const char *pszKey = engine->Key_LookupBinding( "+use" );
	char szKey[32];
	Q_strncpy( szKey, pszKey ? pszKey : "USE", sizeof( szKey ) );
	Q_strupr( szKey );
	wchar_t wszKey[32];
	g_pVGuiLocalize->ConvertANSIToUnicode( szKey, wszKey, sizeof( wszKey ) );

	wchar_t wszText[256];
	V_snwprintf( wszText, ARRAYSIZE( wszText ), L"[%ls]  %ls", wszKey, wszName );

	int tw, th;
	surface()->GetTextSize( m_hFont, wszText, tw, th );
	int tx = ( x0 + x1 ) / 2 - tw / 2;
	int ty = y1 + (int)( 6 * flRes );
	tx = clamp( tx, 4, w - tw - 4 );
	ty = clamp( ty, 4, h - th - 4 );

	surface()->DrawSetTextFont( m_hFont );
	surface()->DrawSetTextColor( 0, 0, 0, a );
	surface()->DrawSetTextPos( tx + 1, ty + 1 );
	surface()->DrawPrintText( wszText, wcslen( wszText ) );
	surface()->DrawSetTextColor( 255, 255, 255, MIN( 255, a + 25 ) );
	surface()->DrawSetTextPos( tx, ty );
	surface()->DrawPrintText( wszText, wcslen( wszText ) );
}
