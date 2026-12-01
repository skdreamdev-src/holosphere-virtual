// System-level tests of the non-sequential CPU ray tracer (HoloOptics, holo::ray::TraceRays).
// Each test states its analytical reference or invariant and justifies its tolerance (VALIDATION_TEST_PLAN).
// Default numerical tolerance: positions are O(0.1-1 m) and accumulate a few double roundings per interaction,
// i.e. ~1e-16 m; 1e-12 m (or 1e-12 relative for powers) is a wide margin that still rejects any modelling error.
#include "Science/HoloTest.h"

#include "Science/HoloRayTracer.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

namespace hray = holo::ray;

namespace holo::optics_trace_test_detail
{
	inline double Deg(double D) { return D * holo::kPi / 180.0; }

	inline hray::ElementSpec Element(const char* Id, hray::EElementType Type, const holo::Vec3& Pos,
		const holo::Vec3& Axis = holo::Vec3(1, 0, 0), const holo::Vec3& Up = holo::Vec3(0, 0, 1))
	{
		hray::ElementSpec E;
		E.Id = Id;
		E.Type = Type;
		E.Pose.PositionM = Pos;
		E.Pose.Axis = Axis;
		E.Pose.Up = Up;
		E.Reflectivity = 1.0;
		return E;
	}

	inline hray::ElementSpec Lens(const char* Id, const holo::Vec3& Pos, double F, double Radius = 0.0127)
	{
		hray::ElementSpec E = Element(Id, hray::EElementType::ThinLens, Pos);
		E.FocalLengthM = F;
		E.ApertureRadiusM = Radius;
		return E;
	}

	inline hray::ElementSpec Sensor(const char* Id, const holo::Vec3& Pos, int Pixels, double Pitch,
		const holo::Vec3& Axis = holo::Vec3(1, 0, 0), const holo::Vec3& Up = holo::Vec3(0, 0, 1))
	{
		hray::ElementSpec E = Element(Id, hray::EElementType::Sensor, Pos, Axis, Up);
		E.PixelsX = Pixels;
		E.PixelsY = Pixels;
		E.PixelPitchM = Pitch;
		return E;
	}

	inline hray::RaySource SingleRay(const holo::Vec3& Origin, const holo::Vec3& Dir, double Power = 1e-3)
	{
		hray::RaySource S;
		S.Type = hray::ESourceType::SingleRay;
		S.OriginM = Origin;
		S.Direction = Dir;
		S.PowerW = Power;
		S.RayCount = 1;
		return S;
	}

	inline hray::RaySource Collimated(const holo::Vec3& Origin, const holo::Vec3& Dir, double Radius, int Count,
		hray::ESourcePattern Pattern = hray::ESourcePattern::Uniform)
	{
		hray::RaySource S;
		S.Type = hray::ESourceType::CollimatedBundle;
		S.Pattern = Pattern;
		S.OriginM = Origin;
		S.Direction = Dir;
		S.BeamRadiusM = Radius;
		S.RayCount = Count;
		S.PowerW = 1e-3;
		return S;
	}

	inline double MetricValue(const hray::RayTraceResult& R, const std::string& Name)
	{
		const holo::Metric* M = R.FindMetric(Name);
		return (M != nullptr && M->bDefined) ? M->Value : std::numeric_limits<double>::quiet_NaN();
	}

	inline double ImageSum(const hray::SensorImage& I)
	{
		double S = 0.0;
		for (const double V : I.PowerW) { S += V; }
		return S;
	}

	inline bool EnergyIdentityHolds(const hray::RayTraceResult& R, double RelTol)
	{
		return std::isfinite(R.EmittedW) && R.EmittedW > 0.0 && std::fabs(R.EnergyResidualW()) <= RelTol * R.EmittedW;
	}

	/** Lateral distance from the X axis of the line through segment S, evaluated at plane x = X0. */
	inline double LateralAtX(const hray::RaySegment& S, double X0)
	{
		const holo::Vec3 D = S.EndM - S.StartM;
		const double T = (X0 - S.StartM.X) / D.X;
		const holo::Vec3 P = S.StartM + D * T;
		return std::sqrt(P.Y * P.Y + P.Z * P.Z);
	}

	/** Axial position where the (extended) segment line crosses z = 0 (meridional rays in the XZ plane). */
	inline double AxisCrossingXZ(const hray::RaySegment& S)
	{
		const holo::Vec3 D = S.EndM - S.StartM;
		const double T = -S.StartM.Z / D.Z;
		return S.StartM.X + D.X * T;
	}

	/** A small but representative multi-element bench used by the energy-identity and determinism tests. */
	inline void MultiElementBench(hray::OpticalSystem& Sys, hray::RaySource& Src, hray::TraceSettings& Set)
	{
		Sys = hray::OpticalSystem{};
		hray::ElementSpec Stop = Element("stop", hray::EElementType::CircularAperture, holo::Vec3(0.02, 0, 0));
		Stop.ApertureRadiusM = 0.004;
		Sys.Elements.push_back(Stop);
		Sys.Elements.push_back(Lens("lens", holo::Vec3(0.05, 0, 0), 0.3));
		hray::ElementSpec Bs = Element("bs", hray::EElementType::BeamSplitter, holo::Vec3(0.1, 0, 0), holo::Vec3(1, -1, 0));
		Bs.Transmission = 0.5;
		Bs.Reflection = 0.4;
		Sys.Elements.push_back(Bs);
		hray::ElementSpec Gr = Element("grating", hray::EElementType::Grating, holo::Vec3(0.15, 0, 0));
		Gr.GratingPeriodM = 5e-6;
		Gr.Orders = { -1, 0, 1 };
		Sys.Elements.push_back(Gr);
		Sys.Elements.push_back(Sensor("camA", holo::Vec3(0.2, 0, 0), 600, 2e-5)); // +-6 mm: the +-1 orders partly miss (escape)
		hray::ElementSpec Glass = Element("glass", hray::EElementType::RefractiveInterface, holo::Vec3(0.1, 0.05, 0), holo::Vec3(0, 1, 0));
		Glass.Shape = hray::EShape::Rectangle;
		Glass.WidthM = 0.05;
		Glass.HeightM = 0.05;
		Glass.IndexBefore = 1.0;
		Glass.IndexAfter = 1.5;
		Sys.Elements.push_back(Glass);
		hray::ElementSpec Mirror = Element("mirror", hray::EElementType::PlaneMirror, holo::Vec3(0.1, 0.1, 0), holo::Vec3(0, 1, 0));
		Mirror.Reflectivity = 0.8;
		Sys.Elements.push_back(Mirror);
		hray::ElementSpec Dump = Element("dump", hray::EElementType::Block, holo::Vec3(0.1, -0.05, 0), holo::Vec3(0, 1, 0));
		Dump.Shape = hray::EShape::Rectangle;
		Dump.WidthM = 0.004;
		Dump.HeightM = 0.04;
		Sys.Elements.push_back(Dump);
		hray::ElementSpec Back = Element("backstop", hray::EElementType::Block, holo::Vec3(-0.01, 0, 0));
		Back.Shape = hray::EShape::Rectangle;
		Back.WidthM = 0.04;
		Back.HeightM = 0.04;
		Sys.Elements.push_back(Back);

		Src = Collimated(holo::Vec3(), holo::Vec3(1, 0, 0), 0.005, 400);
		Src.WavelengthM = 633e-9;
		Set = hray::TraceSettings{};
		Set.MaxInteractionsPerRay = 12;
		Set.MinRelativePower = 1e-3;
	}
}

namespace otd = holo::optics_trace_test_detail;

