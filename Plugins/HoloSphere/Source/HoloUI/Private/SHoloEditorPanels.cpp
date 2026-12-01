// Editing panels: project explorer + component library, inspector, diagnostics.
#include "SHoloPanels.h"

#include "HoloComponentCatalog.h"
#include "HoloExperimentRunner.h"
#include "HoloLayout.h"
#include "HoloModelImport.h"
#include "HoloUIStyle.h"
#include "HoloUnits.h"
#include "HoloVersion.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

// --- base -----------------------------------------------------------------------------------------------------

void SHoloPanelBase::BindRefresh(FHoloUIContextRef InContext, bool bOnProject, bool bOnSelection, bool bOnResults)
{
	Ctx = InContext;
	if (bOnProject) { Ctx->Project->OnChanged.AddSP(this, &SHoloPanelBase::HandleProjectChanged); }
	if (bOnSelection) { Ctx->Project->OnSelectionChanged.AddSP(this, &SHoloPanelBase::HandleSelection); }
	if (bOnResults && Ctx->Experiments.IsValid())
	{
		Ctx->Experiments->OnFinished.AddSP(this, &SHoloPanelBase::HandleResult);
		Ctx->Experiments->OnActiveResultChanged.AddSP(this, &SHoloPanelBase::HandleSimple);
	}
}

namespace HoloEditorPanelsDetail
{
	static FText T(const FString& S) { return FText::FromString(S); }

	static void Report(const TSharedPtr<FHoloUIContext>& Ctx, const holo::ValidationReport& R, const TCHAR* What)
	{
		if (Ctx->Log.IsValid()) { Ctx->Log->AddReport(R, What); }
		Ctx->Cue(R.HasErrors() ? TEXT("HV_AUD_UI_Error") : TEXT("HV_AUD_UI_Select"));
	}

	/** A position just after the last component, on the first source's axis (or the bench default). */
	static FVector3d NextPlacement(const FHoloProject& P)
	{
		const FHoloComponentCatalog& Cat = FHoloComponentCatalog::Get();
		FVector3d Base(0.0, 0.0, 0.125);
		double MaxX = -0.05;
		for (const FHoloComponent& C : P.Components)
		{
			const FHoloComponentType* Type = Cat.Find(C.TypeId);
			if (Type && Type->IsSource() && MaxX < -0.04) { Base = C.Transform.PositionM; }
			MaxX = FMath::Max(MaxX, C.Transform.PositionM.X);
		}
		return FVector3d(MaxX + 0.05, Base.Y, Base.Z);
	}
}

// --- project explorer -------------------------------------------------------------------------------------------

