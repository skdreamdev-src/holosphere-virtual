#include "Science/HoloGpuBackend.h"

#include "Science/HoloFft.h"

#include <chrono>
#include <cmath>
#include <mutex>

namespace holo::wave
{
	namespace gpu_backend_detail
	{
		std::mutex& Lock() { static std::mutex M; return M; }
		GpuPropagatorFn& Fn() { static GpuPropagatorFn F; return F; }
		std::string& Description() { static std::string D; return D; }
	}

	void SetGpuPropagator(GpuPropagatorFn Fn, const std::string& Description)
	{
		std::lock_guard<std::mutex> G(gpu_backend_detail::Lock());
		gpu_backend_detail::Fn() = std::move(Fn);
		gpu_backend_detail::Description() = Description;
	}

	void ClearGpuPropagator()
	{
		std::lock_guard<std::mutex> G(gpu_backend_detail::Lock());
		gpu_backend_detail::Fn() = nullptr;
		gpu_backend_detail::Description().clear();
	}

	bool HasGpuPropagator()
	{
		std::lock_guard<std::mutex> G(gpu_backend_detail::Lock());
		return static_cast<bool>(gpu_backend_detail::Fn());
	}

	std::string GpuPropagatorDescription()
	{
		std::lock_guard<std::mutex> G(gpu_backend_detail::Lock());
		return gpu_backend_detail::Description();
	}

	std::vector<Complex> AngularSpectrumTransferFunction(const GridSpec& Grid, double WavelengthM, double DistanceM, EEvanescentPolicy Evanescent)
	{
		std::vector<Complex> H(static_cast<size_t>(Grid.Nx) * static_cast<size_t>(Grid.Ny));
		const double InvL2 = 1.0 / (WavelengthM * WavelengthM);
		for (int Ky = 0; Ky < Grid.Ny; ++Ky)
		{
			const double Fy = SignedFrequencyIndex(Ky, Grid.Ny) / (Grid.Ny * Grid.DyM);
			for (int Kx = 0; Kx < Grid.Nx; ++Kx)
			{
				const double Fx = SignedFrequencyIndex(Kx, Grid.Nx) / (Grid.Nx * Grid.DxM);
				const double Arg = InvL2 - Fx * Fx - Fy * Fy;
				Complex V(0.0, 0.0);
				if (Arg >= 0.0)
				{
					const double Phase = std::fmod(kTwoPi * DistanceM * std::sqrt(Arg), kTwoPi); // reduce before float conversion
					V = std::polar(1.0, Phase);
				}
				else if (Evanescent == EEvanescentPolicy::KeepDecaying)
				{
					V = Complex(std::exp(-kTwoPi * DistanceM * std::sqrt(-Arg)), 0.0);
				}
				H[static_cast<size_t>(Ky) * Grid.Nx + Kx] = V;
			}
		}
		return H;
	}

	PropagationResult PropagateOnGpu(const Field2D& In, const PropagationSettings& S)
	{
		PropagationResult R;
		R.Info = GetPropagatorInfo(S.Method);
		R.Info.Id = std::string(ToSolverId(S.Method)) + ".gpu";
		R.Info.Precision = "float32_gpu";
		R.Info.Limitations.push_back("GPU backend: float32 arithmetic; agreement with the float64 CPU reference is verified by automated tests (relative L2 error < 1e-4).");
		R.Status = ESolverStatus::Failed;
		if (S.Method != EPropagationMethod::AngularSpectrum)
		{
			R.Diagnostics.Error("wave.gpu.method", "The GPU backend implements the angular-spectrum method only. Choose AngularSpectrum or the CPU reference.");
			return R;
		}
		if (S.PaddingFactor != 1)
		{
			R.Diagnostics.Error("wave.gpu.padding", "The GPU backend does not pad. Use padding 1 or the CPU reference.");
			return R;
		}
		const GridSpec& G = In.Grid;
		if (G.Nx != G.Ny || !IsPowerOfTwo(G.Nx) || G.Nx < 2 || G.Nx > kMaxGpuSamplesPerAxis)
		{
			R.Diagnostics.Error("wave.gpu.grid", Format("The GPU backend needs a square power-of-two grid up to %d (got %d x %d).", kMaxGpuSamplesPerAxis, G.Nx, G.Ny));
			return R;
		}
		R.Diagnostics.Append(ValidatePropagation(In, S));
		if (R.Diagnostics.HasErrors()) { return R; }
		R.Sampling = AnalyzeSampling(In, S);
		R.Diagnostics.Append(R.Sampling.Diagnostics);
		GpuPropagatorFn Fn;
		{
			std::lock_guard<std::mutex> Guard(gpu_backend_detail::Lock());
			Fn = gpu_backend_detail::Fn();
		}
		if (!Fn)
		{
			R.Diagnostics.Error("wave.gpu.unavailable", "No GPU backend is available (null RHI, unsupported GPU or the HoloCompute module is not loaded). Run with the CPU reference.");
			return R;
		}
		const auto T0 = std::chrono::steady_clock::now();
		const std::vector<Complex> H = AngularSpectrumTransferFunction(G, In.WavelengthM, S.DistanceM, S.Evanescent);
		std::string Error;
		if (!Fn(In, H, R.Output, Error))
		{
			R.Diagnostics.Error("wave.gpu.failed", "GPU propagation failed: " + Error);
			return R;
		}
		R.ElapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
		R.Output.Grid = G;
		R.Output.WavelengthM = In.WavelengthM;
		R.Output.PlaneZM = In.PlaneZM + S.DistanceM;
		if (R.Output.HasNonFinite())
		{
			R.Diagnostics.Error("wave.gpu.non_finite", "The GPU result contains non-finite values.");
			return R;
		}
		const double Pin = In.Power();
		Metric M;
		M.Name = "power_ratio";
		M.Unit = "1";
		M.bDefined = Pin > 0.0;
		M.Value = Pin > 0.0 ? R.Output.Power() / Pin : 0.0;
		M.Note = "output / input power (float32 GPU)";
		R.Metrics.push_back(M);
		R.Status = ESolverStatus::Completed;
		return R;
	}
}
