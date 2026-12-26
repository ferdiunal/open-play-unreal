#include "OpenPlayCore/Rooms.h"

#include "MatchWire.h"
#include "OpenPlayCore/Ids.h"
#include "TextTools.h"

#include <algorithm>
#include <utility>

namespace OpenPlay
{
	namespace RoomsPrivate
	{
		using MatchWire::EMessage;

		static constexpr std::int64_t HeartbeatMs = 5000;
		/** With the regular beats this stays well below the 30 beats a minute the server allows. */
		static constexpr std::int64_t ExtraBeatPauseMs = 3000;
		static constexpr std::int64_t SeatWatchMs = 10000;
		static constexpr std::size_t MaxRememberedRooms = 8;
		static constexpr std::size_t MaxNameCharacters = 32;
		static constexpr std::size_t MinPasswordCharacters = 4;
		static constexpr std::size_t MaxPasswordCharacters = 32;
		static constexpr int MaxBots = 9;
		static constexpr int MaxFreeSeats = 10;

		static constexpr const char* RoomClosed = "room_closed";
		static constexpr const char* RoomNotFound = "room_not_found";
		static constexpr const char* NotHost = "not_host";
		static constexpr const char* NotSeated = "not_seated";
		static constexpr const char* NoOpenRoom = "no_open_room";
		static constexpr const char* HeartbeatName = "room_heartbeat";

		static bool IsRoomGone(const Error& Problem)
		{
			return Problem.IsRejection(RoomClosed) || Problem.IsRejection(RoomNotFound);
		}

		/** True when no later heartbeat can succeed either. */
		static bool IsOver(const Error& Problem)
		{
			return IsRoomGone(Problem) || Problem.IsRejection(NotHost);
		}

		static bool IsPassword(const std::string& Text)
		{
			if (Text.empty())
			{
				return true;
			}
			const std::size_t Length = Detail::CountCharacters(Text);
			return IsValidUtf8(Text) && Length >= MinPasswordCharacters && Length <= MaxPasswordCharacters;
		}

		/** The first problem of the choices all calls share, or an empty text. */
		static const char* FindProblem(const std::optional<std::string>& Build, const std::optional<std::string>& Mode, const std::optional<std::string>& Map)
		{
			if (Build.has_value() && !IsBuildLabel(*Build))
			{
				return "invalid_build";
			}
			if (Mode.has_value() && !IsWireKey(*Mode))
			{
				return "invalid_mode";
			}
			if (Map.has_value() && !IsWireKey(*Map))
			{
				return "invalid_map";
			}
			return "";
		}

		static const char* FindProblem(const RoomCreateOptions& Options)
		{
			if (!Detail::IsPlainText(Options.Name, 1, MaxNameCharacters))
			{
				return "invalid_room_name";
			}
			if (!IsWireKey(Options.Map))
			{
				return "invalid_map";
			}
			if (!IsWireKey(Options.Mode))
			{
				return "invalid_mode";
			}
			if (Options.Bots < 0 || Options.Bots > MaxBots)
			{
				return "invalid_bots";
			}
			if (*ToString(Options.BotDifficulty) == '\0')
			{
				return "invalid_bot_difficulty";
			}
			if (!IsPassword(Options.Password))
			{
				return "invalid_password";
			}
			return FindProblem(Options.Build, std::nullopt, std::nullopt);
		}

		static void Choose(JsonValue& Payload, const char* Name, const std::optional<std::string>& Value)
		{
			if (Value.has_value())
			{
				Payload.Set(Name, *Value);
			}
		}

		static JsonValue OfRoom(const std::string& RoomId)
		{
			return JsonValue::MakeObject({{"roomId", RoomId}});
		}

		static Error Refusal(const char* OperationName, const char* Reason, EErrorKind Kind = EErrorKind::Contract)
		{
			return Error::Local(Kind, OperationName, Reason);
		}
	}

