//========= HL Survival ======================================================//
//
// Purpose: Survival HUD. Reads only the networked survival_gamestate:
//            - wave counter, phase and timer, enemies left
//            - money and perks owned
//            - teammate health, downed and dead markers
//            - downed-teammate markers in the world
//            - end screen with the match stats and the restart/next map vote
//
//=============================================================================//

#include "cbase.h"
#include "hud.h"
#include "hudelement.h"
#include "hud_macros.h"
#include "iclientmode.h"
#include "c_playerresource.h"
#include "cdll_util.h"
#include "survival_gamestate.h"
#include "survival_shareddefs.h"
#include <vgui_controls/Panel.h>
#include <vgui/ISurface.h>
#include <vgui/ILocalize.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

static const char *s_pszPerkNames[SURVIVAL_NUM_PERKS] =
{
	"Sleight of Hand",
	"Juggernaut",
	"Medic",
	"Marathon",
	"Last Stand",
	"Jump Kit",
	"Wall Runner",
};

//-----------------------------------------------------------------------------
// Small drawing helpers
//-----------------------------------------------------------------------------
static int DrawHudText( HFont font, int x, int y, Color color, const char *pszText, int iAlign = 0 )
{
	wchar_t wszText[256];
	g_pVGuiLocalize->ConvertANSIToUnicode( pszText, wszText, sizeof( wszText ) );

	int iWide, iTall;
	surface()->GetTextSize( font, wszText, iWide, iTall );

	if ( iAlign == 1 )		// center
		x -= iWide / 2;
	else if ( iAlign == 2 )	// right
		x -= iWide;

	surface()->DrawSetTextFont( font );
	surface()->DrawSetTextColor( color );
	surface()->DrawSetTextPos( x, y );
	surface()->DrawPrintText( wszText, wcslen( wszText ) );
	return iTall;
}

static void FormatTime( float flSeconds, char *pszOut, int iSize )
{
	int iSec = (int)ceilf( MAX( 0.0f, flSeconds ) );
	Q_snprintf( pszOut, iSize, "%d:%02d", iSec / 60, iSec % 60 );
}

//=============================================================================
// CHudSurvival
//=============================================================================
class CHudSurvival : public CHudElement, public Panel
{
	DECLARE_CLASS_SIMPLE( CHudSurvival, Panel );

public:
	CHudSurvival( const char *pElementName );

	virtual void	ApplySchemeSettings( IScheme *pScheme );
	virtual bool	ShouldDraw( void );
	virtual void	Paint( void );

private:
	void	PaintWaveInfo( CSurvivalGameState *pState );
	void	PaintMoneyAndPerks( CSurvivalGameState *pState, int iLocal );
	void	PaintTeammates( CSurvivalGameState *pState, int iLocal );
	void	PaintDownedMarkers( CSurvivalGameState *pState, int iLocal );
	void	PaintEndScreen( CSurvivalGameState *pState );

	CPanelAnimationVar( HFont, m_hLargeFont, "LargeFont", "HudHintTextLarge" );
	CPanelAnimationVar( HFont, m_hSmallFont, "SmallFont", "HudHintTextSmall" );
	CPanelAnimationVar( HFont, m_hNumberFont, "NumberFont", "HudNumbersSmall" );
	CPanelAnimationVar( Color, m_TextColor, "TextColor", "FgColor" );
	CPanelAnimationVar( Color, m_DimColor, "DimColor", "255 220 0 140" );
	CPanelAnimationVar( Color, m_AlertColor, "AlertColor", "255 64 64 255" );
	CPanelAnimationVar( Color, m_GoodColor, "GoodColor", "120 230 120 255" );
	CPanelAnimationVar( Color, m_PanelColor, "PanelColor", "0 0 0 110" );
};

DECLARE_HUDELEMENT( CHudSurvival );

CHudSurvival::CHudSurvival( const char *pElementName ) : CHudElement( pElementName ), BaseClass( NULL, "HudSurvival" )
{
	Panel *pParent = g_pClientMode->GetViewport();
	SetParent( pParent );

	// Always visible, even while dead / spectating.
	SetHiddenBits( 0 );
}

void CHudSurvival::ApplySchemeSettings( IScheme *pScheme )
{
	BaseClass::ApplySchemeSettings( pScheme );
	SetPaintBackgroundEnabled( false );

	// Cover the whole screen; everything is positioned inside Paint().
	int iScreenWide, iScreenTall;
	surface()->GetScreenSize( iScreenWide, iScreenTall );
	SetBounds( 0, 0, iScreenWide, iScreenTall );
}

bool CHudSurvival::ShouldDraw( void )
{
	return SurvivalGameState() != NULL && CHudElement::ShouldDraw();
}

