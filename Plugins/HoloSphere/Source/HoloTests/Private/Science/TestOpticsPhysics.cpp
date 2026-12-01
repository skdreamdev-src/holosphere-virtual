// Analytical unit tests for the geometric-optics physics helpers (HoloOptics, holo::ray).
// Every check compares against a closed-form reference or an explicit invariant (VALIDATION_TEST_PLAN acceptance rule).
// Tolerances: unless stated otherwise, double rounding of O(1) quantities gives errors of a few 1e-16; 1e-14 leaves
// a ~50x margin while still catching any formula error (which would show up at >= 1e-6).
#include "Science/HoloTest.h"

#include "Science/HoloRandom.h"
#include "Science/HoloRayPhysics.h"

#include <cmath>
#include <limits>

namespace hray = holo::ray;

namespace holo::optics_physics_test_detail
{
	inline double Deg(double D) { return D * holo::kPi / 180.0; }

	/** Unit direction in the XY plane at angle Theta from +X. */
	inline holo::Vec3 DirXY(double ThetaRad) { return holo::Vec3(std::cos(ThetaRad), std::sin(ThetaRad), 0.0); }

	/** Distance from point Q to the infinite line through P with direction D (unit). */
	inline double PointLineDistance(const holo::Vec3& Q, const holo::Vec3& P, const holo::Vec3& D)
	{
		return (Q - P).Cross(D).Length();
	}

	inline double Sin2(double X) { return std::sin(X) * std::sin(X); }
	inline double Tan2(double X) { return std::tan(X) * std::tan(X); }

	inline holo::Vec3 RandomUnit(holo::Rng& R)
	{
		for (;;)
		{
			const holo::Vec3 V(2.0 * R.NextUniform() - 1.0, 2.0 * R.NextUniform() - 1.0, 2.0 * R.NextUniform() - 1.0);
			const double L = V.Length();
			if (L > 0.1 && L <= 1.0) { return V / L; }
		}
	}
}

namespace opd = holo::optics_physics_test_detail;

HOLO_TEST(Optics, LocalFrameRoundTrip)
{
	// Default pose is the identity frame.
	hray::LocalFrame F;
	HOLO_CHECK(hray::MakeLocalFrame(hray::Pose{}, F));
	HOLO_CHECK(F.X.X == 1.0 && F.Y.Y == 1.0 && F.Z.Z == 1.0);

	// Documented handedness example: Axis = +Y, Up = +Z gives local Y = Up x Axis = -X (right-handed: X x Y = Z).
	HOLO_CHECK(hray::MakeLocalFrame(hray::Pose{ holo::Vec3(1, 2, 3), holo::Vec3(0, 5, 0), holo::Vec3(0, 0, 2) }, F));
	HOLO_CHECK_NEAR(F.X.Y, 1.0, 1e-15);
	HOLO_CHECK_NEAR(F.Y.X, -1.0, 1e-15);
	HOLO_CHECK_NEAR(F.Z.Z, 1.0, 1e-15);

	holo::Rng R(2026);
	for (int I = 0; I < 200; ++I)
	{
		const holo::Vec3 Axis = opd::RandomUnit(R) * (0.5 + R.NextUniform());
		const holo::Vec3 Up = opd::RandomUnit(R);
		const holo::Vec3 Pos(10.0 * R.NextUniform() - 5.0, 10.0 * R.NextUniform() - 5.0, 10.0 * R.NextUniform() - 5.0);
		hray::LocalFrame G;
		if (!hray::MakeLocalFrame(hray::Pose{ Pos, Axis, Up }, G)) { continue; } // Up ~parallel to Axis (measure-zero)
		// Orthonormal and right-handed.
		HOLO_CHECK_NEAR(G.X.Length(), 1.0, 1e-14);
		HOLO_CHECK_NEAR(G.Y.Length(), 1.0, 1e-14);
		HOLO_CHECK_NEAR(G.Z.Length(), 1.0, 1e-14);
		HOLO_CHECK_NEAR(G.X.Dot(G.Y), 0.0, 1e-14);
		HOLO_CHECK_NEAR(G.X.Dot(G.Z), 0.0, 1e-14);
		HOLO_CHECK_NEAR(G.Y.Dot(G.Z), 0.0, 1e-14);
		HOLO_CHECK_NEAR((G.X.Cross(G.Y) - G.Z).Length(), 0.0, 1e-14);
		// X along the axis; Z in the (Axis, Up) plane on Up's side.
		HOLO_CHECK_NEAR((G.X - Axis / Axis.Length()).Length(), 0.0, 1e-14);
		HOLO_CHECK(G.Z.Dot(Up) > 0.0);
		HOLO_CHECK_NEAR(G.Z.Dot(Axis.Cross(Up)), 0.0, 1e-14);
		// Local <-> world round trip for points (|coords| <= ~10 m: 1e-12 m) and directions.
		const holo::Vec3 P(3.0 * R.NextUniform(), -2.0 * R.NextUniform(), 7.0 * R.NextUniform());
		HOLO_CHECK_NEAR((G.ToWorldPoint(G.ToLocalPoint(P)) - P).Length(), 0.0, 1e-12);
		HOLO_CHECK_NEAR((G.ToLocalPoint(G.ToWorldPoint(P)) - P).Length(), 0.0, 1e-12);
		const holo::Vec3 D = opd::RandomUnit(R);
		HOLO_CHECK_NEAR((G.ToWorldDirection(G.ToLocalDirection(D)) - D).Length(), 0.0, 1e-14);
		HOLO_CHECK_NEAR(G.ToLocalPoint(Pos).Length(), 0.0, 1e-14);
	}

	// Invalid poses are rejected.
	HOLO_CHECK(!hray::MakeLocalFrame(hray::Pose{ holo::Vec3(), holo::Vec3(0, 0, 0), holo::Vec3(0, 0, 1) }, F));
	HOLO_CHECK(!hray::MakeLocalFrame(hray::Pose{ holo::Vec3(), holo::Vec3(0, 0, 1), holo::Vec3(0, 0, -3) }, F));
	HOLO_CHECK(!hray::MakeLocalFrame(hray::Pose{ holo::Vec3(std::numeric_limits<double>::quiet_NaN(), 0, 0), holo::Vec3(1, 0, 0), holo::Vec3(0, 0, 1) }, F));
}

