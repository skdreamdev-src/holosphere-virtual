#include "HoloWidgets.h"

#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "HoloPaint.h"
#include "HoloUIStyle.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#include <cmath>

// --- FHoloUILog / context ------------------------------------------------------------------------------------------

void FHoloUILog::Add(const FString& Severity, const FString& Text)
{
	Lines.Add({ FDateTime::Now(), Severity, Text });
	if (Lines.Num() > 2000)
	{
		Lines.RemoveAt(0, Lines.Num() - 2000);
	}
	OnChanged.Broadcast();
}

void FHoloUILog::AddReport(const holo::ValidationReport& Report, const FString& Context)
{
	for (const holo::ESeverity S : { holo::ESeverity::Error, holo::ESeverity::Warning, holo::ESeverity::Info })
	{
		for (const holo::Diagnostic& D : Report.Items)
		{
			if (D.Severity == S)
			{
				Add(UTF8_TO_TCHAR(holo::ToString(D.Severity)), FString::Printf(TEXT("%s: %s (%s)"), *Context, UTF8_TO_TCHAR(D.Message.c_str()), UTF8_TO_TCHAR(D.Code.c_str())));
			}
		}
	}
}

holo::viz::EColormap FHoloUIContext::GetColormap() const
{
	const UHoloUserSettings* S = GetSettings();
	if (!S) { return holo::viz::EColormap::Viridis; }
	switch (S->ColorMap)
	{
	case EHoloColorMap::Cividis: return holo::viz::EColormap::Cividis;
	case EHoloColorMap::Grayscale: return holo::viz::EColormap::Grayscale;
	case EHoloColorMap::Inferno: return holo::viz::EColormap::Inferno;
	default: return holo::viz::EColormap::Viridis;
	}
}

// --- builders --------------------------------------------------------------------------------------------------

namespace HoloUI
{
	TSharedRef<SWidget> Panel(const FText& Title, TSharedRef<SWidget> Content)
	{
		return SNew(SBorder)
			.BorderImage(FHoloUIStyle::White())
			.BorderBackgroundColor_Lambda([]() { return FHoloUIStyle::Panel(); })
			.Padding(0)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBorder)
					.BorderImage(FHoloUIStyle::White())
					.BorderBackgroundColor_Lambda([]() { return FHoloUIStyle::PanelHeader(); })
					.Padding(FMargin(8, 4))
					[
						SNew(STextBlock).Text(Title).Font(FHoloUIStyle::Font(10, true)).ColorAndOpacity_Lambda([]() { return FSlateColor(FHoloUIStyle::Accent()); })
					]
				]
				+ SVerticalBox::Slot().FillHeight(1.0f).Padding(6)
				[
					Content
				]
			];
	}

	TSharedRef<SWidget> Label(TAttribute<FText> Text, bool bDim, int32 Size, bool bBold)
	{
		return SNew(STextBlock)
			.Text(Text)
			.AutoWrapText(true)
			.Font(FHoloUIStyle::Font(Size, bBold))
			.ColorAndOpacity_Lambda([bDim]() { return FSlateColor(bDim ? FHoloUIStyle::TextDim() : FHoloUIStyle::Text()); });
	}

	TSharedRef<SWidget> Label(const FText& Text, bool bDim, int32 Size, bool bBold)
	{
		return Label(TAttribute<FText>(Text), bDim, Size, bBold);
	}

	TSharedRef<SWidget> Button(const FText& Text, const FText& Tooltip, TFunction<void()> OnClick, TAttribute<bool> bEnabled)
	{
		return SNew(SButton)
			.ToolTipText(Tooltip)
			.IsEnabled(bEnabled)
			.ContentPadding(FMargin(8, 3))
			.OnClicked_Lambda([OnClick]() { if (OnClick) { OnClick(); } return FReply::Handled(); })
			[
				SNew(STextBlock).Text(Text).Font(FHoloUIStyle::Font(10))
			];
	}

	TSharedRef<SWidget> DiagnosticList(const TArray<FHoloDiagnosticRecord>& Items)
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		if (Items.Num() == 0)
		{
			Box->AddSlot().AutoHeight()[Label(FText::FromString(TEXT("No diagnostics.")), true)];
		}
		for (const FHoloDiagnosticRecord& D : Items)
		{
			const FLinearColor C = FHoloUIStyle::SeverityColor(D.Severity);
			Box->AddSlot().AutoHeight().Padding(0, 2)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Font(FHoloUIStyle::Font(9))
				.ColorAndOpacity(FSlateColor(C))
				.Text(FText::FromString(FString::Printf(TEXT("%s  %s\n      (%s)"), *FHoloUIStyle::SeverityTag(D.Severity), *D.Message, *D.Code)))
			];
		}
		return Box;
	}

	TSharedRef<SWidget> MetricTable(const TArray<FHoloMetricRecord>& Metrics)
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		for (const FHoloMetricRecord& M : Metrics)
		{
			const FString Value = M.bDefined ? FString::Printf(TEXT("%.6g %s"), M.Value, *M.Unit) : TEXT("undefined");
			Box->AddSlot().AutoHeight().Padding(0, 1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.5f)[Label(FText::FromString(M.Name), true, 9)]
				+ SHorizontalBox::Slot().FillWidth(0.5f)[Label(FText::FromString(M.Note.IsEmpty() ? Value : Value + TEXT("  (") + M.Note + TEXT(")")), false, 9)]
			];
		}
		return Box;
	}

	TSharedRef<SWidget> BulletList(const FText& Title, const TArray<FString>& Items)
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		Box->AddSlot().AutoHeight().Padding(0, 4, 0, 2)[Label(Title, false, 10, true)];
		for (const FString& I : Items)
		{
			Box->AddSlot().AutoHeight().Padding(8, 1, 0, 1)[Label(FText::FromString(TEXT("- ") + I), true, 9)];
		}
		return Box;
	}

	FText Num(double V, int32 Digits)
	{
		return FText::FromString(FString::Printf(TEXT("%.*g"), Digits, V));
	}
}

