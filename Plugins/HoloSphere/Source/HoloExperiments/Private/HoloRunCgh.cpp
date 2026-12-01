// CGH runs (Milestone 07) and the light-field / multi-plane research demonstrations (Milestone 09).
#include "HoloComponentCatalog.h"
#include "HoloRunKinds.h"
#include "Science/HoloCghScenes.h"
#include "Science/HoloCgh.h"
#include "Science/HoloLightField.h"
#include "Science/HoloMultiPlaneCgh.h"

#include <cmath>
#include <vector>

namespace HoloRunCghDetail
{
	using namespace holo;

	/** 5x7 bitmap glyphs (original, public-domain-style blocks) for the built-in "HOLO" target. */
	static const char* GlyphRows(char C)
	{
		switch (C)
		{
		case 'H': return "10001" "10001" "10001" "11111" "10001" "10001" "10001";
		case 'O': return "01110" "10001" "10001" "10001" "10001" "10001" "01110";
		case 'L': return "10000" "10000" "10000" "10000" "10000" "10000" "11111";
		default: return "00000" "00000" "00000" "00000" "00000" "00000" "00000";
		}
	}

	/** Target intensity (N x N, row-major). Returns false for unknown names. */
	static bool MakeTarget(const FString& Name, int32 N, std::vector<double>& Out)
	{
		Out.assign(static_cast<size_t>(N) * N, 0.0);
		auto Set = [&](int32 X, int32 Y) { if (X >= 0 && Y >= 0 && X < N && Y < N) { Out[static_cast<size_t>(Y) * N + X] = 1.0; } };
		if (Name == TEXT("holo_letters"))
		{
			const char* Word = "HOLO";
			const int32 Cell = FMath::Max(1, N / 40);            // glyph pixel size
			const int32 GlyphW = 6 * Cell, Total = 4 * GlyphW - Cell;
			const int32 X0 = (N - Total) / 2, Y0 = (N - 7 * Cell) / 2;
			for (int32 G = 0; G < 4; ++G)
			{
				const char* Rows = GlyphRows(Word[G]);
				for (int32 R = 0; R < 7; ++R)
				{
					for (int32 Col = 0; Col < 5; ++Col)
					{
						if (Rows[R * 5 + Col] != '1') { continue; }
						// Row 0 of the glyph is the top: image rows grow with +y, so flip.
						for (int32 Dy = 0; Dy < Cell; ++Dy) { for (int32 Dx = 0; Dx < Cell; ++Dx) { Set(X0 + G * GlyphW + Col * Cell + Dx, Y0 + (6 - R) * Cell + Dy); } }
					}
				}
			}
			return true;
		}
		if (Name == TEXT("point_grid"))
		{
			const int32 Step = N / 8;
			for (int32 J = -2; J <= 2; ++J) { for (int32 I = -2; I <= 2; ++I) { for (int32 D = -1; D <= 1; ++D) { for (int32 E = -1; E <= 1; ++E) { Set(N / 2 + I * Step + D, N / 2 + J * Step + E); } } } }
			return true;
		}
		if (Name == TEXT("ring"))
		{
			const double R0 = 0.22 * N, W = FMath::Max(1.5, 0.03 * N);
			for (int32 Y = 0; Y < N; ++Y) { for (int32 X = 0; X < N; ++X) { const double R = std::hypot(X - N / 2.0, Y - N / 2.0); if (std::fabs(R - R0) <= W) { Set(X, Y); } } }
			return true;
		}
		if (holo::cgh::RenderSceneTarget(TCHAR_TO_UTF8(*Name), N, Out)) { return true; } // pictures (HoloCghScenes)
		if (Name == TEXT("checker"))
		{
			const int32 Sq = FMath::Max(2, N / 16);
			for (int32 Y = N / 4; Y < 3 * N / 4; ++Y) { for (int32 X = N / 4; X < 3 * N / 4; ++X) { if (((X / Sq) + (Y / Sq)) % 2 == 0) { Set(X, Y); } } }
			return true;
		}
		return false;
	}

	static double ProjectWavelength(const FHoloProject& P, ValidationReport& R)
	{
		const FHoloComponentCatalog& Cat = FHoloComponentCatalog::Get();
		for (const FHoloComponent& C : P.Components)
		{
			const FHoloComponentType* T = Cat.Find(C.TypeId);
			if (C.bEnabled && T && T->IsSource()) { return C.GetNumber(TEXT("wavelength_m"), 532e-9); }
		}
		R.Info("cgh.default_wavelength", "No source in the project: 532 nm is used.");
		return 532e-9;
	}

