///////////// Copyright (c) 2026, Goldeneye: Source. All rights reserved. /////////////
//
// File: npc_laptopsentry.cpp
// Description:
//      The deployed Laptop Gun (split screen's Laptop Gun cheat). See npc_laptopsentry.h.
//
//      Behaviour after Perfect Dark's laptop sentry: it sticks to the wall, floor or ceiling it
//      hits, idles sweeping slowly, notices an enemy in any direction (a full 360 degrees around
//      it) within range and line of sight, turns smoothly onto them and, with
//      a clear line of sight, fires quickly from alternate barrels at half a laptop gun bullet's
//      damage until its rounds run out. It never shoots its owner or their team mates (and
//      holds fire while one of them is in the way). Its kills are the owner's. Shooting it
//      enough blows it up. The owner can press Use on it to take the gun and its rounds back.
//
/////////////////////////////////////////////////////////////////////////////

#include "cbase.h"
#include "ammodef.h"
#include "explode.h"
#include "IEffects.h"
#include "in_buttons.h"
#include "ge_player.h"
#include "gemp_gamerules.h"
#include "gebot_player.h"
#include "npc_gebase.h"
#include "ge_utils.h"
#include "npc_laptopsentry.h"
#include "particle_parse.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

// The sentry's own original models (sources: splitscreen_resources/modelsrc/laptopgun). The
// gun is the laptop with a six-barrel gun at its front edge; its origin is its swivel pivot and
// it fires from its "muzzle" attachment. The tripod's origin is between its feet, and its swivel
// ball is LAPTOPSENTRY_PIVOT above that. Flying, the sentry is drawn as the gun alone.
#define LAPTOPSENTRY_GUN_MODEL		"models/weapons/laptopgun/laptopsentry_gun.mdl"
#define LAPTOPSENTRY_TRIPOD_MODEL	"models/weapons/laptopgun/laptopsentry_tripod.mdl"
#define LAPTOPSENTRY_PIVOT		6.0f
#define LAPTOPSENTRY_BOX_UP		7.0f	// Landed: the shootable box's centre, out from the surface
#define LAPTOPSENTRY_BOX		10.0f	// and its half size (covers the tripod and the turning gun)
#define LAPTOPSENTRY_THINK		0.05f
#define LAPTOPSENTRY_AIM_COS	0.9945f	// cos 6 degrees: on target enough to fire
#define LAPTOPSENTRY_BEHIND		-0.35f	// How far behind its surface it aims (20 degrees: the barrels just clear it)
#define LAPTOPSENTRY_FLY_HULL	4.0f

ConVar ge_laptopsentry_health( "ge_laptopsentry_health", "120", FCVAR_GAMEDLL, "Laptop Gun cheat: how much damage a deployed sentry takes before it blows up." );
ConVar ge_laptopsentry_damage( "ge_laptopsentry_damage", "16", FCVAR_GAMEDLL, "Laptop Gun cheat: damage of each sentry bullet (half a laptop gun bullet)." );
ConVar ge_laptopsentry_rof( "ge_laptopsentry_rof", "0.066", FCVAR_GAMEDLL, "Laptop Gun cheat: seconds between sentry shots." );
ConVar ge_laptopsentry_range( "ge_laptopsentry_range", "2000", FCVAR_GAMEDLL, "Laptop Gun cheat: how far a sentry sees and shoots (units)." );
ConVar ge_laptopsentry_spread( "ge_laptopsentry_spread", "0.035", FCVAR_GAMEDLL, "Laptop Gun cheat: sentry bullet spread." );
ConVar ge_laptopsentry_turnrate( "ge_laptopsentry_turnrate", "240", FCVAR_GAMEDLL, "Laptop Gun cheat: degrees a second a sentry turns onto a target." );
ConVar ge_laptopsentry_expdamage( "ge_laptopsentry_expdamage", "100", FCVAR_GAMEDLL, "Laptop Gun cheat: damage of a sentry's explosion." );
ConVar ge_laptopsentry_debug( "ge_laptopsentry_debug", "0", FCVAR_GAMEDLL, "Laptop Gun cheat: print what deployed sentries do to the console." );
#define LSDBG if ( ge_laptopsentry_debug.GetBool() ) Msg
ConVar ge_laptopsentry_expradius( "ge_laptopsentry_expradius", "140", FCVAR_GAMEDLL, "Laptop Gun cheat: radius of a sentry's explosion." );

