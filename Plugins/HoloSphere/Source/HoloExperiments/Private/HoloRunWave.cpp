// Wave-optics runs (Milestone 04/05 integration) and the focal-stack research demonstration (Milestone 09).
#include "HoloComponentCatalog.h"
#include "HoloLayout.h"
#include "HoloRunKinds.h"
#include "Science/HoloFocalStack.h"
#include "Science/HoloGpuBackend.h"
#include "Science/HoloLightField.h"
#include "Science/HoloPropagation.h"
#include "Science/HoloWaveReference.h"
#include "Science/HoloWaveSources.h"

#include <algorithm>
#include <cmath>

namespace HoloRunWaveDetail
{
	using namespace holo;
	using wave::EPropagationMethod;

	struct FMethodName { const TCHAR* Name; EPropagationMethod Method; };
	static const FMethodName Methods[] = {
		{ TEXT("angular_spectrum"), EPropagationMethod::AngularSpectrum },
		{ TEXT("band_limited_angular_spectrum"), EPropagationMethod::BandLimitedAngularSpectrum },
		{ TEXT("fresnel_transfer_function"), EPropagationMethod::FresnelTransferFunction },
		{ TEXT("fresnel_impulse_response"), EPropagationMethod::FresnelImpulseResponse },
		{ TEXT("fresnel_single_fft"), EPropagationMethod::FresnelSingleFft },
		{ TEXT("fraunhofer"), EPropagationMethod::Fraunhofer } };

	static bool ParseMethod(const FString& Name, EPropagationMethod& Out)
	{
		FString N = Name;
		N.RemoveFromStart(TEXT("wave."));
		for (const FMethodName& M : Methods) { if (N == M.Name) { Out = M.Method; return true; } }
		return false;
	}

	/** The wave pipeline derived from the design: source + ordered elements with distances. */
	struct FChain
	{
		FHoloOpticalChain Chain;
		TArray<const FHoloComponent*> Components; // same order as Chain.Elements
		double WavelengthM = 0.0;
	};

	static bool BuildChain(const FHoloProject& P, FChain& Out, ValidationReport& R)
	{
		const FHoloComponentCatalog& Cat = FHoloComponentCatalog::Get();
		R.Append(FHoloLayoutValidator::Validate(P, Cat, EHoloSolverDomain::Wave));
		if (R.HasErrors()) { return false; }
		if (!FHoloLayoutValidator::BuildWaveChain(P, Cat, Out.Chain, R)) { return false; }
		for (const FHoloChainElement& E : Out.Chain.Elements) { Out.Components.Add(P.FindComponent(E.ComponentId)); }
		Out.WavelengthM = Out.Components[0]->GetNumber(TEXT("wavelength_m"), 0.0);
		return Out.WavelengthM > 0.0;
	}

	static wave::GridSpec GridOf(const FHoloRunRequest& Req)
	{
		wave::GridSpec G;
		G.Nx = G.Ny = Req.GridN;
		G.DxM = G.DyM = Req.PitchM;
		return G;
	}

	/** Field just after the source (point sources are evaluated at the first element plane). */
	static bool MakeSourceField(const FChain& C, const wave::GridSpec& Grid, wave::Field2D& Out, int32& StartIndex, ValidationReport& R)
	{
		const FHoloComponent& S = *C.Components[0];
		StartIndex = 1;
		ValidationReport Local;
		if (S.TypeId == TEXT("source.plane_wave"))
		{
			// Horizontal tilt rotates the beam about +Z (field x axis is "right" seen along the beam = -Y solver).
			Local = wave::MakePlaneWave(Grid, C.WavelengthM, S.GetNumber(TEXT("amplitude"), 1.0), -S.GetNumber(TEXT("tilt_y_rad"), 0.0), S.GetNumber(TEXT("tilt_z_rad"), 0.0), Out);
		}
		else if (S.TypeId == TEXT("source.gaussian"))
		{
			wave::GaussianBeamParams G;
			G.WaistRadiusM = S.GetNumber(TEXT("waist_radius_m"), 5e-4);
			G.DistanceFromWaistM = S.GetNumber(TEXT("waist_distance_m"), 0.0);
			G.Amplitude = S.GetNumber(TEXT("amplitude"), 1.0);
			Local = wave::MakeGaussianBeam(Grid, C.WavelengthM, G, Out);
		}
		else if (S.TypeId == TEXT("source.point"))
		{
			if (C.Chain.Elements.Num() < 2 || C.Chain.Elements[1].DistanceFromPreviousM <= 0.0)
			{
				R.Error("wave.point_source_distance", "A point source needs the next element at a positive distance (its spherical wave is evaluated at that plane).");
				return false;
			}
			Local = wave::MakePointSource(Grid, C.WavelengthM, 0.0, 0.0, C.Chain.Elements[1].DistanceFromPreviousM, S.GetNumber(TEXT("amplitude"), 1.0), wave::ESphericalWaveModel::Exact, Out);
			Out.PlaneZM = C.Chain.Elements[1].AxialPositionM;
			StartIndex = 1; // the field is already at element 1's plane: its propagation distance is skipped below
		}
		else
		{
			R.Error("wave.source_type", holo::Format("Source type '%s' has no wave model.", TCHAR_TO_UTF8(*S.TypeId)));
			return false;
		}
		R.Append(Local);
		return !Local.HasErrors();
	}

