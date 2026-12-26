#pragma once

#include "OpenPlayCore/Export.h"
#include "OpenPlayCore/Json.h"
#include "OpenPlayCore/Relay.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace OpenPlay
{
	/** Where a player stands. `Unknown` stands for a value that this version of the SDK does not know. */
	enum class EPlayerState : std::uint8_t
	{
		Unknown,
		Idle,
		InParty,
		Queued,
		/** A match was found and waits for the player to accept. */
		Accepting,
		InMatch,
		/** The player has a seat in a room. */
		InRoom,
	};

	/** Where a match stands. */
	enum class EMatchState : std::uint8_t
	{
		/** Not known, or there is no match. */
		Unknown,
		Accepting,
		Allocating,
		Allocated,
		/** The game server is ready: ask for a ticket and connect. */
		Ready,
		Live,
		Finished,
		Cancelled,
	};

	/** State of a game server. A server never reports `Reserved` itself. */
	enum class EServerState : std::uint8_t
	{
		Idle,
		Reserved,
		Busy,
		/** Takes no new match. */
		Draining,
	};

	/** Why a match was cancelled. A game server may only give `ServerNotReady`, `NoShow`, `ServerCancelled` and `MaxDuration`. */
	enum class ECancelReason : std::uint8_t
	{
		Declined,
		AcceptTimeout,
		NoServer,
		ServerNotReady,
		NoShow,
		ServerLost,
		Operator,
		ServerCancelled,
		MaxDuration,
		PlayerBanned,
	};

	/** Why a player left a match for good. */
	enum class ELeaveReason : std::uint8_t
	{
		Disconnected,
		Quit,
		Kicked,
		Afk,
	};

	/** The result of a match of two teams. */
	enum class EMatchOutcome : std::uint8_t
	{
		Unknown,
		Team0Win,
		Team1Win,
		Draw,
	};

	/** How a match ended for one player. */
	enum class EPlayerResult : std::uint8_t
	{
		Unknown,
		Win,
		Loss,
		Draw,
		/** Left for good; counts as a loss. */
		Abandoned,
	};

	/** What became of one part of a reward. */
	enum class ERewardStatus : std::uint8_t
	{
		Unknown,
		/** There was nothing to grant. */
		None,
		Granted,
		ModuleDisabled,
		Refused,
		NoCharacter,
	};

	/** What a player reports another player for. */
	enum class EReportCategory : std::uint8_t
	{
		Cheating,
		Griefing,
		AbusiveChat,
		Afk,
		Other,
	};

	/** Where a room stands. A host reports `Lobby` or `Live`. */
	enum class ERoomPhase : std::uint8_t
	{
		Unknown,
		Lobby,
		Live,
		Finished,
		Closed,
	};

	/** How hard the bots of a room play. */
	enum class EBotDifficulty : std::uint8_t
	{
		Unknown,
		Easy,
		Medium,
		Hard,
	};

	/** What a game server noticed about a player. */
	enum class ECheatSignal : std::uint8_t
	{
		Speed,
		Teleport,
		FireRate,
		ImpossibleHit,
		AimSnap,
		InputTamper,
		Other,
	};

	/** The text of a value as the server writes it, for example `in_party`; empty for `Unknown`. */
	OPENPLAYCORE_API const char* ToString(EPlayerState Value);
	OPENPLAYCORE_API const char* ToString(EMatchState Value);
	OPENPLAYCORE_API const char* ToString(EServerState Value);
	OPENPLAYCORE_API const char* ToString(ECancelReason Value);
	OPENPLAYCORE_API const char* ToString(ELeaveReason Value);
	OPENPLAYCORE_API const char* ToString(EMatchOutcome Value);
	OPENPLAYCORE_API const char* ToString(EPlayerResult Value);
	OPENPLAYCORE_API const char* ToString(ERewardStatus Value);
	OPENPLAYCORE_API const char* ToString(EReportCategory Value);
	OPENPLAYCORE_API const char* ToString(ERoomPhase Value);
	OPENPLAYCORE_API const char* ToString(EBotDifficulty Value);
	OPENPLAYCORE_API const char* ToString(ECheatSignal Value);

	/** The points of one team. */
	struct TeamScore
	{
		/** 0 or 1. */
		int Team = 0;
		int Score = 0;
	};

	/** What one player did in a match. */
	struct PlayerReport
	{
		std::string PlayerId;
		int Team = 0;
		int Kills = 0;
		int Deaths = 0;
		int Assists = 0;
		int Score = 0;
	};

	/** The result of a match, as a host or a game server reports it. */
	struct MatchResult
	{
		EMatchOutcome Outcome = EMatchOutcome::Unknown;
		/** 0 to 24 hours. */
		std::int64_t DurationMs = 0;
		/** Exactly one entry for each of the two teams. */
		std::vector<TeamScore> Teams;
		/** One entry for every player of the match. */
		std::vector<PlayerReport> Players;
	};

	// Rooms.

	/** One room in the list. */
	struct RoomSummary
	{
		std::string RoomId;
		std::string Name;
		std::string Map;
		std::string Mode;
		int SeatCount = 0;
		int Capacity = 0;
		int Bots = 0;
		EBotDifficulty BotDifficulty = EBotDifficulty::Unknown;
		bool bHasPassword = false;
		std::string HostPlayerId;
		std::string HostDisplayName;
		ERoomPhase Phase = ERoomPhase::Unknown;
		std::int64_t CreatedAtMs = 0;
	};

	/** One page of the room list, newest rooms first. */
	struct RoomPage
	{
		std::vector<RoomSummary> Rooms;
		/** Pass it as `RoomListOptions::Before` for the next page; not set on the last one. */
		std::optional<std::int64_t> NextBefore;
	};

	/** A player with a seat in a room. */
	struct RoomSeat
	{
		std::string PlayerId;
		std::string DisplayName;
		std::int64_t JoinedAtMs = 0;
	};

	/** What a player needs to take part in a room. */
	struct OPENPLAYCORE_API RoomAccess
	{
		std::string RoomId;
		std::string HostSceneId;
		std::string GuestSceneId;
		std::string HostPlayerId;
		std::vector<RoomSeat> Seats;
		/** Number of the seat list; a higher one is newer. */
		std::optional<std::int64_t> SeatRev;
		/** True when this call created the room: the player is its host. */
		bool bCreated = false;

		/** What `RelayRoom::Join` takes. */
		RelayRoomInfo GetRelayInfo() const;
	};

	/** A room and the way into it, for a player with a seat. */
	struct RoomDetails
	{
		RoomSummary Room;
		RoomAccess Access;
	};

	/** What to show in the room list. What is not set does not filter. */
	struct RoomListOptions
	{
		/** `RoomPage::NextBefore` of the page before. */
		std::optional<std::int64_t> Before;
		/** Version label of the game: rooms of other versions are left out. */
		std::optional<std::string> Build;
		std::optional<std::string> Mode;
		std::optional<std::string> Map;
		/** Only rooms with at least this many free seats: 1 to 10. */
		std::optional<int> FreeSeats;
		/** Only rooms without a password. */
		bool bWithoutPassword = false;
	};

	/** The room to create. */
	struct RoomCreateOptions
	{
		/** 1 to 32 characters. */
		std::string Name;
		std::string Map;
		std::string Mode;
		/** 0 to 9. */
		int Bots = 0;
		EBotDifficulty BotDifficulty = EBotDifficulty::Medium;
		/** 4 to 32 characters; empty for a room without a password. */
		std::string Password;
		/** Version label of the game: players of another version cannot join. */
		std::optional<std::string> Build;
		/** Seat the player's whole party. Only its leader can do that. */
		bool bWithParty = false;
	};

	/** How to join a room. */
	struct RoomJoinOptions
	{
		std::string Password;
		std::optional<std::string> Build;
		bool bWithParty = false;
	};

	/** What kind of room a quick join looks for. */
	struct RoomQuickJoinOptions
	{
		std::optional<std::string> Mode;
		std::optional<std::string> Map;
		std::optional<std::string> Build;
		bool bWithParty = false;
	};

	// Matchmaking.

	/** The player's party; the id is empty when the player is in none. */
	struct PartyInfo
	{
		std::string PartyId;
		/** What friends type in to join. */
		std::string Code;
		std::string LeaderId;
		std::string Mode;
		int Capacity = 0;
		std::vector<std::string> Members;

		bool IsInParty() const { return !PartyId.empty(); }
	};

	/** The place in the queue. */
	struct QueueInfo
	{
		std::string Mode;
		std::string Region;
		std::int64_t EnqueuedAtMs = 0;
		int Players = 0;
	};

	/** How far accepting a match has come. */
	struct AcceptInfo
	{
		EMatchState State = EMatchState::Unknown;
		int AcceptedCount = 0;
		int PlayerCount = 0;
	};

	/** Where the player stands, as one poll saw it. */
	struct MatchSnapshot
	{
		EPlayerState State = EPlayerState::Unknown;
		/** The match, when there is one. */
		std::string SessionId;
		EMatchState SessionState = EMatchState::Unknown;
		std::string Mode;
		std::string Map;
		/** Until when the player must accept, as the time of the server. Compare it with `ServerNowMs`. */
		std::int64_t AcceptDeadlineMs = 0;
		bool bAccepted = false;
		int AcceptedCount = 0;
		int PlayerCount = 0;
		/** Until when the player cannot queue; 0 for no penalty. */
		std::int64_t PenaltyUntilMs = 0;
		std::int64_t BanUntilMs = 0;
		std::int64_t ServerNowMs = 0;
		/** The room, only while the player is in one. */
		std::string RoomId;
		PartyInfo Party;
		std::string QueueRegion;
		std::int64_t QueueWaitMs = 0;
	};

	/** A player of a match. */
	struct RosterPlayer
	{
		std::string PlayerId;
		std::string DisplayName;
		int Team = 0;
		int Slot = 0;
		bool bConnected = false;
	};

	/** The player's current match; the id is empty when there is none. */
	struct CurrentMatch
	{
		std::string SessionId;
		EMatchState State = EMatchState::Unknown;
		std::string Mode;
		std::string Map;
		int Team = 0;
		int Slot = 0;
		std::int64_t AcceptDeadlineMs = 0;
		std::int64_t ConnectDeadlineMs = 0;
		std::int64_t StartedAtMs = 0;
		std::vector<RosterPlayer> Roster;
		std::string EnetEndpoint;
		std::string WssEndpoint;
		std::int64_t ServerNowMs = 0;
	};

	/** The way into a match on a game server. */
	struct MatchPass
	{
		/** Send it to the game server first. It works once: never log it. */
		std::string Ticket;
		std::string EnetEndpoint;
		std::string WssEndpoint;
		std::int64_t ExpiresAtMs = 0;
	};

	/** One finished match. */
	struct HistoryItem
	{
		std::string SessionId;
		std::string Mode;
		std::string Map;
		std::string Season;
		std::int64_t EndedAtMs = 0;
		std::int64_t DurationMs = 0;
		int Team = 0;
		EMatchOutcome Outcome = EMatchOutcome::Unknown;
		EPlayerResult Result = EPlayerResult::Unknown;
		int Kills = 0;
		int Deaths = 0;
		int Assists = 0;
		int Score = 0;
		std::vector<TeamScore> Teams;
		bool bRated = false;
		std::int64_t RatingBefore = 0;
		std::int64_t RatingAfter = 0;
		std::int64_t RatingDelta = 0;
		std::string RewardCurrency;
		std::int64_t RewardAmountMinor = 0;
		std::int64_t RewardXp = 0;
		ERewardStatus RewardWallet = ERewardStatus::Unknown;
		ERewardStatus RewardXpStatus = ERewardStatus::Unknown;
	};

	/** One page of the history, newest first. */
	struct HistoryPage
	{
		std::vector<HistoryItem> Items;
		/** Pass it on for the next page; not set on the last one. */
		std::optional<std::int64_t> NextBefore;
		std::int64_t ServerNowMs = 0;
	};

	/** The player's rating in one mode. */
	struct PlayerRating
	{
		std::string Mode;
		std::string Season;
		bool bRated = false;
		std::int64_t Rating = 0;
		std::int64_t Matches = 0;
		std::int64_t Wins = 0;
		std::int64_t Draws = 0;
		std::int64_t Losses = 0;
	};

	/** One line of the ladder. */
	struct LadderEntry
	{
		int Rank = 0;
		std::string PlayerId;
		std::string DisplayName;
		std::int64_t Rating = 0;
		std::int64_t Matches = 0;
		std::int64_t Wins = 0;
	};

	/** The best players of a mode. */
	struct Ladder
	{
		std::string Mode;
		std::string Season;
		bool bRated = false;
		std::vector<LadderEntry> Entries;
		std::int64_t ServerNowMs = 0;
	};
}