HOLO_TEST(Optics, TracePlaneMirrorFoldAndNormalIncidence)
{
	// 45-degree fold: a mirror whose axis is (1,-1,0)/sqrt2 turns a +X ray into +Y (law of reflection).
	hray::OpticalSystem Sys;
	hray::ElementSpec M = otd::Element("fold", hray::EElementType::PlaneMirror, holo::Vec3(0.1, 0, 0), holo::Vec3(1, -1, 0));
	M.Reflectivity = 0.9;
	Sys.Elements.push_back(M);
	Sys.Elements.push_back(otd::Sensor("cam", holo::Vec3(0.1, 0.2, 0), 64, 1e-4, holo::Vec3(0, 1, 0)));
	const hray::RayTraceResult R = hray::TraceRays(Sys, otd::SingleRay(holo::Vec3(), holo::Vec3(1, 0, 0)), hray::TraceSettings{});
	HOLO_CHECK(R.Status == holo::ESolverStatus::Completed);
	HOLO_CHECK(R.Segments.size() == 2 && R.Hits.size() == 1);
	if (R.Hits.size() == 1 && R.Segments.size() == 2)
	{
		HOLO_CHECK(R.Segments[0].EndReason == hray::ETermination::ContinueAtElement && R.Segments[0].HitElementId == "fold");
		HOLO_CHECK(R.Segments[1].EndReason == hray::ETermination::DetectedBySensor && R.Segments[1].RayId == 0);
		HOLO_CHECK_NEAR((R.Hits[0].DirectionWorld - holo::Vec3(0, 1, 0)).Length(), 0.0, 1e-15);
		HOLO_CHECK_NEAR(R.Hits[0].U_M, 0.0, 1e-15);
		HOLO_CHECK_NEAR(R.Hits[0].V_M, 0.0, 1e-15);
		HOLO_CHECK_NEAR(R.Hits[0].OplM, 0.3, 1e-15); // 0.1 m + 0.2 m in n = 1
	}
	HOLO_CHECK_NEAR(R.DetectedW, 0.9e-3, 1e-18);
	HOLO_CHECK_NEAR(R.AbsorbedW, 0.1e-3, 1e-18);
	HOLO_CHECK(otd::EnergyIdentityHolds(R, 1e-12));

	// Normal incidence: retro-reflection; with the default 100 m path budget the ray escapes back along -X.
	hray::OpticalSystem Sys2;
	Sys2.Elements.push_back(otd::Element("m", hray::EElementType::PlaneMirror, holo::Vec3(0.2, 0, 0)));
	const hray::RayTraceResult R2 = hray::TraceRays(Sys2, otd::SingleRay(holo::Vec3(), holo::Vec3(1, 0, 0)), hray::TraceSettings{});
	HOLO_CHECK(R2.Segments.size() == 2);
	if (R2.Segments.size() == 2)
	{
		const holo::Vec3 D = (R2.Segments[1].EndM - R2.Segments[1].StartM) / (R2.Segments[1].EndM - R2.Segments[1].StartM).Length();
		HOLO_CHECK_NEAR((D - holo::Vec3(-1, 0, 0)).Length(), 0.0, 1e-15);
		HOLO_CHECK(R2.Segments[1].EndReason == hray::ETermination::Escaped);
	}
	HOLO_CHECK_NEAR(R2.EscapedW, 1e-3, 1e-18);

	// Back side of a mirror (axis pointing against the beam): absorbed and diagnosed.
	Sys2.Elements[0].Pose.Axis = holo::Vec3(-1, 0, 0);
	const hray::RayTraceResult R3 = hray::TraceRays(Sys2, otd::SingleRay(holo::Vec3(), holo::Vec3(1, 0, 0)), hray::TraceSettings{});
	HOLO_CHECK_NEAR(R3.AbsorbedW, 1e-3, 1e-18);
	HOLO_CHECK(R3.Diagnostics.HasCode("ray.trace.mirror_back_side"));
}

HOLO_TEST(Optics, TraceThinLensFocusOnAxis)
{
	// Collimated bundle along the axis converges to the back focal point x_lens + f. The ideal thin lens is
	// aberration-free, so the geometric RMS spot is zero up to rounding; 1e-9 m is the brief's acceptance bound.
	hray::OpticalSystem Sys;
	Sys.Elements.push_back(otd::Lens("lens", holo::Vec3(0.05, 0, 0), 0.1));
	Sys.Elements.push_back(otd::Sensor("cam", holo::Vec3(0.15, 0, 0), 512, 1e-5));
	const hray::RayTraceResult R = hray::TraceRays(Sys, otd::Collimated(holo::Vec3(), holo::Vec3(1, 0, 0), 0.005, 500), hray::TraceSettings{});
	HOLO_CHECK(R.Status == holo::ESolverStatus::Completed);
	HOLO_CHECK(R.Hits.size() == 500);
	HOLO_CHECK_NEAR(otd::MetricValue(R, "cam.rms_spot_radius"), 0.0, 1e-9);
	HOLO_CHECK_NEAR(otd::MetricValue(R, "cam.centroid_u"), 0.0, 1e-12);
	HOLO_CHECK_NEAR(otd::MetricValue(R, "cam.centroid_v"), 0.0, 1e-12);
	HOLO_CHECK_NEAR(R.DetectedW, R.EmittedW, 1e-15 * R.EmittedW);
	HOLO_NOTE("on-axis RMS spot = %.3g m", otd::MetricValue(R, "cam.rms_spot_radius"));

	// Diverging lens (f = -0.1 m): the outgoing rays' backward extensions meet at the virtual focus x_lens + f = 0.
	hray::OpticalSystem Div;
	Div.Elements.push_back(otd::Lens("neg", holo::Vec3(0.1, 0, 0), -0.1));
	Div.Elements.push_back(otd::Sensor("cam", holo::Vec3(0.3, 0, 0), 4096, 1e-5));
	const hray::RayTraceResult RD = hray::TraceRays(Div, otd::Collimated(holo::Vec3(), holo::Vec3(1, 0, 0), 0.005, 200), hray::TraceSettings{});
	HOLO_CHECK(RD.Hits.size() == 200);
	double MaxLateral = 0.0;
	for (const hray::RaySegment& S : RD.Segments)
	{
		if (S.EndReason != hray::ETermination::DetectedBySensor) { continue; }
		MaxLateral = std::max(MaxLateral, otd::LateralAtX(S, 0.0));
	}
	HOLO_CHECK_NEAR(MaxLateral, 0.0, 1e-12);
}

HOLO_TEST(Optics, TraceThinLensFocusTiltedBundle)
{
	// A bundle tilted by alpha converges to the focal-plane point C + f d / (d . axis) = (x_l + f, f tan(alpha), 0).
	const double Alpha = otd::Deg(5.0);
	hray::OpticalSystem Sys;
	Sys.Elements.push_back(otd::Lens("lens", holo::Vec3(0.05, 0, 0), 0.1));
	Sys.Elements.push_back(otd::Sensor("cam", holo::Vec3(0.15, 0, 0), 2048, 1e-5));
	const hray::RayTraceResult R = hray::TraceRays(Sys,
		otd::Collimated(holo::Vec3(), holo::Vec3(std::cos(Alpha), std::sin(Alpha), 0), 0.003, 400), hray::TraceSettings{});
	HOLO_CHECK(R.Hits.size() == 400);
	const holo::Vec3 Expected = hray::ThinLensFocalPlanePoint(holo::Vec3(std::cos(Alpha), std::sin(Alpha), 0), holo::Vec3(0.05, 0, 0), holo::Vec3(1, 0, 0), 0.1);
	HOLO_CHECK_NEAR(Expected.X, 0.15, 1e-15);
	HOLO_CHECK_NEAR(otd::MetricValue(R, "cam.centroid_u"), 0.1 * std::tan(Alpha), 1e-12); // sensor U = world Y
	HOLO_CHECK_NEAR(otd::MetricValue(R, "cam.centroid_v"), 0.0, 1e-12);
	HOLO_CHECK_NEAR(otd::MetricValue(R, "cam.rms_spot_radius"), 0.0, 1e-9);
}

HOLO_TEST(Optics, TraceThinLensPointSourceImage)
{
	// Point source at s = 0.3 m before an f = 0.1 m lens images at s' = f s / (s - f) = 0.15 m (1/f = 1/s + 1/s').
	const double S = 0.3, F = 0.1;
	const double Sp = hray::ThinLensImageDistance(F, S);
	HOLO_CHECK_NEAR(Sp, 0.15, 1e-15);
	hray::RaySource Src;
	Src.Type = hray::ESourceType::PointSource;
	Src.HalfAngleRad = 0.03;
	Src.RayCount = 300;
	hray::OpticalSystem Sys;
	Sys.Elements.push_back(otd::Lens("lens", holo::Vec3(S, 0, 0), F));
	Sys.Elements.push_back(otd::Sensor("cam", holo::Vec3(S + Sp, 0, 0), 2048, 1e-5));
	const hray::RayTraceResult R = hray::TraceRays(Sys, Src, hray::TraceSettings{});
	HOLO_CHECK(R.Hits.size() == 300);
	HOLO_CHECK_NEAR(otd::MetricValue(R, "cam.rms_spot_radius"), 0.0, 1e-9);

	// Off-axis object point y0 = 2 mm images at -y0 s'/s = -1 mm (magnification -s'/s).
	Src.OriginM = holo::Vec3(0, 0.002, 0);
	const hray::RayTraceResult Ro = hray::TraceRays(Sys, Src, hray::TraceSettings{});
	HOLO_CHECK(Ro.Hits.size() == 300);
	HOLO_CHECK_NEAR(otd::MetricValue(Ro, "cam.centroid_u"), -0.002 * Sp / S, 1e-12);
	HOLO_CHECK_NEAR(otd::MetricValue(Ro, "cam.rms_spot_radius"), 0.0, 1e-9);

	// Sanity: 10 mm of defocus blurs the spot to ~0.4 mm RMS (marginal slope ~0.06).
	Sys.Elements[1].Pose.PositionM = holo::Vec3(S + Sp + 0.01, 0, 0);
	Src.OriginM = holo::Vec3();
	const hray::RayTraceResult Rd = hray::TraceRays(Sys, Src, hray::TraceSettings{});
	HOLO_CHECK(otd::MetricValue(Rd, "cam.rms_spot_radius") > 1e-4);
}

