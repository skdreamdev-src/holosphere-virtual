// Tests for sources, thin elements, superposition, error metrics, the lens Fourier transform and binary field I/O.
#include "Science/HoloTest.h"

#include "Science/HoloField.h"
#include "Science/HoloFieldIO.h"
#include "Science/HoloPropagation.h"
#include "Science/HoloRandom.h"
#include "Science/HoloWaveReference.h"
#include "Science/HoloWaveSources.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace holo::wave_field_test
{
	using namespace holo::wave;

	GridSpec MakeGrid(int Nx, int Ny, double Dx, double Dy)
	{
		GridSpec G;
		G.Nx = Nx; G.Ny = Ny; G.DxM = Dx; G.DyM = Dy;
		return G;
	}

	size_t CountOpen(const Field2D& F)
	{
		size_t N = 0;
		for (const holo::Complex& V : F.Data) { N += std::norm(V) > 0.0 ? 1u : 0u; }
		return N;
	}

	std::string TempPath(const char* Name)
	{
		std::error_code Ec;
		std::filesystem::path Dir = std::filesystem::temp_directory_path(Ec);
		if (Ec) { Dir = std::filesystem::path("."); }
		const std::u8string U = (Dir / Name).u8string();
		return std::string(U.begin(), U.end());
	}

	std::FILE* Open(const std::string& Path, const char* Mode)
	{
		std::FILE* F = nullptr;
#if defined(_MSC_VER)
		if (fopen_s(&F, Path.c_str(), Mode) != 0) { return nullptr; }
#else
		F = std::fopen(Path.c_str(), Mode);
#endif
		return F;
	}

	std::vector<unsigned char> ReadBytes(const std::string& Path)
	{
		std::vector<unsigned char> B;
		std::FILE* F = Open(Path, "rb");
		if (F == nullptr) { return B; }
		int C;
		while ((C = std::fgetc(F)) != EOF) { B.push_back(static_cast<unsigned char>(C)); }
		std::fclose(F);
		return B;
	}

	void WriteBytes(const std::string& Path, const std::vector<unsigned char>& B)
	{
		std::FILE* F = Open(Path, "wb");
		if (F == nullptr) { return; }
		std::fwrite(B.data(), 1, B.size(), F);
		std::fclose(F);
	}
}

HOLO_TEST(Wave, AperturesCoverExactSampleCounts)
{
	using namespace holo::wave_field_test;
	const GridSpec G = MakeGrid(64, 48, 2e-6, 3e-6);
	for (int M : { 1, 2, 7, 8, 13 })
	{
		Field2D F;
		MakePlaneWave(G, 633e-9, 1.0, 0.0, 0.0, F);
		ApplyRectangularAperture(F, M * 2e-6, 5 * 3e-6);
		HOLO_CHECK_MSG(CountOpen(F) == static_cast<size_t>(M * 5), "rect %d x 5 samples: %llu open", M, static_cast<unsigned long long>(CountOpen(F)));
	}
	// Width given with round-off (3.9999999 samples) still selects 4 samples (1e-6 sample tolerance).
	Field2D F;
	MakePlaneWave(G, 633e-9, 1.0, 0.0, 0.0, F);
	ApplySingleSlit(F, 4 * 2e-6 * (1.0 - 2.5e-8));
	HOLO_CHECK(CountOpen(F) == static_cast<size_t>(4 * G.Ny));
	// Double slit: 2 slits x 3 samples x 6 rows; slits centred at +-d/2.
	MakePlaneWave(G, 633e-9, 1.0, 0.0, 0.0, F);
	HOLO_CHECK(ApplyDoubleSlit(F, 3 * 2e-6, 10 * 2e-6, 6 * 3e-6).Ok());
	HOLO_CHECK(CountOpen(F) == 36u);
	HOLO_CHECK(std::norm(F.At(32 + 5, 24)) > 0.0 && std::norm(F.At(32 - 5, 24)) > 0.0 && std::norm(F.At(32, 24)) == 0.0);
	// Circular aperture: sample count approximates the area pi R^2 / (dx dy) within the perimeter band.
	const GridSpec Gc = MakeGrid(128, 128, 1e-6, 1e-6);
	MakePlaneWave(Gc, 633e-9, 1.0, 0.0, 0.0, F);
	ApplyCircularAperture(F, 80e-6);
	const double Area = holo::kPi * 40.0 * 40.0;
	HOLO_CHECK_MSG(std::fabs(static_cast<double>(CountOpen(F)) - Area) < 2.0 * holo::kPi * 40.0, "circle count %llu vs area %.1f",
		static_cast<unsigned long long>(CountOpen(F)), Area);
	// Narrow features and clipping are reported.
	MakePlaneWave(G, 633e-9, 1.0, 0.0, 0.0, F);
	HOLO_CHECK(ApplySingleSlit(F, 1e-6).HasCode("wave.sampling.feature_undersampled"));
	MakePlaneWave(G, 633e-9, 1.0, 0.0, 0.0, F);
	HOLO_CHECK(ApplyRectangularAperture(F, 1.0, 1.0).HasCode("wave.element.exceeds_grid"));
	MakePlaneWave(G, 633e-9, 1.0, 0.0, 0.0, F);
	HOLO_CHECK(ApplyRectangularAperture(F, 1e-6, 1e-6, 1.0, 1.0).HasCode("wave.element.blocks_all"));
}

