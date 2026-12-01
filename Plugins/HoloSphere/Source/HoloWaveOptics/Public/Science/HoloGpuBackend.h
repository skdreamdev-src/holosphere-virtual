// HOLOSPHERE VIRTUAL - optional GPU backend for angular-spectrum propagation (Milestone 06, ADR-006, COMPUTE_ARCHITECTURE).
// Engine-agnostic registry: the Unreal module HoloCompute registers a float32 RDG implementation at startup; solvers
// never depend on the renderer. There is no silent fallback: if no backend is registered (e.g. -nullrhi) a GPU request
// fails with an explicit diagnostic and the caller may choose the CPU reference instead.
#pragma once

#include "Science/HoloPropagation.h"

#include <functional>
#include <string>
#include <vector>

#ifndef HOLOWAVEOPTICS_API
#define HOLOWAVEOPTICS_API
#endif

namespace holo::wave
{
	/**
	 * Backend contract: Out = IFFT2( H .* FFT2(In) ) on In's grid (circular convolution, no padding), with H given in
	 * FFT index order (k = 0..N-1, signed frequency SignedFrequencyIndex(k, N) / (N dx)). Return false + Error on failure.
	 */
	using GpuPropagatorFn = std::function<bool(const Field2D& In, const std::vector<Complex>& TransferFunction, Field2D& Out, std::string& Error)>;

	HOLOWAVEOPTICS_API void SetGpuPropagator(GpuPropagatorFn Fn, const std::string& Description);
	HOLOWAVEOPTICS_API void ClearGpuPropagator();
	HOLOWAVEOPTICS_API bool HasGpuPropagator();
	HOLOWAVEOPTICS_API std::string GpuPropagatorDescription();

	/**
	 * Angular-spectrum transfer function H(fx, fy) = exp(i 2 pi z sqrt(1/lambda^2 - fx^2 - fy^2)) evaluated in double
	 * precision with the phase reduced modulo 2 pi before any float conversion (float32 cannot carry k z ~ 1e6 rad).
	 * Evanescent components: Drop -> 0, KeepDecaying -> exp(-2 pi z sqrt(fx^2 + fy^2 - 1/lambda^2)).
	 */
	HOLOWAVEOPTICS_API std::vector<Complex> AngularSpectrumTransferFunction(const GridSpec& Grid, double WavelengthM, double DistanceM, EEvanescentPolicy Evanescent);

	/** Largest grid the GPU backend accepts (power of two per axis, square). */
	inline constexpr int kMaxGpuSamplesPerAxis = 2048;

	/**
	 * Angular-spectrum propagation through the registered GPU backend (float32). Requires Method = AngularSpectrum,
	 * PaddingFactor = 1, a square power-of-two grid <= kMaxGpuSamplesPerAxis. The sampling analysis is identical to the
	 * CPU path; Info.Precision = "float32_gpu"; metric "power_ratio" is reported. Errors: wave.gpu.* codes.
	 */
	HOLOWAVEOPTICS_API PropagationResult PropagateOnGpu(const Field2D& In, const PropagationSettings& Settings);
}
