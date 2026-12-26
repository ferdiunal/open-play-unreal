#pragma once

#include "OpenPlayCore/Export.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace OpenPlay
{
	/** Broad category of a failure. */
	enum class EErrorKind : std::uint8_t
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
		/** A command may or may not have been carried out; look it up or send it again with the same key. */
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
	enum class EErrorCode : std::uint8_t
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
		/** The plugin or module behind a realtime scene is not enabled for this environment. */
		SceneTargetUnavailable,
		/** The server sent a code this SDK version does not know. */
		Unknown,
	};

	/** Name of a kind, for example `HTTP`. */
	OPENPLAYCORE_API const char* ToString(EErrorKind Kind);

	/** Name of a code, for example `UNPROCESSABLE`. */
	OPENPLAYCORE_API const char* ToString(EErrorCode Code);

	/** Reads the wire text of an error code; unknown text gives `Unknown`. */
	OPENPLAYCORE_API EErrorCode ErrorCodeFromWire(std::string_view Text);

	/** Why an operation failed. Holds no token, no request body and no player data. */
	struct OPENPLAYCORE_API Error
	{
		EErrorKind Kind = EErrorKind::None;
		EErrorCode Code = EErrorCode::None;
		/** HTTP status, or 0 when no answer arrived. */
		int Status = 0;
		/** Whether trying again later can help. */
		bool bRetryable = false;
		/** Short machine text, for example `room_full`; may be empty. */
		std::string Reason;
		/** Request id for a support request; may be empty. */
		std::string RequestId;
		/** Name of the SDK operation that failed. */
		std::string Operation;
		/** How many HTTP attempts were made. */
		int Attempts = 0;
		/** For `UnknownOutcome`: the key to look the command up with, or to send it again with. */
		std::string IdempotencyKey;

		/** An error that was found on this side. */
		static Error Local(EErrorKind InKind, std::string_view InOperation, std::string_view InReason);

		/** True when there is a failure at all. */
		bool IsError() const { return Kind != EErrorKind::None; }

		/** True when the account is banned. */
		bool IsBanned() const { return Code == EErrorCode::AccountBanned; }

		/** True when the server limited the rate of the calls. */
		bool IsRateLimited() const { return Code == EErrorCode::RateLimited || Status == 429; }

		/** True when the stored version did not match the expected one. */
		bool IsConflict() const { return Code == EErrorCode::Conflict; }

		/** True when a rule of the server refused the command with exactly this reason. */
		bool IsRejection(std::string_view InReason) const { return Code == EErrorCode::Unprocessable && Reason == InReason; }

		/** One line that is safe to log. */
		std::string Describe() const;
	};
}
