// Application panels: history + comparison + report export, console, asset provenance, settings.
#include "SHoloPanels.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HoloAssetRegistry.h"
#include "HoloExperimentRunner.h"
#include "HoloUIStyle.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace HoloAppPanelsDetail
{
	static FText T(const FString& S) { return FText::FromString(S); }

	static FString ReportsDir(const FHoloProject& P)
	{
		const FString Safe = FPaths::MakeValidFileName(P.Name.IsEmpty() ? FString(TEXT("project")) : P.Name, TEXT('_'));
		return FPaths::Combine(FPlatformProcess::UserDir(), TEXT("HOLOSPHERE VIRTUAL"), TEXT("Reports"), Safe + FDateTime::Now().ToString(TEXT("_%Y%m%d_%H%M%S")));
	}
}

// --- history ------------------------------------------------------------------------------------------------------

void SHoloHistoryPanel::Construct(const FArguments& InArgs, FHoloUIContextRef InContext)
{
	using namespace HoloAppPanelsDetail;
	BindRefresh(InContext, true, false, true);
	TSharedPtr<FHoloUIContext> C = Ctx;
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot().Padding(2)[HoloUI::Label(T(TEXT("Experiment history (newest first). Select a run to inspect; set A and B to compare.")), true, 9)]
			+ SWrapBox::Slot().Padding(2)[HoloUI::Button(T(TEXT("Export report")), T(TEXT("Write report.md, metrics.csv and records.json for all runs to Documents/HOLOSPHERE VIRTUAL/Reports")), [C]()
			{
				const FHoloProject& P = C->Project->GetProject();
				const FString Dir = ReportsDir(P);
				holo::ValidationReport R;
				if (FHoloReportExporter::ExportAll(P, P.Experiments, Dir, R))
				{
					if (C->Log.IsValid()) { C->Log->Add(TEXT("info"), FString::Printf(TEXT("Report exported to %s"), *Dir)); }
					C->Cue(TEXT("HV_AUD_EQ_DataExport"));
					if (C->ShowCaption) { C->ShowCaption(TEXT("[Export complete]")); }
				}
				else if (C->Log.IsValid()) { C->Log->AddReport(R, TEXT("Export")); }
			}, TAttribute<bool>::CreateLambda([C]() { return C->Project->GetProject().Experiments.Num() > 0; }))]
		]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(Content, SVerticalBox)]]
	];
	Rebuild();
}

