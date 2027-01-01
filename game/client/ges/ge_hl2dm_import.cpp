///////////// Copyright 2026 GoldenEye: Source. All rights reserved. /////////////
//
//   Project     : Client (GES)
//   File        : ge_hl2dm_import.cpp
//   Description :
//      see ge_hl2dm_import.h
//
////////////////////////////////////////////////////////////////////////////
#include "cbase.h"
#include "ge_hl2dm_import.h"
#include "filesystem.h"
#include "KeyValues.h"
#include "igamesystem.h"
#include <vgui/ISystem.h>
#include <vgui_controls/Controls.h>
#include "ge_character_data.h"
#include "ge_shareddefs.h"
#include "ge_hl2weapons.h"
#include "utlbuffer.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#define GE_HL2DM_MANIFEST		"cfg/ges_hl2dm_import.txt"
#define GE_HL2DM_APPID			"320"
#define GE_HL2DM_FOLDER			"Half-Life 2 Deathmatch"
#define GE_HL2DM_PATHID			"HL2DM"		// Only HL2DM's own files (map listing)

static ConVar ge_hl2dm_path( "ge_hl2dm_path", "", FCVAR_ARCHIVE, "Half-Life 2: Deathmatch's install folder (the one with hl2mp in it). Empty: found through Steam." );

//-----------------------------------------------------------------------------
// Manifest: cfg/ges_hl2dm_import.txt
//   "HL2DMImport" { "path" "<install>" "characters" "1" "maps" "1" "weapons" "1" }
//-----------------------------------------------------------------------------
static KeyValues *s_pManifest = NULL;

static KeyValues *Manifest()
{
	if ( !s_pManifest )
	{
		s_pManifest = new KeyValues( "HL2DMImport" );
		s_pManifest->LoadFromFile( filesystem, GE_HL2DM_MANIFEST, "MOD" );
	}
	return s_pManifest;
}

static void SaveManifest()
{
	Manifest()->SaveToFile( filesystem, GE_HL2DM_MANIFEST, "MOD" );
}

bool GEHL2DM_CharactersImported()	{ return Manifest()->GetInt( "characters" ) != 0; }
bool GEHL2DM_MapsImported()			{ return Manifest()->GetInt( "maps" ) != 0; }
bool GEHL2DM_WeaponsImported()		{ return Manifest()->GetInt( "weapons" ) != 0; }

//-----------------------------------------------------------------------------
// Finding the install
//-----------------------------------------------------------------------------
static void StripTrailingSlash( char *path )
{
	int len = Q_strlen( path );
	while ( len > 0 && ( path[len - 1] == '\\' || path[len - 1] == '/' ) )
		path[--len] = '\0';
}

static bool IsInstall( const char *dir )
{
	if ( !dir || !dir[0] )
		return false;
	char test[MAX_PATH];
	Q_snprintf( test, sizeof( test ), "%s/hl2mp/gameinfo.txt", dir );
	Q_FixSlashes( test );
	return filesystem->FileExists( test );
}

// <library>/steamapps/common/<HL2DM's folder> (from its appmanifest when there is one)
static bool TryLibrary( const char *library, char *out, int len )
{
	char lib[MAX_PATH];
	Q_strncpy( lib, library, sizeof( lib ) );
	StripTrailingSlash( lib );

	char folder[MAX_PATH] = GE_HL2DM_FOLDER;
	char acf[MAX_PATH];
	Q_snprintf( acf, sizeof( acf ), "%s/steamapps/appmanifest_" GE_HL2DM_APPID ".acf", lib );
	Q_FixSlashes( acf );
	KeyValues *pApp = new KeyValues( "AppState" );
	if ( pApp->LoadFromFile( filesystem, acf ) && pApp->GetString( "installdir" )[0] )
		Q_strncpy( folder, pApp->GetString( "installdir" ), sizeof( folder ) );
	pApp->deleteThis();

	char dir[MAX_PATH];
	Q_snprintf( dir, sizeof( dir ), "%s/steamapps/common/%s", lib, folder );
	Q_FixSlashes( dir );
	if ( !IsInstall( dir ) )
		return false;
	Q_strncpy( out, dir, len );
	return true;
}

// Every library listed in <steam>/steamapps/libraryfolders.vdf
static bool TrySteamLibraries( const char *steamRoot, char *out, int len )
{
	if ( TryLibrary( steamRoot, out, len ) )
		return true;

	char vdf[MAX_PATH];
	Q_snprintf( vdf, sizeof( vdf ), "%s/steamapps/libraryfolders.vdf", steamRoot );
	Q_FixSlashes( vdf );
	KeyValues *pLibs = new KeyValues( "libraryfolders" );
	bool bFound = false;
	if ( pLibs->LoadFromFile( filesystem, vdf ) )
	{
		for ( KeyValues *pLib = pLibs->GetFirstSubKey(); pLib && !bFound; pLib = pLib->GetNextKey() )
		{
			// New format: "0" { "path" "D:\\SteamLibrary" ... }; old format: "1" "D:\\SteamLibrary"
			const char *path = pLib->GetFirstSubKey() ? pLib->GetString( "path" ) : pLib->GetString();
			if ( path && path[0] )
				bFound = TryLibrary( path, out, len );
		}
	}
	pLibs->deleteThis();
	return bFound;
}

bool GEHL2DM_FindInstall( char *out, int len )
{
	// Set by hand
	if ( IsInstall( ge_hl2dm_path.GetString() ) )
	{
		Q_strncpy( out, ge_hl2dm_path.GetString(), len );
		return true;
	}

	// Where it was last time
	if ( IsInstall( Manifest()->GetString( "path" ) ) )
	{
		Q_strncpy( out, Manifest()->GetString( "path" ), len );
		return true;
	}

	// The Steam library the game itself runs from (Source SDK Base 2013 Multiplayer):
	// <library>/steamapps/common/<base> -> <library>
	char base[MAX_PATH * 4] = "";
	filesystem->GetSearchPath( "BASE_PATH", false, base, sizeof( base ) );
	char *semi = strchr( base, ';' );
	if ( semi )
		*semi = '\0';
	StripTrailingSlash( base );
	if ( base[0] )
	{
		char lib[MAX_PATH];
		Q_strncpy( lib, base, sizeof( lib ) );
		for ( int up = 0; up < 3; up++ )
		{
			char *slash = strrchr( lib, '\\' );
			char *slash2 = strrchr( lib, '/' );
			if ( slash2 > slash )
				slash = slash2;
			if ( !slash )
				break;
			*slash = '\0';
		}
		if ( TrySteamLibraries( lib, out, len ) )
			return true;
	}

	// Steam's own folder and every library it knows
	char steam[MAX_PATH] = "";
	if ( vgui::system() && vgui::system()->GetRegistryString( "HKEY_CURRENT_USER\\Software\\Valve\\Steam\\SteamPath", steam, sizeof( steam ) ) && steam[0] )
	{
		Q_FixSlashes( steam );
		if ( TrySteamLibraries( steam, out, len ) )
			return true;
	}

	return false;
}

