///////////// Copyright 2026 GoldenEye: Source. All rights reserved. /////////////
//
//   Project     : Server (GES)
//   File        : npc_hl2bolt.cpp
//   Description :
//      see npc_hl2bolt.h
//
////////////////////////////////////////////////////////////////////////////
#include "cbase.h"
#include "ge_player.h"
#include "gemp_player.h"
#include "ge_gamerules.h"
#include "npc_gebase.h"
#include "gebot_player.h"
#include "npc_hl2bolt.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#define HL2BOLT_MODEL		"models/crossbow_bolt.mdl"
#define HL2BOLT_SPEED		3500.0f
#define HL2BOLT_GRAVITY		0.05f
#define HL2BOLT_FLYTIME		5.0f	// Seconds until a bolt that hits nothing goes away
#define HL2BOLT_STUCKTIME	8.0f	// Seconds it stays in a wall
#define HL2BOLT_PINTIME		20.0f	// Seconds it stays in a wall with a body pinned on it
#define HL2BOLT_PIN_DIST	96.0f	// A body is pinned to a wall at most this far behind where it was hit

ConVar ge_hl2bolt_pin_dist( "ge_hl2bolt_pin_dist", "96", FCVAR_GAMEDLL, "Half-Life 2's crossbow pins a body it kills to a wall at most this far behind it (0: never).", true, 0.0f, true, 256.0f );

extern void TE_GERagdollPin( CBaseEntity *pRagdoll, const Vector &vecHit, const Vector &vecWall );

// The ragdoll a player or bot has (they're made when they die)
static CBaseEntity *HL2BoltRagdollOf( CBaseEntity *pVictim )
{
	if ( !pVictim )
		return NULL;
	if ( pVictim->IsPlayer() )
	{
		CGEPlayer *pPlayer = ToGEPlayer( pVictim );
		if ( !pPlayer )
			return NULL;
		if ( pPlayer->IsBotPlayer() )
		{
			CNPC_GEBase *pNPC = static_cast<CGEBotPlayer*>( pPlayer )->GetNPC();
			return pNPC ? pNPC->m_hRagdoll.Get() : NULL;
		}
		return pPlayer->m_hRagdoll.Get();
	}
	CNPC_GEBase *pNPC = dynamic_cast<CNPC_GEBase*>( pVictim );
	return pNPC ? pNPC->m_hRagdoll.Get() : NULL;
}

LINK_ENTITY_TO_CLASS( npc_hl2bolt, CGEHL2Bolt );

BEGIN_DATADESC( CGEHL2Bolt )
	DEFINE_THINKFUNC( FlyThink ),
	DEFINE_ENTITYFUNC( BoltTouch ),
END_DATADESC()

CGEHL2Bolt *CGEHL2Bolt::Fire( CBaseCombatCharacter *pShooter, CBaseCombatCharacter *pThrower, CGEWeapon *pWeapon, const Vector &vecSrc, const Vector &vecDir, float flDamage )
{
	QAngle angles;
	VectorAngles( vecDir, angles );

	CGEHL2Bolt *pBolt = static_cast<CGEHL2Bolt*>( CBaseEntity::Create( "npc_hl2bolt", vecSrc, angles, pShooter ) );
	if ( !pBolt )
		return NULL;

	pBolt->SetThrower( pThrower );
	pBolt->SetSourceWeapon( pWeapon );
	pBolt->m_hCrossbow = pWeapon;
	if ( pThrower->GetTeamNumber() == TEAM_JANUS )
		pBolt->SetCollisionGroup( COLLISION_GROUP_GRENADE_JANUS );
	else if ( pThrower->GetTeamNumber() == TEAM_MI6 )
		pBolt->SetCollisionGroup( COLLISION_GROUP_GRENADE_MI6 );
	pBolt->SetDamage( flDamage );
	pBolt->SetAbsVelocity( vecDir * HL2BOLT_SPEED * phys_timescale.GetFloat() );

	// Anti spamming, and they go away with their player
	if ( pThrower->IsPlayer() )
		ToGEMPPlayer( pThrower )->AddThrownObject( pBolt );
	return pBolt;
}

void CGEHL2Bolt::Precache( void )
{
	PrecacheModel( HL2BOLT_MODEL );
	PrecacheScriptSound( "Weapon_Crossbow.BoltHitBody" );
	PrecacheScriptSound( "Weapon_Crossbow.BoltHitWorld" );
	BaseClass::Precache();
}

void CGEHL2Bolt::Spawn( void )
{
	Precache();
	BaseClass::Spawn();

	SetModel( HL2BOLT_MODEL );
	SetSolid( SOLID_BBOX );
	UTIL_SetSize( this, -Vector( 1, 1, 1 ), Vector( 1, 1, 1 ) );
	SetMoveType( MOVETYPE_FLYGRAVITY, MOVECOLLIDE_FLY_CUSTOM );
	SetGravity( HL2BOLT_GRAVITY );
	SetCollisionGroup( COLLISION_GROUP_GRENADE );
	AddSolidFlags( FSOLID_NOT_STANDABLE );

	m_takedamage = DAMAGE_NO;
	m_flFlyUntil = gpGlobals->curtime + HL2BOLT_FLYTIME;

	SetTouch( &CGEHL2Bolt::BoltTouch );
	SetThink( &CGEHL2Bolt::FlyThink );
	SetNextThink( gpGlobals->curtime + 0.05f );
}

void CGEHL2Bolt::FlyThink( void )
{
	if ( gpGlobals->curtime > m_flFlyUntil )
	{
		UTIL_Remove( this );
		return;
	}

	// Point along the flight
	if ( GetAbsVelocity() != vec3_origin )
	{
		QAngle angles;
		VectorAngles( GetAbsVelocity(), angles );
		SetAbsAngles( angles );
	}
	SetNextThink( gpGlobals->curtime + 0.05f );
}

