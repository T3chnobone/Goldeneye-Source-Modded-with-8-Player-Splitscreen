///////////// Copyright 2026 GoldenEye: Source. All rights reserved. /////////////
//
//   Project     : Client (GES)
//   File        : ge_splitscreen_padhub.cpp
//   Description :
//      Shares the split screen lobby with Pad Hub (a separate tray app, see
//      F:\claude\pad-hub or the pad-hub project): which controller is which
//      player, their profile and team, the team / player scores and who drives
//      the menus. Other games read it from the hub to line their players up
//      the same way. Does nothing when the hub isn't running.
//
////////////////////////////////////////////////////////////////////////////

// The client library is plain C++ (sockets + STL), so it goes before the SDK headers
#include "padhub/padhub_client.h"

#include "cbase.h"
#include "ge_splitscreen_client.h"
#include "ge_splitscreen_gamepad.h"
#include "ge_splitscreen_profiles.h"
#include "c_team.h"
#include "c_playerresource.h"
#include "ge_shareddefs.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static ConVar ges_ss_padhub( "ges_ss_padhub", "1", FCVAR_ARCHIVE, "Share the split screen lobby, profiles, scores and menu control with Pad Hub (localhost)." );
static ConVar ges_ss_padhub_pickup( "ges_ss_padhub_pickup", "1", FCVAR_ARCHIVE, "In the menus, controllers another game (or the last game played) had in its Pad Hub lobby join as the same player with the same person's profile." );
static ConVar ges_ss_padhub_port( "ges_ss_padhub_port", "27935", FCVAR_ARCHIVE, "Pad Hub's port." );

class CGESSPadHub : public CAutoGameSystemPerFrame
{
public:
	CGESSPadHub() : CAutoGameSystemPerFrame( "CGESSPadHub" ), m_bStarted( false ), m_flNextPublish( 0 ), m_flNextPickUp( 0 ), m_flConnectedAt( 0 ), m_bLobbyRead( false ) { memset( m_szPickedUp, 0, sizeof( m_szPickedUp ) ); }

	virtual void Shutdown()
	{
		m_Client.Stop();
		m_bStarted = false;
	}

	virtual void Update( float frametime )
	{
		if ( !ges_ss_padhub.GetBool() )
		{
			if ( m_bStarted ) { m_Client.Stop(); m_bStarted = false; }
			return;
		}
		if ( !m_bStarted )
		{
			m_Client.Start( s_pszApp, ges_ss_padhub_port.GetInt() );
			m_bStarted = true;
			if ( m_flStartedAt == 0 )
				m_flStartedAt = Plat_FloatTime();
		}

		const double now = Plat_FloatTime();
		if ( now >= m_flNextPublish )
		{
			m_flNextPublish = now + 0.25;
			Publish();
		}
		m_Client.Poll();
		if ( now >= m_flNextPickUp )
		{
			m_flNextPickUp = now + 0.5;
			PickUpLobby();
		}
	}

	// Still finding out who Pad Hub says is playing (see GESS_PadHubDeciding)
	bool Deciding() const
	{
		if ( m_bDecided || !ges_ss_padhub.GetBool() || !ges_ss_padhub_pickup.GetBool() )
			return false;
		// Not running: a moment to connect at launch, then no more waiting
		if ( !m_Client.Connected() )
			return m_flStartedAt == 0 || Plat_FloatTime() - m_flStartedAt < 1.5;
		return Plat_FloatTime() - m_flStartedAt < 5.0;	// (never longer than this)
	}

	void PrintStatus()
	{
		Msg( "Pad Hub: %s\n", !ges_ss_padhub.GetBool() ? "off (ges_ss_padhub 0)" : m_Client.Connected() ? "connected" : "not running (retrying)" );
	}

private:
	static const char *TeamName( int team )
	{
		if ( team == TEAM_MI6 ) return "MI6";
		if ( team == TEAM_JANUS ) return "Janus";
		return NULL;
	}