void SHoloHistoryPanel::Rebuild()
{
	using namespace HoloAppPanelsDetail;
	if (!Content.IsValid()) { return; }
	Content->ClearChildren();
	const TArray<FHoloExperimentRecord>& Records = Ctx->Project->GetProject().Experiments;
	if (Records.Num() == 0)
	{
		Content->AddSlot().AutoHeight()[HoloUI::Label(T(TEXT("No experiments recorded in this project yet.")), true, 9)];
		return;
	}
	for (int32 I = Records.Num() - 1; I >= 0; --I)
	{
		const FHoloExperimentRecord& E = Records[I];
		const FGuid Id = E.Id;
		const bool bSel = Id == Selected;
		const FString Tags = FString::Printf(TEXT("%s%s"), Id == CompareA ? TEXT(" [A]") : TEXT(""), Id == CompareB ? TEXT(" [B]") : TEXT(""));
		Content->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SBorder).BorderImage(FHoloUIStyle::White()).BorderBackgroundColor(bSel ? FHoloUIStyle::Selection() : FLinearColor::Transparent).Padding(2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.0f)
				[
					SNew(SButton).ButtonColorAndOpacity(FLinearColor::Transparent)
					.OnClicked_Lambda([this, Id]() { Selected = Id; Ctx->Experiments->SetActiveResult(Id); Rebuild(); return FReply::Handled(); })
					[
						SNew(STextBlock).Font(FHoloUIStyle::Font(9, bSel)).ColorAndOpacity(FSlateColor(E.Status == TEXT("completed") ? FHoloUIStyle::Text() : FHoloUIStyle::SeverityColor(TEXT("warning"))))
						.Text(T(FString::Printf(TEXT("%s%s  |  %s  |  %s / %s  |  %.2f s  |  %s"), *E.Name, *Tags, *E.SolverId, *E.Status, *E.ValidationState, E.DurationSeconds, *E.StartedUtc.ToString(TEXT("%Y-%m-%d %H:%M:%S")))))
					]
				]
				+ SHorizontalBox::Slot().AutoWidth()[HoloUI::Button(T(TEXT("A")), T(TEXT("Use as comparison baseline A")), [this, Id]() { CompareA = Id; Rebuild(); })]
				+ SHorizontalBox::Slot().AutoWidth()[HoloUI::Button(T(TEXT("B")), T(TEXT("Compare against B")), [this, Id]() { CompareB = Id; Rebuild(); })]
			]
		];
	}
	if (const FHoloExperimentRecord* S = Ctx->Project->FindExperiment(Selected))
	{
		const bool bInSession = Ctx->Experiments->FindResult(Selected).IsValid();
		Content->AddSlot().AutoHeight().Padding(0, 8, 0, 2)[HoloUI::Label(T(FString::Printf(TEXT("Details: %s"), *S->Name)), false, 10, true)];
		Content->AddSlot().AutoHeight()[HoloUI::Label(T(FString::Printf(TEXT("Run %s, solver %s %s, %s, seed %lld\nInput hash %s\nOutput hash %s\n%s\n%s"),
			*S->Id.ToString(EGuidFormats::DigitsWithHyphensLower), *S->SolverId, *S->SolverVersion, *S->Precision, S->Seed, *S->InputHash, *S->OutputHash, *S->Environment,
			bInSession ? TEXT("Images and plots are shown in the Results tab.") : TEXT("Images from earlier sessions are not stored; re-run with the recorded settings to reproduce them."))), true, 8)];
		Content->AddSlot().AutoHeight()[HoloUI::MetricTable(S->Metrics)];
		Content->AddSlot().AutoHeight()[HoloUI::DiagnosticList(S->Diagnostics)];
	}
	const FHoloExperimentRecord* A = Ctx->Project->FindExperiment(CompareA);
	const FHoloExperimentRecord* B = Ctx->Project->FindExperiment(CompareB);
	if (A && B)
	{
		const FHoloRunComparison Cmp = FHoloRunComparison::Compare(*A, *B);
		Content->AddSlot().AutoHeight().Padding(0, 8, 0, 2)[HoloUI::Label(T(TEXT("Comparison A vs B")), false, 10, true)];
		Content->AddSlot().AutoHeight()[HoloUI::Label(T(Cmp.Summary), true, 9)];
		for (const FHoloRunComparison::FRow& Row : Cmp.Rows)
		{
			const FString Va = Row.bDefinedA ? FString::Printf(TEXT("%.6g"), Row.A) : TEXT("undefined");
			const FString Vb = Row.bDefinedB ? FString::Printf(TEXT("%.6g"), Row.B) : TEXT("undefined");
			const FString Rel = FMath::IsFinite(Row.RelativeDifference) ? FString::Printf(TEXT("%.3g%%"), Row.RelativeDifference * 100.0) : TEXT("n/a");
			Content->AddSlot().AutoHeight()[HoloUI::Label(T(FString::Printf(TEXT("%s: A %s, B %s %s (relative difference %s)"), *Row.Metric, *Va, *Vb, *Row.Unit, *Rel)), false, 8)];
		}
	}
}

// --- console ------------------------------------------------------------------------------------------------------

void SHoloConsolePanel::Construct(const FArguments& InArgs, FHoloUIContextRef InContext)
{
	Ctx = InContext;
	Ctx->Log->OnChanged.AddSP(this, &SHoloConsolePanel::HandleSimple);
	ChildSlot[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(Content, SVerticalBox)]];
	Rebuild();
}

void SHoloConsolePanel::Rebuild()
{
	using namespace HoloAppPanelsDetail;
	if (!Content.IsValid()) { return; }
	Content->ClearChildren();
	const TArray<FHoloUILog::FLine>& Lines = Ctx->Log->Lines;
	const int32 First = FMath::Max(0, Lines.Num() - 200);
	for (int32 I = Lines.Num() - 1; I >= First; --I)
	{
		const FHoloUILog::FLine& L = Lines[I];
		Content->AddSlot().AutoHeight()
		[
			SNew(STextBlock).AutoWrapText(true).Font(FHoloUIStyle::Mono(8)).ColorAndOpacity(FSlateColor(FHoloUIStyle::SeverityColor(L.Severity)))
			.Text(T(FString::Printf(TEXT("%s %s %s"), *L.Time.ToString(TEXT("%H:%M:%S")), *FHoloUIStyle::SeverityTag(L.Severity), *L.Text)))
		];
	}
	if (Lines.Num() == 0) { Content->AddSlot().AutoHeight()[HoloUI::Label(T(TEXT("Messages, warnings and errors appear here.")), true, 9)]; }
}

// --- assets -------------------------------------------------------------------------------------------------------

