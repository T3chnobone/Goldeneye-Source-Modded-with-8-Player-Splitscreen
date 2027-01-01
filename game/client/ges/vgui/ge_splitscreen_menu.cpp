///////////// Copyright 2026 GoldenEye: Source. All rights reserved. /////////////
//
//   Project     : Client (GES)
//   File        : ge_splitscreen_menu.cpp
//   Description :
//      The Split Screen menu, opened from the main menu. Two pages:
//        * Profiles: name, character, controller sensitivity and inverted look.
//          Every profile can be picked when a player joins. Also shows the controllers
//          and who is ready to join ("lobby").
//        * Match: map, game mode, teams and how the match is won (timed
//          score, first to N kills or best kill/death ratio), then Start.
//
//      The whole menu works with a controller: the right stick moves between
//      settings, left/right changes them, the right trigger selects, B
//      closes. The tabs at the top switch pages. Text is typed with the on-screen keyboard.
//
//      Open with ges_splitscreen, e.g. from resource/GameMenu.res:
//          "SplitScreen" { "label" "Split Screen" "command" "engine ges_splitscreen" }
//
////////////////////////////////////////////////////////////////////////////

#include "cbase.h"
#include "filesystem.h"
#include <vgui/IVGui.h>
#include <vgui/ISurface.h>
#include <vgui/IInput.h>
#include <vgui/ILocalize.h>
#include <vgui_controls/Frame.h>
#include <vgui_controls/Label.h>
#include <vgui_controls/Button.h>
#include <vgui_controls/TextEntry.h>
#include <vgui_controls/ComboBox.h>
#include <vgui_controls/Menu.h>
#include <vgui_controls/MenuItem.h>
#include <vgui_controls/Slider.h>
#include <vgui_controls/CheckButton.h>
#include <vgui_controls/ImagePanel.h>
#include <vgui/IImage.h>
#include "KeyValues.h"
#include "ienginevgui.h"

#include "ge_panelhelper.h"
#include "ge_character_data.h"
#include "ge_splitscreen_profiles.h"
#include "ge_splitscreen_client.h"
#include "ge_splitscreen_gamepad.h"
#include "ge_splitscreen_match.h"
#include "ge_splitscreen_padreader.h"
#include "ge_customchar.h"
#include "ge_customchar_picker.h"
#include "ge_splitscreen_version.h"
#include "ge_hl2dm_import.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

// The menu is laid out in 1080p pixels, grown by GEMenuScale() (1080p and up,
// like the font sizes in GESMenuScheme.res, see ge_panelhelper.h)
#define GESS_PX( v ) GEMenuScaled( v )

using namespace vgui;

#define GES_SS_SENS_SLIDER_SCALE 100.0f

static const char *s_WinConditionNames[] =
{
	"Timed - highest score wins",
	"First to a number of kills",
	"Timed - best kill/death ratio wins",
};

// ge_ss_aimassist (controller players in split screen matches)
static const char *s_AimAssistNames[] =
{
	"Off",
	"Classic GoldenEye (shots home in)",
	"Sticky aim (view follows target)",
	"Slowdown near target",
};

//-----------------------------------------------------------------------------
// On-screen keyboard for typing with a controller (or the mouse)
//-----------------------------------------------------------------------------
#define GESS_OSK_COLS 10
#define GESS_OSK_ROWS 5		// 4 rows of characters and a row of Shift / Space / Delete / Done

static const char *s_OSKLower[4] = { "1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm-_." };
static const char *s_OSKUpper[4] = { "!?#$%&*()+", "QWERTYUIOP", "ASDFGHJKL'", "ZXCVBNM-_." };

enum { GESS_OSK_SHIFT = 0, GESS_OSK_SPACE, GESS_OSK_DELETE, GESS_OSK_DONE, GESS_OSK_SPECIAL_COUNT };
static const char *s_OSKSpecialNames[GESS_OSK_SPECIAL_COUNT] = { "Shift", "Space", "Delete", "Done" };
// The columns each special key covers on the bottom row
static const int s_OSKSpecialCol[GESS_OSK_SPECIAL_COUNT + 1] = { 0, 2, 6, 8, 10 };

class CGESSOnScreenKeyboard : public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CGESSOnScreenKeyboard, vgui::Panel );

public:
	CGESSOnScreenKeyboard( Panel *pParent ) : BaseClass( pParent, "GESSOnScreenKeyboard" )
	{
		m_pTarget = NULL;
		m_szText[0] = m_szOriginal[0] = m_szTitle[0] = 0;
		m_iMaxLen = 31;
		m_iRow = 1;
		m_iCol = 0;
		m_bShift = true;
		m_hFont = INVALID_FONT;
		SetVisible( false );
		SetMouseInputEnabled( true );
		SetKeyBoardInputEnabled( true );
		SetPaintBackgroundEnabled( false );
	}

	virtual void ApplySchemeSettings( IScheme *pScheme )
	{
		BaseClass::ApplySchemeSettings( pScheme );
		m_hFont = pScheme->GetFont( "DefaultLarge", false );
		if ( m_hFont == INVALID_FONT )
			m_hFont = pScheme->GetFont( "Default", false );
		m_hSmallFont = pScheme->GetFont( "Default", false );
	}

	void Open( TextEntry *pTarget, const char *title, int maxLen )
	{
		m_pTarget = pTarget;
		m_iMaxLen = clamp( maxLen, 1, (int) sizeof( m_szText ) - 1 );
		pTarget->GetText( m_szText, sizeof( m_szText ) );
		m_szText[m_iMaxLen] = 0;
		Q_strncpy( m_szOriginal, m_szText, sizeof( m_szOriginal ) );
		Q_strncpy( m_szTitle, title, sizeof( m_szTitle ) );
		m_bShift = m_szText[0] == 0;
		m_iRow = 1;
		m_iCol = 0;
		m_Pads.Reset();
		SetVisible( true );
		MoveToFront();
		RequestFocus();
	}

	// vgui::Panel::IsVisible() is not const in the SDK
	bool IsOpen() const { return const_cast<CGESSOnScreenKeyboard *>( this )->IsVisible(); }

	// Controller input, called by the menu every frame while open
	void HandlePads( const CGESSMenuPadReader &pads )
	{
		if ( pads.Dir( GESS_DIR_UP ) )		Move( 0, -1 );
		if ( pads.Dir( GESS_DIR_DOWN ) )	Move( 0, 1 );
		if ( pads.Dir( GESS_DIR_LEFT ) )	Move( -1, 0 );
		if ( pads.Dir( GESS_DIR_RIGHT ) )	Move( 1, 0 );

		if ( pads.Pressed( GESS_PAD_A ) )	PressCurrent();
		// (Space and Delete are keys on the keyboard: no face button shortcuts)
		if ( pads.Pressed( GESS_PAD_LB ) || pads.Pressed( GESS_PAD_LSTICK ) )	m_bShift = !m_bShift;
		if ( pads.Pressed( GESS_PAD_RB ) )	Finish( true );
		else if ( pads.Pressed( GESS_PAD_B ) )	Finish( false );
	}

	// Physical keyboard still works while the on-screen one is open
	virtual void OnKeyTyped( wchar_t unichar )
	{
		if ( unichar >= 32 && unichar < 127 )
			TypeChar( (char) unichar );
	}

	virtual void OnKeyCodePressed( KeyCode code )
	{
		if ( code == KEY_BACKSPACE )
			Backspace();
		else if ( code == KEY_ENTER || code == KEY_PAD_ENTER )
			Finish( true );
		else if ( code == KEY_ESCAPE )
			Finish( false );
		else
			BaseClass::OnKeyCodePressed( code );
	}

	virtual void OnMousePressed( MouseCode code )
	{
		if ( code != MOUSE_LEFT )
			return;

		int mx, my;
		input()->GetCursorPos( mx, my );
		ScreenToLocal( mx, my );

		int row, col;
		if ( HitTest( mx, my, row, col ) )
		{
			m_iRow = row;
			m_iCol = col;
			PressCurrent();
		}
	}

	virtual void Paint()
	{
		const int w = GetWide(), h = GetTall();

		surface()->DrawSetColor( Color( 20, 20, 20, 245 ) );
		surface()->DrawFilledRect( 0, 0, w, h );
		surface()->DrawSetColor( Color( 185, 168, 90, 255 ) );
		surface()->DrawOutlinedRect( 0, 0, w, h );

		// Title and the text being typed
		DrawString( m_hSmallFont, GESS_PX( 12 ), GESS_PX( 8 ), Color( 230, 200, 80, 255 ), m_szTitle );

		const int fieldY = GESS_PX( 30 ), fieldH = GESS_PX( 32 ), margin = GESS_PX( 12 );
		surface()->DrawSetColor( Color( 38, 38, 38, 255 ) );
		surface()->DrawFilledRect( margin, fieldY, w - margin, fieldY + fieldH );
		surface()->DrawSetColor( Color( 90, 90, 90, 255 ) );
		surface()->DrawOutlinedRect( margin, fieldY, w - margin, fieldY + fieldH );

		char shown[80];
		const bool bBlink = ( (int)( gpGlobals->realtime * 2.0f ) & 1 ) == 0;
		Q_snprintf( shown, sizeof( shown ), "%s%s", m_szText, bBlink ? "_" : " " );
		DrawString( m_hFont, GESS_PX( 20 ), fieldY + ( fieldH - surface()->GetFontTall( m_hFont ) ) / 2, Color( 255, 255, 255, 255 ), shown );

		char count[16];
		Q_snprintf( count, sizeof( count ), "%d/%d", Q_strlen( m_szText ), m_iMaxLen );
		DrawString( m_hSmallFont, w - margin - TextWide( m_hSmallFont, count ) - GESS_PX( 6 ), fieldY + fieldH + GESS_PX( 2 ), Color( 150, 150, 150, 255 ), count );

		// Keys
		for ( int row = 0; row < GESS_OSK_ROWS; row++ )
		{
			const int keys = row < 4 ? GESS_OSK_COLS : GESS_OSK_SPECIAL_COUNT;
			for ( int k = 0; k < keys; k++ )
			{
				int x0, y0, x1, y1;
				KeyRect( row, k, x0, y0, x1, y1 );

				const bool bFocus = row == m_iRow && ( row < 4 ? k == m_iCol : k == SpecialAt( m_iCol ) );
				const bool bLit = row == 4 && k == GESS_OSK_SHIFT && m_bShift;
				surface()->DrawSetColor( bFocus ? Color( 106, 100, 64, 255 ) : ( bLit ? Color( 70, 66, 46, 255 ) : Color( 52, 52, 52, 255 ) ) );
				surface()->DrawFilledRect( x0, y0, x1, y1 );
				surface()->DrawSetColor( bFocus ? Color( 230, 200, 80, 255 ) : Color( 90, 90, 90, 255 ) );
				surface()->DrawOutlinedRect( x0, y0, x1, y1 );

				char label[16];
				if ( row < 4 )
					Q_snprintf( label, sizeof( label ), "%c", ( m_bShift ? s_OSKUpper : s_OSKLower )[row][k] );
				else
					Q_strncpy( label, s_OSKSpecialNames[k], sizeof( label ) );

				HFont font = row < 4 ? m_hFont : m_hSmallFont;
				DrawString( font, ( x0 + x1 - TextWide( font, label ) ) / 2, ( y0 + y1 - surface()->GetFontTall( font ) ) / 2, Color( 255, 255, 255, 255 ), label );
			}
		}

		char szHint[128];
		const char *hint = GESS_AnyPadPrompt( "Right stick: move   RT: type   LB: shift   RB: done   B: cancel", szHint, sizeof( szHint ) );
		DrawString( m_hSmallFont, ( w - TextWide( m_hSmallFont, hint ) ) / 2, h - GESS_PX( 22 ), Color( 190, 190, 190, 255 ), hint );
	}

private:
	CGESSMenuPadReader m_Pads;

	int TextWide( HFont font, const char *text )
	{
		wchar_t wbuf[128];
		g_pVGuiLocalize->ConvertANSIToUnicode( text, wbuf, sizeof( wbuf ) );
		int tw, th;
		surface()->GetTextSize( font, wbuf, tw, th );
		return tw;
	}

	void DrawString( HFont font, int x, int y, Color col, const char *text )
	{
		wchar_t wbuf[128];
		g_pVGuiLocalize->ConvertANSIToUnicode( text, wbuf, sizeof( wbuf ) );
		surface()->DrawSetTextFont( font );
		surface()->DrawSetTextColor( col );
		surface()->DrawSetTextPos( x, y );
		surface()->DrawPrintText( wbuf, wcslen( wbuf ) );
	}

	int SpecialAt( int col ) const
	{
		for ( int k = 0; k < GESS_OSK_SPECIAL_COUNT; k++ )
		{
			if ( col >= s_OSKSpecialCol[k] && col < s_OSKSpecialCol[k + 1] )
				return k;
		}
		return GESS_OSK_SPECIAL_COUNT - 1;
	}

	// Key rectangles: rows of 10 equal keys, the bottom row split into the special keys
	void KeyRect( int row, int key, int &x0, int &y0, int &x1, int &y1 )
	{
		const int top = GESS_PX( 82 ), margin = GESS_PX( 12 ), gap = GESS_PX( 4 );
		const int keyW = ( GetWide() - margin * 2 - gap * ( GESS_OSK_COLS - 1 ) ) / GESS_OSK_COLS;
		const int keyH = ( GetTall() - top - GESS_PX( 30 ) - gap * ( GESS_OSK_ROWS - 1 ) ) / GESS_OSK_ROWS;

		const int c0 = row < 4 ? key : s_OSKSpecialCol[key];
		const int c1 = row < 4 ? key + 1 : s_OSKSpecialCol[key + 1];
		x0 = margin + c0 * ( keyW + gap );
		x1 = margin + c1 * ( keyW + gap ) - gap;
		y0 = top + row * ( keyH + gap );
		y1 = y0 + keyH;
	}

	bool HitTest( int x, int y, int &row, int &col )
	{
		for ( int r = 0; r < GESS_OSK_ROWS; r++ )
		{
			const int keys = r < 4 ? GESS_OSK_COLS : GESS_OSK_SPECIAL_COUNT;
			for ( int k = 0; k < keys; k++ )
			{
				int x0, y0, x1, y1;
				KeyRect( r, k, x0, y0, x1, y1 );
				if ( x >= x0 && x < x1 && y >= y0 && y < y1 )
				{
					row = r;
					col = r < 4 ? k : s_OSKSpecialCol[k];
					return true;
				}
			}
		}
		return false;
	}

	void Move( int dx, int dy )
	{
		if ( dy )
		{
			m_iRow = ( m_iRow + dy + GESS_OSK_ROWS ) % GESS_OSK_ROWS;
		}
		else if ( m_iRow < 4 )
		{
			m_iCol = ( m_iCol + dx + GESS_OSK_COLS ) % GESS_OSK_COLS;
		}
		else
		{
			// Bottom row moves key by key
			const int k = ( SpecialAt( m_iCol ) + dx + GESS_OSK_SPECIAL_COUNT ) % GESS_OSK_SPECIAL_COUNT;
			m_iCol = s_OSKSpecialCol[k];
		}
	}

	void PressCurrent()
	{
		if ( m_iRow < 4 )
		{
			TypeChar( ( m_bShift ? s_OSKUpper : s_OSKLower )[m_iRow][m_iCol] );
			return;
		}

		switch ( SpecialAt( m_iCol ) )
		{
		case GESS_OSK_SHIFT:	m_bShift = !m_bShift; break;
		case GESS_OSK_SPACE:	TypeChar( ' ' ); break;
		case GESS_OSK_DELETE:	Backspace(); break;
		default:				Finish( true ); break;
		}
	}

	void TypeChar( char c )
	{
		const int len = Q_strlen( m_szText );
		if ( len >= m_iMaxLen )
			return;
		m_szText[len] = c;
		m_szText[len + 1] = 0;

		// Capitalise the first letter only, like a name
		if ( len == 0 && m_bShift && c != ' ' )
			m_bShift = false;
	}

	void Backspace()
	{
		const int len = Q_strlen( m_szText );
		if ( len > 0 )
			m_szText[len - 1] = 0;
	}

	void Finish( bool bAccept )
	{
		if ( m_pTarget )
			m_pTarget->SetText( bAccept ? m_szText : m_szOriginal );

		SetVisible( false );
		PostActionSignal( new KeyValues( "KeyboardDone", "accepted", bAccept ? 1 : 0 ) );
	}

	TextEntry	*m_pTarget;
	char		m_szText[64];
	char		m_szOriginal[64];
	char		m_szTitle[64];
	int			m_iMaxLen;
	int			m_iRow, m_iCol;
	bool		m_bShift;
	HFont		m_hFont, m_hSmallFont;
};

//-----------------------------------------------------------------------------
// Character picker: GoldenEye's character select look (the portrait grid and a
// big preview with name and bio), but it only picks the character for a profile.
// Controller: right stick to move, right trigger to choose, B to cancel. Mouse: click to
// look at a character, double click (or Enter) to choose.
//-----------------------------------------------------------------------------
class CGESSCharacterPicker : public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CGESSCharacterPicker, vgui::Panel );

public:
	CGESSCharacterPicker( Panel *pParent ) : BaseClass( pParent, "GESSCharacterPicker" )
	{
		m_szStatus[0] = '\0';
		m_bStatusError = false;
		m_iSel = 0;
		m_iCols = 6;
		m_iFirstRow = 0;
		m_hFont = m_hSmallFont = INVALID_FONT;
		SetVisible( false );
		SetMouseInputEnabled( true );
		SetKeyBoardInputEnabled( true );
		SetPaintBackgroundEnabled( false );
	}

	virtual void ApplySchemeSettings( IScheme *pScheme )
	{
		BaseClass::ApplySchemeSettings( pScheme );
		m_hFont = pScheme->GetFont( "DefaultLarge", false );
		if ( m_hFont == INVALID_FONT )
			m_hFont = pScheme->GetFont( "Default", false );
		m_hSmallFont = pScheme->GetFont( "Default", false );
	}

	void Open( const char *currentIdent )
	{
		// Random first, then everyone (both teams: in team games the server picks a
		// fitting character when the profile's one belongs to the other team)
		m_Chars.RemoveAll();
		const CGECharData *pRandom = GECharacters()->GetRandomChar();
		if ( pRandom )
			m_Chars.AddToTail( pRandom );
		for ( int i = 0; i < GECharacters()->Count(); i++ )
		{
			const CGECharData *pChar = GECharacters()->Get( i );
			if ( pChar && pChar != pRandom && Q_stricmp( pChar->szIdentifier, CHAR_RANDOM_IDENT ) )
				m_Chars.AddToTail( pChar );
		}
		// Custom (any body with any head) last, opens its own window
		m_Chars.AddToTail( GECustomChar_RosterEntry() );

		m_iSel = 0;
		for ( int i = 0; i < m_Chars.Count(); i++ )
		{
			if ( currentIdent && ( !Q_stricmp( m_Chars[i]->szIdentifier, currentIdent )
				|| ( GECustomChar_IsCustom( currentIdent ) && m_Chars[i] == GECustomChar_RosterEntry() ) ) )
				m_iSel = i;
		}

		m_iFirstRow = 0;
		m_szStatus[0] = '\0';
		SetVisible( true );
		MoveToFront();
		RequestFocus();
	}

	// vgui::Panel::IsVisible() is not const in the SDK
	bool IsOpen() const { return const_cast<CGESSCharacterPicker *>( this )->IsVisible(); }

	// "Import HL2DM characters": shown until they've been imported
	bool ShowImport() const { return !GEHL2DM_CharactersImported(); }

	void ImportHL2DM()
	{
		if ( !ShowImport() )
			return;
		const char *current = m_Chars.IsValidIndex( m_iSel ) ? m_Chars[m_iSel]->szIdentifier : NULL;
		char ident[MAX_CHAR_IDENT];
		Q_strncpy( ident, current ? current : "", sizeof( ident ) );

		char msg[256];
		const bool bOK = GEHL2DM_ImportCharacters( msg, sizeof( msg ) );
		if ( bOK )
		{
			// The new characters join the list (and the menu's)
			PostActionSignal( new KeyValues( "HL2DMImported", "what", "characters" ) );
			Open( ident );
		}
		Q_strncpy( m_szStatus, msg, sizeof( m_szStatus ) );
		m_bStatusError = !bOK;
	}

	void HandlePads( const CGESSMenuPadReader &pads )
	{
		if ( pads.Dir( GESS_DIR_UP ) )		Move( 0, -1 );
		if ( pads.Dir( GESS_DIR_DOWN ) )	Move( 0, 1 );
		if ( pads.Dir( GESS_DIR_LEFT ) )	Move( -1, 0 );
		if ( pads.Dir( GESS_DIR_RIGHT ) )	Move( 1, 0 );

		if ( pads.Pressed( GESS_PAD_A ) || pads.Pressed( GESS_PAD_START ) )
			Finish( true );
		else if ( pads.Pressed( GESS_PAD_B ) )
			Finish( false );
		else if ( pads.Pressed( GESS_PAD_X ) )
			ImportHL2DM();
	}

	virtual void OnKeyCodePressed( KeyCode code )
	{
		if ( code == KEY_ENTER || code == KEY_PAD_ENTER )		Finish( true );
		else if ( code == KEY_ESCAPE )							Finish( false );
		else if ( code == KEY_UP )								Move( 0, -1 );
		else if ( code == KEY_DOWN )							Move( 0, 1 );
		else if ( code == KEY_LEFT )							Move( -1, 0 );
		else if ( code == KEY_RIGHT )							Move( 1, 0 );
		else BaseClass::OnKeyCodePressed( code );
	}

	virtual void OnMousePressed( MouseCode code )
	{
		if ( code != MOUSE_LEFT )
			return;
		const int i = HitCell();
		if ( i >= 0 )
			m_iSel = i;
		else if ( HitButton( true ) )
			Finish( true );
		else if ( HitButton( false ) )
			Finish( false );
		else if ( ShowImport() && HitImportButton() )
			ImportHL2DM();
	}

	virtual void OnMouseDoublePressed( MouseCode code )
	{
		const int i = HitCell();
		if ( code == MOUSE_LEFT && i >= 0 )
		{
			m_iSel = i;
			Finish( true );
		}
	}

	virtual void OnMouseWheeled( int delta )
	{
		Move( 0, delta > 0 ? -1 : 1 );
	}

	virtual void Paint()
	{
		const int w = GetWide(), h = GetTall();

		surface()->DrawSetColor( Color( 20, 20, 20, 255 ) );
		surface()->DrawFilledRect( 0, 0, w, h );
		surface()->DrawSetColor( Color( 185, 168, 90, 255 ) );
		surface()->DrawOutlinedRect( 0, 0, w, h );
		DrawString( m_hSmallFont, GESS_PX( 12 ), GESS_PX( 8 ), Color( 230, 200, 80, 255 ), "Choose a character" );

		// Import HL2DM characters (until they're imported), and how the last try went
		{
			int x0, y0, x1, y1;
			ImportButtonRect( x0, y0, x1, y1 );
			if ( ShowImport() )
			{
				surface()->DrawSetColor( Color( 52, 52, 52, 255 ) );
				surface()->DrawFilledRect( x0, y0, x1, y1 );
				surface()->DrawSetColor( Color( 120, 110, 70, 255 ) );
				surface()->DrawOutlinedRect( x0, y0, x1, y1 );
				char szLabel[64];
				const char *label = GESS_AnyPadPrompt( "Import HL2DM characters (X)", szLabel, sizeof( szLabel ) );
				DrawString( m_hSmallFont, ( x0 + x1 - TextWide( m_hSmallFont, label ) ) / 2, ( y0 + y1 - surface()->GetFontTall( m_hSmallFont ) ) / 2, Color( 255, 255, 255, 255 ), label );
			}
			if ( m_szStatus[0] )
				DrawString( m_hSmallFont, GESS_PX( 160 ), GESS_PX( 8 ), m_bStatusError ? Color( 255, 120, 100, 255 ) : Color( 140, 220, 140, 255 ), m_szStatus );
		}

		// Portrait grid
		int cell, gx, gy, rows;
		GridLayout( cell, gx, gy, rows );
		EnsureVisible( rows );
		for ( int r = 0; r < rows; r++ )
		{
			for ( int c = 0; c < m_iCols; c++ )
			{
				const int i = ( m_iFirstRow + r ) * m_iCols + c;
				if ( i >= m_Chars.Count() )
					break;
				const int x = gx + c * cell, y = gy + r * cell;
				const bool bSel = i == m_iSel;
				DrawPortrait( m_Chars[i], bSel, x + 2, y + 2, cell - 4, cell - 4 );
				surface()->DrawSetColor( bSel ? Color( 230, 200, 80, 255 ) : Color( 70, 70, 70, 255 ) );
				surface()->DrawOutlinedRect( x + 1, y + 1, x + cell - 1, y + cell - 1 );
				if ( bSel )
					surface()->DrawOutlinedRect( x, y, x + cell, y + cell );
			}
		}

		// More rows above / below
		const int totalRows = ( m_Chars.Count() + m_iCols - 1 ) / m_iCols;
		if ( m_iFirstRow > 0 )
			DrawString( m_hSmallFont, gx + m_iCols * cell / 2 - GESS_PX( 4 ), gy - GESS_PX( 16 ), Color( 230, 200, 80, 255 ), "^" );
		if ( m_iFirstRow + rows < totalRows )
			DrawString( m_hSmallFont, gx + m_iCols * cell / 2 - GESS_PX( 4 ), gy + rows * cell + GESS_PX( 2 ), Color( 230, 200, 80, 255 ), "v" );

		// Preview of the selected character
		if ( m_Chars.IsValidIndex( m_iSel ) )
		{
			const CGECharData *pChar = m_Chars[m_iSel];
			const int px = gx + m_iCols * cell + GESS_PX( 20 );
			const int pw = w - px - GESS_PX( 14 );
			const int pTop = GESS_PX( 34 );
			char bio[1024];
			Localized( pChar->szBio, bio, sizeof( bio ) );

			// The portrait gives up room so the whole bio fits under it
			const int bioBottom = h - GESS_PX( 60 );
			const int nameTall = surface()->GetFontTall( m_hFont ) + GESS_PX( 6 );
			const int bioTall = DrawWrapped( m_hSmallFont, px, 0, pw, 100000, Color( 0, 0, 0, 0 ), bio, false );
			const int pSize = Max( GESS_PX( 48 ), Min( Min( pw, h / 2 ), bioBottom - bioTall - nameTall - GESS_PX( 10 ) - pTop ) );
			const int pLeft = px + ( pw - pSize ) / 2;
			DrawPortrait( pChar, true, pLeft, pTop, pSize, pSize );
			surface()->DrawSetColor( Color( 185, 168, 90, 255 ) );
			surface()->DrawOutlinedRect( pLeft - 1, pTop - 1, pLeft + pSize + 1, pTop + 1 + pSize );

			char name[128];
			Localized( pChar == GECharacters()->GetRandomChar() ? "Random" : pChar->szPrintName, name, sizeof( name ) );
			int y = pTop + GESS_PX( 10 ) + pSize;
			DrawString( m_hFont, px + ( pw - TextWide( m_hFont, name ) ) / 2, y, Color( 255, 255, 255, 255 ), name );
			y += nameTall;

			DrawWrapped( m_hSmallFont, px, y, pw, bioBottom - y, Color( 200, 200, 200, 255 ), bio );
		}

		// Choose / Cancel
		for ( int b = 0; b < 2; b++ )
		{
			int x0, y0, x1, y1;
			ButtonRect( b == 0, x0, y0, x1, y1 );
			surface()->DrawSetColor( Color( 52, 52, 52, 255 ) );
			surface()->DrawFilledRect( x0, y0, x1, y1 );
			surface()->DrawSetColor( Color( 120, 110, 70, 255 ) );
			surface()->DrawOutlinedRect( x0, y0, x1, y1 );
			const char *label = b == 0 ? "Choose" : "Cancel";
			DrawString( m_hSmallFont, ( x0 + x1 - TextWide( m_hSmallFont, label ) ) / 2, ( y0 + y1 - surface()->GetFontTall( m_hSmallFont ) ) / 2, Color( 255, 255, 255, 255 ), label );
		}

		if ( !ShowImport() )
		{
			char szHint[96];
			DrawString( m_hSmallFont, GESS_PX( 12 ), h - GESS_PX( 22 ), Color( 190, 190, 190, 255 ), GESS_AnyPadPrompt( "Right stick: move   RT: choose   B: cancel", szHint, sizeof( szHint ) ) );
		}
	}

