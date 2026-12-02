// Run panels: simulation settings, assumptions, results viewport, hologram studio, research.
#include "SHoloPanels.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HoloComponentCatalog.h"
#include "HoloExperimentRunner.h"
#include "HoloTemplates.h"
#include "HoloUIStyle.h"
#include "HoloUnits.h"
#include "Misc/Paths.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace HoloRunPanelsDetail
{
	static FText T(const FString& S) { return FText::FromString(S); }

	struct FChoice { const TCHAR* Value; const TCHAR* Label; };

	/** A row of toggle buttons; the current choice is highlighted and announced in text (not by colour alone). */
	static TSharedRef<SWidget> ChoiceRow(const FString& Title, const TArray<FChoice>& Choices, TFunction<FString()> Get, TFunction<void(const FString&)> Set)
	{
		TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true);
		Row->AddSlot().Padding(0, 2, 6, 2)[HoloUI::Label(T(Title + TEXT(":")), true, 9)];
		for (const FChoice& C : Choices)
		{
			const FString Value = C.Value;
			const FString Label = C.Label;
			Row->AddSlot().Padding(1)
			[
				SNew(SButton)
				.ContentPadding(FMargin(6, 2))
				.ButtonColorAndOpacity_Lambda([Get, Value]() { return Get() == Value ? FHoloUIStyle::Selection() : FLinearColor(0.15f, 0.18f, 0.22f); })
				.OnClicked_Lambda([Set, Value]() { Set(Value); return FReply::Handled(); })
				[
					SNew(STextBlock).Font(FHoloUIStyle::Font(9)).Text_Lambda([Get, Value, Label]() { return T(Get() == Value ? TEXT("[x] ") + Label : Label); })
				]
			];
		}
		return Row;
	}

	static TSharedRef<SWidget> NumberField(const FString& Title, const FString& Unit, const FString& SIUnit, TFunction<double()> Get, TFunction<bool(double)> Set, const FString& Tip)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.5f).VAlign(VAlign_Center)[SNew(STextBlock).Text(T(Title)).ToolTipText(T(Tip)).Font(FHoloUIStyle::Font(9)).ColorAndOpacity(FSlateColor(FHoloUIStyle::Text()))]
			+ SHorizontalBox::Slot().FillWidth(0.5f)
			[
				SNew(SEditableTextBox)
				.ToolTipText(T(Tip))
				.Text_Lambda([Get, Unit, SIUnit]() { return T(SIUnit.IsEmpty() ? FString::Printf(TEXT("%.6g"), Get()) : FHoloUnits::Format(Get(), SIUnit, Unit)); })
				.OnTextCommitted_Lambda([Set, Unit, SIUnit](const FText& Text, ETextCommit::Type)
				{
					double V = 0;
					FString Err;
					if (FHoloUnits::Parse(Text.ToString(), Unit, SIUnit, V, Err)) { Set(V); }
				})
			];
	}

	static FString DefaultExportDir()
	{
		return FPaths::Combine(FPlatformProcess::UserDir(), TEXT("HOLOSPHERE VIRTUAL"), TEXT("Exports"));
	}
}

// --- simulation ---------------------------------------------------------------------------------------------------

void SHoloSimulationPanel::StartRun(const TSharedPtr<FHoloUIContext>& Ctx)
{
	holo::ValidationReport R;
	if (Ctx->Experiments->Start(Ctx->Experiments->GetRequest(), R))
	{
		Ctx->Cue(TEXT("HV_AUD_EQ_SimStart"));
		if (Ctx->ShowCaption) { Ctx->ShowCaption(TEXT("[Simulation started]")); }
		if (Ctx->Log.IsValid()) { Ctx->Log->Add(TEXT("info"), FString::Printf(TEXT("Run started: %s"), LexToString(Ctx->Experiments->GetRequest().Kind))); }
	}
	else
	{
		Ctx->Cue(TEXT("HV_AUD_EQ_ValidationWarning"));
		if (Ctx->ShowCaption) { Ctx->ShowCaption(TEXT("[Warning tone] The run was blocked - see Diagnostics")); }
	}
	if (Ctx->Log.IsValid()) { Ctx->Log->AddReport(R, TEXT("Preflight")); }
}

