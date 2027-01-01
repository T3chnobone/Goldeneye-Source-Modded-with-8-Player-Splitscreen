///////////// Copyright 2026 GoldenEye: Source. All rights reserved. /////////////
//
//   Project     : Server (GES)
//   File        : te_ge_ragdollpin.cpp
//   Description :
//      Tells every client that a ragdoll is pinned to a wall: Half-Life 2's
//      crossbow bolt killed its player with a wall close behind them
//      (npc_hl2bolt.cpp). Ragdolls are the clients' own (client side physics),
//      so each client fastens its own copy (c_te_ge_ragdollpin.cpp).
//
////////////////////////////////////////////////////////////////////////////
#include "cbase.h"
#include "basetempentity.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

class CTEGERagdollPin : public CBaseTempEntity
{
public:
	DECLARE_CLASS( CTEGERagdollPin, CBaseTempEntity );
	DECLARE_SERVERCLASS();

	CTEGERagdollPin( const char *name ) : CBaseTempEntity( name )
	{
		m_iRagdoll = 0;
		m_vecHit.Init();
		m_vecWall.Init();
	}

	CNetworkVar( int, m_iRagdoll );		// entity index of the ragdoll
	CNetworkVector( m_vecHit );			// where the bolt went into the body
	CNetworkVector( m_vecWall );		// where it went into the wall
};

IMPLEMENT_SERVERCLASS_ST( CTEGERagdollPin, DT_TEGERagdollPin )
	SendPropInt( SENDINFO( m_iRagdoll ), MAX_EDICT_BITS, SPROP_UNSIGNED ),
	SendPropVector( SENDINFO( m_vecHit ), -1, SPROP_COORD ),
	SendPropVector( SENDINFO( m_vecWall ), -1, SPROP_COORD ),
END_SEND_TABLE()

static CTEGERagdollPin g_TEGERagdollPin( "GE Ragdoll Pin" );

void TE_GERagdollPin( CBaseEntity *pRagdoll, const Vector &vecHit, const Vector &vecWall )
{
	if ( !pRagdoll )
		return;

	g_TEGERagdollPin.m_iRagdoll = pRagdoll->entindex();
	g_TEGERagdollPin.m_vecHit = vecHit;
	g_TEGERagdollPin.m_vecWall = vecWall;

	// Everyone (ragdolls are sent to everyone), reliably: it's sent once
	CReliableBroadcastRecipientFilter filter;
	g_TEGERagdollPin.Create( filter, 0.0f );
}