private:
	void Move( int dx, int dy )
	{
		const int count = m_Chars.Count();
		if ( count <= 0 )
			return;
		int i = m_iSel + dx + dy * m_iCols;
		if ( dx && ( i < 0 || i >= count ) )
			i = ( i + count ) % count;
		if ( dy && ( i < 0 || i >= count ) )
			return;
		m_iSel = i;
	}

	void Finish( bool bAccepted )
	{
		SetVisible( false );
		KeyValues *kv = new KeyValues( "CharacterPicked" );
		kv->SetInt( "accepted", bAccepted ? 1 : 0 );
		kv->SetString( "ident", ( bAccepted && m_Chars.IsValidIndex( m_iSel ) ) ? m_Chars[m_iSel]->szIdentifier : "" );
		PostActionSignal( kv );
	}

	// Grid on the left ~60% of the panel, square cells
	void GridLayout( int &cell, int &gx, int &gy, int &rows )
	{
		const int w = GetWide(), h = GetTall();
		gx = GESS_PX( 14 );
		gy = GESS_PX( 34 );
		const int gridW = w * 6 / 10 - gx;
		const int gridH = h - gy - GESS_PX( 60 );
		cell = Max( GESS_PX( 24 ), gridW / m_iCols );
		rows = Max( 1, gridH / cell );
	}

	void EnsureVisible( int rows )
	{
		const int row = m_iSel / m_iCols;
		if ( row < m_iFirstRow )
			m_iFirstRow = row;
		else if ( row >= m_iFirstRow + rows )
			m_iFirstRow = row - rows + 1;
	}

	int HitCell()
	{
		int mx, my;
		input()->GetCursorPos( mx, my );
		ScreenToLocal( mx, my );
		int cell, gx, gy, rows;
		GridLayout( cell, gx, gy, rows );
		if ( mx < gx || my < gy || mx >= gx + m_iCols * cell || my >= gy + rows * cell )
			return -1;
		const int i = ( m_iFirstRow + ( my - gy ) / cell ) * m_iCols + ( mx - gx ) / cell;
		return i < m_Chars.Count() ? i : -1;
	}

	void ButtonRect( bool bChoose, int &x0, int &y0, int &x1, int &y1 )
	{
		const int w = GetWide(), h = GetTall();
		x1 = bChoose ? w - GESS_PX( 14 + 110 ) : w - GESS_PX( 14 );
		x0 = x1 - GESS_PX( 100 );
		y0 = h - GESS_PX( 44 );
		y1 = h - GESS_PX( 14 );
	}

	bool HitButton( bool bChoose )
	{
		int mx, my;
		input()->GetCursorPos( mx, my );
		ScreenToLocal( mx, my );
		int x0, y0, x1, y1;
		ButtonRect( bChoose, x0, y0, x1, y1 );
		return mx >= x0 && mx < x1 && my >= y0 && my < y1;
	}

	// Left of Choose
	void ImportButtonRect( int &x0, int &y0, int &x1, int &y1 )
	{
		ButtonRect( true, x0, y0, x1, y1 );
		x1 = x0 - GESS_PX( 10 );
		x0 = x1 - GESS_PX( 200 );
	}

	bool HitImportButton()
	{
		int mx, my;
		input()->GetCursorPos( mx, my );
		ScreenToLocal( mx, my );
		int x0, y0, x1, y1;
		ImportButtonRect( x0, y0, x1, y1 );
		return mx >= x0 && mx < x1 && my >= y0 && my < y1;
	}

	// The same portraits as GoldenEye's character select
	void DrawPortrait( const CGECharData *pChar, bool bSelected, int x, int y, int w, int h )
	{
		// Custom has no portrait of its own: the random one, labelled. Imported HL2DM characters use HL2DM's own picture of their model (the random one when there's none), with their name on it.
		const bool bCustom = pChar == GECustomChar_RosterEntry();
		const bool bHL2DM = pChar->bHL2DM;
		char image[128];
		Q_snprintf( image, sizeof( image ), "charselect/%s_portrait_%s", ( bCustom || bHL2DM ) ? CHAR_RANDOM_IDENT : pChar->szIdentifier, bSelected ? "S" : "N" );
		if ( bHL2DM )
			GEHL2DM_GetPortrait( pChar, image, sizeof( image ) );
		IImage *pImage = scheme()->GetImage( image, false );
		if ( pImage )
		{
			pImage->SetPos( x, y );
			pImage->SetSize( w, h );
			pImage->Paint();
		}
		if ( bCustom || bHL2DM )
		{
			char label[64];
			if ( bHL2DM )
			{
				// Its name, shortened to fit ("Rebel Kanisha" -> "Kanisha")
				const char *name = pChar->szShortName;
				const char *space = strrchr( name, ' ' );
				Q_strncpy( label, ( space && TextWide( m_hSmallFont, name ) > w - 4 ) ? space + 1 : name, sizeof( label ) );
			}
			else
				Q_strncpy( label, "CUSTOM", sizeof( label ) );
			const int tw = TextWide( m_hSmallFont, label ), th = surface()->GetFontTall( m_hSmallFont );
			surface()->DrawSetColor( Color( 0, 0, 0, 190 ) );
			surface()->DrawFilledRect( x, y + h - th - GESS_PX( 8 ), x + w, y + h );
			DrawString( m_hSmallFont, x + ( w - tw ) / 2, y + h - th - GESS_PX( 4 ), Color( 230, 200, 80, 255 ), label );
		}
	}

	static void Localized( const char *text, char *out, int len )
	{
		const wchar_t *pw = ( text && text[0] == '#' ) ? g_pVGuiLocalize->Find( text ) : NULL;
		if ( pw )
			g_pVGuiLocalize->ConvertUnicodeToANSI( pw, out, len );
		else
			Q_strncpy( out, text ? text : "", len );
	}

	int TextWide( HFont font, const char *text )
	{
		wchar_t wbuf[512];
		g_pVGuiLocalize->ConvertANSIToUnicode( text, wbuf, sizeof( wbuf ) );
		int tw, th;
		surface()->GetTextSize( font, wbuf, tw, th );
		return tw;
	}

	void DrawString( HFont font, int x, int y, Color col, const char *text )
	{
		wchar_t wbuf[512];
		g_pVGuiLocalize->ConvertANSIToUnicode( text, wbuf, sizeof( wbuf ) );
		surface()->DrawSetTextFont( font );
		surface()->DrawSetTextColor( col );
		surface()->DrawSetTextPos( x, y );
		surface()->DrawPrintText( wbuf, wcslen( wbuf ) );
	}

	// Word wrapped text inside a box; returns the height of the lines (bDraw false:
	// only measures)
	int DrawWrapped( HFont font, int x, int y, int w, int h, Color col, const char *text, bool bDraw = true )
	{
		const int lineTall = surface()->GetFontTall( font ) + 2;
		const int y0 = y;
		char line[256] = "";
		const char *p = text;
		while ( *p && h >= lineTall )
		{
			// Next word (a newline ends the line)
			while ( *p == ' ' ) p++;
			const char *wordEnd = p;
			while ( *wordEnd && *wordEnd != ' ' && *wordEnd != '\n' ) wordEnd++;

			char test[256];
			Q_snprintf( test, sizeof( test ), "%s%s%.*s", line, line[0] ? " " : "", (int)( wordEnd - p ), p );
			if ( line[0] && TextWide( font, test ) > w )
			{
				if ( bDraw )
					DrawString( font, x, y, col, line );
				y += lineTall; h -= lineTall;
				line[0] = 0;
				continue;	// same word on the next line
			}
			Q_strncpy( line, test, sizeof( line ) );
			p = wordEnd;
			if ( *p == '\n' )
			{
				if ( bDraw )
					DrawString( font, x, y, col, line );
				y += lineTall; h -= lineTall;
				line[0] = 0;
				p++;
			}
		}
		if ( line[0] && h >= lineTall )
		{
			if ( bDraw )
				DrawString( font, x, y, col, line );
			y += lineTall;
		}
		return y - y0;
	}

	CUtlVector<const CGECharData *> m_Chars;
	int m_iSel;
	int m_iCols;
	int m_iFirstRow;
	HFont m_hFont, m_hSmallFont;
	char m_szStatus[256];
	bool m_bStatusError;
};

//-----------------------------------------------------------------------------
// The Match page's map picker: GoldenEye's own map thumbnails in a grid (the
// Create Server list's materials/vgui/maps/menu_thumb_<map>), and the selected
// map's loading screen (materials/vgui/loadingscreens/<map>_widescreen) large on
// the right. right stick to move, right trigger to choose, B to cancel; mouse and keys too.
// Once HL2DM maps are imported, two tabs at the top split GoldenEye's maps from
// Half-Life 2's (LB / RB or a click switch them).
//-----------------------------------------------------------------------------
class CGESSMapPicker : public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CGESSMapPicker, vgui::Panel );

public:
	CGESSMapPicker( Panel *pParent ) : BaseClass( pParent, "GESSMapPicker" )
	{
		m_szStatus[0] = '\0';
		m_bStatusError = false;
		m_iSel = 0;
		m_iCols = 4;
		m_iFirstRow = 0;
		m_iTab = GESS_MAPTAB_GE;
		m_hFont = m_hSmallFont = INVALID_FONT;
		SetVisible( false );
		SetMouseInputEnabled( true );
		SetKeyBoardInputEnabled( true );
		SetPaintBackgroundEnabled( false );
	}

	virtual void ApplySchemeSettings( IScheme *pScheme )
	{
		BaseClass::ApplySchemeSettings( pScheme );
		m_hFont = pScheme->GetFont( "DefaultLarge", false );
		if ( m_hFont == INVALID_FONT )
			m_hFont = pScheme->GetFont( "Default", false );
		m_hSmallFont = pScheme->GetFont( "Default", false );
	}

	void Open( const CUtlVector<CUtlString> &maps, const char *current )
	{
		m_AllMaps.RemoveAll();
		m_AllMaps.AddVectorToTail( maps );
		m_Maps.RemoveAll();
		// Opens on the tab of the map that's chosen now
		ShowTab( ( current && GEHL2DM_IsImportedMap( current ) ) ? GESS_MAPTAB_HL2 : GESS_MAPTAB_GE, current );
		SetVisible( true );
		MoveToFront();
		RequestFocus();
	}

	// vgui::Panel::IsVisible() is not const in the SDK
	bool IsOpen() const { return const_cast<CGESSMapPicker *>( this )->IsVisible(); }

	// "Import HL2DM maps": shown until they've been imported
	bool ShowImport() const { return !GEHL2DM_MapsImported(); }

	void ImportHL2DM()
	{
		if ( !ShowImport() )
			return;
		char msg[256];
		const bool bOK = GEHL2DM_ImportMaps( msg, sizeof( msg ) );
		Q_strncpy( m_szStatus, msg, sizeof( m_szStatus ) );
		m_bStatusError = !bOK;
		// The menu adds them to its map list and opens this again with them
		if ( bOK )
			PostActionSignal( new KeyValues( "HL2DMImported", "what", "maps", "current", m_Maps.IsValidIndex( m_iSel ) ? m_Maps[m_iSel].Get() : "" ) );
	}

	void HandlePads( const CGESSMenuPadReader &pads )
	{
		if ( pads.Pressed( GESS_PAD_LB ) )	ShowTab( GESS_MAPTAB_GE, NULL );
		if ( pads.Pressed( GESS_PAD_RB ) )	ShowTab( GESS_MAPTAB_HL2, NULL );
		if ( pads.Dir( GESS_DIR_UP ) )		Move( 0, -1 );
		if ( pads.Dir( GESS_DIR_DOWN ) )	Move( 0, 1 );
		if ( pads.Dir( GESS_DIR_LEFT ) )	Move( -1, 0 );
		if ( pads.Dir( GESS_DIR_RIGHT ) )	Move( 1, 0 );

		if ( pads.Pressed( GESS_PAD_A ) || pads.Pressed( GESS_PAD_START ) )
			Finish( true );
		else if ( pads.Pressed( GESS_PAD_B ) )
			Finish( false );
		else if ( pads.Pressed( GESS_PAD_X ) )
			ImportHL2DM();
	}

	virtual void OnKeyCodePressed( KeyCode code )
	{
		if ( code == KEY_ENTER || code == KEY_PAD_ENTER )		Finish( true );
		else if ( code == KEY_ESCAPE )							Finish( false );
		else if ( code == KEY_UP )								Move( 0, -1 );
		else if ( code == KEY_DOWN )							Move( 0, 1 );
		else if ( code == KEY_LEFT )							Move( -1, 0 );
		else if ( code == KEY_RIGHT )							Move( 1, 0 );
		else if ( code == KEY_TAB )								ShowTab( 1 - m_iTab, NULL );
		else BaseClass::OnKeyCodePressed( code );
	}

	virtual void OnMousePressed( MouseCode code )
	{
		if ( code != MOUSE_LEFT )
			return;
		const int i = HitCell();
		const int tab = HitTab();
		if ( i >= 0 )
			m_iSel = i;
		else if ( tab >= 0 )
			ShowTab( tab, NULL );
		else if ( HitButton( true ) )
			Finish( true );
		else if ( HitButton( false ) )
			Finish( false );
		else if ( ShowImport() && HitImportButton() )
			ImportHL2DM();
	}

	virtual void OnMouseDoublePressed( MouseCode code )
	{
		const int i = HitCell();
		if ( code == MOUSE_LEFT && i >= 0 )
		{
			m_iSel = i;
			Finish( true );
		}
	}

	virtual void OnMouseWheeled( int delta )
	{
		Move( 0, delta > 0 ? -1 : 1 );
	}

	// "ge_facility_backzone" -> "Facility Backzone", "ge_archives_classic" -> "Archives (Classic)"
	static void NiceName( const char *map, char *out, int len )
	{
		// Imported HL2DM maps: "dm_lockdown" -> "Lockdown (HL2DM)"
		const bool bHL2DM = GEHL2DM_IsImportedMap( map );
		char buf[128];
		Q_strncpy( buf, !Q_strnicmp( map, "ge_", 3 ) ? map + 3 : ( bHL2DM && !Q_strnicmp( map, "dm_", 3 ) ) ? map + 3 : map, sizeof( buf ) );
		bool bClassic = false;
		const int n = Q_strlen( buf );
		if ( n > 8 && !Q_stricmp( buf + n - 8, "_classic" ) )
		{
			buf[n - 8] = '\0';
			bClassic = true;
		}
		bool bStart = true;
		for ( char *p = buf; *p; p++ )
		{
			if ( *p == '_' )
			{
				*p = ' ';
				bStart = true;
			}
			else
			{
				if ( bStart && *p >= 'a' && *p <= 'z' )
					*p = *p - 'a' + 'A';
				bStart = false;
			}
		}
		Q_snprintf( out, len, bHL2DM ? "%s (HL2DM)" : bClassic ? "%s (Classic)" : "%s", buf );
	}

	virtual void Paint()
	{
		const int w = GetWide(), h = GetTall();

		surface()->DrawSetColor( Color( 20, 20, 20, 255 ) );
		surface()->DrawFilledRect( 0, 0, w, h );
		surface()->DrawSetColor( Color( 185, 168, 90, 255 ) );
		surface()->DrawOutlinedRect( 0, 0, w, h );
		DrawString( m_hSmallFont, GESS_PX( 12 ), GESS_PX( 8 ), Color( 230, 200, 80, 255 ), "Choose a map" );

		// Import HL2DM maps (until they're imported), and how the last try went
		{
			int x0, y0, x1, y1;
			ImportButtonRect( x0, y0, x1, y1 );
			if ( ShowImport() )
			{
				surface()->DrawSetColor( Color( 52, 52, 52, 255 ) );
				surface()->DrawFilledRect( x0, y0, x1, y1 );
				surface()->DrawSetColor( Color( 120, 110, 70, 255 ) );
				surface()->DrawOutlinedRect( x0, y0, x1, y1 );
				char szLabel[64];
				const char *label = GESS_AnyPadPrompt( "Import HL2DM maps (X)", szLabel, sizeof( szLabel ) );
				DrawString( m_hSmallFont, ( x0 + x1 - TextWide( m_hSmallFont, label ) ) / 2, ( y0 + y1 - surface()->GetFontTall( m_hSmallFont ) ) / 2, Color( 255, 255, 255, 255 ), label );
			}
			if ( m_szStatus[0] )
				DrawString( m_hSmallFont, HasTabs() ? GESS_PX( 370 ) : GESS_PX( 130 ), GESS_PX( 8 ), m_bStatusError ? Color( 255, 120, 100, 255 ) : Color( 140, 220, 140, 255 ), m_szStatus );
		}

		// GoldenEye / Half-Life 2 tabs, once HL2DM maps are imported
		if ( HasTabs() )
		{
			for ( int t = 0; t < GESS_MAPTAB_COUNT; t++ )
			{
				int x0, y0, x1, y1;
				TabRect( t, x0, y0, x1, y1 );
				const bool bOn = t == m_iTab;
				surface()->DrawSetColor( bOn ? Color( 90, 80, 40, 255 ) : Color( 40, 40, 40, 255 ) );
				surface()->DrawFilledRect( x0, y0, x1, y1 );
				surface()->DrawSetColor( bOn ? Color( 230, 200, 80, 255 ) : Color( 100, 95, 70, 255 ) );
				surface()->DrawOutlinedRect( x0, y0, x1, y1 );
				char szLabel[64];
				const char *label = GESS_AnyPadPrompt( t == GESS_MAPTAB_GE ? "GoldenEye (LB)" : "Half-Life 2 (RB)", szLabel, sizeof( szLabel ) );
				DrawString( m_hSmallFont, ( x0 + x1 - TextWide( m_hSmallFont, label ) ) / 2, ( y0 + y1 - surface()->GetFontTall( m_hSmallFont ) ) / 2,
					bOn ? Color( 255, 230, 120, 255 ) : Color( 190, 190, 190, 255 ), label );
			}
		}

		// Thumbnail grid, each with its name under it
		int cellW, cellH, gx, gy, rows;
		GridLayout( cellW, cellH, gx, gy, rows );
		EnsureVisible( rows );
		const int nameTall = surface()->GetFontTall( m_hSmallFont );
		for ( int r = 0; r < rows; r++ )
		{
			for ( int c = 0; c < m_iCols; c++ )
			{
				const int i = ( m_iFirstRow + r ) * m_iCols + c;
				if ( i >= m_Maps.Count() )
					break;
				const int x = gx + c * cellW, y = gy + r * cellH;
				const bool bSel = i == m_iSel;
				const int thumb = Max( 8, Min( cellW - GESS_PX( 6 ), cellH - nameTall - GESS_PX( 10 ) ) );
				const int tx = x + ( cellW - thumb ) / 2, ty = y + GESS_PX( 3 );
				DrawImage( ThumbImage( m_Maps[i].Get() ), tx, ty, thumb, thumb );
				surface()->DrawSetColor( bSel ? Color( 230, 200, 80, 255 ) : Color( 70, 70, 70, 255 ) );
				surface()->DrawOutlinedRect( tx - 1, ty - 1, tx + thumb + 1, ty + thumb + 1 );
				if ( bSel )
					surface()->DrawOutlinedRect( tx - 2, ty - 2, tx + thumb + 2, ty + thumb + 2 );

				// The name under the picture, shortened to fit
				char name[128];
				NiceName( m_Maps[i].Get(), name, sizeof( name ) );
				while ( Q_strlen( name ) > 4 && TextWide( m_hSmallFont, name ) > cellW - 4 )
				{
					const int len = Q_strlen( name );
					name[len - 4] = '.';
					name[len - 3] = '.';
					name[len - 2] = '\0';
				}
				DrawString( m_hSmallFont, x + ( cellW - TextWide( m_hSmallFont, name ) ) / 2, ty + thumb + GESS_PX( 3 ),
					bSel ? Color( 255, 230, 120, 255 ) : Color( 200, 200, 200, 255 ), name );
			}
		}

		// More rows above / below
		const int totalRows = ( m_Maps.Count() + m_iCols - 1 ) / m_iCols;
		if ( m_iFirstRow > 0 )
			DrawString( m_hSmallFont, gx + m_iCols * cellW / 2 - GESS_PX( 4 ), gy - GESS_PX( 14 ), Color( 230, 200, 80, 255 ), "^" );
		if ( m_iFirstRow + rows < totalRows )
			DrawString( m_hSmallFont, gx + m_iCols * cellW / 2 - GESS_PX( 4 ), gy + rows * cellH, Color( 230, 200, 80, 255 ), "v" );

		// The selected map's loading screen, large, with its name
		if ( m_Maps.IsValidIndex( m_iSel ) )
		{
			const int px = gx + m_iCols * cellW + GESS_PX( 16 );
			const int pw = w - px - GESS_PX( 14 );
			const int pTop = GESS_PX( 34 );
			const int ph = pw / 2;	// the loading screens are 2:1
			// HL2DM maps have no loading screens: the picture taken in the game the first time
			// it was played, like GoldenEye's; else HL2DM's own picture of the map, square in the middle
			char preview[160];
			if ( GEHL2DM_GetMapPicture( m_Maps[m_iSel].Get(), true, preview, sizeof( preview ) ) )
				DrawImage( preview, px, pTop, pw, ph );
			else if ( GEHL2DM_GetMapPreview( m_Maps[m_iSel].Get(), preview, sizeof( preview ) ) )
			{
				surface()->DrawSetColor( Color( 0, 0, 0, 255 ) );
				surface()->DrawFilledRect( px, pTop, px + pw, pTop + ph );
				DrawImage( preview, px + ( pw - ph ) / 2, pTop, ph, ph );
			}
			else
				DrawImage( LoadingImage( m_Maps[m_iSel].Get() ), px, pTop, pw, ph );
			surface()->DrawSetColor( Color( 185, 168, 90, 255 ) );
			surface()->DrawOutlinedRect( px - 1, pTop - 1, px + pw + 1, pTop + ph + 1 );

			char name[128];
			NiceName( m_Maps[m_iSel].Get(), name, sizeof( name ) );
			int y = pTop + ph + GESS_PX( 10 );
			DrawString( m_hFont, px + ( pw - TextWide( m_hFont, name ) ) / 2, y, Color( 255, 255, 255, 255 ), name );
			y += surface()->GetFontTall( m_hFont ) + GESS_PX( 4 );
			DrawString( m_hSmallFont, px + ( pw - TextWide( m_hSmallFont, m_Maps[m_iSel].Get() ) ) / 2, y, Color( 150, 150, 150, 255 ), m_Maps[m_iSel].Get() );
			y += nameTall + GESS_PX( 6 );
			char count[32];
			Q_snprintf( count, sizeof( count ), "Map %d of %d", m_iSel + 1, m_Maps.Count() );
			DrawString( m_hSmallFont, px + ( pw - TextWide( m_hSmallFont, count ) ) / 2, y, Color( 150, 150, 150, 255 ), count );
		}

		// Choose / Cancel
		for ( int b = 0; b < 2; b++ )
		{
			int x0, y0, x1, y1;
			ButtonRect( b == 0, x0, y0, x1, y1 );
			surface()->DrawSetColor( Color( 52, 52, 52, 255 ) );
			surface()->DrawFilledRect( x0, y0, x1, y1 );
			surface()->DrawSetColor( Color( 120, 110, 70, 255 ) );
			surface()->DrawOutlinedRect( x0, y0, x1, y1 );
			const char *label = b == 0 ? "Choose" : "Cancel";
			DrawString( m_hSmallFont, ( x0 + x1 - TextWide( m_hSmallFont, label ) ) / 2, ( y0 + y1 - surface()->GetFontTall( m_hSmallFont ) ) / 2, Color( 255, 255, 255, 255 ), label );
		}

		if ( !ShowImport() )
		{
			char szHint[128];
			DrawString( m_hSmallFont, GESS_PX( 12 ), h - GESS_PX( 22 ), Color( 190, 190, 190, 255 ), GESS_AnyPadPrompt(
				HasTabs() ? "Right stick: move   LB / RB: GoldenEye / Half-Life 2   RT: choose   B: cancel" : "Right stick: move   RT: choose   B: cancel", szHint, sizeof( szHint ) ) );
		}
	}

