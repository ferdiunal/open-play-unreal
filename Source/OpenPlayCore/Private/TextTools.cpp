#include "TextTools.h"

#include "OpenPlayCore/Ids.h"
#include "OpenPlayCore/Json.h"

namespace OpenPlay::Detail
{
	bool IsPlainText(std::string_view Text, std::size_t Fewest, std::size_t Most)
	{
		if (!IsValidUtf8(Text))
		{
			return false;
		}
		const std::size_t Count = CountCharacters(Text);
		if (Count < Fewest || Count > Most)
		{
			return false;
		}
		for (std::size_t Index = 0; Index < Text.size(); ++Index)
		{
			const unsigned char Byte = static_cast<unsigned char>(Text[Index]);
			if (Byte < 0x20 || Byte == 0x7F)
			{
				return false;
			}
			// U+0080 to U+009F are control characters as well; in UTF-8 they are C2 80 to C2 9F.
			if (Byte == 0xC2 && Index + 1 < Text.size() && static_cast<unsigned char>(Text[Index + 1]) < 0xA0)
			{
				return false;
			}
		}
		return true;
	}

	std::size_t CountCharacters(std::string_view Text)
	{
		std::size_t Count = 0;
		for (const char Byte : Text)
		{
			if ((static_cast<unsigned char>(Byte) & 0xC0) != 0x80)
			{
				++Count;
			}
		}
		return Count;
	}

	std::string_view Trim(std::string_view Text)
	{
		const char* const Blanks = " \t\r\n\v\f";
		const std::size_t First = Text.find_first_not_of(Blanks);
		if (First == std::string_view::npos)
		{
			return {};
		}
		return Text.substr(First, Text.find_last_not_of(Blanks) - First + 1);
	}

	std::string MediaType(std::string_view HeaderValue)
	{
		return LowerAscii(Trim(HeaderValue.substr(0, HeaderValue.find(';'))));
	}

	std::string SafeToken(std::string_view Text)
	{
		if (Text.empty() || Text.size() > 128)
		{
			return {};
		}
		for (const char Letter : Text)
		{
			const bool bAllowed = (Letter >= '0' && Letter <= '9') || (Letter >= 'A' && Letter <= 'Z') || (Letter >= 'a' && Letter <= 'z')
				|| Letter == '_' || Letter == '-' || Letter == '.';
			if (!bAllowed)
			{
				return {};
			}
		}
		return std::string(Text);
	}

	bool IsHarmlessText(std::string_view Text, std::size_t Most)
	{
		constexpr int MostDigits = 3;
		constexpr std::size_t LongestWord = 32;
		if (Text.size() > Most)
		{
			return false;
		}
		int Digits = 0;
		std::size_t WordLength = 0;
		for (const char Letter : Text)
		{
			const bool bDigit = Letter >= '0' && Letter <= '9';
			const bool bLetter = (Letter >= 'a' && Letter <= 'z') || (Letter >= 'A' && Letter <= 'Z');
			const bool bBreak = Letter == '.' || Letter == '_' || Letter == '-' || Letter == ' ';
			Digits += bDigit ? 1 : 0;
			WordLength = bBreak ? 0 : WordLength + 1;
			if ((!bDigit && !bLetter && !bBreak) || Digits > MostDigits || WordLength > LongestWord)
			{
				return false;
			}
		}
		return true;
	}

	std::string UriEncode(std::string_view Text)
	{
		static const char* const Digits = "0123456789ABCDEF";
		std::string Encoded;
		Encoded.reserve(Text.size());
		for (const char Letter : Text)
		{
			const bool bUnreserved = (Letter >= '0' && Letter <= '9') || (Letter >= 'A' && Letter <= 'Z') || (Letter >= 'a' && Letter <= 'z')
				|| Letter == '_' || Letter == '-' || Letter == '.' || Letter == '~';
			if (bUnreserved)
			{
				Encoded.push_back(Letter);
				continue;
			}
			const unsigned char Byte = static_cast<unsigned char>(Letter);
			Encoded.push_back('%');
			Encoded.push_back(Digits[Byte >> 4]);
			Encoded.push_back(Digits[Byte & 0x0F]);
		}
		return Encoded;
	}
}
