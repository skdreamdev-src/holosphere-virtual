#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "HoloUIContext.h"
#include "SHoloLab.h"

#include "HoloLabGameFramework.generated.h"

class AHoloLabDirector;
class SHoloDesktopShell;
class SHoloLabHud;
class UCameraComponent;
class UMotionControllerComponent;
class UStaticMeshComponent;
class UTextRenderComponent;

/**
 * Laboratory pawn (ADR-012 Q2, ADR-016). Desktop rig: eye-height camera with mouse look. VR rig (OpenXR): the camera
 * follows the headset from a floor-level origin, two tracked hands (aim pose), a pointer beam from the right hand and a
 * head-locked caption line. Comfort options (smooth/teleport, snap angle, speed) come from user settings in both rigs.
 */
UCLASS()
class HOLOLABORATORY_API AHoloLabPawn : public ACharacter
{
	GENERATED_BODY()

public:
	AHoloLabPawn();
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	void ApplySettings();
	UCameraComponent* GetCamera() const { return Camera; }

	/** Switches between the desktop rig and the VR rig (does not enable the headset itself; see the controller). */
	void SetVRRig(bool bVR);
	bool IsVRRig() const { return bVRRig; }
	/** Right-hand pointer ray in VR; false on the desktop rig. */
	bool GetPointerRay(FVector& OutOrigin, FVector& OutDirection) const;
	/** Head-locked caption shown in the headset (Slate captions are not visible in VR); hidden after a few seconds. */
	void SetVRCaption(const FString& Text);
	void TickVR(float DeltaTime);
	/** Head position relative to the pawn, horizontal only (VR: where the user stands inside the tracked space). */
	FVector GetHeadOffset() const;

private:
	void VRMoveForward(float V);
	void VRMoveRight(float V);
	void MoveForward(float V);
	void MoveRight(float V);
	void MoveBackward(float V);
	void MoveLeft(float V);
	void Turn(float V);
	void LookUp(float V);
	bool AllowsSmoothMotion() const;

	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Camera;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> VROrigin;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UMotionControllerComponent> LeftHand;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UMotionControllerComponent> RightHand;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> LeftHandMesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> RightHandMesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> PointerBeam;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UTextRenderComponent> VRCaption;
	bool bVRRig = false;
	float VRCaptionSeconds = 0.0f;
};

/**
 * Owns the UI context, the desktop shell and the laboratory HUD, and switches between desktop and laboratory modes.
 * Laboratory keys: WASD, mouse, E use/select, Space teleport, Z/X snap turn, [ ] move selection, C view, H help,
 * P guided demonstration, F2/Tab desktop, Esc close panel. VR (OpenXR controllers): right trigger select, right stick
 * click teleport, right stick left/right snap turn, up/down move the selection, left stick smooth move, A/X cinematic
 * view, menu guided demonstration, B/Y back.
 */
UCLASS()
class HOLOLABORATORY_API AHoloLabPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AHoloLabPlayerController();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;

	void SetLabMode(bool bInLab);
	bool IsLabMode() const { return bLab; }
	TSharedPtr<FHoloUIContext> GetUIContext() const { return Ctx; }
	AHoloLabDirector* GetDirector() const { return Director; }
	void StartGuidedDemonstration();
	void StopGuidedDemonstration();
	bool IsDemonstrationRunning() const { return TourIndex >= 0; }

	/** Enters or leaves VR (OpenXR). Fails with a reason when no runtime or headset is available; the desktop is unaffected. */
	bool SetVRMode(bool bVR, FString& OutError);
	bool IsVRMode() const { return bVRMode; }
	/** True when an OpenXR runtime with a connected headset is active; otherwise false with a user-facing reason. */
	static bool IsVRAvailable(FString* OutWhy = nullptr);

private:
	void ApplyVRMode(bool bVR);
	void SyncVRState();
	void VRSelect();
	void VRTeleport();
	void VRBack();
	void VRTurnAxis(float V);
	void VRNudgeAxis(float V);
	void ToggleMode();
	void TogglePresentation();
	void ToggleHelp();
	void Interact();
	void Teleport();
	void SnapTurn(float Sign);
	void Nudge(float Sign);
	void SnapLeft();
	void SnapRight();
	void NudgeBack();
	void NudgeForward();
	void EscapeKey();
	void ToggleDemonstration();
	FHitResult TraceView(float DistanceCm) const;
	void ApplySettings();
	void CloseOverlay();
	void MoveViewTo(EHoloStation Station, float Seconds);
	void TickTour(float DeltaTime);
	/** Plays the optional recording for a tour step; returns its length in seconds (0 when there is none). */
	float PlayNarration(int32 StepIndex);
	void TickScreenshotTour(float DeltaTime);

	TSharedPtr<FHoloUIContext> Ctx;
	TSharedPtr<SHoloDesktopShell> Shell;
	TSharedPtr<SHoloLabHud> Hud;
	TSharedPtr<SWidget> ShellHost;
	TSharedPtr<SWidget> HudHost;
	UPROPERTY() TObjectPtr<AHoloLabDirector> Director;
	bool bLab = false;
	bool bVRMode = false;
	bool bTurnLatched = false;
	bool bNudgeLatched = false;

	struct FTourStep { EHoloStation Station; FString Caption; float Seconds; bool bCinematic; };
	TArray<FTourStep> Tour;
	int32 TourIndex = -1;
	float TourTime = 0.0f;
	float TourStepSeconds = 0.0f; // step length, extended to fit a user narration recording
	float MoveTime = 0.0f;
	float MoveDuration = 0.0f;
	FVector MoveFrom, MoveTo;
	FRotator RotFrom, RotTo;
	EHoloPresentation TourRestore = EHoloPresentation::Scientific;

	int32 ShotStep = -1;
	bool bGuideCapture = false; // -HoloGuideCapture: frames for the video guide (Tools/Video/make_video_guide.py)
	bool bDioramaCapture = false; // -HoloDioramaCapture: frame sequence of the turning 3D hologram (README animation)
	float ShotTime = 0.0f;
	FString ShotDir;
};

UCLASS()
class HOLOLABORATORY_API AHoloGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AHoloGameMode();
	virtual APawn* SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot) override;
};