private:
	enum { GESS_MAPTAB_GE = 0, GESS_MAPTAB_HL2, GESS_MAPTAB_COUNT };

	// Tabs only once there are HL2DM maps to split off
	bool HasTabs() const
	{
		for ( int i = 0; i < m_AllMaps.Count(); i++ )
		{
			if ( GEHL2DM_IsImportedMap( m_AllMaps[i].Get() ) )
				return true;
		}
		return false;
	}

	// Fills the grid with one tab's maps, selecting select (or the first)
	void ShowTab( int tab, const char *select )
	{
		if ( !HasTabs() )
			tab = GESS_MAPTAB_GE;
		if ( tab == m_iTab && m_Maps.Count() > 0 && !select )
			return;
		m_iTab = tab;
		m_Maps.RemoveAll();
		m_iSel = 0;
		m_iFirstRow = 0;
		const bool bTabs = HasTabs();
		for ( int i = 0; i < m_AllMaps.Count(); i++ )
		{
			const bool bHL2 = GEHL2DM_IsImportedMap( m_AllMaps[i].Get() );
			if ( bTabs && bHL2 != ( tab == GESS_MAPTAB_HL2 ) )
				continue;
			if ( select && !Q_stricmp( m_AllMaps[i].Get(), select ) )
				m_iSel = m_Maps.Count();
			m_Maps.AddToTail( m_AllMaps[i] );
		}
	}

	void TabRect( int tab, int &x0, int &y0, int &x1, int &y1 )
	{
		x0 = GESS_PX( 120 ) + tab * GESS_PX( 120 );
		x1 = x0 + GESS_PX( 112 );
		y0 = GESS_PX( 5 );
		y1 = GESS_PX( 27 );
	}

	int HitTab()
	{
		if ( !HasTabs() )
			return -1;
		int mx, my;
		input()->GetCursorPos( mx, my );
		ScreenToLocal( mx, my );
		for ( int t = 0; t < GESS_MAPTAB_COUNT; t++ )
		{
			int x0, y0, x1, y1;
			TabRect( t, x0, y0, x1, y1 );
			if ( mx >= x0 && mx < x1 && my >= y0 && my < y1 )
				return t;
		}
		return -1;
	}

	void Move( int dx, int dy )
	{
		const int count = m_Maps.Count();
		if ( count <= 0 )
			return;
		int i = m_iSel + dx + dy * m_iCols;
		if ( dx && ( i < 0 || i >= count ) )
			i = ( i + count ) % count;
		if ( dy && ( i < 0 || i >= count ) )
		{
			// Down onto a short last row: its last map
			if ( dy > 0 && m_iSel / m_iCols < ( count - 1 ) / m_iCols )
				i = count - 1;
			else
				return;
		}
		m_iSel = i;
	}

	void Finish( bool bAccepted )
	{
		SetVisible( false );
		m_szStatus[0] = '\0';
		KeyValues *kv = new KeyValues( "MapPicked" );
		kv->SetInt( "accepted", bAccepted ? 1 : 0 );
		kv->SetString( "map", ( bAccepted && m_Maps.IsValidIndex( m_iSel ) ) ? m_Maps[m_iSel].Get() : "" );
		PostActionSignal( kv );
	}

	// Grid on the left ~55% of the panel
	void GridLayout( int &cellW, int &cellH, int &gx, int &gy, int &rows )
	{
		const int w = GetWide(), h = GetTall();
		gx = GESS_PX( 14 );
		gy = GESS_PX( 34 );
		const int gridW = w * 55 / 100 - gx;
		const int gridH = h - gy - GESS_PX( 60 );
		cellW = Max( GESS_PX( 40 ), gridW / m_iCols );
		cellH = cellW + surface()->GetFontTall( m_hSmallFont ) + GESS_PX( 4 );
		rows = Max( 1, gridH / cellH );
	}

	void EnsureVisible( int rows )
	{
		const int row = m_iSel / m_iCols;
		if ( row < m_iFirstRow )
			m_iFirstRow = row;
		else if ( row >= m_iFirstRow + rows )
			m_iFirstRow = row - rows + 1;
	}

	int HitCell()
	{
		int mx, my;
		input()->GetCursorPos( mx, my );
		ScreenToLocal( mx, my );
		int cellW, cellH, gx, gy, rows;
		GridLayout( cellW, cellH, gx, gy, rows );
		if ( mx < gx || my < gy || mx >= gx + m_iCols * cellW || my >= gy + rows * cellH )
			return -1;
		const int i = ( m_iFirstRow + ( my - gy ) / cellH ) * m_iCols + ( mx - gx ) / cellW;
		return i < m_Maps.Count() ? i : -1;
	}

	void ButtonRect( bool bChoose, int &x0, int &y0, int &x1, int &y1 )
	{
		const int w = GetWide(), h = GetTall();
		x1 = bChoose ? w - GESS_PX( 14 + 110 ) : w - GESS_PX( 14 );
		x0 = x1 - GESS_PX( 100 );
		y0 = h - GESS_PX( 44 );
		y1 = h - GESS_PX( 14 );
	}

	bool HitButton( bool bChoose )
	{
		int mx, my;
		input()->GetCursorPos( mx, my );
		ScreenToLocal( mx, my );
		int x0, y0, x1, y1;
		ButtonRect( bChoose, x0, y0, x1, y1 );
		return mx >= x0 && mx < x1 && my >= y0 && my < y1;
	}

	// Left of Choose
	void ImportButtonRect( int &x0, int &y0, int &x1, int &y1 )
	{
		ButtonRect( true, x0, y0, x1, y1 );
		x1 = x0 - GESS_PX( 10 );
		x0 = x1 - GESS_PX( 200 );
	}

	bool HitImportButton()
	{
		int mx, my;
		input()->GetCursorPos( mx, my );
		ScreenToLocal( mx, my );
		int x0, y0, x1, y1;
		ImportButtonRect( x0, y0, x1, y1 );
		return mx >= x0 && mx < x1 && my >= y0 && my < y1;
	}

	// The image's name under materials/vgui/, or the default when the map has none
	// (an imported Half-Life 2 map without HL2DM's own: the one taken in the game)
	static void ThumbImage( const char *map, char *out, int len )
	{
		Q_snprintf( out, len, "materials/vgui/maps/menu_thumb_%s.vmt", map );
		if ( filesystem->FileExists( out, "GAME" ) )
			Q_snprintf( out, len, "maps/menu_thumb_%s", map );
		else if ( !GEHL2DM_GetMapPicture( map, false, out, len ) )
			Q_strncpy( out, "maps/menu_thumb_default", len );
	}

	static void LoadingImage( const char *map, char *out, int len )
	{
		Q_snprintf( out, len, "materials/vgui/loadingscreens/%s_widescreen.vmt", map );
		if ( filesystem->FileExists( out, "GAME" ) )
			Q_snprintf( out, len, "loadingscreens/%s_widescreen", map );
		else
			Q_strncpy( out, "loadingscreens/_default_widescreen", len );
	}

	const char *ThumbImage( const char *map )
	{
		ThumbImage( map, m_szImage, sizeof( m_szImage ) );
		return m_szImage;
	}

	const char *LoadingImage( const char *map )
	{
		LoadingImage( map, m_szImage, sizeof( m_szImage ) );
		return m_szImage;
	}

	void DrawImage( const char *image, int x, int y, int w, int h )
	{
		IImage *pImage = scheme()->GetImage( image, false );
		if ( !pImage )
			return;
		pImage->SetPos( x, y );
		pImage->SetSize( w, h );
		pImage->Paint();
	}

	int TextWide( HFont font, const char *text )
	{
		wchar_t wbuf[512];
		g_pVGuiLocalize->ConvertANSIToUnicode( text, wbuf, sizeof( wbuf ) );
		int tw, th;
		surface()->GetTextSize( font, wbuf, tw, th );
		return tw;
	}

	void DrawString( HFont font, int x, int y, Color col, const char *text )
	{
		wchar_t wbuf[512];
		g_pVGuiLocalize->ConvertANSIToUnicode( text, wbuf, sizeof( wbuf ) );
		surface()->DrawSetTextFont( font );
		surface()->DrawSetTextColor( col );
		surface()->DrawSetTextPos( x, y );
		surface()->DrawPrintText( wbuf, wcslen( wbuf ) );
	}

	CUtlVector<CUtlString> m_AllMaps;	// Every map the menu offers
	CUtlVector<CUtlString> m_Maps;		// The ones on the tab shown (all of them when there are no tabs)
	int		m_iTab;
	char	m_szStatus[256];
	bool	m_bStatusError;
	char	m_szImage[160];
	int		m_iSel;
	int		m_iCols;
	int		m_iFirstRow;
	HFont	m_hFont, m_hSmallFont;
};

//-----------------------------------------------------------------------------
// A text field that opens the on-screen keyboard when clicked while a
// controller is connected (controller 1's trigger clicks like a mouse)
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
// Shown the first time the Split Screen menu opens (until "Don't show this again")
//-----------------------------------------------------------------------------
static ConVar ges_ss_menu_pick_is_host( "ges_ss_menu_pick_is_host", "1", FCVAR_ARCHIVE, "Split screen: 1 makes the profile picked (or created) on the Split Screen menu's Profiles page player 1's, the player driving the menus." );
// Player 1's own profile can't be deleted while it's locked in (see LockHostLobbyProfile)
static bool GESS_CanDeleteProfile( int profile )
{
	return profile >= 0 && profile < GESSProfiles()->Count()
		&& !( GESplitScreenClient()->IsHostLobbyProfileLocked() && GESplitScreenClient()->GetSlotProfile( 0 ) == profile );
}

ConVar ges_ss_hide_intro( "ges_ss_hide_intro", "0", FCVAR_ARCHIVE, "1: don't show the split screen introduction when the Split Screen menu opens." );

class CGESSIntroPanel : public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CGESSIntroPanel, vgui::Panel );

public:
	CGESSIntroPanel( Panel *pParent ) : BaseClass( pParent, "GESSIntro" )
	{
		m_hFont = m_hSmallFont = INVALID_FONT;
		m_iFocus = 1;
		m_bDontShow = false;
		SetVisible( false );
		SetMouseInputEnabled( true );
		SetKeyBoardInputEnabled( true );
		SetPaintBackgroundEnabled( false );
	}

	virtual void ApplySchemeSettings( IScheme *pScheme )
	{
		BaseClass::ApplySchemeSettings( pScheme );
		m_hFont = pScheme->GetFont( "DefaultLarge", false );
		if ( m_hFont == INVALID_FONT )
			m_hFont = pScheme->GetFont( "Default", false );
		m_hSmallFont = pScheme->GetFont( "Default", false );
	}

	void Open()
	{
		m_iFocus = 1;	// OK
		m_bDontShow = false;
		SetVisible( true );
		MoveToFront();
		RequestFocus();
	}

	bool IsOpen() const { return const_cast<CGESSIntroPanel *>( this )->IsVisible(); }

	void HandlePads( const CGESSMenuPadReader &pads )
	{
		if ( pads.Dir( GESS_DIR_UP ) || pads.Dir( GESS_DIR_DOWN ) || pads.Dir( GESS_DIR_LEFT ) || pads.Dir( GESS_DIR_RIGHT ) )
			m_iFocus = 1 - m_iFocus;

		if ( pads.Pressed( GESS_PAD_A ) )
		{
			if ( m_iFocus == 0 )
				m_bDontShow = !m_bDontShow;
			else
				Finish();
		}
		else if ( pads.Pressed( GESS_PAD_B ) || pads.Pressed( GESS_PAD_START ) )
		{
			Finish();
		}
	}

	virtual void OnKeyCodePressed( KeyCode code )
	{
		if ( code == KEY_ENTER || code == KEY_PAD_ENTER || code == KEY_ESCAPE )
			Finish();
		else if ( code == KEY_SPACE )
			m_bDontShow = !m_bDontShow;
		else if ( code == KEY_UP || code == KEY_DOWN || code == KEY_TAB )
			m_iFocus = 1 - m_iFocus;
		else
			BaseClass::OnKeyCodePressed( code );
	}

	virtual void OnMousePressed( MouseCode code )
	{
		if ( code != MOUSE_LEFT )
			return;
		int x0, y0, x1, y1;
		if ( Hit( 0, x0, y0, x1, y1 ) )
		{
			m_iFocus = 0;
			m_bDontShow = !m_bDontShow;
		}
		else if ( Hit( 1, x0, y0, x1, y1 ) )
		{
			Finish();
		}
	}

	virtual void Paint()
	{
		const int w = GetWide(), h = GetTall();

		// Dim the menu behind, then the message box
		surface()->DrawSetColor( Color( 0, 0, 0, 200 ) );
		surface()->DrawFilledRect( 0, 0, w, h );

		int bx0, by0, bx1, by1;
		BoxRect( bx0, by0, bx1, by1 );
		surface()->DrawSetColor( Color( 20, 20, 20, 255 ) );
		surface()->DrawFilledRect( bx0, by0, bx1, by1 );
		surface()->DrawSetColor( Color( 185, 168, 90, 255 ) );
		surface()->DrawOutlinedRect( bx0, by0, bx1, by1 );

		const int pad = GESS_PX( 18 );
		int y = by0 + pad;
		DrawString( m_hFont, bx0 + pad, y, Color( 230, 200, 80, 255 ), "Split screen is played with controllers" );
		y += surface()->GetFontTall( m_hFont ) + GESS_PX( 12 );

		char szHelpText[1024];
		DrawWrapped( m_hSmallFont, bx0 + pad, y, bx1 - bx0 - pad * 2, by1 - y - GESS_PX( 90 ), Color( 230, 230, 230, 255 ), GESS_AnyPadPrompt(
			"Keyboard and mouse are turned off during split screen matches (Esc and the console still work).\n"
			"\n"
			"Player 1 is the first controller to press START. The other players press START here to join.\n"
			"\n"
			"Everyone chooses their profile here with left / right on the d-pad, then presses A to accept it (a match starts only once everyone has). The tabs at the top switch between the Profiles and Match pages, where player 1 sets how many players share each display.\n"
			"\n"
			"When the match loads, each player takes their screen with the right trigger (and picks a team with the left stick). The match starts once everyone is in.", szHelpText, sizeof( szHelpText ) ) );

		// "Don't show this again" tick box and OK
		int x0, y0, x1, y1;
		Rect( 0, x0, y0, x1, y1 );
		const int box = y1 - y0;
		surface()->DrawSetColor( Color( 52, 52, 52, 255 ) );
		surface()->DrawFilledRect( x0, y0, x0 + box, y1 );
		surface()->DrawSetColor( Color( 160, 150, 100, 255 ) );
		surface()->DrawOutlinedRect( x0, y0, x0 + box, y1 );
		if ( m_bDontShow )
			DrawString( m_hSmallFont, x0 + ( box - TextWide( m_hSmallFont, "X" ) ) / 2, y0 + ( box - surface()->GetFontTall( m_hSmallFont ) ) / 2, Color( 230, 200, 80, 255 ), "X" );
		DrawString( m_hSmallFont, x0 + box + GESS_PX( 8 ), y0 + ( box - surface()->GetFontTall( m_hSmallFont ) ) / 2, Color( 255, 255, 255, 255 ), "Don't show this again" );

		Rect( 1, x0, y0, x1, y1 );
		surface()->DrawSetColor( Color( 52, 52, 52, 255 ) );
		surface()->DrawFilledRect( x0, y0, x1, y1 );
		surface()->DrawSetColor( Color( 120, 110, 70, 255 ) );
		surface()->DrawOutlinedRect( x0, y0, x1, y1 );
		DrawString( m_hSmallFont, ( x0 + x1 - TextWide( m_hSmallFont, "OK" ) ) / 2, ( y0 + y1 - surface()->GetFontTall( m_hSmallFont ) ) / 2, Color( 255, 255, 255, 255 ), "OK" );

		// Gold outline on the controller's choice
		Rect( m_iFocus, x0, y0, x1, y1 );
		surface()->DrawSetColor( Color( 230, 200, 80, 255 ) );
		for ( int t = GESS_PX( 2 ); t <= GESS_PX( 3 ); t++ )
			surface()->DrawOutlinedRect( x0 - t, y0 - t, x1 + t, y1 + t );

		char szHint[64];
		DrawString( m_hSmallFont, bx0 + pad, by1 - GESS_PX( 22 ), Color( 190, 190, 190, 255 ), GESS_AnyPadPrompt( "Right stick: move   RT: select   B: close", szHint, sizeof( szHint ) ) );
	}

private:
	void Finish()
	{
		if ( m_bDontShow )
		{
			ges_ss_hide_intro.SetValue( 1 );
			engine->ClientCmd_Unrestricted( "host_writeconfig\n" );
		}
		SetVisible( false );
		if ( GetParent() )
			GetParent()->RequestFocus();
	}

	void BoxRect( int &x0, int &y0, int &x1, int &y1 )
	{
		const int w = GetWide(), h = GetTall();
		const int bw = Min( w - GESS_PX( 40 ), GESS_PX( 560 ) ), bh = Min( h - GESS_PX( 40 ), GESS_PX( 440 ) );
		x0 = ( w - bw ) / 2; y0 = ( h - bh ) / 2;
		x1 = x0 + bw; y1 = y0 + bh;
	}

	// 0: tick box row, 1: OK button
	void Rect( int which, int &x0, int &y0, int &x1, int &y1 )
	{
		int bx0, by0, bx1, by1;
		BoxRect( bx0, by0, bx1, by1 );
		const int rowTall = Max( GESS_PX( 22 ), surface()->GetFontTall( m_hSmallFont ) + GESS_PX( 8 ) );
		y1 = by1 - GESS_PX( 34 );
		y0 = y1 - rowTall;
		if ( which == 0 )
		{
			x0 = bx0 + GESS_PX( 18 );
			x1 = x0 + rowTall + GESS_PX( 8 ) + TextWide( m_hSmallFont, "Don't show this again" );
		}
		else
		{
			x1 = bx1 - GESS_PX( 18 );
			x0 = x1 - GESS_PX( 100 );
		}
	}

	bool Hit( int which, int &x0, int &y0, int &x1, int &y1 )
	{
		int mx, my;
		input()->GetCursorPos( mx, my );
		ScreenToLocal( mx, my );
		Rect( which, x0, y0, x1, y1 );
		return mx >= x0 && mx < x1 && my >= y0 && my < y1;
	}

	int TextWide( HFont font, const char *text )
	{
		wchar_t wbuf[512];
		g_pVGuiLocalize->ConvertANSIToUnicode( text, wbuf, sizeof( wbuf ) );
		int tw, th;
		surface()->GetTextSize( font, wbuf, tw, th );
		return tw;
	}

	void DrawString( HFont font, int x, int y, Color col, const char *text )
	{
		wchar_t wbuf[512];
		g_pVGuiLocalize->ConvertANSIToUnicode( text, wbuf, sizeof( wbuf ) );
		surface()->DrawSetTextFont( font );
		surface()->DrawSetTextColor( col );
		surface()->DrawSetTextPos( x, y );
		surface()->DrawPrintText( wbuf, wcslen( wbuf ) );
	}

	void DrawWrapped( HFont font, int x, int y, int w, int h, Color col, const char *text )
	{
		const int lineTall = surface()->GetFontTall( font ) + 2;
		char line[256] = "";
		const char *p = text;
		while ( *p && h >= lineTall )
		{
			while ( *p == ' ' ) p++;
			if ( *p == '\n' )
			{
				if ( line[0] )
					DrawString( font, x, y, col, line );
				y += lineTall; h -= lineTall;
				line[0] = 0;
				p++;
				continue;
			}
			const char *wordEnd = p;
			while ( *wordEnd && *wordEnd != ' ' && *wordEnd != '\n' ) wordEnd++;

			char test[256];
			Q_snprintf( test, sizeof( test ), "%s%s%.*s", line, line[0] ? " " : "", (int)( wordEnd - p ), p );
			if ( line[0] && TextWide( font, test ) > w )
			{
				DrawString( font, x, y, col, line );
				y += lineTall; h -= lineTall;
				line[0] = 0;
				continue;
			}
			Q_strncpy( line, test, sizeof( line ) );
			p = wordEnd;
		}
		if ( line[0] && h >= lineTall )
			DrawString( font, x, y, col, line );
	}

	vgui::HFont m_hFont, m_hSmallFont;
	int m_iFocus;		// 0: tick box, 1: OK
	bool m_bDontShow;
};

//-----------------------------------------------------------------------------
// "Players per display" goes up to the number of players who have joined in the
// Split Screen menu (player 1 and everyone who pressed START), shared across
// the displays, display 1 first
//-----------------------------------------------------------------------------
static ConVar ges_ss_debug_joined( "ges_ss_debug_joined", "-1", FCVAR_DONTRECORD, "Testing: pretend this many players have joined, for the Split Screen menu's players per display (-1: the real count)." );

static int GESS_MenuPadCount()
{
	if ( ges_ss_debug_joined.GetInt() >= 0 )
		return ges_ss_debug_joined.GetInt();

	CGESplitScreenClient *pSS = GESplitScreenClient();
	int joined = 1;		// player 1
	for ( int slot = 1; slot < GES_SS_MAX_PLAYERS; slot++ )
	{
		if ( pSS->GetSlotState( slot ) != GESS_SLOT_EMPTY )
			joined++;
	}
	return joined;
}

// The largest "players per display" the joined players can fill (at least 1)
static int GESS_PerDisplayLimit()
{
	const int displays = Max( 1, GESplitScreenClient()->GetDisplayCount() );
	const int pads = clamp( GESS_MenuPadCount(), 1, GES_SS_MAX_PLAYERS );
	return clamp( ( pads + displays - 1 ) / displays, 1, GES_SS_MAX_PLAYERS );
}

//-----------------------------------------------------------------------------
// Diagram of the displays and how they are split ("players per display")
//-----------------------------------------------------------------------------
class CGESSLayoutDiagram : public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CGESSLayoutDiagram, vgui::Panel );

public:
	CGESSLayoutDiagram( Panel *pParent ) : BaseClass( pParent, "GESSLayoutDiagram" )
	{
		m_hFont = m_hSmallFont = INVALID_FONT;
		SetPaintBackgroundEnabled( false );
		SetMouseInputEnabled( false );
		SetKeyBoardInputEnabled( false );
	}

	virtual void ApplySchemeSettings( IScheme *pScheme )
	{
		BaseClass::ApplySchemeSettings( pScheme );
		m_hFont = pScheme->GetFont( "DefaultLarge", false );
		if ( m_hFont == INVALID_FONT )
			m_hFont = pScheme->GetFont( "Default", false );
		m_hSmallFont = pScheme->GetFont( "Default", false );
	}

	virtual void Paint()
	{
		CGESplitScreenClient *pSS = GESplitScreenClient();
		const int displays = pSS->GetDisplayCount();
		const int perDisplay = clamp( GESSMatch()->Settings().perdisplay, 1, GES_SS_MAX_PLAYERS );
		// Numbered boxes only for the players who joined (with 2 displays
		// and an odd count the last box is spare and shows the scores)
		const int total = MIN( MIN( GES_SS_MAX_PLAYERS, perDisplay * displays ), clamp( GESS_MenuPadCount(), 1, GES_SS_MAX_PLAYERS ) );

		const int w = GetWide(), h = GetTall();
		const int textTall = surface()->GetFontTall( m_hSmallFont );
		const int gap = GESS_PX( 12 );

		// Displays as 16:9 screens side by side, as big as fit
		int dw = ( w - gap * ( displays - 1 ) ) / displays;
		int dh = dw * 9 / 16;
		if ( dh > h - textTall - GESS_PX( 8 ) )
		{
			dh = h - textTall - GESS_PX( 8 );
			dw = dh * 16 / 9;
		}
		const int totalW = dw * displays + gap * ( displays - 1 );
		const int x0 = ( w - totalW ) / 2;

		int cols, rows;
		CGESplitScreenClient::GridForCount( perDisplay, cols, rows );
		bool bScoresShown = false;

		for ( int d = 0; d < displays; d++ )
		{
			const int dx = x0 + d * ( dw + gap );
			surface()->DrawSetColor( Color( 15, 15, 15, 255 ) );
			surface()->DrawFilledRect( dx, 0, dx + dw, dh );

			for ( int r = 0; r < rows; r++ )
			{
				for ( int c = 0; c < cols; c++ )
				{
					const int cell = r * cols + c;
					const int slot = d * perDisplay + cell;
					const int cx0 = dx + 3 + ( c * ( dw - 6 ) ) / cols, cx1 = dx + 3 + ( ( c + 1 ) * ( dw - 6 ) ) / cols;
					const int cy0 = 3 + ( r * ( dh - 6 ) ) / rows, cy1 = 3 + ( ( r + 1 ) * ( dh - 6 ) ) / rows;
					const bool bPlayer = cell < perDisplay && slot < total;

					surface()->DrawSetColor( bPlayer ? ( slot == 0 ? Color( 150, 125, 50, 255 ) : Color( 70, 85, 110, 255 ) ) : Color( 45, 45, 45, 255 ) );
					surface()->DrawFilledRect( cx0 + 1, cy0 + 1, cx1 - 1, cy1 - 1 );
					surface()->DrawSetColor( Color( 0, 0, 0, 255 ) );
					surface()->DrawOutlinedRect( cx0, cy0, cx1, cy1 );

					// The first cell nobody plays in shows the scores, the rest the logo
					const char *label = bPlayer ? VarArgs( "%d", slot + 1 ) : ( bScoresShown ? "" : "Scores" );
					if ( !bPlayer )
						bScoresShown = true;
					HFont font = bPlayer ? m_hFont : m_hSmallFont;
					if ( !bPlayer && TextWide( font, label ) > cx1 - cx0 - 4 )
						label = "-";
					DrawString( font, ( cx0 + cx1 - TextWide( font, label ) ) / 2, ( cy0 + cy1 - surface()->GetFontTall( font ) ) / 2,
						Color( 255, 255, 255, bPlayer ? 255 : 150 ), label );
				}
			}

			// Bezel
			surface()->DrawSetColor( Color( 185, 168, 90, 255 ) );
			surface()->DrawOutlinedRect( dx, 0, dx + dw, dh );
		}

		char text[128];
		if ( displays == 2 )
			Q_snprintf( text, sizeof( text ), "2 displays: up to %d players", total );
		else
			Q_snprintf( text, sizeof( text ), "1 display: up to %d players", total );
		DrawString( m_hSmallFont, ( w - TextWide( m_hSmallFont, text ) ) / 2, dh + GESS_PX( 6 ), Color( 230, 230, 230, 255 ), text );
	}