void SHoloProjectExplorer::Construct(const FArguments& InArgs, FHoloUIContextRef InContext)
{
	using namespace HoloEditorPanelsDetail;
	BindRefresh(InContext, true, true, false);
	TSharedRef<SWrapBox> Library = SNew(SWrapBox).UseAllottedSize(true);
	FString LastCategory;
	TSharedRef<SVerticalBox> LibraryBox = SNew(SVerticalBox);
	for (const FHoloComponentType& Type : FHoloComponentCatalog::Get().GetTypes())
	{
		if (Type.Category != LastCategory)
		{
			LastCategory = Type.Category;
			LibraryBox->AddSlot().AutoHeight().Padding(0, 6, 0, 2)[HoloUI::Label(T(Type.Category), true, 9, true)];
		}
		const FString TypeId = Type.TypeId;
		const FString Tip = Type.Description + TEXT("\nSolvers: ") + FString::Join(Type.Solvers, TEXT(", "));
		LibraryBox->AddSlot().AutoHeight().Padding(0, 1)
		[
			HoloUI::Button(T(TEXT("+ ") + Type.Name), T(Tip), [this, TypeId]()
			{
				holo::ValidationReport R;
				const FGuid Id = Ctx->Project->AddComponent(TypeId, NextPlacement(Ctx->Project->GetProject()), R);
				if (!Id.IsValid()) { Report(Ctx, R, TEXT("Add component")); }
				else { Ctx->Cue(TEXT("HV_AUD_UI_Select")); }
			})
		];
	}
	ChildSlot
	[
		SNew(SScrollBox)
		+ SScrollBox::Slot()[HoloUI::Label(T(TEXT("Project components")), false, 10, true)]
		+ SScrollBox::Slot().Padding(0, 4)[SAssignNew(ListBox, SVerticalBox)]
		+ SScrollBox::Slot().Padding(0, 4)
		[
			SNew(SWrapBox).UseAllottedSize(true)
			+ SWrapBox::Slot().Padding(2)[HoloUI::Button(T(TEXT("Duplicate")), T(TEXT("Copy the selected component 25 mm further along X")), [this]()
			{
				const FGuid Sel = Ctx->Project->GetSelection();
				holo::ValidationReport R;
				FGuid NewId;
				Ctx->Project->Edit(TEXT("Duplicate"), [&](FHoloProject& P, holo::ValidationReport& Out)
				{
					NewId = FHoloLayoutOps::Duplicate(P, Sel, FVector3d(0.025, 0, 0));
					if (!NewId.IsValid()) { Out.Error("component.not_found", "Select a component to duplicate."); return false; }
					return true;
				}, R);
				if (NewId.IsValid()) { Ctx->Project->Select(NewId); } else { Report(Ctx, R, TEXT("Duplicate")); }
			}, TAttribute<bool>::CreateLambda([this]() { return Ctx->Project->GetSelection().IsValid(); }))]
			+ SWrapBox::Slot().Padding(2)[HoloUI::Button(T(TEXT("Delete")), T(TEXT("Remove the selected component (Delete key in the layout)")), [this]()
			{
				holo::ValidationReport R;
				if (!Ctx->Project->RemoveComponent(Ctx->Project->GetSelection(), R)) { Report(Ctx, R, TEXT("Delete")); }
			}, TAttribute<bool>::CreateLambda([this]() { return Ctx->Project->GetSelection().IsValid(); }))]
			+ SWrapBox::Slot().Padding(2)[HoloUI::Button(T(TEXT("Align to source axis")), T(TEXT("Move every component onto the optical axis of the first enabled source")), [this]()
			{
				holo::ValidationReport R;
				Ctx->Project->Edit(TEXT("Align to axis"), [](FHoloProject& P, holo::ValidationReport& Out)
				{
					const FHoloComponentCatalog& Cat = FHoloComponentCatalog::Get();
					const FHoloComponent* Src = P.Components.FindByPredicate([&Cat](const FHoloComponent& C) { const FHoloComponentType* Ty = Cat.Find(C.TypeId); return C.bEnabled && Ty && Ty->IsSource(); });
					if (!Src) { Out.Error("layout.no_source", "Add an enabled source first."); return false; }
					TArray<FGuid> Ids;
					for (const FHoloComponent& C : P.Components) { Ids.Add(C.Id); }
					FHoloLayoutOps::AlignToAxisOf(P, Ids, Src->Id);
					return true;
				}, R);
				Report(Ctx, R, TEXT("Align"));
			})]
			+ SWrapBox::Slot().Padding(2)[HoloUI::Button(T(TEXT("Auto-connect")), T(TEXT("Connect components in order along the source axis")), [this]()
			{
				holo::ValidationReport R;
				Ctx->Project->AutoConnect(R);
				Report(Ctx, R, TEXT("Auto-connect"));
			})]
		]
		+ SScrollBox::Slot().Padding(0, 10, 0, 0)[HoloUI::Label(T(TEXT("Component library")), false, 10, true)]
		+ SScrollBox::Slot()[LibraryBox]
	];
	Rebuild();
}

