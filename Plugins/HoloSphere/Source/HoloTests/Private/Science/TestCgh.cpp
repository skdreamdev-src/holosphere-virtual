// CGH tests: phase wrapping/quantisation, Gerchberg-Saxton convergence (Fienup monotonicity), seed determinism,
// Fourier and Fresnel reconstruction geometry, resolution dependence, encodings, invalid input and edge cases.
#include "Science/HoloTest.h"

#include "Science/HoloCgh.h"
#include "Science/HoloWaveReference.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <vector>

namespace holo::cgh_test
{
	using namespace holo::cgh;

	CghSettings FourierSettings(int N, int Iterations)
	{
		CghSettings S;
		S.Geometry = ECghGeometry::Fourier;
		S.WavelengthM = 532e-9;
		S.PixelPitchXM = S.PixelPitchYM = 8e-6;
		S.Nx = S.Ny = N;
		S.FocalLengthM = 0.2;
		S.Iterations = Iterations;
		S.Seed = 12345;
		return S;
	}

	CghSettings FresnelSettings(int N, int Iterations, double Z)
	{
		CghSettings S = FourierSettings(N, Iterations);
		S.Geometry = ECghGeometry::Fresnel;
		S.DistanceM = Z;
		S.ReconstructionMethod = holo::wave::EPropagationMethod::AngularSpectrum;
		return S;
	}

	/** Adds a filled axis-aligned rectangle [I0, I1) x [J0, J1) of value V. */
	void AddRect(std::vector<double>& T, int N, int I0, int J0, int I1, int J1, double V = 1.0)
	{
		for (int J = J0; J < J1; ++J) { for (int I = I0; I < I1; ++I) { T[static_cast<size_t>(J * N + I)] = V; } }
	}

	/** Binary "H" glyph centred in an N x N frame, stroke width N/16, height N/2. */
	CghTarget LetterH(int N)
	{
		CghTarget T;
		T.Intensity.assign(static_cast<size_t>(N * N), 0.0);
		const int W = N / 16, H0 = N / 4, H1 = 3 * N / 4, L0 = 5 * N / 16, R0 = 11 * N / 16 - W;
		AddRect(T.Intensity, N, L0, H0, L0 + W, H1);
		AddRect(T.Intensity, N, R0, H0, R0 + W, H1);
		AddRect(T.Intensity, N, L0, N / 2 - W / 2, R0 + W, N / 2 + W / 2 + W % 2);
		return T;
	}

	double MetricOf(const std::vector<holo::Metric>& Ms, const char* Name)
	{
		const holo::Metric* M = holo::wave::FindMetric(Ms, Name);
		return (M != nullptr && M->bDefined) ? M->Value : std::nan("");
	}
}