void SHoloAssetsPanel::Construct(const FArguments& InArgs, FHoloUIContextRef InContext)
{
	using namespace HoloAppPanelsDetail;
	Ctx = InContext;
	TSharedPtr<FHoloUIContext> C = Ctx;
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot().Padding(2)[HoloUI::Label(T(TEXT("Bundled assets and their provenance (licence policy: original, CC0 or CC-BY only).")), true, 9)]
			+ SWrapBox::Slot().Padding(2)[HoloUI::Button(T(TEXT("Write ThirdPartyNotices.md")), T(TEXT("Generate the notices file in Documents/HOLOSPHERE VIRTUAL")), [C]()
			{
				const FString Path = FPaths::Combine(FPlatformProcess::UserDir(), TEXT("HOLOSPHERE VIRTUAL"), TEXT("ThirdPartyNotices.md"));
				IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
				const bool bOk = FFileHelper::SaveStringToFile(FHoloAssetRegistry::Get().BuildThirdPartyNotices(), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
				if (C->Log.IsValid()) { C->Log->Add(bOk ? TEXT("info") : TEXT("error"), bOk ? TEXT("Wrote ") + Path : TEXT("Could not write ") + Path); }
			})]
		]
		+ SVerticalBox::Slot().FillHeight(1.0f)[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(Content, SVerticalBox)]]
	];
	Rebuild();
}

void SHoloAssetsPanel::Rebuild()
{
	using namespace HoloAppPanelsDetail;
	if (!Content.IsValid()) { return; }
	Content->ClearChildren();
	const TArray<FHoloAssetRecord>& Records = FHoloAssetRegistry::Get().GetRecords();
	if (Records.Num() == 0) { Content->AddSlot().AutoHeight()[HoloUI::Label(T(TEXT("No asset registry found (Resources/Data/asset_registry.json).")), true, 9)]; }
	for (const FHoloAssetRecord& A : Records)
	{
		holo::ValidationReport R;
		FHoloAssetRegistry::ValidateRecord(A, R);
		Content->AddSlot().AutoHeight().Padding(0, 1)
		[
			HoloUI::Label(T(FString::Printf(TEXT("%s  %s  [%s, %s]  %s  licence %s%s"), R.Ok() ? TEXT("[ok]") : TEXT("[!] POLICY"), *A.AssetId, *A.AssetType, *A.SourceType, *A.Name, *A.LicenseId,
				A.Caption.IsEmpty() ? TEXT("") : *FString::Printf(TEXT("  caption: %s"), *A.Caption))), !R.Ok(), 8)
		];
	}
}

// --- settings -----------------------------------------------------------------------------------------------------

void SHoloSettingsPanel::Construct(const FArguments& InArgs, FHoloUIContextRef InContext)
{
	Ctx = InContext;
	ChildSlot[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(Content, SVerticalBox)]];
	Rebuild();
}

