#include "Science/HoloWaveSources.h"

#include <algorithm>
#include <cmath>

namespace holo::wave
{
	namespace src_detail
	{
		constexpr double kEdgeTolSamples = 1e-6;

		inline bool RequireFinite(ValidationReport& R, double V, const char* Name, const char* Code)
		{
			if (std::isfinite(V)) { return true; }
			R.Error(Code, Format("%s must be finite (got %g).", Name, V));
			return false;
		}

		inline bool RequirePositive(ValidationReport& R, double V, const char* Name, const char* Code)
		{
			if (std::isfinite(V) && V > 0.0) { return true; }
			R.Error(Code, Format("%s must be finite and positive (got %g).", Name, V));
			return false;
		}

		/** Cheap structural check for Apply*: grid, wavelength, sample count (no NaN scan). */
		inline ValidationReport CheckField(const Field2D& F)
		{
			ValidationReport R = ValidateGrid(F.Grid);
			if (!std::isfinite(F.WavelengthM) || !(F.WavelengthM > 0.0))
			{
				R.Error("wave.field.invalid_wavelength", Format("Wavelength %g m must be finite and positive.", F.WavelengthM));
			}
			if (!R.HasErrors() && F.Data.size() != F.Grid.Count())
			{
				R.Error("wave.field.size_mismatch", "Field sample count does not match its grid.");
			}
			return R;
		}

		/** Half-open inclusion -W/2 <= c - centre < W/2 evaluated in sample units (see header). */
		inline bool InsideHalfOpen(double Coord, double Centre, double Width, double Pitch)
		{
			const double U = (Coord - Centre) / Pitch;
			const double H = 0.5 * Width / Pitch;
			return U >= -H - kEdgeTolSamples && U < H - kEdgeTolSamples;
		}

		inline double GridMinX(const GridSpec& G) { return G.X(0) - 0.5 * G.DxM; }
		inline double GridMaxX(const GridSpec& G) { return G.X(G.Nx - 1) + 0.5 * G.DxM; }
		inline double GridMinY(const GridSpec& G) { return G.Y(0) - 0.5 * G.DyM; }
		inline double GridMaxY(const GridSpec& G) { return G.Y(G.Ny - 1) + 0.5 * G.DyM; }

		/** Largest |x - c| over the sample positions of an axis. */
		inline double MaxOffsetX(const GridSpec& G, double C) { return std::max(std::fabs(G.X(0) - C), std::fabs(G.X(G.Nx - 1) - C)); }
		inline double MaxOffsetY(const GridSpec& G, double C) { return std::max(std::fabs(G.Y(0) - C), std::fabs(G.Y(G.Ny - 1) - C)); }

		inline void WarnNarrow(ValidationReport& R, const char* What, double WidthM, double PitchM)
		{
			if (WidthM < 2.0 * PitchM)
			{
				R.Warn("wave.sampling.feature_undersampled", Format("%s of %.4g um spans fewer than 2 samples (pitch %.4g um); its "
					"edges are not resolved. Use a pitch <= %.4g um.", What, WidthM * 1e6, PitchM * 1e6, WidthM * 0.5e6));
			}
		}

		inline void WarnClipped(ValidationReport& R, const GridSpec& G, double X0, double X1, double Y0, double Y1)
		{
			if (X0 < GridMinX(G) || X1 > GridMaxX(G) || Y0 < GridMinY(G) || Y1 > GridMaxY(G))
			{
				R.Warn("wave.element.exceeds_grid", Format("Element spans x [%.4g, %.4g] mm, y [%.4g, %.4g] mm but the grid window is "
					"x [%.4g, %.4g] mm, y [%.4g, %.4g] mm; the window clips it. Enlarge the grid if the clipped part matters.",
					X0 * 1e3, X1 * 1e3, Y0 * 1e3, Y1 * 1e3, GridMinX(G) * 1e3, GridMaxX(G) * 1e3, GridMinY(G) * 1e3, GridMaxY(G) * 1e3));
			}
		}

