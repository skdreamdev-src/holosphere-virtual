#include "HoloLabGameFramework.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "MotionControllerComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "HoloAudioSubsystem.h"
#include "HoloCoreModule.h"
#include "HoloLabActors.h"
#include "HoloLabDirector.h"
#include "HoloLayout.h"
#include "HoloProjectSubsystem.h"
#include "HoloUIStyle.h"
#include "HoloUserSettings.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "SHoloDesktopShell.h"
#include "SHoloLab.h"
#include "UnrealClient.h"
#include "Widgets/SWeakWidget.h"

// --- pawn ---------------------------------------------------------------------------------------------------------

AHoloLabPawn::AHoloLabPawn()
{
	GetCapsuleComponent()->InitCapsuleSize(35.0f, 90.0f);
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0, 0, 70)); // eye height ~1.6 m
	Camera->bUsePawnControlRotation = true;
	bUseControllerRotationYaw = true;
	GetCharacterMovement()->MaxWalkSpeed = 200.0f;
	GetCharacterMovement()->BrakingDecelerationWalking = 2000.0f;

	// VR rig (ADR-016), inactive and hidden until SetVRRig(true).
	VROrigin = CreateDefaultSubobject<USceneComponent>(TEXT("VROrigin"));
	VROrigin->SetupAttachment(GetCapsuleComponent());
	LeftHand = CreateDefaultSubobject<UMotionControllerComponent>(TEXT("LeftHand"));
	LeftHand->SetupAttachment(VROrigin);
	LeftHand->SetTrackingMotionSource(FName(TEXT("LeftAim")));
	RightHand = CreateDefaultSubobject<UMotionControllerComponent>(TEXT("RightHand"));
	RightHand->SetupAttachment(VROrigin);
	RightHand->SetTrackingMotionSource(FName(TEXT("RightAim")));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> UnlitText(TEXT("/Engine/EngineMaterials/UnlitText.UnlitText"));
	auto Visual = [this](const TCHAR* Name, USceneComponent* Parent, UStaticMesh* InMesh, const FTransform& T)
	{
		UStaticMeshComponent* M = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		M->SetupAttachment(Parent);
		M->SetStaticMesh(InMesh);
		M->SetRelativeTransform(T);
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->SetCastShadow(false);
		M->SetVisibility(false);
		return M;
	};
	UStaticMesh* Sphere = SphereMesh.Succeeded() ? SphereMesh.Object : nullptr;
	UStaticMesh* Cylinder = CylinderMesh.Succeeded() ? CylinderMesh.Object : nullptr;
	LeftHandMesh = Visual(TEXT("LeftHandMesh"), LeftHand, Sphere, FTransform(FRotator::ZeroRotator, FVector::ZeroVector, FVector(0.06f)));
	RightHandMesh = Visual(TEXT("RightHandMesh"), RightHand, Sphere, FTransform(FRotator::ZeroRotator, FVector::ZeroVector, FVector(0.06f)));
	// 6 m beam along the aim direction (the cylinder's +Z turned onto +X), 4 mm thick.
	PointerBeam = Visual(TEXT("PointerBeam"), RightHand, Cylinder, FTransform(FRotator(-90.0f, 0.0f, 0.0f), FVector(300.0f, 0.0f, 0.0f), FVector(0.004f, 0.004f, 6.0f)));
	VRCaption = CreateDefaultSubobject<UTextRenderComponent>(TEXT("VRCaption"));
	VRCaption->SetupAttachment(Camera);
	VRCaption->SetRelativeLocationAndRotation(FVector(120.0f, 0.0f, -32.0f), FRotator(0.0f, 180.0f, 0.0f)); // faces the eyes
	VRCaption->SetHorizontalAlignment(EHTA_Center);
	VRCaption->SetVerticalAlignment(EVRTA_TextCenter);
	VRCaption->SetWorldSize(2.4f);
	VRCaption->SetTextRenderColor(FColor(235, 245, 255));
	if (UnlitText.Succeeded()) { VRCaption->SetTextMaterial(UnlitText.Object); }
	VRCaption->SetVisibility(false);
}

bool AHoloLabPawn::AllowsSmoothMotion() const
{
	const UHoloSettingsSubsystem* S = UHoloSettingsSubsystem::Get(this);
	return !S || S->GetSettings()->Locomotion == EHoloLocomotion::Smooth;
}

void AHoloLabPawn::ApplySettings()
{
	if (const UHoloSettingsSubsystem* S = UHoloSettingsSubsystem::Get(this))
	{
		GetCharacterMovement()->MaxWalkSpeed = S->GetSettings()->MoveSpeedMetresPerSecond * 100.0f;
		Camera->SetFieldOfView(S->GetSettings()->FieldOfViewDegrees);
	}
}

void AHoloLabPawn::SetupPlayerInputComponent(UInputComponent* In)
{
	Super::SetupPlayerInputComponent(In);
	In->BindAxisKey(EKeys::W, this, &AHoloLabPawn::MoveForward);
	In->BindAxisKey(EKeys::S, this, &AHoloLabPawn::MoveBackward);
	In->BindAxisKey(EKeys::D, this, &AHoloLabPawn::MoveRight);
	In->BindAxisKey(EKeys::A, this, &AHoloLabPawn::MoveLeft);
	In->BindAxisKey(EKeys::MouseX, this, &AHoloLabPawn::Turn);
	In->BindAxisKey(EKeys::MouseY, this, &AHoloLabPawn::LookUp);
	// VR controllers (legacy axis mappings in DefaultInput.ini; OpenXR builds its actions from them).
	In->BindAxis(TEXT("XR_MoveForward"), this, &AHoloLabPawn::VRMoveForward);
	In->BindAxis(TEXT("XR_MoveRight"), this, &AHoloLabPawn::VRMoveRight);
}