void SHoloSettingsPanel::Rebuild()
{
	using namespace HoloAppPanelsDetail;
	if (!Content.IsValid()) { return; }
	Content->ClearChildren();
	UHoloUserSettings* S = Ctx->GetSettings();
	if (!S)
	{
		Content->AddSlot().AutoHeight()[HoloUI::Label(T(TEXT("Settings are unavailable outside a running game instance.")), true, 9)];
		return;
	}
	TSharedPtr<FHoloUIContext> C = Ctx;
	TWeakObjectPtr<UHoloUserSettings> WeakS = S;
	auto Check = [C, WeakS](const FString& Label, const FString& Tip, bool UHoloUserSettings::*Member) -> TSharedRef<SWidget>
	{
		return SNew(SCheckBox)
			.ToolTipText(T(Tip))
			.IsChecked_Lambda([WeakS, Member]() { return WeakS.IsValid() && (WeakS.Get()->*Member) ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([C, WeakS, Member](ECheckBoxState St) { if (WeakS.IsValid()) { WeakS.Get()->*Member = St == ECheckBoxState::Checked; C->SaveSettings(); C->Cue(TEXT("HV_AUD_UI_ToggleOn")); } })
			[SNew(STextBlock).Text(T(Label)).Font(FHoloUIStyle::Font(9)).ColorAndOpacity(FSlateColor(FHoloUIStyle::Text()))];
	};
	auto Slider = [C, WeakS](const FString& Label, float Min, float Max, float UHoloUserSettings::*Member, const FString& Unit) -> TSharedRef<SWidget>
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.4f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(FHoloUIStyle::Font(9)).ColorAndOpacity(FSlateColor(FHoloUIStyle::Text()))
				.Text_Lambda([WeakS, Member, Label, Unit]() { return T(FString::Printf(TEXT("%s: %.2f%s"), *Label, WeakS.IsValid() ? WeakS.Get()->*Member : 0.0f, *Unit)); })
			]
			+ SHorizontalBox::Slot().FillWidth(0.6f)
			[
				SNew(SSlider).MinValue(Min).MaxValue(Max)
				.Value_Lambda([WeakS, Member]() { return WeakS.IsValid() ? WeakS.Get()->*Member : 0.0f; })
				.OnValueChanged_Lambda([WeakS, Member](float V) { if (WeakS.IsValid()) { WeakS.Get()->*Member = V; } })
				.OnMouseCaptureEnd_Lambda([C]() { C->SaveSettings(); })
				.OnControllerCaptureEnd_Lambda([C]() { C->SaveSettings(); })
			];
	};
	auto Header = [](const FString& Text) { return HoloUI::Label(T(Text), false, 10, true); };

	Content->AddSlot().AutoHeight().Padding(0, 2)[Header(TEXT("Accessibility"))];
	Content->AddSlot().AutoHeight()[Slider(TEXT("UI scale"), 0.75f, 2.0f, &UHoloUserSettings::UIScale, TEXT("x"))];
	Content->AddSlot().AutoHeight()[Check(TEXT("High-contrast mode"), TEXT("Black background, white text, yellow accents"), &UHoloUserSettings::bHighContrast)];
	Content->AddSlot().AutoHeight()[Check(TEXT("Reduced motion"), TEXT("No pulsing beams or animated transitions"), &UHoloUserSettings::bReducedMotion)];
	Content->AddSlot().AutoHeight()[Check(TEXT("Low effects (recommended on SM5 / integrated GPUs)"), TEXT("Disables cinematic glow and particles"), &UHoloUserSettings::bLowEffects)];
	Content->AddSlot().AutoHeight()[Check(TEXT("Captions for sounds and narration"), TEXT("Every audio cue has a text equivalent"), &UHoloUserSettings::bCaptions)];
	Content->AddSlot().AutoHeight()[Check(TEXT("Bundled narration voice (guided demonstration)"), TEXT("Synthetic voice made with Piper from a CC0 voice model. Your own recordings in Documents/HOLOSPHERE VIRTUAL/Narration always take precedence; captions are always shown"), &UHoloUserSettings::bBundledNarration)];
	TSharedRef<SWrapBox> Maps = SNew(SWrapBox).UseAllottedSize(true);
	Maps->AddSlot().Padding(0, 2, 6, 2)[HoloUI::Label(T(TEXT("Colour map:")), true, 9)];
	for (const TPair<EHoloColorMap, const TCHAR*>& M : TArray<TPair<EHoloColorMap, const TCHAR*>>{ { EHoloColorMap::Viridis, TEXT("Viridis") }, { EHoloColorMap::Cividis, TEXT("Cividis (CVD optimised)") },
		{ EHoloColorMap::Inferno, TEXT("Inferno") }, { EHoloColorMap::Grayscale, TEXT("Grayscale") } })
	{
		const EHoloColorMap Value = M.Key;
		const FString Label = M.Value;
		Maps->AddSlot().Padding(1)[HoloUI::Button(T((S->ColorMap == Value ? TEXT("[x] ") : TEXT("")) + Label), T(TEXT("All maps are perceptually ordered; phase always uses a cyclic map")), [this, C, WeakS, Value]()
		{
			if (WeakS.IsValid()) { WeakS->ColorMap = Value; C->SaveSettings(); Rebuild(); }
		})];
	}
	Content->AddSlot().AutoHeight()[Maps];

	Content->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[Header(TEXT("Audio (scientific work is fully usable muted)"))];
	Content->AddSlot().AutoHeight()[Check(TEXT("Mute all"), TEXT("Master mute"), &UHoloUserSettings::bMuteAll)];
	Content->AddSlot().AutoHeight()[Slider(TEXT("Master"), 0.0f, 1.0f, &UHoloUserSettings::MasterVolume, FString())];
	Content->AddSlot().AutoHeight()[Slider(TEXT("Ambience"), 0.0f, 1.0f, &UHoloUserSettings::AmbienceVolume, FString())];
	Content->AddSlot().AutoHeight()[Slider(TEXT("Equipment"), 0.0f, 1.0f, &UHoloUserSettings::EquipmentVolume, FString())];
	Content->AddSlot().AutoHeight()[Slider(TEXT("Interface"), 0.0f, 1.0f, &UHoloUserSettings::UIVolume, FString())];
	Content->AddSlot().AutoHeight()[Slider(TEXT("Music (0 = off)"), 0.0f, 1.0f, &UHoloUserSettings::MusicVolume, FString())];
	Content->AddSlot().AutoHeight()[Slider(TEXT("Voice / narration"), 0.0f, 1.0f, &UHoloUserSettings::VoiceVolume, FString())];

	Content->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[Header(TEXT("Laboratory comfort and controls"))];
	Content->AddSlot().AutoHeight()
	[
		HoloUI::Button(T(S->Locomotion == EHoloLocomotion::Teleport ? TEXT("Locomotion: TELEPORT (click to use smooth)") : TEXT("Locomotion: SMOOTH (click to use teleport)")),
			T(TEXT("Teleport avoids continuous motion for comfort")), [this, C, WeakS]()
		{
			if (WeakS.IsValid()) { WeakS->Locomotion = WeakS->Locomotion == EHoloLocomotion::Smooth ? EHoloLocomotion::Teleport : EHoloLocomotion::Smooth; C->SaveSettings(); Rebuild(); }
		})
	];
	Content->AddSlot().AutoHeight()[Check(TEXT("Snap turning"), TEXT("Turn in fixed steps instead of smoothly"), &UHoloUserSettings::bSnapTurn)];
	Content->AddSlot().AutoHeight()[Slider(TEXT("Snap angle"), 10.0f, 90.0f, &UHoloUserSettings::SnapTurnDegrees, TEXT(" deg"))];
	Content->AddSlot().AutoHeight()[Slider(TEXT("Walking speed"), 0.5f, 6.0f, &UHoloUserSettings::MoveSpeedMetresPerSecond, TEXT(" m/s"))];
	Content->AddSlot().AutoHeight()[Slider(TEXT("Mouse sensitivity"), 0.1f, 5.0f, &UHoloUserSettings::MouseSensitivity, TEXT("x"))];
	Content->AddSlot().AutoHeight()[Check(TEXT("Invert vertical look"), TEXT("Invert mouse Y in the laboratory"), &UHoloUserSettings::bInvertY)];
	Content->AddSlot().AutoHeight()[Slider(TEXT("Field of view"), 60.0f, 110.0f, &UHoloUserSettings::FieldOfViewDegrees, TEXT(" deg"))];
	Content->AddSlot().AutoHeight()[Slider(TEXT("Layout snap"), 0.0f, 0.05f, &UHoloUserSettings::LayoutSnapMetres, TEXT(" m"))];
	Content->AddSlot().AutoHeight().Padding(0, 6)[HoloUI::Label(T(TEXT("Desktop keys: F2 switches to the laboratory; Ctrl+Z / Ctrl+Y undo / redo; Ctrl+S save; F5 run; Esc cancels a run. Layout view: arrows nudge, R rotates, Delete removes, Tab cycles selection, F fits. Laboratory keys: WASD move, mouse look, E select or use a station, Space teleport (teleport mode), Z / X snap turn, [ and ] move the selected component along the bench, C scientific/cinematic, H help, F2 or Tab back to the desktop.")), true, 8)];

	// Virtual reality (ADR-016): OpenXR headset view of the same laboratory; the comfort settings above apply.
	Content->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[Header(TEXT("Virtual reality (OpenXR headset)"))];
	const bool bInVR = C->IsVRMode && C->IsVRMode();
	FString Why;
	const bool bCanVR = C->CanEnterVR && C->CanEnterVR(Why);
	Content->AddSlot().AutoHeight()[HoloUI::Label(T(bInVR ? FString(TEXT("VR is on. The headset shows the laboratory; this window mirrors it."))
		: bCanVR ? FString(TEXT("A headset is ready.")) : (C->CanEnterVR ? Why : FString(TEXT("VR is available in the application only.")))), true, 8)];
	if (C->SetVRMode && (bInVR || bCanVR))
	{
		Content->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 2)
		[
			HoloUI::Button(T(bInVR ? TEXT("Back to desktop") : TEXT("Enter VR")), T(TEXT("Switch the laboratory view between this screen and the headset")), [this, C, bInVR]()
			{
				FString Error;
				if (!C->SetVRMode(!bInVR, Error) && C->ShowCaption) { C->ShowCaption(Error); }
				Rebuild();
			})
		];
	}
	Content->AddSlot().AutoHeight().Padding(0, 4)[HoloUI::Label(T(TEXT("VR controls: right trigger select / use, right stick click teleport, right stick left/right snap turn, right stick up/down move the selected component along the bench, left stick walk (smooth locomotion), A or X cinematic view, menu guided demonstration, B or Y back. Station panels with full controls are on the desktop. Tested without a headset only (see Limitations).")), true, 8)];
}
