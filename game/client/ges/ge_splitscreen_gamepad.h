///////////// Copyright 2026 GoldenEye: Source. All rights reserved. /////////////
//
//   Project     : Client (GES)
//   File        : ge_splitscreen_gamepad.h
//   Description :
//      Multi-controller input for split screen.
//
//      The Source 2013 input system only exposes one joystick (MAX_JOYSTICKS
//      is 1 in the engine), so split screen reads controllers itself:
//        * SDL2's GameController API when SDL2 can be loaded (all platforms,
//          up to 8 controllers). The engine ships SDL2 on Linux/macOS; on
//          Windows SDL2.dll must be placed in the game or mod bin folder.
//        * XInput on Windows as a fallback (up to 4 controllers).
//
////////////////////////////////////////////////////////////////////////////

#ifndef GE_SPLITSCREEN_GAMEPAD_H
#define GE_SPLITSCREEN_GAMEPAD_H
#ifdef _WIN32
#pragma once
#endif

#include "Color.h"

#define GES_SS_MAX_PADS 8

enum GESSPadButton_t
{
	GESS_PAD_A = 0,
	GESS_PAD_B,
	GESS_PAD_X,
	GESS_PAD_Y,
	GESS_PAD_BACK,
	GESS_PAD_GUIDE,
	GESS_PAD_START,
	GESS_PAD_LSTICK,
	GESS_PAD_RSTICK,
	GESS_PAD_LB,
	GESS_PAD_RB,
	GESS_PAD_DPAD_UP,
	GESS_PAD_DPAD_DOWN,
	GESS_PAD_DPAD_LEFT,
	GESS_PAD_DPAD_RIGHT,
	GESS_PAD_LT,		// Trigger treated as a button past the threshold
	GESS_PAD_RT,		// Trigger treated as a button past the threshold

	GESS_PAD_BUTTON_COUNT
};

#define GESS_PADBIT( b ) ( 1u << (b) )

// What kind of controller it is, for the button names its player sees
enum GESSPadType_t
{
	GESS_PADTYPE_XBOX = 0,	// Xbox, XInput and anything we can't tell (the names the game uses)
	GESS_PADTYPE_PS4,		// PlayStation 3 / 4: Cross, Circle, Square, Triangle, L1 / R1, OPTIONS
	GESS_PADTYPE_PS5,		// DualSense: as PS4, CREATE for Back
	GESS_PADTYPE_SWITCH,	// Nintendo Switch Pro / Joy-Con: A B X Y by their labels, L / R, ZL / ZR, +

	GESS_PADTYPE_COUNT
};

// A prompt written with the game's (Xbox) button names, with the names this kind of
// controller uses: A B X Y, LB RB LT RT, LEFT / RIGHT TRIGGER, START, BACK, L3 R3.
// Only whole words in capitals are changed. Returns buf.
const char *GESS_PadPrompt( const char *pszText, int padType, char *buf, int bufLen );
// The same, for the controller of split screen player slot (0 = player 1). A player
// without a controller gets the game's names.
const char *GESS_SlotPadPrompt( const char *pszText, int slot, char *buf, int bufLen );
const char *GESS_PadTypeName( int padType );
// Player slot 0-7's light bar colour
Color GESS_PlayerLightColor( int slot );
// For a prompt that's for no one player: the names of the kind every connected
// controller is, or the game's names when they're mixed or none is connected
const char *GESS_AnyPadPrompt( const char *pszText, char *buf, int bufLen );

struct GESSPadState_t
{
	bool	connected;
	// Sticks in [-1, 1] after dead zone. Y is positive when pushed UP.
	float	lx, ly, rx, ry;
	// Triggers in [0, 1]
	float	lt, rt;
	// Button bits (GESS_PADBIT)
	unsigned int buttons;
	unsigned int pressed;	// went down this poll
	unsigned int released;	// went up this poll

