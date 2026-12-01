// Ray-trace runs: project design -> holo::ray system -> immutable result (Milestone 03 integration).
#include "HoloComponentCatalog.h"
#include "HoloLayout.h"
#include "HoloRunKinds.h"
#include "Science/HoloRayTracer.h"

#include <cmath>

namespace HoloRunRayDetail
{
	using namespace holo;

	static ray::Pose PoseOf(const FHoloComponent& C)
	{
		ray::Pose P;
		P.PositionM = C.Transform.GetPosition();
		P.Axis = C.Transform.GetAxis();
		P.Up = C.Transform.GetUp();
		return P;
	}

	static std::string IdOf(const FHoloComponent& C) { return HoloToStd(C.Id.ToString(EGuidFormats::DigitsWithHyphensLower)); }

	static bool IsRaySource(const FHoloComponentCatalog& Cat, const FHoloComponent& C)
	{
		const FHoloComponentType* T = Cat.Find(C.TypeId);
		return C.bEnabled && T && T->IsSource() && T->SupportsSolver(TEXT("ray"));
	}

	/** Builds the ray system. Returns false (with diagnostics) for unsupported or missing parts. */
	static bool Build(const FHoloProject& P, const FHoloRunRequest& R, ray::OpticalSystem& Sys, ray::RaySource& Src, ray::TraceSettings& Cfg,
		TMap<FString, FString>& LabelById, ValidationReport& Out)
	{
		const FHoloComponentCatalog& Cat = FHoloComponentCatalog::Get();
		const FHoloComponent* Source = nullptr;
		int32 Sources = 0;
		for (const FHoloComponent& C : P.Components)
		{
			if (IsRaySource(Cat, C)) { Source = Source ? Source : &C; ++Sources; }
		}
		if (Sources != 1)
		{
			Out.Error(Sources == 0 ? "layout.no_source" : "ray.multiple_sources",
				Sources == 0 ? "The ray solver needs one enabled source." : "The ray solver traces one source per run; disable the other sources (or run them separately).");
			return false;
		}
		Src.OriginM = Source->Transform.GetPosition();
		Src.Direction = Source->Transform.GetAxis();
		Src.Up = Source->Transform.GetUp();
		Src.WavelengthM = Source->GetNumber(TEXT("wavelength_m"), 532e-9);
		Src.RayCount = static_cast<int>(Source->GetInteger(TEXT("ray_count"), 61));
		Src.PowerW = Source->GetNumber(TEXT("power_w"), 1e-3);
		if (Source->TypeId == TEXT("source.point"))
		{
			Src.Type = ray::ESourceType::PointSource;
			Src.HalfAngleRad = Source->GetNumber(TEXT("half_angle_rad"), 0.05);
		}
		else
		{
			Src.Type = ray::ESourceType::CollimatedBundle;
			Src.BeamRadiusM = Source->TypeId == TEXT("source.ray_bundle") ? Source->GetNumber(TEXT("bundle_radius_m"), 5e-3)
				: Source->TypeId == TEXT("source.gaussian") ? Source->GetNumber(TEXT("waist_radius_m"), 5e-4)
				: Source->GetNumber(TEXT("beam_radius_m"), 2e-3);
			if (Source->TypeId == TEXT("source.plane_wave"))
			{
				Out.Info("ray.source_representation", "The plane-wave source is represented by a collimated ray bundle of radius beam_radius_m in the ray solver.");
			}
			if (Source->TypeId == TEXT("source.gaussian"))
			{
				Out.Info("ray.source_representation", "The Gaussian source is represented by a collimated bundle of the waist radius; beam divergence is not modelled by rays.");
			}
		}
		LabelById.Add(Source->Id.ToString(EGuidFormats::DigitsWithHyphensLower), Source->Label);
		for (const FHoloComponent& C : P.Components)
		{
			if (!C.bEnabled || &C == Source) { continue; }
			const FHoloComponentType* T = Cat.Find(C.TypeId);
			if (!T || T->IsSource()) { continue; }
			if (!T->SupportsSolver(TEXT("ray")))
			{
				Out.Error("layout.unsupported_in_domain", holo::Format("'%s' (%s) is a wave-optics component. Disable it or use the wave solver.", TCHAR_TO_UTF8(*C.Label), TCHAR_TO_UTF8(*T->Name)));
				continue;
			}
			ray::ElementSpec E;
			E.Id = IdOf(C);
			E.Pose = PoseOf(C);
			E.ApertureRadiusM = C.GetNumber(TEXT("aperture_radius_m"), 0.0127);
			const FString& Type = C.TypeId;
			if (Type == TEXT("lens.thin")) { E.Type = ray::EElementType::ThinLens; E.FocalLengthM = C.GetNumber(TEXT("focal_length_m"), 0.1); }
			else if (Type == TEXT("mirror.plane")) { E.Type = ray::EElementType::PlaneMirror; E.Reflectivity = C.GetNumber(TEXT("reflectivity"), 0.99); }
			else if (Type == TEXT("mirror.spherical")) { E.Type = ray::EElementType::SphericalMirror; E.CurvatureRadiusM = C.GetNumber(TEXT("radius_of_curvature_m"), 0.2); E.Reflectivity = C.GetNumber(TEXT("reflectivity"), 0.99); }
			else if (Type == TEXT("aperture.circular")) { E.Type = ray::EElementType::CircularAperture; E.ApertureRadiusM = C.GetNumber(TEXT("radius_m"), 1e-3); E.ScreenHalfSizeM = 0.05; }
			else if (Type == TEXT("aperture.rectangular")) { E.Type = ray::EElementType::RectangularAperture; E.Shape = ray::EShape::Rectangle; E.WidthM = C.GetNumber(TEXT("width_m"), 1e-4); E.HeightM = C.GetNumber(TEXT("height_m"), 2e-3); E.ScreenHalfSizeM = 0.05; }
			else if (Type == TEXT("splitter.ideal")) { E.Type = ray::EElementType::BeamSplitter; E.Transmission = C.GetNumber(TEXT("transmission"), 0.5); E.Reflection = C.GetNumber(TEXT("reflection"), 0.5); }
			else if (Type == TEXT("grating.diffraction"))
			{
				E.Type = ray::EElementType::Grating;
				E.GratingPeriodM = C.GetNumber(TEXT("period_m"), 1e-5);
				const int32 M = static_cast<int32>(C.GetInteger(TEXT("max_order"), 1));
				E.Orders.clear();
				for (int32 K = -M; K <= M; ++K) { E.Orders.push_back(K); }
			}
			else if (Type == TEXT("sensor.intensity"))
			{
				E.Type = ray::EElementType::Sensor;
				E.PixelsX = static_cast<int>(C.GetInteger(TEXT("width_px"), 256));
				E.PixelsY = static_cast<int>(C.GetInteger(TEXT("height_px"), 256));
				E.PixelPitchM = C.GetNumber(TEXT("pixel_pitch_m"), 2e-5);
			}
			else if (Type == TEXT("plane.observation"))
			{
				E.Type = ray::EElementType::Sensor;
				const double W = C.GetNumber(TEXT("width_m"), 0.01), H = C.GetNumber(TEXT("height_m"), 0.01);
				E.PixelsX = 256;
				E.PixelPitchM = W / 256.0;
				E.PixelsY = FMath::Clamp(static_cast<int>(std::lround(H / E.PixelPitchM)), 1, 4096);
				Out.Info("ray.observation_plane", holo::Format("'%s' is sampled as a 256-pixel-wide hit map (pitch %.3g mm).", TCHAR_TO_UTF8(*C.Label), E.PixelPitchM * 1e3));
			}
			else
			{
				Out.Error("ray.unmapped_component", holo::Format("'%s' has no ray-solver model.", TCHAR_TO_UTF8(*C.Label)));
				continue;
			}
			LabelById.Add(C.Id.ToString(EGuidFormats::DigitsWithHyphensLower), C.Label);
			Sys.Elements.push_back(E);
		}
		Cfg.MaxInteractionsPerRay = R.MaxInteractionsPerRay;
		Cfg.MaxTotalRays = R.MaxTotalRays;
		return !Out.HasErrors();
	}