void CGEHL2Bolt::BoltTouch( CBaseEntity *pOther )
{
	if ( !pOther->IsSolid() || pOther->IsSolidFlagSet( FSOLID_VOLUME_CONTENTS ) )
		return;

	// Not the shooter
	if ( !PassServerEntityFilter( this, pOther ) )
		return;

	if ( !g_pGameRules->ShouldCollide( GetCollisionGroup(), pOther->GetCollisionGroup() ) )
		return;

	Vector vecDir = GetAbsVelocity();
	if ( VectorNormalize( vecDir ) < 1.0f )
		GetVectors( &vecDir, NULL, NULL );

	// What it hit, with the hit box
	trace_t tr;
	UTIL_TraceLine( GetAbsOrigin() - vecDir * 16, GetAbsOrigin() + vecDir * 64, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );

	if ( pOther->m_takedamage != DAMAGE_NO )
	{
		// It touched the edge of their box: aim the trace at them instead
		if ( tr.m_pEnt != pOther )
		{
			Vector vecTarget = pOther->WorldSpaceCenter();
			vecTarget.z = clamp( GetAbsOrigin().z, pOther->WorldAlignMins().z + pOther->GetAbsOrigin().z + 4, pOther->WorldAlignMaxs().z + pOther->GetAbsOrigin().z - 4 );
			UTIL_TraceLine( GetAbsOrigin() - vecDir * 4, vecTarget, MASK_SHOT, this, COLLISION_GROUP_NONE, &tr );
		}

		CTakeDamageInfo info( this, GetThrower(), GetDamage(), DMG_BULLET | DMG_NEVERGIB );
		CalculateMeleeDamageForce( &info, vecDir, GetAbsOrigin(), 0.05f );
		info.SetDamagePosition( GetAbsOrigin() );

		// The weapon has the head/chest/limb numbers
		info.SetWeapon( m_hCrossbow );

		// Where it goes in
		const Vector vecHit = ( tr.m_pEnt == pOther ) ? tr.endpos : GetAbsOrigin();
		const EHANDLE hRagdollBefore = HL2BoltRagdollOf( pOther );

		if ( tr.m_pEnt == pOther )
		{
			ClearMultiDamage();
			pOther->DispatchTraceAttack( info, vecDir, &tr );
			ApplyMultiDamage();
		}
		else
		{
			pOther->TakeDamage( info );
		}

		if ( pOther->IsPlayer() || pOther->IsNPC() )
			EmitSound( "Weapon_Crossbow.BoltHitBody" );

		// Killed them (a ragdoll was made) with a wall close behind: the bolt goes
		// through into the wall and their body is pinned on it
		CBaseEntity *pRagdoll = HL2BoltRagdollOf( pOther );
		if ( pRagdoll && pRagdoll != hRagdollBefore.Get() && PinToWall( pRagdoll, vecHit, vecDir ) )
			return;

		SetTouch( NULL );
		SetThink( NULL );
		AddEffects( EF_NODRAW );
		SetAbsVelocity( vec3_origin );
		SetMoveType( MOVETYPE_NONE );
		UTIL_Remove( this );
		return;
	}

	SetTouch( NULL );
	SetThink( NULL );

	if ( tr.surface.flags & SURF_SKY )
	{
		UTIL_Remove( this );
		return;
	}

	// Stuck in the wall
	EmitSound( "Weapon_Crossbow.BoltHitWorld" );
	UTIL_ImpactTrace( &tr, DMG_BULLET );

	SetAbsVelocity( vec3_origin );
	SetMoveType( MOVETYPE_NONE );
	AddSolidFlags( FSOLID_NOT_SOLID );
	if ( !pOther->IsWorld() && pOther->GetMoveType() != MOVETYPE_NONE )
		SetParent( pOther );

	SetThink( &CBaseEntity::SUB_Remove );
	SetNextThink( gpGlobals->curtime + HL2BOLT_STUCKTIME );
}

bool CGEHL2Bolt::PinToWall( CBaseEntity *pRagdoll, const Vector &vecHit, const Vector &vecDir )
{
	const float flDist = ge_hl2bolt_pin_dist.GetFloat();
	if ( flDist <= 0 )
		return false;

	// The wall behind them: the world or something that doesn't move (not players, bodies or props)
	trace_t tr;
	UTIL_TraceLine( vecHit, vecHit + vecDir * flDist, MASK_SOLID_BRUSHONLY, NULL, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction >= 1.0f || tr.startsolid || tr.allsolid || ( tr.surface.flags & SURF_SKY ) || !tr.m_pEnt )
		return false;
	if ( !tr.m_pEnt->IsWorld() && tr.m_pEnt->GetMoveType() != MOVETYPE_NONE )
		return false;
	// Not one it only grazes
	if ( DotProduct( tr.plane.normal, vecDir ) > -0.3f )
		return false;

	TE_GERagdollPin( pRagdoll, vecHit, tr.endpos );

	// Stuck in the wall, through the body
	SetTouch( NULL );
	SetThink( NULL );
	EmitSound( "Weapon_Crossbow.BoltHitWorld" );
	UTIL_ImpactTrace( &tr, DMG_BULLET );

	QAngle angles;
	VectorAngles( vecDir, angles );
	SetAbsVelocity( vec3_origin );
	SetMoveType( MOVETYPE_NONE );
	AddSolidFlags( FSOLID_NOT_SOLID );
	SetAbsOrigin( tr.endpos - vecDir * 1.0f );
	SetAbsAngles( angles );

	SetThink( &CBaseEntity::SUB_Remove );
	SetNextThink( gpGlobals->curtime + HL2BOLT_PINTIME );
	return true;
}