	bool IsDown( GESSPadButton_t b ) const		{ return ( buttons & GESS_PADBIT( b ) ) != 0; }
	bool WasPressed( GESSPadButton_t b ) const	{ return ( pressed & GESS_PADBIT( b ) ) != 0; }
	bool WasReleased( GESSPadButton_t b ) const	{ return ( released & GESS_PADBIT( b ) ) != 0; }
};

// Menus are driven by the right stick and the right trigger only (the d-pad and
// face buttons don't move or choose in any menu).
// The right stick's direction past the threshold: 0 up, 1 down, 2 left, 3 right, -1 none
inline int GESS_MenuStickDir( const GESSPadState_t &pad, float threshold = 0.6f )
{
	if ( !pad.connected )
		return -1;
	if ( fabsf( pad.ry ) >= threshold && fabsf( pad.ry ) >= fabsf( pad.rx ) )
		return pad.ry > 0 ? 0 : 1;
	if ( fabsf( pad.rx ) >= threshold )
		return pad.rx < 0 ? 2 : 3;
	return -1;
}

// A controller's buttons as a menu sees them: the d-pad bits are the right stick,
// the A bit is the right trigger, and the real d-pad and A are left out
inline unsigned int GESS_MenuPadBits( const GESSPadState_t &pad )
{
	if ( !pad.connected )
		return 0;
	static const unsigned int s_Dir[4] =
	{
		GESS_PADBIT( GESS_PAD_DPAD_UP ), GESS_PADBIT( GESS_PAD_DPAD_DOWN ),
		GESS_PADBIT( GESS_PAD_DPAD_LEFT ), GESS_PADBIT( GESS_PAD_DPAD_RIGHT ),
	};
	unsigned int b = pad.buttons & ~( s_Dir[0] | s_Dir[1] | s_Dir[2] | s_Dir[3] | GESS_PADBIT( GESS_PAD_A ) | GESS_PADBIT( GESS_PAD_RT ) );
	const int d = GESS_MenuStickDir( pad );
	if ( d >= 0 )
		b |= s_Dir[d];
	if ( pad.IsDown( GESS_PAD_RT ) )
		b |= GESS_PADBIT( GESS_PAD_A );
	return b;
}

class IGESSPadBackend;

class CGESSGamepads
{
public:
	CGESSGamepads();
	~CGESSGamepads();

	bool Init();
	void Shutdown();

	// Read every controller. Call once per frame.
	void Poll();

	// Controller state for pad index [0, GES_SS_MAX_PADS). Pad indexes are stable while
	// a controller stays plugged in, and a re-plugged controller takes the first free index.
	const GESSPadState_t &GetPad( int index ) const;
	int  GetConnectedCount() const;
	int  GetMaxPads() const;
	const char *GetBackendName() const;

	// Clear pressed/released edges (used when a menu consumes them)
	void ConsumeEdges( int index );

