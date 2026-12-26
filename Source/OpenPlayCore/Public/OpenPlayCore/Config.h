#pragma once

#include "OpenPlayCore/Export.h"

#include <string>
#include <string_view>

namespace OpenPlay
{
	/**
	 * The normal form of an API root, or an empty text when it cannot be used.
	 *
	 * The root must be `https`. Plain `http` is only accepted for `127.0.0.1`, `localhost` and `[::1]`, so no token
	 * ever crosses a network in clear text. User info, a query and a fragment are refused, a path is kept and
	 * slashes at the end are dropped.
	 */
	OPENPLAYCORE_API std::string NormalizeBaseUrl(std::string_view Raw);

	/** The `Origin` of an API root: scheme, lower-case host and the port when it is not the usual one. */
	OPENPLAYCORE_API std::string DeriveOrigin(std::string_view BaseUrl);

	/** The normal form of an origin the game set itself, or an empty text when it is not one. */
	OPENPLAYCORE_API std::string NormalizeOrigin(std::string_view Raw);

	/** The WebSocket address of an API root, or an empty text. It never has a query. */
	OPENPLAYCORE_API std::string RealtimeUrl(std::string_view BaseUrl);

	/** Settings of the realtime connection. */
	struct OPENPLAYCORE_API RealtimeOptions
	{
		/** Inputs one scene may have under way without an answer: 1 to 32. A wide window keeps sending through a short network break. */
		int MaxPendingInputs = 8;
		/** First delay of the automatic reconnect in milliseconds: 100 to 10000. */
		int ReconnectBaseMs = 1000;

		/** Empty when the values are in range, otherwise a short reason. */
		const char* Problem() const;
	};
}