//-----------------------------------------------------------------------------
// Mounting
//-----------------------------------------------------------------------------
static bool s_bMounted = false;
static bool s_bPackFirst = false;

// The HL2 weapons need HL2DM's own versions of some models that Source SDK Base has too:
// only those have the hand bone that puts them in a player's hand. So HL2DM's pack goes
// ahead of the Base's packs. The folders (the mod's own, and the Base's hl2 with its sound
// scripts) go ahead of it again: without them HL2DM's scripts would replace the Base's.
static void MountPackFirst( const char *pack )
{
	if ( s_bPackFirst )
		return;
	s_bPackFirst = true;

	char paths[8192] = "";
	filesystem->GetSearchPath( "GAME", false, paths, sizeof( paths ) );

	// (it's at the end already when characters or maps were imported earlier)
	if ( s_bMounted )
		filesystem->RemoveSearchPath( pack, "GAME" );
	filesystem->AddSearchPath( pack, "GAME", PATH_ADD_TO_HEAD );

	// Last one first, each to the head: they end up in the order they had
	CUtlVector<char*, CUtlMemory<char*, int> > list;
	V_SplitString( paths, ";", list );
	for ( int i = list.Count() - 1; i >= 0; i-- )
	{
		char dir[MAX_PATH];
		Q_strncpy( dir, list[i], sizeof( dir ) );
		Q_FixSlashes( dir );
		StripTrailingSlash( dir );
		// Not packs, and not HL2DM's own folder: that stays last
		if ( !dir[0] || Q_stristr( dir, ".vpk" ) || Q_stristr( dir, ".bsp" ) || !Q_stricmp( V_UnqualifiedFileName( dir ), "hl2mp" ) )
			continue;
		filesystem->AddSearchPath( dir, "GAME", PATH_ADD_TO_HEAD );
	}
	list.PurgeAndDeleteElements();
}

bool GEHL2DM_Mount()
{
	if ( s_bMounted )
		return true;

	char dir[MAX_PATH];
	if ( !GEHL2DM_FindInstall( dir, sizeof( dir ) ) )
		return false;

	// After the game's own paths, so GoldenEye's files always win. The pack holds
	// the map thumbnails; the folder holds the maps, their materials and models.
	char path[MAX_PATH];
	Q_snprintf( path, sizeof( path ), "%s/hl2mp/hl2mp_pak.vpk", dir );
	Q_FixSlashes( path );
	if ( GEHL2DM_WeaponsImported() )
		MountPackFirst( path );
	else
		filesystem->AddSearchPath( path, "GAME", PATH_ADD_TO_TAIL );

	Q_snprintf( path, sizeof( path ), "%s/hl2mp", dir );
	Q_FixSlashes( path );
	filesystem->AddSearchPath( path, "GAME", PATH_ADD_TO_TAIL );
	filesystem->AddSearchPath( path, GE_HL2DM_PATHID, PATH_ADD_TO_TAIL );

	s_bMounted = true;
	if ( Q_stricmp( Manifest()->GetString( "path" ), dir ) )
	{
		Manifest()->SetString( "path", dir );
		SaveManifest();
	}
	DevMsg( "Mounted Half-Life 2: Deathmatch from %s\n", dir );
	return true;
}

// Mount at start up when something was imported before
class CGEHL2DMMounter : public CAutoGameSystem
{
public:
	CGEHL2DMMounter() : CAutoGameSystem( "CGEHL2DMMounter" ) { }

	virtual void PostInit()
	{
		if ( ( GEHL2DM_CharactersImported() || GEHL2DM_MapsImported() || GEHL2DM_WeaponsImported() ) && !GEHL2DM_Mount() )
			Warning( "Half-Life 2: Deathmatch content was imported but HL2DM can't be found now; its maps, characters and weapons are unavailable.\n" );
	}
};
static CGEHL2DMMounter s_HL2DMMounter;

static const char *NotInstalledMsg()
{
	return "Half-Life 2: Deathmatch isn't installed. Install it from your Steam library, then try again.";
}

//-----------------------------------------------------------------------------
// Characters
//-----------------------------------------------------------------------------
struct GEHL2DMChar_t
{
	const char *ident;		// hl2dm_<...>
	const char *name;
	const char *model;
	bool bCombine;
	bool bFemale;
};

