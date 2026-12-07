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
// Layout is done in PerformLayout from the real font height and screen size,
// so rows never overlap at any resolution. Categories are plain buttons along
// the top; only the selected category's items are shown.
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

private:
	void	SelectCategory( int iCategory );
	void	UpdateButtons( bool bForce );

	struct ItemButton_t
	{
		Button						*pButton;
		const SurvivalShopItem_t	*pItem;
	};

	Label					*m_pMoneyLabel;
	Label					*m_pInfoLabel;
	Button					*m_pReadyButton;
	Button					*m_pCloseButton;
	Button					*m_pCategoryButtons[SURVIVAL_SHOP_CATEGORY_COUNT];
	CUtlVector<ItemButton_t> m_Buttons;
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
	SetTitle( "Armory", true );
	SetSizeable( false );
	SetMoveable( true );
	SetDeleteSelfOnClose( false );
	SetMinimizeButtonVisible( false );
	SetMaximizeButtonVisible( false );
	SetMenuButtonVisible( false );

	m_pMoneyLabel = new Label( this, "MoneyLabel", "" );
	m_pInfoLabel = new Label( this, "InfoLabel", "" );
	m_pReadyButton = new Button( this, "ReadyButton", "Ready", this, "ready" );
	m_pCloseButton = new Button( this, "CloseButton", "Close", this, "close" );

	for ( int iCategory = 0; iCategory < SURVIVAL_SHOP_CATEGORY_COUNT; iCategory++ )
	{
		char szCommand[32];
		Q_snprintf( szCommand, sizeof( szCommand ), "category %d", iCategory );
		m_pCategoryButtons[iCategory] = new Button( this, s_pszCategoryNames[iCategory], s_pszCategoryNames[iCategory], this, szCommand );
	}

	// One button per shop item; PerformLayout positions the visible ones.
	for ( int i = 0; i < SurvivalShop_NumItems(); i++ )
	{
		const SurvivalShopItem_t *pItem = SurvivalShop_GetItem( i );

		char szCommand[64];
		Q_snprintf( szCommand, sizeof( szCommand ), "buy %s", pItem->pszId );

		Button *pButton = new Button( this, pItem->pszId, pItem->pszName, this, szCommand );
		pButton->SetContentAlignment( Label::a_west );

		ItemButton_t entry = { pButton, pItem };
		m_Buttons.AddToTail( entry );
	}

	m_iArmoryMask = SURVIVAL_ARMORY_ALL;
	m_iCategory = 0;
	m_iLastMoney = m_iLastPhase = m_iLastWave = m_iLastPerks = -1;
	m_bLastReady = false;

	SetVisible( false );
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

	int iScreenWide, iScreenTall;
	surface()->GetScreenSize( iScreenWide, iScreenTall );

	// Row height from the font actually used by the buttons, with padding.
	HFont hFont = m_pCloseButton->GetFont();
	int iFontTall = hFont ? surface()->GetFontTall( hFont ) : 16;
	int iRowTall = MAX( 24, iFontTall + iFontTall / 2 + 6 );
	int iGap = MAX( 4, iRowTall / 6 );
	int iMargin = MAX( 12, iRowTall / 2 );

	// Count visible items to size the window.
	int iItems = 0;
	for ( int i = 0; i < m_Buttons.Count(); i++ )
	{
		if ( m_Buttons[i].pButton->IsVisible() )
			iItems++;
	}

	int iWide = clamp( iScreenWide / 3, iRowTall * 14, iScreenWide - 40 );
	int iTitleTall = iRowTall + iMargin;							// frame caption
	int iHeaderTall = iRowTall + iGap;								// money line
	int iTabsTall = iRowTall + iGap * 2;							// category buttons
	int iListTall = MAX( iItems, 1 ) * ( iRowTall + iGap );
	int iFooterTall = iRowTall + iMargin * 2;
	int iTall = MIN( iScreenTall - 40, iTitleTall + iHeaderTall + iTabsTall + iListTall + iFooterTall );

	// Keep the window where the player dragged it, but on screen.
	int x, y;
	GetPos( x, y );
	if ( !IsVisible() || x <= 0 || y <= 0 || x + iWide > iScreenWide || y + iTall > iScreenTall )
	{
		x = ( iScreenWide - iWide ) / 2;
		y = ( iScreenTall - iTall ) / 2;
	}
	SetBounds( x, y, iWide, iTall );

	int iContentWide = iWide - iMargin * 2;
	int iY = iTitleTall;

	m_pMoneyLabel->SetBounds( iMargin, iY, iContentWide, iRowTall );
	iY += iHeaderTall;

	// Category buttons share the row
	int iVisibleTabs = 0;
	for ( int i = 0; i < SURVIVAL_SHOP_CATEGORY_COUNT; i++ )
	{
		if ( m_pCategoryButtons[i]->IsVisible() )
			iVisibleTabs++;
	}
	int iTabWide = ( iContentWide - iGap * ( MAX( iVisibleTabs, 1 ) - 1 ) ) / MAX( iVisibleTabs, 1 );
	int iTabX = iMargin;
	for ( int i = 0; i < SURVIVAL_SHOP_CATEGORY_COUNT; i++ )
	{
		if ( !m_pCategoryButtons[i]->IsVisible() )
			continue;

		m_pCategoryButtons[i]->SetBounds( iTabX, iY, iTabWide, iRowTall );
		iTabX += iTabWide + iGap;
	}
	iY += iTabsTall;

	// Items, one per row
	for ( int i = 0; i < m_Buttons.Count(); i++ )
	{
		Button *pButton = m_Buttons[i].pButton;
		if ( !pButton->IsVisible() )
			continue;

		pButton->SetBounds( iMargin, iY, iContentWide, iRowTall );
		iY += iRowTall + iGap;
	}

	// Footer
	int iButtonWide = MAX( iRowTall * 4, iContentWide / 5 );
	int iFooterY = iTall - iMargin - iRowTall;
	m_pCloseButton->SetBounds( iWide - iMargin - iButtonWide, iFooterY, iButtonWide, iRowTall );
	m_pReadyButton->SetBounds( iWide - iMargin - iButtonWide * 2 - iGap, iFooterY, iButtonWide, iRowTall );
	m_pInfoLabel->SetBounds( iMargin, iFooterY, iContentWide - iButtonWide * 2 - iGap * 2, iRowTall );
}