// --- SHoloPlot ----------------------------------------------------------------------------------------------------

void SHoloPlot::Construct(const FArguments& InArgs)
{
	Title = InArgs._Title;
	Height = InArgs._Height;
}

FLinearColor SHoloPlot::SeriesColor(int32 Index)
{
	static const FColor Colors[] = { FColor(0x56, 0xB4, 0xE9), FColor(0xE6, 0x9F, 0x00), FColor(0x00, 0x9E, 0x73), FColor(0xF0, 0xE4, 0x42),
		FColor(0xD5, 0x5E, 0x00), FColor(0xCC, 0x79, 0xA7), FColor(0x00, 0x72, 0xB2) };
	return FLinearColor(Colors[Index % UE_ARRAY_COUNT(Colors)]);
}

int32 SHoloPlot::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	using namespace HoloPaint;
	const FVector2f Size = FVector2f(G.GetLocalSize());
	Box(Out, Layer, G, FVector2f(0, 0), Size, FHoloUIStyle::Panel());
	const float L = 64.0f, R = 12.0f, T = 22.0f, B = 38.0f;
	const FVector2f P0(L, T), P1(Size.X - R, Size.Y - B);
	Text(Out, Layer + 2, G, FVector2f(L, 3), Title.ToString(), FHoloUIStyle::Font(9, true), FHoloUIStyle::Text());
	if (Series.Num() == 0 || P1.X <= P0.X + 10 || P1.Y <= P0.Y + 10)
	{
		Text(Out, Layer + 2, G, FVector2f(L, T + 10), TEXT("No data."), FHoloUIStyle::Font(9), FHoloUIStyle::TextDim());
		return Layer + 3;
	}
	double XMin = TNumericLimits<double>::Max(), XMax = -XMin, YMin = XMin, YMax = -XMin;
	const bool bLog = Series[0].bLogY;
	for (const FHoloPlotSeries& S : Series)
	{
		for (int32 I = 0; I < FMath::Min(S.X.Num(), S.Y.Num()); ++I)
		{
			const double Y = bLog ? (S.Y[I] > 0 ? std::log10(S.Y[I]) : NAN) : S.Y[I];
			if (!std::isfinite(S.X[I]) || !std::isfinite(Y)) { continue; }
			XMin = FMath::Min(XMin, S.X[I]); XMax = FMath::Max(XMax, S.X[I]);
			YMin = FMath::Min(YMin, Y); YMax = FMath::Max(YMax, Y);
		}
	}
	if (!(XMin <= XMax) || !(YMin <= YMax))
	{
		Text(Out, Layer + 2, G, FVector2f(L, T + 10), TEXT("No finite data."), FHoloUIStyle::Font(9), FHoloUIStyle::TextDim());
		return Layer + 3;
	}
	if (XMax == XMin) { XMax += 1; XMin -= 1; }
	if (YMax == YMin) { YMax += std::fabs(YMax) * 0.1 + 1e-12; YMin -= std::fabs(YMin) * 0.1 + 1e-12; }
	const double YPad = (YMax - YMin) * 0.05;
	YMin -= YPad; YMax += YPad;
	auto MapX = [&](double X) { return P0.X + static_cast<float>((X - XMin) / (XMax - XMin)) * (P1.X - P0.X); };
	auto MapY = [&](double Y) { return P1.Y - static_cast<float>((Y - YMin) / (YMax - YMin)) * (P1.Y - P0.Y); };
	// Grid and ticks.
	const FLinearColor GridColor = FHoloUIStyle::Border();
	const FSlateFontInfo TickFont = FHoloUIStyle::Font(8);
	const std::string XUnit = TCHAR_TO_UTF8(*Series[0].XUnit);
	for (const double X : holo::viz::NiceTicks(XMin, XMax, 6))
	{
		const float Px = MapX(X);
		Line(Out, Layer + 1, G, { FVector2f(Px, P0.Y), FVector2f(Px, P1.Y) }, GridColor, 1.0f);
		const FString Lbl = XUnit.empty() ? FString::Printf(TEXT("%.4g"), X) : UTF8_TO_TCHAR(holo::viz::FormatSI(X, XUnit.c_str()).c_str());
		Text(Out, Layer + 2, G, FVector2f(Px - 20, P1.Y + 3), Lbl, TickFont, FHoloUIStyle::TextDim());
	}
	for (const double Y : holo::viz::NiceTicks(YMin, YMax, 5))
	{
		const float Py = MapY(Y);
		Line(Out, Layer + 1, G, { FVector2f(P0.X, Py), FVector2f(P1.X, Py) }, GridColor, 1.0f);
		const FString Lbl = bLog ? FString::Printf(TEXT("1e%.2g"), Y) : FString::Printf(TEXT("%.4g"), Y);
		Text(Out, Layer + 2, G, FVector2f(4, Py - 7), Lbl, TickFont, FHoloUIStyle::TextDim());
	}
	Line(Out, Layer + 2, G, { P0, FVector2f(P0.X, P1.Y), P1 }, FHoloUIStyle::TextDim(), 1.0f);
	const FHoloPlotSeries& S0 = Series[0];
	const FString XLabel = S0.XLabel + (S0.XUnit.IsEmpty() ? FString() : FString::Printf(TEXT(" [%s]"), *S0.XUnit));
	const FString YLabel = S0.YLabel + (S0.YUnit.IsEmpty() ? FString() : FString::Printf(TEXT(" [%s]"), *S0.YUnit)) + (bLog ? TEXT(" (log10)") : TEXT(""));
	Text(Out, Layer + 2, G, FVector2f((P0.X + P1.X) * 0.5f - 40, Size.Y - 16), XLabel, TickFont, FHoloUIStyle::Text());
	Text(Out, Layer + 2, G, FVector2f(L + 4, T - 2 + 10), YLabel, TickFont, FHoloUIStyle::Text());
	// Series.
	float LegendX = P1.X - 180;
	float LegendY = T + 2;
	for (int32 Si = 0; Si < Series.Num(); ++Si)
	{
		const FHoloPlotSeries& S = Series[Si];
		const FLinearColor C = S.bReference ? FHoloUIStyle::Text() : SeriesColor(Si);
		TArray<FVector2f> Pts;
		for (int32 I = 0; I < FMath::Min(S.X.Num(), S.Y.Num()); ++I)
		{
			const double Y = bLog ? (S.Y[I] > 0 ? std::log10(S.Y[I]) : NAN) : S.Y[I];
			if (!std::isfinite(S.X[I]) || !std::isfinite(Y)) { continue; }
			Pts.Add(FVector2f(MapX(S.X[I]), MapY(Y)));
		}
		if (S.bReference)
		{
			for (int32 I = 0; I + 1 < Pts.Num(); I += 2) { Line(Out, Layer + 3, G, { Pts[I], Pts[I + 1] }, C, 1.5f); }
		}
		else if (Pts.Num() == 1)
		{
			Box(Out, Layer + 3, G, Pts[0] - FVector2f(2, 2), FVector2f(5, 5), C);
		}
		else
		{
			Line(Out, Layer + 3, G, Pts, C, 1.5f);
		}
		// Legend entry with line style sample.
		if (S.bReference) { Line(Out, Layer + 3, G, { FVector2f(LegendX, LegendY + 7), FVector2f(LegendX + 6, LegendY + 7) }, C, 1.5f); Line(Out, Layer + 3, G, { FVector2f(LegendX + 10, LegendY + 7), FVector2f(LegendX + 16, LegendY + 7) }, C, 1.5f); }
		else { Line(Out, Layer + 3, G, { FVector2f(LegendX, LegendY + 7), FVector2f(LegendX + 16, LegendY + 7) }, C, 2.0f); }
		Text(Out, Layer + 3, G, FVector2f(LegendX + 20, LegendY), S.Name + (S.bReference ? TEXT(" (reference, dashed)") : TEXT("")), TickFont, FHoloUIStyle::Text());
		LegendY += 14;
	}
	return Layer + 4;
}