BEGIN_DATADESC( CGELaptopSentry )
	DEFINE_FIELD( m_bInAir, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_bExploded, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_bAlerted, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_iAmmo, FIELD_INTEGER ),
	DEFINE_FIELD( m_hTarget, FIELD_EHANDLE ),
	DEFINE_FIELD( m_hGun, FIELD_EHANDLE ),

	DEFINE_THINKFUNC( SentryThink ),
	DEFINE_ENTITYFUNC( FlyTouch ),
END_DATADESC()

LINK_ENTITY_TO_CLASS( npc_laptopsentry, CGELaptopSentry );
LINK_ENTITY_TO_CLASS( laptopsentry_gun, CGELaptopSentryGun );

//-----------------------------------------------------------------------------
// The gun part
//-----------------------------------------------------------------------------
void CGELaptopSentryGun::Precache( void )
{
	BaseClass::Precache();
	PrecacheModel( LAPTOPSENTRY_GUN_MODEL );
}

void CGELaptopSentryGun::Spawn( void )
{
	Precache();
	BaseClass::Spawn();
	SetModel( LAPTOPSENTRY_GUN_MODEL );
	SetMoveType( MOVETYPE_NONE );
	SetSolid( SOLID_NONE );
	AddSolidFlags( FSOLID_NOT_SOLID );
	m_takedamage = DAMAGE_NO;
}

void CGELaptopSentryGun::Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
{
	if ( GetMoveParent() )
		GetMoveParent()->Use( pActivator, pCaller, useType, value );
}

int CGELaptopSentryGun::OnTakeDamage( const CTakeDamageInfo &info )
{
	return GetMoveParent() ? GetMoveParent()->OnTakeDamage( info ) : 0;
}

//-----------------------------------------------------------------------------
// The sentry (the tripod once landed)
//-----------------------------------------------------------------------------

CGELaptopSentry::CGELaptopSentry()
{
	m_bInAir = true;
	m_bExploded = false;
	m_bAlerted = false;
	m_iAmmo = 0;
	m_iBarrel = 0;
	m_vecNormal.Init( 0, 0, 1 );
	m_angRest.Init();
	m_angAim.Init();
	SetIdentityMatrix( m_matModelToBarrel );
	m_vecMuzzleLocal.Init( 16, 0, 0 );
	m_flSpawnTime = 0;
	m_flNextShot = 0;
	m_flNextTargetCheck = 0;
	m_flLastAlert = 0;
	m_flLastThink = 0;
	m_bParented = false;
	m_bMounted = false;
	SetIdentityMatrix( m_matMount );
	m_iGunMuzzle = 0;
}

void CGELaptopSentry::Precache( void )
{
	BaseClass::Precache();
	PrecacheModel( LAPTOPSENTRY_GUN_MODEL );
	PrecacheModel( LAPTOPSENTRY_TRIPOD_MODEL );
	UTIL_PrecacheOther( "laptopsentry_gun" );
	PrecacheParticleSystem( "muzzle_zmg" );
	PrecacheScriptSound( "Weapon_zmg.Single" );
	PrecacheScriptSound( "weapon_mines.Attach" );
	PrecacheScriptSound( "BaseCombatCharacter.AmmoPickup" );
}

void CGELaptopSentry::Spawn( void )
{
	Precache();
	BaseClass::Spawn();

	// Flying, it is just the gun
	SetModel( LAPTOPSENTRY_GUN_MODEL );

	// Which way the model's barrel points: the gun model's "muzzle" attachment, read with the
	// model unturned. The model is then turned so that attachment points where the sentry aims.
	SetAbsAngles( vec3_angle );
	InvalidateBoneCache();
	const int iMuzzle = LookupAttachment( "muzzle" );
	matrix3x4_t matMuzzle;
	if ( iMuzzle > 0 && GetAttachment( iMuzzle, matMuzzle ) )
	{
		Vector pos;
		MatrixGetColumn( matMuzzle, 3, pos );
		m_vecMuzzleLocal = pos - GetAbsOrigin();
		// The rotation part of the attachment (model space, as we are unturned)
		matrix3x4_t rot = matMuzzle;
		MatrixSetColumn( vec3_origin, 3, rot );
		// Its inverse (the transpose of a rotation) takes the barrel's frame back to the model's
		MatrixInvert( rot, m_matModelToBarrel );
		// And the muzzle position, in the barrel's frame
		Vector local;
		VectorRotate( m_vecMuzzleLocal, m_matModelToBarrel, local );
		m_vecMuzzleLocal = local;
	}

	LSDBG( "laptopsentry %d: muzzle attachment %d, muzzle %.1f %.1f %.1f in the barrel's frame\n", entindex(), iMuzzle, m_vecMuzzleLocal.x, m_vecMuzzleLocal.y, m_vecMuzzleLocal.z );

	SetSolid( SOLID_BBOX );
	SetSize( -Vector( 1, 1, 1 ) * LAPTOPSENTRY_FLY_HULL, Vector( 1, 1, 1 ) * LAPTOPSENTRY_FLY_HULL );
	SetMoveType( MOVETYPE_FLYGRAVITY );
	SetCollisionGroup( COLLISION_GROUP_MINE );	// Flies through people, and they don't bump into it
	SetGravity( 1.0f );

	// So NPC's can "see" us
	AddFlag( FL_OBJECT );

	m_takedamage = DAMAGE_YES;
	m_iHealth = MAX( 1, ge_laptopsentry_health.GetInt() );
	m_bInAir = true;
	m_bExploded = false;
	m_flSpawnTime = gpGlobals->curtime;
	m_flLastThink = gpGlobals->curtime;

	SetTouch( &CGELaptopSentry::FlyTouch );
	SetThink( &CGELaptopSentry::SentryThink );
	SetNextThink( gpGlobals->curtime + LAPTOPSENTRY_THINK );
}

