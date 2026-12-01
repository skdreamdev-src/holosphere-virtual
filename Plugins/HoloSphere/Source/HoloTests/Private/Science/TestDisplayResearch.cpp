// Display-research demonstrations: light-field refocusing and depth estimation, wave-optics focal stacks (thin-lens
// focus and imaging), multi-plane CGH depth selectivity, scope labels and invalid input.
#include "Science/HoloTest.h"

#include "Science/HoloFocalStack.h"
#include "Science/HoloLightField.h"
#include "Science/HoloMultiPlaneCgh.h"
#include "Science/HoloWaveSources.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace holo::display_test
{
	using namespace holo::display;

	LightFieldSettings DefaultLightField()
	{
		LightFieldSettings S;
		S.Nu = S.Nv = 9;
		S.PitchUM = S.PitchVM = 1e-3;   // aperture +-4 mm
		S.Ns = S.Nt = 64;
		S.PitchSM = S.PitchTM = 0.1e-3; // reference plane +-3.2 mm
		S.PlaneSeparationM = 0.1;
		return S;
	}

	std::vector<double> Depths(double Z0, double Z1, double Step)
	{
		std::vector<double> D;
		for (double Z = Z0; Z <= Z1 + 0.5 * Step; Z += Step) { D.push_back(Z); }
		return D;
	}

	/** Intensity-weighted x centroid of an Ns x Nt image (metres, reference-plane coordinates). */
	double CentroidS(const LightField& F, const std::vector<double>& Img)
	{
		double W = 0.0, Wx = 0.0;
		for (int It = 0; It < F.Settings.Nt; ++It)
		{
			for (int Is = 0; Is < F.Settings.Ns; ++Is)
			{
				const double V = Img[static_cast<size_t>(It * F.Settings.Ns + Is)];
				W += V;
				Wx += V * F.S(Is);
			}
		}
		return Wx / W;
	}

	bool IsScopeLabelled(const std::string& Label)
	{
		return Label.find("Research demonstration") == 0 && Label.find("not a model of any physical display device") != std::string::npos;
	}
}