// --- SHoloColorbar ------------------------------------------------------------------------------------------------

void SHoloColorbar::Set(holo::viz::EColormap InMap, holo::viz::EScale InScale, const holo::viz::ValueRange& InRange, const FString& InUnit, bool bInPhase)
{
	Map = InMap; Scale = InScale; Range = InRange; Unit = InUnit; bPhase = bInPhase;
	Invalidate(EInvalidateWidgetReason::Paint);
}

int32 SHoloColorbar::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Cull, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	using namespace HoloPaint;
	const FVector2f Size = FVector2f(G.GetLocalSize());
	const int32 Steps = 64;
	const float W = (Size.X - 16) / Steps;
	for (int32 I = 0; I < Steps; ++I)
	{
		const holo::viz::Rgb8 C = holo::viz::Sample(Map, (I + 0.5) / Steps);
		Box(Out, Layer, G, FVector2f(8 + I * W, 2), FVector2f(W + 0.5f, 14), FLinearColor(FColor(C.R, C.G, C.B)));
	}
	if (!Range.bValid)
	{
		Text(Out, Layer + 1, G, FVector2f(8, 20), TEXT("no valid samples"), FHoloUIStyle::Font(8), FHoloUIStyle::TextDim());
		return Layer + 2;
	}
	const bool bLog = Scale == holo::viz::EScale::Log10;
	const double Lo = bLog ? std::log10(Range.Min) : Range.Min, Hi = bLog ? std::log10(Range.Max) : Range.Max;
	const FString Suffix = Unit.IsEmpty() ? FString() : TEXT(" ") + Unit;
	auto Fmt = [&](double V) { return bLog ? FString::Printf(TEXT("%.3g"), std::pow(10.0, V)) : FString::Printf(TEXT("%.3g"), V); };
	Text(Out, Layer + 1, G, FVector2f(4, 20), Fmt(Lo), FHoloUIStyle::Font(8), FHoloUIStyle::Text());
	Text(Out, Layer + 1, G, FVector2f(Size.X * 0.5f - 20, 20), (bPhase ? TEXT("phase (cyclic, wraps at ±π)") : (bLog ? TEXT("log scale") : TEXT("linear"))) + FString(), FHoloUIStyle::Font(8), FHoloUIStyle::TextDim());
	Text(Out, Layer + 1, G, FVector2f(Size.X - 60, 20), Fmt(Hi) + Suffix, FHoloUIStyle::Font(8), FHoloUIStyle::Text());
	return Layer + 2;
}