HOLO_TEST(Wave, GratingsLensAndSources)
{
	using namespace holo::wave_field_test;
	const double Lambda = 0.5e-6;
	// Binary amplitude grating: period 16 samples, duty 0.25 -> exactly 25 % open.
	const GridSpec G = MakeGrid(256, 8, 1e-6, 1e-6);
	Field2D F;
	MakePlaneWave(G, Lambda, 1.0, 0.0, 0.0, F);
	HOLO_CHECK(ApplyBinaryAmplitudeGrating(F, 16e-6, 0.25).Ok());
	HOLO_CHECK(CountOpen(F) == G.Count() / 4);

	// Sinusoidal phase grating t = exp(i (m/2) sin(2 pi x / p)): order q carries J_q(m/2)^2 (Jacobi-Anger). The window
	// holds 16 whole periods, so the DFT has exact lines at multiples of 16 bins; orders beyond Nyquist (|q| > 8) carry
	// J_q(1.2)^2 < 1e-16, hence tolerance 1e-12.
	MakePlaneWave(G, Lambda, 1.0, 0.0, 0.0, F);
	const double Mpp = 2.4;
	HOLO_CHECK(ApplySinusoidalPhaseGrating(F, 16e-6, Mpp).Ok());
	std::vector<holo::Complex> Row(F.Data.begin(), F.Data.begin() + G.Nx);
	holo::wave::Fft1D(Row, holo::wave::EFftDirection::Forward);
	double Total = 0.0;
	for (const holo::Complex& V : Row) { Total += std::norm(V); }
	for (int Q = -3; Q <= 3; ++Q)
	{
		const double Pq = std::norm(Row[static_cast<size_t>((16 * Q + G.Nx) % G.Nx)]) / Total;
		const double Jq = std::cyl_bessel_j(static_cast<double>(std::abs(Q)), 0.5 * Mpp);
		HOLO_CHECK_MSG(std::fabs(Pq - Jq * Jq) < 1e-12, "order %d: %.15f vs J^2 %.15f", Q, Pq, Jq * Jq);
	}

	// Thin lens on a plane wave: phase -k r^2 / (2 f) exactly; aliasing warning when f < 2 r_max dx / lambda.
	const GridSpec Gl = MakeGrid(64, 64, 10e-6, 10e-6);
	MakePlaneWave(Gl, Lambda, 1.0, 0.0, 0.0, F);
	HOLO_CHECK(ApplyThinLens(F, 0.5).Ok());
	const double K = holo::kTwoPi / Lambda;
	double PhErr = 0.0;
	for (int J = 0; J < Gl.Ny; J += 7)
	{
		for (int I = 0; I < Gl.Nx; I += 5)
		{
			const double R2 = Gl.X(I) * Gl.X(I) + Gl.Y(J) * Gl.Y(J);
			PhErr = std::max(PhErr, std::fabs(holo::WrapPhase(std::arg(F.At(I, J)) + K * R2 / (2.0 * 0.5))));
		}
	}
	HOLO_CHECK(PhErr < 1e-12);
	MakePlaneWave(Gl, Lambda, 1.0, 0.0, 0.0, F);
	HOLO_CHECK(ApplyThinLens(F, 0.005).HasCode("wave.sampling.lens_undersampled")); // needs |f| >= 2 * 0.32 mm * 10 um / 0.5 um = 12.8 mm
	MakePlaneWave(Gl, Lambda, 1.0, 0.0, 0.0, F);
	HOLO_CHECK(ApplyThinLens(F, 0.005, 0.2e-3).Ok()); // a 0.2 mm pupil only needs f >= 4 mm
	HOLO_CHECK(CountOpen(F) < Gl.Count());

	// Point source: |U| = A on axis; exact and paraxial forms agree to O(rho^4 / z^3) at small angles.
	Field2D Pe, Pp;
	HOLO_CHECK(MakePointSource(Gl, Lambda, 0.0, 0.0, 0.2, 2.0, ESphericalWaveModel::Exact, Pe).Ok());
	HOLO_CHECK(MakePointSource(Gl, Lambda, 0.0, 0.0, 0.2, 2.0, ESphericalWaveModel::Paraxial, Pp).Ok());
	HOLO_CHECK_NEAR(std::abs(Pe.At(32, 32)), 2.0, 1e-15);
	// Max rho = 0.45 mm: k rho^4 / (8 z^3) = 4e-6 rad and amplitude factor z / r = 1 - 2.5e-6.
	HOLO_CHECK(MaxAbsoluteError(Pe.Data, Pp.Data).Value < 2e-5);
	HOLO_CHECK(MakePointSource(Gl, Lambda, 0.0, 0.0, 1e-3, 1.0, ESphericalWaveModel::Exact, Pe).HasCode("wave.sampling.source_undersampled"));

	// Gaussian beam at the waist: |U(w0)| = A / e and power = A^2 pi w0^2 / 2 (well-sampled, untruncated).
	GaussianBeamParams Gp;
	Gp.WaistRadiusM = 100e-6;
	Gp.Amplitude = 1.5;
	const GridSpec Gg = MakeGrid(200, 200, 4e-6, 4e-6);
	Field2D B;
	HOLO_CHECK(MakeGaussianBeam(Gg, Lambda, Gp, B).Ok());
	HOLO_CHECK_NEAR(std::abs(B.At(100 + 25, 100)), 1.5 / std::exp(1.0), 1e-14);
	HOLO_CHECK_NEAR(B.Power() / (1.5 * 1.5 * holo::kPi * 1e-8 / 2.0), 1.0, 1e-10);
	const GaussianBeamQuantities Q = ComputeGaussianBeam(Lambda, 100e-6, 0.1);
	HOLO_CHECK_NEAR(Q.RayleighRangeM, holo::kPi * 1e-8 / Lambda, 1e-15);
	HOLO_CHECK_NEAR(Q.BeamRadiusM, 100e-6 * std::sqrt(1.0 + std::pow(0.1 / Q.RayleighRangeM, 2.0)), 1e-18);
	Gp.WaistRadiusM = 1e-3;
	HOLO_CHECK(MakeGaussianBeam(Gg, Lambda, Gp, B).HasCode("wave.source.truncated"));
	Gp.WaistRadiusM = 3e-6;
	HOLO_CHECK(MakeGaussianBeam(Gg, Lambda, Gp, B).HasCode("wave.sampling.source_undersampled"));

	// Superposition of two plane waves tilted by +-theta: I = 4 cos^2(2 pi sin(theta) x / lambda).
	const GridSpec Gs = MakeGrid(128, 4, 1e-6, 1e-6);
	Field2D A1, A2;
	MakePlaneWave(Gs, Lambda, 1.0, 0.01, 0.0, A1);
	MakePlaneWave(Gs, Lambda, 1.0, -0.01, 0.0, A2);
	HOLO_CHECK(AddField(A1, A2).Ok());
	double IErr = 0.0;
	for (int I = 0; I < Gs.Nx; ++I)
	{
		const double C = std::cos(holo::kTwoPi * std::sin(0.01) * Gs.X(I) / Lambda);
		IErr = std::max(IErr, std::fabs(std::norm(A1.At(I, 0)) - 4.0 * C * C));
	}
	HOLO_CHECK(IErr < 1e-12);
	Field2D Other;
	MakePlaneWave(MakeGrid(64, 4, 1e-6, 1e-6), Lambda, 1.0, 0.0, 0.0, Other);
	HOLO_CHECK(AddField(A1, Other).HasCode("wave.element.grid_mismatch"));
	// Tilt beyond Nyquist is flagged (sin(0.4) / 0.5 um = 7.8e5 /m > 5e5 /m).
	HOLO_CHECK(MakePlaneWave(Gs, Lambda, 1.0, 0.4, 0.0, A2).HasCode("wave.sampling.source_undersampled"));
}

