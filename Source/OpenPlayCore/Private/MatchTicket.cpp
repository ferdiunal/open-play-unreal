#include "OpenPlayCore/MatchTicket.h"

#include "OpenPlayCore/Base64Url.h"
#include "OpenPlayCore/Ids.h"
#include "OpenPlayCore/Json.h"
#include "OpenPlayCore/Sha256.h"

#include <algorithm>
#include <utility>

namespace OpenPlay
{
	namespace MatchTicketPrivate
	{
		static constexpr std::string_view Prefix = "opmt1.";
		static constexpr std::string_view Version = "1";
		static constexpr std::size_t MacBytes = 32;
		static constexpr std::size_t NonceBytes = 16;
		static constexpr std::size_t MaxPayloadBytes = 1024;
		/** Version, environment, match, player, server, team, nonce, expiry: all of them texts, and nothing else. */
		static constexpr const char* Fields[] = {"v", "e", "m", "p", "s", "t", "n", "x"};

		static TicketVerdict Refuse(ETicketFailure Failure)
		{
			TicketVerdict Verdict;
			Verdict.Failure = Failure;
			return Verdict;
		}

		static bool ReadClaims(const JsonValue& Document, TicketClaims& Out)
		{
			if (Document.Members().size() != std::size(Fields))
			{
				return false;
			}
			for (const char* const Name : Fields)
			{
				if (!Document.At(Name).IsString())
				{
					return false;
				}
			}
			Out.EnvironmentId = LowerAscii(Document.At("e").AsString());
			Out.SessionId = LowerAscii(Document.At("m").AsString());
			Out.PlayerId = LowerAscii(Document.At("p").AsString());
			Out.ServerId = LowerAscii(Document.At("s").AsString());
			Out.Team = Document.At("t").AsString();
			Out.Nonce = Document.At("n").AsString();
			std::vector<std::uint8_t> Nonce;
			return Int64FromText(Document.At("x").AsString(), Out.ExpiresAtMs) && DecodeBase64Url(Out.Nonce, Nonce) && Nonce.size() == NonceBytes
				&& IsUuid(Out.EnvironmentId) && IsUuid(Out.SessionId) && IsUuid(Out.PlayerId) && IsUuid(Out.ServerId) && !Out.Team.empty();
		}
	}

	const char* ToString(ETicketFailure Failure)
	{
		switch (Failure)
		{
		case ETicketFailure::None:
			return "";
		case ETicketFailure::Malformed:
			return "malformed";
		case ETicketFailure::BadMac:
			return "bad_mac";
		case ETicketFailure::BadVersion:
			return "bad_version";
		case ETicketFailure::WrongEnvironment:
			return "wrong_environment";
		case ETicketFailure::WrongServer:
			return "wrong_server";
		case ETicketFailure::WrongSession:
			return "wrong_session";
		case ETicketFailure::Expired:
			return "expired";
		case ETicketFailure::Replayed:
			return "replayed";
		}
		return "";
	}

