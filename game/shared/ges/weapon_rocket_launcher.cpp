///////////// Copyright © 2009, Goldeneye: Source. All rights reserved. /////////////
// 
// File: weapon_rocket_launcher.cpp
// Description:
//      Implements the Rocket Launcher weapon
//
// Created On: 12/5/2009
// Created By: Jonathan White <killermonkey01@gmail.com>
/////////////////////////////////////////////////////////////////////////////
#include "cbase.h"
#include "in_buttons.h"
#include "ge_weapon.h"
#include "ge_shareddefs.h"

#if defined( CLIENT_DLL )
	#include "c_ge_player.h"
	#include "c_gemp_player.h"
	#include "c_te_legacytempents.h"
	#include "ge_splitscreen_client.h"
#else
	#include "util.h"
	#include "gemp_player.h"
	#include "grenade_rocket.h"
	#include "ge_laserdot.h"
	#include "npc_gebase.h"
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#if defined( CLIENT_DLL )
	#define CGEWeaponRocketLauncher	C_GEWeaponRocketLauncher
#endif

//------------------------------------------------------------------------------------------
//
// GE Rocket Launcher weapon class
//
class CGEWeaponRocketLauncher : public CGEWeapon
{
public:
	DECLARE_CLASS( CGEWeaponRocketLauncher, CGEWeapon );

#if !defined( CLIENT_DLL )
	DECLARE_DATADESC();
#endif

	DECLARE_ACTTABLE();
	
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();
	
	CGEWeaponRocketLauncher( void );

	virtual GEWeaponID GetWeaponID( void ) const { return WEAPON_ROCKET_LAUNCHER; }

	virtual bool IsExplosiveWeapon() { return true; }

	virtual void PrimaryAttack( void );
	virtual void ItemPostFrame( void );
	virtual void OnReloadOffscreen( void );

	virtual void AddViewKick( void );

	virtual bool Deploy( void );
	virtual void Precache( void );

#ifdef GAME_DLL
	virtual int		CapabilitiesGet( void ) { return bits_CAP_WEAPON_RANGE_ATTACK1; }
	// NPC Functions
	virtual void	FireNPCPrimaryAttack( CBaseCombatCharacter *pOperator, bool bUseWeaponAngles );
#endif

protected:
	// check a throw from vecSrc.  If not valid, move the position back along the line to vecEye
	void	CheckLaunchPosition( const Vector &vecEye, Vector &vecSrc );
	virtual void	LaunchRocket( void );

#ifdef GAME_DLL
	// Where a player's rocket starts
	virtual Vector	GetPlayerLaunchPosition( CBaseCombatCharacter *pOwner, const Vector &vForward, const Vector &vRight, const Vector &vUp );
	// The rocket was just fired (pOwner: who gets the credit)
	virtual void	OnRocketLaunched( CGERocket *pRocket, CBaseCombatCharacter *pOwner ) { }
#endif

private:
	int		m_iRocketGroup;

	CNetworkVar( bool, m_bPreLaunch );
	CNetworkVar( float, m_flRocketSpawnTime );

private:
	CGEWeaponRocketLauncher( const CGEWeaponRocketLauncher & );
};

acttable_t	CGEWeaponRocketLauncher::m_acttable[] = 
{
	{ ACT_MP_STAND_IDLE,				ACT_GES_IDLE_RL,						false },
	{ ACT_MP_CROUCH_IDLE,				ACT_HL2MP_IDLE_CROUCH_SHOTGUN,			false },

	{ ACT_MP_RUN,						ACT_GES_RUN_RL,						false },
	{ ACT_MP_WALK,						ACT_GES_WALK_RL,						false },
	{ ACT_MP_CROUCHWALK,				ACT_HL2MP_WALK_CROUCH_RPG,				false },

	{ ACT_MP_ATTACK_STAND_PRIMARYFIRE,	ACT_GES_GESTURE_RANGE_ATTACK_RL,		false },
	{ ACT_GES_ATTACK_RUN_PRIMARYFIRE,	ACT_GES_GESTURE_RANGE_ATTACK_RL,		false },
	{ ACT_MP_ATTACK_CROUCH_PRIMARYFIRE,	ACT_GES_GESTURE_RANGE_ATTACK_RL,		false },

	{ ACT_GES_DRAW,						ACT_GES_GESTURE_DRAW_RIFLE,				false },

	{ ACT_MP_RELOAD_STAND,				ACT_GES_GESTURE_RELOAD_PHANTOM,			false },
	{ ACT_MP_RELOAD_CROUCH,				ACT_GES_GESTURE_RELOAD_PHANTOM,			false },

	{ ACT_MP_JUMP,						ACT_GES_JUMP_RL,						false },
	{ ACT_GES_CJUMP,					ACT_GES_CJUMP_RL,						false },
};
IMPLEMENT_ACTTABLE(CGEWeaponRocketLauncher);