HOLO_TEST(Optics, ReflectNormalIncidence)
{
	// Normal incidence: the ray retro-reflects exactly, whichever way the normal faces.
	const holo::Vec3 D(1, 0, 0);
	const holo::Vec3 R1 = hray::Reflect(D, holo::Vec3(-1, 0, 0));
	const holo::Vec3 R2 = hray::Reflect(D, holo::Vec3(1, 0, 0));
	HOLO_CHECK(R1.X == -1.0 && R1.Y == 0.0 && R1.Z == 0.0);
	HOLO_CHECK(R2.X == -1.0 && R2.Y == 0.0 && R2.Z == 0.0);
	// Tilted mirror normal, normal incidence along it.
	const holo::Vec3 N = holo::Vec3(1, 2, -2) / 3.0;
	HOLO_CHECK_NEAR((hray::Reflect(N, N) + N).Length(), 0.0, 1e-15);
}

HOLO_TEST(Optics, ReflectObliqueAngleInEqualsOut)
{
	const holo::Vec3 N(-1, 0, 0);
	for (double ThetaDeg = 5.0; ThetaDeg < 90.0; ThetaDeg += 7.5)
	{
		const double Theta = opd::Deg(ThetaDeg);
		const holo::Vec3 D = opd::DirXY(Theta);
		const holo::Vec3 R = hray::Reflect(D, N);
		// Law of reflection: same angle to the normal, normal component reversed, tangential component kept,
		// reflected ray in the plane of incidence.
		HOLO_CHECK_NEAR(R.Length(), 1.0, 1e-15);
		HOLO_CHECK_NEAR(std::fabs(R.Dot(N)), std::fabs(D.Dot(N)), 1e-15); // cos(angle out) = cos(angle in)
		HOLO_CHECK(R.Dot(N) * D.Dot(N) < 0.0);                            // normal component reversed
		HOLO_CHECK_NEAR(R.X, -std::cos(Theta), 1e-15);
		HOLO_CHECK_NEAR(R.Y, std::sin(Theta), 1e-15);
		HOLO_CHECK_NEAR(R.Dot(D.Cross(N)), 0.0, 1e-15);
	}
	// Random 3D configurations: |d.n| preserved, tangential part preserved.
	holo::Rng Rg(11);
	for (int I = 0; I < 500; ++I)
	{
		const holo::Vec3 D = opd::RandomUnit(Rg);
		const holo::Vec3 Nr = opd::RandomUnit(Rg);
		const holo::Vec3 R = hray::Reflect(D, Nr);
		HOLO_CHECK_NEAR(R.Dot(Nr), -D.Dot(Nr), 1e-14);
		HOLO_CHECK_NEAR(((R - Nr * R.Dot(Nr)) - (D - Nr * D.Dot(Nr))).Length(), 0.0, 1e-14);
	}
}

