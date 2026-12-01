// Desktop / laboratory parity (QA_CHECKLIST "Desktop/lab data parity", "Scientific/cinematic data separation").
#include "CoreMinimal.h"
#include "Engine/World.h"
#include "HoloCoordinates.h"
#include "HoloExperimentService.h"
#include "HoloLabActors.h"
#include "HoloLabDirector.h"
#include "HoloProjectService.h"
#include "HoloUIContext.h"
#include "Misc/AutomationTest.h"
#include "SHoloPanels.h"

#if WITH_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloLabParityTest, "HoloSphere.Laboratory.DesktopLabParityAndPresentationSeparation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloLabParityTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("HoloParityWorld"));
	FWorldContext& WC = GEngine->CreateNewWorldContext(EWorldType::Game);
	WC.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());

	TSharedRef<FHoloUIContext> Ctx = MakeShared<FHoloUIContext>();
	Ctx->Project = MakeShared<FHoloProjectService>();
	Ctx->Experiments = MakeShared<FHoloExperimentService>(Ctx->Project.ToSharedRef());
	Ctx->Presentation = MakeShared<FHoloPresentationState>();
	Ctx->Log = MakeShared<FHoloUILog>();
	holo::ValidationReport R;
	Ctx->Project->NewFromTemplate(TEXT("exp_lens_focus"), R);

	AHoloLabDirector* Director = World->SpawnActor<AHoloLabDirector>();
	Director->Build(Ctx);
	// The desktop shell's panels and the lab read the same services.
	TSharedRef<SHoloInspector> Inspector = SNew(SHoloInspector, Ctx);

	TestEqual(TEXT("one bench actor per component"), Director->GetNumBenchActors(), Ctx->Project->GetProject().Components.Num());
	// Desktop edit -> lab bench.
	const FGuid Lens = Ctx->Project->GetProject().Components[1].Id;
	FHoloTransform T = Ctx->Project->GetProject().FindComponent(Lens)->Transform;
	T.PositionM.X = 0.137;
	holo::ValidationReport ER;
	TestTrue(TEXT("desktop move"), Ctx->Project->SetTransform(Lens, T, ER));
	const AHoloBenchComponentActor* LensActor = Director->FindBenchActor(Lens);
	TestNotNull(TEXT("lens actor"), LensActor);
	if (LensActor)
	{
		FHoloTransform Base = T;
		Base.PositionM.Z -= 0.125;
		const FVector Expected = Director->BenchToWorld(Base.PositionM);
		TestTrue(*FString::Printf(TEXT("lab position follows desktop edit (%s vs %s)"), *LensActor->GetActorLocation().ToString(), *Expected.ToString()), LensActor->GetActorLocation().Equals(Expected, 1e-3));
	}
	// Desktop add -> lab actor; undo -> actor removed.
	holo::ValidationReport AR;
	const FGuid Added = Ctx->Project->AddComponent(TEXT("mirror.plane"), FVector3d(0.3, 0.05, 0.125), AR);
	TestNotNull(TEXT("added component appears on the bench"), Director->FindBenchActor(Added));
	Ctx->Project->Undo();
	TestNull(TEXT("undo removes it from the bench"), Director->FindBenchActor(Added));
	// Lab selection (look + E) is the canonical selection shared with the desktop.
	Ctx->Project->Select(Lens);
	TestEqual(TEXT("selection shared"), Ctx->Project->GetSelection(), Lens);

	// Scientific / cinematic: toggling presentation never changes the recorded result.
	FHoloRunRequest Req;
	Req.Kind = EHoloRunKind::RayTrace;
	holo::ValidationReport RR;
	const TSharedPtr<const FHoloRunResult> Result = Ctx->Experiments->RunBlocking(Req, RR);
	TestTrue(TEXT("ray run"), Result.IsValid() && Result->Record.Status == TEXT("completed"));
	if (Result.IsValid())
	{
		const FString Before = Result->Record.OutputHash;
		const int32 Segments = Result->Rays.Num();
		Ctx->Presentation->Set(EHoloPresentation::Cinematic);
		TestTrue(TEXT("rays drawn in the lab"), Director->GetNumDrawnRaySegments() > 0);
		TestTrue(TEXT("cinematic chamber shows illustrative slices"), Director->GetChamber() && Director->GetChamber()->GetNumVisibleSlices() > 1);
		Ctx->Presentation->Set(EHoloPresentation::Scientific);
		TestEqual(TEXT("scientific chamber shows one calibrated panel"), Director->GetChamber() ? Director->GetChamber()->GetNumVisibleSlices() : -1, 1);
		TestEqual(TEXT("result unchanged by presentation"), Result->Record.OutputHash, Before);
		TestEqual(TEXT("segments unchanged"), Result->Rays.Num(), Segments);
	}

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
