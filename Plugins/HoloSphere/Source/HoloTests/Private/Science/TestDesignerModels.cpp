// Model import beyond OBJ: DEFLATE/zlib decoder, glTF 2.0 and binary FBX readers, format dispatch.
// Fixtures are built in memory so the tests document the exact bytes they rely on.
#include "Science/HoloTest.h"

#include "Science/HoloInflate.h"
#include "Science/HoloMeshImport.h"

#include <cstring>

using holo::mesh::MeshData;

namespace
{
	// zlib.compressobj level/strategy for the Dynamic case, 3000 bytes of DeterministicText
	static const uint8_t kDynamic[] = {
		0x78, 0xda, 0x8d, 0x96, 0x6b, 0x4e, 0xc4, 0x30, 0x0c, 0x84, 0xaf, 0xd2, 0xab, 0x15, 0x51, 0x58, 0xa4, 0xc2, 0x22, 0x56, 0xa2, 0xd7, 0x07, 0x12,
		0x54, 0x4f, 0x3e, 0x8f, 0xa3, 0xfe, 0xa9, 0x9a, 0xc4, 0xcf, 0x19, 0xdb, 0xc9, 0xb1, 0x7e, 0x6f, 0xcb, 0xbe, 0x7d, 0x3c, 0x96, 0x97, 0xb7, 0x6d,
		0x7f, 0x5e, 0x8e, 0xbf, 0x75, 0xff, 0xd5, 0xef, 0xe7, 0x6d, 0x7d, 0xfc, 0xcb, 0xdd, 0xee, 0xfb, 0xfd, 0xf5, 0x6b, 0x7d, 0x57, 0xad, 0x7e, 0x7c,
		0x9e, 0x5c, 0x10, 0x49, 0x7e, 0x9e, 0xb6, 0xdf, 0xdd, 0x2e, 0xd4, 0x7e, 0x9b, 0x6a, 0x7c, 0x46, 0x93, 0x4d, 0xe2, 0x38, 0x43, 0xc7, 0xf2, 0x94,
		0xed, 0x96, 0x2f, 0xc4, 0x89, 0xfd, 0xbe, 0x4c, 0xda, 0x12, 0x62, 0x36, 0x91, 0x44, 0x22, 0x76, 0x35, 0x27, 0x79, 0x43, 0x55, 0xce, 0x43, 0x55,
		0x62, 0x10, 0x6c, 0x9a, 0x10, 0xd2, 0xaf, 0x51, 0xa6, 0x8c, 0xd7, 0x11, 0xf3, 0xba, 0xd1, 0x2c, 0x8c, 0xf6, 0x48, 0x92, 0x05, 0x2f, 0x81, 0x2e,
		0xaa, 0x48, 0x3f, 0x82, 0x8c, 0xbc, 0x9a, 0xf5, 0x0c, 0xf2, 0xf9, 0xd3, 0xce, 0x41, 0xbb, 0x86, 0x1d, 0x08, 0x86, 0x90, 0x9c, 0x14, 0x04, 0xab,
		0x85, 0x82, 0xb4, 0xb0, 0x99, 0xcc, 0x15, 0x79, 0x06, 0x50, 0x0e, 0xc6, 0x48, 0x79, 0x92, 0xed, 0x58, 0xfc, 0xc0, 0xdb, 0x97, 0x58, 0xa4, 0x6d,
		0xcb, 0x8c, 0x35, 0xe0, 0x77, 0x4d, 0x70, 0xae, 0xf4, 0x5c, 0x28, 0x6c, 0xe7, 0x59, 0xbd, 0x05, 0xf7, 0x05, 0xf4, 0x75, 0xd3, 0x24, 0xcc, 0xab,
		0xc6, 0x04, 0x28, 0x97, 0x07, 0x56, 0xf8, 0x97, 0x75, 0x04, 0x3c, 0x16, 0xa4, 0x68, 0xa3, 0x1d, 0x24, 0xfd, 0x32, 0x08, 0xe1, 0x80, 0x43, 0x27,
		0x74, 0xb8, 0x39, 0x12, 0x33, 0xae, 0x22, 0x26, 0x76, 0x7f, 0xaa, 0x7f, 0xc3, 0xaf, 0x6d, 0xeb, 0x70, 0x2c, 0x70, 0x30, 0x26, 0x0a, 0x11, 0x1b,
		0x51, 0x22, 0xc8, 0x6e, 0xbc, 0x05, 0xda, 0x92, 0x86, 0xab, 0xb9, 0x2a, 0x93, 0x89, 0x3f, 0x05, 0xc2, 0x67, 0xe4, 0x1c, 0x59, 0xe2, 0x66, 0x74,
		0xa4, 0xd1, 0x64, 0x86, 0xc2, 0xb8, 0x02, 0xed, 0x55, 0x13, 0xe2, 0xc3, 0xa1, 0x0c, 0xfc, 0x5c, 0x55, 0xa0, 0x97, 0x8b, 0x21, 0x29, 0xc4, 0xb9,
		0x7b, 0x61, 0x0c, 0x7b, 0x32, 0x34, 0x79, 0xc9, 0x25, 0x77, 0x85, 0x5d, 0xb1, 0x83, 0xea, 0x50, 0xee, 0xe8, 0xcd, 0x0c, 0x41, 0x89, 0x8a, 0x25,
		0xe5, 0xde, 0x13, 0x6c, 0x7a, 0xc3, 0x1b, 0x5b, 0x5b, 0x60, 0x4c, 0x6f, 0x27, 0x4e, 0x3a, 0xbc, 0x74, 0x50, 0xda, 0xf5, 0x63, 0xc9, 0x4e, 0xc1,
		0x29, 0x1b, 0x7c, 0x4d, 0xd0, 0xa9, 0xab, 0xd7, 0xa2, 0x34, 0x7d, 0x4f, 0x25, 0x37, 0xbe, 0xe1, 0xe8, 0xd2, 0xf4, 0x98, 0x60, 0x59, 0x01, 0x92,
		0x1e, 0x8e, 0xbc, 0x6a, 0xc9, 0x04, 0x2b, 0xcc, 0x64, 0x44, 0xd2, 0xcb, 0x49, 0x6b, 0x51, 0x9c, 0x33, 0xc2, 0xf0, 0x30, 0xd2, 0x4c, 0x8b, 0x33,
		0x01, 0x49, 0xa3, 0x09, 0xfe, 0x00, 0x9c, 0xfd, 0x46, 0x83,
	};
	// zlib.compressobj level/strategy for the Fixed case, 3000 bytes of DeterministicText
	static const uint8_t kFixed[] = {
		0x78, 0x01, 0x2b, 0x4f, 0x2c, 0x4b, 0x55, 0xc8, 0x49, 0xcd, 0x2b, 0x56, 0x48, 0xcb, 0x4c, 0xcd, 0x49, 0x51, 0x28, 0x07, 0xf1, 0x21, 0x4c, 0x64,
		0xb2, 0x20, 0x23, 0xb1, 0x18, 0xaa, 0x2e, 0x23, 0x3f, 0x27, 0x3f, 0xbd, 0x28, 0x31, 0x17, 0x59, 0x17, 0x44, 0x1a, 0x2e, 0x43, 0x84, 0x12, 0x0c,
		0x7b, 0x92, 0x52, 0x81, 0xa2, 0x10, 0x45, 0x60, 0x26, 0x58, 0x2b, 0x82, 0x40, 0x35, 0x12, 0xac, 0xa2, 0x1c, 0xee, 0x74, 0x34, 0x2e, 0x5c, 0x2d,
		0xc4, 0x64, 0x22, 0xdc, 0x89, 0x26, 0x0e, 0xe1, 0x62, 0xe8, 0x46, 0x72, 0x22, 0xa6, 0x11, 0x18, 0x4a, 0x10, 0x6e, 0x47, 0x36, 0x0e, 0xc9, 0xdf,
		0x68, 0x5a, 0x91, 0xe4, 0x11, 0x5a, 0x91, 0xdc, 0x80, 0x14, 0x36, 0x60, 0x45, 0x68, 0xde, 0xc7, 0x1d, 0xca, 0xe8, 0x6a, 0xb0, 0xeb, 0x41, 0x32,
		0x1e, 0x59, 0x00, 0x6c, 0x02, 0xaa, 0x79, 0xe8, 0x91, 0x84, 0x35, 0xf0, 0x30, 0x02, 0x1d, 0x49, 0x2b, 0x9a, 0xf7, 0x11, 0x8e, 0x44, 0xf8, 0x0b,
		0x6c, 0x3a, 0x66, 0x20, 0xc3, 0x19, 0x60, 0x79, 0xb4, 0x68, 0x47, 0x76, 0x36, 0x22, 0x04, 0x11, 0x8a, 0x90, 0x64, 0x70, 0x44, 0x30, 0xb2, 0x09,
		0x38, 0x22, 0x0d, 0x61, 0x26, 0x86, 0x71, 0x38, 0xfc, 0x89, 0x08, 0x28, 0x6c, 0xc1, 0x88, 0xf0, 0x32, 0x1e, 0xdf, 0xa2, 0x26, 0x7e, 0xb4, 0xf0,
		0xc6, 0x9e, 0xc4, 0x10, 0xde, 0xc6, 0x9a, 0xcc, 0xd0, 0xd3, 0x00, 0x76, 0x51, 0x2c, 0x8e, 0xc3, 0x96, 0xf4, 0xb0, 0x39, 0x05, 0x3d, 0x3b, 0xe3,
		0x4b, 0x6f, 0x88, 0xb8, 0xc7, 0x11, 0xf4, 0xb8, 0x33, 0x0d, 0x46, 0x98, 0xe3, 0xca, 0x98, 0x68, 0x81, 0x42, 0x74, 0x81, 0x85, 0xb0, 0x1f, 0x89,
		0x8f, 0x70, 0x30, 0x6a, 0x82, 0x44, 0xd2, 0x8d, 0x96, 0x1d, 0x90, 0xbc, 0x8f, 0xd3, 0x11, 0x48, 0x71, 0x80, 0x5e, 0xe8, 0x20, 0xf4, 0xa0, 0x0b,
		0xa2, 0x46, 0x0c, 0x2a, 0x0f, 0xe1, 0x26, 0xf4, 0xdc, 0x8f, 0x91, 0xfe, 0xb1, 0xc4, 0x2f, 0xd6, 0x6c, 0x8d, 0xb0, 0x18, 0x29, 0x38, 0xd0, 0xdd,
		0x84, 0xae, 0x08, 0x3d, 0x6c, 0x90, 0x34, 0xa1, 0x07, 0x32, 0xb6, 0xe2, 0x0d, 0x11, 0xda, 0x48, 0xde, 0xc0, 0x96, 0xe6, 0x70, 0xf9, 0x04, 0x8f,
		0x7d, 0xc8, 0x01, 0x81, 0xdd, 0x47, 0xd8, 0x2c, 0xc2, 0x1a, 0x71, 0xf8, 0xa2, 0x03, 0xa3, 0x68, 0xc2, 0x52, 0x28, 0xa0, 0xf2, 0xd0, 0xa2, 0x1d,
		0x57, 0x26, 0x44, 0x23, 0xd0, 0x0b, 0x65, 0xb4, 0xf0, 0xc3, 0x96, 0x2a, 0xd0, 0xf2, 0x32, 0x8e, 0x42, 0x12, 0x29, 0xe2, 0xb0, 0xd5, 0x0b, 0xa8,
		0xce, 0xc6, 0x53, 0x68, 0xa2, 0x57, 0x72, 0x18, 0xd6, 0xe1, 0x30, 0x17, 0xc9, 0x1c, 0xb4, 0xd4, 0x81, 0x1c, 0x77, 0xe8, 0xb6, 0x61, 0x29, 0x04,
		0x91, 0x5c, 0x85, 0x9e, 0xa4, 0xb0, 0xb5, 0x27, 0xd0, 0x33, 0x3d, 0x96, 0x78, 0x43, 0xcf, 0xda, 0x48, 0xc1, 0x88, 0xd1, 0x76, 0x42, 0x2f, 0xe9,
		0xd0, 0x5a, 0x3a, 0x68, 0x49, 0x1b, 0x77, 0x63, 0x09, 0x6b, 0x29, 0x88, 0x37, 0x36, 0xd0, 0x5b, 0x13, 0xe8, 0x96, 0x62, 0x4b, 0xaf, 0x38, 0x92,
		0x26, 0xf6, 0x3c, 0x85, 0x61, 0x0d, 0xf6, 0x0c, 0x87, 0x6e, 0x25, 0x96, 0x3c, 0x86, 0x14, 0x96, 0xb8, 0x02, 0x04, 0xa3, 0xe1, 0x88, 0x5e, 0xd5,
		0xa2, 0xc7, 0x04, 0x7a, 0x0a, 0xc3, 0xe2, 0x23, 0xf4, 0x48, 0xc7, 0x59, 0xd2, 0x62, 0x0d, 0x45, 0xfc, 0x31, 0x82, 0xee, 0x3c, 0xb4, 0x22, 0x0d,
		0x4b, 0x16, 0x47, 0xf7, 0x00, 0x92, 0x37, 0xc0, 0x0a, 0x01, 0x9c, 0xfd, 0x46, 0x83,
	};
	// zlib.compressobj level/strategy for the Stored case, 300 bytes of DeterministicText
	static const uint8_t kStored[] = {
		0x78, 0x01, 0x01, 0x2c, 0x01, 0xd3, 0xfe, 0x77, 0x61, 0x76, 0x65, 0x20, 0x6c, 0x65, 0x6e, 0x73, 0x20, 0x66, 0x69, 0x65, 0x6c, 0x64, 0x20, 0x77,
		0x61, 0x76, 0x65, 0x20, 0x66, 0x69, 0x65, 0x6c, 0x64, 0x20, 0x66, 0x69, 0x65, 0x6c, 0x64, 0x20, 0x66, 0x69, 0x65, 0x6c, 0x64, 0x20, 0x70, 0x68,
		0x61, 0x73, 0x65, 0x20, 0x6c, 0x65, 0x6e, 0x73, 0x20, 0x68, 0x6f, 0x6c, 0x6f, 0x67, 0x72, 0x61, 0x6d, 0x20, 0x6c, 0x65, 0x6e, 0x73, 0x20, 0x66,
		0x69, 0x65, 0x6c, 0x64, 0x20, 0x70, 0x68, 0x61, 0x73, 0x65, 0x20, 0x68, 0x6f, 0x6c, 0x6f, 0x67, 0x72, 0x61, 0x6d, 0x20, 0x68, 0x6f, 0x6c, 0x6f,
		0x67, 0x72, 0x61, 0x6d, 0x20, 0x6c, 0x65, 0x6e, 0x73, 0x20, 0x66, 0x69, 0x65, 0x6c, 0x64, 0x20, 0x70, 0x68, 0x61, 0x73, 0x65, 0x20, 0x68, 0x6f,
		0x6c, 0x6f, 0x67, 0x72, 0x61, 0x6d, 0x20, 0x77, 0x61, 0x76, 0x65, 0x20, 0x66, 0x69, 0x65, 0x6c, 0x64, 0x20, 0x66, 0x69, 0x65, 0x6c, 0x64, 0x20,
		0x62, 0x65, 0x61, 0x6d, 0x20, 0x70, 0x68, 0x61, 0x73, 0x65, 0x20, 0x62, 0x65, 0x61, 0x6d, 0x20, 0x6c, 0x65, 0x6e, 0x73, 0x20, 0x6c, 0x65, 0x6e,
		0x73, 0x20, 0x6c, 0x65, 0x6e, 0x73, 0x20, 0x68, 0x6f, 0x6c, 0x6f, 0x67, 0x72, 0x61, 0x6d, 0x20, 0x6c, 0x65, 0x6e, 0x73, 0x20, 0x62, 0x65, 0x61,
		0x6d, 0x20, 0x77, 0x61, 0x76, 0x65, 0x20, 0x6c, 0x65, 0x6e, 0x73, 0x20, 0x62, 0x65, 0x61, 0x6d, 0x20, 0x77, 0x61, 0x76, 0x65, 0x20, 0x6c, 0x65,
		0x6e, 0x73, 0x20, 0x68, 0x6f, 0x6c, 0x6f, 0x67, 0x72, 0x61, 0x6d, 0x20, 0x66, 0x69, 0x65, 0x6c, 0x64, 0x20, 0x6c, 0x65, 0x6e, 0x73, 0x20, 0x66,
		0x69, 0x65, 0x6c, 0x64, 0x20, 0x70, 0x68, 0x61, 0x73, 0x65, 0x20, 0x68, 0x6f, 0x6c, 0x6f, 0x67, 0x72, 0x61, 0x6d, 0x20, 0x68, 0x6f, 0x6c, 0x6f,
		0x67, 0x72, 0x61, 0x6d, 0x20, 0x70, 0x68, 0x61, 0x73, 0x65, 0x20, 0x68, 0x6f, 0x6c, 0x6f, 0x67, 0x72, 0x61, 0x6d, 0x20, 0x70, 0x68, 0x61, 0x73,
		0x65, 0x20, 0x66, 0x69, 0x65, 0x6c, 0x64, 0x20, 0x6c, 0x65, 0x6e, 0x73, 0x20, 0x66, 0x69, 0x65, 0x6c, 0x64, 0x20, 0xbf, 0x5b, 0x6e, 0x14,
	};