HOLO_TEST(Optics, SnellRefractionSeveralAngles)
{
	struct Pair { double N1, N2, MaxDeg; };
	// 1.5 -> 1.0 stays below the critical angle (41.81 deg) up to 40 deg.
	const Pair Pairs[] = { { 1.0, 1.5, 89.0 }, { 1.0, 1.333, 89.0 }, { 1.5, 1.0, 40.0 }, { 2.4, 1.0, 24.0 } };
	const double Angles[] = { 0.0, 10.0, 24.0, 30.0, 40.0, 45.0, 60.0, 80.0, 89.0 };
	for (const Pair& Pr : Pairs)
	{
		for (const double A : Angles)
		{
			if (A > Pr.MaxDeg) { continue; }
			const double Th1 = opd::Deg(A);
			const holo::Vec3 D = opd::DirXY(Th1);
			for (const double NormalSign : { 1.0, -1.0 })
			{
				holo::Vec3 T;
				HOLO_CHECK(hray::Refract(D, holo::Vec3(NormalSign, 0, 0), Pr.N1, Pr.N2, T));
				// n1 sin(theta1) = n2 sin(theta2), transmitted forward, in the plane of incidence, unit length.
				HOLO_CHECK_NEAR(Pr.N1 * std::sin(Th1), Pr.N2 * T.Y, 1e-14);
				HOLO_CHECK(T.X > 0.0);
				HOLO_CHECK_NEAR(T.Z, 0.0, 1e-15);
				HOLO_CHECK_NEAR(T.Length(), 1.0, 1e-15);
				HOLO_CHECK_NEAR(std::asin(T.Y), std::asin(Pr.N1 * std::sin(Th1) / Pr.N2), 1e-12);
			}
		}
	}
	// Normal incidence is undeflected.
	holo::Vec3 T;
	HOLO_CHECK(hray::Refract(holo::Vec3(1, 0, 0), holo::Vec3(1, 0, 0), 1.0, 1.7, T));
	HOLO_CHECK(T.X == 1.0 && T.Y == 0.0 && T.Z == 0.0);
}

HOLO_TEST(Optics, TotalInternalReflectionAndCriticalAngle)
{
	const double N1 = 1.5, N2 = 1.0;
	const double ThC = std::asin(N2 / N1); // 41.81 deg
	holo::Vec3 T;
	// Beyond the critical angle: no refracted ray, R = 1.
	HOLO_CHECK(!hray::Refract(opd::DirXY(ThC + 1e-6), holo::Vec3(1, 0, 0), N1, N2, T));
	HOLO_CHECK(!hray::Refract(opd::DirXY(opd::Deg(60.0)), holo::Vec3(1, 0, 0), N1, N2, T));
	const hray::FresnelResult Above = hray::FresnelCoefficients(N1, N2, std::cos(ThC + 1e-6));
	HOLO_CHECK(Above.bTotalInternalReflection && Above.R == 1.0 && Above.T == 0.0);

	// Just below: refraction near 90 deg (sin theta2 = n1/n2 sin(thetaC - 1e-6) -> 1 - O(1e-6)) and R close to 1.
	HOLO_CHECK(hray::Refract(opd::DirXY(ThC - 1e-6), holo::Vec3(1, 0, 0), N1, N2, T));
	HOLO_CHECK_NEAR(T.Y, N1 * std::sin(ThC - 1e-6) / N2, 1e-12);
	HOLO_CHECK(T.Y > 0.999995);
	const hray::FresnelResult Below = hray::FresnelCoefficients(N1, N2, std::cos(ThC - 1e-6));
	HOLO_CHECK(!Below.bTotalInternalReflection);
	HOLO_CHECK(Below.R > 0.99 && Below.R < 1.0);

	// Exactly critical, constructed without rounding: n1 = 2, n2 = 1, sin(theta1) = 0.5 exactly -> sin(theta2) = 1.
	// Refract treats it as TIR (the grazing refracted ray would carry zero power).
	const holo::Vec3 Dc(std::sqrt(0.75), 0.5, 0.0);
	HOLO_CHECK(!hray::Refract(Dc, holo::Vec3(1, 0, 0), 2.0, 1.0, T));
	// Fresnel at the critical angle: R = 1. Near thetaC, 1 - R ~ sqrt(thetaC - theta), so a rounding error of ~1e-16
	// in cos^2 can leave 1 - R ~ 1e-8; 1e-6 is a safe bound that still proves continuity to R = 1.
	const hray::FresnelResult Crit = hray::FresnelCoefficients(2.0, 1.0, std::sqrt(0.75));
	HOLO_CHECK(Crit.R >= 1.0 - 1e-6 && Crit.R <= 1.0);
	HOLO_CHECK_NEAR(Crit.R + Crit.T, 1.0, 1e-14);
}

