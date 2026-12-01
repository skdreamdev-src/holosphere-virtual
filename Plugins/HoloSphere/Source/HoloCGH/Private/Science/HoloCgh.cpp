#include "Science/HoloCgh.h"

#include "Science/HoloRandom.h"
#include "Science/HoloSha256.h"
#include "Science/HoloWaveReference.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>

namespace holo::cgh
{
	namespace cgh_detail
	{
		using wave::Field2D;
		using wave::GridSpec;

		/** SHA-256 of a double array serialised as little-endian float64 (host-independent). */
		std::string HashDoubles(const double* Values, size_t Count)
		{
			Sha256 H;
			uint8_t Buf[8 * 512];
			size_t Fill = 0;
			for (size_t K = 0; K < Count; ++K)
			{
				uint64_t V;
				std::memcpy(&V, &Values[K], 8);
				for (int B = 0; B < 8; ++B) { Buf[Fill++] = static_cast<uint8_t>(V >> (8 * B)); }
				if (Fill == sizeof(Buf)) { H.Update(Buf, Fill); Fill = 0; }
			}
			if (Fill > 0) { H.Update(Buf, Fill); }
			return Sha256::ToHex(H.Finish());
		}

		std::string HashComplex(const std::vector<Complex>& V)
		{
			// std::complex<double> is laid out as {re, im} (ADR-006), so the array is 2N doubles.
			return HashDoubles(reinterpret_cast<const double*>(V.data()), 2 * V.size());
		}

		bool IsSamePitchMethod(wave::EPropagationMethod M) { return wave::IsConvolutionMethod(M); }

		wave::PropagationSettings FresnelSettings(const CghSettings& S, double Distance)
		{
			wave::PropagationSettings P;
			P.Method = S.ReconstructionMethod;
			P.DistanceM = Distance;
			P.PaddingFactor = S.PaddingFactor;
			P.Evanescent = S.Evanescent;
			P.MaxBytes = S.MaxBytes;
			return P;
		}

		/** Forward (hologram -> target) and inverse operators on raw sample vectors. */
		struct Operator
		{
			bool bFourier = true;
			wave::LensFourierPlan Lens;
			wave::PropagationPlan Fwd;
			wave::PropagationPlan Bwd;
			GridSpec HoloGrid;
			double Lambda = 0.0;

			bool Apply(std::vector<Complex>& Data, bool bForward, const CancellationToken* Cancel) const
			{
				if (bFourier) { return Lens.Execute(Data, bForward ? wave::EFftDirection::Forward : wave::EFftDirection::Inverse, Cancel); }
				Field2D In;
				In.Grid = HoloGrid;
				In.WavelengthM = Lambda;
				In.Data = std::move(Data);
				Field2D Out;
				const ESolverStatus S = (bForward ? Fwd : Bwd).Execute(In, Out, Cancel);
				Data = std::move(S == ESolverStatus::Completed ? Out.Data : In.Data);
				return S == ESolverStatus::Completed;
			}
		};

		ValidationReport PrepareOperator(const CghSettings& S, Operator& Op, const CancellationToken* Cancel)
		{
			Op.bFourier = S.Geometry == ECghGeometry::Fourier;
			Op.HoloGrid = HologramGrid(S);
			Op.Lambda = S.WavelengthM;
			if (Op.bFourier) { return Op.Lens.Prepare(Op.HoloGrid, S.WavelengthM, S.FocalLengthM); }
			ValidationReport R = Op.Fwd.Prepare(Op.HoloGrid, S.WavelengthM, FresnelSettings(S, S.DistanceM), Cancel);
			if (R.HasErrors()) { return R; }
			const ValidationReport Rb = Op.Bwd.Prepare(Op.HoloGrid, S.WavelengthM, FresnelSettings(S, -S.DistanceM), Cancel);
			for (const Diagnostic& D : Rb.Items) { if (D.Severity == ESeverity::Error) { R.Items.push_back(D); } }
			if (!Op.Fwd.IsReady() || !Op.Bwd.IsReady()) { R.Info("cgh.run.operator_not_ready", "Propagation operator could not be prepared."); }
			return R;
		}