// HL2DM's player models (its cl_playermodel choices)
static const GEHL2DMChar_t s_HL2DMChars[] =
{
	{ "hl2dm_combine",		"Combine Soldier",	"models/combine_soldier.mdl",				true,	false },
	{ "hl2dm_combine_guard","Prison Guard",		"models/combine_soldier_prisonguard.mdl",	true,	false },
	{ "hl2dm_combine_elite","Combine Elite",	"models/combine_super_soldier.mdl",			true,	false },
	{ "hl2dm_metrocop",		"Metrocop",			"models/police.mdl",						true,	false },
	{ "hl2dm_rebel_m01",	"Rebel Van",		"models/humans/group03/male_01.mdl",		false,	false },
	{ "hl2dm_rebel_m02",	"Rebel Ted",		"models/humans/group03/male_02.mdl",		false,	false },
	{ "hl2dm_rebel_m03",	"Rebel Joe",		"models/humans/group03/male_03.mdl",		false,	false },
	{ "hl2dm_rebel_m04",	"Rebel Eric",		"models/humans/group03/male_04.mdl",		false,	false },
	{ "hl2dm_rebel_m05",	"Rebel Art",		"models/humans/group03/male_05.mdl",		false,	false },
	{ "hl2dm_rebel_m06",	"Rebel Sandro",		"models/humans/group03/male_06.mdl",		false,	false },
	{ "hl2dm_rebel_m07",	"Rebel Mike",		"models/humans/group03/male_07.mdl",		false,	false },
	{ "hl2dm_rebel_m08",	"Rebel Vance",		"models/humans/group03/male_08.mdl",		false,	false },
	{ "hl2dm_rebel_m09",	"Rebel Erdim",		"models/humans/group03/male_09.mdl",		false,	false },
	{ "hl2dm_rebel_f01",	"Rebel Joey",		"models/humans/group03/female_01.mdl",		false,	true },
	{ "hl2dm_rebel_f02",	"Rebel Kanisha",	"models/humans/group03/female_02.mdl",		false,	true },
	{ "hl2dm_rebel_f03",	"Rebel Kim",		"models/humans/group03/female_03.mdl",		false,	true },
	{ "hl2dm_rebel_f04",	"Rebel Chau",		"models/humans/group03/female_04.mdl",		false,	true },
	{ "hl2dm_rebel_f06",	"Rebel Naomi",		"models/humans/group03/female_06.mdl",		false,	true },
	{ "hl2dm_rebel_f07",	"Rebel Lakeetra",	"models/humans/group03/female_07.mdl",		false,	true },
};

// The GoldenEye body an imported character plays (animations, hit boxes, first
// person arms). Same skeleton names, so the HL2DM model follows it.
static const char *BodyModel( bool bFemale )
{
	static const char *s_Male[] = { "models/players/russian_army/russsold_jon.mdl", "models/players/russian_army/russinfant_cy.mdl" };
	static const char *s_Female[] = { "models/players/female_scientist/female_scientist.mdl" };
	const char **list = bFemale ? s_Female : s_Male;
	const int count = bFemale ? ARRAYSIZE( s_Female ) : ARRAYSIZE( s_Male );
	for ( int i = 0; i < count; i++ )
	{
		if ( filesystem->FileExists( list[i], "GAME" ) )
			return list[i];
	}

	// Any GoldenEye character's body
	for ( int i = 0; i < GECharacters()->Count(); i++ )
	{
		const CGECharData *pChar = GECharacters()->Get( i );
		if ( pChar && !pChar->bHL2DM && pChar->m_pSkins.Count() > 0 && pChar->m_pSkins[0]->szModel[0] && !pChar->m_pSkins[0]->szOverlayModel[0] )
			return pChar->m_pSkins[0]->szModel;
	}
	return NULL;
}

bool GEHL2DM_ImportCharacters( char *msg, int len )
{
	if ( !GEHL2DM_Mount() )
	{
		Q_strncpy( msg, NotInstalledMsg(), len );
		return false;
	}

	GECharacters_EnsureParsed();
	filesystem->CreateDirHierarchy( "scripts/character", "MOD" );

	int made = 0;
	for ( int i = 0; i < ARRAYSIZE( s_HL2DMChars ); i++ )
	{
		const GEHL2DMChar_t &c = s_HL2DMChars[i];
		if ( !filesystem->FileExists( c.model, "GAME" ) )
			continue;
		const char *body = BodyModel( c.bFemale );
		if ( !body )
			continue;

		KeyValues *pKV = new KeyValues( c.ident );
		pKV->SetString( "printname", c.name );
		pKV->SetString( "shortname", c.name );
		pKV->SetString( "team", c.bCombine ? "Janus" : "MI6" );
		pKV->SetString( "gender", c.bFemale ? "f" : "m" );
		pKV->SetInt( "weight", 1 );
		pKV->SetString( "bio", c.bCombine ? "From Half-Life 2: Deathmatch, imported from your own copy. Fights for the Combine (Janus in team games)."
			: "From Half-Life 2: Deathmatch, imported from your own copy. Fights for the Resistance (MI6 in team games)." );
		KeyValues *pSkin = pKV->FindKey( "skins", true )->FindKey( "default", true );
		pSkin->SetString( "model", body );
		pSkin->SetString( "overlaymodel", c.model );
		pSkin->SetInt( "worldmodelskin", 0 );
		pSkin->SetInt( "viewmodelskin", 0 );
		// HL2DM's picture of this model (its multiplayer options), from its install
		char portrait[MAX_PATH], test[MAX_PATH];
		V_StripExtension( c.model + 7, portrait, sizeof( portrait ) );	// past "models/"
		Q_snprintf( test, sizeof( test ), "materials/vgui/playermodels/%s.vmt", portrait );
		if ( filesystem->FileExists( test, "GAME" ) )
			pKV->SetString( "portrait", VarArgs( "playermodels/%s", portrait ) );

		char path[MAX_PATH];
		Q_snprintf( path, sizeof( path ), "scripts/character/%s.txt", c.ident );
		if ( pKV->SaveToFile( filesystem, path, "MOD" ) )
			made++;
		pKV->deleteThis();
	}

	if ( made == 0 )
	{
		Q_strncpy( msg, "Half-Life 2: Deathmatch was found, but its player models couldn't be read.", len );
		return false;
	}

	GECharacters_LoadImported();
	Manifest()->SetInt( "characters", 1 );
	SaveManifest();
	Q_snprintf( msg, len, "Imported %d Half-Life 2: Deathmatch characters.", made );
	return true;
}

//-----------------------------------------------------------------------------
// Weapons
//-----------------------------------------------------------------------------
struct GEHL2Weapon_t
{
	int id;
	const char *view, *world;	// HL2's models, in models/weapons
	int bucket;
	const char *icon;			// GoldenEye's nearest HUD icon (sprites/hud/weaponicons), or none
	const char *ammoicon;		// sprites/hud/ammoicons/ammo_<...>, or none
	const char *rest;			// The rest of its script: GoldenEye's balance, HL2's magazines, and
								// the names of HL2's sounds (scripts/game_sounds_weapons.txt)
};

