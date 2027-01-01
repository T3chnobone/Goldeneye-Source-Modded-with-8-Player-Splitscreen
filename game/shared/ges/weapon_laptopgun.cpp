///////////// Copyright (c) 2026, Goldeneye: Source. All rights reserved. /////////////
//
// File: weapon_laptopgun.cpp
// Description:
//      The split screen Laptop Gun cheat's weapon (ge_cheat_laptopgun). Behaviour after
//      Perfect Dark's laptop gun, reimplemented here (no Perfect Dark assets: its own original
//      models, models/weapons/laptopgun/, rigged to the ZMG's skeletons and animations, and the
//      ZMG's icon and sounds):
//        Primary: a fully automatic SMG, 1000 rounds a minute, 50 round magazine, 9mm.
//        Secondary: "deploy as sentry gun". The laptop is thrown, sticks where it lands and
//        becomes a sentry (npc_laptopsentry) loaded with up to 200 of its rounds; the player
//        loses the weapon. One sentry per player. The owner gets it back by pressing Use on it.
//
/////////////////////////////////////////////////////////////////////////////

#include "cbase.h"
#include "npcevent.h"
#include "in_buttons.h"
#include "ge_weaponautomatic.h"

#ifdef CLIENT_DLL
	#define CWeaponLaptopGun C_WeaponLaptopGun
#else
	#include "npc_laptopsentry.h"
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class CWeaponLaptopGun : public CGEWeaponAutomatic
{
public:
	DECLARE_CLASS( CWeaponLaptopGun, CGEWeaponAutomatic );

	CWeaponLaptopGun( void );

	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();

	virtual void	Precache( void );
	virtual GEWeaponID GetWeaponID( void ) const { return WEAPON_LAPTOPGUN; }

	virtual void	ItemPostFrame( void );
	virtual void	SecondaryAttack( void );

	DECLARE_ACTTABLE();

private:
	CWeaponLaptopGun( const CWeaponLaptopGun & );
};

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponLaptopGun, DT_WeaponLaptopGun )

BEGIN_NETWORK_TABLE( CWeaponLaptopGun, DT_WeaponLaptopGun )
END_NETWORK_TABLE()

BEGIN_PREDICTION_DATA( CWeaponLaptopGun )
END_PREDICTION_DATA()

LINK_ENTITY_TO_CLASS( weapon_laptopgun, CWeaponLaptopGun );
PRECACHE_WEAPON_REGISTER( weapon_laptopgun );

// Held like the ZMG
acttable_t CWeaponLaptopGun::m_acttable[] =
{
	{ ACT_MP_STAND_IDLE,				ACT_GES_IDLE_PISTOL,						false },
	{ ACT_MP_CROUCH_IDLE,				ACT_HL2MP_IDLE_CROUCH_PISTOL,				false },

	{ ACT_MP_RUN,						ACT_GES_RUN_PISTOL,							false },
	{ ACT_MP_WALK,						ACT_GES_WALK_PISTOL,						false },
	{ ACT_MP_CROUCHWALK,				ACT_HL2MP_WALK_CROUCH_PISTOL,				false },

	{ ACT_MP_ATTACK_STAND_PRIMARYFIRE,	ACT_GES_GESTURE_RANGE_ATTACK_PISTOL,		false },
	{ ACT_GES_ATTACK_RUN_PRIMARYFIRE,	ACT_GES_GESTURE_RANGE_ATTACK_PISTOL,		false },
	{ ACT_MP_ATTACK_CROUCH_PRIMARYFIRE,	ACT_GES_GESTURE_RANGE_ATTACK_PISTOL,		false },

	{ ACT_GES_DRAW,						ACT_GES_GESTURE_DRAW_PISTOL,				false },
	{ ACT_GES_DRAW_RUN,					ACT_GES_GESTURE_DRAW_PISTOL_RUN,			false },

	{ ACT_MP_RELOAD_STAND,				ACT_GES_GESTURE_RELOAD_PISTOL,				false },
	{ ACT_MP_RELOAD_CROUCH,				ACT_GES_GESTURE_RELOAD_PISTOL,				false },

	{ ACT_MP_JUMP,						ACT_GES_JUMP_PISTOL,						false },
	{ ACT_GES_CJUMP,					ACT_GES_CJUMP_PISTOL,						false },
};
IMPLEMENT_ACTTABLE( CWeaponLaptopGun );

CWeaponLaptopGun::CWeaponLaptopGun( void )
{
}

void CWeaponLaptopGun::Precache( void )
{
	PrecacheModel( "models/weapons/laptopgun/v_laptopgun.mdl" );
	PrecacheModel( "models/weapons/laptopgun/w_laptopgun.mdl" );

	PrecacheMaterial( "sprites/hud/weaponicons/zmg" );
	PrecacheMaterial( "sprites/hud/ammoicons/ammo_9mm" );

	PrecacheScriptSound( "Weapon.SMG_Reload" );
	PrecacheScriptSound( "Weapon_zmg.Single" );
	PrecacheScriptSound( "Weapon_zmg.NPC_Single" );

#ifdef GAME_DLL
	UTIL_PrecacheOther( "npc_laptopsentry" );
#endif

	BaseClass::Precache();
}

//-----------------------------------------------------------------------------
// Secondary fire (RB on a split screen controller) is handled here rather than by the base
// class, so nothing in the base runs on a weapon that has just been thrown away.
//-----------------------------------------------------------------------------
void CWeaponLaptopGun::ItemPostFrame( void )
{
	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );
	if ( pPlayer && ( pPlayer->m_nButtons & IN_ATTACK2 ) && !m_bInReload && m_flNextSecondaryAttack <= gpGlobals->curtime )
	{
		SecondaryAttack();
		return;
	}

	BaseClass::ItemPostFrame();
}

//-----------------------------------------------------------------------------
// Secondary fire: throw the laptop as a sentry gun. Silent, no muzzle flash, no autoaim.
// The server does it all (the client only waits): the sentry takes up to 200 of the gun's
// rounds (the clip first, then the 9mm reserve) and the player loses the weapon.
//-----------------------------------------------------------------------------
void CWeaponLaptopGun::SecondaryAttack( void )
{
	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );
	if ( !pPlayer )
		return;

	m_flNextPrimaryAttack = m_flNextSecondaryAttack = gpGlobals->curtime + 0.5f;

#ifdef GAME_DLL
	const int reserve = pPlayer->GetAmmoCount( m_iPrimaryAmmoType );
	const int clip = MAX( 0, m_iClip1.Get() );
	const int load = MIN( LAPTOPSENTRY_MAX_AMMO, clip + reserve );

	if ( !CGELaptopSentry::Deploy( pPlayer, load ) )
		return;

	// Take the rounds: the clip first, the rest from the 9mm reserve (the player keeps any more)
	const int fromReserve = MAX( 0, load - clip );
	if ( fromReserve > 0 )
		pPlayer->RemoveAmmo( fromReserve, m_iPrimaryAmmoType );
	m_iClip1 = 0;

	// Discard the laptop (Perfect Dark's "discard on throw")
	pPlayer->RemovePlayerItem( this );
	pPlayer->SwitchToNextBestWeapon( NULL );
	UTIL_Remove( this );
#endif
}
