// HOLOSPHERE VIRTUAL - scalar sources and thin optical elements (engine-agnostic, ADR-010).
//
// Make* functions create a new field on a grid (PlaneZM = 0). Apply* functions multiply an existing field by a
// thin-element transmission t(x, y) (thin-element approximation: no propagation inside the element). Every call
// returns a ValidationReport: errors leave the output untouched/empty, warnings flag sampling problems.
//
// Hard-edged apertures use a sample-point inclusion test that is half-open in sample units,
// -W/2 <= x - xc < W/2 (with 1e-6-sample tolerance), so an aperture of width W = M dx covers exactly M samples for
// even and odd M. The effective width is therefore a whole number of samples; continuous-aperture references
// (sinc) differ from the sampled aperture's exact transform (Dirichlet kernel) by O((pi f dx)^2).
#pragma once

#include "Science/HoloField.h"
#include "Science/HoloWaveReference.h"

#include <vector>

#ifndef HOLOWAVEOPTICS_API
#define HOLOWAVEOPTICS_API
#endif

namespace holo::wave
{
	/**
	 * Tilted plane wave U = A exp(i 2 pi (alpha x + beta y) / lambda), direction cosines alpha = sin(TiltXRad),
	 * beta = sin(TiltYRad) (alpha^2 + beta^2 < 1). Warning wave.sampling.source_undersampled if alpha/lambda or
	 * beta/lambda exceeds the Nyquist frequency.
	 */
	HOLOWAVEOPTICS_API ValidationReport MakePlaneWave(const GridSpec& Grid, double WavelengthM, double Amplitude, double TiltXRad,
		double TiltYRad, Field2D& OutField);

	/** Analytic Gaussian beam (see GaussianBeamValue) sampled on the grid. Warns about under-sampling and truncation. */
	HOLOWAVEOPTICS_API ValidationReport MakeGaussianBeam(const GridSpec& Grid, double WavelengthM, const GaussianBeamParams& Params,
		Field2D& OutField);

	enum class ESphericalWaveModel : unsigned char
	{
		Exact,    // U = A (|z| / r) exp(i s k r), r = sqrt(rho^2 + z^2)
		Paraxial  // U = A exp(i s k (|z| + rho^2 / (2 |z|)))
	};

	/**
	 * Point source / spherical wave. DistanceM = z > 0: diverging wave from a point a distance z before the plane;
	 * z < 0: wave converging to a point |z| beyond the plane (s = sign(z)). Normalised so |U| = A on the axis of the
	 * point. Warning wave.sampling.source_undersampled when the local fringe frequency at the grid edge exceeds Nyquist.
	 */
	HOLOWAVEOPTICS_API ValidationReport MakePointSource(const GridSpec& Grid, double WavelengthM, double SourceXM, double SourceYM,
		double DistanceM, double Amplitude, ESphericalWaveModel Model, Field2D& OutField);

	HOLOWAVEOPTICS_API ValidationReport ApplyRectangularAperture(Field2D& Field, double WidthM, double HeightM, double CentreXM = 0.0,
		double CentreYM = 0.0);

	/** Sample-point test (x - xc)^2 + (y - yc)^2 <= R^2. */
	HOLOWAVEOPTICS_API ValidationReport ApplyCircularAperture(Field2D& Field, double DiameterM, double CentreXM = 0.0, double CentreYM = 0.0);

	/** Slit of width a along x; SlitHeightM <= 0 means the full grid height. */
	HOLOWAVEOPTICS_API ValidationReport ApplySingleSlit(Field2D& Field, double SlitWidthM, double SlitHeightM = 0.0, double CentreXM = 0.0);

	/** Two slits of width a centred at x = +-d/2 (d = centre separation > a); SlitHeightM <= 0 means full height. */
	HOLOWAVEOPTICS_API ValidationReport ApplyDoubleSlit(Field2D& Field, double SlitWidthM, double CentreSeparationM, double SlitHeightM = 0.0);

	/**
	 * Binary amplitude (Ronchi-type) grating: t = 1 where frac(p / period) < DutyCycle else 0, with
	 * p = x cos(theta) + y sin(theta) - OffsetM (theta = grating-vector direction).
	 */
	HOLOWAVEOPTICS_API ValidationReport ApplyBinaryAmplitudeGrating(Field2D& Field, double PeriodM, double DutyCycle,
		double OrientationRad = 0.0, double OffsetM = 0.0);

	/**
	 * Sinusoidal phase grating t = exp(i (m/2) sin(2 pi p / period)), m = peak-to-peak phase modulation (rad).
	 * Diffraction order q carries the fraction J_q(m/2)^2 of the power (Raman-Nath / thin grating).
	 */
	HOLOWAVEOPTICS_API ValidationReport ApplySinusoidalPhaseGrating(Field2D& Field, double PeriodM, double PeakToPeakPhaseRad,
		double OrientationRad = 0.0, double OffsetM = 0.0);

	/**
	 * Paraxial thin lens t = exp(-i k ((x - xc)^2 + (y - yc)^2) / (2 f)) (f > 0 converging), optionally limited by a
	 * circular pupil (PupilDiameterM > 0). Warning wave.sampling.lens_undersampled when the lens phase aliases at the
	 * pupil/grid edge: needs |f| >= 2 r_max dx / lambda.
	 */
	HOLOWAVEOPTICS_API ValidationReport ApplyThinLens(Field2D& Field, double FocalLengthM, double PupilDiameterM = 0.0, double CentreXM = 0.0,
		double CentreYM = 0.0);

	/** Arbitrary complex transmission (same sample count as the field, finite values). */
	HOLOWAVEOPTICS_API ValidationReport ApplyTransmissionMask(Field2D& Field, const std::vector<Complex>& Transmission);

	/** Pure phase mask t = exp(i phi). */
	HOLOWAVEOPTICS_API ValidationReport ApplyPhaseMask(Field2D& Field, const std::vector<double>& PhaseRad);

	/** Real amplitude mask t = a (a >= 0; warning wave.element.non_passive if any a > 1). */
	HOLOWAVEOPTICS_API ValidationReport ApplyAmplitudeMask(Field2D& Field, const std::vector<double>& Amplitude);

	/** Coherent superposition Accumulator += Weight * Other (same grid, wavelength and plane). */
	HOLOWAVEOPTICS_API ValidationReport AddField(Field2D& Accumulator, const Field2D& Other, Complex Weight = Complex(1.0, 0.0));
}