void SHoloSimulationPanel::Construct(const FArguments& InArgs, FHoloUIContextRef InContext)
{
	using namespace HoloRunPanelsDetail;
	BindRefresh(InContext, false, false, true);
	TSharedPtr<FHoloUIContext> C = Ctx;
	FHoloRunRequest& Req = C->Experiments->EditRequest();
	auto KindGet = [C]() { return FString(LexToString(C->Experiments->GetRequest().Kind)); };
	auto KindSet = [C](const FString& V)
	{
		FHoloRunRequest& R = C->Experiments->EditRequest();
		for (const EHoloRunKind K : { EHoloRunKind::RayTrace, EHoloRunKind::WavePropagation, EHoloRunKind::CghGeneration, EHoloRunKind::FocalStack, EHoloRunKind::LightField, EHoloRunKind::MultiPlaneCgh })
		{
			if (V == LexToString(K)) { R.Kind = K; }
		}
		C->Project->OnChanged.Broadcast(EHoloProjectChange::Edited); // refresh diagnostics for the new domain
	};
	ChildSlot
	[
		SNew(SScrollBox)
		+ SScrollBox::Slot()[HoloUI::Label(T(TEXT("Simulation")), false, 11, true)]
		+ SScrollBox::Slot().Padding(0, 4)[ChoiceRow(TEXT("Solver"), { { TEXT("ray_trace"), TEXT("Ray trace") }, { TEXT("wave_propagation"), TEXT("Wave propagation") }, { TEXT("cgh_generation"), TEXT("CGH") },
			{ TEXT("focal_stack"), TEXT("Focal stack*") }, { TEXT("light_field"), TEXT("Light field*") }, { TEXT("multi_plane_cgh"), TEXT("Multi-plane CGH*") } }, KindGet, KindSet)]
		+ SScrollBox::Slot()[HoloUI::Label(T(TEXT("* research demonstrations with explicit scope labels")), true, 8)]
		+ SScrollBox::Slot().Padding(0, 6, 0, 2)[HoloUI::Label(T(TEXT("Wave grid")), false, 10, true)]
		+ SScrollBox::Slot()[ChoiceRow(TEXT("Method"), { { TEXT("auto"), TEXT("Auto (first valid)") }, { TEXT("angular_spectrum"), TEXT("Angular spectrum") }, { TEXT("band_limited_angular_spectrum"), TEXT("Band-limited ASM") },
			{ TEXT("fresnel_transfer_function"), TEXT("Fresnel TF") }, { TEXT("fresnel_impulse_response"), TEXT("Fresnel IR") }, { TEXT("fresnel_single_fft"), TEXT("Fresnel single-FFT") }, { TEXT("fraunhofer"), TEXT("Fraunhofer") } },
			[C]() { return C->Experiments->GetRequest().WaveMethod; }, [C](const FString& V) { C->Experiments->EditRequest().WaveMethod = V; C->Project->OnChanged.Broadcast(EHoloProjectChange::Edited); })]
		+ SScrollBox::Slot()[ChoiceRow(TEXT("Samples per axis"), { { TEXT("128"), TEXT("128") }, { TEXT("256"), TEXT("256") }, { TEXT("512"), TEXT("512") }, { TEXT("1024"), TEXT("1024") }, { TEXT("2048"), TEXT("2048") } },
			[C]() { return FString::FromInt(C->Experiments->GetRequest().GridN); }, [C](const FString& V) { C->Experiments->EditRequest().GridN = FCString::Atoi(*V); C->Project->OnChanged.Broadcast(EHoloProjectChange::Edited); })]
		+ SScrollBox::Slot()[NumberField(TEXT("Sample pitch"), TEXT("um"), TEXT("m"), [C]() { return C->Experiments->GetRequest().PitchM; },
			[C](double V) { if (V > 0) { C->Experiments->EditRequest().PitchM = V; C->Project->OnChanged.Broadcast(EHoloProjectChange::Edited); return true; } return false; }, TEXT("Spatial sampling interval of the simulation grid"))]
		+ SScrollBox::Slot()[ChoiceRow(TEXT("Zero padding"), { { TEXT("1"), TEXT("none") }, { TEXT("2"), TEXT("2x") } },
			[C]() { return FString::FromInt(C->Experiments->GetRequest().PaddingFactor); }, [C](const FString& V) { C->Experiments->EditRequest().PaddingFactor = FCString::Atoi(*V); C->Project->OnChanged.Broadcast(EHoloProjectChange::Edited); })]
		+ SScrollBox::Slot()[ChoiceRow(TEXT("Evanescent waves"), { { TEXT("drop"), TEXT("drop") }, { TEXT("keep_decaying"), TEXT("keep (decaying)") } },
			[C]() { return C->Experiments->GetRequest().EvanescentPolicy; }, [C](const FString& V) { C->Experiments->EditRequest().EvanescentPolicy = V; })]
		+ SScrollBox::Slot()[ChoiceRow(TEXT("Compute"), { { TEXT("cpu"), TEXT("CPU float64 reference") }, { TEXT("gpu_float32"), TEXT("GPU float32 (angular spectrum, CPU-validated)") } },
			[C]() { return C->Experiments->GetRequest().ComputeBackend; }, [C](const FString& V) { C->Experiments->EditRequest().ComputeBackend = V; C->Project->OnChanged.Broadcast(EHoloProjectChange::Edited); })]
		+ SScrollBox::Slot().Padding(0, 6, 0, 2)[HoloUI::Label(T(TEXT("Reproducibility")), false, 10, true)]
		+ SScrollBox::Slot()[NumberField(TEXT("Random seed"), FString(), FString(), [C]() { return static_cast<double>(C->Experiments->GetRequest().Seed); },
			[C](double V) { if (V >= 0 && V < 9.0e15) { C->Experiments->EditRequest().Seed = static_cast<int64>(V); return true; } return false; }, TEXT("Seed for random initial phases (CGH); recorded with every run"))]
		+ SScrollBox::Slot()[NumberField(TEXT("Max interactions per ray"), FString(), FString(), [C]() { return static_cast<double>(C->Experiments->GetRequest().MaxInteractionsPerRay); },
			[C](double V) { if (V >= 1 && V <= 10000) { C->Experiments->EditRequest().MaxInteractionsPerRay = static_cast<int32>(V); return true; } return false; }, TEXT("Ray solver safety limit"))]
		+ SScrollBox::Slot().Padding(0, 8)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[HoloUI::Button(T(TEXT("Check")), T(TEXT("Validate the layout and settings without running")), [this]()
			{
				const holo::ValidationReport R = Ctx->Experiments->Preflight(Ctx->Experiments->GetRequest());
				PreflightItems = HoloToDiagnosticRecords(R);
				if (PreflightItems.Num() == 0) { PreflightItems.Add({ TEXT("info"), TEXT("run.ready"), TEXT("No problems found.") }); }
				Rebuild();
			})]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[HoloUI::Button(T(TEXT("Run")), T(TEXT("Run on a worker thread (the UI stays responsive)")), [this]() { StartRun(Ctx); },
				TAttribute<bool>::CreateLambda([C]() { return !C->Experiments->IsRunning(); }))]
			+ SHorizontalBox::Slot().AutoWidth()[HoloUI::Button(T(TEXT("Cancel")), T(TEXT("Cancel the running simulation")), [C]() { C->Experiments->Cancel(); C->Cue(TEXT("HV_AUD_UI_ToggleOff")); },
				TAttribute<bool>::CreateLambda([C]() { return C->Experiments->IsRunning(); }))]
		]
		+ SScrollBox::Slot()
		[
			SNew(SBox).HeightOverride(14)[SNew(SProgressBar).Percent_Lambda([C]() { return TOptional<float>(C->Experiments->IsRunning() ? static_cast<float>(C->Experiments->GetProgress()) : 0.0f); })]
		]
		+ SScrollBox::Slot()[HoloUI::Label(TAttribute<FText>::CreateLambda([C]() { return T(C->Experiments->IsRunning() ? FString::Printf(TEXT("Running: %s (%.0f%%)"), *C->Experiments->GetStage(), C->Experiments->GetProgress() * 100.0) : FString(TEXT("Idle"))); }), true, 9)]
		+ SScrollBox::Slot().Padding(0, 6)[SAssignNew(Content, SVerticalBox)]
	];
	Rebuild();
}