IMPLEMENT_NETWORKCLASS_ALIASED( GEWeaponRocketLauncher, DT_GEWeaponRocketLauncher )

BEGIN_NETWORK_TABLE( CGEWeaponRocketLauncher, DT_GEWeaponRocketLauncher )
#ifdef CLIENT_DLL
	RecvPropBool( RECVINFO( m_bPreLaunch ) ),
	RecvPropFloat( RECVINFO( m_flRocketSpawnTime ) ),
#else
	SendPropBool( SENDINFO( m_bPreLaunch ) ),
	SendPropFloat( SENDINFO( m_flRocketSpawnTime ) ),
#endif
END_NETWORK_TABLE()

#if !defined( CLIENT_DLL )
BEGIN_DATADESC( CGEWeaponRocketLauncher )
	DEFINE_FIELD( m_bPreLaunch, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_flRocketSpawnTime, FIELD_FLOAT ),
END_DATADESC()
#endif

#ifdef CLIENT_DLL
BEGIN_PREDICTION_DATA( CGEWeaponRocketLauncher )
	DEFINE_PRED_FIELD( m_bPreLaunch, FIELD_BOOLEAN, FTYPEDESC_INSENDTABLE ),
	DEFINE_PRED_FIELD( m_flRocketSpawnTime, FIELD_FLOAT, FTYPEDESC_INSENDTABLE ),

	DEFINE_PRED_FIELD_TOL( m_flRocketSpawnTime, FIELD_FLOAT, FTYPEDESC_INSENDTABLE, TD_MSECTOLERANCE ),
END_PREDICTION_DATA()
#endif

LINK_ENTITY_TO_CLASS( weapon_rocket_launcher, CGEWeaponRocketLauncher );
PRECACHE_WEAPON_REGISTER(weapon_rocket_launcher);

CGEWeaponRocketLauncher::CGEWeaponRocketLauncher( void )
{
	// NPC Ranging
	m_fMinRange1 = 300;
	m_fMaxRange1 = 5000;

	m_iRocketGroup = 0;
}

bool CGEWeaponRocketLauncher::Deploy( void )
{
	m_bPreLaunch = false;
	m_flRocketSpawnTime = -1;

	bool success = BaseClass::Deploy();

	if (m_iClip1 > 0)
		SwitchBodygroup(1, 0);
	else
		SwitchBodygroup(1, 1);

	return success;
}

void CGEWeaponRocketLauncher::Precache( void )
{
	PrecacheModel("models/weapons/rocket_launcher/v_rocket_launcher.mdl");
	PrecacheModel("models/weapons/rocket_launcher/w_rocket_launcher.mdl");

	PrecacheModel("models/weapons/rocket_launcher/w_rocket.mdl");
	PrecacheMaterial("models/weapons/w_models/w_gl/grenadeprojectile");

	PrecacheMaterial("sprites/hud/weaponicons/rocket_launcher");
	PrecacheMaterial("sprites/hud/ammoicons/ammo_rocket");

	PrecacheScriptSound("Weapon_RocketLauncher.Single");
	PrecacheScriptSound("Weapon_RocketLauncher.Ignite");

	BaseClass::Precache();
}

//-----------------------------------------------------------------------------
// Purpose: Put the rocket back on the end of the rocket launcher after we reload it.
//-----------------------------------------------------------------------------
void CGEWeaponRocketLauncher::OnReloadOffscreen(void)
{
	BaseClass::OnReloadOffscreen();

	CBaseCombatCharacter *pOwner = GetOwner();
	if (!pOwner)
		return;

	if (pOwner->GetActiveWeapon() == this)
		SwitchBodygroup(1, 0);
}

