#include "HoloComputeModule.h"

#include "GlobalShader.h"
#include "HAL/Event.h"
#include "HAL/PlatformProcess.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "RHI.h"
#include "RHIGPUReadback.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RenderingThread.h"
#include "ShaderCore.h"
#include "ShaderParameterStruct.h"
#include "Science/HoloGpuBackend.h"

#include <atomic>
#include <cmath>

class FHoloFFTStageCS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FHoloFFTStageCS);
	SHADER_USE_PARAMETER_STRUCT(FHoloFFTStageCS, FGlobalShader);
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<FVector2f>, Src)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<FVector2f>, Dst)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<FVector2f>, Twiddles)
		SHADER_PARAMETER(uint32, N)
		SHADER_PARAMETER(uint32, P)
		SHADER_PARAMETER(uint32, Lines)
		SHADER_PARAMETER(uint32, Axis)
		SHADER_PARAMETER(float, Sign)
	END_SHADER_PARAMETER_STRUCT()
	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5);
	}
};
IMPLEMENT_GLOBAL_SHADER(FHoloFFTStageCS, "/Plugin/HoloSphere/Private/HoloFFT.usf", "FFTStageCS", SF_Compute);

class FHoloMultiplyCS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FHoloMultiplyCS);
	SHADER_USE_PARAMETER_STRUCT(FHoloMultiplyCS, FGlobalShader);
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<FVector2f>, Src)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<FVector2f>, TransferFunction)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<FVector2f>, Dst)
		SHADER_PARAMETER(float, Scale)
		SHADER_PARAMETER(uint32, Count)
	END_SHADER_PARAMETER_STRUCT()
	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		return IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5);
	}
};
IMPLEMENT_GLOBAL_SHADER(FHoloMultiplyCS, "/Plugin/HoloSphere/Private/HoloFFT.usf", "MultiplyCS", SF_Compute);

namespace HoloComputeDetail
{
	static std::atomic<bool> GRegistered{ false };

	/** 2-D FFT of Buffer (N x N) via log2(N) Stockham stages per axis; returns the buffer holding the result. */
	static FRDGBufferRef AddFft2D(FRDGBuilder& G, FRDGBufferRef In, FRDGBufferRef Scratch, FRDGBufferRef Twiddles, uint32 N, float Sign)
	{
		TShaderMapRef<FHoloFFTStageCS> Shader(GetGlobalShaderMap(GMaxRHIFeatureLevel));
		FRDGBufferRef A = In, B = Scratch;
		const uint32 Groups = FMath::DivideAndRoundUp<uint32>(N * (N / 2), 64);
		for (uint32 Axis = 0; Axis < 2; ++Axis)
		{
			for (uint32 P = 1; P < N; P <<= 1)
			{
				FHoloFFTStageCS::FParameters* Params = G.AllocParameters<FHoloFFTStageCS::FParameters>();
				Params->Src = G.CreateSRV(A);
				Params->Dst = G.CreateUAV(B);
				Params->Twiddles = G.CreateSRV(Twiddles);
				Params->N = N;
				Params->P = P;
				Params->Lines = N;
				Params->Axis = Axis;
				Params->Sign = Sign;
				FComputeShaderUtils::AddPass(G, RDG_EVENT_NAME("HoloFFT axis %u span %u", Axis, P), Shader, Params, FIntVector(Groups, 1, 1));
				Swap(A, B);
			}
		}
		return A;
	}

