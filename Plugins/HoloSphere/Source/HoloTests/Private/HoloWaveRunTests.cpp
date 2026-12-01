// End-to-end wave / CGH / research runs on the canonical templates (Milestones 04, 05, 07, 09).
#include "CoreMinimal.h"
#include "HoloComponentCatalog.h"
#include "HoloExperimentRunner.h"
#include "HoloLayout.h"
#include "HoloTemplates.h"
#include "Misc/AutomationTest.h"

#if WITH_AUTOMATION_TESTS

namespace HoloWaveRunTestUtil
{
	static FHoloProject Template(const TCHAR* Id, FHoloRunRequest& OutReq)
	{
		FHoloProject P;
		holo::ValidationReport R;
		const FHoloTemplateLibrary& Lib = FHoloTemplateLibrary::Get();
		Lib.CreateProject(Id, FHoloComponentCatalog::Get(), P, R);
		FHoloLayoutOps::AutoConnectChain(P, FHoloComponentCatalog::Get(), R);
		const FHoloExperimentTemplate* T = Lib.FindTemplate(Id);
		OutReq = FHoloRunRequest();
		OutReq.TemplateId = Id;
		OutReq.Kind = T->Solver.StartsWith(TEXT("cgh")) ? EHoloRunKind::CghGeneration : EHoloRunKind::WavePropagation;
		OutReq.WaveMethod = T->Solver.StartsWith(TEXT("wave.")) ? T->Solver.Mid(5) : FString(TEXT("auto"));
		if (T->GridWidth > 0) { OutReq.GridN = T->GridWidth; }
		if (T->GridPitchM > 0) { OutReq.PitchM = T->GridPitchM; }
		return P;
	}

