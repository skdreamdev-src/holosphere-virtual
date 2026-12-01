// HOLOSPHERE VIRTUAL - DEFLATE (RFC 1951) and zlib (RFC 1950) decoder for model import (binary FBX arrays).
// Engine-agnostic (ADR-010), no exceptions. Written from the RFCs; the decoding structure follows the public-domain
// reference decoder "puff" by Mark Adler. Output size is capped by the caller to defeat decompression bombs.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#ifndef HOLOCORE_API
#define HOLOCORE_API
#endif

namespace holo::compress
{
	/**
	 * Decodes a raw DEFLATE stream. Appends to Out; fails (returns false, Error set) on malformed input or when the
	 * output would exceed MaxOutBytes. On success *OutConsumed (if given) is the number of input bytes used.
	 */
	HOLOCORE_API bool InflateRaw(const uint8_t* In, size_t InSize, std::vector<uint8_t>& Out, size_t MaxOutBytes, std::string& Error, size_t* OutConsumed = nullptr);

	/** Decodes a zlib stream (2-byte header, DEFLATE data, Adler-32 trailer, which is verified). Preset dictionaries are refused. */
	HOLOCORE_API bool InflateZlib(const uint8_t* In, size_t InSize, std::vector<uint8_t>& Out, size_t MaxOutBytes, std::string& Error);

	HOLOCORE_API uint32_t Adler32(const uint8_t* Data, size_t Size, uint32_t Seed = 1);
}
