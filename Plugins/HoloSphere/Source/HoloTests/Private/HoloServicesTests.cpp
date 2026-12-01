// Application-service tests: project lifecycle, validated edits, undo/redo, selection, templates, autosave,
// user settings and the asset licence policy.
#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "HoloAssetRegistry.h"
#include "HoloCoreModule.h"
#include "HoloComponentCatalog.h"
#include "HoloProjectService.h"
#include "HoloTemplates.h"
#include "HoloUserSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloServiceEditsTest, "HoloSphere.Services.Project.ValidatedEditsUndoSelection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloServiceEditsTest::RunTest(const FString&)
{
	FHoloProjectService S;
	int32 Changes = 0;
	S.OnChanged.AddLambda([&Changes](EHoloProjectChange) { ++Changes; });
	FGuid SelectedEvent;
	S.OnSelectionChanged.AddLambda([&SelectedEvent](const FGuid& Id) { SelectedEvent = Id; });

	holo::ValidationReport R;
	const FGuid Lens = S.AddComponent(TEXT("lens.thin"), FVector3d(0.1, 0, 0.125), R);
	TestTrue(TEXT("added"), Lens.IsValid() && S.GetProject().Components.Num() == 1);
	TestTrue(TEXT("dirty"), S.IsDirty());
	TestEqual(TEXT("new component selected"), S.GetSelection(), Lens);
	TestEqual(TEXT("selection event"), SelectedEvent, Lens);

	// Validated before commit: an invalid value is rejected and nothing changes.
	holo::ValidationReport Bad;
	TestFalse(TEXT("f = 0 rejected"), S.SetParameterFromText(Lens, TEXT("focal_length_m"), TEXT("0 mm"), Bad));
	TestTrue(TEXT("reason reported"), Bad.HasCode("param.zero"));
	TestEqual(TEXT("value unchanged"), S.GetProject().FindComponent(Lens)->GetNumber(TEXT("focal_length_m"), 0), 0.1);
	holo::ValidationReport Bad2;
	TestFalse(TEXT("unit mismatch rejected"), S.SetParameterFromText(Lens, TEXT("focal_length_m"), TEXT("3 rad"), Bad2));
	TestTrue(TEXT("parse error code"), Bad2.HasCode("param.parse"));

	holo::ValidationReport Ok;
	TestTrue(TEXT("250 mm accepted"), S.SetParameterFromText(Lens, TEXT("focal_length_m"), TEXT("250 mm"), Ok));
	TestEqual(TEXT("stored in SI"), S.GetProject().FindComponent(Lens)->GetNumber(TEXT("focal_length_m"), 0), 0.25, 1e-15);
	TestEqual(TEXT("undo label"), S.GetUndoLabel(), FString(TEXT("Set focal_length_m")));
	TestTrue(TEXT("undo"), S.Undo());
	TestEqual(TEXT("undone"), S.GetProject().FindComponent(Lens)->GetNumber(TEXT("focal_length_m"), 0), 0.1);
	TestTrue(TEXT("redo"), S.Redo());
	TestEqual(TEXT("redone"), S.GetProject().FindComponent(Lens)->GetNumber(TEXT("focal_length_m"), 0), 0.25, 1e-15);

	// Deleting the selected component clears the selection.
	holo::ValidationReport D;
	TestTrue(TEXT("delete"), S.RemoveComponent(Lens, D));
	TestFalse(TEXT("selection cleared"), S.GetSelection().IsValid());
	TestTrue(TEXT("undo delete restores"), S.Undo() && S.GetProject().FindComponent(Lens) != nullptr);
	TestTrue(TEXT("change events fired"), Changes >= 6);

	// Experiment records survive undo.
	FHoloExperimentRecord Rec;
	Rec.Id = FGuid::NewGuid();
	S.AddExperimentRecord(Rec);
	S.Undo();
	TestNotNull(TEXT("record survives undo"), S.FindExperiment(Rec.Id));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloServiceLifecycleTest, "HoloSphere.Services.Project.TemplateSaveOpenAutosave",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloServiceLifecycleTest::RunTest(const FString&)
{
	const FHoloTemplateLibrary& Lib = FHoloTemplateLibrary::Get();
	TestEqual(TEXT("5 templates"), Lib.GetTemplates().Num(), 5);
	TestEqual(TEXT("5 presets"), Lib.GetPresets().Num(), 5);
	for (const FHoloExperimentTemplate& T : Lib.GetTemplates())
	{
		FHoloProjectService S;
		holo::ValidationReport R;
		TestTrue(*FString::Printf(TEXT("template %s creates a project: %s"), *T.Id, UTF8_TO_TCHAR(R.ToText().c_str())), S.NewFromTemplate(T.Id, R));
		TestEqual(*FString::Printf(TEXT("%s layout size"), *T.Id), S.GetProject().Components.Num(), T.Layout.Num());
		TestEqual(*FString::Printf(TEXT("%s auto-connected chain"), *T.Id), S.GetProject().Connections.Num(), T.Layout.Num() - 1);
		for (const FString& Req : T.RequiredComponents)
		{
			TestTrue(*FString::Printf(TEXT("%s contains %s"), *T.Id, *Req), S.GetProject().Components.ContainsByPredicate([&Req](const FHoloComponent& C) { return C.TypeId == Req; }));
		}
	}
	FHoloProjectService S;
	holo::ValidationReport R;
	S.NewFromTemplate(TEXT("exp_double_slit"), R);
	holo::ValidationReport NoPath;
	TestFalse(TEXT("save without path asks for Save As"), S.Save(NoPath) || !NoPath.HasCode("save.no_path"));
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("AutomationTests/Services"));
	const FString Path = Dir / TEXT("double_slit.holo.json");
	holo::ValidationReport SR;
	TestTrue(TEXT("save as"), S.SaveAs(Path, SR));
	TestFalse(TEXT("clean after save"), S.IsDirty());
	const FHoloProject Saved = S.GetProject();
	FHoloProjectService S2;
	const FHoloLoadResult LR = S2.Open(Path);
	TestTrue(TEXT("reopen"), LR.bSuccess);
	TestTrue(TEXT("same design after reopen"), S2.GetProject().Components == Saved.Components && S2.GetProject().Connections == Saved.Connections);
	// Autosave writes only when dirty and never changes the file path or dirty flag.
	holo::ValidationReport AR;
	const FString AutoDir = Dir / TEXT("Autosave");
	IFileManager::Get().DeleteDirectory(*AutoDir, false, true);
	TestTrue(TEXT("autosave clean is no-op"), S2.Autosave(AutoDir, AR));
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(AutoDir / TEXT("*.holo.json")), true, false);
	TestEqual(TEXT("nothing written when clean"), Files.Num(), 0);
	holo::ValidationReport ER;
	S2.Rename(TEXT("Renamed study"), ER);
	TestTrue(TEXT("autosave dirty"), S2.Autosave(AutoDir, AR));
	IFileManager::Get().FindFiles(Files, *(AutoDir / TEXT("*.holo.json")), true, false);
	TestEqual(TEXT("autosave written"), Files.Num(), 1);
	TestTrue(TEXT("still dirty"), S2.IsDirty());
	TestEqual(TEXT("path unchanged"), S2.GetFilePath(), Path);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloSettingsSanitizeTest, "HoloSphere.Services.Settings.Sanitize",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloSettingsSanitizeTest::RunTest(const FString&)
{
	UHoloUserSettings* S = NewObject<UHoloUserSettings>();
	S->UIScale = 10.0f;
	S->MasterVolume = -1.0f;
	S->MusicVolume = std::numeric_limits<float>::quiet_NaN();
	S->FieldOfViewDegrees = 400.0f;
	S->Sanitize();
	TestEqual(TEXT("ui scale clamped"), S->UIScale, 2.0f);
	TestEqual(TEXT("volume clamped"), S->MasterVolume, 0.0f);
	TestEqual(TEXT("NaN replaced by default"), S->MusicVolume, 0.3f);
	TestEqual(TEXT("fov clamped"), S->FieldOfViewDegrees, 110.0f);
	S->SetBusVolume(EHoloAudioBus::UI, 0.25f);
	TestEqual(TEXT("bus volume"), S->GetBusVolume(EHoloAudioBus::UI), 0.25f);
	for (int32 I = 0; I < 15; ++I) { S->AddRecentProject(FString::Printf(TEXT("p%d.holo.json"), I)); }
	TestEqual(TEXT("recent capped"), S->RecentProjects.Num(), 10);
	TestEqual(TEXT("most recent first"), S->RecentProjects[0], FString(TEXT("p14.holo.json")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloAssetPolicyTest, "HoloSphere.Services.AssetRegistry.LicencePolicy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloAssetPolicyTest::RunTest(const FString&)
{
	FHoloAssetRecord Good;
	Good.AssetId = TEXT("HV_TEST_001");
	Good.Name = TEXT("Test");
	Good.AssetType = TEXT("3d_model");
	Good.SourceType = TEXT("original");
	Good.LicenseId = TEXT("Project-Original");
	Good.DateVerifiedUtc = TEXT("2026-12-01T00:00:00Z");
	holo::ValidationReport R;
	FHoloAssetRegistry::ValidateRecord(Good, R);
	TestTrue(TEXT("original asset ok"), R.Ok());

	auto Expect = [this](FHoloAssetRecord A, const char* Code)
	{
		holo::ValidationReport X;
		FHoloAssetRegistry::ValidateRecord(A, X);
		TestTrue(*FString::Printf(TEXT("expected %s"), UTF8_TO_TCHAR(Code)), X.HasCode(Code));
	};
	FHoloAssetRecord NC = Good; NC.LicenseId = TEXT("CC-BY-NC-4.0"); Expect(NC, "asset.license");
	FHoloAssetRecord ND = Good; ND.LicenseId = TEXT("CC-BY-ND-4.0"); Expect(ND, "asset.license");
	FHoloAssetRecord Unknown = Good; Unknown.LicenseId = TEXT(""); Expect(Unknown, "asset.license");
	FHoloAssetRecord By = Good; By.LicenseId = TEXT("CC-BY-4.0"); Expect(By, "asset.attribution");
	FHoloAssetRecord Ext = Good; Ext.SourceType = TEXT("external"); Ext.LicenseId = TEXT("CC0-1.0"); Expect(Ext, "asset.source_url");
	FHoloAssetRecord NoDate = Good; NoDate.DateVerifiedUtc.Reset(); Expect(NoDate, "asset.date");

	FHoloAssetRegistry Reg;
	holo::ValidationReport RR;
	TestFalse(TEXT("import refused without licence"), Reg.RegisterExternal(Unknown, RR));
	holo::ValidationReport RR2;
	FHoloAssetRecord Cc0 = Ext; Cc0.SourceUrl = TEXT("https://example.org/asset");
	TestTrue(TEXT("CC0 import accepted"), Reg.RegisterExternal(Cc0, RR2));
	TestTrue(TEXT("notices list it"), Reg.BuildThirdPartyNotices().Contains(TEXT("HV_TEST_001")));

	// The shipped registry (Tools/Validation/build_asset_registry.py) loads and every record passes the in-app policy.
	FString Json;
	TestTrue(TEXT("shipped registry readable"), FFileHelper::LoadFileToString(Json, *FPaths::Combine(FHoloCoreModule::GetPluginDataDir(), TEXT("asset_registry.json"))));
	FHoloAssetRegistry Shipped;
	holo::ValidationReport SR;
	const bool bLoaded = Shipped.LoadFromJson(Json, SR);
	TestTrue(*FString::Printf(TEXT("shipped registry passes the policy: %s"), UTF8_TO_TCHAR(SR.ToText().c_str())), bLoaded && !SR.HasErrors());
	TestTrue(TEXT("models, materials, sounds and data recorded"), Shipped.GetRecords().Num() >= 75);
	TestNotNull(TEXT("material library recorded"), Shipped.FindByUePath(TEXT("/Game/Materials/MI_HV_InstrumentGray")));
	TestNotNull(TEXT("master material recorded"), Shipped.FindByUePath(TEXT("/Game/Materials/M_HV_Master_Opaque")));
	return true;
}

#endif
