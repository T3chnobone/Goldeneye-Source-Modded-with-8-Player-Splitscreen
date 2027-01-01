///////////// Copyright 2026 GoldenEye: Source. All rights reserved. /////////////
//
//   Project     : Client (GES)
//   File        : ge_splitscreen_match.cpp
//   Description :
//      Match settings for a local split screen game. See the header.
//
////////////////////////////////////////////////////////////////////////////

#include "cbase.h"
#include "filesystem.h"
#include "KeyValues.h"
#include "ge_hl2dm_import.h"
#include "ge_hl2weapons.h"
#include "script_parser.h"
#include "ge_splitscreen_match.h"
#include "ge_splitscreen_shared.h"
#include "inetchannelinfo.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

// Paintball cheat's death screen colouring (used by c_baseviewmodel.cpp)
ConVar ges_paint_deathscreen_style( "ges_paint_deathscreen_style", "0", 0,
	"Paintball cheat's death screen: 0 the paint colours mixed, 1 one random paint colour per death." );

#define GESS_MATCH_FILE		"cfg/ges_splitscreen_match.txt"
// Settings for testing, edited by hand (not in the menus)
#define GESS_SETTINGS_FILE	"cfg/ges_splitscreen_settings.txt"
#define GESS_DEFAULT_RESPAWN_DELAY	4.0f
#define GESS_MATCH_PYDIR	"python/ges/GamePlay/*.py"

// Players a split screen server makes room for (8 local players plus some online)
#define GESS_MATCH_MAXPLAYERS	16

// The modes that ship with the game, with friendly names and team support.
// Modes found on disk that aren't listed here are added with their file name.
static const GESSGameMode_t s_KnownModes[] =
{
	{ "DeathMatch",			"Deathmatch",						GESS_TEAMS_OPTIONAL, false },
	{ "MWGG",				"The Man with the Golden Gun",		GESS_TEAMS_NEVER, false },
	{ "LTK",				"License to Kill",					GESS_TEAMS_OPTIONAL, false },
	{ "YOLT",				"You Only Live Twice",				GESS_TEAMS_OPTIONAL, false },
	{ "Arsenal",			"Arsenal",							GESS_TEAMS_NEVER, false },	// Levels through the set's weapons
	{ "GunTrade",			"Gun Trade",						GESS_TEAMS_OPTIONAL, true },
	{ "DrNoArmor",			"Dr. No Armor",						GESS_TEAMS_OPTIONAL, false },
	{ "ViewToAKill",		"A View to a Kill",					GESS_TEAMS_NEVER, false },
	{ "LivingDaylights",	"The Living Daylights",				GESS_TEAMS_OPTIONAL, false },
	{ "CaptureTheFlag",		"Capture the Key (teams)",			GESS_TEAMS_ALWAYS, false },
	{ "TournamentDM",		"Tournament Deathmatch (teams)",	GESS_TEAMS_ALWAYS, false },
};

// The weapon sets the Split Screen menu offers: the N64 GoldenEye's multiplayer weapon
// options, in its order, each with the GoldenEye: Source set that matches it (name as
// on the N64). Every other set in scripts/loadouts stays in the game's files, so online
// servers' rotation still has them; the menu just doesn't list them, and "Random" in a
// split screen match only picks from these (ge_ss_randomsets).
struct GESSN64Set_t
{
	const char *ident;	// The set in scripts/loadouts/weapon_sets_*.txt
	const char *name;	// The N64's name for it
};
static const GESSN64Set_t s_N64Sets[] =
{
	{ "slappers",			"Slappers Only" },
	{ "pistols",			"Pistols" },
	{ "throwing_knives",	"Throwing Knives" },
	{ "knife_arena",		"Hunting Knives" },
	{ "automatics",			"Automatics" },
	{ "power_weapons",		"Power Weapons" },
	{ "sniper_rifles",		"Sniper Rifles" },
	{ "grenades",			"Grenades" },
	{ "remote_mines",		"Remote Mines" },
	{ "grenade_launchers",	"Grenade Launchers" },
	{ "timed_mines",		"Timed Mines" },
	{ "proximity_mines",	"Proximity Mines" },
	{ "rockets",			"Rockets" },
	{ "lasers",				"Lasers" },
	{ "golden_guns",		"Golden Gun" },
};

