#include "OpenPlayCore/Diagnostics.h"

#include "OpenPlayCore/Ids.h"

namespace OpenPlay
{
	const char* ToString(ERealtimeState State)
	{
		switch (State)
		{
		case ERealtimeState::Idle:
			return "IDLE";
		case ERealtimeState::Connecting:
			return "CONNECTING";
		case ERealtimeState::Ready:
			return "READY";
		case ERealtimeState::Reconnecting:
			return "RECONNECTING";
		case ERealtimeState::Closed:
			return "CLOSED";
		}
		return "";
	}

	const char* ToString(ERealtimeCloseReason Reason)
	{
		switch (Reason)
		{
		case ERealtimeCloseReason::None:
			return "NONE";
		case ERealtimeCloseReason::Local:
			return "LOCAL";
		case ERealtimeCloseReason::ReauthRequired:
			return "REAUTH_REQUIRED";
		case ERealtimeCloseReason::Protocol:
			return "PROTOCOL";
		case ERealtimeCloseReason::IdleTimeout:
			return "IDLE_TIMEOUT";
		case ERealtimeCloseReason::ReconnectExhausted:
			return "RECONNECT_EXHAUSTED";
		case ERealtimeCloseReason::ConnectFailed:
			return "CONNECT_FAILED";
		}
		return "";
	}

	const char* ToString(EFrameType Type)
	{
		switch (Type)
		{
		case EFrameType::Unknown:
			return "Unknown";
		case EFrameType::Authenticate:
			return "Authenticate";
		case EFrameType::Join:
			return "Join";
		case EFrameType::Leave:
			return "Leave";
		case EFrameType::Input:
			return "Input";
		case EFrameType::Ping:
			return "Ping";
		case EFrameType::Ready:
			return "Ready";
		case EFrameType::Joined:
			return "Joined";
		case EFrameType::Left:
			return "Left";
		case EFrameType::Ack:
			return "Ack";
		case EFrameType::Snapshot:
			return "Snapshot";
		case EFrameType::Pong:
			return "Pong";
		case EFrameType::Error:
			return "Error";
		case EFrameType::CommandResult:
			return "CommandResult";
		case EFrameType::DurableRecovery:
			return "DurableRecovery";
		case EFrameType::DurableEvent:
			return "DurableEvent";
		}
		return "";
	}

	const char* ToString(EDiagnosticKind Kind)
	{
		switch (Kind)
		{
		case EDiagnosticKind::Request:
			return "request";
		case EDiagnosticKind::Retry:
			return "retry";
		case EDiagnosticKind::Deprecated:
			return "deprecated";
		case EDiagnosticKind::RealtimeState:
			return "realtime_state";
		case EDiagnosticKind::FrameSent:
			return "frame_sent";
		case EDiagnosticKind::FrameReceived:
			return "frame_received";
		case EDiagnosticKind::RealtimeClosed:
			return "realtime_closed";
		}
		return "";
	}

	std::string DiagnosticEvent::Describe() const
	{
		std::string Line = ToString(Kind);
		const auto Add = [&Line](const char* Name, const std::string& Value)
		{
			if (!Value.empty())
			{
				Line += " ";
				Line += Name;
				Line += "=" + Value;
			}
		};
		switch (Kind)
		{
		case EDiagnosticKind::Request:
		case EDiagnosticKind::Retry:
		case EDiagnosticKind::Deprecated:
			Add("operation", Operation);
			Add("status", Status != 0 ? std::to_string(Status) : std::string{});
			Add("duration_ms", Kind == EDiagnosticKind::Deprecated ? std::string{} : std::to_string(DurationMs));
			Add("attempt", Attempt != 0 ? std::to_string(Attempt) : std::string{});
			Add("error", ErrorKind != EErrorKind::None ? ToString(ErrorKind) : "");
			Add("code", Code != EErrorCode::None ? ToString(Code) : "");
			break;
		case EDiagnosticKind::RealtimeState:
			Add("from", ToString(From));
			Add("to", ToString(To));
			break;
		case EDiagnosticKind::FrameSent:
		case EDiagnosticKind::FrameReceived:
			Add("frame", ToString(Frame));
			Add("bytes", std::to_string(Bytes));
			break;
		case EDiagnosticKind::RealtimeClosed:
			Add("close_code", std::to_string(CloseCode));
			break;
		}
		Add("reason", Reason);
		return Line;
	}

	namespace DiagnosticsPrivate
	{
		/** Longest word of a route. */
		static constexpr std::size_t MaxWordLength = 24;

		/** True for a word of a route or a message id. Ids, codes and tokens start with a digit, have capitals or are long. */
		static bool IsRouteWord(std::string_view Segment)
		{
			if (Segment.empty())
			{
				return true;
			}
			if (IsUuid(Segment))
			{
				return false;
			}
			std::size_t Length = 0;
			for (const char Letter : Segment)
			{
				if (Letter == '.' || Letter == '_' || Letter == '-')
				{
					if (Length == 0)
					{
						return false;
					}
					Length = 0;
					continue;
				}
				const bool bDigit = Letter >= '0' && Letter <= '9';
				if (!(Letter >= 'a' && Letter <= 'z') && !(bDigit && Length > 0))
				{
					return false;
				}
				if (++Length > MaxWordLength)
				{
					return false;
				}
			}
			return Length > 0;
		}
	}

	std::string DiagnosticOperation(std::string_view Method, std::string_view Path)
	{
		std::string Label(Method);
		Label += " ";
		std::string_view Rest = Path.substr(0, Path.find('?'));
		while (!Rest.empty())
		{
			const std::size_t Slash = Rest.find('/');
			const std::string_view Segment = Rest.substr(0, Slash);
			Label += DiagnosticsPrivate::IsRouteWord(Segment) ? Segment : std::string_view("{id}");
			if (Slash == std::string_view::npos)
			{
				break;
			}
			Label += "/";
			Rest.remove_prefix(Slash + 1);
		}
		return Label;
	}
}