	Rooms::Rooms(std::shared_ptr<Runtime> InRuntime, Plugins& InPluginCalls, std::function<std::string()> InPlayerIdSource)
		: Context(std::move(InRuntime))
		, PluginCalls(InPluginCalls)
		, PlayerIdSource(std::move(InPlayerIdSource))
	{
	}

	// The calls.

	Operation Rooms::List(const RoomListOptions& Options, TCallback<RoomPage> Callback)
	{
		using namespace RoomsPrivate;
		const TPending<RoomPage> Pending(Context, Life, std::move(Callback));
		const char* Problem = FindProblem(Options.Build, Options.Mode, Options.Map);
		if (*Problem == '\0' && Options.FreeSeats.has_value() && (*Options.FreeSeats < 1 || *Options.FreeSeats > MaxFreeSeats))
		{
			Problem = "invalid_free_seats";
		}
		if (*Problem != '\0')
		{
			Pending.Finish(TResult<RoomPage>::Fail(Refusal("room_list", Problem)));
			return Pending.GetOperation();
		}
		JsonValue Payload = JsonValue::MakeObject();
		if (Options.Before.has_value())
		{
			Payload.Set("before", Int64ToText(*Options.Before));
		}
		Choose(Payload, "build", Options.Build);
		Choose(Payload, "mode", Options.Mode);
		Choose(Payload, "map", Options.Map);
		if (Options.FreeSeats.has_value())
		{
			Payload.Set("freeSeats", *Options.FreeSeats);
		}
		if (Options.bWithoutPassword)
		{
			Payload.Set("withoutPassword", true);
		}
		MatchWire::Start(PluginCalls, EMessage::RoomList, std::move(Payload),
			[Pending](const TResult<JsonValue>& Result)
			{
				Pending.Finish(Result.IsOk() ? TResult<RoomPage>::Ok(MatchWire::ReadRoomPage(Result.GetValue())) : TResult<RoomPage>::Fail(Result.GetError()));
			});
		return Pending.GetOperation();
	}

	Operation Rooms::Create(const RoomCreateOptions& Options, TCallback<RoomAccess> Callback)
	{
		const TPending<RoomAccess> Pending(Context, Life, std::move(Callback));
		StartCreate(Options, [Pending](TResult<RoomAccess> Result) { Pending.Finish(std::move(Result)); });
		return Pending.GetOperation();
	}

	void Rooms::StartCreate(const RoomCreateOptions& Options, AccessDone Done)
	{
		using namespace RoomsPrivate;
		const char* const Problem = FindProblem(Options);
		if (*Problem != '\0')
		{
			Done(TResult<RoomAccess>::Fail(Refusal("room_create", Problem)));
			return;
		}
		JsonValue Payload = JsonValue::MakeObject({{"name", Options.Name}, {"map", Options.Map}, {"mode", Options.Mode}, {"bots", Options.Bots},
			{"botDifficulty", ToString(Options.BotDifficulty)}});
		if (!Options.Password.empty())
		{
			Payload.Set("password", Options.Password);
		}
		Choose(Payload, "build", Options.Build);
		if (Options.bWithParty)
		{
			Payload.Set("withParty", true);
		}
		MatchWire::Start(PluginCalls, EMessage::RoomCreate, std::move(Payload),
			[this, Alive = Life.Watch(), Done = std::move(Done)](const TResult<JsonValue>& Result)
			{
				if (Alive.expired())
				{
					return;
				}
				if (!Result.IsOk())
				{
					Error Refused = Result.GetError();
					if (Refused.Code == EErrorCode::SceneTargetUnavailable)
					{
						// The server cannot open the scenes of a room: the relay is switched off there.
						Refused.Reason = "relay_unavailable";
					}
					Done(TResult<RoomAccess>::Fail(std::move(Refused)));
					return;
				}
				RoomAccess Access = MatchWire::ReadRoomAccess(Result.GetValue());
				Access.bCreated = true;
				Access.HostPlayerId = GetOwnId();
				if (Access.Seats.empty() && !Access.HostPlayerId.empty())
				{
					Access.Seats.push_back(RoomSeat{Access.HostPlayerId, {}, 0});
				}
				Done(TResult<RoomAccess>::Ok(std::move(Access)));
			});
	}