// The Cheats page (see GESSCheatDef_t). Add new cheats at the end.
const GESSCheatDef_t g_GESSCheats[GESS_NUM_CHEATS] =
{
	{ "bighead", "Big Head", "Every character's head is drawn twice as big, and its hitbox grows with it.", "ge_cheat_bighead" },
	{ "paintball", "Paintball", "Shots leave splats of mixed paint colours on walls and props instead of bullet holes.", "ge_cheat_paintball" },
	{ "laptopgun", "Laptop Gun", "Everyone also spawns with one. RB throws it as a sentry gun; Use on yours takes it back.", "ge_cheat_laptopgun" },
	{ "lifedisplay", "Health Display", "Everyone always sees a small health and armour display in the corner of their screen.", "ge_cheat_lifedisplay" },
};

// The Cheats page's Jump height (ge_ss_jumpheight: how many times higher than normal)
const GESSChoice_t g_GESSJumpHeights[GESS_NUM_JUMPHEIGHTS] =
{
	{ "Normal", 1.0f },
	{ "High (twice as high)", 2.0f },
	{ "Moon (four times as high)", 4.0f },
};

// The Cheats page's Turbo mode: GoldenEye: Source's own online setting (ge_velocity),
// with the names its server info uses
const GESSChoice_t g_GESSTurboModes[GESS_NUM_TURBOMODES] =
{
	{ "Slow (0.7x speed)", 0.7f },
	{ "Normal", 1.0f },
	{ "Turbo (1.5x speed)", 1.5f },
	{ "Light speed (2x speed)", 2.0f },
};

static CGESplitScreenMatch s_GESSMatch;
CGESplitScreenMatch *GESSMatch() { return &s_GESSMatch; }

CGESplitScreenMatch::CGESplitScreenMatch()
{
	Q_strncpy( m_Settings.map, "ge_archives", sizeof( m_Settings.map ) );
	Q_strncpy( m_Settings.mode, "DeathMatch", sizeof( m_Settings.mode ) );
	Q_strncpy( m_Settings.weaponset, GESS_WEAPONSET_RANDOM, sizeof( m_Settings.weaponset ) );
	m_Settings.teams = false;
	m_Settings.jump = true;
	m_Settings.jumpheight = 0;
	m_Settings.turbo = GESS_TURBO_NORMAL;
	m_Settings.radar = true;
	m_Settings.aimassist = 0;
	for ( int i = 0; i < GESS_MAX_CHEATS; i++ )
		m_Settings.cheats[i] = false;
	m_Settings.wincondition = 0;
	m_Settings.timelimit = 10;
	m_Settings.killlimit = 20;
	m_Settings.perdisplay = 4;
	m_bPendingApply = false;
	m_bLoaded = false;
	m_flApplyTime = 0;
	m_iDefaultSetsEnd = 0;
	m_bMatchActive = false;
	m_bPregamePending = false;
	m_flDisconnectedSince = 0;
}

