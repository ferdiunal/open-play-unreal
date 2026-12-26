#pragma once

#include "OpenPlayCore/Export.h"
#include "OpenPlayCore/Json.h"
#include "OpenPlayCore/RealtimeTypes.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace OpenPlay
{
	/** Version of the realtime protocol this SDK speaks. */
	inline constexpr int RealtimeProtocolVersion = 1;
	/** The WebSocket sub-protocol. */
	inline constexpr const char* RealtimeSubprotocol = "openplay.realtime.v1";
	/** Size limits of the frames in bytes. */
	inline constexpr std::size_t MaxAuthenticateFrameBytes = 4096;
	inline constexpr std::size_t MaxClientFrameBytes = 16384;
	inline constexpr std::size_t MaxServerFrameBytes = 262144;

	/** What the server did with an input. */
	enum class EAckStatus : std::uint8_t
	{
		Applied,
		/** Seen before; not applied again. */
		Replayed,
		/** Older than one that was applied. */
		Stale,
		/** The same number was used for another input. */
		Mismatch,
		/** The server lost the thread; the scene is joined again. */
		ResyncRequired,
	};

	/** Name of a status, for example `APPLIED`. */
	OPENPLAYCORE_API const char* ToString(EAckStatus Status);

	/** Codes of an `Error` frame. */
	enum class ERealtimeErrorCode : std::uint8_t
	{
		UnexpectedFrame,
		UnsupportedProtocol,
		InvalidPayload,
		AuthenticationFailed,
		PermissionDenied,
		PayloadTooLarge,
		CapacityExceeded,
		Unavailable,
		ResyncRequired,
	};

	/** Machine text of a code as errors carry it, for example `capacity_exceeded`. */
	OPENPLAYCORE_API const char* ToString(ERealtimeErrorCode Code);

	/** What was joined. */
	enum class EJoinTargetKind : std::uint8_t
	{
		PlayerSelf,
		Room,
		Scene,
		InterestSet,
	};

	/** One frame of the server. Only the fields of its type are set. Ids are lower case. */
	struct ServerFrame
	{
		EFrameType Type = EFrameType::Unknown;
		/** Ready. */
		int ProtocolVersion = 0;
		std::string ConnectionId;
		std::string PlayerId;
		std::int64_t SessionEpoch = 0;
		std::int64_t AuthorityGeneration = 0;
		/** Joined, Left, Ack; empty in an Error that answers nothing. */
		std::string RequestId;
		/** Joined, Left, Snapshot. */
		std::string SubscriptionId;
		/** Joined. */
		EJoinTargetKind TargetKind = EJoinTargetKind::PlayerSelf;
		std::string TargetId;
		/** Ack. */
		std::int64_t InputSeq = 0;
		EAckStatus AckStatus = EAckStatus::Applied;
		/** Ack (may be missing) and Snapshot. */
		std::optional<std::int64_t> Revision;
		/** Snapshot. */
		std::string ResourceId;
		std::string MessageType;
		std::int64_t SchemaVersion = 0;
		std::int64_t StreamEpoch = 0;
		JsonValue Payload;
		/** Pong; may be empty. */
		std::string Nonce;
		/** Error. */
		ERealtimeErrorCode ErrorCode = ERealtimeErrorCode::Unavailable;
		bool bRetryable = false;
	};

	/** An input for a module that was joined. */
	struct InputFrame
	{
		std::string RequestId;
		std::string PluginId;
		std::string ModuleId;
		std::string MessageType;
		std::int64_t SchemaVersion = 1;
		std::string SubscriptionId;
		/** From the `Ready` frame of the connection. */
		std::int64_t SessionEpoch = 0;
		std::int64_t InputSeq = 0;
		JsonValue Payload;
	};

	/** The five frames of the client as text. Each is empty when an argument cannot be sent. */
	OPENPLAYCORE_API std::string EncodeAuthenticate(std::string_view Ticket);
	OPENPLAYCORE_API std::string EncodeJoinScene(std::string_view RequestId, std::string_view PluginId, std::string_view ModuleId, std::string_view SceneId);
	OPENPLAYCORE_API std::string EncodeLeave(std::string_view RequestId, std::string_view SubscriptionId);
	OPENPLAYCORE_API std::string EncodeInput(const InputFrame& Input);
	/** An empty nonce is left out. */
	OPENPLAYCORE_API std::string EncodePing(std::string_view Nonce);

	/**
	 * Reads one frame of the server. A frame must have exactly the fields of its type; anything else is refused.
	 * Returns an empty text on success, otherwise a short reason.
	 */
	OPENPLAYCORE_API const char* DecodeServerFrame(std::string_view Text, ServerFrame& OutFrame);
}
