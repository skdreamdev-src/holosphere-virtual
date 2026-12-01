// Tests for the in-house FFT (ADR-005) and the centred grid / frequency conventions.
// Reference: an independent naive O(N^2) DFT with exactly reduced angles, and analytic continuous transforms.
#include "Science/HoloTest.h"

#include "Science/HoloFft.h"
#include "Science/HoloField.h"
#include "Science/HoloRandom.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace holo::wave_fft_test
{
	using holo::Complex;

	/** Naive DFT; the angle uses (k n mod N) so it stays accurate for large k n. */
	std::vector<Complex> NaiveDft(const std::vector<Complex>& X, bool bInverse)
	{
		const size_t N = X.size();
		std::vector<Complex> Out(N);
		const double Sign = bInverse ? 1.0 : -1.0;
		for (size_t K = 0; K < N; ++K)
		{
			Complex Acc(0.0, 0.0);
			for (size_t Nn = 0; Nn < N; ++Nn)
			{
				const double A = Sign * holo::kTwoPi * static_cast<double>((K * Nn) % N) / static_cast<double>(N);
				Acc += X[Nn] * Complex(std::cos(A), std::sin(A));
			}
			Out[K] = bInverse ? Acc / static_cast<double>(N) : Acc;
		}
		return Out;
	}

	std::vector<Complex> RandomVector(size_t N, uint64_t Seed)
	{
		holo::Rng R(Seed);
		std::vector<Complex> V(N);
		for (Complex& C : V) { C = Complex(R.NextUniform() - 0.5, R.NextUniform() - 0.5); }
		return V;
	}

	double MaxAbsDiff(const std::vector<Complex>& A, const std::vector<Complex>& B)
	{
		double M = 0.0;
		for (size_t K = 0; K < A.size(); ++K) { M = std::max(M, std::abs(A[K] - B[K])); }
		return M;
	}

	double MaxAbs(const std::vector<Complex>& A)
	{
		double M = 0.0;
		for (const Complex& C : A) { M = std::max(M, std::abs(C)); }
		return M;
	}
}

HOLO_TEST(Wave, FftMatchesNaiveDft)
{
	using namespace holo::wave_fft_test;
	// Powers of two (radix-2), primes and composite odd/even sizes (Bluestein).
	const int Sizes[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 12, 13, 16, 17, 31, 32, 61, 64, 97, 100, 127, 128, 243, 256, 500 };
	for (int N : Sizes)
	{
		const std::vector<Complex> X = RandomVector(static_cast<size_t>(N), 1000u + static_cast<uint64_t>(N));
		for (int Dir = 0; Dir < 2; ++Dir)
		{
			const bool bInv = Dir == 1;
			std::vector<Complex> Y = X;
			HOLO_CHECK(holo::wave::Fft1D(Y, bInv ? holo::wave::EFftDirection::Inverse : holo::wave::EFftDirection::Forward));
			const std::vector<Complex> Ref = NaiveDft(X, bInv);
			// Tolerance: both algorithms are backward stable; errors grow ~ eps log2(N) (FFT) and ~ eps sqrt(N) (naive).
			// 1e-13 relative to max|X| covers N <= 500 with > 10x margin.
			const double Err = MaxAbsDiff(Y, Ref) / std::max(MaxAbs(Ref), 1e-300);
			HOLO_CHECK_MSG(Err < 1e-13, "N = %d %s: relative error %.3g vs naive DFT", N, bInv ? "inverse" : "forward", Err);
		}
	}
}

HOLO_TEST(Wave, FftRoundTripAndParseval)
{
	using namespace holo::wave_fft_test;
	const int Sizes[] = { 1, 2, 3, 7, 17, 100, 255, 256, 1000, 1024, 1023, 4096, 4099 };
	for (int N : Sizes)
	{
		const std::vector<Complex> X = RandomVector(static_cast<size_t>(N), 77u + static_cast<uint64_t>(N));
		std::vector<Complex> Y = X;
		holo::wave::Fft1D(Y, holo::wave::EFftDirection::Forward);
		double Ex = 0.0, Ey = 0.0;
		for (size_t K = 0; K < X.size(); ++K) { Ex += std::norm(X[K]); Ey += std::norm(Y[K]); }
		// Parseval for the unnormalised forward transform: sum |X|^2 = N sum |x|^2.
		HOLO_CHECK_MSG(std::fabs(Ey / (N * Ex) - 1.0) < 1e-13, "N = %d Parseval ratio %.17g", N, Ey / (N * Ex));
		holo::wave::Fft1D(Y, holo::wave::EFftDirection::Inverse);
		const double Err = MaxAbsDiff(X, Y);
		HOLO_CHECK_MSG(Err < 1e-14, "N = %d round-trip error %.3g", N, Err);
	}
	// 2-D round trip on a non-square, mixed radix grid.
	const int Nx = 48, Ny = 35;
	const std::vector<Complex> X = RandomVector(static_cast<size_t>(Nx * Ny), 5);
	std::vector<Complex> Y = X;
	HOLO_CHECK(holo::wave::Fft2D(Y, Nx, Ny, holo::wave::EFftDirection::Forward));
	HOLO_CHECK(holo::wave::Fft2D(Y, Nx, Ny, holo::wave::EFftDirection::Inverse));
	HOLO_CHECK(MaxAbsDiff(X, Y) < 1e-14);
	// Invalid use is rejected, not undefined.
	std::vector<Complex> Empty;
	HOLO_CHECK(!holo::wave::Fft1D(Empty, holo::wave::EFftDirection::Forward));
	std::vector<Complex> Wrong(10);
	HOLO_CHECK(!holo::wave::Fft2D(Wrong, 3, 4, holo::wave::EFftDirection::Forward));
	HOLO_CHECK(!holo::wave::FftPlan(0).IsValid());
}