	// ---- Automatic stick dead zones (ges_ss_pad_deadzone_auto) ----
	// Each stick's resting point and drift are measured while it's left alone, and
	// how far it reaches while it's pushed; saved per controller in
	// cfg/ges_splitscreen_pads.txt.
	struct StickCal_t
	{
		float	cx, cy;		// Resting point (subtracted)
		float	noise;		// How far it wanders from there at rest
		float	inner;		// Dead zone radius around the resting point
		float	reach;		// Furthest it has gone from the resting point (0 = not learned)
		bool	measured;	// Rest measured (else the fixed ges_ss_pad_deadzone is used)
	};
	const char *GetPadName( int index ) const;
	int GetPadType( int index ) const;	// GESSPadType_t
	const char *GetPadId( int index ) const;
	// SDL's device path ("" with XInput or an SDL before 2.24) and an Xbox pad's XInput slot 1-4 (0 = unknown),
	// which Pad Hub matches controllers by
	const char *GetPadPath( int index ) const;
	int GetPadXInput( int index ) const;
	int GetPadSDLType( int index ) const;	// SDL_GameControllerType: 1 Xbox 360, 2 Xbox One, 4 PS4, 5 PS5; 0 unknown
	// Light the controller for split screen player slot (0-7): PS4 / PS5 light bar in the
	// player's colour, PS5 / Switch player lights. Only sent when it changes.
	void SetPadPlayerLight( int index, int slot );
	const StickCal_t &GetStickCal( int index, int stick ) const;	// stick 0 left, 1 right
	float GetStickOuter( int index, int stick ) const;			// The reach used as 100%
	void Recalibrate();				// Forget the connected controllers' calibration, measure again
	// One controller, guided (R3 in the Split Screen lobby): rest, then turn the sticks round
	void RecalibratePad( int index );
	// What its card in the lobby says about calibrating (the R3 hint, or how it's going)
	const char *GetCalibrationPrompt( int index, char *buf, int bufLen ) const;
	bool IsCalibrating( int index ) const;
	// The START menu's Calibrate Sticks screen: where the sticks really are (before the dead
	// zone, y up), a dead zone set by hand (kept like a measured one, later measurements
	// only widen it), putting a stick's calibration back, and the dead zone limits
	void GetRawStick( int index, int stick, float &x, float &y ) const;
	void SetStickDeadzone( int index, int stick, float inner );
	void RestoreStickCal( int index, int stick, const StickCal_t &cal );
	static float GetDeadzoneMin();
	static float GetDeadzoneMax();
	// The controller's player has a menu open in a match: its sticks count as left alone
	// (resting) for the measurement, as in the menus. Set every frame.
	void SetPadInMenu( int index, bool bInMenu );
	void SaveCalibration();

private:
	struct PadCal_t
	{
		char		id[128];
		char		name[64];
		StickCal_t	stick[2];
	};
	// While a stick rests: samples of where it sits
	struct RestWindow_t
	{
		int		count;
		double	start;
		float	sumX, sumY, minX, maxX, minY, maxY, lastX, lastY;
		bool	sessionMeasured;	// Measured since it was plugged in (later ones only widen)
	};
	void LoadCalibration();
	int  FindCal( const char *id, const char *name, bool bCreate );
	void UpdateCalibration( int index, int stick, float x, float y, bool bIdle );
	void ApplyStick( int index, int stick, float &x, float &y ) const;

	IGESSPadBackend *m_pBackend;
	GESSPadState_t m_Pads[GES_SS_MAX_PADS];
	char		m_szPadId[GES_SS_MAX_PADS][128];
	char		m_szPadName[GES_SS_MAX_PADS][64];
	char		m_szPadPath[GES_SS_MAX_PADS][260];
	int			m_iPadXInput[GES_SS_MAX_PADS];
	int			m_iPadSDLType[GES_SS_MAX_PADS];
	int			m_iPadLight[GES_SS_MAX_PADS];		// Player slot its lights show, -1 = not set
	char		m_szLightPadId[GES_SS_MAX_PADS][128];
	int			m_iPadType[GES_SS_MAX_PADS];
	int			m_iPadCal[GES_SS_MAX_PADS];		// Index in m_Cals, -1 = none
	RestWindow_t m_Rest[GES_SS_MAX_PADS][2];
	float		m_RawStick[GES_SS_MAX_PADS][4];	// lx ly rx ry before the dead zone
	bool		m_bPadInMenu[GES_SS_MAX_PADS];
	int			m_iGuidedCal[GES_SS_MAX_PADS];	// RecalibratePad: 0 none, 1 resting, 2 turning, 3 done
	double		m_flGuidedCalStart[GES_SS_MAX_PADS];
	void UpdateGuidedCalibration( int index );
	CUtlVector<PadCal_t> m_Cals;
	bool		m_bCalLoaded;
	bool		m_bCalDirty;
	double		m_flNextCalSave;
};

CGESSGamepads *GESSGamepads();

#endif // GE_SPLITSCREEN_GAMEPAD_H