	std::vector<uint8_t> DeterministicText(size_t N)
	{
		static const char* Words[] = { "wave ", "field ", "phase ", "hologram ", "lens ", "beam " };
		std::vector<uint8_t> Out;
		uint32_t X = 12345;
		while (Out.size() < N)
		{
			X = (X * 1103515245u + 12345u) & 0x7fffffffu;
			const char* W = Words[(X >> 16) % 6];
			Out.insert(Out.end(), W, W + std::strlen(W));
		}
		Out.resize(N);
		return Out;
	}

	template <typename T>
	void Put(std::vector<uint8_t>& B, T V)
	{
		uint8_t Tmp[sizeof(T)];
		std::memcpy(Tmp, &V, sizeof(T));
		B.insert(B.end(), Tmp, Tmp + sizeof(T));
	}

	/** zlib stream holding the data in one stored DEFLATE block (valid zlib, exercises the FBX compressed-array path). */
	std::vector<uint8_t> ZlibStored(const std::vector<uint8_t>& Data)
	{
		std::vector<uint8_t> Z = { 0x78, 0x01, 0x01 };
		const uint16_t Len = static_cast<uint16_t>(Data.size());
		Put<uint16_t>(Z, Len);
		Put<uint16_t>(Z, static_cast<uint16_t>(~Len));
		Z.insert(Z.end(), Data.begin(), Data.end());
		const uint32_t A = holo::compress::Adler32(Data.data(), Data.size());
		Z.push_back(static_cast<uint8_t>(A >> 24));
		Z.push_back(static_cast<uint8_t>(A >> 16));
		Z.push_back(static_cast<uint8_t>(A >> 8));
		Z.push_back(static_cast<uint8_t>(A));
		return Z;
	}

