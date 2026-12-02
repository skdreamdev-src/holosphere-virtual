#include "SHoloDesktopShell.h"

#include "HAL/FileManager.h"
#include "HoloProjectSubsystem.h"
#include "HoloTemplates.h"
#include "HoloUIStyle.h"
#include "HoloWidgets.h"
#include "Misc/Paths.h"
#include "SHoloLayoutView.h"
#include "SHoloPanels.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Layout/SWrapBox.h"
#include "HAL/PlatformProcess.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace HoloShellDetail
{
	static FText T(const FString& S) { return FText::FromString(S); }
}

FString SHoloDesktopShell::GetGuideDir()
{
	return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("Documentation"), TEXT("User"), TEXT("Guide")));
}

bool SHoloDesktopShell::OpenGuideFile(const FString& RelativePath, FString& OutError)
{
	const FString Path = FPaths::Combine(GetGuideDir(), RelativePath);
	if (!FPaths::FileExists(Path))
	{
		OutError = FString::Printf(TEXT("%s is missing from the installation; reinstall HOLOSPHERE VIRTUAL."), *Path);
		return false;
	}
	FPlatformProcess::LaunchFileInDefaultExternalApplication(*Path, nullptr, ELaunchVerb::Open, false);
	return true;
}

void SHoloDesktopShell::Construct(const FArguments& InArgs, FHoloUIContextRef InContext)
{
	using namespace HoloShellDetail;
	Ctx = InContext;
	TWeakPtr<SHoloDesktopShell> Weak = SharedThis(this);
	if (!Ctx->ShowCaption)
	{
		Ctx->ShowCaption = [Weak](const FString& Text) { if (TSharedPtr<SHoloDesktopShell> S = Weak.Pin()) { S->ShowCaption(Text); } };
	}
	// Report finished runs in the console and as a caption + cue.
	Ctx->Experiments->OnFinished.AddLambda([Weak](TSharedPtr<const FHoloRunResult> R)
	{
		TSharedPtr<SHoloDesktopShell> S = Weak.Pin();
		if (!S.IsValid() || !R.IsValid()) { return; }
		const FHoloExperimentRecord& E = R->Record;
		const bool bOk = E.Status == TEXT("completed");
		S->Ctx->Log->Add(bOk ? TEXT("info") : TEXT("warning"), FString::Printf(TEXT("Run '%s' %s in %.2f s (validation: %s)."), *E.Name, *E.Status, E.DurationSeconds, *E.ValidationState));
		for (const FHoloDiagnosticRecord& D : E.Diagnostics) { if (D.Severity != TEXT("info")) { S->Ctx->Log->Add(D.Severity, D.Message + TEXT(" (") + D.Code + TEXT(")")); } }
		S->Ctx->Cue(bOk ? TEXT("HV_AUD_EQ_SimComplete") : TEXT("HV_AUD_EQ_Failure"));
		S->ShowCaption(bOk ? TEXT("[Completion chime] Simulation complete") : FString::Printf(TEXT("[Failure tone] Simulation %s - see Diagnostics"), *E.Status));
		if (R->Kind == EHoloRunKind::CghGeneration) { S->CenterTab = 2; }
		else if (R->ChildRecords.Num() > 0 || R->Kind >= EHoloRunKind::FocalStack) { S->CenterTab = 3; }
		else { S->CenterTab = 1; }
	});

	TSharedRef<SHoloLayoutView> Layout = SNew(SHoloLayoutView, InContext);
	const TArray<TSharedRef<SWidget>> CenterPages = {
		Layout,
		SNew(SHoloResultsPanel, InContext),
		SNew(SHoloStudioPanel, InContext),
		SNew(SHoloResearchPanel, InContext) };
	const TArray<TSharedRef<SWidget>> RightPages = {
		SNew(SHoloInspector, InContext),
		SNew(SHoloSimulationPanel, InContext),
		SNew(SHoloDiagnosticsPanel, InContext),
		SNew(SHoloAssumptionsPanel, InContext) };
	const TArray<TSharedRef<SWidget>> BottomPages = {
		SNew(SHoloHistoryPanel, InContext),
		SNew(SHoloConsolePanel, InContext),
		SNew(SHoloAssetsPanel, InContext),
		SNew(SHoloSettingsPanel, InContext) };

	ChildSlot
	[
		SNew(SDPIScaler)
		.DPIScale_Lambda([this]() { const UHoloUserSettings* S = Ctx->GetSettings(); return S ? S->UIScale : 1.0f; })
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SBorder).BorderImage(FHoloUIStyle::White()).BorderBackgroundColor_Lambda([]() { return FHoloUIStyle::Background(); }).Padding(4)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[MakeTopBar()]
					+ SVerticalBox::Slot().FillHeight(1.0f).Padding(0, 4, 0, 0)
					[
						SNew(SSplitter).Orientation(Orient_Vertical)
						+ SSplitter::Slot().Value(0.72f)
						[
							SNew(SSplitter).Orientation(Orient_Horizontal)
							+ SSplitter::Slot().Value(0.2f)[HoloUI::Panel(T(TEXT("Project Explorer & Component Library")), SNew(SHoloProjectExplorer, InContext))]
							+ SSplitter::Slot().Value(0.53f)[MakeTabs({ TEXT("Optical Layout"), TEXT("Results"), TEXT("Hologram Studio"), TEXT("Research") }, &CenterTab, CenterPages)]
							+ SSplitter::Slot().Value(0.27f)[MakeTabs({ TEXT("Inspector"), TEXT("Simulation"), TEXT("Diagnostics"), TEXT("Assumptions") }, &RightTab, RightPages)]
						]
						+ SSplitter::Slot().Value(0.28f)[MakeTabs({ TEXT("History"), TEXT("Console"), TEXT("Assets"), TEXT("Settings") }, &BottomTab, BottomPages)]
					]
				]
			]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[MakeDialog()]
			+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0, 0, 0, 24)[MakeCaptionOverlay(Captions, Ctx)]
		]
	];
	Ctx->Log->Add(TEXT("info"), TEXT("HOLOSPHERE VIRTUAL ready. Start from a template (top bar) or add components from the library. F2 opens the laboratory."));
	// First start: a welcome panel with the video guide, the illustrated guide and a first experiment (not in unattended runs).
	if (UHoloUserSettings* S = Ctx->GetSettings())
	{
		if (!S->bWelcomeShown && !FParse::Param(FCommandLine::Get(), TEXT("unattended")))
		{
			S->bWelcomeShown = true;
			Ctx->SaveSettings();
			OpenDialog(EDialog::Welcome);
		}
	}
}

