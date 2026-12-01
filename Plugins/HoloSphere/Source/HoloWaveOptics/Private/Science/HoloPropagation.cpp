#include "Science/HoloPropagation.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

namespace holo::wave
{
	namespace prop_detail
	{
		constexpr double kSupportAmplitudeRel = 1e-3;          // support: |U| >= 1e-3 max |U| (power 1e-6)
		constexpr double kSpectralContainment = 1.0 - 1e-4;    // spectral extent: 99.99 % of the power
		constexpr double kFraunhoferLimit = 0.125;             // a^2 / (lambda z) <= 1/8  <=>  z >= 2 D^2 / lambda
		constexpr double kQuarterWaveRad = 0.5 * kPi;          // Rayleigh quarter-wave criterion
		constexpr double kRelTol = 1e-12;
		constexpr double kInf = std::numeric_limits<double>::infinity();

		struct FieldInfo
		{
			bool bHasPower = false;
			double SupMinX = 0.0, SupMaxX = 0.0, SupMinY = 0.0, SupMaxY = 0.0;
			double ContainX = 0.0, ContainY = 0.0;
			double EvanescentFraction = 0.0;
			double BandLimitedFraction = 0.0;
		};

		inline bool IsAngularSpectrum(EPropagationMethod M)
		{
			return M == EPropagationMethod::AngularSpectrum || M == EPropagationMethod::BandLimitedAngularSpectrum;
		}

		inline bool IsParaxial(EPropagationMethod M) { return !IsAngularSpectrum(M); }

		inline bool NeedsNonZeroDistance(EPropagationMethod M)
		{
			return M == EPropagationMethod::FresnelImpulseResponse || M == EPropagationMethod::FresnelSingleFft || M == EPropagationMethod::Fraunhofer;
		}

		inline bool IsKnownMethod(EPropagationMethod M) { return static_cast<int>(M) >= 0 && static_cast<int>(M) <= static_cast<int>(EPropagationMethod::Fraunhofer); }

		/** Matsushima & Shimobaba (2009) band limit u = 1 / (lambda sqrt((2 df z)^2 + 1)). */
		inline double MatsushimaLimit(double Df, double Lambda, double Z)
		{
			const double T = 2.0 * Df * Z;
			return 1.0 / (Lambda * std::sqrt(T * T + 1.0));
		}

		inline void BandLimits(const GridSpec& G, double Lambda, const PropagationSettings& S, double& Ux, double& Uy)
		{
			const double Z = std::fabs(S.DistanceM);
			const double P = static_cast<double>(S.PaddingFactor);
			Ux = MatsushimaLimit(1.0 / (P * G.WidthM()), Lambda, Z);
			Uy = MatsushimaLimit(1.0 / (P * G.HeightM()), Lambda, Z);
		}

		/** Exact lateral spread z tan(theta), sin(theta) = lambda f (infinite at/after grazing incidence). */
		inline double ExactSpread(double Z, double Lambda, double F)
		{
			const double S = Lambda * F;
			if (S >= 1.0) { return kInf; }
			return Z * S / std::sqrt(1.0 - S * S);
		}

		/** |k z [sqrt(1 - s^2) - 1 + s^2 / 2]| = k z s^4 / (2 (1 + c)^2), c = sqrt(1 - s^2) (cancellation-free form). */
		inline double ParaxialPhaseError(double K, double Z, double S)
		{
			if (S >= 1.0) { return kInf; }
			const double C = std::sqrt(1.0 - S * S);
			const double S2 = S * S;
			return K * Z * S2 * S2 / (2.0 * (1.0 + C) * (1.0 + C));
		}

		/** Measures support box and spectral statistics (one unpadded FFT). */
		FieldInfo MeasureField(const Field2D& F, double Ux, double Uy, bool bBandLimit)
		{
			FieldInfo Info;
			const GridSpec& G = F.Grid;
			const double Peak = F.PeakIntensity();
			if (!(Peak > 0.0)) { return Info; }
			Info.bHasPower = true;
			const double Thr = kSupportAmplitudeRel * kSupportAmplitudeRel * Peak;
			int I0 = G.Nx, I1 = -1, J0 = G.Ny, J1 = -1;
			for (int J = 0; J < G.Ny; ++J)
			{
				for (int I = 0; I < G.Nx; ++I)
				{
					if (std::norm(F.At(I, J)) >= Thr)
					{
						I0 = std::min(I0, I); I1 = std::max(I1, I);
						J0 = std::min(J0, J); J1 = std::max(J1, J);
					}
				}
			}
			Info.SupMinX = G.X(I0) - 0.5 * G.DxM; Info.SupMaxX = G.X(I1) + 0.5 * G.DxM;
			Info.SupMinY = G.Y(J0) - 0.5 * G.DyM; Info.SupMaxY = G.Y(J1) + 0.5 * G.DyM;

			std::vector<Complex> Spec = F.Data;
			const FftPlan2D Plan(G.Nx, G.Ny);
			Plan.Execute(Spec, EFftDirection::Forward);
			std::vector<double> Mx(static_cast<size_t>(G.Nx / 2 + 1), 0.0), My(static_cast<size_t>(G.Ny / 2 + 1), 0.0);
			const double Dfx = G.DfxPerM(), Dfy = G.DfyPerM();
			const double InvL2 = 1.0 / (F.WavelengthM * F.WavelengthM);
			double Total = 0.0, Evan = 0.0, Cut = 0.0;
			for (int J = 0; J < G.Ny; ++J)
			{
				const int Sy = SignedFrequencyIndex(J, G.Ny);
				const double Fy = Sy * Dfy;
				for (int I = 0; I < G.Nx; ++I)
				{
					const int Sx = SignedFrequencyIndex(I, G.Nx);
					const double Fx = Sx * Dfx;
					const double P = std::norm(Spec[static_cast<size_t>(J) * static_cast<size_t>(G.Nx) + static_cast<size_t>(I)]);
					Total += P;
					Mx[static_cast<size_t>(std::abs(Sx))] += P;
					My[static_cast<size_t>(std::abs(Sy))] += P;
					if (Fx * Fx + Fy * Fy > InvL2) { Evan += P; }
					if (bBandLimit && (std::fabs(Fx) > Ux || std::fabs(Fy) > Uy)) { Cut += P; }
				}
			}
			auto Contain = [Total](const std::vector<double>& M, double Df) {
				double Acc = 0.0;
				for (size_t S = 0; S < M.size(); ++S)
				{
					Acc += M[S];
					if (Acc >= kSpectralContainment * Total) { return static_cast<double>(S) * Df; }
				}
				return static_cast<double>(M.size() - 1) * Df;
			};
			Info.ContainX = Contain(Mx, Dfx);
			Info.ContainY = Contain(My, Dfy);
			Info.EvanescentFraction = Total > 0.0 ? Evan / Total : 0.0;
			Info.BandLimitedFraction = Total > 0.0 ? Cut / Total : 0.0;
			return Info;
		}

