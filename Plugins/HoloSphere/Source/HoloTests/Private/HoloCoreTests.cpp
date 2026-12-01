// Integration tests for HoloCore (UE-side): catalogue, persistence, migration, validation, path safety, undo/redo, units.
#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "HoloComponentCatalog.h"
#include "HoloEditHistory.h"
#include "HoloPathSafety.h"
#include "HoloProjectSerializer.h"
#include "HoloUnits.h"
#include "HoloVersion.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_AUTOMATION_TESTS

namespace HoloCoreTestUtil
{
	static FHoloProject MakeSampleProject(const FHoloComponentCatalog& Cat)
	{
		FHoloProject P = FHoloProject::CreateNew(TEXT("Double Slit Study"));
		FHoloComponent Src, Slit, Screen;
		Cat.MakeDefaultComponent(TEXT("source.plane_wave"), Src);
		Cat.MakeDefaultComponent(TEXT("aperture.double_slit"), Slit);
		Cat.MakeDefaultComponent(TEXT("plane.observation"), Screen);
		Src.Transform.PositionM = FVector3d(0, 0, 0.125);
		Slit.Transform.PositionM = FVector3d(0.05, 0, 0.125);
		Screen.Transform.PositionM = FVector3d(0.55, 0, 0.125);
		Screen.Transform.RotationDeg = FVector3d(0.0, 0.0, 12.5);
		Src.SetNumber(TEXT("wavelength_m"), 5.32e-7);
		Slit.Metadata.Add(TEXT("group"), TEXT("apertures"));
		P.Components = { Src, Slit, Screen };
		P.Connections.Add({ Src.Id, TEXT("beam_out"), Slit.Id, TEXT("beam_in") });
		P.Connections.Add({ Slit.Id, TEXT("beam_out"), Screen.Id, TEXT("beam_in") });
		FHoloExperimentRecord E;
		E.Id = FGuid::NewGuid();
		E.Name = TEXT("run 1");
		E.SolverId = TEXT("wave.fresnel_single_fft");
		E.SolverVersion = TEXT("1.0.0");
		E.Precision = TEXT("float64_cpu_reference");
		E.Seed = 1234567;
		E.Status = TEXT("completed");
		E.ValidationState = TEXT("within_tolerance");
		E.InputHash = FHoloProjectSerializer::Sha256Hex(TEXT("input"));
		E.OutputHash = FHoloProjectSerializer::Sha256Hex(TEXT("output"));
		E.SettingsJson = TEXT("{\"distance_m\":0.5,\"grid\":{\"nx\":1024}}");
		E.StartedUtc = FDateTime(2026, 12, 1, 10, 0, 0);
		E.CompletedUtc = FDateTime(2026, 12, 1, 10, 0, 2);
		E.DurationSeconds = 2.25;
		E.Metrics.Add({ TEXT("fringe_spacing_m"), 1.064e-3, true, TEXT("m"), TEXT("") });
		E.Metrics.Add({ TEXT("relative_l2_error"), 0.0, false, TEXT(""), TEXT("reference norm is zero") });
		E.Diagnostics.Add({ TEXT("warning"), TEXT("wave.sampling.example"), TEXT("example") });
		E.Sidecars.Add({ TEXT("results/run1_field.holofield"), FHoloProjectSerializer::Sha256Hex(TEXT("x")), 42, TEXT("output field") });
		P.Experiments.Add(E);
		return P;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloCatalogLoadsTest, "HoloSphere.Core.Catalog.LoadsAndDefaultsValidate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloCatalogLoadsTest::RunTest(const FString&)
{
	const FHoloComponentCatalog& Cat = FHoloComponentCatalog::Get();
	TestTrue(TEXT("catalogue loaded"), Cat.IsLoaded());
	TestEqual(TEXT("17 component types (15 from COMPONENT_LIBRARY_SPEC + ray bundle + double slit)"), Cat.GetTypes().Num(), 17);
	// Every type referenced by the experiment templates must exist (fixes audit finding 6.1).
	for (const TCHAR* Id : { TEXT("source.plane_wave"), TEXT("aperture.rectangular"), TEXT("plane.observation"), TEXT("aperture.double_slit"),
		TEXT("source.ray_bundle"), TEXT("lens.thin"), TEXT("sensor.intensity"), TEXT("source.gaussian"), TEXT("modulator.phase") })
	{
		TestNotNull(*FString::Printf(TEXT("type %s exists"), Id), Cat.Find(Id));
	}
	for (const FHoloComponentType& T : Cat.GetTypes())
	{
		FHoloComponent C;
		TestTrue(TEXT("default component"), Cat.MakeDefaultComponent(T.TypeId, C));
		holo::ValidationReport R;
		Cat.ValidateComponent(C, R);
		TestTrue(*FString::Printf(TEXT("default %s validates: %s"), *T.TypeId, UTF8_TO_TCHAR(R.ToText().c_str())), R.Ok());
		TestTrue(*FString::Printf(TEXT("%s has ports"), *T.TypeId), T.Ports.Num() > 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloComponentValidationTest, "HoloSphere.Core.Catalog.RejectsInvalidParameters",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloComponentValidationTest::RunTest(const FString&)
{
	const FHoloComponentCatalog& Cat = FHoloComponentCatalog::Get();
	auto Expect = [this, &Cat](const TCHAR* Type, TFunctionRef<void(FHoloComponent&)> Edit, const char* Code)
	{
		FHoloComponent C;
		Cat.MakeDefaultComponent(Type, C);
		Edit(C);
		holo::ValidationReport R;
		Cat.ValidateComponent(C, R);
		TestTrue(*FString::Printf(TEXT("%s: expected %s, got:\n%s"), Type, UTF8_TO_TCHAR(Code), UTF8_TO_TCHAR(R.ToText().c_str())), !R.Ok() && R.HasCode(Code));
	};
	Expect(TEXT("source.plane_wave"), [](FHoloComponent& C) { C.SetNumber(TEXT("wavelength_m"), 0.0); }, "param.out_of_range");
	Expect(TEXT("source.plane_wave"), [](FHoloComponent& C) { C.SetNumber(TEXT("wavelength_m"), -5e-7); }, "param.out_of_range");
	Expect(TEXT("source.plane_wave"), [](FHoloComponent& C) { C.SetNumber(TEXT("wavelength_m"), std::numeric_limits<double>::quiet_NaN()); }, "param.non_finite");
	Expect(TEXT("lens.thin"), [](FHoloComponent& C) { C.SetNumber(TEXT("focal_length_m"), 0.0); }, "param.zero");
	Expect(TEXT("splitter.ideal"), [](FHoloComponent& C) { C.SetNumber(TEXT("transmission"), 0.7); C.SetNumber(TEXT("reflection"), 0.5); }, "component.rule");
	Expect(TEXT("aperture.double_slit"), [](FHoloComponent& C) { C.SetNumber(TEXT("slit_width_m"), 3e-4); }, "component.rule");
	Expect(TEXT("sensor.intensity"), [](FHoloComponent& C) { C.SetNumber(TEXT("width_px"), 12.5); }, "param.not_integer");
	Expect(TEXT("mirror.plane"), [](FHoloComponent& C) { C.SetNumber(TEXT("reflectivity"), 1.2); }, "param.out_of_range");
	Expect(TEXT("mirror.plane"), [](FHoloComponent& C) { C.Parameters.Add(TEXT("reflectivity"), FHoloParamValue::MakeString(TEXT("high"))); }, "param.type");
	Expect(TEXT("mirror.plane"), [](FHoloComponent& C) { C.Transform.PositionM.X = std::numeric_limits<double>::infinity(); }, "component.transform_non_finite");
	Expect(TEXT("no.such_type"), [](FHoloComponent& C) { C.TypeId = TEXT("no.such_type"); C.Id = FGuid::NewGuid(); }, "component.unknown_type");
	// Equality edge of T + R <= 1 (lossless splitter) is allowed.
	FHoloComponent S;
	Cat.MakeDefaultComponent(TEXT("splitter.ideal"), S);
	S.SetNumber(TEXT("transmission"), 0.3);
	S.SetNumber(TEXT("reflection"), 0.7);
	holo::ValidationReport R;
	Cat.ValidateComponent(S, R);
	TestTrue(TEXT("T + R = 1 is valid"), R.Ok());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloProjectRoundTripTest, "HoloSphere.Core.Persistence.SaveCloseReopenRoundTrip",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloProjectRoundTripTest::RunTest(const FString&)
{
	const FHoloComponentCatalog& Cat = FHoloComponentCatalog::Get();
	const FHoloProject P = HoloCoreTestUtil::MakeSampleProject(Cat);
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("AutomationTests"), TEXT("HoloCore")));
	IFileManager::Get().MakeDirectory(*Dir, true);
	const FString Path = FPaths::Combine(Dir, TEXT("roundtrip.holo.json"));
	holo::ValidationReport SaveReport;
	TestTrue(*FString::Printf(TEXT("save ok: %s"), UTF8_TO_TCHAR(SaveReport.ToText().c_str())), FHoloProjectSerializer::SaveToFile(P, Path, Cat, SaveReport));

	FHoloProject Loaded;
	const FHoloLoadResult LR = FHoloProjectSerializer::LoadFromFile(Path, Loaded, Cat);
	TestTrue(*FString::Printf(TEXT("load ok: %s"), UTF8_TO_TCHAR(LR.Report.ToText().c_str())), LR.bSuccess);
	TestFalse(TEXT("not migrated"), LR.bMigrated);
	TestEqual(TEXT("id"), Loaded.ProjectId, P.ProjectId);
	TestEqual(TEXT("name"), Loaded.Name, P.Name);
	TestTrue(TEXT("components identical (bit-exact doubles)"), Loaded.Components == P.Components);
	TestTrue(TEXT("connections identical"), Loaded.Connections == P.Connections);
	TestEqual(TEXT("experiments"), Loaded.Experiments.Num(), 1);
	if (Loaded.Experiments.Num() == 1)
	{
		const FHoloExperimentRecord& A = P.Experiments[0];
		const FHoloExperimentRecord& B = Loaded.Experiments[0];
		TestEqual(TEXT("seed"), B.Seed, A.Seed);
		TestEqual(TEXT("input hash"), B.InputHash, A.InputHash);
		TestEqual(TEXT("metric value"), B.Metrics[0].Value, A.Metrics[0].Value);
		TestFalse(TEXT("undefined metric stays undefined"), B.Metrics[1].bDefined);
		TestEqual(TEXT("sidecar"), B.Sidecars[0].RelativePath, A.Sidecars[0].RelativePath);
		TestEqual(TEXT("timestamps"), B.CompletedUtc, A.CompletedUtc);
		TestEqual(TEXT("settings canonical"), B.SettingsJson, FString(TEXT("{\"distance_m\":0.5,\"grid\":{\"nx\":1024}}")));
	}
	// Saving the loaded project again produces identical content (stable serialisation).
	TestEqual(TEXT("stable re-serialisation"), FHoloProjectSerializer::ToJsonString(Loaded), FHoloProjectSerializer::ToJsonString(P));
	// A second save keeps a backup of the previous file.
	holo::ValidationReport R2;
	FHoloProjectSerializer::SaveToFile(Loaded, Path, Cat, R2);
	TestTrue(TEXT("backup written"), IFileManager::Get().FileExists(*(Path + TEXT(".bak"))));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloProjectMigrationTest, "HoloSphere.Core.Persistence.MigratesPackageDraftSchema",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloProjectMigrationTest::RunTest(const FString&)
{
	// The illustrative format of ARCHITECTURE/PROJECT_FILE_FORMAT.md (schema 1.0.0) with real UUIDs.
	const FString Draft = TEXT(R"({
	  "schema_version": "1.0.0",
	  "project_id": "6f1c2e2a-6d0b-4a59-9d58-6a3a1a2b3c4d",
	  "name": "Double Slit Study",
	  "units": "SI",
	  "components": [
	    { "id": "0a7d4a0e-8f43-4a8e-8a7e-1b2c3d4e5f60", "type_id": "source.coherent_gaussian",
	      "transform": { "position_m": [0.0, 0.0, 0.0], "rotation_deg": [0.0, 0.0, 0.0] },
	      "parameters": { "wavelength_m": 532e-9, "beam_waist_m": 0.0005 } }
	  ],
	  "experiments": [], "asset_refs": [],
	  "metadata": { "created_utc": "2026-11-30T12:00:00Z", "modified_utc": "2026-11-30T12:00:00Z", "application_version": "0.1.0" }
	})");
	const FHoloComponentCatalog& Cat = FHoloComponentCatalog::Get();
	FHoloProject P;
	const FHoloLoadResult LR = FHoloProjectSerializer::FromJsonString(Draft, P, Cat);
	TestTrue(*FString::Printf(TEXT("draft loads: %s"), UTF8_TO_TCHAR(LR.Report.ToText().c_str())), LR.bSuccess);
	TestTrue(TEXT("migrated"), LR.bMigrated);
	TestEqual(TEXT("migrated from"), P.MigratedFrom, FString(TEXT("1.0.0")));
	if (P.Components.Num() == 1)
	{
		TestEqual(TEXT("type renamed"), P.Components[0].TypeId, FString(TEXT("source.gaussian")));
		TestEqual(TEXT("waist renamed"), P.Components[0].GetNumber(TEXT("waist_radius_m"), -1), 0.0005);
		TestNull(TEXT("old param removed"), P.Components[0].FindParam(TEXT("beam_waist_m")));
		TestTrue(TEXT("missing params defaulted"), P.Components[0].FindParam(TEXT("amplitude")) != nullptr);
	}
	TestEqual(TEXT("saved as current schema"), P.SchemaVersion, FString(HoloVersion::ProjectSchema));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloProjectRejectsTest, "HoloSphere.Core.Persistence.RejectsInvalidFiles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloProjectRejectsTest::RunTest(const FString&)
{
	const FHoloComponentCatalog& Cat = FHoloComponentCatalog::Get();
	const FHoloProject Good = HoloCoreTestUtil::MakeSampleProject(Cat);
	const FString GoodJson = FHoloProjectSerializer::ToJsonString(Good);
	auto ExpectFail = [this, &Cat](const FString& Json, const char* Code)
	{
		FHoloProject P;
		const FHoloLoadResult LR = FHoloProjectSerializer::FromJsonString(Json, P, Cat);
		TestTrue(*FString::Printf(TEXT("expected failure %s, got:\n%s"), UTF8_TO_TCHAR(Code), UTF8_TO_TCHAR(LR.Report.ToText().c_str())), !LR.bSuccess && LR.Report.HasCode(Code));
	};
	ExpectFail(TEXT("not json"), "project.parse");
	ExpectFail(TEXT("{}"), "project.schema_missing");
	ExpectFail(GoodJson.Replace(TEXT("\"1.1.0\""), TEXT("\"2.0.0\"")), "project.schema_major");
	ExpectFail(GoodJson.Replace(TEXT("\"1.1.0\""), TEXT("\"1.x\"")), "project.schema_invalid");
	FHoloProject BadUnits = Good;
	BadUnits.Units = TEXT("imperial");
	ExpectFail(FHoloProjectSerializer::ToJsonString(BadUnits), "project.units");
	FHoloProject BadWavelength = Good;
	BadWavelength.Components[0].SetNumber(TEXT("wavelength_m"), -1.0);
	ExpectFail(FHoloProjectSerializer::ToJsonString(BadWavelength), "param.out_of_range");
	ExpectFail(GoodJson.Replace(TEXT("results/run1_field.holofield"), TEXT("../../evil.bin")), "experiment.sidecar_path");
	ExpectFail(GoodJson.Replace(TEXT("\"beam_in\""), TEXT("\"no_port\"")), "connection.to_port");
	// Duplicate component IDs.
	FHoloProject Dup = Good;
	Dup.Components[1].Id = Dup.Components[0].Id;
	Dup.Connections.Reset();
	ExpectFail(FHoloProjectSerializer::ToJsonString(Dup), "project.duplicate_id");
	// Newer minor version loads read-only and refuses plain save.
	FHoloProject Newer;
	const FHoloLoadResult LR = FHoloProjectSerializer::FromJsonString(GoodJson.Replace(TEXT("\"1.1.0\""), TEXT("\"1.7.0\"")), Newer, Cat);
	TestTrue(TEXT("newer minor loads"), LR.bSuccess && Newer.bReadOnlyNewerSchema && LR.Report.HasCode("project.schema_newer"));
	holo::ValidationReport SR;
	TestFalse(TEXT("read-only refuses save"), FHoloProjectSerializer::SaveToFile(Newer, FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("AutomationTests/x.holo.json")), Cat, SR));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloPathSafetyTest, "HoloSphere.Core.PathSafety",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloPathSafetyTest::RunTest(const FString&)
{
	TestTrue(TEXT("plain"), FHoloPathSafety::IsSafeRelativePath(TEXT("results/run1/field.holofield")));
	TestTrue(TEXT("backslash"), FHoloPathSafety::IsSafeRelativePath(TEXT("results\\a.bin")));
	for (const TCHAR* Bad : { TEXT("../x"), TEXT("a/../../x"), TEXT("/etc/passwd"), TEXT("C:/x"), TEXT("C:x"), TEXT("\\\\server\\share"), TEXT("a//b"),
		TEXT("a/./b"), TEXT("file.txt:stream"), TEXT("CON"), TEXT("nul.txt"), TEXT("a/COM1.log"), TEXT("bad*name"), TEXT(""), TEXT("trailing./x") })
	{
		TestFalse(*FString::Printf(TEXT("unsafe: %s"), Bad), FHoloPathSafety::IsSafeRelativePath(Bad));
	}
	FString Abs;
	const FString Base = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir());
	TestTrue(TEXT("resolves inside"), FHoloPathSafety::ResolveInside(Base, TEXT("a/b.bin"), Abs) && Abs.StartsWith(Base));
	TestFalse(TEXT("escape refused"), FHoloPathSafety::ResolveInside(Base, TEXT("../b.bin"), Abs));
	TestTrue(TEXT("project path"), FHoloPathSafety::IsAcceptableProjectFilePath(Base / TEXT("p.holo.json")));
	TestFalse(TEXT("wrong extension"), FHoloPathSafety::IsAcceptableProjectFilePath(Base / TEXT("p.json")));
	TestFalse(TEXT("device namespace"), FHoloPathSafety::IsAcceptableProjectFilePath(TEXT("\\\\.\\PhysicalDrive0.holo.json")));
	TestFalse(TEXT("relative refused"), FHoloPathSafety::IsAcceptableProjectFilePath(TEXT("p.holo.json")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloEditHistoryTest, "HoloSphere.Core.UndoRedo.DesignEditsOnly",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloEditHistoryTest::RunTest(const FString&)
{
	const FHoloComponentCatalog& Cat = FHoloComponentCatalog::Get();
	FHoloProject P = HoloCoreTestUtil::MakeSampleProject(Cat);
	const FHoloProject Original = P;
	FHoloEditHistory H(3);
	const FGuid LensId = FGuid::NewGuid();
	TestTrue(TEXT("add lens"), H.Apply(P, TEXT("Add lens"), [&](FHoloProject& X) { FHoloComponent L; Cat.MakeDefaultComponent(TEXT("lens.thin"), L); L.Id = LensId; X.Components.Add(L); return true; }));
	TestTrue(TEXT("move"), H.Apply(P, TEXT("Move lens"), [&](FHoloProject& X) { X.FindComponent(LensId)->Transform.PositionM.X = 0.3; return true; }));
	TestFalse(TEXT("rejected edit rolls back"), H.Apply(P, TEXT("Bad"), [&](FHoloProject& X) { X.Components.Reset(); return false; }));
	TestEqual(TEXT("rollback restored components"), P.Components.Num(), 4);
	TestTrue(TEXT("no-op not recorded"), H.Apply(P, TEXT("No-op"), [](FHoloProject&) { return true; }) && H.NumUndo() == 2);
	// An experiment recorded after the edits must survive undo.
	FHoloExperimentRecord NewRun;
	NewRun.Id = FGuid::NewGuid();
	P.Experiments.Add(NewRun);
	TestEqual(TEXT("undo label"), H.GetUndoLabel(), FString(TEXT("Move lens")));
	TestTrue(TEXT("undo move"), H.Undo(P) && P.FindComponent(LensId)->Transform.PositionM.X == 0.0);
	TestTrue(TEXT("undo add"), H.Undo(P) && P.FindComponent(LensId) == nullptr);
	TestTrue(TEXT("design restored"), P.Components == Original.Components && P.Connections == Original.Connections);
	TestEqual(TEXT("experiments untouched by undo"), P.Experiments.Num(), 2);
	TestTrue(TEXT("redo add"), H.Redo(P) && P.FindComponent(LensId) != nullptr);
	TestTrue(TEXT("new edit clears redo"), H.Apply(P, TEXT("Rename"), [](FHoloProject& X) { X.Name = TEXT("Renamed"); return true; }) && !H.CanRedo());
	// Depth limit of 3.
	for (int32 I = 0; I < 5; ++I) { H.Apply(P, TEXT("n"), [I](FHoloProject& X) { X.Name = FString::Printf(TEXT("N%d"), I); return true; }); }
	TestEqual(TEXT("depth capped"), H.NumUndo(), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloUnitsTest, "HoloSphere.Core.Units",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloUnitsTest::RunTest(const FString&)
{
	double V = 0;
	FString Err;
	TestTrue(TEXT("532 nm"), FHoloUnits::Parse(TEXT("532 nm"), TEXT("nm"), TEXT("m"), V, Err) && FMath::IsNearlyEqual(V, 5.32e-7, 1e-20));
	TestTrue(TEXT("bare number uses display unit"), FHoloUnits::Parse(TEXT("532"), TEXT("nm"), TEXT("m"), V, Err) && FMath::IsNearlyEqual(V, 5.32e-7, 1e-20));
	TestTrue(TEXT("0.532um"), FHoloUnits::Parse(TEXT("0.532um"), TEXT("nm"), TEXT("m"), V, Err) && FMath::IsNearlyEqual(V, 5.32e-7, 1e-20));
	TestTrue(TEXT("scientific SI"), FHoloUnits::Parse(TEXT("5.32e-7 m"), TEXT("nm"), TEXT("m"), V, Err) && FMath::IsNearlyEqual(V, 5.32e-7, 1e-20));
	TestTrue(TEXT("degrees to rad"), FHoloUnits::Parse(TEXT("90 deg"), TEXT("rad"), TEXT("rad"), V, Err) && FMath::IsNearlyEqual(V, UE_DOUBLE_PI / 2, 1e-12));
	TestTrue(TEXT("percent to ratio"), FHoloUnits::Parse(TEXT("50 %"), TEXT("ratio"), TEXT("ratio"), V, Err) && FMath::IsNearlyEqual(V, 0.5, 1e-15));
	TestFalse(TEXT("incompatible unit"), FHoloUnits::Parse(TEXT("5 rad"), TEXT("nm"), TEXT("m"), V, Err));
	TestFalse(TEXT("unknown unit"), FHoloUnits::Parse(TEXT("5 furlong"), TEXT("nm"), TEXT("m"), V, Err));
	TestFalse(TEXT("garbage"), FHoloUnits::Parse(TEXT("abc"), TEXT("nm"), TEXT("m"), V, Err));
	TestFalse(TEXT("empty"), FHoloUnits::Parse(TEXT(""), TEXT("nm"), TEXT("m"), V, Err));
	TestFalse(TEXT("overflow"), FHoloUnits::Parse(TEXT("1e400"), TEXT("nm"), TEXT("m"), V, Err));
	TestEqual(TEXT("format"), FHoloUnits::Format(5.32e-7, TEXT("m"), TEXT("nm")), FString(TEXT("532 nm")));
	TestEqual(TEXT("format mm"), FHoloUnits::Format(0.1, TEXT("m"), TEXT("mm")), FString(TEXT("100 mm")));
	// Transform convention: yaw +90 deg turns the optical axis from +X to +Y (right-handed, Z up).
	FHoloTransform T;
	T.RotationDeg = FVector3d(0, 0, 90);
	const holo::Vec3 A = T.GetAxis();
	TestTrue(TEXT("yaw 90 -> +Y"), FMath::IsNearlyEqual(A.X, 0.0, 1e-12) && FMath::IsNearlyEqual(A.Y, 1.0, 1e-12));
	T.RotationDeg = FVector3d(0, 90, 0);
	const holo::Vec3 B = T.GetAxis();
	TestTrue(TEXT("pitch +90 about +Y -> -Z (right-hand rule)"), FMath::IsNearlyEqual(B.Z, -1.0, 1e-12));
	return true;
}

#endif
