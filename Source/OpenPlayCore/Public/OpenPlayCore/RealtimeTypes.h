#pragma once

#include "OpenPlayCore/Export.h"

#include <cstdint>

namespace OpenPlay
{
	/** State of the realtime connection. */
	enum class ERealtimeState : std::uint8_t
	{
		/** Never connected, or the first attempt failed. */
		Idle,
		/** The first connection is being made. */
		Connecting,
		/** Connected and signed in. */
		Ready,
		/** The connection was lost; it is being made again. */
		Reconnecting,
		/** Closed for good; `ERealtimeCloseReason` says why. */
		Closed,
	};

	/** Why the realtime connection is closed. */
	enum class ERealtimeCloseReason : std::uint8_t
	{
		/** It is not closed. */
		None,
		/** The game closed it, or the player signed out. */
		Local,
		/** The server does not accept the session any more; sign in again. */
		ReauthRequired,
		/** The two sides do not understand each other; the game needs an update. */
		Protocol,
		/** The server closed an unused connection. Connecting again joins the scenes again. */
		IdleTimeout,
		/** Every reconnect attempt failed. */
		ReconnectExhausted,
		/** Connecting again failed after the connection had been closed. */
		ConnectFailed,
	};

	/** Every message kind of the realtime protocol. */
	enum class EFrameType : std::uint8_t
	{
		Unknown,
		Authenticate,
		Join,
		Leave,
		Input,
		Ping,
		Ready,
		Joined,
		Left,
		Ack,
		Snapshot,
		Pong,
		Error,
		CommandResult,
		DurableRecovery,
		DurableEvent,
	};

	/** Name of a state, for example `RECONNECTING`. */
	OPENPLAYCORE_API const char* ToString(ERealtimeState State);

	/** Name of a close reason, for example `IDLE_TIMEOUT`. */
	OPENPLAYCORE_API const char* ToString(ERealtimeCloseReason Reason);

	/** The `type` text of a frame, for example `Snapshot`. */
	OPENPLAYCORE_API const char* ToString(EFrameType Type);
}
