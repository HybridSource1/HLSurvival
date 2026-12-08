//========= HL Survival ======================================================//
//
// Purpose: Shared look for the survival menus. See survival_ui.h.
//
//=============================================================================//

#include "cbase.h"
#include "survival_ui.h"
#include <vgui/ISurface.h>
#include <vgui/ILocalize.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

namespace SurvivalUI
{
	const Color Bg( 18, 19, 21, 245 );
	const Color BgDeep( 11, 12, 13, 255 );
	const Color Panel( 30, 31, 34, 255 );
	const Color PanelHi( 42, 44, 48, 255 );
	const Color Line( 54, 56, 61, 255 );
	const Color Text( 226, 228, 232, 255 );
	const Color TextDim( 146, 150, 156, 255 );
	const Color TextMute( 96, 99, 105, 255 );
	const Color Accent( 240, 140, 40, 255 );
	const Color AccentSoft( 240, 140, 40, 70 );
}

struct SurvivalFontDef_t
{
	const char	*pszFace;
	int			iTall1080;
	int			iWeight;
};

// Face names match the fonts in resource/fonts (registered below and by SourceScheme.res).
static const SurvivalFontDef_t s_FontDefs[SVFONT_COUNT] =
{
	{ "Barlow Condensed SemiBold",	46, 600 },	// SVFONT_TITLE
	{ "Barlow Condensed SemiBold",	27, 600 },	// SVFONT_HEADING
	{ "Barlow Condensed Medium",	25, 500 },	// SVFONT_BUTTON
	{ "Barlow",						21, 400 },	// SVFONT_BODY
	{ "Barlow",						17, 400 },	// SVFONT_SMALL
};

// Fallback when a custom font isn't available
static const char *s_pszFallbackFace = "Tahoma";

static HFont s_Fonts[SVFONT_COUNT];
static int s_iFontScreenTall = -1;

static void RegisterFontFiles()
{
	static bool s_bDone = false;
	if ( s_bDone )
		return;
	s_bDone = true;

	surface()->AddCustomFontFile( "Barlow Condensed Medium", "resource/fonts/BarlowCondensed-Medium.ttf" );
	surface()->AddCustomFontFile( "Barlow Condensed SemiBold", "resource/fonts/BarlowCondensed-SemiBold.ttf" );
	surface()->AddCustomFontFile( "Barlow", "resource/fonts/Barlow-Regular.ttf" );
	surface()->AddCustomFontFile( "Barlow SemiBold", "resource/fonts/Barlow-SemiBold.ttf" );
}

int SurvivalUI::Scale( int iPixels )
{
	int w, h;
	surface()->GetScreenSize( w, h );
	return MAX( 1, (int)( iPixels * ( h / 1080.0f ) + 0.5f ) );
}

HFont SurvivalUI::GetFont( SurvivalFont_t font )
{
	int w, h;
	surface()->GetScreenSize( w, h );
	if ( h != s_iFontScreenTall )
	{
		RegisterFontFiles();
		s_iFontScreenTall = h;
		for ( int i = 0; i < SVFONT_COUNT; i++ )
		{
			if ( !s_Fonts[i] )
				s_Fonts[i] = surface()->CreateFont();

			int iTall = MAX( 10, Scale( s_FontDefs[i].iTall1080 ) );
			if ( !surface()->SetFontGlyphSet( s_Fonts[i], s_FontDefs[i].pszFace, iTall, s_FontDefs[i].iWeight, 0, 0, ISurface::FONTFLAG_ANTIALIAS ) )
			{
				surface()->SetFontGlyphSet( s_Fonts[i], s_pszFallbackFace, iTall, s_FontDefs[i].iWeight, 0, 0, ISurface::FONTFLAG_ANTIALIAS );
			}
		}
	}
	return s_Fonts[clamp( (int)font, 0, SVFONT_COUNT - 1 )];
}

void SurvivalUI::DrawWindow( int x, int y, int w, int h )
{
	surface()->DrawSetColor( Bg );
	surface()->DrawFilledRect( x, y, x + w, y + h );
	surface()->DrawSetColor( Line );
	surface()->DrawOutlinedRect( x, y, x + w, y + h );
	surface()->DrawSetColor( Accent );
	surface()->DrawFilledRect( x, y, x + w, y + MAX( 2, Scale( 3 ) ) );
}

static void ToWide( const char *pszText, wchar_t *pwszOut, int iOutBytes )
{
	g_pVGuiLocalize->ConvertANSIToUnicode( pszText ? pszText : "", pwszOut, iOutBytes );
}

int SurvivalUI::TextWidth( HFont font, const char *pszText )
{
	wchar_t wsz[256];
	ToWide( pszText, wsz, sizeof( wsz ) );
	int tw, th;
	surface()->GetTextSize( font, wsz, tw, th );
	return tw;
}

void SurvivalUI::DrawString( HFont font, int x, int y, Color col, const char *pszText )
{
	wchar_t wsz[256];
	ToWide( pszText, wsz, sizeof( wsz ) );
	surface()->DrawSetTextFont( font );
	surface()->DrawSetTextColor( col );
	surface()->DrawSetTextPos( x, y );
	surface()->DrawPrintText( wsz, wcslen( wsz ) );
}

void SurvivalUI::DrawStringRight( HFont font, int xRight, int y, Color col, const char *pszText )
{
	DrawString( font, xRight - TextWidth( font, pszText ), y, col, pszText );
}