HOLO_TEST(Wave, Fft2DMatchesNaiveSeparable)
{
	using namespace holo::wave_fft_test;
	const int Dims[][2] = { { 8, 6 }, { 5, 7 }, { 16, 16 }, { 1, 9 }, { 9, 1 } };
	for (const auto& D : Dims)
	{
		const int Nx = D[0], Ny = D[1];
		const std::vector<Complex> X = RandomVector(static_cast<size_t>(Nx * Ny), 900u + static_cast<uint64_t>(Nx * 31 + Ny));
		// Independent reference: direct double sum X[kx,ky] = sum x[n,m] exp(-2 pi i (kx n / Nx + ky m / Ny)).
		std::vector<Complex> Ref(X.size());
		for (int Ky = 0; Ky < Ny; ++Ky)
		{
			for (int Kx = 0; Kx < Nx; ++Kx)
			{
				Complex Acc(0.0, 0.0);
				for (int M = 0; M < Ny; ++M)
				{
					for (int Nn = 0; Nn < Nx; ++Nn)
					{
						const double A = -holo::kTwoPi * (static_cast<double>((Kx * Nn) % Nx) / Nx + static_cast<double>((Ky * M) % Ny) / Ny);
						Acc += X[static_cast<size_t>(M * Nx + Nn)] * Complex(std::cos(A), std::sin(A));
					}
				}
				Ref[static_cast<size_t>(Ky * Nx + Kx)] = Acc;
			}
		}
		std::vector<Complex> Y = X;
		holo::wave::Fft2D(Y, Nx, Ny, holo::wave::EFftDirection::Forward);
		const double Err = MaxAbsDiff(Y, Ref) / MaxAbs(Ref);
		HOLO_CHECK_MSG(Err < 1e-13, "%d x %d: relative error %.3g", Nx, Ny, Err);
	}
}

HOLO_TEST(Wave, FftAnalyticGaussianAndShiftedDelta)
{
	using namespace holo::wave_fft_test;
	using holo::wave::GridSpec;
	// g(x, y) = exp(-pi (x^2/a^2 + y^2/b^2))  <->  G(fx, fy) = a b exp(-pi (a^2 fx^2 + b^2 fy^2)).
	// Discrete approximation of the continuous FT on the centred grid: G ~ dx dy * fftshift(FFT(ifftshift(g))).
	// The Gaussian is negligible (< 1e-13) at the window edge and at Nyquist, so the sampled transform equals the
	// continuous one to round-off: tolerance 1e-12 of the peak.
	for (int Variant = 0; Variant < 2; ++Variant)
	{
		GridSpec G;
		G.Nx = Variant == 0 ? 128 : 127; // radix-2 and Bluestein (odd) sizes
		G.Ny = Variant == 0 ? 128 : 135; // half-window 0.77 mm: exp(-pi (0.77/0.25)^2) ~ 1e-13
		G.DxM = 1e-5;
		G.DyM = 1.2e-5;
		const double A = 2e-4, B = 2.5e-4;
		std::vector<Complex> Data(G.Count());
		for (int J = 0; J < G.Ny; ++J)
		{
			for (int I = 0; I < G.Nx; ++I)
			{
				const double X = G.X(I), Y = G.Y(J);
				Data[static_cast<size_t>(J * G.Nx + I)] = std::exp(-holo::kPi * (X * X / (A * A) + Y * Y / (B * B)));
			}
		}
		holo::wave::IfftShift2D(Data, G.Nx, G.Ny);
		holo::wave::Fft2D(Data, G.Nx, G.Ny, holo::wave::EFftDirection::Forward);
		holo::wave::FftShift2D(Data, G.Nx, G.Ny);
		double MaxErr = 0.0;
		for (int J = 0; J < G.Ny; ++J)
		{
			for (int I = 0; I < G.Nx; ++I)
			{
				const double Fx = G.Fx(I), Fy = G.Fy(J);
				const double Ref = A * B * std::exp(-holo::kPi * (A * A * Fx * Fx + B * B * Fy * Fy));
				const Complex V = Data[static_cast<size_t>(J * G.Nx + I)] * (G.DxM * G.DyM);
				MaxErr = std::max(MaxErr, std::abs(V - Ref));
			}
		}
		HOLO_CHECK_MSG(MaxErr < 1e-12 * A * B, "Gaussian FT (Nx = %d): max error %.3g relative to peak %.3g", G.Nx, MaxErr, A * B);
	}
	// Shifted delta -> linear phase: x[n] = delta[n - m]  =>  X[k] = exp(-2 pi i k m / N).
	const int Cases[][2] = { { 12, 5 }, { 17, 3 }, { 64, 63 } };
	for (const auto& C : Cases)
	{
		const int N = C[0], M = C[1];
		std::vector<Complex> X(static_cast<size_t>(N), Complex(0.0, 0.0));
		X[static_cast<size_t>(M)] = 1.0;
		holo::wave::Fft1D(X, holo::wave::EFftDirection::Forward);
		double Err = 0.0;
		for (int K = 0; K < N; ++K)
		{
			const double Ang = -holo::kTwoPi * static_cast<double>((K * M) % N) / N;
			Err = std::max(Err, std::abs(X[static_cast<size_t>(K)] - Complex(std::cos(Ang), std::sin(Ang))));
		}
		HOLO_CHECK_MSG(Err < 1e-13, "delta N = %d m = %d: error %.3g", N, M, Err);
	}
}