private:
	int TextWide( HFont font, const char *text )
	{
		wchar_t wbuf[128];
		g_pVGuiLocalize->ConvertANSIToUnicode( text, wbuf, sizeof( wbuf ) );
		int tw, th;
		surface()->GetTextSize( font, wbuf, tw, th );
		return tw;
	}

	void DrawString( HFont font, int x, int y, Color col, const char *text )
	{
		wchar_t wbuf[128];
		g_pVGuiLocalize->ConvertANSIToUnicode( text, wbuf, sizeof( wbuf ) );
		surface()->DrawSetTextFont( font );
		surface()->DrawSetTextColor( col );
		surface()->DrawSetTextPos( x, y );
		surface()->DrawPrintText( wbuf, wcslen( wbuf ) );
	}

	vgui::HFont m_hFont, m_hSmallFont;
};

class CGESSKeyboardTextEntry : public TextEntry
{
	DECLARE_CLASS_SIMPLE( CGESSKeyboardTextEntry, TextEntry );

public:
	CGESSKeyboardTextEntry( Panel *pParent, const char *name ) : BaseClass( pParent, name ) {}

	virtual void OnMousePressed( MouseCode code )
	{
		BaseClass::OnMousePressed( code );
		if ( code == MOUSE_LEFT && IsEnabled() && GESSGamepads()->GetConnectedCount() > 0 )
			PostActionSignal( new KeyValues( "OpenKeyboard" ) );
	}
};

//-----------------------------------------------------------------------------
// The local players, in the top right corner of the screen while the Split
// Screen menu is open (on every page): a small gamepad with the player number,
// their profile name and character, and what they can do. D-pad left / right (change
// profile, or "Leave") and START (join) are read in ge_splitscreen_client.cpp.
//-----------------------------------------------------------------------------
// The panel that holds the app-modal input lock while player 1 takes control (CGESSPadHint):
// nothing else takes mouse or keyboard input meanwhile
static vgui::VPANEL g_GESSInputLockPanel = 0;

// Player 1 has pressed START and is choosing their profile in the Players list on its
// own (no other window opens until they accept it with A)
static bool GESS_IsHostPickingProfile()
{
	CGESplitScreenClient *pSS = GESplitScreenClient();
	return pSS->IsMenuInputLocked() && !pSS->IsWaitingForHostPad() && pSS->GetSlotPad( 0 ) >= 0;
}

static bool g_bGESSPlayerListShown = false;
bool GESS_IsLobbyPickerShown()
{
	return g_bGESSPlayerListShown || GESS_IsSplitScreenMenuOpen();
}

// The Split Screen menu is being opened by itself (player 1 just settled), not by someone:
// it comes up on the Match page with nothing in front of it (no intro box)
static bool g_bGESSAutoOpen = false;

// Our overlays may come to the front unless someone else's modal dialog is up
static bool GESS_CanMoveToFront()
{
	const vgui::VPANEL modal = vgui::input()->GetAppModalSurface();
	return !modal || modal == g_GESSInputLockPanel;
}

class CGESSPlayerList : public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CGESSPlayerList, vgui::Panel );

public:
	CGESSPlayerList( vgui::VPANEL parent ) : BaseClass( NULL, "GESSPlayerList" )
	{
		SetParent( parent );
		SetScheme( vgui::scheme()->LoadSchemeFromFile( "resource/SourceScheme.res", "SourceScheme" ) );
		SetMouseInputEnabled( false );
		SetKeyBoardInputEnabled( false );
		SetPaintBackgroundEnabled( false );
		SetVisible( false );
		m_hNameFont = m_hSmallFont = m_hNumberFont = INVALID_FONT;
		m_iFontScreenTall = 0;
		m_iRows = 0;
		for ( int i = 0; i < PIC_COUNT; i++ )
			m_iTextures[i] = -1;
		vgui::ivgui()->AddTickSignal( GetVPanel(), 0 );
	}

	void SetMenu( vgui::Panel *pMenu ) { m_hMenu = pMenu; }

	// Shown exactly while the menu is (it can also be hidden by the game UI
	// closing or a match starting, without OnClose)
	virtual void OnTick()
	{
		// (and on its own, on the main menu, while player 1 picks their profile after START)
		const bool bMainMenu = enginevgui->IsGameUIVisible() && !engine->IsDrawingLoadingImage() &&
			( !engine->IsInGame() || engine->IsLevelMainMenuBackground() );
		const bool bShow = enginevgui->IsGameUIVisible() &&
			( ( m_hMenu.Get() && m_hMenu->IsVisible() ) || ( bMainMenu && GESS_IsHostPickingProfile() ) );
		g_bGESSPlayerListShown = bShow;
		if ( bShow != IsVisible() )
		{
			SetVisible( bShow );
			if ( bShow && GESS_CanMoveToFront() )
				MoveToFront();
		}
		if ( bShow )
			Update();
	}

	virtual void ApplySchemeSettings( IScheme *pScheme )
	{
		BaseClass::ApplySchemeSettings( pScheme );
		// The scheme's fonts until UpdateFonts makes screen-sized ones
		m_hNameFont = pScheme->GetFont( "DefaultBold", false );
		m_hSmallFont = pScheme->GetFont( "Default", false );
		m_hNumberFont = m_hNameFont;
		m_iFontScreenTall = 0;
	}

	// The scheme's face (Tahoma) sized from the screen height: the scheme's own
	// sizes stop growing at 1080p, and this has to read from the sofa
	void UpdateFonts()
	{
		int sw, sh;
		surface()->GetScreenSize( sw, sh );
		if ( sh == m_iFontScreenTall )
			return;
		m_iFontScreenTall = sh;
		const int flags = vgui::ISurface::FONTFLAG_ANTIALIAS;
		HFont f = surface()->CreateFont();
		if ( surface()->SetFontGlyphSet( f, "Tahoma", Max( 13, sh / 48 ), 700, 0, 0, flags ) )
			m_hNameFont = f;
		f = surface()->CreateFont();
		if ( surface()->SetFontGlyphSet( f, "Tahoma", Max( 11, sh / 64 ), 400, 0, 0, flags ) )
			m_hSmallFont = f;
		f = surface()->CreateFont();
		if ( surface()->SetFontGlyphSet( f, "Tahoma", Max( 12, sh / 46 ), 900, 0, 0, flags ) )
			m_hNumberFont = f;
	}

	// Called by the menu every frame while it is open
	void Update()
	{
		UpdateFonts();
		BuildRows();

		int sw, sh;
		surface()->GetScreenSize( sw, sh );
		const int nameTall = FontTall( m_hNameFont ), smallTall = FontTall( m_hSmallFont );
		const int pad = Max( 6, sh / 120 );
		const int rowTall = Max( nameTall + smallTall * 2 + 8, sh / 20 );
		const int iconW = IconWide( rowTall );

		// As wide as the longest line (and the hint), at least a sixth of the screen
		int textW = Max( TextWide( m_hSmallFont, HintText() ), TextWide( m_hNameFont, "Players" ) ) - iconW - pad;
		for ( int i = 0; i < m_iRows; i++ )
		{
			textW = Max( textW, TextWide( m_hNameFont, m_Rows[i].name ) );
			textW = Max( textW, TextWide( m_hSmallFont, m_Rows[i].state ) );
		}
		const int w = Max( sw / 6, pad * 3 + iconW + textW );
		const int h = pad + nameTall + pad / 2 + BoxCount() * ( rowTall + pad / 2 ) + pad / 2 + smallTall + pad;
		const int margin = Max( 8, sh / 54 );
		// Bottom right of the screen, above the version label in the corner
		SetBounds( sw - w - margin, GESS_VersionLabelTop() - h - margin, w, h );
		Repaint();
	}

	virtual void Paint()
	{
		int sw, sh;
		surface()->GetScreenSize( sw, sh );
		const int w = GetWide(), h = GetTall();
		const int nameTall = FontTall( m_hNameFont ), smallTall = FontTall( m_hSmallFont );
		const int pad = Max( 6, sh / 120 );
		const int rowTall = Max( nameTall + smallTall * 2 + 8, sh / 20 );
		const int iconW = IconWide( rowTall );

		// Dark box with the menu's gold edge
		surface()->DrawSetColor( Color( 10, 10, 10, 215 ) );
		surface()->DrawFilledRect( 0, 0, w, h );
		surface()->DrawSetColor( Color( 185, 168, 90, 255 ) );
		surface()->DrawOutlinedRect( 0, 0, w, h );

		int y = pad;
		DrawString( m_hNameFont, pad, y, Color( 230, 200, 80, 255 ), "Players" );
		y += nameTall + pad / 2;

		for ( int i = 0; i < m_iRows; i++ )
		{
			const Row_t &row = m_Rows[i];

			// Row background: player 1 gold like the screen diagram, joined players blue
			surface()->DrawSetColor( row.slot == 0 ? Color( 150, 125, 50, 90 ) : ( row.bIn ? Color( 70, 85, 110, 110 ) : Color( 45, 45, 45, 110 ) ) );
			surface()->DrawFilledRect( pad / 2, y, w - pad / 2, y + rowTall );

			// Box around the row: gold for player 1, blue for joined players,
			// grey for a controller that can still press START
			DrawBox( pad / 2, y, w - pad / 2, y + rowTall, row.slot == 0 ? Color( 230, 200, 80, 255 ) : ( row.bIn ? Color( 150, 165, 190, 255 ) : Color( 110, 110, 110, 255 ) ) );

			DrawGamepad( pad, y + 2, iconW, rowTall - 4, row.pad, row.slot, row.bIn );

			const int tx = pad * 2 + iconW;
			const int ty = y + ( rowTall - nameTall - smallTall - 2 ) / 2;
			DrawString( m_hNameFont, tx, ty, row.bLeave ? Color( 230, 50, 50, 255 ) : Color( 255, 255, 255, row.bIn ? 255 : 150 ), row.name );
			// Not accepted yet: the hint pulses gold. Accepted: green.
			Color stateCol = row.bIn ? Color( 200, 200, 200, 255 ) : Color( 230, 200, 80, 255 );
			if ( row.bIn && row.bUnaccepted )
				stateCol = Color( 255, 210, 80, 170 + (int)( 85.0f * sinf( (float) Plat_FloatTime() * 4.0f ) ) );
			else if ( row.bIn && !row.bLeave && row.slot >= 0 && row.pad >= 0 )
				stateCol = Color( 120, 225, 130, 255 );
			DrawString( m_hSmallFont, tx, ty + nameTall + 2, stateCol, row.state );
			y += rowTall + pad / 2;
		}

		// Empty boxes for the player slots nobody has filled yet
		for ( int i = m_iRows; i < BoxCount(); i++ )
		{
			surface()->DrawSetColor( Color( 45, 45, 45, 60 ) );
			surface()->DrawFilledRect( pad / 2, y, w - pad / 2, y + rowTall );
			DrawBox( pad / 2, y, w - pad / 2, y + rowTall, Color( 95, 95, 95, 255 ) );
			y += rowTall + pad / 2;
		}

		DrawString( m_hSmallFont, pad, y + pad / 2, Color( 170, 170, 170, 255 ), HintText() );
	}

private:
	struct Row_t
	{
		int  slot;
		int  pad;			// Its controller, -1 = none
		bool bIn;			// Playing / ready, rather than a controller that can join
		bool bLeave;		// On the "Leave" entry (red): not a profile
		bool bUnaccepted;	// Joined but hasn't pressed A to accept their profile yet
		char name[96];		// Profile - character
		char state[96];
	};

	static const char *HintText()
	{
		static char s_szHint[96];
		if ( GESS_IsHostPickingProfile() )
			return GESS_SlotPadPrompt( "Player 1: D-pad L / R: profile    A: accept", 0, s_szHint, sizeof( s_szHint ) );
		return GESS_AnyPadPrompt( "START: join    D-pad L / R: profile    A: accept    Leave + RT: leave", s_szHint, sizeof( s_szHint ) );
	}

	static int IconWide( int rowTall ) { return ( rowTall - 4 ) * 3 / 2; }

	int FontTall( HFont font ) { return font != INVALID_FONT ? surface()->GetFontTall( font ) : 14; }

	// One box per possible player, filled from the top as players join
	int BoxCount() const { return Max( m_iRows, (int)GES_SS_MAX_PLAYERS ); }

	// A 2 pixel outline along the inside of the rectangle
	void DrawBox( int x0, int y0, int x1, int y1, Color col )
	{
		surface()->DrawSetColor( col );
		surface()->DrawOutlinedRect( x0, y0, x1, y1 );
		surface()->DrawOutlinedRect( x0 + 1, y0 + 1, x1 - 1, y1 - 1 );
	}

	static void CharacterName( const char *ident, char *out, int outLen )
	{
		if ( GECustomChar_IsCustom( ident ) )
		{
			Q_strncpy( out, "Custom", outLen );
			return;
		}
		const CGECharData *pChar = ident && ident[0] ? GECharacters()->Get( ident ) : NULL;
		if ( !pChar || !Q_stricmp( ident, CHAR_RANDOM_IDENT ) || pChar == GECharacters()->GetRandomChar() )
		{
			Q_strncpy( out, "Random", outLen );
			return;
		}
		Q_strncpy( out, pChar->szPrintName[0] ? pChar->szPrintName : pChar->szIdentifier, outLen );
		if ( out[0] == '#' )
		{
			const wchar_t *pw = g_pVGuiLocalize->Find( out );
			if ( pw )
				g_pVGuiLocalize->ConvertUnicodeToANSI( pw, out, outLen );
		}
	}

	// Same people as the old "Local players" text: player 1, everyone joined,
	// and any other connected controller that can press START to join
	void BuildRows()
	{
		CGESplitScreenClient *pSS = GESplitScreenClient();
		m_iRows = 0;
		for ( int slot = 0; slot < GES_SS_MAX_PLAYERS; slot++ )
		{
			const int pad = pSS->GetSlotPad( slot );
			const bool bPad = pad >= 0 && GESSGamepads()->GetPad( pad ).connected;
			const bool bEmpty = slot > 0 && pSS->GetSlotState( slot ) == GESS_SLOT_EMPTY;
			if ( bEmpty && !bPad )
				continue;

			Row_t &row = m_Rows[m_iRows++];
			row.slot = slot;
			row.bIn = !bEmpty;
			row.pad = bPad ? pad : -1;
			row.bLeave = false;
			row.bUnaccepted = !bEmpty && !pSS->IsSlotProfileAccepted( slot );

			if ( bEmpty )
			{
				Q_strncpy( row.name, VarArgs( "Controller %d", pad + 1 ), sizeof( row.name ) );
				Q_strncpy( row.state, GESS_IsHostPickingProfile() ? "Wait for player 1" : "Press START to join", sizeof( row.state ) );
				continue;
			}

			// "Leave" looks like a profile in the list, in red, but isn't one
			if ( slot > 0 && pSS->IsSlotOnLeave( slot ) )
			{
				row.bLeave = true;
				Q_strncpy( row.name, "Leave", sizeof( row.name ) );
				Q_strncpy( row.state, bPad ? "RT: leave    D-pad L / R: profile" : "Leave", sizeof( row.state ) );
				continue;
			}

			const GESSProfile_t *p = GESSProfiles()->Get( pSS->GetSlotProfile( slot ) );
			char character[64];
			CharacterName( p ? p->character : CHAR_RANDOM_IDENT, character, sizeof( character ) );
			Q_snprintf( row.name, sizeof( row.name ), "%s - %s", pSS->GetSlotName( slot ), character );

			if ( slot == 0 && pSS->IsHostLobbyProfileLocked() )
				Q_strncpy( row.state, "Ready - profile accepted", sizeof( row.state ) );
			else if ( slot == 0 && bPad && !row.bUnaccepted )
				Q_strncpy( row.state, "Ready - D-pad L / R: change profile", sizeof( row.state ) );	// (Profiles page: unlocked)
			else if ( slot == 0 )
				Q_strncpy( row.state, bPad ? "D-pad L / R: profile    A: accept" : "Ready (keyboard)", sizeof( row.state ) );
			else if ( pSS->GetSlotState( slot ) == GESS_SLOT_CHOOSING )
				Q_strncpy( row.state, "Choosing a profile", sizeof( row.state ) );
			else if ( row.bUnaccepted )
				Q_strncpy( row.state, "D-pad L / R: profile    A: accept", sizeof( row.state ) );
			else
				Q_strncpy( row.state, bPad ? "Ready - profile accepted" : "Ready (no controller)", sizeof( row.state ) );
		}

		if ( GESSGamepads()->GetMaxPads() == 0 && m_iRows < GES_SS_MAX_PLAYERS )
		{
			Row_t &row = m_Rows[m_iRows++];
			row.slot = -1;
			row.pad = -1;
			row.bIn = false;
			row.bLeave = false;
			row.bUnaccepted = false;
			Q_strncpy( row.name, "No controller support", sizeof( row.name ) );
			Q_strncpy( row.state, "SDL2 or XInput not found", sizeof( row.state ) );
		}

		// Button names as each player's own controller is marked
		for ( int i = 0; i < m_iRows; i++ )
		{
			Row_t &row = m_Rows[i];
			if ( row.slot < 0 )
				continue;
			char buf[96];
			Q_strncpy( row.state, GESS_SlotPadPrompt( row.state, row.slot, buf, sizeof( buf ) ), sizeof( row.state ) );
		}
	}

	// The controller's picture (Pad Hub's Xbox 360 / Xbox One / PS4 / PS5 art) with its
	// lights showing the player: a PS4 / PS5 light bar in the player's colour (as the
	// real one is lit), an Xbox 360 ring quadrant for its XInput slot (Windows lights
	// that, so it's the pad's own slot). Fitted in the old drawn pad's box.
	enum { PIC_X360, PIC_XONE, PIC_PS4, PIC_PS5, PIC_X360_Q1, PIC_PS4_BAR = PIC_X360_Q1 + 4, PIC_PS5_BAR, PIC_COUNT };

	int Texture( int pic )
	{
		static const char *s_pszFiles[PIC_COUNT] =
		{
			"VGUI/splitscreen/pad_x360", "VGUI/splitscreen/pad_xone", "VGUI/splitscreen/pad_ps4", "VGUI/splitscreen/pad_ps5",
			"VGUI/splitscreen/pad_x360_q1", "VGUI/splitscreen/pad_x360_q2", "VGUI/splitscreen/pad_x360_q3", "VGUI/splitscreen/pad_x360_q4",
			"VGUI/splitscreen/pad_ps4_bar", "VGUI/splitscreen/pad_ps5_bar",
		};
		if ( m_iTextures[pic] < 0 )
		{
			m_iTextures[pic] = surface()->CreateNewTextureID();
			surface()->DrawSetTextureFile( m_iTextures[pic], s_pszFiles[pic], true, false );
		}
		return m_iTextures[pic];
	}

	void DrawPic( int pic, int x0, int y0, int x1, int y1, Color col )
	{
		surface()->DrawSetColor( col );
		surface()->DrawSetTexture( Texture( pic ) );
		// The picture is the top 256x192 of its 256x256 texture
		surface()->DrawTexturedSubRect( x0, y0, x1, y1, 0.0f, 0.0f, 1.0f, 0.75f );
	}

	void DrawGamepad( int x, int y, int w, int h, int pad, int slot, bool bIn )
	{
		if ( slot < 0 || pad < 0 )
			return;

		CGESSGamepads *pPads = GESSGamepads();
		const int type = pPads->GetPadType( pad ), sdlType = pPads->GetPadSDLType( pad );
		int pic = PIC_X360;
		if ( type == GESS_PADTYPE_PS5 )
			pic = PIC_PS5;
		else if ( type == GESS_PADTYPE_PS4 )
			pic = PIC_PS4;
		else if ( sdlType == 2 )
			pic = PIC_XONE;

		// 4:3 picture, as tall as the box, centred
		const int pw = Min( w, h * 4 / 3 ), ph = pw * 3 / 4;
		const int x0 = x + ( w - pw ) / 2, y0 = y + ( h - ph ) / 2;
		// Controllers that haven't joined are greyed out
		const int a = bIn ? 255 : 130;
		const Color tint = bIn ? Color( 255, 255, 255, a ) : Color( 170, 170, 170, a );
		DrawPic( pic, x0, y0, x0 + pw, y0 + ph, tint );

		// Its lights
		const int xinput = pPads->GetPadXInput( pad );
		if ( pic == PIC_X360 && xinput >= 1 && xinput <= 4 && ( sdlType == 1 || type == GESS_PADTYPE_XBOX ) )
			DrawPic( PIC_X360_Q1 + xinput - 1, x0, y0, x0 + pw, y0 + ph, Color( 255, 255, 255, a ) );
		else if ( pic == PIC_PS4 || pic == PIC_PS5 )
		{
			const bool bLit = bIn || slot == 0;
			if ( bLit )
			{
				Color c = GESS_PlayerLightColor( slot );
				c[3] = a;
				DrawPic( pic == PIC_PS4 ? PIC_PS4_BAR : PIC_PS5_BAR, x0, y0, x0 + pw, y0 + ph, c );
			}
		}
	}

	int TextWide( HFont font, const char *text )
	{
		if ( font == INVALID_FONT )
			return 0;
		wchar_t wbuf[128];
		g_pVGuiLocalize->ConvertANSIToUnicode( text, wbuf, sizeof( wbuf ) );
		int tw, th;
		surface()->GetTextSize( font, wbuf, tw, th );
		return tw;
	}

	void DrawString( HFont font, int x, int y, Color col, const char *text )
	{
		if ( font == INVALID_FONT )
			return;
		wchar_t wbuf[128];
		g_pVGuiLocalize->ConvertANSIToUnicode( text, wbuf, sizeof( wbuf ) );
		surface()->DrawSetTextFont( font );
		surface()->DrawSetTextColor( col );
		surface()->DrawSetTextPos( x, y );
		surface()->DrawPrintText( wbuf, wcslen( wbuf ) );
	}

	vgui::PHandle m_hMenu;
	int   m_iTextures[PIC_COUNT];	// -1 until first drawn
	HFont m_hNameFont, m_hSmallFont, m_hNumberFont;
	int   m_iFontScreenTall;
	Row_t m_Rows[GES_SS_MAX_PLAYERS + 1];
	int   m_iRows;
};

//-----------------------------------------------------------------------------
// The Split Screen menu
//-----------------------------------------------------------------------------
enum GESSMenuPage_t
{
	GESS_PAGE_PROFILES = 0,
	GESS_PAGE_MATCH,
	GESS_PAGE_CHEATS,		// No tab: the Match page's Cheats button opens it
	GESS_PAGE_COUNT
};

enum GESSNavType_t
{
	GESS_NAV_BUTTON,
	GESS_NAV_CHECK,
	GESS_NAV_COMBO,
	GESS_NAV_SLIDER,
	GESS_NAV_TEXT,		// Opens the keyboard
	GESS_NAV_NUMBER,	// Left/right add or remove one
};

struct GESSNavItem_t
{
	Panel *panel;
	GESSNavType_t type;
	int page;		// -1 = on every page
	int minVal, maxVal;
};

class CGESplitScreenMenu : public vgui::Frame
{
	DECLARE_CLASS_SIMPLE( CGESplitScreenMenu, vgui::Frame );

public:
	CGESplitScreenMenu( vgui::VPANEL parent );

	void OpenPage( int page );

	virtual void Activate();
	virtual void PerformLayout();
	virtual void OnThink();
	virtual void OnCommand( const char *command );
	virtual void PostChildPaint();
	virtual void OnClose();

	MESSAGE_FUNC_PTR( OnTextChanged, "TextChanged", panel );
	MESSAGE_FUNC_PTR( OnSliderMoved, "SliderMoved", panel );
	MESSAGE_FUNC_PTR( OnCheckButtonChecked, "CheckButtonChecked", panel );
	MESSAGE_FUNC_INT( OnKeyboardDone, "KeyboardDone", accepted );
	MESSAGE_FUNC( OnOpenKeyboard, "OpenKeyboard" );
	MESSAGE_FUNC_PARAMS( OnCharacterPicked, "CharacterPicked", data );
	MESSAGE_FUNC_PARAMS( OnMapPicked, "MapPicked", data );
	MESSAGE_FUNC_PARAMS( OnCustomCharPicked, "CustomCharPicked", data );
	MESSAGE_FUNC_PARAMS( OnHL2DMImported, "HL2DMImported", data );

private:
	void SetPage( int page );
	void AddNav( Panel *panel, GESSNavType_t type, int page, int minVal = 0, int maxVal = 0 );
	bool IsNavUsable( int i ) const;
	void MoveFocus( int dir );
	void ChangeFocused( int delta );
	void ActivateFocused();
	void HandlePads();
	void OpenKeyboard( TextEntry *pEntry, const char *title, int maxLen );

	// Profiles page
	void RefreshProfileList( int select );
	void LoadProfileIntoControls();
	void StoreControlsIntoProfile();
	void UpdateSensitivityLabel();
	void UpdateCharacterButton();
	const char *GetSelectedCharacter();
	void FillCharacterList();
	void FillMapList();
	void FillWeaponList();
	void SelectWeaponSet( const char *ident );
	void ImportHL2Weapons();

	// Match page
	void LoadMatchIntoControls();
	void StoreControlsIntoMatch();
	void UpdateMatchControls();
	int  GetEntryInt( TextEntry *pEntry, int fallback );

	int			m_iPage;
	bool		m_bLoading;
	bool		m_bPadOnImport;			// A controller stepped onto the weapons import: A runs it
	char		m_szWeaponsStatus[256];	// How the weapons import went

	// Common
	Button		*m_pTabs[GESS_PAGE_COUNT];
	Button		*m_pCheatsButton;		// Match page: opens the Cheats page
	Label		*m_pCheatsTitle, *m_pCheatsIntro;
	CheckButton	*m_pCheat[GESS_MAX_CHEATS];	// g_GESSCheats
	Label		*m_pCheatHelp[GESS_MAX_CHEATS];
	Button		*m_pCheatsBack;
	Label		*m_pJumpHelp;			// Cheats page: under the Jumping tick box
	Label		*m_pJumpHeightLabel;
	ComboBox	*m_pJumpHeight;			// ge_ss_jumpheight (g_GESSJumpHeights)
	Label		*m_pTurboLabel;
	ComboBox	*m_pTurbo;				// ge_velocity (g_GESSTurboModes), the online Turbo mode
	Label		*m_pTurboHelp;
	Label		*m_pPadHint;
	Button		*m_pCloseButton;
	CGESSOnScreenKeyboard *m_pKeyboard;
	CGESSCharacterPicker *m_pCharPicker;
	CGECustomCharPicker *m_pCustomPicker;		// Opened by the "Custom" character
	CGESSIntroPanel *m_pIntro;