	std::string Base64(const std::vector<uint8_t>& In)
	{
		static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
		std::string Out;
		for (size_t I = 0; I < In.size(); I += 3)
		{
			const uint32_t V = (static_cast<uint32_t>(In[I]) << 16) | (I + 1 < In.size() ? static_cast<uint32_t>(In[I + 1]) << 8 : 0u) | (I + 2 < In.size() ? static_cast<uint32_t>(In[I + 2]) : 0u);
			Out += T[(V >> 18) & 63];
			Out += T[(V >> 12) & 63];
			Out += I + 1 < In.size() ? T[(V >> 6) & 63] : '=';
			Out += I + 2 < In.size() ? T[V & 63] : '=';
		}
		return Out;
	}

	/** Quad in the glTF XY plane (front +Z): 30 mm wide, 10 mm high; normals +Z; uint16 indices. 48 + 48 + 12 bytes. */
	std::vector<uint8_t> QuadBuffer()
	{
		std::vector<uint8_t> B;
		const float P[4][3] = { { 0, 0, 0 }, { 0.03f, 0, 0 }, { 0.03f, 0.01f, 0 }, { 0, 0.01f, 0 } };
		for (const auto& V : P) { for (float C : V) { Put(B, C); } }
		for (int I = 0; I < 4; ++I) { Put(B, 0.0f); Put(B, 0.0f); Put(B, 1.0f); }
		const uint16_t Idx[6] = { 0, 1, 2, 0, 2, 3 };
		for (uint16_t I : Idx) { Put(B, I); }
		return B;
	}