TSharedRef<SWidget> SHoloDesktopShell::MakeCaptionOverlay(TSharedRef<TArray<TPair<double, FString>>> Captions, TSharedPtr<FHoloUIContext> Ctx)
{
	return SNew(SBorder)
		.BorderImage(FHoloUIStyle::White())
		.BorderBackgroundColor(FLinearColor(0, 0, 0, 0.75f))
		.Padding(FMargin(12, 6))
		.Visibility_Lambda([Captions, Ctx]()
		{
			const UHoloUserSettings* S = Ctx->GetSettings();
			const bool bOn = !S || S->bCaptions;
			const double Now = FPlatformTime::Seconds();
			return (bOn && Captions->Num() > 0 && Now - Captions->Last().Key < 5.0) ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
		})
		[
			SNew(STextBlock)
			.Font(FHoloUIStyle::Font(13))
			.ColorAndOpacity(FSlateColor(FLinearColor::White))
			.Justification(ETextJustify::Center)
			.Text_Lambda([Captions]()
			{
				const double Now = FPlatformTime::Seconds();
				FString Out;
				for (const TPair<double, FString>& C : *Captions) { if (Now - C.Key < 5.0) { Out += (Out.IsEmpty() ? TEXT("") : TEXT("\n")) + C.Value; } }
				return FText::FromString(Out);
			})
		];
}