	// Player 1 accepts their profile with A before leaving the Profiles page, and
	// everyone who joined accepts theirs before a match can start
	bool		HostMustAccept() const;
	void		PaintAcceptBanner();
public:
	// Drop-down lists: opened by A / RT on one (or a click). The stick / d-pad moves
	// through the list and A / RT chooses, B cancels (or the mouse, with a click)
	ComboBox	*GetOpenDropdown();
	// The gold box's middle (or the highlighted choice of an open list), in screen pixels
	bool		GetFocusPoint( int &x, int &y );
private:
	void		OpenDropdown( ComboBox *pCombo );
	void		StepDropdown( ComboBox *pCombo, int dir );
	void		FollowMouse();
	int			m_iLastMouseX, m_iLastMouseY;	// FollowMouse
	void		UpdateStartButton();
	int			m_iShownHostProfile;	// Player 1's profile the Profiles page last followed
	bool		m_bShownHostLocked;
	float		m_flAcceptFlashUntil;	// Tried to move on (or start) before accepting: flash the hint
	char		m_szStartText[96];

	// Profiles
	int			m_iEditing;
	ComboBox	*m_pProfileList;
	Button		*m_pNewButton;
	Button		*m_pDeleteButton;
	Label		*m_pNameLabel;
	TextEntry	*m_pName;
	Label		*m_pCharLabel;
	ComboBox	*m_pCharacter;		// Hidden: holds the choice, the picker sets it
	Button		*m_pCharButton;		// Opens the character picker
	ImagePanel	*m_pCharPortrait;
	Label		*m_pSensLabel;
	Slider		*m_pSensitivity;
	Label		*m_pSensValue;
	CheckButton	*m_pInvert;
	Label		*m_pHelp;
	Button		*m_pSaveButton;
	// The controllers' measured stick dead zones, and a button to measure again
	CGESSPlayerList *m_pPlayerList;	// Top right of the screen, on every page

	// Match
	Label		*m_pMapLabel;
	ComboBox	*m_pMap;			// Holds the map list and choice (hidden: the button below shows it)
	Button		*m_pMapButton;		// Opens the map picker
	CGESSMapPicker *m_pMapPicker;
	void UpdateMapButton();
	Label		*m_pModeLabel;
	ComboBox	*m_pMode;
	Label		*m_pWeaponsLabel;
	ComboBox	*m_pWeapons;
	CheckButton	*m_pTeams;
	CheckButton	*m_pJump;			// ge_allowjump (on the Cheats page)
	CheckButton	*m_pRadar;			// Cheats page: "No Radar" (ticked = ge_allowradar 0)
	Label		*m_pRadarHelp;
	Label		*m_pWinLabel;
	ComboBox	*m_pWin;
	Label		*m_pAimLabel;
	ComboBox	*m_pAim;			// ge_ss_aimassist
	Label		*m_pTimeLabel;
	TextEntry	*m_pTime;
	Label		*m_pKillsLabel;
	TextEntry	*m_pKills;
	Label		*m_pPerDisplayLabel;
	ComboBox	*m_pPerDisplay;		// Players per display, 1 to the number of players who joined
	Label		*m_pPadCount;		// "4 players joined"
	int			m_iPerDisplayWanted;	// Player 1's choice (comes back when more players join)
	int			m_iPerDisplayLimit;		// What the list was built for
	int			m_iShownPadCount;
	int			m_iPerDisplayShown;		// The value RebuildPerDisplay put in the list
	void		RebuildPerDisplay();
	CGESSLayoutDiagram *m_pDiagram;
	Label		*m_pSummary;
	Button		*m_pStartButton;

	// Controller navigation
	CUtlVector<GESSNavItem_t> m_Nav;
	CUtlVector<Panel*> m_PagePanels[GESS_PAGE_COUNT];
	int			m_iFocus;
	bool		m_bPadFocusShown;
	CGESSMenuPadReader m_Pads;

};

static GameUI<CGESplitScreenMenu> g_GESplitScreenMenu;

CGESplitScreenMenu::CGESplitScreenMenu( vgui::VPANEL parent ) : BaseClass( NULL, "GESplitScreenMenu" )
{
	SetParent( parent );
	SetScheme( vgui::scheme()->LoadSchemeFromFile( "resource/GESMenuScheme.res", "GESMenuScheme" ) );	// SourceScheme with bigger fonts from 1080p, see ge_panelhelper.h
	SetTitle( "Split Screen", true );
	SetSizeable( false );
	SetMoveable( true );
	SetDeleteSelfOnClose( false );
	SetKeyBoardInputEnabled( true );
	SetMouseInputEnabled( true );
	SetPostChildPaintEnabled( true );

	m_iPage = GESS_PAGE_PROFILES;
	m_bLoading = false;
	m_iEditing = -1;
	m_iShownHostProfile = -1;
	m_bShownHostLocked = false;
	m_flAcceptFlashUntil = 0;
	m_szStartText[0] = '\0';
	m_iFocus = 0;
	m_bPadFocusShown = false;
	m_iLastMouseX = m_iLastMouseY = -1;

	m_pTabs[GESS_PAGE_PROFILES] = new Button( this, "TabProfiles", "Profiles", this, "page0" );
	m_pTabs[GESS_PAGE_MATCH] = new Button( this, "TabMatch", "Match", this, "page1" );
	m_pTabs[GESS_PAGE_CHEATS] = NULL;

	// ---- Profiles page ----
	CUtlVector<Panel*> &prof = m_PagePanels[GESS_PAGE_PROFILES];

	m_pProfileList = new ComboBox( this, "ProfileList", 12, false );
	m_pNewButton = new Button( this, "NewButton", "New profile", this, "new" );
	m_pDeleteButton = new Button( this, "DeleteButton", "Delete", this, "delete" );

	m_pNameLabel = new Label( this, "NameLabel", "Name" );
	m_pName = new CGESSKeyboardTextEntry( this, "Name" );
	m_pName->SetMaximumCharCount( GES_SS_PROFILE_NAME_LEN - 1 );

	m_pCharLabel = new Label( this, "CharLabel", "Character" );
	m_pCharacter = new ComboBox( this, "Character", 12, false );
	m_pCharacter->SetVisible( false );
	m_pCharButton = new Button( this, "CharButton", "Random", this, "pickchar" );
	m_pCharPortrait = new ImagePanel( this, "CharPortrait" );
	m_pCharPortrait->SetShouldScaleImage( true );
	m_pCharPortrait->SetMouseInputEnabled( false );

	m_pSensLabel = new Label( this, "SensLabel", "Controller sensitivity" );
	m_pSensitivity = new Slider( this, "Sensitivity" );
	m_pSensitivity->SetRange( (int)( GES_SS_SENS_MIN * GES_SS_SENS_SLIDER_SCALE ), (int)( GES_SS_SENS_MAX * GES_SS_SENS_SLIDER_SCALE ) );
	m_pSensitivity->SetNumTicks( 10 );
	m_pSensValue = new Label( this, "SensValue", "1.00" );

	m_pInvert = new CheckButton( this, "Invert", "Invert look up/down" );

	m_pHelp = new Label( this, "Help", "Players press START on their controller to get ready (they appear in the top right), or to join during a game. Left / right on the d-pad change each player's profile." );
	m_pHelp->SetWrap( true );
	m_pHelp->SetContentAlignment( Label::a_northwest );
	m_pSaveButton = new Button( this, "SaveButton", "Save", this, "save" );

	// The local players: its own panel so it can sit in the screen's corner
	m_pPlayerList = new CGESSPlayerList( parent );
	m_pPlayerList->SetMenu( this );

	Panel *profPanels[] = { m_pProfileList, m_pNewButton, m_pDeleteButton, m_pNameLabel, m_pName, m_pCharLabel, m_pCharButton, m_pCharPortrait,
		m_pSensLabel, m_pSensitivity, m_pSensValue, m_pInvert, m_pHelp, m_pSaveButton };
	for ( int i = 0; i < ARRAYSIZE( profPanels ); i++ )
		prof.AddToTail( profPanels[i] );

	// ---- Match page ----
	CUtlVector<Panel*> &match = m_PagePanels[GESS_PAGE_MATCH];

	m_pMapLabel = new Label( this, "MapLabel", "Map" );
	m_pMap = new ComboBox( this, "Map", 12, false );
	m_pMap->SetVisible( false );
	m_pMapButton = new Button( this, "MapButton", "", this, "pickmap" );
	m_pModeLabel = new Label( this, "ModeLabel", "Game mode" );
	m_pMode = new ComboBox( this, "Mode", 12, false );
	m_pWeaponsLabel = new Label( this, "WeaponsLabel", "Weapons" );
	m_pWeapons = new ComboBox( this, "Weapons", 15, false );
	// Teams come from the game mode (the "(teams)" modes), no tick box
	m_pTeams = new CheckButton( this, "Teams", "Team game (MI6 vs Janus)" );
	m_pTeams->SetVisible( false );
	// No Radar is on the Cheats page (ticked = radar off)
	m_pRadar = new CheckButton( this, "Radar", "No Radar" );
	m_pRadarHelp = new Label( this, "RadarHelp", "Nobody gets the radar that shows where the other players are." );

	m_pAimLabel = new Label( this, "AimLabel", "Aim assist" );
	m_pAim = new ComboBox( this, "AimAssist", ARRAYSIZE( s_AimAssistNames ), false );
	for ( int i = 0; i < ARRAYSIZE( s_AimAssistNames ); i++ )
		m_pAim->AddItem( s_AimAssistNames[i], new KeyValues( "aim", "value", i ) );

	m_pWinLabel = new Label( this, "WinLabel", "Win condition" );
	m_pWin = new ComboBox( this, "WinCondition", ARRAYSIZE( s_WinConditionNames ), false );
	for ( int i = 0; i < ARRAYSIZE( s_WinConditionNames ); i++ )
		m_pWin->AddItem( s_WinConditionNames[i], new KeyValues( "win", "value", i ) );

	m_pTimeLabel = new Label( this, "TimeLabel", "Time limit (minutes)" );
	m_pTime = new TextEntry( this, "TimeLimit" );
	m_pTime->SetAllowNumericInputOnly( true );
	m_pTime->SetMaximumCharCount( 2 );
	m_pKillsLabel = new Label( this, "KillsLabel", "Kills to win" );
	m_pKills = new TextEntry( this, "KillLimit" );
	m_pKills->SetAllowNumericInputOnly( true );
	m_pKills->SetMaximumCharCount( 3 );

	m_pPerDisplayLabel = new Label( this, "PerDisplayLabel", "Players per display" );
	m_pPerDisplay = new ComboBox( this, "PerDisplay", GES_SS_MAX_PLAYERS, false );	// 1 to the players who joined, RebuildPerDisplay
	m_pPadCount = new Label( this, "PadCount", "" );
	m_iPerDisplayWanted = 4;
	m_iPerDisplayLimit = -1;
	m_iShownPadCount = -1;
	m_iPerDisplayShown = -1;
	m_pDiagram = new CGESSLayoutDiagram( this );

	m_pSummary = new Label( this, "Summary", "" );
	m_pSummary->SetWrap( true );
	m_pSummary->SetContentAlignment( Label::a_northwest );
	m_pStartButton = new Button( this, "StartButton", "Start match", this, "start" );
	m_pCheatsButton = new Button( this, "CheatsButton", "Cheats...", this, "cheats" );

	// The Cheats page: one tick box per cheat (g_GESSCheats), with a line about it
	m_pCheatsTitle = new Label( this, "CheatsTitle", "Cheats" );
	m_pCheatsIntro = new Label( this, "CheatsIntro", "For everyone in the match. Saved with the match settings. B: back to the Match page." );
	for ( int i = 0; i < GESS_MAX_CHEATS; i++ )
	{
		m_pCheat[i] = NULL;
		m_pCheatHelp[i] = NULL;
	}
	for ( int i = 0; i < GESS_NUM_CHEATS; i++ )
	{
		m_pCheat[i] = new CheckButton( this, VarArgs( "Cheat_%s", g_GESSCheats[i].key ), g_GESSCheats[i].label );
		m_pCheatHelp[i] = new Label( this, VarArgs( "CheatHelp_%s", g_GESSCheats[i].key ), g_GESSCheats[i].help );
	}
	// Jumping, how high, and the online game's Turbo mode
	m_pJump = new CheckButton( this, "Jump", "Jumping" );
	m_pJumpHelp = new Label( this, "JumpHelp", "Players can jump (A on a controller, space on the keyboard)." );
	m_pJumpHeightLabel = new Label( this, "JumpHeightLabel", "Jump height" );
	m_pJumpHeight = new ComboBox( this, "JumpHeight", GESS_NUM_JUMPHEIGHTS, false );
	for ( int i = 0; i < GESS_NUM_JUMPHEIGHTS; i++ )
		m_pJumpHeight->AddItem( g_GESSJumpHeights[i].name, new KeyValues( "jumpheight", "value", i ) );
	m_pTurboLabel = new Label( this, "TurboLabel", "Turbo mode" );
	m_pTurbo = new ComboBox( this, "Turbo", GESS_NUM_TURBOMODES, false );
	for ( int i = 0; i < GESS_NUM_TURBOMODES; i++ )
		m_pTurbo->AddItem( g_GESSTurboModes[i].name, new KeyValues( "turbo", "value", i ) );
	m_pTurboHelp = new Label( this, "TurboHelp", "How fast everyone runs, like the online game's Turbo mode." );
	m_pCheatsBack = new Button( this, "CheatsBack", "Back", this, "cheatsback" );

	Panel *matchPanels[] = { m_pMapLabel, m_pMapButton, m_pModeLabel, m_pMode, m_pWeaponsLabel, m_pWeapons, m_pAimLabel, m_pAim, m_pWinLabel, m_pWin,
		m_pTimeLabel, m_pTime, m_pKillsLabel, m_pKills, m_pPerDisplayLabel, m_pPerDisplay, m_pPadCount, m_pDiagram, m_pSummary, m_pStartButton, m_pCheatsButton };
	for ( int i = 0; i < ARRAYSIZE( matchPanels ); i++ )
		match.AddToTail( matchPanels[i] );

	CUtlVector<Panel*> &cheats = m_PagePanels[GESS_PAGE_CHEATS];
	cheats.AddToTail( m_pCheatsTitle );
	cheats.AddToTail( m_pCheatsIntro );
	for ( int i = 0; i < GESS_NUM_CHEATS; i++ )
	{
		cheats.AddToTail( m_pCheat[i] );
		cheats.AddToTail( m_pCheatHelp[i] );
	}
	Panel *cheatPanels[] = { m_pRadar, m_pRadarHelp, m_pJump, m_pJumpHelp, m_pJumpHeightLabel, m_pJumpHeight, m_pTurboLabel, m_pTurbo, m_pTurboHelp, m_pCheatsBack };
	for ( int i = 0; i < ARRAYSIZE( cheatPanels ); i++ )
		cheats.AddToTail( cheatPanels[i] );

	// ---- Common ----
	m_pPadHint = new Label( this, "PadHint", "Right stick: move   RT or A: select / open list   B: close   START: join   D-pad L / R: profile" );
	m_pPadHint->SetContentAlignment( Label::a_center );
	m_pCloseButton = new Button( this, "CloseButton", "Close", this, "close" );

	m_pKeyboard = new CGESSOnScreenKeyboard( this );
	m_pCharPicker = new CGESSCharacterPicker( this );
	m_pCharPicker->AddActionSignalTarget( this );
	m_pMapPicker = new CGESSMapPicker( this );
	m_pMapPicker->AddActionSignalTarget( this );
	m_pCustomPicker = new CGECustomCharPicker( this );
	m_pCustomPicker->AddActionSignalTarget( this );
	m_pIntro = new CGESSIntroPanel( this );
	m_pKeyboard->AddActionSignalTarget( this );

	// Every control reports changes to us
	Panel *signalPanels[] = { m_pProfileList, m_pName, m_pCharacter, m_pSensitivity, m_pInvert,
		m_pMap, m_pMode, m_pWeapons, m_pTeams, m_pJump, m_pRadar, m_pAim, m_pWin, m_pTime, m_pKills, m_pPerDisplay, m_pJumpHeight, m_pTurbo };
	for ( int i = 0; i < ARRAYSIZE( signalPanels ); i++ )
		signalPanels[i]->AddActionSignalTarget( this );

	// Controller navigation order, top to bottom
	AddNav( m_pTabs[GESS_PAGE_PROFILES], GESS_NAV_BUTTON, -1 );
	AddNav( m_pTabs[GESS_PAGE_MATCH], GESS_NAV_BUTTON, -1 );
	AddNav( m_pProfileList, GESS_NAV_COMBO, GESS_PAGE_PROFILES );
	AddNav( m_pNewButton, GESS_NAV_BUTTON, GESS_PAGE_PROFILES );
	AddNav( m_pDeleteButton, GESS_NAV_BUTTON, GESS_PAGE_PROFILES );
	AddNav( m_pName, GESS_NAV_TEXT, GESS_PAGE_PROFILES );
	AddNav( m_pCharButton, GESS_NAV_BUTTON, GESS_PAGE_PROFILES );
	AddNav( m_pSensitivity, GESS_NAV_SLIDER, GESS_PAGE_PROFILES );
	AddNav( m_pInvert, GESS_NAV_CHECK, GESS_PAGE_PROFILES );
	AddNav( m_pSaveButton, GESS_NAV_BUTTON, GESS_PAGE_PROFILES );
	AddNav( m_pMapButton, GESS_NAV_BUTTON, GESS_PAGE_MATCH );
	AddNav( m_pMode, GESS_NAV_COMBO, GESS_PAGE_MATCH );
	AddNav( m_pWeapons, GESS_NAV_COMBO, GESS_PAGE_MATCH );
	AddNav( m_pAim, GESS_NAV_COMBO, GESS_PAGE_MATCH );
	AddNav( m_pWin, GESS_NAV_COMBO, GESS_PAGE_MATCH );
	AddNav( m_pTime, GESS_NAV_NUMBER, GESS_PAGE_MATCH, 0, GESS_MATCH_TIME_MAX );
	AddNav( m_pKills, GESS_NAV_NUMBER, GESS_PAGE_MATCH, 1, GESS_MATCH_KILLS_MAX );
	AddNav( m_pPerDisplay, GESS_NAV_COMBO, GESS_PAGE_MATCH );
	AddNav( m_pCheatsButton, GESS_NAV_BUTTON, GESS_PAGE_MATCH );
	AddNav( m_pStartButton, GESS_NAV_BUTTON, GESS_PAGE_MATCH );
	for ( int i = 0; i < GESS_NUM_CHEATS; i++ )
		AddNav( m_pCheat[i], GESS_NAV_CHECK, GESS_PAGE_CHEATS );
	AddNav( m_pRadar, GESS_NAV_CHECK, GESS_PAGE_CHEATS );
	AddNav( m_pJump, GESS_NAV_CHECK, GESS_PAGE_CHEATS );
	AddNav( m_pJumpHeight, GESS_NAV_COMBO, GESS_PAGE_CHEATS );
	AddNav( m_pTurbo, GESS_NAV_COMBO, GESS_PAGE_CHEATS );
	AddNav( m_pCheatsBack, GESS_NAV_BUTTON, GESS_PAGE_CHEATS );
	AddNav( m_pCloseButton, GESS_NAV_BUTTON, -1 );

	SetSize( GESS_PX( 600 ), GESS_PX( 540 ) );
	SetVisible( false );
}

void CGESplitScreenMenu::AddNav( Panel *panel, GESSNavType_t type, int page, int minVal, int maxVal )
{
	GESSNavItem_t item = { panel, type, page, minVal, maxVal };
	m_Nav.AddToTail( item );
}

void CGESplitScreenMenu::OpenPage( int page )
{
	// Opening the menu straight on a page isn't moving on from the Profiles page
	// (that locks player 1's profile in, see SetPage)
	if ( !IsVisible() )
	{
		m_iPage = clamp( page, 0, GESS_PAGE_COUNT - 1 );
		Activate();
		return;
	}
	SetPage( page );
}

void CGESplitScreenMenu::Activate()
{
	const bool bWasVisible = IsVisible();
	BaseClass::Activate();
	if ( bWasVisible )
		return;

	// First time: how split screen is played (until "Don't show this again")
	// (not while player 1 is taking control: nothing but their profile choice responds then)
	if ( !ges_ss_hide_intro.GetBool() && !GESplitScreenClient()->IsMenuInputLocked() && !g_bGESSAutoOpen )
		m_pIntro->Open();
	else if ( m_pIntro->IsOpen() )
		m_pIntro->SetVisible( false );

	m_bLoading = true;

	// Characters: random first, then everyone
	FillCharacterList();

	// Maps and game modes
	GESSMatch()->Load();
	FillMapList();

	m_pMode->RemoveAll();
	for ( int i = 0; i < GESSMatch()->GetModeCount(); i++ )
	{
		const GESSGameMode_t &mode = GESSMatch()->GetMode( i );
		m_pMode->AddItem( mode.name, new KeyValues( "mode", "ident", mode.ident ) );
	}

	m_bPadOnImport = false;
	m_szWeaponsStatus[0] = '\0';
	FillWeaponList();

	m_bLoading = false;
	m_bPadOnImport = false;
	m_szWeaponsStatus[0] = '\0';

	GESSProfiles()->Load();
	if ( GESSProfiles()->Count() == 0 )
		GESSProfiles()->Add();

	// Joining the lobby again: player 1 can change their profile until they move on
	// from the Profiles page
	GESplitScreenClient()->UnlockHostLobbyProfile();

	// The Profiles page starts on player 1's own profile (the player driving the menus)
	const int hostProfile = GESplitScreenClient()->GetSlotProfile( 0 );
	RefreshProfileList( hostProfile >= 0 ? hostProfile : 0 );
	LoadMatchIntoControls();
	m_iShownHostProfile = hostProfile;
	m_bShownHostLocked = false;
	m_flAcceptFlashUntil = 0;
	m_szStartText[0] = '\0';
	// Player 1 (on a controller) accepts their profile first: always the Profiles page then
	if ( HostMustAccept() )
		m_iPage = GESS_PAGE_PROFILES;
	// Player 1 has already accepted (A in the lobby, or set by Pad Hub): their profile
	// stays locked in on every page but Profiles, where D-pad L / R can still change it
	else if ( m_iPage != GESS_PAGE_PROFILES )
		GESplitScreenClient()->LockHostLobbyProfile();
	SetPage( m_iPage );

	m_Pads.Reset();
	m_bPadFocusShown = GESSGamepads()->GetConnectedCount() > 0;
	// Player 1 on a controller: it drives the menu (the gold box) and the mouse pointer
	// stays hidden until the mouse moves
	const int hostPad = GESplitScreenClient()->GetSlotPad( 0 );
	GESplitScreenClient()->SetMenuPadMode( hostPad >= 0 && GESSGamepads()->GetPad( hostPad ).connected );
	SetSize( GESS_PX( 600 ), GESS_PX( 540 ) );	// for the current resolution
	MoveToCenterOfScreen();
}

void CGESplitScreenMenu::OnClose()
{
	if ( m_pKeyboard->IsOpen() )
		m_pKeyboard->SetVisible( false );
	if ( m_pCharPicker->IsOpen() )
		m_pCharPicker->SetVisible( false );
	if ( m_pMapPicker->IsOpen() )
		m_pMapPicker->SetVisible( false );
	if ( m_pCustomPicker->IsOpen() )
		m_pCustomPicker->SetVisible( false );

	StoreControlsIntoProfile();
	GESSProfiles()->Save();
	StoreControlsIntoMatch();
	GESSMatch()->Save();

	// Leaving the lobby: player 1's profile is no longer locked in
	GESplitScreenClient()->UnlockHostLobbyProfile();

	BaseClass::OnClose();
}

void CGESplitScreenMenu::SetPage( int page )
{
	page = clamp( page, 0, GESS_PAGE_COUNT - 1 );

	// Player 1 is still taking control (accepting their profile): the Profiles page only
	if ( page != GESS_PAGE_PROFILES && m_iPage == GESS_PAGE_PROFILES && GESplitScreenClient()->IsMenuInputLocked() )
		return;

	// Player 1 has picked their profile and moves on to run the menus: it stays
	// theirs until they leave this menu and open it again
	if ( m_iPage == GESS_PAGE_PROFILES && page != GESS_PAGE_PROFILES && IsVisible() && !GESplitScreenClient()->IsHostLobbyProfileLocked() )
	{
		StoreControlsIntoProfile();
		GESplitScreenClient()->LockHostLobbyProfile();
		m_pDeleteButton->SetEnabled( GESS_CanDeleteProfile( m_iEditing ) );
	}
	// Back on the Profiles page: player 1 may change their profile again (D-pad L / R),
	// and it locks in again when they move on
	else if ( page == GESS_PAGE_PROFILES && m_iPage != GESS_PAGE_PROFILES && IsVisible() && GESplitScreenClient()->IsHostLobbyProfileLocked() )
	{
		StoreControlsIntoProfile();
		GESplitScreenClient()->UnlockHostLobbyProfile();
		m_pDeleteButton->SetEnabled( GESS_CanDeleteProfile( m_iEditing ) );
	}

	m_iPage = page;

	for ( int p = 0; p < GESS_PAGE_COUNT; p++ )
	{
		for ( int i = 0; i < m_PagePanels[p].Count(); i++ )
			m_PagePanels[p][i]->SetVisible( p == m_iPage );

		if ( m_pTabs[p] )
			m_pTabs[p]->ForceDepressed( p == m_iPage || ( p == GESS_PAGE_MATCH && m_iPage == GESS_PAGE_CHEATS ) );
	}

	// Start on the first setting of the page
	m_iFocus = 0;
	for ( int i = 0; i < m_Nav.Count(); i++ )
	{
		if ( m_Nav[i].page == m_iPage && IsNavUsable( i ) )
		{
			m_iFocus = i;
			break;
		}
	}

	InvalidateLayout();
	Repaint();
}