	Operation Rooms::Join(const std::string& RoomId, const RoomJoinOptions& Options, TCallback<RoomAccess> Callback)
	{
		using namespace RoomsPrivate;
		const TPending<RoomAccess> Pending(Context, Life, std::move(Callback));
		const char* Problem = "";
		if (!IsUuid(RoomId))
		{
			Problem = "invalid_room_id";
		}
		else if (!IsPassword(Options.Password))
		{
			Problem = "invalid_password";
		}
		else
		{
			Problem = FindProblem(Options.Build, std::nullopt, std::nullopt);
		}
		if (*Problem != '\0')
		{
			Pending.Finish(TResult<RoomAccess>::Fail(Refusal("room_join", Problem)));
			return Pending.GetOperation();
		}
		JsonValue Payload = OfRoom(RoomId);
		if (!Options.Password.empty())
		{
			Payload.Set("password", Options.Password);
		}
		Choose(Payload, "build", Options.Build);
		if (Options.bWithParty)
		{
			Payload.Set("withParty", true);
		}
		MatchWire::Start(PluginCalls, EMessage::RoomJoin, std::move(Payload),
			[this, Alive = Life.Watch(), Pending, Id = LowerAscii(RoomId)](const TResult<JsonValue>& Result)
			{
				if (Alive.expired())
				{
					return;
				}
				if (!Result.IsOk())
				{
					Pending.Finish(TResult<RoomAccess>::Fail(Result.GetError()));
					return;
				}
				RoomAccess Access = MatchWire::ReadRoomAccess(Result.GetValue());
				Access.RoomId = Id;
				NoteAnswer(Access);
				Pending.Finish(TResult<RoomAccess>::Ok(std::move(Access)));
			});
		return Pending.GetOperation();
	}

	Operation Rooms::QuickJoin(const RoomQuickJoinOptions& Options, TCallback<RoomAccess> Callback)
	{
		const TPending<RoomAccess> Pending(Context, Life, std::move(Callback));
		StartQuickJoin(Options, [Pending](TResult<RoomAccess> Result) { Pending.Finish(std::move(Result)); });
		return Pending.GetOperation();
	}

	void Rooms::StartQuickJoin(const RoomQuickJoinOptions& Options, AccessDone Done)
	{
		using namespace RoomsPrivate;
		const char* const Problem = FindProblem(Options.Build, Options.Mode, Options.Map);
		if (*Problem != '\0')
		{
			Done(TResult<RoomAccess>::Fail(Refusal("room_quick_join", Problem)));
			return;
		}
		JsonValue Payload = JsonValue::MakeObject();
		Choose(Payload, "mode", Options.Mode);
		Choose(Payload, "map", Options.Map);
		Choose(Payload, "build", Options.Build);
		if (Options.bWithParty)
		{
			Payload.Set("withParty", true);
		}
		MatchWire::Start(PluginCalls, EMessage::RoomQuickJoin, std::move(Payload),
			[this, Alive = Life.Watch(), Done = std::move(Done)](const TResult<JsonValue>& Result)
			{
				if (Alive.expired())
				{
					return;
				}
				if (!Result.IsOk())
				{
					Done(TResult<RoomAccess>::Fail(Result.GetError()));
					return;
				}
				RoomAccess Access = MatchWire::ReadRoomAccess(Result.GetValue());
				NoteAnswer(Access);
				Done(TResult<RoomAccess>::Ok(std::move(Access)));
			});
	}

