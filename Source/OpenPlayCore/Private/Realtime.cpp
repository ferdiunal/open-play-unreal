#include "OpenPlayCore/Realtime.h"

#include "OpenPlayCore/Ids.h"
#include "TextTools.h"

#include <algorithm>
#include <array>
#include <utility>

namespace OpenPlay
{
	namespace RealtimePrivate
	{
		static constexpr std::int64_t PingIntervalMs = 15000;
		/** How long the server may stay silent after a ping. */
		static constexpr std::int64_t SilenceMs = 10000;
		static constexpr std::int64_t SignInTimeoutMs = 5000;
		static constexpr std::int64_t ConnectTimeoutMs = 10000;
		static constexpr std::int64_t RequestTimeoutMs = 10000;
		static constexpr int MaxReconnectAttempts = 8;
		static constexpr std::int64_t MaxReconnectDelayMs = 30000;
		/** How long a closed socket is still polled so that its close message gets out. */
		static constexpr std::int64_t LingerMs = 1000;
		static constexpr std::size_t MaxLostHandles = 64;

		static constexpr int CloseNormal = 1000;
		static constexpr int CloseSignInFailed = 4001;
		static constexpr int CloseProtocol = 4002;
		static constexpr int CloseSilent = 4011;
		/** The server closes an unused connection with this code and this reason. */
		static constexpr int CloseIdle = 4100;
		static constexpr const char* IdleReason = "idle_timeout";
		static constexpr const char* SilentReason = "heartbeat_timeout";

		static constexpr const char* ConnectName = "realtime_connect";
		static constexpr const char* JoinName = "realtime_join";
		static constexpr const char* LeaveName = "realtime_leave";
		static constexpr const char* InputName = "realtime_input";
		static constexpr const char* AnyName = "realtime";

		static Error MakeError(EErrorKind Kind, const char* OperationName, const std::string& Reason, bool bRetryable = false)
		{
			Error Problem = Error::Local(Kind, OperationName, Reason);
			Problem.bRetryable = bRetryable;
			return Problem;
		}
	}

	IRealtimeObserver::~IRealtimeObserver() = default;

	Realtime::Realtime(
		std::shared_ptr<Runtime> InRuntime, Session& InPlayerSession, std::string InOrigin, const RealtimeOptions& InOptions, SocketFactory InMakeSocket)
		: Context(std::move(InRuntime))
		, PlayerSession(InPlayerSession)
		, Origin(std::move(InOrigin))
		, Url(RealtimeUrl(InPlayerSession.GetBaseUrl()))
		, Options(InOptions)
		, MakeSocket(std::move(InMakeSocket))
	{
		PlayerSession.SetInternalObserver([this]() { HandleSessionChanged(); });
	}

	Realtime::~Realtime()
	{
		PlayerSession.SetInternalObserver(nullptr);
		if (Link)
		{
			Link->Socket->Close(RealtimePrivate::CloseNormal, "disconnected");
		}
	}

	// Connecting.

	Operation Realtime::Connect(TCallback<RealtimeConnection> Callback)
	{
		const TPending<RealtimeConnection> Pending(Context, Life, std::move(Callback));
		StartConnect([Pending](const TResult<RealtimeConnection>& Result) { Pending.Finish(Result); });
		return Pending.GetOperation();
	}

	void Realtime::StartConnect(ConnectContinuation Continue)
	{
		using ConnectResult = TResult<RealtimeConnection>;
		if (CanSend())
		{
			Context->PostWork(Life, [Continue = std::move(Continue), Result = ConnectResult::Ok(Connection)]() { Continue(Result); });
			return;
		}
		if (bAttempting)
		{
			ConnectWaiters.push_back(std::move(Continue));
			return;
		}
		if (PlayerSession.GetPlayer().Id.empty())
		{
			Context->PostWork(Life,
				[Continue = std::move(Continue)]()
				{ Continue(ConnectResult::Fail(RealtimePrivate::MakeError(EErrorKind::Auth, RealtimePrivate::ConnectName, "not_signed_in"))); });
			return;
		}
		ScopePlayer = PlayerSession.GetPlayer().Id;
		bNeedsSignIn = false;
		CloseReason = ERealtimeCloseReason::None;
		LastError = Error{};
		ReconnectAttempt = 0;
		ReconnectAtMs.reset();
		if (!bReconnecting)
		{
			SetState(ERealtimeState::Connecting, "");
		}
		ConnectWaiters.push_back(std::move(Continue));
		StartAttempt();
	}

	void Realtime::Disconnect()
	{
		++AttemptSerial;
		std::vector<std::string> Forgotten;
		for (const auto& [Handle, Each] : Scenes)
		{
			Forgotten.push_back(Handle);
		}
		Scenes.clear();
		HandleByServerId.clear();
		LostHandles.clear();
		ScopePlayer.clear();
		CloseForGood(ERealtimeCloseReason::Local, RealtimePrivate::MakeError(EErrorKind::Cancelled, RealtimePrivate::AnyName, "disconnected"),
			RealtimePrivate::CloseNormal, "disconnected");
		for (const std::string& Handle : Forgotten)
		{
			TellSceneLost(SceneLoss{Handle, "disconnected"});
		}
	}

	void Realtime::StartAttempt()
	{
		bAttempting = true;
		const std::uint64_t Serial = ++AttemptSerial;
		ApiRequest TicketCall;
		TicketCall.Method = EHttpMethod::Post;
		TicketCall.Path = "/v1/realtime/tickets";
		TicketCall.Body = JsonValue::MakeObject();
		if (!Origin.empty())
		{
			TicketCall.Headers.push_back({"Origin", Origin});
		}
		TicketCall.Operation = "realtime_ticket";
		PlayerSession.Start(std::move(TicketCall),
			[this, Alive = Life.Watch(), Serial](const TResult<ApiAnswer>& Answer)
			{
				if (!Alive.expired() && Serial == AttemptSerial && bAttempting)
				{
					OpenLink(Answer);
				}
			});
	}