HOLO_TEST(Optics, FresnelLimitsAndEnergy)
{
	// Normal incidence: R = ((n1 - n2) / (n1 + n2))^2 for both polarisations and both directions.
	for (const double Na : { 1.0, 1.5 })
	{
		const double Nb = (Na == 1.0) ? 1.5 : 1.0;
		const hray::FresnelResult F = hray::FresnelCoefficients(Na, Nb, 1.0);
		const double Expected = ((Na - Nb) / (Na + Nb)) * ((Na - Nb) / (Na + Nb)); // 0.04
		HOLO_CHECK_NEAR(F.Rs, Expected, 1e-15);
		HOLO_CHECK_NEAR(F.Rp, Expected, 1e-15);
		HOLO_CHECK_NEAR(F.R, 0.04, 1e-15);
		HOLO_CHECK_NEAR(F.T, 0.96, 1e-15);
	}
	// Grazing incidence (n1 < n2): R -> 1. Exactly grazing gives R = 1; monotonic approach.
	const hray::FresnelResult G0 = hray::FresnelCoefficients(1.0, 1.5, 0.0);
	HOLO_CHECK(G0.Rs == 1.0 && G0.Rp == 1.0 && G0.T == 0.0);
	const double R2 = hray::FresnelCoefficients(1.0, 1.5, 1e-2).R;
	const double R4 = hray::FresnelCoefficients(1.0, 1.5, 1e-4).R;
	const double R6 = hray::FresnelCoefficients(1.0, 1.5, 1e-6).R;
	HOLO_CHECK(R2 < R4 && R4 < R6 && R6 < 1.0);
	// Small-angle expansion: 1 - Rs ~ 4 n1 cos(i) / (n2 cos t), 1 - Rp ~ 4 n2 cos(i) / (n1 cos t); average < 1e-5 at cos i = 1e-6.
	HOLO_CHECK(1.0 - R6 < 1e-5);

	// Brewster angle tan(thetaB) = n2/n1: Rp = 0; Rs = ((n2^2 - n1^2)/(n1^2 + n2^2))^2 there.
	for (const double Na : { 1.0, 1.5 })
	{
		const double Nb = (Na == 1.0) ? 1.5 : 1.0;
		const double ThB = std::atan(Nb / Na);
		const hray::FresnelResult B = hray::FresnelCoefficients(Na, Nb, std::cos(ThB));
		HOLO_CHECK_NEAR(B.Rp, 0.0, 1e-15);
		const double RsB = (Nb * Nb - Na * Na) / (Na * Na + Nb * Nb);
		HOLO_CHECK_NEAR(B.Rs, RsB * RsB, 1e-14);
	}

	// Energy conservation Rs + Ts = Rp + Tp = R + T = 1 (Ts, Tp are computed from the amplitude transmission
	// coefficients, so this is a real invariant), and agreement with the independent angle forms
	// Rs = sin^2(ti - tt)/sin^2(ti + tt), Rp = tan^2(ti - tt)/tan^2(ti + tt).
	const double Pairs[][2] = { { 1.0, 1.5 }, { 1.5, 1.0 }, { 1.0, 2.4 }, { 1.333, 1.0 }, { 1.0, 1.0001 } };
	for (const auto& Pr : Pairs)
	{
		for (int K = 1; K < 90; ++K)
		{
			const double Ti = opd::Deg(static_cast<double>(K));
			const double SinT = Pr[0] * std::sin(Ti) / Pr[1];
			const hray::FresnelResult F = hray::FresnelCoefficients(Pr[0], Pr[1], std::cos(Ti));
			HOLO_CHECK_NEAR(F.Rs + F.Ts, 1.0, 1e-14);
			HOLO_CHECK_NEAR(F.Rp + F.Tp, 1.0, 1e-14);
			HOLO_CHECK_NEAR(F.R + F.T, 1.0, 1e-14);
			if (SinT >= 1.0) { HOLO_CHECK(F.bTotalInternalReflection); continue; }
			const double Tt = std::asin(SinT);
			HOLO_CHECK_NEAR(F.Rs, opd::Sin2(Ti - Tt) / opd::Sin2(Ti + Tt), 1e-12);
			HOLO_CHECK_NEAR(F.Rp, opd::Tan2(Ti - Tt) / opd::Tan2(Ti + Tt), 1e-12);
		}
	}
	// Index-matched interface: no reflection.
	const hray::FresnelResult M = hray::FresnelCoefficients(1.5, 1.5, 0.3);
	HOLO_CHECK(M.R == 0.0 && M.T == 1.0);
}