	std::string QuadJson(const std::string& BufferUri, const std::string& NodeExtra, const std::string& Extra = std::string())
	{
		return std::string("{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],") +
			"\"nodes\":[{\"mesh\":0" + NodeExtra + "}]," +
			"\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1},\"indices\":2}]}]," +
			"\"buffers\":[{" + BufferUri + "\"byteLength\":108}]," +
			"\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":48},{\"buffer\":0,\"byteOffset\":48,\"byteLength\":48},{\"buffer\":0,\"byteOffset\":96,\"byteLength\":12}]," +
			"\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":4,\"type\":\"VEC3\"},{\"bufferView\":1,\"componentType\":5126,\"count\":4,\"type\":\"VEC3\"},{\"bufferView\":2,\"componentType\":5123,\"count\":6,\"type\":\"SCALAR\"}]" +
			Extra + "}";
	}

	std::vector<uint8_t> Glb(std::string Json, std::vector<uint8_t> Bin, uint32_t Version = 2)
	{
		while (Json.size() % 4) { Json += ' '; }
		while (Bin.size() % 4) { Bin.push_back(0); }
		std::vector<uint8_t> B;
		Put<uint32_t>(B, 0x46546C67u);
		Put<uint32_t>(B, Version);
		Put<uint32_t>(B, static_cast<uint32_t>(12 + 8 + Json.size() + 8 + Bin.size()));
		Put<uint32_t>(B, static_cast<uint32_t>(Json.size()));
		Put<uint32_t>(B, 0x4E4F534Au);
		B.insert(B.end(), Json.begin(), Json.end());
		Put<uint32_t>(B, static_cast<uint32_t>(Bin.size()));
		Put<uint32_t>(B, 0x004E4942u);
		B.insert(B.end(), Bin.begin(), Bin.end());
		return B;
	}

	holo::ValidationReport ParseText(const std::string& Json, MeshData& M, const holo::mesh::ResourceResolver& Resolve = nullptr)
	{
		return holo::mesh::ParseGltf(reinterpret_cast<const uint8_t*>(Json.data()), Json.size(), Resolve, M);
	}

	/** True when every triangle's geometric normal agrees with its stored vertex normals (winding preserved). */
	bool WindingMatchesNormals(const MeshData& M)
	{
		for (size_t I = 0; I + 2 < M.Indices.size(); I += 3)
		{
			const holo::Vec3& A = M.Positions[M.Indices[I]];
			const holo::Vec3 Fn = (M.Positions[M.Indices[I + 1]] - A).Cross(M.Positions[M.Indices[I + 2]] - A);
			if (Fn.Dot(M.Normals[M.Indices[I]]) <= 0.0) { return false; }
		}
		return !M.Indices.empty();
	}

	using Bytes = std::vector<uint8_t>;

	/** Minimal binary FBX writer for tests (64-bit node records from 7.5, 32-bit before). */
	struct FbxWriter
	{
		Bytes B;
		std::vector<size_t> Open;
		uint32_t Version = 7500;

