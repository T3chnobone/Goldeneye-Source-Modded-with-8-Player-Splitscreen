///////////// Copyright 2026 GoldenEye: Source. All rights reserved. /////////////
//
//   Project     : Client (GES)
//   File        : ge_hl2dm_import.h
//   Description :
//      Imports characters and maps from the player's own Half-Life 2:
//      Deathmatch install. Nothing of HL2DM's is copied or shipped: its
//      hl2mp folder (and hl2mp_pak.vpk) is added to the game's search paths
//      at run time, every time the game starts once something was imported.
//
//        * Characters: scripts/character/hl2dm_*.txt are written to the mod
//          folder. Each plays a GoldenEye body (animations, hit boxes) with the
//          HL2DM model drawn over it ("overlaymodel", ge_customhead.cpp).
//        * Maps: HL2DM's maps/*.bsp show up in the Split Screen map picker. The
//          server turns their HL2DM weapons, ammo and team spawns into GoldenEye
//          ones as they load (ge_hl2dm_entities.cpp).
//
//      Weapons: Half-Life 2's twelve, as GoldenEye weapons (shared/ges/weapon_hl2.cpp).
//          Importing writes their scripts (scripts/weapon_hl2_*.txt) and weapon sets
//          (scripts/loadouts/weapon_sets_custom_hl2.txt), which only name HL2's
//          models and sounds; the game reads those from the player's own install.
//
//      cfg/ges_hl2dm_import.txt remembers what was imported and where HL2DM is.
//
////////////////////////////////////////////////////////////////////////////
#ifndef GE_HL2DM_IMPORT_H
#define GE_HL2DM_IMPORT_H
#ifdef _WIN32
#pragma once
#endif

#include "utlvector.h"
#include "utlstring.h"

// Finds HL2DM's install folder (the one holding hl2mp/). False when it isn't installed.
bool GEHL2DM_FindInstall( char *out, int len );

// Adds HL2DM's content to the search paths (once). False when HL2DM can't be found.
bool GEHL2DM_Mount();

bool GEHL2DM_CharactersImported();
bool GEHL2DM_MapsImported();
bool GEHL2DM_WeaponsImported();

// Imports. False (and a message for the player in msg) when it couldn't;
// true with a summary in msg when it did.
bool GEHL2DM_ImportCharacters( char *msg, int len );
bool GEHL2DM_ImportMaps( char *msg, int len );
bool GEHL2DM_ImportWeapons( char *msg, int len );

// The weapon sets that import makes have names starting with this
#define GEHL2DM_WEAPONSET_PREFIX	"hl2_"

// The imported maps that can be played right now (HL2DM found and mounted)
void GEHL2DM_GetMaps( CUtlVector<CUtlString> &maps );
bool GEHL2DM_IsImportedMap( const char *map );

// HL2DM's own pictures, read from its install (nothing is copied):
// a character's player model picture from its multiplayer options
// (materials/vgui/playermodels/<model>), as a vgui image name
struct CGECharData;
bool GEHL2DM_GetPortrait( const CGECharData *pChar, char *image, int len );
// A map's picture from its Create Server list (materials/vgui/maps/menu_thumb_<map>)
bool GEHL2DM_GetMapPreview( const char *map, char *image, int len );
// Pictures taken in the game of an imported map (ge_hl2dm_mappictures.cpp), as a
// vgui image name: wide (2:1, like GoldenEye's loading screens) or the thumbnail
bool GEHL2DM_GetMapPicture( const char *map, bool bWide, char *image, int len );

#endif // GE_HL2DM_IMPORT_H
