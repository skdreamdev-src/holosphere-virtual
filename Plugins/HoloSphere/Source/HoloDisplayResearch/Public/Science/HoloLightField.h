// HOLOSPHERE VIRTUAL - synthetic light-field research demonstration (engine-agnostic, ADR-010).
//
// SCOPE: research demonstration of a geometric (ray-optics) light field. Not wave optics, not a model of any physical
// light-field display or camera. Every result carries ScopeLabel.
//
// Two-plane parameterisation: a ray is identified by its intersections (u, v) with the aperture plane z = 0 and
// (s, t) with the reference plane z = D (PlaneSeparationM). Its transverse position at depth z is
// x(z) = u + (s - u) z / D. Both planes use the centred grid convention u_i = (i - Nu/2) du, s_i = (i - Ns/2) ds.
// Scene points are isotropic Gaussian voxels: L(u, v, s, t) = sum_p I_p exp(-|x(z_p) - x_p|^2 / (2 sigma_p^2)).
// Shift-and-add refocusing (Ng 2005) to depth z_f, alpha = z_f / D, in reference-plane coordinates:
//   E_alpha(s, t) = 1/(Nu Nv) sum_{u,v} L(u, v, s + u (1 - 1/alpha), t + v (1 - 1/alpha)) (bilinear, zero outside).
// A point at depth z_p is in focus at alpha = z_p / D and appears at s = x_p D / z_p.
#pragma once

#include "Science/HoloDiagnostics.h"
#include "Science/HoloSolverContract.h"

#include <cstdint>
#include <string>
#include <vector>

#ifndef HOLODISPLAYRESEARCH_API
#define HOLODISPLAYRESEARCH_API
#endif

namespace holo::display
{
	inline constexpr const char* kDisplayResearchVersion = "1.0.0";
	inline constexpr const char* kLightFieldScopeLabel =
		"Research demonstration - geometric (ray) light field, two-plane parameterisation, no diffraction; "
		"not a model of any physical display device";

	struct LightFieldPoint
	{
		double XM = 0.0;
		double YM = 0.0;
		double ZM = 0.1;            // depth from the aperture plane (> 0)
		double Intensity = 1.0;     // >= 0, arbitrary units
		double SigmaM = 0.2e-3;     // Gaussian voxel standard deviation (> 0)
	};

	struct LightFieldSettings
	{
		int Nu = 9;                 // angular samples (aperture plane)
		int Nv = 9;
		double PitchUM = 1e-3;
		double PitchVM = 1e-3;
		int Ns = 64;                // spatial samples (reference plane)
		int Nt = 64;
		double PitchSM = 0.1e-3;
		double PitchTM = 0.1e-3;
		double PlaneSeparationM = 0.1; // D
		uint64_t MaxBytes = kDefaultMaxSolverBytes;
	};

	struct LightField
	{
		LightFieldSettings Settings;
		std::vector<double> Radiance; // index ((iv * Nu + iu) * Nt + it) * Ns + is

		double U(int Iu) const { return static_cast<double>(Iu - Settings.Nu / 2) * Settings.PitchUM; }
		double V(int Iv) const { return static_cast<double>(Iv - Settings.Nv / 2) * Settings.PitchVM; }
		double S(int Is) const { return static_cast<double>(Is - Settings.Ns / 2) * Settings.PitchSM; }
		double T(int It) const { return static_cast<double>(It - Settings.Nt / 2) * Settings.PitchTM; }
		size_t Index(int Iu, int Iv, int Is, int It) const
		{
			return ((static_cast<size_t>(Iv) * static_cast<size_t>(Settings.Nu) + static_cast<size_t>(Iu)) * static_cast<size_t>(Settings.Nt)
				+ static_cast<size_t>(It)) * static_cast<size_t>(Settings.Ns) + static_cast<size_t>(Is);
		}
	};

	struct LightFieldResult
	{
		ESolverStatus Status = ESolverStatus::Queued;
		std::string ScopeLabel = kLightFieldScopeLabel;
		SolverInfo Info;
		ValidationReport Diagnostics;
		LightField Field;
		double ElapsedMs = 0.0;
	};

	struct RefocusStackResult
	{
		ESolverStatus Status = ESolverStatus::Queued;
		std::string ScopeLabel = kLightFieldScopeLabel;
		ValidationReport Diagnostics;
		std::vector<double> DepthsM;                 // requested refocus depths z_f
		std::vector<double> Alphas;                  // z_f / D
		std::vector<std::vector<double>> Images;     // Ns x Nt refocused images (row = t)
		std::vector<double> Sharpness;               // N sum E^2 / (sum E)^2 (1 = uniform; larger = more concentrated)
		int BestIndex = -1;                          // argmax Sharpness
		std::vector<double> DepthMapM;               // per (s, t): depth minimising the angular coefficient of variation
		std::vector<uint8_t> DepthValid;             // 1 where the pixel is bright enough to estimate depth
	};

	HOLODISPLAYRESEARCH_API SolverInfo GetLightFieldInfo();

	/** Errors: display.lightfield.invalid_settings, display.lightfield.invalid_point, display.resource.memory_limit. */
	HOLODISPLAYRESEARCH_API ValidationReport ValidateLightField(const LightFieldSettings& Settings, const std::vector<LightFieldPoint>& Points);

	/** Renders the synthetic light field of a point/voxel scene. */
	HOLODISPLAYRESEARCH_API LightFieldResult RenderPointLightField(const LightFieldSettings& Settings, const std::vector<LightFieldPoint>& Points,
		const CancellationToken* Cancel = nullptr, const ProgressFn& Progress = {});

	/** Sub-aperture view (fixed u, v): Ns x Nt image. Empty if indices are out of range. */
	HOLODISPLAYRESEARCH_API std::vector<double> SubApertureView(const LightField& Field, int Iu, int Iv);

	/** Shift-and-add refocus at alpha = z_f / D (alpha > 0). */
	HOLODISPLAYRESEARCH_API ValidationReport RefocusShiftAndAdd(const LightField& Field, double Alpha, std::vector<double>& OutImage);

	/**
	 * Refocus stack over DepthsM plus depth estimation: for every pixel, the depth whose angular samples agree best
	 * (minimum coefficient of variation std/mean across (u, v)), considered only where the refocused value is at least
	 * MinRelativeIntensity of the stack maximum (correspondence cue, cf. Tao et al. 2013).
	 */
	HOLODISPLAYRESEARCH_API RefocusStackResult ComputeRefocusStack(const LightField& Field, const std::vector<double>& DepthsM,
		double MinRelativeIntensity = 0.05, const CancellationToken* Cancel = nullptr);
}
