#pragma once

#include "CoreMinimal.h"
#include "HoloUIStyle.h"
#include "Layout/Geometry.h"
#include "Rendering/DrawElements.h"

/** Thin wrappers over FSlateDrawElement for custom-painted HOLOSPHERE widgets. */
namespace HoloPaint
{
	inline void Box(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FVector2f& Pos, const FVector2f& Size, const FLinearColor& Color)
	{
		FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)), FHoloUIStyle::White(), ESlateDrawEffect::None, Color);
	}

	inline void Line(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, TArray<FVector2f> Points, const FLinearColor& Color, float Thickness)
	{
		if (Points.Num() >= 2)
		{
			FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), MoveTemp(Points), ESlateDrawEffect::None, Color, true, Thickness);
		}
	}

	inline void Text(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FVector2f& Pos, const FString& S, const FSlateFontInfo& Font, const FLinearColor& Color)
	{
		FSlateDrawElement::MakeText(Out, Layer, G.ToPaintGeometry(FVector2f(1000.0f, 40.0f), FSlateLayoutTransform(Pos)), S, Font, ESlateDrawEffect::None, Color);
	}

	inline void RectOutline(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FVector2f& Min, const FVector2f& Max, const FLinearColor& Color, float Thickness)
	{
		Line(Out, Layer, G, { Min, FVector2f(Max.X, Min.Y), Max, FVector2f(Min.X, Max.Y), Min }, Color, Thickness);
	}
}