		inline void WarnIfBlocked(ValidationReport& R, size_t Open)
		{
			if (Open == 0)
			{
				R.Warn("wave.element.blocks_all", "The element transmits through no sample; the field is now identically zero. "
					"Check its size and position against the grid.");
			}
		}
	}

	ValidationReport MakePlaneWave(const GridSpec& Grid, double WavelengthM, double Amplitude, double TiltXRad, double TiltYRad, Field2D& OutField)
	{
		using namespace src_detail;
		ValidationReport R = CreateField(Grid, WavelengthM, 0.0, OutField);
		if (R.HasErrors()) { return R; }
		if (!(std::isfinite(Amplitude) && Amplitude >= 0.0))
		{
			R.Error("wave.source.invalid_parameter", Format("Amplitude must be finite and >= 0 (got %g).", Amplitude));
		}
		RequireFinite(R, TiltXRad, "TiltXRad", "wave.source.invalid_parameter");
		RequireFinite(R, TiltYRad, "TiltYRad", "wave.source.invalid_parameter");
		const double Alpha = std::sin(TiltXRad), Beta = std::sin(TiltYRad);
		if (!R.HasErrors() && !(Alpha * Alpha + Beta * Beta < 1.0))
		{
			R.Error("wave.source.invalid_direction", Format("Direction cosines alpha = %.6g, beta = %.6g give alpha^2 + beta^2 >= 1 "
				"(no propagating plane wave). Reduce the tilts.", Alpha, Beta));
		}
		if (R.HasErrors()) { OutField = Field2D(); return R; }
		const double Fx = Alpha / WavelengthM, Fy = Beta / WavelengthM;
		if (std::fabs(Fx) > Grid.NyquistXPerM() || std::fabs(Fy) > Grid.NyquistYPerM())
		{
			R.Warn("wave.sampling.source_undersampled", Format("Tilt gives spatial frequencies (%.4g, %.4g) /m above the Nyquist limits "
				"(%.4g, %.4g) /m; the sampled wave aliases to a different direction. Keep |sin(tilt)| <= lambda / (2 pitch) = (%.4g, %.4g).",
				Fx, Fy, Grid.NyquistXPerM(), Grid.NyquistYPerM(), WavelengthM / (2.0 * Grid.DxM), WavelengthM / (2.0 * Grid.DyM)));
		}
		for (int J = 0; J < Grid.Ny; ++J)
		{
			const double PhY = kTwoPi * Fy * Grid.Y(J);
			for (int I = 0; I < Grid.Nx; ++I) { OutField.At(I, J) = std::polar(Amplitude, kTwoPi * Fx * Grid.X(I) + PhY); }
		}
		return R;
	}

