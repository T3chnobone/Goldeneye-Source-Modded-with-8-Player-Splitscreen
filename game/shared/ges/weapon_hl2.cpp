///////////// Copyright 2026 GoldenEye: Source. All rights reserved. /////////////
//
//   Project     : Shared (GES)
//   File        : weapon_hl2.cpp
//   Description :
//      Half-Life 2's weapons as GoldenEye weapons (see ge_hl2weapons.h): GoldenEye's
//      firing, damage, reloading and player animations, with HL2's models, sounds and
//      magazines. The RPG and the frag grenade are at the end of
//      weapon_rocket_launcher.cpp and weapon_grenade.cpp.
//
//      Their scripts are written by the menu's import (ge_hl2dm_import.cpp).
//
////////////////////////////////////////////////////////////////////////////
#include "cbase.h"
#include "npcevent.h"
#include "in_buttons.h"
#include "ge_weaponautomatic.h"
#include "ge_weaponpistol.h"
#include "ge_weaponmelee.h"
#include "weapon_shotgun.h"
#include "weapon_mines.h"

#ifdef CLIENT_DLL
	#include "c_ge_player.h"

	#define CWeaponHL2SMG1			C_WeaponHL2SMG1
	#define CWeaponHL2Pistol		C_WeaponHL2Pistol
	#define CWeaponHL2357			C_WeaponHL2357
	#define CWeaponHL2AR2			C_WeaponHL2AR2
	#define CWeaponHL2Shotgun		C_WeaponHL2Shotgun
	#define CWeaponHL2Crossbow		C_WeaponHL2Crossbow
	#define CWeaponHL2Slam			C_WeaponHL2Slam
	#define CWeaponHL2Crowbar		C_WeaponHL2Crowbar
	#define CWeaponHL2Stunstick		C_WeaponHL2Stunstick
	#define CWeaponHL2PhysCannon	C_WeaponHL2PhysCannon
#else
	#include "ge_player.h"
	#include "gemp_player.h"
	#include "gemp_gamerules.h"
	#include "npc_gebase.h"
	#include "ge_tokenmanager.h"
	#include "grenade_shell.h"
	#include "npc_hl2bolt.h"
	#include "player_pickup.h"
	#include "ilagcompensationmanager.h"
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