	void Realtime::OpenLink(const TResult<ApiAnswer>& Answer)
	{
		if (!Answer.IsOk())
		{
			FailAttempt(Answer.GetError());
			return;
		}
		const std::string& Ticket = Answer.GetValue().Json.At("ticket").AsString();
		if (!IsTokenText(Ticket))
		{
			FailAttempt(RealtimePrivate::MakeError(EErrorKind::Contract, "realtime_ticket", "ticket_invalid"));
			return;
		}
		std::unique_ptr<IRealtimeSocket> Socket = MakeSocket ? MakeSocket() : nullptr;
		if (!Socket)
		{
			FailAttempt(RealtimePrivate::MakeError(EErrorKind::Configuration, RealtimePrivate::ConnectName, "no_socket"));
			return;
		}
		Link = std::make_unique<LinkState>();
		Link->Serial = ++LastLink;
		Link->Socket = std::move(Socket);
		Link->Ticket = Ticket;
		Link->StartedAtMs = Now();
		if (!Link->Socket->Connect(Url, Origin, RealtimeSubprotocol))
		{
			FailAttempt(RealtimePrivate::MakeError(EErrorKind::Network, RealtimePrivate::ConnectName, "connect_failed"));
		}
	}

	void Realtime::Tick(std::int64_t NowMs)
	{
		std::erase_if(ClosingSockets,
			[NowMs](const ClosingSocket& Each)
			{
				Each.Socket->Poll();
				return Each.Socket->GetState() == ESocketState::Closed || NowMs >= Each.DropAtMs;
			});
		if (Link)
		{
			ServiceLink(NowMs);
		}
		ExpireRequests(NowMs);
		if (State == ERealtimeState::Reconnecting && !bAttempting && ReconnectAtMs.has_value() && NowMs >= *ReconnectAtMs)
		{
			ReconnectAtMs.reset();
			StartAttempt();
		}
		if (CanSend() && NowMs >= NextPingMs)
		{
			NextPingMs = NowMs + RealtimePrivate::PingIntervalMs;
			PingNonce = NewRandomHex(Context->GetRandom(), 8);
			PingSentAtMs = NowMs;
			Send(EFrameType::Ping, EncodePing(PingNonce));
			if (!SilentByMs.has_value())
			{
				SilentByMs = NowMs + RealtimePrivate::SilenceMs;
			}
		}
		Meter.Tick(NowMs);
	}

	void Realtime::ServiceLink(std::int64_t NowMs)
	{
		const std::uint64_t Serial = Link->Serial;
		Link->Socket->Poll();
		if (Link->Phase == ELinkPhase::Connecting)
		{
			switch (Link->Socket->GetState())
			{
			case ESocketState::Open:
				Authenticate(NowMs);
				break;
			case ESocketState::Closed:
				HandleClosed();
				return;
			case ESocketState::Connecting:
			case ESocketState::Closing:
				if (NowMs - Link->StartedAtMs >= RealtimePrivate::ConnectTimeoutMs)
				{
					FailAttempt(RealtimePrivate::MakeError(EErrorKind::Timeout, RealtimePrivate::ConnectName, "connect_timeout"));
				}
				return;
			}
		}
		std::string Text;
		while (IsCurrent(Serial) && Link->Socket->Receive(Text))
		{
			HandleText(Text);
		}
		if (!IsCurrent(Serial))
		{
			return;
		}
		if (Link->Socket->GetState() == ESocketState::Closed)
		{
			HandleClosed();
		}
		else if (Link->Phase == ELinkPhase::Authenticating && NowMs >= Link->SignInByMs)
		{
			FailAttempt(RealtimePrivate::MakeError(EErrorKind::Timeout, RealtimePrivate::ConnectName, "authenticate_timeout"));
		}
		else if (Link->Phase == ELinkPhase::Ready && SilentByMs.has_value() && NowMs >= *SilentByMs)
		{
			DropLink(RealtimePrivate::CloseSilent, RealtimePrivate::SilentReason);
			LoseLink(RealtimePrivate::SilentReason, true);
		}
	}

	void Realtime::Authenticate(std::int64_t NowMs)
	{
		const std::string Text = EncodeAuthenticate(std::exchange(Link->Ticket, std::string()));
		if (Text.empty())
		{
			FailAttempt(RealtimePrivate::MakeError(EErrorKind::Contract, RealtimePrivate::ConnectName, "ticket_invalid"));
			return;
		}
		if (!Send(EFrameType::Authenticate, Text))
		{
			FailAttempt(RealtimePrivate::MakeError(EErrorKind::Network, RealtimePrivate::ConnectName, "send_failed"));
			return;
		}
		Link->Phase = ELinkPhase::Authenticating;
		Link->SignInByMs = NowMs + RealtimePrivate::SignInTimeoutMs;
	}

	// Messages of the server.

