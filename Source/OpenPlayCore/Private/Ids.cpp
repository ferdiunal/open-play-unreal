#include "OpenPlayCore/Ids.h"

#include "OpenPlayCore/Sha256.h"

#include <vector>

namespace OpenPlay
{
	namespace IdsPrivate
	{
		static bool IsDigit(char Letter)
		{
			return Letter >= '0' && Letter <= '9';
		}

		static bool IsLower(char Letter)
		{
			return Letter >= 'a' && Letter <= 'z';
		}

		static bool IsUpper(char Letter)
		{
			return Letter >= 'A' && Letter <= 'Z';
		}
	}

	std::string NewUuid(IRandom& Random)
	{
		std::uint8_t Bytes[16] = {};
		if (!Random.Fill(Bytes, sizeof(Bytes)))
		{
			return {};
		}
		Bytes[6] = static_cast<std::uint8_t>((Bytes[6] & 0x0F) | 0x40);
		Bytes[8] = static_cast<std::uint8_t>((Bytes[8] & 0x3F) | 0x80);
		std::string Text = ToHex(Bytes, sizeof(Bytes));
		for (const std::size_t At : {std::size_t{8}, std::size_t{13}, std::size_t{18}, std::size_t{23}})
		{
			Text.insert(At, 1, '-');
		}
		return Text;
	}

	std::string NewRandomHex(IRandom& Random, std::size_t ByteCount)
	{
		std::vector<std::uint8_t> Bytes(ByteCount);
		if (ByteCount == 0 || !Random.Fill(Bytes.data(), Bytes.size()))
		{
			return {};
		}
		return ToHex(Bytes.data(), Bytes.size());
	}

	bool IsUuid(std::string_view Text)
	{
		if (Text.size() != 36)
		{
			return false;
		}
		for (std::size_t Index = 0; Index < Text.size(); ++Index)
		{
			const char Letter = Text[Index];
			if (Index == 8 || Index == 13 || Index == 18 || Index == 23)
			{
				if (Letter != '-')
				{
					return false;
				}
			}
			else if (!(IdsPrivate::IsDigit(Letter) || (Letter >= 'a' && Letter <= 'f') || (Letter >= 'A' && Letter <= 'F')))
			{
				return false;
			}
		}
		return true;
	}

	bool IsWireKey(std::string_view Text)
	{
		if (Text.empty() || Text.size() > 32 || !IdsPrivate::IsLower(Text.front()))
		{
			return false;
		}
		for (const char Letter : Text)
		{
			if (!(IdsPrivate::IsLower(Letter) || IdsPrivate::IsDigit(Letter) || Letter == '_'))
			{
				return false;
			}
		}
		return true;
	}

	bool IsBuildLabel(std::string_view Text)
	{
		if (Text.empty() || Text.size() > 40)
		{
			return false;
		}
		for (const char Letter : Text)
		{
			if (!(IdsPrivate::IsLower(Letter) || IdsPrivate::IsUpper(Letter) || IdsPrivate::IsDigit(Letter) || Letter == '.' || Letter == '_' || Letter == '-'))
			{
				return false;
			}
		}
		return true;
	}

	bool IsProfileName(std::string_view Text)
	{
		if (Text.empty() || Text.size() > 32)
		{
			return false;
		}
		for (const char Letter : Text)
		{
			if (!(IdsPrivate::IsLower(Letter) || IdsPrivate::IsDigit(Letter) || Letter == '_' || Letter == '-'))
			{
				return false;
			}
		}
		return true;
	}

	bool IsHex64(std::string_view Text)
	{
		if (Text.size() != 64)
		{
			return false;
		}
		for (const char Letter : Text)
		{
			if (!(IdsPrivate::IsDigit(Letter) || (Letter >= 'a' && Letter <= 'f')))
			{
				return false;
			}
		}
		return true;
	}

	bool IsTokenText(std::string_view Text, std::size_t MaxLength)
	{
		if (Text.empty() || Text.size() > MaxLength)
		{
			return false;
		}
		for (const char Letter : Text)
		{
			if (Letter < 0x21 || Letter > 0x7E)
			{
				return false;
			}
		}
		return true;
	}

	std::string LowerAscii(std::string_view Text)
	{
		std::string Lower(Text);
		for (char& Letter : Lower)
		{
			if (IdsPrivate::IsUpper(Letter))
			{
				Letter = static_cast<char>(Letter - 'A' + 'a');
			}
		}
		return Lower;
	}
}