void AHoloLabPawn::MoveForward(float V) { if (V != 0.0f && AllowsSmoothMotion()) { AddMovementInput(GetActorForwardVector(), V); } }
void AHoloLabPawn::MoveBackward(float V) { MoveForward(-V); }
void AHoloLabPawn::MoveLeft(float V) { MoveRight(-V); }
void AHoloLabPawn::MoveRight(float V) { if (V != 0.0f && AllowsSmoothMotion()) { AddMovementInput(GetActorRightVector(), V); } }

void AHoloLabPawn::Turn(float V)
{
	const UHoloSettingsSubsystem* S = UHoloSettingsSubsystem::Get(this);
	if (V == 0.0f || (S && S->GetSettings()->bSnapTurn)) { return; }
	AddControllerYawInput(V * (S ? S->GetSettings()->MouseSensitivity : 1.0f));
}

void AHoloLabPawn::LookUp(float V)
{
	const UHoloSettingsSubsystem* S = UHoloSettingsSubsystem::Get(this);
	if (V == 0.0f) { return; }
	const float Sens = S ? S->GetSettings()->MouseSensitivity : 1.0f;
	const bool bInvert = S && S->GetSettings()->bInvertY;
	AddControllerPitchInput((bInvert ? V : -V) * Sens);
}

// --- player controller ----------------------------------------------------------------------------------------------

AHoloLabPlayerController::AHoloLabPlayerController()
{
	PrimaryActorTick.bCanEverTick = true;
	Tour = {
		{ EHoloStation::Vestibule, TEXT("Welcome to the HOLOSPHERE research laboratory. Everything here is a simulation; no physical device is modelled."), 7.0f, false },
		{ EHoloStation::Bench, TEXT("The optical bench shows the open project's components at true scale. Edits here and on the desktop are the same edits."), 8.0f, false },
		{ EHoloStation::Chamber, TEXT("The central chamber displays the latest result. In cinematic view the stacked slices are illustrative only; the data are unchanged."), 9.0f, true },
		{ EHoloStation::WaveStation, TEXT("The wave-optics station shows field images, profiles, metrics and whether the run agrees with its analytical reference."), 8.0f, false },
		{ EHoloStation::CghStudio, TEXT("The CGH studio computes phase-only holograms and reconstructs them numerically. Numerical quality does not prove physical correctness."), 8.0f, false },
		{ EHoloStation::Analysis, TEXT("The analysis station runs parameter sweeps; every point is recorded as its own reproducible experiment."), 7.0f, false },
		{ EHoloStation::Archive, TEXT("The archive keeps every run with its settings, seeds, hashes and validation state, and exports reports."), 7.0f, false },
		{ EHoloStation::Theatre, TEXT("Demonstration complete. The scientific view is restored. Press P to replay, or F2 to return to the desktop."), 6.0f, false } };
}

void AHoloLabPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController() || !GEngine || !GEngine->GameViewport) { return; }
	UHoloProjectSubsystem* ProjectSub = UHoloProjectSubsystem::Get(this);
	UHoloExperimentSubsystem* ExpSub = UHoloExperimentSubsystem::Get(this);
	if (!ProjectSub || !ExpSub) { return; }
	Ctx = MakeShared<FHoloUIContext>();
	Ctx->Project = ProjectSub->GetServiceRef();
	Ctx->Experiments = ExpSub->GetServiceRef();
	Ctx->SettingsSubsystem = UHoloSettingsSubsystem::Get(this);
	Ctx->Presentation = MakeShared<FHoloPresentationState>();
	Ctx->Log = MakeShared<FHoloUILog>();
	TWeakObjectPtr<AHoloLabPlayerController> Weak = this;
	Ctx->PlayCue = [Weak](const FString& Id) { if (Weak.IsValid()) { if (UHoloAudioSubsystem* A = UHoloAudioSubsystem::Get(Weak.Get())) { A->PlayCue(Id); } } };
	Ctx->SetLabMode = [Weak](bool bInLab) { if (Weak.IsValid()) { Weak->SetLabMode(bInLab); } };
	Ctx->IsLabMode = [Weak]() { return Weak.IsValid() && Weak->IsLabMode(); };
	Ctx->SetVRMode = [Weak](bool bVR, FString& OutError) { return Weak.IsValid() && Weak->SetVRMode(bVR, OutError); };
	Ctx->IsVRMode = [Weak]() { return Weak.IsValid() && Weak->IsVRMode(); };
	Ctx->CanEnterVR = [](FString& OutWhy) { return AHoloLabPlayerController::IsVRAvailable(&OutWhy); };
	Ctx->ShowHologramChamber = [Weak]()
	{
		if (!Weak.IsValid()) { return; }
		Weak->SetLabMode(true);
		Weak->Ctx->Presentation->Set(EHoloPresentation::Cinematic);
		Weak->MoveViewTo(EHoloStation::Chamber, 1.0f);
		Weak->Ctx->ShowCaption(TEXT("Central chamber, cinematic view: picture holograms appear here as 3D models (illustrative). C switches back to the numerical result."));
	};
	Shell = SNew(SHoloDesktopShell, Ctx.ToSharedRef());
	Hud = SNew(SHoloLabHud, Ctx.ToSharedRef());
	Ctx->ShowCaption = [Weak](const FString& Text)
	{
		if (!Weak.IsValid()) { return; }
		if (Weak->Shell.IsValid()) { Weak->Shell->ShowCaption(Text); }
		if (Weak->Hud.IsValid()) { Weak->Hud->ShowCaption(Text); }
		if (AHoloLabPawn* P = Cast<AHoloLabPawn>(Weak->GetPawn()); P && Weak->IsVRMode()) { P->SetVRCaption(Text); }
	};
	GEngine->GameViewport->AddViewportWidgetContent(SAssignNew(HudHost, SWeakWidget).PossiblyNullContent(Hud), 5);
	GEngine->GameViewport->AddViewportWidgetContent(SAssignNew(ShellHost, SWeakWidget).PossiblyNullContent(Shell), 10);
	if (UHoloSettingsSubsystem* S = Ctx->SettingsSubsystem.Get()) { S->OnSettingsChanged.AddUObject(this, &AHoloLabPlayerController::ApplySettings); }
	ApplySettings();
	Director = GetWorld()->SpawnActor<AHoloLabDirector>();
	Director->Build(Ctx.ToSharedRef());
	SetLabMode(FParse::Param(FCommandLine::Get(), TEXT("HoloStartInLab")));
	if (FParse::Param(FCommandLine::Get(), TEXT("HoloScreenshotTour")))
	{
		ShotStep = 0;
		ShotDir = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("HoloSphere"), TEXT("Screenshots")));
		IFileManager::Get().MakeDirectory(*ShotDir, true);
	}
	else if (FParse::Param(FCommandLine::Get(), TEXT("HoloDioramaCapture")))
	{
		ShotStep = 0;
		bDioramaCapture = true;
		ShotDir = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("HoloSphere"), TEXT("DioramaFrames")));
		IFileManager::Get().MakeDirectory(*ShotDir, true);
	}
	else if (FParse::Param(FCommandLine::Get(), TEXT("HoloGuideCapture")))
	{
		ShotStep = 0;
		bGuideCapture = true;
		ShotDir = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("HoloSphere"), TEXT("GuideFrames")));
		IFileManager::Get().MakeDirectory(*ShotDir, true);
	}
}

void AHoloLabPlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (GEngine && GEngine->GameViewport)
	{
		if (ShellHost.IsValid()) { GEngine->GameViewport->RemoveViewportWidgetContent(ShellHost.ToSharedRef()); }
		if (HudHost.IsValid()) { GEngine->GameViewport->RemoveViewportWidgetContent(HudHost.ToSharedRef()); }
	}
	Super::EndPlay(Reason);
}

void AHoloLabPlayerController::ApplySettings()
{
	if (!Ctx.IsValid()) { return; }
	if (const UHoloUserSettings* S = Ctx->GetSettings()) { FHoloUIStyle::SetHighContrast(S->bHighContrast); }
	if (AHoloLabPawn* P = Cast<AHoloLabPawn>(GetPawn())) { P->ApplySettings(); }
}

void AHoloLabPlayerController::SetLabMode(bool bInLab)
{
	if (!bInLab && bVRMode)
	{
		FString Ignored;
		SetVRMode(false, Ignored); // the desktop panels are not visible in a headset
	}
	bLab = bInLab;
	if (!Shell.IsValid()) { return; }
	Shell->SetVisibility(bLab ? EVisibility::Collapsed : EVisibility::Visible);
	Hud->SetVisibility(bLab ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
	if (GEngine && GEngine->GameViewport) { GEngine->GameViewport->bDisableWorldRendering = !bLab; } // save GPU while the desktop covers the view
	if (bLab)
	{
		CloseOverlay();
		Ctx->Cue(TEXT("HV_AUD_UI_ModeSwitch"));
	}
	else
	{
		StopGuidedDemonstration();
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(Shell);
		SetInputMode(Mode);
		SetShowMouseCursor(true);
		Ctx->Cue(TEXT("HV_AUD_UI_ModeSwitch"));
	}
}

void AHoloLabPlayerController::CloseOverlay()
{
	if (Hud.IsValid()) { Hud->CloseStationOverlay(); }
	SetInputMode(FInputModeGameOnly());
	SetShowMouseCursor(false);
}

void AHoloLabPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	InputComponent->BindKey(EKeys::F2, IE_Pressed, this, &AHoloLabPlayerController::ToggleMode);
	InputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &AHoloLabPlayerController::ToggleMode);
	InputComponent->BindKey(EKeys::C, IE_Pressed, this, &AHoloLabPlayerController::TogglePresentation);
	InputComponent->BindKey(EKeys::H, IE_Pressed, this, &AHoloLabPlayerController::ToggleHelp);
	InputComponent->BindKey(EKeys::E, IE_Pressed, this, &AHoloLabPlayerController::Interact);
	InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &AHoloLabPlayerController::Teleport);
	InputComponent->BindKey(EKeys::Z, IE_Pressed, this, &AHoloLabPlayerController::SnapLeft);
	InputComponent->BindKey(EKeys::X, IE_Pressed, this, &AHoloLabPlayerController::SnapRight);
	InputComponent->BindKey(EKeys::LeftBracket, IE_Pressed, this, &AHoloLabPlayerController::NudgeBack);
	InputComponent->BindKey(EKeys::RightBracket, IE_Pressed, this, &AHoloLabPlayerController::NudgeForward);
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AHoloLabPlayerController::EscapeKey);
	InputComponent->BindKey(EKeys::P, IE_Pressed, this, &AHoloLabPlayerController::ToggleDemonstration);
	// VR controllers: legacy action/axis mappings (Config/DefaultInput.ini, XR_*), turned into OpenXR actions by the runtime.
	InputComponent->BindAction(TEXT("XR_Select"), IE_Pressed, this, &AHoloLabPlayerController::VRSelect);
	InputComponent->BindAction(TEXT("XR_Teleport"), IE_Pressed, this, &AHoloLabPlayerController::VRTeleport);
	InputComponent->BindAction(TEXT("XR_Presentation"), IE_Pressed, this, &AHoloLabPlayerController::TogglePresentation);
	InputComponent->BindAction(TEXT("XR_Demonstration"), IE_Pressed, this, &AHoloLabPlayerController::ToggleDemonstration);
	InputComponent->BindAction(TEXT("XR_Back"), IE_Pressed, this, &AHoloLabPlayerController::VRBack);
	InputComponent->BindAxis(TEXT("XR_Turn"), this, &AHoloLabPlayerController::VRTurnAxis);
	InputComponent->BindAxis(TEXT("XR_Nudge"), this, &AHoloLabPlayerController::VRNudgeAxis);
}