		void FillAxis(AxisSampling& A, int N, double D, double Lambda, int P, EPropagationMethod M, double Z,
			double GridMin, double GridMax, const FieldInfo* Info, bool bXAxis)
		{
			A.Samples = N;
			A.PaddedSamples = P * N;
			A.PitchM = D;
			A.ExtentM = N * D;
			A.FrequencyStepPerM = 1.0 / (static_cast<double>(P) * N * D);
			A.NyquistPerM = 0.5 / D;
			A.CriticalDistanceM = N * D * D / Lambda;
			if (Info != nullptr)
			{
				A.SupportMinM = bXAxis ? Info->SupMinX : Info->SupMinY;
				A.SupportMaxM = bXAxis ? Info->SupMaxX : Info->SupMaxY;
				A.SpectralExtentPerM = std::min(bXAxis ? Info->ContainX : Info->ContainY, A.NyquistPerM);
			}
			else
			{
				A.SupportMinM = GridMin;
				A.SupportMaxM = GridMax;
				A.SpectralExtentPerM = A.NyquistPerM;
			}
			if (ChangesOutputPitch(M))
			{
				A.OutputSamples = P * N;
				A.OutputPitchM = Z > 0.0 ? Lambda * Z / (static_cast<double>(P) * N * D) : 0.0;
				A.OutputExtentM = A.OutputSamples * A.OutputPitchM;
			}
			else
			{
				A.OutputSamples = N;
				A.OutputPitchM = D;
				A.OutputExtentM = A.ExtentM;
			}
		}

		const char* ContentLabel(bool bFieldAware) { return bFieldAware ? "field spectrum" : "grid band (Nyquist)"; }

