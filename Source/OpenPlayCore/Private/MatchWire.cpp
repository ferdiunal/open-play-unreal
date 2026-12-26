#include "MatchWire.h"

#include "OpenPlayCore/Ids.h"

#include <algorithm>
#include <array>
#include <limits>
#include <type_traits>
#include <utility>

namespace OpenPlay
{
	namespace MatchWire
	{
		static constexpr const char* PluginName = "match";

		struct MessageInfo
		{
			const char* Id;
			/** A query only reads; everything else is a command with an idempotency key. */
			bool bQuery;
		};

		static MessageInfo Describe(EMessage Message)
		{
			switch (Message)
			{
			case EMessage::PlayerStateGet:
				return {"match.player.state.get", true};
			case EMessage::PartyCreate:
				return {"match.party.create", false};
			case EMessage::PartyJoin:
				return {"match.party.join", false};
			case EMessage::PartyLeave:
				return {"match.party.leave", false};
			case EMessage::PartyKick:
				return {"match.party.kick", false};
			case EMessage::QueueJoin:
				return {"match.queue.join", false};
			case EMessage::QueueLeave:
				return {"match.queue.leave", false};
			case EMessage::SessionAccept:
				return {"match.session.accept", false};
			case EMessage::SessionDecline:
				return {"match.session.decline", false};
			case EMessage::SessionCurrentGet:
				return {"match.session.current.get", true};
			case EMessage::SessionTicketGet:
				return {"match.session.ticket.get", true};
			case EMessage::HistoryList:
				return {"match.history.list", true};
			case EMessage::RatingGet:
				return {"match.rating.get", true};
			case EMessage::LadderList:
				return {"match.ladder.list", true};
			case EMessage::ReportCreate:
				return {"match.report.create", false};
			case EMessage::RoomList:
				return {"match.room.list", true};
			case EMessage::RoomCreate:
				return {"match.room.create", false};
			case EMessage::RoomJoin:
				return {"match.room.join", false};
			case EMessage::RoomQuickJoin:
				return {"match.room.quick_join", false};
			case EMessage::RoomLeave:
				return {"match.room.leave", false};
			case EMessage::RoomGet:
				return {"match.room.get", true};
			case EMessage::RoomHeartbeat:
				return {"match.room.heartbeat", false};
			case EMessage::RoomKick:
				return {"match.room.kick", false};
			case EMessage::RoomFinish:
				return {"match.room.finish", false};
			case EMessage::RoomClose:
				return {"match.room.close", false};
			case EMessage::ServerRegister:
				return {"match.server.register", false};
			case EMessage::ServerDeregister:
				return {"match.server.deregister", false};
			case EMessage::ServerHeartbeat:
				return {"match.server.heartbeat", false};
			case EMessage::ServerReady:
				return {"match.server.ready", false};
			case EMessage::SessionConsume:
				return {"match.session.consume", false};
			case EMessage::SessionStart:
				return {"match.session.start", false};
			case EMessage::SessionCancel:
				return {"match.session.cancel", false};
			case EMessage::SessionPlayerLeft:
				return {"match.session.player_left", false};
			case EMessage::ResultsSubmit:
				return {"match.results.submit", false};
			case EMessage::ReportSignal:
				return {"match.report.signal", false};
			}
			return {"", true};
		}

		/** The fields of answers that carry a 64-bit number as text. */
		static std::vector<std::string> MakeInt64Members()
		{
			return {"expiresAtMs", "acceptDeadlineMs", "connectDeadlineMs", "readyDeadlineMs", "connectWindowMs", "maxDurationMs", "deadlineMs",
				"penaltyUntilMs", "banUntilMs", "waitMs", "enqueuedAtMs", "startedAtMs", "finishedAtMs", "endedAtMs", "durationMs", "lastHeartbeatMs",
				"serverNowMs", "receivedAtMs", "rating", "ratingBefore", "ratingAfter", "ratingDelta", "matches", "wins", "draws", "losses", "version",
				"amountMinor", "xp", "nextBefore", "createdAtMs", "joinedAtMs", "seatRev"};
		}