void AHoloLabPlayerController::ToggleMode() { SetLabMode(!bLab); }
void AHoloLabPlayerController::SnapLeft() { SnapTurn(-1.0f); }
void AHoloLabPlayerController::SnapRight() { SnapTurn(1.0f); }
void AHoloLabPlayerController::NudgeBack() { Nudge(-1.0f); }
void AHoloLabPlayerController::NudgeForward() { Nudge(1.0f); }
void AHoloLabPlayerController::ToggleHelp() { if (Hud.IsValid()) { Hud->ToggleHelp(); } }

void AHoloLabPlayerController::TogglePresentation()
{
	if (!Ctx.IsValid()) { return; }
	Ctx->Presentation->Set(Ctx->Presentation->Mode == EHoloPresentation::Scientific ? EHoloPresentation::Cinematic : EHoloPresentation::Scientific);
	Ctx->Cue(TEXT("HV_AUD_UI_ModeSwitch"));
	Ctx->ShowCaption(Ctx->Presentation->Mode == EHoloPresentation::Scientific ? TEXT("[Scientific view]") : TEXT("[Cinematic view - illustrative effects, data unchanged]"));
}

FHitResult AHoloLabPlayerController::TraceView(float DistanceCm) const
{
	FHitResult Hit;
	FVector Loc;
	FVector Dir;
	const AHoloLabPawn* P = Cast<AHoloLabPawn>(GetPawn());
	if (!(bVRMode && P && P->GetPointerRay(Loc, Dir))) // VR: the right-hand pointer; desktop: the view centre
	{
		FRotator Rot;
		GetPlayerViewPoint(Loc, Rot);
		Dir = Rot.Vector();
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HoloInteract), false, GetPawn());
	GetWorld()->LineTraceSingleByChannel(Hit, Loc, Loc + Dir * DistanceCm, ECC_Visibility, Params);
	return Hit;
}

void AHoloLabPlayerController::Interact()
{
	if (!bLab || !Ctx.IsValid()) { return; }
	if (Hud->IsOverlayOpen()) { CloseOverlay(); return; }
	const FHitResult Hit = TraceView(600.0f);
	AActor* A = Hit.GetActor();
	if (AHoloBenchComponentActor* B = Cast<AHoloBenchComponentActor>(A))
	{
		Ctx->Project->Select(B->ComponentId);
		Ctx->Cue(TEXT("HV_AUD_UI_Select"));
		Ctx->ShowCaption(FString::Printf(TEXT("Selected %s. [ and ] move it along the bench."), *B->Label));
	}
	else if (AHoloStationActor* S = Cast<AHoloStationActor>(A); S && bVRMode)
	{
		// Station panels are screen-space Slate and are not visible in a headset; the station screen shows the results.
		Ctx->Cue(TEXT("HV_AUD_UI_Select"));
		Ctx->ShowCaption(FString::Printf(TEXT("%s: its screen shows the current results. Full panels are on the desktop (F2)."), GetStationName(S->Station)));
	}
	else if (S)
	{
		Hud->OpenStationOverlay(S->Station);
		FInputModeGameAndUI Mode;
		SetInputMode(Mode);
		SetShowMouseCursor(true);
		Ctx->Cue(TEXT("HV_AUD_EQ_PowerUp"));
	}
}

void AHoloLabPlayerController::EscapeKey()
{
	if (Hud.IsValid() && Hud->IsOverlayOpen()) { CloseOverlay(); return; }
	if (IsDemonstrationRunning()) { StopGuidedDemonstration(); }
}

void AHoloLabPlayerController::Teleport()
{
	if (!bLab || !GetPawn()) { return; }
	const FHitResult Hit = TraceView(1500.0f);
	if (Hit.bBlockingHit && Hit.ImpactNormal.Z > 0.7f)
	{
		// In VR the user stands somewhere inside the tracked space: put the head, not the pawn origin, on the target.
		const AHoloLabPawn* P = Cast<AHoloLabPawn>(GetPawn());
		const FVector Head = (bVRMode && P) ? P->GetHeadOffset() : FVector::ZeroVector;
		GetPawn()->TeleportTo(Hit.ImpactPoint + FVector(0, 0, 95.0f) - Head, GetPawn()->GetActorRotation());
		Ctx->Cue(TEXT("HV_AUD_UI_ToggleOn"));
	}
}