HOLO_TEST(Cgh, PhaseWrappingAndQuantisation)
{
	using namespace holo::cgh_test;
	// Wrapping to [0, 2 pi) for negative, large and boundary inputs.
	HOLO_CHECK_NEAR(WrapPhaseTwoPi(-0.1), holo::kTwoPi - 0.1, 1e-15);
	HOLO_CHECK(WrapPhaseTwoPi(holo::kTwoPi) == 0.0);
	HOLO_CHECK(WrapPhaseTwoPi(-1e-18) < holo::kTwoPi);
	HOLO_CHECK_NEAR(WrapPhaseTwoPi(101.0 * holo::kPi), holo::kPi, 1e-12);
	bool bRange = true;
	for (int K = -2000; K <= 2000; ++K)
	{
		const double W = WrapPhaseTwoPi(0.0137 * K * K - 3.3 * K);
		bRange = bRange && W >= 0.0 && W < holo::kTwoPi;
	}
	HOLO_CHECK(bRange);
	// Quantisation: exactly L values k 2 pi / L, nearest-level rounding, 2 pi - eps wraps to level 0.
	for (int L : { 2, 3, 4, 8, 256 })
	{
		std::set<double> Values;
		bool bOnGrid = true;
		for (int K = 0; K < 20000; ++K)
		{
			const double Q = QuantisePhase(-7.0 + 14.0 * K / 20000.0, L);
			Values.insert(Q);
			const double Level = Q / (holo::kTwoPi / L);
			bOnGrid = bOnGrid && std::fabs(Level - std::round(Level)) < 1e-9 && Q >= 0.0 && Q < holo::kTwoPi;
		}
		HOLO_CHECK_MSG(static_cast<int>(Values.size()) == L && bOnGrid, "L = %d: %d distinct values", L, static_cast<int>(Values.size()));
	}
	HOLO_CHECK(QuantisePhase(holo::kTwoPi - 1e-6, 4) == 0.0);
	HOLO_CHECK_NEAR(QuantisePhase(0.26 * holo::kTwoPi, 4), 0.25 * holo::kTwoPi, 1e-15);
	HOLO_CHECK(QuantiseAmplitude(0.49, 2) == 0.0 && QuantiseAmplitude(0.51, 2) == 1.0);
	HOLO_CHECK(QuantiseAmplitude(0.3, 3) == 0.5 && QuantiseAmplitude(-2.0, 0) == 0.0 && QuantiseAmplitude(7.0, 0) == 1.0);

	// A computed hologram's phase map lies in [0, 2 pi) and uses only the configured levels.
	CghSettings S = FourierSettings(32, 3);
	S.QuantisationLevels = 8;
	const CghResult R = ComputeHologram(S, LetterH(32));
	HOLO_CHECK(R.Status == holo::ESolverStatus::Completed);
	std::set<double> Used;
	bool bValid = true;
	for (size_t K = 0; K < R.PhaseMapRad.size(); ++K)
	{
		const double P = R.PhaseMapRad[K];
		Used.insert(P);
		bValid = bValid && P >= 0.0 && P < holo::kTwoPi && std::fabs(R.DisplayTexture[K] - P / holo::kTwoPi) < 1e-15 && R.AmplitudeMap[K] == 1.0;
	}
	HOLO_CHECK(bValid && Used.size() <= 8u && Used.size() >= 6u);
}

HOLO_TEST(Cgh, GerchbergSaxtonConvergence)
{
	using namespace holo::cgh_test;
	// Off-axis two-rectangle target, 64 x 64 Fourier hologram, 40 GS iterations.
	CghTarget T;
	T.Intensity.assign(64 * 64, 0.0);
	AddRect(T.Intensity, 64, 10, 12, 26, 20);
	AddRect(T.Intensity, 64, 36, 30, 44, 50, 0.5);
	const CghResult R = ComputeHologram(FourierSettings(64, 40), T);
	HOLO_CHECK(R.Status == holo::ESolverStatus::Completed);
	HOLO_CHECK(R.ConvergenceAmplitudeError.size() == 41u && R.ConvergenceNmse.size() == 41u);
	// Error reduction is a sequence of alternating projections with a unitary operator, so the Fienup error
	// sum (|T_k| - A)^2 cannot increase (Fienup 1982). Allowance: 1e-12 of the initial error for round-off.
	const std::vector<double>& E = R.ConvergenceAmplitudeError;
	bool bMonotone = true;
	for (size_t K = 1; K < E.size(); ++K) { bMonotone = bMonotone && E[K] <= E[K - 1] + 1e-12 * E[0]; }
	HOLO_CHECK(bMonotone);
	// Documented thresholds for this target (measured: E_0 = 0.195, E_40 = 0.096; intensity NMSE 0.079 -> 0.026;
	// correlation 0.986). GS stagnates after a few tens of iterations (known behaviour of error reduction), so the
	// thresholds are E_40 < 0.12, E_40 < 0.6 E_0, NMSE_40 < 0.05 and correlation > 0.95.
	HOLO_CHECK_MSG(E.back() < 0.12 && E.back() < 0.6 * E.front(), "Fienup error %.4g -> %.4g", E.front(), E.back());
	HOLO_CHECK(R.ConvergenceNmse.back() < 0.05 && R.ConvergenceNmse.back() < R.ConvergenceNmse.front());
	HOLO_CHECK(MetricOf(R.Metrics, "pearson_correlation") > 0.95);
	HOLO_CHECK_NEAR(MetricOf(R.Metrics, "gs_final_amplitude_error"), E.back(), 0.0);
	HOLO_NOTE("Fienup error E_0 = %.4f, E_10 = %.4f, E_40 = %.4f; intensity NMSE %.4f -> %.4f; efficiency %.4f, correlation %.4f",
		E[0], E[10], E[40], R.ConvergenceNmse.front(), R.ConvergenceNmse.back(), MetricOf(R.Metrics, "diffraction_efficiency"),
		MetricOf(R.Metrics, "pearson_correlation"));
}

