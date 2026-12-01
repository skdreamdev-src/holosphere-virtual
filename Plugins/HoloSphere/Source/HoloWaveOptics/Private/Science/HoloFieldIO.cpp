#include "Science/HoloFieldIO.h"

#include "Science/HoloSha256.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#if defined(_WIN32)
#include <wchar.h>
#endif

namespace holo::wave
{
	namespace fieldio_detail
	{
		constexpr char kMagic[8] = { 'H', 'O', 'L', 'O', 'F', 'L', 'D', '1' };
		constexpr size_t kChunkSamples = 4096;

		inline void PutU32(uint8_t* P, uint32_t V) { for (int I = 0; I < 4; ++I) { P[I] = static_cast<uint8_t>(V >> (8 * I)); } }
		inline void PutU64(uint8_t* P, uint64_t V) { for (int I = 0; I < 8; ++I) { P[I] = static_cast<uint8_t>(V >> (8 * I)); } }
		inline void PutF64(uint8_t* P, double D) { uint64_t V; std::memcpy(&V, &D, 8); PutU64(P, V); }
		inline uint32_t GetU32(const uint8_t* P) { uint32_t V = 0; for (int I = 3; I >= 0; --I) { V = (V << 8) | P[I]; } return V; }
		inline uint64_t GetU64(const uint8_t* P) { uint64_t V = 0; for (int I = 7; I >= 0; --I) { V = (V << 8) | P[I]; } return V; }
		inline double GetF64(const uint8_t* P) { const uint64_t V = GetU64(P); double D; std::memcpy(&D, &V, 8); return D; }

#if defined(_WIN32)
		/** Strict UTF-8 -> UTF-16 conversion (rejects overlong forms, surrogates and truncated sequences). */
		bool Utf8ToWide(const std::string& In, std::wstring& Out)
		{
			Out.clear();
			size_t I = 0;
			while (I < In.size())
			{
				const uint8_t C = static_cast<uint8_t>(In[I]);
				uint32_t Cp = 0;
				int Extra = 0;
				if (C < 0x80) { Cp = C; }
				else if ((C & 0xE0) == 0xC0) { Cp = C & 0x1Fu; Extra = 1; }
				else if ((C & 0xF0) == 0xE0) { Cp = C & 0x0Fu; Extra = 2; }
				else if ((C & 0xF8) == 0xF0) { Cp = C & 0x07u; Extra = 3; }
				else { return false; }
				if (static_cast<size_t>(Extra) > In.size() - 1 - I) { return false; } // truncated sequence
				for (int K = 1; K <= Extra; ++K)
				{
					const uint8_t Cc = static_cast<uint8_t>(In[I + static_cast<size_t>(K)]);
					if ((Cc & 0xC0) != 0x80) { return false; }
					Cp = (Cp << 6) | (Cc & 0x3Fu);
				}
				const uint32_t MinCp[4] = { 0, 0x80, 0x800, 0x10000 };
				if (Cp < MinCp[Extra] || Cp > 0x10FFFF || (Cp >= 0xD800 && Cp <= 0xDFFF)) { return false; }
				if (Cp >= 0x10000)
				{
					Cp -= 0x10000;
					Out.push_back(static_cast<wchar_t>(0xD800 + (Cp >> 10)));
					Out.push_back(static_cast<wchar_t>(0xDC00 + (Cp & 0x3FF)));
				}
				else
				{
					Out.push_back(static_cast<wchar_t>(Cp));
				}
				I += static_cast<size_t>(Extra) + 1;
			}
			return true;
		}
#endif

		/** Opens a file with a UTF-8 path; returns nullptr on failure (bBadPath set for invalid UTF-8). */
		std::FILE* OpenFile(const std::string& Path, bool bWrite, bool& bBadPath)
		{
			bBadPath = false;
			if (Path.empty()) { return nullptr; }
			std::FILE* F = nullptr;
#if defined(_WIN32)
			std::wstring W;
			if (!Utf8ToWide(Path, W)) { bBadPath = true; return nullptr; }
			if (_wfopen_s(&F, W.c_str(), bWrite ? L"wb" : L"rb") != 0) { return nullptr; }
#else
			F = std::fopen(Path.c_str(), bWrite ? "wb" : "rb");
#endif
			return F;
		}

		void RemoveFile(const std::string& Path)
		{
#if defined(_WIN32)
			std::wstring W;
			if (Utf8ToWide(Path, W)) { _wremove(W.c_str()); }
#else
			std::remove(Path.c_str());
#endif
		}