		Metric MakeMetric(const char* Name, double Value, bool bDefined, const char* Unit, std::string Note = std::string())
		{
			Metric M;
			M.Name = Name;
			M.Value = bDefined ? Value : 0.0;
			M.bDefined = bDefined;
			M.Unit = Unit;
			M.Note = std::move(Note);
			return M;
		}

		/** Intensity NMSE with optimal scale (two-pass, cancellation-free); returns -1 if undefined. */
		double NmseOpt(const std::vector<double>& It, const std::vector<Complex>& Field)
		{
			double Rc = 0.0, Cc = 0.0, Rr = 0.0;
			for (size_t K = 0; K < It.size(); ++K)
			{
				const double Ir = std::norm(Field[K]);
				Rc += It[K] * Ir; Cc += Ir * Ir; Rr += It[K] * It[K];
			}
			if (!(Rr > 0.0)) { return -1.0; }
			const double S = Cc > 0.0 ? Rc / Cc : 0.0;
			double Num = 0.0;
			for (size_t K = 0; K < It.size(); ++K) { const double D = S * std::norm(Field[K]) - It[K]; Num += D * D; }
			return Num / Rr;
		}

		void AppendUnique(ValidationReport& Dst, const ValidationReport& Src)
		{
			for (const Diagnostic& D : Src.Items) { if (!Dst.HasCode(D.Code)) { Dst.Items.push_back(D); } }
		}
	}

	const char* ToString(ECghGeometry G) { return G == ECghGeometry::Fourier ? "fourier" : "fresnel"; }

	const char* ToString(ECghEncoding E)
	{
		switch (E)
		{
		case ECghEncoding::PhaseOnly: return "phase_only";
		case ECghEncoding::AmplitudeOnly: return "amplitude_only";
		case ECghEncoding::Complex: return "complex";
		}
		return "unknown";
	}

	wave::GridSpec HologramGrid(const CghSettings& S)
	{
		wave::GridSpec G;
		G.Nx = S.Nx; G.Ny = S.Ny; G.DxM = S.PixelPitchXM; G.DyM = S.PixelPitchYM;
		return G;
	}

	wave::GridSpec TargetPlaneGrid(const CghSettings& S)
	{
		const wave::GridSpec G = HologramGrid(S);
		return S.Geometry == ECghGeometry::Fourier ? wave::LensFourierOutputGrid(G, S.WavelengthM, S.FocalLengthM) : G;
	}

	double WrapPhaseTwoPi(double PhaseRad)
	{
		if (!std::isfinite(PhaseRad)) { return 0.0; }
		double W = std::fmod(PhaseRad, kTwoPi);
		if (W < 0.0) { W += kTwoPi; }
		if (W >= kTwoPi) { W = 0.0; } // -tiny + 2 pi can round up to 2 pi
		return W;
	}

	double QuantisePhase(double PhaseRad, int Levels)
	{
		const double W = WrapPhaseTwoPi(PhaseRad);
		if (Levels < 2) { return W; }
		const double Step = kTwoPi / Levels;
		long long K = static_cast<long long>(std::floor(W / Step + 0.5));
		if (K >= Levels) { K -= Levels; }
		return static_cast<double>(K) * Step;
	}

	double QuantiseAmplitude(double Amplitude, int Levels)
	{
		double A = std::isfinite(Amplitude) ? Amplitude : 0.0;
		A = std::min(1.0, std::max(0.0, A));
		if (Levels < 2) { return A; }
		const double Steps = static_cast<double>(Levels - 1);
		return std::floor(A * Steps + 0.5) / Steps;
	}