bool CGELaptopSentry::Deploy( CBasePlayer *pOwner, int ammo )
{
	if ( !pOwner || ammo <= 0 )
		return false;

	// One sentry per player: the old one shuts down. Not blown up: its explosion lingers and
	// would take out the new sentry (or its owner) if it lands nearby
	CBaseEntity *pEnt = NULL;
	while ( ( pEnt = gEntList.FindEntityByClassname( pEnt, "npc_laptopsentry" ) ) != NULL )
	{
		CGELaptopSentry *pOld = static_cast<CGELaptopSentry*>( pEnt );
		if ( pOld->GetThrower() == pOwner && !pOld->m_bExploded )
		{
			LSDBG( "laptopsentry %d: replaced by a new one, removed\n", pOld->entindex() );
			pOld->m_bExploded = true;
			pOld->m_takedamage = DAMAGE_NO;
			g_pEffects->Sparks( pOld->GetAbsOrigin(), 2, 2 );
			UTIL_Remove( pOld );
		}
	}

	Vector vForward, vRight, vUp;
	AngleVectors( pOwner->EyeAngles(), &vForward, &vRight, &vUp );

	// Start just in front of the eyes, but never inside a wall
	const Vector vecEye = pOwner->Weapon_ShootPosition();
	trace_t tr;
	UTIL_TraceHull( vecEye, vecEye + vForward * 16.0f, -Vector( 1, 1, 1 ) * LAPTOPSENTRY_FLY_HULL, Vector( 1, 1, 1 ) * LAPTOPSENTRY_FLY_HULL,
		MASK_SOLID, pOwner, COLLISION_GROUP_NONE, &tr );

	QAngle angFacing( 0, pOwner->EyeAngles()[YAW], 0 );
	CGELaptopSentry *pSentry = static_cast<CGELaptopSentry*>( CBaseEntity::Create( "npc_laptopsentry", tr.endpos, angFacing, NULL ) );
	if ( !pSentry )
		return false;

	Vector vecThrow;
	pOwner->GetVelocity( &vecThrow, NULL );
	vecThrow += vForward * 550.0f + vUp * 100.0f;

	pSentry->SetThrower( pOwner );
	pSentry->m_iAmmo = ammo;
	pSentry->m_angRest = angFacing;
	pSentry->m_angAim = angFacing;
	pSentry->SetAim( angFacing );
	pSentry->SetAbsVelocity( vecThrow );
	LSDBG( "laptopsentry %d: thrown from %.0f %.0f %.0f, velocity %.0f %.0f %.0f, %d rounds\n", pSentry->entindex(),
		tr.endpos.x, tr.endpos.y, tr.endpos.z, vecThrow.x, vecThrow.y, vecThrow.z, ammo );
	return true;
}

CBasePlayer *CGELaptopSentry::GetOwnerPlayer( void )
{
	return ToBasePlayer( GetThrower() );
}