	Operation Rooms::QuickJoinOrCreate(const RoomCreateOptions& Options, TCallback<RoomAccess> Callback)
	{
		using namespace RoomsPrivate;
		const TPending<RoomAccess> Pending(Context, Life, std::move(Callback));
		// Checked first: a mistake in the room to create should not only show when no other room is open.
		const char* const Problem = FindProblem(Options);
		if (*Problem != '\0')
		{
			Pending.Finish(TResult<RoomAccess>::Fail(Refusal("room_create", Problem)));
			return Pending.GetOperation();
		}
		RoomQuickJoinOptions Wanted;
		Wanted.Mode = Options.Mode;
		Wanted.Map = Options.Map;
		Wanted.Build = Options.Build;
		Wanted.bWithParty = Options.bWithParty;
		StartQuickJoin(Wanted,
			[this, Pending, Options](TResult<RoomAccess> Result)
			{
				if (Result.IsOk() || !Result.GetError().IsRejection(NoOpenRoom) || Pending.IsCancelled())
				{
					Pending.Finish(std::move(Result));
					return;
				}
				StartCreate(Options, [Pending](TResult<RoomAccess> Created) { Pending.Finish(std::move(Created)); });
			});
		return Pending.GetOperation();
	}

	Operation Rooms::Leave(const std::string& RoomId, VoidCallback Callback)
	{
		using namespace RoomsPrivate;
		const TPending<Nothing> Pending(Context, Life, std::move(Callback));
		if (!IsUuid(RoomId))
		{
			Pending.Finish(VoidResult::Fail(Refusal("room_leave", "invalid_room_id")));
			return Pending.GetOperation();
		}
		if (GetSeatWatchRoomId() == LowerAscii(RoomId))
		{
			StopSeatWatch();
		}
		MatchWire::Start(PluginCalls, EMessage::RoomLeave, OfRoom(RoomId),
			[Pending, Release = HoldBeat(RoomId)](const TResult<JsonValue>& Result)
			{
				Release(Result.GetError());
				Pending.Finish(Result.IsOk() ? VoidResult::Ok({}) : VoidResult::Fail(Result.GetError()));
			});
		return Pending.GetOperation();
	}

	Operation Rooms::Get(const std::string& RoomId, TCallback<RoomDetails> Callback)
	{
		using namespace RoomsPrivate;
		const TPending<RoomDetails> Pending(Context, Life, std::move(Callback));
		if (!IsUuid(RoomId))
		{
			Pending.Finish(TResult<RoomDetails>::Fail(Refusal("room_get", "invalid_room_id")));
			return Pending.GetOperation();
		}
		MatchWire::Start(PluginCalls, EMessage::RoomGet, OfRoom(RoomId),
			[this, Alive = Life.Watch(), Pending, Id = LowerAscii(RoomId)](const TResult<JsonValue>& Result)
			{
				if (Alive.expired())
				{
					return;
				}
				if (!Result.IsOk())
				{
					Pending.Finish(TResult<RoomDetails>::Fail(Result.GetError()));
					return;
				}
				RoomDetails Details;
				Details.Room = MatchWire::ReadRoomSummary(Result.GetValue().At("room"));
				Details.Access = MatchWire::ReadRoomAccess(Result.GetValue());
				Details.Access.RoomId = Id;
				Details.Access.HostPlayerId = Details.Room.HostPlayerId;
				NoteAnswer(Details.Access);
				Pending.Finish(TResult<RoomDetails>::Ok(std::move(Details)));
			});
		return Pending.GetOperation();
	}

	Operation Rooms::Kick(const std::string& RoomId, const std::string& PlayerId, VoidCallback Callback)
	{
		using namespace RoomsPrivate;
		const TPending<Nothing> Pending(Context, Life, std::move(Callback));
		if (!IsUuid(RoomId) || !IsUuid(PlayerId))
		{
			Pending.Finish(VoidResult::Fail(Refusal("room_kick", IsUuid(RoomId) ? "invalid_player_id" : "invalid_room_id")));
			return Pending.GetOperation();
		}
		JsonValue Payload = OfRoom(RoomId);
		Payload.Set("playerId", PlayerId);
		MatchWire::Start(PluginCalls, EMessage::RoomKick, std::move(Payload), [Pending](const TResult<JsonValue>& Result)
			{ Pending.Finish(Result.IsOk() ? VoidResult::Ok({}) : VoidResult::Fail(Result.GetError())); });
		return Pending.GetOperation();
	}

