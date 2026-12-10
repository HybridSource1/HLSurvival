//========= HL Survival ======================================================//
//
// Purpose: Survival HUD.
//          - Loadout panel (right side): a row of four weapon cards (2 large,
//            2 small) and a column of four equipment cards. Shown while you
//            pick a weapon (scroll / number keys) and briefly after a switch.
//            HL2's weapon selection still does the choosing; this draws it.
//          - Status block (bottom right): weapon, magazine and reserve, health,
//            armor and stamina.
//
//=============================================================================//

#include "cbase.h"
#include "hud.h"
#include "hudelement.h"
#include "hud_macros.h"
#include "iclientmode.h"
#include "weapon_selection.h"
#include "c_basehlplayer.h"
#include "survival_ui.h"
#include "survival_inventory.h"
#include "survival_gamestate.h"
#include <vgui_controls/Panel.h>
#include <vgui/ISurface.h>
#include <vgui/ILocalize.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

using namespace vgui;

ConVar cl_survival_hud( "cl_survival_hud", "1", FCVAR_ARCHIVE, "Use the survival HUD (0 = classic HL2 HUD)." );
ConVar cl_survival_hud_loadout_time( "cl_survival_hud_loadout_time", "1.5", FCVAR_ARCHIVE, "Seconds the loadout panel stays up after switching weapons." );

static int s_iSurvivalArmor = 0;

static void MsgFunc_SurvivalBattery( bf_read &msg )
{
	s_iSurvivalArmor = msg.ReadShort();
}

static void GetWeaponName( C_BaseCombatWeapon *pWeapon, char *pszOut, int iOutSize )
{
	const char *pszPrint = pWeapon->GetPrintName();
	if ( pszPrint && pszPrint[0] == '#' )
	{
		const wchar_t *pLocalized = g_pVGuiLocalize->Find( pszPrint );
		if ( pLocalized )
		{
			g_pVGuiLocalize->ConvertUnicodeToANSI( pLocalized, pszOut, iOutSize );
			Q_strupr( pszOut );
			return;
		}
	}
	Q_strncpy( pszOut, pszPrint ? pszPrint : "", iOutSize );
	Q_strupr( pszOut );
}

static void FormatAmmo( C_BaseCombatWeapon *pWeapon, C_BasePlayer *pPlayer, char *pszOut, int iOutSize )
{
	pszOut[0] = 0;
	if ( !pWeapon->UsesPrimaryAmmo() )
		return;
	int iReserve = pPlayer->GetAmmoCount( pWeapon->GetPrimaryAmmoType() );
	if ( pWeapon->UsesClipsForAmmo1() )
		Q_snprintf( pszOut, iOutSize, "%d | %d", pWeapon->Clip1(), iReserve );
	else
		Q_snprintf( pszOut, iOutSize, "%d", iReserve );
}

//=============================================================================
// Loadout panel
//=============================================================================
class CHudSurvivalLoadout : public CHudElement, public Panel
{
	DECLARE_CLASS_SIMPLE( CHudSurvivalLoadout, Panel );

public:
	CHudSurvivalLoadout( const char *pElementName );

	virtual void	Init( void );
	virtual void	ApplySchemeSettings( IScheme *pScheme );
	virtual bool	ShouldDraw( void );
	virtual void	Paint( void );

private:
	void	CollectWeapons( C_BasePlayer *pPlayer );
	void	DrawCard( int x, int y, int w, int h, C_BaseCombatWeapon *pWeapon, bool bSelected, bool bActive, const char *pszEmpty );

	C_BaseCombatWeapon	*m_pLarge[2];
	C_BaseCombatWeapon	*m_pSmall[2];
	C_BaseCombatWeapon	*m_pEquip[SURVIVAL_EQUIPMENT_SLOTS];
	EHANDLE		m_hLastActive;
	float		m_flShowUntil;
	float		m_flAlpha;
	HFont		m_hIconFont;
};

DECLARE_HUDELEMENT( CHudSurvivalLoadout );

CHudSurvivalLoadout::CHudSurvivalLoadout( const char *pElementName ) : CHudElement( pElementName ), BaseClass( NULL, "HudSurvivalLoadout" )
{
	SetParent( g_pClientMode->GetViewport() );
	SetHiddenBits( HIDEHUD_PLAYERDEAD | HIDEHUD_WEAPONSELECTION );
	m_flShowUntil = 0.0f;
	m_flAlpha = 0.0f;
	m_hIconFont = 0;
}

