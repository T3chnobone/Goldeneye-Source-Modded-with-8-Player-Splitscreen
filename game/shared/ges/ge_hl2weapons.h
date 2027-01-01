///////////// Copyright 2026 GoldenEye: Source. All rights reserved. /////////////
//
//   Project     : Shared (GES)
//   File        : ge_hl2weapons.h
//   Description :
//      Half-Life 2's weapons as GoldenEye weapons (weapon_hl2.cpp). The mod holds
//      none of their models or sounds: the menu's import (ge_hl2dm_import.cpp)
//      writes their scripts (scripts/weapon_hl2_*.txt), which point into the
//      player's own Half-Life 2: Deathmatch and Source SDK Base.
//
//      Without that import they are never listed, given or spawned: anything that
//      asks for one gets the GoldenEye weapon nearest to it.
//
////////////////////////////////////////////////////////////////////////////
#ifndef GE_HL2WEAPONS_H
#define GE_HL2WEAPONS_H
#ifdef _WIN32
#pragma once
#endif

#include "ge_shareddefs.h"

inline bool GE_IsHL2Weapon( int id )
{
	return id >= WEAPON_HL2_CROWBAR && id <= WEAPON_HL2_SLAM;
}

// The ones that use no ammo (one you already have is simply picked up, like GoldenEye's knife)
inline bool GE_IsHL2AmmolessWeapon( int id )
{
	return id == WEAPON_HL2_CROWBAR || id == WEAPON_HL2_STUNSTICK || id == WEAPON_HL2_PHYSCANNON;
}

// Were they imported, and is Half-Life 2: Deathmatch there? The server decides once a
// map (what it precached), so an import during a match counts from the next map.
bool GE_HL2WeaponsAvailable();

// Can this weapon be used? Always true for GoldenEye's own.
bool GE_HL2WeaponAvailable( int id );

// The weapon itself, or GoldenEye's nearest one when it's an HL2 weapon that can't be used
int GE_HL2WeaponResolve( int id );
const char *GE_HL2WeaponResolveName( const char *classname );

#endif // GE_HL2WEAPONS_H
