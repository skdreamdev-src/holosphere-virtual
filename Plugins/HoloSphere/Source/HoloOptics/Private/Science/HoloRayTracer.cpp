// HOLOSPHERE VIRTUAL - non-sequential CPU reference ray tracer. Engine-agnostic (ADR-010).
#include "Science/HoloRayTracer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace holo::ray
{
	namespace ray_tracer_detail
	{
		/** Golden angle pi (3 - sqrt 5) for the Vogel spiral. */
		constexpr double kGoldenAngleRad = 2.39996322972865332223155550663361385;

		/** Splitter T + R and grating efficiency sums may exceed 1 by this much (rounding); they are then renormalised. */
		constexpr double kSumSlack = 1e-12;

		/** Cancellation is polled every this many segments inside one ray tree. */
		constexpr uint64_t kCancelPollSegments = 4096;

		/** Coplanar planar elements closer than this along their axis are diagnosed. */
		constexpr double kCoincidentAxialM = 1e-6;

		/** A ray's medium index differing from an interface's declared incident index by more than this is diagnosed. */
		constexpr double kIndexMismatchTol = 1e-9;

		/** Largest sensor (pixels) accepted: 8192 x 8192. */
		constexpr int64_t kMaxSensorPixels = int64_t(8192) * int64_t(8192);

		/** Hard ceiling on interactions per ray (memory/time safety). */
		constexpr int kMaxInteractionsCeiling = 1000000;

		/** Energy identity residual tolerated before an internal-consistency warning, relative to EmittedW. */
		constexpr double kEnergyResidualRel = 1e-9;

		inline bool IsPlanar(EElementType T) { return T != EElementType::SphericalMirror; }

		inline std::string Label(const ElementSpec& E, size_t Index)
		{
			return Format("Element '%s' (#%zu, %s)", E.Id.c_str(), Index, ToString(E.Type));
		}

		inline bool InUnitRange(double V) { return std::isfinite(V) && V >= 0.0 && V <= 1.0; }

		inline uint64_t SaturatingBytes(double Bytes)
		{
			if (!(Bytes < 1.8e19)) { return std::numeric_limits<uint64_t>::max(); }
			return static_cast<uint64_t>(Bytes);
		}

		inline uint32_t EmittedRayCount(const RaySource& Source)
		{
			if (Source.Type == ESourceType::SingleRay) { return 1u; }
			return Source.RayCount > 0 ? static_cast<uint32_t>(Source.RayCount) : 0u;
		}

		void ValidateShape(const ElementSpec& E, size_t Index, ValidationReport& R)
		{
			if (E.Shape == EShape::Circle)
			{
				if (!std::isfinite(E.ApertureRadiusM) || !(E.ApertureRadiusM > 0.0))
				{
					R.Error("ray.element.aperture_radius", Format("%s: clear-aperture radius %.6g m must be finite and > 0.", Label(E, Index).c_str(), E.ApertureRadiusM));
				}
			}
			else if (!std::isfinite(E.WidthM) || !std::isfinite(E.HeightM) || !(E.WidthM > 0.0) || !(E.HeightM > 0.0))
			{
				R.Error("ray.element.width_height", Format("%s: rectangle %.6g x %.6g m must have finite sizes > 0.", Label(E, Index).c_str(), E.WidthM, E.HeightM));
			}
		}

		void ValidateElement(const ElementSpec& E, size_t Index, const OpticalSystem& System, const RaySource& Source, ValidationReport& R)
		{
			const std::string L = Label(E, Index);
			if (E.Id.empty()) { R.Error("ray.element.id_empty", Format("%s: every element needs a non-empty unique Id.", L.c_str())); }

			const Pose& P = E.Pose;
			if (!P.PositionM.IsFinite() || !P.Axis.IsFinite() || !P.Up.IsFinite())
			{
				R.Error("ray.element.non_finite", Format("%s: position, axis and up vectors must be finite.", L.c_str()));
			}
			else
			{
				Vec3 Tmp;
				if (!P.Axis.TryNormalized(Tmp))
				{
					R.Error("ray.element.axis_zero_length", Format("%s: the axis (surface normal) has zero length; give it a direction.", L.c_str()));
				}
				else
				{
					LocalFrame F;
					if (!MakeLocalFrame(P, F))
					{
						R.Error("ray.element.up_invalid", Format("%s: the up vector is zero or parallel to the axis, so the element roll is undefined. Choose an up vector perpendicular to the axis.", L.c_str()));
					}
				}
			}

			switch (E.Type)
			{
			case EElementType::ThinLens:
				ValidateShape(E, Index, R);
				if (!std::isfinite(E.FocalLengthM) || E.FocalLengthM == 0.0)
				{
					R.Error("ray.lens.focal_length", Format("%s: focal length %.6g m must be finite and non-zero (negative = diverging).", L.c_str(), E.FocalLengthM));
				}
				else
				{
					const double Extent = ElementMaxLateralExtentM(E);
					if (std::isfinite(Extent) && Extent / std::fabs(E.FocalLengthM) > 1.0)
					{
						R.Warn("ray.lens.non_paraxial", Format("%s: clear-aperture radius %.4g m exceeds |f| = %.4g m, so marginal rays are bent by more than 45 deg. "
							"The ideal thin-lens model still images perfectly, which no real lens does; treat the result as idealised or reduce the aperture.",
							L.c_str(), Extent, std::fabs(E.FocalLengthM)));
					}
				}
				break;
			case EElementType::PlaneMirror:
			case EElementType::SphericalMirror:
				ValidateShape(E, Index, R);
				if (!InUnitRange(E.Reflectivity))
				{
					R.Error("ray.mirror.reflectivity_range", Format("%s: reflectivity %.6g must lie in [0, 1].", L.c_str(), E.Reflectivity));
				}
				if (E.Type == EElementType::SphericalMirror)
				{
					if (!std::isfinite(E.CurvatureRadiusM) || E.CurvatureRadiusM == 0.0)
					{
						R.Error("ray.mirror.curvature_radius", Format("%s: radius of curvature %.6g m must be finite and non-zero; use a PlaneMirror for a flat mirror.", L.c_str(), E.CurvatureRadiusM));
					}
					else
					{
						const double Extent = ElementMaxLateralExtentM(E);
						if (std::isfinite(Extent) && !(Extent < std::fabs(E.CurvatureRadiusM)))
						{
							R.Error("ray.mirror.aperture_exceeds_radius", Format("%s: clear-aperture extent %.6g m must be smaller than |R| = %.6g m (a cap larger than a hemisphere is not supported).",
								L.c_str(), Extent, std::fabs(E.CurvatureRadiusM)));
						}
					}
				}
				break;
			case EElementType::CircularAperture:
			case EElementType::RectangularAperture:
			{
				double OpeningHalf = 0.0;
				if (E.Type == EElementType::CircularAperture)
				{
					if (!std::isfinite(E.ApertureRadiusM) || !(E.ApertureRadiusM > 0.0))
					{
						R.Error("ray.element.aperture_radius", Format("%s: opening radius %.6g m must be finite and > 0.", L.c_str(), E.ApertureRadiusM));
					}
					OpeningHalf = E.ApertureRadiusM;
				}
				else
				{
					if (!std::isfinite(E.WidthM) || !std::isfinite(E.HeightM) || !(E.WidthM > 0.0) || !(E.HeightM > 0.0))
					{
						R.Error("ray.element.width_height", Format("%s: opening %.6g x %.6g m must have finite sizes > 0.", L.c_str(), E.WidthM, E.HeightM));
					}
					OpeningHalf = 0.5 * std::max(E.WidthM, E.HeightM);
				}
				if (!std::isfinite(E.ScreenHalfSizeM) || E.ScreenHalfSizeM < 0.0)
				{
					R.Error("ray.aperture.screen_size", Format("%s: screen half-size %.6g m must be finite and >= 0 (0 = unbounded screen).", L.c_str(), E.ScreenHalfSizeM));
				}
				else if (E.ScreenHalfSizeM > 0.0 && E.ScreenHalfSizeM < OpeningHalf)
				{
					R.Error("ray.aperture.screen_size", Format("%s: screen half-size %.6g m is smaller than the opening (%.6g m); enlarge the screen or set 0 for an unbounded screen.",
						L.c_str(), E.ScreenHalfSizeM, OpeningHalf));
				}
				break;
			}
			case EElementType::BeamSplitter:
				ValidateShape(E, Index, R);
				if (!InUnitRange(E.Transmission) || !InUnitRange(E.Reflection))
				{
					R.Error("ray.splitter.coefficient_range", Format("%s: transmission %.6g and reflection %.6g must each lie in [0, 1].", L.c_str(), E.Transmission, E.Reflection));
				}
				else if (E.Transmission + E.Reflection > 1.0 + kSumSlack)
				{
					R.Error("ray.splitter.energy", Format("%s: transmission + reflection = %.9g exceeds 1, which would create energy. Reduce T or R (absorption = 1 - T - R).",
						L.c_str(), E.Transmission + E.Reflection));
				}
				break;
			case EElementType::Grating:
			{
				ValidateShape(E, Index, R);
				if (!std::isfinite(E.GratingPeriodM) || !(E.GratingPeriodM > 0.0))
				{
					R.Error("ray.grating.period", Format("%s: grating period %.6g m must be finite and > 0.", L.c_str(), E.GratingPeriodM));
				}
				if (E.Orders.empty())
				{
					R.Error("ray.grating.orders_empty", Format("%s: list at least one diffraction order (e.g. -1, 0, 1).", L.c_str()));
				}
				for (size_t A = 0; A < E.Orders.size(); ++A)
				{
					for (size_t B = A + 1; B < E.Orders.size(); ++B)
					{
						if (E.Orders[A] == E.Orders[B])
						{
							R.Error("ray.grating.order_duplicate", Format("%s: order %d is listed twice; each order may appear once.", L.c_str(), E.Orders[A]));
						}
					}
				}
				if (!E.OrderEfficiencies.empty())
				{
					if (E.OrderEfficiencies.size() != E.Orders.size())
					{
						R.Error("ray.grating.efficiency_count", Format("%s: %zu efficiencies given for %zu orders; give one per order or none (equal split).",
							L.c_str(), E.OrderEfficiencies.size(), E.Orders.size()));
					}
					double Sum = 0.0;
					bool bRangeOk = true;
					for (const double Eff : E.OrderEfficiencies) { bRangeOk = bRangeOk && InUnitRange(Eff); Sum += Eff; }
					if (!bRangeOk)
					{
						R.Error("ray.grating.efficiency_range", Format("%s: every order efficiency must lie in [0, 1].", L.c_str()));
					}
					else if (Sum > 1.0 + kSumSlack)
					{
						R.Error("ray.grating.efficiency_sum", Format("%s: order efficiencies sum to %.9g > 1, which would create energy.", L.c_str(), Sum));
					}
				}
				const double N = System.MediumIndex;
				const double Lambda = Source.WavelengthM;
				if (std::isfinite(E.GratingPeriodM) && E.GratingPeriodM > 0.0 && std::isfinite(N) && N > 0.0 && std::isfinite(Lambda) && Lambda > 0.0)
				{
					bool bHasDiffracted = false;
					for (const int M : E.Orders) { bHasDiffracted = bHasDiffracted || (M != 0); }
					// |d'_y| = |d_y + m lambda/(n Lambda)| < 1 needs |m| lambda/(n Lambda) < 2 for some incidence; m = +-1 is the easiest.
					const double Ratio = Lambda / (N * E.GratingPeriodM);
					if (bHasDiffracted && Ratio >= 2.0)
					{
						R.Warn("ray.grating.no_diffracted_orders", Format("%s: lambda/(n Lambda) = %.4g >= 2, so no order m != 0 can propagate at any incidence and only order 0 "
							"will be traced. Use a period above %.4g m.", L.c_str(), Ratio, Lambda / (2.0 * N)));
					}
				}
				break;
			}
			case EElementType::Sensor:
				if (E.PixelsX <= 0 || E.PixelsY <= 0)
				{
					R.Error("ray.sensor.pixels", Format("%s: sensor needs at least 1 x 1 pixels (got %d x %d).", L.c_str(), E.PixelsX, E.PixelsY));
				}
				else if (int64_t(E.PixelsX) * int64_t(E.PixelsY) > kMaxSensorPixels)
				{
					R.Error("ray.sensor.too_many_pixels", Format("%s: %d x %d pixels exceeds the 8192 x 8192 limit.", L.c_str(), E.PixelsX, E.PixelsY));
				}
				if (!std::isfinite(E.PixelPitchM) || !(E.PixelPitchM > 0.0))
				{
					R.Error("ray.sensor.pixel_pitch", Format("%s: pixel pitch %.6g m must be finite and > 0.", L.c_str(), E.PixelPitchM));
				}
				break;
			case EElementType::RefractiveInterface:
				ValidateShape(E, Index, R);
				if (!std::isfinite(E.IndexBefore) || !std::isfinite(E.IndexAfter) || !(E.IndexBefore > 0.0) || !(E.IndexAfter > 0.0))
				{
					R.Error("ray.interface.index", Format("%s: refractive indices %.6g | %.6g must be finite and > 0.", L.c_str(), E.IndexBefore, E.IndexAfter));
				}
				else if (E.IndexBefore < 1.0 || E.IndexAfter < 1.0)
				{
					R.Warn("ray.interface.index_below_one", Format("%s: an index below 1 (%.6g | %.6g) is unusual for passive dielectrics; check the values.", L.c_str(), E.IndexBefore, E.IndexAfter));
				}
				break;
			case EElementType::Block:
				ValidateShape(E, Index, R);
				break;
			}
		}
	}


	SolverInfo GetRayTracerInfo()
	{
		SolverInfo I;
		I.Id = "ray.nonsequential_cpu";
		I.Version = "1.0.0";
		I.Domain = "geometric (ray) optics, non-sequential, monochromatic, piecewise-uniform isotropic media";
		I.Precision = "float64_cpu_reference";
		I.MaxSamplesPerAxis = 8192; // largest sensor axis (pixels)
		I.Assumptions = {
			"Geometric optics: wavelength much smaller than every aperture and feature; rays are straight lines in uniform isotropic, non-dispersive, non-absorbing media.",
			"Power is carried as incoherent ray weights (no interference); optical path length is bookkept as sum of n * L along each ray.",
			"Ideal thin lens: perfect (aberration-free) imaging, outgoing direction d/|d.a| - h/f; zero thickness, lossless.",
			"Refractive interfaces: Snell's law with unpolarised Fresnel power split R = (Rs + Rp)/2, T = 1 - R; polarisation is not tracked between interfaces.",
			"Beam splitter: zero-thickness plate with angle- and polarisation-independent T and R; absorption = 1 - T - R; no lateral beam shift.",
			"Grating: thin transmission grating, grooves along local Z; order directions from the grating equation; idealised efficiency (equal split among propagating orders unless efficiencies are given); evanescent orders' power is counted as absorbed.",
			"Mirrors: one-sided, angle-independent reflectivity; spherical mirror uses exact ray-sphere intersection (spherical aberration included).",
			"Apertures: infinitely thin, perfectly opaque screens; no edge diffraction.",
			"Sensor: ideal one-sided detector integrating ray power per pixel; no quantum efficiency, noise or crosstalk.",
			"Sources: deterministic sampling (Vogel spiral or fan), equal power per ray; no randomness."
		};
		I.Limitations = {
			"No diffraction except grating order directions: focal spots are geometric (use the wave-optics solver for diffraction-limited spots).",
			"No polarisation tracking, coatings, multilayers, dispersion, bulk absorption or scattering.",
			"OPL through an ideal ThinLens excludes the lens's own phase (it has no physical thickness), so equal-OPL focusing is not represented.",
			"Thick lenses, aspheres, reflective gratings and GRIN media are not modelled.",
			"Elements coplanar within ~1 nm cannot both interact with a ray at the same point.",
			"MaxInteractionsPerRay, MaxTotalRays, MinRelativePower and MaxPathLengthM truncate power; truncated power is reported as TruncatedW."
		};
		return I;
	}

	ResourceEstimate EstimateResources(const OpticalSystem& System, const RaySource& Source, const TraceSettings& Settings)
	{
		ResourceEstimate Est;
		const double Emitted = static_cast<double>(ray_tracer_detail::EmittedRayCount(Source));
		bool bBranching = false, bFolding = false;
		size_t MaxIdLen = 0;
		double ImageBytes = 0.0;
		for (const ElementSpec& E : System.Elements)
		{
			MaxIdLen = std::max(MaxIdLen, E.Id.size());
			switch (E.Type)
			{
			case EElementType::BeamSplitter:
			case EElementType::RefractiveInterface:
				bBranching = true;
				bFolding = true;
				break;
			case EElementType::Grating:
				bBranching = bBranching || E.Orders.size() > 1;
				break;
			case EElementType::PlaneMirror:
			case EElementType::SphericalMirror:
				bFolding = true;
				break;
			case EElementType::Sensor:
				ImageBytes += static_cast<double>(std::max(0, E.PixelsX)) * static_cast<double>(std::max(0, E.PixelsY)) * static_cast<double>(sizeof(double)) + static_cast<double>(sizeof(SensorImage));
				break;
			default:
				break;
			}
		}
		const double MaxRays = static_cast<double>(std::max(1, Settings.MaxTotalRays));
		const double RayBound = bBranching ? std::max(Emitted, MaxRays) : Emitted;
		const double MaxInter = static_cast<double>(std::max(0, Settings.MaxInteractionsPerRay));
		const double InterBound = bFolding ? MaxInter : std::min(MaxInter, static_cast<double>(System.Elements.size()));
		const double IdHeap = MaxIdLen > 15 ? static_cast<double>(MaxIdLen + 1) : 0.0; // beyond the small-string buffer
		const double SegmentBytes = Settings.bRecordSegments ? RayBound * (InterBound + 1.0) * (static_cast<double>(sizeof(RaySegment)) + IdHeap) : 0.0;
		const double HitBytes = RayBound * (static_cast<double>(sizeof(SensorHit)) + IdHeap);
		const double WorkBytes = Emitted * static_cast<double>(sizeof(SourceRay)) + RayBound * 128.0; // primary list + DFS stack
		Est.PeakBytes = ray_tracer_detail::SaturatingBytes(SegmentBytes + HitBytes + ImageBytes + WorkBytes);
		Est.ApproxFlops = RayBound * (InterBound + 1.0) * (static_cast<double>(System.Elements.size()) + 1.0) * 60.0;
		Est.bWithinLimits = Est.PeakBytes <= Settings.MaxMemoryBytes;
		Est.Note = Format("Upper bound: %.0f rays x %.0f segments/ray (%s), %.3g MB images; limit %.3g MB.",
			RayBound, InterBound + 1.0, Settings.bRecordSegments ? "segments recorded" : "segments not recorded",
			ImageBytes / 1e6, static_cast<double>(Settings.MaxMemoryBytes) / 1e6);
		return Est;
	}

	bool GenerateSourceRays(const RaySource& Source, std::vector<SourceRay>& OutRays)
	{
		OutRays.clear();
		LocalFrame F;
		if (!MakeLocalFrame(Pose{ Source.OriginM, Source.Direction, Source.Up }, F)) { return false; }
		const uint32_t N = ray_tracer_detail::EmittedRayCount(Source);
		OutRays.reserve(N);
		const double DN = static_cast<double>(N);
		for (uint32_t K = 0; K < N; ++K)
		{
			const double DK = static_cast<double>(K);
			SourceRay Ray;
			Ray.OriginM = Source.OriginM;
			Ray.Direction = F.X;
			if (Source.Type == ESourceType::CollimatedBundle && N > 1)
			{
				double Y = 0.0, Z = 0.0;
				if (Source.Pattern == ESourcePattern::Fan)
				{
					Z = Source.BeamRadiusM * (-1.0 + 2.0 * DK / (DN - 1.0));
				}
				else
				{
					const double R = Source.BeamRadiusM * std::sqrt((DK + 0.5) / DN);
					const double Phi = DK * ray_tracer_detail::kGoldenAngleRad;
					Y = R * std::cos(Phi);
					Z = R * std::sin(Phi);
				}
				Ray.OriginM = F.ToWorldPoint(Vec3(0.0, Y, Z));
			}
			else if (Source.Type == ESourceType::PointSource && N > 1)
			{
				Vec3 Local;
				if (Source.Pattern == ESourcePattern::Fan)
				{
					const double Theta = Source.HalfAngleRad * (-1.0 + 2.0 * DK / (DN - 1.0));
					Local = Vec3(std::cos(Theta), 0.0, std::sin(Theta));
				}
				else
				{
					const double CosMax = std::cos(Source.HalfAngleRad);
					const double CosT = 1.0 - (1.0 - CosMax) * (DK + 0.5) / DN;
					const double SinT = std::sqrt(std::max(0.0, 1.0 - CosT * CosT));
					const double Phi = DK * ray_tracer_detail::kGoldenAngleRad;
					Local = Vec3(CosT, SinT * std::cos(Phi), SinT * std::sin(Phi));
				}
				Vec3 Dir;
				if (!F.ToWorldDirection(Local).TryNormalized(Dir)) { return false; }
				Ray.Direction = Dir;
			}
			OutRays.push_back(Ray);
		}
		return true;
	}

	ValidationReport ValidateSystem(const OpticalSystem& System, const RaySource& Source, const TraceSettings& Settings)
	{
		ValidationReport R;

		// --- settings ---------------------------------------------------------------------------------------
		if (Settings.MaxInteractionsPerRay < 1 || Settings.MaxInteractionsPerRay > ray_tracer_detail::kMaxInteractionsCeiling)
		{
			R.Error("ray.settings.max_interactions", Format("MaxInteractionsPerRay = %d must lie in [1, %d].", Settings.MaxInteractionsPerRay, ray_tracer_detail::kMaxInteractionsCeiling));
		}
		if (Settings.MaxTotalRays < 1)
		{
			R.Error("ray.settings.max_total_rays", Format("MaxTotalRays = %d must be >= 1.", Settings.MaxTotalRays));
		}
		if (!std::isfinite(Settings.MinRelativePower) || Settings.MinRelativePower < 0.0 || !(Settings.MinRelativePower < 1.0))
		{
			R.Error("ray.settings.min_relative_power", Format("MinRelativePower = %.6g must lie in [0, 1).", Settings.MinRelativePower));
		}
		if (!std::isfinite(Settings.MaxPathLengthM) || !(Settings.MaxPathLengthM > 0.0))
		{
			R.Error("ray.settings.max_path_length", Format("MaxPathLengthM = %.6g m must be finite and > 0.", Settings.MaxPathLengthM));
		}
		if (Settings.MaxMemoryBytes == 0)
		{
			R.Error("ray.settings.max_memory", "MaxMemoryBytes must be > 0.");
		}

		// --- system ----------------------------------------------------------------------------------------
		if (!std::isfinite(System.MediumIndex) || !(System.MediumIndex > 0.0))
		{
			R.Error("ray.system.medium_index", Format("Medium index %.6g must be finite and > 0 (1.0 for vacuum/air).", System.MediumIndex));
		}
		else if (System.MediumIndex < 1.0)
		{
			R.Warn("ray.system.medium_index_below_one", Format("Medium index %.6g < 1 is unusual for passive media; check the value.", System.MediumIndex));
		}

		// --- source ----------------------------------------------------------------------------------------
		bool bSourceFrameOk = false;
		if (!Source.OriginM.IsFinite() || !Source.Direction.IsFinite() || !Source.Up.IsFinite())
		{
			R.Error("ray.source.non_finite", "Source origin, direction and up vectors must be finite.");
		}
		else
		{
			Vec3 Tmp;
			if (!Source.Direction.TryNormalized(Tmp))
			{
				R.Error("ray.source.direction_zero_length", "Source direction has zero length; give the source a propagation direction.");
			}
			else
			{
				LocalFrame F;
				bSourceFrameOk = MakeLocalFrame(Pose{ Source.OriginM, Source.Direction, Source.Up }, F);
				if (!bSourceFrameOk)
				{
					R.Error("ray.source.up_invalid", "Source up vector is zero or parallel to the direction; choose an up vector perpendicular to the direction.");
				}
			}
		}
		if (!std::isfinite(Source.WavelengthM) || !(Source.WavelengthM > 0.0))
		{
			R.Error("ray.source.wavelength", Format("Wavelength %.6g m must be finite and > 0 (e.g. 5.32e-7 m).", Source.WavelengthM));
		}
		if (!std::isfinite(Source.PowerW) || !(Source.PowerW > 0.0))
		{
			R.Error("ray.source.power", Format("Source power %.6g W must be finite and > 0.", Source.PowerW));
		}
		if (Source.Type == ESourceType::SingleRay)
		{
			if (Source.RayCount != 1)
			{
				R.Info("ray.source.single_ray_count", Format("SingleRay sources emit exactly one ray; RayCount = %d is ignored.", Source.RayCount));
			}
		}
		else if (Source.RayCount < 1)
		{
			R.Error("ray.source.ray_count", Format("RayCount = %d must be >= 1.", Source.RayCount));
		}
		if (Settings.MaxTotalRays >= 1 && ray_tracer_detail::EmittedRayCount(Source) > static_cast<uint32_t>(Settings.MaxTotalRays))
		{
			R.Error("ray.source.too_many_rays", Format("The source emits %u rays but MaxTotalRays = %d; reduce RayCount or raise MaxTotalRays.",
				ray_tracer_detail::EmittedRayCount(Source), Settings.MaxTotalRays));
		}
		if (Source.Type == ESourceType::CollimatedBundle && (!std::isfinite(Source.BeamRadiusM) || Source.BeamRadiusM < 0.0))
		{
			R.Error("ray.source.beam_radius", Format("Bundle radius %.6g m must be finite and >= 0.", Source.BeamRadiusM));
		}
		if (Source.Type == ESourceType::PointSource && (!std::isfinite(Source.HalfAngleRad) || Source.HalfAngleRad < 0.0 || Source.HalfAngleRad > 0.5 * kPi))
		{
			R.Error("ray.source.half_angle", Format("Cone half-angle %.6g rad must lie in [0, pi/2].", Source.HalfAngleRad));
		}

		// --- elements --------------------------------------------------------------------------------------
		std::map<std::string, size_t> FirstById;
		for (size_t I = 0; I < System.Elements.size(); ++I)
		{
			const ElementSpec& E = System.Elements[I];
			ray_tracer_detail::ValidateElement(E, I, System, Source, R);
			if (!E.Id.empty())
			{
				const auto Ins = FirstById.emplace(E.Id, I);
				if (!Ins.second)
				{
					R.Error("ray.element.id_duplicate", Format("Elements #%zu and #%zu share the Id '%s'; Ids must be unique.", Ins.first->second, I, E.Id.c_str()));
				}
			}
		}

		if (!R.Ok()) { return R; }

		// --- resources (only meaningful for otherwise valid input) -----------------------------------------
		const ResourceEstimate Est = EstimateResources(System, Source, Settings);
		if (!Est.bWithinLimits)
		{
			R.Error("ray.resources.memory", Format("Estimated peak memory %.3g MB exceeds the limit %.3g MB. %s Reduce RayCount, MaxTotalRays or MaxInteractionsPerRay, "
				"disable segment recording, or raise MaxMemoryBytes explicitly.",
				static_cast<double>(Est.PeakBytes) / 1e6, static_cast<double>(Settings.MaxMemoryBytes) / 1e6, Est.Note.c_str()));
			return R;
		}

		// --- geometry warnings -----------------------------------------------------------------------------
		std::vector<LocalFrame> Frames(System.Elements.size());
		for (size_t I = 0; I < System.Elements.size(); ++I) { MakeLocalFrame(System.Elements[I].Pose, Frames[I]); }

		for (size_t A = 0; A < System.Elements.size(); ++A)
		{
			if (!ray_tracer_detail::IsPlanar(System.Elements[A].Type)) { continue; }
			for (size_t B = A + 1; B < System.Elements.size(); ++B)
			{
				if (!ray_tracer_detail::IsPlanar(System.Elements[B].Type)) { continue; }
				const LocalFrame& FA = Frames[A];
				const LocalFrame& FB = Frames[B];
				if (std::fabs(FA.X.Dot(FB.X)) < 1.0 - 1e-12) { continue; }
				const Vec3 D = FB.OriginM - FA.OriginM;
				if (std::fabs(D.Dot(FA.X)) >= ray_tracer_detail::kCoincidentAxialM) { continue; }
				const Vec3 Lateral = D - FA.X * D.Dot(FA.X);
				if (Lateral.Length() > ElementMaxLateralExtentM(System.Elements[A]) + ElementMaxLateralExtentM(System.Elements[B])) { continue; }
				R.Warn("ray.geometry.coincident_elements", Format("Elements '%s' and '%s' are coplanar within 1 um and overlap; a ray interacts with only one of them at a point "
					"(the one listed first). Separate them along the axis by at least 1 um.", System.Elements[A].Id.c_str(), System.Elements[B].Id.c_str()));
			}
		}

		// Chief ray: first element hit and its incidence angle.
		Vec3 ChiefDir;
		if (bSourceFrameOk && Source.Direction.TryNormalized(ChiefDir))
		{
			double BestT = std::numeric_limits<double>::infinity();
			size_t Best = System.Elements.size();
			Vec3 BestP;
			for (size_t I = 0; I < System.Elements.size(); ++I)
			{
				double T = 0.0;
				Vec3 P;
				if (IntersectElement(System.Elements[I], Frames[I], Source.OriginM, ChiefDir, kSurfaceEpsilonM, T, P) && T < BestT)
				{
					BestT = T;
					Best = I;
					BestP = P;
				}
			}
			if (Best == System.Elements.size())
			{
				if (!System.Elements.empty())
				{
					R.Info("ray.source.chief_ray_misses", "The source's chief ray does not hit any element; check element positions and the source direction.");
				}
			}
			else
			{
				const ElementSpec& E = System.Elements[Best];
				double CosInc = std::fabs(ChiefDir.Dot(Frames[Best].X));
				if (E.Type == EElementType::SphericalMirror)
				{
					const Vec3 C = SphericalMirrorCentre(Frames[Best], E.CurvatureRadiusM);
					CosInc = std::fabs(ChiefDir.Dot(SphericalMirrorFrontNormal(BestP, C, E.CurvatureRadiusM)));
				}
				if (CosInc < kGrazingCos)
				{
					R.Warn("ray.geometry.grazing_incidence", Format("The chief ray meets '%s' at %.4f deg incidence (grazing). Results are ill-conditioned there; "
						"rotate the element towards the beam.", E.Id.c_str(), std::acos(std::min(1.0, CosInc)) * 180.0 / kPi));
				}
			}
		}
		return R;
	}

	namespace ray_tracer_detail
	{
		struct RayState
		{
			uint32_t Id = 0;
			uint32_t ParentId = kNoParentRay;
			Vec3 OriginM;
			Vec3 Dir;
			double PowerW = 0.0;
			double OplM = 0.0;
			double PathM = 0.0;
			double Index = 1.0;
			int Interactions = 0;
			int32_t LastElement = -1;
		};

		struct Branch
		{
			Vec3 Dir;
			double PowerW = 0.0;
			double Index = 1.0;
		};

		struct HitInfo
		{
			bool bHit = false;
			double T = 0.0;
			Vec3 PointM;
			int32_t Element = -1;
		};

		struct Interaction
		{
			std::vector<Branch> Branches;
			ETermination Terminal = ETermination::Absorbed;
			bool bTir = false;
		};

		struct LossTally
		{
			uint64_t Count = 0;
			double PowerW = 0.0;
			void Add(double P) { ++Count; PowerW += P; }
		};

		class Tracer
		{
		public:
			Tracer(const OpticalSystem& InSystem, const RaySource& InSource, const TraceSettings& InSettings, const CancellationToken* InCancel, RayTraceResult& OutResult)
				: Sys(InSystem), Src(InSource), Cfg(InSettings), CancelToken(InCancel), Res(OutResult)
			{
			}

			/** Returns false if cancelled. */
			bool Run(const ProgressFn& Progress)
			{
				const size_t NE = Sys.Elements.size();
				Frames.resize(NE);
				ImageOf.assign(NE, -1);
				IndexMismatchWarned.assign(NE, 0);
				for (size_t I = 0; I < NE; ++I)
				{
					const ElementSpec& E = Sys.Elements[I];
					MakeLocalFrame(E.Pose, Frames[I]);
					if (E.Type == EElementType::Sensor)
					{
						SensorImage Img;
						Img.SensorId = E.Id;
						Img.PixelsX = E.PixelsX;
						Img.PixelsY = E.PixelsY;
						Img.PixelPitchM = E.PixelPitchM;
						Img.PowerW.assign(static_cast<size_t>(E.PixelsX) * static_cast<size_t>(E.PixelsY), 0.0);
						ImageOf[I] = static_cast<int32_t>(Res.Images.size());
						Res.Images.push_back(std::move(Img));
					}
				}

				std::vector<SourceRay> Primaries;
				if (!GenerateSourceRays(Src, Primaries) || Primaries.empty()) { return true; } // excluded by ValidateSystem
				const uint32_t N = static_cast<uint32_t>(Primaries.size());
				Res.RaysEmitted = N;
				Res.RaysTotal = N;
				NextId = N;
				const double PrimaryPowerW = Src.PowerW / static_cast<double>(N);
				MinPowerW = Cfg.MinRelativePower * PrimaryPowerW;
				if (Cfg.bRecordSegments) { Res.Segments.reserve(std::min<size_t>(static_cast<size_t>(N) * (NE + 1), size_t(1) << 20)); }

				const uint32_t Stride = std::max<uint32_t>(1u, N / 100u);
				for (uint32_t K = 0; K < N; ++K)
				{
					if (Progress && (K % Stride) == 0) { Progress(static_cast<double>(K) / static_cast<double>(N), "trace"); }
					if (IsCancelled()) { return false; }
					RayState Root;
					Root.Id = K;
					Root.OriginM = Primaries[K].OriginM;
					Root.Dir = Primaries[K].Direction;
					Root.PowerW = PrimaryPowerW;
					Root.Index = Sys.MediumIndex;
					Res.EmittedW += PrimaryPowerW;
					if (!TraceTree(Root)) { return false; }
				}
				if (Progress) { Progress(1.0, "complete"); }
				return true;
			}

			void Finish()
			{
				AddTraceDiagnostics();
				ComputeMetrics();
			}

		private:
			bool IsCancelled() const { return CancelToken != nullptr && CancelToken->IsCancelled(); }

			bool TraceTree(const RayState& Root)
			{
				Stack.clear();
				Stack.push_back(Root);
				while (!Stack.empty())
				{
					RayState Ray = Stack.back();
					Stack.pop_back();
					for (;;)
					{
						++SegmentCount;
						if ((SegmentCount % kCancelPollSegments) == 0 && IsCancelled()) { return false; }
						if (!Step(Ray)) { break; }
					}
				}
				return true;
			}

			HitInfo FindNearest(const RayState& Ray) const
			{
				HitInfo Best;
				Best.T = std::numeric_limits<double>::infinity();
				for (size_t I = 0; I < Sys.Elements.size(); ++I)
				{
					const ElementSpec& E = Sys.Elements[I];
					// A straight ray leaving a plane cannot meet the same plane again; a sphere can be re-hit (far root).
					if (static_cast<int32_t>(I) == Ray.LastElement && IsPlanar(E.Type)) { continue; }
					double T = 0.0;
					Vec3 P;
					if (!IntersectElement(E, Frames[I], Ray.OriginM, Ray.Dir, kSurfaceEpsilonM, T, P)) { continue; }
					if (T < Best.T)
					{
						Best.bHit = true;
						Best.T = T;
						Best.PointM = P;
						Best.Element = static_cast<int32_t>(I);
					}
				}
				return Best;
			}

			void Emit(const RaySegment& Seg)
			{
				if (Cfg.bRecordSegments) { Res.Segments.push_back(Seg); }
			}

			/** Advances one segment. Returns true if the same ray continues (Ray updated), false if it ended or split. */
			bool Step(RayState& Ray)
			{
				const HitInfo H = FindNearest(Ray);
				const double Remaining = Cfg.MaxPathLengthM - Ray.PathM;

				RaySegment Seg;
				Seg.RayId = Ray.Id;
				Seg.ParentRayId = Ray.ParentId;
				Seg.StartM = Ray.OriginM;
				Seg.PowerW = Ray.PowerW;
				Seg.OplStartM = Ray.OplM;
				Seg.WavelengthM = Src.WavelengthM;
				Seg.MediumIndex = Ray.Index;

				if (!H.bHit || H.T > Remaining)
				{
					const double L = std::max(0.0, Remaining);
					Seg.EndM = Ray.OriginM + Ray.Dir * L;
					Seg.OplEndM = Ray.OplM + Ray.Index * L;
					if (!H.bHit)
					{
						Seg.EndReason = ETermination::Escaped;
						Res.EscapedW += Ray.PowerW;
					}
					else
					{
						Seg.EndReason = ETermination::MaxPathLength;
						Res.TruncatedW += Ray.PowerW;
						MaxPathLoss.Add(Ray.PowerW);
					}
					Emit(Seg);
					return false;
				}

				const ElementSpec& E = Sys.Elements[static_cast<size_t>(H.Element)];
				Seg.EndM = H.PointM;
				Seg.OplEndM = Ray.OplM + Ray.Index * H.T;
				Seg.HitElementIndex = H.Element;
				if (Cfg.bRecordSegments) { Seg.HitElementId = E.Id; }

				if (Ray.Interactions >= Cfg.MaxInteractionsPerRay)
				{
					Seg.EndReason = ETermination::MaxInteractions;
					Res.TruncatedW += Ray.PowerW;
					MaxInteractionLoss.Add(Ray.PowerW);
					Emit(Seg);
					return false;
				}

				Interact(Ray, H, Seg.OplEndM);

				Survivors.clear();
				bool bCulled = false;
				for (const Branch& B : Out.Branches)
				{
					if (!(B.PowerW > 0.0)) { continue; }
					if (B.PowerW < MinPowerW)
					{
						Res.TruncatedW += B.PowerW;
						MinPowerLoss.Add(B.PowerW);
						bCulled = true;
						continue;
					}
					Survivors.push_back(B);
				}

				if (Survivors.empty())
				{
					Seg.EndReason = bCulled ? ETermination::BelowMinPower : Out.Terminal;
					Emit(Seg);
					return false;
				}

				const double NewOpl = Seg.OplEndM;
				const double NewPath = Ray.PathM + H.T;
				const int NewInteractions = Ray.Interactions + 1;

				if (Survivors.size() == 1)
				{
					Seg.EndReason = Out.bTir ? ETermination::TotalInternalReflection : ETermination::ContinueAtElement;
					Emit(Seg);
					Ray.OriginM = H.PointM;
					Ray.Dir = Survivors[0].Dir;
					Ray.PowerW = Survivors[0].PowerW;
					Ray.Index = Survivors[0].Index;
					Ray.OplM = NewOpl;
					Ray.PathM = NewPath;
					Ray.Interactions = NewInteractions;
					Ray.LastElement = H.Element;
					return true;
				}

				// Split: every surviving branch becomes a child ray with a new RayId.
				Children.clear();
				for (const Branch& B : Survivors)
				{
					if (Res.RaysTotal >= static_cast<uint32_t>(Cfg.MaxTotalRays))
					{
						Res.TruncatedW += B.PowerW;
						MaxRaysLoss.Add(B.PowerW);
						continue;
					}
					RayState Child;
					Child.Id = NextId++;
					Child.ParentId = Ray.Id;
					Child.OriginM = H.PointM;
					Child.Dir = B.Dir;
					Child.PowerW = B.PowerW;
					Child.OplM = NewOpl;
					Child.PathM = NewPath;
					Child.Index = B.Index;
					Child.Interactions = NewInteractions;
					Child.LastElement = H.Element;
					++Res.RaysTotal;
					Children.push_back(Child);
				}
				Seg.EndReason = Children.empty() ? ETermination::MaxTotalRays : ETermination::ContinueAtElement;
				Emit(Seg);
				for (auto It = Children.rbegin(); It != Children.rend(); ++It) { Stack.push_back(*It); }
				return false;
			}

			/** Fills Out with outgoing branches and tallies detected/absorbed/blocked power. */
			void Interact(const RayState& Ray, const HitInfo& H, double OplAtHitM)
			{
				const size_t EI = static_cast<size_t>(H.Element);
				const ElementSpec& E = Sys.Elements[EI];
				const LocalFrame& F = Frames[EI];
				const Vec3& D = Ray.Dir;
				const double P = Ray.PowerW;
				const double DA = D.Dot(F.X);
				double CosInc = std::fabs(DA);

				Out.Branches.clear();
				Out.Terminal = ETermination::Absorbed;
				Out.bTir = false;

				switch (E.Type)
				{
				case EElementType::ThinLens:
					Out.Branches.push_back({ ThinLensDeflect(D, F.X, H.PointM - F.OriginM, E.FocalLengthM), P, Ray.Index });
					break;

				case EElementType::PlaneMirror:
					if (DA > 0.0)
					{
						const double Pr = P * E.Reflectivity;
						Res.AbsorbedW += P - Pr;
						Out.Branches.push_back({ Normalised(Reflect(D, F.X)), Pr, Ray.Index });
					}
					else
					{
						Res.AbsorbedW += P;
						MirrorBackLoss.Add(P);
					}
					break;

				case EElementType::SphericalMirror:
				{
					const Vec3 C = SphericalMirrorCentre(F, E.CurvatureRadiusM);
					const Vec3 Nf = SphericalMirrorFrontNormal(H.PointM, C, E.CurvatureRadiusM);
					const double DN = D.Dot(Nf);
					CosInc = std::fabs(DN);
					if (DN < 0.0)
					{
						const double Pr = P * E.Reflectivity;
						Res.AbsorbedW += P - Pr;
						Out.Branches.push_back({ Normalised(Reflect(D, Nf)), Pr, Ray.Index });
					}
					else
					{
						Res.AbsorbedW += P;
						MirrorBackLoss.Add(P);
					}
					break;
				}

				case EElementType::CircularAperture:
				case EElementType::RectangularAperture:
				{
					const Vec3 Rel = H.PointM - F.OriginM;
					if (IsInsideApertureOpening(E, Rel.Dot(F.Y), Rel.Dot(F.Z)))
					{
						Out.Branches.push_back({ D, P, Ray.Index });
					}
					else
					{
						Res.BlockedW += P;
						Out.Terminal = ETermination::BlockedByAperture;
					}
					break;
				}

				case EElementType::BeamSplitter:
				{
					double T = E.Transmission, Rf = E.Reflection;
					const double Sum = T + Rf;
					if (Sum > 1.0) { T /= Sum; Rf /= Sum; }
					const double Pt = P * T;
					const double Pr = P * Rf;
					Res.AbsorbedW += P - Pt - Pr;
					Out.Branches.push_back({ D, Pt, Ray.Index });
					Out.Branches.push_back({ Normalised(Reflect(D, F.X)), Pr, Ray.Index });
					break;
				}

				case EElementType::Grating:
				{
					GratingDirs.clear();
					GratingOrderSlot.clear();
					for (size_t K = 0; K < E.Orders.size(); ++K)
					{
						Vec3 Dir;
						if (GratingOrderDirection(D, F, E.GratingPeriodM, Src.WavelengthM, Ray.Index, E.Orders[K], Dir))
						{
							GratingDirs.push_back(Dir);
							GratingOrderSlot.push_back(K);
						}
						else
						{
							++EvanescentOrders;
						}
					}
					double Assigned = 0.0;
					if (E.OrderEfficiencies.empty())
					{
						if (!GratingDirs.empty())
						{
							const double Each = P / static_cast<double>(GratingDirs.size());
							for (const Vec3& Dir : GratingDirs) { Out.Branches.push_back({ Dir, Each, Ray.Index }); Assigned += Each; }
						}
					}
					else
					{
						double Sum = 0.0;
						for (const double Eff : E.OrderEfficiencies) { Sum += Eff; }
						const double Scale = Sum > 1.0 ? 1.0 / Sum : 1.0;
						for (size_t J = 0; J < GratingDirs.size(); ++J)
						{
							const double Pk = P * E.OrderEfficiencies[GratingOrderSlot[J]] * Scale;
							Out.Branches.push_back({ GratingDirs[J], Pk, Ray.Index });
							Assigned += Pk;
						}
					}
					Res.AbsorbedW += P - Assigned; // non-diffracted efficiency and evanescent orders
					break;
				}

				case EElementType::Sensor:
					if (DA > 0.0)
					{
						const Vec3 Rel = H.PointM - F.OriginM;
						const double U = Rel.Dot(F.Y);
						const double V = Rel.Dot(F.Z);
						int Col = 0, Row = 0;
						if (!SensorPixelIndex(E, U, V, Col, Row))
						{
							// Cannot happen: IntersectElement accepted the hit with the same test. Clamp defensively.
							Col = std::clamp(Col, 0, E.PixelsX - 1);
							Row = std::clamp(Row, 0, E.PixelsY - 1);
						}
						SensorImage& Img = Res.Images[static_cast<size_t>(ImageOf[EI])];
						Img.PowerW[static_cast<size_t>(Row) * static_cast<size_t>(Img.PixelsX) + static_cast<size_t>(Col)] += P;
						SensorHit Hit;
						Hit.SensorId = E.Id;
						Hit.SensorIndex = H.Element;
						Hit.U_M = U;
						Hit.V_M = V;
						Hit.PowerW = P;
						Hit.OplM = OplAtHitM;
						Hit.RayId = Ray.Id;
						Hit.DirectionWorld = D;
						Hit.PixelX = Col;
						Hit.PixelY = Row;
						Res.Hits.push_back(std::move(Hit));
						Res.DetectedW += P;
						Out.Terminal = ETermination::DetectedBySensor;
					}
					else
					{
						Res.AbsorbedW += P;
						SensorBackLoss.Add(P);
					}
					break;

				case EElementType::RefractiveInterface:
				{
					const double N1 = DA > 0.0 ? E.IndexBefore : E.IndexAfter;
					const double N2 = DA > 0.0 ? E.IndexAfter : E.IndexBefore;
					if (std::fabs(Ray.Index - N1) > kIndexMismatchTol && !IndexMismatchWarned[EI])
					{
						IndexMismatchWarned[EI] = 1;
						Res.Diagnostics.Warn("ray.trace.index_mismatch", Format("A ray in a medium of index %.6g reached '%s' on the side declared as index %.6g. "
							"The element's declared indices were used. Make adjacent interfaces and the system medium index consistent.",
							Ray.Index, E.Id.c_str(), N1));
					}
					const FresnelResult Fr = FresnelCoefficients(N1, N2, CosInc);
					const Vec3 RDir = Normalised(Reflect(D, F.X));
					Vec3 TDir;
					const bool bRefracts = !Fr.bTotalInternalReflection && Refract(D, F.X, N1, N2, TDir);
					if (!bRefracts)
					{
						Out.Branches.push_back({ RDir, P, N1 });
						Out.bTir = true;
					}
					else
					{
						const double Pr = P * Fr.R;
						Out.Branches.push_back({ TDir, P - Pr, N2 });
						Out.Branches.push_back({ RDir, Pr, N1 });
					}
					break;
				}

				case EElementType::Block:
					Res.AbsorbedW += P;
					break;
				}

				if (CosInc < kGrazingCos) { ++GrazingHits; }
			}

			static Vec3 Normalised(const Vec3& V)
			{
				Vec3 U;
				return V.TryNormalized(U) ? U : V;
			}

			void AddTraceDiagnostics()
			{
				ValidationReport& D = Res.Diagnostics;
				if (GrazingHits > 0)
				{
					D.Warn("ray.trace.grazing_incidence", Format("%llu ray hits had incidence beyond 89.94 deg; Fresnel, splitter and thin-lens results are ill-conditioned there. "
						"Rotate the elements so the beam meets them closer to normal incidence.", static_cast<unsigned long long>(GrazingHits)));
				}
				if (MirrorBackLoss.Count > 0)
				{
					D.Warn("ray.trace.mirror_back_side", Format("%llu rays (%.6g W) hit the back of a mirror and were absorbed. Mirrors reflect light travelling along +Axis "
						"(direction . axis > 0); flip the mirror axis if this is unintended.", static_cast<unsigned long long>(MirrorBackLoss.Count), MirrorBackLoss.PowerW));
				}
				if (SensorBackLoss.Count > 0)
				{
					D.Warn("ray.trace.sensor_back_side", Format("%llu rays (%.6g W) hit the back of a sensor and were absorbed, not detected. Sensors detect light travelling "
						"along +Axis; flip the sensor axis if this is unintended.", static_cast<unsigned long long>(SensorBackLoss.Count), SensorBackLoss.PowerW));
				}
				if (EvanescentOrders > 0)
				{
					D.Warn("ray.trace.evanescent_order", Format("%llu requested grating orders were evanescent (|sin theta| >= 1) and were not traced; with equal-split efficiency "
						"their share went to the propagating orders, with explicit efficiencies it was counted as absorbed.", static_cast<unsigned long long>(EvanescentOrders)));
				}
				if (MaxInteractionLoss.Count > 0)
				{
					D.Warn("ray.trace.max_interactions", Format("%llu rays (%.6g W) were stopped after MaxInteractionsPerRay = %d and counted as truncated. Raise the limit if the light "
						"path is legitimately long (e.g. a resonator).", static_cast<unsigned long long>(MaxInteractionLoss.Count), MaxInteractionLoss.PowerW, Cfg.MaxInteractionsPerRay));
				}
				if (MaxPathLoss.Count > 0)
				{
					D.Warn("ray.trace.max_path_length", Format("%llu rays (%.6g W) would reach their next element beyond MaxPathLengthM = %.6g m and were truncated. Raise the limit "
						"for large layouts.", static_cast<unsigned long long>(MaxPathLoss.Count), MaxPathLoss.PowerW, Cfg.MaxPathLengthM));
				}
				if (MaxRaysLoss.Count > 0)
				{
					D.Warn("ray.trace.max_total_rays", Format("%llu child rays (%.6g W) could not be created because MaxTotalRays = %d was reached; their power is truncated. "
						"Raise MaxTotalRays or MinRelativePower.", static_cast<unsigned long long>(MaxRaysLoss.Count), MaxRaysLoss.PowerW, Cfg.MaxTotalRays));
				}
				if (MinPowerLoss.Count > 0)
				{
					D.Info("ray.trace.below_min_power", Format("%llu rays carrying %.6g W in total were culled below MinRelativePower = %.3g.",
						static_cast<unsigned long long>(MinPowerLoss.Count), MinPowerLoss.PowerW, Cfg.MinRelativePower));
				}
				const double Residual = Res.EnergyResidualW();
				if (std::fabs(Residual) > kEnergyResidualRel * Res.EmittedW)
				{
					D.Warn("ray.trace.energy_balance", Format("Internal consistency: energy identity residual %.6g W (emitted %.6g W). Please report this.", Residual, Res.EmittedW));
				}
			}

			void ComputeMetrics()
			{
				std::vector<Metric>& M = Res.Metrics;
				for (size_t I = 0; I < Sys.Elements.size(); ++I)
				{
					const ElementSpec& E = Sys.Elements[I];
					if (E.Type != EElementType::Sensor) { continue; }
					double Sum = 0.0, SumU = 0.0, SumV = 0.0;
					uint64_t Count = 0;
					for (const SensorHit& Hit : Res.Hits)
					{
						if (Hit.SensorIndex != static_cast<int32_t>(I)) { continue; }
						Sum += Hit.PowerW;
						SumU += Hit.PowerW * Hit.U_M;
						SumV += Hit.PowerW * Hit.V_M;
						++Count;
					}
					const bool bDefined = Sum > 0.0;
					const double Cu = bDefined ? SumU / Sum : 0.0;
					const double Cv = bDefined ? SumV / Sum : 0.0;
					double SumR2 = 0.0;
					if (bDefined)
					{
						for (const SensorHit& Hit : Res.Hits)
						{
							if (Hit.SensorIndex != static_cast<int32_t>(I)) { continue; }
							const double Du = Hit.U_M - Cu;
							const double Dv = Hit.V_M - Cv;
							SumR2 += Hit.PowerW * (Du * Du + Dv * Dv);
						}
					}
					const char* NoHits = bDefined ? "" : "undefined: no power detected";
					M.push_back({ E.Id + ".detected_power", Sum, true, "W", "" });
					M.push_back({ E.Id + ".hit_count", static_cast<double>(Count), true, "rays", "" });
					M.push_back({ E.Id + ".centroid_u", Cu, bDefined, "m", NoHits });
					M.push_back({ E.Id + ".centroid_v", Cv, bDefined, "m", NoHits });
					M.push_back({ E.Id + ".rms_spot_radius", bDefined ? std::sqrt(SumR2 / Sum) : 0.0, bDefined, "m",
						bDefined ? "power-weighted RMS distance from the centroid (geometric, no diffraction)" : NoHits });
				}
				M.push_back({ "trace.rays_emitted", static_cast<double>(Res.RaysEmitted), true, "rays", "" });
				M.push_back({ "trace.rays_total", static_cast<double>(Res.RaysTotal), true, "rays", "primary + child rays" });
				M.push_back({ "trace.segments", static_cast<double>(SegmentCount), true, "segments", "" });
				M.push_back({ "trace.energy_residual", Res.EnergyResidualW(), true, "W", "EmittedW - (Detected + Absorbed + Blocked + Escaped + Truncated)" });
			}

			const OpticalSystem& Sys;
			const RaySource& Src;
			const TraceSettings& Cfg;
			const CancellationToken* CancelToken;
			RayTraceResult& Res;

			std::vector<LocalFrame> Frames;
			std::vector<int32_t> ImageOf;
			std::vector<uint8_t> IndexMismatchWarned;
			std::vector<RayState> Stack;
			std::vector<RayState> Children;
			std::vector<Branch> Survivors;
			std::vector<Vec3> GratingDirs;
			std::vector<size_t> GratingOrderSlot;
			Interaction Out;
			uint32_t NextId = 0;
			double MinPowerW = 0.0;
			uint64_t SegmentCount = 0;
			uint64_t GrazingHits = 0;
			uint64_t EvanescentOrders = 0;
			LossTally MirrorBackLoss, SensorBackLoss, MaxInteractionLoss, MaxPathLoss, MaxRaysLoss, MinPowerLoss;
		};
	}

	RayTraceResult TraceRays(const OpticalSystem& System, const RaySource& Source, const TraceSettings& Settings,
		const CancellationToken* Cancel, const ProgressFn& Progress)
	{
		RayTraceResult Result;
		Result.Info = GetRayTracerInfo();
		Result.Diagnostics = ValidateSystem(System, Source, Settings);
		if (Result.Diagnostics.HasErrors())
		{
			Result.Status = ESolverStatus::Failed;
			return Result;
		}
		if (Cancel != nullptr && Cancel->IsCancelled())
		{
			Result.Status = ESolverStatus::Cancelled;
			Result.Diagnostics.Info("ray.trace.cancelled", "The trace was cancelled before it started; no results were produced.");
			return Result;
		}

		Result.Status = ESolverStatus::Running;
		ray_tracer_detail::Tracer T(System, Source, Settings, Cancel, Result);
		if (!T.Run(Progress))
		{
			Result.Status = ESolverStatus::Cancelled;
			Result.Segments.clear();
			Result.Hits.clear();
			Result.Images.clear();
			Result.Metrics.clear();
			Result.EmittedW = Result.DetectedW = Result.AbsorbedW = Result.BlockedW = Result.EscapedW = Result.TruncatedW = 0.0;
			Result.RaysEmitted = Result.RaysTotal = 0;
			Result.Diagnostics.Info("ray.trace.cancelled", "The trace was cancelled; partial results were discarded.");
			return Result;
		}
		T.Finish();
		Result.Status = ESolverStatus::Completed;
		return Result;
	}
}