	SolverInfo GetCghInfo(ECghGeometry Geometry)
	{
		SolverInfo I;
		I.Id = Geometry == ECghGeometry::Fourier ? "cgh.fourier" : "cgh.fresnel";
		I.Version = kCghVersion;
		I.Domain = "scalar paraxial computer-generated holography (CPU reference)";
		I.Precision = "float64_cpu_reference";
		I.MaxSamplesPerAxis = wave::kMaxSamplesPerAxis;
		I.Assumptions = {
			"Uniform, unit-amplitude, normally incident plane-wave illumination of the hologram",
			"Ideal thin pixelated modulator: 100 % fill factor, no inter-pixel crosstalk, exact phase/amplitude response",
			"Scalar diffraction; Gerchberg-Saxton = alternating projections (error reduction, Fienup 1982)",
			Geometry == ECghGeometry::Fourier ? "Ideal thin lens, paraxial 2f Fourier relation, lens aperture larger than the hologram"
				: "Free-space propagation by the selected same-pitch propagator (see its SolverInfo)",
		};
		I.Limitations = {
			kCghDisclaimer,
			"No pixel aperture (sinc) envelope, fringing fields, zero-order leakage or polarisation effects",
			"Quantisation is applied once after the iterations (not inside the loop)",
			"Random-phase holograms produce speckle; metrics describe the simulated reconstruction only",
		};
		if (Geometry == ECghGeometry::Fresnel)
		{
			I.Limitations.push_back("Unpadded convolution propagators are periodic: light leaving the window re-enters on the other side");
		}
		return I;
	}