	static bool BuildSettings(const FHoloProject& P, const FHoloRunRequest& Req, cgh::CghSettings& S, cgh::CghTarget& T, ValidationReport& R)
	{
		S.WavelengthM = ProjectWavelength(P, R);
		const FHoloComponent* Slm = P.Components.FindByPredicate([](const FHoloComponent& C) { return C.bEnabled && C.TypeId == TEXT("modulator.phase"); });
		if (Slm)
		{
			S.Nx = static_cast<int>(Slm->GetInteger(TEXT("pixels_x"), 256));
			S.Ny = static_cast<int>(Slm->GetInteger(TEXT("pixels_y"), 256));
			S.PixelPitchXM = S.PixelPitchYM = Slm->GetNumber(TEXT("pixel_pitch_m"), 8e-6);
			S.QuantisationLevels = static_cast<int>(Slm->GetInteger(TEXT("phase_levels"), 256));
			R.Info("cgh.slm", holo::Format("Hologram size, pitch and phase levels are taken from '%s'.", TCHAR_TO_UTF8(*Slm->Label)));
		}
		else
		{
			S.Nx = S.Ny = FMath::Min(Req.GridN, 1024);
			S.PixelPitchXM = S.PixelPitchYM = Req.PitchM;
			S.QuantisationLevels = Req.CghPhaseLevels;
		}
		if (S.Nx != S.Ny)
		{
			R.Error("cgh.square", "The built-in targets need a square hologram (pixels_x = pixels_y).");
			return false;
		}
		S.Geometry = Req.CghGeometry == TEXT("fresnel") ? cgh::ECghGeometry::Fresnel : cgh::ECghGeometry::Fourier;
		S.FocalLengthM = Req.CghFocalLengthM;
		const FHoloComponent* Lens = P.Components.FindByPredicate([](const FHoloComponent& C) { return C.bEnabled && C.TypeId == TEXT("lens.thin"); });
		if (Lens && S.Geometry == cgh::ECghGeometry::Fourier && Lens->GetNumber(TEXT("focal_length_m"), 0.0) > 0.0)
		{
			S.FocalLengthM = Lens->GetNumber(TEXT("focal_length_m"), 0.2);
			R.Info("cgh.lens", holo::Format("Fourier focal length %.4g m taken from '%s'.", S.FocalLengthM, TCHAR_TO_UTF8(*Lens->Label)));
		}
		S.DistanceM = Req.CghDistanceM;
		S.Iterations = Req.CghAlgorithm == TEXT("direct") ? 0 : Req.CghIterations;
		S.Seed = static_cast<uint64_t>(Req.Seed);
		S.Encoding = cgh::ECghEncoding::PhaseOnly;
		S.PaddingFactor = Req.PaddingFactor;
		S.ReconstructionMethod = wave::EPropagationMethod::BandLimitedAngularSpectrum;
		if (!MakeTarget(Req.CghTarget, S.Nx, T.Intensity))
		{
			R.Error("cgh.target", holo::Format("Unknown target '%s' (wild_world, t_rex, savanna, holo_letters, point_grid, ring, checker).", TCHAR_TO_UTF8(*Req.CghTarget)));
			return false;
		}
		return true;
	}

	static void AddImage(HoloRun::FContext& C, const FString& Title, const TCHAR* Quantity, const TCHAR* Unit, const std::vector<double>& V, int32 W, int32 H, double Px, double Py, bool bPhase)
	{
		FHoloImageProduct P;
		P.Title = Title;
		P.Quantity = Quantity;
		P.ValueUnit = Unit;
		P.Width = W;
		P.Height = H;
		P.PitchXM = Px;
		P.PitchYM = Py;
		P.Values.Append(V.data(), static_cast<int32>(V.size()));
		P.bIsPhase = bPhase;
		C.Result.Images.Add(MoveTemp(P));
	}

	static void AddInfo(HoloRun::FContext& C, const SolverInfo& Info)
	{
		for (const std::string& A : Info.Assumptions) { C.Result.Assumptions.AddUnique(HoloToFString(A)); }
		for (const std::string& L : Info.Limitations) { C.Result.Limitations.AddUnique(HoloToFString(L)); }
	}
}