	void Realtime::HandleText(const std::string& Text)
	{
		Meter.CountReceived(Text.size());
		SilentByMs.reset();
		ServerFrame Frame;
		const char* const Problem = DecodeServerFrame(Text, Frame);
		ReportFrame(EDiagnosticKind::FrameReceived, Frame.Type, Text.size());
		if (*Problem != '\0')
		{
			FailProtocol("realtime_frame", Problem, EErrorKind::Contract);
			return;
		}
		if (Link->Phase == ELinkPhase::Authenticating && Frame.Type != EFrameType::Ready && Frame.Type != EFrameType::Error)
		{
			FailProtocol(RealtimePrivate::AnyName, "unexpected_frame");
			return;
		}
		switch (Frame.Type)
		{
		case EFrameType::Ready:
			HandleReady(Frame);
			break;
		case EFrameType::Joined:
			HandleJoined(Frame);
			break;
		case EFrameType::Left:
			HandleLeft(Frame);
			break;
		case EFrameType::Ack:
			HandleAck(Frame);
			break;
		case EFrameType::Snapshot:
			HandleSnapshot(std::move(Frame));
			break;
		case EFrameType::Pong:
			HandlePong(Frame);
			break;
		case EFrameType::Error:
			HandleError(Frame);
			break;
		case EFrameType::Unknown:
		case EFrameType::Authenticate:
		case EFrameType::Join:
		case EFrameType::Leave:
		case EFrameType::Input:
		case EFrameType::Ping:
		case EFrameType::CommandResult:
		case EFrameType::DurableRecovery:
		case EFrameType::DurableEvent:
			++IgnoredFrames;
			break;
		}
	}

	void Realtime::HandleReady(const ServerFrame& Frame)
	{
		if (Link->Phase != ELinkPhase::Authenticating)
		{
			FailProtocol(RealtimePrivate::AnyName, "unexpected_frame");
			return;
		}
		if (Frame.ProtocolVersion != RealtimeProtocolVersion)
		{
			FailProtocol(RealtimePrivate::ConnectName, "protocol_version");
			return;
		}
		if (Frame.PlayerId != ScopePlayer)
		{
			FailSignIn(RealtimePrivate::MakeError(EErrorKind::Auth, RealtimePrivate::ConnectName, "player_mismatch"));
			return;
		}
		Connection.PlayerId = Frame.PlayerId;
		Connection.SessionEpoch = Frame.SessionEpoch;
		Link->Phase = ELinkPhase::Ready;
		bWasConnected = true;
		bReconnecting = false;
		ReconnectAttempt = 0;
		ReconnectDelayMs = 0;
		LastError = Error{};
		NextPingMs = Now() + RealtimePrivate::PingIntervalMs;
		PingNonce.clear();
		Meter.Reset();
		SetState(ERealtimeState::Ready, "");
		std::vector<std::string> Handles;
		for (auto& [Handle, Each] : Scenes)
		{
			Each.bResyncUsed = false;
			Handles.push_back(Handle);
		}
		for (const std::string& Handle : Handles)
		{
			JoinAgain(Handle);
		}
		FinishAttempt(TResult<RealtimeConnection>::Ok(Connection));
	}

	void Realtime::HandleJoined(const ServerFrame& Frame)
	{
		const Request* const Waiting = FindRequest(Frame.RequestId, ERequestKind::Join);
		if (Waiting == nullptr)
		{
			// The join was given up and is answered after all: release what it made.
			++IgnoredFrames;
			SendLeave(Frame.SubscriptionId);
			return;
		}
		if (Frame.TargetKind != EJoinTargetKind::Scene || Frame.TargetId != Waiting->SceneId)
		{
			// This settles every waiting call, this join as well.
			FailProtocol(RealtimePrivate::JoinName, "join_target_mismatch");
			return;
		}
		const Request Done = *TakeRequest(Frame.RequestId);
		if (Done.bJoinAgain)
		{
			if (Scene* const Known = FindScene(Done.Handle))
			{
				Known->ServerId = Frame.SubscriptionId;
				HandleByServerId[Known->ServerId] = Known->Handle;
			}
			else
			{
				SendLeave(Frame.SubscriptionId);
			}
			return;
		}
		if (Done.bAbandoned)
		{
			SendLeave(Frame.SubscriptionId);
			return;
		}
		Scene Joined;
		Joined.Handle = Frame.SubscriptionId;
		Joined.ServerId = Frame.SubscriptionId;
		Joined.PluginId = Done.PluginId;
		Joined.ModuleId = Done.ModuleId;
		Joined.SceneId = Done.SceneId;
		HandleByServerId[Joined.ServerId] = Joined.Handle;
		Scenes[Joined.Handle] = std::move(Joined);
		Done.JoinDone(TResult<std::string>::Ok(Frame.SubscriptionId));
	}

	void Realtime::HandleLeft(const ServerFrame& Frame)
	{
		if (FindRequest(Frame.RequestId, ERequestKind::Leave) == nullptr)
		{
			++IgnoredFrames;
			return;
		}
		const Request Done = *TakeRequest(Frame.RequestId);
		if (Done.LeaveDone)
		{
			Done.LeaveDone(VoidResult::Ok({}));
		}
	}

	void Realtime::HandleAck(const ServerFrame& Frame)
	{
		const Request* const Waiting = FindRequest(Frame.RequestId, ERequestKind::Input);
		if (Waiting == nullptr)
		{
			++IgnoredFrames;
			return;
		}
		if (Frame.InputSeq != Waiting->Seq)
		{
			FailProtocol(RealtimePrivate::AnyName, "ack_sequence_mismatch");
			return;
		}
		const Request Done = *TakeRequest(Frame.RequestId);
		Meter.Sample(static_cast<double>(Now() - Done.SentAtMs));
		if (Done.InputDone)
		{
			Done.InputDone(TResult<InputAck>::Ok(InputAck{Frame.AckStatus, Frame.InputSeq, Frame.Revision}));
		}
		Scene* const Target = FindScene(Done.Handle);
		if (Target == nullptr)
		{
			return;
		}
		Target->InFlight = (std::max)(0, Target->InFlight - 1);
		if (Frame.AckStatus == EAckStatus::Applied || Frame.AckStatus == EAckStatus::Replayed)
		{
			Target->bResyncUsed = false;
		}
		else if (Frame.AckStatus == EAckStatus::ResyncRequired)
		{
			Resync(Done.Handle);
		}
	}