	/** Axial position (from the source, along its axis) where the detected rays are most concentrated. */
	static bool BestFocus(const ray::RayTraceResult& Res, const Vec3& Origin, const Vec3& Axis, double& OutAxialM, double& OutRmsM)
	{
		struct FLine { Vec3 A, B; };
		std::vector<FLine> Lines;
		for (const ray::RaySegment& S : Res.Segments)
		{
			if (S.EndReason != ray::ETermination::DetectedBySensor) { continue; }
			Vec3 D;
			if (!(S.EndM - S.StartM).TryNormalized(D)) { continue; }
			const double Da = D.Dot(Axis);
			if (std::fabs(Da) < 1e-6) { continue; }
			const Vec3 Rel = S.StartM - Origin;
			const double A0 = Rel.Dot(Axis);
			const Vec3 LatStart = Rel - Axis * A0;
			const Vec3 LatDir = (D - Axis * Da) / Da; // lateral change per metre of axial travel
			Lines.push_back({ LatStart - LatDir * A0, LatDir }); // lateral(s) = A + B s
		}
		if (Lines.size() < 2) { return false; }
		Vec3 MA, MB;
		for (const FLine& L : Lines) { MA += L.A; MB += L.B; }
		MA = MA / static_cast<double>(Lines.size());
		MB = MB / static_cast<double>(Lines.size());
		double Num = 0.0, Den = 0.0;
		for (const FLine& L : Lines) { const Vec3 A = L.A - MA, B = L.B - MB; Num += A.Dot(B); Den += B.Dot(B); }
		if (!(Den > 1e-30)) { return false; } // parallel output: no focus
		OutAxialM = -Num / Den;
		double V = 0.0;
		for (const FLine& L : Lines) { const Vec3 Lat = (L.A - MA) + (L.B - MB) * OutAxialM; V += Lat.Dot(Lat); }
		OutRmsM = std::sqrt(V / static_cast<double>(Lines.size()));
		return true;
	}
}