		/** Finds the value with this text. The texts themselves are only written down in the `ToString` functions. */
		template <typename EnumType>
		static EnumType ReadEnum(const JsonValue& Value, EnumType Last, EnumType Fallback)
		{
			using NumberType = std::underlying_type_t<EnumType>;
			const std::string& Text = Value.AsString();
			if (!Text.empty())
			{
				for (NumberType Number = 0; Number <= static_cast<NumberType>(Last); ++Number)
				{
					if (Text == ToString(static_cast<EnumType>(Number)))
					{
						return static_cast<EnumType>(Number);
					}
				}
			}
			return Fallback;
		}

		static std::vector<TeamScore> ReadTeams(const JsonValue& Value)
		{
			std::vector<TeamScore> Teams;
			for (const JsonValue& Each : Value.Items())
			{
				Teams.push_back(TeamScore{ReadInt(Each.At("team")), ReadInt(Each.At("score"))});
			}
			return Teams;
		}

		static std::optional<std::int64_t> ReadOptional(const JsonValue& Value)
		{
			return Value.IsInt() ? std::optional<std::int64_t>(Value.AsInt()) : std::nullopt;
		}
	}

	const char* ToString(EPlayerState Value)
	{
		switch (Value)
		{
		case EPlayerState::Unknown:
			return "";
		case EPlayerState::Idle:
			return "idle";
		case EPlayerState::InParty:
			return "in_party";
		case EPlayerState::Queued:
			return "queued";
		case EPlayerState::Accepting:
			return "accepting";
		case EPlayerState::InMatch:
			return "in_match";
		case EPlayerState::InRoom:
			return "in_room";
		}
		return "";
	}

	const char* ToString(EMatchState Value)
	{
		switch (Value)
		{
		case EMatchState::Unknown:
			return "";
		case EMatchState::Accepting:
			return "accepting";
		case EMatchState::Allocating:
			return "allocating";
		case EMatchState::Allocated:
			return "allocated";
		case EMatchState::Ready:
			return "ready";
		case EMatchState::Live:
			return "live";
		case EMatchState::Finished:
			return "finished";
		case EMatchState::Cancelled:
			return "cancelled";
		}
		return "";
	}

	const char* ToString(EServerState Value)
	{
		switch (Value)
		{
		case EServerState::Idle:
			return "idle";
		case EServerState::Reserved:
			return "reserved";
		case EServerState::Busy:
			return "busy";
		case EServerState::Draining:
			return "draining";
		}
		return "";
	}

	const char* ToString(ECancelReason Value)
	{
		switch (Value)
		{
		case ECancelReason::Declined:
			return "declined";
		case ECancelReason::AcceptTimeout:
			return "accept_timeout";
		case ECancelReason::NoServer:
			return "no_server";
		case ECancelReason::ServerNotReady:
			return "server_not_ready";
		case ECancelReason::NoShow:
			return "no_show";
		case ECancelReason::ServerLost:
			return "server_lost";
		case ECancelReason::Operator:
			return "operator";
		case ECancelReason::ServerCancelled:
			return "server_cancelled";
		case ECancelReason::MaxDuration:
			return "max_duration";
		case ECancelReason::PlayerBanned:
			return "player_banned";
		}
		return "";
	}

	const char* ToString(ELeaveReason Value)
	{
		switch (Value)
		{
		case ELeaveReason::Disconnected:
			return "disconnected";
		case ELeaveReason::Quit:
			return "quit";
		case ELeaveReason::Kicked:
			return "kicked";
		case ELeaveReason::Afk:
			return "afk";
		}
		return "";
	}

	const char* ToString(EMatchOutcome Value)
	{
		switch (Value)
		{
		case EMatchOutcome::Unknown:
			return "";
		case EMatchOutcome::Team0Win:
			return "team0_win";
		case EMatchOutcome::Team1Win:
			return "team1_win";
		case EMatchOutcome::Draw:
			return "draw";
		}
		return "";
	}

	const char* ToString(EPlayerResult Value)
	{
		switch (Value)
		{
		case EPlayerResult::Unknown:
			return "";
		case EPlayerResult::Win:
			return "win";
		case EPlayerResult::Loss:
			return "loss";
		case EPlayerResult::Draw:
			return "draw";
		case EPlayerResult::Abandoned:
			return "abandoned";
		}
		return "";
	}

	const char* ToString(ERewardStatus Value)
	{
		switch (Value)
		{
		case ERewardStatus::Unknown:
			return "";
		case ERewardStatus::None:
			return "none";
		case ERewardStatus::Granted:
			return "granted";
		case ERewardStatus::ModuleDisabled:
			return "module_disabled";
		case ERewardStatus::Refused:
			return "refused";
		case ERewardStatus::NoCharacter:
			return "no_character";
		}
		return "";
	}