void SHoloSimulationPanel::Rebuild()
{
	if (!Content.IsValid()) { return; }
	Content->ClearChildren();
	if (PreflightItems.Num() > 0) { Content->AddSlot().AutoHeight()[HoloUI::DiagnosticList(PreflightItems)]; }
}

// --- assumptions --------------------------------------------------------------------------------------------------

void SHoloAssumptionsPanel::Construct(const FArguments& InArgs, FHoloUIContextRef InContext)
{
	BindRefresh(InContext, false, false, true);
	ChildSlot[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(Content, SVerticalBox)]];
	Rebuild();
}

void SHoloAssumptionsPanel::Rebuild()
{
	using namespace HoloRunPanelsDetail;
	if (!Content.IsValid()) { return; }
	Content->ClearChildren();
	Content->AddSlot().AutoHeight()[HoloUI::BulletList(T(TEXT("Scope of HOLOSPHERE VIRTUAL (all solvers)")), {
		TEXT("Not a full electromagnetic (vector Maxwell) solver: scalar wave optics and geometric optics only."),
		TEXT("No general polarisation propagation, nonlinear optics, multilayer coatings or high-NA vector diffraction."),
		TEXT("No thermal/mechanical coupling, device calibration or manufacturing tolerances."),
		TEXT("Results do not guarantee the behaviour of any physical display device."),
		TEXT("Cinematic presentation is illustrative and never changes the computed data.") })];
	const TSharedPtr<const FHoloRunResult> R = Ctx->Experiments->GetActiveResult();
	if (!R.IsValid())
	{
		Content->AddSlot().AutoHeight().Padding(0, 6)[HoloUI::Label(T(TEXT("Run a simulation to see the solver's assumptions.")), true, 9)];
		return;
	}
	Content->AddSlot().AutoHeight().Padding(0, 8, 0, 0)[HoloUI::Label(T(FString::Printf(TEXT("Active result: %s (%s %s)"), *R->Record.Name, *R->Record.SolverId, *R->Record.SolverVersion)), false, 10, true)];
	if (!R->ScopeLabel.IsEmpty()) { Content->AddSlot().AutoHeight().Padding(0, 4)[SNew(STextBlock).AutoWrapText(true).Font(FHoloUIStyle::Font(9, true)).ColorAndOpacity(FSlateColor(FHoloUIStyle::Amber)).Text(T(TEXT("SCOPE: ") + R->ScopeLabel))]; }
	if (!R->Disclaimer.IsEmpty()) { Content->AddSlot().AutoHeight().Padding(0, 4)[SNew(STextBlock).AutoWrapText(true).Font(FHoloUIStyle::Font(9, true)).ColorAndOpacity(FSlateColor(FHoloUIStyle::Amber)).Text(T(TEXT("NOTE: ") + R->Disclaimer))]; }
	Content->AddSlot().AutoHeight()[HoloUI::BulletList(T(TEXT("Assumptions")), R->Assumptions)];
	Content->AddSlot().AutoHeight()[HoloUI::BulletList(T(TEXT("Known limitations")), R->Limitations)];
}