		SamplingReport AnalyzeImpl(const GridSpec& G, double Lambda, const PropagationSettings& S, const FieldInfo* Info)
		{
			SamplingReport Rep;
			Rep.Method = S.Method;
			Rep.WavelengthM = Lambda;
			Rep.DistanceM = S.DistanceM;
			Rep.PaddingFactor = S.PaddingFactor;
			Rep.bFieldAware = Info != nullptr;
			ValidationReport& D = Rep.Diagnostics;
			D.Append(ValidateGrid(G));
			if (!std::isfinite(Lambda) || !(Lambda > 0.0))
			{
				D.Error("wave.field.invalid_wavelength", Format("Wavelength %g m must be finite and positive.", Lambda));
			}
			if (!std::isfinite(S.DistanceM))
			{
				D.Error("wave.settings.invalid_distance", "Propagation distance must be finite.");
			}
			if (S.PaddingFactor != 1 && S.PaddingFactor != 2)
			{
				D.Error("wave.settings.invalid_padding", Format("PaddingFactor must be 1 (none) or 2 (2x zero padding); got %d.", S.PaddingFactor));
			}
			if (!IsKnownMethod(S.Method))
			{
				D.Error("wave.settings.invalid_method", "Unknown propagation method.");
			}
			if (D.HasErrors()) { Rep.bValid = false; return Rep; }

			const EPropagationMethod M = S.Method;
			const double Z = std::fabs(S.DistanceM);
			const int P = S.PaddingFactor;
			if (Z == 0.0 && NeedsNonZeroDistance(M))
			{
				D.Error("wave.settings.zero_distance", Format("%s is singular at z = 0; use a non-zero distance or AngularSpectrum "
					"(identity at z = 0).", ToDisplayName(M)));
				Rep.bValid = false;
				return Rep;
			}

			FillAxis(Rep.X, G.Nx, G.DxM, Lambda, P, M, Z, G.X(0) - 0.5 * G.DxM, G.X(G.Nx - 1) + 0.5 * G.DxM, Info, true);
			FillAxis(Rep.Y, G.Ny, G.DyM, Lambda, P, M, Z, G.Y(0) - 0.5 * G.DyM, G.Y(G.Ny - 1) + 0.5 * G.DyM, Info, false);
			const double InvL = 1.0 / Lambda;
			Rep.bEvanescentInGrid = Rep.X.NyquistPerM * Rep.X.NyquistPerM + Rep.Y.NyquistPerM * Rep.Y.NyquistPerM > InvL * InvL;
			if (Info != nullptr)
			{
				Rep.EvanescentPowerFraction = Info->EvanescentFraction;
				Rep.BandLimitedPowerFraction = M == EPropagationMethod::BandLimitedAngularSpectrum ? Info->BandLimitedFraction : 0.0;
			}

			if (IsAngularSpectrum(M) && S.Evanescent == EEvanescentPolicy::KeepDecaying && S.DistanceM < 0.0 && Rep.bEvanescentInGrid)
			{
				D.Error("wave.evanescent.growing", "KeepDecaying with a negative distance would amplify evanescent components "
					"exponentially (ill-posed back-propagation). Use EEvanescentPolicy::Drop for back-propagation.");
				Rep.bValid = false;
				return Rep;
			}

			const double K = kTwoPi / Lambda;
			AxisSampling* Axes[2] = { &Rep.X, &Rep.Y };
			const char* AxisName[2] = { "x", "y" };

			switch (M)
			{
			case EPropagationMethod::AngularSpectrum:
			case EPropagationMethod::BandLimitedAngularSpectrum:
			{
				const bool bBL = M == EPropagationMethod::BandLimitedAngularSpectrum;
				for (AxisSampling* A : Axes)
				{
					const double U = Z > 0.0 ? MatsushimaLimit(A->FrequencyStepPerM, Lambda, Z) : InvL;
					const double FmaxGrid = std::min(A->NyquistPerM, InvL);
					A->AliasFreeBandPerM = U;
					if (A->NyquistPerM >= InvL) { A->MaxAliasFreeDistanceM = 0.0; }
					else
					{
						const double T = 1.0 / (Lambda * A->NyquistPerM);
						A->MaxAliasFreeDistanceM = std::sqrt(T * T - 1.0) / (2.0 * A->FrequencyStepPerM);
					}
					A->bGridAliasFree = Z == 0.0 || U >= FmaxGrid * (1.0 - kRelTol);
					A->bAliasFree = Info != nullptr ? (Z == 0.0 || A->SpectralExtentPerM <= U) : A->bGridAliasFree;
					if (bBL) { A->bGridAliasFree = true; A->bAliasFree = true; }
					const double Feff = bBL ? std::min(A->SpectralExtentPerM, U) : A->SpectralExtentPerM;
					A->LateralSpreadM = ExactSpread(Z, Lambda, Feff);
				}
				if (!bBL && (!Rep.X.bAliasFree || !Rep.Y.bAliasFree))
				{
					const double Lim = std::min(Rep.X.MaxAliasFreeDistanceM, Rep.Y.MaxAliasFreeDistanceM);
					const double Zc = std::min(Rep.X.CriticalDistanceM, Rep.Y.CriticalDistanceM);
					const std::string Remedy = P == 1
						? Format("Use PaddingFactor 2 (limit %.4g m) or BandLimitedAngularSpectrum.", 2.0 * Lim)
						: Format("Use BandLimitedAngularSpectrum or a larger grid (N >= %.0f at this pitch).",
							std::ceil(std::max(Rep.X.Samples * Z / std::max(Lim, 1e-300), static_cast<double>(Rep.X.Samples))));
					D.Warn("wave.sampling.aliasing", Format("Angular-spectrum transfer function is undersampled at z = %.4g m: its phase "
						"aliases above (%.4g, %.4g) /m while the %s extends to (%.4g, %.4g) /m. Alias-free for z <= %.4g m on this grid "
						"(unpadded z_c = N dx^2 / lambda = %.4g m). %s",
						Z, Rep.X.AliasFreeBandPerM, Rep.Y.AliasFreeBandPerM, ContentLabel(Info != nullptr), Rep.X.SpectralExtentPerM,
						Rep.Y.SpectralExtentPerM, Lim, Zc, Remedy.c_str()));
				}
				else if (!bBL && (!Rep.X.bGridAliasFree || !Rep.Y.bGridAliasFree))
				{
					D.Info("wave.sampling.aliasing_grid_limit", Format("The transfer function aliases above (%.4g, %.4g) /m, but the field "
						"has less than 0.01 %% of its power there (extent (%.4g, %.4g) /m). Results are reliable for this field only; "
						"a field with finer detail would alias. Grid-only alias-free limit: z <= %.4g m.",
						Rep.X.AliasFreeBandPerM, Rep.Y.AliasFreeBandPerM, Rep.X.SpectralExtentPerM, Rep.Y.SpectralExtentPerM,
						std::min(Rep.X.MaxAliasFreeDistanceM, Rep.Y.MaxAliasFreeDistanceM)));
				}
				if (bBL && (Rep.X.AliasFreeBandPerM < std::min(Rep.X.NyquistPerM, InvL) || Rep.Y.AliasFreeBandPerM < std::min(Rep.Y.NyquistPerM, InvL)))
				{
					std::string Extra;
					if (Info != nullptr) { Extra = Format(" The band limit removes %.4g %% of the input power.", 100.0 * Rep.BandLimitedPowerFraction); }
					D.Info("wave.sampling.band_limited", Format("Band-limited ASM keeps |fx| < %.4g /m, |fy| < %.4g /m (grid Nyquist %.4g, %.4g /m); "
						"finest propagated period (%.4g, %.4g) um. Content beyond the limit would leave the window and is removed instead "
						"of aliasing.%s", Rep.X.AliasFreeBandPerM, Rep.Y.AliasFreeBandPerM, Rep.X.NyquistPerM, Rep.Y.NyquistPerM,
						1e6 / Rep.X.AliasFreeBandPerM, 1e6 / Rep.Y.AliasFreeBandPerM, Extra.c_str()));
				}
				if (Rep.bEvanescentInGrid)
				{
					std::string Extra;
					if (Info != nullptr) { Extra = Format(" %.4g %% of the input power is evanescent.", 100.0 * Rep.EvanescentPowerFraction); }
					D.Info("wave.sampling.evanescent_present", Format("Pitch below lambda/2: spatial frequencies above 1/lambda = %.4g /m are "
						"evanescent and are %s.%s", InvL, S.Evanescent == EEvanescentPolicy::Drop ? "dropped (H = 0)" : "kept as decaying waves",
						Extra.c_str()));
				}
				break;
			}
			case EPropagationMethod::FresnelTransferFunction:
			{
				for (AxisSampling* A : Axes)
				{
					const double U = Z > 0.0 ? static_cast<double>(P) * A->ExtentM / (2.0 * Lambda * Z) : kInf;
					A->AliasFreeBandPerM = U;
					A->MaxAliasFreeDistanceM = P * A->CriticalDistanceM;
					A->bGridAliasFree = Z <= A->MaxAliasFreeDistanceM * (1.0 + kRelTol);
					A->bAliasFree = Info != nullptr ? A->SpectralExtentPerM <= U : A->bGridAliasFree;
					A->LateralSpreadM = Z * Lambda * A->SpectralExtentPerM;
				}
				for (int Ax = 0; Ax < 2; ++Ax)
				{
					const AxisSampling& A = *Axes[Ax];
					if (A.bAliasFree)
					{
						if (!A.bGridAliasFree)
						{
							D.Info("wave.sampling.aliasing_grid_limit", Format("Fresnel transfer function aliases above %.4g /m along %s, but the "
								"field has less than 0.01 %% of its power there; reliable for this field only (grid-only limit z <= %.4g m).",
								A.AliasFreeBandPerM, AxisName[Ax], A.MaxAliasFreeDistanceM));
						}
						continue;
					}
					D.Warn("wave.sampling.aliasing", Format("Fresnel transfer function is undersampled along %s: alias-free only for "
						"z <= P N dx^2 / lambda = %.4g m (got z = %.4g m, %s up to %.4g /m, phase aliases above %.4g /m). Need dx >= lambda z / L "
						"= %.4g um at the same window L = %.4g mm, or dx >= sqrt(lambda z / (P N)) = %.4g um at the same N. Alternatively use "
						"FresnelImpulseResponse or FresnelSingleFft (valid for z >= %.4g m), PaddingFactor 2, or BandLimitedAngularSpectrum.",
						AxisName[Ax], A.MaxAliasFreeDistanceM, Z, ContentLabel(Info != nullptr), A.SpectralExtentPerM, A.AliasFreeBandPerM,
						1e6 * Lambda * Z / (P * A.ExtentM), 1e3 * A.ExtentM, 1e6 * std::sqrt(Lambda * Z / (P * A.Samples)),
						P * A.CriticalDistanceM));
				}
				break;
			}
			case EPropagationMethod::FresnelImpulseResponse:
			{
				for (AxisSampling* A : Axes)
				{
					A->MinAliasFreeDistanceM = P * A->CriticalDistanceM;
					A->bGridAliasFree = Z >= A->MinAliasFreeDistanceM * (1.0 - kRelTol);
					A->bAliasFree = A->bGridAliasFree; // the kernel does not depend on the field
					A->LateralSpreadM = Z * Lambda * A->SpectralExtentPerM;
				}
				for (int Ax = 0; Ax < 2; ++Ax)
				{
					const AxisSampling& A = *Axes[Ax];
					if (A.bAliasFree) { continue; }
					D.Warn("wave.sampling.aliasing", Format("Fresnel impulse-response kernel is undersampled at the edge of the %s window: "
						"need z >= P N dx^2 / lambda = %.4g m (got %.4g m). Use FresnelTransferFunction or AngularSpectrum for short "
						"distances (valid for z <= %.4g m), or a coarser pitch.", AxisName[Ax], A.MinAliasFreeDistanceM, Z, A.CriticalDistanceM));
				}
				break;
			}
			case EPropagationMethod::FresnelSingleFft:
			{
				for (AxisSampling* A : Axes)
				{
					const double Agrid = 0.5 * A->ExtentM;
					const double Afield = std::max(std::fabs(A->SupportMinM), std::fabs(A->SupportMaxM));
					A->bGridAliasFree = Z >= A->CriticalDistanceM * (1.0 - kRelTol);
					A->MinAliasFreeDistanceM = 2.0 * (Info != nullptr ? Afield : Agrid) * A->PitchM / Lambda;
					A->bAliasFree = Info != nullptr ? Z >= A->MinAliasFreeDistanceM * (1.0 - kRelTol) : A->bGridAliasFree;
					if (Info == nullptr) { A->MinAliasFreeDistanceM = A->CriticalDistanceM; }
				}
				for (int Ax = 0; Ax < 2; ++Ax)
				{
					const AxisSampling& A = *Axes[Ax];
					if (A.bAliasFree) { continue; }
					const double Aedge = Info != nullptr ? std::max(std::fabs(A.SupportMinM), std::fabs(A.SupportMaxM)) : 0.5 * A.ExtentM;
					D.Warn("wave.sampling.aliasing", Format("Single-FFT Fresnel input chirp exp(i k x^2 / (2z)) is undersampled along %s at "
						"|x| = %.4g mm: need z >= 2 a dx / lambda = %.4g m (got %.4g m). Use FresnelTransferFunction or AngularSpectrum "
						"for short distances.", AxisName[Ax], Aedge * 1e3, A.MinAliasFreeDistanceM, Z));
				}
				break;
			}
			case EPropagationMethod::Fraunhofer:
			{
				const double Ax = std::max(std::fabs(Rep.X.SupportMinM), std::fabs(Rep.X.SupportMaxM));
				const double Ay = std::max(std::fabs(Rep.Y.SupportMinM), std::fabs(Rep.Y.SupportMaxM));
				const double A2 = Info != nullptr ? Ax * Ax + Ay * Ay : 0.25 * (Rep.X.ExtentM * Rep.X.ExtentM + Rep.Y.ExtentM * Rep.Y.ExtentM);
				Rep.FresnelNumber = A2 / (Lambda * Z);
				if (Rep.FresnelNumber > kFraunhoferLimit)
				{
					D.Warn("wave.sampling.fraunhofer_invalid", Format("Fraunhofer number a^2 / (lambda z) = %.4g exceeds %.3g (support radius "
						"a = %.4g mm, %s); the far-field approximation is invalid at z = %.4g m. Need z >= 2 D^2 / lambda = %.4g m (D = 2a), "
						"or use FresnelSingleFft (same output grid) or AngularSpectrum.", Rep.FresnelNumber, kFraunhoferLimit,
						1e3 * std::sqrt(A2), Info != nullptr ? "measured" : "whole window assumed", Z, 8.0 * A2 / Lambda));
				}
				break;
			}
			}

			// Paraxial validity (all Fresnel-family methods and Fraunhofer).
			if (IsParaxial(M))
			{
				const double Fr = std::sqrt(Rep.X.SpectralExtentPerM * Rep.X.SpectralExtentPerM + Rep.Y.SpectralExtentPerM * Rep.Y.SpectralExtentPerM);
				const double Sn = Lambda * Fr;
				Rep.ParaxialPhaseErrorRad = ParaxialPhaseError(K, Z, Sn);
				if (Rep.ParaxialPhaseErrorRad > kQuarterWaveRad)
				{
					D.Warn("wave.model.paraxial_invalid", Format("Paraxial (Fresnel) approximation error ~%.3g rad at spatial frequency %.4g /m "
						"(angle %.3g deg, %s) exceeds the quarter-wave limit pi/2. Use AngularSpectrum or BandLimitedAngularSpectrum "
						"(non-paraxial), or reduce the angular content or distance.", Rep.ParaxialPhaseErrorRad, Fr,
						Sn < 1.0 ? std::asin(Sn) * 180.0 / kPi : 90.0, ContentLabel(Info != nullptr)));
				}
			}

			// Output grid change and output phase sampling (single-FFT / Fraunhofer).
			if (ChangesOutputPitch(M))
			{
				D.Info("wave.sampling.output_pitch_changed", Format("Output pitch is lambda |z| / (P N dx) = (%.4g, %.4g) um on a %d x %d grid "
					"spanning (%.4g, %.4g) mm (input pitch (%.4g, %.4g) um).", 1e6 * Rep.X.OutputPitchM, 1e6 * Rep.Y.OutputPitchM,
					Rep.X.OutputSamples, Rep.Y.OutputSamples, 1e3 * Rep.X.OutputExtentM, 1e3 * Rep.Y.OutputExtentM,
					1e6 * Rep.X.PitchM, 1e6 * Rep.Y.PitchM));
				const double Lim = P * std::min(Rep.X.CriticalDistanceM, Rep.Y.CriticalDistanceM);
				if (Z > Lim * (1.0 + kRelTol))
				{
					D.Info("wave.sampling.output_phase_undersampled", Format("For z > P z_c = %.4g m the output quadratic phase "
						"exp(i k x2^2 / (2z)) is undersampled: the intensity is correct but the output phase must not be propagated further.", Lim));
				}
			}

			// Wraparound (convolution methods, field-aware only).
			if (IsConvolutionMethod(M) && Info != nullptr)
			{
				for (int Ax = 0; Ax < 2; ++Ax)
				{
					AxisSampling& A = *Axes[Ax];
					const double Lo = static_cast<double>(-(A.PaddedSamples / 2)) * A.PitchM - 0.5 * A.PitchM;
					const double Hi = static_cast<double>(A.PaddedSamples - 1 - A.PaddedSamples / 2) * A.PitchM + 0.5 * A.PitchM;
					const double Lo2 = A.SupportMinM - A.LateralSpreadM, Hi2 = A.SupportMaxM + A.LateralSpreadM;
					A.bWithinWindow = Lo2 >= Lo - A.PitchM && Hi2 <= Hi + A.PitchM;
					if (A.bWithinWindow) { continue; }
					const double Need = Hi2 - Lo2;
					D.Warn("wave.sampling.wraparound", Format("Along %s the field support [%.4g, %.4g] mm spreads by %.4g mm over |z| = %.4g m "
						"(spectral extent %.4g /m) to [%.4g, %.4g] mm, beyond the periodic computational window [%.4g, %.4g] mm: content "
						"wraps around. %sor use a window >= %.4g mm (N >= %.0f at this pitch), or a shorter distance.",
						AxisName[Ax], 1e3 * A.SupportMinM, 1e3 * A.SupportMaxM, 1e3 * A.LateralSpreadM, Z, A.SpectralExtentPerM,
						1e3 * Lo2, 1e3 * Hi2, 1e3 * Lo, 1e3 * Hi, P == 1 ? "Use PaddingFactor 2, " : "", 1e3 * Need,
						std::ceil(Need / A.PitchM)));
				}
			}

			Rep.bValid = !D.HasErrors() && D.Count(ESeverity::Warning) == 0;
			return Rep;
		}