	const char* ToString(EReportCategory Value)
	{
		switch (Value)
		{
		case EReportCategory::Cheating:
			return "cheating";
		case EReportCategory::Griefing:
			return "griefing";
		case EReportCategory::AbusiveChat:
			return "abusive_chat";
		case EReportCategory::Afk:
			return "afk";
		case EReportCategory::Other:
			return "other";
		}
		return "";
	}

	const char* ToString(ERoomPhase Value)
	{
		switch (Value)
		{
		case ERoomPhase::Unknown:
			return "";
		case ERoomPhase::Lobby:
			return "lobby";
		case ERoomPhase::Live:
			return "live";
		case ERoomPhase::Finished:
			return "finished";
		case ERoomPhase::Closed:
			return "closed";
		}
		return "";
	}

	const char* ToString(EBotDifficulty Value)
	{
		switch (Value)
		{
		case EBotDifficulty::Unknown:
			return "";
		case EBotDifficulty::Easy:
			return "easy";
		case EBotDifficulty::Medium:
			return "medium";
		case EBotDifficulty::Hard:
			return "hard";
		}
		return "";
	}

	const char* ToString(ECheatSignal Value)
	{
		switch (Value)
		{
		case ECheatSignal::Speed:
			return "speed";
		case ECheatSignal::Teleport:
			return "teleport";
		case ECheatSignal::FireRate:
			return "fire_rate";
		case ECheatSignal::ImpossibleHit:
			return "impossible_hit";
		case ECheatSignal::AimSnap:
			return "aim_snap";
		case ECheatSignal::InputTamper:
			return "input_tamper";
		case ECheatSignal::Other:
			return "other";
		}
		return "";
	}

	RelayRoomInfo RoomAccess::GetRelayInfo() const
	{
		RelayRoomInfo Info;
		Info.HostSceneId = HostSceneId;
		Info.GuestSceneId = GuestSceneId;
		Info.HostPlayerId = HostPlayerId;
		for (const RoomSeat& Seat : Seats)
		{
			Info.SeatedPlayerIds.push_back(Seat.PlayerId);
		}
		return Info;
	}

	namespace MatchWire
	{
		std::uint64_t Start(Plugins& Target, EMessage Message, JsonValue Payload, Plugins::Continuation Continue, int MaxRetries)
		{
			const MessageInfo Info = Describe(Message);
			PluginOptions Options;
			Options.Int64Members = MakeInt64Members();
			Options.MaxRetries = MaxRetries;
			if (Info.bQuery)
			{
				return Target.StartQuery(PluginName, Info.Id, std::move(Payload), std::move(Options), std::move(Continue));
			}
			return Target.StartCommand(Target.Prepare(PluginName, Info.Id, std::move(Payload), std::move(Options)), std::move(Continue));
		}

		EPlayerState ReadPlayerState(const JsonValue& Value)
		{
			return ReadEnum(Value, EPlayerState::InRoom, EPlayerState::Unknown);
		}

		EMatchState ReadMatchState(const JsonValue& Value)
		{
			return ReadEnum(Value, EMatchState::Cancelled, EMatchState::Unknown);
		}

		ERoomPhase ReadRoomPhase(const JsonValue& Value)
		{
			return ReadEnum(Value, ERoomPhase::Closed, ERoomPhase::Unknown);
		}

		int ReadInt(const JsonValue& Value)
		{
			const std::int64_t Number = Value.AsInt();
			return Number < (std::numeric_limits<int>::min)() || Number > (std::numeric_limits<int>::max)() ? 0 : static_cast<int>(Number);
		}

		std::string ReadUuid(const JsonValue& Value)
		{
			return IsUuid(Value.AsString()) ? LowerAscii(Value.AsString()) : std::string();
		}

		std::vector<std::string> ReadUuids(const JsonValue& Value)
		{
			std::vector<std::string> Ids;
			for (const JsonValue& Each : Value.Items())
			{
				std::string Id = ReadUuid(Each);
				if (!Id.empty() && std::find(Ids.begin(), Ids.end(), Id) == Ids.end())
				{
					Ids.push_back(std::move(Id));
				}
			}
			return Ids;
		}