HOLO_TEST(Wave, MetricsDefinitionsAndUndefinedCases)
{
	using holo::Complex;
	using namespace holo::wave;
	const std::vector<Complex> R = { { 1.0, 0.0 }, { 0.0, 2.0 }, { -1.0, -1.0 } };
	std::vector<Complex> C = R;
	C[1] += Complex(0.0, 0.2);
	HOLO_CHECK_NEAR(MaxAbsoluteError(R, C).Value, 0.2, 1e-15);
	// sum |r|^2 = 1 + 4 + 2 = 7.
	HOLO_CHECK_NEAR(RelativeL2Error(R, C).Value, 0.2 / std::sqrt(7.0), 1e-15);
	HOLO_CHECK_NEAR(NormalizedMeanSquareError(R, C).Value, 0.04 / 7.0, 1e-15);
	// Undefined cases are explicit, never NaN.
	const std::vector<Complex> Zero(3, Complex(0.0, 0.0));
	const holo::Metric Mz = RelativeL2Error(Zero, C);
	HOLO_CHECK(!Mz.bDefined && Mz.Note.find("zero") != std::string::npos && Mz.Value == 0.0);
	HOLO_CHECK(!RelativeL2Error(R, std::vector<Complex>(2)).bDefined);
	HOLO_CHECK(!PowerDeviation(0.0, 1.0).bDefined);
	HOLO_CHECK_NEAR(PowerDeviation(2.0, 2.5).Value, 0.25, 1e-15);
	HOLO_CHECK(!PearsonCorrelation({ 1.0, 1.0, 1.0 }, { 1.0, 2.0, 3.0 }).bDefined);
	// cov = 4.5, var_a = 2, var_b = 61/6 -> r = 4.5 / sqrt(61/3).
	HOLO_CHECK_NEAR(PearsonCorrelation({ 1.0, 2.0, 3.0 }, { 2.0, 4.0, 6.5 }).Value, 4.5 / std::sqrt(61.0 / 3.0), 1e-15);
	// Phase error is wrapping-aware: pi - 0.01 vs -pi + 0.01 differ by 0.02 rad, not 2 pi - 0.02.
	const std::vector<Complex> Pa = { std::polar(1.0, holo::kPi - 0.01) }, Pb = { std::polar(1.0, -holo::kPi + 0.01) };
	HOLO_CHECK_NEAR(PhaseError(Pa, Pb).Value, 0.02, 1e-12);
	// A global piston is removed on request; samples below the amplitude threshold are masked.
	const std::vector<Complex> Q1 = { std::polar(1.0, 0.1), std::polar(1.0, 0.5), std::polar(1e-9, 3.0) };
	const std::vector<Complex> Q2 = { std::polar(1.0, 0.8), std::polar(1.0, 1.2), std::polar(1e-9, -3.0) };
	HOLO_CHECK_NEAR(PhaseError(Q1, Q2, 1e-3, false).Value, 0.7, 1e-12);
	HOLO_CHECK_NEAR(PhaseError(Q1, Q2, 1e-3, true).Value, 0.0, 1e-12);
	HOLO_CHECK(!PhaseError(Zero, Zero).bDefined);
	// NMSE with optimal scale: a scaled copy has zero error; an all-zero candidate gives exactly 1.
	const std::vector<double> T = { 0.0, 1.0, 4.0, 1.0 };
	HOLO_CHECK_NEAR(NmseWithOptimalScale(T, { 0.0, 3.0, 12.0, 3.0 }).Value, 0.0, 1e-15);
	HOLO_CHECK_NEAR(NmseWithOptimalScale(T, { 0.0, 0.0, 0.0, 0.0 }).Value, 1.0, 1e-15);
	HOLO_CHECK(!NmseWithOptimalScale({ 0.0, 0.0 }, { 1.0, 2.0 }).bDefined);
	// Masks restrict the evaluation.
	const std::vector<uint8_t> Mask = { 1, 0, 1 };
	HOLO_CHECK_NEAR(MaxAbsoluteError(R, C, &Mask).Value, 0.0, 0.0);
	// CompareFields refuses mismatched grids.
	Field2D Fa, Fb;
	GridSpec G;
	G.Nx = 4; G.Ny = 4; G.DxM = 1e-6; G.DyM = 1e-6;
	MakePlaneWave(G, 0.5e-6, 1.0, 0.0, 0.0, Fa);
	G.DxM = 2e-6;
	MakePlaneWave(G, 0.5e-6, 1.0, 0.0, 0.0, Fb);
	holo::ValidationReport Rep;
	const std::vector<holo::Metric> Ms = CompareFields(Fa, Fb, &Rep);
	HOLO_CHECK(Rep.HasCode("wave.compare.grid_mismatch") && Ms.size() == 5 && !Ms[0].bDefined);
	const std::vector<holo::Metric> Same = CompareFields(Fa, Fa);
	HOLO_CHECK(Same.size() == 5 && FindMetric(Same, "relative_l2_error")->bDefined && FindMetric(Same, "relative_l2_error")->Value == 0.0);
}