// --- results ------------------------------------------------------------------------------------------------------

void SHoloResultsPanel::Construct(const FArguments& InArgs, FHoloUIContextRef InContext)
{
	bCompact = InArgs._Compact;
	BindRefresh(InContext, false, false, true);
	if (UHoloSettingsSubsystem* S = Ctx->SettingsSubsystem.Get()) { S->OnSettingsChanged.AddSP(this, &SHoloResultsPanel::HandleSimple); }
	ChildSlot
	[
		SNew(SScrollBox)
		+ SScrollBox::Slot()[SAssignNew(Content, SVerticalBox)]
		+ SScrollBox::Slot().Padding(0, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SAssignNew(ImageView, SHoloImageView).ImageSize(bCompact ? 240.0f : 360.0f).MaxDisplaySize(bCompact ? 256 : 512)]
			+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(8, 0)[SAssignNew(Plot, SHoloPlot).Height(bCompact ? 180.0f : 300.0f).Title(FText::FromString(TEXT("Profiles and curves")))]
		]
		+ SScrollBox::Slot().Padding(0, 4)[SAssignNew(MetricsBox, SVerticalBox)]
	];
	Rebuild();
}

void SHoloResultsPanel::ShowImage()
{
	const TSharedPtr<const FHoloRunResult> R = Ctx->Experiments->GetActiveResult();
	const FHoloImageProduct* P = nullptr;
	if (R.IsValid())
	{
		P = R->FindImage(SelectedQuantity);
		if (!P && R->Images.Num() > 0) { P = &R->Images[0]; SelectedQuantity = P->Quantity; }
	}
	ImageView->SetProduct(P, Ctx->GetColormap(), bLog ? holo::viz::EScale::Log10 : holo::viz::EScale::Linear);
}