	static ValidationReport ApplyElement(const FHoloComponent& C, wave::Field2D& F, ValidationReport& Notes)
	{
		const FString& T = C.TypeId;
		if (T == TEXT("aperture.circular")) { return wave::ApplyCircularAperture(F, 2.0 * C.GetNumber(TEXT("radius_m"), 1e-3)); }
		if (T == TEXT("aperture.rectangular")) { return wave::ApplyRectangularAperture(F, C.GetNumber(TEXT("width_m"), 1e-4), C.GetNumber(TEXT("height_m"), 2e-3)); }
		if (T == TEXT("aperture.double_slit")) { return wave::ApplyDoubleSlit(F, C.GetNumber(TEXT("slit_width_m"), 5e-5), C.GetNumber(TEXT("slit_separation_m"), 2.5e-4), C.GetNumber(TEXT("slit_height_m"), 2e-3)); }
		if (T == TEXT("lens.thin")) { return wave::ApplyThinLens(F, C.GetNumber(TEXT("focal_length_m"), 0.1), 2.0 * C.GetNumber(TEXT("aperture_radius_m"), 0.0127)); }
		if (T == TEXT("grating.diffraction")) { return wave::ApplyBinaryAmplitudeGrating(F, C.GetNumber(TEXT("period_m"), 1e-5), C.GetNumber(TEXT("duty_cycle"), 0.5)); }
		if (T == TEXT("modulator.phase") || T == TEXT("modulator.amplitude"))
		{
			Notes.Info("wave.modulator_idle", holo::Format("'%s' displays no pattern in a wave run (identity transmission). Use the Hologram Studio to compute and display a hologram.", TCHAR_TO_UTF8(*C.Label)));
			return ValidationReport();
		}
		return ValidationReport(); // detectors / observation planes sample the field
	}

	/** Picks the first method whose field-aware sampling analysis is valid. */
	static bool ChooseMethod(const wave::Field2D& F, double DistanceM, int32 Padding, wave::EEvanescentPolicy Ev, EPropagationMethod& Out, ValidationReport& R)
	{
		FString Tried, BestWarning;
		int32 BestScore = TNumericLimits<int32>::Max();
		EPropagationMethod Best = EPropagationMethod::AngularSpectrum;
		for (const EPropagationMethod M : { EPropagationMethod::AngularSpectrum, EPropagationMethod::BandLimitedAngularSpectrum, EPropagationMethod::FresnelSingleFft, EPropagationMethod::Fraunhofer })
		{
			wave::PropagationSettings S;
			S.Method = M;
			S.DistanceM = DistanceM;
			S.PaddingFactor = Padding;
			S.Evanescent = Ev;
			const wave::SamplingReport Rep = wave::AnalyzeSampling(F, S);
			if (Rep.bValid)
			{
				Out = M;
				R.Info("wave.auto_method", holo::Format("Auto method: %s chosen for z = %.6g m (first method whose sampling analysis is valid).", wave::ToDisplayName(M), DistanceM));
				return true;
			}
			// Score the compromise: aliasing and wraparound corrupt the whole result; approximation-validity warnings
			// (e.g. paraxial phase error at the window edge) are less severe. Errors exclude the method.
			int32 Score = 0;
			bool bError = false;
			FString First;
			for (const Diagnostic& D : Rep.Diagnostics.Items)
			{
				if (D.Severity == ESeverity::Error) { bError = true; }
				if (D.Severity != ESeverity::Warning) { continue; }
				const bool bSevere = D.Code.find("aliasing") != std::string::npos || D.Code.find("wraparound") != std::string::npos || D.Code.find("window") != std::string::npos;
				Score += bSevere ? 10 : 1;
				if (First.IsEmpty()) { First = HoloToFString(D.Message).Left(200); }
			}
			if (!bError && Score < BestScore) { BestScore = Score; Best = M; BestWarning = First; }
			if (!First.IsEmpty()) { Tried += First + TEXT(" "); }
		}
		if (BestScore < 10)
		{
			Out = Best;
			R.Warn("wave.auto_method_with_warnings", holo::Format("Auto method: no method is fully valid for z = %.6g m; %s was chosen as the least-compromised option (no aliasing or wraparound). Remaining issue: %s",
				DistanceM, wave::ToDisplayName(Best), TCHAR_TO_UTF8(*BestWarning)));
			R.Info("wave.auto_method", holo::Format("Auto method: %s chosen for z = %.6g m.", wave::ToDisplayName(Best), DistanceM));
			return true;
		}
		R.Error("wave.no_valid_method", holo::Format("No propagation method is valid for z = %.6g m with this grid. %s Increase the samples per axis, change the pitch or enable 2x padding.", DistanceM, TCHAR_TO_UTF8(*Tried)));
		return false;
	}

