// Scientific visualisation helpers: colour maps, ranges, ticks, SI formatting, display resampling.
#include "Science/HoloTest.h"

#include "Science/HoloColormaps.h"

#include <cmath>
#include <limits>
#include <vector>

using namespace holo::viz;

HOLO_TEST(Viz, ColormapEndpointsMatchReference)
{
	// Endpoints of the 256-entry matplotlib tables (rounded to bytes).
	const Rgb8 V0 = Sample(EColormap::Viridis, 0.0), V1 = Sample(EColormap::Viridis, 1.0);
	HOLO_CHECK(V0.R == 68 && V0.G == 1 && V0.B == 84);
	HOLO_CHECK(V1.R == 253 && V1.G == 231 && V1.B == 37);
	const Rgb8 G = Sample(EColormap::Grayscale, 0.5);
	HOLO_CHECK(G.R == 128 && G.G == 128 && G.B == 128);
	HOLO_CHECK(Sample(EColormap::Viridis, -3.0).R == V0.R && Sample(EColormap::Viridis, 7.0).G == V1.G); // clamped
}

HOLO_TEST(Viz, SequentialMapsHaveMonotonicLuminance)
{
	// Perceptually ordered maps must not reverse lightness (colour-blind safe reading of magnitude).
	for (const EColormap M : { EColormap::Viridis, EColormap::Cividis, EColormap::Inferno, EColormap::Grayscale })
	{
		double Prev = -1.0;
		bool bMonotonic = true;
		for (int I = 0; I <= 64; ++I)
		{
			const double L = RelativeLuminance(Sample(M, I / 64.0));
			bMonotonic = bMonotonic && (L >= Prev - 1e-3);
			Prev = L;
		}
		HOLO_CHECK_MSG(bMonotonic, "colour map %d luminance is not monotonic", static_cast<int>(M));
	}
}

HOLO_TEST(Viz, PhaseMapIsCyclicWithConstantLightness)
{
	const Rgb8 A = Sample(EColormap::PhaseCyclic, 0.0), B = Sample(EColormap::PhaseCyclic, 1.0);
	HOLO_CHECK(A.R == B.R && A.G == B.G && A.B == B.B);
	double MinL = 1.0, MaxL = 0.0;
	for (int I = 0; I < 72; ++I)
	{
		const double L = RelativeLuminance(Sample(EColormap::PhaseCyclic, I / 72.0));
		MinL = std::fmin(MinL, L);
		MaxL = std::fmax(MaxL, L);
	}
	// Constant L* = 65 -> relative luminance ~0.34; byte rounding and gamut clipping keep it within +-0.05.
	HOLO_CHECK_NEAR(MinL, 0.34, 0.05);
	HOLO_CHECK_NEAR(MaxL, 0.34, 0.05);
}

HOLO_TEST(Viz, RangeIgnoresNonFiniteAndLogExcludesNonPositive)
{
	const double NaN = std::numeric_limits<double>::quiet_NaN();
	const double Inf = std::numeric_limits<double>::infinity();
	const double V[] = { 3.0, NaN, -2.0, 0.0, Inf, 10.0 };
	const ValueRange Lin = ComputeRange(V, 6, EScale::Linear);
	HOLO_CHECK(Lin.bValid && Lin.Min == -2.0 && Lin.Max == 10.0 && Lin.NonFinite == 2);
	const ValueRange Log = ComputeRange(V, 6, EScale::Log10);
	HOLO_CHECK(Log.bValid && Log.Min == 3.0 && Log.Max == 10.0 && Log.NonPositive == 2);
	const double AllBad[] = { NaN, Inf };
	HOLO_CHECK(!ComputeRange(AllBad, 2, EScale::Linear).bValid);
	std::vector<uint8_t> Px(4 * 6);
	MapToBGRA8(V, 6, Log, EScale::Log10, EColormap::Viridis, Px.data());
	HOLO_CHECK(Px[4 * 1 + 2] == kInvalidColor.R && Px[4 * 1 + 1] == kInvalidColor.G); // NaN
	HOLO_CHECK(Px[4 * 2 + 2] == kInvalidColor.R);                                      // negative under log
	HOLO_CHECK(Px[4 * 5 + 2] == 253 && Px[4 * 5 + 3] == 255);                           // max -> top of viridis, opaque
	HOLO_CHECK(Px[4 * 0 + 2] == 68);                                                    // min -> bottom of viridis
}

HOLO_TEST(Viz, NiceTicksAndSiFormatting)
{
	const std::vector<double> T = NiceTicks(0.0, 1.0, 6);
	HOLO_CHECK(T.size() == 6 && T.front() == 0.0 && std::fabs(T.back() - 1.0) < 1e-12);
	const std::vector<double> T2 = NiceTicks(-0.0031, 0.0047, 5);
	HOLO_CHECK(!T2.empty() && T2.front() >= -0.0031 - 1e-12 && T2.back() <= 0.0047 + 1e-12 && T2.size() <= 6);
	HOLO_CHECK(NiceTicks(2.0, 2.0, 5).size() == 1);
	HOLO_CHECK(FormatSI(0.0012, "m") == "1.2 mm");
	HOLO_CHECK(FormatSI(5.32e-7, "m") == "532 nm");
	HOLO_CHECK(FormatSI(0.0, "W") == "0 W");
	HOLO_CHECK(FormatSI(2500.0, "Hz") == "2.5 kHz");
	HOLO_CHECK(FormatSI(std::numeric_limits<double>::quiet_NaN(), "m") == "invalid");
}

HOLO_TEST(Viz, ResampleBoxPreservesMeanAndMarksEmptyCells)
{
	const int W = 64, H = 48;
	std::vector<double> V(static_cast<size_t>(W) * H);
	double Mean = 0.0;
	for (int Y = 0; Y < H; ++Y)
	{
		for (int X = 0; X < W; ++X) { V[static_cast<size_t>(Y) * W + X] = std::sin(0.3 * X) + 0.1 * Y; Mean += V[static_cast<size_t>(Y) * W + X]; }
	}
	Mean /= (W * H);
	const std::vector<double> R = ResampleBox(V.data(), W, H, 16, 12); // exact 4x4 blocks
	double RMean = 0.0;
	for (double X : R) { RMean += X; }
	RMean /= R.size();
	HOLO_CHECK_NEAR(RMean, Mean, 1e-12);
	const std::vector<double> R2 = ResampleBox(V.data(), W, H, 10, 7); // non-integer ratio, area weights
	double R2Mean = 0.0;
	for (double X : R2) { R2Mean += X; }
	HOLO_CHECK_NEAR(R2Mean / R2.size(), Mean, 1e-9);
	std::vector<double> Bad(4, std::numeric_limits<double>::quiet_NaN());
	const std::vector<double> R3 = ResampleBox(Bad.data(), 2, 2, 1, 1);
	HOLO_CHECK(R3.size() == 1 && std::isnan(R3[0]));
}