//-----------------------------------------------------------------------------
// Turns the model so its barrel points along aim
//-----------------------------------------------------------------------------
void CGELaptopSentry::SetAim( const QAngle &aim )
{
	m_angAim = aim;

	if ( m_bMounted )
	{
		// The gun faces the aim in the world, whatever the tripod stands on: upright on floors,
		// slopes and walls, hanging from ceilings. Its angles relative to the tripod are
		// networked and interpolated, so it turns smoothly on the clients too.
		CGELaptopSentryGun *pGun = m_hGun.Get();
		if ( pGun )
			pGun->SetAbsAngles( QAngle( aim[PITCH], aim[YAW], m_vecNormal.z < -0.7f ? 180.0f : 0.0f ) );
		return;
	}

	matrix3x4_t matAim, matModel;
	AngleMatrix( aim, matAim );
	ConcatTransforms( matAim, m_matModelToBarrel, matModel );
	QAngle angModel;
	MatrixAngles( matModel, angModel );
	SetAbsAngles( angModel );
}

Vector CGELaptopSentry::MuzzlePos( void )
{
	// Mounted, the barrel's end is wherever the gun part has turned it. Worked out from the gun's
	// own transform, not its "muzzle" attachment: on the server a model parented to another takes
	// over any bone of the same name, and both have a "root", so the attachment is the tripod's
	// forward (up the wall, or the way it was thrown) and never turns with the gun.
	CGELaptopSentryGun *pGun = m_hGun.Get();
	if ( m_bMounted && pGun )
	{
		Vector pos;
		VectorTransform( m_vecMuzzleLocal, pGun->EntityToWorldTransform(), pos );
		return pos;
	}

	matrix3x4_t matAim;
	AngleMatrix( m_angAim, matAim );
	Vector offset;
	VectorRotate( m_vecMuzzleLocal, matAim, offset );
	return GetAbsOrigin() + offset;
}

//-----------------------------------------------------------------------------
// Landed: stand the mount on the surface (foot on it, up along its normal), facing the way
// it rests; from here the turret and gun turn on the model's controllers
//-----------------------------------------------------------------------------
void CGELaptopSentry::SetMount( void )
{
	const Vector up = m_vecNormal;
	Vector fwd;
	AngleVectors( m_angRest, &fwd );
	fwd -= up * DotProduct( fwd, up );
	if ( fwd.LengthSqr() < 0.09f )
	{
		// On a wall it rests facing out of it: point the mount's forward up the wall instead
		fwd = Vector( 0, 0, 1 ) - up * up.z;
		if ( fwd.LengthSqr() < 0.09f )
			fwd = Vector( 1, 0, 0 ) - up * up.x;
	}
	VectorNormalize( fwd );
	Vector left = CrossProduct( up, fwd );
	VectorNormalize( left );

	m_matMount.Init( fwd, left, up, vec3_origin );
	QAngle ang;
	MatrixAngles( m_matMount, ang );
	SetAbsAngles( ang );
	m_bMounted = true;

	// The gun goes on the tripod's swivel and turns about it
	RemoveGun();
	CGELaptopSentryGun *pGun = static_cast<CGELaptopSentryGun*>( CBaseEntity::Create( "laptopsentry_gun", GetAbsOrigin() + up * LAPTOPSENTRY_PIVOT, ang, this ) );
	if ( pGun )
	{
		pGun->SetParent( this );
		pGun->SetLocalOrigin( Vector( 0, 0, LAPTOPSENTRY_PIVOT ) );
		pGun->SetLocalAngles( vec3_angle );
		m_iGunMuzzle = pGun->LookupAttachment( "muzzle" );
		m_hGun = pGun;
	}
}

void CGELaptopSentry::RemoveGun( void )
{
	if ( m_hGun.Get() )
		UTIL_Remove( m_hGun.Get() );
	m_hGun = NULL;
}

void CGELaptopSentry::UpdateOnRemove( void )
{
	RemoveGun();
	BaseClass::UpdateOnRemove();
}