	void Publish()
	{
		CGESplitScreenClient *ss = GESplitScreenClient();
		CGESSGamepads *pads = GESSGamepads();

		// Lobby: every split screen player, with the controller they hold
		std::vector<Json> lobby;
		for ( int slot = 0; slot < GES_SS_MAX_PLAYERS; slot++ )
		{
			const GESSSlotState_t state = ss->GetSlotState( slot );
			if ( state == GESS_SLOT_EMPTY && slot > 0 )
				continue;
			const int pad = ss->GetSlotPad( slot );
			if ( slot == 0 && state == GESS_SLOT_EMPTY && pad < 0 )
				continue;	// player 1 hasn't picked up a controller

			Json e = Json::object();
			if ( pad >= 0 )
			{
				const char *path = pads->GetPadPath( pad );
				if ( path && path[0] ) e.set( "path", path );
				const int xinput = pads->GetPadXInput( pad );
				if ( xinput > 0 ) e.set( "xinput", xinput );
				e.set( "controller", pads->GetPadName( pad ) );
			}
			e.set( "player", slot + 1 );
			e.set( "profile", ss->GetSlotName( slot ) );

			// The team they're on in the game, else the one they picked in the lobby
			int team = 0;
			C_BasePlayer *pPlayer = ss->GetSlotPlayer( slot );
			if ( pPlayer )
				team = pPlayer->GetTeamNumber();
			if ( !TeamName( team ) )
				team = ss->GetSlotTeam( slot );
			if ( TeamName( team ) )
				e.set( "team", TeamName( team ) );

			e.set( "state", state == GESS_SLOT_JOINED ? "playing" : state == GESS_SLOT_JOINING ? "joining" : state == GESS_SLOT_CHOOSING ? "choosing" : "menus" );
			if ( pPlayer && g_PR )
				e.set( "score", g_PR->GetPlayerScore( pPlayer->entindex() ) );
			lobby.push_back( e );
		}
		// (not until the hub's lobby has been read: our first lobby replaces the one
		// the hub kept from our last session, which is what we pick players up from)
		if ( m_bLobbyRead || !ges_ss_padhub_pickup.GetBool() )
			m_Client.SetLobby( lobby );

		// Our saved profiles, for linking to other games' profiles on the hub's People page
		std::vector<std::string> names;
		for ( int i = 0; i < GESSProfiles()->Count(); i++ )
			if ( const GESSProfile_t *p = GESSProfiles()->Get( i ) )
				names.push_back( p->name );
		m_Client.Profiles( names );

		// Scores: teams when teams are playing, and every player in the match
		Json scores = Json::object();
		if ( engine->IsInGame() )
		{
			Json teams = Json::array();
			for ( int t = TEAM_MI6; t <= TEAM_JANUS; t++ )
			{
				C_Team *pTeam = GetGlobalTeam( t );
				if ( !pTeam || pTeam->Get_Number_Players() <= 0 )
					continue;
				Json o = Json::object();
				o.set( "name", TeamName( t ) );
				o.set( "score", pTeam->GetRoundScore() );
				o.set( "match", pTeam->GetMatchScore() );
				Json &col = o.set( "color", Json::array() );
				if ( t == TEAM_MI6 ) { col.push( 60 ); col.push( 110 ); col.push( 230 ); }
				else { col.push( 220 ); col.push( 60 ); col.push( 50 ); }
				teams.push( o );
			}
			if ( !teams.a.empty() )
				scores.set( "teams", teams );

			Json players = Json::array();
			if ( g_PR )
			{
				for ( int i = 1; i <= gpGlobals->maxClients; i++ )
				{
					if ( !g_PR->IsConnected( i ) )
						continue;
					Json o = Json::object();
					o.set( "name", g_PR->GetPlayerName( i ) );
					o.set( "score", g_PR->GetPlayerScore( i ) );
					if ( TeamName( g_PR->GetTeam( i ) ) )
						o.set( "team", TeamName( g_PR->GetTeam( i ) ) );
					players.push( o );
				}
			}
			scores.set( "players", players );
			scores.set( "map", engine->GetLevelName() );
		}
		if ( scores.o.empty() )
			m_Client.ScoresJson( Json::object() );	// not in a match: clear them
		else
			m_Client.ScoresJson( scores );

		// Menus: the player whose controller drove them last (player 1 by default)
		int menuPlayer = 1;
		const int navPad = ss->GetMenuNavPad();
		if ( navPad >= 0 && ss->GetPadSlot( navPad ) >= 0 )
			menuPlayer = ss->GetPadSlot( navPad ) + 1;
		m_Client.Menu( menuPlayer );
	}