HOLO_TEST(Display, LightFieldRefocusAndDepth)
{
	using namespace holo::display_test;
	const LightFieldSettings S = DefaultLightField();
	// Single point at z_p = 0.15 m: in focus at alpha = z_p / D = 1.5, imaged at s = x_p D / z_p.
	LightFieldPoint P;
	P.XM = 0.5e-3; P.YM = -0.3e-3; P.ZM = 0.15; P.SigmaM = 0.3e-3;
	const LightFieldResult Lf = RenderPointLightField(S, { P });
	HOLO_CHECK(Lf.Status == holo::ESolverStatus::Completed && IsScopeLabelled(Lf.ScopeLabel) && Lf.Diagnostics.Items.empty());
	// Parallax between sub-aperture views: s_hit(u) - s_hit(0) = u (1 - D / z_p) = 4 mm * (1/3) for the outermost view.
	const std::vector<double> Centre = SubApertureView(Lf.Field, 4, 4), Edge = SubApertureView(Lf.Field, 8, 4);
	HOLO_CHECK_NEAR(CentroidS(Lf.Field, Centre), P.XM * S.PlaneSeparationM / P.ZM, 5e-6);
	HOLO_CHECK_NEAR(CentroidS(Lf.Field, Edge) - CentroidS(Lf.Field, Centre), 4e-3 * (1.0 - S.PlaneSeparationM / P.ZM), 5e-6);

	const std::vector<double> Zs = Depths(0.06, 0.20, 0.01);
	const RefocusStackResult St = ComputeRefocusStack(Lf.Field, Zs);
	HOLO_CHECK(St.Status == holo::ESolverStatus::Completed && St.BestIndex >= 0);
	HOLO_CHECK_MSG(std::fabs(St.DepthsM[static_cast<size_t>(St.BestIndex)] - P.ZM) < 0.5 * 0.01, "sharpest refocus at %.3f m, expected %.3f m",
		St.DepthsM[static_cast<size_t>(St.BestIndex)], P.ZM);
	HOLO_CHECK_NEAR(St.Alphas[static_cast<size_t>(St.BestIndex)], 1.5, 1e-12);
	// The in-focus image peaks at the predicted pixel (s, t) = (x_p, y_p) D / z_p, within one sample.
	const std::vector<double>& Img = St.Images[static_cast<size_t>(St.BestIndex)];
	const size_t Arg = static_cast<size_t>(std::max_element(Img.begin(), Img.end()) - Img.begin());
	const int Is = static_cast<int>(Arg % 64), It = static_cast<int>(Arg / 64);
	HOLO_CHECK_MSG(std::fabs(Lf.Field.S(Is) - P.XM / 1.5) <= 0.1e-3 && std::fabs(Lf.Field.T(It) - P.YM / 1.5) <= 0.1e-3,
		"peak at (%.3g, %.3g) mm", Lf.Field.S(Is) * 1e3, Lf.Field.T(It) * 1e3);
	// Refocusing equals the stack image at the same alpha (different summation order: round-off tolerance).
	std::vector<double> Direct;
	HOLO_CHECK(RefocusShiftAndAdd(Lf.Field, St.Alphas[static_cast<size_t>(St.BestIndex)], Direct).Ok() && Direct.size() == Img.size());
	double MaxDiff = 0.0;
	for (size_t K = 0; K < Img.size() && K < Direct.size(); ++K) { MaxDiff = std::max(MaxDiff, std::fabs(Direct[K] - Img[K])); }
	HOLO_CHECK(MaxDiff <= 1e-12 * Img[Arg]);

	// Two points at different depths: the depth map recovers each depth at its in-focus image pixel (one-step tolerance).
	LightFieldPoint Q;
	Q.XM = -1.5e-3; Q.YM = 1.0e-3; Q.ZM = 0.08; Q.SigmaM = 0.3e-3;
	const LightFieldResult Lf2 = RenderPointLightField(S, { P, Q });
	const RefocusStackResult St2 = ComputeRefocusStack(Lf2.Field, Zs, 0.05);
	for (const LightFieldPoint* Pt : { &P, &Q })
	{
		const double Sx = Pt->XM * S.PlaneSeparationM / Pt->ZM, Ty = Pt->YM * S.PlaneSeparationM / Pt->ZM;
		const int Ix = static_cast<int>(std::lround(Sx / S.PitchSM)) + 32, Iy = static_cast<int>(std::lround(Ty / S.PitchTM)) + 32;
		const size_t Pix = static_cast<size_t>(Iy * 64 + Ix);
		HOLO_CHECK_MSG(St2.DepthValid[Pix] == 1 && std::fabs(St2.DepthMapM[Pix] - Pt->ZM) <= 0.01 + 1e-12,
			"depth at point image (%d, %d): %.3f m (valid %d), expected %.3f m", Ix, Iy, St2.DepthMapM[Pix], St2.DepthValid[Pix], Pt->ZM);
	}
	HOLO_NOTE("refocus sharpness peak at z = %.3f m (alpha %.3f); light field %d x %d x %d x %d rendered in %.1f ms",
		St.DepthsM[static_cast<size_t>(St.BestIndex)], St.Alphas[static_cast<size_t>(St.BestIndex)], S.Nu, S.Nv, S.Ns, S.Nt, Lf.ElapsedMs);
}