void SHoloDesktopShell::ShowCaption(const FString& Text)
{
	Captions->Add({ FPlatformTime::Seconds(), Text });
	if (Captions->Num() > 3) { Captions->RemoveAt(0); }
}

TSharedRef<SWidget> SHoloDesktopShell::MakeTabs(const TArray<FString>& Names, int32* Index, const TArray<TSharedRef<SWidget>>& Pages)
{
	TSharedRef<SHorizontalBox> Bar = SNew(SHorizontalBox);
	for (int32 I = 0; I < Names.Num(); ++I)
	{
		const FString Name = Names[I];
		Bar->AddSlot().AutoWidth().Padding(0, 0, 2, 0)
		[
			SNew(SButton)
			.ContentPadding(FMargin(10, 3))
			.ButtonColorAndOpacity_Lambda([Index, I]() { return *Index == I ? FHoloUIStyle::Selection() : FLinearColor(0.12f, 0.15f, 0.19f); })
			.OnClicked_Lambda([this, Index, I]() { *Index = I; Ctx->Cue(TEXT("HV_AUD_UI_Hover")); return FReply::Handled(); })
			[
				SNew(STextBlock).Font_Lambda([Index, I]() { return FHoloUIStyle::Font(9, *Index == I); }).Text(FText::FromString(Name))
				.ColorAndOpacity_Lambda([Index, I]() { return FSlateColor(*Index == I ? FHoloUIStyle::Accent() : FHoloUIStyle::Text()); })
			]
		];
	}
	TSharedRef<SWidgetSwitcher> Switcher = SNew(SWidgetSwitcher).WidgetIndex_Lambda([Index]() { return *Index; });
	for (const TSharedRef<SWidget>& P : Pages) { Switcher->AddSlot()[P]; }
	return SNew(SBorder).BorderImage(FHoloUIStyle::White()).BorderBackgroundColor_Lambda([]() { return FHoloUIStyle::Panel(); }).Padding(4)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[Bar]
			+ SVerticalBox::Slot().FillHeight(1.0f).Padding(0, 4, 0, 0)[Switcher]
		];
}