//-----------------------------------------------------------------------------
// Purpose: Prepare the launcher to fire
//-----------------------------------------------------------------------------
void CGEWeaponRocketLauncher::PrimaryAttack( void )
{
	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );
	if (!pPlayer)
		return;

	// If my clip is empty (and I use clips) start reload
	if ( UsesClipsForAmmo1() && !m_iClip1 ) 
	{
		Reload();
		return;
	}

	// Bring us back to center view
	pPlayer->ViewPunchReset();

	// Note that this is a primary attack and prepare the grenade attack to pause.
	m_bPreLaunch = true;
	SendWeaponAnim( GetPrimaryAttackActivity() );
	ToGEPlayer(pPlayer)->DoAnimationEvent( PLAYERANIMEVENT_ATTACK_PRIMARY );

	m_flRocketSpawnTime = gpGlobals->curtime + GetFireDelay();
	m_flNextPrimaryAttack = gpGlobals->curtime + GetFireRate();
}

void CGEWeaponRocketLauncher::ItemPostFrame( void )
{
	if( m_bPreLaunch && m_flRocketSpawnTime < gpGlobals->curtime )
	{
		LaunchRocket();
		m_bPreLaunch = false;
	}
	
	BaseClass::ItemPostFrame();
}

// Make sure we aren't going to throw the grenade INTO something!
void CGEWeaponRocketLauncher::CheckLaunchPosition( const Vector &vecEye, Vector &vecSrc )
{
	CBaseCombatCharacter *pOwner = GetOwner();
	if ( !pOwner )
		return;

	trace_t tr;
	UTIL_TraceHull( vecEye, vecSrc, -Vector(6,6,6), Vector(6,6,6), pOwner->PhysicsSolidMaskForEntity(), pOwner, pOwner->GetCollisionGroup(), &tr );
	
	if ( tr.DidHit() )
		vecSrc = tr.endpos;
}

#ifdef GAME_DLL
void CGEWeaponRocketLauncher::FireNPCPrimaryAttack( CBaseCombatCharacter *pOperator, bool bUseWeaponAngles )
{
	LaunchRocket();
}
#endif

#ifdef GAME_DLL
Vector CGEWeaponRocketLauncher::GetPlayerLaunchPosition( CBaseCombatCharacter *pOwner, const Vector &vForward, const Vector &vRight, const Vector &vUp )
{
	Vector vecSrc = pOwner->Weapon_ShootPosition();
	VectorMA( vecSrc, 4.5f, vRight, vecSrc ); // 3.0, 5.0
	VectorMA( vecSrc, 16.5f, vForward, vecSrc ); // 20, 19
	VectorMA( vecSrc, -5.25f, vUp, vecSrc ); // -2, -6, -5, 5.25

	CheckLaunchPosition( pOwner->EyePosition(), vecSrc );
	return vecSrc;
}
#endif