	ValidationReport MakeGaussianBeam(const GridSpec& Grid, double WavelengthM, const GaussianBeamParams& P, Field2D& OutField)
	{
		using namespace src_detail;
		ValidationReport R = CreateField(Grid, WavelengthM, 0.0, OutField);
		if (R.HasErrors()) { return R; }
		RequirePositive(R, P.WaistRadiusM, "WaistRadiusM", "wave.source.invalid_parameter");
		RequireFinite(R, P.DistanceFromWaistM, "DistanceFromWaistM", "wave.source.invalid_parameter");
		RequireFinite(R, P.CentreXM, "CentreXM", "wave.source.invalid_parameter");
		RequireFinite(R, P.CentreYM, "CentreYM", "wave.source.invalid_parameter");
		if (!(std::isfinite(P.Amplitude) && P.Amplitude >= 0.0))
		{
			R.Error("wave.source.invalid_parameter", Format("Amplitude must be finite and >= 0 (got %g).", P.Amplitude));
		}
		if (R.HasErrors()) { OutField = Field2D(); return R; }

		const GaussianBeamQuantities Q = ComputeGaussianBeam(WavelengthM, P.WaistRadiusM, P.DistanceFromWaistM);
		for (int J = 0; J < Grid.Ny; ++J)
		{
			for (int I = 0; I < Grid.Nx; ++I) { OutField.At(I, J) = GaussianBeamValue(Grid.X(I), Grid.Y(J), WavelengthM, P); }
		}

		const double W = Q.BeamRadiusM;
		const double Pitch = std::max(Grid.DxM, Grid.DyM);
		if (W < 2.0 * Pitch)
		{
			R.Warn("wave.sampling.source_undersampled", Format("Beam radius w = %.4g um spans fewer than 2 samples (pitch %.4g um); "
				"use a pitch <= %.4g um.", W * 1e6, Pitch * 1e6, W * 0.5e6));
		}
		// Wavefront curvature must be sampled where the amplitude is significant (r <= 2.63 w <=> amplitude >= 1e-3).
		const double Rsig = 2.63 * W;
		const double Rx = std::min(Rsig, MaxOffsetX(Grid, P.CentreXM)), Ry = std::min(Rsig, MaxOffsetY(Grid, P.CentreYM));
		const double Fx = Rx * std::fabs(Q.InverseCurvatureRadiusPerM) / WavelengthM, Fy = Ry * std::fabs(Q.InverseCurvatureRadiusPerM) / WavelengthM;
		if (Fx > Grid.NyquistXPerM() || Fy > Grid.NyquistYPerM())
		{
			R.Warn("wave.sampling.source_undersampled", Format("Wavefront curvature (R = %.4g m) reaches local frequencies (%.4g, %.4g) /m "
				"above Nyquist (%.4g, %.4g) /m inside the beam; reduce the pitch or the distance from the waist.",
				1.0 / Q.InverseCurvatureRadiusPerM, Fx, Fy, Grid.NyquistXPerM(), Grid.NyquistYPerM()));
		}
		const double Edge = std::min(std::min(P.CentreXM - GridMinX(Grid), GridMaxX(Grid) - P.CentreXM),
			std::min(P.CentreYM - GridMinY(Grid), GridMaxY(Grid) - P.CentreYM));
		const double EdgeAmp = Edge > 0.0 ? std::exp(-Edge * Edge / (W * W)) : 1.0;
		if (EdgeAmp > 1e-3)
		{
			R.Warn("wave.source.truncated", Format("Beam radius w = %.4g mm but the nearest grid edge is %.4g mm from the beam centre "
				"(relative edge amplitude %.3g > 1e-3); the window truncates the beam. Use a window half-width >= %.4g mm.",
				W * 1e3, Edge * 1e3, EdgeAmp, Rsig * 1e3));
		}
		return R;
	}