void CGESplitScreenMatch::Load()
{
	KeyValues *pKV = new KeyValues( "SplitScreenMatch" );
	if ( pKV->LoadFromFile( filesystem, GESS_MATCH_FILE, "MOD" ) )
	{
		Q_strncpy( m_Settings.map, pKV->GetString( "map", m_Settings.map ), sizeof( m_Settings.map ) );
		Q_strncpy( m_Settings.mode, pKV->GetString( "mode", m_Settings.mode ), sizeof( m_Settings.mode ) );
		Q_strncpy( m_Settings.weaponset, pKV->GetString( "weaponset", m_Settings.weaponset ), sizeof( m_Settings.weaponset ) );
		m_Settings.teams = pKV->GetBool( "teams", m_Settings.teams );
		m_Settings.jump = pKV->GetBool( "jump", m_Settings.jump );
		m_Settings.jumpheight = pKV->GetInt( "jumpheight", m_Settings.jumpheight );
		m_Settings.turbo = pKV->GetInt( "turbo", m_Settings.turbo );
		m_Settings.radar = pKV->GetBool( "radar", m_Settings.radar );
		m_Settings.aimassist = pKV->GetInt( "aimassist", m_Settings.aimassist );
		for ( int i = 0; i < GESS_NUM_CHEATS; i++ )
			m_Settings.cheats[i] = pKV->GetBool( VarArgs( "cheat_%s", g_GESSCheats[i].key ), m_Settings.cheats[i] );
		m_Settings.wincondition = pKV->GetInt( "wincondition", m_Settings.wincondition );
		m_Settings.timelimit = pKV->GetInt( "timelimit", m_Settings.timelimit );
		m_Settings.killlimit = pKV->GetInt( "killlimit", m_Settings.killlimit );
		m_Settings.perdisplay = pKV->GetInt( "perdisplay", m_Settings.perdisplay );
	}
	pKV->deleteThis();

	m_bLoaded = true;
	RefreshModes();
	RefreshWeaponSets();
	Validate();
}

void CGESplitScreenMatch::Save()
{
	Validate();

	KeyValues *pKV = new KeyValues( "SplitScreenMatch" );
	pKV->SetString( "map", m_Settings.map );
	pKV->SetString( "mode", m_Settings.mode );
	pKV->SetString( "weaponset", m_Settings.weaponset );
	pKV->SetBool( "teams", m_Settings.teams );
	pKV->SetBool( "jump", m_Settings.jump );
	pKV->SetInt( "jumpheight", m_Settings.jumpheight );
	pKV->SetInt( "turbo", m_Settings.turbo );
	pKV->SetBool( "radar", m_Settings.radar );
	pKV->SetInt( "aimassist", m_Settings.aimassist );
	for ( int i = 0; i < GESS_NUM_CHEATS; i++ )
		pKV->SetBool( VarArgs( "cheat_%s", g_GESSCheats[i].key ), m_Settings.cheats[i] );
	pKV->SetInt( "wincondition", m_Settings.wincondition );
	pKV->SetInt( "timelimit", m_Settings.timelimit );
	pKV->SetInt( "killlimit", m_Settings.killlimit );
	pKV->SetInt( "perdisplay", m_Settings.perdisplay );
	pKV->SaveToFile( filesystem, GESS_MATCH_FILE, "MOD" );
	pKV->deleteThis();
}

int CGESplitScreenMatch::FindMode( const char *ident ) const
{
	for ( int i = 0; i < m_Modes.Count(); i++ )
	{
		if ( !Q_stricmp( m_Modes[i].ident, ident ) )
			return i;
	}
	return -1;
}

void CGESplitScreenMatch::RefreshModes()
{
	m_Modes.RemoveAll();

	// Which scenario files are installed
	CUtlVector<CUtlString> files;
	FileFindHandle_t findHandle;
	const char *pFilename = filesystem->FindFirstEx( GESS_MATCH_PYDIR, "MOD", &findHandle );
	while ( pFilename )
	{
		if ( !Q_stristr( pFilename, "__init__" ) )
		{
			char base[32];
			Q_FileBase( pFilename, base, sizeof( base ) );
			files.AddToTail( CUtlString( base ) );
		}
		pFilename = filesystem->FindNext( findHandle );
	}
	filesystem->FindClose( findHandle );

	// Known modes first, in a sensible order. If no scenario files were found
	// (e.g. packed in a VPK), offer all of the known ones anyway.
	for ( int i = 0; i < ARRAYSIZE( s_KnownModes ); i++ )
	{
		bool bInstalled = files.Count() == 0;
		for ( int f = 0; f < files.Count() && !bInstalled; f++ )
			bInstalled = !Q_stricmp( files[f].Get(), s_KnownModes[i].ident );

		if ( bInstalled )
			m_Modes.AddToTail( s_KnownModes[i] );
	}

	// Custom scenarios
	for ( int f = 0; f < files.Count(); f++ )
	{
		if ( FindMode( files[f].Get() ) >= 0 )
			continue;

		GESSGameMode_t mode;
		Q_strncpy( mode.ident, files[f].Get(), sizeof( mode.ident ) );
		Q_strncpy( mode.name, files[f].Get(), sizeof( mode.name ) );
		mode.teams = GESS_TEAMS_OPTIONAL;
		mode.ownWeapons = false;
		m_Modes.AddToTail( mode );
	}
}

