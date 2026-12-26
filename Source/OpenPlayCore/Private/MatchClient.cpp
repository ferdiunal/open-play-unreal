#include "OpenPlayCore/MatchClient.h"

#include "MatchWire.h"
#include "OpenPlayCore/Ids.h"
#include "TextTools.h"

#include <algorithm>
#include <utility>

namespace OpenPlay
{
	namespace MatchClientPrivate
	{
		using MatchWire::EMessage;

		static constexpr std::size_t MaxCodeLength = 16;

		/** Ends an operation with what a reader makes of the answer. */
		template <typename ValueType>
		static Plugins::Continuation FinishWith(const TPending<ValueType>& Pending, ValueType (*Read)(const JsonValue&))
		{
			return [Pending, Read](const TResult<JsonValue>& Result)
			{ Pending.Finish(Result.IsOk() ? TResult<ValueType>::Ok(Read(Result.GetValue())) : TResult<ValueType>::Fail(Result.GetError())); };
		}

		template <typename ValueType>
		static Operation Refuse(const TPending<ValueType>& Pending, const char* OperationName, const char* Reason)
		{
			Pending.Finish(TResult<ValueType>::Fail(Error::Local(EErrorKind::Contract, OperationName, Reason)));
			return Pending.GetOperation();
		}

		static Nothing ReadNothing(const JsonValue&)
		{
			return {};
		}

		static PartyInfo ReadPartyAnswer(const JsonValue& Answer)
		{
			return MatchWire::ReadParty(Answer.At("party"));
		}

		static std::string ReadReportId(const JsonValue& Answer)
		{
			return MatchWire::ReadUuid(Answer.At("reportId"));
		}

		static bool IsMode(const std::string& Mode)
		{
			return Detail::IsPlainText(Mode, 1, MatchWire::MaxModeLength);
		}

		static JsonValue OfSession(const std::string& SessionId)
		{
			return JsonValue::MakeObject({{"sessionId", SessionId}});
		}

		static bool HasServer(const MatchSnapshot& Snapshot)
		{
			return Snapshot.SessionState == EMatchState::Ready || Snapshot.SessionState == EMatchState::Live;
		}

		/** True when nothing more will happen that a poll could see soon. */
		static bool IsResting(const MatchSnapshot& Snapshot)
		{
			return Snapshot.State == EPlayerState::Idle || HasServer(Snapshot) || Snapshot.SessionState == EMatchState::Finished
				|| Snapshot.SessionState == EMatchState::Cancelled;
		}

		static bool IsSameState(const MatchSnapshot& Left, const MatchSnapshot& Right)
		{
			return Left.State == Right.State && Left.SessionId == Right.SessionId && Left.SessionState == Right.SessionState && Left.RoomId == Right.RoomId;
		}
	}

	MatchClient::MatchClient(std::shared_ptr<Runtime> InRuntime, Plugins& InPluginCalls)
		: Context(std::move(InRuntime))
		, PluginCalls(InPluginCalls)
	{
	}

	Operation MatchClient::CreateParty(const std::string& Mode, TCallback<PartyInfo> Callback)
	{
		using namespace MatchClientPrivate;
		const TPending<PartyInfo> Pending(Context, Life, std::move(Callback));
		if (!Mode.empty() && !IsMode(Mode))
		{
			return Refuse(Pending, "party_create", "invalid_mode");
		}
		JsonValue Payload = JsonValue::MakeObject();
		if (!Mode.empty())
		{
			Payload.Set("mode", Mode);
		}
		MatchWire::Start(PluginCalls, EMessage::PartyCreate, std::move(Payload),
			[this, Alive = Life.Watch(), Next = FinishWith(Pending, &ReadPartyAnswer)](const TResult<JsonValue>& Result)
			{
				if (!Alive.expired() && Result.IsOk())
				{
					StartPolling();
				}
				Next(Result);
			});
		return Pending.GetOperation();
	}