	static void AddImages(HoloRun::FContext& C, const wave::Field2D& F, const FString& Where)
	{
		auto Make = [&](const TCHAR* Quantity, const FString& Title, const TCHAR* Unit, std::vector<double> V, bool bPhase)
		{
			FHoloImageProduct P;
			P.Title = Title;
			P.Quantity = Quantity;
			P.ValueUnit = Unit;
			P.Width = F.Grid.Nx;
			P.Height = F.Grid.Ny;
			P.PitchXM = F.Grid.DxM;
			P.PitchYM = F.Grid.DyM;
			P.Values.Append(V.data(), static_cast<int32>(V.size()));
			P.bIsPhase = bPhase;
			C.Result.Images.Add(MoveTemp(P));
		};
		Make(TEXT("intensity"), TEXT("Intensity at ") + Where, TEXT("a.u."), F.Intensity(), false);
		Make(TEXT("amplitude"), TEXT("Amplitude at ") + Where, TEXT("a.u."), F.Amplitude(), false);
		Make(TEXT("phase"), TEXT("Phase at ") + Where, TEXT("rad"), F.Phase(), true);
	}

	/** Centre-row intensity profile, normalised to its maximum. */
	static FHoloPlotSeries CentreProfile(const wave::Field2D& F, const FString& Name)
	{
		FHoloPlotSeries S;
		S.Name = Name;
		S.XLabel = TEXT("x");
		S.XUnit = TEXT("m");
		S.YLabel = TEXT("normalised intensity");
		const int32 Row = F.Grid.Ny / 2;
		double Max = 0.0;
		for (int32 I = 0; I < F.Grid.Nx; ++I) { Max = FMath::Max(Max, std::norm(F.Data[static_cast<size_t>(Row) * F.Grid.Nx + I])); }
		for (int32 I = 0; I < F.Grid.Nx; ++I)
		{
			S.X.Add(F.Grid.X(I));
			S.Y.Add(Max > 0 ? std::norm(F.Data[static_cast<size_t>(Row) * F.Grid.Nx + I]) / Max : 0.0);
		}
		return S;
	}

	static void CollectInfo(HoloRun::FContext& C, const SolverInfo& Info)
	{
		for (const std::string& A : Info.Assumptions) { C.Result.Assumptions.AddUnique(HoloToFString(A)); }
		for (const std::string& L : Info.Limitations) { C.Result.Limitations.AddUnique(HoloToFString(L)); }
	}

