// HOLOSPHERE VIRTUAL - binary field sidecar files (ADR-004), engine-agnostic (ADR-010).
//
// Layout (all little-endian, independent of the host byte order):
//   offset  size  field
//        0     8  magic "HOLOFLD1"
//        8     4  uint32 format version (= 1)
//       12     4  uint32 header size in bytes (= 64)
//       16     4  int32  Nx
//       20     4  int32  Ny
//       24     8  float64 dx (m)
//       32     8  float64 dy (m)
//       40     8  float64 wavelength (m)
//       48     8  float64 plane z (m)
//       56     8  uint64 payload size in bytes (= Nx * Ny * 16)
//       64     P  payload: float64 re, float64 im per sample, row-major (row = y)
//     64+P    32  SHA-256 of bytes [0, 64 + P) (header + payload)
// The checksum covers the header too, so a corrupted pitch or wavelength is detected as well as corrupted samples.
// Path safety (allowed directories, traversal) is enforced by the UE service layer; this layer only performs I/O.
// Paths are UTF-8; on Windows they are converted to UTF-16 for _wfopen_s.
#pragma once

#include "Science/HoloDiagnostics.h"
#include "Science/HoloField.h"

#include <cstdint>
#include <string>

#ifndef HOLOWAVEOPTICS_API
#define HOLOWAVEOPTICS_API
#endif

namespace holo::wave
{
	inline constexpr uint32_t kFieldFileVersion = 1;
	inline constexpr uint32_t kFieldFileHeaderBytes = 64;

	/**
	 * Writes Field to Path (overwrites). OutSha256 (optional) receives the lowercase hex SHA-256 stored in the file.
	 * Errors: wave.io.invalid_field, wave.io.path_encoding, wave.io.open_failed, wave.io.write_failed.
	 * A partially written file is removed on failure.
	 */
	HOLOWAVEOPTICS_API ValidationReport SaveFieldBinary(const std::string& Path, const Field2D& Field, std::string* OutSha256 = nullptr);

	/**
	 * Reads and verifies a sidecar. If ExpectedSha256 is non-empty it must equal the file's checksum (case-insensitive).
	 * Errors: wave.io.path_encoding, wave.io.open_failed, wave.io.truncated, wave.io.bad_magic,
	 * wave.io.unsupported_version, wave.io.invalid_header, wave.io.trailing_data, wave.io.checksum_mismatch,
	 * wave.io.expected_checksum_mismatch, wave.io.non_finite, wave.resource.memory_limit. OutField is left empty on error.
	 */
	HOLOWAVEOPTICS_API ValidationReport LoadFieldBinary(const std::string& Path, Field2D& OutField, const std::string& ExpectedSha256 = std::string(),
		uint64_t MaxBytes = kDefaultMaxSolverBytes);
}
