// HOLOSPHERE VIRTUAL - geometric (ray) optics data model. Engine-agnostic (ADR-010): no Unreal headers.
// Conventions are documented in Documentation/Science/GEOMETRIC_OPTICS_IMPLEMENTATION.md. Summary:
//  * Right-handed solver frame, SI metres, +X default optical axis, +Z up (ADR-003).
//  * Element local frame: local +X = Pose.Axis (normalised), local +Z = Pose.Up orthogonalised against the axis,
//    local +Y = local Z x local X (= Up x Axis for an orthogonal Up). (X, Y, Z) is right-handed: X x Y = Z.
//  * Every element's functional surface lies in its local X = 0 plane (the vertex plane for a spherical mirror).
//    Lateral surface coordinates are (U, V) = (local Y, local Z).
//  * "Front" of a one-sided element (mirrors, sensor) is the -Axis side: light travelling along +Axis
//    (Direction . Axis > 0) hits the front. With default poses every element works for a beam along +X.
#pragma once

#include "Science/HoloDiagnostics.h"
#include "Science/HoloScienceTypes.h"
#include "Science/HoloSolverContract.h"

#include <cstdint>
#include <string>
#include <vector>

#ifndef HOLOOPTICS_API
#define HOLOOPTICS_API
#endif

namespace holo::ray
{
	/** ParentRayId of primary (source) rays. */
	inline constexpr uint32_t kNoParentRay = 0xFFFFFFFFu;

	/** Minimum ray parameter (m) accepted for an intersection, to avoid re-hitting the surface just left. */
	inline constexpr double kSurfaceEpsilonM = 1e-9;

	/** |cos(incidence)| below this (incidence > 89.94 deg) counts as grazing incidence and is diagnosed. */
	inline constexpr double kGrazingCos = 1e-3;

	/** Element placement. Axis = surface normal / optical axis; Up fixes the roll (must not be parallel to Axis). */
	struct Pose
	{
		Vec3 PositionM;
		Vec3 Axis{ 1.0, 0.0, 0.0 };
		Vec3 Up{ 0.0, 0.0, 1.0 };
	};

	/** Orthonormal right-handed frame built from a Pose (see MakeLocalFrame). */
	struct LocalFrame
	{
		Vec3 OriginM;
		Vec3 X{ 1.0, 0.0, 0.0 };
		Vec3 Y{ 0.0, 1.0, 0.0 };
		Vec3 Z{ 0.0, 0.0, 1.0 };

		Vec3 ToLocalPoint(const Vec3& WorldM) const { const Vec3 R = WorldM - OriginM; return { R.Dot(X), R.Dot(Y), R.Dot(Z) }; }
		Vec3 ToWorldPoint(const Vec3& LocalM) const { return OriginM + X * LocalM.X + Y * LocalM.Y + Z * LocalM.Z; }
		Vec3 ToLocalDirection(const Vec3& WorldDir) const { return { WorldDir.Dot(X), WorldDir.Dot(Y), WorldDir.Dot(Z) }; }
		Vec3 ToWorldDirection(const Vec3& LocalDir) const { return X * LocalDir.X + Y * LocalDir.Y + Z * LocalDir.Z; }
	};

	/**
	 * Builds the element frame: X = normalize(Axis), Z = normalize(Up - (Up.X) X), Y = Z x X.
	 * Returns false (Out untouched) for non-finite input, a zero-length axis, or an Up (anti)parallel to the axis.
	 */
	HOLOOPTICS_API bool MakeLocalFrame(const Pose& InPose, LocalFrame& Out);

	enum class EElementType : unsigned char
	{
		ThinLens,            // ideal thin lens, two-sided, lossless
		PlaneMirror,         // one-sided: reflects on the front (-Axis side), back side absorbs
		SphericalMirror,     // one-sided spherical cap, vertex at Pose.PositionM
		CircularAperture,    // opaque screen with a circular opening (ApertureRadiusM)
		RectangularAperture, // opaque screen with a rectangular opening (WidthM x HeightM)
		BeamSplitter,        // zero-thickness plate: transmits T, reflects R, absorbs 1 - T - R (two-sided)
		Grating,             // thin transmission grating, grooves along local Z (two-sided)
		Sensor,              // one-sided pixel detector; extent = pixel array
		RefractiveInterface, // planar interface IndexBefore (-Axis side) | IndexAfter (+Axis side), unpolarised Fresnel
		Block                // opaque absorber (two-sided)
	};

	/** Outline of an element's finite clear aperture (not used by apertures, whose type fixes the opening, or sensors). */
	enum class EShape : unsigned char { Circle, Rectangle };