	ValidationReport MakePointSource(const GridSpec& Grid, double WavelengthM, double SourceXM, double SourceYM, double DistanceM,
		double Amplitude, ESphericalWaveModel Model, Field2D& OutField)
	{
		using namespace src_detail;
		ValidationReport R = CreateField(Grid, WavelengthM, 0.0, OutField);
		if (R.HasErrors()) { return R; }
		RequireFinite(R, SourceXM, "SourceXM", "wave.source.invalid_parameter");
		RequireFinite(R, SourceYM, "SourceYM", "wave.source.invalid_parameter");
		if (!(std::isfinite(DistanceM) && DistanceM != 0.0))
		{
			R.Error("wave.source.invalid_parameter", Format("DistanceM must be finite and non-zero (got %g).", DistanceM));
		}
		if (!(std::isfinite(Amplitude) && Amplitude >= 0.0))
		{
			R.Error("wave.source.invalid_parameter", Format("Amplitude must be finite and >= 0 (got %g).", Amplitude));
		}
		if (R.HasErrors()) { OutField = Field2D(); return R; }

		const double K = kTwoPi / WavelengthM;
		const double Z = std::fabs(DistanceM);
		const double S = DistanceM > 0.0 ? 1.0 : -1.0;
		const double Kz = std::fmod(K * Z, kTwoPi);
		for (int J = 0; J < Grid.Ny; ++J)
		{
			const double Dy = Grid.Y(J) - SourceYM;
			for (int I = 0; I < Grid.Nx; ++I)
			{
				const double Dx = Grid.X(I) - SourceXM;
				const double Rho2 = Dx * Dx + Dy * Dy;
				if (Model == ESphericalWaveModel::Exact)
				{
					const double Rr = std::sqrt(Rho2 + Z * Z);
					// k r = k z + k (r - z); r - z = rho^2 / (r + z) avoids cancellation.
					OutField.At(I, J) = std::polar(Amplitude * Z / Rr, S * (Kz + K * Rho2 / (Rr + Z)));
				}
				else
				{
					OutField.At(I, J) = std::polar(Amplitude, S * (Kz + K * Rho2 / (2.0 * Z)));
				}
			}
		}
		const double Ax = MaxOffsetX(Grid, SourceXM), Ay = MaxOffsetY(Grid, SourceYM);
		const bool bExact = Model == ESphericalWaveModel::Exact;
		const double Fx = bExact ? Ax / (WavelengthM * std::sqrt(Ax * Ax + Z * Z)) : Ax / (WavelengthM * Z);
		const double Fy = bExact ? Ay / (WavelengthM * std::sqrt(Ay * Ay + Z * Z)) : Ay / (WavelengthM * Z);
		if (Fx > Grid.NyquistXPerM() || Fy > Grid.NyquistYPerM())
		{
			R.Warn("wave.sampling.source_undersampled", Format("Spherical wavefront reaches local frequencies (%.4g, %.4g) /m at the grid "
				"edge, above Nyquist (%.4g, %.4g) /m. Need |z| >= %.4g m (paraxial estimate 2 x_max dx / lambda) or a smaller pitch.",
				Fx, Fy, Grid.NyquistXPerM(), Grid.NyquistYPerM(),
				std::max(2.0 * Ax * Grid.DxM, 2.0 * Ay * Grid.DyM) / WavelengthM));
		}
		return R;
	}

	namespace src_detail
	{
		ValidationReport ApplyRect(Field2D& F, double W, double H, double Cx, double Cy, bool bFullHeight, const char* What)
		{
			ValidationReport R = CheckField(F);
			if (R.HasErrors()) { return R; }
			RequirePositive(R, W, "Aperture width", "wave.element.invalid_parameter");
			if (!bFullHeight) { RequirePositive(R, H, "Aperture height", "wave.element.invalid_parameter"); }
			RequireFinite(R, Cx, "Centre x", "wave.element.invalid_parameter");
			RequireFinite(R, Cy, "Centre y", "wave.element.invalid_parameter");
			if (R.HasErrors()) { return R; }
			const GridSpec& G = F.Grid;
			size_t Open = 0;
			for (int J = 0; J < G.Ny; ++J)
			{
				const bool bInY = bFullHeight || InsideHalfOpen(G.Y(J), Cy, H, G.DyM);
				for (int I = 0; I < G.Nx; ++I)
				{
					if (bInY && InsideHalfOpen(G.X(I), Cx, W, G.DxM)) { ++Open; }
					else { F.At(I, J) = Complex(0.0, 0.0); }
				}
			}
			WarnNarrow(R, What, W, G.DxM);
			if (!bFullHeight)
			{
				WarnNarrow(R, What, H, G.DyM);
				WarnClipped(R, G, Cx - 0.5 * W, Cx + 0.5 * W, Cy - 0.5 * H, Cy + 0.5 * H);
			}
			else
			{
				WarnClipped(R, G, Cx - 0.5 * W, Cx + 0.5 * W, GridMinY(G), GridMaxY(G));
			}
			WarnIfBlocked(R, Open);
			return R;
		}
	}

	ValidationReport ApplyRectangularAperture(Field2D& Field, double WidthM, double HeightM, double CentreXM, double CentreYM)
	{
		return src_detail::ApplyRect(Field, WidthM, HeightM, CentreXM, CentreYM, false, "Rectangular aperture");
	}