void SHoloProjectExplorer::Rebuild()
{
	using namespace HoloEditorPanelsDetail;
	if (!ListBox.IsValid()) { return; }
	ListBox->ClearChildren();
	const FHoloProject& P = Ctx->Project->GetProject();
	if (P.Components.Num() == 0)
	{
		ListBox->AddSlot().AutoHeight()[HoloUI::Label(T(TEXT("No components yet.")), true, 9)];
	}
	const FHoloComponentCatalog& Cat = FHoloComponentCatalog::Get();
	for (const FHoloComponent& C : P.Components)
	{
		const FGuid Id = C.Id;
		const FHoloComponentType* Type = Cat.Find(C.TypeId);
		const bool bSelected = Ctx->Project->GetSelection() == Id;
		ListBox->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SBorder)
			.BorderImage(FHoloUIStyle::White())
			.BorderBackgroundColor(bSelected ? FHoloUIStyle::Selection() : FLinearColor::Transparent)
			.Padding(2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SCheckBox)
					.ToolTipText(T(TEXT("Enabled: disabled components are ignored by solvers")))
					.IsChecked(C.bEnabled ? ECheckBoxState::Checked : ECheckBoxState::Unchecked)
					.OnCheckStateChanged_Lambda([this, Id](ECheckBoxState S)
					{
						holo::ValidationReport R;
						if (!Ctx->Project->SetEnabled(Id, S == ECheckBoxState::Checked, R)) { Report(Ctx, R, TEXT("Enable")); }
					})
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(4, 0)
				[
					SNew(SButton)
					.ButtonColorAndOpacity(FLinearColor::Transparent)
					.ToolTipText(T(Type ? Type->Description : C.TypeId))
					.OnClicked_Lambda([this, Id]() { Ctx->Project->Select(Id); Ctx->Cue(TEXT("HV_AUD_UI_Hover")); return FReply::Handled(); })
					[
						SNew(STextBlock)
						.Font(FHoloUIStyle::Font(9, bSelected))
						.ColorAndOpacity(FSlateColor(C.bEnabled ? FHoloUIStyle::Text() : FHoloUIStyle::TextDim()))
						.Text(T(FString::Printf(TEXT("%s  (%s, x = %.1f mm)"), *C.Label, Type ? *Type->Category : *C.TypeId, C.Transform.PositionM.X * 1e3)))
					]
				]
			]
		];
	}
}

// --- inspector ----------------------------------------------------------------------------------------------------

void SHoloInspector::Construct(const FArguments& InArgs, FHoloUIContextRef InContext)
{
	BindRefresh(InContext, true, true, false);
	ChildSlot[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(Content, SVerticalBox)]];
	Rebuild();
}

