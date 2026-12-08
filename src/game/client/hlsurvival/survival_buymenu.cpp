//========= HL Survival ======================================================//
//
// Purpose: Armory buy menu. The server opens it (survival_buymenu <mask>)
//          when a player uses a survival_armory; tabs are limited to what that
//          armory sells. Every purchase is sent as "survival_buy <id>" and
//          validated on the server, so this menu is display only.
//
//=============================================================================//

#include "cbase.h"
#include "ienginevgui.h"
#include "survival_shop.h"
#include "survival_gamestate.h"
#include "survival_ui.h"
#include <vgui/ISurface.h>
#include <vgui/IVGui.h>
#include <vgui_controls/Frame.h>
#include <vgui_controls/Button.h>
#include <vgui_controls/Label.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

static const char *s_pszCategoryNames[SURVIVAL_SHOP_CATEGORY_COUNT] =
{
	"Weapons",
	"Equipment",
	"Perks",
	"Air Support",
};

// Which armory type sells each category
static int CategoryArmoryMask( int iCategory )
{
	switch ( iCategory )
	{
	case SURVIVAL_SHOP_WEAPON:		return SURVIVAL_ARMORY_WEAPONS;
	case SURVIVAL_SHOP_EQUIPMENT:	return SURVIVAL_ARMORY_EQUIPMENT;
	case SURVIVAL_SHOP_PERK:		return SURVIVAL_ARMORY_EQUIPMENT;
	case SURVIVAL_SHOP_AIRSUPPORT:	return SURVIVAL_ARMORY_AIRSUPPORT;
	}
	return 0;
}

//=============================================================================
// CSurvivalBuyMenu
//
// Owner-drawn: the window, header and funds are painted in PaintBackground;
// the buttons draw themselves. Layout is computed from the screen height.
//=============================================================================
class CSurvivalBuyMenu : public Frame
{
	DECLARE_CLASS_SIMPLE( CSurvivalBuyMenu, Frame );

public:
	CSurvivalBuyMenu();

	void	Open( int iArmoryMask );

	virtual void	OnCommand( const char *pszCommand );
	virtual void	OnThink( void );
	virtual void	OnKeyCodeTyped( KeyCode code );
	virtual void	PerformLayout( void );
	virtual void	ApplySchemeSettings( IScheme *pScheme );
	virtual void	PaintBackground( void );

private:
	void	SelectCategory( int iCategory );
	void	UpdateButtons( bool bForce );

	struct ItemButton_t
	{
		CSurvivalMenuButton			*pButton;
		const SurvivalShopItem_t	*pItem;
	};

	CSurvivalMenuButton		*m_pReadyButton;
	CSurvivalMenuButton		*m_pCloseButton;
	CSurvivalMenuButton		*m_pCategoryButtons[SURVIVAL_SHOP_CATEGORY_COUNT];
	CUtlVector<ItemButton_t> m_Buttons;
	char					m_szInfo[128];
	int						m_iTabsBottom;
	int						m_iArmoryMask;
	int						m_iCategory;
	int						m_iLastMoney;
	int						m_iLastPhase;
	int						m_iLastWave;
	int						m_iLastPerks;
	bool					m_bLastReady;
};

static CSurvivalBuyMenu *s_pBuyMenu = NULL;

