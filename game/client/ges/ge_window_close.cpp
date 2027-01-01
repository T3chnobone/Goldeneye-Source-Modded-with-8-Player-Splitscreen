///////////// Copyright 2026 GoldenEye: Source. All rights reserved. /////////////
//
//   Project     : Client
//   File        : ge_window_close.cpp
//   Description :
//      Lets Windows close the game: highlighting it in Alt+Tab and pressing
//      Delete, "Close window" on the taskbar, or anything else that sends the
//      window a close request (WM_CLOSE / SC_CLOSE). The engine's own window
//      handler ignores those, so we watch the game window and quit instead.
//
////////////////////////////////////////////////////////////////////////////

#include "cbase.h"
#include "igamesystem.h"
#include "cdll_client_int.h"

#ifdef _WIN32
	#define WIN32_LEAN_AND_MEAN
	#include <windows.h>
	#undef GetCurrentTime
	#undef CreateEvent
	#undef PlaySound
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar ges_window_close_quits( "ges_window_close_quits", "1", FCVAR_ARCHIVE,
	"Quit the game when Windows asks its window to close (Alt+Tab then Delete, taskbar Close window)" );

#ifdef _WIN32

static HWND s_hGameWnd = NULL;
static WNDPROC s_pfnEngineWndProc = NULL;
static bool s_bQuitSent = false;

static LRESULT CALLBACK GES_GameWndProc( HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam )
{
	const bool bClose = ( msg == WM_CLOSE ) ||
		( msg == WM_SYSCOMMAND && ( wParam & 0xFFF0 ) == SC_CLOSE );

	if ( bClose && ges_window_close_quits.GetBool() && engine )
	{
		if ( !s_bQuitSent )
		{
			s_bQuitSent = true;
			engine->ClientCmd_Unrestricted( "quit\n" );
		}
		return 0;
	}

	return CallWindowProc( s_pfnEngineWndProc, hWnd, msg, wParam, lParam );
}

struct GESFindWnd_t
{
	DWORD pid;
	HWND hWnd;
};

static BOOL CALLBACK GES_FindGameWndProc( HWND hWnd, LPARAM data )
{
	GESFindWnd_t *pFind = (GESFindWnd_t*) data;
	DWORD pid = 0;
	GetWindowThreadProcessId( hWnd, &pid );
	if ( pid != pFind->pid )
		return TRUE;

	char cls[64];
	if ( GetClassNameA( hWnd, cls, sizeof( cls ) ) && ( !Q_stricmp( cls, "Valve001" ) || !Q_stricmp( cls, "SDL_app" ) ) )
	{
		pFind->hWnd = hWnd;
		return FALSE;
	}
	return TRUE;
}

// Our own process's engine window (not another Source game's)
static HWND GES_FindGameWindow()
{
	GESFindWnd_t find;
	find.pid = GetCurrentProcessId();
	find.hWnd = NULL;
	EnumWindows( GES_FindGameWndProc, (LPARAM) &find );
	return find.hWnd;
}

static void GES_HookGameWindow()
{
	if ( s_hGameWnd && IsWindow( s_hGameWnd ) &&
		(WNDPROC) GetWindowLongPtr( s_hGameWnd, GWLP_WNDPROC ) == GES_GameWndProc )
		return;

	HWND hWnd = GES_FindGameWindow();
	if ( !hWnd )
		return;

	WNDPROC current = (WNDPROC) GetWindowLongPtr( hWnd, GWLP_WNDPROC );
	if ( current == GES_GameWndProc )
	{
		s_hGameWnd = hWnd;
		return;
	}

	s_pfnEngineWndProc = (WNDPROC) SetWindowLongPtr( hWnd, GWLP_WNDPROC, (LONG_PTR) GES_GameWndProc );
	if ( s_pfnEngineWndProc )
		s_hGameWnd = hWnd;
}

static void GES_UnhookGameWindow()
{
	if ( s_hGameWnd && s_pfnEngineWndProc && IsWindow( s_hGameWnd ) &&
		(WNDPROC) GetWindowLongPtr( s_hGameWnd, GWLP_WNDPROC ) == GES_GameWndProc )
	{
		SetWindowLongPtr( s_hGameWnd, GWLP_WNDPROC, (LONG_PTR) s_pfnEngineWndProc );
	}
	s_hGameWnd = NULL;
	s_pfnEngineWndProc = NULL;
}

class CGESWindowClose : public CAutoGameSystemPerFrame
{
public:
	CGESWindowClose() : CAutoGameSystemPerFrame( "CGESWindowClose" ), m_flNextCheck( 0 ) {}

	virtual bool Init()
	{
		GES_HookGameWindow();
		return true;
	}

	virtual void Shutdown()
	{
		GES_UnhookGameWindow();
	}

	// The window can be made after the client starts, or remade by a video mode
	// change, so look again now and then
	virtual void Update( float frametime )
	{
		const double now = Plat_FloatTime();
		if ( now < m_flNextCheck )
			return;
		m_flNextCheck = now + 1.0;
		GES_HookGameWindow();
	}

private:
	double m_flNextCheck;
};

static CGESWindowClose s_GESWindowClose;

#endif // _WIN32