	/** Runs the chain up to (and including) element LastIndex; returns false on error/cancel. */
	static bool PropagateChain(HoloRun::FContext& C, const FChain& Chain, int32 LastIndex, wave::Field2D& Field, TArray<FString>& MethodsUsed)
	{
		const FHoloRunRequest& Req = C.Request;
		int32 Start = 1;
		if (!MakeSourceField(Chain, GridOf(Req), Field, Start, C.Report)) { return false; }
		const bool bPointSource = Chain.Components[0]->TypeId == TEXT("source.point");
		const wave::EEvanescentPolicy Ev = Req.EvanescentPolicy == TEXT("keep_decaying") ? wave::EEvanescentPolicy::KeepDecaying : wave::EEvanescentPolicy::Drop;
		for (int32 I = Start; I <= LastIndex; ++I)
		{
			if (C.IsCancelled()) { return false; }
			double Z = (bPointSource && I == Start) ? 0.0 : Chain.Chain.Elements[I].DistanceFromPreviousM;
			const FHoloComponent& Comp = *Chain.Components[I];
			if (I == Start && Z > 0.0 && Chain.Components[0]->TypeId == TEXT("source.plane_wave"))
			{
				// Exact: a plane wave keeps uniform amplitude and acquires the global phase exp(i k_z z). Propagating the
				// window-truncated plane wave numerically would instead diffract the grid edges (a sampling artefact).
				const double Alpha = std::sin(-Chain.Components[0]->GetNumber(TEXT("tilt_y_rad"), 0.0));
				const double Beta = std::sin(Chain.Components[0]->GetNumber(TEXT("tilt_z_rad"), 0.0));
				const double Kz = 2.0 * holo::kPi / Chain.WavelengthM * std::sqrt(FMath::Max(0.0, 1.0 - Alpha * Alpha - Beta * Beta));
				const Complex Phase = std::polar(1.0, Kz * Z);
				for (Complex& V : Field.Data) { V *= Phase; }
				Field.PlaneZM += Z;
				C.Report.Info("wave.plane_wave_analytic", holo::Format("The plane-wave illumination is propagated analytically to '%s' (%.6g m): uniform amplitude, phase exp(i k_z z).", TCHAR_TO_UTF8(*Comp.Label), Z));
				Z = 0.0;
			}
			if (Z > 0.0)
			{
				EPropagationMethod M = EPropagationMethod::AngularSpectrum;
				if (Req.WaveMethod.IsEmpty() || Req.WaveMethod == TEXT("auto"))
				{
					if (!ChooseMethod(Field, Z, Req.PaddingFactor, Ev, M, C.Report)) { return false; }
				}
				else if (!ParseMethod(Req.WaveMethod, M))
				{
					C.Report.Error("wave.method", holo::Format("Unknown propagation method '%s'.", TCHAR_TO_UTF8(*Req.WaveMethod)));
					return false;
				}
				wave::PropagationSettings S;
				S.Method = M;
				S.DistanceM = Z;
				S.PaddingFactor = Req.PaddingFactor;
				S.Evanescent = Ev;
				const double Base = static_cast<double>(I - 1) / FMath::Max(1, LastIndex);
				const ProgressFn P = [&C, Base, LastIndex](double F, const char*) { C.SetProgress(0.05 + 0.8 * (Base + F / FMath::Max(1, LastIndex)), TEXT("propagating")); };
				const bool bGpu = Req.ComputeBackend == TEXT("gpu_float32") && C.Request.Kind == EHoloRunKind::WavePropagation;
				if (bGpu && M != EPropagationMethod::AngularSpectrum)
				{
					C.Report.Error("wave.gpu.method", holo::Format("The GPU backend implements the angular-spectrum method only, but %s is required for z = %.6g m. Use the CPU reference.", wave::ToDisplayName(M), Z));
					return false;
				}
				wave::PropagationResult PR = bGpu ? wave::PropagateOnGpu(Field, S) : wave::Propagate(Field, S, C.Cancel, P);
				if (bGpu) { C.Report.Info("wave.gpu.used", holo::Format("Segment %d propagated on the GPU (%s, float32).", I, wave::GpuPropagatorDescription().c_str())); }
				C.Report.Append(PR.Diagnostics);
				CollectInfo(C, PR.Info);
				MethodsUsed.AddUnique(HoloToFString(wave::ToSolverId(M)));
				for (const Metric& Mt : PR.Metrics)
				{
					C.AddMetric(FString::Printf(TEXT("segment%d.%s"), I, *HoloToFString(Mt.Name)), Mt.Value, HoloToFString(Mt.Unit), HoloToFString(Mt.Note), Mt.bDefined);
				}
				if (PR.Status != ESolverStatus::Completed) { return false; }
				Field = std::move(PR.Output);
			}
			ValidationReport Notes;
			const ValidationReport E = ApplyElement(Comp, Field, Notes);
			C.Report.Append(E);
			C.Report.Append(Notes);
			if (E.HasErrors()) { return false; }
		}
		return true;
	}
}

FString HoloResolveWaveMethodImpl(const FHoloProject& P, const FHoloRunRequest& R, holo::ValidationReport& Report)
{
	return R.WaveMethod.IsEmpty() ? FString(TEXT("auto")) : R.WaveMethod;
}

