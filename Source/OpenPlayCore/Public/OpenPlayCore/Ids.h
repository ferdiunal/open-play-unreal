#pragma once

#include "OpenPlayCore/Export.h"
#include "OpenPlayCore/Random.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace OpenPlay
{
	/** A new random UUID (version 4, lower case), or an empty text when there are no random bytes. */
	OPENPLAYCORE_API std::string NewUuid(IRandom& Random);

	/** Random bytes as lower-case hex text, or an empty text when there are no random bytes. */
	OPENPLAYCORE_API std::string NewRandomHex(IRandom& Random, std::size_t ByteCount);

	/** True for a UUID in the usual 8-4-4-4-12 form, in any letter case. */
	OPENPLAYCORE_API bool IsUuid(std::string_view Text);

	/** True for a mode, map or region key: a lower-case letter, then up to 31 of `a-z`, `0-9` and `_`. */
	OPENPLAYCORE_API bool IsWireKey(std::string_view Text);

	/** True for a build label: 1 to 40 of `0-9`, `A-Z`, `a-z`, `.`, `_` and `-`. */
	OPENPLAYCORE_API bool IsBuildLabel(std::string_view Text);

	/** True for a profile name: 1 to 32 of `a-z`, `0-9`, `_` and `-`. */
	OPENPLAYCORE_API bool IsProfileName(std::string_view Text);

	/** True for exactly 64 lower-case hex digits. */
	OPENPLAYCORE_API bool IsHex64(std::string_view Text);

	/** True for 1 to `MaxLength` printable ASCII characters without a space. */
	OPENPLAYCORE_API bool IsTokenText(std::string_view Text, std::size_t MaxLength = 4096);

	/** The text with `A-Z` turned into `a-z`; everything else stays. */
	OPENPLAYCORE_API std::string LowerAscii(std::string_view Text);
}