void CHudSurvival::Paint( void )
{
	CSurvivalGameState *pState = SurvivalGameState();
	C_BasePlayer *pLocal = C_BasePlayer::GetLocalPlayer();
	if ( !pState || !pLocal )
		return;

	int iLocal = pLocal->entindex();

	if ( pState->IsPhase( SURVIVAL_PHASE_GAMEOVER ) )
	{
		PaintEndScreen( pState );
		return;
	}

	PaintWaveInfo( pState );
	PaintMoneyAndPerks( pState, iLocal );
	PaintTeammates( pState, iLocal );
	PaintDownedMarkers( pState, iLocal );
}

static void CountReady( CSurvivalGameState *pState, int &iReady, int &iTotal )
{
	iReady = iTotal = 0;
	if ( !g_PR )
		return;
	for ( int i = 1; i <= gpGlobals->maxClients && i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		if ( !g_PR->IsConnected( i ) || g_PR->IsFakePlayer( i ) )
			continue;
		iTotal++;
		if ( pState->IsReady( i ) )
			iReady++;
	}
}

//-----------------------------------------------------------------------------
// Top center: wave, phase, timer, enemies
//-----------------------------------------------------------------------------
void CHudSurvival::PaintWaveInfo( CSurvivalGameState *pState )
{
	int iCenterX = GetWide() / 2;
	int y = YRES( 8 );
	char szLine[128];
	char szTime[32];

	switch ( pState->GetPhase() )
	{
	case SURVIVAL_PHASE_WAITING:
	{
		extern ConVar sv_survival_ready_to_start;
		int iReady = 0, iTotal = 0;
		CountReady( pState, iReady, iTotal );

		if ( sv_survival_ready_to_start.GetBool() )
		{
			Q_snprintf( szLine, sizeof( szLine ), "WAITING FOR PLAYERS  %d/%d READY", iReady, iTotal );
			if ( pState->GetPhaseEndTime() > 0.0f )
			{
				FormatTime( pState->GetPhaseTimeLeft(), szTime, sizeof( szTime ) );
				Q_snprintf( szLine, sizeof( szLine ), "WAITING FOR PLAYERS  %d/%d READY  (%s)", iReady, iTotal, szTime );
			}
		}
		else if ( pState->GetPhaseEndTime() > 0.0f )
		{
			FormatTime( pState->GetPhaseTimeLeft(), szTime, sizeof( szTime ) );
			Q_snprintf( szLine, sizeof( szLine ), "WAVE 1 IN %s", szTime );
		}
		else
		{
			Q_strncpy( szLine, "WAITING FOR PLAYERS", sizeof( szLine ) );
		}
		y += DrawHudText( m_hLargeFont, iCenterX, y, m_TextColor, szLine, 1 );

		C_BasePlayer *pLocal = C_BasePlayer::GetLocalPlayer();
		bool bLocalReady = pLocal && pState->IsReady( pLocal->entindex() );
		const char *pszKey = engine->Key_LookupBinding( SURVIVAL_CMD_READY );
		char szKey[32];
		Q_strncpy( szKey, pszKey ? pszKey : "F3", sizeof( szKey ) );
		Q_strupr( szKey );
		if ( bLocalReady )
			Q_snprintf( szLine, sizeof( szLine ), "You're ready. Press %s to cancel.", szKey );
		else
			Q_snprintf( szLine, sizeof( szLine ), "Buy gear at an armory, then press %s to ready up. Wave 1 starts when everyone is ready.", szKey );
		DrawHudText( m_hSmallFont, iCenterX, y + YRES( 2 ), bLocalReady ? m_GoodColor : m_DimColor, szLine, 1 );
		break;
	}

	case SURVIVAL_PHASE_BUY:
		FormatTime( pState->GetPhaseTimeLeft(), szTime, sizeof( szTime ) );
		Q_snprintf( szLine, sizeof( szLine ), "WAVE %d SURVIVED  -  NEXT WAVE IN %s", pState->GetWave(), szTime );
		y += DrawHudText( m_hLargeFont, iCenterX, y, m_GoodColor, szLine, 1 );
		DrawHudText( m_hSmallFont, iCenterX, y + YRES( 2 ), m_DimColor, "Buy phase: armories open. survival_ready to skip.", 1 );
		break;

	case SURVIVAL_PHASE_WAVE:
		Q_snprintf( szLine, sizeof( szLine ), pState->IsSpecialWave() ? "WAVE %d  (SPECIAL)" : "WAVE %d", pState->GetWave() );
		y += DrawHudText( m_hLargeFont, iCenterX, y, pState->IsSpecialWave() ? m_AlertColor : m_TextColor, szLine, 1 );
		Q_snprintf( szLine, sizeof( szLine ), "ENEMIES LEFT: %d", pState->GetEnemiesLeft() );
		DrawHudText( m_hSmallFont, iCenterX, y + YRES( 2 ), m_TextColor, szLine, 1 );
		break;
	}
}

