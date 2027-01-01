///////////// Copyright 2026 GoldenEye: Source. All rights reserved. /////////////
//
//   Project     : Client (GES)
//   File        : ge_hl2dm_mappictures.cpp
//   Description :
//      Pictures of the imported Half-Life 2: Deathmatch maps for the map picker.
//      HL2DM has pictures for its own seven maps only, and they're small squares.
//      So each imported map gets its own, taken in the game the first time it's
//      played (or by ges_hl2dm_map_pictures): a wide one like GoldenEye's loading
//      screens for the preview, and a thumbnail like GoldenEye's for the list.
//      They're made on the player's computer from their own install and kept in
//      materials/vgui/maps/ges_hl2dm/ of the mod; nothing of HL2DM's is copied.
//
////////////////////////////////////////////////////////////////////////////
#include "cbase.h"
#include "ge_hl2dm_import.h"
#include "filesystem.h"
#include "vtf/vtf.h"
#include "materialsystem/imaterialsystem.h"
#include "bitmap/imageformat.h"
#include "engine/IEngineTrace.h"
#include "view.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static ConVar ges_hl2dm_map_pictures_auto( "ges_hl2dm_map_pictures_auto", "1", FCVAR_ARCHIVE, "Take a picture of an imported Half-Life 2 map for the map picker the first time it's played, if it has none." );

#define GEMAPPIC_DIR		"materials/vgui/maps/ges_hl2dm"
#define GEMAPPIC_DELAY		2.5f	// Seconds in the map before the picture (things settle, the view fades in)
#define GEMAPPIC_EYE		64.0f

static char		s_szMap[MAX_PATH];		// Map the picture is for
static float	s_flMapStart = -1;		// When we were first alive (or watching) in it
static bool		s_bTaken;				// Taken (or given up) for this map

// The batch (ges_hl2dm_map_pictures): maps still to visit
static CUtlVector<CUtlString> s_BatchMaps;
static float s_flBatchNext = -1;

static void PicturePath( const char *map, const char *kind, const char *ext, char *out, int len )
{
	Q_snprintf( out, len, GEMAPPIC_DIR "/%s_%s.%s", map, kind, ext );
}

bool GEHL2DM_HasMapPicture( const char *map, const char *kind )
{
	char path[MAX_PATH];
	PicturePath( map, kind, "vmt", path, sizeof( path ) );
	return filesystem->FileExists( path, "MOD" );
}

bool GEHL2DM_GetMapPicture( const char *map, bool bWide, char *image, int len )
{
	if ( !map || !GEHL2DM_IsImportedMap( map ) || !GEHL2DM_HasMapPicture( map, bWide ? "wide" : "thumb" ) )
		return false;
	Q_snprintf( image, len, "maps/ges_hl2dm/%s_%s", map, bWide ? "wide" : "thumb" );
	return true;
}

static void CurrentMap( char *out, int len )
{
	out[0] = 0;
	const char *level = engine->GetLevelName();	// maps/<name>.bsp
	if ( !level || !level[0] )
		return;
	Q_FileBase( level, out, len );
}

// Somewhere with a view: of 24 directions from here, the one that sees furthest
static bool PickView( const Vector &start, Vector &origin, QAngle &angles )
{
	if ( enginetrace->GetPointContents( start ) & CONTENTS_SOLID )
		return false;

	float flBest = 0;
	for ( int i = 0; i < 24; i++ )
	{
		QAngle a( 8.0f, i * 15.0f, 0 );
		Vector fwd;
		AngleVectors( a, &fwd );
		trace_t tr;
		UTIL_TraceLine( start, start + fwd * 4096.0f, MASK_SOLID_BRUSHONLY, NULL, COLLISION_GROUP_NONE, &tr );
		if ( tr.startsolid )
			return false;
		// Something to see beside it too, not a gap in a wall
		float flSide = 0;
		for ( int s = -1; s <= 1; s += 2 )
		{
			QAngle b( a.x, a.y + s * 20.0f, 0 );
			Vector f2;
			AngleVectors( b, &f2 );
			trace_t tr2;
			UTIL_TraceLine( start, start + f2 * 4096.0f, MASK_SOLID_BRUSHONLY, NULL, COLLISION_GROUP_NONE, &tr2 );
			flSide += tr2.fraction;
		}
		const float flScore = tr.fraction + 0.5f * flSide;
		if ( flScore > flBest )
		{
			flBest = flScore;
			angles = a;
		}
	}
	if ( flBest * 4096.0f < 256.0f )
		return false;	// Boxed in
	origin = start;
	return true;
}

