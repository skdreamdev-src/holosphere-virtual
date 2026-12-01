// HOLOSPHERE VIRTUAL - analytic wave-optics references and error metrics (engine-agnostic, ADR-010).
// Sign convention everywhere in HoloWaveOptics: time dependence exp(-i w t), so a wave travelling towards +z
// accumulates exp(+i k z) and a diverging spherical wave is exp(+i k r) / r.
#pragma once

#include "Science/HoloField.h"
#include "Science/HoloSolverContract.h"

#include <cstdint>
#include <vector>

#ifndef HOLOWAVEOPTICS_API
#define HOLOWAVEOPTICS_API
#endif

namespace holo::wave
{
	// ------------------------------------------------------------------------------------------------------
	// Analytic references
	// ------------------------------------------------------------------------------------------------------

	/** Fundamental (TEM00) paraxial Gaussian beam in a homogeneous medium of wavelength lambda. */
	struct GaussianBeamParams
	{
		double WaistRadiusM = 1e-3;      // w0, 1/e^2 intensity radius at the waist
		double DistanceFromWaistM = 0.0; // z of the sampling plane relative to the waist (negative = before the waist)
		double Amplitude = 1.0;          // on-axis amplitude at the waist
		double CentreXM = 0.0;
		double CentreYM = 0.0;
	};

	struct GaussianBeamQuantities
	{
		double RayleighRangeM = 0.0;     // zR = pi w0^2 / lambda
		double BeamRadiusM = 0.0;        // w(z) = w0 sqrt(1 + (z/zR)^2)
		double InverseCurvatureRadiusPerM = 0.0; // 1/R(z) = z / (z^2 + zR^2) (0 at the waist)
		double GouyPhaseRad = 0.0;       // psi(z) = atan(z / zR)
	};

	HOLOWAVEOPTICS_API GaussianBeamQuantities ComputeGaussianBeam(double WavelengthM, double WaistRadiusM, double DistanceFromWaistM);

	/**
	 * U(x, y, z) = A (w0 / w) exp(-r^2 / w^2) exp(i [k z + k r^2 / (2 R) - psi]), r measured from the beam centre.
	 * Includes the propagation phase k z so that propagated and analytic fields can be compared directly.
	 */
	HOLOWAVEOPTICS_API Complex GaussianBeamValue(double XM, double YM, double WavelengthM, const GaussianBeamParams& Params);

	/** sinc(x) = sin(pi x) / (pi x), sinc(0) = 1. */
	HOLOWAVEOPTICS_API double Sinc(double X);

	/** Fraunhofer single slit of width a: I(x) / I(0) = sinc^2(a x / (lambda z)). */
	HOLOWAVEOPTICS_API double FraunhoferSingleSlitIntensity(double XM, double SlitWidthM, double WavelengthM, double DistanceM);

	/** Fraunhofer double slit (width a, centre separation d): I(x) / I(0) = sinc^2(a x / (lambda z)) cos^2(pi d x / (lambda z)). */
	HOLOWAVEOPTICS_API double FraunhoferDoubleSlitIntensity(double XM, double SlitWidthM, double SeparationM, double WavelengthM, double DistanceM);

	/**
	 * Absolute Fraunhofer field of a uniformly illuminated (amplitude A) rectangular aperture Wx x Wy centred on axis:
	 * U = exp(i k z) exp(i k (x^2 + y^2) / (2 z)) / (i lambda z) * A Wx Wy sinc(Wx x / (lambda z)) sinc(Wy y / (lambda z)).
	 */
	HOLOWAVEOPTICS_API Complex FraunhoferRectangularApertureField(double XM, double YM, double WidthM, double HeightM, double Amplitude,
		double WavelengthM, double DistanceM);

	/** Airy pattern of a circular aperture of diameter D: I(r) / I(0) = [2 J1(v) / v]^2, v = pi D r / (lambda z). */
	HOLOWAVEOPTICS_API double FraunhoferCircularApertureIntensity(double RadiusM, double DiameterM, double WavelengthM, double DistanceM);