TSharedRef<SWidget> SHoloDesktopShell::MakeTopBar()
{
	using namespace HoloShellDetail;
	TSharedPtr<FHoloUIContext> C = Ctx;
	return SNew(SBorder).BorderImage(FHoloUIStyle::White()).BorderBackgroundColor_Lambda([]() { return FHoloUIStyle::PanelHeader(); }).Padding(FMargin(8, 4))
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot().Padding(0, 2, 12, 2).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(FHoloUIStyle::Font(13, true)).ColorAndOpacity_Lambda([]() { return FSlateColor(FHoloUIStyle::Accent()); }).Text(T(TEXT("HOLOSPHERE VIRTUAL")))
			]
			+ SWrapBox::Slot().Padding(0, 2, 12, 2).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(FHoloUIStyle::Font(10)).ColorAndOpacity_Lambda([]() { return FSlateColor(FHoloUIStyle::Text()); })
				.Text_Lambda([C]() { return T(C->Project->GetDisplayTitle() + (C->Project->IsDirty() ? TEXT("  - unsaved changes") : TEXT("  - saved"))); })
			]
			+ SWrapBox::Slot().Padding(2)[HoloUI::Button(T(TEXT("New")), T(TEXT("Start an empty project")), [C]() { C->Project->NewProject(TEXT("Untitled Project")); C->Log->Add(TEXT("info"), TEXT("New project.")); })]
			+ SWrapBox::Slot().Padding(2)[HoloUI::Button(T(TEXT("Templates...")), T(TEXT("Start from an experiment template")), [this]() { OpenDialog(EDialog::Templates); })]
			+ SWrapBox::Slot().Padding(2)[HoloUI::Button(T(TEXT("Open...")), T(TEXT("Open a .holo.json project")), [this]() { OpenDialog(EDialog::Open); })]
			+ SWrapBox::Slot().Padding(2)[HoloUI::Button(T(TEXT("Save")), T(TEXT("Save (Ctrl+S)")), [this]() { Save(); })]
			+ SWrapBox::Slot().Padding(2)[HoloUI::Button(T(TEXT("Save As...")), T(TEXT("Save under a new name")), [this]() { OpenDialog(EDialog::SaveAs); })]
			+ SWrapBox::Slot().Padding(8, 2, 2, 2)
			[
				SNew(SButton).ContentPadding(FMargin(8, 3)).IsEnabled_Lambda([C]() { return C->Project->CanUndo(); })
				.ToolTipText_Lambda([C]() { return T(C->Project->CanUndo() ? TEXT("Undo: ") + C->Project->GetUndoLabel() + TEXT(" (Ctrl+Z)") : FString(TEXT("Nothing to undo"))); })
				.OnClicked_Lambda([C]() { C->Project->Undo(); C->Cue(TEXT("HV_AUD_UI_ToggleOff")); return FReply::Handled(); })
				[SNew(STextBlock).Font(FHoloUIStyle::Font(10)).Text(T(TEXT("Undo")))]
			]
			+ SWrapBox::Slot().Padding(2)
			[
				SNew(SButton).ContentPadding(FMargin(8, 3)).IsEnabled_Lambda([C]() { return C->Project->CanRedo(); })
				.ToolTipText_Lambda([C]() { return T(C->Project->CanRedo() ? TEXT("Redo: ") + C->Project->GetRedoLabel() + TEXT(" (Ctrl+Y)") : FString(TEXT("Nothing to redo"))); })
				.OnClicked_Lambda([C]() { C->Project->Redo(); C->Cue(TEXT("HV_AUD_UI_ToggleOn")); return FReply::Handled(); })
				[SNew(STextBlock).Font(FHoloUIStyle::Font(10)).Text(T(TEXT("Redo")))]
			]
			+ SWrapBox::Slot().Padding(8, 2, 2, 2)[HoloUI::Button(T(TEXT("Run (F5)")), T(TEXT("Run the selected solver (Simulation tab) on a worker thread")), [C]() { SHoloSimulationPanel::StartRun(C); },
				TAttribute<bool>::CreateLambda([C]() { return !C->Experiments->IsRunning(); }))]
			+ SWrapBox::Slot().Padding(2)[HoloUI::Button(T(TEXT("Cancel")), T(TEXT("Cancel the running simulation (Esc)")), [C]() { C->Experiments->Cancel(); },
				TAttribute<bool>::CreateLambda([C]() { return C->Experiments->IsRunning(); }))]
			+ SWrapBox::Slot().Padding(4, 2).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Font(FHoloUIStyle::Font(9)).ColorAndOpacity_Lambda([]() { return FSlateColor(FHoloUIStyle::TextDim()); })
				.Text_Lambda([C]() { return T(C->Experiments->IsRunning() ? FString::Printf(TEXT("%s - %.0f%%"), *C->Experiments->GetStage(), C->Experiments->GetProgress() * 100.0) : FString(TEXT("solver idle"))); })
			]
			+ SWrapBox::Slot().Padding(8, 2, 2, 2)
			[
				SNew(SButton).ContentPadding(FMargin(8, 3))
				.ToolTipText(T(TEXT("Scientific view shows calibrated data only; cinematic view adds illustrative effects in the laboratory. Neither changes results.")))
				.OnClicked_Lambda([C]() { C->Presentation->Set(C->Presentation->Mode == EHoloPresentation::Scientific ? EHoloPresentation::Cinematic : EHoloPresentation::Scientific); C->Cue(TEXT("HV_AUD_UI_ModeSwitch")); return FReply::Handled(); })
				[SNew(STextBlock).Font(FHoloUIStyle::Font(10)).Text_Lambda([C]() { return T(C->Presentation->Mode == EHoloPresentation::Scientific ? TEXT("View: SCIENTIFIC") : TEXT("View: CINEMATIC (illustrative)")); })]
			]
			+ SWrapBox::Slot().Padding(2)[HoloUI::Button(T(TEXT("Enter Laboratory (F2)")), T(TEXT("Walk through the virtual research lab; the same project and results are shown there")), [C]() { if (C->SetLabMode) { C->SetLabMode(true); } })]
			+ SWrapBox::Slot().Padding(2)[HoloUI::Button(T(TEXT("Help (F1)")), T(TEXT("Getting started: video guide, illustrated guide, first experiment")), [this]() { OpenDialog(EDialog::Help); })]
		];
}