HOLO_TEST(Wave, LensFourierTransformGaussian)
{
	using namespace holo::wave_field_test;
	// 2f system: a waist w0 at the front focal plane maps to a Gaussian of waist w_f = lambda f / (pi w0) at the back
	// focal plane with |U_f(0)| = A pi w0^2 / (lambda f) (continuous FT of exp(-r^2 / w0^2)). Sampling: w0 = 6 dx
	// (spectrum e^-89 at Nyquist), input half-window 10.7 w0; w_f = N dx / (pi w0) = 6.8 output pitches, output
	// half-window 9.4 w_f -> truncation and aliasing below 1e-30, so the discrete result equals the continuous FT.
	const GridSpec G = MakeGrid(128, 128, 4e-6, 4e-6);
	const double Lambda = 0.5e-6, F = 0.1;
	GaussianBeamParams P;
	P.WaistRadiusM = 24e-6;
	Field2D In;
	HOLO_CHECK(MakeGaussianBeam(G, Lambda, P, In).Ok());
	Field2D Out;
	HOLO_CHECK(LensFourierTransform(In, F, EFftDirection::Forward, Out).Ok());
	HOLO_CHECK_NEAR(Out.Grid.DxM, Lambda * F / (128 * 4e-6), 1e-18);
	HOLO_CHECK_NEAR(Out.PlaneZM, 2.0 * F, 1e-15);
	const double Wf = Lambda * F / (holo::kPi * 24e-6);
	const double A0 = holo::kPi * 24e-6 * 24e-6 / (Lambda * F);
	double Err = 0.0;
	for (int J = 0; J < 128; ++J)
	{
		for (int I = 0; I < 128; ++I)
		{
			const double R2 = Out.Grid.X(I) * Out.Grid.X(I) + Out.Grid.Y(J) * Out.Grid.Y(J);
			Err = std::max(Err, std::fabs(std::abs(Out.At(I, J)) - A0 * std::exp(-R2 / (Wf * Wf))));
		}
	}
	HOLO_CHECK_MSG(Err < 1e-10 * A0, "lens FT Gaussian error %.3g (peak %.3g)", Err, A0);
	HOLO_CHECK_NEAR(Out.Power() / In.Power(), 1.0, 1e-12);
	// Inverse transform returns the input field on the input grid.
	Field2D Back;
	HOLO_CHECK(LensFourierTransform(Out, F, EFftDirection::Inverse, Back).Ok());
	HOLO_CHECK(Back.Grid.SameAs(G, 1e-12));
	HOLO_CHECK(RelativeL2Error(In.Data, Back.Data).Value < 1e-14);
	HOLO_CHECK(LensFourierTransform(In, -0.1, EFftDirection::Forward, Out).HasCode("wave.lens.invalid_focal_length"));
}