	static const FHoloMetricRecord* Metric(const FHoloRunResult& R, const TCHAR* Name) { return R.FindMetric(Name); }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloDoubleSlitRunTest, "HoloSphere.Experiments.Wave.DoubleSlitMatchesFraunhofer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloDoubleSlitRunTest::RunTest(const FString&)
{
	using namespace HoloWaveRunTestUtil;
	FHoloRunRequest Req;
	const FHoloProject P = Template(TEXT("exp_double_slit"), Req);
	const TSharedRef<FHoloRunResult> R = FHoloExperimentRunner::Execute(P, Req);
	for (const FHoloMetricRecord& M : R->Record.Metrics) { if (M.Name.StartsWith(TEXT("reference")) || M.Name.StartsWith(TEXT("measured"))) { AddInfo(FString::Printf(TEXT("%s = %.9g %s"), *M.Name, M.Value, *M.Note)); } }
	TestEqual(TEXT("completed"), R->Record.Status, FString(TEXT("completed")));
	TestEqual(TEXT("matches the Fraunhofer double-slit reference"), R->Record.ValidationState, FString(TEXT("within_tolerance")));
	TestEqual(TEXT("single-FFT Fresnel"), R->Record.SolverId, FString(TEXT("wave.fresnel_single_fft")));
	const FHoloMetricRecord* Expected = Metric(*R, TEXT("reference.fringe_spacing"));
	const FHoloMetricRecord* Measured = Metric(*R, TEXT("measured.fringe_spacing"));
	const FHoloMetricRecord* Pitch = Metric(*R, TEXT("output.pitch"));
	TestTrue(TEXT("fringe spacing lambda z / d = 1.064 mm"), Expected && FMath::IsNearlyEqual(Expected->Value, 5.32e-7 * 0.5 / 2.5e-4, 1e-12));
	TestTrue(TEXT("measured spacing within one output pixel"), Expected && Measured && Pitch && FMath::Abs(Measured->Value - Expected->Value) <= Pitch->Value);
	TestTrue(TEXT("intensity, amplitude, phase images"), R->Images.Num() == 3 && R->FindImage(TEXT("phase")) && R->FindImage(TEXT("phase"))->bIsPhase);
	TestTrue(TEXT("simulated + dashed reference profile"), R->Plots.Num() == 2 && R->Plots[1].bReference);
	TestTrue(TEXT("assumptions exposed"), R->Assumptions.Num() > 0 && R->Limitations.Num() > 0);
	// The original package preset (transfer-function Fresnel at this distance) must be flagged before running.
	FHoloRunRequest Tf = Req;
	Tf.WaveMethod = TEXT("fresnel_transfer_function");
	const holo::ValidationReport Pre = FHoloExperimentRunner::Preflight(P, Tf);
	TestTrue(*FString::Printf(TEXT("aliasing warned for the package preset:\n%s"), UTF8_TO_TCHAR(Pre.ToText().c_str())), Pre.Count(holo::ESeverity::Warning) > 0);
	// Auto selects a valid method by itself (no silent fallback: the choice is recorded).
	FHoloRunRequest Auto = Req;
	Auto.WaveMethod = TEXT("auto");
	const TSharedRef<FHoloRunResult> RA = FHoloExperimentRunner::Execute(P, Auto);
	for (const FHoloDiagnosticRecord& D : RA->Record.Diagnostics) { AddInfo(FString::Printf(TEXT("auto diag [%s] %s: %s"), *D.Severity, *D.Code, *D.Message)); }
	TestEqual(TEXT("auto completes"), RA->Record.Status, FString(TEXT("completed")));
	TestTrue(TEXT("auto choice recorded"), RA->Record.Diagnostics.ContainsByPredicate([](const FHoloDiagnosticRecord& D) { return D.Code == TEXT("wave.auto_method"); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloSingleSlitGaussianRunTest, "HoloSphere.Experiments.Wave.SingleSlitAndGaussianReferences",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloSingleSlitGaussianRunTest::RunTest(const FString&)
{
	using namespace HoloWaveRunTestUtil;
	FHoloRunRequest Req;
	const FHoloProject Slit = Template(TEXT("exp_single_slit"), Req);
	const TSharedRef<FHoloRunResult> RS = FHoloExperimentRunner::Execute(Slit, Req);
	TestEqual(TEXT("single slit within tolerance"), RS->Record.ValidationState, FString(TEXT("within_tolerance")));
	FHoloRunRequest GReq;
	const FHoloProject Gauss = Template(TEXT("exp_gaussian_propagation"), GReq);
	const TSharedRef<FHoloRunResult> RG = FHoloExperimentRunner::Execute(Gauss, GReq);
	TestEqual(TEXT("gaussian completed"), RG->Record.Status, FString(TEXT("completed")));
	TestEqual(TEXT("gaussian matches analytic beam"), RG->Record.ValidationState, FString(TEXT("within_tolerance")));
	const FHoloMetricRecord* L2 = Metric(*RG, TEXT("reference.relative_l2_error"));
	TestTrue(TEXT("relative L2 error < 1e-3"), L2 && L2->bDefined && L2->Value < 1e-3);
	// Invalid grid settings are rejected before running.
	FHoloRunRequest Bad = GReq;
	Bad.PitchM = -1.0;
	TestTrue(TEXT("negative pitch rejected"), FHoloExperimentRunner::Preflight(Gauss, Bad).HasCode("wave.pitch"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloCghRunTest, "HoloSphere.Experiments.Cgh.FourierGerchbergSaxtonTemplate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloCghRunTest::RunTest(const FString&)
{
	using namespace HoloWaveRunTestUtil;
	FHoloRunRequest Req;
	const FHoloProject P = Template(TEXT("exp_cgh_fourier_gs"), Req);
	Req.CghIterations = 20;
	Req.Seed = 7;
	const TSharedRef<FHoloRunResult> R = FHoloExperimentRunner::Execute(P, Req);
	TestEqual(TEXT("completed"), R->Record.Status, FString(TEXT("completed")));
	TestEqual(TEXT("GS invariant holds"), R->Record.ValidationState, FString(TEXT("within_tolerance")));
	TestTrue(TEXT("phase map + reconstruction + target"), R->FindImage(TEXT("phase_map")) && R->FindImage(TEXT("reconstruction")) && R->FindImage(TEXT("target")));
	TestTrue(TEXT("SLM size from the project (256)"), R->FindImage(TEXT("phase_map")) && R->FindImage(TEXT("phase_map"))->Width == 256);
	const FHoloMetricRecord* Corr = Metric(*R, TEXT("pearson_correlation"));
	TestTrue(TEXT("reconstruction correlates with the target"), Corr && Corr->bDefined && Corr->Value > 0.8);
	TestFalse(TEXT("disclaimer shown"), R->Disclaimer.IsEmpty());
	const TSharedRef<FHoloRunResult> R2 = FHoloExperimentRunner::Execute(P, Req);
	TestEqual(TEXT("same seed -> identical output"), R2->Record.OutputHash, R->Record.OutputHash);
	Req.Seed = 8;
	const TSharedRef<FHoloRunResult> R3 = FHoloExperimentRunner::Execute(P, Req);
	TestNotEqual(TEXT("different seed -> different output"), R3->Record.OutputHash, R->Record.OutputHash);
	FHoloRunRequest Bad = Req;
	Bad.CghTarget = TEXT("unicorn");
	TestTrue(TEXT("unknown target rejected"), FHoloExperimentRunner::Preflight(P, Bad).HasCode("cgh.target"));
	// Picture targets (original artwork): the default is the dinosaur wild world; each rebuilds as a hologram.
	TestEqual(TEXT("default picture is the wild world"), FHoloRunRequest().CghTarget, FString(TEXT("wild_world")));
	for (const TCHAR* Picture : { TEXT("t_rex"), TEXT("savanna") })
	{
		FHoloRunRequest Pic = Req;
		Pic.CghTarget = Picture;
		const TSharedRef<FHoloRunResult> RP = FHoloExperimentRunner::Execute(P, Pic);
		const FHoloMetricRecord* PC = Metric(*RP, TEXT("pearson_correlation"));
		TestTrue(*FString::Printf(TEXT("%s hologram rebuilds the picture"), Picture), RP->Record.Status == TEXT("completed") && PC && PC->bDefined && PC->Value > 0.8);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloResearchRunTest, "HoloSphere.Experiments.Research.FocalStackLightFieldMultiPlane",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloResearchRunTest::RunTest(const FString&)
{
	const FHoloComponentCatalog& Cat = FHoloComponentCatalog::Get();
	FHoloProject P = FHoloProject::CreateNew(TEXT("focus"));
	FHoloLayoutOps::AddComponent(P, Cat, TEXT("source.plane_wave"), FVector3d(0, 0, 0.125));
	const FGuid Lens = FHoloLayoutOps::AddComponent(P, Cat, TEXT("lens.thin"), FVector3d(0.05, 0, 0.125));
	P.FindComponent(Lens)->SetNumber(TEXT("focal_length_m"), 0.1);
	P.FindComponent(Lens)->SetNumber(TEXT("aperture_radius_m"), 1e-3);
	FHoloLayoutOps::AddComponent(P, Cat, TEXT("plane.observation"), FVector3d(0.25, 0, 0.125));
	FHoloRunRequest R;
	R.Kind = EHoloRunKind::FocalStack;
	R.GridN = 256;
	R.PitchM = 1e-5;
	R.WaveMethod = TEXT("auto");
	R.StackStartM = 0.05;
	R.StackEndM = 0.15;
	R.StackPlanes = 21;
	const TSharedRef<FHoloRunResult> FS = FHoloExperimentRunner::Execute(P, R);
	TestEqual(*FString::Printf(TEXT("focal stack completed: %s"), FS->Record.Diagnostics.Num() ? *FS->Record.Diagnostics[0].Message : TEXT("")), FS->Record.Status, FString(TEXT("completed")));
	TestEqual(TEXT("focus at f within one step"), FS->Record.ValidationState, FString(TEXT("within_tolerance")));
	TestFalse(TEXT("scope label"), FS->ScopeLabel.IsEmpty());

	FHoloRunRequest L;
	L.Kind = EHoloRunKind::LightField;
	const TSharedRef<FHoloRunResult> LF = FHoloExperimentRunner::Execute(P, L);
	TestEqual(TEXT("light field completed"), LF->Record.Status, FString(TEXT("completed")));
	TestEqual(TEXT("sharpest refocus at a scene point depth"), LF->Record.ValidationState, FString(TEXT("within_tolerance")));
	TestFalse(TEXT("light field scope label"), LF->ScopeLabel.IsEmpty());

	FHoloRunRequest M;
	M.Kind = EHoloRunKind::MultiPlaneCgh;
	M.CghIterations = 10;
	const TSharedRef<FHoloRunResult> MP = FHoloExperimentRunner::Execute(P, M);
	TestEqual(TEXT("multi-plane completed"), MP->Record.Status, FString(TEXT("completed")));
	TestEqual(TEXT("each layer best at its own depth"), MP->Record.ValidationState, FString(TEXT("within_tolerance")));
	TestEqual(TEXT("phase map + 3 reconstructions"), MP->Images.Num(), 4);
	return true;
}

#endif