void HoloRun::PreflightRay(const FHoloProject& P, const FHoloRunRequest& R, holo::ValidationReport& Out)
{
	using namespace HoloRunRayDetail;
	Out.Append(FHoloLayoutValidator::Validate(P, FHoloComponentCatalog::Get(), EHoloSolverDomain::Ray));
	if (Out.HasErrors()) { return; }
	holo::ray::OpticalSystem Sys;
	holo::ray::RaySource Src;
	holo::ray::TraceSettings Cfg;
	TMap<FString, FString> Labels;
	if (!Build(P, R, Sys, Src, Cfg, Labels, Out)) { return; }
	Out.Append(holo::ray::ValidateSystem(Sys, Src, Cfg));
	const holo::ResourceEstimate Est = holo::ray::EstimateResources(Sys, Src, Cfg);
	if (!Est.bWithinLimits)
	{
		Out.Error("ray.resources", holo::Format("Estimated peak memory %.1f MB exceeds the limit: %s", Est.PeakBytes / 1048576.0, Est.Note.c_str()));
	}
}

void HoloRun::ExecuteRay(FContext& C)
{
	using namespace HoloRunRayDetail;
	holo::ray::OpticalSystem Sys;
	holo::ray::RaySource Src;
	holo::ray::TraceSettings Cfg;
	TMap<FString, FString> Labels;
	if (!Build(C.Snapshot, C.Request, Sys, Src, Cfg, Labels, C.Report)) { return; }
	auto Label = [&Labels](const std::string& Id) { const FString* L = Labels.Find(HoloToFString(Id)); return L ? *L : HoloToFString(Id); };

	C.SetProgress(0.05, TEXT("tracing rays"));
	const holo::ProgressFn Progress = [&C](double F, const char* Stage) { C.SetProgress(0.05 + 0.85 * F, *HoloToFString(Stage)); };
	const holo::ray::RayTraceResult Res = holo::ray::TraceRays(Sys, Src, Cfg, C.Cancel, Progress);
	C.Report.Append(Res.Diagnostics);
	C.Result.Record.SolverId = HoloToFString(Res.Info.Id);
	C.Result.Record.SolverVersion = HoloToFString(Res.Info.Version);
	for (const std::string& A : Res.Info.Assumptions) { C.Result.Assumptions.Add(HoloToFString(A)); }
	for (const std::string& L : Res.Info.Limitations) { C.Result.Limitations.Add(HoloToFString(L)); }
	if (Res.Status != holo::ESolverStatus::Completed) { return; }

	// Rays for display: relative power; escaped rays clipped to the layout bounds + 0.25 m.
	FBox Bounds(ForceInit);
	for (const FHoloComponent& Comp : C.Snapshot.Components) { Bounds += FVector(Comp.Transform.PositionM); }
	Bounds = Bounds.ExpandBy(0.25);
	double MaxPower = 0.0;
	for (const holo::ray::RaySegment& S : Res.Segments) { MaxPower = FMath::Max(MaxPower, S.PowerW); }
	const int32 MaxSegments = 50000;
	for (const holo::ray::RaySegment& S : Res.Segments)
	{
		if (C.Result.Rays.Num() >= MaxSegments)
		{
			C.Report.Info("ray.display_truncated", holo::Format("Only the first %d segments are drawn; all segments were traced.", MaxSegments));
			break;
		}
		FHoloRaySegmentView V;
		V.StartM = FVector3d(S.StartM.X, S.StartM.Y, S.StartM.Z);
		V.EndM = FVector3d(S.EndM.X, S.EndM.Y, S.EndM.Z);
		if (S.EndReason == holo::ray::ETermination::Escaped || S.EndReason == holo::ray::ETermination::MaxPathLength)
		{
			FVector Hit, Normal;
			float Time = 1.0f;
			if (FMath::LineExtentBoxIntersection(Bounds, FVector(V.EndM), FVector(V.StartM), FVector::ZeroVector, Hit, Normal, Time)) { V.EndM = Hit; }
		}
		V.RelativePower = MaxPower > 0 ? S.PowerW / MaxPower : 0.0;
		V.RayId = S.RayId;
		C.Result.Rays.Add(V);
	}
	for (const holo::ray::SensorImage& Img : Res.Images)
	{
		FHoloImageProduct P;
		P.Title = FString::Printf(TEXT("Ray hit map: %s (power per pixel)"), *Label(Img.SensorId));
		P.Quantity = TEXT("hit_power");
		P.ValueUnit = TEXT("W");
		P.Width = Img.PixelsX;
		P.Height = Img.PixelsY;
		P.PitchXM = P.PitchYM = Img.PixelPitchM;
		P.Values.Append(Img.PowerW.data(), static_cast<int32>(Img.PowerW.size()));
		C.Result.Images.Add(MoveTemp(P));
	}
	// Metrics with readable names (sensor GUIDs replaced by labels).
	for (const holo::Metric& M : Res.Metrics)
	{
		FString Name = HoloToFString(M.Name);
		for (const TPair<FString, FString>& KV : Labels) { Name = Name.Replace(*KV.Key, *KV.Value); }
		C.AddMetric(Name, M.Value, HoloToFString(M.Unit), HoloToFString(M.Note), M.bDefined);
	}
	C.AddMetric(TEXT("energy.emitted"), Res.EmittedW, TEXT("W"));
	C.AddMetric(TEXT("energy.detected"), Res.DetectedW, TEXT("W"));
	C.AddMetric(TEXT("energy.absorbed"), Res.AbsorbedW, TEXT("W"));
	C.AddMetric(TEXT("energy.blocked"), Res.BlockedW, TEXT("W"));
	C.AddMetric(TEXT("energy.escaped"), Res.EscapedW, TEXT("W"));
	C.AddMetric(TEXT("energy.truncated"), Res.TruncatedW, TEXT("W"));

	// Best focus of the detected rays along the source axis (measurement for exp_lens_focus).
	holo::Vec3 Axis;
	double FocusAxial = 0.0, FocusRms = 0.0;
	const bool bFocus = Src.Direction.TryNormalized(Axis) && BestFocus(Res, Src.OriginM, Axis, FocusAxial, FocusRms);
	C.AddMetric(TEXT("focus.best_axial_distance"), FocusAxial, TEXT("m"), bFocus ? TEXT("from the source, along its axis") : TEXT("rays reaching the sensor are parallel or too few"), bFocus);
	C.AddMetric(TEXT("focus.rms_spot_at_best_focus"), FocusRms, TEXT("m"), FString(), bFocus);

	// Validation: energy accounting invariant (always) + thin-lens reference when the layout is a single lens
	// illuminated by a collimated bundle along its axis.
	const double Residual = std::fabs(Res.EnergyResidualW());
	const bool bEnergyOk = Residual <= 1e-9 * FMath::Max(Res.EmittedW, 1e-300);
	C.AddMetric(TEXT("validation.energy_residual_relative"), Res.EmittedW > 0 ? Residual / Res.EmittedW : 0.0, TEXT(""), TEXT("invariant: emitted = detected + absorbed + blocked + escaped + truncated; tolerance 1e-9"));
	bool bReferenceOk = true;
	int32 Lenses = 0;
	const FHoloComponent* Lens = nullptr;
	for (const FHoloComponent& Comp : C.Snapshot.Components)
	{
		if (Comp.bEnabled && Comp.TypeId == TEXT("lens.thin")) { ++Lenses; Lens = &Comp; }
	}
	if (Lenses == 1 && Src.Type == holo::ray::ESourceType::CollimatedBundle && bFocus)
	{
		const double LensAxial = (Lens->Transform.GetPosition() - Src.OriginM).Dot(Axis);
		const double Expected = LensAxial + Lens->GetNumber(TEXT("focal_length_m"), 0.0);
		const double Error = std::fabs(FocusAxial - Expected);
		C.AddMetric(TEXT("reference.thin_lens_focus_axial_distance"), Expected, TEXT("m"), TEXT("collimated input focuses at the back focal plane: lens position + f"));
		C.AddMetric(TEXT("reference.focus_error"), Error, TEXT("m"), TEXT("tolerance 1e-9 m (ideal thin lens)"));
		bReferenceOk = Error <= 1e-9;
	}
	C.Result.Record.ValidationState = (bEnergyOk && bReferenceOk) ? TEXT("within_tolerance") : TEXT("outside_tolerance");
	C.SetProgress(1.0, TEXT("done"));
}