	ValidationReport ValidateCgh(const CghSettings& S, const CghTarget& T)
	{
		ValidationReport R;
		if (!std::isfinite(S.WavelengthM) || !(S.WavelengthM > 0.0))
		{
			R.Error("cgh.settings.invalid_wavelength", Format("Wavelength must be finite and positive (got %g m).", S.WavelengthM));
		}
		if (!std::isfinite(S.PixelPitchXM) || !std::isfinite(S.PixelPitchYM) || !(S.PixelPitchXM > 0.0) || !(S.PixelPitchYM > 0.0))
		{
			R.Error("cgh.settings.invalid_pitch", Format("Pixel pitch must be finite and positive (got %g, %g m).", S.PixelPitchXM, S.PixelPitchYM));
		}
		if (S.Nx < 2 || S.Ny < 2 || S.Nx > wave::kMaxSamplesPerAxis || S.Ny > wave::kMaxSamplesPerAxis)
		{
			R.Error("cgh.settings.invalid_size", Format("Hologram size %d x %d must lie in 2..%d per axis.", S.Nx, S.Ny, wave::kMaxSamplesPerAxis));
		}
		if (S.Geometry == ECghGeometry::Fourier)
		{
			if (!std::isfinite(S.FocalLengthM) || !(S.FocalLengthM > 0.0))
			{
				R.Error("cgh.settings.invalid_focal_length", Format("Fourier-hologram focal length must be finite and positive (got %g m).", S.FocalLengthM));
			}
		}
		else if (S.Geometry == ECghGeometry::Fresnel)
		{
			if (!std::isfinite(S.DistanceM) || !(S.DistanceM > 0.0))
			{
				R.Error("cgh.settings.invalid_distance", Format("Fresnel-hologram distance must be finite and positive (got %g m).", S.DistanceM));
			}
			if (!cgh_detail::IsSamePitchMethod(S.ReconstructionMethod))
			{
				R.Error("cgh.settings.invalid_method", Format("%s changes the sampling pitch; Fresnel holograms need AngularSpectrum, "
					"BandLimitedAngularSpectrum, FresnelTransferFunction or FresnelImpulseResponse.", wave::ToDisplayName(S.ReconstructionMethod)));
			}
			if (S.PaddingFactor != 1 && S.PaddingFactor != 2)
			{
				R.Error("cgh.settings.invalid_padding", Format("PaddingFactor must be 1 or 2 (got %d).", S.PaddingFactor));
			}
		}
		else
		{
			R.Error("cgh.settings.invalid_geometry", "Unknown hologram geometry.");
		}
		if (S.Iterations < 0 || S.Iterations > kMaxCghIterations)
		{
			R.Error("cgh.settings.invalid_iterations", Format("Iterations must lie in 0..%d (got %d); 0 computes the direct hologram.",
				kMaxCghIterations, S.Iterations));
		}
		if (S.QuantisationLevels < 0 || S.QuantisationLevels == 1 || S.QuantisationLevels > kMaxQuantisationLevels)
		{
			R.Error("cgh.settings.invalid_quantisation", Format("QuantisationLevels must be 0 (continuous) or 2..%d (got %d).",
				kMaxQuantisationLevels, S.QuantisationLevels));
		}
		if (S.Iterations > 0 && S.Encoding != ECghEncoding::PhaseOnly)
		{
			R.Error("cgh.settings.iterations_require_phase_only", "Gerchberg-Saxton iterations optimise a phase-only hologram; set "
				"Iterations = 0 for AmplitudeOnly or Complex encoding, or choose PhaseOnly.");
		}
		if (S.Encoding == ECghEncoding::Complex && S.QuantisationLevels > 0)
		{
			R.Warn("cgh.settings.quantisation_ignored", "QuantisationLevels is ignored for the unencoded Complex hologram.");
		}
		if (S.Encoding == ECghEncoding::AmplitudeOnly)
		{
			R.Info("cgh.encoding.amplitude_twin_image", "Amplitude-only encoding (0.5 + 0.5 Re(h) / max|h|) reconstructs the target, its "
				"point-symmetric conjugate (twin) image and a zero-order term; place the target off-axis in one half-plane to separate them.");
		}

		const size_t Count = (S.Nx > 0 && S.Ny > 0) ? static_cast<size_t>(S.Nx) * static_cast<size_t>(S.Ny) : 0u;
		if (T.Intensity.size() != Count)
		{
			R.Error("cgh.target.size_mismatch", Format("Target has %llu samples, the hologram grid needs %llu.",
				static_cast<unsigned long long>(T.Intensity.size()), static_cast<unsigned long long>(Count)));
		}
		else
		{
			bool bBad = false, bAny = false;
			for (double V : T.Intensity) { bBad = bBad || !std::isfinite(V) || V < 0.0; bAny = bAny || V > 0.0; }
			if (bBad) { R.Error("cgh.target.invalid_value", "Target intensities must be finite and >= 0."); }
			else if (!bAny)
			{
				R.Error("cgh.target.all_zero", "Target is identically zero: there is nothing to reconstruct and every relative metric "
					"would be undefined. Provide a target with at least one non-zero pixel.");
			}
			if (!T.SignalWindow.empty())
			{
				if (T.SignalWindow.size() != Count) { R.Error("cgh.target.window_size_mismatch", "Signal window size differs from the target size."); }
				else if (!bBad && bAny)
				{
					bool bOverlap = false;
					for (size_t K = 0; K < Count && !bOverlap; ++K) { bOverlap = T.SignalWindow[K] != 0 && T.Intensity[K] > 0.0; }
					if (!bOverlap) { R.Warn("cgh.target.window_empty", "The signal window contains no target power; efficiency refers to an empty region."); }
				}
			}
		}
		if (R.HasErrors()) { return R; }

		// Sampling of the chosen forward operator.
		if (S.Geometry == ECghGeometry::Fourier)
		{
			wave::LensFourierPlan P;
			R.Append(P.Prepare(HologramGrid(S), S.WavelengthM, S.FocalLengthM));
		}
		else
		{
			R.Append(wave::AnalyzeSampling(HologramGrid(S), S.WavelengthM, cgh_detail::FresnelSettings(S, S.DistanceM)).Diagnostics);
		}
		return R;
	}