	void Realtime::HandlePong(const ServerFrame& Frame)
	{
		if (!PingNonce.empty() && Frame.Nonce == PingNonce)
		{
			PingNonce.clear();
			Meter.Sample(static_cast<double>(Now() - PingSentAtMs));
		}
	}

	void Realtime::HandleSnapshot(ServerFrame Frame)
	{
		const auto Known = HandleByServerId.find(Frame.SubscriptionId);
		Scene* const Target = Known == HandleByServerId.end() ? nullptr : FindScene(Known->second);
		if (Target == nullptr || !Frame.Payload.IsObject())
		{
			++IgnoredFrames;
			return;
		}
		const std::pair<std::int64_t, std::int64_t> Fence(Frame.StreamEpoch, Frame.Revision.value_or(0));
		const auto Newest = Target->Fences.find(Frame.ResourceId);
		if (Newest != Target->Fences.end() && Fence <= Newest->second)
		{
			return;
		}
		Target->Fences[Frame.ResourceId] = Fence;
		Target->bResyncUsed = false;
		RealtimeSnapshot Snapshot;
		Snapshot.Handle = Target->Handle;
		Snapshot.ResourceId = std::move(Frame.ResourceId);
		Snapshot.MessageType = std::move(Frame.MessageType);
		Snapshot.SchemaVersion = Frame.SchemaVersion;
		Snapshot.StreamEpoch = Fence.first;
		Snapshot.Revision = Fence.second;
		Snapshot.Payload = std::move(Frame.Payload);
		for (const std::vector<IRealtimeObserver*> Listening = Observers; IRealtimeObserver* const Observer : Listening)
		{
			Observer->HandleSnapshot(Snapshot);
		}
		if (OnSnapshot.HasListeners())
		{
			OnSnapshot.Emit(*Context, Life, std::move(Snapshot));
		}
	}

	void Realtime::HandleError(const ServerFrame& Frame)
	{
		const std::string Reason = ToString(Frame.ErrorCode);
		if (Frame.ErrorCode == ERealtimeErrorCode::AuthenticationFailed)
		{
			FailSignIn(RealtimePrivate::MakeError(EErrorKind::Auth, RealtimePrivate::AnyName, Reason));
			return;
		}
		if (Frame.ErrorCode == ERealtimeErrorCode::UnsupportedProtocol)
		{
			FailProtocol(RealtimePrivate::AnyName, ToString(Frame.ErrorCode));
			return;
		}
		const bool bTooMuch = Frame.ErrorCode == ERealtimeErrorCode::PayloadTooLarge || Frame.ErrorCode == ERealtimeErrorCode::CapacityExceeded;
		const Error Problem =
			RealtimePrivate::MakeError(bTooMuch ? EErrorKind::Backpressure : EErrorKind::Realtime, RealtimePrivate::AnyName, Reason, Frame.bRetryable);
		const std::optional<Request> Done = Frame.RequestId.empty() ? std::nullopt : TakeRequest(Frame.RequestId);
		if (!Done.has_value())
		{
			LastError = Problem;
			return;
		}
		switch (Done->Kind)
		{
		case ERequestKind::Join:
			if (Done->bJoinAgain)
			{
				LoseScene(Done->Handle, Reason);
			}
			else
			{
				Done->JoinDone(TResult<std::string>::Fail(Problem));
			}
			break;
		case ERequestKind::Leave:
			if (Done->LeaveDone)
			{
				Done->LeaveDone(VoidResult::Fail(Problem));
			}
			break;
		case ERequestKind::Input:
			if (Scene* const Target = FindScene(Done->Handle))
			{
				Target->InFlight = (std::max)(0, Target->InFlight - 1);
			}
			if (Done->InputDone)
			{
				Done->InputDone(TResult<InputAck>::Fail(Problem));
			}
			if (Frame.ErrorCode == ERealtimeErrorCode::ResyncRequired)
			{
				Resync(Done->Handle);
			}
			break;
		}
	}

	// Losing the line.

	void Realtime::HandleClosed()
	{
		const ESocketFailure Failure = Link->Socket->GetFailure();
		switch (Failure)
		{
		case ESocketFailure::BinaryMessage:
		case ESocketFailure::InvalidUtf8:
		case ESocketFailure::SubprotocolMismatch:
			FailProtocol(RealtimePrivate::AnyName, ToString(Failure));
			return;
		case ESocketFailure::None:
		case ESocketFailure::ConnectFailed:
			break;
		}
		if (Link->Phase != ELinkPhase::Ready)
		{
			const bool bNeverOpened = Failure == ESocketFailure::ConnectFailed;
			FailAttempt(RealtimePrivate::MakeError(
				bNeverOpened ? EErrorKind::Network : EErrorKind::Realtime, RealtimePrivate::ConnectName, bNeverOpened ? "connect_failed" : "socket_closed"));
			return;
		}
		const int Code = Link->Socket->GetCloseCode();
		const std::string Reason = Link->Socket->GetCloseReason();
		ReportClosed(Code, Reason);
		Link.reset();
		LoseLink("socket_closed", !(Code == RealtimePrivate::CloseIdle && Reason == RealtimePrivate::IdleReason));
	}