void CHudSurvivalLoadout::Init( void )
{
	usermessages->HookMessage( "Battery", MsgFunc_SurvivalBattery );
}

void CHudSurvivalLoadout::ApplySchemeSettings( IScheme *pScheme )
{
	BaseClass::ApplySchemeSettings( pScheme );
	// HL2's smaller weapon icon font; the full-size one is far too big for the cards.
	m_hIconFont = pScheme->GetFont( "WeaponIconsSmall", true );
	if ( !m_hIconFont )
		m_hIconFont = pScheme->GetFont( "WeaponIcons", true );
	SetPaintBackgroundEnabled( false );
	SetMouseInputEnabled( false );
	SetKeyBoardInputEnabled( false );
	int w, h;
	surface()->GetScreenSize( w, h );
	SetBounds( 0, 0, w, h );
}

bool CHudSurvivalLoadout::ShouldDraw( void )
{
	if ( !cl_survival_hud.GetBool() || !CHudElement::ShouldDraw() )
		return false;

	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer || !pPlayer->IsAlive() )
		return false;

	// Show while choosing, and for a moment after the weapon in hand changes.
	CBaseHudWeaponSelection *pSelection = CBaseHudWeaponSelection::GetInstance();
	bool bSelecting = pSelection && pSelection->IsInSelectionMode();
	C_BaseCombatWeapon *pActive = pPlayer->GetActiveWeapon();
	if ( m_hLastActive.Get() != pActive )
	{
		if ( m_hLastActive.Get() )
			m_flShowUntil = gpGlobals->realtime + cl_survival_hud_loadout_time.GetFloat();
		m_hLastActive = pActive;
	}
	if ( bSelecting )
		m_flShowUntil = gpGlobals->realtime + 0.25f;

	float flTarget = gpGlobals->realtime < m_flShowUntil ? 1.0f : 0.0f;
	float flDt = clamp( gpGlobals->absoluteframetime, 0.0f, 0.1f );
	m_flAlpha += ( flTarget - m_flAlpha ) * ( 1.0f - expf( -( flTarget > m_flAlpha ? 18.0f : 6.0f ) * flDt ) );
	return m_flAlpha > 0.01f;
}

void CHudSurvivalLoadout::CollectWeapons( C_BasePlayer *pPlayer )
{
	m_pLarge[0] = m_pLarge[1] = m_pSmall[0] = m_pSmall[1] = NULL;
	for ( int i = 0; i < SURVIVAL_EQUIPMENT_SLOTS; i++ )
		m_pEquip[i] = NULL;

	int nLarge = 0, nSmall = 0, nEquip = 0;
	// Keep a stable order: by position within the category.
	for ( int iPos = 0; iPos < MAX_WEAPON_POSITIONS; iPos++ )
	{
		for ( int i = 0; i < pPlayer->WeaponCount(); i++ )
		{
			C_BaseCombatWeapon *pWeapon = pPlayer->GetWeapon( i );
			if ( !pWeapon || pWeapon->GetPosition() != iPos || !pWeapon->VisibleInWeaponSelection() )
				continue;
			switch ( Survival_GetWeaponCategory( pWeapon->GetClassname() ) )
			{
			case SURVIVAL_CAT_LARGE:	if ( nLarge < 2 ) m_pLarge[nLarge++] = pWeapon; break;
			case SURVIVAL_CAT_SMALL:	if ( nSmall < 2 ) m_pSmall[nSmall++] = pWeapon; break;
			default:					if ( nEquip < SURVIVAL_EQUIPMENT_SLOTS ) m_pEquip[nEquip++] = pWeapon; break;
			}
		}
	}
}