//-----------------------------------------------------------------------------
// Flying: stick to the first solid thing we hit (people are flown through)
//-----------------------------------------------------------------------------
void CGELaptopSentry::FlyTouch( CBaseEntity *pOther )
{
	if ( !m_bInAir || m_bExploded || !pOther )
		return;
	LSDBG( "laptopsentry %d: touched %s at %.0f %.0f %.0f\n", entindex(), pOther->GetClassname(), GetAbsOrigin().x, GetAbsOrigin().y, GetAbsOrigin().z );

	if ( pOther->IsPlayer() || pOther->IsNPC() || !pOther->IsSolid() || pOther->IsSolidFlagSet( FSOLID_TRIGGER | FSOLID_VOLUME_CONTENTS ) )
		return;

	if ( !g_pGameRules->ShouldCollide( GetCollisionGroup(), pOther->GetCollisionGroup() ) )
		return;

	// Find the surface: along our flight first, then what the touch itself hit
	Vector vel = GetAbsVelocity();
	const float speed = vel.Length();
	const Vector dir = speed > 1.0f ? vel / speed : Vector( 0, 0, -1 );
	trace_t tr;
	UTIL_TraceLine( GetAbsOrigin() - dir * 8.0f, GetAbsOrigin() + dir * 32.0f, MASK_SOLID, this, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction >= 1.0f || tr.m_pEnt != pOther )
	{
		const trace_t &touch = GetTouchTrace();
		if ( touch.plane.normal.LengthSqr() > 0.5f )
			tr = touch;
	}
	if ( tr.fraction >= 1.0f && tr.plane.normal.LengthSqr() < 0.5f )
	{
		tr.endpos = GetAbsOrigin();
		tr.plane.normal = -dir;
		tr.m_pEnt = pOther;
	}

	if ( tr.surface.flags & SURF_SKY )
	{
		// Thrown into the sky: gone
		LSDBG( "laptopsentry %d: hit the sky, removed\n", entindex() );
		UTIL_Remove( this );
		return;
	}

	StickTo( tr );
}

void CGELaptopSentry::StickTo( const trace_t &tr )
{
	m_vecNormal = tr.plane.normal;
	if ( m_vecNormal.LengthSqr() < 0.5f )
		m_vecNormal.Init( 0, 0, 1 );
	VectorNormalize( m_vecNormal );

	SetTouch( NULL );
	SetAbsVelocity( vec3_origin );
	SetMoveType( MOVETYPE_NONE );
	// The tripod stands on the surface: its origin (between its feet) on it, up along its normal
	SetModel( LAPTOPSENTRY_TRIPOD_MODEL );
	SetAbsOrigin( tr.endpos + m_vecNormal * 0.25f );
	// The shootable box (world aligned) out from the surface, around the tripod and gun
	const Vector vecBox = m_vecNormal * LAPTOPSENTRY_BOX_UP;
	SetSize( vecBox - Vector( 1, 1, 1 ) * LAPTOPSENTRY_BOX, vecBox + Vector( 1, 1, 1 ) * LAPTOPSENTRY_BOX );
	// Once mounted, people walk straight through it, the way they do dropped weapons: in the
	// mine group player movement still bumped into the box (stuck on it, or inside it when it
	// landed at their feet). Bullets, explosions and Use trace with COLLISION_GROUP_NONE, so it
	// can still be shot, blown up and picked back up. Shared rule, so client prediction agrees.
	SetCollisionGroup( COLLISION_GROUP_WEAPON );

	// Follow doors and props
	if ( tr.m_pEnt && !tr.m_pEnt->IsWorld() )
	{
		SetParent( tr.m_pEnt );
		m_bParented = true;
	}

	// Which way it rests: on a wall, facing out of it; on a floor or ceiling, the way it was thrown
	if ( fabs( m_vecNormal.z ) < 0.7f )
	{
		QAngle out;
		VectorAngles( m_vecNormal, out );
		m_angRest.Init( 0, out[YAW], 0 );
	}
	else
	{
		// Along the surface, if it slopes
		Vector along;
		AngleVectors( QAngle( 0, m_angRest[YAW], 0 ), &along );
		along -= m_vecNormal * DotProduct( along, m_vecNormal );
		VectorAngles( along, m_angRest );
		m_angRest[ROLL] = 0;
	}
	SetMount();
	SetAim( m_angRest );

	m_bInAir = false;
	LSDBG( "laptopsentry %d: stuck to %s at %.0f %.0f %.0f, normal %.2f %.2f %.2f\n", entindex(), tr.m_pEnt ? tr.m_pEnt->GetClassname() : "?",
		GetAbsOrigin().x, GetAbsOrigin().y, GetAbsOrigin().z, m_vecNormal.x, m_vecNormal.y, m_vecNormal.z );
	m_flNextTargetCheck = gpGlobals->curtime + 0.75f;	// Power up
	EmitSound( "weapon_mines.Attach" );
}

