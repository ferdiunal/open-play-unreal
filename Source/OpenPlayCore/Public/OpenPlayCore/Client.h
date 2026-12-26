#pragma once

#include "OpenPlayCore/ApiClient.h"
#include "OpenPlayCore/Config.h"
#include "OpenPlayCore/Diagnostics.h"
#include "OpenPlayCore/HttpTransport.h"
#include "OpenPlayCore/MatchClient.h"
#include "OpenPlayCore/MatchServer.h"
#include "OpenPlayCore/Plugins.h"
#include "OpenPlayCore/Realtime.h"
#include "OpenPlayCore/Relay.h"
#include "OpenPlayCore/Rooms.h"
#include "OpenPlayCore/Runtime.h"
#include "OpenPlayCore/SecretStore.h"
#include "OpenPlayCore/Session.h"
#include "OpenPlayCore/SimulatedSocket.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace OpenPlay
{
	/** What a client is made from. The address, the environment and the transport are needed, the rest has a default. */
	struct ClientOptions
	{
		/** Root of the API, for example `https://studio.example.com/api/studio`. */
		std::string BaseUrl;
		/** Id of the environment of the game, a UUID. */
		std::string EnvironmentId;
		/** Another `Origin` for the realtime connection than the one of `BaseUrl`. */
		std::optional<std::string> Origin;
		RealtimeOptions Realtime;
		/** Keeps players apart that share a device: two copies with two profiles are two players. Empty for the usual one. */
		std::string Profile;
		/** Set by the host of the SDK when this is not a release build. */
		bool bDevelopmentBuild = false;
		/** A bad line for tests; refused in a release build. */
		std::optional<SimulatedLinkOptions> SimulatedLink;

		std::shared_ptr<IHttpTransport> Transport;
		/** Without it the realtime connection cannot be used. */
		SocketFactory MakeSocket;
		/** Without it the player is forgotten when the game ends. */
		std::shared_ptr<ISecretStore> Store;
		/** Without them the ones of the standard library are used. */
		std::shared_ptr<IClock> Clock;
		std::shared_ptr<IRandom> Random;
	};

	/**
	 * The Open Play SDK: make one, call `Tick` once per frame, and use its parts.
	 *
	 * Everything happens on the thread that calls it. Results and events arrive while `Tick` runs, at its very end, never
	 * inside the call that started something. The game may do anything there, also destroy this object: nothing is
	 * called any more after that.
	 */
	class OPENPLAYCORE_API Client
	{
	public:
		/** Makes a client, or says what is wrong with the options. */
		static TResult<std::unique_ptr<Client>> Create(ClientOptions Options);
		/** Leaves the relay rooms, closes the connection and drops every callback. */
		~Client();
		Client(const Client&) = delete;
		Client& operator=(const Client&) = delete;

		/** Moves everything on. `NowMs` must be a reading of the clock in the options. */
		void Tick(std::int64_t NowMs);
		/** The same, and reads the clock itself. */
		void Tick();

		/** The player's sign-in. */
		Session& GetSession() { return *PlayerSession; }
		/** Queries and commands of the plugins. */
		Plugins& GetPlugins() { return *PlayerPlugins; }
		/** Parties, queue and matches. */
		MatchClient& GetMatch() { return *Match; }
		/** The realtime connection. */
		Realtime& GetRealtime() { return *Line; }
		/** Rooms: matches without a game server. */
		Rooms& GetRooms() { return *RoomCalls; }

		/** A new relay room. The client ticks it for as long as the game keeps it. */
		std::shared_ptr<RelayRoom> MakeRelayRoom();

		/**
		 * Also makes this process a game server. The server calls with its own key and does not need a signed-in player.
		 * Calling it again replaces the server.
		 */
		VoidResult ConfigureServer(MatchServerConfig Config);
		/** The game server side, or null before `ConfigureServer`. */
		MatchServer* GetServer() { return Server ? Server->Match.get() : nullptr; }

		/** Sets the one listener for diagnostics; an empty function removes it. */
		void SetDiagnosticListener(DiagnosticListener Listener) { Context->SetDiagnosticListener(std::move(Listener)); }

		/** What the parts share; for hosts that add their own. */
		const std::shared_ptr<Runtime>& GetRuntime() const { return Context; }

	private:
		struct ServerParts
		{
			std::unique_ptr<ApiClient> Api;
			std::unique_ptr<Plugins> Calls;
			std::unique_ptr<MatchServer> Match;
		};

		Client(const ClientOptions& Options, const std::string& BaseUrl, const std::string& Origin);

		// The order matters: what is further down uses what is further up.
		std::shared_ptr<Runtime> Context;
		std::shared_ptr<IHttpTransport> Transport;
		std::unique_ptr<Session> PlayerSession;
		std::unique_ptr<Plugins> PlayerPlugins;
		std::unique_ptr<MatchClient> Match;
		std::unique_ptr<Realtime> Line;
		std::unique_ptr<Rooms> RoomCalls;
		std::unique_ptr<ServerParts> Server;
		std::vector<std::weak_ptr<RelayRoom>> RelayRooms;
		bool bTicking = false;
		LifeToken Life;
	};
}
