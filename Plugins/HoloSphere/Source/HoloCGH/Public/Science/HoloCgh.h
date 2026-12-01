// HOLOSPHERE VIRTUAL - computer-generated holography (CGH), CPU reference (engine-agnostic, ADR-010).
//
// Geometries (Documentation/Science/CGH_IMPLEMENTATION.md):
//  * Fourier: hologram in the front focal plane of a lens of focal length f, target in the back focal plane
//    (2f system). Target-plane pitch = lambda f / (N dx). Forward operator: holo::wave::LensFourierPlan.
//  * Fresnel: target at distance z behind the hologram, same pitch; forward operator = a same-pitch convolution
//    propagator (AngularSpectrum, BandLimitedAngularSpectrum, FresnelTransferFunction or FresnelImpulseResponse).
// Algorithm: Iterations = 0 gives the direct (one-step) hologram: back-propagate target amplitude x initial phase.
// Iterations >= 1 runs Gerchberg-Saxton (error reduction) between a phase-only hologram constraint (uniform unit
// illumination) and the target-amplitude constraint. Encoding (phase-only with optional quantisation, amplitude-only
// = 0.5 + 0.5 Re(h)/max|h|, or unencoded complex) is applied once, after the iterations. The encoded hologram is
// reconstructed numerically with the same forward operator and compared with the target.
// Numerical reconstruction quality does not prove physical correctness (see CghResult::Disclaimer).
#pragma once

#include "Science/HoloDiagnostics.h"
#include "Science/HoloField.h"
#include "Science/HoloPropagation.h"
#include "Science/HoloSolverContract.h"

#include <cstdint>
#include <string>
#include <vector>

#ifndef HOLOCGH_API
#define HOLOCGH_API
#endif

namespace holo::cgh
{
	inline constexpr const char* kCghVersion = "1.0.0";
	inline constexpr const char* kCghDisclaimer = "Numerical reconstruction quality does not prove physical correctness.";
	inline constexpr int kMaxCghIterations = 10000;
	inline constexpr int kMaxQuantisationLevels = 65536;

	enum class ECghGeometry : unsigned char { Fourier, Fresnel };
	enum class ECghInitialPhase : unsigned char { Zero, Random };
	enum class ECghEncoding : unsigned char { PhaseOnly, AmplitudeOnly, Complex };

	HOLOCGH_API const char* ToString(ECghGeometry G);
	HOLOCGH_API const char* ToString(ECghEncoding E);

	/** Every parameter is echoed in CghResult::Settings (reproducibility rule). */
	struct CghSettings
	{
		ECghGeometry Geometry = ECghGeometry::Fourier;
		double WavelengthM = 532e-9;
		double PixelPitchXM = 8e-6;       // hologram (SLM) pitch
		double PixelPitchYM = 8e-6;
		int Nx = 256;                     // hologram samples = target samples
		int Ny = 256;
		double FocalLengthM = 0.2;        // Fourier geometry: lens focal length
		double DistanceM = 0.05;          // Fresnel geometry: hologram -> target distance (> 0)
		int Iterations = 20;              // 0 = direct hologram; >= 1 = Gerchberg-Saxton (PhaseOnly only)
		uint64_t Seed = 1;                // initial random phase (holo::Rng, row-major order)
		ECghInitialPhase InitialPhase = ECghInitialPhase::Random;
		ECghEncoding Encoding = ECghEncoding::PhaseOnly;
		int QuantisationLevels = 0;       // 0 = continuous; L >= 2: phase k 2 pi / L (PhaseOnly) or amplitude k / (L - 1) (AmplitudeOnly)
		wave::EPropagationMethod ReconstructionMethod = wave::EPropagationMethod::AngularSpectrum; // Fresnel geometry
		int PaddingFactor = 1;            // Fresnel geometry: 1 or 2
		wave::EEvanescentPolicy Evanescent = wave::EEvanescentPolicy::Drop;
		uint64_t MaxBytes = kDefaultMaxSolverBytes;
	};

	struct CghTarget
	{
		std::vector<double> Intensity;    // Nx * Ny, row-major, finite and >= 0, arbitrary units (on the target-plane grid)
		std::vector<uint8_t> SignalWindow;// optional (empty = pixels with Intensity > 0); non-zero = inside the signal window
	};