void CHudSurvivalLoadout::DrawCard( int x, int y, int w, int h, C_BaseCombatWeapon *pWeapon, bool bSelected, bool bActive, const char *pszEmpty )
{
	using namespace SurvivalUI;
	int a = (int)( 255 * m_flAlpha );

	Color bg = bSelected ? Color( 40, 42, 46, (int)( 245 * m_flAlpha ) ) : Color( 16, 17, 19, (int)( 228 * m_flAlpha ) );
	surface()->DrawSetColor( bg );
	surface()->DrawFilledRect( x, y, x + w, y + h );

	if ( bSelected )
	{
		surface()->DrawSetColor( Color( Accent.r(), Accent.g(), Accent.b(), a ) );
		int t = MAX( 2, Scale( 2 ) );
		surface()->DrawFilledRect( x, y, x + w, y + t );
		surface()->DrawFilledRect( x, y + h - t, x + w, y + h );
		surface()->DrawFilledRect( x, y, x + t, y + h );
		surface()->DrawFilledRect( x + w - t, y, x + w, y + h );
	}
	else
	{
		surface()->DrawSetColor( Color( Line.r(), Line.g(), Line.b(), (int)( 220 * m_flAlpha ) ) );
		surface()->DrawOutlinedRect( x, y, x + w, y + h );
	}

	HFont hName = SurvivalUI::GetFont( SVFONT_BODY );
	HFont hSmall = SurvivalUI::GetFont( SVFONT_SMALL );
	int iPad = Scale( 9 );
	int iNameTall = surface()->GetFontTall( hName );
	int iSmallTall = surface()->GetFontTall( hSmall );

	if ( !pWeapon )
	{
		if ( pszEmpty )
			DrawString( hSmall, x + iPad, y + iPad, Color( TextMute.r(), TextMute.g(), TextMute.b(), (int)( 170 * m_flAlpha ) ), pszEmpty );
		return;
	}

	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();

	// Name, top left (trimmed to fit)
	char szName[64];
	GetWeaponName( pWeapon, szName, sizeof( szName ) );
	while ( Q_strlen( szName ) > 3 && TextWidth( hName, szName ) > w - iPad * 2 )
		szName[Q_strlen( szName ) - 1] = 0;
	Color colName = bActive ? Color( Accent.r(), Accent.g(), Accent.b(), a ) : ( bSelected ? Color( 255, 255, 255, a ) : Color( Text.r(), Text.g(), Text.b(), (int)( 220 * m_flAlpha ) ) );
	DrawString( hName, x + iPad, y + iPad - Scale( 2 ), colName, szName );

	// Ammo, bottom right
	char szAmmo[32];
	FormatAmmo( pWeapon, pPlayer, szAmmo, sizeof( szAmmo ) );
	int iAmmoW = 0;
	if ( szAmmo[0] )
	{
		iAmmoW = TextWidth( hSmall, szAmmo );
		DrawStringRight( hSmall, x + w - iPad, y + h - iPad - iSmallTall, Color( TextDim.r(), TextDim.g(), TextDim.b(), a ), szAmmo );
	}

	// Icon in the space left over (bottom left), only if it fits.
	const CHudTexture *pIcon = pWeapon->GetSpriteInactive() ? pWeapon->GetSpriteInactive() : pWeapon->GetSpriteActive();
	if ( !pIcon )
		return;
	Color colIcon = bSelected ? Color( 255, 255, 255, (int)( 230 * m_flAlpha ) ) : Color( Text.r(), Text.g(), Text.b(), (int)( 150 * m_flAlpha ) );
	int iAreaX = x + iPad;
	int iAreaY = y + iPad + iNameTall;
	int iAreaW = w - iPad * 3 - iAmmoW;
	int iAreaH = y + h - iPad - iAreaY;
	if ( iAreaW < 8 || iAreaH < 8 )
		return;

	if ( pIcon->bRenderUsingFont )
	{
		if ( !m_hIconFont )
			return;
		wchar_t ch = (wchar_t)(unsigned char)pIcon->cCharacterInFont;
		int iw = surface()->GetCharacterWidth( m_hIconFont, ch );
		int ih = surface()->GetFontTall( m_hIconFont );
		if ( iw > iAreaW || ih > iAreaH * 1.6f )
			return;	// doesn't fit: the name is enough
		surface()->DrawSetTextFont( m_hIconFont );
		surface()->DrawSetTextColor( colIcon );
		surface()->DrawSetTextPos( iAreaX, iAreaY + ( iAreaH - ih ) / 2 );
		surface()->DrawUnicodeChar( ch );
	}
	else
	{
		int iw = pIcon->Width(), ih = pIcon->Height();
		float flScale = MIN( (float)iAreaW / MAX( 1, iw ), (float)iAreaH / MAX( 1, ih ) );
		int dw = (int)( iw * flScale ), dh = (int)( ih * flScale );
		pIcon->DrawSelf( iAreaX, iAreaY + ( iAreaH - dh ) / 2, dw, dh, colIcon );
	}
}