CSurvivalBuyMenu::CSurvivalBuyMenu() : BaseClass( NULL, "SurvivalBuyMenu" )
{
	SetParent( enginevgui->GetPanel( PANEL_CLIENTDLL ) );
	SetScheme( "ClientScheme" );
	SetProportional( false );
	SetTitle( "", false );
	SetTitleBarVisible( false );
	SetSizeable( false );
	SetMoveable( false );
	SetDeleteSelfOnClose( false );
	SetMinimizeButtonVisible( false );
	SetMaximizeButtonVisible( false );
	SetMenuButtonVisible( false );
	SetCloseButtonVisible( false );

	m_pReadyButton = new CSurvivalMenuButton( this, "ReadyButton", "READY", this, "ready", SVBUTTON_PRIMARY );
	m_pCloseButton = new CSurvivalMenuButton( this, "CloseButton", "CLOSE", this, "close", SVBUTTON_GHOST );

	for ( int iCategory = 0; iCategory < SURVIVAL_SHOP_CATEGORY_COUNT; iCategory++ )
	{
		char szCommand[32];
		Q_snprintf( szCommand, sizeof( szCommand ), "category %d", iCategory );
		char szUpper[64];
		Q_strncpy( szUpper, s_pszCategoryNames[iCategory], sizeof( szUpper ) );
		Q_strupr( szUpper );
		m_pCategoryButtons[iCategory] = new CSurvivalMenuButton( this, s_pszCategoryNames[iCategory], szUpper, this, szCommand, SVBUTTON_TAB );
	}

	// One row per shop item; PerformLayout positions the visible ones.
	for ( int i = 0; i < SurvivalShop_NumItems(); i++ )
	{
		const SurvivalShopItem_t *pItem = SurvivalShop_GetItem( i );

		char szCommand[64];
		Q_snprintf( szCommand, sizeof( szCommand ), "buy %s", pItem->pszId );

		CSurvivalMenuButton *pButton = new CSurvivalMenuButton( this, pItem->pszId, pItem->pszName, this, szCommand, SVBUTTON_ROW );
		ItemButton_t entry = { pButton, pItem };
		m_Buttons.AddToTail( entry );
	}

	m_szInfo[0] = 0;
	m_iTabsBottom = 0;
	m_iArmoryMask = SURVIVAL_ARMORY_ALL;
	m_iCategory = 0;
	m_iLastMoney = m_iLastPhase = m_iLastWave = m_iLastPerks = -1;
	m_bLastReady = false;

	SetVisible( false );
}

void CSurvivalBuyMenu::ApplySchemeSettings( IScheme *pScheme )
{
	BaseClass::ApplySchemeSettings( pScheme );
	SetBorder( NULL );
	SetPaintBorderEnabled( false );
	SetPaintBackgroundEnabled( true );
	SetBgColor( Color( 0, 0, 0, 0 ) );
}

void CSurvivalBuyMenu::PaintBackground( void )
{
	using namespace SurvivalUI;
	int w, h;
	GetSize( w, h );
	DrawWindow( 0, 0, w, h );

	int iMargin = Scale( 28 );
	HFont hTitle = GetFont( SVFONT_TITLE );
	HFont hSmall = GetFont( SVFONT_SMALL );

	DrawString( hTitle, iMargin, Scale( 20 ), Text, "ARMORY" );
	DrawString( hSmall, iMargin, Scale( 20 ) + surface()->GetFontTall( hTitle ), TextDim, m_szInfo );

	// Funds, top right
	CSurvivalGameState *pState = SurvivalGameState();
	C_BasePlayer *pLocal = C_BasePlayer::GetLocalPlayer();
	if ( pState && pLocal )
	{
		char szMoney[32];
		Q_snprintf( szMoney, sizeof( szMoney ), "$%d", pState->GetMoney( pLocal->entindex() ) );
		DrawStringRight( hSmall, w - iMargin, Scale( 22 ), TextDim, "FUNDS" );
		DrawStringRight( hTitle, w - iMargin, Scale( 22 ) + surface()->GetFontTall( hSmall ), Accent, szMoney );
	}

	// Divider under the tabs
	surface()->DrawSetColor( Line );
	surface()->DrawFilledRect( iMargin, m_iTabsBottom, w - iMargin, m_iTabsBottom + 1 );
}

void CSurvivalBuyMenu::Open( int iArmoryMask )
{
	m_iArmoryMask = iArmoryMask;

	// Start on the first category this armory sells.
	int iFirst = -1;
	for ( int iCategory = 0; iCategory < SURVIVAL_SHOP_CATEGORY_COUNT; iCategory++ )
	{
		bool bSold = ( m_iArmoryMask & CategoryArmoryMask( iCategory ) ) != 0;
		m_pCategoryButtons[iCategory]->SetVisible( bSold );
		if ( bSold && iFirst < 0 )
			iFirst = iCategory;
	}
	if ( iFirst < 0 || !( m_iArmoryMask & CategoryArmoryMask( m_iCategory ) ) )
		m_iCategory = MAX( 0, iFirst );

	SelectCategory( m_iCategory );

	SetVisible( true );
	MoveToFront();
	RequestFocus();
	SetKeyBoardInputEnabled( true );
	SetMouseInputEnabled( true );
	Activate();
}

