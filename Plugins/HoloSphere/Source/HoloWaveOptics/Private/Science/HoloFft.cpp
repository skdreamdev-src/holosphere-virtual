#include "Science/HoloFft.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace holo::wave
{
	namespace fft_detail
	{
		inline Complex Mul(const Complex& A, const Complex& B)
		{
			return Complex(A.real() * B.real() - A.imag() * B.imag(), A.real() * B.imag() + A.imag() * B.real());
		}

		inline int NextPowerOfTwo(int64_t N)
		{
			int64_t P = 1;
			while (P < N) { P <<= 1; }
			return static_cast<int>(P);
		}
	}

	FftPlan::FftPlan(int InLength)
	{
		using namespace fft_detail;
		if (InLength < 1 || InLength > kMaxFftLength) { return; }
		Length = InLength;
		const bool bPow2 = IsPowerOfTwo(InLength);
		RadixLength = bPow2 ? InLength : NextPowerOfTwo(2ll * InLength - 1);
		ConvLength = bPow2 ? 0 : RadixLength;

		const int R = RadixLength;
		Twiddles.resize(static_cast<size_t>(R / 2));
		for (int K = 0; K < R / 2; ++K)
		{
			const double Angle = -kTwoPi * static_cast<double>(K) / static_cast<double>(R);
			Twiddles[static_cast<size_t>(K)] = Complex(std::cos(Angle), std::sin(Angle));
		}
		int Bits = 0;
		while ((1 << Bits) < R) { ++Bits; }
		BitReverse.resize(static_cast<size_t>(R));
		for (int I = 0; I < R; ++I)
		{
			uint32_t V = static_cast<uint32_t>(I), Rev = 0;
			for (int B = 0; B < Bits; ++B) { Rev = (Rev << 1) | (V & 1u); V >>= 1; }
			BitReverse[static_cast<size_t>(I)] = Rev;
		}

		if (bPow2) { return; }

		// Bluestein: X[k] = w[k] * sum_n (x[n] w[n]) conj(w[k - n]), w[n] = exp(-i pi n^2 / N).
		// n^2 is reduced modulo 2N before scaling so the angle stays small and accurate for large n.
		const int64_t N = InLength;
		Chirp.resize(static_cast<size_t>(N));
		for (int64_t I = 0; I < N; ++I)
		{
			const int64_t Q = (I * I) % (2 * N);
			const double Angle = -kPi * static_cast<double>(Q) / static_cast<double>(N);
			Chirp[static_cast<size_t>(I)] = Complex(std::cos(Angle), std::sin(Angle));
		}
		FilterSpectrum.assign(static_cast<size_t>(R), Complex(0.0, 0.0));
		FilterSpectrum[0] = std::conj(Chirp[0]);
		for (int64_t I = 1; I < N; ++I)
		{
			FilterSpectrum[static_cast<size_t>(I)] = std::conj(Chirp[static_cast<size_t>(I)]);
			FilterSpectrum[static_cast<size_t>(R - I)] = std::conj(Chirp[static_cast<size_t>(I)]);
		}
		Radix2(FilterSpectrum.data(), false);
		const double InvR = 1.0 / static_cast<double>(R);
		for (Complex& V : FilterSpectrum) { V *= InvR; }
	}

	void FftPlan::Radix2(Complex* A, bool bInverse) const
	{
		const int R = RadixLength;
		if (R < 2) { return; }
		for (int I = 0; I < R; ++I)
		{
			const int J = static_cast<int>(BitReverse[static_cast<size_t>(I)]);
			if (I < J) { std::swap(A[I], A[J]); }
		}
		// Stage with half-size 1: all twiddles are 1.
		for (int S = 0; S + 1 < R; S += 2)
		{
			const Complex T = A[S + 1];
			A[S + 1] = A[S] - T;
			A[S] += T;
		}
		const double Sign = bInverse ? -1.0 : 1.0;
		for (int Half = 2; Half < R; Half <<= 1)
		{
			const size_t Stride = static_cast<size_t>(R / (2 * Half));
			for (int Start = 0; Start < R; Start += 2 * Half)
			{
				Complex* Lo = A + Start;
				Complex* Up = Lo + Half;
				for (int K = 0; K < Half; ++K)
				{
					const Complex& Tw = Twiddles[static_cast<size_t>(K) * Stride];
					const double Wr = Tw.real(), Wi = Sign * Tw.imag();
					const double Br = Up[K].real(), Bi = Up[K].imag();
					const double Tr = Wr * Br - Wi * Bi, Ti = Wr * Bi + Wi * Br;
					const double Ar = Lo[K].real(), Ai = Lo[K].imag();
					Lo[K] = Complex(Ar + Tr, Ai + Ti);
					Up[K] = Complex(Ar - Tr, Ai - Ti);
				}
			}
		}
	}

	void FftPlan::Execute(Complex* Data, EFftDirection Direction, Complex* Scratch) const
	{
		using namespace fft_detail;
		if (Length <= 0 || Data == nullptr) { return; }
		const bool bInverse = Direction == EFftDirection::Inverse;
		if (ConvLength == 0)
		{
			Radix2(Data, bInverse);
			if (bInverse)
			{
				const double S = 1.0 / static_cast<double>(Length);
				for (int I = 0; I < Length; ++I) { Data[I] *= S; }
			}
			return;
		}
		// Bluestein. The inverse uses Inverse(x) = conj(Forward(conj(x))) / N.
		std::vector<Complex> Local;
		Complex* W = Scratch;
		if (W == nullptr)
		{
			Local.assign(static_cast<size_t>(ConvLength), Complex(0.0, 0.0));
			W = Local.data();
		}
		for (int I = 0; I < Length; ++I)
		{
			const Complex X = bInverse ? std::conj(Data[I]) : Data[I];
			W[I] = Mul(X, Chirp[static_cast<size_t>(I)]);
		}
		std::fill(W + Length, W + ConvLength, Complex(0.0, 0.0));
		Radix2(W, false);
		for (int K = 0; K < ConvLength; ++K) { W[K] = Mul(W[K], FilterSpectrum[static_cast<size_t>(K)]); }
		Radix2(W, true); // 1/M already folded into FilterSpectrum
		const double S = bInverse ? 1.0 / static_cast<double>(Length) : 1.0;
		for (int K = 0; K < Length; ++K)
		{
			const Complex X = Mul(W[K], Chirp[static_cast<size_t>(K)]);
			Data[K] = bInverse ? std::conj(X) * S : X;
		}
	}

	FftPlan2D::FftPlan2D(int InNx, int InNy)
		: Nx(InNx), Ny(InNy), PlanX(InNx), PlanY(InNy)
	{
		if (!PlanX.IsValid() || !PlanY.IsValid()) { Nx = 0; Ny = 0; }
	}

	bool FftPlan2D::Execute(Complex* Data, EFftDirection Direction, const CancellationToken* Cancel) const
	{
		if (!IsValid() || Data == nullptr) { return false; }
		std::vector<Complex> Scratch(std::max(PlanX.ScratchSize(), PlanY.ScratchSize()));
		Complex* S = Scratch.empty() ? nullptr : Scratch.data();
		const size_t RowLen = static_cast<size_t>(Nx);
		if (Nx > 1)
		{
			for (int J = 0; J < Ny; ++J)
			{
				if ((J & 63) == 0 && Cancel != nullptr && Cancel->IsCancelled()) { return false; }
				PlanX.Execute(Data + static_cast<size_t>(J) * RowLen, Direction, S);
			}
		}
		if (Ny == 1) { return true; }
		// Columns are gathered in blocks so that each pass reads whole cache lines of the row-major array.
		constexpr int Block = 16;
		const size_t ColLen = static_cast<size_t>(Ny);
		std::vector<Complex> Cols(static_cast<size_t>(Block) * ColLen);
		for (int C0 = 0; C0 < Nx; C0 += Block)
		{
			if (Cancel != nullptr && Cancel->IsCancelled()) { return false; }
			const int NB = std::min(Block, Nx - C0);
			for (int J = 0; J < Ny; ++J)
			{
				const Complex* Row = Data + static_cast<size_t>(J) * RowLen + static_cast<size_t>(C0);
				for (int B = 0; B < NB; ++B) { Cols[static_cast<size_t>(B) * ColLen + static_cast<size_t>(J)] = Row[B]; }
			}
			for (int B = 0; B < NB; ++B) { PlanY.Execute(Cols.data() + static_cast<size_t>(B) * ColLen, Direction, S); }
			for (int J = 0; J < Ny; ++J)
			{
				Complex* Row = Data + static_cast<size_t>(J) * RowLen + static_cast<size_t>(C0);
				for (int B = 0; B < NB; ++B) { Row[B] = Cols[static_cast<size_t>(B) * ColLen + static_cast<size_t>(J)]; }
			}
		}
		return true;
	}

	bool FftPlan2D::Execute(std::vector<Complex>& Data, EFftDirection Direction, const CancellationToken* Cancel) const
	{
		if (Data.size() != static_cast<size_t>(Nx) * static_cast<size_t>(Ny)) { return false; }
		return Execute(Data.data(), Direction, Cancel);
	}

	bool Fft1D(std::vector<Complex>& Data, EFftDirection Direction)
	{
		if (Data.empty() || Data.size() > static_cast<size_t>(kMaxFftLength)) { return false; }
		const FftPlan Plan(static_cast<int>(Data.size()));
		if (!Plan.IsValid()) { return false; }
		Plan.Execute(Data.data(), Direction);
		return true;
	}

	bool Fft2D(std::vector<Complex>& Data, int Nx, int Ny, EFftDirection Direction)
	{
		if (Nx < 1 || Ny < 1) { return false; }
		const FftPlan2D Plan(Nx, Ny);
		return Plan.IsValid() && Plan.Execute(Data, Direction);
	}
}