HOLO_TEST(Wave, FieldBinaryRoundTripAndCorruption)
{
	using namespace holo::wave_field_test;
	// Random odd-sized field, non-trivial metadata.
	Field2D F;
	CreateField(MakeGrid(33, 17, 3.5e-6, 4.25e-6), 532e-9, -0.0125, F);
	holo::Rng Rng(3);
	for (holo::Complex& V : F.Data) { V = holo::Complex(Rng.NextUniform() - 0.5, 1e-300 * Rng.NextUniform()); }
	const std::string Path = TempPath("holo_wave_io_test.holofld");
	std::string Sha;
	HOLO_CHECK(SaveFieldBinary(Path, F, &Sha).Ok());
	HOLO_CHECK(Sha.size() == 64);
	Field2D L;
	HOLO_CHECK(LoadFieldBinary(Path, L).Ok());
	HOLO_CHECK(L.Grid.Nx == 33 && L.Grid.Ny == 17 && L.Grid.DxM == F.Grid.DxM && L.Grid.DyM == F.Grid.DyM);
	HOLO_CHECK(L.WavelengthM == F.WavelengthM && L.PlaneZM == F.PlaneZM && L.Data == F.Data); // bit-exact
	std::string Upper = Sha;
	for (char& Ch : Upper) { if (Ch >= 'a' && Ch <= 'f') { Ch = static_cast<char>(Ch - 'a' + 'A'); } }
	HOLO_CHECK(LoadFieldBinary(Path, L, Upper).Ok());
	HOLO_CHECK(LoadFieldBinary(Path, L, std::string(64, '0')).HasCode("wave.io.expected_checksum_mismatch") && L.Data.empty());
	const std::vector<unsigned char> Good = ReadBytes(Path);
	HOLO_CHECK(Good.size() == 64u + 33u * 17u * 16u + 32u);

	auto Expect = [&](std::vector<unsigned char> Bytes, const char* Code) {
		WriteBytes(Path, Bytes);
		Field2D Tmp;
		const holo::ValidationReport R = LoadFieldBinary(Path, Tmp);
		HOLO_CHECK_MSG(R.HasCode(Code) && Tmp.Data.empty(), "expected %s:\n%s", Code, R.ToText().c_str());
	};
	std::vector<unsigned char> B = Good;
	B[64 + 100] ^= 0x01; // one payload bit
	Expect(B, "wave.io.checksum_mismatch");
	B = Good;
	B[24] ^= 0x01;       // lowest mantissa bit of dx: still a valid header, caught by the checksum over the header
	Expect(B, "wave.io.checksum_mismatch");
	B = Good;
	B.resize(B.size() - 10);
	Expect(B, "wave.io.truncated");
	B = Good;
	B.resize(64 + 160);
	Expect(B, "wave.io.truncated");
	B = Good;
	B.push_back(0);
	Expect(B, "wave.io.trailing_data");
	B = Good;
	B[0] = 'X';
	Expect(B, "wave.io.bad_magic");
	B = Good;
	B[8] = 2;
	Expect(B, "wave.io.unsupported_version");
	B = Good;
	B[16] = 0; B[17] = 0; // Nx = 0
	Expect(B, "wave.io.invalid_header");
	Expect(std::vector<unsigned char>(10, 0), "wave.io.truncated");
	std::remove(Path.c_str());
	HOLO_CHECK(LoadFieldBinary(Path, L).HasCode("wave.io.open_failed"));
	Field2D Bad = F;
	Bad.Data.pop_back();
	HOLO_CHECK(SaveFieldBinary(Path, Bad).HasCode("wave.io.invalid_field"));
	HOLO_CHECK(SaveFieldBinary(TempPath("no_such_dir_holo/x/y.holofld"), F).HasCode("wave.io.open_failed"));
}