//-----------------------------------------------------------------------------
// Bottom center-right: money and perks
//-----------------------------------------------------------------------------
void CHudSurvival::PaintMoneyAndPerks( CSurvivalGameState *pState, int iLocal )
{
	char szLine[64];
	int x = GetWide() - XRES( 16 );
	int y = GetTall() - YRES( 96 );
	int iPerks = pState->GetPerks( iLocal );

	extern ConVar cl_survival_hud;
	if ( cl_survival_hud.GetBool() )
	{
		// Money lives in the status block; perks stack just above it.
		int nPerks = 0;
		for ( int i = 0; i < SURVIVAL_NUM_PERKS; i++ )
			if ( iPerks & ( 1 << i ) ) nPerks++;
		y = GetTall() - YRES( 68 ) - nPerks * surface()->GetFontTall( m_hSmallFont );
	}
	else
	{
		Q_snprintf( szLine, sizeof( szLine ), "$%d", pState->GetMoney( iLocal ) );
		y += DrawHudText( m_hNumberFont, x, y, m_GoodColor, szLine, 2 );
	}

	for ( int i = 0; i < SURVIVAL_NUM_PERKS; i++ )
	{
		if ( iPerks & ( 1 << i ) )
		{
			y += DrawHudText( m_hSmallFont, x, y, m_DimColor, s_pszPerkNames[i], 2 );
		}
	}
}

//-----------------------------------------------------------------------------
// Left: teammates
//-----------------------------------------------------------------------------
void CHudSurvival::PaintTeammates( CSurvivalGameState *pState, int iLocal )
{
	if ( !g_PR )
		return;

	int x = XRES( 12 );
	int y = YRES( 120 );
	int iBarWide = XRES( 70 );
	int iBarTall = YRES( 4 );

	for ( int i = 1; i <= gpGlobals->maxClients && i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		if ( i == iLocal || !g_PR->IsConnected( i ) )
			continue;

		bool bDowned = pState->IsDowned( i );
		bool bAlive = g_PR->IsAlive( i );

		Color nameColor = m_TextColor;
		char szStatus[64] = "";
		if ( !bAlive )
		{
			nameColor = m_DimColor;
			Q_strncpy( szStatus, "  DEAD", sizeof( szStatus ) );
		}
		else if ( bDowned )
		{
			nameColor = m_AlertColor;
			float flLeft = MAX( 0.0f, pState->GetBleedOutTime( i ) - gpGlobals->curtime );
			Q_snprintf( szStatus, sizeof( szStatus ), "  DOWN (%.0fs)", flLeft );
		}

		else if ( ( pState->IsPhase( SURVIVAL_PHASE_WAITING ) || pState->IsPhase( SURVIVAL_PHASE_BUY ) ) && pState->IsReady( i ) )
		{
			nameColor = m_GoodColor;
			Q_strncpy( szStatus, "  READY", sizeof( szStatus ) );
		}

		char szLine[128];
		Q_snprintf( szLine, sizeof( szLine ), "%s%s", g_PR->GetPlayerName( i ), szStatus );
		y += DrawHudText( m_hSmallFont, x, y, nameColor, szLine );

		// Health bar
		float flHealth = bAlive ? clamp( g_PR->GetHealth( i ) / 100.0f, 0.0f, 1.5f ) : 0.0f;
		surface()->DrawSetColor( m_PanelColor );
		surface()->DrawFilledRect( x, y, x + iBarWide, y + iBarTall );
		surface()->DrawSetColor( bDowned ? m_AlertColor : m_GoodColor );
		surface()->DrawFilledRect( x, y, x + (int)( iBarWide * MIN( flHealth, 1.0f ) ), y + iBarTall );

		// Revive progress under the bar
		float flRevive = pState->GetReviveProgress( i );
		if ( bDowned && flRevive > 0.0f )
		{
			surface()->DrawSetColor( m_TextColor );
			surface()->DrawFilledRect( x, y + iBarTall + 1, x + (int)( iBarWide * flRevive ), y + iBarTall * 2 );
		}

		y += iBarTall * 2 + YRES( 6 );
	}
}