HOLO_TEST(Display, FocalStackThinLensFocus)
{
	using namespace holo::display_test;
	using namespace holo::wave;
	// Plane wave through a thin lens f = 30 mm with a 0.8 mm pupil (Fresnel number a^2 / (lambda f) = 10.7, so the
	// Li-Wolf focal shift is ~1 % of f = 0.3 mm, below the 1 mm step). Band-limited ASM with 2x padding.
	GridSpec G;
	G.Nx = G.Ny = 128; G.DxM = G.DyM = 8e-6;
	const double Lambda = 0.5e-6, F = 0.03;
	Field2D In;
	MakePlaneWave(G, Lambda, 1.0, 0.0, 0.0, In);
	HOLO_CHECK(ApplyThinLens(In, F, 0.8e-3).Ok());
	FocalStackSettings S;
	S.Propagation.Method = EPropagationMethod::BandLimitedAngularSpectrum;
	S.Propagation.PaddingFactor = 2;
	S.DistancesM = Depths(0.025, 0.035, 0.001);
	const FocalStackResult R = ComputeFocalStack(In, S);
	HOLO_CHECK_MSG(R.Status == holo::ESolverStatus::Completed, "%s", R.Diagnostics.ToText().c_str());
	HOLO_CHECK(IsScopeLabelled(R.ScopeLabel) && R.Intensity.size() == S.DistancesM.size());
	const double Zpk = R.DistancesM[static_cast<size_t>(R.BestPeakIndex)];
	const double Zsh = R.DistancesM[static_cast<size_t>(R.BestSharpnessIndex)];
	HOLO_CHECK_MSG(std::fabs(Zpk - F) <= 0.001 + 1e-12, "peak-intensity plane %.4f m, expected %.4f m", Zpk, F);
	HOLO_CHECK_MSG(std::fabs(Zsh - F) <= 0.001 + 1e-12, "sharpest plane %.4f m, expected %.4f m", Zsh, F);
	// Focal-plane peak ~ (pupil area / (lambda f))^2 |A|^2 (Airy peak); check the order of magnitude (within 30 %,
	// sampled pupil area and discrete focal sampling).
	const double Area = holo::kPi * 0.4e-3 * 0.4e-3;
	const double AiryPeak = std::pow(Area / (Lambda * F), 2.0);
	HOLO_CHECK_MSG(std::fabs(R.PeakIntensity[static_cast<size_t>(R.BestPeakIndex)] / AiryPeak - 1.0) < 0.3, "peak %.4g vs Airy %.4g",
		R.PeakIntensity[static_cast<size_t>(R.BestPeakIndex)], AiryPeak);

	// Point source at s_o = 60 mm imaged by f = 30 mm: thin-lens image distance s_i = 60 mm (1.6 mm pupil, N_F = 21).
	GridSpec G2;
	G2.Nx = G2.Ny = 256; G2.DxM = G2.DyM = 8e-6;
	const double So = 0.06, Si = ThinLensImageDistance(F, So);
	HOLO_CHECK_NEAR(Si, 0.06, 1e-15);
	Field2D Pt;
	HOLO_CHECK(MakePointSource(G2, Lambda, 0.0, 0.0, So, 1.0, ESphericalWaveModel::Paraxial, Pt).Ok());
	HOLO_CHECK(ApplyThinLens(Pt, F, 1.6e-3).Ok());
	S.DistancesM = Depths(0.054, 0.066, 0.002);
	const FocalStackResult R2 = ComputeFocalStack(Pt, S);
	HOLO_CHECK(R2.Status == holo::ESolverStatus::Completed);
	const double Zi = R2.DistancesM[static_cast<size_t>(R2.BestPeakIndex)];
	HOLO_CHECK_MSG(std::fabs(Zi - Si) <= 0.002 + 1e-12, "image plane at %.4f m, thin-lens prediction %.4f m", Zi, Si);
	std::string Peaks;
	for (size_t K = 0; K < R2.PeakIntensity.size(); ++K) { Peaks += holo::Format(" %.3f:%.4g", R2.DistancesM[K], R2.PeakIntensity[K]); }
	HOLO_NOTE("lens focus: peak at %.4f m, sharpest at %.4f m (f = %.4f m), %.1f ms; imaging: peak at %.4f m (s_i = %.4f m), peaks:%s",
		Zpk, Zsh, F, R.ElapsedMs, Zi, Si, Peaks.c_str());
}