bool GEHL2DM_MapPictureWanted( Vector &origin, QAngle &angles, char *map, int len )
{
	char cur[MAX_PATH];
	CurrentMap( cur, sizeof( cur ) );
	if ( Q_stricmp( cur, s_szMap ) )
	{
		Q_strncpy( s_szMap, cur, sizeof( s_szMap ) );
		s_flMapStart = -1;
		s_bTaken = false;
	}
	if ( s_bTaken || !cur[0] || !engine->IsInGame() || engine->IsPaused() )
		return false;
	if ( !ges_hl2dm_map_pictures_auto.GetBool() && s_BatchMaps.Count() == 0 && s_flBatchNext < 0 )
		return false;
	if ( !GEHL2DM_IsImportedMap( cur ) || ( GEHL2DM_HasMapPicture( cur, "wide" ) && GEHL2DM_HasMapPicture( cur, "thumb" ) ) )
	{
		s_bTaken = true;
		return false;
	}

	C_BasePlayer *pPlayer = C_BasePlayer::GetLocalPlayer();
	if ( !pPlayer )
		return false;

	// From where the player is: alive, or watching before they join
	Vector start;
	if ( pPlayer->IsAlive() && !pPlayer->IsObserver() )
		start = pPlayer->GetAbsOrigin() + Vector( 0, 0, GEMAPPIC_EYE );
	else
		start = MainViewOrigin();

	if ( s_flMapStart < 0 )
	{
		s_flMapStart = gpGlobals->realtime;
		return false;
	}
	if ( gpGlobals->realtime - s_flMapStart < GEMAPPIC_DELAY )
		return false;

	if ( !PickView( start, origin, angles ) )
	{
		// Try again from wherever they are in a moment
		s_flMapStart = gpGlobals->realtime;
		return false;
	}

	s_bTaken = true;
	Q_strncpy( map, cur, len );
	return true;
}

static int PowerOfTwoAtLeast( int n )
{
	int p = 1;
	while ( p < n )
		p <<= 1;
	return p;
}

// rgb (w x h) into a w2 x h2 picture (power of two sizes), black below it
static bool WritePicture( const char *map, const char *kind, const unsigned char *rgb, int w, int h )
{
	const int tw = PowerOfTwoAtLeast( w ), th = PowerOfTwoAtLeast( h );
	IVTFTexture *pTex = CreateVTFTexture();
	if ( !pTex->Init( tw, th, 1, IMAGE_FORMAT_RGB888, TEXTUREFLAGS_NOMIP | TEXTUREFLAGS_NOLOD | TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT, 1 ) )
	{
		DestroyVTFTexture( pTex );
		return false;
	}
	unsigned char *dst = pTex->ImageData( 0, 0, 0 );
	memset( dst, 0, tw * th * 3 );
	for ( int y = 0; y < h; y++ )
		memcpy( dst + y * tw * 3, rgb + y * w * 3, w * 3 );
	pTex->ConvertImageFormat( IMAGE_FORMAT_BGR888, false );

	char rel[MAX_PATH], abs[MAX_PATH];
	Q_snprintf( abs, sizeof( abs ), "%s/" GEMAPPIC_DIR, engine->GetGameDirectory() );
	Q_FixSlashes( abs );
	filesystem->CreateDirHierarchy( abs, NULL );

	CUtlBuffer buf;
	bool bOk = pTex->Serialize( buf );
	DestroyVTFTexture( pTex );
	PicturePath( map, kind, "vtf", rel, sizeof( rel ) );
	Q_snprintf( abs, sizeof( abs ), "%s/%s", engine->GetGameDirectory(), rel );
	Q_FixSlashes( abs );
	bOk = bOk && filesystem->WriteFile( abs, NULL, buf );

	// The material last: the menu looks for it
	CUtlBuffer vmt( 0, 0, CUtlBuffer::TEXT_BUFFER );
	vmt.Printf( "\"UnlitGeneric\"\n{\n\t\"$basetexture\" \"vgui/maps/ges_hl2dm/%s_%s\"\n\t\"$ignorez\" 1\n\t\"$vertexcolor\" 1\n\t\"$nocull\" 1\n}\n", map, kind );
	PicturePath( map, kind, "vmt", rel, sizeof( rel ) );
	Q_snprintf( abs, sizeof( abs ), "%s/%s", engine->GetGameDirectory(), rel );
	Q_FixSlashes( abs );
	bOk = bOk && filesystem->WriteFile( abs, NULL, vmt );
	return bOk;
}