HOLO_TEST(Optics, TraceApertureClippingCircular)
{
	// Uniform (Vogel) bundle of radius Rb through a circular opening of radius a: the passing power fraction is the
	// area ratio a^2/Rb^2. Vogel radii r_k = Rb sqrt((k + 0.5)/N) are exactly area-stratified, so the count inside a
	// differs from N a^2/Rb^2 by at most one ray: tolerance 1/N.
	const int N = 10000;
	hray::OpticalSystem Sys;
	hray::ElementSpec Ap = otd::Element("iris", hray::EElementType::CircularAperture, holo::Vec3(0.05, 0, 0));
	Ap.ApertureRadiusM = 0.001;
	Sys.Elements.push_back(Ap);
	Sys.Elements.push_back(otd::Sensor("cam", holo::Vec3(0.1, 0, 0), 512, 1e-5));
	const hray::RayTraceResult R = hray::TraceRays(Sys, otd::Collimated(holo::Vec3(), holo::Vec3(1, 0, 0), 0.002, N), hray::TraceSettings{});
	HOLO_CHECK(R.Status == holo::ESolverStatus::Completed);
	HOLO_CHECK_NEAR(R.DetectedW / R.EmittedW, 0.25, 1.0 / N);
	HOLO_CHECK_NEAR(R.BlockedW / R.EmittedW, 0.75, 1.0 / N);
	HOLO_CHECK(otd::EnergyIdentityHolds(R, 1e-12));
	size_t BlockedSegments = 0;
	for (const hray::RaySegment& S : R.Segments) { BlockedSegments += (S.EndReason == hray::ETermination::BlockedByAperture) ? 1u : 0u; }
	HOLO_CHECK(BlockedSegments + R.Hits.size() == static_cast<size_t>(N));
	HOLO_NOTE("circular aperture: passed fraction %.6f (area ratio 0.25)", R.DetectedW / R.EmittedW);

	// Finite screen (half-size 1.5 mm) in a 2 mm bundle: rays outside the screen pass beside it. Reference: count
	// the source rays directly (independent of the tracer) - inside the opening or outside the square screen.
	Sys.Elements[0].ScreenHalfSizeM = 0.0015;
	const hray::RaySource Src = otd::Collimated(holo::Vec3(), holo::Vec3(1, 0, 0), 0.002, N);
	std::vector<hray::SourceRay> Rays;
	HOLO_CHECK(hray::GenerateSourceRays(Src, Rays));
	int Pass = 0;
	for (const hray::SourceRay& Ray : Rays)
	{
		const double U = Ray.OriginM.Y, V = Ray.OriginM.Z; // aperture frame = world frame shifted along X
		const bool bInOpening = U * U + V * V <= 0.001 * 0.001;
		const bool bOutsideScreen = std::fabs(U) > 0.0015 || std::fabs(V) > 0.0015;
		Pass += (bInOpening || bOutsideScreen) ? 1 : 0;
	}
	const hray::RayTraceResult Rs = hray::TraceRays(Sys, Src, hray::TraceSettings{});
	HOLO_CHECK(static_cast<int>(Rs.Hits.size()) == Pass);
	HOLO_CHECK_NEAR(Rs.DetectedW, Rs.EmittedW * Pass / N, 1e-12 * Rs.EmittedW);
	HOLO_CHECK(Pass > N / 4); // some rays genuinely bypass the finite screen
}

HOLO_TEST(Optics, TraceApertureClippingRectangular)
{
	// W x H opening inside a uniform disk bundle of radius Rb: fraction = W H / (pi Rb^2). Sampling tolerance: the
	// count error is bounded by the rays within half a ray spacing s = sqrt(pi Rb^2 / N) of the opening boundary:
	// tol = perimeter * s / (2 pi Rb^2) (= 6.0e-3 here; observed errors are far smaller).
	const int N = 20000;
	const double Rb = 0.001, W = 0.001, H = 0.0005;
	hray::OpticalSystem Sys;
	hray::ElementSpec Ap = otd::Element("slit", hray::EElementType::RectangularAperture, holo::Vec3(0.05, 0, 0));
	Ap.WidthM = W;
	Ap.HeightM = H;
	Sys.Elements.push_back(Ap);
	Sys.Elements.push_back(otd::Sensor("cam", holo::Vec3(0.1, 0, 0), 512, 1e-5));
	const hray::RayTraceResult R = hray::TraceRays(Sys, otd::Collimated(holo::Vec3(), holo::Vec3(1, 0, 0), Rb, N), hray::TraceSettings{});
	const double Expected = W * H / (holo::kPi * Rb * Rb);
	const double Spacing = std::sqrt(holo::kPi * Rb * Rb / N);
	const double Tol = 2.0 * (W + H) * Spacing / (2.0 * holo::kPi * Rb * Rb);
	HOLO_CHECK_NEAR(R.DetectedW / R.EmittedW, Expected, Tol);
	HOLO_CHECK_NEAR(R.BlockedW / R.EmittedW, 1.0 - Expected, Tol);
	HOLO_CHECK(otd::EnergyIdentityHolds(R, 1e-12));
	HOLO_NOTE("rectangular aperture: passed %.6f vs area ratio %.6f (tol %.2g)", R.DetectedW / R.EmittedW, Expected, Tol);
}

HOLO_TEST(Optics, TraceOplUniformMedium)
{
	// OPL = n L in a uniform medium (n = 1.33). Ray to a sensor plane at x = 0.5: L = 0.5 / d_x.
	hray::OpticalSystem Sys;
	Sys.MediumIndex = 1.33;
	Sys.Elements.push_back(otd::Sensor("cam", holo::Vec3(0.5, 0, 0), 2000, 1e-3));
	const holo::Vec3 D = holo::Vec3(1, 0.2, 0.1) / holo::Vec3(1, 0.2, 0.1).Length();
	const hray::RayTraceResult R = hray::TraceRays(Sys, otd::SingleRay(holo::Vec3(), D), hray::TraceSettings{});
	HOLO_CHECK(R.Hits.size() == 1 && R.Segments.size() == 1);
	if (R.Hits.size() == 1 && R.Segments.size() == 1)
	{
		const double L = 0.5 / D.X;
		HOLO_CHECK_NEAR(R.Hits[0].OplM, 1.33 * L, 1e-15);
		const hray::RaySegment& S = R.Segments[0];
		HOLO_CHECK_NEAR(S.OplEndM - S.OplStartM, 1.33 * (S.EndM - S.StartM).Length(), 1e-15);
		HOLO_CHECK(S.MediumIndex == 1.33);
		HOLO_CHECK_NEAR(R.Hits[0].U_M, 0.5 * D.Y / D.X, 1e-15);
		HOLO_CHECK_NEAR(R.Hits[0].V_M, 0.5 * D.Z / D.X, 1e-15);
	}
}

