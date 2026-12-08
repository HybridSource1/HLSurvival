//========= HL Survival ======================================================//
//
// Purpose: Welcome / message-of-the-day screen shown on join, restyled to
//          match the survival menus. Same behaviour as the stock CTextWindow.
//
//=============================================================================//
#ifndef SURVIVAL_TEXTWINDOW_H
#define SURVIVAL_TEXTWINDOW_H
#pragma once

#include "vguitextwindow.h"

class CSurvivalMenuButton;

class CSurvivalTextWindow : public CTextWindow
{
	DECLARE_CLASS_SIMPLE( CSurvivalTextWindow, CTextWindow );

public:
	CSurvivalTextWindow( IViewPort *pViewPort );

	virtual void	ApplySchemeSettings( vgui::IScheme *pScheme );
	virtual void	PerformLayout( void );
	virtual void	PaintBackground( void );
	virtual void	Update( void );
	virtual void	SetVisible( bool bState );

private:
	void			GetCardRect( int &x, int &y, int &w, int &h );

	CSurvivalMenuButton	*m_pContinue;
};

#endif // SURVIVAL_TEXTWINDOW_H