	/**
	 * One optical element. Only the fields relevant to Type are read (see per-field comments).
	 * Extent rule: CircularAperture/RectangularAperture -> opaque screen of half-size ScreenHalfSizeM (0 = unbounded
	 * plane) with the opening given by the type; Sensor -> its pixel array; every other type -> Shape
	 * (Circle: ApertureRadiusM, Rectangle: WidthM along local Y x HeightM along local Z). Rays outside the extent miss.
	 */
	struct ElementSpec
	{
		std::string Id;                       // unique, non-empty
		EElementType Type = EElementType::Block;
		holo::ray::Pose Pose;
		EShape Shape = EShape::Circle;
		double ApertureRadiusM = 0.0127;      // Circle shapes; CircularAperture opening radius
		double WidthM = 0.0254;               // Rectangle shapes; RectangularAperture opening width (local Y)
		double HeightM = 0.0254;              // Rectangle shapes; RectangularAperture opening height (local Z)
		double ScreenHalfSizeM = 0.0;         // apertures: half-size of the square opaque screen; 0 = unbounded plane
		double FocalLengthM = 0.1;            // ThinLens: != 0, negative = diverging
		double CurvatureRadiusM = 0.2;        // SphericalMirror: signed, > 0 concave towards light arriving along +Axis
		double Reflectivity = 0.99;           // PlaneMirror/SphericalMirror power reflectivity [0,1]; rest absorbed
		double Transmission = 0.5;            // BeamSplitter power transmission [0,1]
		double Reflection = 0.5;              // BeamSplitter power reflection [0,1], T + R <= 1, absorption = 1 - T - R
		double GratingPeriodM = 1e-5;         // Grating period (grating vector along local Y)
		std::vector<int> Orders{ -1, 0, 1 };  // Grating orders to trace (distinct)
		std::vector<double> OrderEfficiencies;// Grating: empty = equal split among propagating orders; else one per order
		double IndexBefore = 1.0;             // RefractiveInterface: index on the -Axis side
		double IndexAfter = 1.5;              // RefractiveInterface: index on the +Axis side
		int PixelsX = 256;                    // Sensor columns (along local Y = U)
		int PixelsY = 256;                    // Sensor rows (along local Z = V)
		double PixelPitchM = 2e-5;            // Sensor pixel pitch (square pixels)
	};

	struct OpticalSystem
	{
		std::vector<ElementSpec> Elements;
		double MediumIndex = 1.0; // refractive index of the surrounding uniform medium (rays start in it)
	};

	enum class ESourceType : unsigned char { CollimatedBundle, PointSource, SingleRay };

	/**
	 * Deterministic sampling pattern.
	 * Uniform: Vogel (golden-angle) spiral - equal area per ray on the bundle disk (collimated) or equal solid angle
	 *          per ray in the cone (point source). RayCount = 1 emits the chief ray.
	 * Fan: rays equally spaced along the source's local Z (Up) in the meridional plane spanned by Direction and Up.
	 */
	enum class ESourcePattern : unsigned char { Uniform, Fan };

	struct RaySource
	{
		ESourceType Type = ESourceType::CollimatedBundle;
		ESourcePattern Pattern = ESourcePattern::Uniform;
		Vec3 OriginM;                      // bundle centre / point-source position / single-ray start
		Vec3 Direction{ 1.0, 0.0, 0.0 };   // chief-ray direction (normalised internally)
		Vec3 Up{ 0.0, 0.0, 1.0 };          // orients the fan plane and spiral; must not be parallel to Direction
		double WavelengthM = 532e-9;       // vacuum wavelength
		double PowerW = 1e-3;              // total power, split equally among emitted rays
		int RayCount = 61;                 // ignored by SingleRay (always 1 ray)
		double BeamRadiusM = 5e-3;         // CollimatedBundle radius (>= 0)
		double HalfAngleRad = 0.05;        // PointSource cone half-angle, [0, pi/2]
	};

	struct TraceSettings
	{
		int MaxInteractionsPerRay = 64;      // counted along the lineage from the source (children inherit the count)
		int MaxTotalRays = 200000;           // primary + child rays; primaries must fit (validation error otherwise)
		double MinRelativePower = 1e-9;      // child/continuing rays below this fraction of the primary ray power are culled
		double MaxPathLengthM = 100.0;       // cumulative geometric path length per lineage
		bool bRecordSegments = true;         // false: skip RaySegment output (energy, hits and images still computed)
		uint64_t MaxMemoryBytes = kDefaultMaxSolverBytes; // validation rejects runs whose upper-bound estimate exceeds this
	};

	/** Why a segment ended. */
	enum class ETermination : unsigned char
	{
		ContinueAtElement,       // ended at an element; light continues (same RayId, or child rays at a split)
		Absorbed,                // absorbed (block, mirror back side, sensor back side, zero-efficiency element)
		BlockedByAperture,       // hit the opaque screen of an aperture
		DetectedBySensor,        // detected on a sensor front face
		Escaped,                 // left the system without further intersections (segment drawn to the path limit)
		TotalInternalReflection, // total internal reflection at a RefractiveInterface; the reflected ray continues
		MaxInteractions,         // MaxInteractionsPerRay reached: remaining power truncated
		BelowMinPower,           // every outgoing ray fell below MinRelativePower: power truncated
		MaxPathLength,           // next element lies beyond MaxPathLengthM: power truncated
		MaxTotalRays             // MaxTotalRays reached: child rays could not be created, power truncated
	};