		std::vector<RoomSeat> ReadSeats(const JsonValue& Value)
		{
			std::vector<RoomSeat> Seats;
			for (const JsonValue& Each : Value.Items())
			{
				RoomSeat Seat;
				Seat.PlayerId = ReadUuid(Each.IsString() ? Each : Each.At("playerId"));
				Seat.DisplayName = Each.At("displayName").AsString();
				Seat.JoinedAtMs = Each.At("joinedAtMs").AsInt();
				if (!Seat.PlayerId.empty())
				{
					Seats.push_back(std::move(Seat));
				}
			}
			return Seats;
		}

		RoomSummary ReadRoomSummary(const JsonValue& Value)
		{
			RoomSummary Room;
			Room.RoomId = ReadUuid(Value.At("roomId"));
			Room.Name = Value.At("name").AsString();
			Room.Map = Value.At("map").AsString();
			Room.Mode = Value.At("mode").AsString();
			Room.SeatCount = ReadInt(Value.At("seatCount"));
			Room.Capacity = ReadInt(Value.At("capacity"));
			Room.Bots = ReadInt(Value.At("bots"));
			Room.BotDifficulty = ReadEnum(Value.At("botDifficulty"), EBotDifficulty::Hard, EBotDifficulty::Unknown);
			Room.bHasPassword = Value.At("hasPassword").AsBool();
			Room.HostPlayerId = ReadUuid(Value.At("hostPlayerId"));
			Room.HostDisplayName = Value.At("hostDisplayName").AsString();
			Room.Phase = ReadRoomPhase(Value.At("phase"));
			Room.CreatedAtMs = Value.At("createdAtMs").AsInt();
			return Room;
		}

		RoomPage ReadRoomPage(const JsonValue& Answer)
		{
			RoomPage Page;
			for (const JsonValue& Each : Answer.At("rooms").Items())
			{
				Page.Rooms.push_back(ReadRoomSummary(Each));
			}
			Page.NextBefore = ReadOptional(Answer.At("nextBefore"));
			return Page;
		}

		std::optional<std::int64_t> ReadSeatRev(const JsonValue& Answer)
		{
			const std::optional<std::int64_t> SeatRev = ReadOptional(Answer.At("seatRev"));
			return SeatRev.has_value() && *SeatRev >= 0 ? SeatRev : std::nullopt;
		}

		RoomAccess ReadRoomAccess(const JsonValue& Answer)
		{
			RoomAccess Access;
			Access.RoomId = ReadUuid(Answer.At("roomId"));
			Access.HostSceneId = ReadUuid(Answer.At("hostSceneId"));
			Access.GuestSceneId = ReadUuid(Answer.At("guestSceneId"));
			Access.HostPlayerId = ReadUuid(Answer.At("hostPlayerId"));
			Access.Seats = ReadSeats(Answer.At("seats"));
			Access.SeatRev = ReadSeatRev(Answer);
			return Access;
		}

		PartyInfo ReadParty(const JsonValue& Value)
		{
			PartyInfo Party;
			Party.PartyId = ReadUuid(Value.At("partyId"));
			Party.Code = Value.At("code").AsString();
			Party.LeaderId = ReadUuid(Value.At("leaderId"));
			Party.Mode = Value.At("mode").AsString();
			Party.Capacity = ReadInt(Value.At("capacity"));
			Party.Members = ReadUuids(Value.At("members"));
			return Party;
		}

		AcceptInfo ReadAccept(const JsonValue& Answer)
		{
			return AcceptInfo{ReadMatchState(Answer.At("state")), ReadInt(Answer.At("acceptedCount")), ReadInt(Answer.At("playerCount"))};
		}

		QueueInfo ReadQueue(const JsonValue& Answer)
		{
			QueueInfo Queue;
			Queue.Mode = Answer.At("mode").AsString();
			Queue.Region = Answer.At("region").AsString();
			Queue.EnqueuedAtMs = Answer.At("enqueuedAtMs").AsInt();
			Queue.Players = ReadInt(Answer.At("players"));
			return Queue;
		}