//-----------------------------------------------------------------------------
// Purpose: Launch a bounce/impact grenade
//-----------------------------------------------------------------------------
void CGEWeaponRocketLauncher::LaunchRocket( void )
{
	CBaseCombatCharacter *pOwner = GetOwner();
	if ( !pOwner )
		return;

#ifndef CLIENT_DLL
	Vector	vForward, vRight, vUp;
	AngleVectors( pOwner->EyeAngles(), &vForward, &vRight, &vUp );

	// Manipulate the shoot position such that it is in front of our gun muzzle
	Vector vecSrc = pOwner->Weapon_ShootPosition();

	if ( pOwner->IsPlayer() )
	{
		vecSrc = GetPlayerLaunchPosition( pOwner, vForward, vRight, vUp );
	}
	else
	{
		VectorMA( vecSrc, 20.0, vForward, vecSrc );
		CheckLaunchPosition( pOwner->EyePosition(), vecSrc );
	}

	if ( pOwner->MyNPCPointer() )
		vForward = pOwner->MyNPCPointer()->GetActualShootTrajectory( vecSrc );

	QAngle angAiming;
	VectorAngles( vForward, angAiming );

	// The rocket starts out moving with its shooter (taken before an NPC becomes its bot player)
	const Vector vecOwnerVel = pOwner->GetAbsVelocity();

	// Convert us into a bot player :-D
	if ( pOwner->IsNPC() )
	{
		CNPC_GEBase *pNPC = (CNPC_GEBase*) pOwner;
		if ( pNPC->GetBotPlayer() )
			pOwner = pNPC->GetBotPlayer();
	}
	
	CGERocket *pRocket = (CGERocket*)CBaseEntity::CreateNoSpawn( "npc_rocket", vecSrc, angAiming, NULL );

	if ( pRocket )
	{
		pRocket->SetWeaponID( GetWeaponID() );
		DispatchSpawn( pRocket );

		pRocket->SetThrower( pOwner );
		pRocket->SetOwnerEntity( pOwner );
		pRocket->SetSourceWeapon(this);

		pRocket->SetDamage( GetGEWpnData().m_iDamage );
		pRocket->SetDamageRadius( GetGEWpnData().m_flDamageRadius );
		pRocket->SetInheritedVelocity( vecOwnerVel );

		if (pOwner->GetTeamNumber() == TEAM_JANUS)
			pRocket->SetCollisionGroup( COLLISION_GROUP_GRENADE_JANUS );
		else if (pOwner->GetTeamNumber() == TEAM_MI6)
			pRocket->SetCollisionGroup( COLLISION_GROUP_GRENADE_MI6 );

		// Tell the owner what we threw to implement anti-spamming
		if ( pOwner->IsPlayer() )
			ToGEMPPlayer( pOwner )->AddThrownObject( pRocket );

		OnRocketLaunched( pRocket, pOwner );
	}
#endif

	// Remove the rocket from our ammo pool
	m_iClip1 -= 1;
	WeaponSound( SINGLE );

	SwitchBodygroup(1, 1);

	//Add our view kick in
	AddViewKick();
}

void CGEWeaponRocketLauncher::AddViewKick( void )
{
	CBasePlayer *pPlayer  = ToBasePlayer( GetOwner() );
	
	if ( pPlayer == NULL )
		return;

	QAngle	viewPunch;

	viewPunch.x = SharedRandomFloat( "gerocketpax", GetGEWpnData().Kick.x_min, GetGEWpnData().Kick.x_max );
	viewPunch.y = SharedRandomFloat( "gerocketpay", GetGEWpnData().Kick.y_min, GetGEWpnData().Kick.y_max );
	viewPunch.z = 0.0f;

	//Add it to the view punch
	pPlayer->ViewPunch( viewPunch );
}

//------------------------------------------------------------------------------------------
//
// Half-Life 2's RPG (see ge_hl2weapons.h): GoldenEye's rocket launcher with HL2's models and
// sounds, guided by laser like HL2's: while it's held a red dot shows where the player aims
// (ge_laserdot.h), and the rocket steers to it until it hits something (CGERocket::SeekThink).
// Only one at a time: the next can't be loaded while one flies. A bot's flies straight.
//
// The blast is about twice GoldenEye's grenade (528 damage within 120 units): twice the damage,
// over twice the area. It's set here rather than by the weapon's script, so weapons that were
// imported earlier have it too.
#define HL2RPG_DAMAGE			1056.0f
#define HL2RPG_DAMAGE_RADIUS	170.0f

#if defined( CLIENT_DLL )
	#define CWeaponHL2RPG	C_WeaponHL2RPG
#endif

class CWeaponHL2RPG : public CGEWeaponRocketLauncher
{
public:
	DECLARE_CLASS( CWeaponHL2RPG, CGEWeaponRocketLauncher );
	DECLARE_NETWORKCLASS();
	DECLARE_PREDICTABLE();

	CWeaponHL2RPG( void ) { m_bRocketOut = false; }

	virtual GEWeaponID GetWeaponID( void ) const { return WEAPON_HL2_RPG; }

	virtual void Precache( void )
	{
		if ( !HL2CanPrecache() )
			return;
		PrecacheModel( "models/weapons/w_missile.mdl" );
#ifdef GAME_DLL
		UTIL_PrecacheOther( "env_ge_laserdot" );
#endif
		BaseClass::Precache();
	}