	ValidationReport ApplyCircularAperture(Field2D& Field, double DiameterM, double CentreXM, double CentreYM)
	{
		using namespace src_detail;
		ValidationReport R = CheckField(Field);
		if (R.HasErrors()) { return R; }
		RequirePositive(R, DiameterM, "Aperture diameter", "wave.element.invalid_parameter");
		RequireFinite(R, CentreXM, "Centre x", "wave.element.invalid_parameter");
		RequireFinite(R, CentreYM, "Centre y", "wave.element.invalid_parameter");
		if (R.HasErrors()) { return R; }
		const GridSpec& G = Field.Grid;
		const double R2 = 0.25 * DiameterM * DiameterM * (1.0 + 1e-12);
		size_t Open = 0;
		for (int J = 0; J < G.Ny; ++J)
		{
			const double Dy = G.Y(J) - CentreYM;
			for (int I = 0; I < G.Nx; ++I)
			{
				const double Dx = G.X(I) - CentreXM;
				if (Dx * Dx + Dy * Dy <= R2) { ++Open; }
				else { Field.At(I, J) = Complex(0.0, 0.0); }
			}
		}
		WarnNarrow(R, "Circular aperture", DiameterM, std::max(G.DxM, G.DyM));
		WarnClipped(R, G, CentreXM - 0.5 * DiameterM, CentreXM + 0.5 * DiameterM, CentreYM - 0.5 * DiameterM, CentreYM + 0.5 * DiameterM);
		WarnIfBlocked(R, Open);
		return R;
	}

	ValidationReport ApplySingleSlit(Field2D& Field, double SlitWidthM, double SlitHeightM, double CentreXM)
	{
		const bool bFull = !(SlitHeightM > 0.0) && std::isfinite(SlitHeightM);
		return src_detail::ApplyRect(Field, SlitWidthM, SlitHeightM, CentreXM, 0.0, bFull, "Slit");
	}

	ValidationReport ApplyDoubleSlit(Field2D& Field, double SlitWidthM, double CentreSeparationM, double SlitHeightM)
	{
		using namespace src_detail;
		ValidationReport R = CheckField(Field);
		if (R.HasErrors()) { return R; }
		RequirePositive(R, SlitWidthM, "Slit width", "wave.element.invalid_parameter");
		RequirePositive(R, CentreSeparationM, "Slit centre separation", "wave.element.invalid_parameter");
		RequireFinite(R, SlitHeightM, "Slit height", "wave.element.invalid_parameter");
		if (R.HasErrors()) { return R; }
		if (!(CentreSeparationM > SlitWidthM))
		{
			R.Error("wave.element.slits_overlap", Format("Centre separation %.4g um must exceed the slit width %.4g um, otherwise the slits "
				"merge into one aperture.", CentreSeparationM * 1e6, SlitWidthM * 1e6));
			return R;
		}
		const bool bFull = !(SlitHeightM > 0.0);
		const GridSpec& G = Field.Grid;
		const double Half = 0.5 * CentreSeparationM;
		size_t Open = 0;
		for (int J = 0; J < G.Ny; ++J)
		{
			const bool bInY = bFull || InsideHalfOpen(G.Y(J), 0.0, SlitHeightM, G.DyM);
			for (int I = 0; I < G.Nx; ++I)
			{
				const double X = G.X(I);
				if (bInY && (InsideHalfOpen(X, -Half, SlitWidthM, G.DxM) || InsideHalfOpen(X, Half, SlitWidthM, G.DxM))) { ++Open; }
				else { Field.At(I, J) = Complex(0.0, 0.0); }
			}
		}
		WarnNarrow(R, "Slit", SlitWidthM, G.DxM);
		const double Y0 = bFull ? GridMinY(G) : -0.5 * SlitHeightM, Y1 = bFull ? GridMaxY(G) : 0.5 * SlitHeightM;
		WarnClipped(R, G, -Half - 0.5 * SlitWidthM, Half + 0.5 * SlitWidthM, Y0, Y1);
		WarnIfBlocked(R, Open);
		return R;
	}