void SHoloResultsPanel::Rebuild()
{
	using namespace HoloRunPanelsDetail;
	if (!Content.IsValid()) { return; }
	Content->ClearChildren();
	const TSharedPtr<const FHoloRunResult> R = Ctx->Experiments->GetActiveResult();
	if (!R.IsValid())
	{
		Content->AddSlot().AutoHeight()[HoloUI::Label(T(TEXT("No results yet. Build a layout (or start from a template) and press Run.")), true, 10)];
		if (ImageView.IsValid()) { ImageView->Clear(); }
		if (Plot.IsValid()) { Plot->SetSeries({}); }
		if (MetricsBox.IsValid()) { MetricsBox->ClearChildren(); }
		return;
	}
	const FHoloExperimentRecord& E = R->Record;
	const FString State = E.ValidationState == TEXT("within_tolerance") ? TEXT("WITHIN TOLERANCE of the reference")
		: E.ValidationState == TEXT("outside_tolerance") ? TEXT("OUTSIDE TOLERANCE of the reference") : E.ValidationState == TEXT("failed") ? TEXT("FAILED") : TEXT("UNVALIDATED (no analytical reference for this configuration)");
	Content->AddSlot().AutoHeight()[HoloUI::Label(T(FString::Printf(TEXT("%s - %s"), *E.Name, *E.Status.ToUpper())), false, bCompact ? 10 : 12, true)];
	Content->AddSlot().AutoHeight()[SNew(STextBlock).Font(FHoloUIStyle::Font(9, true)).ColorAndOpacity(FSlateColor(E.ValidationState == TEXT("within_tolerance") ? FHoloUIStyle::Teal : FHoloUIStyle::Amber)).Text(T(TEXT("Validation: ") + State))];
	if (!bCompact)
	{
		Content->AddSlot().AutoHeight()[HoloUI::Label(T(FString::Printf(TEXT("Solver %s %s, %s, seed %lld, %.3f s. Input %s..., output %s..."), *E.SolverId, *E.SolverVersion, *E.Precision, E.Seed, E.DurationSeconds, *E.InputHash.Left(12), *E.OutputHash.Left(12))), true, 8)];
	}
	if (!R->ScopeLabel.IsEmpty()) { Content->AddSlot().AutoHeight()[SNew(STextBlock).AutoWrapText(true).Font(FHoloUIStyle::Font(9)).ColorAndOpacity(FSlateColor(FHoloUIStyle::Amber)).Text(T(TEXT("SCOPE: ") + R->ScopeLabel))]; }
	if (!R->Disclaimer.IsEmpty()) { Content->AddSlot().AutoHeight()[SNew(STextBlock).AutoWrapText(true).Font(FHoloUIStyle::Font(9)).ColorAndOpacity(FSlateColor(FHoloUIStyle::Amber)).Text(T(TEXT("NOTE: ") + R->Disclaimer))]; }
	if (R->Images.Num() > 0)
	{
		TSharedRef<SWrapBox> Pick = SNew(SWrapBox).UseAllottedSize(true);
		for (const FHoloImageProduct& I : R->Images)
		{
			const FString Q = I.Quantity;
			Pick->AddSlot().Padding(1)[HoloUI::Button(T((Q == SelectedQuantity ? TEXT("[x] ") : TEXT("")) + I.Title), T(TEXT("Show this quantity")), [this, Q]() { SelectedQuantity = Q; Rebuild(); })];
		}
		Pick->AddSlot().Padding(1)[HoloUI::Button(T(bLog ? TEXT("[x] log scale") : TEXT("log scale")), T(TEXT("Toggle linear/log colour scale (phase is always linear and cyclic)")), [this]() { bLog = !bLog; Rebuild(); })];
		Content->AddSlot().AutoHeight().Padding(0, 4)[Pick];
	}
	ShowImage();
	Plot->SetSeries(R->Plots);
	if (R->Plots.Num() > 0) { Plot->SetTitle(T(R->Plots[0].Name + (R->Plots.Num() > 1 ? TEXT(" and more") : TEXT("")))); }
	MetricsBox->ClearChildren();
	if (!bCompact)
	{
		MetricsBox->AddSlot().AutoHeight().Padding(0, 6, 0, 2)[HoloUI::Label(T(TEXT("Metrics")), false, 10, true)];
		MetricsBox->AddSlot().AutoHeight()[HoloUI::MetricTable(E.Metrics)];
	}
}

// --- hologram studio ----------------------------------------------------------------------------------------------