	// Another game's lobby (running, or the last one kept by the hub after it closed)
	// entry for this controller: the newest running game's first, then a kept one
	const Json *OtherLobbyEntry( const char *path ) const
	{
		const Json *lobby = m_Client.State().get( "lobby" );
		if ( !lobby || !path || !path[0] )
			return NULL;
		std::string padId;
		if ( const Json *hubPads = m_Client.State().get( "pads" ) )
			for ( size_t i = 0; i < hubPads->a.size(); i++ )
				if ( hubPads->a[i].str( "path" ) == path )
					padId = hubPads->a[i].str( "pad" );
		for ( int pass = 0; pass < 2; pass++ )
		{
			for ( size_t i = 0; i < lobby->a.size(); i++ )
			{
				const Json &e = lobby->a[i];
				const Json *k = e.get( "kept" );
				const bool bKept = k && k->t == Json::Bool && k->b;
				if ( bKept != ( pass == 1 ) )
					continue;
				if ( !bKept && e.str( "app" ) == s_pszApp )
					continue;	// our own lobby
				if ( e.str( "path" ) == path || ( !padId.empty() && e.str( "pad" ) == padId ) )
					return &e;
			}
		}
		return NULL;
	}

	// Our profile for the person another game had on this controller: the one linked
	// on the hub's People page, else a profile with the same name
	int ProfileForEntry( const Json &e ) const
	{
		std::string name;
		const std::string person = e.str( "person" );
		if ( !person.empty() )
			if ( const Json *people = m_Client.State().get( "people" ) )
				for ( size_t i = 0; i < people->a.size(); i++ )
					if ( people->a[i].str( "name" ) == person )
						if ( const Json *pr = people->a[i].get( "profiles" ) )
							if ( pr->has( s_pszApp ) )
								name = pr->str( s_pszApp );
		if ( name.empty() )
			name = e.str( "profile" );
		if ( name.empty() )
			return -1;
		for ( int i = 0; i < GESSProfiles()->Count(); i++ )
			if ( const GESSProfile_t *p = GESSProfiles()->Get( i ) )
				if ( !Q_stricmp( p->name, name.c_str() ) )
					return i;
		return -1;
	}

