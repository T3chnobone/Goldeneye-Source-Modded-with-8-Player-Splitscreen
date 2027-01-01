///////////// Copyright (c) 2026, Goldeneye: Source. All rights reserved. /////////////
//
// File: c_ge_rocket.cpp
// Description:
//      Client side of the rocket launcher's rocket (npc_rocket).
//
//      The server spawns the rocket a fixed distance in front of the shooter's
//      eye, which isn't where the rocket on their first person launcher is drawn
//      (the gun is drawn with its own field of view, and in split screen each
//      view has its own size). So in the shooter's own first person view the
//      rocket is drawn moved by the difference between the tip of their gun
//      and where the server put it, fading back to its real place over a
//      moment: it visibly leaves the launcher, then follows its real path.
//      Everyone else sees it where it really is; gameplay is all on the server.
//
/////////////////////////////////////////////////////////////////////////////////////
#include "cbase.h"
#include "basegrenade_shared.h"
#include "c_baseplayer.h"
#include "c_baseviewmodel.h"
#include "view.h"
#include "ge_weapon.h"
#include "ge_splitscreen_client.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static ConVar cl_ge_rocket_vm_blend( "cl_ge_rocket_vm_blend", "0.25", FCVAR_ARCHIVE,
	"Seconds a fired rocket takes to move from the first person launcher's tip to its real path (0 = off)" );
static ConVar cl_ge_rocket_vm_forward( "cl_ge_rocket_vm_forward", "0", FCVAR_ARCHIVE,
	"How far in front of the first person launcher's muzzle a fired rocket starts" );

// Where the server puts a player's rocket relative to their eye (weapon_rocket_launcher.cpp)
#define GE_ROCKET_SPAWN_RIGHT	4.5f
#define GE_ROCKET_SPAWN_FORWARD	16.5f
#define GE_ROCKET_SPAWN_UP		-5.25f

class C_GERocket : public C_BaseGrenade
{
public:
	DECLARE_CLASS( C_GERocket, C_BaseGrenade );
	DECLARE_CLIENTCLASS();

	C_GERocket();

	virtual void			OnDataChanged( DataUpdateType_t updateType );
	virtual const Vector&	GetRenderOrigin( void );
	virtual int				DrawModel( int flags );

private:
	// How far to draw the rocket from its real place in the view being drawn
	bool	GetViewOffset( Vector &offset );

	float	m_flCreateTime;
	bool	m_bTipBlend;		// Fired by one of this client's players, still blending

	Vector	m_vecRenderOrigin;
	Vector	m_vecBonesOrigin;	// Render origin the bones were last set up at
};

IMPLEMENT_CLIENTCLASS_DT( C_GERocket, DT_GERocket, CGERocket )
END_RECV_TABLE()

C_GERocket::C_GERocket()
{
	m_flCreateTime = 0;
	m_bTipBlend = false;
	m_vecRenderOrigin.Init();
	m_vecBonesOrigin.Init();
}

void C_GERocket::OnDataChanged( DataUpdateType_t updateType )
{
	BaseClass::OnDataChanged( updateType );

	if ( updateType == DATA_UPDATE_CREATED )
	{
		m_flCreateTime = gpGlobals->curtime;

		// Only rockets fired by a player of this client (player 1 or a split screen guest)
		C_BaseEntity *pThrower = GetThrower();
		m_bTipBlend = pThrower && ( pThrower == C_BasePlayer::GetLocalPlayer() || GESS_IsLocalGuest( pThrower ) );
	}
}

bool C_GERocket::GetViewOffset( Vector &offset )
{
	if ( !m_bTipBlend )
		return false;

	const float flBlend = cl_ge_rocket_vm_blend.GetFloat();
	const float flAge = gpGlobals->curtime - m_flCreateTime;
	if ( flBlend <= 0 || flAge >= flBlend )
	{
		m_bTipBlend = false;
		return false;
	}

	C_BasePlayer *pThrower = ToBasePlayer( GetThrower() );
	if ( !pThrower || !pThrower->IsAlive() )
		return false;

	// Only in the shooter's own first person view
	Vector viewOrigin;
	QAngle viewAngles;
	if ( GESS_IsSplitActive() )
	{
		// The view being drawn is the shooter's, in first person
		if ( !GESS_ShouldHideForCurrentView( pThrower ) )
			return false;

		float fov, fovViewmodel;
		if ( !GESS_GetPlayerViewSetup( pThrower, viewOrigin, viewAngles, fov, fovViewmodel ) )
			return false;
	}
	else
	{
		if ( pThrower != C_BasePlayer::GetLocalPlayer() || C_BasePlayer::ShouldDrawLocalPlayer() ||
			 pThrower->GetObserverMode() != OBS_MODE_NONE )
			return false;

		viewOrigin = MainViewOrigin();
		viewAngles = MainViewAngles();
	}

	// Still holding the rocket launcher
	C_GEWeapon *pWeapon = ToGEWeapon( pThrower->GetActiveWeapon() );
	if ( !pWeapon || pWeapon->GetWeaponID() != WEAPON_ROCKET_LAUNCHER )
		return false;

	C_BaseViewModel *pViewModel = pThrower->GetViewModel( 0 );
	if ( !pViewModel || pViewModel->IsEffectActive( EF_NODRAW ) )
		return false;

	const int iMuzzle = pViewModel->LookupAttachment( "muzzle" );
	if ( iMuzzle <= 0 )
		return false;

	// The muzzle where it's seen on screen (GetAttachment corrects for the gun's field of view)
	Vector vecTip;
	QAngle angTip;
	if ( !pViewModel->GetAttachment( iMuzzle, vecTip, angTip ) )
		return false;

	Vector vecRocketFwd;
	AngleVectors( GetAbsAngles(), &vecRocketFwd );
	vecTip += vecRocketFwd * cl_ge_rocket_vm_forward.GetFloat();

	// Where the server would put the rocket from this view right now
	Vector vecFwd, vecRight, vecUp;
	AngleVectors( viewAngles, &vecFwd, &vecRight, &vecUp );
	const Vector vecSpawn = viewOrigin + vecRight * GE_ROCKET_SPAWN_RIGHT + vecFwd * GE_ROCKET_SPAWN_FORWARD + vecUp * GE_ROCKET_SPAWN_UP;

	// Full offset at first, easing out to none
	const float t = flAge / flBlend;
	const float flWeight = 1.0f - t * t * ( 3.0f - 2.0f * t );

	offset = ( vecTip - vecSpawn ) * flWeight;
	return true;
}

const Vector& C_GERocket::GetRenderOrigin( void )
{
	Vector offset;
	if ( !GetViewOffset( offset ) )
		return BaseClass::GetRenderOrigin();

	m_vecRenderOrigin = BaseClass::GetRenderOrigin() + offset;
	return m_vecRenderOrigin;
}

int C_GERocket::DrawModel( int flags )
{
	// Split screen draws several views a frame, but bones are set up once a frame:
	// when this view draws the rocket somewhere else, set them up again
	const Vector &vecOrigin = GetRenderOrigin();
	if ( vecOrigin != m_vecBonesOrigin )
	{
		InvalidateBoneCache();
		m_vecBonesOrigin = vecOrigin;
	}

	return BaseClass::DrawModel( flags );
}