void CGESplitScreenMenu::PerformLayout()
{
	BaseClass::PerformLayout();
	GEMenuLayoutFrameButtons( this, GEMenuScale() );

	// In 1080p pixels, GESS_PX scales them for 1440p / 4K (the frame is GESS_PX( 600 ) x GESS_PX( 540 ))
	#define P( v ) GESS_PX( v )
	const int x = P( 20 ), labelW = P( 170 ), fieldX = x + labelW, fieldW = GetWide() - fieldX - P( 20 );
	const int W = GetWide(), H = GetTall();
	const int rowH = P( 24 );

	m_pTabs[GESS_PAGE_PROFILES]->SetBounds( x, P( 36 ), P( 120 ), P( 26 ) );
	m_pTabs[GESS_PAGE_MATCH]->SetBounds( x + P( 126 ), P( 36 ), P( 120 ), P( 26 ) );

	// ---- Profiles ----
	int y = P( 76 );
	m_pProfileList->SetBounds( x, y, W - P( 40 + 200 ), rowH );
	m_pNewButton->SetBounds( W - P( 20 + 190 ), y, P( 110 ), rowH );
	m_pDeleteButton->SetBounds( W - P( 20 + 70 ), y, P( 70 ), rowH );
	y += P( 40 );
	m_pNameLabel->SetBounds( x, y, labelW, rowH );
	m_pName->SetBounds( fieldX, y, fieldW, rowH );
	y += P( 32 );
	// Character: the chosen portrait and a button that opens the picker
	m_pCharLabel->SetBounds( x, y + P( 12 ), labelW, rowH );
	m_pCharPortrait->SetBounds( fieldX, y, P( 48 ), P( 48 ) );
	m_pCharButton->SetBounds( fieldX + P( 56 ), y + P( 12 ), fieldW - P( 56 ), rowH );
	y += P( 56 );
	m_pSensLabel->SetBounds( x, y, labelW, rowH );
	m_pSensitivity->SetBounds( fieldX, y, fieldW - P( 50 ), P( 28 ) );
	m_pSensValue->SetBounds( fieldX + fieldW - P( 44 ), y, P( 44 ), rowH );
	y += P( 36 );
	m_pInvert->SetBounds( fieldX - P( 4 ), y, fieldW, rowH );
	y += P( 40 );
	m_pHelp->SetBounds( x, y, W - P( 40 ), P( 44 ) );

	// ---- Match ----
	y = P( 76 );
	m_pMapLabel->SetBounds( x, y, labelW, rowH );
	m_pMap->SetBounds( fieldX, y, fieldW, rowH );
	m_pMapButton->SetBounds( fieldX, y, fieldW, rowH );
	y += P( 32 );
	m_pModeLabel->SetBounds( x, y, labelW, rowH );
	m_pMode->SetBounds( fieldX, y, fieldW, rowH );
	y += P( 32 );
	m_pWeaponsLabel->SetBounds( x, y, labelW, rowH );
	m_pWeapons->SetBounds( fieldX, y, fieldW, rowH );
	y += P( 32 );
	m_pAimLabel->SetBounds( x, y, labelW, rowH );
	m_pAim->SetBounds( fieldX, y, fieldW, rowH );
	y += P( 32 );
	m_pWinLabel->SetBounds( x, y, labelW, rowH );
	m_pWin->SetBounds( fieldX, y, fieldW, rowH );
	y += P( 32 );
	// The picture of how the screens will be split: right of the short time,
	// kills and players per display fields
	const int diagramX = fieldX + P( 200 );
	m_pDiagram->SetBounds( diagramX, y, W - P( 20 ) - diagramX, P( 32 + 32 ) + rowH );
	m_pTimeLabel->SetBounds( x, y, labelW, rowH );
	m_pTime->SetBounds( fieldX, y, P( 60 ), rowH );
	y += P( 32 );
	m_pKillsLabel->SetBounds( x, y, labelW, rowH );
	m_pKills->SetBounds( fieldX, y, P( 60 ), rowH );
	y += P( 32 );
	m_pPerDisplayLabel->SetBounds( x, y, labelW, rowH );
	m_pPerDisplay->SetBounds( fieldX, y, P( 60 ), rowH );
	m_pPadCount->SetBounds( fieldX + P( 70 ), y, P( 125 ), rowH );	// "8 players joined"
	y += P( 30 );
	// What the match is: the full width, down to the controller hint
	m_pSummary->SetBounds( x, y, W - P( 40 ), H - y - P( 72 ) );

	// ---- Bottom ----
	const int buttonY = H - P( 40 ), buttonH = P( 26 );
	m_pPadHint->SetBounds( x, H - P( 70 ), W - P( 40 ), P( 20 ) );
	m_pSaveButton->SetBounds( W - P( 20 + 170 ), buttonY, P( 80 ), buttonH );
	m_pStartButton->SetBounds( W - P( 20 + 210 ), buttonY, P( 120 ), buttonH );
	m_pCheatsButton->SetBounds( P( 20 ), buttonY, P( 100 ), buttonH );

	// ---- Cheats ----
	// (Spacing kept tight enough for every cheat, No Radar, Jumping and Turbo to fit above the buttons)
	const int cheatRowH = P( 42 );
	y = P( 76 );
	m_pCheatsTitle->SetBounds( x, y, W - P( 40 ), rowH );
	y += P( 24 );
	m_pCheatsIntro->SetBounds( x, y, W - P( 40 ), rowH );
	y += P( 32 );
	for ( int i = 0; i < GESS_NUM_CHEATS; i++ )
	{
		m_pCheat[i]->SetBounds( x, y, W - P( 40 ), rowH );
		m_pCheatHelp[i]->SetBounds( x + P( 26 ), y + rowH, W - P( 66 ), P( 20 ) );
		y += cheatRowH;
	}
	m_pRadar->SetBounds( x, y, W - P( 40 ), rowH );
	m_pRadarHelp->SetBounds( x + P( 26 ), y + rowH, W - P( 66 ), P( 20 ) );
	y += cheatRowH;
	m_pJump->SetBounds( x, y, W - P( 40 ), rowH );
	m_pJumpHelp->SetBounds( x + P( 26 ), y + rowH, W - P( 66 ), P( 20 ) );
	y += cheatRowH;
	m_pJumpHeightLabel->SetBounds( x + P( 26 ), y, labelW - P( 26 ), rowH );
	m_pJumpHeight->SetBounds( fieldX, y, fieldW, rowH );
	y += P( 36 );
	m_pTurboLabel->SetBounds( x, y, labelW, rowH );
	m_pTurbo->SetBounds( fieldX, y, fieldW, rowH );
	m_pTurboHelp->SetBounds( x + P( 26 ), y + rowH + P( 4 ), W - P( 66 ), P( 20 ) );
	m_pCheatsBack->SetBounds( P( 20 ), buttonY, P( 100 ), buttonH );
	m_pCloseButton->SetBounds( W - P( 20 + 80 ), buttonY, P( 80 ), buttonH );

	// The keyboard covers the page area
	m_pKeyboard->SetBounds( P( 14 ), P( 70 ), W - P( 28 ), H - P( 146 ) );	// stops above the controller hint
	m_pCharPicker->SetBounds( P( 14 ), P( 70 ), W - P( 28 ), H - P( 146 ) );
	m_pMapPicker->SetBounds( P( 14 ), P( 70 ), W - P( 28 ), H - P( 146 ) );
	m_pCustomPicker->SetBounds( P( 14 ), P( 70 ), W - P( 28 ), H - P( 146 ) );

	// A margin before the text of the tabs and buttons (vgui's is 0: the text
	// touched the left edge), growing with the menu
	Button *pButtons[] = { m_pTabs[GESS_PAGE_PROFILES], m_pTabs[GESS_PAGE_MATCH], m_pNewButton, m_pDeleteButton, m_pCharButton, m_pMapButton,
		m_pSaveButton, m_pStartButton, m_pCheatsButton, m_pCheatsBack, m_pCloseButton };
	for ( int i = 0; i < ARRAYSIZE( pButtons ); i++ )
	{
		if ( pButtons[i] )
			pButtons[i]->SetTextInset( P( 6 ), 0 );
	}
	#undef P

	// The introduction covers the whole menu
	m_pIntro->SetBounds( 0, 0, W, H );
}

//-----------------------------------------------------------------------------
// Controller navigation
//-----------------------------------------------------------------------------
bool CGESplitScreenMenu::IsNavUsable( int i ) const
{
	const GESSNavItem_t &item = m_Nav[i];
	if ( item.page != -1 && item.page != m_iPage )
		return false;
	return item.panel->IsVisible() && item.panel->IsEnabled();
}

void CGESplitScreenMenu::MoveFocus( int dir )
{
	const int count = m_Nav.Count();
	for ( int step = 1; step <= count; step++ )
	{
		const int i = ( m_iFocus + dir * step + count * 2 ) % count;
		if ( IsNavUsable( i ) )
		{
			m_iFocus = i;
			break;
		}
	}
	Repaint();
}

// A category title in a list (the Weapons list's "GoldenEye 007"), not a choice
static bool GESS_ComboRowIsHeader( ComboBox *pCombo, int row )
{
	KeyValues *pData = pCombo->GetItemUserData( pCombo->GetItemIDFromRow( row ) );
	return pData && pData->GetInt( "header", 0 ) != 0;
}

static int GESS_ComboRow( ComboBox *pCombo )
{
	const int active = pCombo->GetActiveItem();
	for ( int row = 0; row < pCombo->GetItemCount(); row++ )
	{
		if ( pCombo->GetItemIDFromRow( row ) == active )
			return row;
	}
	return 0;
}

void CGESplitScreenMenu::ChangeFocused( int delta )
{
	if ( !m_Nav.IsValidIndex( m_iFocus ) || !IsNavUsable( m_iFocus ) )
		return;

	const GESSNavItem_t &item = m_Nav[m_iFocus];
	switch ( item.type )
	{
	case GESS_NAV_COMBO:
		{
			ComboBox *pCombo = static_cast<ComboBox*>( item.panel );
			const int count = pCombo->GetItemCount();
			if ( count > 0 )
			{
				// Category headers (the Weapons list's) are stepped over
				int row = GESS_ComboRow( pCombo );
				for ( int tries = 0; tries < count; tries++ )
				{
					row = ( row + delta + count ) % count;
					if ( !GESS_ComboRowIsHeader( pCombo, row ) )
						break;
				}
				// Passing over the weapons import doesn't run it: A does
				if ( pCombo == m_pWeapons )
				{
					KeyValues *pData = pCombo->GetItemUserData( pCombo->GetItemIDFromRow( row ) );
					m_bPadOnImport = pData && !Q_stricmp( pData->GetString( "ident" ), GESS_WEAPONSET_IMPORT );
				}
				pCombo->ActivateItemByRow( row );
			}
		}
		break;

	case GESS_NAV_SLIDER:
		{
			Slider *pSlider = static_cast<Slider*>( item.panel );
			int lo, hi;
			pSlider->GetRange( lo, hi );
			pSlider->SetValue( clamp( pSlider->GetValue() + delta * 5, lo, hi ) );	// 0.05 per press
		}
		break;

	case GESS_NAV_NUMBER:
		{
			TextEntry *pEntry = static_cast<TextEntry*>( item.panel );
			const int value = clamp( GetEntryInt( pEntry, item.minVal ) + delta, item.minVal, item.maxVal );
			pEntry->SetText( VarArgs( "%d", value ) );
		}
		break;

	case GESS_NAV_CHECK:
		{
			CheckButton *pCheck = static_cast<CheckButton*>( item.panel );
			pCheck->SetSelected( !pCheck->IsSelected() );
		}
		break;

	case GESS_NAV_BUTTON:
		// Left/right on the tabs or the bottom buttons moves sideways
		MoveFocus( delta );
		break;

	default:
		break;
	}
}

void CGESplitScreenMenu::ActivateFocused()
{
	if ( !m_Nav.IsValidIndex( m_iFocus ) || !IsNavUsable( m_iFocus ) )
		return;

	const GESSNavItem_t &item = m_Nav[m_iFocus];
	switch ( item.type )
	{
	case GESS_NAV_BUTTON:
		static_cast<Button*>( item.panel )->DoClick();
		break;
	case GESS_NAV_CHECK:
		{
			CheckButton *pCheck = static_cast<CheckButton*>( item.panel );
			pCheck->SetSelected( !pCheck->IsSelected() );
		}
		break;
	case GESS_NAV_COMBO:
		// Its list opens: the stick / d-pad moves through it and A / RT chooses (the
		// stick never changes a drop-down's choice by itself)
		OpenDropdown( static_cast<ComboBox*>( item.panel ) );
		break;
	case GESS_NAV_TEXT:
		OpenKeyboard( static_cast<TextEntry*>( item.panel ), "Profile name", GES_SS_PROFILE_NAME_LEN - 1 );
		break;
	case GESS_NAV_NUMBER:
		MoveFocus( 1 );
		break;
	default:
		break;
	}
}

ComboBox *CGESplitScreenMenu::GetOpenDropdown()
{
	if ( !IsVisible() )
		return NULL;
	for ( int i = 0; i < m_Nav.Count(); i++ )
	{
		if ( m_Nav[i].type == GESS_NAV_COMBO && static_cast<ComboBox*>( m_Nav[i].panel )->IsDropdownVisible() )
			return static_cast<ComboBox*>( m_Nav[i].panel );
	}
	return NULL;
}

void CGESplitScreenMenu::OpenDropdown( ComboBox *pCombo )
{
	if ( !pCombo || !pCombo->IsEnabled() || pCombo->IsDropdownVisible() )
		return;
	pCombo->ShowMenu();

	// The press that opened it doesn't also choose from it (UpdatePadMouse)
	const int hostPad = GESplitScreenClient()->GetSlotPad( 0 );
	if ( hostPad >= 0 )
		GESSGamepads()->ConsumeEdges( hostPad );

	// The highlight starts on the current choice
	Menu *pMenu = pCombo->GetMenu();
	if ( !pMenu )
		return;
	pMenu->PerformLayout();
	const int active = pCombo->GetActiveItem();
	if ( pMenu->IsValidMenuID( active ) )
		pMenu->SetCurrentlyHighlightedItem( active );
}

// Up / down through an open list (dir -1 / 1), over the Weapons list's category titles.
// Only the highlight moves: the choice changes when A / RT picks it.
void CGESplitScreenMenu::StepDropdown( ComboBox *pCombo, int dir )
{
	Menu *pMenu = pCombo->GetMenu();
	if ( !pMenu )
		return;
	const int count = pMenu->GetItemCount();
	for ( int tries = 0; tries < count; tries++ )
	{
		const int before = pMenu->GetCurrentlyHighlightedItem();
		pMenu->OnKeyCodeTyped( dir < 0 ? KEY_UP : KEY_DOWN );
		const int id = pMenu->GetCurrentlyHighlightedItem();
		KeyValues *pData = pMenu->IsValidMenuID( id ) ? pMenu->GetItemUserData( id ) : NULL;
		if ( !pData || !pData->GetInt( "header", 0 ) || id == before )
			break;
	}
}

bool CGESplitScreenMenu::GetFocusPoint( int &x, int &y )
{
	if ( ComboBox *pOpen = GetOpenDropdown() )
	{
		Menu *pMenu = pOpen->GetMenu();
		const int id = pMenu ? pMenu->GetCurrentlyHighlightedItem() : -1;
		MenuItem *pItem = pMenu && pMenu->IsValidMenuID( id ) ? pMenu->GetMenuItem( id ) : NULL;
		if ( pItem && pItem->IsVisible() )
		{
			x = y = 0;
			pItem->LocalToScreen( x, y );
			x += pItem->GetWide() / 2;
			y += pItem->GetTall() / 2;
			return true;
		}
	}
	// (a window over the menu: nothing of the menu's to point at)
	if ( m_pIntro->IsOpen() || m_pKeyboard->IsOpen() || m_pCharPicker->IsOpen() || m_pMapPicker->IsOpen() || m_pCustomPicker->IsOpen() )
		return false;
	if ( !m_Nav.IsValidIndex( m_iFocus ) || !IsNavUsable( m_iFocus ) )
		return false;
	Panel *pPanel = m_Nav[m_iFocus].panel;
	x = y = 0;
	pPanel->LocalToScreen( x, y );
	x += pPanel->GetWide() / 2;
	y += pPanel->GetTall() / 2;
	return true;
}

// The mouse moved: the gold box goes to the setting under it, so the two never
// disagree and the controller carries on from there
void CGESplitScreenMenu::FollowMouse()
{
	int mx, my;
	input()->GetCursorPos( mx, my );
	const bool bMoved = mx != m_iLastMouseX || my != m_iLastMouseY;
	m_iLastMouseX = mx;
	m_iLastMouseY = my;
	if ( !bMoved || GESplitScreenClient()->IsMenuPadMode() || !surface()->IsCursorVisible() )
		return;
	if ( GetOpenDropdown() || m_pIntro->IsOpen() || m_pKeyboard->IsOpen() || m_pCharPicker->IsOpen() || m_pMapPicker->IsOpen() || m_pCustomPicker->IsOpen() )
		return;
	for ( int i = 0; i < m_Nav.Count(); i++ )
	{
		if ( IsNavUsable( i ) && m_Nav[i].panel->IsCursorOver() )
		{
			if ( i != m_iFocus )
			{
				m_iFocus = i;
				Repaint();
			}
			return;
		}
	}
}

// Player 1 is on a controller in the menus and hasn't accepted their profile (A) yet
bool CGESplitScreenMenu::HostMustAccept() const
{
	return !GESplitScreenClient()->IsSlotProfileAccepted( 0 );
}

// "Start match" says who still has to accept their profile
void CGESplitScreenMenu::UpdateStartButton()
{
	int slots[GES_SS_MAX_PLAYERS];
	const int n = GESplitScreenClient()->GetUnacceptedSlots( slots, GES_SS_MAX_PLAYERS );
	char text[96], buf[96];
	if ( n == 0 )
		Q_strncpy( text, "Start match", sizeof( text ) );
	else if ( n == 1 )
		Q_strncpy( text, GESS_SlotPadPrompt( VarArgs( "P%d: press A", slots[0] + 1 ), slots[0], buf, sizeof( buf ) ), sizeof( text ) );
	else
		Q_strncpy( text, GESS_AnyPadPrompt( VarArgs( "%d: press A", n ), buf, sizeof( buf ) ), sizeof( text ) );
	if ( Q_strcmp( text, m_szStartText ) )
	{
		Q_strncpy( m_szStartText, text, sizeof( m_szStartText ) );
		m_pStartButton->SetText( text );
	}
}

// On the Profiles page: "choose with left / right, then press A to accept" for player 1
// (red for a moment when they tried to move on first), "accepted" once they have
void CGESplitScreenMenu::PaintAcceptBanner()
{
	if ( m_iPage != GESS_PAGE_PROFILES || m_pIntro->IsOpen() || m_pKeyboard->IsOpen() || m_pCharPicker->IsOpen() || m_pMapPicker->IsOpen() || m_pCustomPicker->IsOpen() )
		return;
	const int pad = GESplitScreenClient()->GetSlotPad( 0 );
	if ( pad < 0 || !GESSGamepads()->GetPad( pad ).connected )
		return;

	IScheme *pScheme = scheme()->GetIScheme( GetScheme() );
	if ( !pScheme )
		return;
	HFont bigFont = pScheme->GetFont( "DefaultLarge", IsProportional() );
	HFont smallFont = pScheme->GetFont( "Default", IsProportional() );
	if ( bigFont == INVALID_FONT )
		bigFont = smallFont;
	if ( bigFont == INVALID_FONT || smallFont == INVALID_FONT )
		return;

	const bool bMust = HostMustAccept();
	const bool bFlash = bMust && gpGlobals->realtime < m_flAcceptFlashUntil;
	char line1[128], line2[128];
	if ( bMust )
	{
		Q_strncpy( line1, "Player 1: choose your profile", sizeof( line1 ) );
		GESS_SlotPadPrompt( bFlash ? "Press A to accept your profile first" : "D-pad left / right: change    A: accept", 0, line2, sizeof( line2 ) );
	}
	else
	{
		Q_strncpy( line1, "Player 1: profile accepted", sizeof( line1 ) );
		Q_strncpy( line2, "The Match tab is at the top", sizeof( line2 ) );
	}

	const int x0 = GESS_PX( 20 ), x1 = GetWide() - GESS_PX( 20 );
	const int y0 = GESS_PX( 336 ), y1 = y0 + GESS_PX( 60 );
	surface()->DrawSetColor( bFlash ? Color( 110, 25, 25, 230 ) : ( bMust ? Color( 60, 50, 15, 230 ) : Color( 20, 60, 25, 230 ) ) );
	surface()->DrawFilledRect( x0, y0, x1, y1 );
	const int pulse = bMust ? 170 + (int)( 85.0f * sinf( (float) Plat_FloatTime() * 4.0f ) ) : 255;
	surface()->DrawSetColor( bFlash ? Color( 255, 90, 90, 255 ) : ( bMust ? Color( 230, 200, 80, pulse ) : Color( 110, 220, 120, 255 ) ) );
	surface()->DrawOutlinedRect( x0, y0, x1, y1 );
	surface()->DrawOutlinedRect( x0 + 1, y0 + 1, x1 - 1, y1 - 1 );

	const int bigTall = surface()->GetFontTall( bigFont ), smallTall = surface()->GetFontTall( smallFont );
	int y = ( y0 + y1 - bigTall - smallTall - GESS_PX( 4 ) ) / 2;
	const char *lines[2] = { line1, line2 };
	HFont fonts[2] = { bigFont, smallFont };
	for ( int i = 0; i < 2; i++ )
	{
		wchar_t wtext[128];
		g_pVGuiLocalize->ConvertANSIToUnicode( lines[i], wtext, sizeof( wtext ) );
		int tw, th;
		surface()->GetTextSize( fonts[i], wtext, tw, th );
		surface()->DrawSetTextFont( fonts[i] );
		surface()->DrawSetTextColor( i == 0 ? ( bMust ? Color( 255, 235, 150, 255 ) : Color( 200, 255, 200, 255 ) ) : Color( 230, 230, 230, 255 ) );
		surface()->DrawSetTextPos( ( x0 + x1 - tw ) / 2, y );
		surface()->DrawPrintText( wtext, wcslen( wtext ) );
		y += th + GESS_PX( 4 );
	}
}

void CGESplitScreenMenu::HandlePads()
{
	m_Pads.Update();
	// Player 1 is taking control: only their d-pad left / right and A (their profile,
	// ge_splitscreen_client.cpp) do anything until they've accepted it
	if ( GESplitScreenClient()->IsMenuInputLocked() )
		return;
	if ( !m_Pads.Any() )
		return;

	// The controller is in use: one gold box, and the mouse pointer hides until the
	// mouse moves (ge_splitscreen_client.cpp)
	m_bPadFocusShown = true;
	GESplitScreenClient()->SetMenuPadMode( true );

	if ( m_pIntro->IsOpen() )
	{
		m_pIntro->HandlePads( m_Pads );
		return;
	}

	if ( m_pKeyboard->IsOpen() )
	{
		m_pKeyboard->HandlePads( m_Pads );
		return;
	}

	// The custom character window reads the controllers itself
	if ( m_pCustomPicker->IsOpen() )
		return;

	if ( m_pCharPicker->IsOpen() )
	{
		m_pCharPicker->HandlePads( m_Pads );
		return;
	}

	if ( m_pMapPicker->IsOpen() )
	{
		m_pMapPicker->HandlePads( m_Pads );
		return;
	}

	// A drop-down list is open: the stick / d-pad moves the highlight through it, A / RT
	// chooses, B closes it and keeps the old choice
	if ( ComboBox *pOpen = GetOpenDropdown() )
	{
		Menu *pMenu = pOpen->GetMenu();
		if ( m_Pads.Pressed( GESS_PAD_B ) )
			pOpen->HideMenu();
		else if ( pMenu && ( m_Pads.Pressed( GESS_PAD_A ) || m_Pads.PressedFaceA() ) )
		{
			if ( pMenu->IsValidMenuID( pMenu->GetCurrentlyHighlightedItem() ) )
				pMenu->OnKeyCodeTyped( KEY_ENTER );
			else
				pOpen->HideMenu();
		}
		else if ( m_Pads.Dir( GESS_DIR_UP ) )
			StepDropdown( pOpen, -1 );
		else if ( m_Pads.Dir( GESS_DIR_DOWN ) )
			StepDropdown( pOpen, 1 );
		return;
	}

	// LB / RB: the Profiles and Match tabs
	if ( m_Pads.Pressed( GESS_PAD_LB ) || m_Pads.Pressed( GESS_PAD_RB ) )
	{
		const int page = m_Pads.Pressed( GESS_PAD_LB ) ? GESS_PAGE_PROFILES : GESS_PAGE_MATCH;
		if ( page == GESS_PAGE_MATCH && m_iPage == GESS_PAGE_PROFILES && HostMustAccept() )
		{
			// (player 1 accepts their profile with A first)
			m_flAcceptFlashUntil = gpGlobals->realtime + 1.5f;
			surface()->PlaySound( "player/suit_denydevice.wav" );
		}
		else if ( page != m_iPage )
		{
			SetPage( page );
		}
		return;
	}

	const bool bOnCombo = m_Nav.IsValidIndex( m_iFocus ) && m_Nav[m_iFocus].type == GESS_NAV_COMBO;
	if ( m_Pads.Dir( GESS_DIR_UP ) )		MoveFocus( -1 );
	if ( m_Pads.Dir( GESS_DIR_DOWN ) )		MoveFocus( 1 );
	// (left / right never change a drop-down's choice: A opens its list)
	if ( m_Pads.Dir( GESS_DIR_LEFT ) && !bOnCombo )		ChangeFocused( -1 );
	if ( m_Pads.Dir( GESS_DIR_RIGHT ) && !bOnCombo )	ChangeFocused( 1 );

	// The real A / Cross opens a drop-down's list (unless that press just accepted player
	// 1's profile)
	if ( m_Pads.PressedFaceA() && bOnCombo && IsNavUsable( m_iFocus ) && !HostMustAccept() &&
		gpGlobals->framecount - GESplitScreenClient()->GetHostAcceptFrame() > 2 )
	{
		OpenDropdown( static_cast<ComboBox*>( m_Nav[m_iFocus].panel ) );
		return;
	}

	// Pages are changed with the tabs at the top (right stick up to them, right trigger)

	// Player 1 can't move on from the Profiles page (the Match tab) until they've
	// accepted their profile with A (the bottom face button)
	if ( m_Pads.Pressed( GESS_PAD_A ) && HostMustAccept() && m_Nav.IsValidIndex( m_iFocus ) &&
		( m_Nav[m_iFocus].panel == m_pTabs[GESS_PAGE_MATCH] || m_Nav[m_iFocus].panel == m_pTabs[GESS_PAGE_CHEATS] ) )
	{
		m_flAcceptFlashUntil = gpGlobals->realtime + 1.5f;
		surface()->PlaySound( "player/suit_denydevice.wav" );
	}
	else if ( m_Pads.Pressed( GESS_PAD_A ) )
		ActivateFocused();
	else if ( m_Pads.Pressed( GESS_PAD_B ) )
	{
		// B on the Cheats page goes back to the Match page
		if ( m_iPage == GESS_PAGE_CHEATS )
			SetPage( GESS_PAGE_MATCH );
		else
			Close();
	}
}