bool SHoloDesktopShell::CreateFromTemplate(const FString& Id)
{
	holo::ValidationReport R;
	const bool bOk = Ctx->Project->NewFromTemplate(Id, R);
	if (bOk)
	{
		FHoloRunRequest& Req = Ctx->Experiments->EditRequest();
		const FHoloExperimentTemplate* T2 = FHoloTemplateLibrary::Get().FindTemplate(Id);
		Req.TemplateId = Id;
		if (T2)
		{
			Req.Kind = T2->Solver.StartsWith(TEXT("ray")) ? EHoloRunKind::RayTrace : T2->Solver.StartsWith(TEXT("cgh")) ? EHoloRunKind::CghGeneration : EHoloRunKind::WavePropagation;
			if (T2->GridWidth > 0) { Req.GridN = T2->GridWidth; }
			if (T2->GridPitchM > 0) { Req.PitchM = T2->GridPitchM; }
			Req.WaveMethod = T2->Solver.StartsWith(TEXT("wave.")) ? T2->Solver.Mid(5) : FString(TEXT("auto"));
		}
		Ctx->Log->Add(TEXT("info"), FString::Printf(TEXT("Created a project from template %s."), *Id));
	}
	Ctx->Log->AddReport(R, TEXT("Template"));
	return bOk;
}

void SHoloDesktopShell::ShowDinosaurHologram()
{
	if (!CreateFromTemplate(TEXT("exp_cgh_fourier_gs"))) { return; }
	// The template's phase-only SLM sets the hologram size: 512 x 512 shows the animals clearly.
	for (const FHoloComponent& C : Ctx->Project->GetProject().Components)
	{
		if (C.TypeId == TEXT("modulator.phase"))
		{
			holo::ValidationReport R;
			Ctx->Project->SetParameterFromText(C.Id, TEXT("pixels_x"), TEXT("512"), R);
			Ctx->Project->SetParameterFromText(C.Id, TEXT("pixels_y"), TEXT("512"), R);
			Ctx->Log->AddReport(R, TEXT("Dinosaur hologram"));
		}
	}
	FHoloRunRequest& Req = Ctx->Experiments->EditRequest();
	Req.Kind = EHoloRunKind::CghGeneration;
	Req.CghTarget = TEXT("wild_world");
	CenterTab = 2;
	SHoloSimulationPanel::StartRun(Ctx);
	ShowCaption(TEXT("Computing the dinosaur hologram... then press F2 and walk to the glass sphere in the centre of the lab."));
}

TSharedRef<SWidget> SHoloDesktopShell::MakeDialog()
{
	return SNew(SBox)
		.WidthOverride(640.0f)
		.MaxDesiredHeight(560.0f)
		.Visibility_Lambda([this]() { return Dialog == EDialog::None ? EVisibility::Collapsed : EVisibility::Visible; })
		[
			SNew(SBorder).BorderImage(FHoloUIStyle::White()).BorderBackgroundColor_Lambda([]() { return FHoloUIStyle::PanelHeader(); }).Padding(12)
			[
				SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(DialogContent, SVerticalBox)]
			]
		];
}

void SHoloDesktopShell::OpenDialog(EDialog Which)
{
	Dialog = Which;
	DialogText = Which == EDialog::SaveAs ? Ctx->Project->GetProject().Name : FString();
	RebuildDialog();
}