HOLO_TEST(Display, MultiPlaneLayersReconstructAtOwnDepth)
{
	using namespace holo::display_test;
	const int N = 128;
	auto Rect = [N](int I0, int J0, int I1, int J1) {
		std::vector<double> T(static_cast<size_t>(N * N), 0.0);
		for (int J = J0; J < J1; ++J) { for (int I = I0; I < I1; ++I) { T[static_cast<size_t>(J * N + I)] = 1.0; } }
		return T;
	};
	std::vector<MultiPlaneLayer> Layers(3);
	Layers[0].TargetIntensity = Rect(24, 40, 48, 88);   // left bar, 6 mm
	Layers[0].DistanceM = 0.006;
	Layers[1].TargetIntensity = Rect(52, 52, 76, 76);   // centre square, 10 mm
	Layers[1].DistanceM = 0.010;
	Layers[2].TargetIntensity = Rect(84, 30, 100, 98);  // right bar, 14 mm (all <= z_c = 15.4 mm)
	Layers[2].DistanceM = 0.014;
	for (int Iterations : { 0, 10 })
	{
		MultiPlaneCghSettings S;
		S.Nx = S.Ny = N;
		S.Iterations = Iterations;
		const MultiPlaneCghResult R = ComputeMultiPlaneHologram(S, Layers);
		HOLO_CHECK_MSG(R.Status == holo::ESolverStatus::Completed, "%s", R.Diagnostics.ToText().c_str());
		HOLO_CHECK(IsScopeLabelled(R.ScopeLabel) && R.Disclaimer.find("does not prove physical correctness") != std::string::npos);
		HOLO_CHECK(!R.Diagnostics.HasCode("wave.sampling.aliasing"));
		const size_t L = Layers.size();
		for (size_t K = 0; K < L; ++K)
		{
			for (size_t J = 0; J < L; ++J)
			{
				if (J == K) { continue; }
				// Each target is best reproduced at its own depth: highest correlation and lowest NMSE on the diagonal.
				HOLO_CHECK_MSG(R.CorrelationMatrix[K * L + K] > R.CorrelationMatrix[J * L + K],
					"iterations %d: target %llu correlates better at depth %llu", Iterations, static_cast<unsigned long long>(K), static_cast<unsigned long long>(J));
				HOLO_CHECK_MSG(R.NmseMatrix[K * L + K] < R.NmseMatrix[J * L + K],
					"iterations %d: target %llu has lower NMSE at depth %llu", Iterations, static_cast<unsigned long long>(K), static_cast<unsigned long long>(J));
			}
		}
		HOLO_CHECK(R.ConvergenceMeanNmse.size() == static_cast<size_t>(Iterations + 1));
		bool bPhase = true;
		for (double P : R.PhaseMapRad) { bPhase = bPhase && P >= 0.0 && P < holo::kTwoPi; }
		HOLO_CHECK(bPhase);
		HOLO_NOTE("iterations %d: layer correlation %.3f %.3f %.3f, NMSE %.3f %.3f %.3f, cross-talk %.3f %.3f %.3f, mean NMSE %.3f -> %.3f",
			Iterations, R.LayerCorrelation[0], R.LayerCorrelation[1], R.LayerCorrelation[2], R.LayerNmse[0], R.LayerNmse[1], R.LayerNmse[2],
			R.CrossTalk[0], R.CrossTalk[1], R.CrossTalk[2], R.ConvergenceMeanNmse.front(), R.ConvergenceMeanNmse.back());
		if (Iterations > 0)
		{
			// Iterating improves the mean layer fidelity of the phase-only hologram.
			HOLO_CHECK(R.ConvergenceMeanNmse.back() < R.ConvergenceMeanNmse.front());
		}
	}
}