void HoloRun::PreflightWave(const FHoloProject& P, const FHoloRunRequest& R, holo::ValidationReport& Out)
{
	using namespace HoloRunWaveDetail;
	FChain Chain;
	if (!BuildChain(P, Chain, Out)) { if (!Out.HasErrors()) { Out.Error("wave.wavelength", "The source wavelength must be positive."); } return; }
	if (R.GridN < 16 || R.GridN > 4096) { Out.Error("wave.grid", "Samples per axis must be between 16 and 4096."); }
	if (!(R.PitchM > 0.0)) { Out.Error("wave.pitch", "The sample pitch must be positive."); }
	if (R.PaddingFactor != 1 && R.PaddingFactor != 2) { Out.Error("wave.padding", "Padding must be 1 (none) or 2."); }
	if (R.ComputeBackend == TEXT("gpu_float32") && R.Kind == EHoloRunKind::WavePropagation)
	{
		if (!wave::HasGpuPropagator()) { Out.Error("wave.gpu.unavailable", "The GPU backend is not available on this system (null RHI or unsupported GPU). Select the CPU reference."); }
		if (R.PaddingFactor != 1) { Out.Error("wave.gpu.padding", "The GPU backend does not pad; set padding to none or use the CPU reference."); }
		if (!wave::IsPowerOfTwo(R.GridN) || R.GridN > wave::kMaxGpuSamplesPerAxis) { Out.Error("wave.gpu.grid", holo::Format("The GPU backend needs a power-of-two grid up to %d samples per axis.", wave::kMaxGpuSamplesPerAxis)); }
	}
	else if (R.ComputeBackend != TEXT("cpu") && R.ComputeBackend != TEXT("gpu_float32")) { Out.Error("run.backend", "Compute backend must be 'cpu' or 'gpu_float32'."); }
	EPropagationMethod M;
	if (!R.WaveMethod.IsEmpty() && R.WaveMethod != TEXT("auto") && !ParseMethod(R.WaveMethod, M)) { Out.Error("wave.method", holo::Format("Unknown propagation method '%s'.", TCHAR_TO_UTF8(*R.WaveMethod))); }
	if (Out.HasErrors()) { return; }
	wave::GridSpec G = GridOf(R);
	wave::PropagationSettings S;
	S.Method = EPropagationMethod::AngularSpectrum;
	S.PaddingFactor = R.PaddingFactor;
	const holo::ResourceEstimate Est = wave::EstimatePropagation(G, S);
	if (!Est.bWithinLimits) { Out.Error("wave.resources", holo::Format("Estimated memory %.0f MB exceeds the limit. %s", Est.PeakBytes / 1048576.0, Est.Note.c_str())); }
	// Grid-only sampling preview for an explicitly chosen method (the run re-checks with the actual field).
	if (!R.WaveMethod.IsEmpty() && R.WaveMethod != TEXT("auto") && ParseMethod(R.WaveMethod, M))
	{
		for (int32 I = 1; I < Chain.Chain.Elements.Num(); ++I)
		{
			const double Z = Chain.Chain.Elements[I].DistanceFromPreviousM;
			if (Z <= 0.0) { continue; }
			S.Method = M;
			S.DistanceM = Z;
			const wave::SamplingReport Rep = wave::AnalyzeSampling(G, Chain.WavelengthM, S);
			for (const holo::Diagnostic& D : Rep.Diagnostics.Items) { if (D.Severity != holo::ESeverity::Info) { Out.Add(holo::ESeverity::Warning, D.Code, D.Message); } }
		}
	}
}

