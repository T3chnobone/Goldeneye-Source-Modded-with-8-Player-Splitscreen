///////////// Copyright 2026 GoldenEye: Source. All rights reserved. /////////////
//
//   Project     : Server (GES)
//   File        : ge_hl2dm_entities.cpp
//   Description :
//      Half-Life 2: Deathmatch maps (imported from the player's own HL2DM,
//      client/ges/ge_hl2dm_import.cpp) place HL2's weapons, ammo and suit
//      batteries. As such a map's entities are made (mapentities.cpp), each one
//      becomes the GoldenEye spawner for the same spot: weapons become weapon
//      spawners and ammo ammo spawners in a slot of the match's weapon set,
//      roughly by how strong the HL2 weapon is (slot 1 weakest, 8 the power
//      weapon slot), and batteries become half armour. HL2DM's team spawns
//      (info_player_combine / _rebel) become Janus / MI6 spawns; its
//      info_player_deathmatch spawns already work.
//
//      GoldenEye's own maps never use these names, so nothing changes for them.
//      ge_hl2dm_remap 0 turns it off.
//
////////////////////////////////////////////////////////////////////////////
#include "cbase.h"
#include "ge_hl2dm_entities.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static ConVar ge_hl2dm_remap( "ge_hl2dm_remap", "1", FCVAR_GAMEDLL, "Turn Half-Life 2: Deathmatch map weapons, ammo and team spawns into GoldenEye ones as maps load." );

struct GEHL2DMRemap_t
{
	const char *from;
	const char *to;
	int slot;		// -1: none
};

static const GEHL2DMRemap_t s_Remap[] =
{
	// Weapons, weakest to strongest
	{ "weapon_crowbar",				"ge_weaponspawner",	0 },
	{ "weapon_stunstick",			"ge_weaponspawner",	0 },
	{ "weapon_pistol",				"ge_weaponspawner",	1 },
	{ "weapon_physcannon",			"ge_weaponspawner",	2 },
	{ "weapon_357",					"ge_weaponspawner",	2 },
	{ "weapon_smg1",				"ge_weaponspawner",	3 },
	{ "weapon_shotgun",				"ge_weaponspawner",	4 },
	{ "weapon_ar2",					"ge_weaponspawner",	5 },
	{ "weapon_crossbow",			"ge_weaponspawner",	6 },
	{ "weapon_frag",				"ge_weaponspawner",	7 },
	{ "weapon_slam",				"ge_weaponspawner",	7 },
	{ "weapon_rpg",					"ge_weaponspawner",	7 },

	// Their ammo
	{ "item_ammo_pistol",			"ge_ammospawner",	1 },
	{ "item_ammo_pistol_large",		"ge_ammospawner",	1 },
	{ "item_ammo_357",				"ge_ammospawner",	2 },
	{ "item_ammo_357_large",		"ge_ammospawner",	2 },
	{ "item_ammo_smg1",				"ge_ammospawner",	3 },
	{ "item_ammo_smg1_large",		"ge_ammospawner",	3 },
	{ "item_ammo_smg1_grenade",		"ge_ammospawner",	3 },
	{ "item_box_buckshot",			"ge_ammospawner",	4 },
	{ "item_ammo_ar2",				"ge_ammospawner",	5 },
	{ "item_ammo_ar2_large",		"ge_ammospawner",	5 },
	{ "item_ammo_ar2_altfire",		"ge_ammospawner",	5 },
	{ "item_ammo_crossbow",			"ge_ammospawner",	6 },
	{ "item_rpg_round",				"ge_ammospawner",	7 },

	// Suit batteries: half armour
	{ "item_battery",				"item_armorvest_half",	-1 },

	// Team spawns
	{ "info_player_combine",		"info_player_janus",	-1 },
	{ "info_player_rebel",			"info_player_mi6",		-1 },
};

bool GEHL2DM_RemapEntity( char *className, int len, char *slot, int slotLen )
{
	slot[0] = '\0';
	if ( !ge_hl2dm_remap.GetBool() )
		return false;

	for ( int i = 0; i < ARRAYSIZE( s_Remap ); i++ )
	{
		if ( !Q_stricmp( className, s_Remap[i].from ) )
		{
			Q_strncpy( className, s_Remap[i].to, len );
			if ( s_Remap[i].slot >= 0 )
				Q_snprintf( slot, slotLen, "%d", s_Remap[i].slot );
			return true;
		}
	}
	return false;
}

void GEHL2DM_FinishRemappedEntity( CBaseEntity *pEntity, const char *className, const char *slot )
{
	if ( !pEntity )
		return;
	// The map's own "classname" key put the HL2 name back
	pEntity->SetClassname( className );
	if ( slot && slot[0] )
		pEntity->KeyValue( "slot", slot );
}
