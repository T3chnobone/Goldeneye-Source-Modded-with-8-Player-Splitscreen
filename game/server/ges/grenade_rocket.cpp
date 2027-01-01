///////////// Copyright � 2009, Goldeneye: Source. All rights reserved. /////////////
// 
// File: grenade_rocket.cpp
// Description:
//      See header
//
// Created On: 12/5/2009
// Created By: Jonathan White <killermonkey01@gmail.com>
/////////////////////////////////////////////////////////////////////////////

#include "cbase.h"
#include "grenade_rocket.h"
#include "explode.h"
#include "ge_utils.h"
#include "particle_parse.h"
#include "gebot_player.h"
#include "ge_laserdot.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#define GE_ROCKET_FUSETIME  4.0f
#define GE_ROCKET_ACCELTIME	0.75f
#define GE_ROCKET_MAXVEL	3840.0f

// Half-Life 2's RPG, as in HL2 (hl2mp/weapon_rpg.cpp): its rocket's speed, and how much of the
// way to the laser dot it turns in one of HL2's 15 ms ticks
#define HL2RPG_SPEED			1500.0f
#define HL2RPG_HOMING_SPEED		0.125f
#define HL2RPG_HOMING_TICK		0.015f
// It's slower and can be led around for a while (HL2's never gives up)
#define HL2RPG_FUSETIME			20.0f

static ConVar ge_debug_hl2rpg( "ge_debug_hl2rpg", "0", FCVAR_GAMEDLL | FCVAR_CHEAT, "Testing: log where each laser guided rocket is, and how far off its laser dot it's heading" );

LINK_ENTITY_TO_CLASS( npc_rocket, CGERocket );

BEGIN_DATADESC( CGERocket )
	// Function Pointers
	DEFINE_ENTITYFUNC( ExplodeTouch ),
	DEFINE_THINKFUNC( IgniteThink ),
	DEFINE_THINKFUNC( AccelerateThink ),
	DEFINE_THINKFUNC( FlyThink ),
	DEFINE_THINKFUNC( SeekThink ),
END_DATADESC()

IMPLEMENT_SERVERCLASS_ST( CGERocket, DT_GERocket )
END_SEND_TABLE()

void CGERocket::Spawn( void )
{
	Precache();
	BaseClass::Spawn();

	m_takedamage	= DAMAGE_YES;
	m_iHealth		= 1;
	m_bHitPlayer	= false;
	m_vInheritVel	= vec3_origin;
	m_fthinktime	= gpGlobals->interval_per_tick;

	// Default Damages they should be modified by the thrower
	SetDamage( 512 );
	SetDamageRadius( 125 );

	if ( m_iWeaponID == WEAPON_HL2_RPG )
	{
		// Half-Life 2's missile has no physics model, it flies as a small box there too
		SetModel( "models/weapons/w_missile.mdl" );
		SetSolid( SOLID_BBOX );
		UTIL_SetSize( this, -Vector( 4, 4, 4 ), Vector( 4, 4, 4 ) );
	}
	else
	{
		SetModel( "models/weapons/rocket_launcher/w_rocket.mdl" );

		// Init our physics definition
		SetSolid( SOLID_VPHYSICS );
	}
	SetMoveType( MOVETYPE_FLY );
	
	// So NPC's can "see" us
	AddFlag( FL_OBJECT );

//	UTIL_SetSize( this, Vector(-10,-5,-5), Vector(10,5,5) );
 	
	SetCollisionGroup( COLLISION_GROUP_GRENADE );

	SetThink( &CGERocket::IgniteThink );
	SetNextThink( gpGlobals->curtime );

	m_flSpawnTime = gpGlobals->curtime;

	// Explode if we hit anything solid
	SetTouch( &CGERocket::ExplodeTouch );

	AddSolidFlags( FSOLID_NOT_STANDABLE );
}

