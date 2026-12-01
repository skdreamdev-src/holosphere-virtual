// HOLOSPHERE VIRTUAL - SHA-256 (FIPS 180-4) for input/output hashes and sidecar checksums (ADR-004).
// Engine-agnostic (ADR-010). Verified against the NIST test vectors in HoloTests.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#ifndef HOLOCORE_API
#define HOLOCORE_API
#endif

namespace holo
{
	class HOLOCORE_API Sha256
	{
	public:
		Sha256();
		void Update(const void* Data, size_t Size);
		std::array<uint8_t, 32> Finish();

		/** Convenience: lowercase hex digest of a buffer. */
		static std::string HexDigest(const void* Data, size_t Size);
		static std::string ToHex(const std::array<uint8_t, 32>& Digest);

	private:
		void Block(const uint8_t* P);
		uint32_t H[8];
		uint8_t Buffer[64];
		size_t BufferLen = 0;
		uint64_t TotalBits = 0;
	};
}
