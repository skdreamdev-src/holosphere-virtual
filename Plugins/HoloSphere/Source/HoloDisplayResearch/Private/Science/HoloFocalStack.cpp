#include "Science/HoloFocalStack.h"

#include "Science/HoloWaveReference.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

namespace holo::display
{
	namespace fs_detail
	{
		void AppendUnique(ValidationReport& Dst, const ValidationReport& Src)
		{
			for (const Diagnostic& D : Src.Items) { if (!Dst.HasCode(D.Code)) { Dst.Items.push_back(D); } }
		}

		uint64_t StackBytes(const wave::GridSpec& G, const FocalStackSettings& S)
		{
			const uint64_t P = static_cast<uint64_t>(std::max(1, S.Propagation.PaddingFactor));
			const uint64_t PerPlane = static_cast<uint64_t>(G.Count()) * (wave::ChangesOutputPitch(S.Propagation.Method) ? P * P : 1u);
			return PerPlane * sizeof(double) * static_cast<uint64_t>(S.DistancesM.size());
		}
	}

	double ThinLensImageDistance(double FocalLengthM, double ObjectDistanceM)
	{
		const double Inv = 1.0 / FocalLengthM - 1.0 / ObjectDistanceM;
		return Inv == 0.0 ? std::numeric_limits<double>::infinity() : 1.0 / Inv;
	}

	ValidationReport ValidateFocalStack(const wave::Field2D& Input, const FocalStackSettings& S)
	{
		ValidationReport R = wave::ValidateField(Input);
		if (S.DistancesM.empty()) { R.Error("display.focalstack.no_planes", "Provide at least one plane distance."); }
		if (S.DistancesM.size() > 4096) { R.Error("display.focalstack.too_many_planes", "At most 4096 planes are supported."); }
		for (double Z : S.DistancesM)
		{
			if (!std::isfinite(Z)) { R.Error("display.focalstack.invalid_distance", "Plane distances must be finite."); break; }
		}
		if (R.HasErrors()) { return R; }
		const uint64_t Bytes = fs_detail::StackBytes(Input.Grid, S);
		if (Bytes > S.Propagation.MaxBytes)
		{
			R.Error("display.resource.memory_limit", Format("The intensity stack needs %.1f MiB, above the limit %.1f MiB; use fewer planes or a "
				"smaller grid.", static_cast<double>(Bytes) / 1048576.0, static_cast<double>(S.Propagation.MaxBytes) / 1048576.0));
		}
		return R;
	}

	FocalStackResult ComputeFocalStack(const wave::Field2D& Input, const FocalStackSettings& S, const CancellationToken* Cancel,
		const ProgressFn& Progress)
	{
		const auto T0 = std::chrono::steady_clock::now();
		FocalStackResult R;
		R.Info = wave::GetPropagatorInfo(S.Propagation.Method);
		R.Info.Id = std::string("display.focal_stack/") + R.Info.Id;
		R.Info.Limitations.insert(R.Info.Limitations.begin(), kFocalStackScopeLabel);
		auto Finish = [&](ESolverStatus St) {
			R.Status = St;
			if (St != ESolverStatus::Completed)
			{
				R.Intensity.clear(); R.PeakIntensity.clear(); R.Sharpness.clear(); R.PowerRatio.clear(); R.PlaneGrids.clear();
				R.DistancesM.clear(); R.PlaneSamplingValid.clear(); R.BestPeakIndex = -1; R.BestSharpnessIndex = -1;
			}
			R.ElapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
			return R;
		};
		R.Diagnostics = ValidateFocalStack(Input, S);
		if (R.Diagnostics.HasErrors()) { return Finish(ESolverStatus::Failed); }

		const size_t Np = S.DistancesM.size();
		for (size_t K = 0; K < Np; ++K)
		{
			if (Cancel != nullptr && Cancel->IsCancelled()) { R.Diagnostics.Info("display.run.cancelled", "Cancelled."); return Finish(ESolverStatus::Cancelled); }
			wave::PropagationSettings P = S.Propagation;
			P.DistanceM = S.DistancesM[K];
			const wave::PropagationResult Pr = wave::Propagate(Input, P, Cancel);
			fs_detail::AppendUnique(R.Diagnostics, Pr.Diagnostics);
			if (Pr.Status == ESolverStatus::Cancelled) { return Finish(ESolverStatus::Cancelled); }
			if (Pr.Status != ESolverStatus::Completed)
			{
				R.Diagnostics.Error("display.focalstack.plane_failed", Format("Propagation to plane %llu (z = %.6g m) failed.", static_cast<unsigned long long>(K),
					S.DistancesM[K]));
				return Finish(ESolverStatus::Failed);
			}
			std::vector<double> I = Pr.Output.Intensity();
			double Peak = 0.0, S1 = 0.0, S2 = 0.0;
			for (double V : I) { Peak = std::max(Peak, V); S1 += V; S2 += V * V; }
			R.DistancesM.push_back(S.DistancesM[K]);
			R.PlaneGrids.push_back(Pr.Output.Grid);
			R.PeakIntensity.push_back(Peak);
			R.Sharpness.push_back(S1 > 0.0 ? static_cast<double>(I.size()) * S2 / (S1 * S1) : 0.0);
			const Metric* Ratio = wave::FindMetric(Pr.Metrics, "power_ratio_out_in");
			R.PowerRatio.push_back(Ratio != nullptr && Ratio->bDefined ? Ratio->Value : 0.0);
			R.PlaneSamplingValid.push_back(Pr.Sampling.bValid ? 1 : 0);
			R.Intensity.push_back(std::move(I));
			if (Progress) { Progress(static_cast<double>(K + 1) / static_cast<double>(Np), "plane"); }
		}
		R.BestPeakIndex = static_cast<int>(std::max_element(R.PeakIntensity.begin(), R.PeakIntensity.end()) - R.PeakIntensity.begin());
		R.BestSharpnessIndex = static_cast<int>(std::max_element(R.Sharpness.begin(), R.Sharpness.end()) - R.Sharpness.begin());
		return Finish(ESolverStatus::Completed);
	}
}