void CGERocket::Precache( void )
{
	PrecacheModel("models/weapons/rocket_launcher/w_rocket.mdl");
	if ( m_iWeaponID == WEAPON_HL2_RPG )
		PrecacheModel( "models/weapons/w_missile.mdl" );
	PrecacheScriptSound( "Weapon_RocketLauncher.Ignite" );
	PrecacheParticleSystem( "ge_rocket_trail" );
	BaseClass::Precache();
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CGERocket::CreateSmokeTrail( void )
{
	const CBaseEntity *host = te->GetSuppressHost();
	te->SetSuppressHost( NULL );

	if ( LookupAttachment( "smoke" ) > 0 )
		DispatchParticleEffect( "ge_rocket_trail", PATTACH_POINT_FOLLOW, this, "smoke" );
	else
		DispatchParticleEffect( "ge_rocket_trail", PATTACH_ABSORIGIN_FOLLOW, this );

	te->SetSuppressHost( (CBaseEntity*)host );
}

void CGERocket::IgniteThink( void )
{
	EmitSound( "Weapon_RocketLauncher.Ignite" );

	AngleVectors( GetLocalAngles(), &m_vForward );
	AngleVectors(GetLocalAngles() + QAngle(-90, 0, 0), &m_vUp);

	m_vRight = CrossProduct(m_vForward, m_vUp);

//	SetAbsVelocity( m_vForward * GE_ROCKET_MAXVEL * 0.1f );

	// Speed up every tick (smooth start, and the inherited velocity fades evenly)
	m_fthinktime = gpGlobals->interval_per_tick;
	SetAbsVelocity( m_vInheritVel );

	if ( m_iWeaponID == WEAPON_HL2_RPG )
	{
		// Full speed at once, then steered every tick
		SetAbsVelocity( m_vForward * HL2RPG_SPEED * phys_timescale.GetFloat() );
		SetThink( &CGERocket::SeekThink );
		SetNextThink( gpGlobals->curtime + gpGlobals->interval_per_tick );
		m_fFuseTime = gpGlobals->curtime + HL2RPG_FUSETIME / MAX( phys_timescale.GetFloat(), 0.01 );
		CreateSmokeTrail();
		return;
	}

	SetThink( &CGERocket::AccelerateThink );
	SetNextThink(gpGlobals->curtime + m_fthinktime);
	m_fFuseTime = gpGlobals->curtime + GE_ROCKET_FUSETIME / MAX(phys_timescale.GetFloat(), 0.01);

	CreateSmokeTrail();

/*
	DevMsg("modifiers are..");
	if (m_iseed1 < 50) // Vertical Sine Wave
		DevMsg(", sine");
	if (m_iseed1 % 50 < 25) // Horizontal Cosine Wave, overlap with sine wave causes spiral.
		DevMsg(", cosine");
	if (m_iseed1 % 25 < 5) // Comes back
		DevMsg(", return");
	if (m_iseed1 % 20 < 5) // Gravity
		DevMsg(", gravity");
	if (m_iseed1 % 10 < 4) // Random Jitter
		DevMsg(", jitter");

	DevMsg(", and seed 1 is %d, seed 2 is %d, seed 3 is %d.", m_iseed1, m_iseed2, m_iseed3); 
*/
}

void CGERocket::AccelerateThink( void ) 
{
	float lifetime = gpGlobals->curtime - m_flSpawnTime;
	if ( lifetime > 0.75f )
	{
		SetAbsVelocity(m_vForward * GE_ROCKET_MAXVEL * (lifetime < 0.75f ? lifetime : 0.75f) * phys_timescale.GetFloat());
		SetThink( &CGERocket::FlyThink );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
	else
	{
		float timescale = phys_timescale.GetFloat();
		float lifetime = (gpGlobals->curtime - m_flSpawnTime) * timescale;
		Vector flypath = m_vForward * GE_ROCKET_MAXVEL * MIN(lifetime, 0.75) * timescale;

		// The shooter's velocity, fading out as the rocket reaches full speed
		flypath += m_vInheritVel * ( 1.0f - clamp( lifetime / GE_ROCKET_ACCELTIME, 0.0f, 1.0f ) );

		SetAbsVelocity( flypath );
		SetNextThink( gpGlobals->curtime + m_fthinktime );
	}
}

void CGERocket::SetInheritedVelocity( const Vector &vel )
{
	m_vInheritVel = vel;
	SetAbsVelocity( vel );
}

void CGERocket::FlyThink( void )
{
	if ( gpGlobals->curtime > m_fFuseTime )
	{
		Explode();
		return;
	}

	SetAbsVelocity(m_vForward * GE_ROCKET_MAXVEL * 0.75f * phys_timescale.GetFloat());
	SetNextThink( gpGlobals->curtime + 0.1 );
}

//-----------------------------------------------------------------------------
// Purpose: Where to fly to for the laser (HL2's CMissile::ComputeActualDotPosition)
//-----------------------------------------------------------------------------
Vector CGERocket::GetGuidedPosition( CGELaserDot *pDot )
{
	const Vector vecChase = pDot->GetChasePosition();
	if ( pDot->GetTargetEntity() )
		return vecChase;

	// The laser, from the eyes of the player who holds it
	const Vector vecStart = pDot->GetOwnerEntity()->EyePosition();
	Vector vecLaser = vecChase - vecStart;
	const float flLaserLength = VectorNormalize( vecLaser );

	const float flRocketLength = GetAbsOrigin().DistTo( vecStart );
	const float flTargetLength = GetAbsOrigin().DistTo( vecChase );

	// Nearer than the dot (or nearly there): get onto the laser and along it, so it flies where
	// the player looks. Past it: turn back to the dot.
	if ( flRocketLength < flLaserLength || flTargetLength <= 512.0f )
		return UTIL_PointOnLineNearestPoint( vecStart, vecChase, GetAbsOrigin() ) + vecLaser * 256.0f;

	return vecChase;
}

//-----------------------------------------------------------------------------
// Purpose: Steer to the laser dot, every tick (HL2's CMissile::SeekThink). Without one (its
//			thrower died or put the launcher away, or is a bot) it flies straight on.
//-----------------------------------------------------------------------------
void CGERocket::SeekThink( void )
{
	if ( gpGlobals->curtime > m_fFuseTime )
	{
		Explode();
		return;
	}

	// The laser may have been turned off and on again
	if ( !m_hLaserDot || !m_hLaserDot->IsGuiding( GetThrower(), m_hLauncher ) )
	{
		m_hLaserDot = NULL;
		CGELaserDot *pDot = NULL;
		while ( GetThrower() && m_hLauncher && ( pDot = (CGELaserDot*)gEntList.FindEntityByClassname( pDot, "env_ge_laserdot" ) ) != NULL )
		{
			if ( pDot->IsGuiding( GetThrower(), m_hLauncher ) )
			{
				m_hLaserDot = pDot;
				break;
			}
		}
	}

	if ( m_hLaserDot )
	{
		Vector vecTarget = GetGuidedPosition( m_hLaserDot ) - GetAbsOrigin();
		const float flDist = VectorNormalize( vecTarget );

		// HL2's turn rate, whatever this server's tick rate (and the game's speed)
		const float flTicks = gpGlobals->interval_per_tick * phys_timescale.GetFloat() / HL2RPG_HOMING_TICK;
		const float flHoming = 1.0f - powf( 1.0f - HL2RPG_HOMING_SPEED, flTicks );

		Vector vecNew = vecTarget * flHoming + m_vForward * ( 1.0f - flHoming );
		// Straight behind it may cancel out: turn to it at once
		if ( VectorNormalize( vecNew ) < 1e-3f )
			vecNew = flDist != 0.0f ? vecTarget : m_vForward;
		m_vForward = vecNew;

		QAngle angles;
		VectorAngles( m_vForward, angles );
		SetAbsAngles( angles );
	}

	if ( ge_debug_hl2rpg.GetBool() && gpGlobals->tickcount % 10 == 0 )
	{
		const Vector vecPos = GetAbsOrigin();
		if ( m_hLaserDot )
		{
			const Vector vecDot = m_hLaserDot->GetAbsOrigin();
			Vector vecTo = vecDot - vecPos;
			const float flDist = VectorNormalize( vecTo );
			Msg( "HL2RPG %s: rocket %.0f %.0f %.0f dot %.0f %.0f %.0f, %.0f away, heading %.0f degrees off it\n",
				GetThrower() ? GetThrower()->GetDebugName() : "nobody", vecPos.x, vecPos.y, vecPos.z, vecDot.x, vecDot.y, vecDot.z,
				flDist, RAD2DEG( acosf( clamp( DotProduct( vecTo, m_vForward ), -1.0f, 1.0f ) ) ) );
		}
		else
			Msg( "HL2RPG: rocket %.0f %.0f %.0f flying straight, no laser\n", vecPos.x, vecPos.y, vecPos.z );
	}

	SetAbsVelocity( m_vForward * HL2RPG_SPEED * phys_timescale.GetFloat() );
	SetNextThink( gpGlobals->curtime + gpGlobals->interval_per_tick );
}

// Always explode immediately upon hitting anything
void CGERocket::ExplodeTouch( CBaseEntity *pOther )
{
	if ( !pOther->IsSolid() )
		return;

	// This also handles teammate collisions.
	if ( !g_pGameRules->ShouldCollide( GetCollisionGroup(), pOther->GetCollisionGroup() ) )
		return;

	trace_t tr;
	UTIL_TraceLine( GetAbsOrigin(), GetAbsOrigin() + (m_vForward * 32), MASK_SOLID, this, GetCollisionGroup(), &tr );
	if( tr.surface.flags & SURF_SKY )
	{
		// Game Over, we hit the sky box, remove the rocket from the world (no explosion)
		StopSound("Weapon_RocketLauncher.Ignite");
		UTIL_Remove(this);
		return;
	}

	// If we are a bot, see if we hit our own NPC
	CGEBotPlayer *pBot = ToGEBotPlayer( GetThrower() );
	if ( pBot && pBot->GetNPC() == pOther )
		return;

	if (pOther != GetThrower())
	{
		// Check if they're a player, if they are deal out instant death.
		if (!m_bHitPlayer && (pOther->IsPlayer() || pOther->IsNPC()))
		{
			Vector playercenter = pOther->GetAbsOrigin() + Vector(0, 0, 38);
			Vector impactforce = playercenter - GetAbsOrigin();
			VectorNormalize(impactforce);

			impactforce *= 1000;

			CTakeDamageInfo rocketinfo(this, GetThrower(), impactforce, GetAbsOrigin(), 398.0f, DMG_BLAST);
			pOther->TakeDamage(rocketinfo);

			m_bHitPlayer = true; // Only deal one direct hit per projectile.
		}
		Explode();
	}
}

int CGERocket::OnTakeDamage( const CTakeDamageInfo &inputInfo )
{
	if ( m_takedamage == DAMAGE_NO )
		return 0;

	// Manually apply vphysics because BaseCombatCharacter takedamage doesn't call back to CBaseEntity OnTakeDamage
	VPhysicsTakeDamage( inputInfo );

	// Rockets take Blast AND Bullet damage, though blast damage requires more.
	if ((inputInfo.GetDamageType() & DMG_BLAST && inputInfo.GetDamage() > 80) || inputInfo.GetDamageType() & DMG_BULLET)
	{
		m_iHealth -= inputInfo.GetDamage();
		if (m_iHealth <= 0)
		{
			if (inputInfo.GetAttacker()->IsPlayer())
			{
				SetThrower(inputInfo.GetAttacker()->MyCombatCharacterPointer());
			}
			else if (inputInfo.GetAttacker()->IsNPC())
			{
				CNPC_GEBase *npc = (CNPC_GEBase*)inputInfo.GetAttacker();
				if (npc->GetBotPlayer())
					SetThrower(npc->GetBotPlayer());
			}

			Explode();
		}

		return inputInfo.GetDamage();
	}

	return 0;
}

void CGERocket::Explode()
{
	m_bExploded = true;

	StopParticleEffects( this );
	StopSound( "Weapon_RocketLauncher.Ignite" );

	BaseClass::Explode();
}