void HoloRun::PreflightCgh(const FHoloProject& P, const FHoloRunRequest& R, holo::ValidationReport& Out)
{
	using namespace HoloRunCghDetail;
	cgh::CghSettings S;
	cgh::CghTarget T;
	if (!BuildSettings(P, R, S, T, Out)) { return; }
	Out.Append(cgh::ValidateCgh(S, T));
	const holo::ResourceEstimate E = cgh::EstimateCgh(S);
	if (!E.bWithinLimits) { Out.Error("cgh.resources", holo::Format("Estimated memory %.0f MB exceeds the limit. %s", E.PeakBytes / 1048576.0, E.Note.c_str())); }
}

void HoloRun::ExecuteCgh(FContext& C)
{
	using namespace HoloRunCghDetail;
	cgh::CghSettings S;
	cgh::CghTarget T;
	if (!BuildSettings(C.Snapshot, C.Request, S, T, C.Report)) { return; }
	const ProgressFn P = [&C](double F, const char* Stage) { C.SetProgress(0.05 + 0.9 * F, *HoloToFString(Stage)); };
	const cgh::CghResult R = cgh::ComputeHologram(S, T, C.Cancel, P);
	C.Report.Append(R.Diagnostics);
	C.Result.Record.SolverId = HoloToFString(R.Info.Id);
	C.Result.Record.SolverVersion = HoloToFString(R.Info.Version);
	C.Result.Disclaimer = HoloToFString(R.Disclaimer);
	AddInfo(C, R.Info);
	if (R.Status != ESolverStatus::Completed) { return; }
	// Display phase in (-pi, pi] for the cyclic map; the [0, 2 pi) map is what the SLM shows.
	std::vector<double> Wrapped(R.PhaseMapRad.size());
	for (size_t I = 0; I < Wrapped.size(); ++I) { Wrapped[I] = holo::WrapPhase(R.PhaseMapRad[I]); }
	AddImage(C, TEXT("Hologram phase map (SLM)"), TEXT("phase_map"), TEXT("rad"), Wrapped, R.HologramGrid.Nx, R.HologramGrid.Ny, R.HologramGrid.DxM, R.HologramGrid.DyM, true);
	AddImage(C, TEXT("Numerical reconstruction (normalised intensity)"), TEXT("reconstruction"), TEXT("a.u."), R.NormalisedIntensity, R.TargetGrid.Nx, R.TargetGrid.Ny, R.TargetGrid.DxM, R.TargetGrid.DyM, false);
	AddImage(C, TEXT("Target intensity"), TEXT("target"), TEXT("a.u."), T.Intensity, R.TargetGrid.Nx, R.TargetGrid.Ny, R.TargetGrid.DxM, R.TargetGrid.DyM, false);
	for (const holo::Metric& M : R.Metrics) { C.AddMetric(M); }
	if (R.ConvergenceNmse.size() > 1)
	{
		FHoloPlotSeries N, A;
		N.Name = TEXT("convergence: intensity NMSE"); N.XLabel = TEXT("iteration"); N.YLabel = TEXT("error"); N.bLogY = true;
		A.Name = TEXT("convergence: amplitude error (Fienup)"); A.XLabel = TEXT("iteration"); A.YLabel = TEXT("error"); A.bLogY = true;
		for (size_t K = 0; K < R.ConvergenceNmse.size(); ++K) { N.X.Add(static_cast<double>(K)); N.Y.Add(R.ConvergenceNmse[K]); }
		for (size_t K = 0; K < R.ConvergenceAmplitudeError.size(); ++K) { A.X.Add(static_cast<double>(K)); A.Y.Add(R.ConvergenceAmplitudeError[K]); }
		C.Result.Plots.Add(N);
		C.Result.Plots.Add(A);
	}
	// Validation by invariant: the Gerchberg-Saxton amplitude error must not increase (allowing round-off).
	bool bMonotone = true;
	for (size_t K = 1; K < R.ConvergenceAmplitudeError.size(); ++K) { bMonotone = bMonotone && R.ConvergenceAmplitudeError[K] <= R.ConvergenceAmplitudeError[K - 1] * (1.0 + 1e-9) + 1e-15; }
	C.AddMetric(TEXT("validation.gs_error_non_increasing"), bMonotone ? 1.0 : 0.0, TEXT(""), TEXT("invariant of error-reduction iterations"));
	C.Result.Record.ValidationState = S.Iterations == 0 ? TEXT("unvalidated") : (bMonotone ? TEXT("within_tolerance") : TEXT("outside_tolerance"));
	C.Result.Record.Notes = TEXT("Target hash ") + HoloToFString(R.TargetSha256).Left(16) + TEXT("..., hologram hash ") + HoloToFString(R.HologramSha256).Left(16) + TEXT("...");
}

