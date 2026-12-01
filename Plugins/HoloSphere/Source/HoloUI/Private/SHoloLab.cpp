#include "SHoloLab.h"

#include "HoloUIStyle.h"
#include "HoloWidgets.h"
#include "SHoloDesktopShell.h"
#include "SHoloLayoutView.h"
#include "SHoloPanels.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

const TCHAR* GetStationName(EHoloStation S)
{
	switch (S)
	{
	case EHoloStation::Vestibule: return TEXT("Arrival and orientation");
	case EHoloStation::Chamber: return TEXT("Central holographic chamber");
	case EHoloStation::Bench: return TEXT("Optical engineering bench");
	case EHoloStation::WaveStation: return TEXT("Wave-optics research station");
	case EHoloStation::CghStudio: return TEXT("CGH creation studio");
	case EHoloStation::Analysis: return TEXT("Measurement and analysis station");
	case EHoloStation::Archive: return TEXT("Experiment archive");
	case EHoloStation::Theatre: return TEXT("Presentation theatre");
	}
	return TEXT("Station");
}

const TCHAR* GetStationTask(EHoloStation S)
{
	switch (S)
	{
	case EHoloStation::Vestibule: return TEXT("Project status and how to use the laboratory.");
	case EHoloStation::Chamber: return TEXT("Shows the latest reconstruction. Cinematic view adds illustrative depth slices.");
	case EHoloStation::Bench: return TEXT("The project's optical layout at true scale. Look at a component and press E to select it; [ and ] move it along the bench.");
	case EHoloStation::WaveStation: return TEXT("Results of the latest run: field images, profiles, metrics, validation state.");
	case EHoloStation::CghStudio: return TEXT("Generate and inspect computer-generated holograms.");
	case EHoloStation::Analysis: return TEXT("Parameter sweeps and comparison with analytical references.");
	case EHoloStation::Archive: return TEXT("Experiment history, comparison and report export.");
	case EHoloStation::Theatre: return TEXT("Guided demonstration with captions. Press P to start or stop.");
	}
	return TEXT("");
}

TSharedRef<SWidget> MakeStationWidget(EHoloStation Station, FHoloUIContextRef Context, bool bFullInteractive)
{
	TSharedPtr<FHoloUIContext> C = Context;
	TSharedRef<SWidget> Body = SNullWidget::NullWidget;
	switch (Station)
	{
	case EHoloStation::Vestibule:
	case EHoloStation::Theatre:
	{
		const bool bTheatre = Station == EHoloStation::Theatre;
		Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[HoloUI::Label(FText::FromString(bTheatre ? TEXT("Presentation theatre") : TEXT("Welcome to the HOLOSPHERE research laboratory")), false, 22, true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 10)[HoloUI::Label(TAttribute<FText>::CreateLambda([C]()
			{
				const FHoloProject& P = C->Project->GetProject();
				const TSharedPtr<const FHoloRunResult> R = C->Experiments->GetActiveResult();
				return FText::FromString(FString::Printf(TEXT("Project: %s\n%d components, %d recorded experiments\nLatest result: %s\nView: %s"),
					*P.Name, P.Components.Num(), P.Experiments.Num(), R.IsValid() ? *FString::Printf(TEXT("%s (%s, %s)"), *R->Record.Name, *R->Record.Status, *R->Record.ValidationState) : TEXT("none yet"),
					C->Presentation->Mode == EHoloPresentation::Scientific ? TEXT("scientific (calibrated)") : TEXT("cinematic (illustrative effects; data unchanged)")));
			}), false, 16)]
			+ SVerticalBox::Slot().AutoHeight()[HoloUI::Label(FText::FromString(bTheatre
				? TEXT("Press P to start the guided demonstration: the camera visits each station with captions. Press P again to stop. Reduced-motion settings replace camera moves with cuts.")
				: TEXT("Stations: bench (layout), wave-optics station (results), CGH studio, analysis (sweeps), archive (history), presentation theatre.\nWASD move, mouse look, E use/select, Space teleport, Z/X snap turn, C scientific/cinematic, H help, F2 or Tab: desktop.")), true, 14)];
		break;
	}
	case EHoloStation::Bench:
		Body = bFullInteractive ? StaticCastSharedRef<SWidget>(SNew(SHoloLayoutView, Context)) : StaticCastSharedRef<SWidget>(SNew(SHoloLayoutView, Context));
		break;
	case EHoloStation::WaveStation:
	case EHoloStation::Chamber:
		Body = SNew(SHoloResultsPanel, Context).Compact(!bFullInteractive);
		break;
	case EHoloStation::CghStudio:
		Body = SNew(SHoloStudioPanel, Context);
		break;
	case EHoloStation::Analysis:
		Body = SNew(SHoloResearchPanel, Context);
		break;
	case EHoloStation::Archive:
		Body = SNew(SHoloHistoryPanel, Context);
		break;
	}
	if (bFullInteractive && Station == EHoloStation::Bench)
	{
		Body = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.65f)[Body]
			+ SHorizontalBox::Slot().FillWidth(0.35f).Padding(6, 0, 0, 0)[SNew(SHoloInspector, Context)];
	}
	return HoloUI::Panel(FText::FromString(FString(GetStationName(Station)) + TEXT(" - ") + GetStationTask(Station)), Body);
}

