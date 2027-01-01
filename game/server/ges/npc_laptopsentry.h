///////////// Copyright (c) 2026, Goldeneye: Source. All rights reserved. /////////////
//
// File: npc_laptopsentry.h
// Description:
//      The deployed Laptop Gun (split screen's Laptop Gun cheat): a thrown laptop that sticks
//      where it lands and works as an automatic sentry gun for its owner. Behaviour after
//      Perfect Dark's laptop sentry, reimplemented with original models: once it lands it is a
//      tripod (this entity) standing on the surface, with the laptop gun (CGELaptopSentryGun, a
//      second networked entity parented to it at the tripod's swivel) turning on top of it.
//
/////////////////////////////////////////////////////////////////////////////

#ifndef NPC_LAPTOPSENTRY_H
#define NPC_LAPTOPSENTRY_H

#ifdef _WIN32
#pragma once
#endif

#include "grenade_gebase.h"

#define LAPTOPSENTRY_MAX_AMMO	200		// Rounds a sentry takes from its laptop gun

// The gun on top of a deployed sentry's tripod. Only drawn: the tripod's box covers it for
// bullets and Use, and anything that does reach it is passed on to the tripod.
class CGELaptopSentryGun : public CBaseAnimating
{
public:
	DECLARE_CLASS( CGELaptopSentryGun, CBaseAnimating );

	virtual void	Spawn( void );
	virtual void	Precache( void );
	virtual int		ObjectCaps( void ) { return ( BaseClass::ObjectCaps() & ~FCAP_ACROSS_TRANSITION ) | FCAP_IMPULSE_USE; }
	virtual void	Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value );
	virtual int		OnTakeDamage( const CTakeDamageInfo &info );
};

class CGELaptopSentry : public CGEBaseGrenade
{
public:
	DECLARE_CLASS( CGELaptopSentry, CGEBaseGrenade );
	DECLARE_DATADESC();

	CGELaptopSentry();

	// Throws pOwner's sentry with this many rounds (their old sentry blows up). False if it
	// could not be made.
	static bool Deploy( CBasePlayer *pOwner, int ammo );

	virtual void	Spawn( void );
	virtual void	Precache( void );
	virtual void	UpdateOnRemove( void );

	virtual GEWeaponID	GetWeaponID( void ) { return WEAPON_LAPTOPGUN; }
	virtual const char*	GetPrintName( void ) { return "Laptop Gun"; }
	virtual bool		IsInAir( void ) { return m_bInAir; }

	virtual bool	CreateVPhysics() { return false; }
	virtual int		OnTakeDamage( const CTakeDamageInfo &info );
	virtual void	Event_Killed( const CTakeDamageInfo &info ) { }
	virtual int		ObjectCaps( void ) { return BaseClass::ObjectCaps() | FCAP_IMPULSE_USE; }
	virtual void	Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value );
	virtual void	MakeTracer( const Vector &vecTracerSrc, const trace_t &tr, int iTracerType );

	void	FlyTouch( CBaseEntity *pOther );
	void	SentryThink( void );

	// Blows the sentry up, crediting pAttacker
	void	SelfDestruct( CBaseEntity *pAttacker );

	CBasePlayer *GetOwnerPlayer( void );

private:
	void	StickTo( const trace_t &tr );
	void	SetAim( const QAngle &aim );
	bool	TryPickUp( CBasePlayer *pPlayer );
	bool	IsFriend( CBaseEntity *pEnt );
	CBaseEntity *BodyOf( CBasePlayer *pPlayer );
	bool	CanSee( CBaseEntity *pBody, const Vector &target );
	CBasePlayer *FindTarget( void );
	void	Shoot( void );
	Vector	MuzzlePos( void );
	Vector	EyePos( void );
	void	SetMount( void );
	void	RemoveGun( void );

	bool	m_bInAir;
	bool	m_bExploded;
	bool	m_bAlerted;			// Woken: turns anywhere in front of its surface, not just +-70 degrees
	int		m_iAmmo;
	int		m_iBarrel;			// Alternates the side the shots come from
	Vector	m_vecNormal;		// Of the surface it is stuck to
	QAngle	m_angRest;			// The way it faces when it landed
	QAngle	m_angAim;			// The way it faces now
	matrix3x4_t m_matModelToBarrel;	// Turns the model so its barrel points along m_angAim
	Vector	m_vecMuzzleLocal;	// The muzzle, in the barrel's frame
	bool	m_bParented;		// Stuck to a door or prop
	bool	m_bMounted;			// Landed: the tripod's feet are on the surface and the gun part turns on top
	matrix3x4_t m_matMount;		// The tripod's frame: up out of the surface, forward the way it rests
	CHandle<CGELaptopSentryGun> m_hGun;	// The gun part, once landed
	int		m_iGunMuzzle;		// Its "muzzle" attachment
	float	m_flSpawnTime;
	float	m_flNextShot;
	float	m_flNextTargetCheck;
	float	m_flLastAlert;
	float	m_flLastThink;
	CHandle<CBasePlayer> m_hTarget;
};

#endif // NPC_LAPTOPSENTRY_H
