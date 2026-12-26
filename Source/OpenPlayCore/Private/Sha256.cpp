#include "OpenPlayCore/Sha256.h"

#include <algorithm>
#include <cstring>

namespace OpenPlay
{
	namespace Sha256Private
	{
		static constexpr std::uint32_t RoundConstants[64] = {
			0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
			0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
			0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
			0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
			0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
			0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
			0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
			0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
		};

		static std::uint32_t RotateRight(std::uint32_t Word, int Count)
		{
			return (Word >> Count) | (Word << (32 - Count));
		}
	}

	Sha256::Sha256()
		: State{0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au, 0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u}
		, Pending{}
	{
	}

	void Sha256::Update(const void* Data, std::size_t Size)
	{
		const std::uint8_t* Bytes = static_cast<const std::uint8_t*>(Data);
		TotalSize += Size;
		while (Size > 0)
		{
			if (PendingSize == 0 && Size >= Pending.size())
			{
				Block(Bytes);
				Bytes += Pending.size();
				Size -= Pending.size();
				continue;
			}
			const std::size_t Count = (std::min)(Size, Pending.size() - PendingSize);
			std::memcpy(Pending.data() + PendingSize, Bytes, Count);
			PendingSize += Count;
			Bytes += Count;
			Size -= Count;
			if (PendingSize == Pending.size())
			{
				Block(Pending.data());
				PendingSize = 0;
			}
		}
	}

	Sha256Digest Sha256::Finish()
	{
		const std::uint64_t BitCount = TotalSize * 8;
		const std::uint8_t One = 0x80;
		const std::uint8_t Zero = 0;
		Update(&One, 1);
		while (PendingSize != 56)
		{
			Update(&Zero, 1);
		}
		std::uint8_t Length[8];
		for (int Index = 0; Index < 8; ++Index)
		{
			Length[Index] = static_cast<std::uint8_t>((BitCount >> (56 - 8 * Index)) & 0xFFu);
		}
		Update(Length, sizeof(Length));
		Sha256Digest Digest{};
		for (std::size_t Index = 0; Index < Digest.size(); ++Index)
		{
			Digest[Index] = static_cast<std::uint8_t>((State[Index / 4] >> (24 - 8 * (Index % 4))) & 0xFFu);
		}
		return Digest;
	}

	Sha256Digest Sha256::Of(std::string_view Data)
	{
		Sha256 Hash;
		Hash.Update(Data.data(), Data.size());
		return Hash.Finish();
	}

	void Sha256::Block(const std::uint8_t* Bytes)
	{
		using Sha256Private::RotateRight;
		std::uint32_t Words[64];
		for (std::size_t Index = 0; Index < 16; ++Index)
		{
			Words[Index] = (static_cast<std::uint32_t>(Bytes[Index * 4]) << 24) | (static_cast<std::uint32_t>(Bytes[Index * 4 + 1]) << 16)
				| (static_cast<std::uint32_t>(Bytes[Index * 4 + 2]) << 8) | static_cast<std::uint32_t>(Bytes[Index * 4 + 3]);
		}
		for (std::size_t Index = 16; Index < 64; ++Index)
		{
			const std::uint32_t First = Words[Index - 15];
			const std::uint32_t Second = Words[Index - 2];
			Words[Index] = Words[Index - 16] + (RotateRight(First, 7) ^ RotateRight(First, 18) ^ (First >> 3)) + Words[Index - 7]
				+ (RotateRight(Second, 17) ^ RotateRight(Second, 19) ^ (Second >> 10));
		}
		std::array<std::uint32_t, 8> Work = State;
		for (std::size_t Index = 0; Index < 64; ++Index)
		{
			const std::uint32_t SumE = RotateRight(Work[4], 6) ^ RotateRight(Work[4], 11) ^ RotateRight(Work[4], 25);
			const std::uint32_t Choice = (Work[4] & Work[5]) ^ (~Work[4] & Work[6]);
			const std::uint32_t Left = Work[7] + SumE + Choice + Sha256Private::RoundConstants[Index] + Words[Index];
			const std::uint32_t SumA = RotateRight(Work[0], 2) ^ RotateRight(Work[0], 13) ^ RotateRight(Work[0], 22);
			const std::uint32_t Majority = (Work[0] & Work[1]) ^ (Work[0] & Work[2]) ^ (Work[1] & Work[2]);
			for (std::size_t Slot = 7; Slot > 0; --Slot)
			{
				Work[Slot] = Work[Slot - 1];
			}
			Work[4] += Left;
			Work[0] = Left + SumA + Majority;
		}
		for (std::size_t Index = 0; Index < State.size(); ++Index)
		{
			State[Index] += Work[Index];
		}
	}

	Sha256Digest HmacSha256(const std::vector<std::uint8_t>& Key, std::string_view Data)
	{
		std::array<std::uint8_t, 64> Block{};
		if (Key.size() > Block.size())
		{
			Sha256 KeyHash;
			KeyHash.Update(Key.data(), Key.size());
			const Sha256Digest Short = KeyHash.Finish();
			std::copy(Short.begin(), Short.end(), Block.begin());
		}
		else
		{
			std::copy(Key.begin(), Key.end(), Block.begin());
		}
		std::array<std::uint8_t, 64> Inner = Block;
		std::array<std::uint8_t, 64> Outer = Block;
		for (std::size_t Index = 0; Index < Block.size(); ++Index)
		{
			Inner[Index] ^= 0x36;
			Outer[Index] ^= 0x5C;
		}
		Sha256 InnerHash;
		InnerHash.Update(Inner.data(), Inner.size());
		InnerHash.Update(Data.data(), Data.size());
		const Sha256Digest InnerDigest = InnerHash.Finish();
		Sha256 OuterHash;
		OuterHash.Update(Outer.data(), Outer.size());
		OuterHash.Update(InnerDigest.data(), InnerDigest.size());
		return OuterHash.Finish();
	}

	bool EqualsInConstantTime(const std::uint8_t* Left, std::size_t LeftSize, const std::uint8_t* Right, std::size_t RightSize)
	{
		if (LeftSize != RightSize)
		{
			return false;
		}
		unsigned int Difference = 0;
		for (std::size_t Index = 0; Index < LeftSize; ++Index)
		{
			Difference |= static_cast<unsigned int>(Left[Index] ^ Right[Index]);
		}
		return Difference == 0;
	}

	std::string ToHex(const std::uint8_t* Bytes, std::size_t Count)
	{
		static const char* const Digits = "0123456789abcdef";
		std::string Text;
		Text.reserve(Count * 2);
		for (std::size_t Index = 0; Index < Count; ++Index)
		{
			Text.push_back(Digits[Bytes[Index] >> 4]);
			Text.push_back(Digits[Bytes[Index] & 0x0F]);
		}
		return Text;
	}
}