void CHudSurvivalLoadout::Paint( void )
{
	using namespace SurvivalUI;
	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer )
		return;

	CollectWeapons( pPlayer );

	CBaseHudWeaponSelection *pSelection = CBaseHudWeaponSelection::GetInstance();
	C_BaseCombatWeapon *pActive = pPlayer->GetActiveWeapon();
	C_BaseCombatWeapon *pSelected = ( pSelection && pSelection->IsInSelectionMode() ) ? pSelection->GetSelectedWeapon() : pActive;

	int sw, sh;
	GetSize( sw, sh );

	// Geometry (1080p units): weapon cards in a row, equipment column on the right.
	int cw = Scale( 196 ), ch = Scale( 86 );
	int ew = Scale( 150 ), eh = Scale( 60 );
	int gap = Scale( 6 );
	int iRight = sw - Scale( 48 );
	int iCenterY = (int)( sh * 0.47f );

	int ex = iRight - ew;
	int rowRight = ex - gap * 3;
	int rowY = iCenterY - ch / 2;

	C_BaseCombatWeapon *pRow[4] = { m_pLarge[0], m_pLarge[1], m_pSmall[0], m_pSmall[1] };
	static const char *s_pszEmpty[4] = { "LARGE", "LARGE", "SMALL", "SMALL" };
	for ( int i = 0; i < 4; i++ )
	{
		int x = rowRight - ( 4 - i ) * ( cw + gap ) + gap;
		if ( i >= 2 )
			x += gap * 2;	// small weapons sit a touch apart from the large ones
		DrawCard( x, rowY, cw, ch, pRow[i], pRow[i] && pRow[i] == pSelected, pRow[i] && pRow[i] == pActive, s_pszEmpty[i] );
	}

	// Equipment column: two above the row's centre line, two below.
	int iColTop = iCenterY - eh * 2 - gap - gap / 2;
	for ( int i = 0; i < SURVIVAL_EQUIPMENT_SLOTS; i++ )
	{
		int y = iColTop + i * ( eh + gap ) + ( i >= 2 ? gap : 0 );
		C_BaseCombatWeapon *pWeapon = m_pEquip[i];
		DrawCard( ex, y, ew, eh, pWeapon, pWeapon && pWeapon == pSelected, pWeapon && pWeapon == pActive, "EQUIP" );
	}

	// Key hints above each group
	HFont hSmall = SurvivalUI::GetFont( SVFONT_SMALL );
	Color colKey( TextDim.r(), TextDim.g(), TextDim.b(), (int)( 220 * m_flAlpha ) );
	int iKeyY = rowY - surface()->GetFontTall( hSmall ) - Scale( 4 );
	int xLarge = rowRight - 4 * ( cw + gap ) + gap;
	int xSmall = rowRight - 2 * ( cw + gap ) + gap + gap * 2;
	DrawString( hSmall, xLarge, iKeyY, colKey, "[1]  LARGE" );
	DrawString( hSmall, xSmall, iKeyY, colKey, "[2]  SMALL" );
	DrawString( hSmall, ex, iColTop - surface()->GetFontTall( hSmall ) - Scale( 4 ), colKey, "[3]  EQUIPMENT" );
}

//=============================================================================
// Status block (bottom right)
//=============================================================================
class CHudSurvivalStatus : public CHudElement, public Panel
{
	DECLARE_CLASS_SIMPLE( CHudSurvivalStatus, Panel );

public:
	CHudSurvivalStatus( const char *pElementName ) : CHudElement( pElementName ), BaseClass( NULL, "HudSurvivalStatus" )
	{
		SetParent( g_pClientMode->GetViewport() );
		SetHiddenBits( HIDEHUD_PLAYERDEAD | HIDEHUD_HEALTH );
		m_flHealthShown = 100.0f;
		m_flDamageFlash = 0.0f;
		m_iLastHealth = 100;
	}