HOLO_TEST(Optics, TraceOplThroughRefractiveInterface)
{
	// Air -> glass (n = 1.5) interface at x = 0.2, sensor at x = 0.5, ray at theta1 = 30 deg.
	// References: theta2 = asin(sin(theta1)/1.5); OPL = 0.2/cos(theta1) + 1.5 * 0.3/cos(theta2);
	// hit height y = 0.2 tan(theta1) + 0.3 tan(theta2); detected power = P (1 - R) with the textbook unpolarised
	// R = (sin^2(t1 - t2)/sin^2(t1 + t2) + tan^2(t1 - t2)/tan^2(t1 + t2)) / 2; reflected child escapes with P R.
	const double T1 = otd::Deg(30.0);
	const double T2 = std::asin(std::sin(T1) / 1.5);
	const double Rs = std::pow(std::sin(T1 - T2) / std::sin(T1 + T2), 2.0);
	const double Rp = std::pow(std::tan(T1 - T2) / std::tan(T1 + T2), 2.0);
	const double Ru = 0.5 * (Rs + Rp);
	hray::OpticalSystem Sys;
	hray::ElementSpec If = otd::Element("glass", hray::EElementType::RefractiveInterface, holo::Vec3(0.2, 0, 0));
	If.Shape = hray::EShape::Rectangle;
	If.WidthM = 1.0;
	If.HeightM = 1.0;
	If.IndexBefore = 1.0;
	If.IndexAfter = 1.5;
	Sys.Elements.push_back(If);
	Sys.Elements.push_back(otd::Sensor("cam", holo::Vec3(0.5, 0, 0), 1000, 1e-3));
	const double P = 1e-3;
	const hray::RayTraceResult R = hray::TraceRays(Sys, otd::SingleRay(holo::Vec3(), holo::Vec3(std::cos(T1), std::sin(T1), 0), P), hray::TraceSettings{});
	HOLO_CHECK(R.Status == holo::ESolverStatus::Completed);
	HOLO_CHECK(R.Hits.size() == 1 && R.Segments.size() == 3);
	if (R.Hits.size() == 1 && R.Segments.size() == 3)
	{
		HOLO_CHECK_NEAR(R.Hits[0].OplM, 0.2 / std::cos(T1) + 1.5 * 0.3 / std::cos(T2), 1e-14);
		HOLO_CHECK_NEAR(R.Hits[0].U_M, 0.2 * std::tan(T1) + 0.3 * std::tan(T2), 1e-14);
		HOLO_CHECK_NEAR(R.Hits[0].PowerW, P * (1.0 - Ru), 1e-15 * P);
		HOLO_CHECK_NEAR(1.5 * R.Hits[0].DirectionWorld.Y, std::sin(T1), 1e-15); // Snell
		// Segment 0: parent ray; children (refracted first, then reflected) get new ids with parent 0.
		HOLO_CHECK(R.Segments[0].EndReason == hray::ETermination::ContinueAtElement);
		HOLO_CHECK(R.Segments[1].RayId == 1 && R.Segments[1].ParentRayId == 0 && R.Segments[1].MediumIndex == 1.5);
		HOLO_CHECK(R.Segments[2].RayId == 2 && R.Segments[2].ParentRayId == 0 && R.Segments[2].MediumIndex == 1.0);
		HOLO_CHECK(R.Segments[2].EndReason == hray::ETermination::Escaped);
		const holo::Vec3 Dr = (R.Segments[2].EndM - R.Segments[2].StartM) / (R.Segments[2].EndM - R.Segments[2].StartM).Length();
		HOLO_CHECK_NEAR((Dr - holo::Vec3(-std::cos(T1), std::sin(T1), 0)).Length(), 0.0, 1e-14);
		// OPL is continuous across the split.
		HOLO_CHECK(R.Segments[1].OplStartM == R.Segments[0].OplEndM && R.Segments[2].OplStartM == R.Segments[0].OplEndM);
	}
	HOLO_CHECK_NEAR(R.EscapedW, P * Ru, 1e-15 * P);
	HOLO_CHECK(otd::EnergyIdentityHolds(R, 1e-12));
}

HOLO_TEST(Optics, TraceTotalInternalReflection)
{
	// Inside glass (system medium n = 1.5) towards a glass|air interface. Critical angle asin(1/1.5) = 41.81 deg.
	hray::OpticalSystem Sys;
	Sys.MediumIndex = 1.5;
	hray::ElementSpec If = otd::Element("face", hray::EElementType::RefractiveInterface, holo::Vec3(0.2, 0, 0));
	If.Shape = hray::EShape::Rectangle;
	If.WidthM = 1.0;
	If.HeightM = 1.0;
	If.IndexBefore = 1.5;
	If.IndexAfter = 1.0;
	Sys.Elements.push_back(If);
	// 45 deg > critical: total internal reflection, one continuing ray (same id) with full power.
	const double T = otd::Deg(45.0);
	const hray::RayTraceResult R = hray::TraceRays(Sys, otd::SingleRay(holo::Vec3(), holo::Vec3(std::cos(T), std::sin(T), 0)), hray::TraceSettings{});
	HOLO_CHECK(R.Segments.size() == 2 && R.RaysTotal == 1);
	if (R.Segments.size() == 2)
	{
		HOLO_CHECK(R.Segments[0].EndReason == hray::ETermination::TotalInternalReflection);
		HOLO_CHECK(R.Segments[1].RayId == 0 && R.Segments[1].PowerW == R.Segments[0].PowerW && R.Segments[1].MediumIndex == 1.5);
		const holo::Vec3 D = (R.Segments[1].EndM - R.Segments[1].StartM) / (R.Segments[1].EndM - R.Segments[1].StartM).Length();
		HOLO_CHECK_NEAR((D - holo::Vec3(-std::cos(T), std::sin(T), 0)).Length(), 0.0, 1e-14);
	}
	HOLO_CHECK_NEAR(R.EscapedW, R.EmittedW, 1e-18);
	HOLO_CHECK(R.Diagnostics.Ok() && !R.Diagnostics.HasCode("ray.trace.index_mismatch"));
	// 30 deg < critical: partial reflection, two children.
	const double T30 = otd::Deg(30.0);
	const hray::RayTraceResult R2 = hray::TraceRays(Sys, otd::SingleRay(holo::Vec3(), holo::Vec3(std::cos(T30), std::sin(T30), 0)), hray::TraceSettings{});
	HOLO_CHECK(R2.RaysTotal == 3 && R2.Segments.size() == 3);
	// Mismatched media (ray in n = 1.0 reaching the side declared n = 1.5) are diagnosed.
	Sys.MediumIndex = 1.0;
	const hray::RayTraceResult R3 = hray::TraceRays(Sys, otd::SingleRay(holo::Vec3(), holo::Vec3(1, 0, 0)), hray::TraceSettings{});
	HOLO_CHECK(R3.Diagnostics.HasCode("ray.trace.index_mismatch"));
}

HOLO_TEST(Optics, TraceBeamSplitterEnergy)
{
	// 45-degree splitter T = 0.6, R = 0.3 -> absorption 0.1. Transmitted child continues +X, reflected child +Y.
	hray::OpticalSystem Sys;
	hray::ElementSpec Bs = otd::Element("bs", hray::EElementType::BeamSplitter, holo::Vec3(0.1, 0, 0), holo::Vec3(1, -1, 0));
	Bs.Transmission = 0.6;
	Bs.Reflection = 0.3;
	Sys.Elements.push_back(Bs);
	Sys.Elements.push_back(otd::Sensor("camT", holo::Vec3(0.3, 0, 0), 100, 1e-4));
	Sys.Elements.push_back(otd::Sensor("camR", holo::Vec3(0.1, 0.2, 0), 100, 1e-4, holo::Vec3(0, 1, 0)));
	const double P = 1e-3;
	const hray::RayTraceResult R = hray::TraceRays(Sys, otd::SingleRay(holo::Vec3(), holo::Vec3(1, 0, 0), P), hray::TraceSettings{});
	HOLO_CHECK_NEAR(otd::MetricValue(R, "camT.detected_power"), 0.6 * P, 1e-18);
	HOLO_CHECK_NEAR(otd::MetricValue(R, "camR.detected_power"), 0.3 * P, 1e-18);
	HOLO_CHECK_NEAR(R.AbsorbedW, 0.1 * P, 1e-18);
	HOLO_CHECK_NEAR((R.DetectedW + R.AbsorbedW) / P, 1.0, 1e-15); // T + R + absorption = 1
	HOLO_CHECK(R.Hits.size() == 2 && R.RaysTotal == 3);
	for (const hray::SensorHit& H : R.Hits)
	{
		HOLO_CHECK(H.RayId == 1 || H.RayId == 2);
		const holo::Vec3 Expect = (H.SensorId == "camT") ? holo::Vec3(1, 0, 0) : holo::Vec3(0, 1, 0);
		HOLO_CHECK_NEAR((H.DirectionWorld - Expect).Length(), 0.0, 1e-15);
		HOLO_CHECK_NEAR(H.OplM, 0.3, 1e-15);
	}
	for (const hray::RaySegment& S : R.Segments)
	{
		if (S.RayId != 0) { HOLO_CHECK(S.ParentRayId == 0); }
	}
	HOLO_CHECK(otd::EnergyIdentityHolds(R, 1e-12));
}

