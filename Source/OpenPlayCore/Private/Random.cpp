#include "OpenPlayCore/Random.h"

#include <random>

namespace OpenPlay
{
	IRandom::~IRandom() = default;

	bool StandardRandom::Fill(std::uint8_t* Bytes, std::size_t Count)
	{
		std::random_device Device;
		std::size_t Index = 0;
		while (Index < Count)
		{
			unsigned int Word = static_cast<unsigned int>(Device());
			for (std::size_t Part = 0; Part < 4 && Index < Count; ++Part)
			{
				Bytes[Index++] = static_cast<std::uint8_t>(Word & 0xFFu);
				Word >>= 8;
			}
		}
		return true;
	}
}