	static bool Propagate(const holo::wave::Field2D& In, const std::vector<holo::Complex>& H, holo::wave::Field2D& Out, std::string& Error)
	{
		const uint32 N = static_cast<uint32>(In.Grid.Nx);
		const uint32 Count = N * N;
		if (In.Data.size() != Count || H.size() != Count)
		{
			Error = "size mismatch";
			return false;
		}
		// Explicit double -> float2 conversion (ADR-006: never memcpy CPU structs into shader buffers).
		TArray<FVector2f> Field, Transfer;
		Field.SetNumUninitialized(Count);
		Transfer.SetNumUninitialized(Count);
		for (uint32 I = 0; I < Count; ++I)
		{
			Field[I] = FVector2f(static_cast<float>(In.Data[I].real()), static_cast<float>(In.Data[I].imag()));
			Transfer[I] = FVector2f(static_cast<float>(H[I].real()), static_cast<float>(H[I].imag()));
		}
		TArray<FVector2f> Twiddle;
		Twiddle.SetNumUninitialized(N / 2);
		for (uint32 J = 0; J < N / 2; ++J)
		{
			const double A = -2.0 * holo::kPi * static_cast<double>(J) / static_cast<double>(N);
			Twiddle[J] = FVector2f(static_cast<float>(std::cos(A)), static_cast<float>(std::sin(A)));
		}
		TArray<FVector2f> Result;
		Result.SetNumUninitialized(Count);
		FEvent* Done = FPlatformProcess::GetSynchEventFromPool(true);
		bool bOk = false;
		ENQUEUE_RENDER_COMMAND(HoloGpuPropagate)([&Field, &Transfer, &Twiddle, &Result, &bOk, Done, N, Count](FRHICommandListImmediate& RHICmdList)
		{
			FRDGBuilder G(RHICmdList);
			const uint32 Bytes = Count * sizeof(FVector2f);
			FRDGBufferRef Data = CreateStructuredBuffer(G, TEXT("HoloField"), sizeof(FVector2f), Count, Field.GetData(), Bytes, ERDGInitialDataFlags::NoCopy);
			FRDGBufferRef HBuf = CreateStructuredBuffer(G, TEXT("HoloTransfer"), sizeof(FVector2f), Count, Transfer.GetData(), Bytes, ERDGInitialDataFlags::NoCopy);
			FRDGBufferRef Scratch = G.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FVector2f), Count), TEXT("HoloScratch"));
			FRDGBufferRef Tw = CreateStructuredBuffer(G, TEXT("HoloTwiddles"), sizeof(FVector2f), N / 2, Twiddle.GetData(), (N / 2) * sizeof(FVector2f), ERDGInitialDataFlags::NoCopy);
			FRDGBufferRef Spectrum = AddFft2D(G, Data, Scratch, Tw, N, 1.0f);
			FRDGBufferRef Other = Spectrum == Data ? Scratch : Data;
			{
				TShaderMapRef<FHoloMultiplyCS> Shader(GetGlobalShaderMap(GMaxRHIFeatureLevel));
				FHoloMultiplyCS::FParameters* Params = G.AllocParameters<FHoloMultiplyCS::FParameters>();
				Params->Src = G.CreateSRV(Spectrum);
				Params->TransferFunction = G.CreateSRV(HBuf);
				Params->Dst = G.CreateUAV(Other);
				Params->Scale = 1.0f / static_cast<float>(Count);
				Params->Count = Count;
				FComputeShaderUtils::AddPass(G, RDG_EVENT_NAME("HoloMultiplyTransfer"), Shader, Params, FIntVector(FMath::DivideAndRoundUp<uint32>(Count, 64), 1, 1));
			}
			FRDGBufferRef Final = AddFft2D(G, Other, Spectrum, Tw, N, -1.0f);
			FRHIGPUBufferReadback Readback(TEXT("HoloFieldReadback"));
			AddEnqueueCopyPass(G, &Readback, Final, Bytes);
			G.Execute();
			RHICmdList.SubmitCommandsAndFlushGPU();
			RHICmdList.BlockUntilGPUIdle();
			if (Readback.IsReady())
			{
				const void* Src = Readback.Lock(Bytes);
				FMemory::Memcpy(Result.GetData(), Src, Bytes);
				Readback.Unlock();
				bOk = true;
			}
			Done->Trigger();
		});
		if (IsInRenderingThread())
		{
			FPlatformProcess::ReturnSynchEventToPool(Done);
			Error = "called on the rendering thread";
			return false;
		}
		if (IsInGameThread())
		{
			FlushRenderingCommands();
		}
		Done->Wait();
		FPlatformProcess::ReturnSynchEventToPool(Done);
		if (!bOk)
		{
			Error = "GPU readback was not ready after the GPU idled";
			return false;
		}
		Out = In;
		for (uint32 I = 0; I < Count; ++I)
		{
			Out.Data[I] = holo::Complex(Result[I].X, Result[I].Y);
		}
		return true;
	}
}

void FHoloComputeModule::StartupModule()
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("HoloSphere"));
	if (Plugin.IsValid())
	{
		AddShaderSourceDirectoryMapping(TEXT("/Plugin/HoloSphere"), FPaths::Combine(Plugin->GetBaseDir(), TEXT("Shaders")));
	}
}

void FHoloComputeModule::ShutdownModule()
{
	holo::wave::ClearGpuPropagator();
	HoloComputeDetail::GRegistered = false;
}

bool FHoloComputeModule::IsGpuBackendRegistered()
{
	return HoloComputeDetail::GRegistered;
}

bool FHoloComputeModule::TryRegisterGpuBackend(FString* OutReason)
{
	if (HoloComputeDetail::GRegistered) { return true; }
	auto Fail = [OutReason](const TCHAR* Why) { if (OutReason) { *OutReason = Why; } return false; };
	if (!GDynamicRHI || GUsingNullRHI || !FApp::CanEverRender()) { return Fail(TEXT("no rendering hardware interface (null RHI or headless)")); }
	if (!GRHISupportsRHIThread && !GIsRHIInitialized) { return Fail(TEXT("the RHI is not initialised")); }
	if (!IsFeatureLevelSupported(GMaxRHIShaderPlatform, ERHIFeatureLevel::SM5)) { return Fail(TEXT("SM5 compute shaders are not supported")); }
	holo::wave::SetGpuPropagator(&HoloComputeDetail::Propagate, std::string("UE RDG float32 Stockham FFT on ") + TCHAR_TO_UTF8(*GRHIAdapterName));
	HoloComputeDetail::GRegistered = true;
	return true;
}

IMPLEMENT_MODULE(FHoloComputeModule, HoloCompute)
