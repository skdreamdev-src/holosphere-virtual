// HOLOSPHERE VIRTUAL - portable deterministic RNG (engine-agnostic, ADR-010).
// std:: distributions are implementation-defined, so seeded runs would not reproduce across compilers.
// This generator (xoshiro256** seeded through SplitMix64) produces bit-identical sequences everywhere.
#pragma once

#include <cstdint>

namespace holo
{
	class Rng
	{
	public:
		explicit Rng(uint64_t Seed) { Reseed(Seed); }

		void Reseed(uint64_t Seed)
		{
			uint64_t X = Seed;
			for (uint64_t& Word : S) { Word = SplitMix64(X); }
		}

		uint64_t NextU64()
		{
			const uint64_t Result = Rotl(S[1] * 5u, 7) * 9u;
			const uint64_t T = S[1] << 17;
			S[2] ^= S[0];
			S[3] ^= S[1];
			S[1] ^= S[2];
			S[0] ^= S[3];
			S[2] ^= T;
			S[3] = Rotl(S[3], 45);
			return Result;
		}

		/** Uniform double in [0, 1) with 53 random bits. */
		double NextUniform() { return static_cast<double>(NextU64() >> 11) * (1.0 / 9007199254740992.0); }

	private:
		static uint64_t Rotl(uint64_t X, int K) { return (X << K) | (X >> (64 - K)); }
		static uint64_t SplitMix64(uint64_t& X)
		{
			uint64_t Z = (X += 0x9E3779B97F4A7C15ull);
			Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
			Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
			return Z ^ (Z >> 31);
		}
		uint64_t S[4] = {};
	};
}
