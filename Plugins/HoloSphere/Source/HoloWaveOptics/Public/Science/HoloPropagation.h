// HOLOSPHERE VIRTUAL - CPU reference scalar free-space propagation (engine-agnostic, ADR-010).
//
// Equations, validity conditions and sampling criteria: Documentation/Science/WAVE_OPTICS_IMPLEMENTATION.md.
// Summary (k = 2 pi / lambda, lambda = wavelength in the medium, z = DistanceM, P = PaddingFactor, N, dx per axis,
// z_c = N dx^2 / lambda):
//  * AngularSpectrum            H = exp(i 2 pi z sqrt(1/lambda^2 - fx^2 - fy^2)); exact for the scalar Helmholtz
//                               equation. Transfer function alias-free over the full band iff z <= ~P z_c
//                               (exact criterion: Matsushima band limit >= Nyquist).
//  * BandLimitedAngularSpectrum H as above, zeroed for |fx| > u_x or |fy| > u_y with
//                               u = 1 / (lambda sqrt((2 df z)^2 + 1)), df = 1/(P N dx) (Matsushima & Shimobaba 2009).
//  * FresnelTransferFunction    H = exp(i k z) exp(-i pi lambda z (fx^2 + fy^2)); paraxial; alias-free iff z <= P z_c.
//  * FresnelImpulseResponse     h = exp(i k z) / (i lambda z) exp(i k (x^2 + y^2) / (2 z)); paraxial; alias-free iff z >= P z_c.
//  * FresnelSingleFft           one scaled FFT; output pitch lambda |z| / (P N dx); input chirp alias-free iff
//                               z >= 2 a dx / lambda (a = support half-width; a = L/2 gives z_c).
//  * Fraunhofer                 far field (input chirp dropped); valid iff a^2 / (lambda z) <= 1/8 (z >= 2 D^2 / lambda);
//                               output pitch lambda |z| / (P N dx).
// Convolution methods (the first four) wrap around periodically; zero padding (P = 2) embeds the field centred in a
// 2N x 2N window and crops the result back. No method ever falls back silently to another one.
#pragma once

#include "Science/HoloFft.h"
#include "Science/HoloField.h"
#include "Science/HoloSolverContract.h"

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#ifndef HOLOWAVEOPTICS_API
#define HOLOWAVEOPTICS_API
#endif

namespace holo::wave
{
	enum class EPropagationMethod : unsigned char
	{
		AngularSpectrum,
		BandLimitedAngularSpectrum,
		FresnelTransferFunction,
		FresnelImpulseResponse,
		FresnelSingleFft,
		Fraunhofer
	};

	/**
	 * Treatment of evanescent spatial frequencies (fx^2 + fy^2 > 1/lambda^2) by the angular-spectrum methods.
	 * Drop: H = 0 (default; the output then contains only propagating waves).
	 * KeepDecaying: H = exp(-2 pi z sqrt(f^2 - 1/lambda^2)) for z >= 0; rejected for z < 0 (exponential growth).
	 * Only relevant when the pitch is below lambda/2; Fresnel/Fraunhofer methods are paraxial and ignore it.
	 */
	enum class EEvanescentPolicy : unsigned char { Drop, KeepDecaying };

	struct PropagationSettings
	{
		EPropagationMethod Method = EPropagationMethod::AngularSpectrum;
		double DistanceM = 0.0;     // signed; negative = back-propagation
		int PaddingFactor = 1;      // 1 or 2
		EEvanescentPolicy Evanescent = EEvanescentPolicy::Drop;
		uint64_t MaxBytes = kDefaultMaxSolverBytes; // resource ceiling checked before allocation
	};

	/** Stable solver id, e.g. "wave.angular_spectrum". */
	HOLOWAVEOPTICS_API const char* ToSolverId(EPropagationMethod Method);
	/** Human-readable method name. */
	HOLOWAVEOPTICS_API const char* ToDisplayName(EPropagationMethod Method);
	/** Parses a solver id (ToSolverId values; the preset alias "wave.fresnel" maps to FresnelTransferFunction). */
	HOLOWAVEOPTICS_API bool ParsePropagationMethod(const std::string& Id, EPropagationMethod& OutMethod);

	/** True for methods whose output grid pitch differs from the input pitch. */
	inline bool ChangesOutputPitch(EPropagationMethod M) { return M == EPropagationMethod::FresnelSingleFft || M == EPropagationMethod::Fraunhofer; }
	/** True for convolution methods (periodic wraparound applies). */
	inline bool IsConvolutionMethod(EPropagationMethod M) { return !ChangesOutputPitch(M); }