	void Realtime::LoseLink(const char* Reason, bool bReconnect)
	{
		const Error Lost = RealtimePrivate::MakeError(EErrorKind::Realtime, RealtimePrivate::AnyName, Reason);
		MarkScenesRecovering();
		LastError = Lost;
		if (!bReconnect)
		{
			ClearRequests(Lost, RealtimePrivate::MakeError(EErrorKind::UnknownOutcome, RealtimePrivate::InputName, Reason));
			CloseForGood(ERealtimeCloseReason::IdleTimeout, Lost, RealtimePrivate::CloseNormal, "idle");
			return;
		}
		bReconnecting = true;
		ScheduleReconnect();
		ClearRequests(Lost, RealtimePrivate::MakeError(EErrorKind::UnknownOutcome, RealtimePrivate::InputName, Reason));
	}

	void Realtime::FailAttempt(Error Problem)
	{
		DropLink(RealtimePrivate::CloseNormal, "connect failed");
		LastError = Problem;
		if (Problem.Kind == EErrorKind::Auth)
		{
			FailSignIn(std::move(Problem));
			return;
		}
		if (bReconnecting && Problem.Kind != EErrorKind::Cancelled)
		{
			ScheduleReconnect();
		}
		else
		{
			CloseReason = bWasConnected ? ERealtimeCloseReason::ConnectFailed : ERealtimeCloseReason::None;
			SetState(bWasConnected ? ERealtimeState::Closed : ERealtimeState::Idle, Problem.Reason.c_str());
		}
		FinishAttempt(TResult<RealtimeConnection>::Fail(std::move(Problem)));
	}

	void Realtime::ScheduleReconnect()
	{
		using namespace RealtimePrivate;
		if (ReconnectAttempt >= MaxReconnectAttempts)
		{
			const Error Problem = LastError;
			CloseForGood(ERealtimeCloseReason::ReconnectExhausted, Problem, CloseNormal, "gave up");
			return;
		}
		++ReconnectAttempt;
		const std::int64_t Doubled = (std::min)(std::int64_t{Options.ReconnectBaseMs} << (std::min)(ReconnectAttempt - 1, 5), MaxReconnectDelayMs);
		std::array<std::uint8_t, 4> Bytes{};
		std::uint64_t Share = 0;
		if (Context->GetRandom().Fill(Bytes.data(), Bytes.size()))
		{
			for (const std::uint8_t Byte : Bytes)
			{
				Share = (Share << 8) | Byte;
			}
		}
		const std::int64_t Jitter = static_cast<std::int64_t>((static_cast<std::uint64_t>(Doubled) * Share) >> 32);
		ReconnectDelayMs = (std::min)(MaxReconnectDelayMs, Doubled + Jitter);
		ReconnectAtMs = Now() + ReconnectDelayMs;
		SetState(ERealtimeState::Reconnecting, LastError.Reason.c_str());
	}

	void Realtime::FailSignIn(Error Problem)
	{
		bNeedsSignIn = true;
		CloseForGood(ERealtimeCloseReason::ReauthRequired, Problem, RealtimePrivate::CloseSignInFailed, "authentication failed");
	}

	void Realtime::FailProtocol(const char* OperationName, const char* Reason, EErrorKind Kind)
	{
		CloseForGood(ERealtimeCloseReason::Protocol, RealtimePrivate::MakeError(Kind, OperationName, Reason), RealtimePrivate::CloseProtocol, "protocol");
	}

	void Realtime::CloseForGood(ERealtimeCloseReason Reason, const Error& Problem, int CloseCode, const char* CloseText)
	{
		DropLink(CloseCode, CloseText);
		MarkScenesRecovering();
		bReconnecting = false;
		ReconnectAtMs.reset();
		CloseReason = Reason;
		if (Reason != ERealtimeCloseReason::Local)
		{
			LastError = Problem;
		}
		SetState(ERealtimeState::Closed, Problem.Reason.c_str());
		ClearRequests(Problem, Problem);
		FinishAttempt(TResult<RealtimeConnection>::Fail(Problem));
	}

	void Realtime::DropLink(int CloseCode, const char* CloseText)
	{
		if (!Link)
		{
			return;
		}
		const std::unique_ptr<LinkState> Dropped = std::move(Link);
		ReportClosed(CloseCode, CloseText);
		Dropped->Socket->Close(CloseCode, CloseText);
		ClosingSockets.push_back(ClosingSocket{std::move(Dropped->Socket), Now() + RealtimePrivate::LingerMs});
	}

	void Realtime::FinishAttempt(const TResult<RealtimeConnection>& Result)
	{
		bAttempting = false;
		std::vector<ConnectContinuation> Waiting;
		Waiting.swap(ConnectWaiters);
		for (const ConnectContinuation& Continue : Waiting)
		{
			Continue(Result);
		}
	}

	void Realtime::ClearRequests(const Error& Problem, const Error& InputProblem)
	{
		std::vector<Request> Dropped;
		Dropped.swap(Requests);
		for (auto& [Handle, Each] : Scenes)
		{
			Each.InFlight = 0;
		}
		for (const Request& Each : Dropped)
		{
			switch (Each.Kind)
			{
			case ERequestKind::Join:
				if (!Each.bJoinAgain)
				{
					Each.JoinDone(TResult<std::string>::Fail(Problem));
				}
				break;
			case ERequestKind::Leave:
				if (Each.LeaveDone)
				{
					Each.LeaveDone(VoidResult::Fail(Problem));
				}
				break;
			case ERequestKind::Input:
				if (Each.InputDone)
				{
					Each.InputDone(TResult<InputAck>::Fail(InputProblem));
				}
				break;
			}
		}
	}