HOLO_TEST(Cgh, SeedDeterminism)
{
	using namespace holo::cgh_test;
	CghSettings S = FourierSettings(32, 5);
	const CghTarget T = LetterH(32);
	const CghResult A = ComputeHologram(S, T);
	const CghResult B = ComputeHologram(S, T);
	HOLO_CHECK(A.Status == holo::ESolverStatus::Completed && B.Status == holo::ESolverStatus::Completed);
	// Same seed -> bit-identical maps, fields and hashes (single-threaded, fixed operation order, portable RNG).
	HOLO_CHECK(A.PhaseMapRad == B.PhaseMapRad && A.Reconstruction.Data == B.Reconstruction.Data);
	HOLO_CHECK(A.HologramSha256 == B.HologramSha256 && A.HologramSha256.size() == 64u && A.TargetSha256 == B.TargetSha256);
	HOLO_CHECK(A.ConvergenceAmplitudeError == B.ConvergenceAmplitudeError);
	S.Seed = 12346;
	const CghResult C = ComputeHologram(S, T);
	HOLO_CHECK(C.PhaseMapRad != A.PhaseMapRad && C.HologramSha256 != A.HologramSha256);
	HOLO_CHECK(C.TargetSha256 == A.TargetSha256 && C.Settings.Seed == 12346u);
	// Zero initial phase does not consume the seed: different seeds give identical holograms.
	S.InitialPhase = ECghInitialPhase::Zero;
	const CghResult Z1 = ComputeHologram(S, T);
	S.Seed = 999;
	const CghResult Z2 = ComputeHologram(S, T);
	HOLO_CHECK(Z1.HologramSha256 == Z2.HologramSha256);
}

HOLO_TEST(Cgh, FourierHologramReconstructsBinaryTarget)
{
	using namespace holo::cgh_test;
	const CghTarget T = LetterH(128);
	const CghResult R = ComputeHologram(FourierSettings(128, 30), T);
	HOLO_CHECK(R.Status == holo::ESolverStatus::Completed);
	HOLO_CHECK(R.Disclaimer == "Numerical reconstruction quality does not prove physical correctness.");
	// Geometry: target pitch lambda f / (N dx), reconstruction plane at 2f.
	HOLO_CHECK_NEAR(R.TargetGrid.DxM, 532e-9 * 0.2 / (128 * 8e-6), 1e-18);
	HOLO_CHECK_NEAR(R.Reconstruction.PlaneZM, 0.4, 1e-15);
	const double Corr = MetricOf(R.Metrics, "pearson_correlation");
	const double Eff = MetricOf(R.Metrics, "diffraction_efficiency");
	// Thresholds: measured correlation 0.985 and efficiency 0.905 (phase-only GS of a binary target leaves speckle, so
	// neither reaches 1). Thresholds 0.95 / 0.85 leave margin for compiler/platform round-off differences.
	HOLO_CHECK_MSG(Corr > 0.95, "correlation %.4f", Corr);
	HOLO_CHECK_MSG(Eff > 0.85, "efficiency %.4f", Eff);
	// The direct random-phase hologram (no iterations) is clearly worse: GS improves the reconstruction.
	const CghResult D = ComputeHologram(FourierSettings(128, 0), T);
	HOLO_CHECK(MetricOf(D.Metrics, "pearson_correlation") < Corr && MetricOf(D.Metrics, "nmse_optimal_scale") > MetricOf(R.Metrics, "nmse_optimal_scale"));
	// An unencoded complex hologram reproduces the target exactly (inverse of an exact operator): NMSE at round-off.
	CghSettings Sc = FourierSettings(128, 0);
	Sc.Encoding = ECghEncoding::Complex;
	const CghResult C = ComputeHologram(Sc, T);
	HOLO_CHECK_MSG(MetricOf(C.Metrics, "nmse_optimal_scale") < 1e-24, "complex NMSE %.3g", MetricOf(C.Metrics, "nmse_optimal_scale"));
	HOLO_CHECK_NEAR(MetricOf(C.Metrics, "diffraction_efficiency"), 1.0, 1e-12);
	// Reconstruction is reproducible through the public API.
	holo::wave::Field2D Again;
	HOLO_CHECK(ReconstructHologram(R.Hologram, R.Settings, Again).Ok());
	HOLO_CHECK(holo::wave::RelativeL2Error(R.Reconstruction.Data, Again.Data).Value < 1e-14);
	HOLO_NOTE("GS(30) corr %.4f eff %.4f nmse %.4f uniformity %.4f speckle %.4f | direct corr %.4f nmse %.4f | %.1f ms",
		Corr, Eff, MetricOf(R.Metrics, "nmse_optimal_scale"), MetricOf(R.Metrics, "uniformity"), MetricOf(R.Metrics, "speckle_contrast"),
		MetricOf(D.Metrics, "pearson_correlation"), MetricOf(D.Metrics, "nmse_optimal_scale"), R.ElapsedMs);
}