		inline void ReportProgress(const ProgressFn& Fn, double F, const char* Stage)
		{
			if (Fn) { Fn(F, Stage); }
		}

		inline bool IsCancelled(const CancellationToken* C) { return C != nullptr && C->IsCancelled(); }
	}

	const char* ToSolverId(EPropagationMethod Method)
	{
		switch (Method)
		{
		case EPropagationMethod::AngularSpectrum: return "wave.angular_spectrum";
		case EPropagationMethod::BandLimitedAngularSpectrum: return "wave.angular_spectrum_band_limited";
		case EPropagationMethod::FresnelTransferFunction: return "wave.fresnel_transfer_function";
		case EPropagationMethod::FresnelImpulseResponse: return "wave.fresnel_impulse_response";
		case EPropagationMethod::FresnelSingleFft: return "wave.fresnel_single_fft";
		case EPropagationMethod::Fraunhofer: return "wave.fraunhofer";
		}
		return "wave.unknown";
	}

	const char* ToDisplayName(EPropagationMethod Method)
	{
		switch (Method)
		{
		case EPropagationMethod::AngularSpectrum: return "Angular spectrum";
		case EPropagationMethod::BandLimitedAngularSpectrum: return "Band-limited angular spectrum";
		case EPropagationMethod::FresnelTransferFunction: return "Fresnel (transfer function)";
		case EPropagationMethod::FresnelImpulseResponse: return "Fresnel (impulse response)";
		case EPropagationMethod::FresnelSingleFft: return "Fresnel (single FFT)";
		case EPropagationMethod::Fraunhofer: return "Fraunhofer";
		}
		return "Unknown";
	}

	bool ParsePropagationMethod(const std::string& Id, EPropagationMethod& OutMethod)
	{
		for (int I = 0; I <= static_cast<int>(EPropagationMethod::Fraunhofer); ++I)
		{
			const EPropagationMethod M = static_cast<EPropagationMethod>(I);
			if (Id == ToSolverId(M)) { OutMethod = M; return true; }
		}
		if (Id == "wave.fresnel") { OutMethod = EPropagationMethod::FresnelTransferFunction; return true; } // preset alias
		return false;
	}

