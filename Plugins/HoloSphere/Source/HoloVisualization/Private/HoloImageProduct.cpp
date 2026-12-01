#include "HoloImageProduct.h"

#include "Engine/Texture2D.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"
#include "Science/HoloScienceTypes.h"

#include <cmath>
#include <vector>

UTexture2D* FHoloTextureUtil::CreateBGRA8(int32 Width, int32 Height, const TArray<uint8>& BGRA, const FName Name)
{
	if (Width <= 0 || Height <= 0 || BGRA.Num() != Width * Height * 4)
	{
		return nullptr;
	}
	UTexture2D* Tex = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8, Name, TConstArrayView64<uint8>(BGRA.GetData(), BGRA.Num()));
	if (!Tex)
	{
		return nullptr;
	}
	Tex->Filter = TF_Nearest;
	Tex->SRGB = true; // colour-map values are sRGB
	Tex->UpdateResource();
	return Tex;
}

TArray<uint8> FHoloTextureUtil::RenderPixels(const FHoloImageProduct& P, holo::viz::EColormap Map, holo::viz::EScale Scale, int32 MaxDisplaySize,
	holo::viz::ValueRange& OutRange, int32& OutW, int32& OutH, FString& OutNote)
{
	TArray<uint8> Pixels;
	OutW = OutH = 0;
	if (!P.IsValid())
	{
		OutNote = TEXT("no data");
		return Pixels;
	}
	const int32 Max = FMath::Max(16, MaxDisplaySize);
	OutW = FMath::Min(P.Width, Max);
	OutH = FMath::Min(P.Height, Max);
	const double* Src = P.Values.GetData();
	std::vector<double> Resampled;
	if (OutW != P.Width || OutH != P.Height)
	{
		Resampled = holo::viz::ResampleBox(Src, P.Width, P.Height, OutW, OutH);
		Src = Resampled.data();
		OutNote = FString::Printf(TEXT("display resampled %dx%d -> %dx%d (simulation data unchanged)"), P.Width, P.Height, OutW, OutH);
	}
	const holo::viz::EColormap UseMap = P.bIsPhase ? holo::viz::EColormap::PhaseCyclic : Map;
	const holo::viz::EScale UseScale = P.bIsPhase ? holo::viz::EScale::Linear : Scale;
	const size_t N = static_cast<size_t>(OutW) * OutH;
	if (P.bIsPhase)
	{
		OutRange.Min = -holo::kPi;
		OutRange.Max = holo::kPi;
		OutRange.bValid = true;
		OutRange.NonFinite = 0;
		for (size_t I = 0; I < N; ++I) { OutRange.NonFinite += std::isfinite(Src[I]) ? 0 : 1; }
	}
	else
	{
		OutRange = holo::viz::ComputeRange(Src, N, UseScale);
	}
	TArray<uint8> Rows;
	Rows.SetNumUninitialized(static_cast<int32>(N * 4));
	holo::viz::MapToBGRA8(Src, N, OutRange, UseScale, UseMap, Rows.GetData());
	// Flip rows so that +y is up on screen.
	Pixels.SetNumUninitialized(Rows.Num());
	const int32 RowBytes = OutW * 4;
	for (int32 Y = 0; Y < OutH; ++Y)
	{
		FMemory::Memcpy(Pixels.GetData() + (OutH - 1 - Y) * RowBytes, Rows.GetData() + Y * RowBytes, RowBytes);
	}
	return Pixels;
}

FHoloImageRender FHoloTextureUtil::Render(const FHoloImageProduct& P, holo::viz::EColormap Map, holo::viz::EScale Scale, int32 MaxDisplaySize)
{
	FHoloImageRender R;
	R.Colormap = P.bIsPhase ? holo::viz::EColormap::PhaseCyclic : Map;
	R.Scale = P.bIsPhase ? holo::viz::EScale::Linear : Scale;
	const TArray<uint8> Pixels = RenderPixels(P, Map, Scale, MaxDisplaySize, R.Range, R.DisplayWidth, R.DisplayHeight, R.DisplayNote);
	if (Pixels.Num() > 0)
	{
		R.Texture = CreateBGRA8(R.DisplayWidth, R.DisplayHeight, Pixels);
	}
	return R;
}

bool FHoloTextureUtil::SavePng(const FString& Path, const TArray<uint8>& BGRA, int32 Width, int32 Height)
{
	IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	const TSharedPtr<IImageWrapper> Png = Module.CreateImageWrapper(EImageFormat::PNG);
	if (!Png.IsValid() || !Png->SetRaw(BGRA.GetData(), BGRA.Num(), Width, Height, ERGBFormat::BGRA, 8))
	{
		return false;
	}
	return FFileHelper::SaveArrayToFile(Png->GetCompressed(), *Path);
}
