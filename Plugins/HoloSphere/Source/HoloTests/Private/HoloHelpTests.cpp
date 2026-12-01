// In-app help: Help (F1) / first-start welcome panel, the bundled offline guide and video, and the one-click
// "first experiment" and "dinosaur hologram" actions.
#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "HoloExperimentService.h"
#include "HoloProjectService.h"
#include "HoloResults.h"
#include "HoloUIContext.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "SHoloDesktopShell.h"

#if WITH_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloHelpTest, "HoloSphere.UI.HelpWelcomeAndGuide",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloHelpTest::RunTest(const FString&)
{
	// The offline guide ships with the application (staged by HoloSphereVirtual.Build.cs).
	const FString Dir = SHoloDesktopShell::GetGuideDir();
	TestTrue(TEXT("guide page"), FPaths::FileExists(Dir / TEXT("index.html")));
	TestTrue(TEXT("video guide"), IFileManager::Get().FileSize(*(Dir / TEXT("video/holosphere_video_guide_720p.mp4"))) > 1000000);
	TArray<FString> Images;
	IFileManager::Get().FindFiles(Images, *(Dir / TEXT("img/*.jpg")), true, false);
	TestTrue(TEXT("guide screenshots"), Images.Num() >= 6);
	FString Html;
	FFileHelper::LoadFileToString(Html, *(Dir / TEXT("index.html")));
	for (const FString& I : Images) { TestTrue(*FString::Printf(TEXT("page uses %s"), *I), Html.Contains(TEXT("img/") + I)); }
	FString Err;
	TestFalse(TEXT("missing guide file reported"), SHoloDesktopShell::OpenGuideFile(TEXT("no_such_page.html"), Err));
	TestTrue(TEXT("with a reason"), Err.Contains(TEXT("missing")));

	// The shell's help actions on a fresh context (no settings: no first-start welcome).
	TSharedRef<FHoloUIContext> Ctx = MakeShared<FHoloUIContext>();
	Ctx->Project = MakeShared<FHoloProjectService>();
	Ctx->Experiments = MakeShared<FHoloExperimentService>(Ctx->Project.ToSharedRef());
	Ctx->Presentation = MakeShared<FHoloPresentationState>();
	Ctx->Log = MakeShared<FHoloUILog>();
	TSharedRef<SHoloDesktopShell> Shell = SNew(SHoloDesktopShell, Ctx);
	Shell->OpenDialog(SHoloDesktopShell::EDialog::Help);
	Shell->OpenDialog(SHoloDesktopShell::EDialog::Welcome);
	Shell->OpenDialog(SHoloDesktopShell::EDialog::None);
	TestTrue(TEXT("first experiment template"), Shell->CreateFromTemplate(TEXT("exp_double_slit")) && Ctx->Project->GetProject().Components.Num() == 3);
	TestTrue(TEXT("wave run prepared"), Ctx->Experiments->GetRequest().Kind == EHoloRunKind::WavePropagation);
	TestFalse(TEXT("unknown template refused"), Shell->CreateFromTemplate(TEXT("exp_unicorn")));

	Shell->ShowDinosaurHologram();
	Ctx->Experiments->WaitForCompletion();
	const FHoloComponent* Slm = Ctx->Project->GetProject().Components.FindByPredicate([](const FHoloComponent& C) { return C.TypeId == TEXT("modulator.phase"); });
	TestTrue(TEXT("hologram sized 512 x 512"), Slm && Slm->GetInteger(TEXT("pixels_x"), 0) == 512 && Slm->GetInteger(TEXT("pixels_y"), 0) == 512);
	const TSharedPtr<const FHoloRunResult> R = Ctx->Experiments->GetLatestOfKind(EHoloRunKind::CghGeneration);
	TestTrue(TEXT("dinosaur hologram computed"), R.IsValid() && R->Record.Status == TEXT("completed") && R->Record.SettingsJson.Contains(TEXT("wild_world")));
	const FHoloMetricRecord* Corr = R.IsValid() ? R->FindMetric(TEXT("pearson_correlation")) : nullptr;
	TestTrue(TEXT("dinosaur picture rebuilt"), Corr && Corr->bDefined && Corr->Value > 0.8);
	const FHoloImageProduct* Img = R.IsValid() ? R->FindImage(TEXT("reconstruction")) : nullptr;
	TestTrue(TEXT("reconstruction image 512 wide"), Img && Img->Width == 512);
	return true;
}

#endif