	std::string SamplingReport::ToText() const
	{
		std::string S = Format("%s, lambda = %.6g m, z = %.6g m, padding %dx, %s\n", ToDisplayName(Method), WavelengthM, DistanceM,
			PaddingFactor, bFieldAware ? "field-aware" : "grid-only");
		const AxisSampling* Axes[2] = { &X, &Y };
		const char* Names[2] = { "x", "y" };
		for (int A = 0; A < 2; ++A)
		{
			const AxisSampling& Ax = *Axes[A];
			S += Format("  %s: N=%d (padded %d) dx=%.4g um L=%.4g mm df=%.4g /m Nyq=%.4g /m z_c=%.4g m band=%.4g /m zmax=%.4g m zmin=%.4g m "
				"out: N=%d dx=%.4g um L=%.4g mm; support [%.4g, %.4g] mm, extent %.4g /m, spread %.4g mm; alias-free %s (grid %s), window %s\n",
				Names[A], Ax.Samples, Ax.PaddedSamples, 1e6 * Ax.PitchM, 1e3 * Ax.ExtentM, Ax.FrequencyStepPerM, Ax.NyquistPerM,
				Ax.CriticalDistanceM, Ax.AliasFreeBandPerM, Ax.MaxAliasFreeDistanceM, Ax.MinAliasFreeDistanceM, Ax.OutputSamples,
				1e6 * Ax.OutputPitchM, 1e3 * Ax.OutputExtentM, 1e3 * Ax.SupportMinM, 1e3 * Ax.SupportMaxM, Ax.SpectralExtentPerM,
				1e3 * Ax.LateralSpreadM, Ax.bAliasFree ? "yes" : "NO", Ax.bGridAliasFree ? "yes" : "no", Ax.bWithinWindow ? "ok" : "WRAPS");
		}
		S += Format("  Fresnel number %.4g, paraxial phase error %.4g rad, evanescent in grid %s (%.3g %% power), band-limited %.3g %% power\n",
			FresnelNumber, ParaxialPhaseErrorRad, bEvanescentInGrid ? "yes" : "no", 100.0 * EvanescentPowerFraction, 100.0 * BandLimitedPowerFraction);
		S += Format("  verdict: %s\n", bValid ? "VALID" : "NOT VALID (see diagnostics)");
		S += Diagnostics.ToText();
		return S;
	}

	SamplingReport AnalyzeSampling(const GridSpec& Grid, double WavelengthM, const PropagationSettings& Settings)
	{
		return prop_detail::AnalyzeImpl(Grid, WavelengthM, Settings, nullptr);
	}

	SamplingReport AnalyzeSampling(const Field2D& Input, const PropagationSettings& Settings)
	{
		using namespace prop_detail;
		const ValidationReport FieldReport = ValidateField(Input);
		const bool bSettingsOk = std::isfinite(Settings.DistanceM) && (Settings.PaddingFactor == 1 || Settings.PaddingFactor == 2);
		SamplingReport Rep;
		if (FieldReport.HasErrors() || !bSettingsOk)
		{
			Rep = AnalyzeImpl(Input.Grid, Input.WavelengthM, Settings, nullptr);
			ValidationReport Merged = FieldReport;
			Merged.Append(Rep.Diagnostics);
			Rep.Diagnostics = Merged;
			Rep.bValid = false;
			return Rep;
		}
		double Ux = 0.0, Uy = 0.0;
		BandLimits(Input.Grid, Input.WavelengthM, Settings, Ux, Uy);
		const FieldInfo Info = MeasureField(Input, Ux, Uy, Settings.Method == EPropagationMethod::BandLimitedAngularSpectrum);
		Rep = AnalyzeImpl(Input.Grid, Input.WavelengthM, Settings, Info.bHasPower ? &Info : nullptr);
		ValidationReport Merged = FieldReport;
		Merged.Append(Rep.Diagnostics);
		Rep.Diagnostics = Merged;
		Rep.bValid = !Rep.Diagnostics.HasErrors() && Rep.Diagnostics.Count(ESeverity::Warning) == 0;
		return Rep;
	}

	ResourceEstimate EstimatePropagation(const GridSpec& Grid, const PropagationSettings& Settings)
	{
		ResourceEstimate E;
		if (!Grid.IsValid() || (Settings.PaddingFactor != 1 && Settings.PaddingFactor != 2))
		{
			E.bWithinLimits = false;
			E.Note = "invalid grid or padding factor";
			return E;
		}
		const uint64_t P = static_cast<uint64_t>(Settings.PaddingFactor);
		const uint64_t C = static_cast<uint64_t>(Grid.Nx) * static_cast<uint64_t>(Grid.Ny);
		const uint64_t Cp = C * P * P;
		const bool bConv = IsConvolutionMethod(Settings.Method);
		const uint64_t Cout = bConv ? C : Cp;
		const uint64_t B = sizeof(Complex);
		// work buffer + cached transfer function (convolution methods) + output + transient analysis spectrum copy.
		E.PeakBytes = B * (Cp + (bConv ? Cp : 0u) + Cout + C);
		const double Lp = std::log2(static_cast<double>(std::max<uint64_t>(Cp, 2u)));
		const double L = std::log2(static_cast<double>(std::max<uint64_t>(C, 2u)));
		const double FftP = 5.0 * static_cast<double>(Cp) * Lp, FftC = 5.0 * static_cast<double>(C) * L;
		const int Transforms = Settings.Method == EPropagationMethod::FresnelImpulseResponse ? 3 : (bConv ? 2 : 1);
		E.ApproxFlops = Transforms * FftP + FftC + 30.0 * static_cast<double>(Cp);
		E.bWithinLimits = E.PeakBytes <= Settings.MaxBytes;
		E.Note = Format("%.1f MiB peak (limit %.1f MiB), ~%.3g FLOP, %llu x %llu computational grid", static_cast<double>(E.PeakBytes) / 1048576.0,
			static_cast<double>(Settings.MaxBytes) / 1048576.0, E.ApproxFlops, static_cast<unsigned long long>(P * static_cast<uint64_t>(Grid.Nx)),
			static_cast<unsigned long long>(P * static_cast<uint64_t>(Grid.Ny)));
		return E;
	}

	namespace prop_detail
	{
		/**
		 * Resource check that runs BEFORE the field-aware analysis (which allocates a spectrum copy). Returns true and
		 * fills OutSampling with the grid-only analysis plus wave.resource.memory_limit when the limit is exceeded.
		 */
		bool ExceedsResources(const Field2D& Input, const PropagationSettings& Settings, SamplingReport& OutSampling)
		{
			if (!Input.Grid.IsValid() || (Settings.PaddingFactor != 1 && Settings.PaddingFactor != 2)) { return false; }
			const ResourceEstimate E = EstimatePropagation(Input.Grid, Settings);
			if (E.bWithinLimits) { return false; }
			OutSampling = AnalyzeImpl(Input.Grid, Input.WavelengthM, Settings, nullptr);
			OutSampling.Diagnostics.Error("wave.resource.memory_limit", Format("Propagation needs %s; reduce the grid or padding, or raise "
				"MaxBytes explicitly.", E.Note.c_str()));
			OutSampling.bValid = false;
			return true;
		}
	}

	ValidationReport ValidatePropagation(const Field2D& Input, const PropagationSettings& Settings)
	{
		SamplingReport Limited;
		if (prop_detail::ExceedsResources(Input, Settings, Limited)) { return Limited.Diagnostics; }
		return AnalyzeSampling(Input, Settings).Diagnostics;
	}

	GridSpec PropagationOutputGrid(const GridSpec& Grid, double WavelengthM, const PropagationSettings& Settings)
	{
		if (!ChangesOutputPitch(Settings.Method)) { return Grid; }
		GridSpec O;
		const int P = Settings.PaddingFactor;
		const double Z = std::fabs(Settings.DistanceM);
		O.Nx = P * Grid.Nx;
		O.Ny = P * Grid.Ny;
		O.DxM = WavelengthM * Z / (static_cast<double>(O.Nx) * Grid.DxM);
		O.DyM = WavelengthM * Z / (static_cast<double>(O.Ny) * Grid.DyM);
		return O;
	}