void SHoloInspector::Rebuild()
{
	using namespace HoloEditorPanelsDetail;
	if (!Content.IsValid()) { return; }
	Content->ClearChildren();
	FHoloProjectService& S = *Ctx->Project;
	const FHoloProject& P = S.GetProject();
	const FGuid Sel = S.GetSelection();
	if (ErrorsFor != Sel) { FieldErrors.Reset(); ErrorsFor = Sel; }
	const FHoloComponent* C = P.FindComponent(Sel);

	auto AddField = [this](const FString& Name, const FString& Value, const FString& Hint, TFunction<bool(const FString&, holo::ValidationReport&)> Commit, const FString& Tooltip)
	{
		const FString* Error = FieldErrors.Find(Name);
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		Box->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.45f).VAlign(VAlign_Center)[SNew(STextBlock).Text(T(Name)).ToolTipText(T(Tooltip)).Font(FHoloUIStyle::Font(9)).ColorAndOpacity(FSlateColor(FHoloUIStyle::Text()))]
			+ SHorizontalBox::Slot().FillWidth(0.55f)
			[
				SNew(SEditableTextBox)
				.Text(T(Value))
				.ToolTipText(T(Tooltip + TEXT("\nType a value with or without a unit, then press Enter.")))
				.SelectAllTextWhenFocused(true)
				.OnTextCommitted_Lambda([this, Name, Value, Commit](const FText& NewText, ETextCommit::Type Type)
				{
					if (Type == ETextCommit::OnCleared || NewText.ToString() == Value) { return; }
					holo::ValidationReport R;
					if (!Commit(NewText.ToString(), R))
					{
						FString Msg;
						for (const holo::Diagnostic& D : R.Items) { if (D.Severity == holo::ESeverity::Error) { Msg += UTF8_TO_TCHAR(D.Message.c_str()); Msg += TEXT(" "); } }
						FieldErrors.Add(Name, Msg.IsEmpty() ? FString(TEXT("Rejected.")) : Msg);
						Report(Ctx, R, *Name);
						Rebuild();
					}
					else
					{
						FieldErrors.Remove(Name);
					}
				})
			]
		];
		if (!Hint.IsEmpty()) { Box->AddSlot().AutoHeight()[HoloUI::Label(T(Hint), true, 8)]; }
		if (Error)
		{
			Box->AddSlot().AutoHeight()[SNew(STextBlock).AutoWrapText(true).Font(FHoloUIStyle::Font(8)).ColorAndOpacity(FSlateColor(FHoloUIStyle::SeverityColor(TEXT("error")))).Text(T(TEXT("[!] ") + *Error + TEXT(" The previous value was kept.")))];
		}
		Content->AddSlot().AutoHeight().Padding(0, 2)[Box];
	};

	if (!C)
	{
		Content->AddSlot().AutoHeight()[HoloUI::Label(T(TEXT("Project")), false, 11, true)];
		AddField(TEXT("Name"), P.Name, FString(), [this](const FString& V, holo::ValidationReport& R) { return Ctx->Project->Rename(V, R); }, TEXT("Project name"));
		Content->AddSlot().AutoHeight().Padding(0, 4)[HoloUI::Label(T(FString::Printf(TEXT("File: %s\nSchema %s%s, units %s\n%d components, %d connections, %d experiment records\nCreated %s UTC, modified %s UTC"),
			S.GetFilePath().IsEmpty() ? TEXT("(not saved)") : *S.GetFilePath(), HoloVersion::ProjectSchema,
			P.MigratedFrom.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (migrated from %s)"), *P.MigratedFrom), *P.Units,
			P.Components.Num(), P.Connections.Num(), P.Experiments.Num(), *P.CreatedUtc.ToString(), *P.ModifiedUtc.ToString())), true, 9)];
		if (!P.Description.IsEmpty()) { Content->AddSlot().AutoHeight().Padding(0, 4)[HoloUI::Label(T(P.Description), false, 9)]; }
		Content->AddSlot().AutoHeight().Padding(0, 8)[HoloUI::Label(T(TEXT("Select a component in the layout or the explorer to edit its parameters.")), true, 9)];
		return;
	}

	const FHoloComponentType* Type = FHoloComponentCatalog::Get().Find(C->TypeId);
	const FGuid Id = C->Id;
	Content->AddSlot().AutoHeight()[HoloUI::Label(T(C->Label), false, 11, true)];
	Content->AddSlot().AutoHeight()[HoloUI::Label(T(Type ? FString::Printf(TEXT("%s - %s (%s)"), *Type->Name, *Type->Category, *C->TypeId) : C->TypeId), true, 9)];
	if (Type) { Content->AddSlot().AutoHeight().Padding(0, 2, 0, 6)[HoloUI::Label(T(Type->Description), true, 8)]; }
	AddField(TEXT("Label"), C->Label, FString(), [this, Id](const FString& V, holo::ValidationReport& R) { return Ctx->Project->SetLabel(Id, V, R); }, TEXT("Display name"));

	// Transform in display units (mm, deg); stored in SI.
	const FHoloTransform Tr = C->Transform;
	auto TransformField = [&](const TCHAR* Name, double SIValue, int32 Axis, bool bRotation)
	{
		const FString Shown = bRotation ? FString::Printf(TEXT("%.6g deg"), SIValue) : FHoloUnits::Format(SIValue, TEXT("m"), TEXT("mm"));
		AddField(Name, Shown, FString(), [this, Id, Axis, bRotation](const FString& Text, holo::ValidationReport& R)
		{
			const FHoloComponent* Cur = Ctx->Project->GetProject().FindComponent(Id);
			if (!Cur) { R.Error("component.not_found", "The component no longer exists."); return false; }
			double V = 0;
			FString Err;
			if (!FHoloUnits::Parse(Text, bRotation ? TEXT("deg") : TEXT("mm"), bRotation ? TEXT("deg") : TEXT("m"), V, Err)) { R.Error("param.parse", HoloToStd(Err)); return false; }
			FHoloTransform T2 = Cur->Transform;
			(bRotation ? T2.RotationDeg : T2.PositionM)[Axis] = V;
			return Ctx->Project->SetTransform(Id, T2, R);
		}, bRotation ? TEXT("Rotation in degrees (roll about X, pitch about Y, yaw about Z; right-hand rule)") : TEXT("Position in the bench frame (+X optical axis, +Z up)"));
	};
	Content->AddSlot().AutoHeight().Padding(0, 6, 0, 2)[HoloUI::Label(T(TEXT("Placement")), false, 10, true)];
	TransformField(TEXT("Position X"), Tr.PositionM.X, 0, false);
	TransformField(TEXT("Position Y"), Tr.PositionM.Y, 1, false);
	TransformField(TEXT("Position Z"), Tr.PositionM.Z, 2, false);
	TransformField(TEXT("Yaw"), Tr.RotationDeg.Z, 2, true);
	TransformField(TEXT("Pitch"), Tr.RotationDeg.Y, 1, true);
	TransformField(TEXT("Roll"), Tr.RotationDeg.X, 0, true);

	if (Type)
	{
		Content->AddSlot().AutoHeight().Padding(0, 6, 0, 2)[HoloUI::Label(T(TEXT("Parameters (stored in SI; enter any compatible unit)")), false, 10, true)];
		for (const FHoloParamDef& D : Type->Parameters)
		{
			const FHoloParamValue* V = C->FindParam(D.Name);
			FString Shown;
			if (V)
			{
				if (D.Type == EHoloParamType::Boolean) { Shown = V->bBool ? TEXT("true") : TEXT("false"); }
				else if (D.Type == EHoloParamType::String) { Shown = V->String; }
				else if (D.Type == EHoloParamType::Integer) { Shown = FString::Printf(TEXT("%lld"), static_cast<long long>(V->Number)); }
				else { Shown = FHoloUnits::Format(V->Number, D.Unit, D.DisplayUnit, 6); }
			}
			const FString ParamName = D.Name;
			AddField(D.Name, Shown, TEXT("allowed: ") + D.DescribeRange(), [this, Id, ParamName](const FString& Text, holo::ValidationReport& R)
			{
				return Ctx->Project->SetParameterFromText(Id, ParamName, Text, R);
			}, D.Description);
		}
		// Ports and connections.
		FString Ports;
		for (const FHoloPortDef& Port : Type->Ports)
		{
			FString Target = TEXT("not connected");
			for (const FHoloConnection& Conn : P.Connections)
			{
				const bool bMatch = Port.bIsOutput ? (Conn.FromComponent == Id && Conn.FromPort == Port.Name) : (Conn.ToComponent == Id && Conn.ToPort == Port.Name);
				if (bMatch)
				{
					const FHoloComponent* Other = P.FindComponent(Port.bIsOutput ? Conn.ToComponent : Conn.FromComponent);
					Target = Other ? Other->Label : FString(TEXT("?"));
				}
			}
			Ports += FString::Printf(TEXT("%s %s: %s\n"), Port.bIsOutput ? TEXT("out") : TEXT("in "), *Port.Name, *Target);
		}
		Content->AddSlot().AutoHeight().Padding(0, 6, 0, 2)[HoloUI::Label(T(TEXT("Ports")), false, 10, true)];
		Content->AddSlot().AutoHeight()[HoloUI::Label(T(Ports), true, 9)];
		Content->AddSlot().AutoHeight()[HoloUI::BulletList(T(TEXT("Model assumptions")), Type->Assumptions)];
	}
	AddModelSection(Id);
}