void AHoloLabPlayerController::SnapTurn(float Sign)
{
	if (!bLab) { return; }
	const UHoloUserSettings* S = Ctx.IsValid() ? Ctx->GetSettings() : nullptr;
	const float Deg = S ? S->SnapTurnDegrees : 30.0f;
	FRotator R = GetControlRotation();
	R.Yaw += Sign * Deg;
	SetControlRotation(R);
	if (AHoloLabPawn* P = Cast<AHoloLabPawn>(GetPawn()); P && bVRMode)
	{
		// Turn about the head, not the pawn centre, so the view does not swing sideways.
		const FVector Before = P->GetCamera()->GetComponentLocation();
		P->SetActorRotation(FRotator(0.0f, R.Yaw, 0.0f));
		const FVector After = P->GetCamera()->GetComponentLocation();
		P->AddActorWorldOffset(FVector(Before.X - After.X, Before.Y - After.Y, 0.0f));
	}
}

void AHoloLabPlayerController::Nudge(float Sign)
{
	if (!bLab || !Ctx.IsValid()) { return; }
	const FGuid Sel = Ctx->Project->GetSelection();
	const FHoloComponent* C = Ctx->Project->GetProject().FindComponent(Sel);
	if (!C) { Ctx->ShowCaption(TEXT("Select a bench component first (look at it and press E).")); return; }
	const UHoloUserSettings* S = Ctx->GetSettings();
	const double Step = (S && S->LayoutSnapMetres > 0) ? S->LayoutSnapMetres : 0.005;
	FHoloTransform T = C->Transform;
	T.PositionM.X += Sign * Step;
	holo::ValidationReport R;
	if (Ctx->Project->SetTransform(Sel, T, R))
	{
		Ctx->Cue(TEXT("HV_AUD_EQ_ServoMove"));
		Ctx->ShowCaption(FString::Printf(TEXT("%s at x = %.1f mm"), *C->Label, T.PositionM.X * 1e3));
	}
	else
	{
		Ctx->Log->AddReport(R, TEXT("Move"));
	}
}

void AHoloLabPlayerController::ToggleDemonstration()
{
	if (IsDemonstrationRunning()) { StopGuidedDemonstration(); } else { StartGuidedDemonstration(); }
}

void AHoloLabPlayerController::StartGuidedDemonstration()
{
	if (!bLab) { SetLabMode(true); }
	TourRestore = Ctx->Presentation->Mode;
	TourIndex = 0;
	TourTime = 0.0f;
	if (UHoloAudioSubsystem* A = UHoloAudioSubsystem::Get(this)) { A->SetNarrationActive(true); }
	MoveViewTo(Tour[0].Station, 0.0f);
	Ctx->ShowCaption(Tour[0].Caption);
	TourStepSeconds = FMath::Max(Tour[0].Seconds, PlayNarration(0) + 0.5f);
}

float AHoloLabPlayerController::PlayNarration(int32 StepIndex)
{
	// The user's recordings (<Documents>/HOLOSPHERE VIRTUAL/Narration/tour_step_<n>.wav) take precedence over the bundled
	// synthetic voice (Art/Audio/Voice, switchable in Settings). Captions always show.
	const UHoloUserSettings* Set = Ctx.IsValid() ? Ctx->GetSettings() : nullptr;
	const FString Path = UHoloAudioSubsystem::FindNarrationFile(StepIndex + 1, !Set || Set->bBundledNarration);
	UHoloAudioSubsystem* A = UHoloAudioSubsystem::Get(this);
	if (!A) { return 0.0f; }
	A->StopUserNarration();
	if (Path.IsEmpty()) { return 0.0f; }
	FString Error;
	float Seconds = 0.0f;
	if (!A->PlayUserNarration(Path, Error, &Seconds))
	{
		Ctx->Log->Add(TEXT("warning"), FString::Printf(TEXT("Narration %s not played: %s"), *Path, *Error));
		UE_LOG(LogHoloCore, Warning, TEXT("Narration %s not played: %s"), *Path, *Error);
		return 0.0f;
	}
	UE_LOG(LogHoloCore, Display, TEXT("Narration %s playing (%.2f s)"), *Path, Seconds);
	return FMath::Min(Seconds, 120.0f); // a step never waits more than two minutes
}

void AHoloLabPlayerController::StopGuidedDemonstration()
{
	if (TourIndex < 0) { return; }
	TourIndex = -1;
	Ctx->Presentation->Set(TourRestore);
	if (UHoloAudioSubsystem* A = UHoloAudioSubsystem::Get(this)) { A->StopUserNarration(); A->SetNarrationActive(false); }
}