static const GEHL2Weapon_t s_HL2Weapons[] =
{
	{ WEAPON_HL2_CROWBAR, "v_crowbar", "w_crowbar", 0, "knife", "",
		"\"ITEM_FLAG_SELECTONEMPTY\" \"0\" \"ITEM_FLAG_DOHITLOCATIONDMG\" \"1\" \"MeleeWeapon\" \"1\" "
		"\"weight\" \"1\" \"Damage\" \"90\" \"Damage_Cap\" \"320\" \"rof\" \"0.5\" \"c_rof\" \"0.5\" "
		"HitBoxData { \"Head\" \"1\" \"Chest\" \"0.75\" \"Stomach\" \"0.75\" \"LeftArm\" \"0.75\" \"RightArm\" \"0.75\" \"LeftLeg\" \"0.5\" \"RightLeg\" \"0.5\" } "
		"Kickback { \"x_min\" \"-1\" \"x_max\" \"0\" \"y_min\" \"0\" \"y_max\" \"0.5\" \"z_min\" \"0\" \"z_max\" \"0\" } "
		"SoundData { \"single_shot\" \"Weapon_Crowbar.Single\" \"melee_hit\" \"Weapon_Crowbar.Melee_Hit\" \"melee_hit_world\" \"Weapon_Crowbar.Melee_HitWorld\" } " },
	{ WEAPON_HL2_STUNSTICK, "v_stunstick", "w_stunbaton", 0, "knife", "",
		"\"ITEM_FLAG_SELECTONEMPTY\" \"0\" \"ITEM_FLAG_DOHITLOCATIONDMG\" \"1\" \"MeleeWeapon\" \"1\" "
		"\"weight\" \"2\" \"Damage\" \"140\" \"Damage_Cap\" \"320\" \"rof\" \"0.85\" \"c_rof\" \"0.85\" "
		"HitBoxData { \"Head\" \"1\" \"Chest\" \"0.75\" \"Stomach\" \"0.75\" \"LeftArm\" \"0.75\" \"RightArm\" \"0.75\" \"LeftLeg\" \"0.5\" \"RightLeg\" \"0.5\" } "
		"Kickback { \"x_min\" \"-1\" \"x_max\" \"0\" \"y_min\" \"0\" \"y_max\" \"0.5\" \"z_min\" \"0\" \"z_max\" \"0\" } "
		"SoundData { \"single_shot\" \"Weapon_StunStick.Swing\" \"melee_miss\" \"Weapon_StunStick.Melee_Miss\" \"melee_hit\" \"Weapon_StunStick.Melee_Hit\" \"melee_hit_world\" \"Weapon_StunStick.Melee_HitWorld\" } " },
	{ WEAPON_HL2_PHYSCANNON, "v_physcannon", "w_physics", 0, "grenade_launcher", "",
		"\"ITEM_FLAG_SELECTONEMPTY\" \"0\" \"ITEM_FLAG_DOHITLOCATIONDMG\" \"0\" \"MeleeWeapon\" \"1\" "
		"\"weight\" \"1\" \"Damage\" \"40\" \"Damage_Cap\" \"160\" \"rof\" \"0.7\" \"c_rof\" \"0.7\" "
		"Kickback { \"x_min\" \"-3\" \"x_max\" \"-2\" \"y_min\" \"-0.5\" \"y_max\" \"0.5\" \"z_min\" \"0\" \"z_max\" \"0\" } "
		"SoundData { \"single_shot\" \"Weapon_PhysCannon.Launch\" \"special1\" \"Weapon_PhysCannon.Pickup\" \"melee_hit\" \"Weapon_PhysCannon.Launch\" \"melee_miss\" \"Weapon_PhysCannon.DryFire\" \"empty\" \"Weapon_PhysCannon.DryFire\" } " },
	{ WEAPON_HL2_PISTOL, "v_pistol", "w_pistol", 1, "pp7", "9mm",
		"\"ITEM_FLAG_SELECTONEMPTY\" \"1\" \"ITEM_FLAG_DOHITLOCATIONDMG\" \"1\" "
		"\"clip_size\" \"18\" \"default_clip\" \"18\" \"weight\" \"2\" \"Damage\" \"36\" \"Damage_Cap\" \"80\" \"rof\" \"0.45\" \"c_rof\" \"0.113\" \"tracer_freq\" \"1\" \"acc_rof\" \"0.45\" \"acc_shot_cap\" \"6\" \"aim_bonus\" \"1\" \"jump_penalty\" \"1\" \"gauss\" \"2\" \"gauss_penalty\" \"0\" "
		"HitBoxData { \"Head\" \"2\" \"Chest\" \"0.5\" \"Stomach\" \"0.5\" \"LeftArm\" \"0.25\" \"RightArm\" \"0.25\" \"LeftLeg\" \"0.25\" \"RightLeg\" \"0.25\" } "
		"MinSpreadAngles { \"x\" \"1\" \"y\" \"0.5\" \"z\" \"0\" } MaxSpreadAngles { \"x\" \"4\" \"y\" \"3.5\" \"z\" \"0\" } "
		"SoundData { \"empty\" \"Weapon_Pistol.Empty\" \"single_shot\" \"Weapon_Pistol.Single\" \"single_shot_npc\" \"Weapon_Pistol.NPC_Single\" \"reload\" \"Weapon_Pistol.Reload\" \"reload_npc\" \"Weapon_Pistol.Reload\" } " },
	{ WEAPON_HL2_357, "v_357", "w_357", 1, "cmag", "magnum",
		"\"ITEM_FLAG_SELECTONEMPTY\" \"1\" \"ITEM_FLAG_DOHITLOCATIONDMG\" \"1\" "
		"\"clip_size\" \"6\" \"default_clip\" \"6\" \"weight\" \"6\" \"Damage\" \"160\" \"Damage_Cap\" \"160\" \"rof\" \"0.75\" \"c_rof\" \"0.75\" \"max_penetration\" \"24.5\" \"tracer_freq\" \"1\" \"acc_rof\" \"0.75\" \"acc_shot_cap\" \"1\" \"aim_bonus\" \"0\" \"jump_penalty\" \"3\" \"gauss\" \"0\" \"gauss_penalty\" \"0\" "
		"HitBoxData { \"Head\" \"1\" \"Chest\" \"0.5\" \"Stomach\" \"0.5\" \"LeftArm\" \"0.25\" \"RightArm\" \"0.25\" \"LeftLeg\" \"0.25\" \"RightLeg\" \"0.25\" } "
		"MinSpreadAngles { \"x\" \"0\" \"y\" \"0\" \"z\" \"0\" } MaxSpreadAngles { \"x\" \"0\" \"y\" \"0\" \"z\" \"0\" } "
		"Kickback { \"x_min\" \"-6\" \"x_max\" \"-5\" \"y_min\" \"-1\" \"y_max\" \"1\" \"z_min\" \"0\" \"z_max\" \"0\" } "
		"SoundData { \"empty\" \"Weapon_Pistol.Empty\" \"single_shot\" \"Weapon_357.Single\" \"single_shot_npc\" \"Weapon_357.Single\" } " },
	{ WEAPON_HL2_SMG1, "v_smg1", "w_smg1", 2, "zmg", "9mm",
		"\"ITEM_FLAG_SELECTONEMPTY\" \"1\" \"ITEM_FLAG_DOHITLOCATIONDMG\" \"1\" "
		"\"clip_size\" \"45\" \"default_clip\" \"45\" \"default_clip2\" \"1\" \"weight\" \"5\" \"Damage\" \"28\" \"Damage_Cap\" \"80\" \"rof\" \"0.075\" \"c_rof\" \"0.075\" \"acc_rof\" \"0.3\" \"acc_shot_cap\" \"15\" \"aim_bonus\" \"0\" \"jump_penalty\" \"1\" \"gauss\" \"1\" \"gauss_penalty\" \"0\" "
		"HitBoxData { \"Head\" \"1\" \"Chest\" \"0.625\" \"Stomach\" \"0.625\" \"LeftArm\" \"0.5\" \"RightArm\" \"0.5\" \"LeftLeg\" \"0.25\" \"RightLeg\" \"0.25\" } "
		"MinSpreadAngles { \"x\" \"0.9\" \"y\" \"0.7\" \"z\" \"0\" } MaxSpreadAngles { \"x\" \"3.2\" \"y\" \"2.9\" \"z\" \"0\" } "
		"SoundData { \"empty\" \"Weapon_SMG1.Empty\" \"single_shot\" \"Weapon_SMG1.Single\" \"single_shot_npc\" \"Weapon_SMG1.NPC_Single\" \"double_shot\" \"Weapon_SMG1.Double\" \"reload\" \"Weapon_SMG1.Reload\" \"reload_npc\" \"Weapon_SMG1.Reload\" } " },
	{ WEAPON_HL2_SHOTGUN, "v_shotgun", "w_shotgun", 3, "shotgun", "buckshot",
		"\"ITEM_FLAG_SELECTONEMPTY\" \"1\" \"ITEM_FLAG_DOHITLOCATIONDMG\" \"1\" "
		"\"clip_size\" \"6\" \"default_clip\" \"6\" \"weight\" \"5\" \"Damage\" \"40\" \"Damage_Cap\" \"240\" \"rof\" \"0.87\" \"c_rof\" \"0.87\" \"tracer_freq\" \"1\" \"acc_rof\" \"0.6\" \"acc_shot_cap\" \"10\" \"aim_bonus\" \"0\" \"jump_penalty\" \"1\" \"gauss\" \"0\" \"gauss_penalty\" \"0\" "
		"HitBoxData { \"Head\" \"1\" \"Chest\" \"0.8\" \"Stomach\" \"0.8\" \"LeftArm\" \"0.5\" \"RightArm\" \"0.5\" \"LeftLeg\" \"0.5\" \"RightLeg\" \"0.5\" } "
		"MinSpreadAngles { \"x\" \"5\" \"y\" \"4.75\" \"z\" \"0\" } MaxSpreadAngles { \"x\" \"6.5\" \"y\" \"6.2\" \"z\" \"0\" } "
		"Kickback { \"x_min\" \"-3\" \"x_max\" \"-1.5\" \"y_min\" \"-1\" \"y_max\" \"-0.5\" \"z_min\" \"0\" \"z_max\" \"0\" } "
		"SoundData { \"empty\" \"Weapon_Shotgun.Empty\" \"single_shot\" \"Weapon_Shotgun.Single\" \"single_shot_npc\" \"Weapon_Shotgun.NPC_Single\" \"double_shot\" \"Weapon_Shotgun.Double\" \"special1\" \"Weapon_Shotgun.Special1\" \"reload\" \"Weapon_Shotgun.Reload\" \"reload_npc\" \"Weapon_Shotgun.Reload\" } " },
	{ WEAPON_HL2_AR2, "v_irifle", "w_irifle", 2, "ar33", "rifle",
		"\"ITEM_FLAG_SELECTONEMPTY\" \"1\" \"ITEM_FLAG_DOHITLOCATIONDMG\" \"1\" "
		"\"clip_size\" \"30\" \"default_clip\" \"30\" \"weight\" \"7\" \"Damage\" \"42\" \"Damage_Cap\" \"112\" \"rof\" \"0.1\" \"c_rof\" \"0.1\" \"max_penetration\" \"12.5\" \"zoom_offset\" \"-45\" \"tracer_freq\" \"1\" \"acc_rof\" \"0.3\" \"acc_shot_cap\" \"10\" \"aim_bonus\" \"1\" \"jump_penalty\" \"1.5\" \"gauss\" \"4\" \"gauss_penalty\" \"2\" "
		"HitBoxData { \"Head\" \"1\" \"Chest\" \"0.5\" \"Stomach\" \"0.5\" \"LeftArm\" \"0.5\" \"RightArm\" \"0.5\" \"LeftLeg\" \"0.25\" \"RightLeg\" \"0.25\" } "
		"MinSpreadAngles { \"x\" \"1.25\" \"y\" \"1\" \"z\" \"0\" } MaxSpreadAngles { \"x\" \"3.8\" \"y\" \"3.6\" \"z\" \"0\" } "
		"Kickback { \"x_min\" \"-0.1\" \"x_max\" \"0.2\" \"y_min\" \"-0.1\" \"y_max\" \"0.2\" \"z_min\" \"0\" \"z_max\" \"0\" } "
		"SoundData { \"empty\" \"Weapon_IRifle.Empty\" \"single_shot\" \"Weapon_AR2.Single\" \"single_shot_npc\" \"Weapon_AR2.NPC_Single\" \"reload\" \"Weapon_AR2.Reload\" \"reload_npc\" \"Weapon_AR2.Reload\" } " },
	{ WEAPON_HL2_CROSSBOW, "v_crossbow", "w_crossbow", 3, "sniper_rifle", "tknife",
		"\"ITEM_FLAG_SELECTONEMPTY\" \"1\" \"ITEM_FLAG_DOHITLOCATIONDMG\" \"1\" "
		"\"clip_size\" \"1\" \"default_clip\" \"1\" \"weight\" \"7\" \"Damage\" \"280\" \"Damage_Cap\" \"320\" \"rof\" \"0.75\" \"c_rof\" \"0.75\" \"zoom_offset\" \"-60\" \"tracer_freq\" \"0\" \"acc_rof\" \"0.5\" \"acc_shot_cap\" \"1\" \"aim_bonus\" \"0\" \"jump_penalty\" \"0\" \"gauss\" \"0\" \"gauss_penalty\" \"0\" "
		"HitBoxData { \"Head\" \"1.2\" \"Chest\" \"0.6\" \"Stomach\" \"0.6\" \"LeftArm\" \"0.4\" \"RightArm\" \"0.4\" \"LeftLeg\" \"0.4\" \"RightLeg\" \"0.4\" } "
		"MinSpreadAngles { \"x\" \"0\" \"y\" \"0\" \"z\" \"0\" } MaxSpreadAngles { \"x\" \"0\" \"y\" \"0\" \"z\" \"0\" } "
		"Kickback { \"x_min\" \"-2\" \"x_max\" \"-1.5\" \"y_min\" \"-0.3\" \"y_max\" \"0.3\" \"z_min\" \"0\" \"z_max\" \"0\" } "
		"SoundData { \"empty\" \"Weapon_SMG1.Empty\" \"single_shot\" \"Weapon_Crossbow.Single\" \"single_shot_npc\" \"Weapon_Crossbow.Single\" \"reload\" \"Weapon_Crossbow.Reload\" \"reload_npc\" \"Weapon_Crossbow.Reload\" } " },
	{ WEAPON_HL2_RPG, "v_rpg", "w_rocket_launcher", 4, "rocket_launcher", "rocket",
		"\"ITEM_FLAG_SELECTONEMPTY\" \"1\" \"ITEM_FLAG_DOHITLOCATIONDMG\" \"0\" "
		"\"clip_size\" \"1\" \"default_clip\" \"1\" \"weight\" \"9\" \"Damage\" \"1056\" \"Damage_Cap\" \"1056\" \"DamageRadius\" \"170\" \"rof\" \"1.2\" \"fire_delay\" \"0.05\" \"acc_rof\" \"1\" \"acc_shot_cap\" \"1\" \"gauss\" \"0\" \"gauss_penalty\" \"0\" "
		"MinSpreadAngles { \"x\" \"0\" \"y\" \"0\" \"z\" \"0\" } MaxSpreadAngles { \"x\" \"0\" \"y\" \"0\" \"z\" \"0\" } "
		"SoundData { \"empty\" \"Weapon_SMG1.Empty\" \"single_shot\" \"Weapon_RPG.Single\" \"single_shot_npc\" \"Weapon_RPG.NPC_Single\" \"special3\" \"Weapon_RocketLauncher.Ignite\" } " },
	{ WEAPON_HL2_GRENADE, "v_grenade", "w_grenade", 4, "", "grenade",
		"\"ITEM_FLAG_SELECTONEMPTY\" \"0\" \"ITEM_FLAG_DOHITLOCATIONDMG\" \"0\" \"ITEM_FLAG_EXHAUSTIBLE\" \"1\" "
		"\"default_clip\" \"3\" \"weight\" \"4\" \"Damage\" \"528\" \"Damage_Cap\" \"528\" \"DamageRadius\" \"120\" \"rof\" \"0.9\" \"acc_rof\" \"1\" \"acc_shot_cap\" \"1\" \"gauss\" \"0\" \"gauss_penalty\" \"0\" "
		"MinSpreadAngles { \"x\" \"0\" \"y\" \"0\" \"z\" \"0\" } MaxSpreadAngles { \"x\" \"0\" \"y\" \"0\" \"z\" \"0\" } "
		"SoundData { \"empty\" \"Weapon.Empty\" } " },
	{ WEAPON_HL2_SLAM, "v_slam", "w_slam", 4, "mine_remote", "remotemine",
		"\"ITEM_FLAG_SELECTONEMPTY\" \"1\" \"ITEM_FLAG_DOHITLOCATIONDMG\" \"0\" \"ITEM_FLAG_NOAUTOSWITCHEMPTY\" \"1\" "
		"\"default_clip\" \"3\" \"weight\" \"9\" \"Damage\" \"528\" \"Damage_Cap\" \"528\" \"DamageRadius\" \"120\" \"rof\" \"0.9\" \"fire_delay\" \"0.25\" \"acc_rof\" \"0.5\" \"acc_shot_cap\" \"1\" \"gauss\" \"0\" \"gauss_penalty\" \"0\" "
		"MinSpreadAngles { \"x\" \"0\" \"y\" \"0\" \"z\" \"0\" } MaxSpreadAngles { \"x\" \"0\" \"y\" \"0\" \"z\" \"0\" } "
		"SoundData { \"empty\" \"Weapon.Empty\" \"single_shot\" \"weapon_mines.Throw\" \"special1\" \"weapon_mines.WatchBeep\" } " },
};