	struct RaySegment
	{
		uint32_t RayId = 0;
		uint32_t ParentRayId = kNoParentRay;
		Vec3 StartM;
		Vec3 EndM;
		double PowerW = 0.0;        // power carried along this segment
		double OplStartM = 0.0;     // optical path length from the source at StartM
		double OplEndM = 0.0;       // = OplStartM + MediumIndex * |EndM - StartM|
		double WavelengthM = 0.0;   // vacuum wavelength
		double MediumIndex = 1.0;   // refractive index along this segment
		ETermination EndReason = ETermination::Escaped;
		int32_t HitElementIndex = -1; // index into OpticalSystem::Elements, -1 if none
		std::string HitElementId;     // empty if none
	};

	struct SensorHit
	{
		std::string SensorId;
		int32_t SensorIndex = -1;   // index into OpticalSystem::Elements
		double U_M = 0.0;           // local Y of the hit on the sensor
		double V_M = 0.0;           // local Z of the hit on the sensor
		double PowerW = 0.0;
		double OplM = 0.0;
		uint32_t RayId = 0;
		Vec3 DirectionWorld;
		int32_t PixelX = 0;         // column
		int32_t PixelY = 0;         // row
	};

	/** Ray hit map: PowerW[Row * PixelsX + Col]; pixel (c, r) is centred at U = (c - PixelsX/2) * pitch (integer division). */
	struct SensorImage
	{
		std::string SensorId;
		int PixelsX = 0;
		int PixelsY = 0;
		double PixelPitchM = 0.0;
		std::vector<double> PowerW;
	};

	struct RayTraceResult
	{
		ESolverStatus Status = ESolverStatus::Failed;
		SolverInfo Info;
		ValidationReport Diagnostics;
		std::vector<RaySegment> Segments;
		std::vector<SensorHit> Hits;
		std::vector<SensorImage> Images;   // one per Sensor element, in element order

		// Energy accounting (W). Identity: EmittedW = DetectedW + AbsorbedW + BlockedW + EscapedW + TruncatedW.
		double EmittedW = 0.0;
		double DetectedW = 0.0;
		double AbsorbedW = 0.0;
		double BlockedW = 0.0;
		double EscapedW = 0.0;
		double TruncatedW = 0.0;           // culled by MinRelativePower, MaxInteractions, MaxPathLength or MaxTotalRays

		uint32_t RaysEmitted = 0;
		uint32_t RaysTotal = 0;            // primary + child rays created
		std::vector<Metric> Metrics;       // per sensor "<id>.detected_power", ".hit_count", ".centroid_u", ".centroid_v", ".rms_spot_radius"

		double AccountedW() const { return DetectedW + AbsorbedW + BlockedW + EscapedW + TruncatedW; }
		double EnergyResidualW() const { return EmittedW - AccountedW(); }

		const Metric* FindMetric(const std::string& Name) const
		{
			for (const Metric& M : Metrics) { if (M.Name == Name) { return &M; } }
			return nullptr;
		}
		const SensorImage* FindImage(const std::string& SensorId) const
		{
			for (const SensorImage& I : Images) { if (I.SensorId == SensorId) { return &I; } }
			return nullptr;
		}
	};

	inline const char* ToString(EElementType T)
	{
		switch (T)
		{
		case EElementType::ThinLens: return "thin_lens";
		case EElementType::PlaneMirror: return "plane_mirror";
		case EElementType::SphericalMirror: return "spherical_mirror";
		case EElementType::CircularAperture: return "circular_aperture";
		case EElementType::RectangularAperture: return "rectangular_aperture";
		case EElementType::BeamSplitter: return "beam_splitter";
		case EElementType::Grating: return "grating";
		case EElementType::Sensor: return "sensor";
		case EElementType::RefractiveInterface: return "refractive_interface";
		case EElementType::Block: return "block";
		}
		return "unknown";
	}

	inline const char* ToString(ETermination T)
	{
		switch (T)
		{
		case ETermination::ContinueAtElement: return "continue_at_element";
		case ETermination::Absorbed: return "absorbed";
		case ETermination::BlockedByAperture: return "blocked_by_aperture";
		case ETermination::DetectedBySensor: return "detected_by_sensor";
		case ETermination::Escaped: return "escaped";
		case ETermination::TotalInternalReflection: return "total_internal_reflection";
		case ETermination::MaxInteractions: return "max_interactions";
		case ETermination::BelowMinPower: return "below_min_power";
		case ETermination::MaxPathLength: return "max_path_length";
		case ETermination::MaxTotalRays: return "max_total_rays";
		}
		return "unknown";
	}
}
