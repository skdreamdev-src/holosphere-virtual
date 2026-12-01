// HOLOSPHERE VIRTUAL - VR mode (ADR-016): OpenXR headset rig for the laboratory pawn and the controller's VR input.
// The desktop rig stays the default; VR is entered from Settings (or with -vr when a runtime is present) and left again
// with "Back to desktop". Science, services and the desktop shell are unchanged: VR is another view of the same lab.
#include "HoloLabGameFramework.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HoloCoreModule.h"
#include "HoloLabActors.h"
#include "HoloLabDirector.h"
#include "HoloUserSettings.h"
#include "IHeadMountedDisplay.h"
#include "IXRTrackingSystem.h"
#include "Materials/MaterialInterface.h"
#include "MotionControllerComponent.h"
#include "StereoRendering.h"

namespace HoloLabXRDetail
{
	constexpr float CaptionSeconds = 7.0f;
	constexpr float StickThreshold = 0.6f;  // snap turn / nudge fire when a stick passes this, re-arm below 0.3
	constexpr float StickRearm = 0.3f;
	constexpr float PointerLengthCm = 600.0f;
}

// --- pawn: VR rig -------------------------------------------------------------------------------------------------

void AHoloLabPawn::SetVRRig(bool bVR)
{
	bVRRig = bVR;
	const float HalfHeight = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	if (bVR)
	{
		// Floor-level origin: the tracking space (LocalFloor) puts the head at its real height above it.
		VROrigin->SetRelativeLocation(FVector(0, 0, -HalfHeight));
		Camera->AttachToComponent(VROrigin, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		Camera->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
		Camera->bUsePawnControlRotation = false;
		Camera->bLockToHmd = true;
	}
	else
	{
		Camera->AttachToComponent(GetCapsuleComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		Camera->SetRelativeLocationAndRotation(FVector(0, 0, 70), FRotator::ZeroRotator);
		Camera->bUsePawnControlRotation = true;
		Camera->bLockToHmd = false;
		SetVRCaption(FString());
	}
	LeftHandMesh->SetVisibility(bVR);
	RightHandMesh->SetVisibility(bVR);
	PointerBeam->SetVisibility(bVR);
	VRCaption->SetVisibility(bVR && VRCaptionSeconds > 0.0f);
}

bool AHoloLabPawn::GetPointerRay(FVector& OutOrigin, FVector& OutDirection) const
{
	if (!bVRRig || !RightHand) { return false; }
	OutOrigin = RightHand->GetComponentLocation();
	OutDirection = RightHand->GetForwardVector();
	return true;
}

FVector AHoloLabPawn::GetHeadOffset() const
{
	const FVector D = Camera->GetComponentLocation() - GetActorLocation();
	return FVector(D.X, D.Y, 0.0f);
}

void AHoloLabPawn::SetVRCaption(const FString& Text)
{
	VRCaption->SetText(FText::FromString(Text));
	VRCaptionSeconds = Text.IsEmpty() ? 0.0f : HoloLabXRDetail::CaptionSeconds;
	VRCaption->SetVisibility(bVRRig && !Text.IsEmpty());
}

void AHoloLabPawn::TickVR(float DeltaTime)
{
	if (VRCaptionSeconds > 0.0f)
	{
		VRCaptionSeconds -= DeltaTime;
		if (VRCaptionSeconds <= 0.0f) { VRCaption->SetVisibility(false); }
	}
}

/** Smooth locomotion in VR moves along the headset's yaw (where the user looks), not the pawn's. */
void AHoloLabPawn::VRMoveForward(float V)
{
	if (!bVRRig || V == 0.0f || !AllowsSmoothMotion()) { return; }
	AddMovementInput(FRotator(0, Camera->GetComponentRotation().Yaw, 0).Vector(), V);
}

void AHoloLabPawn::VRMoveRight(float V)
{
	if (!bVRRig || V == 0.0f || !AllowsSmoothMotion()) { return; }
	AddMovementInput(FRotationMatrix(FRotator(0, Camera->GetComponentRotation().Yaw, 0)).GetUnitAxis(EAxis::Y), V);
}

// --- controller: VR mode ------------------------------------------------------------------------------------------

bool AHoloLabPlayerController::IsVRAvailable(FString* OutWhy)
{
	auto Why = [OutWhy](const TCHAR* Text) { if (OutWhy) { *OutWhy = Text; } return false; };
	if (!GEngine || !GEngine->XRSystem.IsValid())
	{
		return Why(TEXT("No OpenXR runtime is active. Install and start your headset's OpenXR runtime (for example SteamVR or Meta Quest Link), connect the headset, then restart HOLOSPHERE VIRTUAL."));
	}
	IHeadMountedDisplay* Hmd = GEngine->XRSystem->GetHMDDevice();
	if (!Hmd || !Hmd->IsHMDConnected())
	{
		return Why(TEXT("An OpenXR runtime is active but no headset is connected."));
	}
	if (!GEngine->StereoRenderingDevice.IsValid())
	{
		return Why(TEXT("The OpenXR runtime does not provide stereo rendering."));
	}
	return true;
}

bool AHoloLabPlayerController::SetVRMode(bool bVR, FString& OutError)
{
	if (bVR == bVRMode) { return true; }
	if (bVR && !IsVRAvailable(&OutError)) { return false; }
	if (GEngine && GEngine->XRSystem.IsValid())
	{
		if (bVR) { GEngine->XRSystem->SetTrackingOrigin(EHMDTrackingOrigin::LocalFloor); }
		if (IHeadMountedDisplay* Hmd = GEngine->XRSystem->GetHMDDevice()) { Hmd->EnableHMD(bVR); }
		if (GEngine->StereoRenderingDevice.IsValid()) { GEngine->StereoRenderingDevice->EnableStereo(bVR); }
	}
	ApplyVRMode(bVR);
	return true;
}

void AHoloLabPlayerController::ApplyVRMode(bool bVR)
{
	bVRMode = bVR;
	bTurnLatched = bNudgeLatched = false;
	if (bVR && !bLab) { SetLabMode(true); } // the desktop panels cannot be used inside a headset
	if (AHoloLabPawn* P = Cast<AHoloLabPawn>(GetPawn())) { P->SetVRRig(bVR); }
	if (Ctx.IsValid())
	{
		Ctx->Log->Add(TEXT("info"), bVR ? TEXT("VR mode on (OpenXR).") : TEXT("VR mode off."));
		if (Ctx->ShowCaption)
		{
			Ctx->ShowCaption(bVR ? TEXT("VR: right trigger selects, right stick click teleports, right stick left/right turns, up/down moves the selection, A/X cinematic view, menu demonstration, B/Y back.")
				: TEXT("Desktop view."));
		}
	}
	UE_LOG(LogHoloCore, Display, TEXT("HoloLab: VR mode %s"), bVR ? TEXT("on") : TEXT("off"));
}

void AHoloLabPlayerController::SyncVRState()
{
	// Follows the engine's stereo state, e.g. when started with -vr or when the runtime drops the session.
	// "On next frame": stereo switched on by SetVRMode takes effect a frame later; testing the current frame would flip back.
	const bool bStereo = GEngine && GEngine->StereoRenderingDevice.IsValid() && GEngine->StereoRenderingDevice->IsStereoEnabledOnNextFrame();
	if (bStereo != bVRMode) { ApplyVRMode(bStereo); }
}

void AHoloLabPlayerController::VRSelect()
{
	if (bVRMode) { Interact(); }
}

void AHoloLabPlayerController::VRTeleport()
{
	if (bVRMode) { Teleport(); }
}

void AHoloLabPlayerController::VRBack()
{
	if (!bVRMode) { return; }
	if (IsDemonstrationRunning()) { StopGuidedDemonstration(); return; }
	if (Ctx.IsValid() && Ctx->ShowCaption) { Ctx->ShowCaption(TEXT("To leave VR, take off the headset and choose Settings > Back to desktop, or press F2.")); }
}

void AHoloLabPlayerController::VRTurnAxis(float V)
{
	if (!bVRMode) { return; }
	if (!bTurnLatched && FMath::Abs(V) > HoloLabXRDetail::StickThreshold)
	{
		bTurnLatched = true;
		SnapTurn(FMath::Sign(V));
	}
	else if (bTurnLatched && FMath::Abs(V) < HoloLabXRDetail::StickRearm)
	{
		bTurnLatched = false;
	}
}

void AHoloLabPlayerController::VRNudgeAxis(float V)
{
	if (!bVRMode) { return; }
	if (!bNudgeLatched && FMath::Abs(V) > HoloLabXRDetail::StickThreshold)
	{
		bNudgeLatched = true;
		Nudge(FMath::Sign(V));
	}
	else if (bNudgeLatched && FMath::Abs(V) < HoloLabXRDetail::StickRearm)
	{
		bNudgeLatched = false;
	}
}