HOLO_TEST(Optics, TraceSphericalMirrorParaxialFocus)
{
	// Concave mirror, R = 1 m, vertex at x = 1 (centre C at x = 0). A ray parallel to the axis at height h
	// (sin(theta) = h/R) reflects through the axis at C + R / (2 cos(theta)) (exact), so the paraxial focus is R/2
	// from the vertex and the transverse aberration at the paraxial focal plane is
	// (R/2)(1/cos(theta) - 1) tan(2 theta) ~ h^3 / (2 R^2): the tolerance grows with ray height. Bundle h <= 1 mm.
	const double Rc = 1.0;
	hray::OpticalSystem Sys;
	hray::ElementSpec M = otd::Element("sm", hray::EElementType::SphericalMirror, holo::Vec3(1, 0, 0));
	M.CurvatureRadiusM = Rc;
	Sys.Elements.push_back(M);
	Sys.Elements.push_back(otd::Sensor("cam", holo::Vec3(0.5, 0, 0), 1000, 1e-6, holo::Vec3(-1, 0, 0)));
	const hray::RaySource Src = otd::Collimated(holo::Vec3(0.75, 0, 0), holo::Vec3(1, 0, 0), 0.001, 21, hray::ESourcePattern::Fan);
	const hray::RayTraceResult R = hray::TraceRays(Sys, Src, hray::TraceSettings{});
	HOLO_CHECK(R.Hits.size() == 21);
	std::vector<hray::SourceRay> Rays;
	hray::GenerateSourceRays(Src, Rays);
	int Checked = 0;
	for (const hray::SensorHit& H : R.Hits)
	{
		const double Hgt = Rays[H.RayId].OriginM.Z;
		const double Th = std::asin(Hgt / Rc);
		// (1/cos - 1) written as 2 sin^2(th/2)/cos to avoid cancellation in the reference.
		const double Expected = -(Rc / 2.0) * (2.0 * std::sin(0.5 * Th) * std::sin(0.5 * Th) / std::cos(Th)) * std::tan(2.0 * Th);
		HOLO_CHECK_NEAR(H.V_M, Expected, 1e-14); // V = world z on this sensor; |V| <= 5e-10 m, rounding ~1e-16 m
		++Checked;
	}
	HOLO_CHECK(Checked == 21);
	const double Bound = 0.001 * 0.001 * 0.001 / (2.0 * Rc * Rc); // h_max^3 / (2 R^2) = 5e-10 m
	HOLO_CHECK(otd::MetricValue(R, "cam.rms_spot_radius") <= Bound * 1.01);
	// Exact axis crossings of the reflected rays: x = C + R / (2 cos(theta)); paraxial limit -> R/2.
	for (const hray::RaySegment& S : R.Segments)
	{
		if (S.EndReason != hray::ETermination::DetectedBySensor) { continue; }
		const double Hgt = Rays[S.RayId].OriginM.Z;
		if (std::fabs(Hgt) < 1e-12) { continue; }
		const double Th = std::asin(Hgt / Rc);
		HOLO_CHECK_NEAR(otd::AxisCrossingXZ(S), Rc / (2.0 * std::cos(Th)), 1e-12);
		HOLO_CHECK(std::fabs(otd::AxisCrossingXZ(S) - 0.5) <= 1.01 * Hgt * Hgt / (4.0 * Rc)); // third-order LSA
	}
	HOLO_NOTE("concave R = 1 m: RMS spot at R/2 = %.3g m (bound %.3g m)", otd::MetricValue(R, "cam.rms_spot_radius"), Bound);

	// Convex mirror (R = -1): centre at x = 2; reflected rays diverge from the virtual focus; their backward
	// extensions cross the axis at x = 2 - |R| / (2 cos(theta)) -> 1.5 (|R|/2 behind the vertex).
	Sys.Elements[0].CurvatureRadiusM = -Rc;
	const hray::RayTraceResult Rv = hray::TraceRays(Sys, Src, hray::TraceSettings{});
	int Convex = 0;
	for (const hray::RaySegment& S : Rv.Segments)
	{
		if (S.StartM.X < 0.9) { continue; } // reflected segments start on the mirror
		const double Hgt = Rays[S.RayId].OriginM.Z;
		if (std::fabs(Hgt) < 1e-12) { continue; }
		const double Th = std::asin(Hgt / Rc);
		HOLO_CHECK_NEAR(otd::AxisCrossingXZ(S), 2.0 - Rc / (2.0 * std::cos(Th)), 1e-12);
		++Convex;
	}
	HOLO_CHECK(Convex == 20);
}

HOLO_TEST(Optics, TraceGratingOrders)
{
	// Normal incidence, lambda = 500 nm, period 2 um: sin(theta_m) = m lambda / period = 0.25 m.
	hray::OpticalSystem Sys;
	hray::ElementSpec G = otd::Element("grating", hray::EElementType::Grating, holo::Vec3(0.1, 0, 0));
	G.GratingPeriodM = 2e-6;
	G.Orders = { -1, 0, 1 };
	Sys.Elements.push_back(G);
	Sys.Elements.push_back(otd::Sensor("cam", holo::Vec3(0.2, 0, 0), 1000, 1e-4));
	hray::RaySource Src = otd::SingleRay(holo::Vec3(), holo::Vec3(1, 0, 0));
	Src.WavelengthM = 500e-9;
	const hray::RayTraceResult R = hray::TraceRays(Sys, Src, hray::TraceSettings{});
	HOLO_CHECK(R.Hits.size() == 3 && R.RaysTotal == 4);
	for (size_t K = 0; K < R.Hits.size(); ++K)
	{
		const int Order = G.Orders[K]; // children are created and traced in order
		HOLO_CHECK_NEAR(R.Hits[K].DirectionWorld.Y, 0.25 * Order, 1e-15);
		HOLO_CHECK_NEAR(R.Hits[K].U_M, 0.1 * 0.25 * Order / std::sqrt(1.0 - 0.0625 * Order * Order), 1e-15);
		HOLO_CHECK_NEAR(R.Hits[K].PowerW, R.EmittedW / 3.0, 1e-18); // idealised equal split
	}
	HOLO_CHECK_NEAR(R.DetectedW, R.EmittedW, 1e-18);

	// Period 0.4 um: lambda/period = 1.25, so orders +-1 are evanescent; order 0 takes all power (equal split among
	// propagating orders) and the skipped orders are diagnosed.
	Sys.Elements[0].GratingPeriodM = 0.4e-6;
	const hray::RayTraceResult Re = hray::TraceRays(Sys, Src, hray::TraceSettings{});
	HOLO_CHECK(Re.Hits.size() == 1 && Re.RaysTotal == 1);
	HOLO_CHECK_NEAR(Re.DetectedW, Re.EmittedW, 1e-18);
	HOLO_CHECK(Re.Diagnostics.HasCode("ray.trace.evanescent_order"));

	// Explicit efficiencies 0.2 / 0.5 / 0.2: 10 % is absorbed (not diffracted into traced orders).
	Sys.Elements[0].GratingPeriodM = 2e-6;
	Sys.Elements[0].OrderEfficiencies = { 0.2, 0.5, 0.2 };
	const hray::RayTraceResult Rf = hray::TraceRays(Sys, Src, hray::TraceSettings{});
	HOLO_CHECK_NEAR(Rf.DetectedW, 0.9 * Rf.EmittedW, 1e-18);
	HOLO_CHECK_NEAR(Rf.AbsorbedW, 0.1 * Rf.EmittedW, 1e-18);
	HOLO_CHECK(otd::EnergyIdentityHolds(Rf, 1e-12));
}

HOLO_TEST(Optics, TraceEnergyIdentityMultiElement)
{
	// Invariant: Emitted = Detected + Absorbed + Blocked + Escaped + Truncated, for a bench with an aperture, lens,
	// splitter, grating, refractive interface, mirror, blocks, sensor, and active truncation limits.
	hray::OpticalSystem Sys;
	hray::RaySource Src;
	hray::TraceSettings Set;
	otd::MultiElementBench(Sys, Src, Set);
	const hray::RayTraceResult R = hray::TraceRays(Sys, Src, Set);
	HOLO_CHECK(R.Status == holo::ESolverStatus::Completed);
	HOLO_CHECK_NEAR(R.EmittedW, Src.PowerW, 1e-13 * Src.PowerW); // sum of 400 equal powers: relative rounding <= N eps ~ 9e-14
	HOLO_CHECK(otd::EnergyIdentityHolds(R, 1e-12));
	HOLO_CHECK(R.DetectedW > 0.0 && R.AbsorbedW > 0.0 && R.BlockedW > 0.0 && R.EscapedW > 0.0 && R.TruncatedW > 0.0);
	HOLO_CHECK(R.RaysTotal > R.RaysEmitted);
	const holo::Metric* Residual = R.FindMetric("trace.energy_residual");
	HOLO_CHECK(Residual != nullptr && std::fabs(Residual->Value) <= 1e-12 * R.EmittedW);
	HOLO_NOTE("emitted %.6g W: detected %.6g, absorbed %.6g, blocked %.6g, escaped %.6g, truncated %.6g; residual %.3g W; rays %u, segments %zu",
		R.EmittedW, R.DetectedW, R.AbsorbedW, R.BlockedW, R.EscapedW, R.TruncatedW, R.EnergyResidualW(), R.RaysTotal, R.Segments.size());
	// Every recorded segment respects OPL = OPL0 + n L.
	double MaxOplErr = 0.0;
	for (const hray::RaySegment& S : R.Segments)
	{
		MaxOplErr = std::max(MaxOplErr, std::fabs((S.OplEndM - S.OplStartM) - S.MediumIndex * (S.EndM - S.StartM).Length()));
	}
	HOLO_CHECK_NEAR(MaxOplErr, 0.0, 1e-12);
	// Segments disabled: identical energy bookkeeping.
	Set.bRecordSegments = false;
	const hray::RayTraceResult Rn = hray::TraceRays(Sys, Src, Set);
	HOLO_CHECK(Rn.Segments.empty() && Rn.DetectedW == R.DetectedW && Rn.TruncatedW == R.TruncatedW);
}