HOLO_TEST(Cgh, FresnelHologramDepthSelectivity)
{
	using namespace holo::cgh_test;
	// 128^2, 8 um pitch, 532 nm, z = 10 mm <= z_c = 15.4 mm (alias-free ASM). Fresnel GS with 20 iterations.
	const double Z = 0.01;
	const CghTarget T = LetterH(128);
	const CghResult R = ComputeHologram(FresnelSettings(128, 20, Z), T);
	HOLO_CHECK_MSG(R.Status == holo::ESolverStatus::Completed, "%s", R.Diagnostics.ToText().c_str());
	HOLO_CHECK(!R.Diagnostics.HasCode("wave.sampling.aliasing"));
	HOLO_CHECK(R.TargetGrid.SameAs(R.HologramGrid) && R.Sampling.bFieldAware);
	// Measured: 0.976 at z0, at most 0.44 at 0.5 / 0.8 / 1.25 / 1.5 z0. Thresholds: > 0.9 at z0, and every wrong
	// distance at least 0.4 below the in-focus value.
	const double CorrAt = MetricOf(R.Metrics, "pearson_correlation");
	HOLO_CHECK_MSG(CorrAt > 0.9, "correlation at the design distance %.4f", CorrAt);
	bool bMonotone = true;
	for (size_t K = 1; K < R.ConvergenceAmplitudeError.size(); ++K)
	{
		bMonotone = bMonotone && R.ConvergenceAmplitudeError[K] <= R.ConvergenceAmplitudeError[K - 1] * (1.0 + 1e-12);
	}
	HOLO_CHECK(bMonotone); // unpadded ASM without evanescent bins is unitary
	// Reconstruct at wrong distances: the image defocuses, the correlation with the target drops.
	double Worst = 0.0;
	for (double F : { 0.5, 0.8, 1.25, 1.5 })
	{
		holo::wave::Field2D Rec;
		ReconstructFresnelAt(R.Hologram, F * Z, holo::wave::EPropagationMethod::AngularSpectrum, 1, Rec);
		const double C = MetricOf(EvaluateReconstruction(T.Intensity, Rec.Intensity(), {}), "pearson_correlation");
		HOLO_CHECK_MSG(C < CorrAt - 0.4, "z = %.2f z0: correlation %.4f not clearly below %.4f", F, C, CorrAt);
		Worst = std::max(Worst, C);
		HOLO_NOTE("reconstruction at %.2f z0: correlation %.4f", F, C);
	}
	HOLO_NOTE("at z0: correlation %.4f, efficiency %.4f; best off-focus correlation %.4f", CorrAt, MetricOf(R.Metrics, "diffraction_efficiency"), Worst);
}

