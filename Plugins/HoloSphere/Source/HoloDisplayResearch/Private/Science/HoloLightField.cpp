#include "Science/HoloLightField.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace holo::display
{
	namespace lf_detail
	{
		/** Bilinear sample of view (Iu, Iv) at continuous reference-plane position (S, T); 0 outside the grid. */
		double Sample(const LightField& F, int Iu, int Iv, double S, double T)
		{
			const LightFieldSettings& C = F.Settings;
			const double Fs = S / C.PitchSM + static_cast<double>(C.Ns / 2);
			const double Ft = T / C.PitchTM + static_cast<double>(C.Nt / 2);
			const double S0 = std::floor(Fs), T0 = std::floor(Ft);
			const double Ws = Fs - S0, Wt = Ft - T0;
			const int Is = static_cast<int>(S0), It = static_cast<int>(T0);
			double Acc = 0.0;
			for (int Dt = 0; Dt < 2; ++Dt)
			{
				const int Jt = It + Dt;
				if (Jt < 0 || Jt >= C.Nt) { continue; }
				const double Wy = Dt == 0 ? 1.0 - Wt : Wt;
				for (int Ds = 0; Ds < 2; ++Ds)
				{
					const int Js = Is + Ds;
					if (Js < 0 || Js >= C.Ns) { continue; }
					const double Wx = Ds == 0 ? 1.0 - Ws : Ws;
					Acc += Wx * Wy * F.Radiance[F.Index(Iu, Iv, Js, Jt)];
				}
			}
			return Acc;
		}

		bool SettingsOk(const LightFieldSettings& C)
		{
			auto Pos = [](double V) { return std::isfinite(V) && V > 0.0; };
			return C.Nu >= 1 && C.Nv >= 1 && C.Ns >= 2 && C.Nt >= 2 && C.Nu <= 1024 && C.Nv <= 1024 && C.Ns <= 16384 && C.Nt <= 16384
				&& Pos(C.PitchUM) && Pos(C.PitchVM) && Pos(C.PitchSM) && Pos(C.PitchTM) && Pos(C.PlaneSeparationM);
		}

		bool FieldOk(const LightField& F)
		{
			const LightFieldSettings& C = F.Settings;
			return SettingsOk(C) && F.Radiance.size() == static_cast<size_t>(C.Nu) * C.Nv * C.Ns * C.Nt;
		}
	}

	SolverInfo GetLightFieldInfo()
	{
		SolverInfo I;
		I.Id = "display.light_field";
		I.Version = kDisplayResearchVersion;
		I.Domain = kLightFieldScopeLabel;
		I.Precision = "float64_cpu_reference";
		I.MaxSamplesPerAxis = 16384;
		I.Assumptions = { "Geometric optics: straight rays in a homogeneous medium, no diffraction or occlusion",
			"Scene points are isotropic Gaussian voxels that emit equally in all directions (Lambertian)" };
		I.Limitations = { "Not a model of any physical light-field display or camera", "Bilinear resampling blurs refocused images by up to one sample",
			"Depth estimation is a heuristic correspondence cue, valid for textured/point-like scenes" };
		return I;
	}

	ValidationReport ValidateLightField(const LightFieldSettings& C, const std::vector<LightFieldPoint>& Points)
	{
		ValidationReport R;
		if (!lf_detail::SettingsOk(C))
		{
			R.Error("display.lightfield.invalid_settings", "Light-field settings need Nu, Nv >= 1 (<= 1024), Ns, Nt >= 2 (<= 16384) and finite "
				"positive pitches and plane separation.");
			return R;
		}
		const uint64_t Bytes = static_cast<uint64_t>(C.Nu) * C.Nv * C.Ns * C.Nt * sizeof(double);
		if (Bytes > C.MaxBytes)
		{
			R.Error("display.resource.memory_limit", Format("Light field needs %.1f MiB, above the limit %.1f MiB.", static_cast<double>(Bytes) / 1048576.0,
				static_cast<double>(C.MaxBytes) / 1048576.0));
		}
		if (Points.empty()) { R.Warn("display.lightfield.empty_scene", "The scene has no points; the light field is zero."); }
		for (size_t K = 0; K < Points.size(); ++K)
		{
			const LightFieldPoint& P = Points[K];
			if (!std::isfinite(P.XM) || !std::isfinite(P.YM) || !std::isfinite(P.ZM) || !(P.ZM > 0.0) || !std::isfinite(P.Intensity)
				|| P.Intensity < 0.0 || !std::isfinite(P.SigmaM) || !(P.SigmaM > 0.0))
			{
				R.Error("display.lightfield.invalid_point", Format("Point %llu needs finite coordinates, depth z > 0, intensity >= 0 and sigma > 0.",
					static_cast<unsigned long long>(K)));
				continue;
			}
			const double Projected = P.SigmaM * C.PlaneSeparationM / P.ZM;
			if (Projected < 0.5 * std::min(C.PitchSM, C.PitchTM))
			{
				R.Warn("display.lightfield.undersampled_point", Format("Point %llu projects to sigma %.3g um on the reference plane, below half "
					"the spatial pitch (%.3g um); its views alias. Increase SigmaM or reduce the pitch.", static_cast<unsigned long long>(K),
					Projected * 1e6, std::min(C.PitchSM, C.PitchTM) * 1e6));
			}
		}
		return R;
	}

	LightFieldResult RenderPointLightField(const LightFieldSettings& C, const std::vector<LightFieldPoint>& Points, const CancellationToken* Cancel,
		const ProgressFn& Progress)
	{
		const auto T0 = std::chrono::steady_clock::now();
		LightFieldResult R;
		R.Info = GetLightFieldInfo();
		R.Diagnostics = ValidateLightField(C, Points);
		auto Finish = [&](ESolverStatus S) {
			R.Status = S;
			if (S != ESolverStatus::Completed) { R.Field.Radiance.clear(); }
			R.ElapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
			return R;
		};
		if (R.Diagnostics.HasErrors()) { return Finish(ESolverStatus::Failed); }
		R.Field.Settings = C;
		R.Field.Radiance.assign(static_cast<size_t>(C.Nu) * C.Nv * C.Ns * C.Nt, 0.0);
		const double D = C.PlaneSeparationM;
		for (int Iv = 0; Iv < C.Nv; ++Iv)
		{
			for (int Iu = 0; Iu < C.Nu; ++Iu)
			{
				if (Cancel != nullptr && Cancel->IsCancelled()) { R.Diagnostics.Info("display.run.cancelled", "Cancelled."); return Finish(ESolverStatus::Cancelled); }
				const double U = R.Field.U(Iu), V = R.Field.V(Iv);
				for (int It = 0; It < C.Nt; ++It)
				{
					const double T = R.Field.T(It);
					for (int Is = 0; Is < C.Ns; ++Is)
					{
						const double S = R.Field.S(Is);
						double L = 0.0;
						for (const LightFieldPoint& P : Points)
						{
							const double X = U + (S - U) * P.ZM / D, Y = V + (T - V) * P.ZM / D;
							const double Dx = X - P.XM, Dy = Y - P.YM;
							L += P.Intensity * std::exp(-(Dx * Dx + Dy * Dy) / (2.0 * P.SigmaM * P.SigmaM));
						}
						R.Field.Radiance[R.Field.Index(Iu, Iv, Is, It)] = L;
					}
				}
				if (Progress) { Progress(static_cast<double>(Iv * C.Nu + Iu + 1) / static_cast<double>(C.Nu * C.Nv), "render"); }
			}
		}
		return Finish(ESolverStatus::Completed);
	}

	std::vector<double> SubApertureView(const LightField& F, int Iu, int Iv)
	{
		std::vector<double> Out;
		if (!lf_detail::FieldOk(F) || Iu < 0 || Iv < 0 || Iu >= F.Settings.Nu || Iv >= F.Settings.Nv) { return Out; }
		const size_t Start = F.Index(Iu, Iv, 0, 0);
		Out.assign(F.Radiance.begin() + static_cast<std::ptrdiff_t>(Start),
			F.Radiance.begin() + static_cast<std::ptrdiff_t>(Start + static_cast<size_t>(F.Settings.Ns) * F.Settings.Nt));
		return Out;
	}

	ValidationReport RefocusShiftAndAdd(const LightField& F, double Alpha, std::vector<double>& OutImage)
	{
		ValidationReport R;
		if (!lf_detail::FieldOk(F)) { R.Error("display.lightfield.invalid_field", "Light field is empty or inconsistent with its settings."); return R; }
		if (!std::isfinite(Alpha) || !(Alpha > 0.0)) { R.Error("display.lightfield.invalid_alpha", Format("Refocus parameter alpha must be > 0 (got %g).", Alpha)); return R; }
		const LightFieldSettings& C = F.Settings;
		const double Shift = 1.0 - 1.0 / Alpha;
		const double Norm = 1.0 / static_cast<double>(C.Nu * C.Nv);
		OutImage.assign(static_cast<size_t>(C.Ns) * C.Nt, 0.0);
		for (int Iv = 0; Iv < C.Nv; ++Iv)
		{
			for (int Iu = 0; Iu < C.Nu; ++Iu)
			{
				const double Du = F.U(Iu) * Shift, Dv = F.V(Iv) * Shift;
				for (int It = 0; It < C.Nt; ++It)
				{
					for (int Is = 0; Is < C.Ns; ++Is)
					{
						OutImage[static_cast<size_t>(It) * C.Ns + static_cast<size_t>(Is)] += Norm * lf_detail::Sample(F, Iu, Iv, F.S(Is) + Du, F.T(It) + Dv);
					}
				}
			}
		}
		return R;
	}

	RefocusStackResult ComputeRefocusStack(const LightField& F, const std::vector<double>& DepthsM, double MinRelativeIntensity,
		const CancellationToken* Cancel)
	{
		RefocusStackResult Out;
		if (!lf_detail::FieldOk(F))
		{
			Out.Diagnostics.Error("display.lightfield.invalid_field", "Light field is empty or inconsistent with its settings.");
			Out.Status = ESolverStatus::Failed;
			return Out;
		}
		if (DepthsM.empty()) { Out.Diagnostics.Error("display.lightfield.no_depths", "Provide at least one refocus depth."); }
		for (double Z : DepthsM)
		{
			if (!std::isfinite(Z) || !(Z > 0.0)) { Out.Diagnostics.Error("display.lightfield.invalid_depth", Format("Refocus depth %g m must be > 0.", Z)); }
		}
		if (!std::isfinite(MinRelativeIntensity) || MinRelativeIntensity < 0.0 || MinRelativeIntensity > 1.0)
		{
			Out.Diagnostics.Error("display.lightfield.invalid_threshold", "MinRelativeIntensity must lie in [0, 1].");
		}
		if (Out.Diagnostics.HasErrors()) { Out.Status = ESolverStatus::Failed; return Out; }

		const LightFieldSettings& C = F.Settings;
		const size_t Npix = static_cast<size_t>(C.Ns) * C.Nt;
		const double Nang = static_cast<double>(C.Nu * C.Nv);
		std::vector<std::vector<double>> Cv(DepthsM.size());
		double StackMax = 0.0;
		for (size_t K = 0; K < DepthsM.size(); ++K)
		{
			if (Cancel != nullptr && Cancel->IsCancelled())
			{
				Out = RefocusStackResult();
				Out.Status = ESolverStatus::Cancelled;
				Out.Diagnostics.Info("display.run.cancelled", "Cancelled.");
				return Out;
			}
			const double Alpha = DepthsM[K] / C.PlaneSeparationM;
			const double Shift = 1.0 - 1.0 / Alpha;
			std::vector<double> Sum(Npix, 0.0), Sum2(Npix, 0.0);
			for (int Iv = 0; Iv < C.Nv; ++Iv)
			{
				for (int Iu = 0; Iu < C.Nu; ++Iu)
				{
					const double Du = F.U(Iu) * Shift, Dv = F.V(Iv) * Shift;
					for (int It = 0; It < C.Nt; ++It)
					{
						for (int Is = 0; Is < C.Ns; ++Is)
						{
							const double L = lf_detail::Sample(F, Iu, Iv, F.S(Is) + Du, F.T(It) + Dv);
							const size_t P = static_cast<size_t>(It) * C.Ns + static_cast<size_t>(Is);
							Sum[P] += L;
							Sum2[P] += L * L;
						}
					}
				}
			}
			std::vector<double> Image(Npix), Cvk(Npix);
			double S1 = 0.0, S2 = 0.0;
			for (size_t P = 0; P < Npix; ++P)
			{
				const double Mean = Sum[P] / Nang;
				const double Var = std::max(0.0, Sum2[P] / Nang - Mean * Mean);
				Image[P] = Mean;
				Cvk[P] = Mean > 0.0 ? std::sqrt(Var) / Mean : 0.0;
				S1 += Mean;
				S2 += Mean * Mean;
				StackMax = std::max(StackMax, Mean);
			}
			Out.DepthsM.push_back(DepthsM[K]);
			Out.Alphas.push_back(Alpha);
			Out.Sharpness.push_back(S1 > 0.0 ? static_cast<double>(Npix) * S2 / (S1 * S1) : 0.0);
			Out.Images.push_back(std::move(Image));
			Cv[K] = std::move(Cvk);
		}
		Out.BestIndex = static_cast<int>(std::max_element(Out.Sharpness.begin(), Out.Sharpness.end()) - Out.Sharpness.begin());
		Out.DepthMapM.assign(Npix, 0.0);
		Out.DepthValid.assign(Npix, 0);
		const double Thr = MinRelativeIntensity * StackMax;
		for (size_t P = 0; P < Npix; ++P)
		{
			int Best = -1;
			for (size_t K = 0; K < DepthsM.size(); ++K)
			{
				if (!(Out.Images[K][P] > 0.0) || Out.Images[K][P] < Thr) { continue; }
				if (Best < 0 || Cv[K][P] < Cv[static_cast<size_t>(Best)][P]) { Best = static_cast<int>(K); }
			}
			if (Best >= 0) { Out.DepthMapM[P] = DepthsM[static_cast<size_t>(Best)]; Out.DepthValid[P] = 1; }
		}
		if (StackMax <= 0.0) { Out.Diagnostics.Warn("display.lightfield.zero_stack", "All refocused images are zero; no depth can be estimated."); }
		Out.Status = ESolverStatus::Completed;
		return Out;
	}
}