void HoloRun::PreflightResearch(const FHoloProject& P, const FHoloRunRequest& R, holo::ValidationReport& Out)
{
	if (R.Kind == EHoloRunKind::FocalStack)
	{
		PreflightWave(P, R, Out);
		if (!(R.StackEndM > R.StackStartM) || R.StackStartM < 0.0) { Out.Error("stack.range", "The focal-stack range must satisfy 0 <= start < end."); }
		if (R.StackPlanes < 2 || R.StackPlanes > 101) { Out.Error("stack.planes", "Use between 2 and 101 planes."); }
	}
	// Light-field and multi-plane demonstrations use built-in synthetic scenes; they only need a valid wavelength.
}

void HoloRun::ExecuteLightField(FContext& C)
{
	using namespace HoloRunCghDetail;
	display::LightFieldSettings S; // documented defaults: 9x9 views, 64x64 samples, D = 0.1 m
	const std::vector<display::LightFieldPoint> Points = { { -1.0e-3, 0.5e-3, 0.12, 1.0, 0.2e-3 }, { 1.2e-3, -0.8e-3, 0.17, 0.8, 0.2e-3 } };
	C.Report.Append(display::ValidateLightField(S, Points));
	if (C.Report.HasErrors()) { return; }
	C.SetProgress(0.1, TEXT("rendering light field"));
	const display::LightFieldResult LF = display::RenderPointLightField(S, Points, C.Cancel);
	C.Report.Append(LF.Diagnostics);
	C.Result.ScopeLabel = HoloToFString(LF.ScopeLabel);
	C.Result.Record.SolverId = TEXT("display.light_field");
	C.Result.Record.SolverVersion = HoloToFString(display::kDisplayResearchVersion);
	AddInfo(C, LF.Info);
	if (LF.Status != ESolverStatus::Completed) { return; }
	std::vector<double> Depths;
	for (int32 I = 0; I <= 48; ++I) { Depths.push_back(0.08 + 0.12 * I / 48.0); }
	C.SetProgress(0.5, TEXT("refocusing"));
	const display::RefocusStackResult RS = display::ComputeRefocusStack(LF.Field, Depths, 0.05, C.Cancel);
	C.Report.Append(RS.Diagnostics);
	if (RS.Status != ESolverStatus::Completed || RS.BestIndex < 0) { return; }
	AddImage(C, TEXT("Centre sub-aperture view"), TEXT("view"), TEXT("a.u."), display::SubApertureView(LF.Field, S.Nu / 2, S.Nv / 2), S.Ns, S.Nt, S.PitchSM, S.PitchTM, false);
	AddImage(C, FString::Printf(TEXT("Refocused at %.4g m (sharpest)"), RS.DepthsM[RS.BestIndex]), TEXT("refocused"), TEXT("a.u."), RS.Images[RS.BestIndex], S.Ns, S.Nt, S.PitchSM, S.PitchTM, false);
	FHoloPlotSeries Sharp;
	Sharp.Name = TEXT("Refocus sharpness vs depth"); Sharp.XLabel = TEXT("refocus depth"); Sharp.XUnit = TEXT("m"); Sharp.YLabel = TEXT("sharpness");
	for (size_t I = 0; I < RS.DepthsM.size(); ++I) { Sharp.X.Add(RS.DepthsM[I]); Sharp.Y.Add(RS.Sharpness[I]); }
	C.Result.Plots.Add(Sharp);
	const double Best = RS.DepthsM[RS.BestIndex];
	const double Step = Depths[1] - Depths[0];
	const double Nearest = std::fabs(Best - Points[0].ZM) < std::fabs(Best - Points[1].ZM) ? Points[0].ZM : Points[1].ZM;
	C.AddMetric(TEXT("light_field.sharpest_depth"), Best, TEXT("m"));
	C.AddMetric(TEXT("reference.nearest_point_depth"), Nearest, TEXT("m"), TEXT("synthetic scene points at 0.12 m and 0.17 m"));
	C.AddMetric(TEXT("light_field.depth_step"), Step, TEXT("m"));
	C.Result.Record.ValidationState = std::fabs(Best - Nearest) <= Step * 1.0001 ? TEXT("within_tolerance") : TEXT("outside_tolerance");
	C.SetProgress(1.0, TEXT("done"));
}

