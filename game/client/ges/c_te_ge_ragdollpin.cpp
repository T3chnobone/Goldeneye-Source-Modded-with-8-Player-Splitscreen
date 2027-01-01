///////////// Copyright 2026 GoldenEye: Source. All rights reserved. /////////////
//
//   Project     : Client (GES)
//   File        : c_te_ge_ragdollpin.cpp
//   Description :
//      A ragdoll pinned to a wall by Half-Life 2's crossbow bolt (see the server's
//      te_ge_ragdollpin.cpp). The ragdoll's part nearest where the bolt went in is
//      pulled along the bolt's path to the wall and held there (its physics
//      object stops moving); the rest of the body hangs from it. Ragdolls are
//      simulated by each client, so this runs on each client; in split screen
//      there's one client, so every view shows the same body.
//
////////////////////////////////////////////////////////////////////////////
#include "cbase.h"
#include "c_basetempentity.h"
#include "ragdoll.h"
#include "vphysics_interface.h"
#include "igamesystem.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

ConVar ge_hl2bolt_pin( "ge_hl2bolt_pin", "1", FCVAR_CLIENTDLL | FCVAR_ARCHIVE, "Bodies killed by Half-Life 2's crossbow with a wall close behind are pinned to it." );

#define GEPIN_WAIT_RAGDOLL	1.0f	// Seconds to wait for the ragdoll to be made
#define GEPIN_PULL_TIME		0.6f	// Seconds to get the body to the wall, else it isn't pinned
#define GEPIN_MAX_SPEED		1500.0f	// Fastest the pinned part is pulled
#define GEPIN_PUSH_SPEED	250.0f	// The rest of the body goes with it
#define GEPIN_REACHED		3.0f	// Close enough to the spot to be held there
#define GEPIN_GIVE_UP		16.0f	// Held there anyway if this close when the time is up
#define GEPIN_BODY_DEPTH	4.0f	// How far in front of the wall the part's centre is held

struct GERagdollPin_t
{
	int		iRagdoll;
	Vector	vecHit;
	Vector	vecWall;
	Vector	vecTarget;
	Vector	vecDir;
	float	flStart;
	float	flPullStart;	// 0: not found the ragdoll yet
	int		iElement;
};

class CGERagdollPinSystem : public CAutoGameSystemPerFrame
{
public:
	CGERagdollPinSystem() : CAutoGameSystemPerFrame( "CGERagdollPinSystem" ) {}

	void Add( int iRagdoll, const Vector &vecHit, const Vector &vecWall )
	{
		Vector dir = vecWall - vecHit;
		if ( VectorNormalize( dir ) < 0.1f )
			return;

		GERagdollPin_t &pin = m_Pins[ m_Pins.AddToTail() ];
		pin.iRagdoll = iRagdoll;
		pin.vecHit = vecHit;
		pin.vecWall = vecWall;
		pin.vecDir = dir;
		pin.vecTarget = vecWall - dir * GEPIN_BODY_DEPTH;
		pin.flStart = gpGlobals->curtime;
		pin.flPullStart = 0;
		pin.iElement = -1;
	}

	virtual void LevelShutdownPreEntity() { m_Pins.RemoveAll(); }

	virtual void Update( float frametime )
	{
		for ( int i = m_Pins.Count() - 1; i >= 0; i-- )
		{
			if ( !Think( m_Pins[i] ) )
				m_Pins.Remove( i );
		}
	}

private:
	static IRagdoll *GetRagdoll( int iRagdoll )
	{
		C_BaseEntity *pEnt = ClientEntityList().GetBaseEntity( iRagdoll );
		C_BaseAnimating *pAnim = pEnt ? pEnt->GetBaseAnimating() : NULL;
		if ( !pAnim || !pAnim->m_pRagdoll || pAnim->m_pRagdoll->RagdollBoneCount() <= 0 )
			return NULL;
		return pAnim->m_pRagdoll;
	}