	/** Per-axis sampling analysis. Distances are |z|; 0 / infinity mean "no constraint". */
	struct AxisSampling
	{
		int Samples = 0;                    // N
		int PaddedSamples = 0;              // P N (computational window)
		double PitchM = 0.0;                // dx
		double ExtentM = 0.0;               // L = N dx
		double FrequencyStepPerM = 0.0;     // df = 1 / (P N dx) on the computational grid
		double NyquistPerM = 0.0;           // 1 / (2 dx)
		double CriticalDistanceM = 0.0;     // z_c = N dx^2 / lambda (unpadded)
		double AliasFreeBandPerM = 0.0;     // TF/ASM: highest frequency whose transfer-function phase is sampled (0 = n/a)
		double MaxAliasFreeDistanceM = std::numeric_limits<double>::infinity(); // TF/ASM upper limit for the full band
		double MinAliasFreeDistanceM = 0.0; // IR / single-FFT lower limit
		int OutputSamples = 0;
		double OutputPitchM = 0.0;          // equals PitchM except single-FFT / Fraunhofer
		double OutputExtentM = 0.0;
		double SupportMinM = 0.0;           // field support (|U| >= 1e-3 max), or the grid extent if not field-aware
		double SupportMaxM = 0.0;
		double SpectralExtentPerM = 0.0;    // 99.99 % power containment frequency, or Nyquist if not field-aware
		double LateralSpreadM = 0.0;        // |z| tan(theta) at SpectralExtentPerM (convolution methods)
		bool bGridAliasFree = true;         // criterion with content up to Nyquist (conservative)
		bool bAliasFree = true;             // criterion with the field's spectral extent (= grid criterion if not field-aware)
		bool bWithinWindow = true;          // propagated support fits the computational window (field-aware only)
	};

	struct HOLOWAVEOPTICS_API SamplingReport
	{
		EPropagationMethod Method = EPropagationMethod::AngularSpectrum;
		double WavelengthM = 0.0;
		double DistanceM = 0.0;
		int PaddingFactor = 1;
		bool bFieldAware = false;           // true when produced from a field (support + spectrum measured)
		AxisSampling X;
		AxisSampling Y;
		double FresnelNumber = 0.0;         // a^2 / (lambda |z|), a = support radius about the axis
		double ParaxialPhaseErrorRad = 0.0; // Fresnel family: k|z| [sqrt(1 - s^2) - 1 + s^2/2], s = lambda f at the spectral extent
		bool bEvanescentInGrid = false;     // grid corner frequency exceeds 1/lambda
		double EvanescentPowerFraction = 0.0;    // field-aware
		double BandLimitedPowerFraction = 0.0;   // BL-ASM, field-aware: power removed by the band limit
		bool bValid = true;                 // no warnings or errors
		ValidationReport Diagnostics;

		/** Multi-line human-readable summary (per-axis table + verdict). */
		std::string ToText() const;
	};

	/**
	 * Grid-only analysis (no field content): conservative, assumes content up to Nyquist and the full window as
	 * support. Cannot assess wraparound (needs the field's support). Codes: wave.sampling.aliasing,
	 * wave.sampling.fraunhofer_invalid, wave.model.paraxial_invalid, wave.sampling.band_limited,
	 * wave.sampling.evanescent_present, wave.sampling.output_pitch_changed, wave.sampling.output_phase_undersampled,
	 * plus wave.settings.* / wave.grid.* / wave.field.invalid_wavelength / wave.evanescent.growing errors.
	 */
	HOLOWAVEOPTICS_API SamplingReport AnalyzeSampling(const GridSpec& Grid, double WavelengthM, const PropagationSettings& Settings);

	/**
	 * Field-aware analysis: validates the field, measures its support and spectrum (one FFT) and additionally checks
	 * wave.sampling.wraparound and content-based aliasing (wave.sampling.aliasing_grid_limit is an Info when only the
	 * empty part of the band would alias).
	 */
	HOLOWAVEOPTICS_API SamplingReport AnalyzeSampling(const Field2D& Input, const PropagationSettings& Settings);

	/** ValidateInput: field + settings + field-aware sampling + resource check (wave.resource.memory_limit). */
	HOLOWAVEOPTICS_API ValidationReport ValidatePropagation(const Field2D& Input, const PropagationSettings& Settings);

	/** EstimateResources: peak bytes (work + cached transfer function + output) and approximate FLOPs. */
	HOLOWAVEOPTICS_API ResourceEstimate EstimatePropagation(const GridSpec& Grid, const PropagationSettings& Settings);

	/** Output grid of a method (pitch lambda |z| / (P N dx) and P N samples for single-FFT / Fraunhofer). */
	HOLOWAVEOPTICS_API GridSpec PropagationOutputGrid(const GridSpec& Grid, double WavelengthM, const PropagationSettings& Settings);

	/** Declared capabilities, assumptions and limitations of a method. */
	HOLOWAVEOPTICS_API SolverInfo GetPropagatorInfo(EPropagationMethod Method);

