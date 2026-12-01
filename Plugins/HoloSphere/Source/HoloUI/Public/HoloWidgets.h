#pragma once

#include "CoreMinimal.h"
#include "HoloImageProduct.h"
#include "HoloResults.h"
#include "HoloUIContext.h"
#include "UObject/GCObject.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"

class UTexture2D;
class SImage;
class STextBlock;

/** Small builders for a consistent look. */
namespace HoloUI
{
	HOLOUI_API TSharedRef<SWidget> Panel(const FText& Title, TSharedRef<SWidget> Content);
	HOLOUI_API TSharedRef<SWidget> Label(const FText& Text, bool bDim = false, int32 Size = 10, bool bBold = false);
	HOLOUI_API TSharedRef<SWidget> Label(TAttribute<FText> Text, bool bDim = false, int32 Size = 10, bool bBold = false);
	HOLOUI_API TSharedRef<SWidget> Button(const FText& Text, const FText& Tooltip, TFunction<void()> OnClick, TAttribute<bool> bEnabled = true);
	HOLOUI_API TSharedRef<SWidget> DiagnosticList(const TArray<FHoloDiagnosticRecord>& Items);
	HOLOUI_API TSharedRef<SWidget> MetricTable(const TArray<FHoloMetricRecord>& Metrics);
	HOLOUI_API TSharedRef<SWidget> BulletList(const FText& Title, const TArray<FString>& Items);
	HOLOUI_API FText Num(double V, int32 Digits = 6);
}

/** Keeps transient textures alive while Slate brushes reference them. */
class HOLOUI_API FHoloTextureKeeper : public FGCObject
{
public:
	TObjectPtr<UTexture2D> Texture = nullptr;
	virtual void AddReferencedObjects(FReferenceCollector& Collector) override { Collector.AddReferencedObject(Texture); }
	virtual FString GetReferencerName() const override { return TEXT("FHoloTextureKeeper"); }
};

/** Line plot with labelled axes, unit-aware ticks and a legend. Reference series are dashed (not colour-only). */
class HOLOUI_API SHoloPlot : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SHoloPlot) : _Height(220.0f) {}
		SLATE_ARGUMENT(FText, Title)
		SLATE_ARGUMENT(float, Height)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetSeries(const TArray<FHoloPlotSeries>& InSeries) { Series = InSeries; Invalidate(EInvalidateWidgetReason::Paint); }
	void SetTitle(const FText& InTitle) { Title = InTitle; }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(360.0f, Height); }

	/** Okabe-Ito colour-blind-safe series colours. */
	static FLinearColor SeriesColor(int32 Index);

private:
	TArray<FHoloPlotSeries> Series;
	FText Title;
	float Height = 220.0f;
};

/** Horizontal colour bar with tick labels and units (legend for SHoloImageView). */
class HOLOUI_API SHoloColorbar : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SHoloColorbar) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&) {}
	void Set(holo::viz::EColormap InMap, holo::viz::EScale InScale, const holo::viz::ValueRange& InRange, const FString& InUnit, bool bInPhase);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(260.0f, 42.0f); }

private:
	holo::viz::EColormap Map = holo::viz::EColormap::Viridis;
	holo::viz::EScale Scale = holo::viz::EScale::Linear;
	holo::viz::ValueRange Range;
	FString Unit;
	bool bPhase = false;
};

/**
 * Colour-mapped scientific image with title, axis extents, colour bar, range, invalid-sample count and the explicit
 * display-resampling note. Never alters the product.
 */
class HOLOUI_API SHoloImageView : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SHoloImageView) : _MaxDisplaySize(512), _ImageSize(320.0f) {}
		SLATE_ARGUMENT(int32, MaxDisplaySize)
		SLATE_ARGUMENT(float, ImageSize)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void SetProduct(const FHoloImageProduct* Product, holo::viz::EColormap Map, holo::viz::EScale Scale);
	void Clear();

private:
	TSharedPtr<FHoloTextureKeeper> Keeper;
	FSlateBrush Brush;
	TSharedPtr<SImage> Image;
	TSharedPtr<STextBlock> TitleText;
	TSharedPtr<STextBlock> InfoText;
	TSharedPtr<SHoloColorbar> Colorbar;
	int32 MaxDisplaySize = 512;
	float ImageSize = 320.0f;
};