	// In the menus, controllers another game had in its lobby join here as the same
	// player number with the same person's profile, once each (leaving isn't undone)
	void PickUpLobby()
	{
		if ( !m_Client.Connected() )
		{
			m_flConnectedAt = 0;
			return;
		}
		if ( !m_flConnectedAt )
			m_flConnectedAt = Plat_FloatTime();
		if ( m_Client.State().get( "lobby" ) || Plat_FloatTime() - m_flConnectedAt > 3.0 )
			m_bLobbyRead = true;
		if ( !ges_ss_padhub_pickup.GetBool() || engine->IsInGame() )
			return;
		CGESplitScreenClient *ss = GESplitScreenClient();
		CGESSGamepads *pads = GESSGamepads();

		// Who Pad Hub says is playing, in player order: the players who joined in Pad Hub
		// itself (the one in charge of its menus is player 1, the rest in the order they
		// joined), else the players another game (or the last one, kept) had in its lobby
		struct Pick_t { int pad; int slot; int profile; char key[256]; };
		CUtlVector<Pick_t> picks;
		struct HubJoin_t { int pad; bool inCharge; int order; std::string person; };
		CUtlVector<HubJoin_t> joins;
		for ( int pad = 0; pad < GES_SS_MAX_PADS; pad++ )
		{
			if ( !pads->GetPad( pad ).connected )
			{
				m_szPickedUp[pad][0] = 0;
				continue;
			}
			const Json *j = HubPadJoined( pads->GetPadPath( pad ) );
			if ( !j )
				continue;
			HubJoin_t h;
			h.pad = pad;
			const Json *ic = j->get( "in_charge" );
			h.inCharge = ic && ic->t == Json::Bool && ic->b;
			h.order = (int) j->num( "order", 1000 );
			h.person = j->str( "person" );
			joins.AddToTail( h );
		}
		if ( joins.Count() > 0 )
		{
			// In charge first, then by join order
			for ( int i = 0; i < joins.Count(); i++ )
				for ( int k = i + 1; k < joins.Count(); k++ )
					if ( ( joins[k].inCharge && !joins[i].inCharge ) || ( joins[k].inCharge == joins[i].inCharge && joins[k].order < joins[i].order ) )
					{
						HubJoin_t t = joins[i]; joins[i] = joins[k]; joins[k] = t;
					}
			for ( int i = 0; i < joins.Count() && i < GES_SS_MAX_PLAYERS; i++ )
			{
				Pick_t p;
				p.pad = joins[i].pad;
				p.slot = i;
				p.profile = ProfileForPerson( joins[i].person );
				Q_snprintf( p.key, sizeof( p.key ), "hub|%s|%d|%s", pads->GetPadId( p.pad ), i + 1, joins[i].person.c_str() );
				picks.AddToTail( p );
			}
		}
		else
		{
			for ( int want = 1; want <= GES_SS_MAX_PLAYERS; want++ )
			{
				for ( int pad = 0; pad < GES_SS_MAX_PADS; pad++ )
				{
					if ( !pads->GetPad( pad ).connected )
						continue;
					const Json *e = OtherLobbyEntry( pads->GetPadPath( pad ) );
					if ( !e || (int)e->num( "player", -1 ) != want )
						continue;
					Pick_t p;
					p.pad = pad;
					p.slot = want - 1;
					p.profile = ProfileForEntry( *e );
					Q_snprintf( p.key, sizeof( p.key ), "%s|%s|%d|%s", pads->GetPadId( pad ), e->str( "app" ).c_str(), want, e->str( "profile" ).c_str() );
					picks.AddToTail( p );
				}
			}
		}

		// Pad Hub knows who's in charge of the menus: they're player 1 straight away, with
		// no Press START and nothing to accept (nor is anyone else's profile). Without a
		// player 1 from the hub, the Press START screen stays until someone presses START,
		// and nobody is picked up before then.
		// (Pad Hub's players, if any, are taken below: the Press START prompt can show now)
		if ( m_Client.State().get( "pads" ) )
			m_bDecided = true;

		bool bHubHost = false;
		for ( int i = 0; i < picks.Count(); i++ )
			bHubHost |= picks[i].slot == 0 && Q_strcmp( picks[i].key, m_szPickedUp[picks[i].pad] );
		if ( ss->IsMenuInputLocked() && !( bHubHost && ss->GetSlotPad( 0 ) < 0 ) && !ss->IsHostFromPadHub() )
			return;

		for ( int i = 0; i < picks.Count(); i++ )
		{
			const Pick_t &p = picks[i];
			if ( !Q_strcmp( p.key, m_szPickedUp[p.pad] ) )
				continue;
			Q_strncpy( m_szPickedUp[p.pad], p.key, sizeof( m_szPickedUp[p.pad] ) );
			ss->JoinPadFromHub( p.pad, p.slot, p.profile, true );
		}
	}

	// Who joined on this controller in Pad Hub itself (its "joined": person, order,
	// in_charge), or NULL. Older hubs don't say.
	const Json *HubPadJoined( const char *path ) const
	{
		const Json *hubPads = m_Client.State().get( "pads" );
		if ( !hubPads || !path || !path[0] )
			return NULL;
		for ( size_t i = 0; i < hubPads->a.size(); i++ )
		{
			if ( hubPads->a[i].str( "path" ) != path )
				continue;
			const Json *j = hubPads->a[i].get( "joined" );
			return j && j->t == Json::Obj ? j : NULL;
		}
		return NULL;
	}

	// Our profile for a person on Pad Hub's Players page: linked to one of ours there, else
	// a profile with their name. -2 for Guest, -1 for nobody we know (the first free one).
	int ProfileForPerson( const std::string &person ) const
	{
		if ( person == "Guest" )
			return -2;
		Json e = Json::object();
		e.set( "person", person );
		e.set( "profile", person );
		return ProfileForEntry( e );
	}

	static const char *s_pszApp;
	PadHubClient m_Client;
	bool m_bDecided = false;
	double m_flStartedAt = 0;
	bool m_bStarted;
	double m_flNextPublish;
	double m_flNextPickUp;
	double m_flConnectedAt;
	bool m_bLobbyRead;
	char m_szPickedUp[GES_SS_MAX_PADS][256];	// What was taken from the hub for each controller
};

const char *CGESSPadHub::s_pszApp = "GoldenEye: Source";
static CGESSPadHub g_GESSPadHub;

bool GESS_PadHubDeciding()
{
	return g_GESSPadHub.Deciding();
}

CON_COMMAND( ges_ss_padhub_status, "Is the game talking to Pad Hub?" )
{
	g_GESSPadHub.PrintStatus();
}