// The menu's Half-Life 2 sets, weakest to strongest like GoldenEye's own. Weight 0: an
// online server's random rotation never picks them.
struct GEHL2WeaponSet_t
{
	const char *ident;	// GEHL2DM_WEAPONSET_PREFIX...
	const char *name;
	int weapons[8];
};

static const GEHL2WeaponSet_t s_HL2Sets[] =
{
	{ "hl2_mixed", "Half-Life 2: Mixed", { WEAPON_HL2_CROWBAR, WEAPON_HL2_PISTOL, WEAPON_HL2_357, WEAPON_HL2_SMG1, WEAPON_HL2_SHOTGUN, WEAPON_HL2_AR2, WEAPON_HL2_CROSSBOW, WEAPON_HL2_RPG } },
	{ "hl2_pistols", "Half-Life 2: Pistols", { WEAPON_HL2_PISTOL, WEAPON_HL2_PISTOL, WEAPON_HL2_PISTOL, WEAPON_HL2_PISTOL, WEAPON_HL2_357, WEAPON_HL2_357, WEAPON_HL2_357, WEAPON_HL2_357 } },
	{ "hl2_automatics", "Half-Life 2: Automatics", { WEAPON_HL2_SMG1, WEAPON_HL2_SMG1, WEAPON_HL2_SMG1, WEAPON_HL2_SMG1, WEAPON_HL2_AR2, WEAPON_HL2_AR2, WEAPON_HL2_AR2, WEAPON_HL2_AR2 } },
	{ "hl2_shotguns", "Half-Life 2: Shotguns", { WEAPON_HL2_SHOTGUN, WEAPON_HL2_SHOTGUN, WEAPON_HL2_SHOTGUN, WEAPON_HL2_SHOTGUN, WEAPON_HL2_SHOTGUN, WEAPON_HL2_SHOTGUN, WEAPON_HL2_SHOTGUN, WEAPON_HL2_SHOTGUN } },
	{ "hl2_crossbows", "Half-Life 2: Crossbows", { WEAPON_HL2_PISTOL, WEAPON_HL2_PISTOL, WEAPON_HL2_CROSSBOW, WEAPON_HL2_CROSSBOW, WEAPON_HL2_CROSSBOW, WEAPON_HL2_CROSSBOW, WEAPON_HL2_CROSSBOW, WEAPON_HL2_CROSSBOW } },
	{ "hl2_explosives", "Half-Life 2: Explosives", { WEAPON_HL2_GRENADE, WEAPON_HL2_GRENADE, WEAPON_HL2_GRENADE, WEAPON_HL2_SLAM, WEAPON_HL2_SLAM, WEAPON_HL2_SLAM, WEAPON_HL2_RPG, WEAPON_HL2_RPG } },
	{ "hl2_melee", "Half-Life 2: Melee", { WEAPON_HL2_CROWBAR, WEAPON_HL2_CROWBAR, WEAPON_HL2_CROWBAR, WEAPON_HL2_PHYSCANNON, WEAPON_HL2_PHYSCANNON, WEAPON_HL2_STUNSTICK, WEAPON_HL2_STUNSTICK, WEAPON_HL2_STUNSTICK } },
};