	// ------------------------------------------------------------------------------------------------------
	// Error metrics (NUMERICAL_METHODS_AND_SAMPLING: report undefined metrics explicitly, never divide by zero).
	// Every metric returns bDefined = false plus a Note when it cannot be evaluated (size mismatch, empty input,
	// zero reference norm, no samples above the amplitude threshold, ...). Optional Mask: non-zero = include.
	// ------------------------------------------------------------------------------------------------------

	/** max |c - r|. Name "max_abs_error". */
	HOLOWAVEOPTICS_API Metric MaxAbsoluteError(const std::vector<Complex>& Reference, const std::vector<Complex>& Candidate,
		const std::vector<uint8_t>* Mask = nullptr);
	HOLOWAVEOPTICS_API Metric MaxAbsoluteError(const std::vector<double>& Reference, const std::vector<double>& Candidate,
		const std::vector<uint8_t>* Mask = nullptr);

	/** sqrt(sum |c - r|^2 / sum |r|^2). Name "relative_l2_error". */
	HOLOWAVEOPTICS_API Metric RelativeL2Error(const std::vector<Complex>& Reference, const std::vector<Complex>& Candidate,
		const std::vector<uint8_t>* Mask = nullptr);
	HOLOWAVEOPTICS_API Metric RelativeL2Error(const std::vector<double>& Reference, const std::vector<double>& Candidate,
		const std::vector<uint8_t>* Mask = nullptr);

	/** sum |c - r|^2 / sum |r|^2 (normalised mean-square error, no rescaling). Name "nmse". */
	HOLOWAVEOPTICS_API Metric NormalizedMeanSquareError(const std::vector<Complex>& Reference, const std::vector<Complex>& Candidate,
		const std::vector<uint8_t>* Mask = nullptr);
	HOLOWAVEOPTICS_API Metric NormalizedMeanSquareError(const std::vector<double>& Reference, const std::vector<double>& Candidate,
		const std::vector<uint8_t>* Mask = nullptr);

	/**
	 * min_s sum (s c - r)^2 / sum r^2 with the optimal scale s* = sum r c / sum c^2 (s* = 0 if c is all zero, giving 1).
	 * Used for intensity images whose absolute scale is arbitrary (CGH). Name "nmse_optimal_scale"; Note records s*.
	 */
	HOLOWAVEOPTICS_API Metric NmseWithOptimalScale(const std::vector<double>& Reference, const std::vector<double>& Candidate,
		const std::vector<uint8_t>* Mask = nullptr);

	/**
	 * Wrapping-aware phase error: d = arg(c conj(r)) in (-pi, pi] (optionally minus the global piston
	 * arg(sum c conj(r))), reported as the |r|-weighted RMS over samples where |r| and |c| both exceed
	 * RelativeAmplitudeThreshold times their maxima. Name "phase_error_rms_rad", unit rad.
	 */
	HOLOWAVEOPTICS_API Metric PhaseError(const std::vector<Complex>& Reference, const std::vector<Complex>& Candidate,
		double RelativeAmplitudeThreshold = 1e-3, bool bRemovePiston = false, const std::vector<uint8_t>* Mask = nullptr);

	/** (Pc - Pr) / Pr. Name "power_deviation". */
	HOLOWAVEOPTICS_API Metric PowerDeviation(double ReferencePower, double CandidatePower);

	/** Pearson correlation coefficient; undefined if either input has zero variance. Name "pearson_correlation". */
	HOLOWAVEOPTICS_API Metric PearsonCorrelation(const std::vector<double>& A, const std::vector<double>& B,
		const std::vector<uint8_t>* Mask = nullptr);

	/**
	 * API_CONTRACTS Compare(reference, candidate): max_abs_error, relative_l2_error, nmse, phase_error_rms_rad and
	 * power_deviation. Grids/wavelengths must match (else every metric is undefined and OutReport gets
	 * wave.compare.grid_mismatch).
	 */
	HOLOWAVEOPTICS_API std::vector<Metric> CompareFields(const Field2D& Reference, const Field2D& Candidate, ValidationReport* OutReport = nullptr);

	/** Finds a metric by name in a list; returns nullptr if absent. */
	HOLOWAVEOPTICS_API const Metric* FindMetric(const std::vector<Metric>& Metrics, const char* Name);
}