	SolverInfo GetPropagatorInfo(EPropagationMethod Method)
	{
		SolverInfo I;
		I.Id = ToSolverId(Method);
		I.Version = kWaveOpticsVersion;
		I.Domain = "scalar wave optics, free-space propagation between parallel planes in a homogeneous, isotropic, linear, lossless medium";
		I.Precision = "float64_cpu_reference";
		I.MaxSamplesPerAxis = kMaxSamplesPerAxis;
		I.Assumptions = {
			"Scalar field (no polarisation); WavelengthM is the wavelength in the medium",
			"Monochromatic, fully coherent field sampled on a uniform centred grid",
			"Time dependence exp(-i w t): forward propagation accumulates exp(+i k z)",
		};
		I.Limitations = {
			"Not a vector Maxwell solver; high-NA and polarisation effects are not modelled",
			"Sampled hard edges are whole numbers of samples",
		};
		switch (Method)
		{
		case EPropagationMethod::AngularSpectrum:
			I.Assumptions.push_back("Exact scalar (Rayleigh-Sommerfeld-equivalent) transfer function, non-paraxial");
			I.Limitations.push_back("Transfer function aliases for z > ~P N dx^2 / lambda; periodic wraparound unless padded");
			I.Limitations.push_back("Evanescent policy: Drop (default) or KeepDecaying (z >= 0 only)");
			break;
		case EPropagationMethod::BandLimitedAngularSpectrum:
			I.Assumptions.push_back("Exact scalar transfer function restricted to |f| < 1/(lambda sqrt((2 df z)^2 + 1)) (Matsushima & Shimobaba 2009)");
			I.Limitations.push_back("Removes high frequencies that would leave the window (power loss reported); resolution falls with distance");
			break;
		case EPropagationMethod::FresnelTransferFunction:
			I.Assumptions.push_back("Paraxial (Fresnel) approximation");
			I.Limitations.push_back("Alias-free only for z <= P N dx^2 / lambda; periodic wraparound unless padded");
			break;
		case EPropagationMethod::FresnelImpulseResponse:
			I.Assumptions.push_back("Paraxial (Fresnel) approximation; sampled spatial kernel");
			I.Limitations.push_back("Alias-free only for z >= P N dx^2 / lambda; periodic wraparound unless padded");
			break;
		case EPropagationMethod::FresnelSingleFft:
			I.Assumptions.push_back("Paraxial (Fresnel) approximation evaluated with one scaled FFT");
			I.Limitations.push_back("Output pitch lambda |z| / (P N dx) differs from the input pitch; input chirp needs z >= 2 a dx / lambda");
			I.Limitations.push_back("Output phase undersampled for z > P N dx^2 / lambda (intensity unaffected)");
			break;
		case EPropagationMethod::Fraunhofer:
			I.Assumptions.push_back("Far field: Fraunhofer number a^2 / (lambda z) <= 1/8");
			I.Limitations.push_back("Output pitch lambda |z| / (P N dx); invalid in the near field (reported, never replaced)");
			break;
		}
		return I;
	}

	ValidationReport PropagationPlan::Prepare(const GridSpec& Grid, double WavelengthM, const PropagationSettings& InSettings,
		const CancellationToken* Cancel)
	{
		using namespace prop_detail;
		bReady = false;
		Transfer.clear(); ChirpX.clear(); ChirpY.clear(); OutPhaseX.clear(); OutPhaseY.clear();
		Fft = FftPlan2D();
		Sampling = AnalyzeSampling(Grid, WavelengthM, InSettings);
		ValidationReport R = Sampling.Diagnostics;
		if (R.HasErrors()) { return R; }
		const ResourceEstimate E = EstimatePropagation(Grid, InSettings);
		if (!E.bWithinLimits)
		{
			R.Error("wave.resource.memory_limit", Format("Propagation needs %s; reduce the grid or padding, or raise MaxBytes explicitly.", E.Note.c_str()));
			return R;
		}
		InGrid = Grid;
		Wavelength = WavelengthM;
		Config = InSettings;
		const int P = InSettings.PaddingFactor;
		PadNx = P * Grid.Nx;
		PadNy = P * Grid.Ny;
		OutGrid = PropagationOutputGrid(Grid, WavelengthM, InSettings);
		Fft = FftPlan2D(PadNx, PadNy);
		if (!Fft.IsValid())
		{
			R.Error("wave.resource.dimension_limit", Format("FFT size %d x %d is not supported.", PadNx, PadNy));
			return R;
		}

		const double K = kTwoPi / WavelengthM;
		const double Zs = InSettings.DistanceM;
		const double Z = std::fabs(Zs);
		const double Kz = std::fmod(K * Zs, kTwoPi);
		const size_t Count = static_cast<size_t>(PadNx) * static_cast<size_t>(PadNy);
		const double Dfx = 1.0 / (PadNx * Grid.DxM), Dfy = 1.0 / (PadNy * Grid.DyM);
		auto Cancelled = [&]() {
			if (!IsCancelled(Cancel)) { return false; }
			R.Info("wave.run.cancelled", "Cancelled while preparing the propagation operator.");
			Transfer.clear();
			return true;
		};

		switch (InSettings.Method)
		{
		case EPropagationMethod::AngularSpectrum:
		case EPropagationMethod::BandLimitedAngularSpectrum:
		{
			const bool bBL = InSettings.Method == EPropagationMethod::BandLimitedAngularSpectrum;
			double Ux = kInf, Uy = kInf;
			if (bBL) { BandLimits(Grid, WavelengthM, InSettings, Ux, Uy); }
			const double InvL2 = 1.0 / (WavelengthM * WavelengthM);
			const bool bKeep = InSettings.Evanescent == EEvanescentPolicy::KeepDecaying;
			Transfer.resize(Count);
			for (int J = 0; J < PadNy; ++J)
			{
				if ((J & 31) == 0 && Cancelled()) { return R; }
				const double Fy = SignedFrequencyIndex(J, PadNy) * Dfy;
				Complex* Row = Transfer.data() + static_cast<size_t>(J) * static_cast<size_t>(PadNx);
				for (int I = 0; I < PadNx; ++I)
				{
					const double Fx = SignedFrequencyIndex(I, PadNx) * Dfx;
					const double Arg = InvL2 - Fx * Fx - Fy * Fy;
					if (bBL && (std::fabs(Fx) > Ux || std::fabs(Fy) > Uy)) { Row[I] = Complex(0.0, 0.0); }
					else if (Arg >= 0.0) { Row[I] = std::polar(1.0, kTwoPi * Zs * std::sqrt(Arg)); }
					else if (bKeep) { Row[I] = Complex(std::exp(-kTwoPi * Z * std::sqrt(-Arg)), 0.0); }
					else { Row[I] = Complex(0.0, 0.0); }
				}
			}
			break;
		}
		case EPropagationMethod::FresnelTransferFunction:
		{
			const double C = kPi * WavelengthM * Zs;
			Transfer.resize(Count);
			for (int J = 0; J < PadNy; ++J)
			{
				if ((J & 31) == 0 && Cancelled()) { return R; }
				const double Fy = SignedFrequencyIndex(J, PadNy) * Dfy;
				Complex* Row = Transfer.data() + static_cast<size_t>(J) * static_cast<size_t>(PadNx);
				for (int I = 0; I < PadNx; ++I)
				{
					const double Fx = SignedFrequencyIndex(I, PadNx) * Dfx;
					Row[I] = std::polar(1.0, Kz - C * (Fx * Fx + Fy * Fy));
				}
			}
			break;
		}
		case EPropagationMethod::FresnelImpulseResponse:
		{
			// Kernel sampled on the padded grid in natural (ifftshifted) order: index q <-> offset s(q) dx.
			Transfer.resize(Count);
			const Complex Pre = std::polar(1.0, Kz) * Complex(0.0, -1.0 / (WavelengthM * Zs)) * (Grid.DxM * Grid.DyM);
			for (int J = 0; J < PadNy; ++J)
			{
				if ((J & 31) == 0 && Cancelled()) { return R; }
				const double Y = SignedFrequencyIndex(J, PadNy) * Grid.DyM;
				Complex* Row = Transfer.data() + static_cast<size_t>(J) * static_cast<size_t>(PadNx);
				for (int I = 0; I < PadNx; ++I)
				{
					const double X = SignedFrequencyIndex(I, PadNx) * Grid.DxM;
					Row[I] = Pre * std::polar(1.0, K * (X * X + Y * Y) / (2.0 * Zs));
				}
			}
			if (!Fft.Execute(Transfer, EFftDirection::Forward, Cancel)) { Cancelled(); return R; }
			break;
		}
		case EPropagationMethod::FresnelSingleFft:
		case EPropagationMethod::Fraunhofer:
		{
			if (InSettings.Method == EPropagationMethod::FresnelSingleFft)
			{
				ChirpX.resize(static_cast<size_t>(Grid.Nx));
				ChirpY.resize(static_cast<size_t>(Grid.Ny));
				for (int I = 0; I < Grid.Nx; ++I) { const double X = Grid.X(I); ChirpX[static_cast<size_t>(I)] = std::polar(1.0, K * X * X / (2.0 * Zs)); }
				for (int J = 0; J < Grid.Ny; ++J) { const double Y = Grid.Y(J); ChirpY[static_cast<size_t>(J)] = std::polar(1.0, K * Y * Y / (2.0 * Zs)); }
			}
			OutPhaseX.resize(static_cast<size_t>(OutGrid.Nx));
			OutPhaseY.resize(static_cast<size_t>(OutGrid.Ny));
			for (int I = 0; I < OutGrid.Nx; ++I) { const double X = OutGrid.X(I); OutPhaseX[static_cast<size_t>(I)] = std::polar(1.0, K * X * X / (2.0 * Zs)); }
			for (int J = 0; J < OutGrid.Ny; ++J) { const double Y = OutGrid.Y(J); OutPhaseY[static_cast<size_t>(J)] = std::polar(1.0, K * Y * Y / (2.0 * Zs)); }
			// exp(i k z) / (i lambda z) dx dy; for z < 0 the inverse FFT (which includes 1/(Nx Ny)) evaluates the kernel at -f.
			OutScale = std::polar(1.0, Kz) * Complex(0.0, -1.0 / (WavelengthM * Zs)) * (Grid.DxM * Grid.DyM);
			if (Zs < 0.0) { OutScale *= static_cast<double>(PadNx) * static_cast<double>(PadNy); }
			break;
		}
		}
		bReady = true;
		return R;
	}

