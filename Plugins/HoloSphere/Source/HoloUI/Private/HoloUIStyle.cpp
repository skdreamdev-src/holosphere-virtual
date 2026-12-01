#include "HoloUIStyle.h"

#include "Styling/CoreStyle.h"

namespace HoloUIStyleDetail
{
	static bool bHighContrast = false;
}

const FLinearColor FHoloUIStyle::Graphite = FLinearColor(FColor(0x11, 0x18, 0x20));
const FLinearColor FHoloUIStyle::DeepNavy = FLinearColor(FColor(0x0B, 0x17, 0x24));
const FLinearColor FHoloUIStyle::InstrumentGray = FLinearColor(FColor(0x66, 0x72, 0x7D));
const FLinearColor FHoloUIStyle::CoolWhite = FLinearColor(FColor(0xEA, 0xF2, 0xF5));
const FLinearColor FHoloUIStyle::Cyan = FLinearColor(FColor(0x48, 0xD8, 0xE8));
const FLinearColor FHoloUIStyle::Teal = FLinearColor(FColor(0x36, 0xB6, 0xA5));
const FLinearColor FHoloUIStyle::Amber = FLinearColor(FColor(0xFF, 0xB4, 0x54));
const FLinearColor FHoloUIStyle::WarningRed = FLinearColor(FColor(0xE5, 0x6A, 0x6F));

void FHoloUIStyle::SetHighContrast(bool bEnabled) { HoloUIStyleDetail::bHighContrast = bEnabled; }
bool FHoloUIStyle::IsHighContrast() { return HoloUIStyleDetail::bHighContrast; }

FLinearColor FHoloUIStyle::Background() { return IsHighContrast() ? FLinearColor::Black : DeepNavy; }
FLinearColor FHoloUIStyle::Panel() { return IsHighContrast() ? FLinearColor::Black : Graphite; }
FLinearColor FHoloUIStyle::PanelHeader() { return IsHighContrast() ? FLinearColor(0.1f, 0.1f, 0.1f) : FLinearColor(FColor(0x18, 0x24, 0x30)); }
FLinearColor FHoloUIStyle::Text() { return IsHighContrast() ? FLinearColor::White : CoolWhite; }
FLinearColor FHoloUIStyle::TextDim() { return IsHighContrast() ? FLinearColor(0.85f, 0.85f, 0.85f) : FLinearColor(FColor(0x9A, 0xA7, 0xB2)); }
FLinearColor FHoloUIStyle::Accent() { return IsHighContrast() ? FLinearColor::Yellow : Cyan; }
FLinearColor FHoloUIStyle::Selection() { return IsHighContrast() ? FLinearColor(0.0f, 0.3f, 0.8f) : FLinearColor(FColor(0x1E, 0x4E, 0x5C)); }
FLinearColor FHoloUIStyle::Border() { return IsHighContrast() ? FLinearColor::White : FLinearColor(FColor(0x2A, 0x38, 0x46)); }

FLinearColor FHoloUIStyle::SeverityColor(const FString& Severity)
{
	if (Severity == TEXT("error")) { return IsHighContrast() ? FLinearColor(1.0f, 0.3f, 0.3f) : WarningRed; }
	if (Severity == TEXT("warning")) { return IsHighContrast() ? FLinearColor::Yellow : Amber; }
	return TextDim();
}

FString FHoloUIStyle::SeverityTag(const FString& Severity)
{
	if (Severity == TEXT("error")) { return TEXT("[!] ERROR"); }
	if (Severity == TEXT("warning")) { return TEXT("[~] WARNING"); }
	return TEXT("[i] INFO");
}

FSlateFontInfo FHoloUIStyle::Font(int32 Size, bool bBold)
{
	return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
}

FSlateFontInfo FHoloUIStyle::Mono(int32 Size)
{
	return FCoreStyle::GetDefaultFontStyle("Mono", Size);
}

const FSlateBrush* FHoloUIStyle::White()
{
	static const FSlateColorBrush Brush(FLinearColor::White);
	return &Brush;
}