static bool WriteText( const char *file, CUtlBuffer &buf )
{
	return filesystem->WriteFile( file, "MOD", buf );
}

static bool WriteWeaponScript( const GEHL2Weapon_t &w, int position )
{
	CUtlBuffer buf( 0, 0, CUtlBuffer::TEXT_BUFFER );
	const char *ammo = GetAmmoForWeapon( w.id );
	const bool bAmmo = w.ammoicon[0] != '\0';

	buf.PutString( "// Written by the Split Screen menu's Half-Life 2 weapons import. The models and sounds\n"
		"// are read from your own Half-Life 2: Deathmatch.\nWeaponData\n{\n" );
	buf.PutString( VarArgs( "\t\"printname\" \"%s\"\n", GetWeaponPrintName( w.id ) ) );
	buf.PutString( VarArgs( "\t\"viewmodel\" \"models/weapons/%s.mdl\"\n\t\"playermodel\" \"models/weapons/%s.mdl\"\n", w.view, w.world ) );
	// After GoldenEye's own in the same slot
	buf.PutString( VarArgs( "\t\"bucket\" \"%d\"\n\t\"bucket_position\" \"%d\"\n", w.bucket, position ) );
	buf.PutString( "\t\"BuiltRightHanded\" \"1\"\n\t\"AllowFlipping\" \"1\"\n" );
	if ( bAmmo )
		buf.PutString( VarArgs( "\t\"primary_ammo\" \"%s\"\n", ammo ) );
	if ( w.id == WEAPON_HL2_SMG1 )
		buf.PutString( VarArgs( "\t\"secondary_ammo\" \"%s\"\n", AMMO_HL2_SMG1_GRENADE ) );
	buf.PutString( "\t" );
	buf.PutString( w.rest );
	buf.PutString( "\n\tTextureData\n\t{\n" );
	if ( w.icon[0] )
	{
		const char *keys[] = { "weapon", "weapon_s" };
		for ( int i = 0; i < ARRAYSIZE( keys ); i++ )
			buf.PutString( VarArgs( "\t\t\"%s\" { \"file\" \"sprites/hud/weaponicons/%s\" \"x\" \"0\" \"y\" \"0\" \"width\" \"256\" \"height\" \"64\" }\n", keys[i], w.icon ) );
	}
	if ( bAmmo )
		buf.PutString( VarArgs( "\t\t\"ammo\" { \"file\" \"sprites/hud/ammoicons/ammo_%s\" \"x\" \"0\" \"y\" \"0\" \"width\" \"32\" \"height\" \"64\" }\n", w.ammoicon ) );
	buf.PutString( "\t\t\"crosshair\" { \"file\" \"sprites/crosshairs\" \"x\" \"0\" \"y\" \"0\" \"width\" \"64\" \"height\" \"64\" }\n\t}\n}\n" );

	return WriteText( VarArgs( "scripts/%s.txt", WeaponIDToAlias( w.id ) ), buf );
}