	namespace src_detail
	{
		/** Pitch along the grating vector direction (worst case of the two axes, projected). */
		inline double ProjectedPitch(const GridSpec& G, double Theta)
		{
			return std::max(std::fabs(std::cos(Theta)) * G.DxM, std::fabs(std::sin(Theta)) * G.DyM);
		}
	}

	ValidationReport ApplyBinaryAmplitudeGrating(Field2D& Field, double PeriodM, double DutyCycle, double OrientationRad, double OffsetM)
	{
		using namespace src_detail;
		ValidationReport R = CheckField(Field);
		if (R.HasErrors()) { return R; }
		RequirePositive(R, PeriodM, "Grating period", "wave.element.invalid_parameter");
		RequireFinite(R, OrientationRad, "Grating orientation", "wave.element.invalid_parameter");
		RequireFinite(R, OffsetM, "Grating offset", "wave.element.invalid_parameter");
		if (!(DutyCycle > 0.0 && DutyCycle < 1.0))
		{
			R.Error("wave.element.invalid_parameter", Format("Duty cycle must lie in (0, 1) (got %g).", DutyCycle));
		}
		if (R.HasErrors()) { return R; }
		const GridSpec& G = Field.Grid;
		const double C = std::cos(OrientationRad), S = std::sin(OrientationRad);
		for (int J = 0; J < G.Ny; ++J)
		{
			for (int I = 0; I < G.Nx; ++I)
			{
				// +1e-9 period guards exact bar edges against round-off (same half-open convention as apertures).
				const double P = (G.X(I) * C + G.Y(J) * S - OffsetM) / PeriodM + 1e-9;
				const double Frac = P - std::floor(P);
				if (!(Frac < DutyCycle)) { Field.At(I, J) = Complex(0.0, 0.0); }
			}
		}
		const double Pp = ProjectedPitch(G, OrientationRad);
		if (PeriodM < 2.0 * Pp || std::min(DutyCycle, 1.0 - DutyCycle) * PeriodM < Pp)
		{
			R.Warn("wave.sampling.feature_undersampled", Format("Grating period %.4g um (duty %.3g) is not resolved by the projected pitch "
				"%.4g um: need period >= 2 pitch and each bar >= 1 pitch. The sampled grating aliases.", PeriodM * 1e6, DutyCycle, Pp * 1e6));
		}
		return R;
	}

	ValidationReport ApplySinusoidalPhaseGrating(Field2D& Field, double PeriodM, double PeakToPeakPhaseRad, double OrientationRad, double OffsetM)
	{
		using namespace src_detail;
		ValidationReport R = CheckField(Field);
		if (R.HasErrors()) { return R; }
		RequirePositive(R, PeriodM, "Grating period", "wave.element.invalid_parameter");
		RequireFinite(R, PeakToPeakPhaseRad, "Peak-to-peak phase", "wave.element.invalid_parameter");
		RequireFinite(R, OrientationRad, "Grating orientation", "wave.element.invalid_parameter");
		RequireFinite(R, OffsetM, "Grating offset", "wave.element.invalid_parameter");
		if (R.HasErrors()) { return R; }
		const GridSpec& G = Field.Grid;
		const double C = std::cos(OrientationRad), S = std::sin(OrientationRad);
		const double M2 = 0.5 * PeakToPeakPhaseRad;
		for (int J = 0; J < G.Ny; ++J)
		{
			for (int I = 0; I < G.Nx; ++I)
			{
				const double P = G.X(I) * C + G.Y(J) * S - OffsetM;
				Field.At(I, J) *= std::polar(1.0, M2 * std::sin(kTwoPi * P / PeriodM));
			}
		}
		// Orders up to |q| ~ m/2 + 1 carry significant power (J_q(m/2) decays fast for q > m/2); they sit at q / period.
		const double Pp = ProjectedPitch(G, OrientationRad);
		const double Qmax = std::fabs(M2) + 1.0;
		if (Qmax / PeriodM > 0.5 / Pp)
		{
			R.Warn("wave.sampling.source_undersampled", Format("Diffraction orders up to |q| = %.3g (frequency %.4g /m) exceed the Nyquist "
				"frequency %.4g /m of the projected pitch %.4g um; use a period >= %.4g um or a smaller pitch.",
				Qmax, Qmax / PeriodM, 0.5 / Pp, Pp * 1e6, 2.0 * Qmax * Pp * 1e6));
		}
		return R;
	}

