#pragma once

#include "OpenPlayCore/Clock.h"
#include "OpenPlayCore/Export.h"

#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace OpenPlay
{
	/** Why a ticket is not accepted. */
	enum class ETicketFailure : std::uint8_t
	{
		None,
		Malformed,
		/** It was not made with the secret of this match. */
		BadMac,
		BadVersion,
		WrongEnvironment,
		WrongServer,
		WrongSession,
		Expired,
		/** It was used before. */
		Replayed,
	};

	/** Machine text of a failure, for example `wrong_server`; empty for none. */
	OPENPLAYCORE_API const char* ToString(ETicketFailure Failure);

	/** What a ticket says. */
	struct TicketClaims
	{
		std::string EnvironmentId;
		std::string SessionId;
		std::string PlayerId;
		std::string ServerId;
		std::string Team;
		std::string Nonce;
		std::int64_t ExpiresAtMs = 0;
	};

	/** The outcome of checking a ticket. The claims are only set when it is good. */
	struct TicketVerdict
	{
		ETicketFailure Failure = ETicketFailure::None;
		TicketClaims Claims;

		bool IsOk() const { return Failure == ETicketFailure::None; }
	};

	/** What a ticket must be for. An empty environment is not compared. */
	struct TicketExpectation
	{
		std::string EnvironmentId;
		std::string ServerId;
		std::string SessionId;
	};

	/** Checks a ticket with the 32-byte secret of its match. The signature is checked before anything in it is read. */
	OPENPLAYCORE_API TicketVerdict VerifyTicket(
		std::string_view Ticket, const std::vector<std::uint8_t>& MatchSecret, const TicketExpectation& Expected, std::int64_t NowUnixMs);

	/** Reads a match secret, 32 bytes as 64 lower-case hex digits or as base64url. Returns false for anything else. */
	OPENPLAYCORE_API bool ReadMatchSecret(std::string_view Text, std::vector<std::uint8_t>& OutSecret);

	/** Checks the tickets of the matches a game server holds, and accepts each ticket once. */
	class OPENPLAYCORE_API TicketVerifier
	{
	public:
		TicketVerifier(std::string InServerId, std::string InEnvironmentId, std::shared_ptr<IClock> InClock);

		void BeginSession(const std::string& SessionId, std::vector<std::uint8_t> MatchSecret);
		/** Forgets the secret and the used tickets of a match. */
		void EndSession(const std::string& SessionId);
		bool HasSession(const std::string& SessionId) const;

		/** Checks a ticket for a match. A good one is remembered: the second time it is `Replayed`. */
		TicketVerdict Verify(std::string_view Ticket, const std::string& SessionId);

	private:
		struct SessionSecret
		{
			std::vector<std::uint8_t> Secret;
			std::set<std::string> UsedNonces;
		};

		std::string ServerId;
		std::string EnvironmentId;
		std::shared_ptr<IClock> Clock;
		std::map<std::string, SessionSecret> Sessions;
	};
}
