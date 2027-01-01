///////////// Copyright (c) 2026, Goldeneye: Source. All rights reserved. /////////////
//
// File: ge_laserdot.h
// Description:
//      The red laser dot of Half-Life 2's RPG (weapon_hl2_rpg): where its owner aims,
//      and what their rocket steers to. Follows HL2's CLaserDot (hl2mp/weapon_rpg.cpp),
//      made to work for GoldenEye's players and split screen.
//
/////////////////////////////////////////////////////////////////////////////////////
#ifndef GE_LASERDOT_H
#define GE_LASERDOT_H
#ifdef _WIN32
#pragma once
#endif

#include "baseentity_shared.h"
#include "ge_weapon.h"

#if defined( CLIENT_DLL )
	#define CGELaserDot		C_GELaserDot
#endif

class CGELaserDot : public CBaseEntity
{
public:
	DECLARE_CLASS( CGELaserDot, CBaseEntity );
	DECLARE_NETWORKCLASS();

	CGELaserDot();

#ifdef GAME_DLL
	DECLARE_DATADESC();

	// The dot of the player holding pWeapon. It follows their aim by itself, and is gone
	// as soon as they die, switch weapon or drop it.
	static CGELaserDot	*Create( CBasePlayer *pOwner, CGEWeapon *pWeapon );

	virtual void	Spawn( void );
	virtual int		UpdateTransmitState( void ) { return SetTransmitState( FL_EDICT_PVSCHECK ); }
	virtual int		ObjectCaps( void ) { return ( BaseClass::ObjectCaps() & ~FCAP_ACROSS_TRANSITION ) | FCAP_DONT_SAVE; }

	// Is it still the dot of this player's weapon?
	bool			IsGuiding( CBaseEntity *pOwner, CBaseEntity *pWeapon );
	// What a rocket should fly to: the dot, or the middle of who it's on
	Vector			GetChasePosition( void );
	CBaseEntity		*GetTargetEntity( void ) { return m_hTargetEnt; }

private:
	void			FollowThink( void );
	bool			UpdatePosition( void );

	CHandle<CGEWeapon>	m_hWeapon;
	EHANDLE				m_hTargetEnt;
	Vector				m_vecSurfaceNormal;
#else
	virtual bool			IsTransparent( void ) { return true; }
	virtual RenderGroup_t	GetRenderGroup( void ) { return RENDER_GROUP_TRANSLUCENT_ENTITY; }
	virtual bool			ShouldDraw( void ) { return !IsDormant() && !IsEffectActive( EF_NODRAW ); }
	virtual ShadowType_t	ShadowCastType( void ) { return SHADOWS_NONE; }
	virtual int				DrawModel( int flags );
	virtual void			OnDataChanged( DataUpdateType_t updateType );
	virtual void			ClientThink( void );
	virtual void			GetRenderBoundsWorldspace( Vector &absMins, Vector &absMaxs );

private:
	// Where the dot is, from its owner's eyes as they are this frame (the networked place
	// trails behind their aim)
	Vector					GetDotPosition( bool bDrawing );

	CMaterialReference		m_hSpriteMaterial;
#endif

private:
	CGELaserDot( const CGELaserDot & );
};

#endif // GE_LASERDOT_H
