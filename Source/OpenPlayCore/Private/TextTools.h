#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace OpenPlay::Detail
{
	/** True for a UTF-8 text of `Fewest` to `Most` characters without control characters. */
	bool IsPlainText(std::string_view Text, std::size_t Fewest, std::size_t Most);

	/** Number of characters of a correct UTF-8 text. */
	std::size_t CountCharacters(std::string_view Text);

	/** The text without spaces, tabs and line ends at both ends. */
	std::string_view Trim(std::string_view Text);

	/** The media type of a `Content-Type` value: lower case, without parameters. */
	std::string MediaType(std::string_view HeaderValue);

	/** The text when it is short and made of `0-9 A-Z a-z _ . -` only, otherwise nothing. */
	std::string SafeToken(std::string_view Text);

	/**
	 * True for a short text of letters, spaces, a few digits and `_ . -`: something a person wrote into a program, not
	 * an id or a token.
	 */
	bool IsHarmlessText(std::string_view Text, std::size_t Most);

	/** Percent-encodes everything but the unreserved characters. */
	std::string UriEncode(std::string_view Text);
}