// Reads the weapon set files the same way the server's loadout manager does
class CGESSWeaponSetParser : public CScriptParser
{
public:
	CGESSWeaponSetParser( CGESplitScreenMatch *pMatch ) : m_pMatch( pMatch ) {}

protected:
	virtual void Parse( KeyValues *pKeyValuesData, const char *szFileWithoutEXT )
	{
		// Each file holds groups of sets; groups ending in _mhide are hidden from menus
		const char *group = pKeyValuesData->GetName();
		if ( Q_strstr( group, "_mhide" ) )
			return;

		const bool bDefault = !Q_stricmp( group, "Default Sets" );
		for ( KeyValues *pSet = pKeyValuesData->GetFirstSubKey(); pSet; pSet = pSet->GetNextKey() )
		{
			const char *ident = pSet->GetName();
			if ( Q_strstr( ident, " " ) || Q_strstr( ident, "," ) )
				continue;
			m_pMatch->AddWeaponSet( ident, pSet->GetString( "print_name", ident ), bDefault );
		}
	}

private:
	CGESplitScreenMatch *m_pMatch;
};

void CGESplitScreenMatch::AddWeaponSet( const char *ident, const char *name, bool bDefaultGroup )
{
	GESSWeaponSet_t set;
	Q_strncpy( set.ident, ident, sizeof( set.ident ) );
	Q_strncpy( set.name, name, sizeof( set.name ) );
	set.header = false;

	// A custom set with the same name replaces the default one
	const int existing = FindWeaponSet( ident );
	if ( existing > 0 )
	{
		m_WeaponSets[existing] = set;
		return;
	}

	// Default sets are listed before custom ones
	if ( bDefaultGroup )
		m_WeaponSets.InsertBefore( m_iDefaultSetsEnd++, set );
	else
		m_WeaponSets.AddToTail( set );
}

int CGESplitScreenMatch::FindWeaponSet( const char *ident ) const
{
	for ( int i = 0; i < m_WeaponSets.Count(); i++ )
	{
		if ( !m_WeaponSets[i].header && !Q_stricmp( m_WeaponSets[i].ident, ident ) )
			return i;
	}
	return -1;
}

void CGESplitScreenMatch::RefreshWeaponSets()
{
	m_WeaponSets.RemoveAll();

	GESSWeaponSet_t random;
	Q_strncpy( random.ident, GESS_WEAPONSET_RANDOM, sizeof( random.ident ) );
	Q_strncpy( random.name, "Random (a new set each round)", sizeof( random.name ) );
	random.header = false;
	m_WeaponSets.AddToTail( random );
	m_iDefaultSetsEnd = 1;

	// Every set in the files (as the server reads them)...
	CGESSWeaponSetParser parser( this );
	parser.InitParser( "scripts/loadouts/weapon_sets_default.X" );
	parser.SetHasBeenParsed( false );
	parser.InitParser( "scripts/loadouts/weapon_sets_custom*.X" );

	// ...then only the N64's, in its order, under their header
	CUtlVector<GESSWeaponSet_t> found;
	found.AddVectorToTail( m_WeaponSets );
	m_WeaponSets.RemoveAll();
	m_WeaponSets.AddToTail( random );

	GESSWeaponSet_t header;
	header.ident[0] = '\0';
	Q_strncpy( header.name, "-- GoldenEye 007 --", sizeof( header.name ) );
	header.header = true;
	m_WeaponSets.AddToTail( header );

	for ( int n = 0; n < ARRAYSIZE( s_N64Sets ); n++ )
	{
		for ( int i = 1; i < found.Count(); i++ )
		{
			if ( Q_stricmp( found[i].ident, s_N64Sets[n].ident ) )
				continue;
			GESSWeaponSet_t set = found[i];
			Q_strncpy( set.name, s_N64Sets[n].name, sizeof( set.name ) );
			m_WeaponSets.AddToTail( set );
			break;
		}
	}

	// Half-Life 2's, once they're imported (their own file's order); until then, the import
	if ( GE_HL2WeaponsAvailable() && GEHL2DM_WeaponsImported() )
	{
		Q_strncpy( header.name, "-- Half-Life 2 --", sizeof( header.name ) );
		m_WeaponSets.AddToTail( header );
		for ( int i = 1; i < found.Count(); i++ )
		{
			if ( !Q_strnicmp( found[i].ident, GEHL2DM_WEAPONSET_PREFIX, Q_strlen( GEHL2DM_WEAPONSET_PREFIX ) ) )
				m_WeaponSets.AddToTail( found[i] );
		}
	}
	else
	{
		GESSWeaponSet_t import;
		Q_strncpy( import.ident, GESS_WEAPONSET_IMPORT, sizeof( import.ident ) );
		Q_strncpy( import.name, "Import Half-Life 2 weapons...", sizeof( import.name ) );
		import.header = false;
		m_WeaponSets.AddToTail( import );
	}
	m_iDefaultSetsEnd = m_WeaponSets.Count();
}

