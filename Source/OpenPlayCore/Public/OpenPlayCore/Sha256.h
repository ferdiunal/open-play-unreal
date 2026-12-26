#pragma once

#include "OpenPlayCore/Export.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace OpenPlay
{
	/** The 32 bytes of a SHA-256 digest. */
	using Sha256Digest = std::array<std::uint8_t, 32>;

	/** Computes SHA-256 step by step. */
	class OPENPLAYCORE_API Sha256
	{
	public:
		Sha256();

		/** Adds bytes. */
		void Update(const void* Data, std::size_t Size);

		/** Ends the computation; the object must not be used after it. */
		Sha256Digest Finish();

		/** The digest of one text. */
		static Sha256Digest Of(std::string_view Data);

	private:
		void Block(const std::uint8_t* Bytes);

		std::array<std::uint32_t, 8> State;
		std::array<std::uint8_t, 64> Pending;
		std::size_t PendingSize = 0;
		std::uint64_t TotalSize = 0;
	};

	/** HMAC-SHA-256 of a text. */
	OPENPLAYCORE_API Sha256Digest HmacSha256(const std::vector<std::uint8_t>& Key, std::string_view Data);

	/** Compares two byte strings in a time that does not depend on where they differ. */
	OPENPLAYCORE_API bool EqualsInConstantTime(const std::uint8_t* Left, std::size_t LeftSize, const std::uint8_t* Right, std::size_t RightSize);

	/** Bytes as lower-case hex text. */
	OPENPLAYCORE_API std::string ToHex(const std::uint8_t* Bytes, std::size_t Count);
}