	ValidationReport ApplyThinLens(Field2D& Field, double FocalLengthM, double PupilDiameterM, double CentreXM, double CentreYM)
	{
		using namespace src_detail;
		ValidationReport R = CheckField(Field);
		if (R.HasErrors()) { return R; }
		if (!(std::isfinite(FocalLengthM) && FocalLengthM != 0.0))
		{
			R.Error("wave.element.invalid_parameter", Format("Focal length must be finite and non-zero (got %g).", FocalLengthM));
		}
		if (!(std::isfinite(PupilDiameterM) && PupilDiameterM >= 0.0))
		{
			R.Error("wave.element.invalid_parameter", Format("Pupil diameter must be finite and >= 0 (got %g).", PupilDiameterM));
		}
		RequireFinite(R, CentreXM, "Centre x", "wave.element.invalid_parameter");
		RequireFinite(R, CentreYM, "Centre y", "wave.element.invalid_parameter");
		if (R.HasErrors()) { return R; }
		const GridSpec& G = Field.Grid;
		const double K = kTwoPi / Field.WavelengthM;
		const bool bPupil = PupilDiameterM > 0.0;
		const double Rp2 = 0.25 * PupilDiameterM * PupilDiameterM * (1.0 + 1e-12);
		for (int J = 0; J < G.Ny; ++J)
		{
			const double Dy = G.Y(J) - CentreYM;
			for (int I = 0; I < G.Nx; ++I)
			{
				const double Dx = G.X(I) - CentreXM;
				const double Rho2 = Dx * Dx + Dy * Dy;
				if (bPupil && Rho2 > Rp2) { Field.At(I, J) = Complex(0.0, 0.0); continue; }
				Field.At(I, J) *= std::polar(1.0, -K * Rho2 / (2.0 * FocalLengthM));
			}
		}
		double Rx = MaxOffsetX(G, CentreXM), Ry = MaxOffsetY(G, CentreYM);
		if (bPupil) { Rx = std::min(Rx, 0.5 * PupilDiameterM); Ry = std::min(Ry, 0.5 * PupilDiameterM); }
		const double Fx = Rx / (Field.WavelengthM * std::fabs(FocalLengthM)), Fy = Ry / (Field.WavelengthM * std::fabs(FocalLengthM));
		if (Fx > G.NyquistXPerM() || Fy > G.NyquistYPerM())
		{
			const double Need = std::max(2.0 * Rx * G.DxM, 2.0 * Ry * G.DyM) / Field.WavelengthM;
			R.Warn("wave.sampling.lens_undersampled", Format("Lens phase reaches local frequencies (%.4g, %.4g) /m at the pupil/grid edge, "
				"above Nyquist (%.4g, %.4g) /m, so the sampled lens aliases. Need |f| >= %.4g m for this pitch and aperture, "
				"or a smaller pitch / pupil.", Fx, Fy, G.NyquistXPerM(), G.NyquistYPerM(), Need));
		}
		if (bPupil)
		{
			WarnNarrow(R, "Lens pupil", PupilDiameterM, std::max(G.DxM, G.DyM));
			WarnClipped(R, G, CentreXM - 0.5 * PupilDiameterM, CentreXM + 0.5 * PupilDiameterM,
				CentreYM - 0.5 * PupilDiameterM, CentreYM + 0.5 * PupilDiameterM);
		}
		return R;
	}