HOLO_TEST(Optics, ThinLensDeflectionHelper)
{
	const holo::Vec3 A(1, 0, 0);
	const holo::Vec3 C(0.2, -0.1, 0.05);
	const double Fs[] = { 0.1, -0.1, 0.25 };
	const holo::Vec3 Dirs[] = { holo::Vec3(1, 0, 0), opd::DirXY(opd::Deg(3.0)), holo::Vec3(0.95, 0.2, -0.1) / holo::Vec3(0.95, 0.2, -0.1).Length() };
	const holo::Vec3 Offsets[] = { holo::Vec3(0, 0.004, 0), holo::Vec3(0, -0.007, 0.003), holo::Vec3(0, 0.01, -0.01) };
	for (const double F : Fs)
	{
		for (const holo::Vec3& D : Dirs)
		{
			// Ray through the centre is undeflected.
			HOLO_CHECK_NEAR((hray::ThinLensDeflect(D, A, holo::Vec3(), F) - D).Length(), 0.0, 1e-15);
			const holo::Vec3 Focus = hray::ThinLensFocalPlanePoint(D, C, A, F);
			// The focal point lies on the focal plane x = f (in the lens frame).
			HOLO_CHECK_NEAR((Focus - C).Dot(A), F / std::fabs(D.Dot(A)) * D.Dot(A), 1e-15);
			for (const holo::Vec3& H : Offsets)
			{
				const holo::Vec3 Out = hray::ThinLensDeflect(D, A, H, F);
				HOLO_CHECK_NEAR(Out.Length(), 1.0, 1e-15);
				HOLO_CHECK(Out.Dot(A) > 0.0); // keeps travelling forward
				// Parallel rays pass through (f > 0) or appear to come from (f < 0) the same focal-plane point:
				// distance from the focal point to the outgoing line (scale ~0.1 m -> rounding ~1e-17 m).
				HOLO_CHECK_NEAR(opd::PointLineDistance(Focus, C + H, Out), 0.0, 1e-15);
				// f > 0: the focus is ahead of the lens along the ray; f < 0: behind it (virtual).
				const double Along = (Focus - (C + H)).Dot(Out);
				HOLO_CHECK(F > 0.0 ? Along > 0.0 : Along < 0.0);
			}
		}
	}
	// Exact paraxial form for an axial ray: out ~ (1, -h_y/f, -h_z/f).
	const holo::Vec3 Out = hray::ThinLensDeflect(holo::Vec3(1, 0, 0), A, holo::Vec3(0, 0.01, 0.02), 0.1);
	HOLO_CHECK_NEAR(Out.Y / Out.X, -0.1, 1e-15);
	HOLO_CHECK_NEAR(Out.Z / Out.X, -0.2, 1e-15);
	// Rays travelling against the axis are focused on the -axis side at distance f.
	const holo::Vec3 Back(-1, 0, 0);
	const holo::Vec3 OutB = hray::ThinLensDeflect(Back, A, holo::Vec3(0, 0.01, 0), 0.1);
	HOLO_CHECK(OutB.X < 0.0);
	const holo::Vec3 FocusB = hray::ThinLensFocalPlanePoint(Back, holo::Vec3(), A, 0.1);
	HOLO_CHECK_NEAR(FocusB.X, -0.1, 1e-15);
	HOLO_CHECK_NEAR(opd::PointLineDistance(FocusB, holo::Vec3(0, 0.01, 0), OutB), 0.0, 1e-15);
}

