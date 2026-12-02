#pragma once

#include "CoreMinimal.h"
#include "HoloExperimentService.h"
#include "HoloImageProduct.h"
#include "HoloProjectService.h"
#include "HoloUserSettings.h"

/** Scientific/cinematic presentation state shared by the desktop and the laboratory (PROJECT_RULES #4). */
struct HOLOUI_API FHoloPresentationState
{
	EHoloPresentation Mode = EHoloPresentation::Scientific;
	FSimpleMulticastDelegate OnChanged;
	void Set(EHoloPresentation InMode) { if (Mode != InMode) { Mode = InMode; OnChanged.Broadcast(); } }
};

/** Console/log lines shown in the desktop Console panel and used for actionable error reporting. */
struct HOLOUI_API FHoloUILog
{
	struct FLine
	{
		FDateTime Time;
		FString Severity; // info | warning | error
		FString Text;
	};
	TArray<FLine> Lines;
	FSimpleMulticastDelegate OnChanged;
	void Add(const FString& Severity, const FString& Text);
	/** Adds every diagnostic of a report (errors first). */
	void AddReport(const holo::ValidationReport& Report, const FString& Context);
};

/** Everything a HOLOSPHERE widget needs. Widgets never own canonical data (SYSTEM_ARCHITECTURE "data ownership"). */
struct HOLOUI_API FHoloUIContext
{
	TSharedPtr<FHoloProjectService> Project;
	TSharedPtr<FHoloExperimentService> Experiments;
	TWeakObjectPtr<UHoloSettingsSubsystem> SettingsSubsystem;
	TSharedPtr<FHoloPresentationState> Presentation;
	TSharedPtr<FHoloUILog> Log;

	/** Plays a UI/equipment cue (no-op if audio is unavailable). */
	TFunction<void(const FString& CueId)> PlayCue;
	/** Shows a caption line (audio cues and narration always have a text equivalent). */
	TFunction<void(const FString& Text)> ShowCaption;
	/** Switches between the desktop shell and the laboratory. */
	TFunction<void(bool bLab)> SetLabMode;
	TFunction<bool()> IsLabMode;
	/** Enters/leaves VR (OpenXR headset); false with a user-facing reason when unavailable. Unset outside the game. */
	TFunction<bool(bool bVR, FString& OutError)> SetVRMode;
	TFunction<bool()> IsVRMode;
	/** True when a headset can be used now; otherwise false and the reason. */
	TFunction<bool(FString& OutWhy)> CanEnterVR;
	/** Opens the laboratory at the central chamber in the cinematic view (3D hologram display). Unset outside the game. */
	TFunction<void()> ShowHologramChamber;

	UHoloUserSettings* GetSettings() const { return SettingsSubsystem.IsValid() ? SettingsSubsystem->GetSettings() : nullptr; }
	void SaveSettings() const { if (SettingsSubsystem.IsValid()) { SettingsSubsystem->SaveAndApply(); } }
	void Cue(const FString& CueId) const { if (PlayCue) { PlayCue(CueId); } }
	holo::viz::EColormap GetColormap() const;
};

using FHoloUIContextRef = TSharedRef<FHoloUIContext>;
