// HOLOSPHERE VIRTUAL - wave-optics focal stack research demonstration (engine-agnostic, ADR-010).
//
// SCOPE: research demonstration. Propagates one scalar field to a list of parallel planes (each plane independently
// from the input with holo::wave::Propagate, no accumulation of error) and reports |U|^2 per plane with a peak and a
// sharpness metric. Volumetric visualisation of the stack is a rendering concern; this module only provides the data.
#pragma once

#include "Science/HoloField.h"
#include "Science/HoloPropagation.h"
#include "Science/HoloSolverContract.h"

#include <string>
#include <vector>

#ifndef HOLODISPLAYRESEARCH_API
#define HOLODISPLAYRESEARCH_API
#endif

namespace holo::display
{
	inline constexpr const char* kFocalStackScopeLabel =
		"Research demonstration - scalar wave-optics focal stack (|U|^2 on parallel planes); a volumetric view of these planes is "
		"a visualisation, not a model of any physical display device";

	struct FocalStackSettings
	{
		wave::PropagationSettings Propagation;  // Method, PaddingFactor, Evanescent, MaxBytes (DistanceM is ignored)
		std::vector<double> DistancesM;         // planes, measured from the input plane
	};

	struct FocalStackResult
	{
		ESolverStatus Status = ESolverStatus::Queued;
		std::string ScopeLabel = kFocalStackScopeLabel;
		SolverInfo Info;                        // of the chosen propagator
		ValidationReport Diagnostics;           // union of per-plane diagnostics (first occurrence of each code)
		std::vector<double> DistancesM;
		std::vector<wave::GridSpec> PlaneGrids;
		std::vector<std::vector<double>> Intensity; // |U|^2 per plane, arbitrary units (same normalisation as the input)
		std::vector<double> PeakIntensity;
		std::vector<double> Sharpness;          // N sum I^2 / (sum I)^2 per plane (1 = uniform; larger = more concentrated)
		std::vector<double> PowerRatio;         // output-window power / input power per plane
		std::vector<uint8_t> PlaneSamplingValid;// 1 when that plane's field-aware sampling analysis raised no warning
		int BestPeakIndex = -1;
		int BestSharpnessIndex = -1;
		double ElapsedMs = 0.0;
	};

	/** Errors: display.focalstack.no_planes, display.focalstack.invalid_distance, display.resource.memory_limit, wave.* of each plane. */
	HOLODISPLAYRESEARCH_API ValidationReport ValidateFocalStack(const wave::Field2D& Input, const FocalStackSettings& Settings);

	HOLODISPLAYRESEARCH_API FocalStackResult ComputeFocalStack(const wave::Field2D& Input, const FocalStackSettings& Settings,
		const CancellationToken* Cancel = nullptr, const ProgressFn& Progress = {});

	/** Thin-lens image distance 1/s_i = 1/f - 1/s_o (paraxial); returns infinity when s_o == f. */
	HOLODISPLAYRESEARCH_API double ThinLensImageDistance(double FocalLengthM, double ObjectDistanceM);
}