	Operation MatchClient::JoinParty(const std::string& Code, TCallback<PartyInfo> Callback)
	{
		using namespace MatchClientPrivate;
		const TPending<PartyInfo> Pending(Context, Life, std::move(Callback));
		if (!IsTokenText(Code, MaxCodeLength))
		{
			return Refuse(Pending, "party_join", "invalid_code");
		}
		MatchWire::Start(PluginCalls, EMessage::PartyJoin, JsonValue::MakeObject({{"code", Code}}),
			[this, Alive = Life.Watch(), Next = FinishWith(Pending, &ReadPartyAnswer)](const TResult<JsonValue>& Result)
			{
				if (!Alive.expired() && Result.IsOk())
				{
					StartPolling();
				}
				Next(Result);
			});
		return Pending.GetOperation();
	}

	Operation MatchClient::LeaveParty(VoidCallback Callback)
	{
		using namespace MatchClientPrivate;
		const TPending<Nothing> Pending(Context, Life, std::move(Callback));
		MatchWire::Start(PluginCalls, EMessage::PartyLeave, JsonValue::MakeObject(), FinishWith(Pending, &ReadNothing));
		return Pending.GetOperation();
	}

	Operation MatchClient::KickFromParty(const std::string& PlayerId, TCallback<PartyInfo> Callback)
	{
		using namespace MatchClientPrivate;
		const TPending<PartyInfo> Pending(Context, Life, std::move(Callback));
		if (!IsUuid(PlayerId))
		{
			return Refuse(Pending, "party_kick", "invalid_player_id");
		}
		MatchWire::Start(PluginCalls, EMessage::PartyKick, JsonValue::MakeObject({{"playerId", PlayerId}}), FinishWith(Pending, &ReadPartyAnswer));
		return Pending.GetOperation();
	}

	Operation MatchClient::JoinQueue(const std::string& Mode, const std::vector<std::string>& Regions, TCallback<QueueInfo> Callback)
	{
		using namespace MatchClientPrivate;
		const TPending<QueueInfo> Pending(Context, Life, std::move(Callback));
		if (!IsMode(Mode))
		{
			return Refuse(Pending, "queue_join", "invalid_mode");
		}
		JsonValue Payload = JsonValue::MakeObject({{"mode", Mode}});
		if (!Regions.empty())
		{
			Payload.Set("regions", JsonValue::MakeArray(Regions));
		}
		MatchWire::Start(PluginCalls, EMessage::QueueJoin, std::move(Payload),
			[this, Alive = Life.Watch(), Next = FinishWith(Pending, &MatchWire::ReadQueue)](const TResult<JsonValue>& Result)
			{
				if (!Alive.expired() && Result.IsOk())
				{
					StartPolling(true);
				}
				Next(Result);
			});
		return Pending.GetOperation();
	}

	Operation MatchClient::LeaveQueue(VoidCallback Callback)
	{
		using namespace MatchClientPrivate;
		const TPending<Nothing> Pending(Context, Life, std::move(Callback));
		MatchWire::Start(PluginCalls, EMessage::QueueLeave, JsonValue::MakeObject(), FinishWith(Pending, &ReadNothing));
		return Pending.GetOperation();
	}

	Operation MatchClient::Accept(const std::string& SessionId, TCallback<AcceptInfo> Callback)
	{
		using namespace MatchClientPrivate;
		const TPending<AcceptInfo> Pending(Context, Life, std::move(Callback));
		if (!IsUuid(SessionId))
		{
			return Refuse(Pending, "accept", "invalid_session_id");
		}
		MatchWire::Start(PluginCalls, EMessage::SessionAccept, OfSession(SessionId), FinishWith(Pending, &MatchWire::ReadAccept));
		return Pending.GetOperation();
	}

