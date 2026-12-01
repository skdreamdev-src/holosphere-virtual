#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateColorBrush.h"
#include "Fonts/SlateFontInfo.h"
#include "Styling/SlateColor.h"

/**
 * HOLOSPHERE design tokens (DESIGN/VISUAL_DIRECTION.md) with a high-contrast variant (DESKTOP_UI_DESIGN accessibility).
 * Severity is always shown with a text/icon label as well as colour.
 */
struct HOLOUI_API FHoloUIStyle
{
	// Palette tokens
	static const FLinearColor Graphite;      // #111820
	static const FLinearColor DeepNavy;      // #0B1724
	static const FLinearColor InstrumentGray;// #66727D
	static const FLinearColor CoolWhite;     // #EAF2F5
	static const FLinearColor Cyan;          // #48D8E8
	static const FLinearColor Teal;          // #36B6A5
	static const FLinearColor Amber;         // #FFB454
	static const FLinearColor WarningRed;    // #E56A6F

	static void SetHighContrast(bool bEnabled);
	static bool IsHighContrast();

	static FLinearColor Background();   // window background
	static FLinearColor Panel();        // panel background
	static FLinearColor PanelHeader();
	static FLinearColor Text();
	static FLinearColor TextDim();
	static FLinearColor Accent();
	static FLinearColor Selection();
	static FLinearColor Border();
	static FLinearColor SeverityColor(const FString& Severity);
	static FString SeverityTag(const FString& Severity); // "[!] ERROR", "[~] WARNING", "[i] INFO"

	static FSlateFontInfo Font(int32 Size = 10, bool bBold = false);
	static FSlateFontInfo Mono(int32 Size = 9);

	/** Plain white brush tinted through BorderBackgroundColor / draw-element tint. */
	static const FSlateBrush* White();
};
