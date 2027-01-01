///////////// Copyright (c) 2026, Goldeneye: Source. All rights reserved. /////////////
//
// File: ge_laserdot.cpp
// Description:
//      See header
//
/////////////////////////////////////////////////////////////////////////////////////
#include "cbase.h"
#include "ge_laserdot.h"

#ifdef CLIENT_DLL
	#include "beamdraw.h"
	#include "view.h"
	#include "c_baseplayer.h"
	#include "clientleafsystem.h"
	#include "ge_splitscreen_client.h"
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

// The laser goes through windows, for aiming and for drawing it
#define GE_LASERDOT_MASK		( MASK_SHOT & ~CONTENTS_WINDOW )

// HL2's own dot (read from the player's HL2, like the weapon's model), and one of
// GoldenEye's in case it can't be found
#define GE_LASERDOT_SPRITE			"sprites/redglow1"
#define GE_LASERDOT_SPRITE_FALLBACK	"sprites/laser_muzzle1"

LINK_ENTITY_TO_CLASS( env_ge_laserdot, CGELaserDot );

IMPLEMENT_NETWORKCLASS_ALIASED( GELaserDot, DT_GELaserDot )

// (its place and owner are in the base class)
BEGIN_NETWORK_TABLE( CGELaserDot, DT_GELaserDot )
END_NETWORK_TABLE()

#ifdef GAME_DLL

BEGIN_DATADESC( CGELaserDot )
	DEFINE_THINKFUNC( FollowThink ),
END_DATADESC()

CGELaserDot::CGELaserDot()
{
	m_vecSurfaceNormal.Init();
}

CGELaserDot *CGELaserDot::Create( CBasePlayer *pOwner, CGEWeapon *pWeapon )
{
	CGELaserDot *pDot = (CGELaserDot*)CBaseEntity::CreateNoSpawn( "env_ge_laserdot", pOwner->EyePosition(), vec3_angle, pOwner );
	if ( !pDot )
		return NULL;

	pDot->m_hWeapon = pWeapon;
	DispatchSpawn( pDot );
	pDot->UpdatePosition();
	return pDot;
}

void CGELaserDot::Spawn( void )
{
	BaseClass::Spawn();

	SetMoveType( MOVETYPE_NONE );
	SetSolid( SOLID_NONE );
	AddSolidFlags( FSOLID_NOT_SOLID );
	AddEffects( EF_NOSHADOW );
	UTIL_SetSize( this, -Vector( 4, 4, 4 ), Vector( 4, 4, 4 ) );
	AddEFlags( EFL_FORCE_CHECK_TRANSMIT );

	SetThink( &CGELaserDot::FollowThink );
	SetNextThink( gpGlobals->curtime );
}

bool CGELaserDot::IsGuiding( CBaseEntity *pOwner, CBaseEntity *pWeapon )
{
	if ( IsMarkedForDeletion() || !pOwner || GetOwnerEntity() != pOwner || !pWeapon || m_hWeapon.Get() != pWeapon )
		return false;

	CBasePlayer *pPlayer = ToBasePlayer( pOwner );
	return pPlayer && pPlayer->IsAlive() && !pPlayer->IsObserver() && pPlayer->GetActiveWeapon() == pWeapon;
}

void CGELaserDot::FollowThink( void )
{
	if ( !UpdatePosition() )
	{
		UTIL_Remove( this );
		return;
	}
	SetNextThink( gpGlobals->curtime + gpGlobals->interval_per_tick );
}

bool CGELaserDot::UpdatePosition( void )
{
	if ( !IsGuiding( GetOwnerEntity(), m_hWeapon ) )
		return false;

	// The owner's own eyes: a split screen guest is a player of their own on the server
	CBasePlayer *pOwner = ToBasePlayer( GetOwnerEntity() );
	Vector vecForward;
	pOwner->EyeVectors( &vecForward );
	const Vector vecEye = pOwner->EyePosition();

	trace_t tr;
	UTIL_TraceLine( vecEye, vecEye + vecForward * MAX_TRACE_LENGTH, GE_LASERDOT_MASK, pOwner, COLLISION_GROUP_NONE, &tr );

	SetAbsOrigin( tr.endpos );
	m_vecSurfaceNormal = tr.plane.normal;

	CBaseEntity *pHit = tr.DidHitNonWorldEntity() ? tr.m_pEnt : NULL;
	m_hTargetEnt = ( pHit && pHit->m_takedamage != DAMAGE_NO ) ? pHit : NULL;
	return true;
}