	Operation Rooms::Finish(const std::string& RoomId, const MatchResult& Result, TCallback<std::string> Callback)
	{
		using namespace RoomsPrivate;
		const TPending<std::string> Pending(Context, Life, std::move(Callback));
		if (!IsUuid(RoomId) || !MatchWire::IsPlausible(Result))
		{
			Pending.Finish(TResult<std::string>::Fail(Refusal("room_finish", IsUuid(RoomId) ? "invalid_result" : "invalid_room_id")));
			return Pending.GetOperation();
		}
		JsonValue Payload = OfRoom(RoomId);
		MatchWire::WriteResult(Result, Payload);
		MatchWire::Start(PluginCalls, EMessage::RoomFinish, std::move(Payload),
			[Pending, Release = HoldBeat(RoomId)](const TResult<JsonValue>& Answer)
			{
				Release(Answer.GetError());
				Pending.Finish(Answer.IsOk() ? TResult<std::string>::Ok(MatchWire::ReadUuid(Answer.GetValue().At("sessionId")))
											 : TResult<std::string>::Fail(Answer.GetError()));
			});
		return Pending.GetOperation();
	}

	Operation Rooms::Close(const std::string& RoomId, VoidCallback Callback)
	{
		using namespace RoomsPrivate;
		const TPending<Nothing> Pending(Context, Life, std::move(Callback));
		if (!IsUuid(RoomId))
		{
			Pending.Finish(VoidResult::Fail(Refusal("room_close", "invalid_room_id")));
			return Pending.GetOperation();
		}
		MatchWire::Start(PluginCalls, EMessage::RoomClose, OfRoom(RoomId),
			[Pending, Release = HoldBeat(RoomId)](const TResult<JsonValue>& Result)
			{
				Release(Result.GetError());
				Pending.Finish(Result.IsOk() ? VoidResult::Ok({}) : VoidResult::Fail(Result.GetError()));
			});
		return Pending.GetOperation();
	}

	// The heartbeat.

	VoidResult Rooms::StartHeartbeat(const std::string& RoomId, RoomHeartbeat Heartbeat)
	{
		using namespace RoomsPrivate;
		StopHeartbeat();
		if (!IsUuid(RoomId))
		{
			return VoidResult::Fail(Refusal(HeartbeatName, "invalid_room_id"));
		}
		if (!Heartbeat.Phase || (!Heartbeat.Seats && !Heartbeat.Relay))
		{
			return VoidResult::Fail(Refusal(HeartbeatName, "invalid_argument"));
		}
		Beat = std::make_unique<BeatState>();
		Beat->Serial = ++LastSerial;
		Beat->RoomId = LowerAscii(RoomId);
		Beat->Phase = std::move(Heartbeat.Phase);
		Beat->SeatSource = std::move(Heartbeat.Seats);
		Beat->Relay = Heartbeat.Relay;
		Beat->NextMs = Context->GetClock().MonotonicMs();
		return VoidResult::Ok({});
	}

	void Rooms::StopHeartbeat()
	{
		// What the functions of the game hold is let go of last.
		const std::unique_ptr<BeatState> Stopped = std::move(Beat);
		Seats.clear();
	}