	struct PropagationResult
	{
		ESolverStatus Status = ESolverStatus::Queued;
		SolverInfo Info;
		ValidationReport Diagnostics;
		SamplingReport Sampling;
		Field2D Output;               // Output.Grid states the (possibly changed) output pitch and size
		std::vector<Metric> Metrics;  // power_in, power_out, power_ratio_out_in
		double ElapsedMs = 0.0;       // wall-clock time of the whole call (not part of the reproducible result)
	};

	/** Run(input, cancellation, progress). Errors -> Failed (Output empty); cancellation -> Cancelled. */
	HOLOWAVEOPTICS_API PropagationResult Propagate(const Field2D& Input, const PropagationSettings& Settings,
		const CancellationToken* Cancel = nullptr, const ProgressFn& Progress = {});

	/**
	 * Reusable propagation operator for iterative algorithms (CGH, focal stacks): validates the grid/settings once
	 * (grid-only analysis), caches the transfer function / kernel spectrum / chirps, then executes repeatedly.
	 * Execute() is const and allocates its own work buffer, so one prepared plan can serve several threads.
	 */
	class HOLOWAVEOPTICS_API PropagationPlan
	{
	public:
		ValidationReport Prepare(const GridSpec& Grid, double WavelengthM, const PropagationSettings& Settings,
			const CancellationToken* Cancel = nullptr);

		bool IsReady() const { return bReady; }
		const GridSpec& InputGrid() const { return InGrid; }
		const GridSpec& OutputGrid() const { return OutGrid; }
		const PropagationSettings& GetSettings() const { return Config; }
		double GetWavelengthM() const { return Wavelength; }
		const SamplingReport& GridSampling() const { return Sampling; }

		/** Input must match InputGrid() and the prepared wavelength. Returns Completed, Cancelled or Failed. */
		ESolverStatus Execute(const Field2D& Input, Field2D& Output, const CancellationToken* Cancel = nullptr,
			const ProgressFn& Progress = {}) const;

	private:
		bool bReady = false;
		GridSpec InGrid;
		GridSpec OutGrid;
		double Wavelength = 0.0;
		PropagationSettings Config;
		SamplingReport Sampling;
		int PadNx = 0;
		int PadNy = 0;
		FftPlan2D Fft;
		std::vector<Complex> Transfer;   // convolution methods: spectrum multiplier on the padded grid (natural order)
		std::vector<Complex> ChirpX;     // single-FFT: exp(i k x^2 / (2 z)) on input samples
		std::vector<Complex> ChirpY;
		std::vector<Complex> OutPhaseX;  // single-FFT / Fraunhofer: exp(i k x2^2 / (2 z)) on output samples
		std::vector<Complex> OutPhaseY;
		Complex OutScale = Complex(1.0, 0.0);
	};

	/**
	 * Exact Fourier relation of a thin lens between its front and back focal planes (2f system, paraxial):
	 * U_f(x2, y2) = 1/(i lambda f) * integral U(x1, y1) exp(-i 2 pi (x1 x2 + y1 y2) / (lambda f)) dx1 dy1.
	 * Output pitch lambda f / (N dx). Power (sum |U|^2 dA) is conserved exactly. Inverse is the exact inverse map.
	 */
	HOLOWAVEOPTICS_API GridSpec LensFourierOutputGrid(const GridSpec& Grid, double WavelengthM, double FocalLengthM);

	class HOLOWAVEOPTICS_API LensFourierPlan
	{
	public:
		/** Errors: wave.grid.*, wave.field.invalid_wavelength, wave.lens.invalid_focal_length. Warning: wave.model.paraxial_invalid. */
		ValidationReport Prepare(const GridSpec& InputGrid, double WavelengthM, double FocalLengthM);
		bool IsReady() const { return bReady; }
		const GridSpec& InputGrid() const { return InGrid; }
		const GridSpec& OutputGrid() const { return OutGrid; }

		/**
		 * In place: Forward maps input-plane samples (InputGrid) to focal-plane samples (OutputGrid); Inverse maps back.
		 * Both grids have the same sample counts. Returns false if cancelled or Data has the wrong size.
		 */
		bool Execute(std::vector<Complex>& Data, EFftDirection Direction, const CancellationToken* Cancel = nullptr) const;

	private:
		bool bReady = false;
		GridSpec InGrid;
		GridSpec OutGrid;
		double Wavelength = 0.0;
		double Focal = 0.0;
		FftPlan2D Fft;
	};

	/** One-shot field version: Output.PlaneZM = Input.PlaneZM +- 2f. */
	HOLOWAVEOPTICS_API ValidationReport LensFourierTransform(const Field2D& Input, double FocalLengthM, EFftDirection Direction, Field2D& Output);
}
