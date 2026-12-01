// GPU backend contract (Milestone 06): the registry, the double-precision transfer function and the explicit-failure
// rules. The real float32 GPU implementation is compared against the CPU reference in HoloGpuTests.cpp (needs an RHI).
#include "Science/HoloTest.h"

#include "Science/HoloFft.h"
#include "Science/HoloGpuBackend.h"
#include "Science/HoloWaveReference.h"
#include "Science/HoloWaveSources.h"

namespace holo::test_gpu_contract
{
	using namespace holo::wave;

	static Field2D Gaussian(int N, double Dx)
	{
		GridSpec G;
		G.Nx = G.Ny = N;
		G.DxM = G.DyM = Dx;
		GaussianBeamParams P;
		P.WaistRadiusM = 12 * Dx;
		Field2D F;
		MakeGaussianBeam(G, 633e-9, P, F);
		return F;
	}

	/** Reference implementation of the backend contract in double precision: IFFT2(H .* FFT2(In)). */
	static bool EmulatedBackend(const Field2D& In, const std::vector<Complex>& H, Field2D& Out, std::string& Error)
	{
		Out = In;
		if (!Fft2D(Out.Data, In.Grid.Nx, In.Grid.Ny, EFftDirection::Forward)) { Error = "fft"; return false; }
		for (size_t I = 0; I < Out.Data.size(); ++I) { Out.Data[I] *= H[I]; }
		if (!Fft2D(Out.Data, In.Grid.Nx, In.Grid.Ny, EFftDirection::Inverse)) { Error = "ifft"; return false; }
		return true;
	}
}

HOLO_TEST(Wave, GpuContractFailsExplicitlyWithoutBackend)
{
	using namespace holo::wave;
	ClearGpuPropagator();
	const Field2D F = holo::test_gpu_contract::Gaussian(64, 10e-6);
	PropagationSettings S;
	S.Method = EPropagationMethod::AngularSpectrum;
	S.DistanceM = 0.01;
	const PropagationResult R = PropagateOnGpu(F, S);
	HOLO_CHECK(R.Status == holo::ESolverStatus::Failed);
	HOLO_CHECK(R.Diagnostics.HasCode("wave.gpu.unavailable"));
	HOLO_CHECK(!HasGpuPropagator());
}

HOLO_TEST(Wave, GpuContractMatchesCpuAngularSpectrum)
{
	using namespace holo::wave;
	SetGpuPropagator(&holo::test_gpu_contract::EmulatedBackend, "double-precision emulation (test)");
	for (const int N : { 64, 128 })
	{
		const Field2D F = holo::test_gpu_contract::Gaussian(N, 10e-6);
		PropagationSettings S;
		S.Method = EPropagationMethod::AngularSpectrum;
		S.DistanceM = 0.004; // within the alias-free limit N dx^2 / lambda (>= 0.0101 m)
		const PropagationResult Cpu = Propagate(F, S);
		const PropagationResult Gpu = PropagateOnGpu(F, S);
		HOLO_CHECK(Cpu.Status == holo::ESolverStatus::Completed && Gpu.Status == holo::ESolverStatus::Completed);
		const holo::Metric L2 = RelativeL2Error(Cpu.Output.Data, Gpu.Output.Data);
		// Same double-precision mathematics through a different code path: round-off only. The transfer-function phase
		// k z ~ 4e4 rad carries an absolute double error ~ 4e4 x 2.2e-16 ~ 1e-11 rad, hence the 1e-10 tolerance.
		HOLO_CHECK_MSG(L2.bDefined && L2.Value < 1e-10, "N=%d relative L2 %.3g", N, L2.Value);
		HOLO_CHECK(Gpu.Info.Precision == "float32_gpu");
	}
	// Explicit refusals instead of silent fallbacks.
	const Field2D F = holo::test_gpu_contract::Gaussian(64, 10e-6);
	PropagationSettings Bad;
	Bad.Method = EPropagationMethod::FresnelTransferFunction;
	Bad.DistanceM = 0.01;
	HOLO_CHECK(PropagateOnGpu(F, Bad).Diagnostics.HasCode("wave.gpu.method"));
	Bad.Method = EPropagationMethod::AngularSpectrum;
	Bad.PaddingFactor = 2;
	HOLO_CHECK(PropagateOnGpu(F, Bad).Diagnostics.HasCode("wave.gpu.padding"));
	Field2D Odd = holo::test_gpu_contract::Gaussian(48, 10e-6);
	Bad.PaddingFactor = 1;
	HOLO_CHECK(PropagateOnGpu(Odd, Bad).Diagnostics.HasCode("wave.gpu.grid"));
	ClearGpuPropagator();
}

HOLO_TEST(Wave, GpuTransferFunctionPhaseReduced)
{
	using namespace holo::wave;
	GridSpec G;
	G.Nx = G.Ny = 32;
	G.DxM = G.DyM = 8e-6;
	const std::vector<holo::Complex> H = AngularSpectrumTransferFunction(G, 532e-9, 0.1, EEvanescentPolicy::Drop);
	// DC term: exp(i 2 pi z / lambda) with the phase reduced modulo 2 pi in double precision.
	const double Expected = std::fmod(holo::kTwoPi * 0.1 / 532e-9, holo::kTwoPi);
	HOLO_CHECK_NEAR(std::arg(H[0]), holo::WrapPhase(Expected), 1e-9);
	for (const holo::Complex& V : H) { HOLO_CHECK(std::abs(V) <= 1.0 + 1e-15); }
}