void CSurvivalBuyMenu::UpdateButtons( bool bForce )
{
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

	char szText[128];
	Q_snprintf( szText, sizeof( szText ), "Money: $%d", iMoney );
	m_pMoneyLabel->SetText( szText );

	m_pInfoLabel->SetText( bDuringWave ? "Wave in progress: prices marked up" : "Buy phase" );

	m_pReadyButton->SetVisible( !bDuringWave );
	m_pReadyButton->SetText( bReady ? "Not ready" : "Ready" );

	for ( int i = 0; i < m_Buttons.Count(); i++ )
	{
		const SurvivalShopItem_t *pItem = m_Buttons[i].pItem;
		Button *pButton = m_Buttons[i].pButton;

		int iPrice = SurvivalShop_GetPrice( pItem, bDuringWave );
		bool bOwnedPerk = ( pItem->iAction == SURVIVAL_GIVE_PERK ) && pState->HasPerk( iSlot, pItem->iAmount );

		if ( iPrice < 0 )
			Q_snprintf( szText, sizeof( szText ), "%s  -  closed during waves", pItem->pszName );
		else if ( pItem->iMinWave > iUnlockWave )
			Q_snprintf( szText, sizeof( szText ), "%s  -  unlocks at wave %d", pItem->pszName, pItem->iMinWave );
		else if ( bOwnedPerk )
			Q_snprintf( szText, sizeof( szText ), "%s  -  owned", pItem->pszName );
		else
			Q_snprintf( szText, sizeof( szText ), "%s  -  $%d", pItem->pszName, iPrice );

		pButton->SetText( szText );
		pButton->SetEnabled( iPrice >= 0 && iPrice <= iMoney && pItem->iMinWave <= iUnlockWave && !bOwnedPerk );
	}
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