		explicit FbxWriter(uint32_t InVersion) : Version(InVersion)
		{
			const char Magic[] = "Kaydara FBX Binary  ";
			B.insert(B.end(), Magic, Magic + 20);
			B.push_back(0);
			B.push_back(0x1A);
			B.push_back(0);
			Put<uint32_t>(B, Version);
		}
		bool Wide() const { return Version >= 7500; }
		size_t NullSize() const { return Wide() ? 25 : 13; }
		void Begin(const std::string& Name, const std::vector<Bytes>& Props)
		{
			Open.push_back(B.size());
			size_t PropBytes = 0;
			for (const Bytes& P : Props) { PropBytes += P.size(); }
			if (Wide()) { Put<uint64_t>(B, 0); Put<uint64_t>(B, Props.size()); Put<uint64_t>(B, PropBytes); }
			else { Put<uint32_t>(B, 0); Put<uint32_t>(B, static_cast<uint32_t>(Props.size())); Put<uint32_t>(B, static_cast<uint32_t>(PropBytes)); }
			B.push_back(static_cast<uint8_t>(Name.size()));
			B.insert(B.end(), Name.begin(), Name.end());
			for (const Bytes& P : Props) { B.insert(B.end(), P.begin(), P.end()); }
		}
		void End(bool bNullRecord = true)
		{
			if (bNullRecord) { B.insert(B.end(), NullSize(), 0); }
			const size_t Start = Open.back();
			Open.pop_back();
			const uint64_t EndOffset = B.size();
			if (Wide()) { std::memcpy(&B[Start], &EndOffset, 8); }
			else { const uint32_t E = static_cast<uint32_t>(EndOffset); std::memcpy(&B[Start], &E, 4); }
		}
		void Leaf(const std::string& Name, const std::vector<Bytes>& Props) { Begin(Name, Props); End(false); }
		Bytes Finish()
		{
			B.insert(B.end(), NullSize(), 0);
			B.insert(B.end(), 160, 0); // footer
			return B;
		}

		static Bytes S(const std::string& V) { Bytes P = { 'S' }; Put<uint32_t>(P, static_cast<uint32_t>(V.size())); P.insert(P.end(), V.begin(), V.end()); return P; }
		static Bytes L(int64_t V) { Bytes P = { 'L' }; Put(P, V); return P; }
		static Bytes I(int32_t V) { Bytes P = { 'I' }; Put(P, V); return P; }
		static Bytes D(double V) { Bytes P = { 'D' }; Put(P, V); return P; }
		static Bytes Array(char Type, uint32_t Count, const Bytes& Raw, bool bCompress)
		{
			const Bytes Data = bCompress ? ZlibStored(Raw) : Raw;
			Bytes P = { static_cast<uint8_t>(Type) };
			Put<uint32_t>(P, Count);
			Put<uint32_t>(P, bCompress ? 1u : 0u);
			Put<uint32_t>(P, static_cast<uint32_t>(Data.size()));
			P.insert(P.end(), Data.begin(), Data.end());
			return P;
		}
		static Bytes ArrD(const std::vector<double>& V, bool bCompress)
		{
			Bytes Raw;
			for (double X : V) { Put(Raw, X); }
			return Array('d', static_cast<uint32_t>(V.size()), Raw, bCompress);
		}
		static Bytes ArrI(const std::vector<int32_t>& V, bool bCompress)
		{
			Bytes Raw;
			for (int32_t X : V) { Put(Raw, X); }
			return Array('i', static_cast<uint32_t>(V.size()), Raw, bCompress);
		}
		void PInt(const std::string& Name, int32_t V) { Leaf("P", { S(Name), S("int"), S("Integer"), S(""), I(V) }); }
		void PDouble(const std::string& Name, double V) { Leaf("P", { S(Name), S("double"), S("Number"), S(""), D(V) }); }
		void PVec(const std::string& Name, double X, double Y, double Z) { Leaf("P", { S(Name), S("Lcl Translation"), S(""), S("A"), D(X), D(Y), D(Z) }); }
	};

	/** One quad Geometry under a Model (optionally under a scaled parent), plus a Material (ignored). */
	struct FbxScene
	{
		int Up = 1, Front = 2, FrontSign = 1, Coord = 0;
		double UnitCm = 100.0;
		std::vector<double> Verts = { 0, 0, 0, 0.03, 0, 0, 0.03, 0.01, 0, 0, 0.01, 0 }; // quad in the file's XY plane
		std::vector<int32_t> Poly = { 0, 1, 2, ~3 };
		bool bNormals = true;
		double Tz = 0, Ty = 0, Rz = 0, PreRz = 0;
		bool bRotationActive = false;
		double ParentScale = 1.0;
		uint32_t Version = 7500;
		bool bCompress = true;