		MatchSnapshot ReadSnapshot(const JsonValue& Answer)
		{
			MatchSnapshot Snapshot;
			Snapshot.State = ReadPlayerState(Answer.At("state"));
			Snapshot.PenaltyUntilMs = Answer.At("penaltyUntilMs").AsInt();
			Snapshot.BanUntilMs = Answer.At("banUntilMs").AsInt();
			Snapshot.ServerNowMs = Answer.At("serverNowMs").AsInt();
			if (Snapshot.State == EPlayerState::InRoom)
			{
				Snapshot.RoomId = ReadUuid(Answer.At("roomId"));
			}
			const JsonValue& Match = Answer.At("session");
			Snapshot.SessionId = LowerAscii(Match.At("sessionId").AsString());
			Snapshot.SessionState = ReadMatchState(Match.At("state"));
			Snapshot.Mode = Match.At("mode").AsString();
			Snapshot.Map = Match.At("map").AsString();
			Snapshot.AcceptDeadlineMs = Match.At("acceptDeadlineMs").AsInt();
			Snapshot.bAccepted = Match.At("accepted").AsBool();
			Snapshot.AcceptedCount = ReadInt(Match.At("acceptedCount"));
			Snapshot.PlayerCount = ReadInt(Match.At("playerCount"));
			Snapshot.Party = ReadParty(Answer.At("party"));
			const JsonValue& Queue = Answer.At("queue");
			Snapshot.QueueRegion = Queue.At("region").AsString();
			Snapshot.QueueWaitMs = Queue.At("waitMs").AsInt();
			if (Snapshot.Mode.empty())
			{
				Snapshot.Mode = Queue.At("mode").AsString();
			}
			return Snapshot;
		}

		CurrentMatch ReadCurrentMatch(const JsonValue& Answer)
		{
			CurrentMatch Current;
			Current.ServerNowMs = Answer.At("serverNowMs").AsInt();
			const JsonValue& Match = Answer.At("session");
			Current.SessionId = ReadUuid(Match.At("sessionId"));
			Current.State = ReadMatchState(Match.At("state"));
			Current.Mode = Match.At("mode").AsString();
			Current.Map = Match.At("map").AsString();
			Current.Team = ReadInt(Match.At("team"));
			Current.Slot = ReadInt(Match.At("slot"));
			Current.AcceptDeadlineMs = Match.At("acceptDeadlineMs").AsInt();
			Current.ConnectDeadlineMs = Match.At("connectDeadlineMs").AsInt();
			Current.StartedAtMs = Match.At("startedAtMs").AsInt();
			for (const JsonValue& Each : Match.At("roster").Items())
			{
				Current.Roster.push_back(RosterPlayer{ReadUuid(Each.At("playerId")), Each.At("displayName").AsString(), ReadInt(Each.At("team")),
					ReadInt(Each.At("slot")), Each.At("connected").AsBool()});
			}
			Current.EnetEndpoint = Match.At("server").At("enet").AsString();
			Current.WssEndpoint = Match.At("server").At("wss").AsString();
			return Current;
		}

		MatchPass ReadPass(const JsonValue& Answer)
		{
			MatchPass Pass;
			Pass.Ticket = Answer.At("ticket").AsString();
			const JsonValue& Endpoint = Answer.At("endpoint");
			Pass.EnetEndpoint = Endpoint.IsString() ? Endpoint.AsString() : Endpoint.At("enet").AsString();
			Pass.WssEndpoint = Endpoint.At("wss").AsString();
			Pass.ExpiresAtMs = Answer.At("expiresAtMs").AsInt();
			return Pass;
		}