	TicketVerdict VerifyTicket(
		std::string_view Ticket, const std::vector<std::uint8_t>& MatchSecret, const TicketExpectation& Expected, std::int64_t NowUnixMs)
	{
		using namespace MatchTicketPrivate;
		const std::size_t Dot = Ticket.rfind('.');
		if (!Ticket.starts_with(Prefix) || Dot < Prefix.size() || Dot == std::string_view::npos || MatchSecret.empty())
		{
			return Refuse(ETicketFailure::Malformed);
		}
		const std::string_view PayloadText = Ticket.substr(Prefix.size(), Dot - Prefix.size());
		std::vector<std::uint8_t> Payload;
		std::vector<std::uint8_t> Mac;
		if (PayloadText.empty() || !DecodeBase64Url(PayloadText, Payload) || !DecodeBase64Url(Ticket.substr(Dot + 1), Mac) || Mac.size() != MacBytes)
		{
			return Refuse(ETicketFailure::Malformed);
		}
		const Sha256Digest Wanted = HmacSha256(MatchSecret, Ticket.substr(0, Dot));
		if (!EqualsInConstantTime(Wanted.data(), Wanted.size(), Mac.data(), Mac.size()))
		{
			return Refuse(ETicketFailure::BadMac);
		}
		JsonValue Document;
		const std::string DocumentText(Payload.begin(), Payload.end());
		if (ParseJson(DocumentText, Document, MaxPayloadBytes) != EJsonProblem::None || !Document.At("v").IsString())
		{
			return Refuse(ETicketFailure::Malformed);
		}
		if (Document.At("v").AsString() != Version)
		{
			return Refuse(ETicketFailure::BadVersion);
		}
		TicketVerdict Verdict;
		if (!ReadClaims(Document, Verdict.Claims))
		{
			return Refuse(ETicketFailure::Malformed);
		}
		if (!Expected.EnvironmentId.empty() && Verdict.Claims.EnvironmentId != LowerAscii(Expected.EnvironmentId))
		{
			return Refuse(ETicketFailure::WrongEnvironment);
		}
		if (Verdict.Claims.ServerId != LowerAscii(Expected.ServerId))
		{
			return Refuse(ETicketFailure::WrongServer);
		}
		if (Verdict.Claims.SessionId != LowerAscii(Expected.SessionId))
		{
			return Refuse(ETicketFailure::WrongSession);
		}
		if (NowUnixMs >= Verdict.Claims.ExpiresAtMs)
		{
			return Refuse(ETicketFailure::Expired);
		}
		return Verdict;
	}

	bool ReadMatchSecret(std::string_view Text, std::vector<std::uint8_t>& OutSecret)
	{
		std::vector<std::uint8_t> Secret;
		if (IsHex64(Text))
		{
			const auto Digit = [](char Letter) { return static_cast<unsigned>(Letter <= '9' ? Letter - '0' : Letter - 'a' + 10); };
			for (std::size_t Index = 0; Index < Text.size(); Index += 2)
			{
				Secret.push_back(static_cast<std::uint8_t>(Digit(Text[Index]) << 4 | Digit(Text[Index + 1])));
			}
		}
		else if (!DecodeBase64Url(Text, Secret) || Secret.size() != MatchTicketPrivate::MacBytes)
		{
			return false;
		}
		OutSecret = std::move(Secret);
		return true;
	}

	TicketVerifier::TicketVerifier(std::string InServerId, std::string InEnvironmentId, std::shared_ptr<IClock> InClock)
		: ServerId(std::move(InServerId))
		, EnvironmentId(std::move(InEnvironmentId))
		, Clock(std::move(InClock))
	{
	}

	void TicketVerifier::BeginSession(const std::string& SessionId, std::vector<std::uint8_t> MatchSecret)
	{
		Sessions[LowerAscii(SessionId)] = SessionSecret{std::move(MatchSecret), {}};
	}

	void TicketVerifier::EndSession(const std::string& SessionId)
	{
		Sessions.erase(LowerAscii(SessionId));
	}

	bool TicketVerifier::HasSession(const std::string& SessionId) const
	{
		return Sessions.contains(LowerAscii(SessionId));
	}

	TicketVerdict TicketVerifier::Verify(std::string_view Ticket, const std::string& SessionId)
	{
		const auto Found = Sessions.find(LowerAscii(SessionId));
		if (Found == Sessions.end())
		{
			return MatchTicketPrivate::Refuse(ETicketFailure::WrongSession);
		}
		TicketVerdict Verdict = VerifyTicket(Ticket, Found->second.Secret, TicketExpectation{EnvironmentId, ServerId, SessionId}, Clock->UnixMs());
		if (Verdict.IsOk() && !Found->second.UsedNonces.insert(Verdict.Claims.Nonce).second)
		{
			return MatchTicketPrivate::Refuse(ETicketFailure::Replayed);
		}
		return Verdict;
	}
}
