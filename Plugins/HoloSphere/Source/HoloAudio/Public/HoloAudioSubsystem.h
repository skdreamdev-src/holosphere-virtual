#pragma once

#include "CoreMinimal.h"
#include "HoloUserSettings.h"
#include "Subsystems/WorldSubsystem.h"

#include "HoloAudioSubsystem.generated.h"

class UAudioComponent;
class USoundAttenuation;
class USoundBase;

/**
 * UHoloAudioSubsystem (SYSTEM_ARCHITECTURE): plays the original HOLOSPHERE sound set (Art/Audio, imported to
 * /Game/Audio/<Category>/<ID>). Bus is derived from the ID prefix: HV_AUD_AMB_* ambience, HV_AUD_EQ_* equipment,
 * HV_AUD_UI_* interface, HV_AUD_MUS_* music. Volumes follow UHoloUserSettings and update live; master mute silences
 * everything. Missing assets are skipped silently (audio is optional: every cue has a visual/text equivalent).
 */
UCLASS()
class HOLOAUDIO_API UHoloAudioSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	static UHoloAudioSubsystem* Get(const UObject* WorldContextObject);

	/** Plays a one-shot. With a location the sound is spatialised (laboratory equipment); otherwise 2D. */
	void PlayCue(const FString& CueId, const FVector* Location = nullptr);

	/** Starts a looping spatial ambience bed at a laboratory zone (inner radius / falloff in cm). */
	void AddAmbienceZone(const FString& CueId, const FVector& Location, float InnerRadiusCm, float FalloffCm);

	/** Starts (or switches) the optional music theme; empty id stops music. Fades are 2 s. */
	void PlayMusic(const FString& ThemeId);

	/** Ducks music by 6 dB while narration captions are shown (MUSIC_AND_VOICE: duck music under narration). */
	void SetNarrationActive(bool bActive);

	/**
	 * Plays a user-supplied narration recording (16-bit PCM WAV, mono or stereo) on the voice bus and ducks music while
	 * it plays (AUDIO/MUSIC_AND_VOICE: prefer local/user-provided audio; the user is responsible for the rights).
	 */
	bool PlayUserNarration(const FString& WavPath, FString& OutError, float* OutSeconds = nullptr);

	/** Stops a playing user narration (guided demonstration stopped, or the next step starts). */
	void StopUserNarration();

	/** Bundled narration (synthetic voice, Art/Audio/Voice/tour_step_<n>.wav, staged with the application). */
	static FString GetBundledNarrationDir();
	/** Narration file for a guided-demonstration step (1-based): the user's recording first, then the bundled voice if allowed; empty if none. */
	static FString FindNarrationFile(int32 StepNumber, bool bAllowBundled, bool* bOutBundled = nullptr);

	/** Folder for optional narration files: <Documents>/HOLOSPHERE VIRTUAL/Narration (tour_step_<n>.wav). */
	static FString GetNarrationDir();

	/** Minimal RIFF/WAVE PCM16 parser (exposed for tests). */
	static bool ParseWavPcm16(const TArray<uint8>& Bytes, int32& OutChannels, int32& OutSampleRate, TArray<uint8>& OutPcm, FString& OutError);

	/** Re-applies bus volumes from user settings to every active sound. */
	void ApplySettings();

	/** Effective linear gain of a bus (master x bus, 0 when muted). */
	float GetEffectiveGain(EHoloAudioBus Bus) const;
	static EHoloAudioBus BusForCue(const FString& CueId);
	static FString AssetPathForCue(const FString& CueId);

	int32 GetNumActiveLoops() const { return Loops.Num(); }

private:
	USoundBase* LoadCue(const FString& CueId);
	USoundAttenuation* GetAttenuation(float InnerCm, float FalloffCm);
	UHoloUserSettings* GetSettings() const;

	struct FLoop
	{
		TWeakObjectPtr<UAudioComponent> Component;
		EHoloAudioBus Bus = EHoloAudioBus::Ambience;
	};
	TArray<FLoop> Loops;

	UPROPERTY() TMap<FString, TObjectPtr<USoundBase>> Cache;
	UPROPERTY() TArray<TObjectPtr<USoundAttenuation>> Attenuations;
	UPROPERTY() TObjectPtr<UAudioComponent> Music;
	UPROPERTY() TObjectPtr<UAudioComponent> Narration;
	FString MusicId;
	bool bNarration = false;
	FDelegateHandle SettingsHandle;
};