void HoloRun::ExecuteWave(FContext& C)
{
	using namespace HoloRunWaveDetail;
	FChain Chain;
	if (!BuildChain(C.Snapshot, Chain, C.Report)) { return; }
	C.SetProgress(0.02, TEXT("building source field"));
	wave::Field2D Field;
	TArray<FString> Used;
	const int32 Last = Chain.Chain.Elements.Num() - 1;
	if (!PropagateChain(C, Chain, Last, Field, Used)) { return; }
	C.Result.Record.SolverId = Used.Num() == 1 ? Used[0] : (Used.Num() == 0 ? FString(TEXT("wave.none")) : TEXT("wave.chain(") + FString::Join(Used, TEXT(",")) + TEXT(")"));
	C.Result.Record.SolverVersion = HoloToFString(wave::kWaveOpticsVersion);
	const FHoloComponent& Detector = *Chain.Components[Last];
	AddImages(C, Field, Detector.Label);
	FHoloPlotSeries Profile = CentreProfile(Field, TEXT("Simulated intensity (centre row)"));
	C.AddMetric(TEXT("output.power"), Field.Power(), TEXT("a.u."));
	C.AddMetric(TEXT("output.peak_intensity"), Field.PeakIntensity(), TEXT("a.u."));
	C.AddMetric(TEXT("output.pitch"), Field.Grid.DxM, TEXT("m"));
	C.AddMetric(TEXT("output.extent"), Field.Grid.WidthM(), TEXT("m"));

	// Analytical references where the layout matches a textbook case.
	const FString SourceType = Chain.Components[0]->TypeId;
	const double Lambda = Chain.WavelengthM;
	FString State = TEXT("unvalidated");
	if (SourceType == TEXT("source.plane_wave") && Chain.Components.Num() == 3 && Used.Num() == 1
		&& (Used[0] == TEXT("wave.fresnel_single_fft") || Used[0] == TEXT("wave.fraunhofer"))
		&& (Chain.Components[1]->TypeId == TEXT("aperture.rectangular") || Chain.Components[1]->TypeId == TEXT("aperture.double_slit")))
	{
		const FHoloComponent& Ap = *Chain.Components[1];
		const double Z = Chain.Chain.Elements[2].DistanceFromPreviousM;
		const bool bDouble = Ap.TypeId == TEXT("aperture.double_slit");
		const double A = bDouble ? Ap.GetNumber(TEXT("slit_width_m"), 0) : Ap.GetNumber(TEXT("width_m"), 0);
		const double D = bDouble ? Ap.GetNumber(TEXT("slit_separation_m"), 0) : 0.0;
		const double Zero = Lambda * Z / A; // first envelope zero
		// (1) Exact reference of the *sampled* aperture: the simulated object is the rasterised slit(s) on the input grid,
		// whose far field along the centre row is |sum_j t_j exp(-i 2 pi x x_j / (lambda z))|^2 (separable aperture).
		wave::GridSpec InGrid = GridOf(C.Request);
		wave::Field2D Probe;
		holo::ValidationReport PR = wave::MakePlaneWave(InGrid, Lambda, 1.0, 0.0, 0.0, Probe);
		ValidationReport Ignored;
		PR.Append(ApplyElement(Ap, Probe, Ignored));
		TArray<double> OpenX;
		const int32 MidRow = InGrid.Ny / 2;
		for (int32 I = 0; I < InGrid.Nx; ++I) { if (std::abs(Probe.Data[static_cast<size_t>(MidRow) * InGrid.Nx + I]) > 0.5) { OpenX.Add(InGrid.X(I)); } }
		FHoloPlotSeries Ref;
		Ref.Name = bDouble ? TEXT("Fraunhofer double slit (analytical, continuous)") : TEXT("Fraunhofer single slit (analytical, continuous)");
		Ref.XLabel = TEXT("x"); Ref.XUnit = TEXT("m"); Ref.YLabel = TEXT("normalised intensity"); Ref.bReference = true;
		TArray<double> Sim, Exact, Cont;
		double ExactPeak = 0.0, ContPeak = 0.0;
		TArray<double> ExactAll;
		for (int32 I = 0; I < Profile.X.Num(); ++I)
		{
			const double X = Profile.X[I];
			std::complex<double> Sum(0.0, 0.0);
			// Single-FFT Fresnel keeps the input-plane chirp exp(i pi x_j^2 / (lambda z)); Fraunhofer drops it.
			const bool bChirp = Used[0] == TEXT("wave.fresnel_single_fft");
			for (const double Xj : OpenX) { Sum += std::polar(1.0, (bChirp ? holo::kPi * Xj * Xj / (Lambda * Z) : 0.0) - 2.0 * holo::kPi * X * Xj / (Lambda * Z)); }
			const double E = std::norm(Sum);
			const double V = bDouble ? wave::FraunhoferDoubleSlitIntensity(X, A, D, Lambda, Z) : wave::FraunhoferSingleSlitIntensity(X, A, Lambda, Z);
			ExactAll.Add(E);
			Ref.X.Add(X);
			Ref.Y.Add(V);
			ExactPeak = FMath::Max(ExactPeak, E);
			ContPeak = FMath::Max(ContPeak, V);
		}
		for (double& V : Ref.Y) { V = ContPeak > 0 ? V / ContPeak : 0.0; }
		for (int32 I = 0; I < Profile.X.Num(); ++I)
		{
			if (std::fabs(Profile.X[I]) <= 0.8 * Zero)
			{
				Sim.Add(Profile.Y[I]);
				Exact.Add(ExactPeak > 0 ? ExactAll[I] / ExactPeak : 0.0);
				Cont.Add(Ref.Y[I]);
			}
		}
		auto Nmse = [](const TArray<double>& A1, const TArray<double>& B1) { double N1 = 0, D1 = 0; for (int32 I = 0; I < A1.Num(); ++I) { N1 += FMath::Square(A1[I] - B1[I]); D1 += FMath::Square(B1[I]); } return D1 > 0 ? N1 / D1 : NAN; };
		const double NmseExact = Nmse(Sim, Exact);
		const double NmseCont = Nmse(Sim, Cont);
		const double EffectiveWidth = (bDouble ? OpenX.Num() / 2.0 : OpenX.Num()) * InGrid.DxM;
		C.AddMetric(TEXT("reference.first_envelope_zero"), Zero, TEXT("m"), TEXT("lambda z / a"));
		C.AddMetric(TEXT("reference.sampled_aperture_open_samples"), OpenX.Num(), TEXT(""), FString::Printf(TEXT("effective slit width %.4g um vs nominal %.4g um (rasterisation on a %.3g um grid)"), EffectiveWidth * 1e6, A * 1e6, InGrid.DxM * 1e6));
		C.AddMetric(TEXT("reference.profile_nmse_exact_sampled"), NmseExact, TEXT(""), TEXT("vs exact far field of the sampled aperture; tolerance 1e-9 (numerical method check)"));
		C.AddMetric(TEXT("reference.profile_nmse_continuous"), NmseCont, TEXT(""), TEXT("vs continuous sinc^2 of the nominal aperture (informational: includes the rasterisation difference)"));
		bool bPhysics = true;
		if (bDouble)
		{
			const double ExpectedSpacing = Lambda * Z / D;
			C.AddMetric(TEXT("reference.fringe_spacing"), ExpectedSpacing, TEXT("m"), TEXT("lambda z / d"));
			// Measured spacing: mean distance between adjacent local maxima inside the central envelope.
			TArray<double> Peaks;
			for (int32 I = 1; I + 1 < Profile.Y.Num(); ++I)
			{
				if (std::fabs(Profile.X[I]) < 0.8 * Zero && Profile.Y[I] > Profile.Y[I - 1] && Profile.Y[I] >= Profile.Y[I + 1] && Profile.Y[I] > 0.05) { Peaks.Add(Profile.X[I]); }
			}
			if (Peaks.Num() >= 2)
			{
				const double Measured = (Peaks.Last() - Peaks[0]) / (Peaks.Num() - 1);
				C.AddMetric(TEXT("measured.fringe_spacing"), Measured, TEXT("m"), FString::Printf(TEXT("%d peaks; tolerance one output pixel"), Peaks.Num()));
				bPhysics = std::fabs(Measured - ExpectedSpacing) <= Field.Grid.DxM;
			}
			else
			{
				bPhysics = false;
			}
		}
		Profile.Name = TEXT("Simulated (centre row)");
		C.Result.Plots.Add(Profile);
		C.Result.Plots.Add(Ref);
		State = (std::isfinite(NmseExact) && NmseExact <= 1e-9 && bPhysics) ? TEXT("within_tolerance") : TEXT("outside_tolerance");
	}
	else if (SourceType == TEXT("source.gaussian") && Chain.Components.Num() == 2)
	{
		const FHoloComponent& S = *Chain.Components[0];
		wave::GaussianBeamParams G;
		G.WaistRadiusM = S.GetNumber(TEXT("waist_radius_m"), 5e-4);
		G.DistanceFromWaistM = S.GetNumber(TEXT("waist_distance_m"), 0.0) + Chain.Chain.Elements[1].DistanceFromPreviousM;
		G.Amplitude = S.GetNumber(TEXT("amplitude"), 1.0);
		wave::Field2D Ref;
		holo::ValidationReport RR = wave::MakeGaussianBeam(Field.Grid, Lambda, G, Ref);
		C.Report.Append(RR);
		if (!RR.HasErrors())
		{
			holo::ValidationReport CR;
			const std::vector<holo::Metric> M = wave::CompareFields(Ref, Field, &CR);
			for (const holo::Metric& Mt : M) { C.AddMetric(TEXT("reference.") + HoloToFString(Mt.Name), Mt.Value, HoloToFString(Mt.Unit), TEXT("vs analytical Gaussian beam"), Mt.bDefined); }
			const wave::GaussianBeamQuantities Q = wave::ComputeGaussianBeam(Lambda, G.WaistRadiusM, G.DistanceFromWaistM);
			C.AddMetric(TEXT("reference.beam_radius"), Q.BeamRadiusM, TEXT("m"), TEXT("w(z) = w0 sqrt(1 + (z/zR)^2)"));
			FHoloPlotSeries RefProfile = CentreProfile(Ref, TEXT("Analytical Gaussian beam"));
			RefProfile.bReference = true;
			C.Result.Plots.Add(Profile);
			C.Result.Plots.Add(RefProfile);
			const holo::Metric* L2 = wave::FindMetric(M, "relative_l2_error");
			State = (L2 && L2->bDefined && L2->Value <= 1e-3) ? TEXT("within_tolerance") : TEXT("outside_tolerance");
			C.AddMetric(TEXT("validation.tolerance_relative_l2"), 1e-3, TEXT(""), TEXT("paraxial reference; ASM agrees to ~2.5e-7 when sampled adequately"));
		}
	}
	else
	{
		C.Result.Plots.Add(Profile);
		C.Report.Info("wave.no_reference", "No analytical reference applies to this layout; the result is reported as unvalidated.");
	}
	C.Result.Record.ValidationState = State;
	C.SetProgress(1.0, TEXT("done"));
}

