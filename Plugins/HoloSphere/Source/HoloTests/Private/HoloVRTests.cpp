// VR mode (ADR-016) without a headset: rig switching, pointer, captions, refusal with a reason, and the XR input
// mappings that OpenXR turns into actions. Behaviour inside a real headset is not covered (no runtime on the test PC).
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "CoreMinimal.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/InputSettings.h"
#include "HoloLabGameFramework.h"
#include "Misc/AutomationTest.h"

#if WITH_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHoloVRModeTest, "HoloSphere.Laboratory.VRRigInputAndFallback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FHoloVRModeTest::RunTest(const FString&)
{
	// 1. Without an OpenXR runtime and headset, VR is refused with a reason the user can act on.
	FString Why;
	if (!AHoloLabPlayerController::IsVRAvailable(&Why))
	{
		TestTrue(TEXT("refusal has a reason"), Why.Len() > 20);
	}
	else
	{
		AddInfo(TEXT("A headset is available on this machine; refusal path not exercised."));
	}

	// 2. Rig switching on a spawned pawn.
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("HoloVRWorld"));
	FWorldContext& WC = GEngine->CreateNewWorldContext(EWorldType::Game);
	WC.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	AHoloLabPawn* P = World->SpawnActor<AHoloLabPawn>(FVector(0, 0, 200), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("pawn"), P)) { return false; }
	auto Find = [P](const TCHAR* Name) -> UPrimitiveComponent*
	{
		TArray<UPrimitiveComponent*> All;
		P->GetComponents<UPrimitiveComponent>(All);
		UPrimitiveComponent* const* F = All.FindByPredicate([Name](const UPrimitiveComponent* C) { return C->GetName() == Name; });
		return F ? *F : nullptr;
	};
	UPrimitiveComponent* Beam = Find(TEXT("PointerBeam"));
	UPrimitiveComponent* Caption = Find(TEXT("VRCaption"));
	TestTrue(TEXT("VR visuals exist"), Beam && Caption && Find(TEXT("LeftHandMesh")) && Find(TEXT("RightHandMesh")));
	TestFalse(TEXT("desktop rig by default"), P->IsVRRig());
	TestFalse(TEXT("beam hidden on the desktop"), Beam && Beam->IsVisible());
	FVector O, D;
	TestFalse(TEXT("no pointer ray on the desktop"), P->GetPointerRay(O, D));
	TestTrue(TEXT("desktop camera on the capsule"), P->GetCamera()->GetAttachParent() == P->GetCapsuleComponent());

	P->SetVRRig(true);
	TestTrue(TEXT("VR rig"), P->IsVRRig());
	TestTrue(TEXT("camera follows the headset"), P->GetCamera()->bLockToHmd && !P->GetCamera()->bUsePawnControlRotation);
	TestTrue(TEXT("camera on the floor origin"), P->GetCamera()->GetAttachParent() != P->GetCapsuleComponent() &&
		FMath::IsNearlyEqual(P->GetCamera()->GetAttachParent()->GetRelativeLocation().Z, -P->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
	TestTrue(TEXT("beam visible in VR"), Beam && Beam->IsVisible());
	TestTrue(TEXT("pointer ray in VR"), P->GetPointerRay(O, D) && FMath::IsNearlyEqual(D.Size(), 1.0, 1e-3));
	P->SetVRCaption(TEXT("Station: its screen shows the current results."));
	TestTrue(TEXT("caption shown in the headset"), Caption && Caption->IsVisible());
	P->TickVR(8.0f);
	TestFalse(TEXT("caption fades after a few seconds"), Caption && Caption->IsVisible());

	P->SetVRRig(false);
	TestFalse(TEXT("back to the desktop rig"), P->IsVRRig());
	TestTrue(TEXT("camera back on the capsule"), P->GetCamera()->GetAttachParent() == P->GetCapsuleComponent());
	TestTrue(TEXT("eye height restored"), FMath::IsNearlyEqual(P->GetCamera()->GetRelativeLocation().Z, 70.0));
	TestTrue(TEXT("mouse look restored"), P->GetCamera()->bUsePawnControlRotation && !P->GetCamera()->bLockToHmd);
	TestFalse(TEXT("beam hidden again"), Beam && Beam->IsVisible());
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);

	// 3. Every XR mapping names a key the engine knows, for Touch, Index and Mixed Reality controllers.
	const UInputSettings* Input = UInputSettings::GetInputSettings();
	for (const TCHAR* Name : { TEXT("XR_Select"), TEXT("XR_Teleport"), TEXT("XR_Presentation"), TEXT("XR_Demonstration"), TEXT("XR_Back") })
	{
		TArray<FInputActionKeyMapping> M;
		Input->GetActionMappingByName(Name, M);
		TestTrue(*FString::Printf(TEXT("%s mapped"), Name), M.Num() >= 3);
		for (const FInputActionKeyMapping& K : M) { TestTrue(*FString::Printf(TEXT("%s key %s valid"), Name, *K.Key.ToString()), K.Key.IsValid()); }
	}
	for (const TCHAR* Name : { TEXT("XR_Turn"), TEXT("XR_Nudge"), TEXT("XR_MoveForward"), TEXT("XR_MoveRight") })
	{
		TArray<FInputAxisKeyMapping> M;
		Input->GetAxisMappingByName(Name, M);
		TestEqual(*FString::Printf(TEXT("%s mapped for three controller families"), Name), M.Num(), 3);
		for (const FInputAxisKeyMapping& K : M) { TestTrue(*FString::Printf(TEXT("%s key %s valid"), Name, *K.Key.ToString()), K.Key.IsValid() && K.Key.IsAxis1D()); }
	}
	return true;
}

#endif
