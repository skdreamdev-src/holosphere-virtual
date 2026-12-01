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

/** Desktop first-person laboratory pawn (ADR-012 Q2). Comfort options come from user settings. */
UCLASS()
class HOLOLABORATORY_API AHoloLabPawn : public ACharacter
{
	GENERATED_BODY()

public:
	AHoloLabPawn();
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	void ApplySettings();
	UCameraComponent* GetCamera() const { return Camera; }

private:
	void MoveForward(float V);
	void MoveRight(float V);
	void MoveBackward(float V);
	void MoveLeft(float V);
	void Turn(float V);
	void LookUp(float V);
	bool AllowsSmoothMotion() const;

	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Camera;
};

/**
 * Owns the UI context, the desktop shell and the laboratory HUD, and switches between desktop and laboratory modes.
 * Laboratory keys: WASD, mouse, E use/select, Space teleport, Z/X snap turn, [ ] move selection, C view, H help,
 * P guided demonstration, F2/Tab desktop, Esc close panel.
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

private:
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