	virtual void ApplySchemeSettings( IScheme *pScheme )
	{
		BaseClass::ApplySchemeSettings( pScheme );
		SetPaintBackgroundEnabled( false );
		SetMouseInputEnabled( false );
		SetKeyBoardInputEnabled( false );
		int w, h;
		surface()->GetScreenSize( w, h );
		SetBounds( 0, 0, w, h );
	}

	virtual bool ShouldDraw( void )
	{
		C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
		return cl_survival_hud.GetBool() && pPlayer && pPlayer->IsAlive() && !pPlayer->IsObserver() && CHudElement::ShouldDraw();
	}

	virtual void Paint( void )
	{
		using namespace SurvivalUI;
		C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
		if ( !pPlayer )
			return;

		int sw, sh;
		GetSize( sw, sh );
		int bw = Scale( 300 ), bh = Scale( 104 );
		int x = sw - Scale( 48 ) - bw;
		int y = sh - Scale( 40 ) - bh;
		int iPad = Scale( 14 );

		surface()->DrawSetColor( Color( 14, 15, 17, 190 ) );
		surface()->DrawFilledRect( x, y, x + bw, y + bh );
		surface()->DrawSetColor( Color( Line.r(), Line.g(), Line.b(), 160 ) );
		surface()->DrawOutlinedRect( x, y, x + bw, y + bh );

		HFont hSmall = SurvivalUI::GetFont( SVFONT_SMALL );
		HFont hTitle = SurvivalUI::GetFont( SVFONT_TITLE );
		HFont hHeading = SurvivalUI::GetFont( SVFONT_HEADING );

		// --- Money (top left) ---
		CSurvivalGameState *pState = SurvivalGameState();
		if ( pState )
		{
			char szMoney[32];
			Q_snprintf( szMoney, sizeof( szMoney ), "$%d", pState->GetMoney( pPlayer->entindex() ) );
			DrawString( hHeading, x + iPad, y + Scale( 6 ), Accent, szMoney );
		}

		// --- Weapon and ammo (top part) ---
		C_BaseCombatWeapon *pWeapon = pPlayer->GetActiveWeapon();
		if ( pWeapon )
		{
			char szName[64];
			GetWeaponName( pWeapon, szName, sizeof( szName ) );
			DrawString( hSmall, x + iPad, y + Scale( 10 ) + surface()->GetFontTall( hHeading ), TextDim, szName );

			if ( pWeapon->UsesPrimaryAmmo() )
			{
				int iReserve = pPlayer->GetAmmoCount( pWeapon->GetPrimaryAmmoType() );
				char szBig[16], szSmall[16];
				if ( pWeapon->UsesClipsForAmmo1() )
				{
					Q_snprintf( szBig, sizeof( szBig ), "%d", pWeapon->Clip1() );
					Q_snprintf( szSmall, sizeof( szSmall ), "%d", iReserve );
				}
				else
				{
					Q_snprintf( szBig, sizeof( szBig ), "%d", iReserve );
					szSmall[0] = 0;
				}

				// Low magazine turns the number orange
				bool bLow = pWeapon->UsesClipsForAmmo1() && pWeapon->GetMaxClip1() > 0 && pWeapon->Clip1() <= MAX( 1, pWeapon->GetMaxClip1() / 4 );
				int iRightX = x + bw - iPad;
				int iSmallW = szSmall[0] ? TextWidth( hHeading, szSmall ) : 0;
				int iBigY = y + Scale( 4 );
				if ( szSmall[0] )
				{
					DrawStringRight( hHeading, iRightX, iBigY + surface()->GetFontTall( hTitle ) - surface()->GetFontTall( hHeading ) - Scale( 4 ), TextDim, szSmall );
					surface()->DrawSetColor( Line );
					int sx = iRightX - iSmallW - Scale( 10 );
					surface()->DrawFilledRect( sx, iBigY + Scale( 14 ), sx + MAX( 1, Scale( 2 ) ), iBigY + surface()->GetFontTall( hTitle ) - Scale( 8 ) );
					iRightX = sx - Scale( 10 );
				}
				DrawStringRight( hTitle, iRightX, iBigY, bLow ? Accent : Text, szBig );
			}
		}

		// --- Health / armor / stamina bars (bottom part) ---
		int iHealth = MAX( 0, pPlayer->GetHealth() );
		float flDt = clamp( gpGlobals->absoluteframetime, 0.0f, 0.1f );
		if ( iHealth < m_iLastHealth )
			m_flDamageFlash = 1.0f;
		m_iLastHealth = iHealth;
		m_flDamageFlash = MAX( 0.0f, m_flDamageFlash - flDt * 2.0f );
		m_flHealthShown += ( iHealth - m_flHealthShown ) * ( 1.0f - expf( -4.0f * flDt ) );	// trailing "damage" bar

		float flMax = MAX( 100.0f, (float)iHealth );
		int barX = x + iPad;
		int barW = bw - iPad * 2;
		int barH = Scale( 8 );
		int barY = y + bh - iPad - barH - Scale( 12 );

		surface()->DrawSetColor( Color( 40, 42, 46, 220 ) );
		surface()->DrawFilledRect( barX, barY, barX + barW, barY + barH );
		// trailing damage
		surface()->DrawSetColor( Color( 200, 60, 50, 200 ) );
		surface()->DrawFilledRect( barX, barY, barX + (int)( barW * clamp( m_flHealthShown / flMax, 0.0f, 1.0f ) ), barY + barH );
		// current health
		bool bLowHealth = iHealth <= 25;
		Color colHealth = bLowHealth ? Color( 220, 70, 55, 255 ) : Color( 232, 234, 238, 255 );
		if ( bLowHealth && ( (int)( gpGlobals->realtime * 3.0f ) & 1 ) )
			colHealth = Color( 255, 120, 100, 255 );
		surface()->DrawSetColor( colHealth );
		surface()->DrawFilledRect( barX, barY, barX + (int)( barW * clamp( iHealth / flMax, 0.0f, 1.0f ) ), barY + barH );
		if ( m_flDamageFlash > 0.0f )
		{
			surface()->DrawSetColor( Color( 255, 80, 60, (int)( 120 * m_flDamageFlash ) ) );
			surface()->DrawOutlinedRect( barX - 1, barY - 1, barX + barW + 1, barY + barH + 1 );
		}

		// Armor: segmented strip above the health bar
		if ( s_iSurvivalArmor > 0 )
		{
			int nSeg = 10;
			int segGap = MAX( 1, Scale( 3 ) );
			int segW = ( barW - segGap * ( nSeg - 1 ) ) / nSeg;
			int segY = barY - Scale( 8 );
			int nFull = (int)ceilf( clamp( s_iSurvivalArmor / 100.0f, 0.0f, 1.0f ) * nSeg );
			for ( int i = 0; i < nSeg; i++ )
			{
				surface()->DrawSetColor( i < nFull ? Color( 120, 180, 235, 230 ) : Color( 40, 42, 46, 160 ) );
				int sx = barX + i * ( segW + segGap );
				surface()->DrawFilledRect( sx, segY, sx + segW, segY + MAX( 2, Scale( 3 ) ) );
			}
		}

		// Stamina (suit power) under the health bar
		C_BaseHLPlayer *pHL = dynamic_cast<C_BaseHLPlayer *>( pPlayer );
		if ( pHL )
		{
			float flPower = clamp( pHL->m_HL2Local.m_flSuitPower / 100.0f, 0.0f, 1.0f );
			int stY = barY + barH + Scale( 5 );
			int stH = MAX( 2, Scale( 3 ) );
			surface()->DrawSetColor( Color( 40, 42, 46, 160 ) );
			surface()->DrawFilledRect( barX, stY, barX + barW, stY + stH );
			surface()->DrawSetColor( flPower < 0.2f ? Color( Accent.r(), Accent.g(), Accent.b(), 230 ) : Color( 170, 174, 180, 200 ) );
			surface()->DrawFilledRect( barX, stY, barX + (int)( barW * flPower ), stY + stH );
		}

		// Health number, small, left of the weapon name line
		char szHealth[16];
		Q_snprintf( szHealth, sizeof( szHealth ), "%d", iHealth );
		DrawStringRight( hSmall, barX + barW, barY - Scale( 10 ) - surface()->GetFontTall( hSmall ), bLowHealth ? Color( 230, 90, 70, 255 ) : TextDim, szHealth );
	}

private:
	float	m_flHealthShown;
	float	m_flDamageFlash;
	int		m_iLastHealth;
};

DECLARE_HUDELEMENT( CHudSurvivalStatus );