HOLO_TEST(Cgh, ResolutionAndQuantisationDependence)
{
	using namespace holo::cgh_test;
	// The same physical target (a 1.66 mm square, off-axis) at two hologram sizes. The Fourier target pitch
	// lambda f / (N dx) halves when N doubles, so the square covers 8 or 16 target pixels.
	double Corr[2] = { 0.0, 0.0 };
	for (int Pass = 0; Pass < 2; ++Pass)
	{
		const int N = Pass == 0 ? 64 : 128;
		const CghSettings S = FourierSettings(N, 20);
		const double Pitch = TargetPlaneGrid(S).DxM;
		HOLO_CHECK_NEAR(Pitch, 532e-9 * 0.2 / (N * 8e-6), 1e-18);
		CghTarget T;
		T.Intensity.assign(static_cast<size_t>(N * N), 0.0);
		const int Side = static_cast<int>(std::lround(1.6625e-3 / Pitch));
		AddRect(T.Intensity, N, N / 2 + N / 8, N / 2 - Side / 2, N / 2 + N / 8 + Side, N / 2 + Side / 2);
		HOLO_CHECK(Side == (Pass == 0 ? 8 : 16));
		const CghResult R = ComputeHologram(S, T);
		Corr[Pass] = MetricOf(R.Metrics, "pearson_correlation");
		HOLO_CHECK_MSG(Corr[Pass] > 0.95, "N = %d correlation %.4f", N, Corr[Pass]); // measured 0.985 / 0.984
	}
	HOLO_NOTE("same physical square: correlation N=64 %.4f, N=128 %.4f", Corr[0], Corr[1]);
	// Coarser phase quantisation degrades the reconstruction (binary phase also creates a twin image).
	const CghTarget T = LetterH(64);
	double Prev = 1e9;
	for (int L : { 2, 4, 16, 0 })
	{
		CghSettings S = FourierSettings(64, 20);
		S.QuantisationLevels = L;
		const double Nmse = MetricOf(ComputeHologram(S, T).Metrics, "nmse_optimal_scale");
		HOLO_NOTE("levels %d: NMSE %.4f", L, Nmse);
		// Allow 0.02 of non-monotonicity between neighbouring fine levels (16 vs continuous) for speckle noise.
		HOLO_CHECK_MSG(Nmse < Prev + (L == 0 ? 0.02 : 0.0), "levels %d: NMSE %.4f not below %.4f", L, Nmse, Prev);
		Prev = Nmse;
	}
}

HOLO_TEST(Cgh, AmplitudeEncodingTwinImage)
{
	using namespace holo::cgh_test;
	// Off-axis square in the upper-right quadrant, direct amplitude hologram: the reconstruction shows the target, its
	// point-symmetric twin with equal intensity (conjugate term of a real hologram) and a zero-order peak at the centre.
	const int N = 64;
	CghTarget T;
	T.Intensity.assign(N * N, 0.0);
	AddRect(T.Intensity, N, 40, 40, 48, 48);
	CghSettings S = FourierSettings(N, 0);
	S.Encoding = ECghEncoding::AmplitudeOnly;
	S.QuantisationLevels = 256;
	const CghResult R = ComputeHologram(S, T);
	HOLO_CHECK(R.Status == holo::ESolverStatus::Completed && R.Diagnostics.HasCode("cgh.encoding.amplitude_twin_image"));
	bool bRange = true;
	for (double A : R.AmplitudeMap) { bRange = bRange && A >= 0.0 && A <= 1.0; }
	HOLO_CHECK(bRange);
	double Target = 0.0, Twin = 0.0;
	for (int J = 40; J < 48; ++J)
	{
		for (int I = 40; I < 48; ++I)
		{
			Target += std::norm(R.Reconstruction.At(I, J));
			Twin += std::norm(R.Reconstruction.At(N - I, N - J)); // point reflection about the centre (N/2, N/2)
		}
	}
	HOLO_CHECK_MSG(std::fabs(Twin / Target - 1.0) < 1e-6, "twin/target power ratio %.6f", Twin / Target);
	const double Dc = std::norm(R.Reconstruction.At(N / 2, N / 2));
	HOLO_CHECK(Dc > R.Reconstruction.PeakIntensity() * 0.99);
	HOLO_NOTE("target window power %.4g, twin %.4g, zero order %.4g", Target, Twin, Dc);
}

