#pragma once

#include "OpenPlayTypes.h"

#include "OpenPlayCore/Client.h"

#include <string>
#include <string_view>

/** Turns the types of the core into the ones of the engine and back. For games that call the core from C++. */
namespace OpenPlay::Engine
{
	/** UTF-8 text of an engine string. */
	OPENPLAY_API std::string ToText(const FString& Value);
	/** Engine string of UTF-8 text. */
	OPENPLAY_API FString ToString(std::string_view Value);

	OPENPLAY_API FOpenPlayError ToEngine(const Error& Value);
	OPENPLAY_API FOpenPlayPlayer ToEngine(const Player& Value);
	OPENPLAY_API FOpenPlayLink ToEngine(const LinkMeter& Value);
	OPENPLAY_API FOpenPlayRoom ToEngine(const RoomSummary& Value);
	OPENPLAY_API FOpenPlayRoomPage ToEngine(const RoomPage& Value);
	OPENPLAY_API FOpenPlayRoomSeat ToEngine(const RoomSeat& Value);
	OPENPLAY_API FOpenPlayRoomAccess ToEngine(const RoomAccess& Value);
	OPENPLAY_API FOpenPlayParty ToEngine(const PartyInfo& Value);
	OPENPLAY_API FOpenPlayMatchSnapshot ToEngine(const MatchSnapshot& Value);
	OPENPLAY_API FOpenPlayMatchPass ToEngine(const MatchPass& Value);
	OPENPLAY_API FOpenPlayHistoryPage ToEngine(const HistoryPage& Value);
	OPENPLAY_API FOpenPlayRating ToEngine(const PlayerRating& Value);
	OPENPLAY_API FOpenPlayLadder ToEngine(const Ladder& Value);
	OPENPLAY_API FOpenPlayAssignment ToEngine(const MatchAssignment& Value);
	OPENPLAY_API FOpenPlayMatchPlayer ToEngine(const AdmittedPlayer& Value);

	OPENPLAY_API RoomListOptions ToCore(const FOpenPlayRoomFilter& Value);
	OPENPLAY_API RoomCreateOptions ToCore(const FOpenPlayRoomSettings& Value);
	OPENPLAY_API MatchResult ToCore(const FOpenPlayMatchResult& Value);
	/** What the relay needs of a room. */
	OPENPLAY_API RelayRoomInfo ToRelay(const FOpenPlayRoomAccess& Value);
	OPENPLAY_API ECancelReason ToCore(EOpenPlayServerCancelReason Value);
}