	Operation MatchClient::Decline(const std::string& SessionId, TCallback<AcceptInfo> Callback)
	{
		using namespace MatchClientPrivate;
		const TPending<AcceptInfo> Pending(Context, Life, std::move(Callback));
		if (!IsUuid(SessionId))
		{
			return Refuse(Pending, "decline", "invalid_session_id");
		}
		MatchWire::Start(PluginCalls, EMessage::SessionDecline, OfSession(SessionId), FinishWith(Pending, &MatchWire::ReadAccept));
		return Pending.GetOperation();
	}

	Operation MatchClient::GetCurrentMatch(TCallback<CurrentMatch> Callback)
	{
		using namespace MatchClientPrivate;
		const TPending<CurrentMatch> Pending(Context, Life, std::move(Callback));
		MatchWire::Start(PluginCalls, EMessage::SessionCurrentGet, JsonValue::MakeObject(), FinishWith(Pending, &MatchWire::ReadCurrentMatch));
		return Pending.GetOperation();
	}

	Operation MatchClient::GetPass(const std::string& SessionId, TCallback<MatchPass> Callback)
	{
		using namespace MatchClientPrivate;
		const TPending<MatchPass> Pending(Context, Life, std::move(Callback));
		if (!IsUuid(SessionId))
		{
			return Refuse(Pending, "ticket_get", "invalid_session_id");
		}
		MatchWire::Start(PluginCalls, EMessage::SessionTicketGet, OfSession(SessionId),
			[Pending, Next = FinishWith(Pending, &MatchWire::ReadPass)](const TResult<JsonValue>& Result)
			{
				if (Result.IsOk() && Result.GetValue().At("ticket").AsString().empty())
				{
					Refuse(Pending, "ticket_get", "no_ticket");
					return;
				}
				Next(Result);
			});
		return Pending.GetOperation();
	}

	Operation MatchClient::GetHistory(std::optional<std::int64_t> Before, TCallback<HistoryPage> Callback)
	{
		using namespace MatchClientPrivate;
		const TPending<HistoryPage> Pending(Context, Life, std::move(Callback));
		JsonValue Payload = JsonValue::MakeObject();
		if (Before.has_value())
		{
			Payload.Set("before", Int64ToText(*Before));
		}
		MatchWire::Start(PluginCalls, EMessage::HistoryList, std::move(Payload), FinishWith(Pending, &MatchWire::ReadHistory));
		return Pending.GetOperation();
	}

	Operation MatchClient::GetRating(const std::string& Mode, TCallback<PlayerRating> Callback)
	{
		using namespace MatchClientPrivate;
		const TPending<PlayerRating> Pending(Context, Life, std::move(Callback));
		if (!IsMode(Mode))
		{
			return Refuse(Pending, "rating_get", "invalid_mode");
		}
		MatchWire::Start(PluginCalls, EMessage::RatingGet, JsonValue::MakeObject({{"mode", Mode}}), FinishWith(Pending, &MatchWire::ReadRating));
		return Pending.GetOperation();
	}

	Operation MatchClient::GetLadder(const std::string& Mode, TCallback<Ladder> Callback)
	{
		using namespace MatchClientPrivate;
		const TPending<Ladder> Pending(Context, Life, std::move(Callback));
		if (!IsMode(Mode))
		{
			return Refuse(Pending, "ladder_list", "invalid_mode");
		}
		MatchWire::Start(PluginCalls, EMessage::LadderList, JsonValue::MakeObject({{"mode", Mode}}), FinishWith(Pending, &MatchWire::ReadLadder));
		return Pending.GetOperation();
	}

