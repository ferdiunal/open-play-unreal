#pragma once

#include "OpenPlayCore/Export.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace OpenPlay
{
	/** Writes bytes as base64url without padding. */
	OPENPLAYCORE_API std::string EncodeBase64Url(const std::vector<std::uint8_t>& Bytes);

	/** Reads base64url without padding. Only the one correct form of every value is accepted. */
	OPENPLAYCORE_API bool DecodeBase64Url(std::string_view Text, std::vector<std::uint8_t>& OutBytes);
}