// What every one of them needs, with nothing of its own to send
#define HL2WEAPON_TABLES( name, entity ) \
	IMPLEMENT_NETWORKCLASS_ALIASED( name, DT_##name ) \
	BEGIN_NETWORK_TABLE( C##name, DT_##name ) \
	END_NETWORK_TABLE() \
	BEGIN_PREDICTION_DATA( C##name ) \
	END_PREDICTION_DATA() \
	LINK_ENTITY_TO_CLASS( entity, C##name ); \
	PRECACHE_WEAPON_REGISTER( entity );

#ifdef GAME_DLL
// A bot's weapon is held by its NPC, what it throws belongs to its player
static CBaseCombatCharacter *HL2Thrower( CBaseCombatCharacter *pOwner )
{
	if ( pOwner->IsNPC() )
	{
		CNPC_GEBase *pNPC = (CNPC_GEBase*) pOwner;
		if ( pNPC->GetBotPlayer() )
			return pNPC->GetBotPlayer();
	}
	return pOwner;
}

// Somewhere by the gun to fire a projectile from, that isn't in a wall
static Vector HL2MuzzlePosition( CBaseCombatCharacter *pOwner, float forward, float right, float up )
{
	Vector vForward, vRight, vUp;
	AngleVectors( pOwner->EyeAngles(), &vForward, &vRight, &vUp );

	const Vector vecEye = pOwner->Weapon_ShootPosition();
	if ( !pOwner->IsPlayer() )
		return vecEye;

	const Vector vecSrc = vecEye + vForward * forward + vRight * right + vUp * up;

	trace_t tr;
	UTIL_TraceHull( vecEye, vecSrc, -Vector( 3, 3, 3 ), Vector( 3, 3, 3 ), MASK_SOLID, pOwner, COLLISION_GROUP_NONE, &tr );
	return tr.DidHit() ? tr.endpos : vecSrc;
}
#endif

// How GoldenEye's characters hold them
#define HL2WEAPON_ACTS( hold, crouch, fire, draw, reload ) \
	{ ACT_MP_STAND_IDLE,				ACT_GES_IDLE_##hold,					false }, \
	{ ACT_MP_CROUCH_IDLE,				ACT_HL2MP_IDLE_CROUCH_##crouch,			false }, \
	{ ACT_MP_RUN,						ACT_GES_RUN_##hold,						false }, \
	{ ACT_MP_WALK,						ACT_GES_WALK_##hold,					false }, \
	{ ACT_MP_CROUCHWALK,				ACT_HL2MP_WALK_CROUCH_##crouch,			false }, \
	{ ACT_MP_ATTACK_STAND_PRIMARYFIRE,	ACT_GES_GESTURE_RANGE_ATTACK_##fire,	false }, \
	{ ACT_GES_ATTACK_RUN_PRIMARYFIRE,	ACT_GES_GESTURE_RANGE_ATTACK_##fire,	false }, \
	{ ACT_MP_ATTACK_CROUCH_PRIMARYFIRE,	ACT_GES_GESTURE_RANGE_ATTACK_##fire,	false }, \
	{ ACT_GES_DRAW,						ACT_GES_GESTURE_DRAW_##draw,			false }, \
	{ ACT_MP_RELOAD_STAND,				ACT_GES_GESTURE_RELOAD_##reload,		false }, \
	{ ACT_MP_RELOAD_CROUCH,				ACT_GES_GESTURE_RELOAD_##reload,		false }, \
	{ ACT_MP_JUMP,						ACT_GES_JUMP_##hold,					false }, \
	{ ACT_GES_CJUMP,					ACT_GES_CJUMP_##hold,					false },

//------------------------------------------------------------------------------------------
//
// SMG: secondary fire launches a grenade that goes off on whatever it hits
//
class CWeaponHL2SMG1 : public CGEWeaponAutomatic
{
public:
	DECLARE_CLASS( CWeaponHL2SMG1, CGEWeaponAutomatic );
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();
	DECLARE_ACTTABLE();

	CWeaponHL2SMG1( void ) { }

	virtual GEWeaponID GetWeaponID( void ) const { return WEAPON_HL2_SMG1; }

	virtual void Precache( void )
	{
		if ( !HL2CanPrecache() )
			return;
		PrecacheModel( "models/items/ar2_grenade.mdl" );
#ifdef GAME_DLL
		UTIL_PrecacheOther( "npc_shell" );
#endif
		BaseClass::Precache();
	}

	virtual void SecondaryAttack( void );

private:
	CWeaponHL2SMG1( const CWeaponHL2SMG1 & );
};

HL2WEAPON_TABLES( WeaponHL2SMG1, weapon_hl2_smg1 )

acttable_t CWeaponHL2SMG1::m_acttable[] =
{
	HL2WEAPON_ACTS( AR33, SMG1, AR33, RIFLE, AR33 )
};
IMPLEMENT_ACTTABLE( CWeaponHL2SMG1 );

#define HL2SMG_GRENADE_DAMAGE	400
#define HL2SMG_GRENADE_RADIUS	110

void CWeaponHL2SMG1::SecondaryAttack( void )
{
	// Only players use this, bots just shoot
	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );
	if ( !pPlayer || pPlayer->GetAmmoCount( m_iSecondaryAmmoType ) <= 0 )
		return;

	if ( m_bInReload )
		m_bInReload = false;

	WeaponSound( WPN_DOUBLE );
	SendWeaponAnim( ACT_VM_SECONDARYATTACK );
	pPlayer->SetAnimation( PLAYER_ATTACK1 );
	ToGEPlayer( pPlayer )->DoAnimationEvent( PLAYERANIMEVENT_ATTACK_PRIMARY );
	pPlayer->ViewPunch( QAngle( -4.0f, 0, 0 ) );

	pPlayer->RemoveAmmo( 1, m_iSecondaryAmmoType );

#ifdef GAME_DLL
	Vector vForward, vUp, vecThrow;
	AngleVectors( pPlayer->EyeAngles(), &vForward, NULL, &vUp );
	pPlayer->GetVelocity( &vecThrow, NULL );
	vecThrow += vForward * 1050.0f + vUp * 100.0f;

	QAngle angAiming;
	VectorAngles( vecThrow, angAiming );

	CGEShell *pShell = (CGEShell*)CBaseEntity::CreateNoSpawn( "npc_shell", HL2MuzzlePosition( pPlayer, 12.0f, 4.0f, -4.0f ), angAiming, NULL );
	if ( pShell )
	{
		pShell->SetWeaponID( GetWeaponID() );
		DispatchSpawn( pShell );

		pShell->SetThrower( pPlayer );
		pShell->SetOwnerEntity( pPlayer );
		pShell->SetSourceWeapon( this );
		pShell->SetVelocity( vecThrow, AngularImpulse( 0, 0, 0 ) );

		if ( pPlayer->GetTeamNumber() == TEAM_JANUS )
			pShell->SetCollisionGroup( COLLISION_GROUP_GRENADE_JANUS );
		else if ( pPlayer->GetTeamNumber() == TEAM_MI6 )
			pShell->SetCollisionGroup( COLLISION_GROUP_GRENADE_MI6 );

		pShell->SetDamage( HL2SMG_GRENADE_DAMAGE );
		pShell->SetDamageRadius( HL2SMG_GRENADE_RADIUS );

		// Tell the owner what we threw to implement anti-spamming
		ToGEMPPlayer( pPlayer )->AddThrownObject( pShell );
	}
#endif

	m_flNextPrimaryAttack = gpGlobals->curtime + 0.5f;
	m_flNextSecondaryAttack = gpGlobals->curtime + 1.0f;
}

//------------------------------------------------------------------------------------------
//
// 9mm pistol
//
class CWeaponHL2Pistol : public CGEWeaponPistol
{
public:
	DECLARE_CLASS( CWeaponHL2Pistol, CGEWeaponPistol );
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();
	DECLARE_ACTTABLE();

	CWeaponHL2Pistol( void ) { }

	virtual GEWeaponID GetWeaponID( void ) const { return WEAPON_HL2_PISTOL; }

	virtual void Precache( void )
	{
		if ( !HL2CanPrecache() )
			return;
		BaseClass::Precache();
	}

private:
	CWeaponHL2Pistol( const CWeaponHL2Pistol & );
};

HL2WEAPON_TABLES( WeaponHL2Pistol, weapon_hl2_pistol )

acttable_t CWeaponHL2Pistol::m_acttable[] =
{
	HL2WEAPON_ACTS( PISTOL, PISTOL, PISTOL, PISTOL, PISTOL )
	{ ACT_GES_DRAW_RUN,					ACT_GES_GESTURE_DRAW_PISTOL_RUN,		false },
};
IMPLEMENT_ACTTABLE( CWeaponHL2Pistol );

//------------------------------------------------------------------------------------------
//
// .357 Magnum
//
class CWeaponHL2357 : public CGEWeaponPistol
{
public:
	DECLARE_CLASS( CWeaponHL2357, CGEWeaponPistol );
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();
	DECLARE_ACTTABLE();

	CWeaponHL2357( void ) { }

	virtual GEWeaponID GetWeaponID( void ) const { return WEAPON_HL2_357; }

	virtual void Precache( void )
	{
		if ( !HL2CanPrecache() )
			return;
		BaseClass::Precache();
	}

private:
	CWeaponHL2357( const CWeaponHL2357 & );
};

HL2WEAPON_TABLES( WeaponHL2357, weapon_hl2_357 )

acttable_t CWeaponHL2357::m_acttable[] =
{
	HL2WEAPON_ACTS( PISTOL, PISTOL, PISTOL, PISTOL, PISTOL )
	{ ACT_GES_DRAW_RUN,					ACT_GES_GESTURE_DRAW_PISTOL_RUN,		false },
};
IMPLEMENT_ACTTABLE( CWeaponHL2357 );

//------------------------------------------------------------------------------------------
//
// Pulse rifle (without its energy ball: it has no secondary fire)
//
class CWeaponHL2AR2 : public CGEWeaponAutomatic
{
public:
	DECLARE_CLASS( CWeaponHL2AR2, CGEWeaponAutomatic );
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();
	DECLARE_ACTTABLE();

	CWeaponHL2AR2( void ) { }

	virtual GEWeaponID GetWeaponID( void ) const { return WEAPON_HL2_AR2; }

	virtual void Precache( void )
	{
		if ( !HL2CanPrecache() )
			return;
		BaseClass::Precache();
	}

private:
	CWeaponHL2AR2( const CWeaponHL2AR2 & );
};

HL2WEAPON_TABLES( WeaponHL2AR2, weapon_hl2_ar2 )

acttable_t CWeaponHL2AR2::m_acttable[] =
{
	HL2WEAPON_ACTS( PHANTOM, AR2, PHANTOM, RIFLE, PHANTOM )
};
IMPLEMENT_ACTTABLE( CWeaponHL2AR2 );

//------------------------------------------------------------------------------------------
//
// Shotgun: pumped after every shot, loaded shell by shell (firing stops the loading), and
// secondary fire shoots two shells at once
//
class CWeaponHL2Shotgun : public CWeaponShotgun
{
public:
	DECLARE_CLASS( CWeaponHL2Shotgun, CWeaponShotgun );
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();

	CWeaponHL2Shotgun( void )
	{
		m_bReloadsSingly = true;
		m_flPumpTime = 0.0f;
	}

	virtual GEWeaponID GetWeaponID( void ) const { return WEAPON_HL2_SHOTGUN; }

	virtual void Precache( void )
	{
		if ( !HL2CanPrecache() )
			return;
		BaseClass::Precache();
	}

	virtual void PrimaryAttack( void );
	virtual void SecondaryAttack( void );
	virtual void ItemPostFrame( void );
	virtual bool Reload( void );
	virtual void FinishReload( void );
	virtual bool Deploy( void );

	// Its model has no loose shells to show
	virtual void CalculateShellVis( bool fillclip ) { }

private:
	CNetworkVar( float, m_flPumpTime );	// When to pump it, 0 when there is no need

	CWeaponHL2Shotgun( const CWeaponHL2Shotgun & );
};

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponHL2Shotgun, DT_WeaponHL2Shotgun )

BEGIN_NETWORK_TABLE( CWeaponHL2Shotgun, DT_WeaponHL2Shotgun )
#ifdef CLIENT_DLL
	RecvPropTime( RECVINFO( m_flPumpTime ) ),
#else
	SendPropTime( SENDINFO( m_flPumpTime ) ),
#endif
END_NETWORK_TABLE()

#ifdef CLIENT_DLL
BEGIN_PREDICTION_DATA( CWeaponHL2Shotgun )
	DEFINE_PRED_FIELD_TOL( m_flPumpTime, FIELD_FLOAT, FTYPEDESC_INSENDTABLE, TD_MSECTOLERANCE ),
END_PREDICTION_DATA()
#endif

LINK_ENTITY_TO_CLASS( weapon_hl2_shotgun, CWeaponHL2Shotgun );
PRECACHE_WEAPON_REGISTER( weapon_hl2_shotgun );

#define HL2SHOTGUN_PUMP_DELAY		0.33f	// The firing animation
#define HL2SHOTGUN_DOUBLE_DELAY		0.5f
#define HL2SHOTGUN_PUMP_DURATION	0.54f

void CWeaponHL2Shotgun::PrimaryAttack( void )
{
	if ( !ToBasePlayer( GetOwner() ) )
		return;

	BaseClass::PrimaryAttack();

	m_flPumpTime = gpGlobals->curtime + HL2SHOTGUN_PUMP_DELAY;
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;
}

void CWeaponHL2Shotgun::SecondaryAttack( void )
{
	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );
	if ( !pPlayer || m_bInReload || m_flNextPrimaryAttack > gpGlobals->curtime )
		return;

	if ( m_iClip1 <= 0 )
	{
		HandleFireOnEmpty();
		m_flNextSecondaryAttack = gpGlobals->curtime + 0.3f;
		return;
	}
	if ( m_iClip1 == 1 )
	{
		PrimaryAttack();
		return;
	}

	WeaponSound( WPN_DOUBLE );
	pPlayer->DoMuzzleFlash();
	SendWeaponAnim( ACT_VM_SECONDARYATTACK );
	pPlayer->SetAnimation( PLAYER_ATTACK1 );
	ToGEPlayer( pPlayer )->DoAnimationEvent( PLAYERANIMEVENT_ATTACK_PRIMARY );

	m_iClip1 -= 2;
	m_flPumpTime = gpGlobals->curtime + HL2SHOTGUN_DOUBLE_DELAY;
	m_flNextPrimaryAttack = gpGlobals->curtime + HL2SHOTGUN_DOUBLE_DELAY + HL2SHOTGUN_PUMP_DURATION;
	m_flSoonestPrimaryAttack = m_flNextPrimaryAttack;
	m_flNextSecondaryAttack = m_flNextPrimaryAttack;

	AddViewKick();
	AddViewKick();
	RecordShotFired( 2 );

	// One pattern of pellets per shell, side by side (a pattern has five places)
	const Vector vecSrc = pPlayer->Weapon_ShootPosition();
	const Vector vecAiming = pPlayer->GetAutoaimVector( AUTOAIM_10DEGREES );
	Vector vRight, vUp;
	VectorVectors( vecAiming, vRight, vUp );
	for ( int i = 0; i < 2; i++ )
	{
		Vector vecDir = vecAiming + vRight * ( i ? 0.012f : -0.012f );
		VectorNormalize( vecDir );
		PrepareFireBullets( 5, pPlayer, vecSrc, vecDir, true );
	}
}

void CWeaponHL2Shotgun::ItemPostFrame( void )
{
	if ( m_flPumpTime > 0.0f && m_flPumpTime <= gpGlobals->curtime )
	{
		m_flPumpTime = 0.0f;
		WeaponSound( SPECIAL1 );
		SendWeaponAnim( ACT_SHOTGUN_PUMP );
	}

	BaseClass::ItemPostFrame();
}

bool CWeaponHL2Shotgun::Reload( void )
{
	// Pump it first
	if ( m_flPumpTime > 0.0f || m_flNextPrimaryAttack > gpGlobals->curtime )
		return false;

	// The first shell: start the player's reload animation too
	if ( !m_bInReload )
		return BaseClass::Reload();

	// The next ones
	return DefaultReload( GetMaxClip1(), GetMaxClip2(), ACT_VM_RELOAD );
}

void CWeaponHL2Shotgun::FinishReload( void )
{
	const bool bWasReloading = m_bInReload;

	BaseClass::FinishReload();

	if ( bWasReloading && GetOwner() && GetOwner()->IsPlayer() )
		SendWeaponAnim( ACT_SHOTGUN_RELOAD_FINISH );
}

bool CWeaponHL2Shotgun::Deploy( void )
{
	m_flPumpTime = 0.0f;
	m_bInReload = false;
	return BaseClass::Deploy();
}

//------------------------------------------------------------------------------------------
//
// Crossbow: one bolt at a time, which flies (npc_hl2bolt). Aiming zooms in (its script).
//
class CWeaponHL2Crossbow : public CGEWeaponPistol
{
public:
	DECLARE_CLASS( CWeaponHL2Crossbow, CGEWeaponPistol );
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();
	DECLARE_ACTTABLE();

	CWeaponHL2Crossbow( void )
	{
		m_fMinRange1 = 100;
		m_fMaxRange1 = 4000;
	}

	virtual GEWeaponID GetWeaponID( void ) const { return WEAPON_HL2_CROSSBOW; }

	virtual void Precache( void )
	{
		if ( !HL2CanPrecache() )
			return;
		PrecacheModel( "models/crossbow_bolt.mdl" );
#ifdef GAME_DLL
		UTIL_PrecacheOther( "npc_hl2bolt" );
#endif
		BaseClass::Precache();
	}

	virtual void PrimaryAttack( void );
#ifdef GAME_DLL
	virtual void FireNPCPrimaryAttack( CBaseCombatCharacter *pOperator, bool bUseWeaponAngles );
#endif

private:
	CWeaponHL2Crossbow( const CWeaponHL2Crossbow & );
};

HL2WEAPON_TABLES( WeaponHL2Crossbow, weapon_hl2_crossbow )

acttable_t CWeaponHL2Crossbow::m_acttable[] =
{
	HL2WEAPON_ACTS( SNIPERRIFLE, AR2, PHANTOM, RIFLE, AR33 )
};
IMPLEMENT_ACTTABLE( CWeaponHL2Crossbow );

void CWeaponHL2Crossbow::PrimaryAttack( void )
{
	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );
	if ( !pPlayer || m_iClip1 <= 0 || m_flSoonestPrimaryAttack > gpGlobals->curtime )
		return;

	m_flLastAttackTime = gpGlobals->curtime;
	m_flSoonestPrimaryAttack = gpGlobals->curtime + GetClickFireRate();
	m_flNextPrimaryAttack = gpGlobals->curtime + GetFireRate();

	// (No muzzle flash or smoke)
	WeaponSound( SINGLE );
	SendWeaponAnim( ACT_VM_PRIMARYATTACK );
	pPlayer->SetAnimation( PLAYER_ATTACK1 );
	ToGEPlayer( pPlayer )->DoAnimationEvent( PLAYERANIMEVENT_ATTACK_PRIMARY );

	m_iClip1 -= 1;

#ifdef GAME_DLL
	// From beside the eye, towards what the crosshair is on
	const Vector vecEye = pPlayer->Weapon_ShootPosition();
	const Vector vecAiming = pPlayer->GetAutoaimVector( AUTOAIM_5DEGREES );
	const Vector vecSrc = HL2MuzzlePosition( pPlayer, 10.0f, 2.0f, -2.0f );

	trace_t tr;
	UTIL_TraceLine( vecEye, vecEye + vecAiming * MAX_TRACE_LENGTH, MASK_SHOT, pPlayer, COLLISION_GROUP_NONE, &tr );
	Vector vecDir = tr.endpos - vecSrc;
	if ( VectorNormalize( vecDir ) < 64.0f )
		vecDir = vecAiming;

	CGEHL2Bolt::Fire( pPlayer, pPlayer, this, vecSrc, vecDir, GetGEWpnData().m_iDamage );
#endif

	AddViewKick();
}

#ifdef GAME_DLL
void CWeaponHL2Crossbow::FireNPCPrimaryAttack( CBaseCombatCharacter *pOperator, bool bUseWeaponAngles )
{
	CAI_BaseNPC *npc = pOperator->MyNPCPointer();
	if ( !npc || m_iClip1 <= 0 )
		return;

	WeaponSound( SINGLE_NPC );
	m_iClip1 -= 1;

	const Vector vecSrc = pOperator->Weapon_ShootPosition();
	Vector vecDir = npc->GetActualShootTrajectory( vecSrc );
	VectorNormalize( vecDir );
	CGEHL2Bolt::Fire( pOperator, HL2Thrower( pOperator ), this, vecSrc + vecDir * 24.0f, vecDir, GetGEWpnData().m_iDamage );
}
#endif

//------------------------------------------------------------------------------------------
//
// SLAM: GoldenEye's remote mine in HL2's hands (the detonator is the watch)
//
class CWeaponHL2Slam : public CWeaponRemoteMine
{
public:
	DECLARE_CLASS( CWeaponHL2Slam, CWeaponRemoteMine );
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();

	CWeaponHL2Slam( void ) { }

	virtual GEWeaponID GetWeaponID( void ) const { return WEAPON_HL2_SLAM; }

	virtual void Precache( void )
	{
		if ( !HL2CanPrecache() )
			return;
		PrecacheModel( "models/weapons/w_slam.mdl" );
		BaseClass::Precache();
	}

	virtual bool SendWeaponAnim( int iActivity );
	virtual void WeaponIdle( void );
	virtual void PrimaryAttack( void );

private:
	CWeaponHL2Slam( const CWeaponHL2Slam & );
};

HL2WEAPON_TABLES( WeaponHL2Slam, weapon_hl2_slam )

void CWeaponHL2Slam::PrimaryAttack( void )
{
	const float flNext = m_flNextPrimaryAttack;
	BaseClass::PrimaryAttack();

	// GoldenEye's hands make the throwing sound themselves
	if ( !m_bWatchDeployed && m_flNextPrimaryAttack != flNext )
		WeaponSound( SINGLE );
}

bool CWeaponHL2Slam::SendWeaponAnim( int iActivity )
{
	switch ( iActivity )
	{
	case ACT_VM_DRAW:
	case ACT_VM_WATCH_TO_MINE:		iActivity = ACT_SLAM_THROW_DRAW;			break;
	case ACT_VM_IDLE:				iActivity = ACT_SLAM_THROW_IDLE;			break;
	case ACT_VM_PRIMARYATTACK:		iActivity = ACT_SLAM_THROW_THROW;			break;
	case ACT_VM_WATCH_DRAW:
	case ACT_VM_MINE_TO_WATCH:		iActivity = ACT_SLAM_DETONATOR_DRAW;		break;
	case ACT_VM_WATCH_IDLE:			iActivity = ACT_SLAM_DETONATOR_IDLE;		break;
	case ACT_VM_WATCH_DETONATE:		iActivity = ACT_SLAM_DETONATOR_DETONATE;	break;
	}
	return BaseClass::SendWeaponAnim( iActivity );
}

void CWeaponHL2Slam::WeaponIdle( void )
{
	// Thrown one: take out the next
	if ( HasWeaponIdleTimeElapsed() && !m_bWatchDeployed && GetActivity() == ACT_SLAM_THROW_THROW )
	{
		SendWeaponAnim( ACT_SLAM_THROW_THROW2 );
		return;
	}
	BaseClass::WeaponIdle();
}

//------------------------------------------------------------------------------------------
//
// Crowbar, and what the other two melee weapons share with it
//
class CWeaponHL2Crowbar : public CGEWeaponMelee
{
public:
	DECLARE_CLASS( CWeaponHL2Crowbar, CGEWeaponMelee );
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();
	DECLARE_ACTTABLE();

	CWeaponHL2Crowbar( void ) { }

	virtual GEWeaponID GetWeaponID( void ) const { return WEAPON_HL2_CROWBAR; }

	virtual void Precache( void )
	{
		if ( !HL2CanPrecache() )
			return;
		BaseClass::Precache();
	}

	virtual float GetRange( void ) { return 75.0f; }

#ifdef GAME_DLL
	// Bots hit from their animations
	virtual void Operator_HandleAnimEvent( animevent_t *pEvent, CBaseCombatCharacter *pOperator );
#endif

private:
	CWeaponHL2Crowbar( const CWeaponHL2Crowbar & );
};

HL2WEAPON_TABLES( WeaponHL2Crowbar, weapon_hl2_crowbar )

acttable_t CWeaponHL2Crowbar::m_acttable[] =
{
	{ ACT_MP_STAND_IDLE,				ACT_GES_IDLE_KNIFE,						false },
	{ ACT_MP_CROUCH_IDLE,				ACT_HL2MP_IDLE_CROUCH_MELEE,			false },
	{ ACT_MP_RUN,						ACT_GES_RUN_KNIFE,						false },
	{ ACT_MP_WALK,						ACT_GES_WALK_KNIFE,						false },
	{ ACT_MP_CROUCHWALK,				ACT_HL2MP_WALK_CROUCH_MELEE,			false },
	{ ACT_MP_ATTACK_STAND_PRIMARYFIRE,	ACT_GES_GESTURE_RANGE_ATTACK_KNIFE,		true },
	{ ACT_GES_ATTACK_RUN_PRIMARYFIRE,	ACT_GES_GESTURE_RANGE_ATTACK_KNIFE,		true },
	{ ACT_MP_ATTACK_CROUCH_PRIMARYFIRE,	ACT_GES_GESTURE_RANGE_ATTACK_KNIFE,		true },
	{ ACT_GES_DRAW,						ACT_GES_GESTURE_DRAW_KNIFE,				false },
	{ ACT_MP_RELOAD_STAND,				ACT_HL2MP_GESTURE_RELOAD_MELEE,			false },
	{ ACT_MP_RELOAD_CROUCH,				ACT_HL2MP_GESTURE_RELOAD_MELEE,			false },
	{ ACT_MP_JUMP,						ACT_GES_JUMP_KNIFE,						false },
	{ ACT_GES_CJUMP,					ACT_GES_CJUMP_KNIFE,					false },
};
IMPLEMENT_ACTTABLE( CWeaponHL2Crowbar );

#ifdef GAME_DLL
void CWeaponHL2Crowbar::Operator_HandleAnimEvent( animevent_t *pEvent, CBaseCombatCharacter *pOperator )
{
	switch ( pEvent->event )
	{
	case EVENT_WEAPON_AR2:
		Swing( false );
		break;

	case EVENT_WEAPON_MELEE_HIT:
	{
		Vector vecDirection;
		AngleVectors( GetAbsAngles(), &vecDirection );
		const Vector vecStart = pOperator->Weapon_ShootPosition();
		CBaseEntity *pHurt = pOperator->CheckTraceHullAttack( vecStart, vecStart + vecDirection * GetRange(), Vector( -16, -16, -16 ), Vector( 36, 36, 36 ), GetGEWpnData().m_iDamage, DMG_CLUB );
		WeaponSound( pHurt ? MELEE_HIT : MELEE_MISS );
		break;
	}

	default:
		BaseClass::Operator_HandleAnimEvent( pEvent, pOperator );
		break;
	}
}
#endif

//------------------------------------------------------------------------------------------
//
// Stunstick: hits harder than the crowbar, and slower
//
class CWeaponHL2Stunstick : public CWeaponHL2Crowbar
{
public:
	DECLARE_CLASS( CWeaponHL2Stunstick, CWeaponHL2Crowbar );
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();

	CWeaponHL2Stunstick( void ) { }

	virtual GEWeaponID GetWeaponID( void ) const { return WEAPON_HL2_STUNSTICK; }

	virtual void Precache( void )
	{
		if ( !HL2CanPrecache() )
			return;
		BaseClass::Precache();
	}

private:
	CWeaponHL2Stunstick( const CWeaponHL2Stunstick & );
};

HL2WEAPON_TABLES( WeaponHL2Stunstick, weapon_hl2_stunstick )

//------------------------------------------------------------------------------------------
//
// Gravity gun: primary fire punts props, grenades and (with a little damage) players,
// secondary fire pulls things closer. It doesn't pick them up and carry them.
//
class CWeaponHL2PhysCannon : public CWeaponHL2Crowbar
{
public:
	DECLARE_CLASS( CWeaponHL2PhysCannon, CWeaponHL2Crowbar );
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();

	CWeaponHL2PhysCannon( void ) { }

	virtual GEWeaponID GetWeaponID( void ) const { return WEAPON_HL2_PHYSCANNON; }

	virtual void Precache( void )
	{
		if ( !HL2CanPrecache() )
			return;
		BaseClass::Precache();
	}

	virtual void ItemPostFrame( void );
	virtual void PrimaryAttack( void );
	virtual void SecondaryAttack( void );

private:
	CWeaponHL2PhysCannon( const CWeaponHL2PhysCannon & );
};

HL2WEAPON_TABLES( WeaponHL2PhysCannon, weapon_hl2_physcannon )

#define HL2PHYSCANNON_PUNT_RANGE	250.0f
#define HL2PHYSCANNON_PULL_RANGE	800.0f
#define HL2PHYSCANNON_MAX_MASS		250.0f

#ifdef GAME_DLL
// The physics object under the crosshair, if it's one the gravity gun can move
static IPhysicsObject *HL2PhysCannonObject( CBaseEntity *pEntity )
{
	if ( !pEntity || pEntity->IsPlayer() || pEntity->IsNPC() || pEntity->GetMoveType() != MOVETYPE_VPHYSICS )
		return NULL;

	// Flags, keys and such stay out of it
	if ( GEMPRules()->GetTokenManager()->IsValidToken( pEntity->GetClassname() ) )
		return NULL;

	IPhysicsObject *pPhys = pEntity->VPhysicsGetObject();
	if ( !pPhys || !pPhys->IsMoveable() || pPhys->GetMass() > HL2PHYSCANNON_MAX_MASS )
		return NULL;
	return pPhys;
}

static CBaseEntity *HL2PhysCannonTrace( CBasePlayer *pPlayer, float range, trace_t &tr )
{
	Vector vForward;
	AngleVectors( pPlayer->EyeAngles(), &vForward );
	const Vector vecSrc = pPlayer->Weapon_ShootPosition();

	UTIL_TraceLine( vecSrc, vecSrc + vForward * range, MASK_SHOT | CONTENTS_GRATE, pPlayer, COLLISION_GROUP_NONE, &tr );
	if ( !tr.m_pEnt || tr.m_pEnt->IsWorld() )
		UTIL_TraceHull( vecSrc, vecSrc + vForward * range, -Vector( 4, 4, 4 ), Vector( 4, 4, 4 ), MASK_SHOT | CONTENTS_GRATE, pPlayer, COLLISION_GROUP_NONE, &tr );

	return ( tr.m_pEnt && !tr.m_pEnt->IsWorld() ) ? tr.m_pEnt : NULL;
}
#endif

void CWeaponHL2PhysCannon::ItemPostFrame( void )
{
	CBasePlayer *pOwner = ToBasePlayer( GetOwner() );
	if ( !pOwner )
		return;

	if ( ( pOwner->m_nButtons & IN_ATTACK ) && m_flNextPrimaryAttack <= gpGlobals->curtime )
		PrimaryAttack();
	else if ( ( pOwner->m_nButtons & IN_ATTACK2 ) && m_flNextSecondaryAttack <= gpGlobals->curtime )
		SecondaryAttack();
	else
		WeaponIdle();
}

void CWeaponHL2PhysCannon::PrimaryAttack( void )
{
	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );
	if ( !pPlayer )
		return;

	m_flNextPrimaryAttack = m_flNextSecondaryAttack = gpGlobals->curtime + GetFireRate();

	WeaponSound( SINGLE );
	SendWeaponAnim( ACT_VM_PRIMARYATTACK );
	pPlayer->SetAnimation( PLAYER_ATTACK1 );
	ToGEPlayer( pPlayer )->DoAnimationEvent( PLAYERANIMEVENT_ATTACK_PRIMARY );
	AddViewKick();

#ifdef GAME_DLL
	trace_t tr;
	lagcompensation->StartLagCompensation( pPlayer, pPlayer->GetCurrentCommand() );
	CBaseEntity *pHit = HL2PhysCannonTrace( pPlayer, HL2PHYSCANNON_PUNT_RANGE, tr );
	lagcompensation->FinishLagCompensation( pPlayer );
	if ( !pHit )
		return;

	Vector vForward;
	AngleVectors( pPlayer->EyeAngles(), &vForward );

	IPhysicsObject *pPhys = HL2PhysCannonObject( pHit );
	if ( pPhys )
	{
		// Whoever it hits was hit by this player
		Pickup_OnPhysGunDrop( pHit, pPlayer, LAUNCHED_BY_CANNON );

		const float flMass = pPhys->GetMass();
		const float flSpeed = RemapValClamped( flMass, 20.0f, HL2PHYSCANNON_MAX_MASS, 1500.0f, 600.0f );
		pPhys->Wake();
		pPhys->ApplyForceCenter( ( vForward + Vector( 0, 0, 0.1f ) ) * flSpeed * flMass );
		return;
	}

	if ( pHit->m_takedamage == DAMAGE_NO )
		return;

	// Players, bots and breakable things
	CTakeDamageInfo info( pPlayer, pPlayer, GetGEWpnData().m_iDamage, DMG_CLUB );
	info.SetWeapon( this );
	CalculateMeleeDamageForce( &info, vForward, tr.endpos, 0.02f );

	ClearMultiDamage();
	pHit->DispatchTraceAttack( info, vForward, &tr );
	ApplyMultiDamage();

	const bool bTeammate = GEMPRules()->IsTeamplay() && pHit->GetTeamNumber() == pPlayer->GetTeamNumber();
	if ( ( pHit->IsPlayer() || pHit->IsNPC() ) && pHit->IsAlive() && !bTeammate )
		pHit->ApplyAbsVelocityImpulse( vForward * 350.0f + Vector( 0, 0, 120.0f ) );
#endif
}

void CWeaponHL2PhysCannon::SecondaryAttack( void )
{
	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );
	if ( !pPlayer )
		return;

	if ( pPlayer->m_afButtonPressed & IN_ATTACK2 )
		WeaponSound( SPECIAL1 );
	m_flNextSecondaryAttack = gpGlobals->curtime + 0.1f;

#ifdef GAME_DLL
	trace_t tr;
	IPhysicsObject *pPhys = HL2PhysCannonObject( HL2PhysCannonTrace( pPlayer, HL2PHYSCANNON_PULL_RANGE, tr ) );
	if ( !pPhys )
		return;

	// Towards just in front of the player, slowing down as it gets there
	Vector vForward;
	AngleVectors( pPlayer->EyeAngles(), &vForward );
	Vector vecTo = pPlayer->Weapon_ShootPosition() + vForward * 70.0f - tr.endpos;
	const float flDist = VectorNormalize( vecTo );

	Vector vecVelocity = vecTo * MIN( 500.0f, flDist * 4.0f );
	vecVelocity.z += 40.0f;	// Holds it up until the next pull
	pPhys->Wake();
	pPhys->SetVelocity( &vecVelocity, NULL );
#endif
}
