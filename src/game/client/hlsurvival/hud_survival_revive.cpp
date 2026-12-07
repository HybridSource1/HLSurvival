//========= HL Survival ======================================================//
//
// Purpose: Center-screen revive HUD: the revive progress bar (when reviving
//          or being revived) and the downed / bleed-out warning.
//
//=============================================================================//

#include "cbase.h"
#include "hud.h"
#include "hudelement.h"
#include "hud_macros.h"
#include "iclientmode.h"
#include "c_playerresource.h"
#include "survival_gamestate.h"
#include "survival_shareddefs.h"
#include <vgui_controls/Panel.h>
#include <vgui/ISurface.h>
#include <vgui/ILocalize.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

class CHudSurvivalRevive : public CHudElement, public Panel
{
	DECLARE_CLASS_SIMPLE( CHudSurvivalRevive, Panel );

public:
	CHudSurvivalRevive( const char *pElementName );

	virtual void	ApplySchemeSettings( IScheme *pScheme );
	virtual bool	ShouldDraw( void );
	virtual void	Paint( void );

private:
	void	DrawCenteredText( HFont font, int y, Color color, const char *pszText );
	void	DrawBar( int y, float flProgress, Color color );

	CPanelAnimationVar( HFont, m_hFont, "TextFont", "HudHintTextLarge" );
	CPanelAnimationVar( HFont, m_hSmallFont, "SmallFont", "HudHintTextSmall" );
	CPanelAnimationVar( Color, m_TextColor, "TextColor", "FgColor" );
	CPanelAnimationVar( Color, m_AlertColor, "AlertColor", "255 64 64 255" );
	CPanelAnimationVar( Color, m_BarColor, "BarColor", "255 220 0 220" );
};

DECLARE_HUDELEMENT( CHudSurvivalRevive );

CHudSurvivalRevive::CHudSurvivalRevive( const char *pElementName ) : CHudElement( pElementName ), BaseClass( NULL, "HudSurvivalRevive" )
{
	SetParent( g_pClientMode->GetViewport() );
	SetHiddenBits( HIDEHUD_PLAYERDEAD );
}

void CHudSurvivalRevive::ApplySchemeSettings( IScheme *pScheme )
{
	BaseClass::ApplySchemeSettings( pScheme );
	SetPaintBackgroundEnabled( false );

	int iScreenWide, iScreenTall;
	surface()->GetScreenSize( iScreenWide, iScreenTall );
	SetBounds( 0, 0, iScreenWide, iScreenTall );
}

bool CHudSurvivalRevive::ShouldDraw( void )
{
	CSurvivalGameState *pState = SurvivalGameState();
	C_BasePlayer *pLocal = C_BasePlayer::GetLocalPlayer();
	if ( !pState || !pLocal || !CHudElement::ShouldDraw() )
		return false;

	int iLocal = pLocal->entindex();
	if ( pState->IsDowned( iLocal ) )
		return true;

	// Reviving someone?
	for ( int i = 1; i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		if ( pState->IsDowned( i ) && pState->GetReviver( i ) == iLocal )
			return true;
	}

	return false;
}

void CHudSurvivalRevive::DrawCenteredText( HFont font, int y, Color color, const char *pszText )
{
	wchar_t wszText[256];
	g_pVGuiLocalize->ConvertANSIToUnicode( pszText, wszText, sizeof( wszText ) );

	int iWide, iTall;
	surface()->GetTextSize( font, wszText, iWide, iTall );
	surface()->DrawSetTextFont( font );
	surface()->DrawSetTextColor( color );
	surface()->DrawSetTextPos( ( GetWide() - iWide ) / 2, y );
	surface()->DrawPrintText( wszText, wcslen( wszText ) );
}

void CHudSurvivalRevive::DrawBar( int y, float flProgress, Color color )
{
	int iBarWide = XRES( 160 );
	int iBarTall = YRES( 8 );
	int x = ( GetWide() - iBarWide ) / 2;

	surface()->DrawSetColor( Color( 0, 0, 0, 160 ) );
	surface()->DrawFilledRect( x - 2, y - 2, x + iBarWide + 2, y + iBarTall + 2 );
	surface()->DrawSetColor( color );
	surface()->DrawFilledRect( x, y, x + (int)( iBarWide * clamp( flProgress, 0.0f, 1.0f ) ), y + iBarTall );
}

void CHudSurvivalRevive::Paint( void )
{
	CSurvivalGameState *pState = SurvivalGameState();
	C_BasePlayer *pLocal = C_BasePlayer::GetLocalPlayer();
	if ( !pState || !pLocal )
		return;

	int iLocal = pLocal->entindex();
	int y = GetTall() / 2 + YRES( 40 );
	char szLine[128];

	if ( pState->IsDowned( iLocal ) )
	{
		float flLeft = MAX( 0.0f, pState->GetBleedOutTime( iLocal ) - gpGlobals->curtime );
		Q_snprintf( szLine, sizeof( szLine ), "YOU ARE DOWN  -  BLEEDING OUT IN %.0f", flLeft );
		DrawCenteredText( m_hFont, y, m_AlertColor, szLine );
		y += YRES( 20 );

		int iReviver = pState->GetReviver( iLocal );
		float flProgress = pState->GetReviveProgress( iLocal );
		if ( iReviver != 0 && flProgress > 0.0f )
		{
			if ( iReviver == iLocal )
				Q_strncpy( szLine, "Getting back up...", sizeof( szLine ) );
			else
				Q_snprintf( szLine, sizeof( szLine ), "%s is reviving you", g_PR ? g_PR->GetPlayerName( iReviver ) : "A teammate" );

			DrawCenteredText( m_hSmallFont, y, m_TextColor, szLine );
			DrawBar( y + YRES( 14 ), flProgress, m_BarColor );
		}
		else if ( pState->HasPerk( iLocal, SURVIVAL_PERK_LAST_STAND ) )
		{
			DrawCenteredText( m_hSmallFont, y, m_TextColor, "Hold USE to get back up (Last Stand)" );
		}
		else
		{
			DrawCenteredText( m_hSmallFont, y, m_TextColor, "Pistol only. Wait for a teammate to revive you." );
		}
		return;
	}

	// We're reviving someone
	for ( int i = 1; i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		if ( !pState->IsDowned( i ) || pState->GetReviver( i ) != iLocal )
			continue;

		Q_snprintf( szLine, sizeof( szLine ), "Reviving %s", g_PR ? g_PR->GetPlayerName( i ) : "teammate" );
		DrawCenteredText( m_hSmallFont, y, m_TextColor, szLine );
		DrawBar( y + YRES( 14 ), pState->GetReviveProgress( i ), m_BarColor );
		break;
	}
}