	ValidationReport ApplyTransmissionMask(Field2D& Field, const std::vector<Complex>& Transmission)
	{
		using namespace src_detail;
		ValidationReport R = CheckField(Field);
		if (R.HasErrors()) { return R; }
		if (Transmission.size() != Field.Data.size())
		{
			R.Error("wave.element.mask_size_mismatch", Format("Mask has %llu samples, field has %llu.",
				static_cast<unsigned long long>(Transmission.size()), static_cast<unsigned long long>(Field.Data.size())));
			return R;
		}
		bool bGain = false;
		for (const Complex& T : Transmission)
		{
			if (!IsFinite(T)) { R.Error("wave.element.non_finite", "Mask contains non-finite values."); return R; }
			bGain = bGain || std::norm(T) > 1.0 + 1e-12;
		}
		for (size_t K = 0; K < Field.Data.size(); ++K) { Field.Data[K] *= Transmission[K]; }
		if (bGain)
		{
			R.Warn("wave.element.non_passive", "Mask has |t| > 1 somewhere (optical gain); a passive element has |t| <= 1.");
		}
		return R;
	}

	ValidationReport ApplyPhaseMask(Field2D& Field, const std::vector<double>& PhaseRad)
	{
		using namespace src_detail;
		ValidationReport R = CheckField(Field);
		if (R.HasErrors()) { return R; }
		if (PhaseRad.size() != Field.Data.size())
		{
			R.Error("wave.element.mask_size_mismatch", Format("Phase mask has %llu samples, field has %llu.",
				static_cast<unsigned long long>(PhaseRad.size()), static_cast<unsigned long long>(Field.Data.size())));
			return R;
		}
		for (double P : PhaseRad) { if (!std::isfinite(P)) { R.Error("wave.element.non_finite", "Phase mask contains non-finite values."); return R; } }
		for (size_t K = 0; K < Field.Data.size(); ++K) { Field.Data[K] *= std::polar(1.0, PhaseRad[K]); }
		return R;
	}

	ValidationReport ApplyAmplitudeMask(Field2D& Field, const std::vector<double>& Amplitude)
	{
		using namespace src_detail;
		ValidationReport R = CheckField(Field);
		if (R.HasErrors()) { return R; }
		if (Amplitude.size() != Field.Data.size())
		{
			R.Error("wave.element.mask_size_mismatch", Format("Amplitude mask has %llu samples, field has %llu.",
				static_cast<unsigned long long>(Amplitude.size()), static_cast<unsigned long long>(Field.Data.size())));
			return R;
		}
		bool bGain = false;
		for (double A : Amplitude)
		{
			if (!std::isfinite(A) || A < 0.0)
			{
				R.Error("wave.element.invalid_parameter", "Amplitude mask values must be finite and >= 0 (use ApplyTransmissionMask for "
					"signed or complex transmission).");
				return R;
			}
			bGain = bGain || A > 1.0 + 1e-12;
		}
		for (size_t K = 0; K < Field.Data.size(); ++K) { Field.Data[K] *= Amplitude[K]; }
		if (bGain) { R.Warn("wave.element.non_passive", "Amplitude mask exceeds 1 somewhere (optical gain)."); }
		return R;
	}

	ValidationReport AddField(Field2D& Accumulator, const Field2D& Other, Complex Weight)
	{
		using namespace src_detail;
		ValidationReport R = CheckField(Accumulator);
		R.Append(CheckField(Other));
		if (R.HasErrors()) { return R; }
		if (!IsFinite(Weight)) { R.Error("wave.element.invalid_parameter", "Superposition weight must be finite."); return R; }
		if (!Accumulator.Grid.SameAs(Other.Grid)
			|| std::fabs(Accumulator.WavelengthM - Other.WavelengthM) > 1e-12 * Accumulator.WavelengthM
			|| std::fabs(Accumulator.PlaneZM - Other.PlaneZM) > 1e-12)
		{
			R.Error("wave.element.grid_mismatch", "Superposed fields must share grid, wavelength and plane position; propagate or "
				"resample one field first.");
			return R;
		}
		for (size_t K = 0; K < Accumulator.Data.size(); ++K) { Accumulator.Data[K] += Weight * Other.Data[K]; }
		return R;
	}
}
