//========= HL Survival ======================================================//
//
// Purpose: Shared look for the survival menus (armory, welcome screen):
//          off-black panels, one orange accent, Barlow fonts.
//
//=============================================================================//
#ifndef SURVIVAL_UI_H
#define SURVIVAL_UI_H
#pragma once

#include <vgui/VGUI.h>
#include <Color.h>
#include <vgui/ISurface.h>
#include <vgui_controls/Button.h>

enum SurvivalFont_t
{
	SVFONT_TITLE = 0,	// big condensed headings
	SVFONT_HEADING,		// section headings, tabs
	SVFONT_BUTTON,		// list rows and buttons
	SVFONT_BODY,		// paragraph text
	SVFONT_SMALL,		// captions and hints

	SVFONT_COUNT
};

namespace SurvivalUI
{
	extern const Color Bg;			// window background
	extern const Color BgDeep;		// inset areas
	extern const Color Panel;		// rows
	extern const Color PanelHi;		// hovered rows
	extern const Color Line;		// 1px dividers
	extern const Color Text;
	extern const Color TextDim;
	extern const Color TextMute;
	extern const Color Accent;
	extern const Color AccentSoft;

	vgui::HFont	GetFont( SurvivalFont_t font );

	// Pixels designed at 1080p, scaled to the current screen height.
	int			Scale( int iPixels );

	// Window card: background, hairline border, accent strip along the top.
	void		DrawWindow( int x, int y, int w, int h );

	// Text helpers (UTF-8 in)
	void		DrawString( vgui::HFont font, int x, int y, Color col, const char *pszText );
	void		DrawStringRight( vgui::HFont font, int xRight, int y, Color col, const char *pszText );
	int			TextWidth( vgui::HFont font, const char *pszText );
}

//=============================================================================
// CSurvivalMenuButton: flat, owner-drawn button used for rows, tabs and actions.
//=============================================================================
enum SurvivalButtonStyle_t
{
	SVBUTTON_ROW = 0,	// list row: name on the left, price on the right
	SVBUTTON_TAB,		// category tab: text with an accent underline when selected
	SVBUTTON_PRIMARY,	// filled accent button
	SVBUTTON_GHOST,		// outlined button
};

class CSurvivalMenuButton : public vgui::Button
{
	DECLARE_CLASS_SIMPLE( CSurvivalMenuButton, Button );

public:
	CSurvivalMenuButton( vgui::Panel *pParent, const char *pszName, const char *pszText, vgui::Panel *pTarget, const char *pszCommand, SurvivalButtonStyle_t style )
		: BaseClass( pParent, pszName, "", pTarget, pszCommand ), m_iStyle( style ), m_RightColor( SurvivalUI::Accent )
	{
		SetLeft( pszText );
		m_szRight[0] = 0;
		SetPaintBorderEnabled( false );
	}

	void SetLeft( const char *pszText )		{ Q_strncpy( m_szLeft, pszText, sizeof( m_szLeft ) ); }
	void SetRight( const char *pszText, Color col )	{ Q_strncpy( m_szRight, pszText, sizeof( m_szRight ) ); m_RightColor = col; }

	virtual void ApplySchemeSettings( vgui::IScheme *pScheme )
	{
		BaseClass::ApplySchemeSettings( pScheme );
		SetPaintBorderEnabled( false );
		SetPaintBackgroundEnabled( false );
		SetDefaultBorder( NULL );
		SetDepressedBorder( NULL );
		SetKeyFocusBorder( NULL );
	}

	virtual void Paint( void )
	{
		using namespace SurvivalUI;
		int w, h;
		GetSize( w, h );
		bool bEnabled = IsEnabled();
		bool bHot = bEnabled && ( IsArmed() || IsDepressed() );
		int iPad = Scale( 16 );

		switch ( m_iStyle )
		{
		case SVBUTTON_TAB:
		{
			Color col = IsSelected() ? Text : ( bHot ? Text : TextDim );
			vgui::HFont font = SurvivalUI::GetFont( SVFONT_HEADING );
			int tw = TextWidth( font, m_szLeft );
			int th = vgui::surface()->GetFontTall( font );
			DrawString( font, ( w - tw ) / 2, ( h - th ) / 2, col, m_szLeft );
			if ( IsSelected() )
			{
				vgui::surface()->DrawSetColor( Accent );
				vgui::surface()->DrawFilledRect( 0, h - Scale( 3 ), w, h );
			}
			break;
		}
		case SVBUTTON_PRIMARY:
		case SVBUTTON_GHOST:
		{
			bool bPrimary = ( m_iStyle == SVBUTTON_PRIMARY );
			if ( bPrimary )
			{
				Color bg = bEnabled ? Accent : PanelHi;
				if ( bHot ) bg = Color( 255, 165, 70, 255 );
				vgui::surface()->DrawSetColor( bg );
				vgui::surface()->DrawFilledRect( 0, 0, w, h );
			}
			else
			{
				vgui::surface()->DrawSetColor( bHot ? PanelHi : SurvivalUI::Panel );
				vgui::surface()->DrawFilledRect( 0, 0, w, h );
				vgui::surface()->DrawSetColor( Line );
				vgui::surface()->DrawOutlinedRect( 0, 0, w, h );
			}
			vgui::HFont font = SurvivalUI::GetFont( SVFONT_BUTTON );
			int tw = TextWidth( font, m_szLeft );
			int th = vgui::surface()->GetFontTall( font );
			Color col = bPrimary ? Color( 20, 14, 8, 255 ) : ( bHot ? Color( 255, 255, 255, 255 ) : Text );
			if ( !bEnabled ) col = TextMute;
			DrawString( font, ( w - tw ) / 2, ( h - th ) / 2, col, m_szLeft );
			break;
		}
		default:
		{
			// Row: dark strip, highlight + accent bar when hovered (Portal 2 style)
			vgui::surface()->DrawSetColor( bHot ? PanelHi : SurvivalUI::Panel );
			vgui::surface()->DrawFilledRect( 0, 0, w, h );
			if ( bHot )
			{
				vgui::surface()->DrawSetColor( Accent );
				vgui::surface()->DrawFilledRect( 0, 0, Scale( 4 ), h );
			}
			vgui::HFont font = SurvivalUI::GetFont( SVFONT_BUTTON );
			int th = vgui::surface()->GetFontTall( font );
			Color colLeft = bEnabled ? ( bHot ? Color( 255, 255, 255, 255 ) : Text ) : TextMute;
			DrawString( font, iPad, ( h - th ) / 2, colLeft, m_szLeft );
			if ( m_szRight[0] )
			{
				DrawStringRight( font, w - iPad, ( h - th ) / 2, m_RightColor, m_szRight );
			}
			break;
		}
		}
	}

private:
	int		m_iStyle;
	char	m_szLeft[128];
	char	m_szRight[64];
	Color	m_RightColor;
};

#endif // SURVIVAL_UI_H
