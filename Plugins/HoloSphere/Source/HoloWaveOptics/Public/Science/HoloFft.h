// HOLOSPHERE VIRTUAL - in-house double-precision FFT (ADR-005), engine-agnostic (ADR-010).
//
// Conventions (Documentation/Science/WAVE_OPTICS_IMPLEMENTATION.md, section "FFT"):
//  * Forward:  X[k] = sum_{n=0}^{N-1} x[n] exp(-2 pi i k n / N)          (unnormalised)
//  * Inverse:  x[n] = (1/N) sum_{k=0}^{N-1} X[k] exp(+2 pi i k n / N)   (includes 1/N, so Inverse(Forward(x)) = x)
//  * 2-D data is row-major (row = y, column = x, index = y * Nx + x); the 2-D transform is rows then columns.
//  * Natural FFT order: index k holds the signed frequency index s(k) = ((k + N/2) mod N) - N/2 (integer division).
//  * FftShift rolls by +floor(N/2) (zero frequency -> index N/2); IfftShift rolls by -floor(N/2). Both are exact
//    inverses of each other for even and odd N, matching numpy.fft.fftshift / ifftshift and the centred grid
//    convention x_i = (i - N/2) dx used by every field in this module.
//  * Power-of-two lengths use an iterative radix-2 Cooley-Tukey transform; every other length uses Bluestein's
//    chirp-z algorithm on a power-of-two convolution of length >= 2N - 1. Twiddles are evaluated directly with
//    cos/sin (no recurrences) for accuracy.
#pragma once

#include "Science/HoloScienceTypes.h"
#include "Science/HoloSolverContract.h"

#include <cstddef>
#include <cstdint>
#include <vector>

#ifndef HOLOWAVEOPTICS_API
#define HOLOWAVEOPTICS_API
#endif

namespace holo::wave
{
	enum class EFftDirection : unsigned char { Forward, Inverse };

	/** Largest supported 1-D transform length (Bluestein convolutions may internally use up to 4x this). */
	inline constexpr int kMaxFftLength = 1 << 20;

	inline bool IsPowerOfTwo(int64_t N) { return N > 0 && (N & (N - 1)) == 0; }

	/** Signed frequency index of natural-order FFT bin K for length N: ((K + N/2) mod N) - N/2. */
	inline int SignedFrequencyIndex(int K, int N) { return ((K + N / 2) % N) - N / 2; }

	/**
	 * Precomputed 1-D transform of a fixed length. Immutable after construction, so one plan may be shared by
	 * several threads provided each passes its own scratch buffer (or nullptr, which allocates per call).
	 */
	class HOLOWAVEOPTICS_API FftPlan
	{
	public:
		FftPlan() = default;
		/** Builds a plan for 1 <= InLength <= kMaxFftLength; otherwise IsValid() is false. */
		explicit FftPlan(int InLength);

		bool IsValid() const { return Length > 0; }
		int Size() const { return Length; }
		bool UsesBluestein() const { return ConvLength > 0; }
		/** Number of Complex scratch elements Execute() needs (0 for radix-2 lengths). */
		size_t ScratchSize() const { return static_cast<size_t>(ConvLength); }

		/** In-place transform of Size() contiguous samples. Scratch: ScratchSize() elements or nullptr. */
		void Execute(Complex* Data, EFftDirection Direction, Complex* Scratch = nullptr) const;

	private:
		void Radix2(Complex* Data, bool bInverse) const; // unnormalised, length RadixLength

		int Length = 0;
		int RadixLength = 0;                 // Length (radix-2) or the Bluestein convolution length
		int ConvLength = 0;                  // 0 when Length is a power of two
		std::vector<Complex> Twiddles;       // exp(-2 pi i k / RadixLength), k < RadixLength / 2
		std::vector<uint32_t> BitReverse;    // bit-reversal permutation of RadixLength
		std::vector<Complex> Chirp;          // Bluestein: exp(-i pi n^2 / N), n < N
		std::vector<Complex> FilterSpectrum; // Bluestein: FFT of the wrapped conjugate chirp, pre-scaled by 1/M
	};

	/** 2-D transform (rows, then columns) of row-major Nx x Ny data. */
	class HOLOWAVEOPTICS_API FftPlan2D
	{
	public:
		FftPlan2D() = default;
		FftPlan2D(int InNx, int InNy);

		bool IsValid() const { return Nx > 0 && Ny > 0 && PlanX.IsValid() && PlanY.IsValid(); }
		int SizeX() const { return Nx; }
		int SizeY() const { return Ny; }

		/**
		 * In-place transform of Nx * Ny samples. Polls Cancel between row/column blocks and returns false if
		 * cancelled (the data is then partially transformed and must be discarded). Returns false on invalid use.
		 */
		bool Execute(Complex* Data, EFftDirection Direction, const CancellationToken* Cancel = nullptr) const;
		bool Execute(std::vector<Complex>& Data, EFftDirection Direction, const CancellationToken* Cancel = nullptr) const;

	private:
		int Nx = 0;
		int Ny = 0;
		FftPlan PlanX;
		FftPlan PlanY;
	};

	/** Convenience one-shot transforms (build a plan per call). Return false for empty/oversized input. */
	HOLOWAVEOPTICS_API bool Fft1D(std::vector<Complex>& Data, EFftDirection Direction);
	HOLOWAVEOPTICS_API bool Fft2D(std::vector<Complex>& Data, int Nx, int Ny, EFftDirection Direction);

	/** Circular roll of row-major data: element (i, j) moves to ((i + ShiftX) mod Nx, (j + ShiftY) mod Ny). */
	template <typename T>
	void CircularShift2D(std::vector<T>& Data, int Nx, int Ny, int ShiftX, int ShiftY)
	{
		if (Nx <= 0 || Ny <= 0 || Data.size() != static_cast<size_t>(Nx) * static_cast<size_t>(Ny)) { return; }
		const int Sx = ((ShiftX % Nx) + Nx) % Nx;
		const int Sy = ((ShiftY % Ny) + Ny) % Ny;
		if (Sx == 0 && Sy == 0) { return; }
		std::vector<T> Tmp(Data.size());
		for (int J = 0; J < Ny; ++J)
		{
			const size_t SrcRow = static_cast<size_t>(J) * static_cast<size_t>(Nx);
			const size_t DstRow = static_cast<size_t>((J + Sy) % Ny) * static_cast<size_t>(Nx);
			for (int I = 0; I < Nx; ++I) { Tmp[DstRow + static_cast<size_t>((I + Sx) % Nx)] = Data[SrcRow + static_cast<size_t>(I)]; }
		}
		Data.swap(Tmp);
	}

	/** Zero frequency (natural index 0) -> centred index (N/2, Ny/2). Roll by +floor(N/2) on each axis. */
	template <typename T>
	void FftShift2D(std::vector<T>& Data, int Nx, int Ny) { CircularShift2D(Data, Nx, Ny, Nx / 2, Ny / 2); }

	/** Exact inverse of FftShift2D: roll by -floor(N/2) on each axis (centred origin -> index 0). */
	template <typename T>
	void IfftShift2D(std::vector<T>& Data, int Nx, int Ny) { CircularShift2D(Data, Nx, Ny, -(Nx / 2), -(Ny / 2)); }

	template <typename T>
	void FftShift1D(std::vector<T>& Data) { const int N = static_cast<int>(Data.size()); CircularShift2D(Data, N, 1, N / 2, 0); }

	template <typename T>
	void IfftShift1D(std::vector<T>& Data) { const int N = static_cast<int>(Data.size()); CircularShift2D(Data, N, 1, -(N / 2), 0); }
}