		inline char LowerHex(char C) { return (C >= 'A' && C <= 'F') ? static_cast<char>(C - 'A' + 'a') : C; }
	}

	ValidationReport SaveFieldBinary(const std::string& Path, const Field2D& Field, std::string* OutSha256)
	{
		using namespace fieldio_detail;
		ValidationReport R;
		if (!Field.IsConsistent() || !std::isfinite(Field.WavelengthM) || !(Field.WavelengthM > 0.0) || !std::isfinite(Field.PlaneZM))
		{
			R.Error("wave.io.invalid_field", "Refusing to save an inconsistent field (grid, wavelength, plane or sample count invalid).");
			return R;
		}
		bool bBadPath = false;
		std::FILE* F = OpenFile(Path, true, bBadPath);
		if (F == nullptr)
		{
			if (bBadPath) { R.Error("wave.io.path_encoding", "Path is not valid UTF-8."); }
			else { R.Error("wave.io.open_failed", Format("Cannot open '%s' for writing; check that the directory exists and is writable.", Path.c_str())); }
			return R;
		}
		uint8_t Header[kFieldFileHeaderBytes] = {};
		std::memcpy(Header, kMagic, 8);
		PutU32(Header + 8, kFieldFileVersion);
		PutU32(Header + 12, kFieldFileHeaderBytes);
		PutU32(Header + 16, static_cast<uint32_t>(Field.Grid.Nx));
		PutU32(Header + 20, static_cast<uint32_t>(Field.Grid.Ny));
		PutF64(Header + 24, Field.Grid.DxM);
		PutF64(Header + 32, Field.Grid.DyM);
		PutF64(Header + 40, Field.WavelengthM);
		PutF64(Header + 48, Field.PlaneZM);
		PutU64(Header + 56, static_cast<uint64_t>(Field.Data.size()) * 16u);
		Sha256 Hash;
		Hash.Update(Header, sizeof(Header));
		bool bOk = std::fwrite(Header, 1, sizeof(Header), F) == sizeof(Header);
		std::vector<uint8_t> Buf(kChunkSamples * 16u);
		for (size_t Start = 0; bOk && Start < Field.Data.size(); Start += kChunkSamples)
		{
			const size_t N = std::min(kChunkSamples, Field.Data.size() - Start);
			for (size_t K = 0; K < N; ++K)
			{
				PutF64(Buf.data() + 16 * K, Field.Data[Start + K].real());
				PutF64(Buf.data() + 16 * K + 8, Field.Data[Start + K].imag());
			}
			Hash.Update(Buf.data(), 16 * N);
			bOk = std::fwrite(Buf.data(), 1, 16 * N, F) == 16 * N;
		}
		const std::array<uint8_t, 32> Digest = Hash.Finish();
		bOk = bOk && std::fwrite(Digest.data(), 1, Digest.size(), F) == Digest.size();
		bOk = (std::fclose(F) == 0) && bOk;
		if (!bOk)
		{
			RemoveFile(Path);
			R.Error("wave.io.write_failed", Format("Writing '%s' failed (disk full or I/O error); the partial file was removed.", Path.c_str()));
			return R;
		}
		if (OutSha256 != nullptr) { *OutSha256 = Sha256::ToHex(Digest); }
		return R;
	}