HOLO_TEST(Optics, TraceCavityTruncationLimits)
{
	// Two facing mirrors (R = 0.9) 1 m apart. After k reflections the power is P 0.9^k (closed form).
	hray::OpticalSystem Sys;
	hray::ElementSpec M1 = otd::Element("m1", hray::EElementType::PlaneMirror, holo::Vec3(0, 0, 0), holo::Vec3(-1, 0, 0));
	hray::ElementSpec M2 = otd::Element("m2", hray::EElementType::PlaneMirror, holo::Vec3(1, 0, 0), holo::Vec3(1, 0, 0));
	M1.Reflectivity = 0.9;
	M2.Reflectivity = 0.9;
	Sys.Elements = { M1, M2 };
	const double P = 1e-3;
	const hray::RaySource Src = otd::SingleRay(holo::Vec3(0.5, 0, 0), holo::Vec3(1, 0, 0), P);
	// (a) MaxInteractionsPerRay = 64: the 65th hit is truncated with P 0.9^64 left (relative rounding ~64 ulp).
	hray::TraceSettings Set;
	Set.MinRelativePower = 0.0;
	const hray::RayTraceResult Ra = hray::TraceRays(Sys, Src, Set);
	HOLO_CHECK(Ra.Segments.size() == 65);
	HOLO_CHECK(!Ra.Segments.empty() && Ra.Segments.back().EndReason == hray::ETermination::MaxInteractions);
	HOLO_CHECK_NEAR(Ra.TruncatedW, P * std::pow(0.9, 64), 1e-13 * P);
	HOLO_CHECK_NEAR(Ra.AbsorbedW, P * (1.0 - std::pow(0.9, 64)), 1e-13 * P);
	HOLO_CHECK(Ra.Diagnostics.HasCode("ray.trace.max_interactions"));
	HOLO_CHECK(otd::EnergyIdentityHolds(Ra, 1e-12));
	// (b) MinRelativePower = 1e-2: 0.9^43 = 0.0108 survives, 0.9^44 = 0.0097 is culled at the 44th reflection.
	Set.MinRelativePower = 1e-2;
	Set.MaxInteractionsPerRay = 1000;
	const hray::RayTraceResult Rb = hray::TraceRays(Sys, Src, Set);
	HOLO_CHECK(Rb.Segments.size() == 44);
	HOLO_CHECK(!Rb.Segments.empty() && Rb.Segments.back().EndReason == hray::ETermination::BelowMinPower);
	HOLO_CHECK_NEAR(Rb.TruncatedW, P * std::pow(0.9, 44), 1e-13 * P);
	HOLO_CHECK(otd::EnergyIdentityHolds(Rb, 1e-12));
	// (c) MaxPathLengthM = 10 m: the first segment is 0.5 m, then 1 m each; the hit at 10.5 m is beyond the budget.
	Set.MaxPathLengthM = 10.0;
	Set.MinRelativePower = 0.0;
	const hray::RayTraceResult Rc = hray::TraceRays(Sys, Src, Set);
	HOLO_CHECK(!Rc.Segments.empty() && Rc.Segments.back().EndReason == hray::ETermination::MaxPathLength);
	HOLO_CHECK_NEAR(Rc.TruncatedW, P * std::pow(0.9, 10), 1e-13 * P);
	HOLO_CHECK(Rc.Diagnostics.HasCode("ray.trace.max_path_length"));
	HOLO_CHECK(otd::EnergyIdentityHolds(Rc, 1e-12));
}

HOLO_TEST(Optics, TraceMaxTotalRaysTruncation)
{
	// 10 primaries hit a splitter; MaxTotalRays = 12 leaves ids for only the first primary's two children.
	hray::OpticalSystem Sys;
	hray::ElementSpec Bs = otd::Element("bs", hray::EElementType::BeamSplitter, holo::Vec3(0.1, 0, 0));
	Bs.Transmission = 0.5;
	Bs.Reflection = 0.5;
	Sys.Elements.push_back(Bs);
	hray::TraceSettings Set;
	Set.MaxTotalRays = 12;
	const hray::RayTraceResult R = hray::TraceRays(Sys, otd::Collimated(holo::Vec3(), holo::Vec3(1, 0, 0), 0.001, 10), Set);
	HOLO_CHECK(R.RaysTotal == 12);
	HOLO_CHECK_NEAR(R.TruncatedW, 0.9 * R.EmittedW, 1e-15 * R.EmittedW);
	HOLO_CHECK_NEAR(R.EscapedW, 0.1 * R.EmittedW, 1e-15 * R.EmittedW);
	HOLO_CHECK(R.Diagnostics.HasCode("ray.trace.max_total_rays"));
	HOLO_CHECK(otd::EnergyIdentityHolds(R, 1e-12));
	size_t Limited = 0;
	for (const hray::RaySegment& S : R.Segments) { Limited += (S.EndReason == hray::ETermination::MaxTotalRays) ? 1u : 0u; }
	HOLO_CHECK(Limited == 9);
}

HOLO_TEST(Optics, TraceSensorHitMapTotals)
{
	// Pixel convention: an 8 x 6 sensor (pitch 1 mm) centres pixel (c, r) at ((c - 4) mm, (r - 3) mm).
	// A ray landing at U = 3.2 mm, V = -1.7 mm falls into column 7, row 1 (row-major index 1 * 8 + 7).
	hray::OpticalSystem Sys;
	hray::ElementSpec S = otd::Sensor("cam", holo::Vec3(0.3, 0, 0), 8, 1e-3);
	S.PixelsY = 6;
	Sys.Elements.push_back(S);
	const hray::RayTraceResult R = hray::TraceRays(Sys, otd::SingleRay(holo::Vec3(0, 0.0032, -0.0017), holo::Vec3(1, 0, 0)), hray::TraceSettings{});
	HOLO_CHECK(R.Images.size() == 1 && R.Hits.size() == 1);
	if (R.Images.size() == 1 && R.Hits.size() == 1)
	{
		HOLO_CHECK(R.Hits[0].PixelX == 7 && R.Hits[0].PixelY == 1);
		HOLO_CHECK(R.Images[0].PowerW.size() == 48);
		HOLO_CHECK(R.Images[0].PowerW[1 * 8 + 7] == R.EmittedW);
	}
	// Invariant: sum of the hit map = sum of hit powers = DetectedW (bundle partly missing a small sensor).
	hray::OpticalSystem Sys2;
	Sys2.Elements.push_back(otd::Lens("lens", holo::Vec3(0.05, 0, 0), 0.2));
	Sys2.Elements.push_back(otd::Sensor("cam", holo::Vec3(0.1, 0, 0), 64, 1e-4));
	const hray::RayTraceResult R2 = hray::TraceRays(Sys2, otd::Collimated(holo::Vec3(), holo::Vec3(1, 0, 0), 0.008, 3000), hray::TraceSettings{});
	const hray::SensorImage* Img = R2.FindImage("cam");
	HOLO_CHECK(Img != nullptr);
	double HitSum = 0.0;
	for (const hray::SensorHit& H : R2.Hits) { HitSum += H.PowerW; }
	if (Img != nullptr) { HOLO_CHECK_NEAR(otd::ImageSum(*Img), R2.DetectedW, 1e-15 * R2.EmittedW); }
	HOLO_CHECK_NEAR(HitSum, R2.DetectedW, 1e-15 * R2.EmittedW);
	HOLO_CHECK(R2.DetectedW > 0.0 && R2.EscapedW > 0.0); // the 6.4 mm sensor intercepts only part of the converging beam
	HOLO_CHECK(otd::EnergyIdentityHolds(R2, 1e-12));
	// Back-side hits are absorbed, not detected, and diagnosed.
	Sys.Elements[0].Pose.Axis = holo::Vec3(-1, 0, 0);
	const hray::RayTraceResult R3 = hray::TraceRays(Sys, otd::SingleRay(holo::Vec3(), holo::Vec3(1, 0, 0)), hray::TraceSettings{});
	HOLO_CHECK(R3.DetectedW == 0.0 && R3.AbsorbedW == R3.EmittedW && R3.Diagnostics.HasCode("ray.trace.sensor_back_side"));
	const holo::Metric* Centroid = R3.FindMetric("cam.centroid_u");
	HOLO_CHECK(Centroid != nullptr && !Centroid->bDefined); // undefined metrics are flagged, not zero-filled silently
}

