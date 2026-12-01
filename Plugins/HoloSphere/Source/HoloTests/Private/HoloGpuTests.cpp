// Milestone 06: GPU (float32, RDG Stockham FFT) vs CPU (float64 reference) angular-spectrum propagation.
// Needs a real RHI: run with -RenderOffscreen (Tools/Build/build_and_test.ps1 -RenderOffscreen -Filter HoloSphere.GPU).
// Under -nullrhi the test reports that it was skipped (no silent pass: the skip is logged as a warning).
#include "CoreMinimal.h"
#include "HoloComputeModule.h"
#include "Misc/AutomationTest.h"
#include "Science/HoloGpuBackend.h"
#include "Science/HoloWaveReference.h"
#include "Science/HoloWaveSources.h"

#if WITH_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloGpuAsmTest, "HoloSphere.GPU.AngularSpectrumMatchesCpuReference",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloGpuAsmTest::RunTest(const FString&)
{
	FString Reason;
	if (!FHoloComputeModule::TryRegisterGpuBackend(&Reason))
	{
		AddWarning(FString::Printf(TEXT("SKIPPED: GPU backend unavailable (%s). Run with -RenderOffscreen on a GPU."), *Reason));
		return true;
	}
	AddInfo(FString::Printf(TEXT("Backend: %s"), UTF8_TO_TCHAR(holo::wave::GpuPropagatorDescription().c_str())));
	for (const int32 N : { 256, 512, 1024 })
	{
		holo::wave::GridSpec G;
		G.Nx = G.Ny = N;
		G.DxM = G.DyM = 10e-6;
		holo::wave::GaussianBeamParams P;
		P.WaistRadiusM = N * 10e-6 / 16.0;
		holo::wave::Field2D F;
		holo::wave::MakeGaussianBeam(G, 633e-9, P, F);
		holo::wave::PropagationSettings S;
		S.Method = holo::wave::EPropagationMethod::AngularSpectrum;
		S.DistanceM = 0.5 * N * G.DxM * G.DxM / 633e-9; // half the alias-free limit
		const holo::wave::PropagationResult Cpu = holo::wave::Propagate(F, S);
		const holo::wave::PropagationResult Gpu = holo::wave::PropagateOnGpu(F, S);
		TestTrue(*FString::Printf(TEXT("N=%d both completed"), N), Cpu.Status == holo::ESolverStatus::Completed && Gpu.Status == holo::ESolverStatus::Completed);
		if (Gpu.Status != holo::ESolverStatus::Completed)
		{
			AddError(UTF8_TO_TCHAR(Gpu.Diagnostics.ToText().c_str()));
			continue;
		}
		const holo::Metric L2 = holo::wave::RelativeL2Error(Cpu.Output.Data, Gpu.Output.Data);
		// float32 has eps ~ 6e-8; a radix-2 FFT accumulates O(eps log2 N) relative error per transform; four 1-D passes
		// plus the multiply stay well below 1e-4 for N <= 2048 (measured values reported below).
		TestTrue(*FString::Printf(TEXT("N=%d relative L2 error %.3g < 1e-4"), N, L2.Value), L2.bDefined && L2.Value < 1e-4);
		AddInfo(FString::Printf(TEXT("N=%d: relative L2 %.3g; CPU %.1f ms, GPU %.1f ms (incl. upload/readback)"), N, L2.Value, Cpu.ElapsedMs, Gpu.ElapsedMs));
	}
	return true;
}

#endif
