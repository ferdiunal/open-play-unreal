#pragma once

#include "OpenPlayCore/Config.h"
#include "OpenPlayCore/Event.h"
#include "OpenPlayCore/LinkMeter.h"
#include "OpenPlayCore/RealtimeFrames.h"
#include "OpenPlayCore/RealtimeSocket.h"
#include "OpenPlayCore/Session.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace OpenPlay
{
	/** What a new connection says about itself. */
	struct RealtimeConnection
	{
		std::string PlayerId;
		/** Grows with every connection of the player. */
		std::int64_t SessionEpoch = 0;
	};

	/** State that somebody published into a joined scene. */
	struct RealtimeSnapshot
	{
		/** The handle `JoinScene` gave. */
		std::string Handle;
		/** Who published; for the relay the id of the player. */
		std::string ResourceId;
		std::string MessageType;
		std::int64_t SchemaVersion = 0;
		std::int64_t StreamEpoch = 0;
		std::int64_t Revision = 0;
		/** Always an object. */
		JsonValue Payload;
	};

	/** A scene that could not be kept. */
	struct SceneLoss
	{
		std::string Handle;
		/** For example `resync_exhausted`, `permission_denied` or `request_timeout`. */
		std::string Reason;
	};

	/** The server's answer to an input. */
	struct InputAck
	{
		EAckStatus Status = EAckStatus::Applied;
		std::int64_t InputSeq = 0;
		std::optional<std::int64_t> Revision;
	};

	/** For the SDK: hears what happens in the joined scenes before the game does. */
	class OPENPLAYCORE_API IRealtimeObserver
	{
	public:
		virtual ~IRealtimeObserver();
		virtual void HandleSnapshot(const RealtimeSnapshot& Snapshot) = 0;
		virtual void HandleSceneLost(const SceneLoss& Loss) = 0;
	};

	/**
	 * One WebSocket to Open Play: scenes that are joined on it, inputs that are sent, state that comes in.
	 *
	 * Connecting asks for a ticket that works once, opens the socket and signs in with the ticket. A line that breaks is
	 * made again by itself, with growing pauses, up to eight times; every scene is joined again and keeps its handle. A
	 * line that stays silent for ten seconds after a ping counts as broken. An input that was under way when the line
	 * broke ends with `UnknownOutcome` and is never sent again.
	 *
	 * When the player signs out, is banned or changes, the connection is closed.
	 */
	class OPENPLAYCORE_API Realtime
	{
	public:
		/** Largest payload of an input in bytes of JSON. */
		static constexpr std::size_t MaxPayloadBytes = 4096;

		/** The session must outlive this object. `InOrigin` is the result of `DeriveOrigin` or `NormalizeOrigin`. */
		Realtime(std::shared_ptr<Runtime> InRuntime, Session& InPlayerSession, std::string InOrigin, const RealtimeOptions& InOptions, SocketFactory InMakeSocket);
		~Realtime();
		Realtime(const Realtime&) = delete;
		Realtime& operator=(const Realtime&) = delete;

		TEvent<ERealtimeState> OnStateChanged;
		/** New state in a joined scene. Older and repeated state is already filtered out. */
		TEvent<RealtimeSnapshot> OnSnapshot;
		/** A scene could not be kept; its handle is of no use any more. */
		TEvent<SceneLoss> OnSceneLost;

		/** Connects. While a connection is being made all callers get its result; when there is one, this succeeds. */
		Operation Connect(TCallback<RealtimeConnection> Callback);

		/** Closes the connection and forgets every scene. Whatever waits ends with `Cancelled`. */
		void Disconnect();

		/**
		 * Joins a scene of a module; the value is its handle, which stays the same when the line is made again.
		 * Cancelling gives the scene back.
		 */
		Operation JoinScene(std::string_view PluginId, std::string_view ModuleId, std::string_view SceneId, TCallback<std::string> Callback);

		/** Leaves a scene. A handle that is not known, and a scene of a broken line, count as left. */
		Operation Leave(const std::string& Handle, VoidCallback Callback = nullptr);

		/** True while the scene can be used right now. */
		bool IsJoined(const std::string& Handle) const;

		/**
		 * Sends an input at once. The result says whether it was sent; the callback, which may be empty, gets the
		 * server's answer and is only called for an input that was sent.
		 */
		VoidResult SubmitInput(
			const std::string& Handle, std::string_view MessageType, std::int64_t SchemaVersion, const JsonValue& Payload, TCallback<InputAck> Callback = nullptr);

		/** Like `SubmitInput`, but the callback gets every outcome. */
		Operation SendInput(const std::string& Handle, std::string_view MessageType, std::int64_t SchemaVersion, const JsonValue& Payload, TCallback<InputAck> Callback);

		ERealtimeState GetState() const { return State; }
		bool IsReady() const { return State == ERealtimeState::Ready; }
		ERealtimeCloseReason GetCloseReason() const { return CloseReason; }
		/** True when the server refused the session: sign in again before connecting. */
		bool NeedsSignIn() const { return bNeedsSignIn; }
		/** The latest problem; its kind is `None` when there was none. */
		const Error& GetLastError() const { return LastError; }
		/** The player of the connection; empty before the first one. */
		const std::string& GetPlayerId() const { return Connection.PlayerId; }
		std::int64_t GetSessionEpoch() const { return Connection.SessionEpoch; }
		/** The reconnect attempt that is waiting or running; 0 while connected. */
		int GetReconnectAttempt() const { return ReconnectAttempt; }
		std::int64_t GetReconnectDelayMs() const { return ReconnectDelayMs; }
		/** Correct messages this client had no use for. */
		std::int64_t GetIgnoredFrameCount() const { return IgnoredFrames; }
		/** How good the line to Open Play is. The round trips are measured on answers, nothing extra is sent. */
		const LinkMeter& GetLinkMeter() const { return Meter; }

		/** For the SDK: moves the connection on. */
		void Tick(std::int64_t NowMs);

		/** For the SDK: outcomes that are handed on while a tick runs, or as work; never from inside the call. */
		using ConnectContinuation = std::function<void(const TResult<RealtimeConnection>&)>;
		using JoinContinuation = std::function<void(const TResult<std::string>&)>;
		void StartConnect(ConnectContinuation Continue);
		/** Returns the id of the request, or an empty text when the join was refused. */
		std::string StartJoin(std::string_view PluginId, std::string_view ModuleId, std::string_view SceneId, JoinContinuation Continue);
		/** For the SDK: an observer must remove itself before it goes away. */
		void AddObserver(IRealtimeObserver& Observer);
		void RemoveObserver(IRealtimeObserver& Observer);
		TWeakObject<Realtime> GetWeak() { return TWeakObject<Realtime>(this, Life); }

	private:
		enum class ELinkPhase : std::uint8_t
		{
			Connecting,
			Authenticating,
			Ready,
		};
		struct LinkState
		{
			std::uint64_t Serial = 0;
			std::unique_ptr<IRealtimeSocket> Socket;
			std::string Ticket;
			ELinkPhase Phase = ELinkPhase::Connecting;
			std::int64_t StartedAtMs = 0;
			std::int64_t SignInByMs = 0;
		};
		struct ClosingSocket
		{
			std::unique_ptr<IRealtimeSocket> Socket;
			std::int64_t DropAtMs = 0;
		};
		struct Scene
		{
			std::string Handle;
			std::string PluginId;
			std::string ModuleId;
			std::string SceneId;
			/** The server's number of the current join; empty while the scene is being joined again. */
			std::string ServerId;
			std::int64_t LastSeq = 0;
			int InFlight = 0;
			bool bResyncUsed = false;
			/** The newest epoch and revision of every sender. */
			std::map<std::string, std::pair<std::int64_t, std::int64_t>> Fences;
		};
		enum class ERequestKind : std::uint8_t
		{
			Join,
			Leave,
			Input,
		};
		struct Request
		{
			ERequestKind Kind = ERequestKind::Join;
			std::string Id;
			/** The scene of an input or of a repeated join. */
			std::string Handle;
			bool bJoinAgain = false;
			/** Nobody waits for this join any more: give the scene back. */
			bool bAbandoned = false;
			std::string PluginId;
			std::string ModuleId;
			std::string SceneId;
			std::int64_t Seq = 0;
			std::int64_t SentAtMs = 0;
			std::optional<std::int64_t> AnswerByMs;
			JoinContinuation JoinDone;
			std::function<void(const VoidResult&)> LeaveDone;
			std::function<void(const TResult<InputAck>&)> InputDone;
		};

		std::int64_t Now() const { return Context->GetClock().MonotonicMs(); }

		void StartAttempt();
		void OpenLink(const TResult<ApiAnswer>& Answer);
		bool IsCurrent(std::uint64_t Serial) const { return Link && Link->Serial == Serial; }
		void ServiceLink(std::int64_t NowMs);
		void Authenticate(std::int64_t NowMs);
		void HandleText(const std::string& Text);
		void HandleReady(const ServerFrame& Frame);
		void HandleJoined(const ServerFrame& Frame);
		void HandleLeft(const ServerFrame& Frame);
		void HandleAck(const ServerFrame& Frame);
		void HandleSnapshot(ServerFrame Frame);
		void HandlePong(const ServerFrame& Frame);
		void HandleError(const ServerFrame& Frame);

		void HandleClosed();
		void LoseLink(const char* Reason, bool bReconnect);
		void FailAttempt(Error Problem);
		void ScheduleReconnect();
		void FailSignIn(Error Problem);
		void FailProtocol(const char* OperationName, const char* Reason, EErrorKind Kind = EErrorKind::Realtime);
		void CloseForGood(ERealtimeCloseReason Reason, const Error& Problem, int CloseCode, const char* CloseText);
		void DropLink(int CloseCode, const char* CloseText);
		void FinishAttempt(const TResult<RealtimeConnection>& Result);
		void ClearRequests(const Error& Problem, const Error& InputProblem);
		void ExpireRequests(std::int64_t NowMs);

		void MarkScenesRecovering();
		void ResetScene(Scene& Target);
		void Resync(const std::string& Handle);
		void JoinAgain(const std::string& Handle);
		void SettleInputs(const std::string& Handle, const char* Reason);
		void LoseScene(const std::string& Handle, const std::string& Reason);
		void TellSceneLost(const SceneLoss& Loss);
		void ForgetScene(const std::string& Handle, const char* InputReason);

		bool CanSend() const { return State == ERealtimeState::Ready && Link && Link->Phase == ELinkPhase::Ready; }
		bool Send(EFrameType Type, const std::string& Text);
		void SendLeave(const std::string& ServerId);
		void SetState(ERealtimeState Next, const char* Reason);
		void ReportFrame(EDiagnosticKind Kind, EFrameType Type, std::size_t Bytes);
		void ReportClosed(int CloseCode, std::string Reason);
		void HandleSessionChanged();
		Request* FindRequest(const std::string& Id, ERequestKind Kind);
		std::optional<Request> TakeRequest(const std::string& Id);
		Scene* FindScene(const std::string& Handle);
		static Error NotReady(const char* OperationName);

		std::shared_ptr<Runtime> Context;
		Session& PlayerSession;
		std::string Origin;
		std::string Url;
		RealtimeOptions Options;
		SocketFactory MakeSocket;

		ERealtimeState State = ERealtimeState::Idle;
		ERealtimeCloseReason CloseReason = ERealtimeCloseReason::None;
		bool bNeedsSignIn = false;
		Error LastError;
		RealtimeConnection Connection;
		int ReconnectAttempt = 0;
		std::int64_t ReconnectDelayMs = 0;
		std::int64_t IgnoredFrames = 0;
		LinkMeter Meter;

		std::unique_ptr<LinkState> Link;
		std::vector<ClosingSocket> ClosingSockets;
		std::uint64_t LastLink = 0;
		std::map<std::string, Scene> Scenes;
		std::map<std::string, std::string> HandleByServerId;
		std::set<std::string> LostHandles;
		std::vector<Request> Requests;
		std::vector<IRealtimeObserver*> Observers;

		/** The player the connection was made for; empty when none is wanted. */
		std::string ScopePlayer;
		bool bAttempting = false;
		std::uint64_t AttemptSerial = 0;
		std::vector<ConnectContinuation> ConnectWaiters;
		bool bReconnecting = false;
		bool bWasConnected = false;
		std::optional<std::int64_t> ReconnectAtMs;
		std::int64_t NextPingMs = 0;
		std::string PingNonce;
		std::int64_t PingSentAtMs = 0;
		/** Set by a ping, cleared by every message. */
		std::optional<std::int64_t> SilentByMs;
		LifeToken Life;
	};
}
