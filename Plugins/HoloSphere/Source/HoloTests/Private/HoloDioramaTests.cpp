// 3D hologram display in the central chamber: after a picture hologram, the cinematic view shows the scene's 3D
// models (HV_FAUNA_001, lab_layout.json "hologram_diorama"); the scientific view keeps the numerical reconstruction.
#include "CoreMinimal.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HoloExperimentService.h"
#include "HoloLabActors.h"
#include "HoloLabDirector.h"
#include "HoloLabLayout.h"
#include "HoloProjectService.h"
#include "HoloUIContext.h"
#include "Misc/AutomationTest.h"

#if WITH_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloDioramaTest, "HoloSphere.Laboratory.HologramDiorama3D",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloDioramaTest::RunTest(const FString&)
{
	holo::ValidationReport LR;
	const FHoloLabLayout Layout = FHoloLabLayout::LoadDefault(LR);
	TestEqual(TEXT("diorama models in the layout"), Layout.DioramaModels.Num(), 11);
	TestTrue(TEXT("diorama scale"), Layout.DioramaScale > 0.0f && Layout.DioramaScale <= 1.0f);
	auto CountScene = [&Layout](const TCHAR* Scene) { int32 N = 0; for (const auto& M : Layout.DioramaModels) { N += M.Scenes.Contains(Scene) ? 1 : 0; } return N; };

	TSharedRef<FHoloUIContext> Ctx = MakeShared<FHoloUIContext>();
	Ctx->Project = MakeShared<FHoloProjectService>();
	Ctx->Experiments = MakeShared<FHoloExperimentService>(Ctx->Project.ToSharedRef());
	Ctx->Presentation = MakeShared<FHoloPresentationState>();
	Ctx->Log = MakeShared<FHoloUILog>();
	holo::ValidationReport R0;
	Ctx->Project->NewFromTemplate(TEXT("exp_double_slit"), R0);

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("HoloDioramaWorld"));
	FWorldContext& WC = GEngine->CreateNewWorldContext(EWorldType::Game);
	WC.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	AHoloLabDirector* Director = World->SpawnActor<AHoloLabDirector>();
	Director->Build(Ctx);
	AHoloChamberDisplayActor* Ch = Director->GetChamber();
	if (!TestNotNull(TEXT("chamber"), Ch)) { return false; }
	TestEqual(TEXT("all 3D models loaded"), Ch->GetNumDioramaModels(), Layout.DioramaModels.Num());

	auto Run = [&Ctx](const TCHAR* Target)
	{
		FHoloRunRequest& Q = Ctx->Experiments->EditRequest();
		Q.Kind = EHoloRunKind::CghGeneration;
		Q.CghTarget = Target;
		Q.GridN = 128;
		Q.PitchM = 8e-6;
		Q.CghIterations = 5;
		holo::ValidationReport Rep;
		Ctx->Experiments->RunBlocking(Q, Rep);
	};

	Run(TEXT("wild_world"));
	Ctx->Presentation->Set(EHoloPresentation::Scientific);
	TestFalse(TEXT("scientific view: numerical result, no models"), Ch->IsDioramaVisible());
	TestEqual(TEXT("scientific view: one result panel"), Ch->GetNumVisibleSlices(), 1);
	Ctx->Presentation->Set(EHoloPresentation::Cinematic);
	TestTrue(TEXT("cinematic view: 3D models"), Ch->IsDioramaVisible());
	TestEqual(TEXT("scene"), Ch->GetDioramaScene(), FString(TEXT("wild_world")));
	TestEqual(TEXT("wild world: every model"), Ch->GetNumVisibleDioramaModels(), CountScene(TEXT("wild_world")));
	TestEqual(TEXT("slices hidden behind the models"), Ch->GetNumVisibleSlices(), 0);

	Run(TEXT("t_rex"));
	TestEqual(TEXT("T. rex picture: one model"), Ch->GetNumVisibleDioramaModels(), CountScene(TEXT("t_rex")));
	Run(TEXT("savanna"));
	TestEqual(TEXT("savanna picture: its animals and plants"), Ch->GetNumVisibleDioramaModels(), CountScene(TEXT("savanna")));
	TestTrue(TEXT("savanna has no dinosaurs"), CountScene(TEXT("savanna")) < CountScene(TEXT("wild_world")));

	Run(TEXT("holo_letters"));
	TestFalse(TEXT("pattern holograms have no 3D scene"), Ch->IsDioramaVisible());
	TestTrue(TEXT("pattern: cinematic slices again"), Ch->GetNumVisibleSlices() > 1);

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
