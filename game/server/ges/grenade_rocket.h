///////////// Copyright © 2009, Goldeneye: Source. All rights reserved. /////////////
// 
// File: grenade_rocket.h
// Description:
//      Encapsulates a one-off rocket that explodes on impact with anything
//
// Created On: 12/5/2009
// Created By: Jonathan White <killermonkey01@gmail.com>
/////////////////////////////////////////////////////////////////////////////

#ifndef	GEROCKET_H
#define	GEROCKET_H

#ifdef _WIN32
#pragma once
#endif

#include "smoke_trail.h"
#include "grenade_gebase.h"
#include "ge_shareddefs.h"

class CGELaserDot;

class CGERocket : public CGEBaseGrenade
{
public:
	DECLARE_CLASS( CGERocket, CGEBaseGrenade );
	DECLARE_DATADESC();
	// Own client class (C_GERocket) so the shooter sees it leave their gun's tip
	DECLARE_SERVERCLASS();

	virtual void	Spawn( void );
	virtual void	Precache( void );

	virtual bool		IsInAir( void )		{ return true; };
	CGERocket( void )	{ m_iWeaponID = WEAPON_ROCKET_LAUNCHER; m_bExploded = false; }

	// Which launcher fired it: GoldenEye's, or Half-Life 2's RPG (its own model). Set it
	// before the rocket is spawned.
	void				SetWeaponID( GEWeaponID id ) { m_iWeaponID = id; }
	virtual GEWeaponID	GetWeaponID( void ) { return m_iWeaponID; };
	virtual const char* GetPrintName( void ) { return GetWeaponPrintName( m_iWeaponID ); };

	virtual int		OnTakeDamage( const CTakeDamageInfo &inputInfo );

	// Functions
	virtual void	ExplodeTouch( CBaseEntity *pOther );

	virtual void	IgniteThink( void );
	virtual void	AccelerateThink( void );
	virtual void	FlyThink( void );

	// Half-Life 2's RPG: steers to the laser dot of its thrower's launcher (ge_laserdot.h)
	void			SetLauncher( CGEWeapon *pLauncher ) { m_hLauncher = pLauncher; }
	void			SeekThink( void );
	// It stays around unseen for a while after it exploded
	bool			HasExploded( void ) { return m_bExploded || IsMarkedForDeletion(); }

	virtual void	CreateSmokeTrail();

	// The shooter's velocity when it was fired: the rocket starts out moving with
	// them (so it doesn't fall behind their gun) and this fades out while it speeds up
	void			SetInheritedVelocity( const Vector &vel );

protected:
	virtual void Explode();

private:
	Vector	GetGuidedPosition( CGELaserDot *pDot );

	GEWeaponID m_iWeaponID;
	CHandle<CGEWeapon> m_hLauncher;
	CHandle<CGELaserDot> m_hLaserDot;
	bool m_bExploded;

	Vector m_vForward;
	Vector m_vUp;
	Vector m_vRight;
	Vector m_vInheritVel;

	float m_fthinktime;
	float m_fFuseTime;

	float m_flSpawnTime;
	CHandle<SmokeTrail> m_hSmokeTrail;

	bool m_bHitPlayer;
};

#endif