void CGESplitScreenMatch::RefreshMaps( CUtlVector<CUtlString> &maps ) const
{
	maps.RemoveAll();

	FileFindHandle_t findHandle;
	const char *pFilename = filesystem->FindFirstEx( "maps/*.bsp", "MOD", &findHandle );
	while ( pFilename )
	{
		// Skip the transition map, it's not a real level
		if ( Q_stricmp( pFilename, "ge_transition.bsp" ) )
		{
			char base[64];
			Q_FileBase( pFilename, base, sizeof( base ) );
			maps.AddToTail( CUtlString( base ) );
		}
		pFilename = filesystem->FindNext( findHandle );
	}
	filesystem->FindClose( findHandle );

	// Maps imported from the player's own Half-Life 2: Deathmatch, after GoldenEye's
	CUtlVector<CUtlString> hl2dm;
	GEHL2DM_GetMaps( hl2dm );
	for ( int i = 0; i < hl2dm.Count(); i++ )
	{
		bool bHave = false;
		for ( int k = 0; k < maps.Count() && !bHave; k++ )
			bHave = !Q_stricmp( maps[k].Get(), hl2dm[i].Get() );
		if ( !bHave )
			maps.AddToTail( hl2dm[i] );
	}
}

void CGESplitScreenMatch::Validate()
{
	m_Settings.wincondition = clamp( m_Settings.wincondition, 0, 2 );
	m_Settings.aimassist = clamp( m_Settings.aimassist, 0, 3 );
	m_Settings.jumpheight = clamp( m_Settings.jumpheight, 0, GESS_NUM_JUMPHEIGHTS - 1 );
	m_Settings.turbo = clamp( m_Settings.turbo, 0, GESS_NUM_TURBOMODES - 1 );
	m_Settings.timelimit = clamp( m_Settings.timelimit, 0, GESS_MATCH_TIME_MAX );
	m_Settings.killlimit = clamp( m_Settings.killlimit, 1, GESS_MATCH_KILLS_MAX );
	m_Settings.perdisplay = clamp( m_Settings.perdisplay, 1, GES_SS_MAX_PLAYERS );

	// Only "first to N kills" can go without a time limit, everything else needs one to end
	if ( m_Settings.wincondition != 1 && m_Settings.timelimit < 1 )
		m_Settings.timelimit = 10;

	if ( m_WeaponSets.Count() > 0 && ( FindWeaponSet( m_Settings.weaponset ) < 0 || !Q_stricmp( m_Settings.weaponset, GESS_WEAPONSET_IMPORT ) ) )
		Q_strncpy( m_Settings.weaponset, GESS_WEAPONSET_RANDOM, sizeof( m_Settings.weaponset ) );

	int mode = FindMode( m_Settings.mode );
	if ( mode < 0 && m_Modes.Count() > 0 )
	{
		mode = 0;
		Q_strncpy( m_Settings.mode, m_Modes[0].ident, sizeof( m_Settings.mode ) );
	}

	if ( mode >= 0 )
	{
		// Teams come from the mode: the "(teams)" modes are team games, the rest aren't
		m_Settings.teams = m_Modes[mode].teams == GESS_TEAMS_ALWAYS;
	}
}