	void Realtime::ExpireRequests(std::int64_t NowMs)
	{
		std::vector<std::string> Expired;
		for (const Request& Each : Requests)
		{
			if (Each.AnswerByMs.has_value() && NowMs >= *Each.AnswerByMs)
			{
				Expired.push_back(Each.Id);
			}
		}
		for (const std::string& Id : Expired)
		{
			const std::optional<Request> Done = TakeRequest(Id);
			if (!Done.has_value())
			{
				continue;
			}
			const Error Problem = RealtimePrivate::MakeError(EErrorKind::Timeout, RealtimePrivate::AnyName, "request_timeout");
			if (Done->bJoinAgain)
			{
				LoseScene(Done->Handle, Problem.Reason);
			}
			else if (Done->JoinDone)
			{
				Done->JoinDone(TResult<std::string>::Fail(Problem));
			}
			else if (Done->LeaveDone)
			{
				Done->LeaveDone(VoidResult::Fail(Problem));
			}
		}
	}

	// Scenes.

	Operation Realtime::JoinScene(std::string_view PluginId, std::string_view ModuleId, std::string_view SceneId, TCallback<std::string> Callback)
	{
		const TPending<std::string> Pending(Context, Life, std::move(Callback));
		const std::string Id = StartJoin(PluginId, ModuleId, SceneId,
			[this, Pending](const TResult<std::string>& Result)
			{
				Pending.Finish(Result);
				if (Result.IsOk())
				{
					// Until the game has the handle nobody else could give the scene back.
					Pending.OnAbort(
						[this, Alive = Life.Watch(), Handle = Result.GetValue()]()
						{
							if (!Alive.expired())
							{
								Leave(Handle);
							}
						});
				}
			});
		Pending.OnAbort(
			[this, Alive = Life.Watch(), Id]()
			{
				if (!Alive.expired())
				{
					if (Request* const Waiting = FindRequest(Id, ERequestKind::Join))
					{
						Waiting->bAbandoned = true;
					}
				}
			});
		return Pending.GetOperation();
	}

	std::string Realtime::StartJoin(std::string_view PluginId, std::string_view ModuleId, std::string_view SceneId, JoinContinuation Continue)
	{
		using RealtimePrivate::JoinName;
		using RealtimePrivate::MakeError;
		const auto Refuse = [this, &Continue](Error Problem)
		{
			Context->PostWork(Life, [Continue = std::move(Continue), Result = TResult<std::string>::Fail(std::move(Problem))]() { Continue(Result); });
			return std::string();
		};
		const std::string Id = NewUuid(Context->GetRandom());
		if (Id.empty())
		{
			return Refuse(MakeError(EErrorKind::Configuration, JoinName, "no_randomness"));
		}
		const std::string Text = EncodeJoinScene(Id, PluginId, ModuleId, SceneId);
		if (Text.empty())
		{
			return Refuse(MakeError(EErrorKind::Contract, JoinName, "invalid_argument"));
		}
		if (!CanSend())
		{
			return Refuse(NotReady(JoinName));
		}
		const std::string WantedScene = LowerAscii(SceneId);
		const auto IsSame = [&](const auto& Each) { return Each.PluginId == PluginId && Each.ModuleId == ModuleId && Each.SceneId == WantedScene; };
		const bool bJoined = std::any_of(Scenes.begin(), Scenes.end(), [&](const auto& Each) { return IsSame(Each.second); });
		const bool bJoining = std::any_of(Requests.begin(), Requests.end(),
			[&](const Request& Each) { return Each.Kind == ERequestKind::Join && !Each.bJoinAgain && IsSame(Each); });
		if (bJoined || bJoining)
		{
			return Refuse(MakeError(EErrorKind::State, JoinName, "already_joined"));
		}
		if (!Send(EFrameType::Join, Text))
		{
			return Refuse(MakeError(EErrorKind::Network, JoinName, "send_failed"));
		}
		Request Waiting;
		Waiting.Kind = ERequestKind::Join;
		Waiting.Id = Id;
		Waiting.PluginId = PluginId;
		Waiting.ModuleId = ModuleId;
		Waiting.SceneId = WantedScene;
		Waiting.AnswerByMs = Now() + RealtimePrivate::RequestTimeoutMs;
		Waiting.JoinDone = std::move(Continue);
		Requests.push_back(std::move(Waiting));
		return Id;
	}

	Operation Realtime::Leave(const std::string& Handle, VoidCallback Callback)
	{
		using RealtimePrivate::LeaveName;
		const TPending<Nothing> Pending(Context, Life, std::move(Callback));
		// The text may belong to the scene that is about to go.
		const std::string Known = Handle;
		Scene* const Target = FindScene(Known);
		const std::string ServerId = Target == nullptr ? std::string() : Target->ServerId;
		LostHandles.erase(Known);
		ForgetScene(Known, "left");
		if (ServerId.empty() || !CanSend())
		{
			Pending.Finish(VoidResult::Ok({}));
			return Pending.GetOperation();
		}
		Request Waiting;
		Waiting.Kind = ERequestKind::Leave;
		Waiting.Id = NewUuid(Context->GetRandom());
		if (!Send(EFrameType::Leave, EncodeLeave(Waiting.Id, ServerId)))
		{
			Pending.Finish(VoidResult::Fail(RealtimePrivate::MakeError(EErrorKind::Network, LeaveName, "send_failed")));
			return Pending.GetOperation();
		}
		Waiting.AnswerByMs = Now() + RealtimePrivate::RequestTimeoutMs;
		Waiting.LeaveDone = [Pending](const VoidResult& Result) { Pending.Finish(Result); };
		Requests.push_back(std::move(Waiting));
		return Pending.GetOperation();
	}

	bool Realtime::IsJoined(const std::string& Handle) const
	{
		const auto Found = Scenes.find(Handle);
		return Found != Scenes.end() && !Found->second.ServerId.empty() && CanSend();
	}