	ResourceEstimate EstimateCgh(const CghSettings& S)
	{
		ResourceEstimate E;
		if (S.Nx < 1 || S.Ny < 1 || S.Nx > wave::kMaxSamplesPerAxis || S.Ny > wave::kMaxSamplesPerAxis)
		{
			E.bWithinLimits = false;
			E.Note = "invalid size";
			return E;
		}
		const uint64_t N = static_cast<uint64_t>(S.Nx) * static_cast<uint64_t>(S.Ny);
		const uint64_t C = sizeof(Complex);
		// Working fields (initial, hologram, iterate, encoded, reconstruction) + result copies + real maps.
		uint64_t Bytes = 7 * C * N + 8 * 8 * N;
		uint64_t Np = N;
		if (S.Geometry == ECghGeometry::Fresnel)
		{
			const uint64_t P = static_cast<uint64_t>(std::max(1, S.PaddingFactor));
			Np = N * P * P;
			Bytes += 3 * C * Np; // two cached transfer functions + one work buffer
		}
		E.PeakBytes = Bytes;
		const double Fft = 5.0 * static_cast<double>(Np) * std::log2(static_cast<double>(std::max<uint64_t>(Np, 2u)));
		E.ApproxFlops = (2.0 * std::max(0, S.Iterations) + 3.0) * 2.0 * Fft;
		E.bWithinLimits = Bytes <= S.MaxBytes;
		E.Note = Format("%.1f MiB peak (limit %.1f MiB), ~%.3g FLOP", static_cast<double>(Bytes) / 1048576.0,
			static_cast<double>(S.MaxBytes) / 1048576.0, E.ApproxFlops);
		return E;
	}

	std::vector<Metric> EvaluateReconstruction(const std::vector<double>& It, const std::vector<double>& Ir, const std::vector<uint8_t>& Window)
	{
		using cgh_detail::MakeMetric;
		std::vector<Metric> Out;
		const char* Names[] = { "nmse_optimal_scale", "nmse_signal_window", "pearson_correlation", "diffraction_efficiency", "uniformity", "speckle_contrast" };
		if (It.size() != Ir.size() || It.empty() || (!Window.empty() && Window.size() != It.size()))
		{
			for (const char* N : Names) { Out.push_back(MakeMetric(N, 0.0, false, "1", "undefined: size mismatch or empty input")); }
			return Out;
		}
		std::vector<uint8_t> Mask = Window;
		if (Mask.empty())
		{
			Mask.resize(It.size());
			for (size_t K = 0; K < It.size(); ++K) { Mask[K] = It[K] > 0.0 ? 1 : 0; }
		}
		Metric Nmse = wave::NmseWithOptimalScale(It, Ir);
		Out.push_back(Nmse);
		Metric NmseW = wave::NmseWithOptimalScale(It, Ir, &Mask);
		NmseW.Name = "nmse_signal_window";
		Out.push_back(NmseW);
		Out.push_back(wave::PearsonCorrelation(It, Ir));

		double Total = 0.0, Inside = 0.0, MaxT = 0.0;
		for (size_t K = 0; K < Ir.size(); ++K)
		{
			Total += Ir[K];
			Inside += Mask[K] != 0 ? Ir[K] : 0.0;
			MaxT = std::max(MaxT, It[K]);
		}
		Out.push_back(Total > 0.0 ? MakeMetric("diffraction_efficiency", Inside / Total, true, "1", "power in the signal window / total power")
			: MakeMetric("diffraction_efficiency", 0.0, false, "1", "undefined: reconstruction carries no power"));

		double Mn = 0.0, Mx = 0.0, Sum = 0.0, Sum2 = 0.0;
		size_t On = 0;
		for (size_t K = 0; K < Ir.size(); ++K)
		{
			if (!(MaxT > 0.0) || It[K] < 0.5 * MaxT) { continue; }
			Mn = On == 0 ? Ir[K] : std::min(Mn, Ir[K]);
			Mx = On == 0 ? Ir[K] : std::max(Mx, Ir[K]);
			Sum += Ir[K];
			Sum2 += Ir[K] * Ir[K];
			++On;
		}
		if (On == 0 || !(Mx + Mn > 0.0))
		{
			Out.push_back(MakeMetric("uniformity", 0.0, false, "1", "undefined: no 'on' pixels or zero reconstructed intensity there"));
			Out.push_back(MakeMetric("speckle_contrast", 0.0, false, "1", "undefined: no 'on' pixels or zero reconstructed intensity there"));
		}
		else
		{
			Out.push_back(MakeMetric("uniformity", 1.0 - (Mx - Mn) / (Mx + Mn), true, "1", Format("over %llu pixels with I_t >= 0.5 max", static_cast<unsigned long long>(On))));
			const double Mean = Sum / static_cast<double>(On);
			const double Var = std::max(0.0, Sum2 / static_cast<double>(On) - Mean * Mean);
			Out.push_back(MakeMetric("speckle_contrast", std::sqrt(Var) / Mean, true, "1", "std / mean of I_r over 'on' pixels"));
		}
		return Out;
	}