//-----------------------------------------------------------------------------
// Who it shoots
//-----------------------------------------------------------------------------
bool CGELaptopSentry::IsFriend( CBaseEntity *pEnt )
{
	CBasePlayer *pOwner = GetOwnerPlayer();
	if ( !pEnt || !pOwner )
		return false;

	CBaseEntity *pWho = pEnt;
	if ( !pEnt->IsPlayer() && pEnt->IsNPC() )
	{
		CNPC_GEBase *pNPC = dynamic_cast<CNPC_GEBase*>( pEnt );
		if ( pNPC && pNPC->GetBotPlayer() )
			pWho = pNPC->GetBotPlayer();
	}
	if ( !pWho->IsPlayer() )
		return false;

	if ( pWho == pOwner )
		return true;

	return GEMPRules() && GEMPRules()->IsTeamplay() && pWho->GetTeamNumber() == pOwner->GetTeamNumber();
}

// A bot player is invisible: its body is its NPC
CBaseEntity *CGELaptopSentry::BodyOf( CBasePlayer *pPlayer )
{
	if ( pPlayer && pPlayer->IsBot() )
	{
		CGEBotPlayer *pBot = ToGEBotPlayer( pPlayer );
		if ( pBot && pBot->GetNPC() )
			return pBot->GetNPC();
	}
	return pPlayer;
}

// Where it looks from: the gun's swivel once landed
Vector CGELaptopSentry::EyePos( void )
{
	return m_bMounted ? GetAbsOrigin() + m_vecNormal * LAPTOPSENTRY_PIVOT : GetAbsOrigin();
}

bool CGELaptopSentry::CanSee( CBaseEntity *pBody, const Vector &target )
{
	trace_t tr;
	CTraceFilterSkipTwoEntities filter( this, pBody, COLLISION_GROUP_NONE );
	UTIL_TraceLine( EyePos(), target, MASK_SHOT, &filter, &tr );
	return tr.fraction >= 1.0f || tr.m_pEnt == pBody;
}

CBasePlayer *CGELaptopSentry::FindTarget( void )
{
	CBasePlayer *pOwner = GetOwnerPlayer();
	if ( !pOwner )
		return NULL;

	const Vector src = EyePos();
	const float range = ge_laptopsentry_range.GetFloat();

	CBasePlayer *pBest = NULL;
	float bestDist = range;

	for ( int i = 1; i <= gpGlobals->maxClients; i++ )
	{
		CBasePlayer *pPlayer = UTIL_PlayerByIndex( i );
		if ( !pPlayer || pPlayer == pOwner || !pPlayer->IsAlive() || pPlayer->IsObserver() )
			continue;
		if ( IsFriend( pPlayer ) || !GERules()->FPlayerCanTakeDamage( pPlayer, pOwner ) )
			continue;

		CBaseEntity *pBody = BodyOf( pPlayer );
		const Vector target = pBody->WorldSpaceCenter();
		Vector dir = target - src;
		const float dist = VectorNormalize( dir );
		if ( dist > range )
			continue;

		// It notices people all the way round (360 degrees), but not so far behind the surface it
		// is stuck to that the barrels would go into it
		if ( DotProduct( dir, m_vecNormal ) < LAPTOPSENTRY_BEHIND )
			continue;

		if ( !CanSee( pBody, target ) )
			continue;

		// Prefer the current target (no flicking between two people the same distance away)
		const float score = ( pPlayer == m_hTarget.Get() ) ? dist * 0.75f : dist;
		if ( score < bestDist )
		{
			bestDist = score;
			pBest = pPlayer;
		}
	}

	return pBest;
}