	ValidationReport LoadFieldBinary(const std::string& Path, Field2D& OutField, const std::string& ExpectedSha256, uint64_t MaxBytes)
	{
		using namespace fieldio_detail;
		OutField = Field2D();
		ValidationReport R;
		bool bBadPath = false;
		std::FILE* F = OpenFile(Path, false, bBadPath);
		if (F == nullptr)
		{
			if (bBadPath) { R.Error("wave.io.path_encoding", "Path is not valid UTF-8."); }
			else { R.Error("wave.io.open_failed", Format("Cannot open '%s' for reading.", Path.c_str())); }
			return R;
		}
		struct Closer { std::FILE* Handle; ~Closer() { std::fclose(Handle); } } AutoClose{ F };

		uint8_t Header[kFieldFileHeaderBytes];
		if (std::fread(Header, 1, sizeof(Header), F) != sizeof(Header))
		{
			R.Error("wave.io.truncated", "File is shorter than the 64-byte header.");
			return R;
		}
		if (std::memcmp(Header, kMagic, 8) != 0)
		{
			R.Error("wave.io.bad_magic", "Not a HOLOSPHERE field file (magic 'HOLOFLD1' missing).");
			return R;
		}
		const uint32_t Version = GetU32(Header + 8);
		if (Version != kFieldFileVersion)
		{
			R.Error("wave.io.unsupported_version", Format("Field file version %u is not supported (expected %u).", Version, kFieldFileVersion));
			return R;
		}
		const int32_t Nx = static_cast<int32_t>(GetU32(Header + 16));
		const int32_t Ny = static_cast<int32_t>(GetU32(Header + 20));
		GridSpec G;
		G.Nx = Nx;
		G.Ny = Ny;
		G.DxM = GetF64(Header + 24);
		G.DyM = GetF64(Header + 32);
		const double Lambda = GetF64(Header + 40);
		const double PlaneZ = GetF64(Header + 48);
		const uint64_t Payload = GetU64(Header + 56);
		if (GetU32(Header + 12) != kFieldFileHeaderBytes || !G.IsValid() || !std::isfinite(Lambda) || !(Lambda > 0.0) || !std::isfinite(PlaneZ)
			|| Payload != static_cast<uint64_t>(G.Count()) * 16u)
		{
			R.Error("wave.io.invalid_header", Format("Header is inconsistent (N = %d x %d, dx = %g, dy = %g, lambda = %g, payload %llu bytes).",
				Nx, Ny, G.DxM, G.DyM, Lambda, static_cast<unsigned long long>(Payload)));
			return R;
		}
		if (Payload > MaxBytes)
		{
			R.Error("wave.resource.memory_limit", Format("Field needs %.1f MiB, above the limit %.1f MiB.", static_cast<double>(Payload) / 1048576.0,
				static_cast<double>(MaxBytes) / 1048576.0));
			return R;
		}
		Sha256 Hash;
		Hash.Update(Header, sizeof(Header));
		std::vector<Complex> Data(G.Count());
		std::vector<uint8_t> Buf(kChunkSamples * 16u);
		for (size_t Start = 0; Start < Data.size(); Start += kChunkSamples)
		{
			const size_t N = std::min(kChunkSamples, Data.size() - Start);
			if (std::fread(Buf.data(), 1, 16 * N, F) != 16 * N)
			{
				R.Error("wave.io.truncated", Format("Payload ends after %llu of %llu samples.", static_cast<unsigned long long>(Start),
					static_cast<unsigned long long>(Data.size())));
				return R;
			}
			Hash.Update(Buf.data(), 16 * N);
			for (size_t K = 0; K < N; ++K) { Data[Start + K] = Complex(GetF64(Buf.data() + 16 * K), GetF64(Buf.data() + 16 * K + 8)); }
		}
		uint8_t Stored[32];
		if (std::fread(Stored, 1, sizeof(Stored), F) != sizeof(Stored))
		{
			R.Error("wave.io.truncated", "Checksum trailer is missing or truncated.");
			return R;
		}
		if (std::fgetc(F) != EOF)
		{
			R.Error("wave.io.trailing_data", "Unexpected bytes after the checksum trailer.");
			return R;
		}
		const std::array<uint8_t, 32> Digest = Hash.Finish();
		if (std::memcmp(Digest.data(), Stored, 32) != 0)
		{
			R.Error("wave.io.checksum_mismatch", "SHA-256 of the header and payload does not match the stored checksum; the file is corrupt.");
			return R;
		}
		const std::string Hex = Sha256::ToHex(Digest);
		if (!ExpectedSha256.empty())
		{
			bool bSame = ExpectedSha256.size() == Hex.size();
			for (size_t K = 0; bSame && K < Hex.size(); ++K) { bSame = LowerHex(ExpectedSha256[K]) == Hex[K]; }
			if (!bSame)
			{
				R.Error("wave.io.expected_checksum_mismatch", Format("File checksum %s differs from the expected %s recorded in the project.",
					Hex.c_str(), ExpectedSha256.c_str()));
				return R;
			}
		}
		for (const Complex& V : Data)
		{
			if (!IsFinite(V)) { R.Error("wave.io.non_finite", "File contains non-finite samples."); return R; }
		}
		OutField.Grid = G;
		OutField.WavelengthM = Lambda;
		OutField.PlaneZM = PlaneZ;
		OutField.Data = std::move(Data);
		return R;
	}
}