void AHoloLabPlayerController::MoveViewTo(EHoloStation Station, float Seconds)
{
	APawn* P = GetPawn();
	const FHoloLabLayout::FStation* S = Director ? Director->GetLayout().FindStation(Station) : nullptr;
	if (!P || !S) { return; }
	const FVector Facing = FRotator(0, S->ScreenYawDeg, 0).Vector();
	MoveFrom = P->GetActorLocation();
	MoveTo = S->Location + Facing * (Station == EHoloStation::Chamber ? 300.0f : 330.0f) + FVector(0, 0, 95.0f);
	RotFrom = GetControlRotation();
	RotTo = (S->Location + FVector(0, 0, Station == EHoloStation::Chamber ? 160.0f : 170.0f) - (MoveTo + FVector(0, 0, 70.0f))).Rotation();
	const UHoloUserSettings* Set = Ctx->GetSettings();
	MoveDuration = (Set && Set->bReducedMotion) ? 0.0f : Seconds;
	MoveTime = 0.0f;
	if (MoveDuration <= 0.0f)
	{
		P->TeleportTo(MoveTo, FRotator(0, RotTo.Yaw, 0));
		SetControlRotation(RotTo);
	}
}

void AHoloLabPlayerController::TickTour(float DeltaTime)
{
	if (MoveDuration > 0.0f && MoveTime < MoveDuration && GetPawn())
	{
		MoveTime += DeltaTime;
		const float A = FMath::SmoothStep(0.0f, 1.0f, FMath::Clamp(MoveTime / MoveDuration, 0.0f, 1.0f));
		GetPawn()->SetActorLocation(FMath::Lerp(MoveFrom, MoveTo, A));
		SetControlRotation(FMath::Lerp(RotFrom, RotTo, A));
	}
	if (TourIndex < 0) { return; }
	TourTime += DeltaTime;
	if (TourTime >= TourStepSeconds)
	{
		++TourIndex;
		TourTime = 0.0f;
		if (TourIndex >= Tour.Num()) { StopGuidedDemonstration(); return; }
		const FTourStep& Step = Tour[TourIndex];
		Ctx->Presentation->Set(Step.bCinematic ? EHoloPresentation::Cinematic : EHoloPresentation::Scientific);
		MoveViewTo(Step.Station, 2.5f);
		Ctx->ShowCaption(Step.Caption);
		TourStepSeconds = FMath::Max(Step.Seconds, PlayNarration(TourIndex) + 0.5f);
		Ctx->Cue(TEXT("HV_AUD_UI_Notification"));
	}
}

void AHoloLabPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (!Ctx.IsValid()) { return; }
	SyncVRState();
	if (AHoloLabPawn* LabPawn = Cast<AHoloLabPawn>(GetPawn())) { LabPawn->TickVR(DeltaTime); }
	TickTour(DeltaTime);
	if (ShotStep >= 0) { TickScreenshotTour(DeltaTime); }
	if (bLab && Hud.IsValid() && !Hud->IsOverlayOpen())
	{
		const FHitResult Hit = TraceView(600.0f);
		FString Prompt;
		if (const AHoloBenchComponentActor* B = Cast<AHoloBenchComponentActor>(Hit.GetActor())) { Prompt = FString::Printf(TEXT("E: select %s"), *B->Label); }
		else if (const AHoloStationActor* S = Cast<AHoloStationActor>(Hit.GetActor())) { Prompt = FString::Printf(TEXT("E: open %s"), GetStationName(S->Station)); }
		Hud->SetPrompt(Prompt);
		if (Director && GetPawn())
		{
			const FHoloLabLayout::FStation* Near = Director->NearestStation(GetPawn()->GetActorLocation(), 650.0f);
			Hud->SetZone(Near ? GetStationName(Near->Station) : TEXT("Laboratory"));
		}
	}
}