HOLO_TEST(Optics, ThinLensImageDistance)
{
	// Sign convention: s > 0 real object before the lens, s' > 0 real image after it, s' < 0 virtual image.
	HOLO_CHECK_NEAR(hray::ThinLensImageDistance(0.1, 0.3), 0.15, 1e-15);
	HOLO_CHECK_NEAR(hray::ThinLensImageDistance(0.1, 0.2), 0.2, 1e-15);   // 2f - 2f imaging
	HOLO_CHECK_NEAR(hray::ThinLensImageDistance(0.1, 0.05), -0.1, 1e-15); // object inside f: virtual image
	HOLO_CHECK_NEAR(hray::ThinLensImageDistance(-0.1, 0.3), -0.075, 1e-15); // diverging lens: virtual image
	HOLO_CHECK_NEAR(hray::ThinLensImageDistance(0.1, std::numeric_limits<double>::infinity()), 0.1, 0.0);
	HOLO_CHECK(std::isinf(hray::ThinLensImageDistance(0.1, 0.1)));
	HOLO_CHECK(std::isnan(hray::ThinLensImageDistance(0.0, 0.3)));
	// Lens equation 1/f = 1/s + 1/s' over a sweep (relative rounding ~1e-15).
	for (int K = 1; K <= 40; ++K)
	{
		const double S = 0.013 * K;
		for (const double F : { 0.1, -0.07, 0.5 })
		{
			if (std::fabs(S - F) < 1e-9) { continue; }
			const double Sp = hray::ThinLensImageDistance(F, S);
			HOLO_CHECK_NEAR((1.0 / S + 1.0 / Sp) * F, 1.0, 1e-12);
		}
	}
}

HOLO_TEST(Optics, SphericalMirrorGeometry)
{
	// Line-sphere roots: origin (-2,0,0) along +X through a unit sphere at the origin -> t = 1 and 3.
	double T0 = 0.0, T1 = 0.0;
	HOLO_CHECK(hray::IntersectSphere(holo::Vec3(-2, 0, 0), holo::Vec3(1, 0, 0), holo::Vec3(), 1.0, T0, T1));
	HOLO_CHECK_NEAR(T0, 1.0, 1e-15);
	HOLO_CHECK_NEAR(T1, 3.0, 1e-15);
	HOLO_CHECK(!hray::IntersectSphere(holo::Vec3(-2, 1.5, 0), holo::Vec3(1, 0, 0), holo::Vec3(), 1.0, T0, T1));

	for (const double R : { 0.5, -0.5 })
	{
		hray::ElementSpec M;
		M.Id = "m";
		M.Type = hray::EElementType::SphericalMirror;
		M.Pose.PositionM = holo::Vec3(1, 0, 0);
		M.CurvatureRadiusM = R;
		M.ApertureRadiusM = 0.1;
		hray::LocalFrame F;
		HOLO_CHECK(hray::MakeLocalFrame(M.Pose, F));
		const holo::Vec3 C = hray::SphericalMirrorCentre(F, R);
		HOLO_CHECK_NEAR(C.X, 1.0 - R, 0.0); // concave: centre in front (x = 0.5); convex: behind (x = 1.5)
		// Vertex normal points out of the reflective face towards incoming light (-X) for both signs.
		const holo::Vec3 Nv = hray::SphericalMirrorFrontNormal(holo::Vec3(1, 0, 0), C, R);
		HOLO_CHECK_NEAR((Nv - holo::Vec3(-1, 0, 0)).Length(), 0.0, 1e-15);
		// A ray parallel to the axis at height h, starting at x = 0, hits the vertex-side cap at
		// x = Cx + sign(R) sqrt(R^2 - h^2) (the far cap of the concave sphere at x ~ 0 is rejected).
		for (const double H : { 0.0, 0.01, -0.05, 0.09 })
		{
			double T = 0.0;
			holo::Vec3 P;
			HOLO_CHECK(hray::IntersectElement(M, F, holo::Vec3(0, H, 0), holo::Vec3(1, 0, 0), hray::kSurfaceEpsilonM, T, P));
			const double Xh = C.X + (R > 0.0 ? 1.0 : -1.0) * std::sqrt(R * R - H * H);
			HOLO_CHECK_NEAR(P.X, Xh, 1e-15);
			HOLO_CHECK_NEAR(T, Xh, 1e-15);
			HOLO_CHECK_NEAR((P - C).Length(), std::fabs(R), 1e-15);
			// Front normal is (C - P)/R: the incoming ray meets the front face (d . n < 0).
			HOLO_CHECK(holo::Vec3(1, 0, 0).Dot(hray::SphericalMirrorFrontNormal(P, C, R)) < 0.0);
		}
		// Outside the clear aperture: miss.
		double T = 0.0;
		holo::Vec3 P;
		HOLO_CHECK(!hray::IntersectElement(M, F, holo::Vec3(0, 0.11, 0), holo::Vec3(1, 0, 0), hray::kSurfaceEpsilonM, T, P));
	}
}