	// false: done with it
	bool Think( GERagdollPin_t &pin )
	{
		IRagdoll *pRagdoll = GetRagdoll( pin.iRagdoll );
		if ( !pRagdoll )
			return pin.flPullStart == 0 && gpGlobals->curtime - pin.flStart < GEPIN_WAIT_RAGDOLL;

		if ( pin.flPullStart == 0 )
		{
			// The part nearest where the bolt went in
			float flBest = FLT_MAX;
			for ( int i = 0; i < pRagdoll->RagdollBoneCount(); i++ )
			{
				IPhysicsObject *pObj = pRagdoll->GetElement( i );
				if ( !pObj )
					continue;
				Vector pos;
				pObj->GetPosition( &pos, NULL );
				const float d = pos.DistToSqr( pin.vecHit );
				if ( d < flBest )
				{
					flBest = d;
					pin.iElement = i;
				}
			}
			if ( pin.iElement < 0 )
				return false;

			// The whole body is knocked towards the wall
			for ( int i = 0; i < pRagdoll->RagdollBoneCount(); i++ )
			{
				IPhysicsObject *pObj = pRagdoll->GetElement( i );
				if ( !pObj )
					continue;
				Vector vel;
				pObj->GetVelocity( &vel, NULL );
				vel += pin.vecDir * GEPIN_PUSH_SPEED;
				pObj->SetVelocity( &vel, NULL );
				pObj->Wake();
			}
			pin.flPullStart = gpGlobals->curtime;
		}

		IPhysicsObject *pObj = pRagdoll->GetElement( pin.iElement );
		if ( !pObj )
			return false;
		if ( !pObj->IsMotionEnabled() )
			return false;	// Already held

		Vector pos;
		QAngle ang;
		pObj->GetPosition( &pos, &ang );
		Vector toTarget = pin.vecTarget - pos;
		const float flDist = toTarget.Length();

		const bool bTimeUp = gpGlobals->curtime - pin.flPullStart > GEPIN_PULL_TIME;
		if ( flDist <= GEPIN_REACHED || ( bTimeUp && flDist <= GEPIN_GIVE_UP ) )
		{
			// Held where the bolt went into the wall
			pObj->SetPosition( pin.vecTarget, ang, true );
			pObj->SetVelocity( &vec3_origin, &vec3_origin );
			pObj->EnableMotion( false );
			return false;
		}
		if ( bTimeUp )
			return false;	// Something's in the way: an ordinary ragdoll

		// Straight to the spot, arriving in about a 20th of a second
		Vector vel = toTarget * 20.0f;
		if ( vel.Length() > GEPIN_MAX_SPEED )
			vel *= GEPIN_MAX_SPEED / vel.Length();
		AngularImpulse angVel;
		pObj->GetVelocity( NULL, &angVel );
		pObj->SetVelocity( &vel, &angVel );
		pObj->Wake();
		return true;
	}

	CUtlVector<GERagdollPin_t> m_Pins;
};

static CGERagdollPinSystem g_GERagdollPinSystem;

class C_TEGERagdollPin : public C_BaseTempEntity
{
public:
	DECLARE_CLASS( C_TEGERagdollPin, C_BaseTempEntity );
	DECLARE_CLIENTCLASS();

	C_TEGERagdollPin( void )
	{
		m_iRagdoll = 0;
		m_vecHit.Init();
		m_vecWall.Init();
	}

	virtual void PostDataUpdate( DataUpdateType_t updateType )
	{
		if ( ge_hl2bolt_pin.GetBool() )
			g_GERagdollPinSystem.Add( m_iRagdoll, m_vecHit, m_vecWall );
	}

	int		m_iRagdoll;
	Vector	m_vecHit;
	Vector	m_vecWall;
};

IMPLEMENT_CLIENTCLASS_EVENT_DT( C_TEGERagdollPin, DT_TEGERagdollPin, CTEGERagdollPin )
	RecvPropInt( RECVINFO( m_iRagdoll ) ),
	RecvPropVector( RECVINFO( m_vecHit ) ),
	RecvPropVector( RECVINFO( m_vecWall ) ),
END_RECV_TABLE()