void GEHL2DM_SaveMapPicture( const char *map, bool bWide, const unsigned char *rgb, int w, int h )
{
	const bool bOk = WritePicture( map, bWide ? "wide" : "thumb", rgb, w, h );
	if ( bOk )
		Msg( "Half-Life 2 map picture: %s (%s)\n", map, bWide ? "preview" : "thumbnail" );
	else
		Warning( "Half-Life 2 map picture: couldn't write %s's\n", map );

	if ( !bWide && s_BatchMaps.Count() + ( s_flBatchNext >= 0 ? 1 : 0 ) > 0 )
		s_flBatchNext = gpGlobals->realtime + 1.0f;
}

//-----------------------------------------------------------------------------
// ges_hl2dm_map_pictures: visits each imported map without pictures in turn
//-----------------------------------------------------------------------------
static void BatchNext()
{
	while ( s_BatchMaps.Count() )
	{
		CUtlString map = s_BatchMaps[0];
		s_BatchMaps.Remove( 0 );
		if ( GEHL2DM_HasMapPicture( map.Get(), "wide" ) && GEHL2DM_HasMapPicture( map.Get(), "thumb" ) )
			continue;
		Msg( "Half-Life 2 map pictures: %s (%d more after it)\n", map.Get(), s_BatchMaps.Count() );
		s_flBatchNext = gpGlobals->realtime + 90.0f;	// Give up on a map after this long
		engine->ClientCmd_Unrestricted( VarArgs( "map %s\n", map.Get() ) );
		return;
	}
	s_flBatchNext = -1;
	Msg( "Half-Life 2 map pictures: done\n" );
	engine->ClientCmd_Unrestricted( "disconnect\n" );
}

class CGEHL2DMMapPictureSystem : public CAutoGameSystemPerFrame
{
public:
	CGEHL2DMMapPictureSystem() : CAutoGameSystemPerFrame( "CGEHL2DMMapPictureSystem" ) {}
	virtual void Update( float frametime )
	{
		if ( s_flBatchNext >= 0 && gpGlobals->realtime >= s_flBatchNext )
		{
			s_flBatchNext = -1;
			BatchNext();
		}
	}
};
static CGEHL2DMMapPictureSystem s_MapPictureSystem;

CON_COMMAND( ges_hl2dm_map_pictures, "Takes pictures for the map picker of every imported Half-Life 2 map that has none, loading each in turn. 'all': again for every one." )
{
	s_BatchMaps.RemoveAll();
	CUtlVector<CUtlString> maps;
	GEHL2DM_GetMaps( maps );
	const bool bAll = args.ArgC() > 1 && !Q_stricmp( args[1], "all" );
	for ( int i = 0; i < maps.Count(); i++ )
	{
		if ( bAll || !GEHL2DM_HasMapPicture( maps[i].Get(), "wide" ) || !GEHL2DM_HasMapPicture( maps[i].Get(), "thumb" ) )
		{
			if ( bAll )
			{
				for ( int k = 0; k < 2; k++ )
				{
					char rel[MAX_PATH];
					PicturePath( maps[i].Get(), k ? "wide" : "thumb", "vmt", rel, sizeof( rel ) );
					filesystem->RemoveFile( rel, "MOD" );
				}
			}
			s_BatchMaps.AddToTail( maps[i] );
		}
	}
	if ( !s_BatchMaps.Count() )
	{
		Msg( "Every imported Half-Life 2 map has its pictures.\n" );
		return;
	}
	Msg( "Half-Life 2 map pictures: %d maps to visit\n", s_BatchMaps.Count() );
	BatchNext();
}