void HoloRun::ExecuteFocalStack(FContext& C)
{
	using namespace HoloRunWaveDetail;
	FChain Chain;
	if (!BuildChain(C.Snapshot, Chain, C.Report)) { return; }
	const int32 Last = Chain.Chain.Elements.Num() - 2; // propagate through everything before the detector
	wave::Field2D Field;
	TArray<FString> Used;
	if (Last < 1)
	{
		int32 Start = 1;
		if (!MakeSourceField(Chain, GridOf(C.Request), Field, Start, C.Report)) { return; }
	}
	else if (!PropagateChain(C, Chain, Last, Field, Used)) { return; }
	const FHoloRunRequest& R = C.Request;
	display::FocalStackSettings S;
	EPropagationMethod M = EPropagationMethod::AngularSpectrum;
	if (R.WaveMethod != TEXT("auto") && !R.WaveMethod.IsEmpty()) { ParseMethod(R.WaveMethod, M); }
	else { M = EPropagationMethod::BandLimitedAngularSpectrum; }
	S.Propagation.Method = M;
	S.Propagation.PaddingFactor = R.PaddingFactor;
	const int32 N = FMath::Clamp(R.StackPlanes, 2, 101);
	for (int32 I = 0; I < N; ++I) { S.DistancesM.push_back(R.StackStartM + (R.StackEndM - R.StackStartM) * I / (N - 1)); }
	C.Report.Append(display::ValidateFocalStack(Field, S));
	if (C.Report.HasErrors()) { return; }
	const ProgressFn P = [&C](double F, const char*) { C.SetProgress(0.4 + 0.55 * F, TEXT("focal stack")); };
	const display::FocalStackResult FS = display::ComputeFocalStack(Field, S, C.Cancel, P);
	C.Report.Append(FS.Diagnostics);
	C.Result.ScopeLabel = HoloToFString(FS.ScopeLabel);
	C.Result.Record.SolverId = TEXT("display.focal_stack");
	C.Result.Record.SolverVersion = HoloToFString(display::kDisplayResearchVersion);
	CollectInfo(C, FS.Info);
	if (FS.Status != ESolverStatus::Completed || FS.BestPeakIndex < 0) { return; }
	FHoloPlotSeries Peak, Sharp;
	Peak.Name = TEXT("Peak intensity vs distance"); Peak.XLabel = TEXT("z (after the last element)"); Peak.XUnit = TEXT("m"); Peak.YLabel = TEXT("peak intensity"); Peak.YUnit = TEXT("a.u.");
	Sharp.Name = TEXT("Sharpness vs distance"); Sharp.XLabel = Peak.XLabel; Sharp.XUnit = TEXT("m"); Sharp.YLabel = TEXT("N sum I^2 / (sum I)^2");
	for (size_t I = 0; I < FS.DistancesM.size(); ++I) { Peak.X.Add(FS.DistancesM[I]); Peak.Y.Add(FS.PeakIntensity[I]); Sharp.X.Add(FS.DistancesM[I]); Sharp.Y.Add(FS.Sharpness[I]); }
	C.Result.Plots.Add(Peak);
	C.Result.Plots.Add(Sharp);
	const int32 B = FS.BestPeakIndex;
	FHoloImageProduct Img;
	Img.Title = FString::Printf(TEXT("Intensity at best focus (z = %.4g m)"), FS.DistancesM[B]);
	Img.Quantity = TEXT("intensity");
	Img.ValueUnit = TEXT("a.u.");
	Img.Width = FS.PlaneGrids[B].Nx; Img.Height = FS.PlaneGrids[B].Ny; Img.PitchXM = FS.PlaneGrids[B].DxM; Img.PitchYM = FS.PlaneGrids[B].DyM;
	Img.Values.Append(FS.Intensity[B].data(), static_cast<int32>(FS.Intensity[B].size()));
	C.Result.Images.Add(MoveTemp(Img));
	const double Step = N > 1 ? std::fabs(S.DistancesM[1] - S.DistancesM[0]) : 0.0;
	C.AddMetric(TEXT("focal_stack.best_peak_distance"), FS.DistancesM[B], TEXT("m"));
	C.AddMetric(TEXT("focal_stack.best_sharpness_distance"), FS.DistancesM[FS.BestSharpnessIndex], TEXT("m"));
	C.AddMetric(TEXT("focal_stack.step"), Step, TEXT("m"));
	// Reference: a plane wave through a thin lens as the last element focuses at f.
	const FHoloComponent* LastElement = Last >= 1 ? Chain.Components[Last] : nullptr;
	if (LastElement && LastElement->TypeId == TEXT("lens.thin") && Chain.Components[0]->TypeId == TEXT("source.plane_wave"))
	{
		const double F = LastElement->GetNumber(TEXT("focal_length_m"), 0.0);
		C.AddMetric(TEXT("reference.focal_length"), F, TEXT("m"), TEXT("plane wave through a thin lens focuses at z = f"));
		C.Result.Record.ValidationState = std::fabs(FS.DistancesM[B] - F) <= Step * 1.0001 ? TEXT("within_tolerance") : TEXT("outside_tolerance");
	}
	else
	{
		C.Result.Record.ValidationState = TEXT("unvalidated");
	}
}
