#pragma once

#include "CoreMinimal.h"

#include "OpenPlayTypes.generated.h"

/** Broad category of a failure. */
UENUM(BlueprintType)
enum class EOpenPlayErrorKind : uint8
{
	/** No failure. */
	None,
	/** Nothing came back from the server. */
	Network,
	/** The answer did not arrive in time. */
	Timeout,
	/** The operation was stopped on this side. */
	Cancelled,
	/** The server answered with an error status. */
	Http,
	/** The player is not signed in, or not any more, or is banned. */
	Auth,
	/** Wrong input from the game, or an answer that does not have the agreed shape. */
	Contract,
	/** A setting is missing or wrong. */
	Configuration,
	/** A command may or may not have been carried out. */
	UnknownOutcome,
	/** A match ticket was refused. */
	Ticket,
	/** The call does not fit the current state. */
	State,
	/** Too much at once; wait for the earlier work. */
	Backpressure,
	/** The realtime connection failed or refused something. */
	Realtime,
};

/** Machine code of a server error. */
UENUM(BlueprintType)
enum class EOpenPlayErrorCode : uint8
{
	None,
	Unauthorized,
	Forbidden,
	ModuleDisabled,
	NotFound,
	InvalidArgument,
	Conflict,
	IdempotencyInFlight,
	IdempotencyMismatch,
	Unprocessable,
	IdempotencyExpired,
	RateLimited,
	TenantUnavailable,
	Internal,
	/** The player account is banned. */
	AccountBanned,
	SceneTargetUnavailable,
	/** The server sent a code this version does not know. */
	Unknown,
};

/** Where the player's sign-in stands. */
UENUM(BlueprintType)
enum class EOpenPlaySessionStatus : uint8
{
	SignedOut,
	/** A sign-in is running. */
	Authenticating,
	Authenticated,
	/** The session could not be continued; the player must sign in again. */
	ReauthRequired,
	Banned,
};

/** State of the realtime connection. */
UENUM(BlueprintType)
enum class EOpenPlayRealtimeState : uint8
{
	/** Never connected, or the first attempt failed. */
	Idle,
	Connecting,
	Ready,
	/** The connection was lost; it is being made again. */
	Reconnecting,
	/** Closed for good. */
	Closed,
};

/** How a line feels in a fast game. */
UENUM(BlueprintType)
enum class EOpenPlayLinkQuality : uint8
{
	/** Too few measurements yet. */
	Estimating,
	Poor,
	Fair,
	Good,
	Excellent,
};

/** Where a room stands. A host reports `Lobby` or `Live`. */
UENUM(BlueprintType)
enum class EOpenPlayRoomPhase : uint8
{
	Unknown,
	Lobby,
	Live,
	Finished,
	Closed,
};

/** How hard the bots of a room play. */
UENUM(BlueprintType)
enum class EOpenPlayBotDifficulty : uint8
{
	Unknown,
	Easy,
	Medium,
	Hard,
};

/** The result of a match of two teams. */
UENUM(BlueprintType)
enum class EOpenPlayMatchOutcome : uint8
{
	Unknown,
	Team0Win,
	Team1Win,
	Draw,
};

/** How a match ended for one player. */
UENUM(BlueprintType)
enum class EOpenPlayPlayerResult : uint8
{
	Unknown,
	Win,
	Loss,
	Draw,
	/** Left for good; counts as a loss. */
	Abandoned,
};

/** Where a player stands. */
UENUM(BlueprintType)
enum class EOpenPlayPlayerState : uint8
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
UENUM(BlueprintType)
enum class EOpenPlayMatchState : uint8
{
	/** Not known, or there is no match. */
	Unknown,
	Accepting,
	Allocating,
	Allocated,
	/** The game server is ready: ask for the pass and connect. */
	Ready,
	Live,
	Finished,
	Cancelled,
};

/** What a player reports another player for. */
UENUM(BlueprintType)
enum class EOpenPlayReportCategory : uint8
{
	Cheating,
	Griefing,
	AbusiveChat,
	Afk,
	Other,
};