	Operation MatchClient::ReportPlayer(
		const std::string& SessionId, const std::string& PlayerId, EReportCategory Category, const std::string& Note, TCallback<std::string> Callback)
	{
		using namespace MatchClientPrivate;
		const TPending<std::string> Pending(Context, Life, std::move(Callback));
		if (!IsUuid(SessionId) || !IsUuid(PlayerId))
		{
			return Refuse(Pending, "report_player", "invalid_id");
		}
		if (!IsValidUtf8(Note) || Detail::CountCharacters(Note) > MatchWire::MaxNoteCharacters || *ToString(Category) == '\0')
		{
			return Refuse(Pending, "report_player", "invalid_report");
		}
		JsonValue Payload = OfSession(SessionId);
		Payload.Set("targetPlayerId", PlayerId);
		Payload.Set("category", ToString(Category));
		if (!Note.empty())
		{
			Payload.Set("note", Note);
		}
		MatchWire::Start(PluginCalls, EMessage::ReportCreate, std::move(Payload), FinishWith(Pending, &ReadReportId));
		return Pending.GetOperation();
	}

	// Polling.

	Operation MatchClient::PollOnce(TCallback<MatchSnapshot> Callback)
	{
		const TPending<MatchSnapshot> Pending(Context, Life, std::move(Callback));
		StartPoll([Pending](const TResult<MatchSnapshot>& Result) { Pending.Finish(Result); });
		return Pending.GetOperation();
	}

	void MatchClient::StartPoll(std::function<void(const TResult<MatchSnapshot>&)> Done)
	{
		MatchWire::Start(PluginCalls, MatchWire::EMessage::PlayerStateGet, JsonValue::MakeObject(),
			[this, Alive = Life.Watch(), Done = std::move(Done)](const TResult<JsonValue>& Result)
			{
				if (Alive.expired())
				{
					return;
				}
				if (!Result.IsOk())
				{
					OnPollFailed.Emit(*Context, Life, Result.GetError());
					if (Result.GetError().Kind == EErrorKind::Auth)
					{
						bPolling = false;
					}
					Done(TResult<MatchSnapshot>::Fail(Result.GetError()));
					return;
				}
				MatchSnapshot Current = MatchWire::ReadSnapshot(Result.GetValue());
				const std::optional<MatchSnapshot> Previous = std::exchange(LastSnapshot, Current);
				Announce(Previous, Current);
				if (MatchClientPrivate::IsResting(Current))
				{
					bPolling = false;
				}
				Done(TResult<MatchSnapshot>::Ok(std::move(Current)));
			});
	}

	void MatchClient::Announce(const std::optional<MatchSnapshot>& Previous, const MatchSnapshot& Current)
	{
		using namespace MatchClientPrivate;
		const bool bSameMatch = Previous.has_value() && Previous->SessionId == Current.SessionId;
		if (!Previous.has_value() || !IsSameState(*Previous, Current))
		{
			OnStateChanged.Emit(*Context, Life, MatchStateChange{Previous, Current});
		}
		if (Current.State == EPlayerState::Accepting && !(bSameMatch && Previous->State == EPlayerState::Accepting))
		{
			OnMatchFound.Emit(*Context, Life, Current);
		}
		if (HasServer(Current) && !(bSameMatch && HasServer(*Previous)))
		{
			OnMatchReady.Emit(*Context, Life, Current);
		}
		const bool bWasWaiting = Previous.has_value() && (Previous->State == EPlayerState::Queued || Previous->State == EPlayerState::Accepting);
		if (bWasWaiting && Current.State == EPlayerState::Idle)
		{
			OnQueueStopped.Emit(*Context, Life, Current);
		}
	}

	void MatchClient::StartPolling(bool bAfterPause)
	{
		bPolling = true;
		NextPollMs = Context->GetClock().MonotonicMs() + (bAfterPause ? PollIntervalMs : 0);
	}

	void MatchClient::SetPollIntervalMs(std::int64_t IntervalMs)
	{
		PollIntervalMs = (std::max)(std::int64_t{100}, IntervalMs);
	}

	void MatchClient::Tick(std::int64_t NowMs)
	{
		if (bPolling && !bInFlight && NowMs >= NextPollMs)
		{
			NextPollMs = NowMs + PollIntervalMs;
			bInFlight = true;
			// `StartPoll` only calls this while the object exists.
			StartPoll([this](const TResult<MatchSnapshot>&) { bInFlight = false; });
		}
	}
}
