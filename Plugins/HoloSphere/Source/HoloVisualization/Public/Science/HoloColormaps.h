// HOLOSPHERE VIRTUAL - scientific colour mapping (engine-agnostic, ADR-010; MATERIALS_AND_VFX "Scientific visualizations").
// Display values are derived from, and never written back to, solver results. Simulation resolution is separate
// from display resolution: any resampling is explicit and reported.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#ifndef HOLOVISUALIZATION_API
#define HOLOVISUALIZATION_API
#endif

namespace holo::viz
{
	enum class EColormap : unsigned char
	{
		Viridis,      // perceptually uniform, colour-blind friendly (CC0, Smith & van der Walt)
		Cividis,      // optimised for colour-vision deficiency (Nunez et al. 2018)
		Grayscale,
		Inferno,      // perceptually uniform (CC0)
		PhaseCyclic   // constant-lightness CIELAB hue circle: cyclic, for wrapped phase in (-pi, pi]
	};

	enum class EScale : unsigned char { Linear, Log10 };

	struct Rgb8
	{
		uint8_t R = 0, G = 0, B = 0;
	};

	/** Colour used for non-finite samples (shown in the legend as "invalid"). */
	inline constexpr Rgb8 kInvalidColor{ 255, 0, 255 };

	/** Sample a colour map at t in [0,1] (clamped; PhaseCyclic wraps). */
	HOLOVISUALIZATION_API Rgb8 Sample(EColormap Map, double T);

	/** Relative luminance (sRGB, Rec. 709 weights on linearised channels). */
	HOLOVISUALIZATION_API double RelativeLuminance(const Rgb8& C);

	struct ValueRange
	{
		double Min = 0.0;
		double Max = 0.0;
		bool bValid = false;      // false when no finite (or, for log scale, no positive) sample exists
		size_t NonFinite = 0;     // NaN/inf samples
		size_t NonPositive = 0;   // samples excluded by a log scale
	};

	/** Range of the finite samples (log scale: of the positive samples). */
	HOLOVISUALIZATION_API ValueRange ComputeRange(const double* Values, size_t Count, EScale Scale);

	/**
	 * Maps values to BGRA8 (Unreal FColor byte order) using Range. Values outside the range are clamped for display
	 * only; non-finite values (and non-positive values under a log scale) use kInvalidColor.
	 */
	HOLOVISUALIZATION_API void MapToBGRA8(const double* Values, size_t Count, const ValueRange& Range, EScale Scale, EColormap Map, uint8_t* OutBGRA);

	/** "Nice" tick values (1, 2, 5 x 10^k steps) covering [Min, Max] with at most MaxTicks entries. */
	HOLOVISUALIZATION_API std::vector<double> NiceTicks(double Min, double Max, int MaxTicks);

	/** Formats an SI value with an engineering prefix, e.g. FormatSI(0.0012, "m") = "1.2 mm". */
	HOLOVISUALIZATION_API std::string FormatSI(double Value, const char* Unit, int SignificantDigits = 3);

	/**
	 * Area-average (box) resampling of a W x H image to OutW x OutH for display. Non-finite input samples are
	 * excluded from each average; a cell with no finite input becomes NaN.
	 */
	HOLOVISUALIZATION_API std::vector<double> ResampleBox(const double* Values, int W, int H, int OutW, int OutH);
}