//-----------------------------------------------------------------------------
// Think: pick up, look, turn, shoot
//-----------------------------------------------------------------------------
void CGELaptopSentry::SentryThink( void )
{
	SetNextThink( gpGlobals->curtime + LAPTOPSENTRY_THINK );
	const float dt = clamp( gpGlobals->curtime - m_flLastThink, 0.0f, 0.25f );
	m_flLastThink = gpGlobals->curtime;

	if ( m_bExploded )
		return;

	// The owner left the game: the sentry goes with them
	CBasePlayer *pOwner = GetOwnerPlayer();
	if ( !pOwner )
	{
		UTIL_Remove( this );
		return;
	}

	if ( m_bInAir )
	{
		// Lost (fell out of the world)
		if ( gpGlobals->curtime > m_flSpawnTime + 10.0f )
		{
			LSDBG( "laptopsentry %d: never landed (at %.0f %.0f %.0f), removed\n", entindex(), GetAbsOrigin().x, GetAbsOrigin().y, GetAbsOrigin().z );
			UTIL_Remove( this );
		}
		return;
	}

	// The door or prop it was stuck to has gone
	if ( m_bParented && ( !GetMoveParent() || !GetMoveParent()->IsSolid() ) )
	{
		SelfDestruct( pOwner );
		return;
	}

	// The owner holding Use next to it takes it back
	if ( ( pOwner->m_nButtons & IN_USE ) && TryPickUp( pOwner ) )
		return;

	// Who to shoot
	if ( gpGlobals->curtime >= m_flNextTargetCheck )
	{
		m_hTarget = FindTarget();
		m_flNextTargetCheck = gpGlobals->curtime + 0.15f;
	}

	CBasePlayer *pTarget = m_hTarget.Get();
	if ( pTarget && ( !pTarget->IsAlive() || pTarget->IsObserver() ) )
	{
		m_hTarget = NULL;
		pTarget = NULL;
	}

	QAngle desired;
	float rate;
	Vector toTarget( 0, 0, 0 );
	if ( pTarget )
	{
		m_bAlerted = true;
		m_flLastAlert = gpGlobals->curtime;
		toTarget = BodyOf( pTarget )->WorldSpaceCenter() - MuzzlePos();
		VectorNormalize( toTarget );
		VectorAngles( toTarget, desired );
		rate = ge_laptopsentry_turnrate.GetFloat();
	}
	else
	{
		// Back to sleep a while after it last saw someone
		if ( m_bAlerted && gpGlobals->curtime > m_flLastAlert + 4.0f )
			m_bAlerted = false;

		// Idle: sweep slowly about the way it rests
		desired = m_angRest;
		desired[YAW] += 50.0f * sinf( ( gpGlobals->curtime - m_flSpawnTime ) * 0.6f );
		rate = 45.0f;
	}

	if ( ge_laptopsentry_debug.GetInt() > 1 && (int)( gpGlobals->curtime * 2 ) != (int)( ( gpGlobals->curtime - dt ) * 2 ) )
		Msg( "laptopsentry %d: at %.0f %.0f %.0f aim %.0f %.0f, target %s, alerted %d, ammo %d, hp %d\n", entindex(), GetAbsOrigin().x, GetAbsOrigin().y, GetAbsOrigin().z,
			m_angAim[PITCH], m_angAim[YAW], pTarget ? pTarget->GetPlayerName() : "none", m_bAlerted ? 1 : 0, m_iAmmo, m_iHealth );

	QAngle aim = m_angAim;
	aim[PITCH] = ApproachAngle( desired[PITCH], aim[PITCH], rate * dt );
	aim[YAW] = ApproachAngle( desired[YAW], aim[YAW], rate * dt );
	aim[ROLL] = 0;
	SetAim( aim );

	// Fire when on target
	if ( pTarget && m_iAmmo > 0 && gpGlobals->curtime >= m_flNextShot )
	{
		Vector fwd;
		AngleVectors( m_angAim, &fwd );
		if ( DotProduct( fwd, toTarget ) >= LAPTOPSENTRY_AIM_COS )
			Shoot();
	}
}

