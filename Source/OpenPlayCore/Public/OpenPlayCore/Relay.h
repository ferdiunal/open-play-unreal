#pragma once

#include "OpenPlayCore/Event.h"
#include "OpenPlayCore/Realtime.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace OpenPlay
{
	/** What a player needs to talk in a room. The calls that create and join a room answer with it. */
	struct RelayRoomInfo
	{
		/** The scene the host publishes the state of the game into. */
		std::string HostSceneId;
		/** The scene the players publish their inputs into. */
		std::string GuestSceneId;
		std::string HostPlayerId;
		std::vector<std::string> SeatedPlayerIds;
	};

	/** An input of a player in the room. */
	struct RelayInput
	{
		std::string PlayerId;
		std::string Body;
	};

	/**
	 * The two channels of a room: the host publishes state to everybody, everybody publishes inputs to the host.
	 *
	 * The server passes texts on and does not know what they mean. It also does not know who sits in the room: state is
	 * only taken from the host, and inputs only from players with a seat. Texts may be dropped when the line is slow,
	 * so each one should make sense without the one before it.
	 *
	 * Somebody who has not been heard for six seconds is reported once as silent. The host watches the players, a
	 * player watches the host. While the own line is down nobody is reported.
	 */
	class OPENPLAYCORE_API RelayRoom final : private IRealtimeObserver
	{
	public:
		/** Largest text in bytes. */
		static constexpr std::size_t MaxBodyBytes = 3072;
		static constexpr std::int64_t SilenceMs = 6000;

		RelayRoom(std::shared_ptr<Runtime> InRuntime, Realtime& InLine);
		/** Gives the scenes back. */
		~RelayRoom() override;
		RelayRoom(const RelayRoom&) = delete;
		RelayRoom& operator=(const RelayRoom&) = delete;

		/** The host published state. */
		TEvent<std::string> OnHostState;
		/** A player with a seat published an input. */
		TEvent<RelayInput> OnGuestInput;
		/** Somebody has not been heard for six seconds. Reported again only after they were heard. */
		TEvent<std::string> OnPeerSilent;
		/** A player without a seat published an input, which was dropped. Ask for the seats again: they may be new. */
		TEvent<std::string> OnUnseatedInput;
		/** The room could not be kept, with a short reason. This object can join again. */
		TEvent<std::string> OnRoomLost;

		/** Joins both channels, and connects first when there is no connection. Cancelling leaves the room. */
		Operation Join(const RelayRoomInfo& Info, VoidCallback Callback);
		/** Leaves the room; a join that is under way ends with `Cancelled`. */
		void Leave();

		/** True while both channels can be used right now. */
		bool IsJoined() const;
		/** True from a join until the room is left or lost, also while the line is made again. */
		bool HasRoom() const { return !HostHandle.empty() && !GuestHandle.empty(); }
		/** True when this player is the host. */
		bool IsHost() const;
		const std::string& GetHostPlayerId() const { return HostPlayerId; }

		/** Sets who has a seat. The host always has one. A player who is new gets six seconds to be heard. */
		void SetSeats(const std::vector<std::string>& PlayerIds);
		const std::vector<std::string>& GetSeats() const { return Seats; }
		/** The seats without the silent players: what the host reports with its heartbeat. */
		std::vector<std::string> GetActiveSeats() const;
		std::vector<std::string> GetSilentPeers() const;

		/** Publishes the state of the game, as the host. Returns false when the text was dropped; see `GetLastError`. */
		bool PublishState(std::string_view Body);
		/** Publishes an input. */
		bool PublishInput(std::string_view Body);
		/** How many texts of this player were dropped before they were sent. */
		std::int64_t GetDroppedBodyCount() const { return DroppedBodies; }
		/** Why the latest text was dropped. */
		const Error& GetLastError() const { return LastError; }

		/** For the SDK. */
		void Tick(std::int64_t NowMs);

	private:
		struct JoinState
		{
			explicit JoinState(TPending<Nothing> InPending)
				: Pending(std::move(InPending))
			{
			}
			TPending<Nothing> Pending;
			std::string HostScene;
			std::string GuestScene;
			std::string HostPlayer;
			std::vector<std::string> Seats;
			int Waiting = 0;
			Error Problem;
		};

		void HandleSnapshot(const RealtimeSnapshot& Snapshot) override;
		void HandleSceneLost(const SceneLoss& Loss) override;
		void JoinScenes();
		void FinishOne(std::uint64_t InEpoch, bool bHostScene, const TResult<std::string>& Result);
		void ReleaseHandles();
		void Reset();
		void Hear(const std::string& PlayerId);
		void ReportUnseated(const std::string& PlayerId);
		std::vector<std::string> GetWatchedPeers() const;
		bool Publish(const std::string& Handle, std::string_view Body);
		bool Drop(Error Problem);
		std::string GetSelfId() const;
		std::int64_t Now() const { return Context->GetClock().MonotonicMs(); }

		std::shared_ptr<Runtime> Context;
		TWeakObject<Realtime> Line;
		std::string HostHandle;
		std::string GuestHandle;
		std::string HostPlayerId;
		std::unique_ptr<JoinState> Joining;
		/** Grows whenever a join or a room ends; answers to an older one are given back. */
		std::uint64_t Epoch = 0;
		std::vector<std::string> Seats;
		std::map<std::string, std::int64_t> HeardAtMs;
		std::set<std::string> Silent;
		std::map<std::string, std::int64_t> UnseatedAtMs;
		std::int64_t DroppedBodies = 0;
		Error LastError;
		LifeToken Life;
	};
}