	Operation Rooms::HeartbeatNow(VoidCallback Callback)
	{
		using namespace RoomsPrivate;
		const TPending<Nothing> Pending(Context, Life, std::move(Callback));
		const std::int64_t NowMs = Context->GetClock().MonotonicMs();
		const char* Problem = "";
		if (!Beat)
		{
			Problem = "not_heartbeating";
		}
		else if (Beat->bInFlight)
		{
			Problem = "heartbeat_in_flight";
		}
		else if (Beat->Holds > 0)
		{
			Problem = "room_busy";
		}
		else if (Beat->bSlowDown)
		{
			Problem = "heartbeat_backing_off";
		}
		else if (Beat->ExtraAtMs.has_value() && NowMs - *Beat->ExtraAtMs < ExtraBeatPauseMs)
		{
			Problem = "heartbeat_throttled";
		}
		if (*Problem != '\0')
		{
			Pending.Finish(VoidResult::Fail(Refusal(HeartbeatName, Problem, EErrorKind::State)));
			return Pending.GetOperation();
		}
		Beat->ExtraAtMs = NowMs;
		Beat->NextMs = NowMs + HeartbeatMs;
		SendBeat([Pending](const VoidResult& Result) { Pending.Finish(Result); });
		return Pending.GetOperation();
	}

	void Rooms::Tick(std::int64_t NowMs)
	{
		const std::weak_ptr<const void> Alive = Life.Watch();
		if (Beat && Beat->Holds == 0 && !Beat->bInFlight && NowMs >= Beat->NextMs)
		{
			Beat->NextMs = NowMs + RoomsPrivate::HeartbeatMs;
			// This beat is the next try after the server asked to slow down.
			Beat->bSlowDown = false;
			SendBeat(nullptr);
		}
		if (!Alive.expired() && Watch && !Watch->bInFlight && NowMs >= Watch->NextMs)
		{
			Watch->NextMs = NowMs + RoomsPrivate::SeatWatchMs;
			LookAtSeat();
		}
	}

	void Rooms::SendBeat(std::function<void(const VoidResult&)> Done)
	{
		using namespace RoomsPrivate;
		const std::uint64_t Serial = Beat->Serial;
		const std::weak_ptr<const void> Alive = Life.Watch();
		const auto IsStopped = [this, Serial, &Alive, &Done]()
		{
			if (!Alive.expired() && Beat && Beat->Serial == Serial)
			{
				return false;
			}
			if (Done)
			{
				Done(VoidResult::Fail(Refusal(HeartbeatName, "not_heartbeating", EErrorKind::State)));
			}
			return true;
		};
		// The functions of the game are copied: they may stop the heartbeat, or worse.
		const std::function<ERoomPhase()> AskPhase = Beat->Phase;
		const ERoomPhase Phase = AskPhase();
		if (IsStopped())
		{
			return;
		}
		if (Phase != ERoomPhase::Lobby && Phase != ERoomPhase::Live)
		{
			const Error Problem = Refusal(HeartbeatName, "invalid_phase");
			OnHeartbeatFailed.Emit(*Context, Life, Problem);
			if (Done)
			{
				Done(VoidResult::Fail(Problem));
			}
			return;
		}
		const std::vector<std::string> SeatIds = CollectSeats();
		if (IsStopped())
		{
			return;
		}
		JsonValue Payload = OfRoom(Beat->RoomId);
		Payload.Set("phase", ToString(Phase));
		Payload.Set("seats", JsonValue::MakeArray(SeatIds));
		if (const std::optional<std::int64_t> SeatRev = FindSeatRev(Beat->RoomId))
		{
			// The server only drops a missing player whose seat this host already knew about.
			Payload.Set("seenSeatRev", Int64ToText(*SeatRev));
		}
		Beat->bInFlight = true;
		MatchWire::Start(PluginCalls, EMessage::RoomHeartbeat, std::move(Payload),
			[this, Alive, Serial, Done = std::move(Done)](const TResult<JsonValue>& Result)
			{
				if (Alive.expired())
				{
					return;
				}
				FinishBeat(Serial, Result);
				if (Done)
				{
					Done(Result.IsOk() ? VoidResult::Ok({}) : VoidResult::Fail(Result.GetError()));
				}
			},
			0);
	}

