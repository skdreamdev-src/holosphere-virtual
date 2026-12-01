#pragma once

#include "CoreMinimal.h"
#include "HoloResults.h"
#include "Science/HoloColormaps.h"

class UTexture2D;

enum class EHoloPresentation : uint8
{
	Scientific, // neutral, calibrated, explicit units (VISUAL_DIRECTION)
	Cinematic   // illustrative glow/animation; reads the same data, labelled as illustrative
};

/** Result of rendering a product: the texture plus what the legend must state. */
struct HOLOVISUALIZATION_API FHoloImageRender
{
	UTexture2D* Texture = nullptr;
	holo::viz::ValueRange Range;
	holo::viz::EColormap Colormap = holo::viz::EColormap::Viridis;
	holo::viz::EScale Scale = holo::viz::EScale::Linear;
	int32 DisplayWidth = 0;
	int32 DisplayHeight = 0;
	FString DisplayNote;    // e.g. "display resampled 1024x1024 -> 512x512 (simulation unchanged)"
};

class HOLOVISUALIZATION_API FHoloTextureUtil
{
public:
	/** Transient BGRA8 texture with nearest filtering (pixels are shown as computed). Game thread only. */
	static UTexture2D* CreateBGRA8(int32 Width, int32 Height, const TArray<uint8>& BGRA, const FName Name = NAME_None);

	/**
	 * Colour-maps a product. Display resolution is limited to MaxDisplaySize per axis by explicit box resampling
	 * (reported in DisplayNote); the product itself is never modified.
	 */
	static FHoloImageRender Render(const FHoloImageProduct& Product, holo::viz::EColormap Map, holo::viz::EScale Scale, int32 MaxDisplaySize = 1024);

	/** The BGRA pixels Render() would upload (exposed for tests and for headless export). */
	static TArray<uint8> RenderPixels(const FHoloImageProduct& Product, holo::viz::EColormap Map, holo::viz::EScale Scale, int32 MaxDisplaySize,
		holo::viz::ValueRange& OutRange, int32& OutW, int32& OutH, FString& OutNote);

	/** Writes a PNG of the rendered product (for reports and milestone screenshots). */
	static bool SavePng(const FString& Path, const TArray<uint8>& BGRA, int32 Width, int32 Height);
};
