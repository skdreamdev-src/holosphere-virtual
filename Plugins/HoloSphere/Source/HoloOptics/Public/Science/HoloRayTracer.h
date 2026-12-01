// HOLOSPHERE VIRTUAL - non-sequential CPU reference ray tracer (solver contract, ARCHITECTURE/API_CONTRACTS.md).
// Engine-agnostic (ADR-010). Diagnostic codes are listed in Documentation/Science/GEOMETRIC_OPTICS_IMPLEMENTATION.md.
#pragma once

#include "Science/HoloRayPhysics.h"
#include "Science/HoloRayTypes.h"

#include <vector>

#ifndef HOLOOPTICS_API
#define HOLOOPTICS_API
#endif

namespace holo::ray
{
	/** One primary ray produced by a RaySource. */
	struct SourceRay
	{
		Vec3 OriginM;
		Vec3 Direction;
	};

	/** Declared capabilities, assumptions and limitations of the ray tracer (shown in the assumptions panel). */
	HOLOOPTICS_API SolverInfo GetRayTracerInfo();

	/**
	 * Validates the complete input. Errors block TraceRays; warnings/infos are copied into the result diagnostics.
	 * Codes are stable dotted identifiers ("ray.lens.focal_length", "ray.splitter.energy", ...).
	 */
	HOLOOPTICS_API ValidationReport ValidateSystem(const OpticalSystem& System, const RaySource& Source, const TraceSettings& Settings);

	/** Upper-bound memory / work estimate made before any allocation. */
	HOLOOPTICS_API ResourceEstimate EstimateResources(const OpticalSystem& System, const RaySource& Source, const TraceSettings& Settings);

	/** Deterministic primary rays of a source (equal power each). Returns false if the source frame is invalid. */
	HOLOOPTICS_API bool GenerateSourceRays(const RaySource& Source, std::vector<SourceRay>& OutRays);

	/**
	 * Non-sequential trace: every ray finds the nearest element intersection, interacts, and may spawn children
	 * (beam splitter, Fresnel interface, grating orders). Output order is deterministic: primary rays in emission
	 * order, each ray tree depth-first with children in creation order. Cancellation is polled per primary ray and
	 * every 4096 segments; a cancelled run returns Status = Cancelled with no partial outputs.
	 */
	HOLOOPTICS_API RayTraceResult TraceRays(const OpticalSystem& System, const RaySource& Source, const TraceSettings& Settings,
		const CancellationToken* Cancel = nullptr, const ProgressFn& Progress = {});
}