static bool WriteWeaponSets()
{
	CUtlBuffer buf( 0, 0, CUtlBuffer::TEXT_BUFFER );
	buf.PutString( "// Written by the Split Screen menu's Half-Life 2 weapons import\n\"Half-Life 2\"\n{\n" );
	for ( int i = 0; i < ARRAYSIZE( s_HL2Sets ); i++ )
	{
		const GEHL2WeaponSet_t &set = s_HL2Sets[i];
		buf.PutString( VarArgs( "\t\"%s\"\n\t{\n\t\t\"print_name\" \"%s\"\n\t\t\"weight\" \"0\"\n\t\t\"group\" \"0\"\n\t\t\"weapons\"\n\t\t{\n", set.ident, set.name ) );
		for ( int k = 0; k < ARRAYSIZE( set.weapons ); k++ )
		{
			// Without its "weapon_", as the sets name them
			buf.PutString( VarArgs( "\t\t\t\"%d\" \"%s\"\n", k, WeaponIDToAlias( set.weapons[k] ) + 7 ) );
		}
		buf.PutString( "\t\t}\n\t}\n" );
	}
	buf.PutString( "}\n" );
	return WriteText( "scripts/loadouts/weapon_sets_custom_hl2.txt", buf );
}

bool GEHL2DM_ImportWeapons( char *msg, int len )
{
	if ( !GEHL2DM_Mount() )
	{
		Q_strncpy( msg, NotInstalledMsg(), len );
		return false;
	}

	// All of them, or none
	for ( int i = 0; i < ARRAYSIZE( s_HL2Weapons ); i++ )
	{
		const GEHL2Weapon_t &w = s_HL2Weapons[i];
		char view[MAX_PATH], world[MAX_PATH];
		Q_snprintf( view, sizeof( view ), "models/weapons/%s.mdl", w.view );
		Q_snprintf( world, sizeof( world ), "models/weapons/%s.mdl", w.world );
		if ( !filesystem->FileExists( view, "GAME" ) || !filesystem->FileExists( world, "GAME" ) )
		{
			Warning( "Half-Life 2 weapons import: %s or %s is missing\n", view, world );
			Q_strncpy( msg, "Half-Life 2: Deathmatch was found, but its weapon models couldn't be read.", len );
			return false;
		}
	}

	filesystem->CreateDirHierarchy( "scripts/loadouts", "MOD" );
	bool bWritten = WriteWeaponSets();
	for ( int i = 0; i < ARRAYSIZE( s_HL2Weapons ) && bWritten; i++ )
		bWritten = WriteWeaponScript( s_HL2Weapons[i], 8 + i );	// (below MAX_WEAPON_POSITIONS)

	if ( !bWritten || !GE_HL2WeaponsAvailable() )
	{
		Q_strncpy( msg, "Couldn't write the Half-Life 2 weapons' files in the game's scripts folder.", len );
		return false;
	}

	Manifest()->SetInt( "weapons", 1 );
	SaveManifest();

	char pack[MAX_PATH];
	Q_snprintf( pack, sizeof( pack ), "%s/hl2mp/hl2mp_pak.vpk", Manifest()->GetString( "path" ) );
	Q_FixSlashes( pack );
	if ( !engine->IsInGame() )
		MountPackFirst( pack );

	Q_snprintf( msg, len, "Imported %d Half-Life 2 weapons.%s", ARRAYSIZE( s_HL2Weapons ),
		engine->IsInGame() ? " Restart the game to use them." : "" );
	return true;
}