void SHoloStudioPanel::Construct(const FArguments& InArgs, FHoloUIContextRef InContext)
{
	using namespace HoloRunPanelsDetail;
	BindRefresh(InContext, false, false, true);
	TSharedPtr<FHoloUIContext> C = Ctx;
	ChildSlot
	[
		SNew(SScrollBox)
		+ SScrollBox::Slot()[HoloUI::Label(T(TEXT("Hologram Studio - computer-generated holography")), false, 12, true)]
		+ SScrollBox::Slot()[HoloUI::Label(T(TEXT("Wavelength and SLM pitch/size are taken from the project's source and phase-only SLM components when present; otherwise from the simulation grid.")), true, 9)]
		+ SScrollBox::Slot().Padding(0, 4, 0, 0)[ChoiceRow(TEXT("Picture"), { { TEXT("wild_world"), TEXT("Wild world (dinosaurs)") }, { TEXT("t_rex"), TEXT("T. rex") }, { TEXT("savanna"), TEXT("Wild animals (savanna)") } },
			[C]() { return C->Experiments->GetRequest().CghTarget; }, [C](const FString& V) { C->Experiments->EditRequest().CghTarget = V; })]
		+ SScrollBox::Slot().Padding(0, 0, 0, 4)[ChoiceRow(TEXT("Pattern"), { { TEXT("holo_letters"), TEXT("'HOLO' letters") }, { TEXT("point_grid"), TEXT("Point grid") }, { TEXT("ring"), TEXT("Ring") }, { TEXT("checker"), TEXT("Checkerboard") } },
			[C]() { return C->Experiments->GetRequest().CghTarget; }, [C](const FString& V) { C->Experiments->EditRequest().CghTarget = V; })]
		+ SScrollBox::Slot()[ChoiceRow(TEXT("Geometry"), { { TEXT("fourier"), TEXT("Fourier (lens focal plane)") }, { TEXT("fresnel"), TEXT("Fresnel (distance z)") } },
			[C]() { return C->Experiments->GetRequest().CghGeometry; }, [C](const FString& V) { C->Experiments->EditRequest().CghGeometry = V; })]
		+ SScrollBox::Slot()[ChoiceRow(TEXT("Algorithm"), { { TEXT("direct"), TEXT("Direct (random phase)") }, { TEXT("gerchberg_saxton"), TEXT("Gerchberg-Saxton") } },
			[C]() { return C->Experiments->GetRequest().CghAlgorithm; }, [C](const FString& V) { C->Experiments->EditRequest().CghAlgorithm = V; })]
		+ SScrollBox::Slot()[NumberField(TEXT("Iterations"), FString(), FString(), [C]() { return static_cast<double>(C->Experiments->GetRequest().CghIterations); },
			[C](double V) { if (V >= 1 && V <= 5000) { C->Experiments->EditRequest().CghIterations = static_cast<int32>(V); return true; } return false; }, TEXT("Gerchberg-Saxton iterations"))]
		+ SScrollBox::Slot()[NumberField(TEXT("Phase levels (0 = continuous)"), FString(), FString(), [C]() { return static_cast<double>(C->Experiments->GetRequest().CghPhaseLevels); },
			[C](double V) { if (V >= 0 && V <= 65536) { C->Experiments->EditRequest().CghPhaseLevels = static_cast<int32>(V); return true; } return false; }, TEXT("Phase quantisation of the SLM"))]
		+ SScrollBox::Slot()[NumberField(TEXT("Fresnel distance"), TEXT("mm"), TEXT("m"), [C]() { return C->Experiments->GetRequest().CghDistanceM; },
			[C](double V) { if (V > 0) { C->Experiments->EditRequest().CghDistanceM = V; return true; } return false; }, TEXT("Propagation distance for Fresnel holograms"))]
		+ SScrollBox::Slot()[NumberField(TEXT("Fourier lens focal length"), TEXT("mm"), TEXT("m"), [C]() { return C->Experiments->GetRequest().CghFocalLengthM; },
			[C](double V) { if (V > 0) { C->Experiments->EditRequest().CghFocalLengthM = V; return true; } return false; }, TEXT("Focal length of the Fourier-transforming lens"))]
		+ SScrollBox::Slot().Padding(0, 6)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[HoloUI::Button(T(TEXT("View in 3D (laboratory)")), T(TEXT("Picture holograms appear as 3D models in the central chamber's glass sphere (cinematic view, illustrative)")), [C]() { if (C->ShowHologramChamber) { C->ShowHologramChamber(); } })]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)[HoloUI::Button(T(TEXT("Generate hologram")), T(TEXT("Compute the hologram and its numerical reconstruction")), [C]()
			{
				C->Experiments->EditRequest().Kind = EHoloRunKind::CghGeneration;
				SHoloSimulationPanel::StartRun(C);
			}, TAttribute<bool>::CreateLambda([C]() { return !C->Experiments->IsRunning(); }))]
			+ SHorizontalBox::Slot().AutoWidth()[HoloUI::Button(T(TEXT("Export phase map (PNG)")), T(TEXT("Write the displayed phase map and reconstruction to Documents/HOLOSPHERE VIRTUAL/Exports")), [C]()
			{
				const TSharedPtr<const FHoloRunResult> R = C->Experiments->GetLatestOfKind(EHoloRunKind::CghGeneration);
				if (!R.IsValid()) { if (C->Log.IsValid()) { C->Log->Add(TEXT("warning"), TEXT("Generate a hologram before exporting.")); } return; }
				const FString Dir = DefaultExportDir();
				IFileManager::Get().MakeDirectory(*Dir, true);
				int32 Written = 0;
				for (const FHoloImageProduct& I : R->Images)
				{
					holo::viz::ValueRange Range;
					int32 W = 0, H = 0;
					FString Note;
					const TArray<uint8> Px = FHoloTextureUtil::RenderPixels(I, I.bIsPhase ? holo::viz::EColormap::Grayscale : C->GetColormap(), holo::viz::EScale::Linear, 4096, Range, W, H, Note);
					const FString Path = FPaths::Combine(Dir, FString::Printf(TEXT("%s_%s.png"), *R->RunId.ToString(EGuidFormats::DigitsWithHyphensLower).Left(8), *I.Quantity));
					Written += FHoloTextureUtil::SavePng(Path, Px, W, H) ? 1 : 0;
				}
				if (C->Log.IsValid()) { C->Log->Add(TEXT("info"), FString::Printf(TEXT("Exported %d images to %s (phase maps in grayscale: black = 0, white = 2*pi)."), Written, *Dir)); }
				C->Cue(TEXT("HV_AUD_EQ_DataExport"));
			})]
		]
		+ SScrollBox::Slot()[SAssignNew(Content, SVerticalBox)]
		+ SScrollBox::Slot().Padding(0, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SAssignNew(PhaseView, SHoloImageView).ImageSize(300.0f)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)[SAssignNew(ReconView, SHoloImageView).ImageSize(300.0f)]
		]
		+ SScrollBox::Slot()[SAssignNew(Convergence, SHoloPlot).Height(200.0f).Title(T(TEXT("Convergence (error per iteration)")))]
	];
	Rebuild();
}