	void Rooms::FinishBeat(std::uint64_t Serial, const TResult<JsonValue>& Result)
	{
		if (!Beat || Beat->Serial != Serial)
		{
			return;
		}
		Beat->bInFlight = false;
		if (Result.IsOk())
		{
			if (AcceptSeatRev(Beat->RoomId, MatchWire::ReadSeatRev(Result.GetValue())) && Result.GetValue().At("seats").IsArray())
			{
				ApplySeats(MatchWire::ReadSeats(Result.GetValue().At("seats")));
			}
			return;
		}
		Beat->bSlowDown = Beat->bSlowDown || Result.GetError().IsRateLimited();
		OnHeartbeatFailed.Emit(*Context, Life, Result.GetError());
		if (RoomsPrivate::IsOver(Result.GetError()))
		{
			StopHeartbeat();
		}
	}

	std::vector<std::string> Rooms::CollectSeats() const
	{
		std::vector<std::string> Raw;
		if (Beat->SeatSource)
		{
			const std::function<std::vector<std::string>()> AskSeats = Beat->SeatSource;
			Raw = AskSeats();
		}
		else if (const std::shared_ptr<RelayRoom> Relay = Beat->Relay.lock(); Relay && Relay->HasRoom())
		{
			Raw = Relay->GetActiveSeats();
		}
		else
		{
			// The relay does not know who is there: repeat the latest list, so that nobody is dropped by mistake.
			for (const RoomSeat& Seat : Seats)
			{
				Raw.push_back(Seat.PlayerId);
			}
		}
		std::vector<std::string> Ids;
		for (const std::string& Each : Raw)
		{
			const std::string Id = LowerAscii(Each);
			if (IsUuid(Id) && std::find(Ids.begin(), Ids.end(), Id) == Ids.end())
			{
				Ids.push_back(Id);
			}
		}
		return Ids;
	}

	std::function<void(const Error&)> Rooms::HoldBeat(const std::string& RoomId)
	{
		if (GetHeartbeatRoomId() != LowerAscii(RoomId))
		{
			return [](const Error&) {};
		}
		++Beat->Holds;
		return [this, Alive = Life.Watch(), Serial = Beat->Serial](const Error& Problem)
		{
			if (Alive.expired() || !Beat || Beat->Serial != Serial)
			{
				return;
			}
			--Beat->Holds;
			if (!Problem.IsError() || RoomsPrivate::IsOver(Problem))
			{
				StopHeartbeat();
			}
		};
	}

	// Seat lists.

	void Rooms::NoteAnswer(const RoomAccess& Access)
	{
		if (AcceptSeatRev(Access.RoomId, Access.SeatRev) && Beat && Beat->RoomId == Access.RoomId)
		{
			ApplySeats(Access.Seats);
		}
	}

	bool Rooms::AcceptSeatRev(const std::string& RoomId, std::optional<std::int64_t> SeatRev)
	{
		if (!SeatRev.has_value())
		{
			return true;
		}
		const auto Known = std::find_if(SeatRevs.begin(), SeatRevs.end(), [&](const auto& Each) { return Each.first == RoomId; });
		if (Known != SeatRevs.end())
		{
			if (*SeatRev < Known->second)
			{
				return false;
			}
			Known->second = *SeatRev;
			return true;
		}
		if (SeatRevs.size() >= RoomsPrivate::MaxRememberedRooms)
		{
			const std::string Kept = GetHeartbeatRoomId();
			SeatRevs.erase(std::find_if(SeatRevs.begin(), SeatRevs.end(), [&](const auto& Each) { return Each.first != Kept; }));
		}
		SeatRevs.emplace_back(RoomId, *SeatRev);
		return true;
	}

	std::optional<std::int64_t> Rooms::FindSeatRev(const std::string& RoomId) const
	{
		const auto Known = std::find_if(SeatRevs.begin(), SeatRevs.end(), [&](const auto& Each) { return Each.first == RoomId; });
		return Known == SeatRevs.end() ? std::nullopt : std::optional<std::int64_t>(Known->second);
	}

