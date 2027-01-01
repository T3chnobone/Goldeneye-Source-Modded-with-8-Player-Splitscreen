///////////// Copyright © 2008, Goldeneye: Source. All rights reserved. /////////////
// 
// File: grenade_ge.h
// Description:
//      This is what makes the grenades go BOOM
//
// Created On: 9/29/2008
// Created By: Jonathan White <killermonkey01@gmail.com> (Some code taken from HL2)
/////////////////////////////////////////////////////////////////////////////

#ifndef	GEGRENADE_H
#define	GEGRENADE_H

#ifdef _WIN32
#pragma once
#endif

#include "grenade_gebase.h"

class CGEGrenade : public CGEBaseGrenade
{
	DECLARE_CLASS( CGEGrenade, CGEBaseGrenade );

#if !defined( CLIENT_DLL )
	DECLARE_DATADESC();
#endif

public:
	virtual void	Spawn( void );
	virtual void	Precache( void );

	virtual void	SetTimer( float detonateDelay );
	virtual void	SetVelocity( const Vector &velocity, const AngularImpulse &angVelocity );
	virtual int		OnTakeDamage( const CTakeDamageInfo &inputInfo );
	virtual void	VPhysicsCollision( int index, gamevcollisionevent_t *pEvent );

	virtual bool		IsInAir( void ) { return true; };
	CGEGrenade( void )	{ m_iWeaponID = WEAPON_GRENADE; }

	// GoldenEye's grenade or Half-Life 2's (its own model). Set it before it is spawned.
	void				SetWeaponID( GEWeaponID id ) { m_iWeaponID = id; }
	virtual GEWeaponID	GetWeaponID( void ) { return m_iWeaponID; };
	virtual const char* GetPrintName( void ) { return GetWeaponPrintName( m_iWeaponID ); };
	virtual int			GetCustomData(void) { return m_bDroppedOnDeath * 2 + !m_bHitSomething; };

	// Functions
	virtual void	DelayThink();
	bool m_bDroppedOnDeath;
	bool m_bHitSomething;

private:
	GEWeaponID m_iWeaponID;
};

#endif