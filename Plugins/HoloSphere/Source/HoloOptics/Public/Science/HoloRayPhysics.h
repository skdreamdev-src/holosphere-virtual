// HOLOSPHERE VIRTUAL - geometric optics physics helpers (CPU reference, float64). Engine-agnostic (ADR-010).
// Every helper is unit-tested individually in HoloTests/Private/Science/TestOpticsPhysics.cpp.
// Direction arguments are expected to be unit vectors; returned directions are unit vectors.
#pragma once

#include "Science/HoloRayTypes.h"

#ifndef HOLOOPTICS_API
#define HOLOOPTICS_API
#endif

namespace holo::ray
{
	/** Specular reflection r = d - 2 (d.n) n. The orientation of Normal does not matter. */
	HOLOOPTICS_API Vec3 Reflect(const Vec3& Direction, const Vec3& Normal);

	/**
	 * Snell refraction n1 sin(theta1) = n2 sin(theta2) in vector form. Normal may face either way; N1 is the index
	 * on the incident side. Returns false (Out untouched) on total internal reflection, which includes the exactly
	 * critical case sin(theta2) = 1 (the grazing refracted ray carries zero power, see FresnelCoefficients).
	 */
	HOLOOPTICS_API bool Refract(const Vec3& Direction, const Vec3& Normal, double N1, double N2, Vec3& OutDirection);

	/** Power reflectances/transmittances at a planar interface between lossless isotropic media. */
	struct FresnelResult
	{
		double Rs = 0.0, Rp = 0.0; // s / p power reflectance
		double Ts = 0.0, Tp = 0.0; // s / p power transmittance, (n2 cos t / n1 cos i) |t|^2 -> Rs + Ts = 1, Rp + Tp = 1
		double R = 0.0, T = 0.0;   // unpolarised averages (Rs + Rp)/2, (Ts + Tp)/2
		double CosThetaT = 0.0;    // cosine of the refraction angle (0 on TIR)
		bool bTotalInternalReflection = false;
	};

	/**
	 * Fresnel equations for unpolarised light. CosThetaI = |cos| of the incidence angle (clamped to [0, 1]).
	 * TIR (including exactly critical incidence) gives R = 1, T = 0. Identical indices give R = 0, T = 1.
	 */
	HOLOOPTICS_API FresnelResult FresnelCoefficients(double N1, double N2, double CosThetaI);

	/**
	 * Ideal thin lens (perfect imaging): with h the in-plane offset of the hit from the lens centre and
	 * a = |d . axis|, the outgoing direction is normalize(d / a - h / f). Consequences: rays through the centre are
	 * undeflected; parallel rays meet at ThinLensFocalPlanePoint (f > 0) or diverge from it (f < 0); works for rays
	 * travelling along either +LensAxis or -LensAxis. Returns Direction unchanged if it is parallel to the lens plane
	 * or FocalLengthM is 0 / non-finite (ValidateSystem rejects f = 0 before any trace).
	 */
	HOLOOPTICS_API Vec3 ThinLensDeflect(const Vec3& Direction, const Vec3& LensAxis, const Vec3& OffsetFromCentreM, double FocalLengthM);

	/** Point where rays of direction d converge after (f > 0) or appear to diverge from (f < 0) the lens: C + d f / |d . axis|. */
	HOLOOPTICS_API Vec3 ThinLensFocalPlanePoint(const Vec3& Direction, const Vec3& LensCentreM, const Vec3& LensAxis, double FocalLengthM);

	/**
	 * Gaussian lens equation 1/f = 1/s + 1/s' ("real is positive"): s > 0 for a real object on the incoming side,
	 * returned s' > 0 for a real image on the outgoing side, s' < 0 for a virtual image on the incoming side.
	 * Returns +infinity for s = f (collimated output), f for an infinite s, and NaN for f = 0 or NaN input.
	 */
	HOLOOPTICS_API double ThinLensImageDistance(double FocalLengthM, double ObjectDistanceM);

	/** Centre of curvature of a spherical mirror: C = vertex - R * axis (R > 0: concave, C on the front side). */
	HOLOOPTICS_API Vec3 SphericalMirrorCentre(const LocalFrame& Frame, double CurvatureRadiusM);

	/** Unit normal pointing out of the reflective (front) face at a point on the sphere: (C - P) / R. */
	HOLOOPTICS_API Vec3 SphericalMirrorFrontNormal(const Vec3& PointM, const Vec3& CentreM, double CurvatureRadiusM);

	/** Line-sphere intersection (unit Direction). Returns false if the line misses; else roots T0 <= T1 (may be negative). */
	HOLOOPTICS_API bool IntersectSphere(const Vec3& OriginM, const Vec3& Direction, const Vec3& CentreM, double RadiusM, double& OutT0, double& OutT1);

	/** True if local lateral (U, V) lies within the element's physical extent (screen for apertures, pixel array for sensors). */
	HOLOOPTICS_API bool IsInsideElementExtent(const ElementSpec& Element, double U, double V);

	/** Apertures only: true if (U, V) lies in the opening (closed boundary: points on the edge pass). */
	HOLOOPTICS_API bool IsInsideApertureOpening(const ElementSpec& Element, double U, double V);

	/** Largest lateral distance of the element's extent from its axis (+infinity for an unbounded aperture screen). */
	HOLOOPTICS_API double ElementMaxLateralExtentM(const ElementSpec& Element);

	/**
	 * Nearest intersection of a ray with an element's surface at parameter T > MinT within the element's extent.
	 * Planar elements: the local X = 0 plane. SphericalMirror: the cap of the sphere containing the vertex.
	 */
	HOLOOPTICS_API bool IntersectElement(const ElementSpec& Element, const LocalFrame& Frame, const Vec3& OriginM, const Vec3& Direction,
		double MinT, double& OutT, Vec3& OutHitM);

	/** Sensor pixel centre coordinate for index I of Count (project grid convention, ADR-003): (I - Count/2) * pitch. */
	HOLOOPTICS_API double SensorPixelCentreM(int Index, int Count, double PitchM);

	/** Maps sensor-local (U, V) to (column, row). Returns false outside the pixel array. */
	HOLOOPTICS_API bool SensorPixelIndex(const ElementSpec& Sensor, double U, double V, int& OutColumn, int& OutRow);

	/**
	 * Thin transmission grating, grooves along the frame's local Z, grating vector along local Y.
	 * Grating equation (conical form): d'_y = d_y + m lambda / (n Lambda), d'_z = d_z, d'_x = sign(d_x) sqrt(1 - d'_y^2 - d'_z^2).
	 * In the plane perpendicular to the grooves this is n sin(theta_m) = n sin(theta_i) + m lambda / Lambda.
	 * Returns false for an evanescent (non-propagating) order, including the grazing boundary d'_x = 0.
	 */
	HOLOOPTICS_API bool GratingOrderDirection(const Vec3& Direction, const LocalFrame& Frame, double PeriodM, double WavelengthM,
		double MediumIndex, int Order, Vec3& OutDirection);
}
