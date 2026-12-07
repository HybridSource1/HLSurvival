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
#include <vgui_controls/PropertySheet.h>
#include <vgui_controls/PropertyPage.h>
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

private:
	void	Rebuild();
	void	UpdateButtons();

	struct ItemButton_t
	{
		Button						*pButton;
		const SurvivalShopItem_t	*pItem;
	};

	PropertySheet			*m_pSheet;
	Label					*m_pMoneyLabel;
	Label					*m_pInfoLabel;
	Button					*m_pReadyButton;
	CUtlVector<ItemButton_t> m_Buttons;
	CUtlVector<Panel *>		m_Pages;
	int						m_iArmoryMask;
	int						m_iLastMoney;
	int						m_iLastPhase;
	int						m_iLastWave;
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

	int iScreenWide, iScreenTall;
	surface()->GetScreenSize( iScreenWide, iScreenTall );
	int iWide = MIN( 560, iScreenWide - 40 );
	int iTall = MIN( 460, iScreenTall - 40 );
	SetBounds( ( iScreenWide - iWide ) / 2, ( iScreenTall - iTall ) / 2, iWide, iTall );

	m_pMoneyLabel = new Label( this, "MoneyLabel", "" );
	m_pMoneyLabel->SetBounds( 16, 32, iWide - 32, 24 );

	m_pInfoLabel = new Label( this, "InfoLabel", "" );
	m_pInfoLabel->SetBounds( 16, iTall - 40, iWide - 260, 24 );

	m_pSheet = new PropertySheet( this, "Tabs" );
	m_pSheet->SetBounds( 12, 60, iWide - 24, iTall - 110 );

	m_pReadyButton = new Button( this, "ReadyButton", "Ready", this, "ready" );
	m_pReadyButton->SetBounds( iWide - 236, iTall - 42, 108, 28 );

	Button *pClose = new Button( this, "CloseButton", "Close", this, "close" );
	pClose->SetBounds( iWide - 120, iTall - 42, 108, 28 );

	m_iArmoryMask = 0;
	m_iLastMoney = -1;
	m_iLastPhase = -1;
	m_iLastWave = -1;

	SetVisible( false );
}

void CSurvivalBuyMenu::Open( int iArmoryMask )
{
	if ( iArmoryMask != m_iArmoryMask || m_Pages.Count() == 0 )
	{
		m_iArmoryMask = iArmoryMask;
		Rebuild();
	}

	m_iLastMoney = -1;
	UpdateButtons();

	SetVisible( true );
	MoveToFront();
	RequestFocus();
	SetKeyBoardInputEnabled( true );
	SetMouseInputEnabled( true );
	Activate();
}

void CSurvivalBuyMenu::Rebuild()
{
	// Tear down old pages
	for ( int i = 0; i < m_Pages.Count(); i++ )
	{
		m_pSheet->RemovePage( m_Pages[i] );
		m_Pages[i]->MarkForDeletion();
	}
	m_Pages.RemoveAll();
	m_Buttons.RemoveAll();

	int iPageWide = m_pSheet->GetWide() - 16;

	for ( int iCategory = 0; iCategory < SURVIVAL_SHOP_CATEGORY_COUNT; iCategory++ )
	{
		if ( !( m_iArmoryMask & CategoryArmoryMask( iCategory ) ) )
			continue;

		PropertyPage *pPage = new PropertyPage( m_pSheet, s_pszCategoryNames[iCategory] );
		int y = 8;

		for ( int i = 0; i < SurvivalShop_NumItems(); i++ )
		{
			const SurvivalShopItem_t *pItem = SurvivalShop_GetItem( i );
			if ( pItem->iCategory != iCategory )
				continue;

			char szCommand[64];
			Q_snprintf( szCommand, sizeof( szCommand ), "buy %s", pItem->pszId );

			Button *pButton = new Button( pPage, pItem->pszId, pItem->pszName, this, szCommand );
			pButton->SetBounds( 8, y, iPageWide - 16, 26 );
			pButton->SetContentAlignment( Label::a_west );
			y += 30;

			ItemButton_t entry = { pButton, pItem };
			m_Buttons.AddToTail( entry );
		}

		m_pSheet->AddPage( pPage, s_pszCategoryNames[iCategory] );
		m_Pages.AddToTail( pPage );
	}

	if ( m_Pages.Count() > 0 )
		m_pSheet->SetActivePage( m_Pages[0] );
}

void CSurvivalBuyMenu::UpdateButtons()
{
	CSurvivalGameState *pState = SurvivalGameState();
	C_BasePlayer *pLocal = C_BasePlayer::GetLocalPlayer();
	if ( !pState || !pLocal )
		return;

	int iSlot = pLocal->entindex();
	int iMoney = pState->GetMoney( iSlot );
	int iPhase = pState->GetPhase();
	int iWave = pState->GetWave();

	if ( iMoney == m_iLastMoney && iPhase == m_iLastPhase && iWave == m_iLastWave )
		return;

	m_iLastMoney = iMoney;
	m_iLastPhase = iPhase;
	m_iLastWave = iWave;

	bool bDuringWave = ( iPhase == SURVIVAL_PHASE_WAVE );
	int iUnlockWave = bDuringWave ? iWave : iWave + 1;

	char szText[128];
	Q_snprintf( szText, sizeof( szText ), "Money: $%d", iMoney );
	m_pMoneyLabel->SetText( szText );

	if ( bDuringWave )
		m_pInfoLabel->SetText( "Wave in progress: prices are marked up" );
	else
		m_pInfoLabel->SetText( "Buy phase" );

	m_pReadyButton->SetVisible( !bDuringWave );
	m_pReadyButton->SetText( pState->IsReady( iSlot ) ? "Not ready" : "Ready" );

	for ( int i = 0; i < m_Buttons.Count(); i++ )
	{
		const SurvivalShopItem_t *pItem = m_Buttons[i].pItem;
		Button *pButton = m_Buttons[i].pButton;

		int iPrice = SurvivalShop_GetPrice( pItem, bDuringWave );
		bool bOwnedPerk = ( pItem->iAction == SURVIVAL_GIVE_PERK ) && pState->HasPerk( iSlot, pItem->iAmount );

		if ( iPrice < 0 )
			Q_snprintf( szText, sizeof( szText ), "%s    (closed during waves)", pItem->pszName );
		else if ( pItem->iMinWave > iUnlockWave )
			Q_snprintf( szText, sizeof( szText ), "%s    (unlocks at wave %d)", pItem->pszName, pItem->iMinWave );
		else if ( bOwnedPerk )
			Q_snprintf( szText, sizeof( szText ), "%s    (owned)", pItem->pszName );
		else
			Q_snprintf( szText, sizeof( szText ), "%s    $%d", pItem->pszName, iPrice );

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

	UpdateButtons();
}

void CSurvivalBuyMenu::OnCommand( const char *pszCommand )
{
	if ( !Q_strnicmp( pszCommand, "buy ", 4 ) )
	{
		char szCmd[128];
		Q_snprintf( szCmd, sizeof( szCmd ), "%s %s\n", SURVIVAL_CMD_BUY, pszCommand + 4 );
		engine->ClientCmd_Unrestricted( szCmd );
		m_iLastMoney = -1; // refresh when the server answers
		return;
	}

	if ( !Q_stricmp( pszCommand, "ready" ) )
	{
		engine->ClientCmd_Unrestricted( SURVIVAL_CMD_READY "\n" );
		m_iLastMoney = -1;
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
