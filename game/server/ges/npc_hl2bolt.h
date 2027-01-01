///////////// Copyright 2026 GoldenEye: Source. All rights reserved. /////////////
//
//   Project     : Server (GES)
//   File        : npc_hl2bolt.h
//   Description :
//      The bolt Half-Life 2's crossbow fires (weapon_hl2.cpp): fast, nearly flat,
//      hurts whoever it hits and sticks in walls for a while.
//
////////////////////////////////////////////////////////////////////////////
#ifndef NPC_HL2BOLT_H
#define NPC_HL2BOLT_H
#ifdef _WIN32
#pragma once
#endif

#include "grenade_gebase.h"

class CGEHL2Bolt : public CGEBaseGrenade
{
public:
	DECLARE_CLASS( CGEHL2Bolt, CGEBaseGrenade );
	DECLARE_DATADESC();

	virtual void		Spawn( void );
	virtual void		Precache( void );

	virtual bool		IsInAir( void )			{ return true; }
	virtual GEWeaponID	GetWeaponID( void )		{ return WEAPON_HL2_CROSSBOW; }
	virtual const char* GetPrintName( void )	{ return GetWeaponPrintName( WEAPON_HL2_CROSSBOW ); }

	void				FlyThink( void );
	void				BoltTouch( CBaseEntity *pOther );

	// Fires a bolt from vecSrc along vecDir (a unit vector). pShooter holds the crossbow
	// (it doesn't hit them), pThrower gets the credit: the same player, or a bot's
	// body and its player.
	static CGEHL2Bolt	*Fire( CBaseCombatCharacter *pShooter, CBaseCombatCharacter *pThrower, CGEWeapon *pWeapon, const Vector &vecSrc, const Vector &vecDir, float flDamage );

private:
	// It killed someone with a wall close behind them: into the wall, with their body
	bool				PinToWall( CBaseEntity *pRagdoll, const Vector &vecHit, const Vector &vecDir );

	float m_flFlyUntil;
	CHandle<CGEWeapon> m_hCrossbow;
};

#endif // NPC_HL2BOLT_H
