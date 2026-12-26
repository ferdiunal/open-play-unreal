#include "OpenPlayCore/Base64Url.h"

namespace OpenPlay
{
	namespace Base64UrlPrivate
	{
		static constexpr char Alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

		static int Value(char Letter)
		{
			if (Letter >= 'A' && Letter <= 'Z')
			{
				return Letter - 'A';
			}
			if (Letter >= 'a' && Letter <= 'z')
			{
				return Letter - 'a' + 26;
			}
			if (Letter >= '0' && Letter <= '9')
			{
				return Letter - '0' + 52;
			}
			if (Letter == '-')
			{
				return 62;
			}
			return Letter == '_' ? 63 : -1;
		}
	}

	std::string EncodeBase64Url(const std::vector<std::uint8_t>& Bytes)
	{
		std::string Text;
		Text.reserve((Bytes.size() * 4 + 2) / 3);
		std::uint32_t Bits = 0;
		int BitCount = 0;
		for (const std::uint8_t Byte : Bytes)
		{
			Bits = ((Bits << 8) | Byte) & 0xFFFFu;
			BitCount += 8;
			while (BitCount >= 6)
			{
				BitCount -= 6;
				Text.push_back(Base64UrlPrivate::Alphabet[(Bits >> BitCount) & 0x3Fu]);
			}
		}
		if (BitCount > 0)
		{
			Text.push_back(Base64UrlPrivate::Alphabet[(Bits << (6 - BitCount)) & 0x3Fu]);
		}
		return Text;
	}

	bool DecodeBase64Url(std::string_view Text, std::vector<std::uint8_t>& OutBytes)
	{
		OutBytes.clear();
		if (Text.size() % 4 == 1)
		{
			return false;
		}
		OutBytes.reserve(Text.size() * 3 / 4);
		std::uint32_t Bits = 0;
		int BitCount = 0;
		for (const char Letter : Text)
		{
			const int Value = Base64UrlPrivate::Value(Letter);
			if (Value < 0)
			{
				OutBytes.clear();
				return false;
			}
			Bits = ((Bits << 6) | static_cast<std::uint32_t>(Value)) & 0xFFFFu;
			BitCount += 6;
			if (BitCount >= 8)
			{
				BitCount -= 8;
				OutBytes.push_back(static_cast<std::uint8_t>((Bits >> BitCount) & 0xFFu));
			}
		}
		if ((Bits & ((1u << BitCount) - 1u)) != 0)
		{
			OutBytes.clear();
			return false;
		}
		return true;
	}
}