void CSurvivalBuyMenu::SelectCategory( int iCategory )
{
	m_iCategory = iCategory;

	for ( int i = 0; i < m_Buttons.Count(); i++ )
	{
		m_Buttons[i].pButton->SetVisible( m_Buttons[i].pItem->iCategory == m_iCategory );
	}

	for ( int i = 0; i < SURVIVAL_SHOP_CATEGORY_COUNT; i++ )
	{
		m_pCategoryButtons[i]->SetSelected( i == m_iCategory );
	}

	UpdateButtons( true );
	InvalidateLayout( true );
}

void CSurvivalBuyMenu::PerformLayout( void )
{
	BaseClass::PerformLayout();
	using namespace SurvivalUI;

	int iScreenWide, iScreenTall;
	surface()->GetScreenSize( iScreenWide, iScreenTall );

	int iMargin = Scale( 28 );
	int iRowTall = Scale( 46 );
	int iGap = Scale( 4 );
	int iHeaderTall = Scale( 104 );
	int iTabsTall = Scale( 46 );
	int iFooterTall = Scale( 84 );

	int iItems = 0;
	for ( int i = 0; i < m_Buttons.Count(); i++ )
	{
		if ( m_Buttons[i].pButton->IsVisible() )
			iItems++;
	}

	int iWide = MIN( iScreenWide - 40, Scale( 760 ) );
	int iListTall = MAX( iItems, 1 ) * ( iRowTall + iGap );
	int iTall = MIN( iScreenTall - 40, iHeaderTall + iTabsTall + Scale( 16 ) + iListTall + iFooterTall );
	SetBounds( ( iScreenWide - iWide ) / 2, ( iScreenTall - iTall ) / 2, iWide, iTall );

	int iContentWide = iWide - iMargin * 2;
	int iY = iHeaderTall;

	// Tabs share the row, left aligned and sized to their text
	int iTabX = iMargin;
	for ( int i = 0; i < SURVIVAL_SHOP_CATEGORY_COUNT; i++ )
	{
		if ( !m_pCategoryButtons[i]->IsVisible() )
			continue;
		char szUpper[64];
		Q_strncpy( szUpper, s_pszCategoryNames[i], sizeof( szUpper ) );
		Q_strupr( szUpper );
		int iTabWide = TextWidth( GetFont( SVFONT_HEADING ), szUpper ) + Scale( 28 );
		m_pCategoryButtons[i]->SetBounds( iTabX, iY, iTabWide, iTabsTall );
		iTabX += iTabWide + Scale( 6 );
	}
	iY += iTabsTall;
	m_iTabsBottom = iY;
	iY += Scale( 16 );

	for ( int i = 0; i < m_Buttons.Count(); i++ )
	{
		CSurvivalMenuButton *pButton = m_Buttons[i].pButton;
		if ( !pButton->IsVisible() )
			continue;
		pButton->SetBounds( iMargin, iY, iContentWide, iRowTall );
		iY += iRowTall + iGap;
	}

	int iButtonWide = Scale( 170 );
	int iButtonTall = Scale( 48 );
	int iFooterY = iTall - iMargin - iButtonTall;
	m_pCloseButton->SetBounds( iWide - iMargin - iButtonWide, iFooterY, iButtonWide, iButtonTall );
	m_pReadyButton->SetBounds( iWide - iMargin - iButtonWide * 2 - Scale( 10 ), iFooterY, iButtonWide, iButtonTall );
}

