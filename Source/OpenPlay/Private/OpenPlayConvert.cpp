#include "OpenPlayConvert.h"

#include <type_traits>

// The enums of the engine have the values of the core in the same order, so a cast is enough. This is where the
// compiler checks it.
#define OPENPLAY_SAME(EngineEnum, CoreEnum, Name) \
	static_assert(static_cast<int>(EngineEnum::Name) == static_cast<int>(CoreEnum::Name), #EngineEnum "::" #Name " has another value than the core")

OPENPLAY_SAME(EOpenPlayErrorKind, OpenPlay::EErrorKind, None);
OPENPLAY_SAME(EOpenPlayErrorKind, OpenPlay::EErrorKind, Network);
OPENPLAY_SAME(EOpenPlayErrorKind, OpenPlay::EErrorKind, Timeout);
OPENPLAY_SAME(EOpenPlayErrorKind, OpenPlay::EErrorKind, Cancelled);
OPENPLAY_SAME(EOpenPlayErrorKind, OpenPlay::EErrorKind, Http);
OPENPLAY_SAME(EOpenPlayErrorKind, OpenPlay::EErrorKind, Auth);
OPENPLAY_SAME(EOpenPlayErrorKind, OpenPlay::EErrorKind, Contract);
OPENPLAY_SAME(EOpenPlayErrorKind, OpenPlay::EErrorKind, Configuration);
OPENPLAY_SAME(EOpenPlayErrorKind, OpenPlay::EErrorKind, UnknownOutcome);
OPENPLAY_SAME(EOpenPlayErrorKind, OpenPlay::EErrorKind, Ticket);
OPENPLAY_SAME(EOpenPlayErrorKind, OpenPlay::EErrorKind, State);
OPENPLAY_SAME(EOpenPlayErrorKind, OpenPlay::EErrorKind, Backpressure);
OPENPLAY_SAME(EOpenPlayErrorKind, OpenPlay::EErrorKind, Realtime);

OPENPLAY_SAME(EOpenPlayErrorCode, OpenPlay::EErrorCode, None);
OPENPLAY_SAME(EOpenPlayErrorCode, OpenPlay::EErrorCode, Unauthorized);
OPENPLAY_SAME(EOpenPlayErrorCode, OpenPlay::EErrorCode, Forbidden);
OPENPLAY_SAME(EOpenPlayErrorCode, OpenPlay::EErrorCode, ModuleDisabled);
OPENPLAY_SAME(EOpenPlayErrorCode, OpenPlay::EErrorCode, NotFound);
OPENPLAY_SAME(EOpenPlayErrorCode, OpenPlay::EErrorCode, InvalidArgument);
OPENPLAY_SAME(EOpenPlayErrorCode, OpenPlay::EErrorCode, Conflict);
OPENPLAY_SAME(EOpenPlayErrorCode, OpenPlay::EErrorCode, IdempotencyInFlight);
OPENPLAY_SAME(EOpenPlayErrorCode, OpenPlay::EErrorCode, IdempotencyMismatch);
OPENPLAY_SAME(EOpenPlayErrorCode, OpenPlay::EErrorCode, Unprocessable);
OPENPLAY_SAME(EOpenPlayErrorCode, OpenPlay::EErrorCode, IdempotencyExpired);
OPENPLAY_SAME(EOpenPlayErrorCode, OpenPlay::EErrorCode, RateLimited);
OPENPLAY_SAME(EOpenPlayErrorCode, OpenPlay::EErrorCode, TenantUnavailable);
OPENPLAY_SAME(EOpenPlayErrorCode, OpenPlay::EErrorCode, Internal);
OPENPLAY_SAME(EOpenPlayErrorCode, OpenPlay::EErrorCode, AccountBanned);
OPENPLAY_SAME(EOpenPlayErrorCode, OpenPlay::EErrorCode, SceneTargetUnavailable);
OPENPLAY_SAME(EOpenPlayErrorCode, OpenPlay::EErrorCode, Unknown);

OPENPLAY_SAME(EOpenPlaySessionStatus, OpenPlay::ESessionStatus, SignedOut);
OPENPLAY_SAME(EOpenPlaySessionStatus, OpenPlay::ESessionStatus, Authenticating);
OPENPLAY_SAME(EOpenPlaySessionStatus, OpenPlay::ESessionStatus, Authenticated);
OPENPLAY_SAME(EOpenPlaySessionStatus, OpenPlay::ESessionStatus, ReauthRequired);
OPENPLAY_SAME(EOpenPlaySessionStatus, OpenPlay::ESessionStatus, Banned);

OPENPLAY_SAME(EOpenPlayRealtimeState, OpenPlay::ERealtimeState, Idle);
OPENPLAY_SAME(EOpenPlayRealtimeState, OpenPlay::ERealtimeState, Connecting);
OPENPLAY_SAME(EOpenPlayRealtimeState, OpenPlay::ERealtimeState, Ready);
OPENPLAY_SAME(EOpenPlayRealtimeState, OpenPlay::ERealtimeState, Reconnecting);
OPENPLAY_SAME(EOpenPlayRealtimeState, OpenPlay::ERealtimeState, Closed);

OPENPLAY_SAME(EOpenPlayLinkQuality, OpenPlay::ELinkQuality, Estimating);
OPENPLAY_SAME(EOpenPlayLinkQuality, OpenPlay::ELinkQuality, Poor);
OPENPLAY_SAME(EOpenPlayLinkQuality, OpenPlay::ELinkQuality, Fair);
OPENPLAY_SAME(EOpenPlayLinkQuality, OpenPlay::ELinkQuality, Good);
OPENPLAY_SAME(EOpenPlayLinkQuality, OpenPlay::ELinkQuality, Excellent);

OPENPLAY_SAME(EOpenPlayRoomPhase, OpenPlay::ERoomPhase, Unknown);
OPENPLAY_SAME(EOpenPlayRoomPhase, OpenPlay::ERoomPhase, Lobby);
OPENPLAY_SAME(EOpenPlayRoomPhase, OpenPlay::ERoomPhase, Live);
OPENPLAY_SAME(EOpenPlayRoomPhase, OpenPlay::ERoomPhase, Finished);
OPENPLAY_SAME(EOpenPlayRoomPhase, OpenPlay::ERoomPhase, Closed);

OPENPLAY_SAME(EOpenPlayBotDifficulty, OpenPlay::EBotDifficulty, Unknown);
OPENPLAY_SAME(EOpenPlayBotDifficulty, OpenPlay::EBotDifficulty, Easy);
OPENPLAY_SAME(EOpenPlayBotDifficulty, OpenPlay::EBotDifficulty, Medium);
OPENPLAY_SAME(EOpenPlayBotDifficulty, OpenPlay::EBotDifficulty, Hard);

OPENPLAY_SAME(EOpenPlayMatchOutcome, OpenPlay::EMatchOutcome, Unknown);
OPENPLAY_SAME(EOpenPlayMatchOutcome, OpenPlay::EMatchOutcome, Team0Win);
OPENPLAY_SAME(EOpenPlayMatchOutcome, OpenPlay::EMatchOutcome, Team1Win);
OPENPLAY_SAME(EOpenPlayMatchOutcome, OpenPlay::EMatchOutcome, Draw);

OPENPLAY_SAME(EOpenPlayPlayerResult, OpenPlay::EPlayerResult, Unknown);
OPENPLAY_SAME(EOpenPlayPlayerResult, OpenPlay::EPlayerResult, Win);
OPENPLAY_SAME(EOpenPlayPlayerResult, OpenPlay::EPlayerResult, Loss);
OPENPLAY_SAME(EOpenPlayPlayerResult, OpenPlay::EPlayerResult, Draw);
OPENPLAY_SAME(EOpenPlayPlayerResult, OpenPlay::EPlayerResult, Abandoned);

OPENPLAY_SAME(EOpenPlayPlayerState, OpenPlay::EPlayerState, Unknown);
OPENPLAY_SAME(EOpenPlayPlayerState, OpenPlay::EPlayerState, Idle);
OPENPLAY_SAME(EOpenPlayPlayerState, OpenPlay::EPlayerState, InParty);
OPENPLAY_SAME(EOpenPlayPlayerState, OpenPlay::EPlayerState, Queued);
OPENPLAY_SAME(EOpenPlayPlayerState, OpenPlay::EPlayerState, Accepting);
OPENPLAY_SAME(EOpenPlayPlayerState, OpenPlay::EPlayerState, InMatch);
OPENPLAY_SAME(EOpenPlayPlayerState, OpenPlay::EPlayerState, InRoom);

OPENPLAY_SAME(EOpenPlayMatchState, OpenPlay::EMatchState, Unknown);
OPENPLAY_SAME(EOpenPlayMatchState, OpenPlay::EMatchState, Accepting);
OPENPLAY_SAME(EOpenPlayMatchState, OpenPlay::EMatchState, Allocating);
OPENPLAY_SAME(EOpenPlayMatchState, OpenPlay::EMatchState, Allocated);
OPENPLAY_SAME(EOpenPlayMatchState, OpenPlay::EMatchState, Ready);
OPENPLAY_SAME(EOpenPlayMatchState, OpenPlay::EMatchState, Live);
OPENPLAY_SAME(EOpenPlayMatchState, OpenPlay::EMatchState, Finished);
OPENPLAY_SAME(EOpenPlayMatchState, OpenPlay::EMatchState, Cancelled);

OPENPLAY_SAME(EOpenPlayReportCategory, OpenPlay::EReportCategory, Cheating);
OPENPLAY_SAME(EOpenPlayReportCategory, OpenPlay::EReportCategory, Griefing);
OPENPLAY_SAME(EOpenPlayReportCategory, OpenPlay::EReportCategory, AbusiveChat);
OPENPLAY_SAME(EOpenPlayReportCategory, OpenPlay::EReportCategory, Afk);
OPENPLAY_SAME(EOpenPlayReportCategory, OpenPlay::EReportCategory, Other);

OPENPLAY_SAME(EOpenPlayLeaveReason, OpenPlay::ELeaveReason, Disconnected);
OPENPLAY_SAME(EOpenPlayLeaveReason, OpenPlay::ELeaveReason, Quit);
OPENPLAY_SAME(EOpenPlayLeaveReason, OpenPlay::ELeaveReason, Kicked);
OPENPLAY_SAME(EOpenPlayLeaveReason, OpenPlay::ELeaveReason, Afk);

#undef OPENPLAY_SAME

namespace OpenPlay::Engine
{
	namespace ConvertPrivate
	{
		static std::optional<std::string> TextUnlessEmpty(const FString& Value)
		{
			return Value.IsEmpty() ? std::nullopt : std::optional<std::string>(ToText(Value));
		}

		/** How much of a moment is left; both are times of the server. */
		static int64 Remaining(std::int64_t UntilMs, std::int64_t NowMs)
		{
			return UntilMs > NowMs ? static_cast<int64>(UntilMs - NowMs) : 0;
		}

		static TArray<FOpenPlayTeamScore> ToEngine(const std::vector<TeamScore>& Values)
		{
			TArray<FOpenPlayTeamScore> Scores;
			for (const TeamScore& Value : Values)
			{
				FOpenPlayTeamScore Score;
				Score.Team = Value.Team;
				Score.Score = Value.Score;
				Scores.Add(Score);
			}
			return Scores;
		}
	}

	std::string ToText(const FString& Value)
	{
		const FTCHARToUTF8 Utf8(*Value);
		return std::string(reinterpret_cast<const char*>(Utf8.Get()), static_cast<std::size_t>(Utf8.Length()));
	}

	FString ToString(std::string_view Value)
	{
		const FUTF8ToTCHAR Wide(Value.data(), static_cast<int32>(Value.size()));
		return FString::ConstructFromPtrSize(Wide.Get(), Wide.Length());
	}

	FOpenPlayError ToEngine(const Error& Value)
	{
		FOpenPlayError Result;
		Result.Kind = static_cast<EOpenPlayErrorKind>(Value.Kind);
		Result.Code = static_cast<EOpenPlayErrorCode>(Value.Code);
		Result.Status = Value.Status;
		Result.bRetryable = Value.bRetryable;
		Result.Reason = ToString(Value.Reason);
		Result.Operation = ToString(Value.Operation);
		Result.RequestId = ToString(Value.RequestId);
		Result.IdempotencyKey = ToString(Value.IdempotencyKey);
		Result.Message = ToString(Value.Describe());
		return Result;
	}

	FOpenPlayPlayer ToEngine(const Player& Value)
	{
		FOpenPlayPlayer Result;
		Result.Id = ToString(Value.Id);
		Result.DisplayName = ToString(Value.DisplayName);
		Result.bIsGuest = Value.bIsGuest;
		Result.bIsNew = Value.bIsNew;
		Result.Email = ToString(Value.Email);
		return Result;
	}

	FOpenPlayLink ToEngine(const LinkMeter& Value)
	{
		FOpenPlayLink Result;
		Result.Quality = static_cast<EOpenPlayLinkQuality>(Value.GetQuality());
		Result.RoundTripMs = Value.GetRoundTripMs();
		Result.JitterMs = Value.GetJitterMs();
		Result.SentBytesPerSecond = static_cast<int64>(Value.GetPerSecond().SentBytes);
		Result.ReceivedBytesPerSecond = static_cast<int64>(Value.GetPerSecond().ReceivedBytes);
		return Result;
	}

	FOpenPlayRoom ToEngine(const RoomSummary& Value)
	{
		FOpenPlayRoom Result;
		Result.RoomId = ToString(Value.RoomId);
		Result.Name = ToString(Value.Name);
		Result.Map = ToString(Value.Map);
		Result.Mode = ToString(Value.Mode);
		Result.SeatCount = Value.SeatCount;
		Result.Capacity = Value.Capacity;
		Result.Bots = Value.Bots;
		Result.BotDifficulty = static_cast<EOpenPlayBotDifficulty>(Value.BotDifficulty);
		Result.bHasPassword = Value.bHasPassword;
		Result.HostPlayerId = ToString(Value.HostPlayerId);
		Result.HostDisplayName = ToString(Value.HostDisplayName);
		Result.Phase = static_cast<EOpenPlayRoomPhase>(Value.Phase);
		Result.CreatedAtMs = static_cast<int64>(Value.CreatedAtMs);
		return Result;
	}

	FOpenPlayRoomPage ToEngine(const RoomPage& Value)
	{
		FOpenPlayRoomPage Result;
		for (const RoomSummary& Room : Value.Rooms)
		{
			Result.Rooms.Add(ToEngine(Room));
		}
		Result.NextBefore = static_cast<int64>(Value.NextBefore.value_or(0));
		return Result;
	}

	FOpenPlayRoomSeat ToEngine(const RoomSeat& Value)
	{
		FOpenPlayRoomSeat Result;
		Result.PlayerId = ToString(Value.PlayerId);
		Result.DisplayName = ToString(Value.DisplayName);
		Result.JoinedAtMs = static_cast<int64>(Value.JoinedAtMs);
		return Result;
	}

	FOpenPlayRoomAccess ToEngine(const RoomAccess& Value)
	{
		FOpenPlayRoomAccess Result;
		Result.RoomId = ToString(Value.RoomId);
		Result.HostSceneId = ToString(Value.HostSceneId);
		Result.GuestSceneId = ToString(Value.GuestSceneId);
		Result.HostPlayerId = ToString(Value.HostPlayerId);
		for (const RoomSeat& Seat : Value.Seats)
		{
			Result.Seats.Add(ToEngine(Seat));
		}
		Result.bCreated = Value.bCreated;
		return Result;
	}

	FOpenPlayParty ToEngine(const PartyInfo& Value)
	{
		FOpenPlayParty Result;
		Result.PartyId = ToString(Value.PartyId);
		Result.Code = ToString(Value.Code);
		Result.LeaderId = ToString(Value.LeaderId);
		Result.Mode = ToString(Value.Mode);
		Result.Capacity = Value.Capacity;
		for (const std::string& Member : Value.Members)
		{
			Result.Members.Add(ToString(Member));
		}
		return Result;
	}

	FOpenPlayMatchSnapshot ToEngine(const MatchSnapshot& Value)
	{
		FOpenPlayMatchSnapshot Result;
		Result.State = static_cast<EOpenPlayPlayerState>(Value.State);
		Result.SessionId = ToString(Value.SessionId);
		Result.MatchState = static_cast<EOpenPlayMatchState>(Value.SessionState);
		Result.Mode = ToString(Value.Mode);
		Result.Map = ToString(Value.Map);
		Result.AcceptRemainingMs = ConvertPrivate::Remaining(Value.AcceptDeadlineMs, Value.ServerNowMs);
		Result.bAccepted = Value.bAccepted;
		Result.AcceptedCount = Value.AcceptedCount;
		Result.PlayerCount = Value.PlayerCount;
		Result.PenaltyRemainingMs = ConvertPrivate::Remaining(Value.PenaltyUntilMs, Value.ServerNowMs);
		Result.RoomId = ToString(Value.RoomId);
		Result.Party = ToEngine(Value.Party);
		Result.QueueWaitMs = static_cast<int64>(Value.QueueWaitMs);
		return Result;
	}

	FOpenPlayMatchPass ToEngine(const MatchPass& Value)
	{
		FOpenPlayMatchPass Result;
		Result.Ticket = ToString(Value.Ticket);
		Result.Endpoint = ToString(Value.EnetEndpoint);
		Result.ExpiresAtMs = static_cast<int64>(Value.ExpiresAtMs);
		return Result;
	}

	FOpenPlayHistoryPage ToEngine(const HistoryPage& Value)
	{
		FOpenPlayHistoryPage Result;
		for (const HistoryItem& Item : Value.Items)
		{
			FOpenPlayHistoryItem Line;
			Line.SessionId = ToString(Item.SessionId);
			Line.Mode = ToString(Item.Mode);
			Line.Map = ToString(Item.Map);
			Line.EndedAtMs = static_cast<int64>(Item.EndedAtMs);
			Line.DurationMs = static_cast<int64>(Item.DurationMs);
			Line.Team = Item.Team;
			Line.Result = static_cast<EOpenPlayPlayerResult>(Item.Result);
			Line.Kills = Item.Kills;
			Line.Deaths = Item.Deaths;
			Line.Assists = Item.Assists;
			Line.Score = Item.Score;
			Line.Teams = ConvertPrivate::ToEngine(Item.Teams);
			Line.bRated = Item.bRated;
			Line.RatingAfter = static_cast<int64>(Item.RatingAfter);
			Line.RatingDelta = static_cast<int64>(Item.RatingDelta);
			Result.Items.Add(Line);
		}
		Result.NextBefore = static_cast<int64>(Value.NextBefore.value_or(0));
		return Result;
	}

	FOpenPlayRating ToEngine(const PlayerRating& Value)
	{
		FOpenPlayRating Result;
		Result.Mode = ToString(Value.Mode);
		Result.Season = ToString(Value.Season);
		Result.bRated = Value.bRated;
		Result.Rating = static_cast<int64>(Value.Rating);
		Result.Matches = static_cast<int64>(Value.Matches);
		Result.Wins = static_cast<int64>(Value.Wins);
		Result.Draws = static_cast<int64>(Value.Draws);
		Result.Losses = static_cast<int64>(Value.Losses);
		return Result;
	}

	FOpenPlayLadder ToEngine(const Ladder& Value)
	{
		FOpenPlayLadder Result;
		Result.Mode = ToString(Value.Mode);
		Result.Season = ToString(Value.Season);
		Result.bRated = Value.bRated;
		for (const LadderEntry& Entry : Value.Entries)
		{
			FOpenPlayLadderEntry Line;
			Line.Rank = Entry.Rank;
			Line.PlayerId = ToString(Entry.PlayerId);
			Line.DisplayName = ToString(Entry.DisplayName);
			Line.Rating = static_cast<int64>(Entry.Rating);
			Line.Matches = static_cast<int64>(Entry.Matches);
			Line.Wins = static_cast<int64>(Entry.Wins);
			Result.Entries.Add(Line);
		}
		return Result;
	}

	FOpenPlayAssignment ToEngine(const MatchAssignment& Value)
	{
		FOpenPlayAssignment Result;
		Result.SessionId = ToString(Value.SessionId);
		Result.Mode = ToString(Value.Mode);
		Result.Map = ToString(Value.Map);
		for (const AssignedPlayer& Assigned : Value.Roster)
		{
			FOpenPlayMatchPlayer Line;
			Line.PlayerId = ToString(Assigned.PlayerId);
			Line.Team = Assigned.Team;
			Line.Slot = Assigned.Slot;
			Result.Players.Add(Line);
		}
		Result.ConnectWindowMs = static_cast<int64>(Value.ConnectWindowMs);
		Result.MaxDurationMs = static_cast<int64>(Value.MaxDurationMs);
		return Result;
	}

	FOpenPlayMatchPlayer ToEngine(const AdmittedPlayer& Value)
	{
		FOpenPlayMatchPlayer Result;
		Result.PlayerId = ToString(Value.PlayerId);
		Result.DisplayName = ToString(Value.DisplayName);
		Result.Team = Value.Team;
		Result.Slot = Value.Slot;
		return Result;
	}

	RoomListOptions ToCore(const FOpenPlayRoomFilter& Value)
	{
		RoomListOptions Result;
		if (Value.Before != 0)
		{
			Result.Before = static_cast<std::int64_t>(Value.Before);
		}
		Result.Build = ConvertPrivate::TextUnlessEmpty(Value.Build);
		Result.Mode = ConvertPrivate::TextUnlessEmpty(Value.Mode);
		Result.Map = ConvertPrivate::TextUnlessEmpty(Value.Map);
		if (Value.FreeSeats != 0)
		{
			Result.FreeSeats = Value.FreeSeats;
		}
		Result.bWithoutPassword = Value.bWithoutPassword;
		return Result;
	}

	RoomCreateOptions ToCore(const FOpenPlayRoomSettings& Value)
	{
		RoomCreateOptions Result;
		Result.Name = ToText(Value.Name);
		Result.Map = ToText(Value.Map);
		Result.Mode = ToText(Value.Mode);
		Result.Bots = Value.Bots;
		Result.BotDifficulty = static_cast<EBotDifficulty>(Value.BotDifficulty);
		Result.Password = ToText(Value.Password);
		Result.Build = ConvertPrivate::TextUnlessEmpty(Value.Build);
		Result.bWithParty = Value.bWithParty;
		return Result;
	}

	MatchResult ToCore(const FOpenPlayMatchResult& Value)
	{
		MatchResult Result;
		Result.Outcome = static_cast<EMatchOutcome>(Value.Outcome);
		Result.DurationMs = static_cast<std::int64_t>(Value.DurationMs);
		for (const FOpenPlayTeamScore& Score : Value.Teams)
		{
			Result.Teams.push_back({Score.Team, Score.Score});
		}
		for (const FOpenPlayPlayerReport& Report : Value.Players)
		{
			Result.Players.push_back({ToText(Report.PlayerId), Report.Team, Report.Kills, Report.Deaths, Report.Assists, Report.Score});
		}
		return Result;
	}

	RelayRoomInfo ToRelay(const FOpenPlayRoomAccess& Value)
	{
		RelayRoomInfo Result;
		Result.HostSceneId = ToText(Value.HostSceneId);
		Result.GuestSceneId = ToText(Value.GuestSceneId);
		Result.HostPlayerId = ToText(Value.HostPlayerId);
		for (const FOpenPlayRoomSeat& Seat : Value.Seats)
		{
			Result.SeatedPlayerIds.push_back(ToText(Seat.PlayerId));
		}
		return Result;
	}

	ECancelReason ToCore(EOpenPlayServerCancelReason Value)
	{
		switch (Value)
		{
		case EOpenPlayServerCancelReason::ServerNotReady:
			return ECancelReason::ServerNotReady;
		case EOpenPlayServerCancelReason::NoShow:
			return ECancelReason::NoShow;
		case EOpenPlayServerCancelReason::ServerCancelled:
			return ECancelReason::ServerCancelled;
		case EOpenPlayServerCancelReason::MaxDuration:
			return ECancelReason::MaxDuration;
		}
		return ECancelReason::ServerCancelled;
	}
}