void SHoloInspector::AddModelSection(const FGuid& Id)
{
	using namespace HoloEditorPanelsDetail;
	const FHoloComponent* C = Ctx->Project->GetProject().FindComponent(Id);
	if (!C) { return; }
	Content->AddSlot().AutoHeight().Padding(0, 10, 0, 2)[HoloUI::Label(T(TEXT("Custom 3D model (laboratory visual only)")), false, 10, true)];
	if (const FString* Current = C->Metadata.Find(FHoloModelImport::MetadataKey()))
	{
		const FString* AssetId = C->Metadata.Find(FHoloModelImport::MetadataAssetKey());
		const FHoloAssetRef* Ref = AssetId ? Ctx->Project->GetProject().AssetRefs.FindByPredicate([AssetId](const FHoloAssetRef& A) { return A.AssetId == *AssetId; }) : nullptr;
		Content->AddSlot().AutoHeight()[HoloUI::Label(T(FString::Printf(TEXT("%s\nLicence %s, creator %s"), **Current, Ref ? *Ref->LicenseId : TEXT("?"), Ref ? *Ref->Creator : TEXT("?"))), true, 8)];
		holo::ValidationReport FileCheck;
		if (!FHoloModelImport::LoadCached(*Current, &FileCheck).IsValid())
		{
			// e.g. the project was moved to another machine: the lab shows the catalogue mesh until the file is back.
			Content->AddSlot().AutoHeight().Padding(0, 2)[HoloUI::Label(T(FHoloUIStyle::SeverityTag(TEXT("warning")) +
				TEXT(" The model file is not available or no longer valid; the laboratory shows the catalogue mesh.\n") + HoloToFString(FileCheck.ToText())), false, 8)];
		}
		Content->AddSlot().AutoHeight().HAlign(HAlign_Left)[HoloUI::Button(T(TEXT("Remove custom model")), T(TEXT("Show the catalogue model again (the provenance record is kept)")), [this, Id]()
		{
			holo::ValidationReport R;
			FHoloModelImport::Detach(*Ctx->Project, Id, R);
			Report(Ctx, R, TEXT("Remove model"));
		})];
		return;
	}
	Content->AddSlot().AutoHeight()[HoloUI::Label(T(TEXT("OBJ (metres, +Z up), glTF 2.0 (.gltf/.glb) or binary FBX; glTF and FBX units and axes are converted. Origin at the mount base, +X = optical axis, +Z up. The solver model is not changed.")), true, 8)];
	auto Field = [this](const TCHAR* Hint, FString* Value)
	{
		Content->AddSlot().AutoHeight().Padding(0, 1)
		[
			SNew(SEditableTextBox).HintText(T(Hint)).Text(T(*Value)).OnTextCommitted_Lambda([Value](const FText& V, ETextCommit::Type) { *Value = V.ToString().TrimStartAndEnd().TrimQuotes(); })
		];
	};
	Field(TEXT("Full path of the model file (.obj, .gltf, .glb or .fbx)"), &ModelPath);
	TSharedRef<SWrapBox> Licences = SNew(SWrapBox).UseAllottedSize(true);
	for (const TPair<FString, FString>& L : TArray<TPair<FString, FString>>{ { TEXT("own"), TEXT("My own work") }, { TEXT("CC0-1.0"), TEXT("CC0-1.0") }, { TEXT("CC-BY-4.0"), TEXT("CC-BY-4.0") } })
	{
		const FString Key = L.Key;
		Licences->AddSlot().Padding(1)[HoloUI::Button(T((ModelLicence == Key ? TEXT("[x] ") : TEXT("")) + L.Value), T(TEXT("Licence of the model. NonCommercial and NoDerivatives licences are not accepted.")), [this, Key]() { ModelLicence = Key; Rebuild(); })];
	}
	Content->AddSlot().AutoHeight()[Licences];
	Field(TEXT("Creator"), &ModelCreator);
	Field(TEXT("Source URL where the licence was verified (external models)"), &ModelSourceUrl);
	Field(TEXT("Attribution text (required for CC BY)"), &ModelAttribution);
	Content->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 2)[HoloUI::Button(T(TEXT("Attach model")), T(TEXT("Validate licence and geometry, then show the model on the laboratory bench")), [this, Id]()
	{
		FHoloModelLicence L;
		L.bOwnWork = ModelLicence == TEXT("own");
		L.LicenseId = L.bOwnWork ? FString() : ModelLicence;
		L.Creator = ModelCreator;
		L.SourceUrl = ModelSourceUrl;
		L.AttributionText = ModelAttribution;
		holo::ValidationReport R;
		const bool bOk = FHoloModelImport::AttachModel(*Ctx->Project, Id, ModelPath, L, R);
		ModelStatus.Reset();
		for (const holo::Diagnostic& D : R.Items) { if (D.Severity != holo::ESeverity::Info || bOk) { ModelStatus += UTF8_TO_TCHAR(D.Message.c_str()); ModelStatus += TEXT(" "); } }
		Report(Ctx, R, TEXT("Attach model"));
		Rebuild();
	})];
	if (!ModelStatus.IsEmpty()) { Content->AddSlot().AutoHeight()[HoloUI::Label(T(ModelStatus), true, 8)]; }
}