HOLO_TEST(Optics, GratingEquationHelper)
{
	hray::LocalFrame F; // identity: grooves along +Z, grating vector along +Y
	const double Lambda = 500e-9, Period = 2e-6; // lambda / Period = 0.25
	holo::Vec3 Out;
	// Normal incidence: sin(theta_m) = m lambda / Period.
	for (int M = -3; M <= 3; ++M)
	{
		HOLO_CHECK(hray::GratingOrderDirection(holo::Vec3(1, 0, 0), F, Period, Lambda, 1.0, M, Out));
		HOLO_CHECK_NEAR(Out.Y, 0.25 * M, 1e-15);
		HOLO_CHECK_NEAR(Out.Z, 0.0, 0.0);
		HOLO_CHECK_NEAR(Out.X, std::sqrt(1.0 - 0.0625 * M * M), 1e-15);
	}
	// |m| = 4 reaches sin = 1 exactly (grazing, non-propagating) and |m| = 5 is evanescent.
	HOLO_CHECK(!hray::GratingOrderDirection(holo::Vec3(1, 0, 0), F, Period, Lambda, 1.0, 4, Out));
	HOLO_CHECK(!hray::GratingOrderDirection(holo::Vec3(1, 0, 0), F, Period, Lambda, 1.0, -5, Out));
	// Oblique incidence in the plane perpendicular to the grooves: sin(theta_m) = sin(theta_i) + m lambda / Period.
	const double Ti = opd::Deg(20.0);
	for (int M = -2; M <= 2; ++M)
	{
		HOLO_CHECK(hray::GratingOrderDirection(opd::DirXY(Ti), F, Period, Lambda, 1.0, M, Out));
		HOLO_CHECK_NEAR(Out.Y, std::sin(Ti) + 0.25 * M, 1e-15);
	}
	// Order 0 leaves the direction unchanged; a medium index n scales the deflection: n sin(theta) = m lambda / Period.
	HOLO_CHECK(hray::GratingOrderDirection(opd::DirXY(Ti), F, Period, Lambda, 1.0, 0, Out));
	HOLO_CHECK_NEAR((Out - opd::DirXY(Ti)).Length(), 0.0, 1e-15);
	HOLO_CHECK(hray::GratingOrderDirection(holo::Vec3(1, 0, 0), F, Period, Lambda, 1.33, 1, Out));
	HOLO_CHECK_NEAR(1.33 * Out.Y, 0.25, 1e-15);
	// Conical incidence: the component along the grooves is preserved.
	const holo::Vec3 Dc = holo::Vec3(0.9, 0.1, 0.3) / holo::Vec3(0.9, 0.1, 0.3).Length();
	HOLO_CHECK(hray::GratingOrderDirection(Dc, F, Period, Lambda, 1.0, 1, Out));
	HOLO_CHECK_NEAR(Out.Z, Dc.Z, 1e-15);
	HOLO_CHECK_NEAR(Out.Y, Dc.Y + 0.25, 1e-15);
	HOLO_CHECK_NEAR(Out.Length(), 1.0, 1e-15);
	// Rays travelling against the axis stay on their side.
	HOLO_CHECK(hray::GratingOrderDirection(holo::Vec3(-1, 0, 0), F, Period, Lambda, 1.0, 1, Out));
	HOLO_CHECK(Out.X < 0.0);
	// Rotated grooves: Axis +X, Up +Y -> local Y = Up x Axis = -Z, so order +1 deflects towards -Z.
	hray::LocalFrame G;
	HOLO_CHECK(hray::MakeLocalFrame(hray::Pose{ holo::Vec3(), holo::Vec3(1, 0, 0), holo::Vec3(0, 1, 0) }, G));
	HOLO_CHECK(hray::GratingOrderDirection(holo::Vec3(1, 0, 0), G, Period, Lambda, 1.0, 1, Out));
	HOLO_CHECK_NEAR(Out.Z, -0.25, 1e-15);
	HOLO_CHECK_NEAR(Out.Y, 0.0, 1e-15);
}