	// Inputs.

	VoidResult Realtime::SubmitInput(
		const std::string& Handle, std::string_view MessageType, std::int64_t SchemaVersion, const JsonValue& Payload, TCallback<InputAck> Callback)
	{
		using RealtimePrivate::InputName;
		using RealtimePrivate::MakeError;
		const auto Refuse = [](EErrorKind Kind, const char* Reason, bool bRetryable = false)
		{ return VoidResult::Fail(MakeError(Kind, InputName, Reason, bRetryable)); };
		Scene* const Target = FindScene(Handle);
		if (Target == nullptr)
		{
			return Refuse(EErrorKind::State, LostHandles.contains(Handle) ? "subscription_lost" : "unknown_subscription");
		}
		if (!CanSend())
		{
			return VoidResult::Fail(NotReady(InputName));
		}
		if (Target->ServerId.empty())
		{
			return Refuse(EErrorKind::Realtime, "subscription_recovering", true);
		}
		std::string PayloadText;
		if (!Payload.IsObject() || WriteJson(Payload, PayloadText) != EJsonProblem::None)
		{
			return Refuse(EErrorKind::Contract, "unsendable_payload");
		}
		if (PayloadText.size() > MaxPayloadBytes)
		{
			return Refuse(EErrorKind::Contract, "input_too_large");
		}
		InputFrame Input;
		Input.RequestId = NewUuid(Context->GetRandom());
		if (Input.RequestId.empty())
		{
			return Refuse(EErrorKind::Configuration, "no_randomness");
		}
		Input.PluginId = Target->PluginId;
		Input.ModuleId = Target->ModuleId;
		Input.MessageType = MessageType;
		Input.SchemaVersion = SchemaVersion;
		Input.SubscriptionId = Target->ServerId;
		Input.SessionEpoch = Connection.SessionEpoch;
		Input.InputSeq = Target->LastSeq + 1;
		Input.Payload = Payload;
		const std::string Text = EncodeInput(Input);
		if (Text.empty())
		{
			return Refuse(EErrorKind::Contract, "invalid_argument");
		}
		if (Target->InFlight >= Options.MaxPendingInputs)
		{
			return Refuse(EErrorKind::Backpressure, "input_window_full", true);
		}
		if (!Send(EFrameType::Input, Text))
		{
			return Refuse(EErrorKind::Network, "send_failed");
		}
		Target->LastSeq = Input.InputSeq;
		++Target->InFlight;
		Request Waiting;
		Waiting.Kind = ERequestKind::Input;
		Waiting.Id = Input.RequestId;
		Waiting.Handle = Target->Handle;
		Waiting.Seq = Input.InputSeq;
		Waiting.SentAtMs = Now();
		if (Callback)
		{
			Waiting.InputDone = [Pending = TPending<InputAck>(Context, Life, std::move(Callback))](const TResult<InputAck>& Result) { Pending.Finish(Result); };
		}
		Requests.push_back(std::move(Waiting));
		return VoidResult::Ok({});
	}

	Operation Realtime::SendInput(
		const std::string& Handle, std::string_view MessageType, std::int64_t SchemaVersion, const JsonValue& Payload, TCallback<InputAck> Callback)
	{
		const TPending<InputAck> Pending(Context, Life, std::move(Callback));
		const VoidResult Sent = SubmitInput(Handle, MessageType, SchemaVersion, Payload);
		if (Sent.IsOk())
		{
			Requests.back().InputDone = [Pending](const TResult<InputAck>& Result) { Pending.Finish(Result); };
		}
		else
		{
			Pending.Finish(TResult<InputAck>::Fail(Sent.GetError()));
		}
		return Pending.GetOperation();
	}

	// Scenes that must be joined again.

	void Realtime::MarkScenesRecovering()
	{
		HandleByServerId.clear();
		for (auto& [Handle, Each] : Scenes)
		{
			ResetScene(Each);
		}
	}

	void Realtime::ResetScene(Scene& Target)
	{
		Target.ServerId.clear();
		Target.LastSeq = 0;
		Target.InFlight = 0;
		Target.Fences.clear();
	}

	void Realtime::Resync(const std::string& Handle)
	{
		Scene* const Target = FindScene(Handle);
		if (Target == nullptr || Target->ServerId.empty() || !CanSend())
		{
			return;
		}
		if (Target->bResyncUsed)
		{
			LoseScene(Handle, "resync_exhausted");
			return;
		}
		Target->bResyncUsed = true;
		JoinAgain(Handle);
	}

	void Realtime::JoinAgain(const std::string& Handle)
	{
		SettleInputs(Handle, "resync");
		Scene* const Target = FindScene(Handle);
		if (Target == nullptr)
		{
			return;
		}
		HandleByServerId.erase(Target->ServerId);
		ResetScene(*Target);
		Request Waiting;
		Waiting.Kind = ERequestKind::Join;
		Waiting.Id = NewUuid(Context->GetRandom());
		Waiting.Handle = Handle;
		Waiting.bJoinAgain = true;
		Waiting.PluginId = Target->PluginId;
		Waiting.ModuleId = Target->ModuleId;
		Waiting.SceneId = Target->SceneId;
		Waiting.AnswerByMs = Now() + RealtimePrivate::RequestTimeoutMs;
		if (!Send(EFrameType::Join, EncodeJoinScene(Waiting.Id, Waiting.PluginId, Waiting.ModuleId, Waiting.SceneId)))
		{
			LoseScene(Handle, "send_failed");
			return;
		}
		Requests.push_back(std::move(Waiting));
	}