		Bytes Build() const
		{
			FbxWriter W(Version);
			W.Begin("GlobalSettings", {});
			W.Leaf("Version", { FbxWriter::I(1000) });
			W.Begin("Properties70", {});
			W.PInt("UpAxis", Up);
			W.PInt("UpAxisSign", 1);
			W.PInt("FrontAxis", Front);
			W.PInt("FrontAxisSign", FrontSign);
			W.PInt("CoordAxis", Coord);
			W.PInt("CoordAxisSign", 1);
			W.PDouble("UnitScaleFactor", UnitCm);
			W.End();
			W.End();
			W.Begin("Objects", {});
			W.Begin("Geometry", { FbxWriter::L(100), FbxWriter::S(std::string("Quad\x00\x01Geometry", 14)), FbxWriter::S("Mesh") });
			W.Leaf("Vertices", { FbxWriter::ArrD(Verts, bCompress) });
			W.Leaf("PolygonVertexIndex", { FbxWriter::ArrI(Poly, bCompress) });
			if (bNormals)
			{
				std::vector<double> N;
				for (size_t K = 0; K < Poly.size(); ++K) { N.push_back(0.0); N.push_back(0.0); N.push_back(1.0); }
				W.Begin("LayerElementNormal", { FbxWriter::I(0) });
				W.Leaf("MappingInformationType", { FbxWriter::S("ByPolygonVertex") });
				W.Leaf("ReferenceInformationType", { FbxWriter::S("Direct") });
				W.Leaf("Normals", { FbxWriter::ArrD(N, false) });
				W.End();
			}
			W.Begin("LayerElementUV", { FbxWriter::I(0) });
			W.Leaf("MappingInformationType", { FbxWriter::S("ByPolygonVertex") });
			W.Leaf("ReferenceInformationType", { FbxWriter::S("IndexToDirect") });
			W.Leaf("UV", { FbxWriter::ArrD({ 0, 0, 1, 0, 1, 1, 0, 1 }, false) });
			std::vector<int32_t> UvIndex;
			for (int32_t V : Poly) { UvIndex.push_back(V < 0 ? ~V : V); }
			W.Leaf("UVIndex", { FbxWriter::ArrI(UvIndex, false) });
			W.End();
			W.End(); // Geometry
			W.Begin("Model", { FbxWriter::L(200), FbxWriter::S("Part"), FbxWriter::S("Mesh") });
			W.Begin("Properties70", {});
			W.PVec("Lcl Translation", 0, Ty, Tz);
			W.PVec("Lcl Rotation", 0, 0, Rz);
			if (PreRz != 0) { W.PVec("PreRotation", 0, 0, PreRz); }
			if (bRotationActive) { W.PInt("RotationActive", 1); }
			W.End();
			W.End();
			if (ParentScale != 1.0)
			{
				W.Begin("Model", { FbxWriter::L(300), FbxWriter::S("Assembly"), FbxWriter::S("Null") });
				W.Begin("Properties70", {});
				W.PVec("Lcl Scaling", ParentScale, ParentScale, ParentScale);
				W.End();
				W.End();
			}
			W.Begin("Material", { FbxWriter::L(400), FbxWriter::S("Paint"), FbxWriter::S("") });
			W.End();
			W.End(); // Objects
			W.Begin("Connections", {});
			W.Leaf("C", { FbxWriter::S("OO"), FbxWriter::L(100), FbxWriter::L(200) });
			W.Leaf("C", { FbxWriter::S("OO"), FbxWriter::L(200), FbxWriter::L(ParentScale != 1.0 ? 300 : 0) });
			if (ParentScale != 1.0) { W.Leaf("C", { FbxWriter::S("OO"), FbxWriter::L(300), FbxWriter::L(0) }); }
			W.End();
			return W.Finish();
		}
	};

	holo::ValidationReport ParseFbxBytes(const Bytes& B, MeshData& M) { return holo::mesh::ParseFbx(B.data(), B.size(), M); }
}

HOLO_TEST(Designer, InflateDecodesStoredFixedAndDynamicBlocks)
{
	const std::vector<uint8_t> Text = DeterministicText(3000);
	struct Case { const char* Name; const uint8_t* Z; size_t Size; size_t N; };
	const Case Cases[] = { { "dynamic", kDynamic, sizeof(kDynamic), 3000 }, { "fixed", kFixed, sizeof(kFixed), 3000 }, { "stored", kStored, sizeof(kStored), 300 } };
	for (const Case& C : Cases)
	{
		std::vector<uint8_t> Out;
		std::string Err;
		const bool bOk = holo::compress::InflateZlib(C.Z, C.Size, Out, 1 << 20, Err);
		HOLO_CHECK_MSG(bOk, "%s: %s", C.Name, Err.c_str());
		HOLO_CHECK_MSG(Out.size() == C.N && std::memcmp(Out.data(), Text.data(), C.N) == 0, "%s: decoded data differ", C.Name);
	}
	// Corruption and limits are reported, never crash, and leave no partial output.
	std::vector<uint8_t> Bad(kDynamic, kDynamic + sizeof(kDynamic));
	Bad[Bad.size() - 1] ^= 0x55; // Adler-32
	std::vector<uint8_t> Out;
	std::string Err;
	HOLO_CHECK(!holo::compress::InflateZlib(Bad.data(), Bad.size(), Out, 1 << 20, Err) && Out.empty() && Err.find("checksum") != std::string::npos);
	HOLO_CHECK(!holo::compress::InflateZlib(kDynamic, sizeof(kDynamic) / 2, Out, 1 << 20, Err) && Out.empty());
	HOLO_CHECK(!holo::compress::InflateZlib(kDynamic, sizeof(kDynamic), Out, 1000, Err) && Out.empty() && Err.find("limit") != std::string::npos);
	const uint8_t NotZlib[] = { 0x1f, 0x8b, 0x08, 0x00, 0x00, 0x00 };
	HOLO_CHECK(!holo::compress::InflateZlib(NotZlib, sizeof(NotZlib), Out, 1 << 20, Err));
	HOLO_CHECK(holo::compress::Adler32(reinterpret_cast<const uint8_t*>("Wikipedia"), 9) == 0x11E60398u); // well-known reference value
}

HOLO_TEST(Designer, GltfBinaryQuadArrivesInComponentFrame)
{
	MeshData M;
	const std::vector<uint8_t> File = Glb(QuadJson("", ",\"translation\":[0,0.005,0]"), QuadBuffer());
	const holo::ValidationReport R = holo::mesh::ParseGltf(File.data(), File.size(), nullptr, M);
	HOLO_CHECK_MSG(R.Ok(), "%s", R.ToText().c_str());
	HOLO_CHECK(M.NumTriangles() == 2 && M.Positions.size() == 4);
	// glTF (x, y up, z front) -> component (x, -z, y): width along +X, height along +Z, the node's +Y offset becomes +Z.
	HOLO_CHECK_NEAR(M.Extent().X, 0.03, 1e-7);
	HOLO_CHECK_NEAR(M.Extent().Y, 0.0, 1e-12);
	HOLO_CHECK_NEAR(M.Extent().Z, 0.01, 1e-7);
	HOLO_CHECK_NEAR(M.BoundsMin.Z, 0.005, 1e-7);
	HOLO_CHECK_NEAR(M.Normals[0].Y, -1.0, 1e-12); // the front (+Z in glTF) faces -Y
	HOLO_CHECK(WindingMatchesNormals(M));
}