	ESolverStatus PropagationPlan::Execute(const Field2D& Input, Field2D& Output, const CancellationToken* Cancel, const ProgressFn& Progress) const
	{
		using namespace prop_detail;
		if (!bReady || !Input.Grid.SameAs(InGrid) || Input.Data.size() != InGrid.Count()
			|| std::fabs(Input.WavelengthM - Wavelength) > kRelTol * Wavelength)
		{
			return ESolverStatus::Failed;
		}
		const int Nx = InGrid.Nx, Ny = InGrid.Ny;
		const int Ox = PadNx / 2 - Nx / 2, Oy = PadNy / 2 - Ny / 2;
		const size_t PadRow = static_cast<size_t>(PadNx);
		std::vector<Complex> Work(static_cast<size_t>(PadNx) * static_cast<size_t>(PadNy), Complex(0.0, 0.0));
		ReportProgress(Progress, 0.0, "embed");
		const double Zs = Config.DistanceM;

		if (IsConvolutionMethod(Config.Method))
		{
			for (int J = 0; J < Ny; ++J)
			{
				const Complex* Src = Input.Data.data() + static_cast<size_t>(J) * static_cast<size_t>(Nx);
				Complex* Dst = Work.data() + static_cast<size_t>(J + Oy) * PadRow + static_cast<size_t>(Ox);
				std::copy(Src, Src + Nx, Dst);
			}
			ReportProgress(Progress, 0.05, "forward_fft");
			if (!Fft.Execute(Work, EFftDirection::Forward, Cancel)) { return ESolverStatus::Cancelled; }
			ReportProgress(Progress, 0.45, "transfer");
			for (size_t K = 0; K < Work.size(); ++K) { Work[K] *= Transfer[K]; }
			if (IsCancelled(Cancel)) { return ESolverStatus::Cancelled; }
			ReportProgress(Progress, 0.55, "inverse_fft");
			if (!Fft.Execute(Work, EFftDirection::Inverse, Cancel)) { return ESolverStatus::Cancelled; }
			Output = Field2D();
			Output.Grid = InGrid;
			Output.WavelengthM = Wavelength;
			Output.PlaneZM = Input.PlaneZM + Zs;
			Output.Data.resize(InGrid.Count());
			for (int J = 0; J < Ny; ++J)
			{
				const Complex* Src = Work.data() + static_cast<size_t>(J + Oy) * PadRow + static_cast<size_t>(Ox);
				std::copy(Src, Src + Nx, Output.Data.data() + static_cast<size_t>(J) * static_cast<size_t>(Nx));
			}
		}
		else
		{
			const bool bChirp = !ChirpX.empty();
			const int ShX = PadNx - PadNx / 2, ShY = PadNy - PadNy / 2;
			for (int J = 0; J < Ny; ++J)
			{
				const size_t Q = static_cast<size_t>((J + Oy + ShY) % PadNy) * PadRow;
				for (int I = 0; I < Nx; ++I)
				{
					Complex V = Input.Data[static_cast<size_t>(J) * static_cast<size_t>(Nx) + static_cast<size_t>(I)];
					if (bChirp) { V *= ChirpX[static_cast<size_t>(I)] * ChirpY[static_cast<size_t>(J)]; }
					Work[Q + static_cast<size_t>((I + Ox + ShX) % PadNx)] = V;
				}
			}
			ReportProgress(Progress, 0.1, "fft");
			if (!Fft.Execute(Work, Zs > 0.0 ? EFftDirection::Forward : EFftDirection::Inverse, Cancel)) { return ESolverStatus::Cancelled; }
			ReportProgress(Progress, 0.9, "scale");
			Output = Field2D();
			Output.Grid = OutGrid;
			Output.WavelengthM = Wavelength;
			Output.PlaneZM = Input.PlaneZM + Zs;
			Output.Data.resize(OutGrid.Count());
			for (int My = 0; My < PadNy; ++My)
			{
				const size_t Ky = static_cast<size_t>((My + ShY) % PadNy);
				const Complex Fy = OutScale * OutPhaseY[static_cast<size_t>(My)];
				for (int Mx = 0; Mx < PadNx; ++Mx)
				{
					const size_t Kx = static_cast<size_t>((Mx + ShX) % PadNx);
					Output.Data[static_cast<size_t>(My) * PadRow + static_cast<size_t>(Mx)] = Fy * OutPhaseX[static_cast<size_t>(Mx)] * Work[Ky * PadRow + Kx];
				}
			}
		}
		ReportProgress(Progress, 1.0, "done");
		return ESolverStatus::Completed;
	}