// --- diagnostics --------------------------------------------------------------------------------------------------

void SHoloDiagnosticsPanel::Construct(const FArguments& InArgs, FHoloUIContextRef InContext)
{
	BindRefresh(InContext, true, false, true);
	ChildSlot[SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(Content, SVerticalBox)]];
	Rebuild();
}

void SHoloDiagnosticsPanel::Rebuild()
{
	using namespace HoloEditorPanelsDetail;
	if (!Content.IsValid()) { return; }
	Content->ClearChildren();
	const FHoloRunRequest& Req = Ctx->Experiments->GetRequest();
	const holo::ValidationReport Pre = Ctx->Experiments->Preflight(Req);
	Content->AddSlot().AutoHeight()[HoloUI::Label(T(FString::Printf(TEXT("Layout check for the next run (%s): %s"), LexToString(Req.Kind), Pre.Ok() ? TEXT("ready") : TEXT("blocked"))), false, 10, true)];
	TArray<FHoloDiagnosticRecord> Items = HoloToDiagnosticRecords(Pre);
	Items.Sort([](const FHoloDiagnosticRecord& A, const FHoloDiagnosticRecord& B) { auto Rank = [](const FString& S) { return S == TEXT("error") ? 0 : S == TEXT("warning") ? 1 : 2; }; return Rank(A.Severity) < Rank(B.Severity); });
	Content->AddSlot().AutoHeight().Padding(0, 2)[HoloUI::DiagnosticList(Items)];
	const holo::ValidationReport& Last = Ctx->Project->GetLastReport();
	if (Last.Items.size() > 0)
	{
		Content->AddSlot().AutoHeight().Padding(0, 8, 0, 2)[HoloUI::Label(T(TEXT("Last edit")), false, 10, true)];
		Content->AddSlot().AutoHeight()[HoloUI::DiagnosticList(HoloToDiagnosticRecords(Last))];
	}
	const TSharedPtr<const FHoloRunResult> R = Ctx->Experiments->GetActiveResult();
	if (R.IsValid())
	{
		Content->AddSlot().AutoHeight().Padding(0, 8, 0, 2)[HoloUI::Label(T(FString::Printf(TEXT("Run '%s' (%s)"), *R->Record.Name, *R->Record.Status)), false, 10, true)];
		Content->AddSlot().AutoHeight()[HoloUI::DiagnosticList(R->Record.Diagnostics)];
	}
}
