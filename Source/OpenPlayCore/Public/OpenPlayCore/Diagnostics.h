#pragma once

#include "OpenPlayCore/Error.h"
#include "OpenPlayCore/RealtimeTypes.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace OpenPlay
{
	/** What a diagnostic event is about. */
	enum class EDiagnosticKind : std::uint8_t
	{
		/** An HTTP request has ended. */
		Request,
		/** A request will be sent again after a pause. */
		Retry,
		/** The server says that a call will go away. Reported once for each call. */
		Deprecated,
		/** The realtime connection changed its state. */
		RealtimeState,
		FrameSent,
		FrameReceived,
		/** A realtime socket was closed. */
		RealtimeClosed,
	};

	/** Name of a kind on the wire of a log, for example `frame_sent`. */
	OPENPLAYCORE_API const char* ToString(EDiagnosticKind Kind);

	/**
	 * One thing the SDK did. Made for a debug window or a log: it never holds a token, a body, a password, an id of a
	 * player, a room or a scene, or the query of an address.
	 */
	struct OPENPLAYCORE_API DiagnosticEvent
	{
		EDiagnosticKind Kind = EDiagnosticKind::Request;
		/** Method and path, with every id replaced by `{id}`. */
		std::string Operation;
		/** HTTP status, or 0 when nothing came back. */
		int Status = 0;
		/** How long the request took; for a retry, how long the pause is. */
		std::int64_t DurationMs = 0;
		/** 1 for the first try; for a retry, the number of the try that follows. */
		int Attempt = 0;
		EErrorKind ErrorKind = EErrorKind::None;
		EErrorCode Code = EErrorCode::None;
		EFrameType Frame = EFrameType::Unknown;
		/** Size of a frame. */
		std::size_t Bytes = 0;
		ERealtimeState From = ERealtimeState::Idle;
		ERealtimeState To = ERealtimeState::Idle;
		/** Short machine text; may be empty. */
		std::string Reason;
		int CloseCode = 0;

		/** One line that is safe to log. */
		std::string Describe() const;
	};

	/** Receives every diagnostic event. */
	using DiagnosticListener = std::function<void(const DiagnosticEvent&)>;

	/** Method and path without the query, with every id replaced by `{id}`. */
	OPENPLAYCORE_API std::string DiagnosticOperation(std::string_view Method, std::string_view Path);
}