	PropagationResult Propagate(const Field2D& Input, const PropagationSettings& Settings, const CancellationToken* Cancel, const ProgressFn& Progress)
	{
		using namespace prop_detail;
		const auto T0 = std::chrono::steady_clock::now();
		PropagationResult R;
		R.Info = GetPropagatorInfo(Settings.Method);
		R.Status = ESolverStatus::Running;
		auto Finish = [&](ESolverStatus S) {
			R.Status = S;
			if (S != ESolverStatus::Completed) { R.Output = Field2D(); }
			R.ElapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
			return R;
		};
		ReportProgress(Progress, 0.0, "validate");
		// Memory limit first: the field-aware analysis below allocates a spectrum copy of the input.
		if (ExceedsResources(Input, Settings, R.Sampling))
		{
			R.Diagnostics = R.Sampling.Diagnostics;
			return Finish(ESolverStatus::Failed);
		}
		R.Sampling = AnalyzeSampling(Input, Settings);
		R.Diagnostics = R.Sampling.Diagnostics;
		if (R.Diagnostics.HasErrors()) { return Finish(ESolverStatus::Failed); }
		if (IsCancelled(Cancel)) { R.Diagnostics.Info("wave.run.cancelled", "Cancelled before propagation."); return Finish(ESolverStatus::Cancelled); }

		ReportProgress(Progress, 0.15, "prepare");
		PropagationPlan Plan;
		const ValidationReport PlanReport = Plan.Prepare(Input.Grid, Input.WavelengthM, Settings, Cancel);
		if (!Plan.IsReady())
		{
			if (IsCancelled(Cancel)) { R.Diagnostics.Info("wave.run.cancelled", "Cancelled while preparing."); return Finish(ESolverStatus::Cancelled); }
			for (const Diagnostic& D : PlanReport.Items) { if (D.Severity == ESeverity::Error) { R.Diagnostics.Items.push_back(D); } }
			return Finish(ESolverStatus::Failed);
		}
		ProgressFn Sub;
		if (Progress) { Sub = [&Progress](double F, const char* Stage) { Progress(0.25 + 0.75 * F, Stage); }; }
		const ESolverStatus S = Plan.Execute(Input, R.Output, Cancel, Sub);
		if (S == ESolverStatus::Cancelled) { R.Diagnostics.Info("wave.run.cancelled", "Cancelled during propagation."); return Finish(S); }
		if (S != ESolverStatus::Completed)
		{
			R.Diagnostics.Error("wave.run.failed", "Propagation operator rejected the input.");
			return Finish(ESolverStatus::Failed);
		}
		if (R.Output.HasNonFinite())
		{
			R.Diagnostics.Error("wave.output.non_finite", "Propagation produced non-finite samples; check the input magnitude and settings.");
			return Finish(ESolverStatus::Failed);
		}
		const double Pin = Input.Power(), Pout = R.Output.Power();
		Metric Min;
		Min.Name = "power_in"; Min.Value = Pin; Min.bDefined = true; Min.Unit = "arb*m^2";
		Metric Mout;
		Mout.Name = "power_out"; Mout.Value = Pout; Mout.bDefined = true; Mout.Unit = "arb*m^2";
		Metric Ratio;
		Ratio.Name = "power_ratio_out_in";
		Ratio.Unit = "1";
		if (Pin > 0.0) { Ratio.Value = Pout / Pin; Ratio.bDefined = true; }
		else { Ratio.Note = "undefined: input power is zero"; }
		Ratio.Note = Ratio.bDefined ? "power in the output window / input power (padding crop, band limit and dropped evanescent waves reduce it)" : Ratio.Note;
		R.Metrics = { Min, Mout, Ratio };
		return Finish(ESolverStatus::Completed);
	}

	GridSpec LensFourierOutputGrid(const GridSpec& Grid, double WavelengthM, double FocalLengthM)
	{
		GridSpec O = Grid;
		O.DxM = WavelengthM * FocalLengthM / (static_cast<double>(Grid.Nx) * Grid.DxM);
		O.DyM = WavelengthM * FocalLengthM / (static_cast<double>(Grid.Ny) * Grid.DyM);
		return O;
	}

	ValidationReport LensFourierPlan::Prepare(const GridSpec& InputGrid, double WavelengthM, double FocalLengthM)
	{
		bReady = false;
		ValidationReport R = ValidateGrid(InputGrid);
		if (!std::isfinite(WavelengthM) || !(WavelengthM > 0.0))
		{
			R.Error("wave.field.invalid_wavelength", Format("Wavelength %g m must be finite and positive.", WavelengthM));
		}
		if (!std::isfinite(FocalLengthM) || !(FocalLengthM > 0.0))
		{
			R.Error("wave.lens.invalid_focal_length", Format("Fourier-transform lens focal length must be finite and positive (got %g m).", FocalLengthM));
		}
		if (R.HasErrors()) { return R; }
		InGrid = InputGrid;
		OutGrid = LensFourierOutputGrid(InputGrid, WavelengthM, FocalLengthM);
		Wavelength = WavelengthM;
		Focal = FocalLengthM;
		Fft = FftPlan2D(InputGrid.Nx, InputGrid.Ny);
		const double Fr = std::sqrt(InputGrid.NyquistXPerM() * InputGrid.NyquistXPerM() + InputGrid.NyquistYPerM() * InputGrid.NyquistYPerM());
		const double Err = prop_detail::ParaxialPhaseError(kTwoPi / WavelengthM, FocalLengthM, WavelengthM * Fr);
		if (Err > prop_detail::kQuarterWaveRad)
		{
			R.Warn("wave.model.paraxial_invalid", Format("The paraxial 2f Fourier relation is inaccurate at the grid's largest angle "
				"(sin theta = %.4g, phase error ~%.3g rad > pi/2); use a coarser pitch or longer focal length.", WavelengthM * Fr, Err));
		}
		bReady = true;
		return R;
	}

	bool LensFourierPlan::Execute(std::vector<Complex>& Data, EFftDirection Direction, const CancellationToken* Cancel) const
	{
		if (!bReady || Data.size() != InGrid.Count()) { return false; }
		IfftShift2D(Data, InGrid.Nx, InGrid.Ny);
		if (!Fft.Execute(Data, Direction, Cancel)) { return false; }
		FftShift2D(Data, InGrid.Nx, InGrid.Ny);
		const double A = InGrid.DxM * InGrid.DyM / (Wavelength * Focal);
		// Forward: dx dy / (i lambda f) = -i A. Inverse: (i lambda f) / (dx dy) = i / A (IFFT already holds 1/(Nx Ny)).
		const Complex S = Direction == EFftDirection::Forward ? Complex(0.0, -A) : Complex(0.0, 1.0 / A);
		for (Complex& V : Data) { V *= S; }
		return true;
	}

	ValidationReport LensFourierTransform(const Field2D& Input, double FocalLengthM, EFftDirection Direction, Field2D& Output)
	{
		ValidationReport R = ValidateField(Input);
		if (R.HasErrors()) { return R; }
		LensFourierPlan Plan;
		const bool bForward = Direction == EFftDirection::Forward;
		// The pitch map dx -> lambda f / (N dx) is an involution, so the inverse plan's input grid is the image of the focal-plane grid.
		const GridSpec PlanInput = bForward ? Input.Grid : LensFourierOutputGrid(Input.Grid, Input.WavelengthM, FocalLengthM);
		R.Append(Plan.Prepare(PlanInput, Input.WavelengthM, FocalLengthM));
		if (R.HasErrors()) { return R; }
		std::vector<Complex> Data = Input.Data;
		if (!Plan.Execute(Data, Direction)) { R.Error("wave.run.failed", "Lens Fourier transform failed."); return R; }
		Output = Field2D();
		Output.Grid = bForward ? Plan.OutputGrid() : Plan.InputGrid();
		Output.WavelengthM = Input.WavelengthM;
		Output.PlaneZM = Input.PlaneZM + (bForward ? 2.0 : -2.0) * FocalLengthM;
		Output.Data = std::move(Data);
		return R;
	}
}