HOLO_TEST(Wave, FftShiftEvenOddAndGridConvention)
{
	using holo::wave::GridSpec;
	for (int N : { 6, 7, 1, 2 })
	{
		// Natural-order signed frequency indices become sorted centred indices i - N/2 after FftShift.
		std::vector<double> V(static_cast<size_t>(N));
		for (int K = 0; K < N; ++K) { V[static_cast<size_t>(K)] = holo::wave::SignedFrequencyIndex(K, N); }
		std::vector<double> S = V;
		holo::wave::FftShift1D(S);
		bool bSorted = true;
		for (int I = 0; I < N; ++I) { bSorted = bSorted && S[static_cast<size_t>(I)] == static_cast<double>(I - N / 2); }
		HOLO_CHECK_MSG(bSorted, "FftShift ordering failed for N = %d", N);
		holo::wave::IfftShift1D(S);
		HOLO_CHECK(S == V);
	}
	// 2-D shift round trip on an odd x even grid.
	std::vector<int> A(5 * 4);
	for (int K = 0; K < 20; ++K) { A[static_cast<size_t>(K)] = K; }
	std::vector<int> B = A;
	holo::wave::FftShift2D(B, 5, 4);
	HOLO_CHECK(B != A);
	HOLO_CHECK(B[static_cast<size_t>(2 * 5 + 2)] == 0); // element (0,0) -> (Nx/2, Ny/2) = (2, 2)
	holo::wave::IfftShift2D(B, 5, 4);
	HOLO_CHECK(B == A);

	// Grid coordinates x_i = (i - N/2) dx, extents, frequency spacing and Nyquist.
	GridSpec G;
	G.Nx = 7; G.Ny = 8; G.DxM = 2e-6; G.DyM = 3e-6;
	HOLO_CHECK(G.IsValid());
	HOLO_CHECK(G.X(3) == 0.0 && G.Y(4) == 0.0);
	HOLO_CHECK_NEAR(G.X(0), -3 * 2e-6, 1e-20);
	HOLO_CHECK_NEAR(G.X(6), 3 * 2e-6, 1e-20);
	HOLO_CHECK_NEAR(G.Y(0), -4 * 3e-6, 1e-20);
	HOLO_CHECK_NEAR(G.Y(7), 3 * 3e-6, 1e-20);
	HOLO_CHECK_NEAR(G.WidthM(), 14e-6, 1e-20);
	HOLO_CHECK_NEAR(G.DfxPerM(), 1.0 / 14e-6, 1e-6);
	HOLO_CHECK_NEAR(G.NyquistYPerM(), 1.0 / 6e-6, 1e-6);
	HOLO_CHECK_NEAR(G.Fx(3), 0.0, 0.0);
	HOLO_CHECK_NEAR(G.Fy(0), -4.0 / 24e-6, 1e-6);
	GridSpec Bad = G;
	Bad.DxM = -1.0;
	HOLO_CHECK(!Bad.IsValid());
	HOLO_CHECK(holo::wave::ValidateGrid(Bad).HasCode("wave.grid.invalid_pitch"));
	Bad = G;
	Bad.Nx = 0;
	HOLO_CHECK(holo::wave::ValidateGrid(Bad).HasCode("wave.grid.invalid_size"));
}