void HoloRun::ExecuteMultiPlaneCgh(FContext& C)
{
	using namespace HoloRunCghDetail;
	display::MultiPlaneCghSettings S;
	S.WavelengthM = ProjectWavelength(C.Snapshot, C.Report);
	S.Nx = S.Ny = 128;
	S.PixelPitchXM = S.PixelPitchYM = 8e-6;
	S.Method = wave::EPropagationMethod::BandLimitedAngularSpectrum;
	S.PaddingFactor = 2;
	S.Iterations = FMath::Clamp(C.Request.CghIterations, 0, 50);
	S.Seed = static_cast<uint64_t>(C.Request.Seed);
	std::vector<display::MultiPlaneLayer> Layers(3);
	const TCHAR* Targets[3] = { TEXT("ring"), TEXT("holo_letters"), TEXT("point_grid") };
	const double Depths[3] = { 0.010, 0.014, 0.018 };
	for (int32 I = 0; I < 3; ++I)
	{
		MakeTarget(Targets[I], S.Nx, Layers[I].TargetIntensity);
		Layers[I].DistanceM = Depths[I];
	}
	C.Report.Append(display::ValidateMultiPlaneCgh(S, Layers));
	if (C.Report.HasErrors()) { return; }
	const ProgressFn P = [&C](double F, const char*) { C.SetProgress(0.05 + 0.9 * F, TEXT("multi-plane hologram")); };
	const display::MultiPlaneCghResult R = display::ComputeMultiPlaneHologram(S, Layers, C.Cancel, P);
	C.Report.Append(R.Diagnostics);
	C.Result.ScopeLabel = HoloToFString(R.ScopeLabel);
	C.Result.Disclaimer = HoloToFString(R.Disclaimer);
	C.Result.Record.SolverId = HoloToFString(R.Info.Id);
	C.Result.Record.SolverVersion = HoloToFString(R.Info.Version);
	AddInfo(C, R.Info);
	if (R.Status != ESolverStatus::Completed) { return; }
	std::vector<double> Wrapped(R.PhaseMapRad.size());
	for (size_t I = 0; I < Wrapped.size(); ++I) { Wrapped[I] = holo::WrapPhase(R.PhaseMapRad[I]); }
	AddImage(C, TEXT("Multi-plane hologram phase map"), TEXT("phase_map"), TEXT("rad"), Wrapped, S.Nx, S.Ny, S.PixelPitchXM, S.PixelPitchYM, true);
	const int32 L = static_cast<int32>(R.DistancesM.size());
	bool bDiagonal = true;
	for (int32 J = 0; J < L; ++J)
	{
		AddImage(C, FString::Printf(TEXT("Reconstruction at %.3g mm (layer %d: %s)"), R.DistancesM[J] * 1e3, J + 1, Targets[J]), *FString::Printf(TEXT("reconstruction_%d"), J + 1), TEXT("a.u."),
			R.ReconstructedIntensity[J], S.Nx, S.Ny, S.PixelPitchXM, S.PixelPitchYM, false);
		C.AddMetric(FString::Printf(TEXT("layer%d.nmse"), J + 1), R.LayerNmse[J], TEXT(""));
		C.AddMetric(FString::Printf(TEXT("layer%d.correlation"), J + 1), R.LayerCorrelation[J], TEXT(""));
		C.AddMetric(FString::Printf(TEXT("layer%d.cross_talk"), J + 1), R.CrossTalk[J], TEXT(""), TEXT("max correlation with another layer's target"));
		for (int32 K = 0; K < L; ++K)
		{
			if (K != J) { bDiagonal = bDiagonal && R.CorrelationMatrix[J * L + J] > R.CorrelationMatrix[K * L + J]; }
		}
	}
	if (R.ConvergenceMeanNmse.size() > 1)
	{
		FHoloPlotSeries N;
		N.Name = TEXT("convergence: mean layer NMSE"); N.XLabel = TEXT("iteration"); N.YLabel = TEXT("NMSE"); N.bLogY = true;
		for (size_t K = 0; K < R.ConvergenceMeanNmse.size(); ++K) { N.X.Add(static_cast<double>(K)); N.Y.Add(R.ConvergenceMeanNmse[K]); }
		C.Result.Plots.Add(N);
	}
	C.AddMetric(TEXT("validation.each_layer_best_at_own_depth"), bDiagonal ? 1.0 : 0.0, TEXT(""), TEXT("correlation matrix diagonal dominance"));
	C.Result.Record.ValidationState = bDiagonal ? TEXT("within_tolerance") : TEXT("outside_tolerance");
}
