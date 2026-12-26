#pragma once

#include "OpenPlayCore/Event.h"
#include "OpenPlayCore/MatchTypes.h"
#include "OpenPlayCore/Plugins.h"
#include "OpenPlayCore/Relay.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace OpenPlay
{
	/** What the host's heartbeat tells the server. */
	struct RoomHeartbeat
	{
		/** Where the room stands: `Lobby` or `Live`. */
		std::function<ERoomPhase()> Phase;
		/** The players the host still sees. Not needed with a relay room, which knows them. */
		std::function<std::vector<std::string>()> Seats;
		/** Gets every new seat list, and says who is still heard. */
		std::shared_ptr<RelayRoom> Relay;
	};

	/** A room that is gone. */
	struct RoomLoss
	{
		std::string RoomId;
		/** `room_closed` or `room_not_found`. */
		std::string Reason;
	};

	/**
	 * Rooms: matches without a game server. One player creates a room and hosts the match, the others join it; the
	 * match itself is played over a `RelayRoom`.
	 *
	 * The host must report every five seconds that the room is alive: `StartHeartbeat` does it. A guest is not told
	 * when the host drops them: `StartSeatWatch` looks every ten seconds.
	 *
	 * Arguments that can never be right are refused before anything is sent, with an error of kind `Contract`. What the
	 * server refuses has a reason such as `room_not_found`, `room_full`, `room_closed`, `wrong_password`, `in_room`,
	 * `in_party`, `in_queue`, `not_host`, `room_build_mismatch`, `no_open_room` or `not_party_leader`; test it with
	 * `Error::IsRejection`. Cancelling one of these calls only drops the callback.
	 */
	class OPENPLAYCORE_API Rooms
	{
	public:
		/** The plugins object must outlive this one. */
		Rooms(std::shared_ptr<Runtime> InRuntime, Plugins& InPluginCalls, std::function<std::string()> InPlayerIdSource);
		Rooms(const Rooms&) = delete;
		Rooms& operator=(const Rooms&) = delete;

		/** The seats of the room the heartbeat runs for have changed; also called for the first list. */
		TEvent<std::vector<RoomSeat>> OnSeatsChanged;
		/** A heartbeat was not sent or was refused. When the room is gone the heartbeat stops as well. */
		TEvent<Error> OnHeartbeatFailed;
		/** The seat watch found that the player has no seat any more, and stopped. The value is the room id. */
		TEvent<std::string> OnSeatLost;
		/** The seat watch found that the room is gone, and stopped. */
		TEvent<RoomLoss> OnRoomLost;

		Operation List(const RoomListOptions& Options, TCallback<RoomPage> Callback);
		/** Creates a room; the player is its host. */
		Operation Create(const RoomCreateOptions& Options, TCallback<RoomAccess> Callback);
		/** Joins a room. Joining a room the player already has a seat in is safe. */
		Operation Join(const std::string& RoomId, const RoomJoinOptions& Options, TCallback<RoomAccess> Callback);
		/** Joins the best open room, or fails with the reason `no_open_room`. */
		Operation QuickJoin(const RoomQuickJoinOptions& Options, TCallback<RoomAccess> Callback);
		/** Joins an open room of the same mode, map and version, or creates one when there is none. */
		Operation QuickJoinOrCreate(const RoomCreateOptions& Options, TCallback<RoomAccess> Callback);
		/** Gives the seat back. When the host leaves, the room is closed. */
		Operation Leave(const std::string& RoomId, VoidCallback Callback);
		/** Reads a room the player has a seat in. */
		Operation Get(const std::string& RoomId, TCallback<RoomDetails> Callback);
		/** Takes a player's seat away, as the host. */
		Operation Kick(const std::string& RoomId, const std::string& PlayerId, VoidCallback Callback);
		/** Ends the match with a result, as the host. The value is the id of the match in the history. */
		Operation Finish(const std::string& RoomId, const MatchResult& Result, TCallback<std::string> Callback);
		/** Closes the room without a result, as the host. */
		Operation Close(const std::string& RoomId, VoidCallback Callback);

		/**
		 * Starts the host's heartbeat, with the first beat in the next tick. It ends with `StopHeartbeat`, when the room
		 * is gone, and when the host finishes, closes or leaves the room. The functions are called while the SDK ticks:
		 * they must only look things up.
		 */
		VoidResult StartHeartbeat(const std::string& RoomId, RoomHeartbeat Heartbeat);
		void StopHeartbeat();
		/**
		 * Sends one more beat now, for example after somebody was silent. Refused with a `State` error when that is not
		 * possible: at most one in three seconds, none while a beat is under way or the server asked to slow down.
		 */
		Operation HeartbeatNow(VoidCallback Callback);
		bool IsHeartbeating() const { return Beat != nullptr; }
		/** The room of the heartbeat, or empty. */
		std::string GetHeartbeatRoomId() const { return Beat ? Beat->RoomId : std::string(); }
		/** The latest seat list of that room. */
		const std::vector<RoomSeat>& GetSeats() const { return Seats; }
		/** The number of the latest seat list of that room. */
		std::optional<std::int64_t> GetSeatRev() const { return FindSeatRev(GetHeartbeatRoomId()); }

		/** Looks every ten seconds whether the player still has a seat. An empty player id means the signed-in player. */
		VoidResult StartSeatWatch(const std::string& RoomId, const std::string& PlayerId = {});
		void StopSeatWatch();
		bool IsWatchingSeat() const { return Watch != nullptr; }
		/** The room of the seat watch, or empty. */
		std::string GetSeatWatchRoomId() const { return Watch ? Watch->RoomId : std::string(); }

		/** For the SDK. */
		void Tick(std::int64_t NowMs);

	private:
		struct BeatState
		{
			std::uint64_t Serial = 0;
			std::string RoomId;
			std::function<ERoomPhase()> Phase;
			std::function<std::vector<std::string>()> SeatSource;
			std::weak_ptr<RelayRoom> Relay;
			std::int64_t NextMs = 0;
			std::optional<std::int64_t> ExtraAtMs;
			bool bInFlight = false;
			/** The server asked to slow down: no extra beat before the next regular one. */
			bool bSlowDown = false;
			/** Calls under way that will end the room. */
			int Holds = 0;
			/** Sorted ids of the latest seat list. */
			std::optional<std::vector<std::string>> KnownIds;
		};
		struct WatchState
		{
			std::uint64_t Serial = 0;
			std::string RoomId;
			std::string PlayerId;
			std::int64_t NextMs = 0;
			bool bInFlight = false;
		};
		using AccessDone = std::function<void(TResult<RoomAccess>)>;

		void StartCreate(const RoomCreateOptions& Options, AccessDone Done);
		void StartQuickJoin(const RoomQuickJoinOptions& Options, AccessDone Done);
		void SendBeat(std::function<void(const VoidResult&)> Done);
		void FinishBeat(std::uint64_t Serial, const TResult<JsonValue>& Result);
		std::vector<std::string> CollectSeats() const;
		void LookAtSeat();
		void JudgeSeat(const TResult<JsonValue>& Result);
		void NoteAnswer(const RoomAccess& Access);
		bool AcceptSeatRev(const std::string& RoomId, std::optional<std::int64_t> SeatRev);
		std::optional<std::int64_t> FindSeatRev(const std::string& RoomId) const;
		void ApplySeats(std::vector<RoomSeat> Next);
		/** Holds the heartbeat back while a call that ends the room is under way. Returns what to call afterwards. */
		std::function<void(const Error&)> HoldBeat(const std::string& RoomId);
		std::string GetOwnId() const;

		std::shared_ptr<Runtime> Context;
		Plugins& PluginCalls;
		std::function<std::string()> PlayerIdSource;
		std::uint64_t LastSerial = 0;
		std::unique_ptr<BeatState> Beat;
		std::unique_ptr<WatchState> Watch;
		std::vector<RoomSeat> Seats;
		/** The newest seat list number of the latest rooms, oldest first. */
		std::vector<std::pair<std::string, std::int64_t>> SeatRevs;
		LifeToken Life;
	};
}
