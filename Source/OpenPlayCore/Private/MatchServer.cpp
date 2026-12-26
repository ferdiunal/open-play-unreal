#include "OpenPlayCore/MatchServer.h"

#include "MatchWire.h"
#include "OpenPlayCore/Config.h"
#include "OpenPlayCore/Ids.h"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace OpenPlay
{
	namespace MatchServerPrivate
	{
		using MatchWire::EMessage;

		static constexpr std::int64_t HeartbeatMs = 5000;
		static constexpr int MaxCapacity = 128;
		static constexpr int MaxScoreBp = 10000;
		static constexpr std::size_t MaxEnetLength = 256;
		static constexpr std::size_t MaxWssLength = 200;
		static constexpr const char* ServerIdKey = "server-id";

		template <typename ValueType>
		static Operation Refuse(const TPending<ValueType>& Pending, EErrorKind Kind, const char* OperationName, const char* Reason)
		{
			Pending.Finish(TResult<ValueType>::Fail(Error::Local(Kind, OperationName, Reason)));
			return Pending.GetOperation();
		}

		static Plugins::Continuation FinishPlain(const TPending<Nothing>& Pending)
		{
			return [Pending](const TResult<JsonValue>& Result) { Pending.Finish(Result.IsOk() ? VoidResult::Ok({}) : VoidResult::Fail(Result.GetError())); };
		}

		static bool MayServerGive(ECancelReason Reason)
		{
			switch (Reason)
			{
			case ECancelReason::ServerNotReady:
			case ECancelReason::NoShow:
			case ECancelReason::ServerCancelled:
			case ECancelReason::MaxDuration:
				return true;
			case ECancelReason::Declined:
			case ECancelReason::AcceptTimeout:
			case ECancelReason::NoServer:
			case ECancelReason::ServerLost:
			case ECancelReason::Operator:
			case ECancelReason::PlayerBanned:
				return false;
			}
			return false;
		}

		static std::string LoadServerId(ISecretStore& Store, IRandom& Random)
		{
			std::string Id;
			if (Store.Load(ServerIdKey, Id) && IsUuid(Id))
			{
				return LowerAscii(Id);
			}
			// When it cannot be stored the server just gets a new id after a restart.
			Id = NewUuid(Random);
			Store.Save(ServerIdKey, Id);
			return Id;
		}
	}

	TResult<MatchServerConfig> MatchServerConfig::FromEnvironment(const EnvironmentReader& Read, ISecretStore& Store, IRandom& Random)
	{
		using namespace MatchServerPrivate;
		std::string Problems;
		const auto Require = [&Problems](bool bGood, const char* Name)
		{
			if (!bGood)
			{
				Problems += Problems.empty() ? "" : ",";
				Problems += Name;
			}
		};
		MatchServerConfig Settings;
		Settings.BaseUrl = NormalizeBaseUrl(Read("CRX_API_URL"));
		Require(!Settings.BaseUrl.empty(), "CRX_API_URL");
		Settings.EnvironmentId = LowerAscii(Read("CRX_ENVIRONMENT_ID"));
		Require(IsUuid(Settings.EnvironmentId), "CRX_ENVIRONMENT_ID");
		Settings.ServerKey = Read("CRX_SERVER_KEY");
		Require(IsTokenText(Settings.ServerKey), "CRX_SERVER_KEY");
		Settings.Region = Read("CRX_REGION");
		Require(IsWireKey(Settings.Region), "CRX_REGION");
		Settings.Build = Read("CRX_BUILD");
		Require(IsBuildLabel(Settings.Build), "CRX_BUILD");
		Settings.EnetEndpoint = Read("CRX_ENDPOINT_ENET");
		Require(IsTokenText(Settings.EnetEndpoint, MaxEnetLength), "CRX_ENDPOINT_ENET");
		Settings.WssEndpoint = Read("CRX_ENDPOINT_WSS");
		Require(Settings.WssEndpoint.empty() || IsTokenText(Settings.WssEndpoint, MaxWssLength), "CRX_ENDPOINT_WSS");
		const std::string Capacity = Read("CRX_CAPACITY");
		if (!Capacity.empty())
		{
			std::int64_t Number = 0;
			const bool bGood = Int64FromText(Capacity, Number) && Number >= 1 && Number <= MaxCapacity;
			Require(bGood, "CRX_CAPACITY");
			Settings.Capacity = bGood ? static_cast<int>(Number) : Settings.Capacity;
		}
		Settings.ServerId = LowerAscii(Read("CRX_SERVER_ID"));
		if (Settings.ServerId.empty() && Problems.empty())
		{
			Settings.ServerId = LoadServerId(Store, Random);
		}
		Require(IsUuid(Settings.ServerId) || (Settings.ServerId.empty() && !Problems.empty()), "CRX_SERVER_ID");
		if (!Problems.empty())
		{
			return TResult<MatchServerConfig>::Fail(Error::Local(EErrorKind::Configuration, "server_config", Problems));
		}
		return TResult<MatchServerConfig>::Ok(std::move(Settings));
	}

	MatchServer::MatchServer(std::shared_ptr<Runtime> InRuntime, Plugins& InPluginCalls, MatchServerConfig InConfig)
		: Context(std::move(InRuntime))
		, PluginCalls(InPluginCalls)
		, Config(std::move(InConfig))
		, Verifier(Config.ServerId, Config.EnvironmentId, Context->GetSharedClock())
	{
	}

	template <typename ValueType>
	bool MatchServer::RefuseWithoutMatch(const TPending<ValueType>& Pending, const char* OperationName) const
	{
		if (Assignment.IsSet())
		{
			return false;
		}
		MatchServerPrivate::Refuse(Pending, EErrorKind::State, OperationName, "no_assignment");
		return true;
	}

	JsonValue MatchServer::MakePayload(bool bWithSession) const
	{
		JsonValue Payload = JsonValue::MakeObject({{"serverId", Config.ServerId}});
		if (bWithSession)
		{
			Payload.Set("sessionId", Assignment.SessionId);
		}
		return Payload;
	}

	// Registration and heartbeat.

	Operation MatchServer::Register(VoidCallback Callback)
	{
		using namespace MatchServerPrivate;
		const TPending<Nothing> Pending(Context, Life, std::move(Callback));
		JsonValue Endpoints = JsonValue::MakeObject({{"enet", Config.EnetEndpoint}});
		if (!Config.WssEndpoint.empty())
		{
			Endpoints.Set("wss", Config.WssEndpoint);
		}
		JsonValue Payload = MakePayload(false);
		Payload.Set("region", Config.Region);
		Payload.Set("build", Config.Build);
		Payload.Set("capacity", Config.Capacity);
		Payload.Set("endpoints", std::move(Endpoints));
		MatchWire::Start(PluginCalls, EMessage::ServerRegister, std::move(Payload),
			[this, Alive = Life.Watch(), Next = FinishPlain(Pending)](const TResult<JsonValue>& Result)
			{
				if (!Alive.expired() && Result.IsOk())
				{
					bRegistered = true;
					NextHeartbeatMs = Context->GetClock().MonotonicMs() + HeartbeatMs;
				}
				Next(Result);
			});
		return Pending.GetOperation();
	}

	Operation MatchServer::Deregister(VoidCallback Callback)
	{
		using namespace MatchServerPrivate;
		const TPending<Nothing> Pending(Context, Life, std::move(Callback));
		MatchWire::Start(PluginCalls, EMessage::ServerDeregister, MakePayload(false),
			[this, Alive = Life.Watch(), Next = FinishPlain(Pending)](const TResult<JsonValue>& Result)
			{
				if (!Alive.expired() && Result.IsOk())
				{
					bRegistered = false;
					ServerState = EServerState::Idle;
				}
				Next(Result);
			});
		return Pending.GetOperation();
	}

	Operation MatchServer::HeartbeatNow(VoidCallback Callback)
	{
		const TPending<Nothing> Pending(Context, Life, std::move(Callback));
		SendHeartbeat([Pending](const VoidResult& Result) { Pending.Finish(Result); });
		return Pending.GetOperation();
	}

	void MatchServer::Tick(std::int64_t NowMs)
	{
		if (bRegistered && !bInFlight && NowMs >= NextHeartbeatMs)
		{
			NextHeartbeatMs = NowMs + MatchServerPrivate::HeartbeatMs;
			bInFlight = true;
			// `SendHeartbeat` only calls this while the object exists.
			SendHeartbeat([this](const VoidResult&) { bInFlight = false; });
		}
	}

	void MatchServer::SendHeartbeat(std::function<void(const VoidResult&)> Done)
	{
		JsonValue Payload = MakePayload(false);
		Payload.Set("state", ToString(ServerState));
		Payload.Set("players", PlayerCount);
		Payload.Set("tickOverruns", Int64ToText(TickOverruns));
		if (Assignment.IsSet())
		{
			Payload.Set("sessionId", Assignment.SessionId);
		}
		++BeatsOut;
		MatchWire::Start(PluginCalls, MatchWire::EMessage::ServerHeartbeat, std::move(Payload),
			[this, Alive = Life.Watch(), Before = EndCount, Done = std::move(Done)](const TResult<JsonValue>& Result)
			{
				if (Alive.expired())
				{
					return;
				}
				const VoidResult Outcome = Result.IsOk() ? ReadHeartbeat(Result.GetValue(), Before) : VoidResult::Fail(Result.GetError());
				if (--BeatsOut == 0)
				{
					EndedMeanwhile.clear();
				}
				if (!Outcome.IsOk())
				{
					OnHeartbeatFailed.Emit(*Context, Life, Outcome.GetError());
				}
				Done(Outcome);
			},
			0);
	}

	VoidResult MatchServer::ReadHeartbeat(const JsonValue& Answer, std::uint64_t EndCountBefore)
	{
		const std::string Revoked = MatchWire::ReadUuid(Answer.At("revokedSessionId"));
		if (!Revoked.empty() && Revoked == Assignment.SessionId)
		{
			ClearAssignment();
			OnAssignmentRevoked.Emit(*Context, Life, Revoked);
		}
		const JsonValue& Raw = Answer.At("assignment");
		if (!Raw.IsNull())
		{
			MatchAssignment Next;
			std::vector<std::uint8_t> Secret;
			Next.SessionId = MatchWire::ReadUuid(Raw.At("sessionId"));
			if (!Next.IsSet() || !ReadMatchSecret(Raw.At("matchSecret").AsString(), Secret))
			{
				return VoidResult::Fail(Error::Local(EErrorKind::Contract, "heartbeat", "bad_assignment"));
			}
			Next.Mode = Raw.At("mode").AsString();
			Next.Map = Raw.At("map").AsString();
			for (const JsonValue& Each : Raw.At("roster").Items())
			{
				Next.Roster.push_back(
					AssignedPlayer{MatchWire::ReadUuid(Each.At("playerId")), MatchWire::ReadInt(Each.At("team")), MatchWire::ReadInt(Each.At("slot"))});
			}
			const JsonValue& Deadlines = Raw.At("deadlines");
			Next.ReadyDeadlineMs = Deadlines.At("readyDeadlineMs").AsInt();
			Next.ConnectWindowMs = Deadlines.At("connectWindowMs").AsInt();
			Next.MaxDurationMs = Deadlines.At("maxDurationMs").AsInt();
			// An answer that was written before a match ended may still name it. Only the matches that ended since this beat left count.
			const auto EndedSince = EndedMeanwhile.end() - static_cast<std::ptrdiff_t>(EndCount - EndCountBefore);
			if (Next.SessionId != Assignment.SessionId && std::find(EndedSince, EndedMeanwhile.end(), Next.SessionId) == EndedMeanwhile.end())
			{
				BeginAssignment(std::move(Next), std::move(Secret));
			}
		}
		std::vector<std::string> Removed = MatchWire::ReadUuids(Answer.At("removedPlayerIds"));
		if (!Removed.empty() && Assignment.IsSet())
		{
			OnPlayersRemoved.Emit(*Context, Life, std::move(Removed));
		}
		return VoidResult::Ok({});
	}

	void MatchServer::BeginAssignment(MatchAssignment Next, std::vector<std::uint8_t> Secret)
	{
		if (Assignment.IsSet())
		{
			Verifier.EndSession(Assignment.SessionId);
		}
		Assignment = std::move(Next);
		Verifier.BeginSession(Assignment.SessionId, std::move(Secret));
		// The server goes on reporting that it is idle until the match starts: Open Play knows that it is reserved.
		OnAssignmentReceived.Emit(*Context, Life, Assignment);
	}

	void MatchServer::ClearAssignment()
	{
		if (Assignment.IsSet())
		{
			Verifier.EndSession(Assignment.SessionId);
			if (BeatsOut > 0)
			{
				EndedMeanwhile.push_back(Assignment.SessionId);
				++EndCount;
			}
		}
		Assignment = MatchAssignment{};
		if (ServerState != EServerState::Draining)
		{
			ServerState = EServerState::Idle;
		}
	}

	// The match.

	Operation MatchServer::ReportReady(VoidCallback Callback)
	{
		using namespace MatchServerPrivate;
		const TPending<Nothing> Pending(Context, Life, std::move(Callback));
		if (!RefuseWithoutMatch(Pending, "ready"))
		{
			MatchWire::Start(PluginCalls, EMessage::ServerReady, MakePayload(true), FinishPlain(Pending));
		}
		return Pending.GetOperation();
	}

	Operation MatchServer::ConsumeTicket(const std::string& Ticket, TCallback<AdmittedPlayer> Callback)
	{
		using namespace MatchServerPrivate;
		static constexpr const char* Name = "consume_ticket";
		const TPending<AdmittedPlayer> Pending(Context, Life, std::move(Callback));
		if (RefuseWithoutMatch(Pending, Name))
		{
			return Pending.GetOperation();
		}
		const TicketVerdict Verdict = Verifier.Verify(Ticket, Assignment.SessionId);
		if (!Verdict.IsOk())
		{
			return Refuse(Pending, EErrorKind::Ticket, Name, ToString(Verdict.Failure));
		}
		JsonValue Payload = MakePayload(true);
		Payload.Set("ticket", Ticket);
		MatchWire::Start(PluginCalls, EMessage::SessionConsume, std::move(Payload),
			[Pending, Expected = Verdict.Claims.PlayerId](const TResult<JsonValue>& Result)
			{
				if (!Result.IsOk())
				{
					Pending.Finish(TResult<AdmittedPlayer>::Fail(Result.GetError()));
					return;
				}
				const JsonValue& Answer = Result.GetValue();
				AdmittedPlayer Player;
				Player.PlayerId = MatchWire::ReadUuid(Answer.At("playerId"));
				Player.DisplayName = Answer.At("displayName").AsString();
				Player.Team = MatchWire::ReadInt(Answer.At("team"));
				Player.Slot = MatchWire::ReadInt(Answer.At("slot"));
				if (Player.PlayerId != Expected)
				{
					Refuse(Pending, EErrorKind::Contract, Name, "player_mismatch");
					return;
				}
				Pending.Finish(TResult<AdmittedPlayer>::Ok(std::move(Player)));
			});
		return Pending.GetOperation();
	}

	Operation MatchServer::StartMatch(VoidCallback Callback)
	{
		using namespace MatchServerPrivate;
		const TPending<Nothing> Pending(Context, Life, std::move(Callback));
		if (RefuseWithoutMatch(Pending, "start_match"))
		{
			return Pending.GetOperation();
		}
		MatchWire::Start(PluginCalls, EMessage::SessionStart, MakePayload(true),
			[this, Alive = Life.Watch(), SessionId = Assignment.SessionId, Next = FinishPlain(Pending)](const TResult<JsonValue>& Result)
			{
				if (!Alive.expired() && Result.IsOk() && Assignment.SessionId == SessionId && ServerState != EServerState::Draining)
				{
					ServerState = EServerState::Busy;
				}
				Next(Result);
			});
		return Pending.GetOperation();
	}

	Operation MatchServer::CancelMatch(ECancelReason Reason, VoidCallback Callback)
	{
		using namespace MatchServerPrivate;
		const TPending<Nothing> Pending(Context, Life, std::move(Callback));
		if (RefuseWithoutMatch(Pending, "cancel_match"))
		{
			return Pending.GetOperation();
		}
		if (!MayServerGive(Reason))
		{
			return Refuse(Pending, EErrorKind::Contract, "cancel_match", "invalid_cancel_reason");
		}
		JsonValue Payload = MakePayload(true);
		Payload.Set("reason", ToString(Reason));
		MatchWire::Start(PluginCalls, EMessage::SessionCancel, std::move(Payload), EndWith(Pending));
		return Pending.GetOperation();
	}

	Operation MatchServer::ReportPlayerLeft(const std::string& PlayerId, ELeaveReason Reason, VoidCallback Callback)
	{
		using namespace MatchServerPrivate;
		const TPending<Nothing> Pending(Context, Life, std::move(Callback));
		if (RefuseWithoutMatch(Pending, "player_left"))
		{
			return Pending.GetOperation();
		}
		if (!IsUuid(PlayerId))
		{
			return Refuse(Pending, EErrorKind::Contract, "player_left", "invalid_player_id");
		}
		if (*ToString(Reason) == '\0')
		{
			return Refuse(Pending, EErrorKind::Contract, "player_left", "invalid_leave_reason");
		}
		JsonValue Payload = MakePayload(true);
		Payload.Set("playerId", PlayerId);
		Payload.Set("reason", ToString(Reason));
		MatchWire::Start(PluginCalls, EMessage::SessionPlayerLeft, std::move(Payload), FinishPlain(Pending));
		return Pending.GetOperation();
	}

	Operation MatchServer::SubmitResults(const MatchResult& Result, VoidCallback Callback)
	{
		using namespace MatchServerPrivate;
		const TPending<Nothing> Pending(Context, Life, std::move(Callback));
		if (RefuseWithoutMatch(Pending, "submit_results"))
		{
			return Pending.GetOperation();
		}
		if (!MatchWire::IsPlausible(Result) || Result.Players.size() > MatchWire::MaxMatchPlayers)
		{
			return Refuse(Pending, EErrorKind::Contract, "submit_results", "invalid_result");
		}
		JsonValue Payload = MakePayload(true);
		MatchWire::WriteResult(Result, Payload);
		MatchWire::Start(PluginCalls, EMessage::ResultsSubmit, std::move(Payload), EndWith(Pending));
		return Pending.GetOperation();
	}

	Operation MatchServer::ReportSignal(
		const std::string& PlayerId, ECheatSignal Signal, int ScoreBp, const JsonValue& Evidence, const std::string& SessionId, VoidCallback Callback)
	{
		using namespace MatchServerPrivate;
		static constexpr const char* Name = "report_signal";
		const TPending<Nothing> Pending(Context, Life, std::move(Callback));
		if (SessionId.empty() && RefuseWithoutMatch(Pending, Name))
		{
			return Pending.GetOperation();
		}
		if (!SessionId.empty() && !IsUuid(SessionId))
		{
			return Refuse(Pending, EErrorKind::Contract, Name, "invalid_session_id");
		}
		if (!IsUuid(PlayerId) || *ToString(Signal) == '\0' || ScoreBp < 0 || ScoreBp > MaxScoreBp)
		{
			return Refuse(Pending, EErrorKind::Contract, Name, "invalid_signal");
		}
		// The evidence goes out as a text that holds JSON.
		std::string EvidenceText = "{}";
		if (!Evidence.IsNull()
			&& (!Evidence.IsObject() || WriteJson(Evidence, EvidenceText) != EJsonProblem::None || EvidenceText.size() > MatchWire::MaxEvidenceBytes))
		{
			return Refuse(Pending, EErrorKind::Contract, Name, "evidence_too_large");
		}
		JsonValue Payload = MakePayload(false);
		Payload.Set("sessionId", SessionId.empty() ? Assignment.SessionId : LowerAscii(SessionId));
		Payload.Set("playerId", PlayerId);
		Payload.Set("signal", ToString(Signal));
		Payload.Set("scoreBp", ScoreBp);
		Payload.Set("evidence", std::move(EvidenceText));
		MatchWire::Start(PluginCalls, EMessage::ReportSignal, std::move(Payload), FinishPlain(Pending));
		return Pending.GetOperation();
	}

	Plugins::Continuation MatchServer::EndWith(const TPending<Nothing>& Pending)
	{
		return [this, Alive = Life.Watch(), SessionId = Assignment.SessionId, Next = MatchServerPrivate::FinishPlain(Pending)](const TResult<JsonValue>& Result)
		{
			// A new match may have come in the meantime.
			if (!Alive.expired() && Result.IsOk() && Assignment.SessionId == SessionId)
			{
				ClearAssignment();
			}
			Next(Result);
		};
	}
}