HOLO_TEST(Optics, TraceInvalidInputsReportCodes)
{
	struct Case
	{
		const char* Code;
		hray::OpticalSystem Sys;
		hray::RaySource Src;
		hray::TraceSettings Set;
	};
	auto Base = []() {
		Case C{ "", {}, otd::Collimated(holo::Vec3(), holo::Vec3(1, 0, 0), 0.001, 10), {} };
		C.Sys.Elements.push_back(otd::Lens("lens", holo::Vec3(0.1, 0, 0), 0.1));
		C.Sys.Elements.push_back(otd::Sensor("cam", holo::Vec3(0.2, 0, 0), 64, 1e-4));
		return C;
	};
	std::vector<Case> Cases;
	{ Case C = Base(); C.Code = "ray.lens.focal_length"; C.Sys.Elements[0].FocalLengthM = 0.0; Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.splitter.energy"; hray::ElementSpec B = otd::Element("bs", hray::EElementType::BeamSplitter, holo::Vec3(0.15, 0, 0)); B.Transmission = 0.7; B.Reflection = 0.5; C.Sys.Elements.push_back(B); Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.mirror.reflectivity_range"; hray::ElementSpec M = otd::Element("m", hray::EElementType::PlaneMirror, holo::Vec3(0.5, 0, 0)); M.Reflectivity = 1.2; C.Sys.Elements.push_back(M); Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.element.id_duplicate"; C.Sys.Elements[1].Id = "lens"; Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.element.id_empty"; C.Sys.Elements[1].Id.clear(); Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.element.axis_zero_length"; C.Sys.Elements[0].Pose.Axis = holo::Vec3(); Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.element.up_invalid"; C.Sys.Elements[0].Pose.Up = holo::Vec3(2, 0, 0); Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.element.non_finite"; C.Sys.Elements[0].Pose.PositionM.Y = std::numeric_limits<double>::infinity(); Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.element.aperture_radius"; C.Sys.Elements[0].ApertureRadiusM = 0.0; Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.source.wavelength"; C.Src.WavelengthM = 0.0; Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.source.power"; C.Src.PowerW = -1.0; Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.source.direction_zero_length"; C.Src.Direction = holo::Vec3(); Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.source.up_invalid"; C.Src.Up = holo::Vec3(1, 0, 0); Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.source.non_finite"; C.Src.OriginM.X = std::numeric_limits<double>::quiet_NaN(); Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.source.ray_count"; C.Src.RayCount = 0; Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.source.too_many_rays"; C.Set.MaxTotalRays = 5; Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.source.beam_radius"; C.Src.BeamRadiusM = -1e-3; Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.source.half_angle"; C.Src.Type = hray::ESourceType::PointSource; C.Src.HalfAngleRad = 2.0; Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.sensor.pixels"; C.Sys.Elements[1].PixelsX = 0; Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.sensor.pixel_pitch"; C.Sys.Elements[1].PixelPitchM = 0.0; Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.sensor.too_many_pixels"; C.Sys.Elements[1].PixelsX = 100000; C.Sys.Elements[1].PixelsY = 100000; Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.mirror.aperture_exceeds_radius"; hray::ElementSpec M = otd::Element("sm", hray::EElementType::SphericalMirror, holo::Vec3(0.5, 0, 0)); M.CurvatureRadiusM = 0.01; M.ApertureRadiusM = 0.0127; C.Sys.Elements.push_back(M); Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.mirror.curvature_radius"; hray::ElementSpec M = otd::Element("sm", hray::EElementType::SphericalMirror, holo::Vec3(0.5, 0, 0)); M.CurvatureRadiusM = 0.0; C.Sys.Elements.push_back(M); Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.grating.efficiency_count"; hray::ElementSpec G = otd::Element("g", hray::EElementType::Grating, holo::Vec3(0.15, 0, 0)); G.OrderEfficiencies = { 0.5 }; C.Sys.Elements.push_back(G); Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.grating.efficiency_sum"; hray::ElementSpec G = otd::Element("g", hray::EElementType::Grating, holo::Vec3(0.15, 0, 0)); G.OrderEfficiencies = { 0.5, 0.5, 0.5 }; C.Sys.Elements.push_back(G); Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.grating.period"; hray::ElementSpec G = otd::Element("g", hray::EElementType::Grating, holo::Vec3(0.15, 0, 0)); G.GratingPeriodM = 0.0; C.Sys.Elements.push_back(G); Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.grating.order_duplicate"; hray::ElementSpec G = otd::Element("g", hray::EElementType::Grating, holo::Vec3(0.15, 0, 0)); G.Orders = { 1, 1 }; C.Sys.Elements.push_back(G); Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.interface.index"; hray::ElementSpec I = otd::Element("i", hray::EElementType::RefractiveInterface, holo::Vec3(0.15, 0, 0)); I.IndexAfter = -1.5; C.Sys.Elements.push_back(I); Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.aperture.screen_size"; hray::ElementSpec A = otd::Element("a", hray::EElementType::CircularAperture, holo::Vec3(0.15, 0, 0)); A.ApertureRadiusM = 0.01; A.ScreenHalfSizeM = 0.005; C.Sys.Elements.push_back(A); Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.system.medium_index"; C.Sys.MediumIndex = std::numeric_limits<double>::quiet_NaN(); Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.settings.min_relative_power"; C.Set.MinRelativePower = 1.0; Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.settings.max_interactions"; C.Set.MaxInteractionsPerRay = 0; Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.settings.max_path_length"; C.Set.MaxPathLengthM = 0.0; Cases.push_back(C); }
	{ Case C = Base(); C.Code = "ray.resources.memory"; C.Set.MaxMemoryBytes = 1000; Cases.push_back(C); }

	const Case Valid = Base();
	HOLO_CHECK(hray::ValidateSystem(Valid.Sys, Valid.Src, Valid.Set).Ok());
	for (const Case& C : Cases)
	{
		const holo::ValidationReport Rep = hray::ValidateSystem(C.Sys, C.Src, C.Set);
		HOLO_CHECK_MSG(!Rep.Ok() && Rep.HasCode(C.Code), "expected error %s, got:\n%s", C.Code, Rep.ToText().c_str());
		const hray::RayTraceResult R = hray::TraceRays(C.Sys, C.Src, C.Set);
		HOLO_CHECK_MSG(R.Status == holo::ESolverStatus::Failed && R.Segments.empty() && R.Hits.empty() && R.EmittedW == 0.0,
			"%s: TraceRays must refuse to run", C.Code);
	}

	// Warnings do not block: non-paraxial lens, coincident elements, grazing chief ray, impossible grating orders.
	Case W = Base();
	W.Sys.Elements[0].ApertureRadiusM = 0.2;
	W.Sys.Elements.push_back(otd::Element("blockA", hray::EElementType::Block, holo::Vec3(0.3, 0, 0)));
	W.Sys.Elements.push_back(otd::Element("blockB", hray::EElementType::Block, holo::Vec3(0.3, 0.001, 0)));
	hray::ElementSpec G = otd::Element("g", hray::EElementType::Grating, holo::Vec3(0.05, 0, 0));
	G.GratingPeriodM = 0.2e-6; // lambda / period = 2.66 > 2
	W.Sys.Elements.push_back(G);
	const holo::ValidationReport Rw = hray::ValidateSystem(W.Sys, W.Src, W.Set);
	HOLO_CHECK(Rw.Ok());
	HOLO_CHECK(Rw.HasCode("ray.lens.non_paraxial"));
	HOLO_CHECK(Rw.HasCode("ray.geometry.coincident_elements"));
	HOLO_CHECK(Rw.HasCode("ray.grating.no_diffracted_orders"));
	Case Gz = Base();
	Gz.Sys.Elements[0].Pose.Axis = holo::Vec3(std::cos(otd::Deg(89.97)), std::sin(otd::Deg(89.97)), 0); // 89.97 deg incidence
	const holo::ValidationReport Rg = hray::ValidateSystem(Gz.Sys, Gz.Src, Gz.Set);
	HOLO_CHECK(Rg.Ok() && Rg.HasCode("ray.geometry.grazing_incidence"));
	const hray::RayTraceResult Rgt = hray::TraceRays(Gz.Sys, otd::SingleRay(holo::Vec3(), holo::Vec3(1, 0, 0)), Gz.Set); // the chief ray itself
	HOLO_CHECK(Rgt.Diagnostics.HasCode("ray.trace.grazing_incidence"));
}