HOLO_TEST(Cgh, InvalidInputsAndEdgeCases)
{
	using namespace holo::cgh_test;
	const CghTarget T = LetterH(32);
	auto ExpectError = [&](const CghSettings& S, const CghTarget& Tg, const char* Code) {
		const CghResult R = ComputeHologram(S, Tg);
		HOLO_CHECK_MSG(R.Status == holo::ESolverStatus::Failed && R.Diagnostics.HasCode(Code) && R.PhaseMapRad.empty(),
			"expected %s:\n%s", Code, R.Diagnostics.ToText().c_str());
	};
	CghSettings S = FourierSettings(32, 5);
	S.Iterations = -1;
	ExpectError(S, T, "cgh.settings.invalid_iterations");
	S = FourierSettings(32, 5);
	S.WavelengthM = std::nan("");
	ExpectError(S, T, "cgh.settings.invalid_wavelength");
	S = FourierSettings(32, 5);
	S.PixelPitchXM = 0.0;
	ExpectError(S, T, "cgh.settings.invalid_pitch");
	S = FourierSettings(32, 5);
	S.FocalLengthM = -0.1;
	ExpectError(S, T, "cgh.settings.invalid_focal_length");
	S = FourierSettings(32, 5);
	S.QuantisationLevels = 1;
	ExpectError(S, T, "cgh.settings.invalid_quantisation");
	S = FourierSettings(32, 5);
	S.Encoding = ECghEncoding::AmplitudeOnly;
	ExpectError(S, T, "cgh.settings.iterations_require_phase_only");
	S = FresnelSettings(32, 5, 0.0);
	ExpectError(S, T, "cgh.settings.invalid_distance");
	S = FresnelSettings(32, 5, 0.01);
	S.ReconstructionMethod = holo::wave::EPropagationMethod::Fraunhofer;
	ExpectError(S, T, "cgh.settings.invalid_method");
	S = FourierSettings(32, 5);
	CghTarget Bad = T;
	Bad.Intensity[3] = -1.0;
	ExpectError(S, Bad, "cgh.target.invalid_value");
	Bad = T;
	Bad.Intensity[3] = std::nan("");
	ExpectError(S, Bad, "cgh.target.invalid_value");
	Bad = T;
	Bad.Intensity.pop_back();
	ExpectError(S, Bad, "cgh.target.size_mismatch");
	// All-zero target -> a defined error (no NaN anywhere).
	CghTarget Zero;
	Zero.Intensity.assign(32 * 32, 0.0);
	ExpectError(S, Zero, "cgh.target.all_zero");
	S.MaxBytes = 1000;
	ExpectError(S, T, "cgh.resource.memory_limit");

	// Zero iterations are allowed and mean the direct hologram (one curve entry, finite metrics).
	S = FourierSettings(32, 0);
	const CghResult D = ComputeHologram(S, T);
	HOLO_CHECK(D.Status == holo::ESolverStatus::Completed && D.ConvergenceAmplitudeError.size() == 1u);
	for (const holo::Metric& M : D.Metrics) { HOLO_CHECK_MSG(!M.bDefined || std::isfinite(M.Value), "%s not finite", M.Name.c_str()); }
	// Metrics of an all-zero reconstruction are defined where meaningful (NMSE = 1) and explicitly undefined elsewhere.
	const std::vector<holo::Metric> Mz = EvaluateReconstruction(T.Intensity, std::vector<double>(T.Intensity.size(), 0.0), {});
	HOLO_CHECK_NEAR(MetricOf(Mz, "nmse_optimal_scale"), 1.0, 1e-15);
	const holo::Metric* Corr = holo::wave::FindMetric(Mz, "pearson_correlation");
	const holo::Metric* Eff = holo::wave::FindMetric(Mz, "diffraction_efficiency");
	HOLO_CHECK(Corr && !Corr->bDefined && !Corr->Note.empty() && Eff && !Eff->bDefined && Eff->Value == 0.0);
	HOLO_CHECK(!holo::wave::FindMetric(EvaluateReconstruction(T.Intensity, { 1.0 }, {}), "nmse_optimal_scale")->bDefined);
	// Complex encoding ignores quantisation, with a warning (no silent change).
	S.Encoding = ECghEncoding::Complex;
	S.QuantisationLevels = 4;
	HOLO_CHECK(ComputeHologram(S, T).Diagnostics.HasCode("cgh.settings.quantisation_ignored"));
	// Cancellation.
	holo::CancellationToken Tok;
	Tok.Cancel();
	const CghResult C = ComputeHologram(FourierSettings(32, 5), T, &Tok);
	HOLO_CHECK(C.Status == holo::ESolverStatus::Cancelled && C.PhaseMapRad.empty());
	holo::CancellationToken Mid;
	const CghResult C2 = ComputeHologram(FourierSettings(32, 50), T, &Mid, [&Mid](double F, const char*) { if (F > 0.3) { Mid.Cancel(); } });
	HOLO_CHECK(C2.Status == holo::ESolverStatus::Cancelled && C2.Hologram.Data.empty());
	// Solver info declares the contract fields.
	const holo::SolverInfo I = GetCghInfo(ECghGeometry::Fresnel);
	HOLO_CHECK(I.Id == "cgh.fresnel" && I.Precision == "float64_cpu_reference" && !I.Limitations.empty());
}
