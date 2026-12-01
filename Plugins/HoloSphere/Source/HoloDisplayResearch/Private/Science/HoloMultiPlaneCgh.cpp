#include "Science/HoloMultiPlaneCgh.h"

#include "Science/HoloLightField.h"
#include "Science/HoloRandom.h"
#include "Science/HoloWaveReference.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace holo::display
{
	namespace mp_detail
	{
		wave::GridSpec Grid(const MultiPlaneCghSettings& S)
		{
			wave::GridSpec G;
			G.Nx = S.Nx; G.Ny = S.Ny; G.DxM = S.PixelPitchXM; G.DyM = S.PixelPitchYM;
			return G;
		}

		wave::PropagationSettings Prop(const MultiPlaneCghSettings& S, double Z)
		{
			wave::PropagationSettings P;
			P.Method = S.Method;
			P.DistanceM = Z;
			P.PaddingFactor = S.PaddingFactor;
			P.Evanescent = S.Evanescent;
			P.MaxBytes = S.MaxBytes;
			return P;
		}

		bool Apply(const wave::PropagationPlan& Plan, std::vector<Complex>& Data, double Lambda, const CancellationToken* Cancel)
		{
			wave::Field2D In;
			In.Grid = Plan.InputGrid();
			In.WavelengthM = Lambda;
			In.Data = std::move(Data);
			wave::Field2D Out;
			const ESolverStatus S = Plan.Execute(In, Out, Cancel);
			Data = std::move(S == ESolverStatus::Completed ? Out.Data : In.Data);
			return S == ESolverStatus::Completed;
		}

		double NmseOpt(const std::vector<double>& Target, const std::vector<double>& Recon)
		{
			const Metric M = wave::NmseWithOptimalScale(Target, Recon);
			return M.bDefined ? M.Value : 1.0;
		}
	}

	SolverInfo GetMultiPlaneCghInfo()
	{
		SolverInfo I = cgh::GetCghInfo(cgh::ECghGeometry::Fresnel);
		I.Id = "display.multiplane_cgh";
		I.Version = kDisplayResearchVersion;
		I.Domain = kMultiPlaneScopeLabel;
		I.Assumptions.push_back("Layers are independent targets; their coherent superposition interferes (cross-talk is reported, not suppressed)");
		I.Limitations.push_back("Averaged-projection GS has no convergence guarantee for inconsistent multi-plane targets");
		return I;
	}

	ValidationReport ValidateMultiPlaneCgh(const MultiPlaneCghSettings& S, const std::vector<MultiPlaneLayer>& Layers)
	{
		ValidationReport R;
		const wave::GridSpec G = mp_detail::Grid(S);
		if (!G.IsValid() || S.Nx < 2 || S.Ny < 2)
		{
			R.Error("display.multiplane.invalid_grid", "Hologram needs Nx, Ny >= 2 and finite positive pixel pitches.");
		}
		if (!std::isfinite(S.WavelengthM) || !(S.WavelengthM > 0.0))
		{
			R.Error("display.multiplane.invalid_wavelength", Format("Wavelength must be finite and positive (got %g m).", S.WavelengthM));
		}
		if (!wave::IsConvolutionMethod(S.Method))
		{
			R.Error("display.multiplane.invalid_method", "Multi-plane holograms need a same-pitch propagator (AngularSpectrum, "
				"BandLimitedAngularSpectrum, FresnelTransferFunction or FresnelImpulseResponse).");
		}
		if (S.PaddingFactor != 1 && S.PaddingFactor != 2) { R.Error("display.multiplane.invalid_padding", "PaddingFactor must be 1 or 2."); }
		if (S.Encoding == cgh::ECghEncoding::AmplitudeOnly)
		{
			R.Error("display.multiplane.invalid_encoding", "Multi-plane demo supports PhaseOnly or Complex encoding.");
		}
		if (S.Iterations < 0 || S.Iterations > cgh::kMaxCghIterations)
		{
			R.Error("display.multiplane.invalid_iterations", Format("Iterations must lie in 0..%d (got %d).", cgh::kMaxCghIterations, S.Iterations));
		}
		if (S.Iterations > 0 && S.Encoding != cgh::ECghEncoding::PhaseOnly)
		{
			R.Error("display.multiplane.iterations_require_phase_only", "Iterations optimise a phase-only hologram; use Iterations = 0 with Complex encoding.");
		}
		if (S.QuantisationLevels < 0 || S.QuantisationLevels == 1 || S.QuantisationLevels > cgh::kMaxQuantisationLevels)
		{
			R.Error("display.multiplane.invalid_quantisation", "QuantisationLevels must be 0 or 2..65536.");
		}
		if (Layers.empty() || Layers.size() > static_cast<size_t>(kMaxMultiPlaneLayers))
		{
			R.Error("display.multiplane.invalid_layers", Format("Provide 1..%d layers (got %llu).", kMaxMultiPlaneLayers,
				static_cast<unsigned long long>(Layers.size())));
		}
		const size_t Count = G.Count();
		for (size_t K = 0; K < Layers.size(); ++K)
		{
			const MultiPlaneLayer& L = Layers[K];
			if (L.TargetIntensity.size() != Count)
			{
				R.Error("display.multiplane.size_mismatch", Format("Layer %llu target has %llu samples, the grid needs %llu.", static_cast<unsigned long long>(K),
					static_cast<unsigned long long>(L.TargetIntensity.size()), static_cast<unsigned long long>(Count)));
				continue;
			}
			bool bBad = false, bAny = false;
			for (double V : L.TargetIntensity) { bBad = bBad || !std::isfinite(V) || V < 0.0; bAny = bAny || V > 0.0; }
			if (bBad) { R.Error("display.multiplane.invalid_value", Format("Layer %llu target values must be finite and >= 0.", static_cast<unsigned long long>(K))); }
			else if (!bAny) { R.Error("display.multiplane.all_zero", Format("Layer %llu target is identically zero.", static_cast<unsigned long long>(K))); }
			if (!std::isfinite(L.DistanceM) || !(L.DistanceM > 0.0))
			{
				R.Error("display.multiplane.invalid_distance", Format("Layer %llu distance must be finite and > 0 (got %g m).", static_cast<unsigned long long>(K), L.DistanceM));
			}
			for (size_t J = 0; J < K; ++J)
			{
				if (Layers[J].DistanceM == L.DistanceM)
				{
					R.Error("display.multiplane.duplicate_distance", Format("Layers %llu and %llu share the distance %g m.", static_cast<unsigned long long>(J),
						static_cast<unsigned long long>(K), L.DistanceM));
				}
			}
		}
		if (R.HasErrors()) { return R; }
		for (const MultiPlaneLayer& L : Layers)
		{
			const ValidationReport Sr = wave::AnalyzeSampling(G, S.WavelengthM, mp_detail::Prop(S, L.DistanceM)).Diagnostics;
			for (const Diagnostic& D : Sr.Items) { if (!R.HasCode(D.Code)) { R.Items.push_back(D); } }
		}
		const uint64_t Np = static_cast<uint64_t>(Count) * static_cast<uint64_t>(S.PaddingFactor * S.PaddingFactor);
		const uint64_t Bytes = 2u * Layers.size() * Np * sizeof(Complex) + (Layers.size() + 6u) * Count * sizeof(Complex);
		if (Bytes > S.MaxBytes)
		{
			R.Error("display.resource.memory_limit", Format("Multi-plane hologram needs ~%.1f MiB, above the limit %.1f MiB.",
				static_cast<double>(Bytes) / 1048576.0, static_cast<double>(S.MaxBytes) / 1048576.0));
		}
		return R;
	}

	MultiPlaneCghResult ComputeMultiPlaneHologram(const MultiPlaneCghSettings& S, const std::vector<MultiPlaneLayer>& Layers,
		const CancellationToken* Cancel, const ProgressFn& Progress)
	{
		using namespace mp_detail;
		const auto T0 = std::chrono::steady_clock::now();
		MultiPlaneCghResult R;
		R.Settings = S;
		R.Info = GetMultiPlaneCghInfo();
		auto Finish = [&](ESolverStatus St) {
			R.Status = St;
			if (St != ESolverStatus::Completed)
			{
				R.Hologram = wave::Field2D(); R.PhaseMapRad.clear(); R.ReconstructedIntensity.clear(); R.CorrelationMatrix.clear();
				R.NmseMatrix.clear(); R.LayerNmse.clear(); R.LayerCorrelation.clear(); R.CrossTalk.clear();
			}
			R.ElapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
			return R;
		};
		auto Cancelled = [&]() {
			R.Diagnostics.Info("display.run.cancelled", "Cancelled.");
			return Finish(ESolverStatus::Cancelled);
		};
		R.Diagnostics = ValidateMultiPlaneCgh(S, Layers);
		if (R.Diagnostics.HasErrors()) { return Finish(ESolverStatus::Failed); }

		const wave::GridSpec G = Grid(S);
		const size_t N = G.Count();
		const size_t L = Layers.size();
		std::vector<wave::PropagationPlan> Fwd(L), Bwd(L);
		for (size_t K = 0; K < L; ++K)
		{
			R.DistancesM.push_back(Layers[K].DistanceM);
			const ValidationReport A = Fwd[K].Prepare(G, S.WavelengthM, Prop(S, Layers[K].DistanceM), Cancel);
			const ValidationReport B = Bwd[K].Prepare(G, S.WavelengthM, Prop(S, -Layers[K].DistanceM), Cancel);
			if (!Fwd[K].IsReady() || !Bwd[K].IsReady())
			{
				if (Cancel != nullptr && Cancel->IsCancelled()) { return Cancelled(); }
				for (const ValidationReport* Rep : { &A, &B }) { for (const Diagnostic& D : Rep->Items) { if (D.Severity == ESeverity::Error) { R.Diagnostics.Items.push_back(D); } } }
				return Finish(ESolverStatus::Failed);
			}
		}

		// Amplitudes normalised to the unit-illumination hologram power (same pitch in every plane).
		std::vector<std::vector<double>> A(L, std::vector<double>(N));
		for (size_t K = 0; K < L; ++K)
		{
			double Sum = 0.0;
			for (double V : Layers[K].TargetIntensity) { Sum += V; }
			const double C = std::sqrt(static_cast<double>(N) / Sum);
			for (size_t Q = 0; Q < N; ++Q) { A[K][Q] = C * std::sqrt(Layers[K].TargetIntensity[Q]); }
		}
		const bool bPhaseOnly = S.Encoding == cgh::ECghEncoding::PhaseOnly;
		auto Project = [](std::vector<Complex>& V) { for (Complex& C : V) { C = std::polar(1.0, std::arg(C)); } };

		// Direct superposition with seeded initial phases (layer by layer, row-major).
		Rng Random(S.Seed);
		std::vector<Complex> H(N, Complex(0.0, 0.0)), T(N);
		const double InvL = 1.0 / static_cast<double>(L);
		for (size_t K = 0; K < L; ++K)
		{
			for (size_t Q = 0; Q < N; ++Q)
			{
				const double Phi = S.InitialPhase == cgh::ECghInitialPhase::Random ? kTwoPi * Random.NextUniform() : 0.0;
				T[Q] = std::polar(A[K][Q], Phi);
			}
			if (!Apply(Bwd[K], T, S.WavelengthM, Cancel)) { return Cancelled(); }
			for (size_t Q = 0; Q < N; ++Q) { H[Q] += InvL * T[Q]; }
		}
		if (bPhaseOnly) { Project(H); }

		// Averaged-projection multi-plane GS; entry k of the curve describes the hologram after k updates.
		for (int It = 0; It <= S.Iterations; ++It)
		{
			std::vector<Complex> Acc(N, Complex(0.0, 0.0));
			double MeanNmse = 0.0;
			for (size_t K = 0; K < L; ++K)
			{
				T = H;
				if (!Apply(Fwd[K], T, S.WavelengthM, Cancel)) { return Cancelled(); }
				std::vector<double> I(N);
				for (size_t Q = 0; Q < N; ++Q) { I[Q] = std::norm(T[Q]); }
				MeanNmse += NmseOpt(Layers[K].TargetIntensity, I) * InvL;
				if (It == S.Iterations) { continue; }
				for (size_t Q = 0; Q < N; ++Q) { T[Q] = A[K][Q] > 0.0 ? std::polar(A[K][Q], std::arg(T[Q])) : Complex(0.0, 0.0); }
				if (!Apply(Bwd[K], T, S.WavelengthM, Cancel)) { return Cancelled(); }
				for (size_t Q = 0; Q < N; ++Q) { Acc[Q] += InvL * T[Q]; }
			}
			R.ConvergenceMeanNmse.push_back(MeanNmse);
			if (Progress) { Progress(0.8 * static_cast<double>(It + 1) / static_cast<double>(S.Iterations + 1), "iterate"); }
			if (It == S.Iterations) { break; }
			Project(Acc);
			H.swap(Acc);
		}

		// Encoding.
		R.PhaseMapRad.resize(N);
		std::vector<Complex> Enc(N);
		for (size_t Q = 0; Q < N; ++Q)
		{
			if (bPhaseOnly)
			{
				const double Phi = cgh::QuantisePhase(std::arg(H[Q]), S.QuantisationLevels);
				R.PhaseMapRad[Q] = Phi;
				Enc[Q] = std::polar(1.0, Phi);
			}
			else
			{
				R.PhaseMapRad[Q] = cgh::WrapPhaseTwoPi(std::arg(H[Q]));
				Enc[Q] = H[Q];
			}
		}
		R.Hologram.Grid = G;
		R.Hologram.WavelengthM = S.WavelengthM;
		R.Hologram.PlaneZM = 0.0;
		R.Hologram.Data = Enc;

		// Reconstruct every depth and compare with every target.
		R.CorrelationMatrix.assign(L * L, 0.0);
		R.NmseMatrix.assign(L * L, 0.0);
		bool bUndefined = false;
		for (size_t J = 0; J < L; ++J)
		{
			T = Enc;
			if (!Apply(Fwd[J], T, S.WavelengthM, Cancel)) { return Cancelled(); }
			std::vector<double> I(N);
			for (size_t Q = 0; Q < N; ++Q) { I[Q] = std::norm(T[Q]); }
			for (size_t K = 0; K < L; ++K)
			{
				const Metric C = wave::PearsonCorrelation(Layers[K].TargetIntensity, I);
				bUndefined = bUndefined || !C.bDefined;
				R.CorrelationMatrix[J * L + K] = C.bDefined ? C.Value : 0.0;
				R.NmseMatrix[J * L + K] = NmseOpt(Layers[K].TargetIntensity, I);
			}
			R.ReconstructedIntensity.push_back(std::move(I));
			if (Progress) { Progress(0.8 + 0.2 * static_cast<double>(J + 1) / static_cast<double>(L), "reconstruct"); }
		}
		for (size_t K = 0; K < L; ++K)
		{
			R.LayerNmse.push_back(R.NmseMatrix[K * L + K]);
			R.LayerCorrelation.push_back(R.CorrelationMatrix[K * L + K]);
			double Cross = 0.0;
			for (size_t J = 0; J < L; ++J) { if (J != K) { Cross = std::max(Cross, R.CorrelationMatrix[J * L + K]); } }
			R.CrossTalk.push_back(Cross);
		}
		if (bUndefined)
		{
			R.Diagnostics.Warn("display.multiplane.undefined_correlation", "Some correlations are undefined (a target or reconstruction has zero "
				"variance) and are reported as 0.");
		}
		return Finish(ESolverStatus::Completed);
	}
}