void SHoloStudioPanel::Rebuild()
{
	using namespace HoloRunPanelsDetail;
	if (!Content.IsValid()) { return; }
	Content->ClearChildren();
	const TSharedPtr<const FHoloRunResult> R = Ctx->Experiments->GetLatestOfKind(EHoloRunKind::CghGeneration);
	if (!R.IsValid())
	{
		Content->AddSlot().AutoHeight()[HoloUI::Label(T(TEXT("No hologram generated yet.")), true, 10)];
		PhaseView->Clear();
		ReconView->Clear();
		Convergence->SetSeries({});
		return;
	}
	Content->AddSlot().AutoHeight()[HoloUI::Label(T(FString::Printf(TEXT("%s - %s, validation %s"), *R->Record.Name, *R->Record.Status, *R->Record.ValidationState)), false, 10, true)];
	if (!R->Disclaimer.IsEmpty()) { Content->AddSlot().AutoHeight()[SNew(STextBlock).AutoWrapText(true).Font(FHoloUIStyle::Font(9, true)).ColorAndOpacity(FSlateColor(FHoloUIStyle::Amber)).Text(T(TEXT("NOTE: ") + R->Disclaimer))]; }
	Content->AddSlot().AutoHeight()[HoloUI::MetricTable(R->Record.Metrics)];
	if (R->Record.Status != TEXT("completed")) { Content->AddSlot().AutoHeight()[HoloUI::DiagnosticList(R->Record.Diagnostics)]; }
	const FHoloImageProduct* Phase = R->FindImage(TEXT("phase_map"));
	const FHoloImageProduct* Recon = R->FindImage(TEXT("reconstruction"));
	PhaseView->SetProduct(Phase, Ctx->GetColormap(), holo::viz::EScale::Linear);
	ReconView->SetProduct(Recon, Ctx->GetColormap(), holo::viz::EScale::Linear);
	TArray<FHoloPlotSeries> Conv;
	for (const FHoloPlotSeries& S : R->Plots) { if (S.Name.Contains(TEXT("convergence")) || S.Name.Contains(TEXT("error"))) { Conv.Add(S); } }
	Convergence->SetSeries(Conv.Num() > 0 ? Conv : R->Plots);
}

// --- research -----------------------------------------------------------------------------------------------------