void CGESplitScreenMenu::PostChildPaint()
{
	BaseClass::PostChildPaint();

	PaintAcceptBanner();

	if ( !m_bPadFocusShown || m_pIntro->IsOpen() || m_pKeyboard->IsOpen() || m_pCharPicker->IsOpen() || m_pMapPicker->IsOpen() || m_pCustomPicker->IsOpen() || !m_Nav.IsValidIndex( m_iFocus ) || !IsNavUsable( m_iFocus ) )
		return;

	// Gold outline around the setting the controller is on
	int x, y, w, h;
	m_Nav[m_iFocus].panel->GetBounds( x, y, w, h );
	surface()->DrawSetColor( Color( 230, 200, 80, 255 ) );
	for ( int t = GESS_PX( 2 ); t <= GESS_PX( 3 ); t++ )
		surface()->DrawOutlinedRect( x - t, y - t, x + w + t, y + h + t );
}

void CGESplitScreenMenu::OpenKeyboard( TextEntry *pEntry, const char *title, int maxLen )
{
	m_pKeyboard->Open( pEntry, title, maxLen );
}

void CGESplitScreenMenu::OnOpenKeyboard()
{
	if ( !m_pKeyboard->IsOpen() && m_pName->IsEnabled() )
		OpenKeyboard( m_pName, "Profile name", GES_SS_PROFILE_NAME_LEN - 1 );
}

void CGESplitScreenMenu::OnKeyboardDone( int accepted )
{
	m_Pads.Reset();
	StoreControlsIntoProfile();
	if ( accepted )
		RefreshProfileList( m_iEditing );
}

// The (hidden) character list: random first, then everyone, then Custom
void CGESplitScreenMenu::FillCharacterList()
{
	GECharacters_EnsureParsed();
	m_pCharacter->RemoveAll();
	m_pCharacter->AddItem( "Random", new KeyValues( "char", "ident", CHAR_RANDOM_IDENT ) );
	for ( int i = 0; i < GECharacters()->Count(); i++ )
	{
		const CGECharData *pChar = GECharacters()->Get( i );
		if ( !pChar || !Q_stricmp( pChar->szIdentifier, CHAR_RANDOM_IDENT ) )
			continue;
		m_pCharacter->AddItem( pChar->szPrintName[0] ? pChar->szPrintName : pChar->szIdentifier, new KeyValues( "char", "ident", pChar->szIdentifier ) );
	}
	// Custom: its "ident" holds the whole spec (body, head) of the profile being edited
	m_pCharacter->AddItem( "Custom", new KeyValues( "char", "ident", CHAR_CUSTOM_IDENT ) );
}

// The (hidden) map list: every map the Match page can start
void CGESplitScreenMenu::FillMapList()
{
	m_pMap->RemoveAll();
	CUtlVector<CUtlString> maps;
	GESSMatch()->RefreshMaps( maps );
	for ( int i = 0; i < maps.Count(); i++ )
		m_pMap->AddItem( maps[i].Get(), new KeyValues( "map", "name", maps[i].Get() ) );
}

// Weapon sets: the N64's weapon options (Power Weapons, Proximity Mines...) under a
// "GoldenEye 007" header, then Half-Life 2's under theirs (or their import). Headers
// can't be chosen (greyed out, skipped by the pad).
void CGESplitScreenMenu::FillWeaponList()
{
	m_pWeapons->RemoveAll();
	for ( int i = 0; i < GESSMatch()->GetWeaponSetCount(); i++ )
	{
		const GESSWeaponSet_t &set = GESSMatch()->GetWeaponSet( i );
		KeyValues *pData = new KeyValues( "weapons", "ident", set.ident );
		if ( set.header )
			pData->SetInt( "header", 1 );
		const int id = m_pWeapons->AddItem( set.name, pData );
		if ( set.header )
			m_pWeapons->SetItemEnabled( id, false );
	}
}

static bool GESS_ComboOnImport( ComboBox *pCombo )
{
	KeyValues *pData = pCombo->GetActiveItemUserData();
	return pData && !Q_stricmp( pData->GetString( "ident" ), GESS_WEAPONSET_IMPORT );
}

void CGESplitScreenMenu::SelectWeaponSet( const char *ident )
{
	for ( int i = 0; i < m_pWeapons->GetItemCount(); i++ )
	{
		KeyValues *pData = m_pWeapons->GetItemUserData( m_pWeapons->GetItemIDFromRow( i ) );
		if ( pData && !pData->GetInt( "header", 0 ) && !Q_stricmp( pData->GetString( "ident" ), ident ) )
		{
			m_pWeapons->ActivateItemByRow( i );
			return;
		}
	}
	m_pWeapons->ActivateItemByRow( 0 );
}

// The Weapons list's "Import Half-Life 2 weapons..."
void CGESplitScreenMenu::ImportHL2Weapons()
{
	m_bPadOnImport = false;
	const bool bOK = GEHL2DM_ImportWeapons( m_szWeaponsStatus, sizeof( m_szWeaponsStatus ) );

	const bool bWasLoading = m_bLoading;
	m_bLoading = true;
	if ( bOK )
	{
		// Their sets take its place in the list: start on the first one
		GESSMatch()->RefreshWeaponSets();
		FillWeaponList();
		SelectWeaponSet( GEHL2DM_WEAPONSET_PREFIX "mixed" );
	}
	else
	{
		// Back to the set it was on
		SelectWeaponSet( GESSMatch()->Settings().weaponset );
	}
	m_bLoading = bWasLoading;

	StoreControlsIntoMatch();
	UpdateMatchControls();
}

// HL2DM characters or maps were imported from a picker: add them to the lists
void CGESplitScreenMenu::OnHL2DMImported( KeyValues *data )
{
	const bool bWasLoading = m_bLoading;
	m_bLoading = true;	// Refilling the lists isn't a change to save

	if ( !Q_stricmp( data->GetString( "what" ), "characters" ) )
	{
		// Keep the profile's choice (a custom spec too)
		char current[GE_CUSTOMCHAR_SPEC_LEN];
		Q_strncpy( current, GetSelectedCharacter(), sizeof( current ) );
		FillCharacterList();
		for ( int i = 0; i < m_pCharacter->GetItemCount(); i++ )
		{
			KeyValues *pData = m_pCharacter->GetItemUserData( m_pCharacter->GetItemIDFromRow( i ) );
			if ( !pData )
				continue;
			const char *ident = pData->GetString( "ident" );
			if ( GECustomChar_IsCustom( current ) && GECustomChar_IsCustom( ident ) )
				pData->SetString( "ident", current );
			if ( !Q_stricmp( pData->GetString( "ident" ), current ) )
				m_pCharacter->ActivateItemByRow( i );
		}
		UpdateCharacterButton();
	}
	else
	{
		const char *selected = GESSMatch()->Settings().map;
		FillMapList();
		for ( int i = 0; i < m_pMap->GetItemCount(); i++ )
		{
			KeyValues *pData = m_pMap->GetItemUserData( m_pMap->GetItemIDFromRow( i ) );
			if ( pData && !Q_stricmp( pData->GetString( "name" ), selected ) )
				m_pMap->ActivateItemByRow( i );
		}
		UpdateMapButton();

		// The picker shows the new maps (still on the one it had selected)
		if ( m_pMapPicker->IsOpen() )
		{
			CUtlVector<CUtlString> maps;
			for ( int i = 0; i < m_pMap->GetItemCount(); i++ )
			{
				KeyValues *pData = m_pMap->GetItemUserData( m_pMap->GetItemIDFromRow( i ) );
				if ( pData )
					maps.AddToTail( pData->GetString( "name" ) );
			}
			m_pMapPicker->Open( maps, data->GetString( "current", selected ) );
		}
	}

	m_bLoading = bWasLoading;
}

// The character ident the (hidden) character list has selected
const char *CGESplitScreenMenu::GetSelectedCharacter()
{
	KeyValues *pData = m_pCharacter->GetActiveItemUserData();
	return pData ? pData->GetString( "ident", CHAR_RANDOM_IDENT ) : CHAR_RANDOM_IDENT;
}

void CGESplitScreenMenu::OnMapPicked( KeyValues *data )
{
	m_Pads.Reset();
	if ( data->GetInt( "accepted" ) )
	{
		const char *map = data->GetString( "map" );
		for ( int i = 0; i < m_pMap->GetItemCount(); i++ )
		{
			KeyValues *pData = m_pMap->GetItemUserData( m_pMap->GetItemIDFromRow( i ) );
			if ( pData && !Q_stricmp( pData->GetString( "name" ), map ) )
			{
				// The list reports the change (OnTextChanged), which saves it
				m_pMap->ActivateItemByRow( i );
				break;
			}
		}
	}
	UpdateMapButton();
}

// The Map button shows the map's name
void CGESplitScreenMenu::UpdateMapButton()
{
	KeyValues *pData = m_pMap->GetActiveItemUserData();
	const char *map = pData ? pData->GetString( "name" ) : GESSMatch()->Settings().map;
	char name[128];
	CGESSMapPicker::NiceName( map, name, sizeof( name ) );
	m_pMapButton->SetText( VarArgs( "%s  (choose...)", name ) );
}

void CGESplitScreenMenu::OnCharacterPicked( KeyValues *data )
{
	m_Pads.Reset();
	if ( !data->GetInt( "accepted" ) )
		return;

	const char *ident = data->GetString( "ident" );

	// Custom: pick the body and head in its own window first
	if ( GECustomChar_IsCustom( ident ) )
	{
		// Starts from the profile's custom character, or its character's body
		const char *current = GetSelectedCharacter();
		char spec[GE_CUSTOMCHAR_SPEC_LEN];
		if ( GECustomChar_IsCustom( current ) )
			Q_strncpy( spec, current, sizeof( spec ) );
		else
			Q_snprintf( spec, sizeof( spec ), "%s/%s/0", CHAR_CUSTOM_IDENT, current );
		m_pCustomPicker->Open( spec );
		return;
	}

	for ( int i = 0; i < m_pCharacter->GetItemCount(); i++ )
	{
		KeyValues *pData = m_pCharacter->GetItemUserData( m_pCharacter->GetItemIDFromRow( i ) );
		if ( pData && !Q_stricmp( pData->GetString( "ident" ), ident ) )
		{
			m_pCharacter->ActivateItemByRow( i );
			break;
		}
	}

	StoreControlsIntoProfile();
	UpdateCharacterButton();
}

void CGESplitScreenMenu::OnCustomCharPicked( KeyValues *data )
{
	m_Pads.Reset();
	if ( !data->GetInt( "accepted" ) )
		return;

	const char *spec = data->GetString( "spec" );
	for ( int i = 0; i < m_pCharacter->GetItemCount(); i++ )
	{
		KeyValues *pData = m_pCharacter->GetItemUserData( m_pCharacter->GetItemIDFromRow( i ) );
		if ( pData && GECustomChar_IsCustom( pData->GetString( "ident" ) ) )
		{
			pData->SetString( "ident", spec );
			m_pCharacter->ActivateItemByRow( i );
			break;
		}
	}

	StoreControlsIntoProfile();
	UpdateCharacterButton();
}

// Show the chosen character's portrait and name on the profile page
void CGESplitScreenMenu::UpdateCharacterButton()
{
	const char *ident = GetSelectedCharacter();

	// Custom: "Custom: <body> + <head>", with the body's portrait
	GECustomChar_t custom;
	if ( GECustomChar_Parse( ident, custom ) )
	{
		const CGECharData *pBody = GECharacters()->Get( custom.body );
		const CGECharData *pHead = custom.IsImportedHead() ? NULL : GECharacters()->Get( custom.head );
		char bodyName[64], headName[64];
		Q_strncpy( bodyName, pBody ? pBody->szPrintName : custom.body, sizeof( bodyName ) );
		Q_strncpy( headName, pHead ? pHead->szPrintName : custom.headFile, sizeof( headName ) );
		const char *names[2] = { bodyName, headName };
		char *outs[2] = { bodyName, headName };
		for ( int n = 0; n < 2; n++ )
		{
			const wchar_t *pw = names[n][0] == '#' ? g_pVGuiLocalize->Find( names[n] ) : NULL;
			if ( pw )
				g_pVGuiLocalize->ConvertUnicodeToANSI( pw, outs[n], 64 );
		}
		m_pCharButton->SetText( VarArgs( "Custom: %s + %s's head  (choose...)", bodyName, headName ) );

		char image[128];
		Q_snprintf( image, sizeof( image ), "charselect/%s_portrait_N", custom.body );
		m_pCharPortrait->SetImage( image );
		return;
	}

	const CGECharData *pChar = GECharacters()->Get( ident );
	const bool bRandom = !pChar || !Q_stricmp( ident, CHAR_RANDOM_IDENT ) || pChar == GECharacters()->GetRandomChar();

	char name[128];
	Q_strncpy( name, bRandom ? "Random" : pChar->szPrintName, sizeof( name ) );
	if ( !bRandom && name[0] == '#' )
	{
		const wchar_t *pw = g_pVGuiLocalize->Find( name );
		if ( pw )
			g_pVGuiLocalize->ConvertUnicodeToANSI( pw, name, sizeof( name ) );
	}
	m_pCharButton->SetText( VarArgs( "%s  (choose...)", name ) );

	char image[128];
	Q_snprintf( image, sizeof( image ), "charselect/%s_portrait_N", ( pChar && !pChar->bHL2DM ) ? pChar->szIdentifier : CHAR_RANDOM_IDENT );
	if ( pChar && pChar->bHL2DM )
		GEHL2DM_GetPortrait( pChar, image, sizeof( image ) );
	m_pCharPortrait->SetImage( image );
}

void CGESplitScreenMenu::OnThink()
{
	BaseClass::OnThink();

	HandlePads();
	FollowMouse();

	// D-pad left / right change player 1's profile (ge_splitscreen_client.cpp): the
	// Profiles page shows the one they're on
	{
		const int hostProfile = GESplitScreenClient()->GetSlotProfile( 0 );
		if ( hostProfile != m_iShownHostProfile )
		{
			m_iShownHostProfile = hostProfile;
			if ( hostProfile >= 0 && hostProfile < GESSProfiles()->Count() && hostProfile != m_iEditing &&
				!m_pKeyboard->IsOpen() && !m_pCharPicker->IsOpen() && !m_pCustomPicker->IsOpen() )
			{
				StoreControlsIntoProfile();
				RefreshProfileList( hostProfile );
			}
		}
		const bool bLocked = GESplitScreenClient()->IsHostLobbyProfileLocked();
		if ( bLocked != m_bShownHostLocked )
		{
			m_bShownHostLocked = bLocked;
			if ( bLocked )
				StoreControlsIntoProfile();
			m_pDeleteButton->SetEnabled( GESS_CanDeleteProfile( m_iEditing ) );
		}
		UpdateStartButton();
	}

	// Button names in the hints as the connected controllers are marked
	{
		static char s_szPadHint[192], s_szHelp[192];
		char szHint[192];
		GESS_AnyPadPrompt( m_iPage == GESS_PAGE_PROFILES ?
			"Right stick / D-pad up / down: move   A: select   B: close   RB: Match   D-pad L / R: profile" :
			m_iPage == GESS_PAGE_CHEATS ?
			"Right stick / D-pad up / down: move   A: select / open list   B: back   LB / RB: Profiles / Match" :
			"Right stick / D-pad up / down: move   A: select / open list   B: close   LB / RB: Profiles / Match", szHint, sizeof( szHint ) );
		if ( Q_strcmp( szHint, s_szPadHint ) )
		{
			Q_strncpy( s_szPadHint, szHint, sizeof( s_szPadHint ) );
			m_pPadHint->SetText( szHint );
		}
		GESS_AnyPadPrompt( "Players press START on their controller to get ready (they appear in the top right), or to join during a game. Left / right on the d-pad change each player's profile, then A accepts it.", szHint, sizeof( szHint ) );
		if ( Q_strcmp( szHint, s_szHelp ) )
		{
			Q_strncpy( s_szHelp, szHint, sizeof( s_szHelp ) );
			m_pHelp->SetText( szHint );
		}
	}

	// A player joined or left: players per display follows
	if ( GESS_PerDisplayLimit() != m_iPerDisplayLimit || ( m_pPadCount && GESS_MenuPadCount() != m_iShownPadCount ) )
	{
		m_iShownPadCount = GESS_MenuPadCount();
		RebuildPerDisplay();
		UpdateMatchControls();
	}
}

//-----------------------------------------------------------------------------
// Profiles page
//-----------------------------------------------------------------------------
void CGESplitScreenMenu::RefreshProfileList( int select )
{
	m_bLoading = true;

	m_pProfileList->RemoveAll();
	for ( int i = 0; i < GESSProfiles()->Count(); i++ )
	{
		const GESSProfile_t *p = GESSProfiles()->Get( i );
		m_pProfileList->AddItem( VarArgs( "%d. %s", i + 1, p->name ), new KeyValues( "profile", "index", i ) );
	}

	m_iEditing = clamp( select, 0, GESSProfiles()->Count() - 1 );
	if ( m_iEditing >= 0 )
		m_pProfileList->ActivateItemByRow( m_iEditing );

	m_pNewButton->SetEnabled( GESSProfiles()->Count() < GES_SS_MAX_PROFILES );
	m_pDeleteButton->SetEnabled( GESS_CanDeleteProfile( m_iEditing ) );

	m_bLoading = false;
	LoadProfileIntoControls();
}

void CGESplitScreenMenu::LoadProfileIntoControls()
{
	const GESSProfile_t *p = GESSProfiles()->Get( m_iEditing );
	const bool bHave = p != NULL;

	m_pName->SetEnabled( bHave );
	m_pCharacter->SetEnabled( bHave );
	m_pCharButton->SetEnabled( bHave );
	m_pSensitivity->SetEnabled( bHave );
	m_pInvert->SetEnabled( bHave );
	if ( !p )
		return;

	m_bLoading = true;

	m_pName->SetText( p->name );

	int charRow = 0;
	for ( int i = 0; i < m_pCharacter->GetItemCount(); i++ )
	{
		KeyValues *pData = m_pCharacter->GetItemUserData( m_pCharacter->GetItemIDFromRow( i ) );
		if ( pData && GECustomChar_IsCustom( p->character ) && GECustomChar_IsCustom( pData->GetString( "ident" ) ) )
		{
			pData->SetString( "ident", p->character );
			charRow = i;
			break;
		}
		if ( pData && !Q_stricmp( pData->GetString( "ident" ), p->character ) )
		{
			charRow = i;
			break;
		}
	}
	m_pCharacter->ActivateItemByRow( charRow );
	UpdateCharacterButton();

	m_pSensitivity->SetValue( (int)( p->sensitivity * GES_SS_SENS_SLIDER_SCALE + 0.5f ) );
	m_pInvert->SetSelected( p->invertY );
	UpdateSensitivityLabel();

	m_bLoading = false;
}

void CGESplitScreenMenu::StoreControlsIntoProfile()
{
	GESSProfile_t *p = GESSProfiles()->Get( m_iEditing );
	if ( !p || m_bLoading )
		return;

	char szName[GES_SS_PROFILE_NAME_LEN];
	m_pName->GetText( szName, sizeof( szName ) );
	if ( szName[0] )
		Q_strncpy( p->name, szName, sizeof( p->name ) );

	KeyValues *pData = m_pCharacter->GetActiveItemUserData();
	if ( pData )
		Q_strncpy( p->character, pData->GetString( "ident", CHAR_RANDOM_IDENT ), sizeof( p->character ) );

	p->sensitivity = clamp( m_pSensitivity->GetValue() / GES_SS_SENS_SLIDER_SCALE, GES_SS_SENS_MIN, GES_SS_SENS_MAX );
	p->invertY = m_pInvert->IsSelected();
}

void CGESplitScreenMenu::UpdateSensitivityLabel()
{
	m_pSensValue->SetText( VarArgs( "%.2f", m_pSensitivity->GetValue() / GES_SS_SENS_SLIDER_SCALE ) );
}

//-----------------------------------------------------------------------------
// Match page
//-----------------------------------------------------------------------------
int CGESplitScreenMenu::GetEntryInt( TextEntry *pEntry, int fallback )
{
	char text[16];
	pEntry->GetText( text, sizeof( text ) );
	return text[0] ? Q_atoi( text ) : fallback;
}

void CGESplitScreenMenu::LoadMatchIntoControls()
{
	const GESSMatchSettings_t &set = GESSMatch()->Settings();
	m_bLoading = true;

	int row = 0;
	for ( int i = 0; i < m_pMap->GetItemCount(); i++ )
	{
		KeyValues *pData = m_pMap->GetItemUserData( m_pMap->GetItemIDFromRow( i ) );
		if ( pData && !Q_stricmp( pData->GetString( "name" ), set.map ) )
			row = i;
	}
	if ( m_pMap->GetItemCount() > 0 )
		m_pMap->ActivateItemByRow( row );

	row = max( GESSMatch()->FindMode( set.mode ), 0 );
	if ( m_pMode->GetItemCount() > 0 )
		m_pMode->ActivateItemByRow( row );

	row = 0;
	for ( int i = 0; i < m_pWeapons->GetItemCount(); i++ )
	{
		KeyValues *pData = m_pWeapons->GetItemUserData( m_pWeapons->GetItemIDFromRow( i ) );
		if ( pData && !Q_stricmp( pData->GetString( "ident" ), set.weaponset ) )
			row = i;
	}
	if ( m_pWeapons->GetItemCount() > 0 )
		m_pWeapons->ActivateItemByRow( row );

	m_pTeams->SetSelected( set.teams );
	m_pJump->SetSelected( set.jump );
	m_pJumpHeight->ActivateItemByRow( clamp( set.jumpheight, 0, GESS_NUM_JUMPHEIGHTS - 1 ) );
	m_pTurbo->ActivateItemByRow( clamp( set.turbo, 0, GESS_NUM_TURBOMODES - 1 ) );
	m_pRadar->SetSelected( !set.radar );
	m_pWin->ActivateItemByRow( clamp( set.wincondition, 0, ARRAYSIZE( s_WinConditionNames ) - 1 ) );
	m_pAim->ActivateItemByRow( clamp( set.aimassist, 0, ARRAYSIZE( s_AimAssistNames ) - 1 ) );
	for ( int i = 0; i < GESS_NUM_CHEATS; i++ )
		m_pCheat[i]->SetSelected( set.cheats[i] );
	m_pTime->SetText( VarArgs( "%d", set.timelimit ) );
	m_pKills->SetText( VarArgs( "%d", set.killlimit ) );
	m_iPerDisplayWanted = clamp( set.perdisplay, 1, GES_SS_MAX_PLAYERS );
	m_iPerDisplayLimit = -1;
	RebuildPerDisplay();

	m_bLoading = false;
	UpdateMatchControls();
}

// Players per display: 1 up to the number of players who joined. Player 1's
// choice comes back when more players join.
void CGESplitScreenMenu::RebuildPerDisplay()
{
	const int limit = GESS_PerDisplayLimit();
	const int value = clamp( m_iPerDisplayWanted, 1, limit );
	const bool bWasLoading = m_bLoading;
	m_bLoading = true;

	if ( limit != m_iPerDisplayLimit )
	{
		m_iPerDisplayLimit = limit;
		m_pPerDisplay->RemoveAll();
		for ( int i = 1; i <= limit; i++ )
			m_pPerDisplay->AddItem( VarArgs( "%d", i ), new KeyValues( "pd", "value", i ) );
	}
	m_pPerDisplay->ActivateItemByRow( value - 1 );
	m_iPerDisplayShown = value;
	GESSMatch()->Settings().perdisplay = value;

	const int pads = GESS_MenuPadCount();
	m_pPadCount->SetText( pads == 1 ? "1 player joined" : VarArgs( "%d players joined", pads ) );

	m_bLoading = bWasLoading;
	m_pDiagram->Repaint();
}

void CGESplitScreenMenu::StoreControlsIntoMatch()
{
	if ( m_bLoading )
		return;

	GESSMatchSettings_t &set = GESSMatch()->Settings();

	KeyValues *pData = m_pMap->GetActiveItemUserData();
	if ( pData )
		Q_strncpy( set.map, pData->GetString( "name" ), sizeof( set.map ) );

	pData = m_pMode->GetActiveItemUserData();
	if ( pData )
		Q_strncpy( set.mode, pData->GetString( "ident" ), sizeof( set.mode ) );

	pData = m_pWeapons->GetActiveItemUserData();
	if ( pData && !pData->GetInt( "header", 0 ) && Q_stricmp( pData->GetString( "ident" ), GESS_WEAPONSET_IMPORT ) )
		Q_strncpy( set.weaponset, pData->GetString( "ident" ), sizeof( set.weaponset ) );

	pData = m_pWin->GetActiveItemUserData();
	if ( pData )
		set.wincondition = pData->GetInt( "value" );
	pData = m_pAim->GetActiveItemUserData();
	if ( pData )
		set.aimassist = pData->GetInt( "value" );
	pData = m_pJumpHeight->GetActiveItemUserData();
	if ( pData )
		set.jumpheight = pData->GetInt( "value" );
	pData = m_pTurbo->GetActiveItemUserData();
	if ( pData )
		set.turbo = pData->GetInt( "value" );
	for ( int i = 0; i < GESS_NUM_CHEATS; i++ )
		set.cheats[i] = m_pCheat[i]->IsSelected();

	set.jump = m_pJump->IsSelected();
	set.radar = !m_pRadar->IsSelected();
	set.timelimit = GetEntryInt( m_pTime, set.timelimit );
	set.killlimit = GetEntryInt( m_pKills, set.killlimit );

	pData = m_pPerDisplay->GetActiveItemUserData();
	if ( pData )
		set.perdisplay = pData->GetInt( "value", set.perdisplay );
}