HOLO_TEST(Designer, GltfDataUriExternalBufferAndMirroredNode)
{
	const std::vector<uint8_t> Buf = QuadBuffer();
	MeshData M;
	holo::ValidationReport R = ParseText(QuadJson("\"uri\":\"data:application/octet-stream;base64," + Base64(Buf) + "\",", ",\"scale\":[-1,1,1]"), M);
	HOLO_CHECK_MSG(R.Ok(), "%s", R.ToText().c_str());
	HOLO_CHECK_NEAR(M.BoundsMin.X, -0.03, 1e-7); // mirrored
	HOLO_CHECK(WindingMatchesNormals(M));        // winding flipped with the mirror, so faces still point outwards

	// External buffer: only through the resolver, which sees the percent-decoded URI.
	const std::string Ext = QuadJson("\"uri\":\"quad%20data.bin\",", "");
	HOLO_CHECK(ParseText(Ext, M).HasCode("mesh.gltf.external"));
	std::string Seen;
	R = ParseText(Ext, M, [&](const std::string& Uri, std::vector<uint8_t>& Out, std::string&) { Seen = Uri; Out = Buf; return true; });
	HOLO_CHECK_MSG(R.Ok() && Seen == "quad data.bin" && M.NumTriangles() == 2, "%s", R.ToText().c_str());
	R = ParseText(Ext, M, [](const std::string&, std::vector<uint8_t>&, std::string& Err) { Err = "refused"; return false; });
	HOLO_CHECK(R.HasCode("mesh.gltf.external") && M.Indices.empty());
}

HOLO_TEST(Designer, GltfRejectsUnsupportedAndMalformedFiles)
{
	const std::vector<uint8_t> Buf = QuadBuffer();
	const std::string Uri = "\"uri\":\"data:application/octet-stream;base64," + Base64(Buf) + "\",";
	MeshData M;
	HOLO_CHECK(ParseText(QuadJson(Uri, "", ",\"extensionsRequired\":[\"KHR_draco_mesh_compression\"]"), M).HasCode("mesh.gltf.compressed"));
	HOLO_CHECK(ParseText(QuadJson(Uri, "", ",\"extensionsRequired\":[\"KHR_materials_variants\"]"), M).Ok()); // materials only: ignored
	HOLO_CHECK(ParseText(QuadJson(Uri, "", ",\"extensionsRequired\":[\"VENDOR_unknown_geometry\"]"), M).HasCode("mesh.gltf.extension"));
	std::string V1 = QuadJson(Uri, "");
	V1.replace(V1.find("\"2.0\""), 5, "\"1.0\"");
	HOLO_CHECK(ParseText(V1, M).HasCode("mesh.gltf.version"));
	HOLO_CHECK(ParseText("{\"asset\":{\"version\":\"2.0\"},", M).HasCode("mesh.gltf.json"));
	HOLO_CHECK(ParseText("{\"asset\":{\"version\":\"2.0\"},\"nodes\":[{\"mesh\":0}]}", M).HasCode("mesh.gltf.invalid")); // missing mesh
	std::string Count = QuadJson(Uri, "");
	Count.replace(Count.find("\"count\":4"), 9, "\"count\":5"); // reads past its buffer view
	HOLO_CHECK(ParseText(Count, M).HasCode("mesh.gltf.invalid"));
	std::vector<uint8_t> BadIdx = Buf;
	const uint16_t Nine = 9;
	std::memcpy(&BadIdx[96], &Nine, 2); // index 9 of 4 vertices
	HOLO_CHECK(ParseText(QuadJson("\"uri\":\"data:application/octet-stream;base64," + Base64(BadIdx) + "\",", ""), M).HasCode("mesh.gltf.invalid"));
	std::string Sparse = QuadJson(Uri, "");
	Sparse.replace(Sparse.find("\"type\":\"VEC3\"}"), 14, "\"type\":\"VEC3\",\"sparse\":{}}");
	HOLO_CHECK(ParseText(Sparse, M).HasCode("mesh.gltf.sparse"));
	const std::vector<uint8_t> V1Glb = Glb(QuadJson("", ""), Buf, 1);
	HOLO_CHECK(holo::mesh::ParseGltf(V1Glb.data(), V1Glb.size(), nullptr, M).HasCode("mesh.gltf.version"));
	std::vector<uint8_t> Cut = Glb(QuadJson("", ""), Buf);
	Cut.resize(Cut.size() - 40);
	HOLO_CHECK(holo::mesh::ParseGltf(Cut.data(), Cut.size(), nullptr, M).HasErrors() && M.Indices.empty());
	HOLO_CHECK(ParseText(QuadJson(Uri, ",\"scale\":[100,100,100]"), M).HasCode("mesh.gltf.too_big")); // 3 m: wrong units
}

HOLO_TEST(Designer, FbxYUpMetresWithCompressedArrays)
{
	FbxScene S; // Blender's default export: Y up, front +Z, UnitScaleFactor 100 (file units are metres)
	S.Ty = 0.005;
	MeshData M;
	const holo::ValidationReport R = ParseFbxBytes(S.Build(), M);
	HOLO_CHECK_MSG(R.Ok(), "%s", R.ToText().c_str());
	HOLO_CHECK(M.NumTriangles() == 2);
	HOLO_CHECK(R.HasCode("mesh.fbx.ignored")); // the material is reported, not silently dropped
	HOLO_CHECK_NEAR(M.Extent().X, 0.03, 1e-12);
	HOLO_CHECK_NEAR(M.Extent().Z, 0.01, 1e-12);
	HOLO_CHECK_NEAR(M.BoundsMin.Z, 0.005, 1e-12);
	HOLO_CHECK_NEAR(M.Normals[0].Y, -1.0, 1e-12);
	HOLO_CHECK(WindingMatchesNormals(M));
	HOLO_CHECK_NEAR(M.V[0], 1.0, 1e-12); // UV (0,0) -> image convention V = 1
	// The same scene in the 32-bit record layout (FBX 7.4) with raw arrays.
	S.Version = 7400;
	S.bCompress = false;
	MeshData M2;
	HOLO_CHECK(ParseFbxBytes(S.Build(), M2).Ok() && M2.NumTriangles() == 2);
	HOLO_CHECK_NEAR(M2.BoundsMin.Z, 0.005, 1e-12);
}