void CSurvivalBuyMenu::UpdateButtons( bool bForce )
{
	using namespace SurvivalUI;
	CSurvivalGameState *pState = SurvivalGameState();
	C_BasePlayer *pLocal = C_BasePlayer::GetLocalPlayer();
	if ( !pState || !pLocal )
		return;

	int iSlot = pLocal->entindex();
	int iMoney = pState->GetMoney( iSlot );
	int iPhase = pState->GetPhase();
	int iWave = pState->GetWave();
	int iPerks = pState->GetPerks( iSlot );
	bool bReady = pState->IsReady( iSlot );

	if ( !bForce && iMoney == m_iLastMoney && iPhase == m_iLastPhase && iWave == m_iLastWave && iPerks == m_iLastPerks && bReady == m_bLastReady )
		return;

	m_iLastMoney = iMoney;
	m_iLastPhase = iPhase;
	m_iLastWave = iWave;
	m_iLastPerks = iPerks;
	m_bLastReady = bReady;

	bool bDuringWave = ( iPhase == SURVIVAL_PHASE_WAVE );
	int iUnlockWave = bDuringWave ? iWave : iWave + 1;

	if ( bDuringWave )
		Q_snprintf( m_szInfo, sizeof( m_szInfo ), "WAVE %d IN PROGRESS  \xC2\xB7  PRICES MARKED UP", iWave );
	else
		Q_snprintf( m_szInfo, sizeof( m_szInfo ), "BUY PHASE  \xC2\xB7  NEXT WAVE %d", iWave + 1 );

	m_pReadyButton->SetVisible( !bDuringWave );
	m_pReadyButton->SetLeft( bReady ? "NOT READY" : "READY" );

	char szText[64];
	for ( int i = 0; i < m_Buttons.Count(); i++ )
	{
		const SurvivalShopItem_t *pItem = m_Buttons[i].pItem;
		CSurvivalMenuButton *pButton = m_Buttons[i].pButton;

		int iPrice = SurvivalShop_GetPrice( pItem, bDuringWave );
		bool bOwnedPerk = ( pItem->iAction == SURVIVAL_GIVE_PERK ) && pState->HasPerk( iSlot, pItem->iAmount );

		if ( iPrice < 0 )
			pButton->SetRight( "CLOSED DURING WAVES", TextMute );
		else if ( pItem->iMinWave > iUnlockWave )
		{
			Q_snprintf( szText, sizeof( szText ), "UNLOCKS AT WAVE %d", pItem->iMinWave );
			pButton->SetRight( szText, TextMute );
		}
		else if ( bOwnedPerk )
			pButton->SetRight( "OWNED", TextDim );
		else
		{
			Q_snprintf( szText, sizeof( szText ), "$%d", iPrice );
			pButton->SetRight( szText, iPrice <= iMoney ? Accent : Color( 200, 80, 70, 255 ) );
		}

		pButton->SetEnabled( iPrice >= 0 && iPrice <= iMoney && pItem->iMinWave <= iUnlockWave && !bOwnedPerk );
	}

	Repaint();
}

void CSurvivalBuyMenu::OnThink( void )
{
	BaseClass::OnThink();

	CSurvivalGameState *pState = SurvivalGameState();
	C_BasePlayer *pLocal = C_BasePlayer::GetLocalPlayer();
	if ( !pState || !pLocal || !pLocal->IsAlive() || pState->IsDowned( pLocal->entindex() ) || pState->IsPhase( SURVIVAL_PHASE_GAMEOVER ) )
	{
		Close();
		return;
	}

	UpdateButtons( false );
}

void CSurvivalBuyMenu::OnCommand( const char *pszCommand )
{
	if ( !Q_strnicmp( pszCommand, "buy ", 4 ) )
	{
		char szCmd[128];
		Q_snprintf( szCmd, sizeof( szCmd ), "%s %s\n", SURVIVAL_CMD_BUY, pszCommand + 4 );
		engine->ClientCmd_Unrestricted( szCmd );
		return;
	}

	if ( !Q_strnicmp( pszCommand, "category ", 9 ) )
	{
		SelectCategory( clamp( atoi( pszCommand + 9 ), 0, SURVIVAL_SHOP_CATEGORY_COUNT - 1 ) );
		return;
	}

	if ( !Q_stricmp( pszCommand, "ready" ) )
	{
		engine->ClientCmd_Unrestricted( SURVIVAL_CMD_READY "\n" );
		return;
	}

	if ( !Q_stricmp( pszCommand, "close" ) )
	{
		Close();
		return;
	}

	BaseClass::OnCommand( pszCommand );
}

void CSurvivalBuyMenu::OnKeyCodeTyped( KeyCode code )
{
	if ( code == KEY_ESCAPE )
	{
		Close();
		return;
	}

	BaseClass::OnKeyCodeTyped( code );
}

//-----------------------------------------------------------------------------
// Opened by the server when a player uses an armory.
//-----------------------------------------------------------------------------
CON_COMMAND_F( survival_buymenu, "Open the armory buy menu (sent by the server when using an armory).", FCVAR_SERVER_CAN_EXECUTE | FCVAR_CLIENTCMD_CAN_EXECUTE )
{
	int iMask = ( args.ArgC() >= 2 ) ? atoi( args[1] ) : SURVIVAL_ARMORY_ALL;
	if ( iMask <= 0 )
		iMask = SURVIVAL_ARMORY_ALL;

	if ( !s_pBuyMenu )
		s_pBuyMenu = new CSurvivalBuyMenu();

	s_pBuyMenu->Open( iMask );
}