HOLO_TEST(Display, InvalidInputsRejected)
{
	using namespace holo::display_test;
	LightFieldSettings S = DefaultLightField();
	S.PlaneSeparationM = 0.0;
	HOLO_CHECK(RenderPointLightField(S, { LightFieldPoint() }).Diagnostics.HasCode("display.lightfield.invalid_settings"));
	LightFieldPoint Behind;
	Behind.ZM = -0.1;
	const LightFieldResult Bad = RenderPointLightField(DefaultLightField(), { Behind });
	HOLO_CHECK(Bad.Status == holo::ESolverStatus::Failed && Bad.Diagnostics.HasCode("display.lightfield.invalid_point") && Bad.Field.Radiance.empty());
	S = DefaultLightField();
	S.MaxBytes = 100;
	HOLO_CHECK(RenderPointLightField(S, { LightFieldPoint() }).Diagnostics.HasCode("display.resource.memory_limit"));
	const LightFieldResult Ok = RenderPointLightField(DefaultLightField(), { LightFieldPoint() });
	std::vector<double> Img;
	HOLO_CHECK(RefocusShiftAndAdd(Ok.Field, 0.0, Img).HasCode("display.lightfield.invalid_alpha"));
	HOLO_CHECK(ComputeRefocusStack(Ok.Field, {}).Diagnostics.HasCode("display.lightfield.no_depths"));
	HOLO_CHECK(ComputeRefocusStack(Ok.Field, { -1.0 }).Status == holo::ESolverStatus::Failed);
	HOLO_CHECK(SubApertureView(Ok.Field, 99, 0).empty());

	holo::wave::GridSpec G;
	G.Nx = G.Ny = 32; G.DxM = G.DyM = 8e-6;
	holo::wave::Field2D In;
	holo::wave::MakePlaneWave(G, 532e-9, 1.0, 0.0, 0.0, In);
	FocalStackSettings Fs;
	HOLO_CHECK(ComputeFocalStack(In, Fs).Diagnostics.HasCode("display.focalstack.no_planes"));
	Fs.DistancesM = { 0.01, std::nan("") };
	HOLO_CHECK(ComputeFocalStack(In, Fs).Status == holo::ESolverStatus::Failed);
	Fs.DistancesM = { 0.0 };
	Fs.Propagation.Method = holo::wave::EPropagationMethod::Fraunhofer;
	const FocalStackResult Fz = ComputeFocalStack(In, Fs);
	HOLO_CHECK(Fz.Status == holo::ESolverStatus::Failed && Fz.Diagnostics.HasCode("wave.settings.zero_distance"));

	MultiPlaneCghSettings Ms;
	Ms.Nx = Ms.Ny = 32;
	std::vector<MultiPlaneLayer> Layers(2);
	for (MultiPlaneLayer& L : Layers) { L.TargetIntensity.assign(32 * 32, 0.0); L.TargetIntensity[100] = 1.0; L.DistanceM = 0.005; }
	HOLO_CHECK(ComputeMultiPlaneHologram(Ms, Layers).Diagnostics.HasCode("display.multiplane.duplicate_distance"));
	Layers[1].DistanceM = 0.007;
	Ms.Encoding = holo::cgh::ECghEncoding::AmplitudeOnly;
	HOLO_CHECK(ComputeMultiPlaneHologram(Ms, Layers).Diagnostics.HasCode("display.multiplane.invalid_encoding"));
	Ms.Encoding = holo::cgh::ECghEncoding::PhaseOnly;
	Ms.Method = holo::wave::EPropagationMethod::FresnelSingleFft;
	HOLO_CHECK(ComputeMultiPlaneHologram(Ms, Layers).Diagnostics.HasCode("display.multiplane.invalid_method"));
	Ms.Method = holo::wave::EPropagationMethod::AngularSpectrum;
	Layers[0].TargetIntensity.assign(32 * 32, 0.0);
	const MultiPlaneCghResult Mz = ComputeMultiPlaneHologram(Ms, Layers);
	HOLO_CHECK(Mz.Status == holo::ESolverStatus::Failed && Mz.Diagnostics.HasCode("display.multiplane.all_zero") && Mz.Hologram.Data.empty());
	HOLO_CHECK(ComputeMultiPlaneHologram(Ms, {}).Diagnostics.HasCode("display.multiplane.invalid_layers"));
	// Cancellation.
	Layers[0].TargetIntensity[200] = 1.0;
	holo::CancellationToken Tok;
	Tok.Cancel();
	HOLO_CHECK(ComputeMultiPlaneHologram(Ms, Layers, &Tok).Status == holo::ESolverStatus::Cancelled);
	Fs.Propagation.Method = holo::wave::EPropagationMethod::AngularSpectrum;
	Fs.DistancesM = { 0.001 };
	HOLO_CHECK(ComputeFocalStack(In, Fs, &Tok).Status == holo::ESolverStatus::Cancelled);
	// Every demo declares its scope.
	HOLO_CHECK(IsScopeLabelled(kLightFieldScopeLabel) && IsScopeLabelled(kFocalStackScopeLabel) && IsScopeLabelled(kMultiPlaneScopeLabel));
	HOLO_CHECK(GetLightFieldInfo().Id == "display.light_field" && GetMultiPlaneCghInfo().Id == "display.multiplane_cgh");
}