void CGESplitScreenMenu::UpdateMatchControls()
{
	const GESSMatchSettings_t &set = GESSMatch()->Settings();
	UpdateMapButton();

	// Teams come from the mode: only the "(teams)" modes are team games
	const int mode = GESSMatch()->FindMode( set.mode );
	const GESSTeamSupport_t teams = mode >= 0 ? GESSMatch()->GetMode( mode ).teams : GESS_TEAMS_OPTIONAL;

	// Modes that hand out their own weapons ignore the weapon set
	const bool bOwnWeapons = mode >= 0 && GESSMatch()->GetMode( mode ).ownWeapons;
	m_pWeapons->SetEnabled( !bOwnWeapons );
	m_pWeaponsLabel->SetEnabled( !bOwnWeapons );
	const bool bModeTeams = teams == GESS_TEAMS_ALWAYS;
	if ( m_pTeams->IsSelected() != bModeTeams || GESSMatch()->Settings().teams != bModeTeams )
	{
		m_bLoading = true;
		m_pTeams->SetSelected( bModeTeams );
		m_bLoading = false;
		GESSMatch()->Settings().teams = bModeTeams;
	}

	m_pKills->SetEnabled( set.wincondition == 1 );
	m_pKillsLabel->SetEnabled( set.wincondition == 1 );

	// Jump height only matters while jumping is on
	m_pJumpHeight->SetEnabled( set.jump );
	m_pJumpHeightLabel->SetEnabled( set.jump );

	// Describe the match in plain words
	const bool bTeams = m_pTeams->IsSelected();
	const int time = GetEntryInt( m_pTime, set.timelimit );
	const int kills = GetEntryInt( m_pKills, set.killlimit );
	char summary[1024];
	switch ( set.wincondition )
	{
	case 1:
		if ( time > 0 )
			Q_snprintf( summary, sizeof( summary ), "The first %s to %d kills wins. If nobody gets there in %d minutes, the most kills wins.",
				bTeams ? "team" : "player", kills, time );
		else
			Q_snprintf( summary, sizeof( summary ), "The first %s to %d kills wins. No time limit (set 0 minutes).",
				bTeams ? "team" : "player", kills );
		break;
	case 2:
		Q_snprintf( summary, sizeof( summary ), "After %d minutes the %s with the best kill/death ratio wins. Kills of teammates and suicides don't count as kills.",
			max( time, 1 ), bTeams ? "team" : "player" );
		break;
	default:
		Q_snprintf( summary, sizeof( summary ), "After %d minutes the %s with the highest score wins, using the game mode's own scoring.",
			max( time, 1 ), bTeams ? "team" : "player" );
		break;
	}
	if ( bOwnWeapons )
		Q_strncat( summary, " This mode chooses its own weapons.", sizeof( summary ), COPY_ALL_CHARACTERS );
	else if ( GESS_ComboOnImport( m_pWeapons ) )
	{
		char szPress[128];
		Q_strncat( summary, GESS_AnyPadPrompt( " Press RT to import Half-Life 2's weapons from your own Half-Life 2: Deathmatch.", szPress, sizeof( szPress ) ), sizeof( summary ), COPY_ALL_CHARACTERS );
	}
	else if ( KeyValues *pWeapons = m_pWeapons->GetActiveItemUserData() )
	{
		char text[128];
		m_pWeapons->GetText( text, sizeof( text ) );
		if ( Q_stricmp( pWeapons->GetString( "ident" ), GESS_WEAPONSET_RANDOM ) )
			Q_strncat( summary, VarArgs( " Weapons: %s.", text ), sizeof( summary ), COPY_ALL_CHARACTERS );
		else
			Q_strncat( summary, " Weapons: a random set each round.", sizeof( summary ), COPY_ALL_CHARACTERS );
	}
	if ( m_szWeaponsStatus[0] )
		Q_strncat( summary, VarArgs( "\n\n%s", m_szWeaponsStatus ), sizeof( summary ), COPY_ALL_CHARACTERS );
	Q_strncat( summary, "\n\nWhen the map loads, each player takes their screen with the right trigger (and picks a team in team games). The match starts when everyone is in.", sizeof( summary ), COPY_ALL_CHARACTERS );
	m_pSummary->SetText( summary );
}

//-----------------------------------------------------------------------------
// Messages
//-----------------------------------------------------------------------------
void CGESplitScreenMenu::OnTextChanged( vgui::Panel *panel )
{
	if ( m_bLoading )
		return;

	if ( panel == m_pProfileList )
	{
		// Picked another profile to edit
		StoreControlsIntoProfile();
		KeyValues *pData = m_pProfileList->GetActiveItemUserData();
		if ( pData )
		{
			m_iEditing = pData->GetInt( "index", 0 );
			LoadProfileIntoControls();
			m_pDeleteButton->SetEnabled( GESS_CanDeleteProfile( m_iEditing ) );
			// The profile picked here is the one player 1 (who drives the menus) plays as
			if ( ges_ss_menu_pick_is_host.GetBool() )
				GESplitScreenClient()->SetHostLobbyProfile( m_iEditing );
		}
		return;
	}

	// A category header can't be chosen (keys can still land on one): the set under it
	if ( panel == m_pWeapons && !m_bLoading )
	{
		const int row = GESS_ComboRow( m_pWeapons );
		if ( GESS_ComboRowIsHeader( m_pWeapons, row ) && row + 1 < m_pWeapons->GetItemCount() )
		{
			m_pWeapons->ActivateItemByRow( row + 1 );
			return;
		}

		// Picked from the list with the mouse or keyboard: import right away
		if ( !GESS_ComboOnImport( m_pWeapons ) )
		{
			m_bPadOnImport = false;
			// (the import's message stays until another set is picked)
			KeyValues *pData = m_pWeapons->GetActiveItemUserData();
			if ( pData && Q_stricmp( GESSMatch()->Settings().weaponset, pData->GetString( "ident" ) ) )
				m_szWeaponsStatus[0] = '\0';
		}
		else if ( !m_bPadOnImport )
		{
			ImportHL2Weapons();
			return;
		}
	}

	if ( panel == m_pMap || panel == m_pMode || panel == m_pWeapons || panel == m_pAim || panel == m_pWin || panel == m_pTime || panel == m_pKills || panel == m_pPerDisplay
		|| panel == m_pJumpHeight || panel == m_pTurbo )
	{
		// The player picked a number: remember it, even when fewer controllers
		// are connected later
		// (the list reports its change later, so ignore the value RebuildPerDisplay set)
		if ( panel == m_pPerDisplay && !m_bLoading )
		{
			KeyValues *pData = m_pPerDisplay->GetActiveItemUserData();
			const int value = pData ? pData->GetInt( "value", m_iPerDisplayShown ) : m_iPerDisplayShown;
			if ( value != m_iPerDisplayShown )
			{
				m_iPerDisplayWanted = value;
				m_iPerDisplayShown = value;
			}
		}
		StoreControlsIntoMatch();
		UpdateMatchControls();
		return;
	}

	StoreControlsIntoProfile();
}

void CGESplitScreenMenu::OnSliderMoved( vgui::Panel *panel )
{
	UpdateSensitivityLabel();
	StoreControlsIntoProfile();
}

void CGESplitScreenMenu::OnCheckButtonChecked( vgui::Panel *panel )
{
	if ( m_bLoading )
		return;

	bool bCheat = false;
	for ( int i = 0; i < GESS_NUM_CHEATS; i++ )
		bCheat = bCheat || panel == m_pCheat[i];
	if ( panel == m_pJump || panel == m_pRadar || bCheat )
	{
		StoreControlsIntoMatch();
		UpdateMatchControls();
		return;
	}

	StoreControlsIntoProfile();
}

void CGESplitScreenMenu::OnCommand( const char *command )
{
	if ( !Q_stricmp( command, "page0" ) )
	{
		SetPage( GESS_PAGE_PROFILES );
	}
	else if ( !Q_stricmp( command, "page1" ) )
	{
		SetPage( GESS_PAGE_MATCH );
	}
	else if ( !Q_stricmp( command, "cheats" ) )
	{
		SetPage( GESS_PAGE_CHEATS );
	}
	else if ( !Q_stricmp( command, "cheatsback" ) )
	{
		StoreControlsIntoMatch();
		SetPage( GESS_PAGE_MATCH );
	}
	else if ( !Q_stricmp( command, "new" ) )
	{
		StoreControlsIntoProfile();
		int idx = GESSProfiles()->Add();
		if ( idx >= 0 )
		{
			RefreshProfileList( idx );
			// A new profile is player 1's, like one picked from the list
			if ( ges_ss_menu_pick_is_host.GetBool() )
				GESplitScreenClient()->SetHostLobbyProfile( idx );
		}
	}
	else if ( !Q_stricmp( command, "pickmap" ) )
	{
		CUtlVector<CUtlString> maps;
		for ( int i = 0; i < m_pMap->GetItemCount(); i++ )
		{
			KeyValues *pData = m_pMap->GetItemUserData( m_pMap->GetItemIDFromRow( i ) );
			if ( pData )
				maps.AddToTail( pData->GetString( "name" ) );
		}
		if ( maps.Count() > 0 )
			m_pMapPicker->Open( maps, GESSMatch()->Settings().map );
	}
	else if ( !Q_stricmp( command, "pickchar" ) )
	{
		if ( m_pCharButton->IsEnabled() )
			m_pCharPicker->Open( GetSelectedCharacter() );
	}
	else if ( !Q_stricmp( command, "delete" ) )
	{
		if ( !GESS_CanDeleteProfile( m_iEditing ) )
			return;
		GESSProfiles()->Remove( m_iEditing );
		RefreshProfileList( m_iEditing - 1 );
	}
	else if ( !Q_stricmp( command, "save" ) )
	{
		StoreControlsIntoProfile();
		GESSProfiles()->Save();
		RefreshProfileList( m_iEditing );
	}
	else if ( !Q_stricmp( command, "start" ) )
	{
		// Everyone who joined has to accept their profile (A) first
		if ( GESplitScreenClient()->GetUnacceptedSlots( NULL, 0 ) > 0 )
		{
			m_flAcceptFlashUntil = gpGlobals->realtime + 1.5f;
			surface()->PlaySound( "player/suit_denydevice.wav" );
			return;
		}
		StoreControlsIntoProfile();
		GESSProfiles()->Save();
		StoreControlsIntoMatch();
		GESSMatch()->Start();
		Close();
	}
	else if ( !Q_stricmp( command, "close" ) )
	{
		Close();
	}
	else
	{
		BaseClass::OnCommand( command );
	}
}

//-----------------------------------------------------------------------------
// Commands
//-----------------------------------------------------------------------------
bool GESS_IsSplitScreenMenuOpen()
{
	return g_GESplitScreenMenu.GetNativePanel() && g_GESplitScreenMenu->IsVisible();
}

bool GESS_IsMenuDropdownOpen()
{
	return GESS_IsSplitScreenMenuOpen() && g_GESplitScreenMenu->GetOpenDropdown() != NULL;
}

bool GESS_GetMenuFocusPoint( int &x, int &y )
{
	return GESS_IsSplitScreenMenuOpen() && g_GESplitScreenMenu->GetFocusPoint( x, y );
}

static void GESS_ToggleMenu( int page )
{
	if ( !g_GESplitScreenMenu.GetNativePanel() )
		return;

	if ( g_GESplitScreenMenu->IsVisible() && page < 0 )
		g_GESplitScreenMenu->Close();
	else
		g_GESplitScreenMenu->OpenPage( page < 0 ? GESS_PAGE_MATCH : page );
}

// Opens the Split Screen menu's Profiles page once, when the main menu first shows
static ConVar ges_ss_open_profiles_at_launch( "ges_ss_open_profiles_at_launch", "1", FCVAR_ARCHIVE, "Split screen: 1 opens the Split Screen menu's Match page when the game starts, once player 1 is settled (Press START and their profile accepted, or taken from Pad Hub)." );

CON_COMMAND( ges_splitscreen, "Open the Split Screen menu on the Match page (Profiles is the other tab)" )
{
	GESS_ToggleMenu( -1 );
}

CON_COMMAND( ges_splitscreen_profiles, "Open the Split Screen menu on the Profiles page" )
{
	GESS_ToggleMenu( GESS_PAGE_PROFILES );
}

CON_COMMAND( ges_splitscreen_match, "Open the Split Screen menu on the Match page" )
{
	GESS_ToggleMenu( GESS_PAGE_MATCH );
}

CON_COMMAND( ges_splitscreen_pickchar, "Open the character picker for the selected split screen profile" )
{
	if ( !g_GESplitScreenMenu.GetNativePanel() )
		return;
	GESS_ToggleMenu( GESS_PAGE_PROFILES );
	g_GESplitScreenMenu->OnCommand( "pickchar" );
}

//-----------------------------------------------------------------------------
// Main menu hint until a controller has claimed player 1
//-----------------------------------------------------------------------------
class CGESSPadHint : public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CGESSPadHint, vgui::Panel );
public:
	CGESSPadHint( vgui::VPANEL parent ) : BaseClass( NULL, "GESSPadHint" )
	{
		SetParent( parent );
		SetScheme( vgui::scheme()->LoadSchemeFromFile( "resource/SourceScheme.res", "SourceScheme" ) );
		SetMouseInputEnabled( false );
		SetKeyBoardInputEnabled( false );
		SetPaintBackgroundEnabled( false );
		SetVisible( false );
		m_hFont = m_hBigFont = INVALID_FONT;
		m_iFontScreenTall = 0;
		m_bCentred = false;
		m_bPicking = false;
		vgui::ivgui()->AddTickSignal( GetVPanel(), 50 );
	}

	virtual void ApplySchemeSettings( vgui::IScheme *pScheme )
	{
		BaseClass::ApplySchemeSettings( pScheme );
		m_iFontScreenTall = 0;	// made again in OnTick, sized for the screen
		m_hFont = pScheme->GetFont( "DefaultLarge", false );
		if ( m_hFont == INVALID_FONT )
			m_hFont = pScheme->GetFont( "Default", false );
	}

	// Readable from the sofa: about 1/28 of the screen height
	void UpdateFont()
	{
		int sw, sh;
		vgui::surface()->GetScreenSize( sw, sh );
		if ( sh == m_iFontScreenTall )
			return;
		m_iFontScreenTall = sh;
		vgui::HFont font = vgui::surface()->CreateFont();
		if ( vgui::surface()->SetFontGlyphSet( font, "Verdana", Max( 14, sh / 28 ), 700, 0, 0, vgui::ISurface::FONTFLAG_ANTIALIAS | vgui::ISurface::FONTFLAG_DROPSHADOW ) )
			m_hFont = font;
		// "Press START, Player One" in the middle of the screen
		font = vgui::surface()->CreateFont();
		if ( vgui::surface()->SetFontGlyphSet( font, "Verdana", Max( 20, sh / 12 ), 900, 0, 0, vgui::ISurface::FONTFLAG_ANTIALIAS | vgui::ISurface::FONTFLAG_DROPSHADOW ) )
			m_hBigFont = font;
	}

	virtual void OnTick()
	{
		UpdateFont();

		// Only on the main menu, not in a game or while a map loads
		const bool bMainMenu = enginevgui->IsGameUIVisible() && !engine->IsDrawingLoadingImage() &&
			( !engine->IsInGame() || engine->IsLevelMainMenuBackground() );
		const bool bPicking = bMainMenu && GESS_IsHostPickingProfile();
		// (the Press START prompt waits while Pad Hub says who's playing: it may settle
		// player 1 itself)
		const bool bShow = bMainMenu && ( ( GESplitScreenClient()->IsWaitingForHostPad() && !GESS_PadHubDeciding() ) || bPicking );
		m_bPicking = bPicking;

		// The game opens on the Profiles page (once per launch, a moment after the main
		// menu first shows, so the menu's own startup has finished). With controllers
		// connected, first "Press START, Player One": it opens once someone has.
		static float s_flMainMenuSince = -1.0f;
		static bool s_bOpenedAtLaunch = false;
		if ( !s_bOpenedAtLaunch )
		{
			if ( !bMainMenu || engine->IsInGame() )
			{
				s_flMainMenuSince = -1.0f;
				if ( engine->IsInGame() && !engine->IsLevelMainMenuBackground() )
					s_bOpenedAtLaunch = true;	// started straight into a map: not then
			}
			else if ( s_flMainMenuSince < 0 )
			{
				s_flMainMenuSince = Plat_FloatTime();
			}
			else if ( Plat_FloatTime() - s_flMainMenuSince > 0.5f && !GESS_PadHubDeciding() && !GESplitScreenClient()->IsMenuInputLocked() )
			{
				// Player 1 is settled (START and their profile accepted, or Pad Hub's player in
				// charge, or keyboard and mouse without controllers): the Match page
				s_bOpenedAtLaunch = true;
				static ConVarRef ges_ss_enable( "ges_ss_enable" );
				if ( ges_ss_open_profiles_at_launch.GetBool() && ( !ges_ss_enable.IsValid() || ges_ss_enable.GetBool() ) )
				{
					g_bGESSAutoOpen = true;
					GESS_ToggleMenu( GESS_PAGE_MATCH );
					g_bGESSAutoOpen = false;
				}
			}
		}

		// Until player 1 has pressed START and accepted their profile, every other input
		// is blocked: this panel is the app-modal surface, so vgui gives the mouse and
		// keyboard to nothing (key bindings are blocked in ClientModeGENormal::KeyInput,
		// the controllers in ge_splitscreen_client.cpp). Closing the window still quits.
		const bool bLock = GESplitScreenClient()->IsMenuInputLocked();
		const vgui::VPANEL modal = vgui::input()->GetAppModalSurface();
		if ( bLock && !modal )
		{
			g_GESSInputLockPanel = GetVPanel();
			vgui::input()->SetAppModalSurface( g_GESSInputLockPanel );
		}
		else if ( !bLock && g_GESSInputLockPanel )
		{
			if ( modal == g_GESSInputLockPanel )
				vgui::input()->SetAppModalSurface( NULL );
			g_GESSInputLockPanel = 0;
		}

		// Player 1 has pressed START: they choose and accept their profile in the Players
		// list on its own (CGESSPlayerList), and no other window opens until they have.
		// Then the Match page opens.
		static bool s_bWasPicking = false;
		if ( s_bWasPicking && !bLock && bMainMenu && s_bOpenedAtLaunch && !GESS_IsSplitScreenMenuOpen() && ges_ss_open_profiles_at_launch.GetBool() )
		{
			g_bGESSAutoOpen = true;
			GESS_ToggleMenu( GESS_PAGE_MATCH );
			g_bGESSAutoOpen = false;
		}
		s_bWasPicking = bPicking || ( s_bWasPicking && bLock );

		if ( bShow != IsVisible() )
		{
			SetVisible( bShow );
			if ( bShow && GESS_CanMoveToFront() )
				MoveToFront();
		}

		if ( bShow )
		{
			int sw, sh;
			vgui::surface()->GetScreenSize( sw, sh );
			// In the middle of the screen, unless the Split Screen menu is open (then
			// along the bottom, under it)
			m_bCentred = !GESS_IsSplitScreenMenuOpen() && !bPicking && m_hBigFont != INVALID_FONT;
			if ( m_bCentred )
			{
				const int big = vgui::surface()->GetFontTall( m_hBigFont );
				const int small = m_hFont != INVALID_FONT ? vgui::surface()->GetFontTall( m_hFont ) : 20;
				const int tall = big + small + big / 2;
				SetBounds( 0, ( sh - tall ) / 2, sw, tall );
			}
			else
			{
				const int tall = m_hFont != INVALID_FONT ? vgui::surface()->GetFontTall( m_hFont ) : 20;
				SetBounds( 0, sh - tall * 3, sw, tall * 2 );
			}
		}
	}

	void DrawCentredText( vgui::HFont font, const char *text, int y, int alpha, Color col )
	{
		wchar_t wtext[128];
		g_pVGuiLocalize->ConvertANSIToUnicode( text, wtext, sizeof( wtext ) );
		int tw, th;
		vgui::surface()->GetTextSize( font, wtext, tw, th );
		const int x = ( GetWide() - tw ) / 2;
		vgui::surface()->DrawSetTextFont( font );
		vgui::surface()->DrawSetTextColor( Color( 0, 0, 0, alpha ) );
		vgui::surface()->DrawSetTextPos( x + 3, y + 3 );
		vgui::surface()->DrawPrintText( wtext, wcslen( wtext ) );
		vgui::surface()->DrawSetTextColor( Color( col.r(), col.g(), col.b(), alpha ) );
		vgui::surface()->DrawSetTextPos( x, y );
		vgui::surface()->DrawPrintText( wtext, wcslen( wtext ) );
	}

	virtual void Paint()
	{
		if ( m_hFont == INVALID_FONT )
			return;

		// Gently pulse so it's noticed
		const int pulse = 170 + (int)( 85.0f * sinf( (float) Plat_FloatTime() * 3.0f ) );
		char buf[128];
		if ( m_bCentred )
		{
			// A dark band across the screen behind it
			vgui::surface()->DrawSetColor( Color( 0, 0, 0, 170 ) );
			vgui::surface()->DrawFilledRect( 0, 0, GetWide(), GetTall() );
			vgui::surface()->DrawSetColor( Color( 185, 168, 90, 255 ) );
			vgui::surface()->DrawFilledRect( 0, 0, GetWide(), 2 );
			vgui::surface()->DrawFilledRect( 0, GetTall() - 2, GetWide(), GetTall() );
			const int big = vgui::surface()->GetFontTall( m_hBigFont );
			DrawCentredText( m_hBigFont, GESS_AnyPadPrompt( "Press START", buf, sizeof( buf ) ), big / 6, pulse, Color( 255, 220, 90, 255 ) );
			DrawCentredText( m_hFont, "Player One, take control of the menu", big + big / 4, 255, Color( 255, 255, 255, 255 ) );
			return;
		}

		wchar_t s_pszText[128];
		if ( m_bPicking )
			GESS_SlotPadPrompt( "Player 1: pick your profile on the right, then press A", 0, buf, sizeof( buf ) );
		else
			GESS_AnyPadPrompt( "Press START on a controller to be player 1", buf, sizeof( buf ) );
		g_pVGuiLocalize->ConvertANSIToUnicode( buf, s_pszText, sizeof( s_pszText ) );
		int tw, th;
		vgui::surface()->GetTextSize( m_hFont, s_pszText, tw, th );
		int w, h;
		GetSize( w, h );

		const int alpha = pulse;
		vgui::surface()->DrawSetTextFont( m_hFont );
		vgui::surface()->DrawSetTextColor( Color( 0, 0, 0, alpha ) );
		vgui::surface()->DrawSetTextPos( ( w - tw ) / 2 + 2, ( h - th ) / 2 + 2 );
		vgui::surface()->DrawPrintText( s_pszText, wcslen( s_pszText ) );
		vgui::surface()->DrawSetTextColor( Color( 255, 255, 255, alpha ) );
		vgui::surface()->DrawSetTextPos( ( w - tw ) / 2, ( h - th ) / 2 );
		vgui::surface()->DrawPrintText( s_pszText, wcslen( s_pszText ) );
	}

private:
	vgui::HFont m_hFont;
	vgui::HFont m_hBigFont;
	int m_iFontScreenTall;
	bool m_bCentred;
	bool m_bPicking;	// Player 1 is picking their profile in the Players list (bottom text)
};

static GameUI<CGESSPadHint> g_GESSPadHint;

//-----------------------------------------------------------------------------
// Main menu creator credit: "Split Screen mod by" and the T3chnobone logo,
// under the GoldenEye: Source title in the main menu background.
// The text, the logo and their shadow are one texture (materials/VGUI/splitscreen/
// creator_credit, 1024x256 RGBA) so it looks the same at every resolution.
//-----------------------------------------------------------------------------
class CGESSCreatorCredit : public vgui::Panel
{
	DECLARE_CLASS_SIMPLE( CGESSCreatorCredit, vgui::Panel );
public:
	CGESSCreatorCredit( vgui::VPANEL parent ) : BaseClass( NULL, "GESSCreatorCredit" )
	{
		SetParent( parent );
		SetMouseInputEnabled( false );
		SetKeyBoardInputEnabled( false );
		SetPaintBackgroundEnabled( false );
		SetVisible( false );
		m_iTexture = -1;
		vgui::ivgui()->AddTickSignal( GetVPanel(), 100 );
	}

	virtual void OnTick()
	{
		// Only on the main menu, not in a game or while a map loads
		const bool bShow = enginevgui->IsGameUIVisible() && !engine->IsDrawingLoadingImage() &&
			( !engine->IsInGame() || engine->IsLevelMainMenuBackground() );

		if ( bShow != IsVisible() )
		{
			SetVisible( bShow );
			if ( bShow && GESS_CanMoveToFront() )
				MoveToFront();
		}

		if ( bShow )
		{
			// The background is scaled to the screen height and centred, so place the credit
			// from the screen centre in units of the height. In the texture the logo is 210 of
			// the 256 rows tall, starts at row 23 and ends 8 texels from the right edge.
			// On screen the logo is 15% of the screen tall, its right edge lines up with the
			// end of "SOURCE" and its top sits just under the title.
			int sw, sh;
			vgui::surface()->GetScreenSize( sw, sh );
			const int tall = (int)( sh * 0.183f );
			const int wide = tall * 4;
			const int x = sw / 2 + (int)( sh * 0.602f ) - wide + tall * 8 / 256;
			const int y = (int)( sh * 0.37f ) - tall * 23 / 256;
			SetBounds( x, y, wide, tall );
		}
	}

	virtual void Paint()
	{
		if ( m_iTexture == -1 )
		{
			m_iTexture = vgui::surface()->CreateNewTextureID();
			vgui::surface()->DrawSetTextureFile( m_iTexture, "VGUI/splitscreen/creator_credit", true, false );
		}

		int w, h;
		GetSize( w, h );
		vgui::surface()->DrawSetColor( 255, 255, 255, 255 );
		vgui::surface()->DrawSetTexture( m_iTexture );
		vgui::surface()->DrawTexturedRect( 0, 0, w, h );
	}

private:
	int m_iTexture;
};

static GameUI<CGESSCreatorCredit> g_GESSCreatorCredit;