HOLO_TEST(Optics, TraceCancellation)
{
	hray::OpticalSystem Sys;
	hray::RaySource Src;
	hray::TraceSettings Set;
	otd::MultiElementBench(Sys, Src, Set);
	// Pre-cancelled token.
	holo::CancellationToken Pre;
	Pre.Cancel();
	const hray::RayTraceResult R1 = hray::TraceRays(Sys, Src, Set, &Pre);
	HOLO_CHECK(R1.Status == holo::ESolverStatus::Cancelled && R1.Segments.empty() && R1.Hits.empty());
	HOLO_CHECK(R1.Diagnostics.HasCode("ray.trace.cancelled"));
	// Cancelled from the progress callback (as a UI would) after the first report.
	holo::CancellationToken Token;
	int Calls = 0;
	const holo::ProgressFn Progress = [&Token, &Calls](double, const char*) { ++Calls; Token.Cancel(); };
	const hray::RayTraceResult R2 = hray::TraceRays(Sys, Src, Set, &Token, Progress);
	HOLO_CHECK(R2.Status == holo::ESolverStatus::Cancelled && Calls == 1);
	HOLO_CHECK(R2.Segments.empty() && R2.Images.empty() && R2.EmittedW == 0.0);
	// Progress reaches 1.0 on a normal run and is monotonic.
	double Last = -1.0;
	bool bMonotonic = true;
	const holo::ProgressFn Track = [&Last, &bMonotonic](double F, const char*) { bMonotonic = bMonotonic && F >= Last; Last = F; };
	const hray::RayTraceResult R3 = hray::TraceRays(Sys, Src, Set, nullptr, Track);
	HOLO_CHECK(R3.Status == holo::ESolverStatus::Completed && bMonotonic && Last == 1.0);
}

HOLO_TEST(Optics, TraceDeterminism)
{
	hray::OpticalSystem Sys;
	hray::RaySource Src;
	hray::TraceSettings Set;
	otd::MultiElementBench(Sys, Src, Set);
	const hray::RayTraceResult A = hray::TraceRays(Sys, Src, Set);
	const hray::RayTraceResult B = hray::TraceRays(Sys, Src, Set);
	HOLO_CHECK(A.Segments.size() == B.Segments.size() && A.Hits.size() == B.Hits.size() && !A.Segments.empty());
	bool bSame = A.Segments.size() == B.Segments.size() && A.Hits.size() == B.Hits.size();
	for (size_t I = 0; bSame && I < A.Segments.size(); ++I)
	{
		const hray::RaySegment& X = A.Segments[I];
		const hray::RaySegment& Y = B.Segments[I];
		bSame = X.RayId == Y.RayId && X.ParentRayId == Y.ParentRayId && X.StartM.X == Y.StartM.X && X.StartM.Y == Y.StartM.Y && X.StartM.Z == Y.StartM.Z
			&& X.EndM.X == Y.EndM.X && X.EndM.Y == Y.EndM.Y && X.EndM.Z == Y.EndM.Z && X.PowerW == Y.PowerW && X.OplStartM == Y.OplStartM
			&& X.OplEndM == Y.OplEndM && X.EndReason == Y.EndReason && X.HitElementId == Y.HitElementId;
	}
	for (size_t I = 0; bSame && I < A.Hits.size(); ++I)
	{
		bSame = A.Hits[I].U_M == B.Hits[I].U_M && A.Hits[I].V_M == B.Hits[I].V_M && A.Hits[I].PowerW == B.Hits[I].PowerW && A.Hits[I].RayId == B.Hits[I].RayId;
	}
	HOLO_CHECK(bSame);
	HOLO_CHECK(A.DetectedW == B.DetectedW && A.AbsorbedW == B.AbsorbedW && A.TruncatedW == B.TruncatedW && A.RaysTotal == B.RaysTotal);
	// Output order: primary rays in emission order (RayId of the first segment of each tree increases).
	uint32_t LastPrimary = 0;
	bool bOrdered = true;
	for (const hray::RaySegment& S : A.Segments)
	{
		if (S.ParentRayId == hray::kNoParentRay) { bOrdered = bOrdered && S.RayId >= LastPrimary; LastPrimary = S.RayId; }
	}
	HOLO_CHECK(bOrdered);
}

HOLO_TEST(Optics, SourceSamplingAndInfo)
{
	// Vogel disk: N rays inside the radius with mean r^2 = Rb^2/2 exactly (sum of (k + 0.5)/N = N/2).
	const double Rb = 0.004;
	const hray::RaySource Disk = otd::Collimated(holo::Vec3(1, 2, 3), holo::Vec3(0, 1, 0), Rb, 1000);
	std::vector<hray::SourceRay> Rays;
	HOLO_CHECK(hray::GenerateSourceRays(Disk, Rays) && Rays.size() == 1000);
	double MeanR2 = 0.0;
	bool bInside = true, bParallel = true;
	for (const hray::SourceRay& R : Rays)
	{
		const holo::Vec3 Rel = R.OriginM - holo::Vec3(1, 2, 3);
		MeanR2 += Rel.LengthSquared() / 1000.0;
		bInside = bInside && Rel.Length() <= Rb * (1.0 + 1e-15) && std::fabs(Rel.Y) < 1e-18;
		bParallel = bParallel && R.Direction.Y == 1.0;
	}
	HOLO_CHECK(bInside && bParallel);
	HOLO_CHECK_NEAR(MeanR2, 0.5 * Rb * Rb, 1e-12 * Rb * Rb);
	// Point-source cone: equal solid angle per ray -> mean cos(theta) = (1 + cos(theta_max)) / 2 exactly.
	hray::RaySource Cone;
	Cone.Type = hray::ESourceType::PointSource;
	Cone.HalfAngleRad = 0.2;
	Cone.RayCount = 777;
	HOLO_CHECK(hray::GenerateSourceRays(Cone, Rays) && Rays.size() == 777);
	double MeanCos = 0.0;
	bool bInCone = true;
	for (const hray::SourceRay& R : Rays)
	{
		MeanCos += R.Direction.X / 777.0;
		bInCone = bInCone && R.Direction.X >= std::cos(0.2) - 1e-15 && std::fabs(R.Direction.Length() - 1.0) < 1e-15;
	}
	HOLO_CHECK(bInCone);
	HOLO_CHECK_NEAR(MeanCos, 0.5 * (1.0 + std::cos(0.2)), 1e-14);
	// Fan: endpoints at +-Rb along Up; a single-ray count emits the chief ray.
	HOLO_CHECK(hray::GenerateSourceRays(otd::Collimated(holo::Vec3(), holo::Vec3(1, 0, 0), Rb, 5, hray::ESourcePattern::Fan), Rays) && Rays.size() == 5);
	HOLO_CHECK(Rays.size() == 5 && Rays[0].OriginM.Z == -Rb && Rays[4].OriginM.Z == Rb && Rays[2].OriginM.Z == 0.0);
	HOLO_CHECK(hray::GenerateSourceRays(otd::Collimated(holo::Vec3(), holo::Vec3(1, 0, 0), Rb, 1), Rays) && Rays.size() == 1 && Rays[0].OriginM.Length() == 0.0);

	// Solver contract metadata and resource estimate.
	const holo::SolverInfo Info = hray::GetRayTracerInfo();
	HOLO_CHECK(Info.Id == "ray.nonsequential_cpu" && !Info.Version.empty() && Info.Assumptions.size() >= 5 && Info.Limitations.size() >= 3);
	hray::OpticalSystem Sys;
	hray::RaySource Src;
	hray::TraceSettings Set;
	otd::MultiElementBench(Sys, Src, Set);
	const holo::ResourceEstimate Est = hray::EstimateResources(Sys, Src, Set);
	HOLO_CHECK(Est.bWithinLimits && Est.PeakBytes > 0 && Est.ApproxFlops > 0.0 && !Est.Note.empty());
	Set.MaxInteractionsPerRay = 1000000;
	Set.MaxTotalRays = 100000000;
	HOLO_CHECK(!hray::EstimateResources(Sys, Src, Set).bWithinLimits);
}