// --- SHoloImageView -----------------------------------------------------------------------------------------------

void SHoloImageView::Construct(const FArguments& InArgs)
{
	MaxDisplaySize = InArgs._MaxDisplaySize;
	ImageSize = InArgs._ImageSize;
	Keeper = MakeShared<FHoloTextureKeeper>();
	Brush.DrawAs = ESlateBrushDrawType::Image;
	Brush.ImageSize = FVector2D(ImageSize, ImageSize);
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[SAssignNew(TitleText, STextBlock).Font(FHoloUIStyle::Font(9, true)).ColorAndOpacity_Lambda([]() { return FSlateColor(FHoloUIStyle::Text()); })]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
		[
			SNew(SBox).WidthOverride(ImageSize).HeightOverride(ImageSize)
			[
				SNew(SBorder).BorderImage(FHoloUIStyle::White()).BorderBackgroundColor_Lambda([]() { return FHoloUIStyle::Border(); }).Padding(1)
				[
					SAssignNew(Image, SImage).Image(&Brush)
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()[SAssignNew(Colorbar, SHoloColorbar)]
		+ SVerticalBox::Slot().AutoHeight()[SAssignNew(InfoText, STextBlock).AutoWrapText(true).Font(FHoloUIStyle::Font(8)).ColorAndOpacity_Lambda([]() { return FSlateColor(FHoloUIStyle::TextDim()); })]
	];
	Clear();
}

void SHoloImageView::Clear()
{
	Keeper->Texture = nullptr;
	Brush.SetResourceObject(nullptr);
	Brush.TintColor = FSlateColor(FLinearColor(0, 0, 0, 0));
	TitleText->SetText(FText::FromString(TEXT("No result to display. Run a simulation.")));
	InfoText->SetText(FText::GetEmpty());
}

void SHoloImageView::SetProduct(const FHoloImageProduct* Product, holo::viz::EColormap Map, holo::viz::EScale Scale)
{
	if (!Product || !Product->IsValid())
	{
		Clear();
		return;
	}
	const FHoloImageRender R = FHoloTextureUtil::Render(*Product, Map, Scale, MaxDisplaySize);
	Keeper->Texture = R.Texture;
	Brush.SetResourceObject(R.Texture);
	Brush.ImageSize = FVector2D(ImageSize, ImageSize * (Product->ExtentYM() > 0 && Product->ExtentXM() > 0 ? Product->ExtentYM() / Product->ExtentXM() : 1.0));
	Brush.TintColor = FSlateColor(FLinearColor::White);
	TitleText->SetText(FText::FromString(Product->Title));
	Colorbar->Set(R.Colormap, R.Scale, R.Range, Product->ValueUnit, Product->bIsPhase);
	const std::string Wx = holo::viz::FormatSI(Product->ExtentXM(), "m");
	const std::string Wy = holo::viz::FormatSI(Product->ExtentYM(), "m");
	const std::string Px = holo::viz::FormatSI(Product->PitchXM, "m");
	FString Info = FString::Printf(TEXT("%d x %d samples, pitch %s, extent %s x %s (centred). +x right, +y up, viewed along the beam."),
		Product->Width, Product->Height, UTF8_TO_TCHAR(Px.c_str()), UTF8_TO_TCHAR(Wx.c_str()), UTF8_TO_TCHAR(Wy.c_str()));
	if (R.Range.NonFinite > 0) { Info += FString::Printf(TEXT(" %llu invalid samples shown in magenta."), static_cast<unsigned long long>(R.Range.NonFinite)); }
	if (R.Range.NonPositive > 0) { Info += FString::Printf(TEXT(" %llu non-positive samples excluded by the log scale (magenta)."), static_cast<unsigned long long>(R.Range.NonPositive)); }
	if (!R.DisplayNote.IsEmpty()) { Info += TEXT(" ") + R.DisplayNote + TEXT("."); }
	InfoText->SetText(FText::FromString(Info));
}
