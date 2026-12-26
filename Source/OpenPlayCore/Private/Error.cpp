#include "OpenPlayCore/Error.h"

namespace OpenPlay
{
	namespace ErrorPrivate
	{
		struct CodeName
		{
			EErrorCode Code;
			const char* Wire;
			const char* Name;
		};

		// The only place where the wire text of an error code is written down.
		static constexpr CodeName CodeNames[] = {
			{EErrorCode::Unauthorized, "unauthorized", "UNAUTHORIZED"},
			{EErrorCode::Forbidden, "forbidden", "FORBIDDEN"},
			{EErrorCode::ModuleDisabled, "module_disabled", "MODULE_DISABLED"},
			{EErrorCode::NotFound, "not_found", "NOT_FOUND"},
			{EErrorCode::InvalidArgument, "invalid_argument", "INVALID_ARGUMENT"},
			{EErrorCode::Conflict, "conflict", "CONFLICT"},
			{EErrorCode::IdempotencyInFlight, "idempotency_in_flight", "IDEMPOTENCY_IN_FLIGHT"},
			{EErrorCode::IdempotencyMismatch, "idempotency_mismatch", "IDEMPOTENCY_MISMATCH"},
			{EErrorCode::Unprocessable, "unprocessable", "UNPROCESSABLE"},
			{EErrorCode::IdempotencyExpired, "idempotency_expired", "IDEMPOTENCY_EXPIRED"},
			{EErrorCode::RateLimited, "rate_limited", "RATE_LIMITED"},
			{EErrorCode::TenantUnavailable, "tenant_unavailable", "TENANT_UNAVAILABLE"},
			{EErrorCode::Internal, "internal", "INTERNAL"},
			{EErrorCode::AccountBanned, "account_banned", "ACCOUNT_BANNED"},
			{EErrorCode::SceneTargetUnavailable, "scene_target_unavailable", "SCENE_TARGET_UNAVAILABLE"},
		};
	}

	const char* ToString(EErrorKind Kind)
	{
		switch (Kind)
		{
		case EErrorKind::None:
			return "NONE";
		case EErrorKind::Network:
			return "NETWORK";
		case EErrorKind::Timeout:
			return "TIMEOUT";
		case EErrorKind::Cancelled:
			return "CANCELLED";
		case EErrorKind::Http:
			return "HTTP";
		case EErrorKind::Auth:
			return "AUTH";
		case EErrorKind::Contract:
			return "CONTRACT";
		case EErrorKind::Configuration:
			return "CONFIGURATION";
		case EErrorKind::UnknownOutcome:
			return "UNKNOWN_OUTCOME";
		case EErrorKind::Ticket:
			return "TICKET";
		case EErrorKind::State:
			return "STATE";
		case EErrorKind::Backpressure:
			return "BACKPRESSURE";
		case EErrorKind::Realtime:
			return "REALTIME";
		}
		return "";
	}

	const char* ToString(EErrorCode Code)
	{
		for (const ErrorPrivate::CodeName& Entry : ErrorPrivate::CodeNames)
		{
			if (Entry.Code == Code)
			{
				return Entry.Name;
			}
		}
		return Code == EErrorCode::None ? "NONE" : "UNKNOWN";
	}

	EErrorCode ErrorCodeFromWire(std::string_view Text)
	{
		for (const ErrorPrivate::CodeName& Entry : ErrorPrivate::CodeNames)
		{
			if (Text == Entry.Wire)
			{
				return Entry.Code;
			}
		}
		return EErrorCode::Unknown;
	}

	Error Error::Local(EErrorKind InKind, std::string_view InOperation, std::string_view InReason)
	{
		Error Problem;
		Problem.Kind = InKind;
		Problem.Operation = InOperation;
		Problem.Reason = InReason;
		return Problem;
	}

	std::string Error::Describe() const
	{
		std::string Line = "kind=";
		Line += ToString(Kind);
		if (Status != 0)
		{
			Line += " status=" + std::to_string(Status);
		}
		if (Code != EErrorCode::None)
		{
			Line += " code=";
			Line += ToString(Code);
		}
		if (!Reason.empty())
		{
			Line += " reason=" + Reason;
		}
		if (!Operation.empty())
		{
			Line += " operation=" + Operation;
		}
		if (!RequestId.empty())
		{
			Line += " request_id=" + RequestId;
		}
		return Line;
	}
}