void SHoloLabHud::Construct(const FArguments& InArgs, FHoloUIContextRef InContext)
{
	Ctx = InContext;
	ChildSlot
	[
		SNew(SDPIScaler)
		.DPIScale_Lambda([this]() { const UHoloUserSettings* S = Ctx->GetSettings(); return S ? S->UIScale : 1.0f; })
		[
			SNew(SOverlay)
			// Crosshair
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Visibility_Lambda([this]() { return bOverlay ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
				.Text(FText::FromString(TEXT("+"))).Font(FHoloUIStyle::Font(18)).ColorAndOpacity(FSlateColor(FHoloUIStyle::Cyan))
			]
			// Prompt
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0, 90, 0, 0)
			[
				SNew(SBorder).BorderImage(FHoloUIStyle::White()).BorderBackgroundColor(FLinearColor(0, 0, 0, 0.6f)).Padding(FMargin(10, 4))
				.Visibility_Lambda([this]() { return (!bOverlay && !Prompt.IsEmpty()) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				[SNew(STextBlock).Font(FHoloUIStyle::Font(12)).ColorAndOpacity(FSlateColor(FLinearColor::White)).Text_Lambda([this]() { return FText::FromString(Prompt); })]
			]
			// Mode banner
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(16)
			[
				SNew(SBorder).BorderImage(FHoloUIStyle::White()).BorderBackgroundColor(FLinearColor(0, 0, 0, 0.55f)).Padding(FMargin(10, 6))
				[
					SNew(STextBlock).Font(FHoloUIStyle::Font(11)).ColorAndOpacity(FSlateColor(FLinearColor::White))
					.Text_Lambda([this]()
					{
						const bool bSci = Ctx->Presentation->Mode == EHoloPresentation::Scientific;
						return FText::FromString(FString::Printf(TEXT("LABORATORY  |  %s  |  %s%s\nH help - F2/Tab desktop - C toggle view"), *Zone,
							bSci ? TEXT("Scientific view") : TEXT("Cinematic view (illustrative; data unchanged)"),
							Ctx->Experiments->IsRunning() ? *FString::Printf(TEXT("  |  running %.0f%%"), Ctx->Experiments->GetProgress() * 100.0) : TEXT("")));
					})
				]
			]
			// Help
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(16)
			[
				SNew(SBox).WidthOverride(460.0f).Visibility_Lambda([this]() { return bHelp && !bOverlay ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				[
					HoloUI::Panel(FText::FromString(TEXT("Laboratory controls")), HoloUI::Label(FText::FromString(
						TEXT("W A S D - move (smooth locomotion)\nMouse - look\nSpace - teleport to the floor point you look at (teleport mode)\nZ / X - snap turn left / right (snap turning)\n"
							 "E - use the station you look at, or select a bench component\n[ / ] - move the selected component along the bench (layout snap step)\n"
							 "C - scientific / cinematic view\nP - guided demonstration (presentation theatre)\nF2 or Tab - return to the desktop\nEsc - close an opened station panel\n\n"
							 "Comfort options (Settings): teleport locomotion, snap turning, speed, field of view, reduced motion, captions.")), false, 11))
				]
			]
			// Station overlay
			+ SOverlay::Slot().Padding(60)[SAssignNew(OverlayBox, SBox).Visibility_Lambda([this]() { return bOverlay ? EVisibility::Visible : EVisibility::Collapsed; })]
			// Captions
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0, 0, 0, 40)[SHoloDesktopShell::MakeCaptionOverlay(Captions, Ctx)]
		]
	];
}

void SHoloLabHud::ShowCaption(const FString& Text)
{
	Captions->Add({ FPlatformTime::Seconds(), Text });
	if (Captions->Num() > 3) { Captions->RemoveAt(0); }
}

void SHoloLabHud::OpenStationOverlay(EHoloStation Station)
{
	OverlayBox->SetContent(MakeStationWidget(Station, Ctx.ToSharedRef(), true));
	bOverlay = true;
}

void SHoloLabHud::CloseStationOverlay()
{
	bOverlay = false;
	OverlayBox->SetContent(SNullWidget::NullWidget);
}