void CGELaptopSentry::Shoot( void )
{
	CBasePlayer *pOwner = GetOwnerPlayer();
	if ( !pOwner )
		return;

	// From the end of the gun's barrels, along them (the gun part faces the aim exactly)
	m_iBarrel ^= 1;
	const Vector src = MuzzlePos();
	Vector fwd;
	AngleVectors( m_angAim, &fwd );
	const float range = ge_laptopsentry_range.GetFloat();

	// Hold fire while the owner or a team mate is in the way
	trace_t tr;
	UTIL_TraceLine( src, src + fwd * range, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
	if ( tr.m_pEnt && IsFriend( tr.m_pEnt ) )
	{
		m_flNextShot = gpGlobals->curtime + 0.2f;
		return;
	}

	const float spread = ge_laptopsentry_spread.GetFloat();
	FireBulletsInfo_t info( 1, src, fwd, Vector( spread, spread, 0 ), range + 256.0f, GetAmmoDef()->Index( AMMO_9MM ) );
	info.m_flDamage = ge_laptopsentry_damage.GetFloat();
	info.m_pAttacker = pOwner;		// Its kills are the owner's
	info.m_iTracerFreq = 2;
	FireBullets( info );

	EmitSound( "Weapon_zmg.Single" );
	CGELaptopSentryGun *pGun = m_hGun.Get();
	if ( pGun && m_iGunMuzzle > 0 )
	{
		pGun->DoMuzzleFlash();
		DispatchParticleEffect( "muzzle_zmg", PATTACH_POINT_FOLLOW, pGun, m_iGunMuzzle );
	}

	m_iAmmo--;
	m_flNextShot = gpGlobals->curtime + MAX( 0.02f, ge_laptopsentry_rof.GetFloat() );
}

void CGELaptopSentry::MakeTracer( const Vector &vecTracerSrc, const trace_t &tr, int iTracerType )
{
	// From the shot's own start (the base class would look for a weapon attachment)
	UTIL_ParticleTracer( "tracer_standard", tr.startpos, tr.endpos, 0, 0, iTracerType == TRACER_LINE_AND_WHIZ );
}

//-----------------------------------------------------------------------------
// Damage, explosion, pick up
//-----------------------------------------------------------------------------
int CGELaptopSentry::OnTakeDamage( const CTakeDamageInfo &info )
{
	if ( m_bExploded || m_takedamage == DAMAGE_NO )
		return 0;

	const int type = info.GetDamageType();
	if ( !( type & ( DMG_BULLET | DMG_BLAST | DMG_CLUB | DMG_SLASH ) ) )
		return 0;
	if ( ( type & DMG_BLAST ) && info.GetDamage() < 20.0f )
		return 0;

	const int dmg = (int) ceil( info.GetDamage() );
	m_iHealth -= dmg;

	// Being shot wakes it up
	m_bAlerted = true;
	m_flLastAlert = gpGlobals->curtime;

	if ( m_iHealth <= 0 )
		SelfDestruct( info.GetAttacker() );

	return dmg;
}

void CGELaptopSentry::SelfDestruct( CBaseEntity *pAttacker )
{
	if ( m_bExploded )
		return;
	m_bExploded = true;
	RemoveGun();
	LSDBG( "laptopsentry %d: blew up (%s)\n", entindex(), pAttacker ? pAttacker->GetClassname() : "no attacker" );

	CBaseEntity *pCredit = pAttacker ? pAttacker : GetOwnerPlayer();
	ExplosionCreate( GetAbsOrigin() + m_vecNormal * 4.0f, GetAbsAngles(), pCredit,
		ge_laptopsentry_expdamage.GetFloat(), ge_laptopsentry_expradius.GetFloat(),
		SF_ENVEXPLOSION_NOSMOKE | SF_ENVEXPLOSION_NOSPARKS | SF_ENVEXPLOSION_NODLIGHTS, 0.0f, this );

	// Effectively hide us from everyone until the explosion is done with
	GEUTIL_DelayRemove( this, GE_EXP_MAX_DURATION );
}

void CGELaptopSentry::Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
{
	TryPickUp( ToBasePlayer( pActivator ) );
}

bool CGELaptopSentry::TryPickUp( CBasePlayer *pPlayer )
{
	if ( !pPlayer || m_bInAir || m_bExploded || pPlayer != GetOwnerPlayer() || !pPlayer->IsAlive() || pPlayer->IsObserver() )
		return false;
	if ( ( pPlayer->EyePosition() - GetAbsOrigin() ).LengthSqr() > 96.0f * 96.0f )
		return false;

	const int aID = GetAmmoDef()->Index( AMMO_9MM );
	const int before = pPlayer->GetAmmoCount( aID );

	bool bNew = false;
	CBaseCombatWeapon *pWeapon = pPlayer->Weapon_OwnsThisType( "weapon_laptopgun" );
	if ( !pWeapon )
	{
		pWeapon = dynamic_cast<CBaseCombatWeapon*>( pPlayer->GiveNamedItem( "weapon_laptopgun" ) );
		if ( !pWeapon || pWeapon->GetOwner() != pPlayer )
		{
			// The game mode doesn't let them have it
			if ( pWeapon && !pWeapon->GetOwner() )
				UTIL_Remove( pWeapon );
			return false;
		}
		bNew = true;
	}

	// Being given the gun mustn't add a free magazine: just the sentry's rounds come back
	const int after = pPlayer->GetAmmoCount( aID );
	if ( after > before )
		pPlayer->RemoveAmmo( after - before, aID );

	int rest = m_iAmmo;
	if ( bNew )
	{
		const int clip = MIN( rest, pWeapon->GetMaxClip1() );
		pWeapon->m_iClip1 = clip;
		rest -= clip;
	}
	if ( rest > 0 )
		pPlayer->GiveAmmo( rest, aID, true );

	pPlayer->Weapon_Switch( pWeapon );
	EmitSound( "BaseCombatCharacter.AmmoPickup" );

	m_bExploded = true;	// Done with: no explosion, just gone
	UTIL_Remove( this );
	return true;
}