	ValidationReport ReconstructFresnelAt(const wave::Field2D& Hologram, double DistanceM, wave::EPropagationMethod Method, int PaddingFactor,
		wave::Field2D& OutReconstruction)
	{
		ValidationReport R;
		if (!cgh_detail::IsSamePitchMethod(Method))
		{
			R.Error("cgh.settings.invalid_method", "Fresnel reconstruction needs a same-pitch propagator.");
			return R;
		}
		wave::PropagationSettings P;
		P.Method = Method;
		P.DistanceM = DistanceM;
		P.PaddingFactor = PaddingFactor;
		const wave::PropagationResult Res = wave::Propagate(Hologram, P);
		R = Res.Diagnostics;
		if (Res.Status == ESolverStatus::Completed) { OutReconstruction = Res.Output; }
		return R;
	}

	ValidationReport ReconstructHologram(const wave::Field2D& Hologram, const CghSettings& Settings, wave::Field2D& OutReconstruction)
	{
		if (Settings.Geometry == ECghGeometry::Fourier)
		{
			return wave::LensFourierTransform(Hologram, Settings.FocalLengthM, wave::EFftDirection::Forward, OutReconstruction);
		}
		return ReconstructFresnelAt(Hologram, Settings.DistanceM, Settings.ReconstructionMethod, Settings.PaddingFactor, OutReconstruction);
	}