	void Rooms::ApplySeats(std::vector<RoomSeat> Next)
	{
		std::vector<std::string> Ids;
		for (const RoomSeat& Seat : Next)
		{
			if (std::find(Ids.begin(), Ids.end(), Seat.PlayerId) == Ids.end())
			{
				Ids.push_back(Seat.PlayerId);
			}
		}
		if (const std::shared_ptr<RelayRoom> Relay = Beat->Relay.lock())
		{
			Relay->SetSeats(Ids);
		}
		std::sort(Ids.begin(), Ids.end());
		const bool bChanged = !Beat->KnownIds.has_value() || *Beat->KnownIds != Ids;
		Beat->KnownIds = std::move(Ids);
		Seats = std::move(Next);
		if (bChanged)
		{
			OnSeatsChanged.Emit(*Context, Life, Seats);
		}
	}

	// The seat watch of a guest.

	VoidResult Rooms::StartSeatWatch(const std::string& RoomId, const std::string& PlayerId)
	{
		StopSeatWatch();
		if (!IsUuid(RoomId) || (!PlayerId.empty() && !IsUuid(PlayerId)))
		{
			return VoidResult::Fail(RoomsPrivate::Refusal("seat_watch", IsUuid(RoomId) ? "invalid_player_id" : "invalid_room_id"));
		}
		Watch = std::make_unique<WatchState>();
		Watch->Serial = ++LastSerial;
		Watch->RoomId = LowerAscii(RoomId);
		Watch->PlayerId = LowerAscii(PlayerId);
		Watch->NextMs = Context->GetClock().MonotonicMs() + RoomsPrivate::SeatWatchMs;
		return VoidResult::Ok({});
	}

	void Rooms::StopSeatWatch()
	{
		Watch.reset();
	}

	void Rooms::LookAtSeat()
	{
		Watch->bInFlight = true;
		MatchWire::Start(PluginCalls, MatchWire::EMessage::RoomGet, RoomsPrivate::OfRoom(Watch->RoomId),
			[this, Alive = Life.Watch(), Serial = Watch->Serial](const TResult<JsonValue>& Result)
			{
				if (!Alive.expired() && Watch && Watch->Serial == Serial)
				{
					Watch->bInFlight = false;
					JudgeSeat(Result);
				}
			},
			0);
	}

	void Rooms::JudgeSeat(const TResult<JsonValue>& Result)
	{
		using namespace RoomsPrivate;
		const std::string RoomId = Watch->RoomId;
		const std::string PlayerId = Watch->PlayerId.empty() ? GetOwnId() : Watch->PlayerId;
		const auto ReportRoomLost = [&](const std::string& Reason)
		{
			StopSeatWatch();
			OnRoomLost.Emit(*Context, Life, RoomLoss{RoomId, Reason});
		};
		const auto ReportSeatLost = [&]()
		{
			StopSeatWatch();
			OnSeatLost.Emit(*Context, Life, RoomId);
		};
		if (!Result.IsOk())
		{
			if (Result.GetError().IsRejection(NotSeated))
			{
				ReportSeatLost();
			}
			else if (IsRoomGone(Result.GetError()))
			{
				ReportRoomLost(Result.GetError().Reason);
			}
			return;
		}
		const ERoomPhase Phase = MatchWire::ReadRoomPhase(Result.GetValue().At("room").At("phase"));
		if (Phase == ERoomPhase::Closed || Phase == ERoomPhase::Finished)
		{
			ReportRoomLost(RoomClosed);
			return;
		}
		const JsonValue& Entries = Result.GetValue().At("seats");
		const std::vector<RoomSeat> Seated = MatchWire::ReadSeats(Entries);
		const bool bSeated = std::any_of(Seated.begin(), Seated.end(), [&](const RoomSeat& Each) { return Each.PlayerId == PlayerId; });
		if (Entries.IsArray() && !PlayerId.empty() && !bSeated)
		{
			ReportSeatLost();
		}
	}

	std::string Rooms::GetOwnId() const
	{
		const std::string Id = PlayerIdSource ? LowerAscii(PlayerIdSource()) : std::string();
		return IsUuid(Id) ? Id : std::string();
	}
}