void SHoloDesktopShell::RebuildDialog()
{
	using namespace HoloShellDetail;
	if (!DialogContent.IsValid()) { return; }
	DialogContent->ClearChildren();
	if (Dialog == EDialog::None) { return; }
	const FString Dir = FHoloProjectService::GetDefaultProjectsDir();
	auto Close = [this]() { Dialog = EDialog::None; RebuildDialog(); };
	auto OpenPath = [this, Close](const FString& Path)
	{
		const FHoloLoadResult R = Ctx->Project->Open(Path);
		Ctx->Log->AddReport(R.Report, TEXT("Open"));
		if (R.bSuccess)
		{
			if (UHoloUserSettings* S = Ctx->GetSettings()) { S->AddRecentProject(Path); Ctx->SaveSettings(); }
			Ctx->Log->Add(TEXT("info"), FString::Printf(TEXT("Opened %s%s"), *Path, R.bMigrated ? *FString::Printf(TEXT(" (migrated from schema %s)"), *R.FileSchemaVersion) : TEXT("")));
			Close();
		}
		else
		{
			DialogText = TEXT("Could not open the project:\n") + FString(UTF8_TO_TCHAR(R.Report.ToText().c_str()));
			RebuildDialog();
		}
	};

	if (Dialog == EDialog::Templates)
	{
		DialogContent->AddSlot().AutoHeight()[HoloUI::Label(T(TEXT("New project from an experiment template")), false, 12, true)];
		for (const FHoloExperimentTemplate& Tpl : FHoloTemplateLibrary::Get().GetTemplates())
		{
			const FString Id = Tpl.Id;
			DialogContent->AddSlot().AutoHeight().Padding(0, 6, 0, 0)[HoloUI::Label(T(Tpl.Name), false, 10, true)];
			DialogContent->AddSlot().AutoHeight()[HoloUI::Label(T(Tpl.Goal + TEXT("\nReference: ") + Tpl.Reference), true, 9)];
			DialogContent->AddSlot().AutoHeight().HAlign(HAlign_Left)[HoloUI::Button(T(TEXT("Create")), T(TEXT("Replace the current project with this template")), [this, Id, Close]()
			{
				CreateFromTemplate(Id);
				Close();
			})];
		}
	}
	else if (Dialog == EDialog::Help || Dialog == EDialog::Welcome)
	{
		const bool bWelcome = Dialog == EDialog::Welcome;
		auto Open = [this](const TCHAR* Rel)
		{
			FString Err;
			if (!OpenGuideFile(Rel, Err)) { Ctx->Log->Add(TEXT("warning"), Err); ShowCaption(Err); }
		};
		DialogContent->AddSlot().AutoHeight()[HoloUI::Label(T(bWelcome ? TEXT("Welcome to HOLOSPHERE VIRTUAL") : TEXT("Help - getting started")), false, 14, true)];
		DialogContent->AddSlot().AutoHeight().Padding(0, 4)[HoloUI::Label(T(bWelcome
			? TEXT("A virtual optics laboratory: you line up light sources, slits and lenses, press Run, and the computer works out what the light does. You can then walk through your experiment in a 3D lab. Nothing here is a real device.\nNew here? Start with one of these:")
			: TEXT("Quick start: 1. Templates... and Create a ready-made experiment.  2. Run (F5) to calculate; the result opens in Results.  3. Enter Laboratory (F2) to see it in 3D; press P there for the guided tour.")), true, 10)];
		auto Row = [this](const TCHAR* Label, const TCHAR* Tip, TFunction<void()> Do)
		{
			DialogContent->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 3)[HoloUI::Button(T(Label), T(Tip), MoveTemp(Do))];
		};
		Row(TEXT("Watch the video guide (3 min, with voice and captions)"), TEXT("Opens the video in your video player"), [Open]() { Open(TEXT("video/holosphere_video_guide_720p.mp4")); });
		Row(TEXT("Read the illustrated beginner's guide"), TEXT("Opens the guide with screenshots in your web browser"), [Open]() { Open(TEXT("index.html")); });
		Row(TEXT("Start my first experiment (double slit)"), TEXT("Loads the double-slit template and runs it"), [this, Close]() { CreateFromTemplate(TEXT("exp_double_slit")); Close(); SHoloSimulationPanel::StartRun(Ctx); });
		Row(TEXT("Show me the 3D dinosaur world"), TEXT("Computes a hologram of a wild world with dinosaurs and shows it as 3D models in the laboratory's glass sphere"), [this, Close]()
		{
			Close();
			ShowDinosaurHologram();
			if (Ctx->ShowHologramChamber) { Ctx->ShowHologramChamber(); }
		});
		if (!bWelcome)
		{
			DialogContent->AddSlot().AutoHeight().Padding(0, 8, 0, 2)[HoloUI::Label(T(TEXT("Keys: F5 run, Esc cancel, Ctrl+Z / Ctrl+Y undo / redo, Ctrl+S save, F2 laboratory, F1 this help. In the lab: W A S D walk, mouse look, E use, Space jump, P guided tour, C cinematic view, F2 back.\nThe full user guide and troubleshooting table are USER_GUIDE.md and TROUBLESHOOTING.md in the program folder.")), true, 9)];
		}
		else
		{
			DialogContent->AddSlot().AutoHeight().Padding(0, 8, 0, 2)[HoloUI::Label(T(TEXT("You can open this again any time with Help (F1) at the top right.")), true, 9)];
		}
	}
	else if (Dialog == EDialog::Open)
	{
		DialogContent->AddSlot().AutoHeight()[HoloUI::Label(T(TEXT("Open project")), false, 12, true)];
		DialogContent->AddSlot().AutoHeight()[HoloUI::Label(T(TEXT("Projects folder: ") + Dir), true, 9)];
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(Dir / TEXT("*.holo.json")), true, false);
		if (const UHoloUserSettings* S = Ctx->GetSettings())
		{
			for (const FString& Recent : S->RecentProjects) { if (IFileManager::Get().FileExists(*Recent)) { Files.AddUnique(Recent); } }
		}
		TArray<FString> Autosaves;
		IFileManager::Get().FindFiles(Autosaves, *(UHoloProjectSubsystem::GetAutosaveDir() / TEXT("*.holo.json")), true, false);
		for (const FString& F : Files)
		{
			const FString Full = FPaths::IsRelative(F) ? Dir / F : F;
			DialogContent->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 1)[HoloUI::Button(T(Full), T(TEXT("Open this project")), [OpenPath, Full]() { OpenPath(Full); })];
		}
		for (const FString& F : Autosaves)
		{
			const FString Full = UHoloProjectSubsystem::GetAutosaveDir() / F;
			DialogContent->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 1)[HoloUI::Button(T(TEXT("Autosave: ") + F), T(TEXT("Recover an autosaved copy (save it under a new name afterwards)")), [OpenPath, Full]() { OpenPath(Full); })];
		}
		if (Files.Num() == 0 && Autosaves.Num() == 0) { DialogContent->AddSlot().AutoHeight()[HoloUI::Label(T(TEXT("No projects found yet.")), true, 9)]; }
		DialogContent->AddSlot().AutoHeight().Padding(0, 8, 0, 2)[HoloUI::Label(T(TEXT("Or enter a full path to a .holo.json file:")), true, 9)];
		DialogContent->AddSlot().AutoHeight()[SNew(SEditableTextBox).OnTextCommitted_Lambda([OpenPath](const FText& V, ETextCommit::Type Type) { if (Type == ETextCommit::OnEnter) { OpenPath(V.ToString().TrimQuotes()); } })];
	}
	else if (Dialog == EDialog::SaveAs)
	{
		DialogContent->AddSlot().AutoHeight()[HoloUI::Label(T(TEXT("Save project as")), false, 12, true)];
		DialogContent->AddSlot().AutoHeight()[HoloUI::Label(T(TEXT("Name (saved to ") + Dir + TEXT(") or a full path ending in .holo.json:")), true, 9)];
		DialogContent->AddSlot().AutoHeight()
		[
			SNew(SEditableTextBox).Text(T(DialogText)).OnTextCommitted_Lambda([this, Dir, Close](const FText& V, ETextCommit::Type Type)
			{
				if (Type != ETextCommit::OnEnter) { DialogText = V.ToString(); return; }
				FString Name = V.ToString().TrimStartAndEnd().TrimQuotes();
				FString Path = Name.EndsWith(TEXT(".holo.json")) && !FPaths::IsRelative(Name) ? Name : Dir / (FPaths::MakeValidFileName(Name, TEXT('_')) + TEXT(".holo.json"));
				holo::ValidationReport R;
				if (Ctx->Project->SaveAs(Path, R))
				{
					if (UHoloUserSettings* S = Ctx->GetSettings()) { S->AddRecentProject(Path); Ctx->SaveSettings(); }
					Ctx->Log->Add(TEXT("info"), TEXT("Saved ") + Path);
					Ctx->Cue(TEXT("HV_AUD_UI_Success"));
					Close();
				}
				else
				{
					Ctx->Log->AddReport(R, TEXT("Save"));
					DialogText = Name;
					RebuildDialog();
				}
			})
		];
		DialogContent->AddSlot().AutoHeight()[HoloUI::Label(T(TEXT("Press Enter to save.")), true, 8)];
	}
	if (!DialogText.IsEmpty() && Dialog == EDialog::Open)
	{
		DialogContent->AddSlot().AutoHeight().Padding(0, 6)[SNew(STextBlock).AutoWrapText(true).Font(FHoloUIStyle::Font(9)).ColorAndOpacity(FSlateColor(FHoloUIStyle::SeverityColor(TEXT("error")))).Text(T(DialogText))];
	}
	DialogContent->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0, 10, 0, 0)[HoloUI::Button(T(TEXT("Close")), T(TEXT("Close this dialog")), [Close]() { Close(); })];
}