	CghResult ComputeHologram(const CghSettings& S, const CghTarget& Target, const CancellationToken* Cancel, const ProgressFn& Progress)
	{
		using namespace cgh_detail;
		const auto T0 = std::chrono::steady_clock::now();
		CghResult R;
		R.Settings = S;
		R.Info = GetCghInfo(S.Geometry);
		R.Status = ESolverStatus::Running;
		auto Report = [&Progress](double F, const char* Stage) { if (Progress) { Progress(F, Stage); } };
		auto Finish = [&](ESolverStatus St) {
			R.Status = St;
			if (St != ESolverStatus::Completed)
			{
				R.PhaseMapRad.clear(); R.AmplitudeMap.clear(); R.DisplayTexture.clear(); R.NormalisedIntensity.clear();
				R.Hologram = Field2D(); R.Reconstruction = Field2D(); R.Metrics.clear(); R.HologramSha256.clear();
			}
			R.ElapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
			return R;
		};
		auto IsCancelled = [Cancel]() { return Cancel != nullptr && Cancel->IsCancelled(); };

		Report(0.0, "validate");
		R.Diagnostics = ValidateCgh(S, Target);
		if (!R.Diagnostics.HasErrors())
		{
			const ResourceEstimate E = EstimateCgh(S);
			if (!E.bWithinLimits)
			{
				R.Diagnostics.Error("cgh.resource.memory_limit", Format("Hologram computation needs %s; reduce the size or raise MaxBytes.", E.Note.c_str()));
			}
		}
		if (R.Diagnostics.HasErrors()) { return Finish(ESolverStatus::Failed); }
		R.HologramGrid = HologramGrid(S);
		R.TargetGrid = TargetPlaneGrid(S);
		R.TargetSha256 = HashDoubles(Target.Intensity.data(), Target.Intensity.size());
		if (IsCancelled()) { R.Diagnostics.Info("cgh.run.cancelled", "Cancelled before start."); return Finish(ESolverStatus::Cancelled); }

		Report(0.05, "prepare");
		Operator Op;
		const ValidationReport OpReport = PrepareOperator(S, Op, Cancel);
		for (const Diagnostic& D : OpReport.Items) { if (D.Severity == ESeverity::Error) { R.Diagnostics.Items.push_back(D); } }
		const bool bReady = Op.bFourier ? Op.Lens.IsReady() : (Op.Fwd.IsReady() && Op.Bwd.IsReady());
		if (!bReady)
		{
			if (IsCancelled()) { R.Diagnostics.Info("cgh.run.cancelled", "Cancelled while preparing."); return Finish(ESolverStatus::Cancelled); }
			if (!R.Diagnostics.HasErrors()) { R.Diagnostics.Error("cgh.run.operator_failed", "The forward operator could not be prepared."); }
			return Finish(ESolverStatus::Failed);
		}

		const size_t N = Target.Intensity.size();
		const double DAh = R.HologramGrid.DxM * R.HologramGrid.DyM;
		const double DAt = R.TargetGrid.DxM * R.TargetGrid.DyM;
		// Target amplitude scaled so that its power equals the power of the unit illumination: sum A^2 dA_t = N dA_h.
		double SumI = 0.0;
		for (double V : Target.Intensity) { SumI += V; }
		const double Scale = std::sqrt(static_cast<double>(N) * DAh / (SumI * DAt));
		std::vector<double> A(N);
		double SumA2 = 0.0;
		for (size_t K = 0; K < N; ++K) { A[K] = Scale * std::sqrt(Target.Intensity[K]); SumA2 += A[K] * A[K]; }

		// Initial target-plane field A exp(i phi0); one random draw per pixel in row-major order (seed recorded).
		Rng Random(S.Seed);
		std::vector<Complex> H(N);
		for (size_t K = 0; K < N; ++K)
		{
			const double Phi = S.InitialPhase == ECghInitialPhase::Random ? kTwoPi * Random.NextUniform() : 0.0;
			H[K] = std::polar(A[K], Phi);
		}
		if (!Op.Apply(H, false, Cancel)) { R.Diagnostics.Info("cgh.run.cancelled", "Cancelled."); return Finish(ESolverStatus::Cancelled); }

		const bool bPhaseOnly = S.Encoding == ECghEncoding::PhaseOnly;
		auto ProjectHologram = [](std::vector<Complex>& V) { for (Complex& C : V) { C = std::polar(1.0, std::arg(C)); } };
		if (bPhaseOnly) { ProjectHologram(H); }

		// Gerchberg-Saxton (error reduction). Entry k of the curves describes the hologram after k updates.
		std::vector<Complex> T;
		const int K = S.Iterations;
		for (int It = 0; It <= K; ++It)
		{
			T = H;
			if (!Op.Apply(T, true, Cancel)) { R.Diagnostics.Info("cgh.run.cancelled", "Cancelled during iterations."); return Finish(ESolverStatus::Cancelled); }
			double E = 0.0;
			for (size_t Q = 0; Q < N; ++Q) { const double D = std::abs(T[Q]) - A[Q]; E += D * D; }
			R.ConvergenceAmplitudeError.push_back(E / SumA2);
			R.ConvergenceNmse.push_back(NmseOpt(Target.Intensity, T));
			Report(0.1 + 0.8 * static_cast<double>(It + 1) / static_cast<double>(K + 1), "iterate");
			if (It == K) { break; }
			for (size_t Q = 0; Q < N; ++Q) { T[Q] = A[Q] > 0.0 ? std::polar(A[Q], std::arg(T[Q])) : Complex(0.0, 0.0); }
			if (!Op.Apply(T, false, Cancel)) { R.Diagnostics.Info("cgh.run.cancelled", "Cancelled during iterations."); return Finish(ESolverStatus::Cancelled); }
			ProjectHologram(T);
			H.swap(T);
		}

		// Encoding (once, after the iterations).
		Report(0.92, "encode");
		const int L = S.QuantisationLevels;
		std::vector<Complex> Enc(N);
		R.PhaseMapRad.resize(N);
		R.AmplitudeMap.resize(N);
		R.DisplayTexture.resize(N);
		switch (S.Encoding)
		{
		case ECghEncoding::PhaseOnly:
			for (size_t Q = 0; Q < N; ++Q)
			{
				const double Phi = QuantisePhase(std::arg(H[Q]), L);
				Enc[Q] = std::polar(1.0, Phi);
				R.PhaseMapRad[Q] = Phi;
				R.AmplitudeMap[Q] = 1.0;
				R.DisplayTexture[Q] = Phi / kTwoPi;
			}
			break;
		case ECghEncoding::AmplitudeOnly:
		{
			double MaxAbs = 0.0;
			for (const Complex& C : H) { MaxAbs = std::max(MaxAbs, std::abs(C)); }
			for (size_t Q = 0; Q < N; ++Q)
			{
				const double Raw = MaxAbs > 0.0 ? 0.5 + 0.5 * H[Q].real() / MaxAbs : 0.5;
				const double Amp = QuantiseAmplitude(Raw, L);
				Enc[Q] = Complex(Amp, 0.0);
				R.PhaseMapRad[Q] = 0.0;
				R.AmplitudeMap[Q] = Amp;
				R.DisplayTexture[Q] = Amp;
			}
			break;
		}
		case ECghEncoding::Complex:
			for (size_t Q = 0; Q < N; ++Q)
			{
				Enc[Q] = H[Q];
				R.PhaseMapRad[Q] = WrapPhaseTwoPi(std::arg(H[Q]));
				R.AmplitudeMap[Q] = std::abs(H[Q]);
				R.DisplayTexture[Q] = R.PhaseMapRad[Q] / kTwoPi;
			}
			break;
		}
		R.Hologram.Grid = R.HologramGrid;
		R.Hologram.WavelengthM = S.WavelengthM;
		R.Hologram.PlaneZM = 0.0;
		R.Hologram.Data = Enc;
		R.HologramSha256 = HashComplex(Enc);

		// Numerical reconstruction with the same forward operator.
		Report(0.95, "reconstruct");
		if (!Op.Apply(Enc, true, Cancel)) { R.Diagnostics.Info("cgh.run.cancelled", "Cancelled during reconstruction."); return Finish(ESolverStatus::Cancelled); }
		R.Reconstruction.Grid = R.TargetGrid;
		R.Reconstruction.WavelengthM = S.WavelengthM;
		R.Reconstruction.PlaneZM = S.Geometry == ECghGeometry::Fourier ? 2.0 * S.FocalLengthM : S.DistanceM;
		R.Reconstruction.Data = std::move(Enc);
		if (R.Reconstruction.HasNonFinite())
		{
			R.Diagnostics.Error("cgh.output.non_finite", "Reconstruction contains non-finite samples.");
			return Finish(ESolverStatus::Failed);
		}
		const std::vector<double> Ir = R.Reconstruction.Intensity();
		const double Peak = *std::max_element(Ir.begin(), Ir.end());
		R.NormalisedIntensity.resize(N);
		for (size_t Q = 0; Q < N; ++Q) { R.NormalisedIntensity[Q] = Peak > 0.0 ? Ir[Q] / Peak : 0.0; }
		R.Metrics = EvaluateReconstruction(Target.Intensity, Ir, Target.SignalWindow);
		R.Metrics.push_back(MakeMetric("gs_iterations", static_cast<double>(K), true, "1"));
		R.Metrics.push_back(MakeMetric("gs_final_amplitude_error", R.ConvergenceAmplitudeError.back(), true, "1",
			"Fienup error of the unquantised hologram after the last update"));
		const double Ph = R.Hologram.Power();
		R.Metrics.push_back(Ph > 0.0 ? MakeMetric("power_ratio_reconstruction", R.Reconstruction.Power() / Ph, true, "1",
			"reconstruction-window power / hologram power (< 1 when padding crops light that leaves the window)")
			: MakeMetric("power_ratio_reconstruction", 0.0, false, "1", "undefined: hologram carries no power"));

		if (S.Geometry == ECghGeometry::Fresnel)
		{
			R.Sampling = wave::AnalyzeSampling(R.Hologram, FresnelSettings(S, S.DistanceM));
			AppendUnique(R.Diagnostics, R.Sampling.Diagnostics);
		}
		Report(1.0, "done");
		return Finish(ESolverStatus::Completed);
	}
}