		HistoryPage ReadHistory(const JsonValue& Answer)
		{
			HistoryPage Page;
			for (const JsonValue& Each : Answer.At("items").Items())
			{
				HistoryItem Item;
				Item.SessionId = ReadUuid(Each.At("sessionId"));
				Item.Mode = Each.At("mode").AsString();
				Item.Map = Each.At("map").AsString();
				Item.Season = Each.At("season").AsString();
				Item.EndedAtMs = Each.At("endedAtMs").AsInt();
				Item.DurationMs = Each.At("durationMs").AsInt();
				Item.Team = ReadInt(Each.At("team"));
				Item.Outcome = ReadEnum(Each.At("outcome"), EMatchOutcome::Draw, EMatchOutcome::Unknown);
				Item.Result = ReadEnum(Each.At("result"), EPlayerResult::Abandoned, EPlayerResult::Unknown);
				const JsonValue& Stats = Each.At("stats");
				Item.Kills = ReadInt(Stats.At("kills"));
				Item.Deaths = ReadInt(Stats.At("deaths"));
				Item.Assists = ReadInt(Stats.At("assists"));
				Item.Score = ReadInt(Stats.At("score"));
				Item.Teams = ReadTeams(Each.At("teams"));
				Item.bRated = Each.At("rated").AsBool();
				Item.RatingBefore = Each.At("ratingBefore").AsInt();
				Item.RatingAfter = Each.At("ratingAfter").AsInt();
				Item.RatingDelta = Each.At("ratingDelta").AsInt();
				const JsonValue& Reward = Each.At("reward");
				Item.RewardCurrency = Reward.At("currency").AsString();
				Item.RewardAmountMinor = Reward.At("amountMinor").AsInt();
				Item.RewardXp = Reward.At("xp").AsInt();
				Item.RewardWallet = ReadEnum(Reward.At("wallet"), ERewardStatus::NoCharacter, ERewardStatus::Unknown);
				Item.RewardXpStatus = ReadEnum(Reward.At("xpStatus"), ERewardStatus::NoCharacter, ERewardStatus::Unknown);
				Page.Items.push_back(std::move(Item));
			}
			Page.NextBefore = ReadOptional(Answer.At("nextBefore"));
			Page.ServerNowMs = Answer.At("serverNowMs").AsInt();
			return Page;
		}

		PlayerRating ReadRating(const JsonValue& Answer)
		{
			PlayerRating Rating;
			Rating.Mode = Answer.At("mode").AsString();
			Rating.Season = Answer.At("season").AsString();
			Rating.bRated = Answer.At("rated").AsBool();
			Rating.Rating = Answer.At("rating").AsInt();
			Rating.Matches = Answer.At("matches").AsInt();
			Rating.Wins = Answer.At("wins").AsInt();
			Rating.Draws = Answer.At("draws").AsInt();
			Rating.Losses = Answer.At("losses").AsInt();
			return Rating;
		}

		Ladder ReadLadder(const JsonValue& Answer)
		{
			Ladder Found;
			Found.Mode = Answer.At("mode").AsString();
			Found.Season = Answer.At("season").AsString();
			Found.bRated = Answer.At("rated").AsBool();
			Found.ServerNowMs = Answer.At("serverNowMs").AsInt();
			for (const JsonValue& Each : Answer.At("entries").Items())
			{
				LadderEntry Entry;
				Entry.Rank = ReadInt(Each.At("rank"));
				Entry.PlayerId = ReadUuid(Each.At("playerId"));
				Entry.DisplayName = Each.At("displayName").AsString();
				Entry.Rating = Each.At("rating").AsInt();
				Entry.Matches = Each.At("matches").AsInt();
				Entry.Wins = Each.At("wins").AsInt();
				Found.Entries.push_back(std::move(Entry));
			}
			return Found;
		}

		bool IsPlausible(const MatchResult& Result)
		{
			const bool bPlayersFine = !Result.Players.empty()
				&& std::all_of(Result.Players.begin(), Result.Players.end(), [](const PlayerReport& Each) { return IsUuid(Each.PlayerId); });
			return *ToString(Result.Outcome) != '\0' && Result.DurationMs >= 0 && Result.DurationMs <= MaxResultDurationMs && Result.Teams.size() == TeamsPerMatch
				&& bPlayersFine;
		}

		void WriteResult(const MatchResult& Result, JsonValue& Payload)
		{
			JsonValue Teams = JsonValue::MakeArray();
			for (const TeamScore& Each : Result.Teams)
			{
				Teams.Push(JsonValue::MakeObject({{"team", Each.Team}, {"score", Each.Score}}));
			}
			JsonValue Players = JsonValue::MakeArray();
			for (const PlayerReport& Each : Result.Players)
			{
				Players.Push(JsonValue::MakeObject({{"playerId", Each.PlayerId}, {"team", Each.Team},
					{"stats",
						JsonValue::MakeObject({{"kills", Each.Kills}, {"deaths", Each.Deaths}, {"assists", Each.Assists}, {"score", Each.Score}})}}));
			}
			Payload.Set("outcome", ToString(Result.Outcome));
			Payload.Set("durationMs", Int64ToText(Result.DurationMs));
			Payload.Set("teams", std::move(Teams));
			Payload.Set("players", std::move(Players));
		}
	}
}
