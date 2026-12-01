#include "Science/HoloInflate.h"

#include <cstring>

namespace holo::compress
{
	namespace inflate_detail
	{
		constexpr int kMaxBits = 15;
		constexpr int kMaxLCodes = 286;
		constexpr int kMaxDCodes = 30;
		constexpr int kFixLCodes = 288;

		struct Huffman
		{
			short Count[kMaxBits + 1] = {};
			short Symbol[kFixLCodes] = {};
		};

		struct State
		{
			const uint8_t* In = nullptr;
			size_t InSize = 0;
			size_t InPos = 0;
			uint32_t BitBuf = 0;
			int BitCnt = 0;
			std::vector<uint8_t>* Out = nullptr;
			size_t OutStart = 0;
			size_t MaxOut = 0;
			bool bFailed = false;
			const char* Why = nullptr;

			void Fail(const char* W)
			{
				if (!bFailed) { bFailed = true; Why = W; }
			}

			int Bits(int Need)
			{
				uint32_t Val = BitBuf;
				while (BitCnt < Need)
				{
					if (InPos >= InSize) { Fail("unexpected end of compressed data"); return 0; }
					Val |= static_cast<uint32_t>(In[InPos++]) << BitCnt;
					BitCnt += 8;
				}
				BitBuf = Val >> Need;
				BitCnt -= Need;
				return static_cast<int>(Val & ((1u << Need) - 1u));
			}

			bool Emit(uint8_t B)
			{
				if (Out->size() - OutStart >= MaxOut) { Fail("decompressed data exceed the size limit"); return false; }
				Out->push_back(B);
				return true;
			}
		};

		int Stored(State& S)
		{
			S.BitBuf = 0;
			S.BitCnt = 0;
			if (S.InPos + 4 > S.InSize) { S.Fail("truncated stored block"); return -1; }
			const unsigned Len = S.In[S.InPos] | (S.In[S.InPos + 1] << 8);
			const unsigned NLen = S.In[S.InPos + 2] | (S.In[S.InPos + 3] << 8);
			S.InPos += 4;
			if (Len != (~NLen & 0xffffu)) { S.Fail("stored block length check failed"); return -1; }
			if (S.InPos + Len > S.InSize) { S.Fail("truncated stored block"); return -1; }
			if (S.Out->size() - S.OutStart + Len > S.MaxOut) { S.Fail("decompressed data exceed the size limit"); return -1; }
			S.Out->insert(S.Out->end(), S.In + S.InPos, S.In + S.InPos + Len);
			S.InPos += Len;
			return 0;
		}

		int Decode(State& S, const Huffman& H)
		{
			int Code = 0, First = 0, Index = 0;
			for (int Len = 1; Len <= kMaxBits; ++Len)
			{
				Code |= S.Bits(1);
				if (S.bFailed) { return -1; }
				const int Count = H.Count[Len];
				if (Code - Count < First) { return H.Symbol[Index + (Code - First)]; }
				Index += Count;
				First += Count;
				First <<= 1;
				Code <<= 1;
			}
			S.Fail("invalid Huffman code");
			return -1;
		}

		/** Returns 0 for a complete code, > 0 for an incomplete one, < 0 for an over-subscribed one. */
		int Construct(Huffman& H, const short* Length, int N)
		{
			for (int Len = 0; Len <= kMaxBits; ++Len) { H.Count[Len] = 0; }
			for (int Sym = 0; Sym < N; ++Sym) { H.Count[Length[Sym]]++; }
			if (H.Count[0] == N) { return 0; }
			int Left = 1;
			for (int Len = 1; Len <= kMaxBits; ++Len)
			{
				Left <<= 1;
				Left -= H.Count[Len];
				if (Left < 0) { return Left; }
			}
			short Offs[kMaxBits + 1];
			Offs[1] = 0;
			for (int Len = 1; Len < kMaxBits; ++Len) { Offs[Len + 1] = static_cast<short>(Offs[Len] + H.Count[Len]); }
			for (int Sym = 0; Sym < N; ++Sym)
			{
				if (Length[Sym] != 0) { H.Symbol[Offs[Length[Sym]]++] = static_cast<short>(Sym); }
			}
			return Left;
		}