HOLO_TEST(Designer, FbxZUpCentimetresTransformsAndHierarchy)
{
	// Z-up right-handed file (front -Y) in centimetres: already the component frame, so only the unit changes.
	FbxScene S;
	S.Up = 2;
	S.Front = 1;
	S.FrontSign = -1;
	S.UnitCm = 1.0;
	S.Verts = { 0, 0, 0, 3, 0, 0, 3, 0, 1, 0, 0, 1 }; // 3 cm x 1 cm quad in XZ
	S.bNormals = false;
	MeshData M;
	holo::ValidationReport R = ParseFbxBytes(S.Build(), M);
	HOLO_CHECK_MSG(R.Ok(), "%s", R.ToText().c_str());
	HOLO_CHECK_NEAR(M.Extent().X, 0.03, 1e-12);
	HOLO_CHECK_NEAR(M.Extent().Z, 0.01, 1e-12);
	HOLO_CHECK_NEAR(M.Extent().Y, 0.0, 1e-12);
	// Lcl Rotation 90 deg about Z turns the +X edge onto +Y; translation is in file units (cm).
	S.Rz = 90;
	S.Tz = 2;
	R = ParseFbxBytes(S.Build(), M);
	HOLO_CHECK(R.Ok());
	HOLO_CHECK_NEAR(M.Extent().X, 0.0, 1e-12);
	HOLO_CHECK_NEAR(M.Extent().Y, 0.03, 1e-12);
	HOLO_CHECK_NEAR(M.BoundsMin.Z, 0.02, 1e-12);
	// PreRotation applies only when RotationActive is set (FBX SDK and Blender importer behaviour).
	S.Rz = 0;
	S.Tz = 0;
	S.PreRz = 90;
	HOLO_CHECK(ParseFbxBytes(S.Build(), M).Ok());
	HOLO_CHECK_NEAR(M.Extent().X, 0.03, 1e-12);
	S.bRotationActive = true;
	HOLO_CHECK(ParseFbxBytes(S.Build(), M).Ok());
	HOLO_CHECK_NEAR(M.Extent().Y, 0.03, 1e-12);
	// A parent Model's scale is inherited.
	S.PreRz = 0;
	S.bRotationActive = false;
	S.ParentScale = 2.0;
	HOLO_CHECK(ParseFbxBytes(S.Build(), M).Ok());
	HOLO_CHECK_NEAR(M.Extent().X, 0.06, 1e-12);
}

HOLO_TEST(Designer, FbxRejectsAsciiOldCorruptAndBadIndices)
{
	MeshData M;
	const std::string Ascii = "; FBX 7.4.0 project file\nFBXHeaderExtension:  {\n}\n";
	HOLO_CHECK(holo::mesh::ParseFbx(reinterpret_cast<const uint8_t*>(Ascii.data()), Ascii.size(), M).HasCode("mesh.fbx.ascii"));
	FbxScene S;
	S.Version = 6100;
	HOLO_CHECK(ParseFbxBytes(S.Build(), M).HasCode("mesh.fbx.version"));
	S = FbxScene();
	S.Poly = { 0, 1, ~7 };
	HOLO_CHECK(ParseFbxBytes(S.Build(), M).HasCode("mesh.fbx.index") && M.Indices.empty());
	Bytes Corrupt = FbxScene().Build();
	const uint64_t Huge = 1ull << 40;
	std::memcpy(&Corrupt[27], &Huge, 8); // first record's end offset beyond the file
	HOLO_CHECK(ParseFbxBytes(Corrupt, M).HasCode("mesh.fbx.corrupt"));
	const size_t Cuts[] = { 40, 200, 600 };
	for (size_t Cut : Cuts)
	{
		Bytes Short = FbxScene().Build();
		Short.resize(Cut);
		HOLO_CHECK(ParseFbxBytes(Short, M).HasErrors() && M.Indices.empty());
	}
	FbxScene Big;
	Big.UnitCm = 100000.0; // 1 km per file unit: the 3 cm quad becomes 30 m
	HOLO_CHECK(ParseFbxBytes(Big.Build(), M).HasCode("mesh.fbx.too_big"));
}

HOLO_TEST(Designer, ModelFormatDispatchByExtension)
{
	MeshData M;
	const std::string Obj = "v 0 0 0\nv 0.01 0 0\nv 0 0.01 0\nf 1 2 3\n";
	const uint8_t* ObjBytes = reinterpret_cast<const uint8_t*>(Obj.data());
	HOLO_CHECK(holo::mesh::ParseModelFile("C:/models/Part.OBJ", ObjBytes, Obj.size(), nullptr, M).Ok() && M.NumTriangles() == 1);
	HOLO_CHECK(holo::mesh::ParseModelFile("part.stl", ObjBytes, Obj.size(), nullptr, M).HasCode("mesh.format"));
	const std::vector<uint8_t> File = Glb(QuadJson("", ""), QuadBuffer());
	HOLO_CHECK(holo::mesh::ParseModelFile("quad.GLB", File.data(), File.size(), nullptr, M).Ok() && M.NumTriangles() == 2);
	HOLO_CHECK(holo::mesh::ParseModelFile("quad.fbx", File.data(), File.size(), nullptr, M).HasCode("mesh.fbx.invalid")); // content checked, not just the name
	HOLO_CHECK(holo::mesh::SupportedModelExtensions().size() == 4);
}