	// Its model has no separate rocket on the end to show or hide
	virtual void SwitchBodygroup( int group, int value ) { }

	// While a rocket is being steered the weapon stays out (even if that was the last one),
	// isn't reloaded and doesn't fire
	virtual bool HasAmmo( void )	{ return IsRocketOut() || BaseClass::HasAmmo(); }
	virtual bool Reload( void )		{ return IsRocketOut() ? false : BaseClass::Reload(); }
	virtual void PrimaryAttack( void )		{ if ( !IsRocketOut() ) BaseClass::PrimaryAttack(); }
	virtual void HandleFireOnEmpty( void )	{ if ( !IsRocketOut() ) BaseClass::HandleFireOnEmpty(); }
	virtual void ItemPostFrame( void );
#ifdef CLIENT_DLL
	virtual void AddViewmodelBob( CBaseViewModel *viewmodel, Vector &origin, QAngle &angles );
#endif

protected:
	virtual void LaunchRocket( void );
#ifdef GAME_DLL
	virtual Vector	GetPlayerLaunchPosition( CBaseCombatCharacter *pOwner, const Vector &vForward, const Vector &vRight, const Vector &vUp );
	virtual void	OnRocketLaunched( CGERocket *pRocket, CBaseCombatCharacter *pOwner );
#endif

private:
	// The holder has a rocket from this launcher in the air
	bool IsRocketOut( void );

	CNetworkVar( bool, m_bRocketOut );
#ifdef GAME_DLL
	CHandle<CGERocket>		m_hRocket;
	CHandle<CGELaserDot>	m_hLaserDot;
#endif

	CWeaponHL2RPG( const CWeaponHL2RPG & );
};

IMPLEMENT_NETWORKCLASS_ALIASED( WeaponHL2RPG, DT_WeaponHL2RPG )

BEGIN_NETWORK_TABLE( CWeaponHL2RPG, DT_WeaponHL2RPG )
#ifdef CLIENT_DLL
	RecvPropBool( RECVINFO( m_bRocketOut ) ),
#else
	SendPropBool( SENDINFO( m_bRocketOut ) ),
#endif
END_NETWORK_TABLE()

#ifdef CLIENT_DLL
BEGIN_PREDICTION_DATA( CWeaponHL2RPG )
	DEFINE_PRED_FIELD( m_bRocketOut, FIELD_BOOLEAN, FTYPEDESC_INSENDTABLE ),
END_PREDICTION_DATA()
#endif

#ifdef CLIENT_DLL
// Half-Life 2's launcher is held up at the side of the view, and its tube is a model
// with no back: it was made to run out of the side of a 4:3 - 16:9 screen. A wider view
// (2 players: top / bottom halves are 32:9) showed past the end of it, so it looked like
// half a tube lying sideways. There it's held lower, and the tube runs out of the bottom.
#define HL2RPG_VM_ASPECT_NORMAL	( 16.0f / 9.0f )
#define HL2RPG_VM_ASPECT_WIDE	2.4f	// the end of the tube is in sight from here
#define HL2RPG_VM_WIDE_DROP		9.0f

void CWeaponHL2RPG::AddViewmodelBob( CBaseViewModel *viewmodel, Vector &origin, QAngle &angles )
{
	// Before the bob turns the angles
	Vector up;
	AngleVectors( angles, NULL, NULL, &up );

	BaseClass::AddViewmodelBob( viewmodel, origin, angles );

	// The view it's drawn in is its viewer's
	int slot = 0;
	C_BaseEntity *pViewer = viewmodel ? viewmodel->GetOwner() : NULL;
	if ( pViewer && GESS_IsLocalGuest( pViewer ) )
		slot = ToGEMPPlayer( pViewer )->GetSplitSlot();

	GESSViewport_t vp;
	if ( !GESplitScreenClient()->GetViewport( slot, vp ) || vp.w <= 0 || vp.h <= 0 )
		return;

	const float flDrop = RemapValClamped( (float) vp.w / (float) vp.h, HL2RPG_VM_ASPECT_NORMAL, HL2RPG_VM_ASPECT_WIDE, 0.0f, HL2RPG_VM_WIDE_DROP );
	VectorMA( origin, -flDrop, up, origin );
}
#endif