		int Codes(State& S, const Huffman& LenCode, const Huffman& DistCode)
		{
			static const short LBase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
			static const short LExt[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
			static const short DBase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
			static const short DExt[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
			for (;;)
			{
				int Symbol = Decode(S, LenCode);
				if (Symbol < 0) { return -1; }
				if (Symbol < 256)
				{
					if (!S.Emit(static_cast<uint8_t>(Symbol))) { return -1; }
				}
				else if (Symbol > 256)
				{
					Symbol -= 257;
					if (Symbol >= 29) { S.Fail("invalid length code"); return -1; }
					const int Len = LBase[Symbol] + S.Bits(LExt[Symbol]);
					Symbol = Decode(S, DistCode);
					if (Symbol < 0) { return -1; }
					if (Symbol >= 30) { S.Fail("invalid distance code"); return -1; }
					const size_t Dist = static_cast<size_t>(DBase[Symbol] + S.Bits(DExt[Symbol]));
					if (S.bFailed) { return -1; }
					if (Dist > S.Out->size() - S.OutStart) { S.Fail("distance too far back"); return -1; }
					if (S.Out->size() - S.OutStart + static_cast<size_t>(Len) > S.MaxOut) { S.Fail("decompressed data exceed the size limit"); return -1; }
					for (int K = 0; K < Len; ++K) { S.Out->push_back((*S.Out)[S.Out->size() - Dist]); }
				}
				else
				{
					return 0; // end of block
				}
			}
		}

		int Fixed(State& S)
		{
			struct FixedTables
			{
				Huffman LenCode, DistCode;
				FixedTables()
				{
					short Lengths[kFixLCodes];
					int Sym = 0;
					for (; Sym < 144; ++Sym) { Lengths[Sym] = 8; }
					for (; Sym < 256; ++Sym) { Lengths[Sym] = 9; }
					for (; Sym < 280; ++Sym) { Lengths[Sym] = 7; }
					for (; Sym < kFixLCodes; ++Sym) { Lengths[Sym] = 8; }
					Construct(LenCode, Lengths, kFixLCodes);
					for (Sym = 0; Sym < kMaxDCodes; ++Sym) { Lengths[Sym] = 5; }
					Construct(DistCode, Lengths, kMaxDCodes);
				}
			};
			static const FixedTables Tables; // thread-safe one-time initialisation
			return Codes(S, Tables.LenCode, Tables.DistCode);
		}

		int Dynamic(State& S)
		{
			static const short Order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
			short Lengths[kMaxLCodes + kMaxDCodes] = {};
			const int NLen = S.Bits(5) + 257;
			const int NDist = S.Bits(5) + 1;
			const int NCode = S.Bits(4) + 4;
			if (S.bFailed) { return -1; }
			if (NLen > kMaxLCodes || NDist > kMaxDCodes) { S.Fail("bad dynamic block counts"); return -1; }
			int Index = 0;
			for (; Index < NCode; ++Index) { Lengths[Order[Index]] = static_cast<short>(S.Bits(3)); }
			for (; Index < 19; ++Index) { Lengths[Order[Index]] = 0; }
			if (S.bFailed) { return -1; }
			Huffman LenCode, DistCode;
			if (Construct(LenCode, Lengths, 19) != 0) { S.Fail("incomplete code-length code"); return -1; }
			Index = 0;
			while (Index < NLen + NDist)
			{
				int Symbol = Decode(S, LenCode);
				if (Symbol < 0) { return -1; }
				if (Symbol < 16)
				{
					Lengths[Index++] = static_cast<short>(Symbol);
				}
				else
				{
					short Len = 0;
					if (Symbol == 16)
					{
						if (Index == 0) { S.Fail("repeat with no previous length"); return -1; }
						Len = Lengths[Index - 1];
						Symbol = 3 + S.Bits(2);
					}
					else if (Symbol == 17) { Symbol = 3 + S.Bits(3); }
					else { Symbol = 11 + S.Bits(7); }
					if (S.bFailed) { return -1; }
					if (Index + Symbol > NLen + NDist) { S.Fail("too many code lengths"); return -1; }
					while (Symbol--) { Lengths[Index++] = Len; }
				}
			}
			if (Lengths[256] == 0) { S.Fail("no end-of-block code"); return -1; }
			int Err = Construct(LenCode, Lengths, NLen);
			if (Err < 0 || (Err > 0 && NLen - LenCode.Count[0] != 1)) { S.Fail("incomplete literal/length code"); return -1; }
			Err = Construct(DistCode, Lengths + NLen, NDist);
			if (Err < 0 || (Err > 0 && NDist - DistCode.Count[0] != 1)) { S.Fail("incomplete distance code"); return -1; }
			return Codes(S, LenCode, DistCode);
		}
	}

	uint32_t Adler32(const uint8_t* Data, size_t Size, uint32_t Seed)
	{
		uint32_t A = Seed & 0xffffu, B = Seed >> 16;
		while (Size > 0)
		{
			const size_t Chunk = Size < 5552 ? Size : 5552; // largest n with 255n(n+1)/2 + (n+1)(65520) < 2^32
			for (size_t I = 0; I < Chunk; ++I)
			{
				A += Data[I];
				B += A;
			}
			A %= 65521u;
			B %= 65521u;
			Data += Chunk;
			Size -= Chunk;
		}
		return (B << 16) | A;
	}

	bool InflateRaw(const uint8_t* In, size_t InSize, std::vector<uint8_t>& Out, size_t MaxOutBytes, std::string& Error, size_t* OutConsumed)
	{
		using namespace inflate_detail;
		State S;
		S.In = In;
		S.InSize = InSize;
		S.Out = &Out;
		S.OutStart = Out.size();
		S.MaxOut = MaxOutBytes;
		int Last = 0;
		do
		{
			Last = S.Bits(1);
			const int Type = S.Bits(2);
			if (S.bFailed) { break; }
			const int Err = Type == 0 ? Stored(S) : Type == 1 ? Fixed(S) : Type == 2 ? Dynamic(S) : (S.Fail("invalid block type"), -1);
			if (Err != 0 || S.bFailed) { break; }
		} while (!Last);
		if (S.bFailed)
		{
			Out.resize(S.OutStart);
			Error = std::string("Invalid compressed data: ") + S.Why + ".";
			return false;
		}
		if (OutConsumed) { *OutConsumed = S.InPos; } // trailing bits of the last byte belong to the stream
		return true;
	}

	bool InflateZlib(const uint8_t* In, size_t InSize, std::vector<uint8_t>& Out, size_t MaxOutBytes, std::string& Error)
	{
		if (InSize < 6) { Error = "Invalid compressed data: zlib stream too short."; return false; }
		const unsigned Cmf = In[0], Flg = In[1];
		if ((Cmf & 0x0f) != 8 || (Cmf >> 4) > 7 || ((Cmf << 8) | Flg) % 31 != 0)
		{
			Error = "Invalid compressed data: not a zlib stream.";
			return false;
		}
		if (Flg & 0x20) { Error = "Invalid compressed data: zlib preset dictionaries are not supported."; return false; }
		const size_t Start = Out.size();
		size_t Used = 0;
		if (!InflateRaw(In + 2, InSize - 2, Out, MaxOutBytes, Error, &Used)) { return false; }
		const size_t TrailerPos = 2 + Used;
		if (TrailerPos + 4 > InSize)
		{
			Out.resize(Start);
			Error = "Invalid compressed data: missing zlib checksum.";
			return false;
		}
		const uint32_t Expected = (static_cast<uint32_t>(In[TrailerPos]) << 24) | (static_cast<uint32_t>(In[TrailerPos + 1]) << 16) |
			(static_cast<uint32_t>(In[TrailerPos + 2]) << 8) | static_cast<uint32_t>(In[TrailerPos + 3]);
		if (Adler32(Out.data() + Start, Out.size() - Start) != Expected)
		{
			Out.resize(Start);
			Error = "Invalid compressed data: zlib checksum mismatch.";
			return false;
		}
		return true;
	}
}
