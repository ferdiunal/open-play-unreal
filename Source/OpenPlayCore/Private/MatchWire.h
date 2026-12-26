#pragma once

#include "OpenPlayCore/MatchTypes.h"
#include "OpenPlayCore/Plugins.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/** The one place that knows how the messages of the `match` plugin look. */
namespace OpenPlay::MatchWire
{
	inline constexpr std::int64_t MaxResultDurationMs = 86400000;
	inline constexpr std::size_t TeamsPerMatch = 2;
	inline constexpr std::size_t MaxMatchPlayers = 10;
	inline constexpr std::size_t MaxNoteCharacters = 280;
	inline constexpr std::size_t MaxEvidenceBytes = 2048;
	inline constexpr std::size_t MaxModeLength = 32;

	/** Every message the SDK sends. */
	enum class EMessage : std::uint8_t
	{
		PlayerStateGet,
		PartyCreate,
		PartyJoin,
		PartyLeave,
		PartyKick,
		QueueJoin,
		QueueLeave,
		SessionAccept,
		SessionDecline,
		SessionCurrentGet,
		SessionTicketGet,
		HistoryList,
		RatingGet,
		LadderList,
		ReportCreate,
		RoomList,
		RoomCreate,
		RoomJoin,
		RoomQuickJoin,
		RoomLeave,
		RoomGet,
		RoomHeartbeat,
		RoomKick,
		RoomFinish,
		RoomClose,
		ServerRegister,
		ServerDeregister,
		ServerHeartbeat,
		ServerReady,
		SessionConsume,
		SessionStart,
		SessionCancel,
		SessionPlayerLeft,
		ResultsSubmit,
		ReportSignal,
	};

	/** Sends a message, as a query or as a command. The numbers of the answer are already turned into numbers. */
	std::uint64_t Start(Plugins& Target, EMessage Message, JsonValue Payload, Plugins::Continuation Continue, int MaxRetries = 2);

	/** The value a text stands for, or the fallback. */
	EPlayerState ReadPlayerState(const JsonValue& Value);
	EMatchState ReadMatchState(const JsonValue& Value);
	ERoomPhase ReadRoomPhase(const JsonValue& Value);

	/** A whole number that fits an `int`, or 0. */
	int ReadInt(const JsonValue& Value);
	/** A lower-case UUID, or an empty text. */
	std::string ReadUuid(const JsonValue& Value);
	std::vector<std::string> ReadUuids(const JsonValue& Value);

	/** Entries without a player id are left out. */
	std::vector<RoomSeat> ReadSeats(const JsonValue& Value);
	RoomSummary ReadRoomSummary(const JsonValue& Value);
	RoomPage ReadRoomPage(const JsonValue& Answer);
	RoomAccess ReadRoomAccess(const JsonValue& Answer);
	std::optional<std::int64_t> ReadSeatRev(const JsonValue& Answer);

	PartyInfo ReadParty(const JsonValue& Value);
	AcceptInfo ReadAccept(const JsonValue& Answer);
	QueueInfo ReadQueue(const JsonValue& Answer);
	MatchSnapshot ReadSnapshot(const JsonValue& Answer);
	CurrentMatch ReadCurrentMatch(const JsonValue& Answer);
	MatchPass ReadPass(const JsonValue& Answer);
	HistoryPage ReadHistory(const JsonValue& Answer);
	PlayerRating ReadRating(const JsonValue& Answer);
	Ladder ReadLadder(const JsonValue& Answer);

	/** True when the server could take a result of this form. */
	bool IsPlausible(const MatchResult& Result);
	/** Adds the fields of a result. */
	void WriteResult(const MatchResult& Result, JsonValue& Payload);
}
