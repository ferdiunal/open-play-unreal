#pragma once

#include "OpenPlayCore/Export.h"

#include <cstddef>
#include <cstdint>

namespace OpenPlay
{
	/** Where the SDK gets random bytes. They become the secret of a guest account, so they must not be predictable. */
	class OPENPLAYCORE_API IRandom
	{
	public:
		virtual ~IRandom();

		/** Fills a buffer. Returns false when no random bytes can be had; the operation that needs them then fails. */
		virtual bool Fill(std::uint8_t* Bytes, std::size_t Count) = 0;
	};

	/** Random bytes of the operating system, through `std::random_device`. */
	class OPENPLAYCORE_API StandardRandom final : public IRandom
	{
	public:
		bool Fill(std::uint8_t* Bytes, std::size_t Count) override;
	};
}