void SHoloDesktopShell::Save()
{
	holo::ValidationReport R;
	if (Ctx->Project->GetFilePath().IsEmpty())
	{
		OpenDialog(EDialog::SaveAs);
		return;
	}
	if (Ctx->Project->Save(R))
	{
		Ctx->Log->Add(TEXT("info"), TEXT("Saved ") + Ctx->Project->GetFilePath());
		Ctx->Cue(TEXT("HV_AUD_UI_Success"));
	}
	else
	{
		Ctx->Log->AddReport(R, TEXT("Save"));
		Ctx->Cue(TEXT("HV_AUD_UI_Error"));
	}
}

FReply SHoloDesktopShell::OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& E)
{
	const FKey K = E.GetKey();
	if (E.IsControlDown() && K == EKeys::Z) { Ctx->Project->Undo(); return FReply::Handled(); }
	if (E.IsControlDown() && K == EKeys::Y) { Ctx->Project->Redo(); return FReply::Handled(); }
	if (E.IsControlDown() && K == EKeys::S) { Save(); return FReply::Handled(); }
	if (K == EKeys::F5) { SHoloSimulationPanel::StartRun(Ctx); return FReply::Handled(); }
	if (K == EKeys::F2) { if (Ctx->SetLabMode) { Ctx->SetLabMode(true); } return FReply::Handled(); }
	if (K == EKeys::F1) { OpenDialog(EDialog::Help); return FReply::Handled(); }
	if (K == EKeys::Escape)
	{
		if (Dialog != EDialog::None) { Dialog = EDialog::None; RebuildDialog(); return FReply::Handled(); }
		if (Ctx->Experiments->IsRunning()) { Ctx->Experiments->Cancel(); return FReply::Handled(); }
	}
	return FReply::Unhandled();
}
