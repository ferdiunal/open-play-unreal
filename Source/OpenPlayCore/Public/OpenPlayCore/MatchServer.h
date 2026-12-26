#pragma once

#include "OpenPlayCore/Event.h"
#include "OpenPlayCore/MatchTicket.h"
#include "OpenPlayCore/MatchTypes.h"
#include "OpenPlayCore/Plugins.h"
#include "OpenPlayCore/SecretStore.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace OpenPlay
{
	/** The settings of a game server. The key is a secret: a game client never has one. */
	struct OPENPLAYCORE_API MatchServerConfig
	{
		std::string BaseUrl;
		std::string EnvironmentId;
		std::string ServerKey;
		/** UUID of this server; the same one after a restart. */
		std::string ServerId;
		std::string Region;
		/** Version label of the game. */
		std::string Build;
		/** Players the server takes: 1 to 128. */
		int Capacity = 10;
		/** Where players connect to, for example `host:port`. */
		std::string EnetEndpoint;
		/** The same for browsers; may be empty. */
		std::string WssEndpoint;

		/** Reads one variable of the environment; an empty text when it is not set. */
		using EnvironmentReader = std::function<std::string(const char* Name)>;

		/**
		 * Reads the settings from `CRX_API_URL`, `CRX_ENVIRONMENT_ID`, `CRX_SERVER_KEY`, `CRX_REGION`, `CRX_BUILD`,
		 * `CRX_ENDPOINT_ENET`, `CRX_ENDPOINT_WSS`, `CRX_CAPACITY` and `CRX_SERVER_ID`.
		 *
		 * Without `CRX_SERVER_ID` the id is taken from the store, or made and stored there. When something is missing or
		 * wrong the reason of the error names the variables, separated by commas, and never a value.
		 */
		static TResult<MatchServerConfig> FromEnvironment(const EnvironmentReader& Read, ISecretStore& Store, IRandom& Random);
	};

	/** A player of an assigned match. */
	struct AssignedPlayer
	{
		std::string PlayerId;
		int Team = 0;
		int Slot = 0;
	};

	/** A match this server has to run. The id is empty when there is none. */
	struct MatchAssignment
	{
		std::string SessionId;
		std::string Mode;
		std::string Map;
		std::vector<AssignedPlayer> Roster;
		/** Until when `ReportReady` must have been called, as the time of the server. */
		std::int64_t ReadyDeadlineMs = 0;
		std::int64_t ConnectWindowMs = 0;
		std::int64_t MaxDurationMs = 0;

		bool IsSet() const { return !SessionId.empty(); }
	};

	/** A player whose ticket was accepted. */
	struct AdmittedPlayer
	{
		std::string PlayerId;
		std::string DisplayName;
		int Team = 0;
		int Slot = 0;
	};

	/**
	 * The game server side of matches: registering, the heartbeat, tickets, the course of the match and its result.
	 *
	 * After `Register` a heartbeat goes out every five seconds, and its answer brings the next match. The usual order is
	 * `OnAssignmentReceived`, load the map, `ReportReady`, `ConsumeTicket` for each player, `StartMatch`,
	 * `SubmitResults`. Cancelling one of these calls only drops the callback.
	 */
	class OPENPLAYCORE_API MatchServer
	{
	public:
		/** The plugins object must call with the server key and outlive this one. */
		MatchServer(std::shared_ptr<Runtime> InRuntime, Plugins& InPluginCalls, MatchServerConfig InConfig);
		MatchServer(const MatchServer&) = delete;
		MatchServer& operator=(const MatchServer&) = delete;

		/** The server got a match. */
		TEvent<MatchAssignment> OnAssignmentReceived;
		/** The match was taken away again; the value is its id. Send its players away. */
		TEvent<std::string> OnAssignmentRevoked;
		/** These players must leave the match, for example because they were banned. */
		TEvent<std::vector<std::string>> OnPlayersRemoved;
		TEvent<Error> OnHeartbeatFailed;

		Operation Register(VoidCallback Callback);
		Operation Deregister(VoidCallback Callback);
		Operation HeartbeatNow(VoidCallback Callback);

		/** The map is loaded and players can connect. */
		Operation ReportReady(VoidCallback Callback);
		/**
		 * Checks the ticket a player sent and uses it up. A bad ticket is refused here with an error of kind `Ticket`,
		 * whose reason says why; only a good one is shown to Open Play.
		 */
		Operation ConsumeTicket(const std::string& Ticket, TCallback<AdmittedPlayer> Callback);
		Operation StartMatch(VoidCallback Callback);
		/** Gives the match back without a result. */
		Operation CancelMatch(ECancelReason Reason, VoidCallback Callback);
		/** A player will not come back. */
		Operation ReportPlayerLeft(const std::string& PlayerId, ELeaveReason Reason, VoidCallback Callback);
		/** Ends the match with its result. */
		Operation SubmitResults(const MatchResult& Result, VoidCallback Callback);
		/**
		 * Reports something suspicious. The score goes from 0 to 10000. The evidence is a small object of at most 2048
		 * bytes. An empty session id means the current match.
		 */
		Operation ReportSignal(const std::string& PlayerId, ECheatSignal Signal, int ScoreBp, const JsonValue& Evidence, const std::string& SessionId, VoidCallback Callback);

		/** Forgets the match without telling Open Play. */
		void ClearAssignment();
		const MatchAssignment& GetAssignment() const { return Assignment; }
		const MatchServerConfig& GetConfig() const { return Config; }
		bool IsRegistered() const { return bRegistered; }
		EServerState GetServerState() const { return ServerState; }
		/** Takes no new match after this one. */
		void SetDraining() { ServerState = EServerState::Draining; }
		/** How many players are connected; goes out with the heartbeat. */
		void SetPlayerCount(int Count) { PlayerCount = Count < 0 ? 0 : Count; }
		/** Counts simulation steps that took too long; goes out with the heartbeat. */
		void NoteTickOverrun(int Count = 1) { TickOverruns += Count < 0 ? 0 : Count; }

		/** For the SDK. */
		void Tick(std::int64_t NowMs);

	private:
		void SendHeartbeat(std::function<void(const VoidResult&)> Done);
		VoidResult ReadHeartbeat(const JsonValue& Answer, std::uint64_t EndCountBefore);
		void BeginAssignment(MatchAssignment Next, std::vector<std::uint8_t> Secret);
		JsonValue MakePayload(bool bWithSession) const;
		/** Ends an operation and, when it worked, the match it was about. */
		Plugins::Continuation EndWith(const TPending<Nothing>& Pending);
		/** Refuses a call that needs a match while there is none. */
		template <typename ValueType>
		bool RefuseWithoutMatch(const TPending<ValueType>& Pending, const char* OperationName) const;

		std::shared_ptr<Runtime> Context;
		Plugins& PluginCalls;
		MatchServerConfig Config;
		TicketVerifier Verifier;
		MatchAssignment Assignment;
		/** The matches that ended while a heartbeat was on its way: its answer may still name them. */
		std::vector<std::string> EndedMeanwhile;
		std::uint64_t EndCount = 0;
		int BeatsOut = 0;
		EServerState ServerState = EServerState::Idle;
		int PlayerCount = 0;
		std::int64_t TickOverruns = 0;
		bool bRegistered = false;
		bool bInFlight = false;
		std::int64_t NextHeartbeatMs = 0;
		LifeToken Life;
	};
}