HOLO_TEST(Optics, SensorPixelConventionAndExtents)
{
	// Project grid convention (ADR-003): pixel i of N is centred at (i - N/2) * pitch (integer division).
	HOLO_CHECK_NEAR(hray::SensorPixelCentreM(0, 4, 1.0), -2.0, 0.0);
	HOLO_CHECK_NEAR(hray::SensorPixelCentreM(2, 4, 1.0), 0.0, 0.0);
	HOLO_CHECK_NEAR(hray::SensorPixelCentreM(3, 4, 1.0), 1.0, 0.0);
	HOLO_CHECK_NEAR(hray::SensorPixelCentreM(2, 5, 1.0), 0.0, 0.0);
	hray::ElementSpec S;
	S.Type = hray::EElementType::Sensor;
	S.PixelsX = 4;
	S.PixelsY = 5;
	S.PixelPitchM = 1.0;
	int C = -1, R = -1;
	struct Case { double U; int Col; };
	const Case Cases[] = { { 0.0, 2 }, { 0.49, 2 }, { 0.5, 3 }, { -0.5, 2 }, { -0.51, 1 }, { 1.49, 3 }, { -2.5, 0 } };
	for (const Case& K : Cases)
	{
		HOLO_CHECK(hray::SensorPixelIndex(S, K.U, 0.0, C, R));
		HOLO_CHECK_MSG(C == K.Col && R == 2, "U = %g -> col %d row %d, expected col %d row 2", K.U, C, R, K.Col);
	}
	HOLO_CHECK(!hray::SensorPixelIndex(S, 1.5, 0.0, C, R));   // right edge excluded (half-open)
	HOLO_CHECK(!hray::SensorPixelIndex(S, -2.51, 0.0, C, R));
	HOLO_CHECK(hray::SensorPixelIndex(S, 0.0, 2.49, C, R) && R == 4);
	HOLO_CHECK(!hray::SensorPixelIndex(S, 0.0, 2.5, C, R));
	HOLO_CHECK(hray::IsInsideElementExtent(S, -2.5, -2.5) && !hray::IsInsideElementExtent(S, 1.6, 0.0));

	// Shapes and aperture rules.
	hray::ElementSpec L;
	L.Type = hray::EElementType::ThinLens;
	L.ApertureRadiusM = 1.0;
	HOLO_CHECK(hray::IsInsideElementExtent(L, 0.6, 0.8) && !hray::IsInsideElementExtent(L, 0.6, 0.81));
	L.Shape = hray::EShape::Rectangle;
	L.WidthM = 2.0;
	L.HeightM = 1.0;
	HOLO_CHECK(hray::IsInsideElementExtent(L, 1.0, 0.5) && !hray::IsInsideElementExtent(L, 1.0, 0.51));
	HOLO_CHECK_NEAR(hray::ElementMaxLateralExtentM(L), std::sqrt(1.25), 1e-15);
	hray::ElementSpec A;
	A.Type = hray::EElementType::CircularAperture;
	A.ApertureRadiusM = 0.5;
	HOLO_CHECK(hray::IsInsideElementExtent(A, 100.0, -100.0)); // unbounded screen
	HOLO_CHECK(hray::IsInsideApertureOpening(A, 0.3, 0.4) && !hray::IsInsideApertureOpening(A, 0.3, 0.41));
	A.ScreenHalfSizeM = 1.0;
	HOLO_CHECK(hray::IsInsideElementExtent(A, 1.0, -1.0) && !hray::IsInsideElementExtent(A, 1.01, 0.0));
	A.Type = hray::EElementType::RectangularAperture;
	A.WidthM = 0.2;
	A.HeightM = 0.6;
	HOLO_CHECK(hray::IsInsideApertureOpening(A, 0.1, 0.3) && !hray::IsInsideApertureOpening(A, 0.11, 0.0));

	// Planar intersection: parallel rays and rays behind the start miss; MinT excludes the start point.
	hray::LocalFrame F;
	F.OriginM = holo::Vec3(1, 0, 0);
	double T = 0.0;
	holo::Vec3 P;
	L.Shape = hray::EShape::Circle;
	HOLO_CHECK(hray::IntersectElement(L, F, holo::Vec3(), holo::Vec3(1, 0, 0), hray::kSurfaceEpsilonM, T, P) && T == 1.0);
	HOLO_CHECK(!hray::IntersectElement(L, F, holo::Vec3(), holo::Vec3(0, 1, 0), hray::kSurfaceEpsilonM, T, P));
	HOLO_CHECK(!hray::IntersectElement(L, F, holo::Vec3(2, 0, 0), holo::Vec3(1, 0, 0), hray::kSurfaceEpsilonM, T, P));
	HOLO_CHECK(!hray::IntersectElement(L, F, holo::Vec3(1, 0, 0), holo::Vec3(1, 0, 0), hray::kSurfaceEpsilonM, T, P));
}
