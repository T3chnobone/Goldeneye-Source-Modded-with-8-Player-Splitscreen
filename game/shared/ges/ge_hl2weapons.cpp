///////////// Copyright 2026 GoldenEye: Source. All rights reserved. /////////////
//
//   Project     : Shared (GES)
//   File        : ge_hl2weapons.cpp
//   Description :
//      see ge_hl2weapons.h
//
////////////////////////////////////////////////////////////////////////////
#include "cbase.h"
#include "filesystem.h"
#include "igamesystem.h"
#include "ge_hl2weapons.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static bool HL2WeaponsInstalled()
{
	// The SLAM is only in Half-Life 2: Deathmatch, so it tells that game's content is mounted.
	// The scripts are only there after the import.
	if ( !filesystem->FileExists( "models/weapons/w_slam.mdl", "GAME" ) )
		return false;

	for ( int id = WEAPON_HL2_CROWBAR; id <= WEAPON_HL2_SLAM; id++ )
	{
		char script[MAX_PATH];
		Q_snprintf( script, sizeof( script ), "scripts/%s.txt", WeaponIDToAlias( id ) );
		if ( !filesystem->FileExists( script, "MOD" ) )
			return false;
	}
	return true;
}

#ifdef GAME_DLL
static int s_iAvailable = -1;	// -1: not looked at yet on this map

class CGEHL2WeaponsSystem : public CAutoGameSystem
{
public:
	CGEHL2WeaponsSystem() : CAutoGameSystem( "CGEHL2WeaponsSystem" ) { }
	virtual void LevelInitPreEntity()		{ s_iAvailable = -1; }
	virtual void LevelShutdownPostEntity()	{ s_iAvailable = -1; }
};
static CGEHL2WeaponsSystem s_HL2WeaponsSystem;
#endif

bool GE_HL2WeaponsAvailable()
{
#ifdef GAME_DLL
	if ( s_iAvailable < 0 )
		s_iAvailable = HL2WeaponsInstalled() ? 1 : 0;
	return s_iAvailable != 0;
#else
	return HL2WeaponsInstalled();
#endif
}

bool GE_HL2WeaponAvailable( int id )
{
	return !GE_IsHL2Weapon( id ) || GE_HL2WeaponsAvailable();
}

int GE_HL2WeaponResolve( int id )
{
	if ( GE_HL2WeaponAvailable( id ) )
		return id;

	switch ( id )
	{
	case WEAPON_HL2_PISTOL:		return WEAPON_PP7;
	case WEAPON_HL2_357:		return WEAPON_COUGAR_MAGNUM;
	case WEAPON_HL2_SMG1:		return WEAPON_ZMG;
	case WEAPON_HL2_SHOTGUN:	return WEAPON_SHOTGUN;
	case WEAPON_HL2_AR2:		return WEAPON_AR33;
	case WEAPON_HL2_CROSSBOW:	return WEAPON_SNIPER_RIFLE;
	case WEAPON_HL2_RPG:		return WEAPON_ROCKET_LAUNCHER;
	case WEAPON_HL2_GRENADE:	return WEAPON_GRENADE;
	case WEAPON_HL2_SLAM:		return WEAPON_REMOTEMINE;
	default:					return WEAPON_KNIFE;	// Crowbar, stunstick, gravity gun
	}
}

const char *GE_HL2WeaponResolveName( const char *classname )
{
	// Nearly every call is for one of GoldenEye's own
	if ( !classname || Q_strnicmp( classname, "weapon_hl2_", 11 ) )
		return classname;

	const int id = AliasToWeaponID( classname );
	return GE_IsHL2Weapon( id ) ? WeaponIDToAlias( GE_HL2WeaponResolve( id ) ) : classname;
}