	void Realtime::SettleInputs(const std::string& Handle, const char* Reason)
	{
		if (Scene* const Target = FindScene(Handle))
		{
			Target->InFlight = 0;
		}
		std::vector<Request> Settled;
		for (auto Each = Requests.begin(); Each != Requests.end();)
		{
			if (Each->Kind == ERequestKind::Input && Each->Handle == Handle)
			{
				Settled.push_back(std::move(*Each));
				Each = Requests.erase(Each);
			}
			else
			{
				++Each;
			}
		}
		for (const Request& Each : Settled)
		{
			if (Each.InputDone)
			{
				Each.InputDone(TResult<InputAck>::Fail(RealtimePrivate::MakeError(EErrorKind::UnknownOutcome, RealtimePrivate::InputName, Reason)));
			}
		}
	}

	void Realtime::LoseScene(const std::string& Handle, const std::string& Reason)
	{
		if (FindScene(Handle) == nullptr)
		{
			return;
		}
		const SceneLoss Loss{Handle, Reason};
		ForgetScene(Loss.Handle, Loss.Reason.c_str());
		if (LostHandles.size() >= RealtimePrivate::MaxLostHandles)
		{
			LostHandles.clear();
		}
		LostHandles.insert(Loss.Handle);
		TellSceneLost(Loss);
		OnSceneLost.Emit(*Context, Life, Loss);
	}

	void Realtime::TellSceneLost(const SceneLoss& Loss)
	{
		for (const std::vector<IRealtimeObserver*> Listening = Observers; IRealtimeObserver* const Observer : Listening)
		{
			Observer->HandleSceneLost(Loss);
		}
	}

	void Realtime::ForgetScene(const std::string& Handle, const char* InputReason)
	{
		SettleInputs(Handle, InputReason);
		const auto Found = Scenes.find(Handle);
		if (Found != Scenes.end())
		{
			HandleByServerId.erase(Found->second.ServerId);
			Scenes.erase(Found);
		}
	}

	// Helpers.

	bool Realtime::Send(EFrameType Type, const std::string& Text)
	{
		if (Text.empty() || !Link || !Link->Socket->SendText(Text))
		{
			return false;
		}
		Meter.CountSent(Text.size());
		ReportFrame(EDiagnosticKind::FrameSent, Type, Text.size());
		return true;
	}

	void Realtime::SendLeave(const std::string& ServerId)
	{
		Send(EFrameType::Leave, EncodeLeave(NewUuid(Context->GetRandom()), ServerId));
	}

	void Realtime::SetState(ERealtimeState Next, const char* Reason)
	{
		if (State == Next)
		{
			return;
		}
		if (Context->HasDiagnosticListener())
		{
			DiagnosticEvent Event;
			Event.Kind = EDiagnosticKind::RealtimeState;
			Event.From = State;
			Event.To = Next;
			Event.Reason = Reason;
			Context->Report(std::move(Event));
		}
		State = Next;
		SilentByMs.reset();
		OnStateChanged.Emit(*Context, Life, Next);
	}

	void Realtime::ReportFrame(EDiagnosticKind Kind, EFrameType Type, std::size_t Bytes)
	{
		if (Context->HasDiagnosticListener())
		{
			DiagnosticEvent Event;
			Event.Kind = Kind;
			Event.Frame = Type;
			Event.Bytes = Bytes;
			Context->Report(std::move(Event));
		}
	}

	void Realtime::ReportClosed(int CloseCode, std::string Reason)
	{
		if (Context->HasDiagnosticListener())
		{
			DiagnosticEvent Event;
			Event.Kind = EDiagnosticKind::RealtimeClosed;
			Event.CloseCode = CloseCode;
			if (Detail::IsHarmlessText(Reason, 64))
			{
				Event.Reason = std::move(Reason);
			}
			Context->Report(std::move(Event));
		}
	}

	void Realtime::HandleSessionChanged()
	{
		if (ScopePlayer.empty())
		{
			return;
		}
		const ESessionStatus Status = PlayerSession.GetStatus();
		if (PlayerSession.GetPlayer().Id != ScopePlayer || Status == ESessionStatus::SignedOut || Status == ESessionStatus::Banned)
		{
			Disconnect();
		}
	}

	void Realtime::AddObserver(IRealtimeObserver& Observer)
	{
		if (std::find(Observers.begin(), Observers.end(), &Observer) == Observers.end())
		{
			Observers.push_back(&Observer);
		}
	}

	void Realtime::RemoveObserver(IRealtimeObserver& Observer)
	{
		std::erase(Observers, &Observer);
	}

	Realtime::Request* Realtime::FindRequest(const std::string& Id, ERequestKind Kind)
	{
		const auto Found = std::find_if(Requests.begin(), Requests.end(), [&](const Request& Each) { return Each.Kind == Kind && Each.Id == Id; });
		return Found == Requests.end() ? nullptr : &*Found;
	}

	std::optional<Realtime::Request> Realtime::TakeRequest(const std::string& Id)
	{
		const auto Found = std::find_if(Requests.begin(), Requests.end(), [&](const Request& Each) { return Each.Id == Id; });
		if (Found == Requests.end())
		{
			return std::nullopt;
		}
		std::optional<Request> Taken(std::move(*Found));
		Requests.erase(Found);
		return Taken;
	}

	Realtime::Scene* Realtime::FindScene(const std::string& Handle)
	{
		const auto Found = Scenes.find(Handle);
		return Found == Scenes.end() ? nullptr : &Found->second;
	}

	Error Realtime::NotReady(const char* OperationName)
	{
		return RealtimePrivate::MakeError(EErrorKind::Realtime, OperationName, "connection_not_ready", true);
	}
}
