// Experiment integration tests (Milestones 03, 05, 10): template -> run -> record -> sweep -> compare -> report.
#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "HoloComponentCatalog.h"
#include "HoloExperimentRunner.h"
#include "HoloExperimentService.h"
#include "HoloLayout.h"
#include "HoloProjectService.h"
#include "HoloProjectSerializer.h"
#include "HoloTemplates.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

#if WITH_AUTOMATION_TESTS

namespace HoloExperimentsTestUtil
{
	static FHoloProject MakeTemplateProject(const TCHAR* TemplateId)
	{
		FHoloProject P;
		holo::ValidationReport R;
		FHoloTemplateLibrary::Get().CreateProject(TemplateId, FHoloComponentCatalog::Get(), P, R);
		FHoloLayoutOps::AutoConnectChain(P, FHoloComponentCatalog::Get(), R);
		return P;
	}

	static FHoloRunRequest RayRequest()
	{
		FHoloRunRequest R;
		R.Kind = EHoloRunKind::RayTrace;
		R.TemplateId = TEXT("exp_lens_focus");
		return R;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloRayRunTest, "HoloSphere.Experiments.RayTrace.LensFocusTemplateWithinTolerance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloRayRunTest::RunTest(const FString&)
{
	using namespace HoloExperimentsTestUtil;
	const FHoloProject P = MakeTemplateProject(TEXT("exp_lens_focus"));
	const holo::ValidationReport Pre = FHoloExperimentRunner::Preflight(P, RayRequest());
	TestTrue(*FString::Printf(TEXT("preflight ok: %s"), UTF8_TO_TCHAR(Pre.ToText().c_str())), Pre.Ok());
	const TSharedRef<FHoloRunResult> R = FHoloExperimentRunner::Execute(P, RayRequest());
	TestEqual(TEXT("completed"), R->Record.Status, FString(TEXT("completed")));
	TestEqual(TEXT("validated against thin-lens equation and energy invariant"), R->Record.ValidationState, FString(TEXT("within_tolerance")));
	const FHoloMetricRecord* Focus = R->FindMetric(TEXT("focus.best_axial_distance"));
	TestTrue(TEXT("focus measured at lens + f = 0.2 m"), Focus && Focus->bDefined && FMath::IsNearlyEqual(Focus->Value, 0.2, 1e-9));
	const FHoloMetricRecord* Err = R->FindMetric(TEXT("reference.focus_error"));
	TestTrue(TEXT("focus error recorded"), Err && Err->Value <= 1e-9);
	TestTrue(TEXT("rays for display"), R->Rays.Num() > 0);
	TestTrue(TEXT("hit map image"), R->Images.Num() == 1 && R->Images[0].IsValid());
	TestEqual(TEXT("solver id"), R->Record.SolverId, FString(TEXT("ray.nonsequential_cpu")));
	TestEqual(TEXT("input hash length"), R->Record.InputHash.Len(), 64);
	TestEqual(TEXT("output hash length"), R->Record.OutputHash.Len(), 64);
	TestTrue(TEXT("environment recorded"), R->Record.Environment.Contains(TEXT("Unreal Engine")));
	TestTrue(TEXT("assumptions exposed"), R->Assumptions.Num() > 0);
	// Reproducibility: same inputs -> same hashes.
	const TSharedRef<FHoloRunResult> R2 = FHoloExperimentRunner::Execute(P, RayRequest());
	TestEqual(TEXT("deterministic output"), R2->Record.OutputHash, R->Record.OutputHash);
	TestEqual(TEXT("same input hash"), R2->Record.InputHash, R->Record.InputHash);
	// The record round-trips through the project file format.
	FHoloProject WithRecord = P;
	WithRecord.Experiments.Add(R->Record);
	FHoloProject Loaded;
	const FHoloLoadResult LR = FHoloProjectSerializer::FromJsonString(FHoloProjectSerializer::ToJsonString(WithRecord), Loaded, FHoloComponentCatalog::Get());
	TestTrue(TEXT("record persists"), LR.bSuccess && Loaded.Experiments.Num() == 1 && Loaded.Experiments[0].OutputHash == R->Record.OutputHash);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloRayInvalidTest, "HoloSphere.Experiments.RayTrace.InvalidInputsAndCancellation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloRayInvalidTest::RunTest(const FString&)
{
	using namespace HoloExperimentsTestUtil;
	// No source.
	FHoloProject Empty = FHoloProject::CreateNew(TEXT("empty"));
	TestTrue(TEXT("no source blocks the run"), FHoloExperimentRunner::Preflight(Empty, RayRequest()).HasCode("layout.no_source"));
	const TSharedRef<FHoloRunResult> Failed = FHoloExperimentRunner::Execute(Empty, RayRequest());
	TestEqual(TEXT("failed run is recorded as failed"), Failed->Record.Status, FString(TEXT("failed")));
	TestTrue(TEXT("failure diagnostics recorded"), Failed->Record.Diagnostics.Num() > 0);
	// Wave-only component in a ray run.
	FHoloProject P = MakeTemplateProject(TEXT("exp_lens_focus"));
	FHoloLayoutOps::AddComponent(P, FHoloComponentCatalog::Get(), TEXT("aperture.double_slit"), FVector3d(0.05, 0, 0.125));
	TestTrue(TEXT("double slit rejected by ray solver"), FHoloExperimentRunner::Preflight(P, RayRequest()).HasCode("layout.unsupported_in_domain"));
	// Cancellation before start.
	const FHoloProject Good = MakeTemplateProject(TEXT("exp_lens_focus"));
	holo::CancellationToken Token;
	Token.Cancel();
	const TSharedRef<FHoloRunResult> Cancelled = FHoloExperimentRunner::Execute(Good, RayRequest(), &Token);
	TestEqual(TEXT("cancelled"), Cancelled->Record.Status, FString(TEXT("cancelled")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloSweepCompareReportTest, "HoloSphere.Experiments.SweepCompareReport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloSweepCompareReportTest::RunTest(const FString&)
{
	using namespace HoloExperimentsTestUtil;
	const FHoloProject P = MakeTemplateProject(TEXT("exp_lens_focus"));
	FHoloRunRequest R = RayRequest();
	R.SweepParameter = TEXT("sensor.intensity/position_x_m");
	R.SweepValues = { 0.18, 0.19, 0.2, 0.21, 0.22 };
	const TSharedRef<FHoloRunResult> S = FHoloExperimentRunner::Execute(P, R);
	TestEqual(TEXT("sweep completed"), S->Record.Status, FString(TEXT("completed")));
	TestEqual(TEXT("5 point records"), S->ChildRecords.Num(), 5);
	TestTrue(TEXT("shared sweep id"), S->ChildRecords.Num() == 5 && S->ChildRecords[0].SweepId == S->Record.SweepId && !S->Record.SweepId.IsEmpty());
	const FHoloPlotSeries* Curve = S->Plots.FindByPredicate([](const FHoloPlotSeries& X) { return X.Name.EndsWith(TEXT("rms_spot_radius")); });
	TestTrue(TEXT("rms spot vs sensor position curve"), Curve && Curve->X.Num() == 5);
	if (Curve && Curve->Y.Num() == 5)
	{
		// The spot is smallest at the focal plane (x = 0.2 m) and grows symmetrically on both sides.
		TestTrue(TEXT("minimum at focus"), Curve->Y[2] < Curve->Y[1] && Curve->Y[2] < Curve->Y[3] && Curve->Y[2] < 1e-9);
		TestTrue(TEXT("symmetric defocus"), FMath::IsNearlyEqual(Curve->Y[0], Curve->Y[4], 1e-9 + Curve->Y[0] * 1e-6));
	}
	// Repeatable sweep: same per-point output hashes.
	const TSharedRef<FHoloRunResult> S2 = FHoloExperimentRunner::Execute(P, R);
	bool bSame = S2->ChildRecords.Num() == S->ChildRecords.Num();
	for (int32 I = 0; bSame && I < S->ChildRecords.Num(); ++I) { bSame = S->ChildRecords[I].OutputHash == S2->ChildRecords[I].OutputHash; }
	TestTrue(TEXT("repeatable sweep"), bSame);
	// Compare the in-focus and the defocused point.
	const FHoloRunComparison Cmp = FHoloRunComparison::Compare(S->ChildRecords[2], S->ChildRecords[4]);
	TestFalse(TEXT("inputs differ"), Cmp.bSameInputs);
	TestTrue(TEXT("rows"), Cmp.Rows.Num() > 5);
	// Report export.
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("AutomationTests/Report"));
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	TArray<FHoloExperimentRecord> Records = S->ChildRecords;
	Records.Add(S->Record);
	holo::ValidationReport ER;
	TestTrue(TEXT("export"), FHoloReportExporter::ExportAll(P, Records, Dir, ER));
	TestTrue(TEXT("report.md"), IFileManager::Get().FileExists(*(Dir / TEXT("report.md"))));
	TestTrue(TEXT("metrics.csv has rows"), FHoloReportExporter::MetricsToCsv(Records).Contains(TEXT("focus.best_axial_distance")));
	TestTrue(TEXT("markdown mentions validation"), FHoloReportExporter::ToMarkdown(P, Records).Contains(TEXT("within_tolerance")));
	// Invalid sweeps are rejected before running.
	FHoloRunRequest Bad = R;
	Bad.SweepParameter = TEXT("nothing/at_all");
	const TSharedRef<FHoloRunResult> BadRun = FHoloExperimentRunner::Execute(P, Bad);
	TestEqual(TEXT("bad sweep target fails"), BadRun->Record.Status, FString(TEXT("failed")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloExperimentServiceTest, "HoloSphere.Experiments.Service.AsyncRunRecordsAndSnapshots",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloExperimentServiceTest::RunTest(const FString&)
{
	TSharedRef<FHoloProjectService> Project = MakeShared<FHoloProjectService>();
	holo::ValidationReport R;
	Project->NewFromTemplate(TEXT("exp_lens_focus"), R);
	TSharedRef<FHoloExperimentService> Exp = MakeShared<FHoloExperimentService>(Project);
	int32 Finished = 0;
	Exp->OnFinished.AddLambda([&Finished](TSharedPtr<const FHoloRunResult>) { ++Finished; });
	FHoloRunRequest Req;
	Req.Kind = EHoloRunKind::RayTrace;
	holo::ValidationReport SR;
	TestTrue(TEXT("async start"), Exp->Start(Req, SR));
	TestTrue(TEXT("running"), Exp->IsRunning());
	// The design is copied at launch: an edit during the run must not affect the result.
	const FString InputBefore = FHoloProjectSerializer::CanonicalJson(FHoloProjectSerializer::DesignToJson(Project->GetProject()));
	holo::ValidationReport ER;
	Project->Rename(TEXT("edited during run"), ER);
	Project->SetParameter(Project->GetProject().Components[1].Id, TEXT("focal_length_m"), FHoloParamValue::MakeNumber(0.05), ER);
	holo::ValidationReport Busy;
	TestFalse(TEXT("second start refused while busy"), Exp->Start(Req, Busy));
	Exp->WaitForCompletion();
	TestFalse(TEXT("finished"), Exp->IsRunning());
	TestEqual(TEXT("one finished event"), Finished, 1);
	const TSharedPtr<const FHoloRunResult> Result = Exp->GetLatest();
	TestTrue(TEXT("result published"), Result.IsValid());
	if (Result.IsValid())
	{
		TestEqual(TEXT("snapshot used the pre-edit design"), Result->Record.InputSnapshotJson, InputBefore);
		TestNotNull(TEXT("record appended to project"), Project->FindExperiment(Result->RunId));
		TestEqual(TEXT("active result"), Exp->GetActiveResult()->RunId, Result->RunId);
	}
	// Blocking run for headless tools.
	holo::ValidationReport BR;
	const TSharedPtr<const FHoloRunResult> Blocking = Exp->RunBlocking(Req, BR);
	TestTrue(TEXT("blocking run"), Blocking.IsValid() && Blocking->Record.Status == TEXT("completed"));
	TestEqual(TEXT("two records"), Project->GetProject().Experiments.Num(), 2);
	return true;
}

#endif