bool CWeaponHL2RPG::IsRocketOut( void )
{
#ifdef GAME_DLL
	return m_hRocket && !m_hRocket->HasExploded() && GetOwner() && m_hRocket->GetThrower() == GetOwner();
#else
	return m_bRocketOut;
#endif
}

void CWeaponHL2RPG::ItemPostFrame( void )
{
#ifdef GAME_DLL
	m_bRocketOut = IsRocketOut();

	// The laser is on when there's a rocket to fire or to steer. (The dot goes by itself when
	// the weapon is put away.)
	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );
	if ( pPlayer )
	{
		const bool bLaser = m_bRocketOut || m_iClip1 > 0 || pPlayer->GetAmmoCount( m_iPrimaryAmmoType ) > 0;
		const bool bIsOn = m_hLaserDot && m_hLaserDot->IsGuiding( pPlayer, this );
		if ( bLaser && !bIsOn )
		{
			if ( m_hLaserDot )
				UTIL_Remove( m_hLaserDot );
			m_hLaserDot = CGELaserDot::Create( pPlayer, this );
		}
		else if ( !bLaser && bIsOn )
		{
			UTIL_Remove( m_hLaserDot );
			m_hLaserDot = NULL;
		}
	}
#endif

	BaseClass::ItemPostFrame();
}

void CWeaponHL2RPG::LaunchRocket( void )
{
	BaseClass::LaunchRocket();

#ifdef GAME_DLL
	m_bRocketOut = IsRocketOut();
#else
	// (predicted; the server says when it's gone)
	m_bRocketOut = true;
#endif
}

#ifdef GAME_DLL
Vector CWeaponHL2RPG::GetPlayerLaunchPosition( CBaseCombatCharacter *pOwner, const Vector &vForward, const Vector &vRight, const Vector &vUp )
{
	// HL2's place: slightly right of the crosshair
	const float flForward = 12.0f, flRight = 6.0f, flUp = -3.0f;
	const float flClear = 96.0f;
	const Vector vecHull( 6, 6, 6 );
	const Vector vecEye = pOwner->EyePosition();

	// In front of the middle of the view, or as far as there's room
	Vector vecCentre = pOwner->Weapon_ShootPosition() + vForward * flForward + vUp * flUp;
	CheckLaunchPosition( vecEye, vecCentre );

	// Then out to the right. If something's there, or close ahead of there and not ahead of the
	// middle, the rocket starts nearer to the middle.
	trace_t tr;
	UTIL_TraceHull( vecCentre, vecCentre + vForward * flClear, -vecHull, vecHull, MASK_SOLID, pOwner, COLLISION_GROUP_NONE, &tr );
	const float flCentreClear = tr.fraction;

	for ( float flSide = flRight; flSide > 0.0f; flSide -= 2.0f )
	{
		const Vector vecSide = vecCentre + vRight * flSide;
		UTIL_TraceHull( vecCentre, vecSide, -vecHull, vecHull, MASK_SOLID, pOwner, COLLISION_GROUP_NONE, &tr );
		if ( tr.startsolid || tr.fraction < 1.0f )
			continue;

		UTIL_TraceHull( vecSide, vecSide + vForward * flClear, -vecHull, vecHull, MASK_SOLID, pOwner, COLLISION_GROUP_NONE, &tr );
		// (a wall they face at a slant is a little nearer on one side: that's no obstacle)
		if ( !tr.startsolid && tr.fraction >= flCentreClear - 0.1f )
			return vecSide;
	}
	return vecCentre;
}

void CWeaponHL2RPG::OnRocketLaunched( CGERocket *pRocket, CBaseCombatCharacter *pOwner )
{
	m_hRocket = pRocket;
	pRocket->SetLauncher( this );
	pRocket->SetDamage( HL2RPG_DAMAGE );
	pRocket->SetDamageRadius( HL2RPG_DAMAGE_RADIUS );
}
#endif

LINK_ENTITY_TO_CLASS( weapon_hl2_rpg, CWeaponHL2RPG );
PRECACHE_WEAPON_REGISTER( weapon_hl2_rpg );