//-----------------------------------------------------------------------------
// Maps
//-----------------------------------------------------------------------------
static void ListHL2DMMaps( CUtlVector<CUtlString> &maps )
{
	maps.RemoveAll();
	FileFindHandle_t findHandle;
	const char *pFilename = filesystem->FindFirstEx( "maps/*.bsp", GE_HL2DM_PATHID, &findHandle );
	while ( pFilename )
	{
		char base[64];
		Q_FileBase( pFilename, base, sizeof( base ) );
		// Valve's test maps aren't levels
		if ( Q_strnicmp( base, "test_", 5 ) && Q_strnicmp( base, "background", 10 ) )
			maps.AddToTail( CUtlString( base ) );
		pFilename = filesystem->FindNext( findHandle );
	}
	filesystem->FindClose( findHandle );
}

bool GEHL2DM_ImportMaps( char *msg, int len )
{
	if ( !GEHL2DM_Mount() )
	{
		Q_strncpy( msg, NotInstalledMsg(), len );
		return false;
	}

	CUtlVector<CUtlString> maps;
	ListHL2DMMaps( maps );
	if ( maps.Count() == 0 )
	{
		Q_strncpy( msg, "Half-Life 2: Deathmatch was found, but it has no maps in hl2mp/maps.", len );
		return false;
	}

	Manifest()->SetInt( "maps", 1 );
	SaveManifest();
	Q_snprintf( msg, len, "Imported %d Half-Life 2: Deathmatch maps.", maps.Count() );
	return true;
}

void GEHL2DM_GetMaps( CUtlVector<CUtlString> &maps )
{
	maps.RemoveAll();
	if ( !GEHL2DM_MapsImported() || !s_bMounted )
		return;
	ListHL2DMMaps( maps );
}

bool GEHL2DM_GetPortrait( const CGECharData *pChar, char *image, int len )
{
	if ( !pChar || !pChar->bHL2DM )
		return false;
	// From the script, or worked out from the model (characters imported before pictures were)
	char name[MAX_PATH] = "";
	if ( pChar->szPortrait[0] )
		Q_strncpy( name, pChar->szPortrait, sizeof( name ) );
	else if ( pChar->m_pSkins.Count() > 0 && !Q_strnicmp( pChar->m_pSkins[0]->szOverlayModel, "models/", 7 ) )
	{
		char model[MAX_PATH];
		V_StripExtension( pChar->m_pSkins[0]->szOverlayModel + 7, model, sizeof( model ) );
		Q_snprintf( name, sizeof( name ), "playermodels/%s", model );
	}
	if ( !name[0] )
		return false;
	char test[MAX_PATH];
	Q_snprintf( test, sizeof( test ), "materials/vgui/%s.vmt", name );
	if ( !filesystem->FileExists( test, "GAME" ) )
		return false;
	Q_strncpy( image, name, len );
	return true;
}

bool GEHL2DM_GetMapPreview( const char *map, char *image, int len )
{
	if ( !GEHL2DM_IsImportedMap( map ) )
		return false;
	char test[MAX_PATH];
	Q_snprintf( test, sizeof( test ), "materials/vgui/maps/menu_thumb_%s.vmt", map );
	if ( !filesystem->FileExists( test, "GAME" ) )
		return false;
	Q_snprintf( image, len, "maps/menu_thumb_%s", map );
	return true;
}

bool GEHL2DM_IsImportedMap( const char *map )
{
	if ( !map || !GEHL2DM_MapsImported() || !s_bMounted )
		return false;
	char path[MAX_PATH];
	Q_snprintf( path, sizeof( path ), "maps/%s.bsp", map );
	return filesystem->FileExists( path, GE_HL2DM_PATHID ) && !filesystem->FileExists( path, "MOD" );
}
