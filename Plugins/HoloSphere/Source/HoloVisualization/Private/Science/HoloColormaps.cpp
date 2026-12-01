#include "Science/HoloColormaps.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace holo::viz
{
	namespace colormap_detail
	{
		struct Anchor { double R, G, B; };

		// 17 evenly spaced anchors (t = i/16) of the matplotlib 3.11 colour maps, interpolated linearly in sRGB.
		// Maximum deviation from the 256-entry tables is below 1/255 per channel.
		constexpr Anchor Viridis[17] = {
			{0.267004, 0.004874, 0.329415}, {0.282327, 0.094955, 0.417331}, {0.278826, 0.17549, 0.483397}, {0.258965, 0.251537, 0.524736},
			{0.229739, 0.322361, 0.545706}, {0.19943, 0.387607, 0.554642}, {0.172719, 0.448791, 0.557885}, {0.149039, 0.508051, 0.55725},
			{0.127568, 0.566949, 0.550556}, {0.120638, 0.625828, 0.533488}, {0.157851, 0.683765, 0.501686}, {0.24607, 0.73891, 0.452024},
			{0.369214, 0.788888, 0.382914}, {0.515992, 0.831158, 0.294279}, {0.678489, 0.863742, 0.189503}, {0.845561, 0.887322, 0.099702},
			{0.993248, 0.906157, 0.143936} };
		constexpr Anchor Cividis[17] = {
			{0.0, 0.135112, 0.304751}, {0.0, 0.178802, 0.414764}, {0.103401, 0.220406, 0.43579}, {0.195057, 0.264372, 0.425924},
			{0.263738, 0.307831, 0.422789}, {0.32425, 0.351289, 0.42625}, {0.38083, 0.395164, 0.435653}, {0.435168, 0.439763, 0.451134},
			{0.488697, 0.485318, 0.471008}, {0.54784, 0.531895, 0.471704}, {0.609105, 0.579816, 0.463638}, {0.671991, 0.629316, 0.448018},
			{0.736488, 0.680629, 0.424028}, {0.802667, 0.733978, 0.390153}, {0.870717, 0.789572, 0.343333}, {0.941147, 0.84753, 0.275815},
			{0.995737, 0.909344, 0.217772} };
		constexpr Anchor Inferno[17] = {
			{0.001462, 0.000466, 0.013866}, {0.042253, 0.028139, 0.141141}, {0.129285, 0.047293, 0.290788}, {0.238273, 0.036621, 0.396353},
			{0.3415, 0.062325, 0.429425}, {0.441207, 0.099338, 0.431594}, {0.54092, 0.134729, 0.415123}, {0.640135, 0.171438, 0.381065},
			{0.735683, 0.215906, 0.330245}, {0.822386, 0.275197, 0.266085}, {0.894305, 0.353399, 0.193584}, {0.946965, 0.449191, 0.115272},
			{0.978422, 0.557937, 0.034931}, {0.987874, 0.675267, 0.065257}, {0.974638, 0.797692, 0.206332}, {0.947594, 0.917399, 0.410665},
			{0.988362, 0.998364, 0.644924} };

		inline uint8_t ToByte(double V) { return static_cast<uint8_t>(std::lround(std::clamp(V, 0.0, 1.0) * 255.0)); }

		inline Rgb8 Lerp(const Anchor* Table, double T)
		{
			const double X = std::clamp(T, 0.0, 1.0) * 16.0;
			const int I = std::min(15, static_cast<int>(X));
			const double F = X - I;
			const Anchor& A = Table[I];
			const Anchor& B = Table[I + 1];
			return { ToByte(A.R + (B.R - A.R) * F), ToByte(A.G + (B.G - A.G) * F), ToByte(A.B + (B.B - A.B) * F) };
		}

		inline double LinearToSrgb(double C)
		{
			return C <= 0.0031308 ? 12.92 * C : 1.055 * std::pow(C, 1.0 / 2.4) - 0.055;
		}

		inline double SrgbToLinear(double C)
		{
			return C <= 0.04045 ? C / 12.92 : std::pow((C + 0.055) / 1.055, 2.4);
		}

		/** CIELAB (D65) -> sRGB. */
		inline Rgb8 LabToSrgb(double L, double A, double B)
		{
			const double Fy = (L + 16.0) / 116.0, Fx = Fy + A / 500.0, Fz = Fy - B / 200.0;
			auto Finv = [](double F) { const double F3 = F * F * F; return F3 > 0.008856 ? F3 : (F - 16.0 / 116.0) / 7.787; };
			const double X = 0.95047 * Finv(Fx), Y = 1.0 * Finv(Fy), Z = 1.08883 * Finv(Fz);
			const double Rl = 3.2404542 * X - 1.5371385 * Y - 0.4985314 * Z;
			const double Gl = -0.9692660 * X + 1.8760108 * Y + 0.0415560 * Z;
			const double Bl = 0.0556434 * X - 0.2040259 * Y + 1.0572252 * Z;
			return { ToByte(LinearToSrgb(Rl)), ToByte(LinearToSrgb(Gl)), ToByte(LinearToSrgb(Bl)) };
		}
	}

	Rgb8 Sample(EColormap Map, double T)
	{
		using namespace colormap_detail;
		if (!std::isfinite(T)) { return kInvalidColor; }
		switch (Map)
		{
		case EColormap::Viridis: return Lerp(Viridis, T);
		case EColormap::Cividis: return Lerp(Cividis, T);
		case EColormap::Inferno: return Lerp(Inferno, T);
		case EColormap::Grayscale: { const uint8_t V = ToByte(T); return { V, V, V }; }
		case EColormap::PhaseCyclic:
		{
			// Hue circle at constant lightness L* = 65, chroma 38, in CIELAB: cyclic, no lightness cue for phase.
			const double W = T - std::floor(T);
			const double H = 2.0 * 3.14159265358979323846 * W;
			return LabToSrgb(65.0, 38.0 * std::cos(H), 38.0 * std::sin(H));
		}
		}
		return kInvalidColor;
	}

	double RelativeLuminance(const Rgb8& C)
	{
		using namespace colormap_detail;
		return 0.2126 * SrgbToLinear(C.R / 255.0) + 0.7152 * SrgbToLinear(C.G / 255.0) + 0.0722 * SrgbToLinear(C.B / 255.0);
	}

	ValueRange ComputeRange(const double* Values, size_t Count, EScale Scale)
	{
		ValueRange R;
		R.Min = std::numeric_limits<double>::infinity();
		R.Max = -std::numeric_limits<double>::infinity();
		for (size_t I = 0; I < Count; ++I)
		{
			const double V = Values[I];
			if (!std::isfinite(V)) { ++R.NonFinite; continue; }
			if (Scale == EScale::Log10 && !(V > 0.0)) { ++R.NonPositive; continue; }
			R.Min = std::min(R.Min, V);
			R.Max = std::max(R.Max, V);
		}
		R.bValid = R.Min <= R.Max;
		if (!R.bValid) { R.Min = R.Max = 0.0; }
		return R;
	}

	void MapToBGRA8(const double* Values, size_t Count, const ValueRange& Range, EScale Scale, EColormap Map, uint8_t* Out)
	{
		const bool bLog = Scale == EScale::Log10;
		const double Lo = bLog ? (Range.Min > 0 ? std::log10(Range.Min) : 0.0) : Range.Min;
		const double Hi = bLog ? (Range.Max > 0 ? std::log10(Range.Max) : 0.0) : Range.Max;
		const double Span = Hi - Lo;
		for (size_t I = 0; I < Count; ++I)
		{
			const double V = Values[I];
			Rgb8 C;
			if (!Range.bValid || !std::isfinite(V) || (bLog && !(V > 0.0)))
			{
				C = kInvalidColor;
			}
			else
			{
				const double X = bLog ? std::log10(V) : V;
				const double T = Span > 0.0 ? (X - Lo) / Span : 0.5;
				C = Sample(Map, Map == EColormap::PhaseCyclic ? T : std::clamp(T, 0.0, 1.0));
			}
			Out[4 * I + 0] = C.B;
			Out[4 * I + 1] = C.G;
			Out[4 * I + 2] = C.R;
			Out[4 * I + 3] = 255;
		}
	}

	std::vector<double> NiceTicks(double Min, double Max, int MaxTicks)
	{
		std::vector<double> Ticks;
		if (!std::isfinite(Min) || !std::isfinite(Max) || MaxTicks < 2) { return Ticks; }
		if (Min > Max) { std::swap(Min, Max); }
		if (Min == Max) { Ticks.push_back(Min); return Ticks; }
		const double Raw = (Max - Min) / (MaxTicks - 1);
		const double Mag = std::pow(10.0, std::floor(std::log10(Raw)));
		double Step = Mag;
		for (const double M : { 1.0, 2.0, 5.0, 10.0 })
		{
			Step = M * Mag;
			if (std::ceil(Max / Step) - std::floor(Min / Step) + 1 <= MaxTicks) { break; }
		}
		const double First = std::ceil(Min / Step - 1e-9) * Step;
		for (double T = First; T <= Max + Step * 1e-9; T += Step)
		{
			Ticks.push_back(std::fabs(T) < Step * 1e-12 ? 0.0 : T);
			if (static_cast<int>(Ticks.size()) > MaxTicks + 1) { break; }
		}
		return Ticks;
	}

	std::string FormatSI(double Value, const char* Unit, int Digits)
	{
		if (!std::isfinite(Value)) { return "invalid"; }
		struct Prefix { double Scale; const char* Symbol; };
		static const Prefix Prefixes[] = { {1e9, "G"}, {1e6, "M"}, {1e3, "k"}, {1.0, ""}, {1e-3, "m"}, {1e-6, "\xC2\xB5"}, {1e-9, "n"}, {1e-12, "p"}, {1e-15, "f"} };
		const double A = std::fabs(Value);
		const Prefix* P = &Prefixes[3];
		if (A > 0.0)
		{
			for (const Prefix& Pr : Prefixes)
			{
				if (A >= Pr.Scale * 0.9995) { P = &Pr; break; }
				P = &Pr;
			}
		}
		char Buf[64];
		std::snprintf(Buf, sizeof(Buf), "%.*g %s%s", Digits, Value / P->Scale, P->Symbol, Unit ? Unit : "");
		return std::string(Buf);
	}

	std::vector<double> ResampleBox(const double* Values, int W, int H, int OutW, int OutH)
	{
		std::vector<double> Out;
		if (W <= 0 || H <= 0 || OutW <= 0 || OutH <= 0) { return Out; }
		Out.assign(static_cast<size_t>(OutW) * static_cast<size_t>(OutH), std::numeric_limits<double>::quiet_NaN());
		for (int Oy = 0; Oy < OutH; ++Oy)
		{
			const double Y0 = static_cast<double>(Oy) * H / OutH, Y1 = static_cast<double>(Oy + 1) * H / OutH;
			for (int Ox = 0; Ox < OutW; ++Ox)
			{
				const double X0 = static_cast<double>(Ox) * W / OutW, X1 = static_cast<double>(Ox + 1) * W / OutW;
				double Sum = 0.0, Weight = 0.0;
				for (int Y = static_cast<int>(Y0); Y < std::min(H, static_cast<int>(std::ceil(Y1))); ++Y)
				{
					const double Wy = std::min(Y1, Y + 1.0) - std::max(Y0, static_cast<double>(Y));
					for (int X = static_cast<int>(X0); X < std::min(W, static_cast<int>(std::ceil(X1))); ++X)
					{
						const double V = Values[static_cast<size_t>(Y) * W + X];
						if (!std::isfinite(V)) { continue; }
						const double Wx = std::min(X1, X + 1.0) - std::max(X0, static_cast<double>(X));
						Sum += V * Wx * Wy;
						Weight += Wx * Wy;
					}
				}
				if (Weight > 0.0) { Out[static_cast<size_t>(Oy) * OutW + Ox] = Sum / Weight; }
			}
		}
		return Out;
	}
}