void AHoloLabPlayerController::TickScreenshotTour(float DeltaTime)
{
	// Scripted evidence capture (-HoloScreenshotTour): runs real workflows and saves PNGs to Saved/HoloSphere/Screenshots.
	ShotTime += DeltaTime;
	auto Shot = [this](const TCHAR* Name)
	{
		FScreenshotRequest::RequestScreenshot(FPaths::Combine(ShotDir, FString(Name) + TEXT(".png")), /*bShowUI*/ true, /*bAddFilenameSuffix*/ false);
	};
	auto Run = [this](EHoloRunKind Kind)
	{
		FHoloRunRequest& R = Ctx->Experiments->EditRequest();
		R.Kind = Kind;
		holo::ValidationReport Rep;
		Ctx->Experiments->RunBlocking(R, Rep);
		Ctx->Log->AddReport(Rep, TEXT("Screenshot tour"));
	};
	struct FStep { float At; TFunction<void()> Do; };
	static TArray<FStep> GuideSteps;
	if (bGuideCapture && GuideSteps.Num() == 0)
	{
		// The beginner video guide: each step of Documentation/User (first experiment, hologram, lens, settings, lab, tour).
		auto WaveRun = [this, Run]() { FHoloRunRequest& Q = Ctx->Experiments->EditRequest(); Q.WaveMethod = TEXT("fresnel_single_fft"); Q.GridN = 1024; Q.PitchM = 5e-6; Run(EHoloRunKind::WavePropagation); };
		auto SlitId = [this]() { const TArray<FHoloComponent>& C = Ctx->Project->GetProject().Components; return C.Num() > 1 ? C[1].Id : FGuid(); };
		GuideSteps = {
			{ 2.0f, [Shot]() { Shot(TEXT("g01_start")); } },
			{ 2.5f, [this]() { Shell->OpenDialog(SHoloDesktopShell::EDialog::Templates); } },
			{ 4.0f, [Shot]() { Shot(TEXT("g02_templates")); } },
			{ 4.5f, [this]() { holo::ValidationReport R; Ctx->Project->NewFromTemplate(TEXT("exp_double_slit"), R); Shell->OpenDialog(SHoloDesktopShell::EDialog::None); Shell->SelectCenterTab(0); } },
			{ 6.0f, [Shot]() { Shot(TEXT("g03_slit_layout")); } },
			{ 6.5f, [this, WaveRun]() { WaveRun(); Shell->SelectCenterTab(1); } },
			{ 8.5f, [Shot]() { Shot(TEXT("g04_results")); } },
			{ 9.0f, [this, SlitId]() { Ctx->Project->Select(SlitId()); Shell->SelectRightTab(0); } },
			{ 10.5f, [Shot]() { Shot(TEXT("g05_inspector")); } },
			{ 11.0f, [this, SlitId]() { holo::ValidationReport R; Ctx->Project->SetParameterFromText(SlitId(), TEXT("slit_separation_m"), TEXT("0.5 mm"), R); } },
			{ 12.5f, [Shot]() { Shot(TEXT("g06_inspector_changed")); } },
			{ 13.0f, [this, WaveRun]() { WaveRun(); Shell->SelectCenterTab(1); } },
			{ 15.0f, [Shot]() { Shot(TEXT("g07_results_changed")); } },
			{ 15.5f, [this]() { Shell->SelectCenterTab(2); } },
			{ 17.0f, [Shot]() { Shot(TEXT("g08_holo_before")); } },
			{ 17.5f, [this, Run]() { FHoloRunRequest& Q = Ctx->Experiments->EditRequest(); Q.CghIterations = 30; Q.GridN = 512; Q.PitchM = 8e-6; Run(EHoloRunKind::CghGeneration); Shell->SelectCenterTab(2); } },
			{ 20.0f, [Shot]() { Shot(TEXT("g09_holo_after")); } },
			{ 20.5f, [this]() { Shell->OpenDialog(SHoloDesktopShell::EDialog::SaveAs); } },
			{ 22.0f, [Shot]() { Shot(TEXT("g10_saveas")); } },
			{ 22.5f, [this, Run]() { Shell->OpenDialog(SHoloDesktopShell::EDialog::None); holo::ValidationReport R; Ctx->Project->NewFromTemplate(TEXT("exp_lens_focus"), R); Run(EHoloRunKind::RayTrace); Shell->SelectCenterTab(0); } },
			{ 25.0f, [Shot]() { Shot(TEXT("g11_lens_layout")); } },
			{ 25.5f, [this]() { Shell->SelectBottomTab(3); } },
			{ 27.0f, [Shot]() { Shot(TEXT("g12_settings")); } },
			{ 27.5f, [this]() { Shell->SelectBottomTab(0); SetLabMode(true); MoveViewTo(EHoloStation::Vestibule, 0.0f); } },
			{ 31.5f, [Shot]() { Shot(TEXT("g13_lab_vestibule")); } },
			{ 32.0f, [this]() { MoveViewTo(EHoloStation::Bench, 0.0f); } },
			{ 36.0f, [Shot]() { Shot(TEXT("g14_lab_bench")); } },
			{ 36.5f, [this]() { Ctx->Presentation->Set(EHoloPresentation::Scientific); MoveViewTo(EHoloStation::Chamber, 0.0f); } },
			{ 40.5f, [Shot]() { Shot(TEXT("g15_lab_chamber")); } },
			{ 41.0f, [this]() { Ctx->Presentation->Set(EHoloPresentation::Cinematic); } },
			{ 45.0f, [Shot]() { Shot(TEXT("g16_lab_cinematic")); } },
			{ 45.5f, [this]() { Ctx->Presentation->Set(EHoloPresentation::Scientific); StartGuidedDemonstration(); } },
			{ 49.5f, [Shot]() { Shot(TEXT("g17_tour_step1")); } },
			{ 56.0f, [Shot]() { Shot(TEXT("g18_tour_step2")); } },
			{ 57.0f, [this]() { StopGuidedDemonstration(); SetLabMode(false); Shell->SelectCenterTab(0); } },
			{ 59.0f, [Shot]() { Shot(TEXT("g19_back_desktop")); } },
			{ 59.5f, [this]() { Shell->OpenDialog(SHoloDesktopShell::EDialog::Help); } },
			{ 61.0f, [Shot]() { Shot(TEXT("g20_help")); } },
			{ 61.5f, [this]() { Shell->OpenDialog(SHoloDesktopShell::EDialog::Welcome); } },
			{ 63.0f, [Shot]() { Shot(TEXT("g21_welcome")); } },
			{ 63.5f, [this]() { Shell->OpenDialog(SHoloDesktopShell::EDialog::None); } },
			{ 64.0f, []() { FPlatformMisc::RequestExit(false, TEXT("HoloGuideCapture finished")); } } };
	}
	static TArray<FStep> DioramaSteps;
	if (bDioramaCapture && DioramaSteps.Num() == 0)
	{
		// The 3D hologram display turning in the chamber: 100 frames, 0.2 s apart (20 s, 100 degrees of turntable).
		DioramaSteps.Add({ 2.0f, [this, Run]() { holo::ValidationReport R; Ctx->Project->NewFromTemplate(TEXT("exp_double_slit"), R); FHoloRunRequest& Q = Ctx->Experiments->EditRequest(); Q.CghTarget = TEXT("wild_world"); Q.CghIterations = 30; Q.GridN = 512; Q.PitchM = 8e-6; Run(EHoloRunKind::CghGeneration); } });
		DioramaSteps.Add({ 4.0f, [this]() { SetLabMode(true); Ctx->Presentation->Set(EHoloPresentation::Cinematic); MoveViewTo(EHoloStation::Chamber, 0.0f); } });
		for (int32 I = 0; I < 100; ++I)
		{
			DioramaSteps.Add({ 9.0f + 0.2f * I, [Shot, I]() { Shot(*FString::Printf(TEXT("d%03d"), I)); } });
		}
		DioramaSteps.Add({ 30.0f, []() { FPlatformMisc::RequestExit(false, TEXT("HoloDioramaCapture finished")); } });
	}
	static TArray<FStep> TourSteps;
	TArray<FStep>& Steps = bGuideCapture ? GuideSteps : bDioramaCapture ? DioramaSteps : TourSteps;
	if (!bGuideCapture && !bDioramaCapture && Steps.Num() == 0)
	{
		Steps = {
			{ 2.0f, [this, Run]() { holo::ValidationReport R; Ctx->Project->NewFromTemplate(TEXT("exp_double_slit"), R); FHoloRunRequest& Q = Ctx->Experiments->EditRequest(); Q.WaveMethod = TEXT("fresnel_single_fft"); Q.GridN = 1024; Q.PitchM = 5e-6; Run(EHoloRunKind::WavePropagation); } },
			{ 5.0f, [this, Shot]() { Shell->SelectCenterTab(1); } },
			{ 7.0f, [Shot]() { Shot(TEXT("01_desktop_results_double_slit")); } },
			{ 9.0f, [this, Run]() { FHoloRunRequest& Q = Ctx->Experiments->EditRequest(); Q.CghIterations = 30; Q.GridN = 512; Q.PitchM = 8e-6; Run(EHoloRunKind::CghGeneration); Shell->SelectCenterTab(2); } },
			{ 12.0f, [Shot]() { Shot(TEXT("02_desktop_hologram_studio")); } },
			{ 14.0f, [this, Run]() { holo::ValidationReport R; Ctx->Project->NewFromTemplate(TEXT("exp_lens_focus"), R); Run(EHoloRunKind::RayTrace); Shell->SelectCenterTab(0); } },
			{ 17.0f, [Shot]() { Shot(TEXT("03_desktop_layout_rays")); } },
			{ 19.0f, [this]() { SetLabMode(true); MoveViewTo(EHoloStation::Vestibule, 0.0f); } },
			{ 23.0f, [Shot]() { Shot(TEXT("04_lab_vestibule")); } },
			{ 25.0f, [this]() { MoveViewTo(EHoloStation::Bench, 0.0f); } },
			{ 29.0f, [Shot]() { Shot(TEXT("05_lab_optical_bench")); } },
			{ 31.0f, [this]() { Ctx->Presentation->Set(EHoloPresentation::Scientific); MoveViewTo(EHoloStation::Chamber, 0.0f); } },
			{ 35.0f, [Shot]() { Shot(TEXT("06a_lab_chamber_scientific")); } },
			{ 36.0f, [this]() { Ctx->Presentation->Set(EHoloPresentation::Cinematic); } },
			{ 40.0f, [Shot]() { Shot(TEXT("06b_lab_chamber_cinematic")); } },
			{ 42.0f, [this]() { Ctx->Presentation->Set(EHoloPresentation::Scientific); MoveViewTo(EHoloStation::WaveStation, 0.0f); } },
			{ 46.0f, [Shot]() { Shot(TEXT("07_lab_wave_station")); } },
			{ 48.0f, [this]() { MoveViewTo(EHoloStation::CghStudio, 0.0f); } },
			{ 52.0f, [Shot]() { Shot(TEXT("08_lab_cgh_studio")); } },
			{ 54.0f, [this]() { SetLabMode(false); Shell->SelectCenterTab(0); } },
			{ 57.0f, [Shot]() { Shot(TEXT("09_desktop_layout_editor")); } },
			// Guided demonstration start-up, including an optional user narration file for step 1 (evidence in the log).
			{ 58.0f, [this]() { StartGuidedDemonstration(); } },
			{ 60.0f, [this]() { UE_LOG(LogHoloCore, Display, TEXT("HoloScreenshotTour: guided demonstration step 1 of %d lasts %.2f s (default %.2f s; narration folder %s)"),
				Tour.Num(), TourStepSeconds, Tour[0].Seconds, *UHoloAudioSubsystem::GetNarrationDir()); StopGuidedDemonstration(); } },
			{ 61.0f, []() { FPlatformMisc::RequestExit(false, TEXT("HoloScreenshotTour finished")); } } };
	}
	while (ShotStep < Steps.Num() && ShotTime >= Steps[ShotStep].At)
	{
		Steps[ShotStep].Do();
		++ShotStep;
	}
}

// --- game mode ----------------------------------------------------------------------------------------------------

AHoloGameMode::AHoloGameMode()
{
	DefaultPawnClass = AHoloLabPawn::StaticClass();
	PlayerControllerClass = AHoloLabPlayerController::StaticClass();
}

APawn* AHoloGameMode::SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot)
{
	holo::ValidationReport R;
	const FHoloLabLayout Layout = FHoloLabLayout::LoadDefault(R);
	const FTransform T(FRotator(0, Layout.PlayerStartYaw, 0), Layout.PlayerStart);
	return SpawnDefaultPawnAtTransform(NewPlayer, T);
}
