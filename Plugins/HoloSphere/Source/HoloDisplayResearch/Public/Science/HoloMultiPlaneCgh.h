// HOLOSPHERE VIRTUAL - multi-plane (layered) CGH research demonstration (engine-agnostic, ADR-010).
//
// SCOPE: research demonstration in the scalar model; not a model of any physical display device. Numerical
// reconstruction quality does not prove physical correctness.
//
// Layers k = 1..L, each a target intensity I_k at distance z_k behind the hologram (same pitch, same-pitch propagator).
// Target amplitudes A_k = c_k sqrt(I_k) carry the hologram power (sum A_k^2 = Nx Ny for unit illumination).
//  * Iterations = 0 (direct superposition): H = (1/L) sum_k P_{-z_k}[A_k exp(i phi_k)], phi_k seeded random or zero.
//  * Iterations >= 1 (PhaseOnly only): averaged-projection multi-plane Gerchberg-Saxton
//      H <- exp(i arg( (1/L) sum_k P_{-z_k}[ A_k exp(i arg P_{z_k} H) ] )).
// Encoding: PhaseOnly (optional quantisation) or Complex. Each depth z_j is then reconstructed and compared with every
// target: Correlation[j][k], Nmse[j][k]; per-layer NMSE / correlation are the diagonal, cross-talk of layer k is
// max_{j != k} Correlation[j][k].
#pragma once

#include "Science/HoloCgh.h"
#include "Science/HoloField.h"
#include "Science/HoloPropagation.h"
#include "Science/HoloSolverContract.h"

#include <cstdint>
#include <string>
#include <vector>

#ifndef HOLODISPLAYRESEARCH_API
#define HOLODISPLAYRESEARCH_API
#endif

namespace holo::display
{
	inline constexpr const char* kMultiPlaneScopeLabel =
		"Research demonstration - multi-plane (layered) hologram in the scalar wave model; not a model of any physical display "
		"device. Numerical reconstruction quality does not prove physical correctness.";
	inline constexpr int kMaxMultiPlaneLayers = 16;

	struct MultiPlaneLayer
	{
		std::vector<double> TargetIntensity; // Nx * Ny, finite, >= 0, not all zero
		double DistanceM = 0.01;             // hologram -> layer distance (> 0, distinct per layer)
	};

	struct MultiPlaneCghSettings
	{
		double WavelengthM = 532e-9;
		double PixelPitchXM = 8e-6;
		double PixelPitchYM = 8e-6;
		int Nx = 128;
		int Ny = 128;
		wave::EPropagationMethod Method = wave::EPropagationMethod::AngularSpectrum; // same-pitch method
		int PaddingFactor = 1;
		wave::EEvanescentPolicy Evanescent = wave::EEvanescentPolicy::Drop;
		int Iterations = 0;                  // 0 = direct superposition; >= 1 = averaged-projection GS (PhaseOnly)
		uint64_t Seed = 1;
		cgh::ECghInitialPhase InitialPhase = cgh::ECghInitialPhase::Random;
		cgh::ECghEncoding Encoding = cgh::ECghEncoding::PhaseOnly; // PhaseOnly or Complex
		int QuantisationLevels = 0;          // PhaseOnly: 0 = continuous, >= 2 levels
		uint64_t MaxBytes = kDefaultMaxSolverBytes;
	};

	struct MultiPlaneCghResult
	{
		ESolverStatus Status = ESolverStatus::Queued;
		std::string ScopeLabel = kMultiPlaneScopeLabel;
		SolverInfo Info;
		ValidationReport Diagnostics;
		MultiPlaneCghSettings Settings;              // echo
		wave::Field2D Hologram;                      // encoded hologram (unit illumination x modulation)
		std::vector<double> PhaseMapRad;             // [0, 2 pi)
		std::vector<double> DistancesM;              // layer depths, input order
		std::vector<std::vector<double>> ReconstructedIntensity; // |U(z_j)|^2 per layer depth
		std::vector<double> CorrelationMatrix;       // [j * L + k] = corr(reconstruction at z_j, target k)
		std::vector<double> NmseMatrix;              // [j * L + k] = NMSE with optimal scale of target k vs reconstruction at z_j
		std::vector<double> LayerNmse;               // NmseMatrix diagonal
		std::vector<double> LayerCorrelation;        // CorrelationMatrix diagonal
		std::vector<double> CrossTalk;               // max_{j != k} CorrelationMatrix[j][k] (0 for a single layer)
		std::vector<double> ConvergenceMeanNmse;     // mean layer NMSE of the unquantised hologram, k = 0..Iterations
		std::string Disclaimer = cgh::kCghDisclaimer;
		double ElapsedMs = 0.0;
	};

	HOLODISPLAYRESEARCH_API SolverInfo GetMultiPlaneCghInfo();

	/** Errors: display.multiplane.* (layers, sizes, values, distances, method, encoding, iterations, quantisation) and wave.* per depth. */
	HOLODISPLAYRESEARCH_API ValidationReport ValidateMultiPlaneCgh(const MultiPlaneCghSettings& Settings, const std::vector<MultiPlaneLayer>& Layers);

	HOLODISPLAYRESEARCH_API MultiPlaneCghResult ComputeMultiPlaneHologram(const MultiPlaneCghSettings& Settings, const std::vector<MultiPlaneLayer>& Layers,
		const CancellationToken* Cancel = nullptr, const ProgressFn& Progress = {});
}