/** Why a player left a match for good. */
UENUM(BlueprintType)
enum class EOpenPlayLeaveReason : uint8
{
	Disconnected,
	Quit,
	Kicked,
	Afk,
};

/** Why a game server gives a match back. */
UENUM(BlueprintType)
enum class EOpenPlayServerCancelReason : uint8
{
	/** The server could not get ready in time. */
	ServerNotReady,
	/** Players did not come. */
	NoShow,
	ServerCancelled,
	/** The match ran for too long. */
	MaxDuration,
};

/** Why an operation failed. Holds no token, no password and no player data. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayError
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	EOpenPlayErrorKind Kind = EOpenPlayErrorKind::None;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	EOpenPlayErrorCode Code = EOpenPlayErrorCode::None;

	/** HTTP status, or 0 when no answer arrived. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int32 Status = 0;

	/** Whether trying again later can help. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	bool bRetryable = false;

	/** Short machine text, for example `room_full`; may be empty. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Reason;

	/** Name of the operation that failed. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Operation;

	/** Request id for a support request; may be empty. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString RequestId;

	/** For `UnknownOutcome`: the key to look the command up with, or to send it again with. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString IdempotencyKey;

	/** One line that is safe to log. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Message;
};

/** The signed-in player. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayPlayer
{
	GENERATED_BODY()

	/** Names are not unique; this is. Empty when nobody is signed in. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Id;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	bool bIsGuest = true;

	/** True when this sign-in created the account. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	bool bIsNew = false;

	/** Empty for a guest. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Email;
};

/** How good the line to Open Play is. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayLink
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	EOpenPlayLinkQuality Quality = EOpenPlayLinkQuality::Estimating;

	/** The averaged round trip, 0 before the first one. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	double RoundTripMs = 0.0;

	/** How much the round trip varies. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	double JitterMs = 0.0;

	/** Bytes sent in the last whole second. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 SentBytesPerSecond = 0;

	/** Bytes received in the last whole second. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 ReceivedBytesPerSecond = 0;
};

/** One room in the list. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayRoom
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString RoomId;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Name;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Map;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Mode;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int32 SeatCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int32 Capacity = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int32 Bots = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	EOpenPlayBotDifficulty BotDifficulty = EOpenPlayBotDifficulty::Unknown;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	bool bHasPassword = false;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString HostPlayerId;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString HostDisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	EOpenPlayRoomPhase Phase = EOpenPlayRoomPhase::Unknown;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 CreatedAtMs = 0;
};

/** One page of the room list, newest rooms first. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayRoomPage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	TArray<FOpenPlayRoom> Rooms;

	/** Pass it as `Before` for the next page; 0 on the last one. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 NextBefore = 0;
};

/** A player with a seat in a room. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayRoomSeat
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString PlayerId;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 JoinedAtMs = 0;
};

/** What a player needs to take part in a room. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayRoomAccess
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString RoomId;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString HostSceneId;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString GuestSceneId;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString HostPlayerId;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	TArray<FOpenPlayRoomSeat> Seats;

	/** True when this call created the room: the player is its host. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	bool bCreated = false;
};

/** What to show in the room list. What is left empty does not filter. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayRoomFilter
{
	GENERATED_BODY()

	/** `NextBefore` of the page before; 0 for the first page. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	int64 Before = 0;

	/** Version label of the game: rooms of other versions are left out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	FString Build;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	FString Mode;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	FString Map;

	/** Only rooms with at least this many free seats: 1 to 10, or 0 for all. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	int32 FreeSeats = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	bool bWithoutPassword = false;
};

/** The room to create. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayRoomSettings
{
	GENERATED_BODY()

	/** 1 to 32 characters. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	FString Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	FString Map;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	FString Mode;

	/** 0 to 9. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	int32 Bots = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	EOpenPlayBotDifficulty BotDifficulty = EOpenPlayBotDifficulty::Medium;

	/** 4 to 32 characters; empty for a room without a password. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	FString Password;

	/** Version label of the game: players of another version cannot join. May be empty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	FString Build;

	/** Seat the player's whole party. Only its leader can do that. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	bool bWithParty = false;
};

/** The points of one team. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayTeamScore
{
	GENERATED_BODY()

	/** 0 or 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	int32 Team = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	int32 Score = 0;
};

/** What one player did in a match. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayPlayerReport
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	FString PlayerId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	int32 Team = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	int32 Kills = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	int32 Deaths = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	int32 Assists = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	int32 Score = 0;
};

/** The result of a match, as a host or a game server reports it. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayMatchResult
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	EOpenPlayMatchOutcome Outcome = EOpenPlayMatchOutcome::Unknown;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	int64 DurationMs = 0;

	/** Exactly one entry for each of the two teams. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	TArray<FOpenPlayTeamScore> Teams;

	/** One entry for every player of the match. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Open Play")
	TArray<FOpenPlayPlayerReport> Players;
};

/** The player's party; the id is empty when the player is in none. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayParty
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString PartyId;

	/** What friends type in to join. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Code;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString LeaderId;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Mode;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int32 Capacity = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	TArray<FString> Members;
};

/** Where the player stands. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayMatchSnapshot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	EOpenPlayPlayerState State = EOpenPlayPlayerState::Unknown;

	/** The match, when there is one. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString SessionId;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	EOpenPlayMatchState MatchState = EOpenPlayMatchState::Unknown;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Mode;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Map;

	/** How long the player still has to accept the match, in milliseconds. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 AcceptRemainingMs = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	bool bAccepted = false;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int32 AcceptedCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int32 PlayerCount = 0;

	/** How long the player still cannot queue, in milliseconds; 0 for no penalty. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 PenaltyRemainingMs = 0;

	/** The room, only while the player is in one. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString RoomId;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FOpenPlayParty Party;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 QueueWaitMs = 0;
};

/** The way into a match on a game server. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayMatchPass
{
	GENERATED_BODY()

	/** Send it to the game server first. It works once: never log it or put it in a travel address. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Ticket;

	/** `host:port` of the game server. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Endpoint;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 ExpiresAtMs = 0;
};

/** One finished match. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayHistoryItem
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString SessionId;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Mode;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Map;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 EndedAtMs = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 DurationMs = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int32 Team = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	EOpenPlayPlayerResult Result = EOpenPlayPlayerResult::Unknown;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int32 Kills = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int32 Deaths = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int32 Assists = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int32 Score = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	TArray<FOpenPlayTeamScore> Teams;

	/** True when the match changed the rating. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	bool bRated = false;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 RatingAfter = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 RatingDelta = 0;
};

/** One page of the history, newest first. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayHistoryPage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	TArray<FOpenPlayHistoryItem> Items;

	/** Pass it on for the next page; 0 on the last one. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 NextBefore = 0;
};

/** The player's rating in one mode. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayRating
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Mode;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Season;

	/** False for a mode without a rating. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	bool bRated = false;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 Rating = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 Matches = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 Wins = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 Draws = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 Losses = 0;
};

/** One line of the ladder. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayLadderEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int32 Rank = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString PlayerId;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 Rating = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 Matches = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 Wins = 0;
};

/** The best players of a mode. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayLadder
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Mode;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Season;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	bool bRated = false;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	TArray<FOpenPlayLadderEntry> Entries;
};

/** A player of a match a game server has to run, or one whose ticket was accepted. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayMatchPlayer
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString PlayerId;

	/** Only known once the ticket was accepted. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int32 Team = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int32 Slot = 0;
};

/** A match a game server has to run. */
USTRUCT(BlueprintType)
struct OPENPLAY_API FOpenPlayAssignment
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString SessionId;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Mode;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	FString Map;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	TArray<FOpenPlayMatchPlayer> Players;

	/** How long the players have to connect, in milliseconds. */
	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 ConnectWindowMs = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Open Play")
	int64 MaxDurationMs = 0;
};
