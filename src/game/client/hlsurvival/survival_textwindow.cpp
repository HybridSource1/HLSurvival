//========= HL Survival ======================================================//
//
// Purpose: Welcome / message-of-the-day screen. See survival_textwindow.h.
//
//=============================================================================//

#include "cbase.h"
#include "survival_textwindow.h"
#include "survival_ui.h"
#include <vgui/ISurface.h>
#include <vgui_controls/TextEntry.h>
#include <vgui_controls/Label.h>
#include <vgui_controls/Button.h>
#include <vgui_controls/HTML.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

CSurvivalTextWindow::CSurvivalTextWindow( IViewPort *pViewPort ) : CTextWindow( pViewPort )
{
	m_pContinue = new CSurvivalMenuButton( this, "SurvivalContinue", "CONTINUE", this, "okay", SVBUTTON_PRIMARY );
}

void CSurvivalTextWindow::ApplySchemeSettings( IScheme *pScheme )
{
	BaseClass::ApplySchemeSettings( pScheme );

	SetBorder( NULL );
	SetPaintBorderEnabled( false );
	SetPaintBackgroundEnabled( true );
	SetBgColor( Color( 0, 0, 0, 0 ) );
	m_pTitleLabel->SetVisible( false );
	m_pOK->SetVisible( false );
}

void CSurvivalTextWindow::Update( void )
{
	BaseClass::Update();
	m_pOK->SetVisible( false );
	m_pTitleLabel->SetVisible( false );
	m_pContinue->RequestFocus();
	InvalidateLayout();
}

void CSurvivalTextWindow::SetVisible( bool bState )
{
	BaseClass::SetVisible( bState );
	if ( bState )
		m_pContinue->RequestFocus();
}

void CSurvivalTextWindow::GetCardRect( int &x, int &y, int &w, int &h )
{
	int sw, sh;
	surface()->GetScreenSize( sw, sh );
	w = MIN( sw - 40, SurvivalUI::Scale( 900 ) );
	h = MIN( sh - 40, SurvivalUI::Scale( 640 ) );
	x = ( sw - w ) / 2;
	y = ( sh - h ) / 2;
}

void CSurvivalTextWindow::PerformLayout( void )
{
	BaseClass::PerformLayout();
	using namespace SurvivalUI;

	// Full screen so we can dim the game behind the card.
	int sw, sh;
	surface()->GetScreenSize( sw, sh );
	SetBounds( 0, 0, sw, sh );

	int cx, cy, cw, ch;
	GetCardRect( cx, cy, cw, ch );

	int iMargin = Scale( 36 );
	int iHeader = Scale( 128 );
	int iFooter = Scale( 92 );

	int tx = cx + iMargin;
	int ty = cy + iHeader;
	int tw = cw - iMargin * 2;
	int th = ch - iHeader - iFooter;

	// Styled here (not in ApplySchemeSettings) because children apply their own
	// scheme after the parent does.
	m_pTextMessage->SetBounds( tx, ty, tw, th );
	m_pTextMessage->SetFont( GetFont( SVFONT_BODY ) );
	m_pTextMessage->SetFgColor( Text );
	m_pTextMessage->SetBgColor( Color( 0, 0, 0, 0 ) );
	m_pTextMessage->SetBorder( NULL );
	m_pTextMessage->SetPaintBorderEnabled( false );
	m_pTextMessage->SetVerticalScrollbar( true );
	m_pTextMessage->SetEditable( false );

	if ( m_pHTMLMessage )
		m_pHTMLMessage->SetBounds( tx, ty, tw, th );

	int bw = Scale( 220 );
	int bh = Scale( 50 );
	m_pContinue->SetBounds( cx + cw - iMargin - bw, cy + ch - iMargin - bh, bw, bh );
	m_pContinue->SetVisible( true );
}

void CSurvivalTextWindow::PaintBackground( void )
{
	using namespace SurvivalUI;

	int sw, sh;
	GetSize( sw, sh );
	surface()->DrawSetColor( Color( 6, 7, 8, 200 ) );
	surface()->DrawFilledRect( 0, 0, sw, sh );

	int cx, cy, cw, ch;
	GetCardRect( cx, cy, cw, ch );
	DrawWindow( cx, cy, cw, ch );

	int iMargin = Scale( 36 );
	HFont hTitle = GetFont( SVFONT_TITLE );
	HFont hSmall = GetFont( SVFONT_SMALL );

	DrawString( hSmall, cx + iMargin, cy + Scale( 28 ), Accent, "HALF-LIFE  \xC2\xB7  SURVIVAL" );

	char szTitle[256];
	Q_strncpy( szTitle, m_szTitle[0] ? m_szTitle : "Welcome", sizeof( szTitle ) );
	Q_strupr( szTitle );
	DrawString( hTitle, cx + iMargin, cy + Scale( 28 ) + surface()->GetFontTall( hSmall ) + Scale( 4 ), Text, szTitle );

	// Divider above the message and footer hint
	surface()->DrawSetColor( Line );
	surface()->DrawFilledRect( cx + iMargin, cy + Scale( 112 ), cx + cw - iMargin, cy + Scale( 113 ) );
	surface()->DrawFilledRect( cx + iMargin, cy + ch - Scale( 92 ), cx + cw - iMargin, cy + ch - Scale( 91 ) );

	int iHintY = cy + ch - iMargin - Scale( 50 ) / 2 - surface()->GetFontTall( hSmall ) / 2;
	DrawString( hSmall, cx + iMargin, iHintY, TextDim, "Survive the waves together. Use an armory between waves to buy gear." );
}
