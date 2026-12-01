// HOLOSPHERE VIRTUAL - sampled scalar complex fields on centred grids (engine-agnostic, ADR-010).
//
// Grid convention (CODING_CONVENTIONS section 3): sample i of N with pitch d sits at x_i = (i - N/2) d (integer
// division), so x = 0 is sample N/2 for even and odd N. Frequencies use the same centred convention after an
// explicit FftShift: f_i = (i - N/2) / (N d). Data is row-major: index = j * Nx + i, column i <-> x, row j <-> y.
//
// Field normalisation: U(x, y) = A exp(i phi) in arbitrary amplitude units (sqrt of power per area). Intensity is
// |U|^2 in the same arbitrary units unless a caller states otherwise; Power() = sum |U|^2 dx dy is the discrete
// approximation of the integral of |U|^2 over the window and is the quantity conserved by unitary propagators.
#pragma once

#include "Science/HoloDiagnostics.h"
#include "Science/HoloScienceTypes.h"
#include "Science/HoloSolverContract.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#ifndef HOLOWAVEOPTICS_API
#define HOLOWAVEOPTICS_API
#endif

namespace holo::wave
{
	/** Declared per-axis dimension limit of the CPU reference wave solvers (SolverInfo::MaxSamplesPerAxis). */
	inline constexpr int kMaxSamplesPerAxis = 16384;

	/** Semantic version of the HoloWaveOptics algorithms, recorded in every SolverInfo. */
	inline constexpr const char* kWaveOpticsVersion = "1.0.0";

	struct GridSpec
	{
		int Nx = 0;
		int Ny = 0;
		double DxM = 0.0;
		double DyM = 0.0;

		/** Centred sample coordinates x_i = (i - Nx/2) dx, y_j = (j - Ny/2) dy. */
		double X(int I) const { return static_cast<double>(I - Nx / 2) * DxM; }
		double Y(int J) const { return static_cast<double>(J - Ny / 2) * DyM; }

		/** Window extents L = N d. */
		double WidthM() const { return static_cast<double>(Nx) * DxM; }
		double HeightM() const { return static_cast<double>(Ny) * DyM; }

		/** Frequency spacing df = 1 / (N d) and Nyquist frequency 1 / (2 d), in cycles per metre. */
		double DfxPerM() const { return 1.0 / (static_cast<double>(Nx) * DxM); }
		double DfyPerM() const { return 1.0 / (static_cast<double>(Ny) * DyM); }
		double NyquistXPerM() const { return 0.5 / DxM; }
		double NyquistYPerM() const { return 0.5 / DyM; }

		/** Centred (shifted) frequency coordinates f_i = (i - N/2) df. */
		double Fx(int I) const { return static_cast<double>(I - Nx / 2) * DfxPerM(); }
		double Fy(int J) const { return static_cast<double>(J - Ny / 2) * DfyPerM(); }

		size_t Count() const { return (Nx > 0 && Ny > 0) ? static_cast<size_t>(Nx) * static_cast<size_t>(Ny) : 0u; }

		bool IsValid() const
		{
			return Nx >= 1 && Ny >= 1 && Nx <= kMaxSamplesPerAxis && Ny <= kMaxSamplesPerAxis
				&& std::isfinite(DxM) && std::isfinite(DyM) && DxM > 0.0 && DyM > 0.0;
		}

		/** Same sample counts and pitches equal to a relative tolerance. */
		bool SameAs(const GridSpec& O, double RelTol = 1e-12) const
		{
			return Nx == O.Nx && Ny == O.Ny
				&& std::fabs(DxM - O.DxM) <= RelTol * std::fabs(DxM)
				&& std::fabs(DyM - O.DyM) <= RelTol * std::fabs(DyM);
		}
	};

	struct Field2D
	{
		GridSpec Grid;
		double WavelengthM = 0.0;   // wavelength in the propagation medium (lambda0 / n), metres
		double PlaneZM = 0.0;       // axial position of the sampling plane, metres (bookkeeping only)
		std::vector<Complex> Data;  // row-major, row = y

		size_t Index(int I, int J) const { return static_cast<size_t>(J) * static_cast<size_t>(Grid.Nx) + static_cast<size_t>(I); }
		Complex& At(int I, int J) { return Data[Index(I, J)]; }
		const Complex& At(int I, int J) const { return Data[Index(I, J)]; }

		bool IsConsistent() const { return Grid.IsValid() && Data.size() == Grid.Count(); }

		/** |U|^2 per sample (arbitrary units). */
		std::vector<double> Intensity() const
		{
			std::vector<double> Out(Data.size());
			for (size_t K = 0; K < Data.size(); ++K) { Out[K] = std::norm(Data[K]); }
			return Out;
		}

		/** |U| per sample. */
		std::vector<double> Amplitude() const
		{
			std::vector<double> Out(Data.size());
			for (size_t K = 0; K < Data.size(); ++K) { Out[K] = std::abs(Data[K]); }
			return Out;
		}

		/** Wrapped phase arg(U) in (-pi, pi]; 0 where U == 0. */
		std::vector<double> Phase() const
		{
			std::vector<double> Out(Data.size());
			for (size_t K = 0; K < Data.size(); ++K) { Out[K] = std::arg(Data[K]); }
			return Out;
		}

		/** Discrete power sum |U|^2 dx dy (arbitrary units x m^2). */
		double Power() const
		{
			double S = 0.0;
			for (const Complex& V : Data) { S += std::norm(V); }
			return S * Grid.DxM * Grid.DyM;
		}

		double PeakIntensity() const
		{
			double M = 0.0;
			for (const Complex& V : Data) { const double I = std::norm(V); M = I > M ? I : M; }
			return M;
		}

		bool HasNonFinite() const
		{
			for (const Complex& V : Data) { if (!IsFinite(V)) { return true; } }
			return false;
		}
	};

	/** Errors: wave.grid.invalid_size, wave.grid.invalid_pitch. */
	HOLOWAVEOPTICS_API ValidationReport ValidateGrid(const GridSpec& Grid);

	/**
	 * Full field check: grid, wavelength (> 0, finite), plane position (finite), data size and non-finite samples.
	 * Errors: wave.grid.*, wave.field.invalid_wavelength, wave.field.invalid_plane, wave.field.size_mismatch,
	 * wave.field.non_finite. Warning: wave.field.zero_power.
	 */
	HOLOWAVEOPTICS_API ValidationReport ValidateField(const Field2D& Field);

	/**
	 * Allocates a zero field after validating the grid and wavelength and checking 16 bytes/sample against MaxBytes
	 * (error wave.resource.memory_limit). OutField is left empty on error.
	 */
	HOLOWAVEOPTICS_API ValidationReport CreateField(const GridSpec& Grid, double WavelengthM, double PlaneZM, Field2D& OutField,
		uint64_t MaxBytes = kDefaultMaxSolverBytes);
}
