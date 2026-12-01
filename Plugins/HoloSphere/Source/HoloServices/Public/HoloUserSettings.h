#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "HoloUserSettings.generated.h"

UENUM()
enum class EHoloColorMap : uint8
{
	Viridis,  // perceptually uniform, colour-blind safe (default)
	Cividis,  // optimised for colour-vision deficiency
	Grayscale,
	Inferno
};

UENUM()
enum class EHoloLocomotion : uint8
{
	Smooth,
	Teleport
};

UENUM()
enum class EHoloAudioBus : uint8
{
	Master,
	Ambience,
	Equipment,
	UI,
	Music,
	Voice
};

/**
 * User preferences (ADR-004: the only data stored in a USaveGame). Accessibility (DESKTOP_UI_DESIGN), comfort
 * (LAB_ENVIRONMENT_DESIGN) and audio mix (AUDIO/*) options.
 */
UCLASS()
class HOLOSERVICES_API UHoloUserSettings : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 SettingsVersion = 1;

	// Accessibility
	UPROPERTY() float UIScale = 1.0f;            // 0.75 .. 2.0
	UPROPERTY() bool bHighContrast = false;
	UPROPERTY() EHoloColorMap ColorMap = EHoloColorMap::Viridis;
	UPROPERTY() bool bReducedMotion = false;
	UPROPERTY() bool bLowEffects = false;         // also the default when the GPU is SM5-class (ADR-002)
	UPROPERTY() bool bCaptions = true;
	UPROPERTY() bool bBundledNarration = true;    // spoken guided demonstration with the bundled synthetic voice
	UPROPERTY() bool bWelcomeShown = false;       // the first-start welcome (video, guide, first experiment) was shown

	// Audio (linear gain 0..1)
	UPROPERTY() bool bMuteAll = false;
	UPROPERTY() float MasterVolume = 0.8f;
	UPROPERTY() float AmbienceVolume = 0.6f;
	UPROPERTY() float EquipmentVolume = 0.7f;
	UPROPERTY() float UIVolume = 0.6f;
	UPROPERTY() float MusicVolume = 0.3f;         // "low" by default; 0 = off
	UPROPERTY() float VoiceVolume = 0.9f;

	// Laboratory comfort and input
	UPROPERTY() EHoloLocomotion Locomotion = EHoloLocomotion::Smooth;
	UPROPERTY() bool bSnapTurn = false;
	UPROPERTY() float SnapTurnDegrees = 30.0f;
	UPROPERTY() float MoveSpeedMetresPerSecond = 2.0f;
	UPROPERTY() float MouseSensitivity = 1.0f;
	UPROPERTY() bool bInvertY = false;
	UPROPERTY() float FieldOfViewDegrees = 90.0f;

	// Desktop
	UPROPERTY() TArray<FString> RecentProjects;
	UPROPERTY() float LayoutSnapMetres = 0.005f;

	/** Clamps every value into its documented range (settings files may be edited by hand). */
	void Sanitize();
	float GetBusVolume(EHoloAudioBus Bus) const;
	void SetBusVolume(EHoloAudioBus Bus, float Value);
	void AddRecentProject(const FString& Path);
};

DECLARE_MULTICAST_DELEGATE(FOnHoloSettingsChanged);

UCLASS()
class HOLOSERVICES_API UHoloSettingsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	static UHoloSettingsSubsystem* Get(const UObject* WorldContextObject);

	UHoloUserSettings* GetSettings() const { return Settings; }
	/** Persists settings and notifies listeners (UI scale, colour map, audio mix, comfort...). */
	void SaveAndApply();

	FOnHoloSettingsChanged OnSettingsChanged;
	static const TCHAR* SlotName;

private:
	UPROPERTY() TObjectPtr<UHoloUserSettings> Settings;
};