// cfg/ges_splitscreen_settings.txt: read each time a match's settings are applied,
// so an edit takes effect from the next match or map. Written with the defaults
// when it's missing.
static void GESS_ApplySettingsFile()
{
	KeyValues *pKV = new KeyValues( "SplitScreenSettings" );
	if ( !pKV->LoadFromFile( filesystem, GESS_SETTINGS_FILE, "MOD" ) )
	{
		pKV->SetFloat( "respawn_delay", GESS_DEFAULT_RESPAWN_DELAY );
		pKV->SaveToFile( filesystem, GESS_SETTINGS_FILE, "MOD" );
	}

	// Seconds dead before "Press FIRE to respawn" shows and the player can respawn
	const float flDelay = clamp( pKV->GetFloat( "respawn_delay", GESS_DEFAULT_RESPAWN_DELAY ), 0.0f, 60.0f );
	engine->ClientCmd_Unrestricted( VarArgs( "ge_respawndelay %g\n", flDelay ) );

	pKV->deleteThis();
}

void CGESplitScreenMatch::ApplyCvars( bool bMode )
{
	GESS_ApplySettingsFile();

	if ( bMode )
	{
		// Keep this mode for the whole session instead of rotating scenarios
		engine->ClientCmd_Unrestricted( "ge_gameplay_mode 0\n" );
		engine->ClientCmd_Unrestricted( VarArgs( "ge_gameplay \"%s\"\n", m_Settings.mode ) );
	}

	// Which weapons are on the map (a mode with its own weapons ignores this).
	// Set again after loading too, in case a map or mode config picked another set.
	// "Random" only picks among GoldenEye's sets in the menu (the N64's)
	char randomSets[1024] = "";
	for ( int i = 0; i < m_WeaponSets.Count(); i++ )
	{
		const GESSWeaponSet_t &set = m_WeaponSets[i];
		if ( set.header || !Q_stricmp( set.ident, GESS_WEAPONSET_RANDOM ) || !Q_stricmp( set.ident, GESS_WEAPONSET_IMPORT )
			|| !Q_strnicmp( set.ident, GEHL2DM_WEAPONSET_PREFIX, Q_strlen( GEHL2DM_WEAPONSET_PREFIX ) ) )
			continue;
		if ( randomSets[0] )
			Q_strncat( randomSets, ",", sizeof( randomSets ) );
		Q_strncat( randomSets, set.ident, sizeof( randomSets ) );
	}
	engine->ClientCmd_Unrestricted( VarArgs( GESS_RANDOMSETS_CVAR " \"%s\"\n", randomSets ) );
	engine->ClientCmd_Unrestricted( VarArgs( "ge_weaponset \"%s\"\n", m_Settings.weaponset ) );

	// Teams are what the players picked, not decided by the player count
	engine->ClientCmd_Unrestricted( "ge_autoautoteam 0\n" );
	engine->ClientCmd_Unrestricted( "ge_autoteam 0\n" );
	engine->ClientCmd_Unrestricted( VarArgs( "ge_teamplay %d\n", m_Settings.teams ? 1 : 0 ) );

	// One round lasting the whole match, so the time limit is the match length
	engine->ClientCmd_Unrestricted( "ge_roundcount 0\n" );
	engine->ClientCmd_Unrestricted( "ge_roundtime 0\n" );
	engine->ClientCmd_Unrestricted( VarArgs( "mp_timelimit %d\n", m_Settings.timelimit ) );

	engine->ClientCmd_Unrestricted( VarArgs( "ge_wincondition %d\n", m_Settings.wincondition ) );
	engine->ClientCmd_Unrestricted( VarArgs( "ge_killlimit %d\n", m_Settings.wincondition == 1 ? m_Settings.killlimit : 0 ) );

	// Jumping on or off, for everyone: it's the server's movement rule, so the
	// guests obey it too
	engine->ClientCmd_Unrestricted( VarArgs( "ge_allowjump %d\n", m_Settings.jump ? 1 : 0 ) );
	// How high (the Cheats page's Jump height)
	engine->ClientCmd_Unrestricted( VarArgs( "ge_ss_jumpheight %g\n", g_GESSJumpHeights[m_Settings.jumpheight].value ) );
	// Turbo mode (the Cheats page): everyone's running speed, GoldenEye: Source's online setting
	engine->ClientCmd_Unrestricted( VarArgs( "ge_velocity %g\n", g_GESSTurboModes[m_Settings.turbo].value ) );

	// The radar, for everyone (the server's setting; a game mode can still force it on)
	engine->ClientCmd_Unrestricted( VarArgs( "ge_allowradar %d\n", m_Settings.radar ? 1 : 0 ) );	// Aim assist for the players on controllers (split screen only; keyboard and mouse never get it)
	engine->ClientCmd_Unrestricted( VarArgs( "ge_ss_aimassist %d\n", m_Settings.aimassist ) );
	// Cheats (the Cheats page), for everyone
	for ( int i = 0; i < GESS_NUM_CHEATS; i++ )
		engine->ClientCmd_Unrestricted( VarArgs( "%s %d\n", g_GESSCheats[i].cvar, m_Settings.cheats[i] ? 1 : 0 ) );
}