//-----------------------------------------------------------------------------
// World markers over downed teammates
//-----------------------------------------------------------------------------
void CHudSurvival::PaintDownedMarkers( CSurvivalGameState *pState, int iLocal )
{
	C_BasePlayer *pLocal = C_BasePlayer::GetLocalPlayer();

	for ( int i = 1; i <= gpGlobals->maxClients && i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		if ( i == iLocal || !pState->IsDowned( i ) )
			continue;

		C_BasePlayer *pPlayer = UTIL_PlayerByIndex( i );
		if ( !pPlayer || pPlayer->IsDormant() )
			continue;

		Vector vecPos = pPlayer->GetAbsOrigin() + Vector( 0, 0, 48 );
		int iX, iY;
		if ( !GetVectorInScreenSpace( vecPos, iX, iY ) )
			continue;

		float flDist = pLocal ? ( pLocal->GetAbsOrigin() - pPlayer->GetAbsOrigin() ).Length() : 0.0f;
		char szLine[64];
		Q_snprintf( szLine, sizeof( szLine ), "REVIVE  %dm", (int)( flDist * 0.0254f ) );

		// Blink when close to bleeding out
		float flLeft = pState->GetBleedOutTime( i ) - gpGlobals->curtime;
		Color color = m_AlertColor;
		if ( flLeft < 10.0f && ( (int)( gpGlobals->curtime * 4.0f ) & 1 ) )
			color = m_TextColor;

		DrawHudText( m_hSmallFont, iX, iY, color, szLine, 1 );
	}
}

//-----------------------------------------------------------------------------
// End screen
//-----------------------------------------------------------------------------
void CHudSurvival::PaintEndScreen( CSurvivalGameState *pState )
{
	int iWide = XRES( 360 );
	int iTall = YRES( 220 );
	int x0 = ( GetWide() - iWide ) / 2;
	int y0 = ( GetTall() - iTall ) / 2;

	surface()->DrawSetColor( Color( 0, 0, 0, 200 ) );
	surface()->DrawFilledRect( x0, y0, x0 + iWide, y0 + iTall );

	int iCenterX = GetWide() / 2;
	int y = y0 + YRES( 10 );
	char szLine[128];

	int iSurvived = MAX( 0, pState->GetWave() - 1 );
	y += DrawHudText( m_hLargeFont, iCenterX, y, m_AlertColor, "GAME OVER", 1 );
	Q_snprintf( szLine, sizeof( szLine ), "Waves survived: %d      Best on this map: %d", iSurvived, MAX( iSurvived, pState->GetBestWave() ) );
	y += DrawHudText( m_hSmallFont, iCenterX, y + YRES( 4 ), m_TextColor, szLine, 1 ) + YRES( 12 );

	// Columns
	int xName = x0 + XRES( 16 );
	int xKills = x0 + XRES( 190 );
	int xRevives = x0 + XRES( 250 );
	int xMoney = x0 + iWide - XRES( 16 );

	DrawHudText( m_hSmallFont, xName, y, m_DimColor, "PLAYER" );
	DrawHudText( m_hSmallFont, xKills, y, m_DimColor, "KILLS", 1 );
	DrawHudText( m_hSmallFont, xRevives, y, m_DimColor, "REVIVES", 1 );
	y += DrawHudText( m_hSmallFont, xMoney, y, m_DimColor, "EARNED", 2 ) + YRES( 4 );

	for ( int i = 1; i <= gpGlobals->maxClients && i < SURVIVAL_PLAYER_SLOTS; i++ )
	{
		if ( !g_PR || !g_PR->IsConnected( i ) )
			continue;

		DrawHudText( m_hSmallFont, xName, y, m_TextColor, g_PR->GetPlayerName( i ) );
		Q_snprintf( szLine, sizeof( szLine ), "%d", pState->GetKills( i ) );
		DrawHudText( m_hSmallFont, xKills, y, m_TextColor, szLine, 1 );
		Q_snprintf( szLine, sizeof( szLine ), "%d", pState->GetRevives( i ) );
		DrawHudText( m_hSmallFont, xRevives, y, m_TextColor, szLine, 1 );
		Q_snprintf( szLine, sizeof( szLine ), "$%d", pState->GetMoneyEarned( i ) );
		y += DrawHudText( m_hSmallFont, xMoney, y, m_GoodColor, szLine, 2 ) + YRES( 2 );
	}

	char szTime[32];
	FormatTime( pState->GetPhaseTimeLeft(), szTime, sizeof( szTime ) );
	Q_snprintf( szLine, sizeof( szLine ), "Vote: restart %d - next map %d   (%s)", pState->GetVotesRestart(), pState->GetVotesNextMap(), szTime );
	DrawHudText( m_hSmallFont, iCenterX, y0 + iTall - YRES( 34 ), m_TextColor, szLine, 1 );
	DrawHudText( m_hSmallFont, iCenterX, y0 + iTall - YRES( 20 ), m_DimColor, "survival_vote restart  /  survival_vote nextmap", 1 );
}
