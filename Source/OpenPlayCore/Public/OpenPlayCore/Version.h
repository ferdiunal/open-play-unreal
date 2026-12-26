#pragma once

namespace OpenPlay
{
	/** Version of this SDK, as sent in the `User-Agent` header. */
	inline constexpr const char* SdkVersion = "0.1.0";

	/** The `User-Agent` header every HTTP request of the SDK carries. */
	inline constexpr const char* SdkUserAgent = "OpenPlay-Unreal/0.1.0";
}