void CGESplitScreenMatch::Start()
{
	if ( !m_bLoaded )
		Load();

	Validate();
	Save();

	// Room for all the local players. maxplayers can only change while no
	// server is running; when already in a game the current value is kept.
	engine->ClientCmd_Unrestricted( VarArgs( "maxplayers %d\n", GESS_MATCH_MAXPLAYERS ) );
	ApplyCvars( true );
	engine->ClientCmd_Unrestricted( VarArgs( "map \"%s\"\n", m_Settings.map ) );

	m_bPendingApply = true;
	m_flApplyTime = 0;

	// From here on GoldenEye's own team / character menus are replaced by the
	// players' profiles, even before anyone else joins
	m_bMatchActive = true;
	m_bPregamePending = true;
	m_flDisconnectedSince = 0;
}

void CGESplitScreenMatch::OnLevelInit()
{
	// The scenario's own config runs while the map loads and may change the
	// limits, so set ours again now that we're in. Only for a match we started.
	// Joined someone else's server: that's online play, not our match
	INetChannelInfo *pNet = engine->GetNetChannelInfo();
	if ( m_bMatchActive && pNet && !pNet->IsLoopback() )
	{
		m_bMatchActive = false;
		m_bPendingApply = false;
	}

	// (Every map of the match, not just the first: Play Again and the next map
	// run the mode's config again too)
	if ( m_bPendingApply || m_bMatchActive )
	{
		m_bPendingApply = true;
		m_flApplyTime = gpGlobals->realtime + 1.0f;
	}
}

void CGESplitScreenMatch::Update()
{
	// The match is over once we're back in the menus (not just loading the next map)
	if ( m_bMatchActive )
	{
		if ( engine->IsConnected() || engine->IsDrawingLoadingImage() )
		{
			m_flDisconnectedSince = 0;
		}
		else if ( m_flDisconnectedSince <= 0 )
		{
			m_flDisconnectedSince = Plat_FloatTime();
		}
		else if ( Plat_FloatTime() - m_flDisconnectedSince > 3.0 )
		{
			m_bMatchActive = false;
			m_bPendingApply = false;
			m_flDisconnectedSince = 0;
			// Back to the game's own random rotation for anything hosted later
			engine->ClientCmd_Unrestricted( GESS_RANDOMSETS_CVAR " \"\"\n" );
		}
	}
	if ( !m_bPendingApply || m_flApplyTime <= 0 || gpGlobals->realtime < m_flApplyTime )
		return;

	m_bPendingApply = false;
	m_flApplyTime = 0;
	ApplyCvars( false );
}

CON_COMMAND( ges_splitscreen_match_start, "Start a split screen match with the saved match settings" )
{
	GESSMatch()->Start();
}