void SHoloResearchPanel::Construct(const FArguments& InArgs, FHoloUIContextRef InContext)
{
	using namespace HoloRunPanelsDetail;
	BindRefresh(InContext, true, false, true);
	TSharedPtr<FHoloUIContext> C = Ctx;
	ChildSlot
	[
		SNew(SScrollBox)
		+ SScrollBox::Slot()[HoloUI::Label(T(TEXT("Research - parameter sweeps and reference comparison")), false, 12, true)]
		+ SScrollBox::Slot()[HoloUI::Label(T(TEXT("Sweep a component parameter ('<type or label>/<parameter>', e.g. 'sensor.intensity/position_x_m' or 'Slit/width_m') or a run setting ('cgh/iterations', 'wave/pitch_m'). Each point is recorded as its own experiment with a shared sweep id.")), true, 9)]
		+ SScrollBox::Slot().Padding(0, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.5f).Padding(0, 0, 4, 0)[SNew(SEditableTextBox).HintText(T(TEXT("parameter"))).Text_Lambda([this]() { return T(SweepParameter); })
				.OnTextCommitted_Lambda([this](const FText& V, ETextCommit::Type) { SweepParameter = V.ToString().TrimStartAndEnd(); })]
			+ SHorizontalBox::Slot().FillWidth(0.5f)[SNew(SEditableTextBox).HintText(T(TEXT("values, comma separated (SI)"))).Text_Lambda([this]() { return T(SweepValuesText); })
				.OnTextCommitted_Lambda([this](const FText& V, ETextCommit::Type) { SweepValuesText = V.ToString(); })]
		]
		+ SScrollBox::Slot().Padding(0, 4)
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot().Padding(2)[HoloUI::Button(T(TEXT("Run sweep")), T(TEXT("Run the current solver once per value")), [this]()
			{
				FHoloRunRequest& R = Ctx->Experiments->EditRequest();
				TArray<FString> Parts;
				SweepValuesText.ParseIntoArray(Parts, TEXT(","), true);
				R.SweepValues.Reset();
				for (const FString& P : Parts) { double V = 0; FString Err; if (FHoloUnits::Parse(P, FString(), FString(), V, Err)) { R.SweepValues.Add(V); } }
				R.SweepParameter = SweepParameter;
				SHoloSimulationPanel::StartRun(Ctx);
				R.SweepParameter.Reset(); // later single runs are not sweeps
				R.SweepValues.Reset();
			}, TAttribute<bool>::CreateLambda([C]() { return !C->Experiments->IsRunning(); }))]
			+ SWrapBox::Slot().Padding(2)[HoloUI::Button(T(TEXT("Use template sweep")), T(TEXT("Fill in the sweep defined by the project's template")), [this]()
			{
				const FHoloProject& P = Ctx->Project->GetProject();
				for (const FHoloComponent& Comp : P.Components)
				{
					if (const FString* Tpl = Comp.Metadata.Find(TEXT("template")))
					{
						if (const FHoloExperimentTemplate* T2 = FHoloTemplateLibrary::Get().FindTemplate(*Tpl))
						{
							SweepParameter = T2->SweepParameter;
							SweepValuesText = FString::JoinBy(T2->SweepValues, TEXT(", "), [](double V) { return FString::Printf(TEXT("%.6g"), V); });
							Ctx->Experiments->EditRequest().TemplateId = T2->Id;
						}
						break;
					}
				}
			})]
		]
		+ SScrollBox::Slot().Padding(0, 10, 0, 2)[HoloUI::Label(T(TEXT("Advanced display research (scope-labelled demonstrations)")), false, 10, true)]
		+ SScrollBox::Slot()[HoloUI::Label(T(TEXT("These demonstrations use the scalar paraxial model. They illustrate light-field and volumetric concepts and do not model any physical display device.")), true, 9)]
		+ SScrollBox::Slot().Padding(0, 4)
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot().Padding(2)[HoloUI::Button(T(TEXT("Focal stack")), T(TEXT("Propagate the wave layout over a range of distances")), [C]() { C->Experiments->EditRequest().Kind = EHoloRunKind::FocalStack; SHoloSimulationPanel::StartRun(C); })]
			+ SWrapBox::Slot().Padding(2)[HoloUI::Button(T(TEXT("Light field refocus")), T(TEXT("Synthetic light field of a point scene, shift-and-add refocusing")), [C]() { C->Experiments->EditRequest().Kind = EHoloRunKind::LightField; SHoloSimulationPanel::StartRun(C); })]
			+ SWrapBox::Slot().Padding(2)[HoloUI::Button(T(TEXT("Multi-plane CGH")), T(TEXT("Layered hologram reconstructing at several depths")), [C]() { C->Experiments->EditRequest().Kind = EHoloRunKind::MultiPlaneCgh; SHoloSimulationPanel::StartRun(C); })]
		]
		+ SScrollBox::Slot()[SAssignNew(Content, SVerticalBox)]
		+ SScrollBox::Slot()[SAssignNew(SweepPlot, SHoloPlot).Height(260.0f).Title(T(TEXT("Sweep curves")))]
	];
	Rebuild();
}

void SHoloResearchPanel::Rebuild()
{
	using namespace HoloRunPanelsDetail;
	if (!Content.IsValid()) { return; }
	Content->ClearChildren();
	const TSharedPtr<const FHoloRunResult> R = Ctx->Experiments->GetActiveResult();
	if (!R.IsValid()) { SweepPlot->SetSeries({}); return; }
	Content->AddSlot().AutoHeight().Padding(0, 6)[HoloUI::Label(T(FString::Printf(TEXT("Active: %s (%s, %s)%s"), *R->Record.Name, *R->Record.Status, *R->Record.ValidationState,
		R->ChildRecords.Num() > 0 ? *FString::Printf(TEXT(" - %d sweep points recorded"), R->ChildRecords.Num()) : TEXT(""))), false, 10, true)];
	if (!R->ScopeLabel.IsEmpty()) { Content->AddSlot().AutoHeight()[SNew(STextBlock).AutoWrapText(true).Font(FHoloUIStyle::Font(9)).ColorAndOpacity(FSlateColor(FHoloUIStyle::Amber)).Text(T(TEXT("SCOPE: ") + R->ScopeLabel))]; }
	SweepPlot->SetSeries(R->Plots);
}
