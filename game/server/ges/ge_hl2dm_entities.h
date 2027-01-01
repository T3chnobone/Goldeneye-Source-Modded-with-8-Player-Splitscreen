///////////// Copyright 2026 GoldenEye: Source. All rights reserved. /////////////
//
//   Project     : Server (GES)
//   File        : ge_hl2dm_entities.h
//   Description :
//      Turns Half-Life 2: Deathmatch map entities into GoldenEye ones as a map
//      loads (see ge_hl2dm_entities.cpp).
//
////////////////////////////////////////////////////////////////////////////
#ifndef GE_HL2DM_ENTITIES_H
#define GE_HL2DM_ENTITIES_H
#ifdef _WIN32
#pragma once
#endif

class CBaseEntity;

// Replaces className with the GoldenEye entity to make (true when it did);
// slot gets the spawner slot ("" for none)
bool GEHL2DM_RemapEntity( char *className, int len, char *slot, int slotLen );

// After the map's keys were applied: puts the GoldenEye class name and slot on
void GEHL2DM_FinishRemappedEntity( CBaseEntity *pEntity, const char *className, const char *slot );

#endif // GE_HL2DM_ENTITIES_H