	struct CghResult
	{
		ESolverStatus Status = ESolverStatus::Queued;
		SolverInfo Info;
		ValidationReport Diagnostics;
		CghSettings Settings;                  // echo of every parameter
		wave::SamplingReport Sampling;         // Fresnel geometry: field-aware analysis of the final hologram
		wave::GridSpec HologramGrid;
		wave::GridSpec TargetGrid;
		std::vector<double> PhaseMapRad;       // encoded hologram phase wrapped to [0, 2 pi)
		std::vector<double> AmplitudeMap;      // encoded hologram amplitude (1 for phase-only)
		std::vector<double> DisplayTexture;    // [0, 1]: phase / 2 pi (PhaseOnly, Complex) or amplitude (AmplitudeOnly)
		wave::Field2D Hologram;                // encoded hologram field (unit plane-wave illumination x modulation)
		wave::Field2D Reconstruction;          // numerical reconstruction at the target plane
		std::vector<double> NormalisedIntensity; // |reconstruction|^2 / max
		std::vector<Metric> Metrics;           // see EvaluateReconstruction + gs_* entries
		std::vector<double> ConvergenceAmplitudeError; // Fienup E_k = sum(|T_k| - A)^2 / sum A^2, k = 0..Iterations (non-increasing)
		std::vector<double> ConvergenceNmse;   // intensity NMSE with optimal scale per iterate, k = 0..Iterations
		std::string TargetSha256;              // input hash (target intensity as little-endian float64)
		std::string HologramSha256;            // output hash (encoded hologram field, re/im little-endian float64)
		std::string Disclaimer = kCghDisclaimer;
		double ElapsedMs = 0.0;
	};

	/** Hologram-plane grid (Nx, Ny, PixelPitchX/Y). */
	HOLOCGH_API wave::GridSpec HologramGrid(const CghSettings& Settings);
	/** Target-plane grid: Fourier -> pitch lambda f / (N dx); Fresnel -> hologram grid. */
	HOLOCGH_API wave::GridSpec TargetPlaneGrid(const CghSettings& Settings);

	/**
	 * Errors: cgh.settings.* (wavelength, pitch, size, focal length, distance, iterations, quantisation, method, padding,
	 * iterations_require_phase_only), cgh.target.* (size_mismatch, invalid_value, all_zero, window_size_mismatch)
	 * plus wave.* sampling diagnostics of the chosen operator. Info cgh.encoding.amplitude_twin_image.
	 */
	HOLOCGH_API ValidationReport ValidateCgh(const CghSettings& Settings, const CghTarget& Target);
	HOLOCGH_API ResourceEstimate EstimateCgh(const CghSettings& Settings);
	HOLOCGH_API SolverInfo GetCghInfo(ECghGeometry Geometry);

	/** Run(input, cancellation, progress). Errors -> Failed; cancellation -> Cancelled (outputs empty). */
	HOLOCGH_API CghResult ComputeHologram(const CghSettings& Settings, const CghTarget& Target, const CancellationToken* Cancel = nullptr,
		const ProgressFn& Progress = {});

	/** Reconstructs an (encoded) hologram field with the settings' geometry (Fourier: lens transform; Fresnel: +DistanceM). */
	HOLOCGH_API ValidationReport ReconstructHologram(const wave::Field2D& Hologram, const CghSettings& Settings, wave::Field2D& OutReconstruction);

	/** Fresnel reconstruction at an arbitrary distance (e.g. to test depth selectivity). */
	HOLOCGH_API ValidationReport ReconstructFresnelAt(const wave::Field2D& Hologram, double DistanceM, wave::EPropagationMethod Method,
		int PaddingFactor, wave::Field2D& OutReconstruction);

	/**
	 * Metrics of a reconstructed intensity against the target intensity (same sample count):
	 *  nmse_optimal_scale  min_s sum (s I_r - I_t)^2 / sum I_t^2 over the whole plane
	 *  nmse_signal_window  the same restricted to the signal window
	 *  pearson_correlation correlation of I_r and I_t over the whole plane
	 *  diffraction_efficiency  sum_window I_r / sum_all I_r
	 *  uniformity          1 - (max - min) / (max + min) of I_r over "on" pixels (I_t >= 0.5 max I_t)
	 *  speckle_contrast    std / mean of I_r over "on" pixels
	 * Each is undefined (bDefined = false + Note) when its denominator vanishes. An empty SignalWindow means I_t > 0.
	 */
	HOLOCGH_API std::vector<Metric> EvaluateReconstruction(const std::vector<double>& TargetIntensity, const std::vector<double>& ReconstructedIntensity,
		const std::vector<uint8_t>& SignalWindow);

	/** Wraps to [0, 2 pi). */
	HOLOCGH_API double WrapPhaseTwoPi(double PhaseRad);
	/** Wraps to [0, 2 pi) and, for Levels >= 2, rounds to the nearest of k 2 pi / Levels (k = Levels wraps to 0). */
	HOLOCGH_API double QuantisePhase(double PhaseRad, int Levels);
	/** Clamps to [0, 1] and, for Levels >= 2, rounds to the nearest of k / (Levels - 1). */
	HOLOCGH_API double QuantiseAmplitude(double Amplitude, int Levels);
}