Vector CGELaserDot::GetChasePosition( void )
{
	if ( m_hTargetEnt )
		return m_hTargetEnt->WorldSpaceCenter();
	// A little into the wall, so the rocket hits it there
	return GetAbsOrigin() - m_vecSurfaceNormal * 10;
}

#else // CLIENT_DLL

CGELaserDot::CGELaserDot()
{
}

void CGELaserDot::OnDataChanged( DataUpdateType_t updateType )
{
	BaseClass::OnDataChanged( updateType );

	if ( updateType == DATA_UPDATE_CREATED )
	{
		IMaterial *pMaterial = materials->FindMaterial( GE_LASERDOT_SPRITE, TEXTURE_GROUP_CLIENT_EFFECTS, false );
		const bool bFound = pMaterial && !pMaterial->IsErrorMaterial();
		m_hSpriteMaterial.Init( bFound ? GE_LASERDOT_SPRITE : GE_LASERDOT_SPRITE_FALLBACK, TEXTURE_GROUP_CLIENT_EFFECTS );

		SetNextClientThink( CLIENT_THINK_ALWAYS );
	}
}

Vector CGELaserDot::GetDotPosition( bool bDrawing )
{
	C_BasePlayer *pOwner = ToBasePlayer( GetOwnerEntity() );
	if ( !pOwner || pOwner->IsDormant() )
		return GetAbsOrigin();

	// In the owner's own first person view it's always in the middle of the view. Each split
	// screen view is drawn in turn, so this is asked for each.
	bool bOwnView = false;
	if ( bDrawing )
	{
		if ( GESS_IsSplitActive() )
			bOwnView = GESS_ShouldHideForCurrentView( pOwner );
		else
			bOwnView = pOwner == C_BasePlayer::GetLocalPlayer() && C_BasePlayer::LocalPlayerInFirstPersonView();
	}

	Vector vecEye, vecForward;
	QAngle angEye;
	float fov, fovViewmodel;
	if ( bOwnView )
	{
		vecEye = CurrentViewOrigin();
		vecForward = CurrentViewForward();
	}
	else
	{
		// Another player of this screen's camera, or what's known of a player elsewhere
		if ( !GESS_GetPlayerViewSetup( pOwner, vecEye, angEye, fov, fovViewmodel ) )
		{
			vecEye = pOwner->EyePosition();
			angEye = pOwner->EyeAngles();
		}
		AngleVectors( angEye, &vecForward );
	}

	trace_t tr;
	UTIL_TraceLine( vecEye, vecEye + vecForward * MAX_TRACE_LENGTH, GE_LASERDOT_MASK, pOwner, COLLISION_GROUP_NONE, &tr );

	// Off the surface a little, so it isn't half in it
	return tr.endpos + tr.plane.normal * 4.0f;
}

void CGELaserDot::ClientThink( void )
{
	// It's drawn away from its networked place, keep what it's culled by up to date
	if ( GetRenderHandle() != INVALID_CLIENT_RENDER_HANDLE )
		ClientLeafSystem()->RenderableChanged( GetRenderHandle() );
}

void CGELaserDot::GetRenderBoundsWorldspace( Vector &absMins, Vector &absMaxs )
{
	// Around both places, with room for how far the aim turns in a frame
	const Vector vecDot = GetDotPosition( false );
	const Vector vecNet = GetAbsOrigin();
	float flRoom = 64.0f;
	if ( GetOwnerEntity() )
		flRoom += ( vecDot - GetOwnerEntity()->GetAbsOrigin() ).Length() * 0.15f;

	VectorMin( vecDot, vecNet, absMins );
	VectorMax( vecDot, vecNet, absMaxs );
	absMins -= Vector( flRoom, flRoom, flRoom );
	absMaxs += Vector( flRoom, flRoom, flRoom );
}

int CGELaserDot::DrawModel( int flags )
{
	if ( !m_hSpriteMaterial )
		return 0;

	const Vector vecDot = GetDotPosition( true );

	// HL2's size and flutter, but still to be seen in a small split screen view from afar
	const float flSize = MAX( 16.0f, ( vecDot - CurrentViewOrigin() ).Length() * 0.012f );
	const float flScale = flSize * random->RandomFloat( 0.75f, 1.25f );

	color32 color = { 255, 255, 255, 255 };
	CMatRenderContextPtr pRenderContext( materials );
	pRenderContext->Bind( m_hSpriteMaterial, this );
	DrawSprite( vecDot, flScale, flScale, color );
	return 1;
}

#endif
